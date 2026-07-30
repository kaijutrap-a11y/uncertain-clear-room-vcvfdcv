#pragma once
#include <vector>
#include <array>
#include <cmath>
#include <algorithm>
#include "PitchTracker.h"
#include "KeyDetector.h"

// ─────────────────────────────────────────────────────────────────────────
//  UNCERTAIN VOICE — moteur de correction
//
//  Principe (SPEC §1) : on decompose la courbe de pitch en
//    CENTRE      = composante lente  -> CORRIGEE (c'est la faussete)
//    OSCILLATION = vibrato + jitter  -> PRESERVEE (c'est l'humain)
//  On ne corrige que ce que l'oreille n'entend pas comme du mouvement.
//  Une correction lourde devient donc inaudible.
//
//  Resynthese : TD-PSOLA (Time-Domain Pitch-Synchronous Overlap-Add).
//  Les grains sont cales sur les periodes REELLES du signal. Cela evite les
//  ruptures de phase de l'approche granulaire naive (mesuree : elle ne
//  restituait que ~55% du decalage demande) et preserve les formants sans
//  traitement supplementaire : la longueur de grain suit la periode
//  d'ENTREE, donc l'enveloppe spectrale (le timbre) ne bouge pas avec le
//  pitch — pas d'effet "chipmunk".
//
//  C++ pur, aucune dependance JUCE -> testable en isolation.
// ─────────────────────────────────────────────────────────────────────────
class VoiceEngine
{
public:
    // Correction manuelle d'une note (mode ADVANCED).
    // Reperee sur la timeline de l'hote -> elle se reapplique a chaque lecture.
    struct NoteOverride
    {
        float startSec = 0.0f, endSec = 0.0f;
        int   semis    = 0;      // decalage en demi-tons de la note visee
    };

    enum Mode { kTransparent = 0, kPop = 1, kRobot = 2 };

    struct Params
    {
        int   mode     = kTransparent;
        float force    = 100.0f;  // % de la correction du mode applique
        float mix      = 100.0f;  // dry / wet

        float pitch    = 0.0f;    // transposition, demi-tons (-12..+12)
        float formant  = 0.0f;    // decalage de formants, demi-tons (-12..+12)

        bool  advanced = false;   // true -> les 3 valeurs ci-dessous priment
        float vibrato  = 100.0f;  // % de vibrato musical conserve
        float jitter   = 35.0f;   // % de micro-instabilite conservee
        float glide    = 55.0f;   // % de liberte laissee aux transitions

        int   keyRoot  = -1;      // -1 = auto, sinon 0..11 (0 = Do)
        int   scaleMode= -1;      // -1 = auto, 0 = majeur, 1 = mineur, 2 = chromatique

        const NoteOverride* overrides = nullptr;
        int   numOverrides = 0;
    };

    static constexpr int kAnaHop    = 512;   // periode d'analyse
    static constexpr int kLookWin   = 16;    // demi-fenetre (~186 ms : > 1 periode de vibrato)
    static constexpr int kLatency   = 12288; // lookahead declare a l'hote (~279 ms)
    static constexpr int kMaxPeriod = 1024;  // periode max
    static constexpr int kRing      = 1 << 16;
    static constexpr int kFrames    = 1024;
    static constexpr int kMarks     = 256;
    static constexpr int kTrace     = 512;

    void prepare (double sampleRate, int numChannels)
    {
        sr  = sampleRate;
        nch = std::max (1, std::min (2, numChannels));

        decim  = std::max (1, (int) std::lround (sampleRate / 16000.0));
        anaWin = 1024;
        tracker.prepare (sampleRate / decim, anaWin);
        tracker.setRange (65.0f, 1000.0f);

        for (int c = 0; c < 2; ++c)
        {
            in[c].assign (kRing, 0.0f);
            out[c].assign (kRing, 0.0f);
        }
        acc.assign (kRing, 0.0f);

        anaRing.assign ((size_t) anaWin, 0.0f);
        anaLin.assign  ((size_t) anaWin, 0.0f);

        frames.assign (kFrames, Frame{});
        marks.assign  (kMarks, -1);
        trace.assign  (kTrace, std::nanf (""));

        reset();
    }

