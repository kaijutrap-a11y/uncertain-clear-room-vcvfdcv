#include "PluginEditor.h"
#include <cmath>

static void styleLabel (juce::Label& l, float sz, juce::Colour c, bool bold = false)
{
    l.setFont (juce::FontOptions (sz, bold ? juce::Font::bold : juce::Font::plain));
    l.setColour (juce::Label::textColourId, c);
}

UncertainVoiceEditor::UncertainVoiceEditor (UncertainVoiceProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    title.setText ("UNCERTAIN VOICE", juce::dontSendNotification);
    styleLabel (title, 19.f, cText, true);
    addAndMakeVisible (title);

    hint.setText ("Chante. Ta voix ressort juste, sans que ca s'entende.",
                  juce::dontSendNotification);
    styleLabel (hint, 11.f, cDim);
    addAndMakeVisible (hint);

    styleLabel (keyLabel, 24.f, cText, true);
    addAndMakeVisible (keyLabel);
    styleLabel (keySub, 10.f, cDim);
    addAndMakeVisible (keySub);

    // ---- 3 modes ----
    auto initMode = [this] (juce::TextButton& b, int idx)
    {
        b.setClickingTogglesState (false);
        b.setColour (juce::TextButton::buttonColourId, cPan2);
        b.setColour (juce::TextButton::textColourOffId, cDim);
        b.onClick = [this, idx]
        {
            if (auto* prm = proc.apvts.getParameter ("mode"))
            {
                prm->beginChangeGesture();
                prm->setValueNotifyingHost (prm->convertTo0to1 ((float) idx));
                prm->endChangeGesture();
            }
        };
        addAndMakeVisible (b);
    };
    initMode (mTransparent, 0);
    initMode (mPop, 1);
    initMode (mRobot, 2);

    modeDesc.setJustificationType (juce::Justification::centred);
    styleLabel (modeDesc, 10.5f, cDim);
    addAndMakeVisible (modeDesc);

    // ---- PITCH / FORMANT ----
    auto initKnob = [this] (juce::Slider& s, juce::Label& l, const juce::String& name,
                            const juce::String& id, std::unique_ptr<SA>& att)
    {
        s.setColour (juce::Slider::rotarySliderFillColourId, cCta);
        s.setColour (juce::Slider::rotarySliderOutlineColourId, cLine);
        s.setColour (juce::Slider::thumbColourId, cText);
        s.setColour (juce::Slider::textBoxTextColourId, cText);
        s.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 16);
        addAndMakeVisible (s);
        l.setText (name, juce::dontSendNotification);
        l.setJustificationType (juce::Justification::centred);
        styleLabel (l, 9.5f, cDim);
        addAndMakeVisible (l);
        att = std::make_unique<SA> (proc.apvts, id, s);
    };
    initKnob (pitch,   lPitch,   "PITCH",   "pitch",   aPitch);
    initKnob (formant, lFormant, "FORMANT", "formant", aFormant);

    // ---- ADVANCED ----
    advBtn.setColour (juce::ToggleButton::textColourId, cCta);
    advBtn.setColour (juce::ToggleButton::tickColourId, cCta);
    advBtn.setColour (juce::ToggleButton::tickDisabledColourId, cLine);
    advBtn.onClick = [this] { applyAdvancedVisibility(); };
    addAndMakeVisible (advBtn);
    aAdv = std::make_unique<BA> (proc.apvts, "advanced", advBtn);

    advTitle.setText ("ADVANCED", juce::dontSendNotification);
    styleLabel (advTitle, 10.f, cDim, true);
    addChildComponent (advTitle);

    auto initSlider = [this] (juce::Slider& s, juce::Label& l, const juce::String& name,
                              const juce::String& id, std::unique_ptr<SA>& att)
    {
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 18);
        s.setColour (juce::Slider::trackColourId, cCta);
        s.setColour (juce::Slider::backgroundColourId, cLine);
        s.setColour (juce::Slider::thumbColourId, cText);
        s.setColour (juce::Slider::textBoxTextColourId, cText);
        s.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        addChildComponent (s);
        l.setText (name, juce::dontSendNotification);
        styleLabel (l, 9.5f, cDim);
        addChildComponent (l);
        att = std::make_unique<SA> (proc.apvts, id, s);
    };
    initSlider (force,   lForce, "FORCE",       "force",   aForce);
    initSlider (vibrato, lVib,   "VIBRATO",     "vibrato", aVib);
    initSlider (jitter,  lJit,   "GRAIN",       "jitter",  aJit);
    initSlider (glide,   lGlide, "TRANSITIONS", "glide",   aGlide);
    initSlider (mix,     lMix,   "MIX",         "mix",     aMix);

    lKey.setText ("TONALITE", juce::dontSendNotification);
    styleLabel (lKey, 9.5f, cDim);
    addChildComponent (lKey);
    lScale.setText ("GAMME", juce::dontSendNotification);
    styleLabel (lScale, 9.5f, cDim);
    addChildComponent (lScale);

    auto initBox = [this] (juce::ComboBox& b)
    {
        b.setColour (juce::ComboBox::backgroundColourId, cPan2);
        b.setColour (juce::ComboBox::outlineColourId, cLine);
        b.setColour (juce::ComboBox::textColourId, cText);
        b.setColour (juce::ComboBox::arrowColourId, cDim);
        addChildComponent (b);
    };
    initBox (keyBox);
    initBox (scaleBox);
    aKey   = std::make_unique<CA> (proc.apvts, "key",   keyBox);
    aScale = std::make_unique<CA> (proc.apvts, "scale", scaleBox);

    setSize (kW, kHsimple);
    applyAdvancedVisibility();
    startTimerHz (24);
}

