#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

static juce::NormalisableRange<float> pct()  { return { 0.0f, 100.0f, 1.0f }; }
static juce::NormalisableRange<float> semi() { return { -12.0f, 12.0f, 0.1f }; }

APVTS::ParameterLayout UncertainVoiceProcessor::makeLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;

    p.push_back (std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { "mode", 1 }, "Mode",
        juce::StringArray { "TRANSPARENT", "POP", "ROBOT" }, 0));

    p.push_back (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "force", 1 }, "Force", pct(), 100.0f));

    p.push_back (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "mix", 1 }, "Mix", pct(), 100.0f));

    p.push_back (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "pitch", 1 }, "Pitch", semi(), 0.0f));

    p.push_back (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "formant", 1 }, "Formant", semi(), 0.0f));

    p.push_back (std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { "advanced", 1 }, "Advanced", false));

    p.push_back (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "vibrato", 1 }, "Vibrato", pct(), 100.0f));

    p.push_back (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "jitter", 1 }, "Jitter", pct(), 35.0f));

    p.push_back (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "glide", 1 }, "Glide", pct(), 55.0f));

    p.push_back (std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { "key", 1 }, "Tonalite",
        juce::StringArray { "AUTO", "Do", "Do#", "Re", "Re#", "Mi", "Fa",
                            "Fa#", "Sol", "Sol#", "La", "La#", "Si" }, 0));

    p.push_back (std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { "scale", 1 }, "Gamme",
        juce::StringArray { "AUTO", "Majeur", "Mineur", "Chromatique" }, 0));

    return { p.begin(), p.end() };
}

UncertainVoiceProcessor::UncertainVoiceProcessor()
    : AudioProcessor (BusesProperties()
        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", makeLayout())
{
    pMode    = apvts.getRawParameterValue ("mode");
    pForce   = apvts.getRawParameterValue ("force");
    pMix     = apvts.getRawParameterValue ("mix");
    pPitch   = apvts.getRawParameterValue ("pitch");
    pFormant = apvts.getRawParameterValue ("formant");
    pAdv     = apvts.getRawParameterValue ("advanced");
    pVib     = apvts.getRawParameterValue ("vibrato");
    pJit     = apvts.getRawParameterValue ("jitter");
    pGlide   = apvts.getRawParameterValue ("glide");
    pKey     = apvts.getRawParameterValue ("key");
    pScale   = apvts.getRawParameterValue ("scale");
}

void UncertainVoiceProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate, getTotalNumInputChannels());
    // Traitement en differe : on declare la latence, l'hote la compense.
    setLatencySamples (engine.getLatencySamples());
}

bool UncertainVoiceProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void UncertainVoiceProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numCh = juce::jmin (buffer.getNumChannels(), 2);
    if (numCh <= 0) return;

    VoiceEngine::Params p;
    p.mode     = juce::jlimit (0, 2, (int) pMode->load());
    p.force    = pForce->load();
    p.mix      = pMix->load();
    p.pitch    = pPitch->load();
    p.formant  = pFormant->load();
    p.advanced = pAdv->load() > 0.5f;
    p.vibrato  = pVib->load();
    p.jitter   = pJit->load();
    p.glide    = pGlide->load();

    const int keyIdx   = (int) pKey->load();     // 0 = AUTO, 1..12 = Do..Si
    const int scaleIdx = (int) pScale->load();   // 0 = AUTO, 1 = maj, 2 = min, 3 = chrom
    p.keyRoot   = (keyIdx   > 0) ? (keyIdx - 1) : -1;
    p.scaleMode = (scaleIdx > 0) ? (scaleIdx - 1) : -1;

    float* ch[2] = { buffer.getWritePointer (0),
                     numCh > 1 ? buffer.getWritePointer (1) : nullptr };

    engine.process (ch, numCh, buffer.getNumSamples(), p);

    for (int c = numCh; c < buffer.getNumChannels(); ++c)
        buffer.clear (c, 0, buffer.getNumSamples());
}

void UncertainVoiceProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void UncertainVoiceProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* UncertainVoiceProcessor::createEditor()
{
    return new UncertainVoiceEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new UncertainVoiceProcessor();
}