    void reset()
    {
        for (int c = 0; c < 2; ++c)
        {
            std::fill (in[c].begin(),  in[c].end(),  0.0f);
            std::fill (out[c].begin(), out[c].end(), 0.0f);
        }
        std::fill (acc.begin(),     acc.end(),     0.0f);
        std::fill (frames.begin(),  frames.end(),  Frame{});
        std::fill (marks.begin(),   marks.end(),   -1);
        std::fill (trace.begin(),   trace.end(),   std::nanf (""));
        std::fill (anaRing.begin(), anaRing.end(), 0.0f);

        keyDet.reset();
        writePos = 0; frameCount = 0; markCount = 0;
        anaFill = 0; anaPos = 0; anaCounter = 0; decCounter = 0;
        lpState = 0.0f; tracePos = 0;
        curTime = 0.0; internalTime = 0.0;
        nextInMark = -1; outMark = -1; outMarkD = -1.0;
    }

    int getLatencySamples() const { return kLatency; }

    KeyDetector::Key getKey() const { return keyDet.estimate(); }

    void copyTrace (float* dst, int n) const
    {
        const int cnt = std::min (n, kTrace);
        for (int i = 0; i < cnt; ++i)
            dst[i] = trace[(size_t) ((tracePos + i) % kTrace)];
    }

    // ─────────────────────────────────────────────────────────────────
    // blockStartSec : position du debut de bloc sur la timeline de l'hote
    // (-1 = inconnue -> compteur interne). Sert aux corrections manuelles.
    void process (float* const* channels, int numCh, int numSamples, const Params& p,
                  double blockStartSec = -1.0)
    {
        const int nc = std::max (1, std::min (2, numCh));
        curTime = (blockStartSec >= 0.0) ? blockStartSec : internalTime;

        for (int i = 0; i < numSamples; ++i)
        {
            // 1) entree -> buffer circulaire
            const int w = (int) (writePos & (kRing - 1));
            for (int c = 0; c < nc; ++c) in[c][(size_t) w] = channels[c][i];
            if (nc == 1) in[1][(size_t) w] = channels[0][i];

            // 2) analyse (mono decime)
            const float mono = (nc > 1) ? 0.5f * (channels[0][i] + channels[1][i])
                                        : channels[0][i];
            pushAnalysis (mono);

            curTime     += 1.0 / sr;
            internalTime += 1.0 / sr;
            ++writePos;

            // 3) marques de periode sur l'entree
            updateInputMarks();

            const long long readPos = writePos - kLatency;

            // 4) synthese PSOLA (en avance sur la lecture)
            if (readPos >= 0) synthesise (readPos, p);

            // 5) sortie : OLA normalise + mix dry
            if (readPos >= 0)
            {
                const int o = (int) (readPos & (kRing - 1));
                const float norm = acc[(size_t) o];
                const float wet  = std::clamp (p.mix * 0.01f, 0.0f, 1.0f);

                for (int c = 0; c < nc; ++c)
                {
                    const float dry = in[c][(size_t) o];
                    float y = out[c][(size_t) o] / std::max (norm, 0.30f);
                    if (! std::isfinite (y)) y = dry;
                    channels[c][i] = dry * (1.0f - wet) + y * wet;
                    out[c][(size_t) o] = 0.0f;
                }
                acc[(size_t) o] = 0.0f;
            }
            else
            {
                for (int c = 0; c < nc; ++c) channels[c][i] = 0.0f;  // pre-roll
            }
        }
    }

private:
    struct Frame { float midi = std::nanf (""); float clarity = 0.0f; float timeSec = -1.0f; };

    double sr = 44100.0;
    int    nch = 2, decim = 1, anaWin = 1024;

    PitchTracker tracker;
    KeyDetector  keyDet;

    std::vector<float>     in[2], out[2], acc;
    std::vector<float>     anaRing, anaLin, trace;
    std::vector<Frame>     frames;
    std::vector<long long> marks;

    long long writePos = 0, frameCount = 0, markCount = 0;
    long long nextInMark = -1, outMark = -1;
    double    outMarkD = -1.0;   // position de sortie FRACTIONNAIRE
                                 // (sans elle, le pas arrondi a l'entier
                                 //  quantifie la hauteur d'environ 8 cents
                                 //  et ecrase le vibrato)
    int   anaPos = 0, anaFill = 0, anaCounter = 0, decCounter = 0, tracePos = 0;
    float lpState = 0.0f;
    double curTime = 0.0, internalTime = 0.0;