void UncertainVoiceEditor::applyAdvancedVisibility()
{
    const bool on = advBtn.getToggleState();

    advTitle.setVisible (on);
    for (auto* c : { (juce::Component*) &force,   (juce::Component*) &vibrato,
                     (juce::Component*) &jitter,  (juce::Component*) &glide,
                     (juce::Component*) &mix,     (juce::Component*) &keyBox,
                     (juce::Component*) &scaleBox,(juce::Component*) &lForce,
                     (juce::Component*) &lVib,    (juce::Component*) &lJit,
                     (juce::Component*) &lGlide,  (juce::Component*) &lMix,
                     (juce::Component*) &lKey,    (juce::Component*) &lScale })
        c->setVisible (on);

    setSize (kW, on ? kHadv : kHsimple);
    resized();
}

void UncertainVoiceEditor::syncModeButtons()
{
    const int m = (int) *proc.apvts.getRawParameterValue ("mode");
    juce::TextButton* btns[3] = { &mTransparent, &mPop, &mRobot };
    for (int i = 0; i < 3; ++i)
    {
        const bool on = (i == m);
        btns[i]->setColour (juce::TextButton::buttonColourId, on ? cCta : cPan2);
        btns[i]->setColour (juce::TextButton::textColourOffId, on ? juce::Colours::white : cDim);
    }

    modeDesc.setText (
        m == 0 ? "Correction parfaite, totalement inaudible. Vibrato et grain intacts."
      : m == 1 ? "Correction parfaite, legerement percue. La finition pop / RnB."
               : "Effet marque et robotique. Couleur assumee.",
        juce::dontSendNotification);
}

void UncertainVoiceEditor::resized()
{
    auto r = getLocalBounds().reduced (16);

    title.setBounds (r.removeFromTop (26));
    hint.setBounds (r.removeFromTop (17));
    r.removeFromTop (6);

    auto keyArea = r.removeFromTop (58);
    keyLabel.setBounds (keyArea.removeFromTop (34));
    keySub.setBounds (keyArea);
    r.removeFromTop (6);

    r.removeFromTop (160);              // zone trace (dessinee dans paint)
    r.removeFromTop (10);

    auto modeRow = r.removeFromTop (34);
    const int bw = (modeRow.getWidth() - 12) / 3;
    mTransparent.setBounds (modeRow.removeFromLeft (bw));
    modeRow.removeFromLeft (6);
    mPop.setBounds (modeRow.removeFromLeft (bw));
    modeRow.removeFromLeft (6);
    mRobot.setBounds (modeRow);
    modeDesc.setBounds (r.removeFromTop (30));
    r.removeFromTop (4);

    auto knobs = r.removeFromTop (86);
    auto left  = knobs.removeFromLeft (knobs.getWidth() / 2);
    lPitch.setBounds (left.removeFromTop (13));
    pitch.setBounds (left.withSizeKeepingCentre (86, left.getHeight()));
    lFormant.setBounds (knobs.removeFromTop (13));
    formant.setBounds (knobs.withSizeKeepingCentre (86, knobs.getHeight()));
    r.removeFromTop (6);

    advBtn.setBounds (r.removeFromTop (26).withSizeKeepingCentre (140, 26));

    if (! advBtn.getToggleState()) return;

    r.removeFromTop (8);
    advTitle.setBounds (r.removeFromTop (15));
    r.removeFromTop (3);

    auto row = [&r] (juce::Label& l, juce::Component& c)
    {
        auto line = r.removeFromTop (25);
        l.setBounds (line.removeFromLeft (88));
        c.setBounds (line);
        r.removeFromTop (3);
    };
    row (lForce,  force);
    row (lVib,    vibrato);
    row (lJit,    jitter);
    row (lGlide,  glide);
    row (lMix,    mix);
    row (lKey,    keyBox);
    row (lScale,  scaleBox);
}