    // ── analyse ──────────────────────────────────────────────────────
    void pushAnalysis (float mono)
    {
        lpState += 0.35f * (mono - lpState);        // anti-repliement one-pole

        if (++decCounter >= decim)
        {
            decCounter = 0;
            anaRing[(size_t) anaPos] = lpState;
            anaPos = (anaPos + 1) % anaWin;
            if (anaFill < anaWin) ++anaFill;
        }

        if (++anaCounter < kAnaHop) return;
        anaCounter = 0;

        if (anaFill < anaWin) { storeFrame (Frame{}); return; }

        for (int i = 0; i < anaWin; ++i)
            anaLin[(size_t) i] = anaRing[(size_t) ((anaPos + i) % anaWin)];

        const auto r = tracker.process (anaLin.data());

        Frame f;
        if (r.voiced)
        {
            f.midi    = 69.0f + 12.0f * std::log2 (r.f0 / 440.0f);
            f.clarity = r.clarity;
            keyDet.addFrame (r.f0, r.clarity);
        }
        // le frame decrit une fenetre qui se termine ici : on l'horodate en son centre
        f.timeSec = (float) (curTime - (double) (anaWin * decim) * 0.5 / sr);
        storeFrame (f);
    }

    void storeFrame (const Frame& f)
    {
        frames[(size_t) (frameCount % kFrames)] = f;
        ++frameCount;
        trace[(size_t) tracePos] = f.midi;
        tracePos = (tracePos + 1) % kTrace;
    }

    const Frame& frameAt (long long idx) const
    {
        static const Frame empty {};
        if (idx < 0 || idx >= frameCount || (frameCount - idx) >= kFrames) return empty;
        return frames[(size_t) (idx % kFrames)];
    }

    // Le frame produit en p decrit une fenetre qui se TERMINE en p : son
    // contenu est centre sur p - anaWin*decim/2. Sans cette compensation la
    // correction arrive en retard et rate les changements de note.
    long long frameIndexFor (long long pos) const
    {
        return (pos + (long long) anaWin * decim / 2) / kAnaHop;
    }

    float periodAt (long long pos) const
    {
        const Frame& f = frameAt (frameIndexFor (pos));
        if (std::isnan (f.midi)) return 256.0f;                 // non-voise : defaut
        const float f0 = 440.0f * std::pow (2.0f, (f.midi - 69.0f) / 12.0f);
        return std::clamp ((float) (sr / f0), 32.0f, (float) kMaxPeriod);
    }

    bool voicedAt (long long pos) const
    {
        return ! std::isnan (frameAt (frameIndexFor (pos)).midi);
    }

    // ── marques de periode sur l'entree (pitch marks) ────────────────
    void updateInputMarks()
    {
        const long long guard = 2 * kMaxPeriod;

        if (nextInMark < 0)
        {
            if (writePos > guard) nextInMark = guard;
            return;
        }

        while (nextInMark + guard < writePos)
        {
            const float T = periodAt (nextInMark);

            // Recale la marque sur le pic reel le plus proche (+/- T/4).
            // C'est ce qui rend l'OLA pitch-synchrone : sans ca les grains se
            // recollent avec des phases incoherentes et le pitch est brouille.
            long long best = nextInMark;
            if (voicedAt (nextInMark))
            {
                const int rad = std::max (1, (int) (T * 0.25f));
                float bestVal = -1.0e9f;
                for (int d = -rad; d <= rad; ++d)
                {
                    const long long q = nextInMark + d;
                    if (q < 1 || q >= writePos) continue;
                    const float v = in[0][(size_t) (q & (kRing - 1))];
                    if (v > bestVal) { bestVal = v; best = q; }
                }
            }

            marks[(size_t) (markCount % kMarks)] = best;
            ++markCount;

            nextInMark = best + (long long) std::lround (periodAt (best));
        }
    }

    long long nearestMark (long long pos) const
    {
        long long best = -1, bd = 1LL << 60;
        const long long first = std::max (0LL, markCount - kMarks);
        for (long long k = first; k < markCount; ++k)
        {
            const long long m = marks[(size_t) (k % kMarks)];
            if (m < 0) continue;
            const long long d = std::llabs (m - pos);
            if (d < bd) { bd = d; best = m; }
        }
        return best;
    }

    // ── snap vers la gamme ───────────────────────────────────────────
    static float snapToScale (float midi, const std::array<int,7>& pcs, int mode)
    {
        if (mode == 2) return std::round (midi);               // chromatique

        const float base = std::floor (midi / 12.0f) * 12.0f;
        float best = midi, bd = 1.0e9f;
        for (int oct = -1; oct <= 1; ++oct)
            for (int k = 0; k < 7; ++k)
            {
                const float cand = base + (float) (oct * 12 + pcs[(size_t) k]);
                const float d = std::abs (cand - midi);
                if (d < bd) { bd = d; best = cand; }
            }
        return best;
    }

    // ── coeur : ratio de pitch a appliquer en une position ────────────
    //
    //  SEPARATION EN TROIS BANDES (SPEC §1). La courbe de pitch contient :
    //    CENTRE  (< 1 Hz)   l'intention de note + la faussete -> CORRIGE
    //    VIBRATO (4-7 Hz)   le vibrato musical               -> selon le mode
    //    JITTER  (rapide)   micro-instabilite, tremblement   -> selon le mode
    //
    //  C'est cette troisieme bande qui rend le mode TRANSPARENT possible :
    //  on corrige le centre a 100% ET on stabilise le tremblement, tout en
    //  gardant le vibrato intact. L'oreille entend une voix naturelle et
    //  parfaitement juste, sans percevoir de traitement.
    // ─────────────────────────────────────────────────────────────────
    float ratioForPosition (long long pos, const Params& p) const
    {
        const long long fi = frameIndexFor (pos);
        const Frame& cur = frameAt (fi);
        if (std::isnan (cur.midi)) return 1.0f;                // non-voise -> intact

        // ---- reglages selon le mode ----
        float vibKeep, jitKeep, glide;
        int   W;
        bool  hardSnap = false;

        switch (p.mode)
        {
            case kPop:                       // legerement perceptible (pop)
                vibKeep = 0.55f; jitKeep = 0.12f; glide = 0.28f; W = 10; break;

            case kRobot:                     // effet marque, couleur robotique
                vibKeep = 0.0f;  jitKeep = 0.0f;  glide = 0.0f;  W = 4;
                hardSnap = true; break;

            case kTransparent:
            default:                         // inaudible mais parfaitement juste
                vibKeep = 1.0f;  jitKeep = 0.35f; glide = 0.55f; W = kLookWin; break;
        }

        if (p.advanced)
        {
            vibKeep = std::clamp (p.vibrato * 0.01f, 0.0f, 1.0f);
            jitKeep = std::clamp (p.jitter  * 0.01f, 0.0f, 1.0f);
            glide   = std::clamp (p.glide   * 0.01f, 0.0f, 1.0f);
        }

        const float amount = std::clamp (p.force * 0.01f, 0.0f, 1.0f);

        // ---- CENTRE : moyenne BILATERALE longue (~186 ms) ----
        // On n'inclut que les frames proches en hauteur (< 1.2 demi-ton) : le
        // lissage ne traverse jamais un changement de note, sinon la moyenne
        // tombe entre deux notes et le snap vise a cote.
        float sum = 0.0f, wsum = 0.0f, slope = 0.0f;
        int   nSlope = 0;
        for (int k = -W; k <= W; ++k)
        {
            const Frame& fr = frameAt (fi + k);
            if (std::isnan (fr.midi)) continue;
            if (std::abs (fr.midi - cur.midi) > 1.2f) continue;

            sum += fr.midi; wsum += 1.0f;

            const Frame& nx = frameAt (fi + k + 1);
            if (! std::isnan (nx.midi)) { slope += std::abs (nx.midi - fr.midi); ++nSlope; }
        }
        if (wsum <= 0.0f) return 1.0f;
        const float centre = sum / wsum;

        // ---- MID : moyenne courte (~35 ms) : garde le vibrato, ote le jitter ----
        float msum = 0.0f, mw = 0.0f;
        for (int k = -3; k <= 3; ++k)
        {
            const Frame& fr = frameAt (fi + k);
            if (std::isnan (fr.midi)) continue;
            if (std::abs (fr.midi - cur.midi) > 1.2f) continue;
            msum += fr.midi; mw += 1.0f;
        }
        const float mid = (mw > 0.0f) ? msum / mw : cur.midi;

        const float vib = mid - centre;         // vibrato musical
        const float jit = cur.midi - mid;       // micro-instabilite

        // ---- transitions : on relache la correction quand le pitch glisse ----
        const float meanSlope  = (nSlope > 0) ? slope / (float) nSlope : 0.0f;
        const float transition = std::clamp (meanSlope / 0.55f, 0.0f, 1.0f);
        const float relax      = 1.0f - transition * glide;

        // ---- gamme cible (auto ou forcee) ----
        const auto key = keyDet.estimate();
        std::array<int,7> pcs = key.pcs;
        const int mode = p.scaleMode;

        if (p.keyRoot >= 0 || mode == 0 || mode == 1)
        {
            const int  root  = (p.keyRoot >= 0) ? p.keyRoot : key.root;
            const bool minor = (mode == 0 || mode == 1) ? (mode == 1) : key.minor;
            static const int IVMAJ[7] = {0,2,4,5,7,9,11};
            static const int IVMIN[7] = {0,2,3,5,7,8,10};
            const int* iv = minor ? IVMIN : IVMAJ;
            for (int k = 0; k < 7; ++k) pcs[(size_t) k] = (iv[k] + root) % 12;
        }

        // ---- correction manuelle eventuelle (ADVANCED) ----
        int manual = 0;
        if (p.overrides != nullptr && cur.timeSec >= 0.0f)
            for (int i = 0; i < p.numOverrides; ++i)
                if (cur.timeSec >= p.overrides[i].startSec && cur.timeSec <= p.overrides[i].endSec)
                    { manual = p.overrides[i].semis; break; }

        // ---- calcul de la sortie ----
        float outMidi;

        if (hardSnap)
        {
            // snap instantane sur le pitch courant : marches d'escalier
            const float t = snapToScale (cur.midi, pcs, mode) + (float) manual;
            outMidi = cur.midi + (t - cur.midi) * amount;
        }
        else
        {
            const float target     = snapToScale (centre, pcs, mode) + (float) manual;
            const float centreCorr = centre + (target - centre) * relax * amount;
            outMidi = centreCorr + vib * vibKeep + jit * jitKeep;
        }

        return std::clamp (std::pow (2.0f, (outMidi - cur.midi) / 12.0f), 0.5f, 2.0f);
    }