void UncertainVoiceEditor::paint (juce::Graphics& g)
{
    g.fillAll (cBg);
    syncModeButtons();

    const auto k = proc.getDetectedKey();
    const int keyChoice   = (int) *proc.apvts.getRawParameterValue ("key");
    const int scaleChoice = (int) *proc.apvts.getRawParameterValue ("scale");
    const bool forced = (keyChoice > 0) || (scaleChoice > 0);

    keyLabel.setText (forced ? "Tonalite manuelle" : k.nameFr(), juce::dontSendNotification);
    keySub.setText (forced
        ? juce::String ("reglee a la main dans ADVANCED")
        : juce::String ("detectee automatiquement  -  confiance ")
              + juce::String ((int) std::lround (k.confidence * 100.0f)) + "%",
        juce::dontSendNotification);

    auto full = getLocalBounds().reduced (16).toFloat();
    full.removeFromTop (26.f + 17.f + 6.f + 58.f + 6.f);
    auto traceArea = full.removeFromTop (160.f);

    g.setColour (cPan);
    g.fillRoundedRectangle (traceArea, 10.f);
    drawTrace (g, traceArea.reduced (10.f));

    g.setColour (cRaw);
    g.fillRect (traceArea.getX() + 12.f, traceArea.getBottom() - 15.f, 14.f, 2.f);
    g.setColour (cDim);
    g.setFont (juce::FontOptions (9.f));
    g.drawText ("TA VOIX", (int) traceArea.getX() + 32, (int) traceArea.getBottom() - 22,
                80, 14, juce::Justification::left);
    g.setColour (cCta);
    g.drawText ("lignes violettes = notes de la gamme",
                (int) traceArea.getRight() - 200, (int) traceArea.getBottom() - 22,
                196, 14, juce::Justification::right);
}

void UncertainVoiceEditor::drawTrace (juce::Graphics& g, juce::Rectangle<float> area)
{
    std::vector<float> t ((size_t) UncertainVoiceProcessor::kTrace, 0.0f);
    proc.copyTrace (t.data(), (int) t.size());
    const auto key = proc.getDetectedKey();

    float lo = 1.0e9f, hi = -1.0e9f;
    for (float m : t) if (! std::isnan (m)) { lo = juce::jmin (lo, m); hi = juce::jmax (hi, m); }

    if (lo > hi)
    {
        g.setColour (cDim);
        g.setFont (juce::FontOptions (12.f));
        g.drawText ("Joue de l'audio pour voir ta courbe de voix...",
                    area, juce::Justification::centred);
        return;
    }

    lo = std::floor (lo) - 2.f;
    hi = std::ceil  (hi) + 2.f;

    auto yOf = [&] (float m) { return area.getBottom() - (m - lo) / (hi - lo) * area.getHeight(); };
    auto xOf = [&] (int i)   { return area.getX() + (float) i / (float) (t.size() - 1) * area.getWidth(); };

    for (int m = (int) lo; m <= (int) hi; ++m)
    {
        int pc = m % 12; if (pc < 0) pc += 12;
        bool inScale = false;
        for (int s : key.pcs) if (s == pc) inScale = true;

        g.setColour (pc == key.root ? cCta.withAlpha (0.40f)
                   : inScale        ? juce::Colours::white.withAlpha (0.10f)
                                    : juce::Colours::white.withAlpha (0.03f));
        g.drawHorizontalLine ((int) yOf ((float) m), area.getX(), area.getRight());
    }

    juce::Path path;
    bool pen = false;
    for (size_t i = 0; i < t.size(); ++i)
    {
        if (std::isnan (t[i])) { pen = false; continue; }
        const float x = xOf ((int) i), y = yOf (t[i]);
        if (! pen) { path.startNewSubPath (x, y); pen = true; }
        else         path.lineTo (x, y);
    }
    g.setColour (cRaw);
    g.strokePath (path, juce::PathStrokeType (2.f));
}