    // ── synthese TD-PSOLA ────────────────────────────────────────────
    //
    //  Le PSOLA decouple naturellement deux choses :
    //    - la HAUTEUR vient de l'ESPACEMENT des grains en sortie
    //    - le TIMBRE (formants) vient de la FORME d'onde a l'interieur du grain
    //  On peut donc bouger l'un sans l'autre : pitch sans effet "chipmunk",
    //  ou formants seuls (couleur de voix) sans toucher a la note.
    // ─────────────────────────────────────────────────────────────────
    void synthesise (long long readPos, const Params& p)
    {
        const long long lead = 2 * kMaxPeriod;      // on synthetise en avance

        if (outMark < 0)
        {
            if (markCount > 0) { outMark = readPos + lead; outMarkD = (double) outMark; }
            return;
        }

        const float pitchRatio   = std::pow (2.0f, std::clamp (p.pitch,   -24.0f, 24.0f) / 12.0f);
        const float formantRatio = std::pow (2.0f, std::clamp (p.formant, -24.0f, 24.0f) / 12.0f);

        while (outMark <= readPos + lead)
        {
            const long long m = nearestMark (outMark);
            if (m < 0) { outMark = readPos + lead; outMarkD = (double) outMark; return; }

            const float  Tin   = periodAt (m);
            const float  r     = ratioForPosition (outMark, p) * pitchRatio;
            const double stepD = (double) Tin / (double) std::max (0.05f, r);

            // Longueur de grain : ~1 periode d'entree de chaque cote (c'est ce
            // qui preserve les formants). On l'elargit UNIQUEMENT en
            // transposition vers le bas, juste assez pour que les grains se
            // recouvrent encore : sinon des trous apparaissent et le signal sec
            // ressort. Trop l'elargir ferait l'inverse (le grain contiendrait
            // trop de periodes d'origine et le decalage s'annulerait).
            const int L = std::max (2, (int) std::lround ((double) Tin));

            // Grain centre sur la marque d'ENTREE. La lecture interne au grain
            // est resamplee par formantRatio : cela deplace l'enveloppe
            // spectrale (le timbre) SANS toucher a la hauteur, qui ne depend
            // que de l'espacement des marques de sortie.
            for (int j = -L; j <= L; ++j)
            {
                const double srcF = (double) m + (double) j * (double) formantRatio;
                const long long s0 = (long long) std::floor (srcF);
                const float frac = (float) (srcF - (double) s0);
                const long long dst = outMark + j;

                if (s0 < 0 || s0 + 1 >= writePos || dst < 0) continue;

                const float wv = 0.5f - 0.5f * std::cos (3.14159265358979f * (float) (j + L) / (float) L);
                const int i0 = (int) (s0 & (kRing - 1));
                const int i1 = (int) ((s0 + 1) & (kRing - 1));
                const int di = (int) (dst & (kRing - 1));

                for (int c = 0; c < 2; ++c)
                {
                    const float sm = in[c][(size_t) i0] * (1.0f - frac) + in[c][(size_t) i1] * frac;
                    out[c][(size_t) di] += sm * wv;
                }
                acc[(size_t) di] += wv;
            }

            // Periode de SORTIE = periode d'entree / ratio -> hauteur decalee,
            // duree inchangee (on repioche la marque d'entree la plus proche).
            // Accumulation en flottant : le pas moyen est exact, donc pas de
            // quantification de la hauteur et le vibrato passe intact.
            outMarkD += std::max (1.0, stepD);
            outMark   = (long long) std::llround (outMarkD);
        }
    }
};
