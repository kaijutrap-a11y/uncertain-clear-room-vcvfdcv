#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "VoiceEngine.h"

// ─────────────────────────────────────────────────────────────────────────
//  UNCERTAIN VOICE — correcteur de justesse transparent
//  3 modes : TRANSPARENT (inaudible) / POP (legerement percu) / ROBOT
//  + PITCH et FORMANT, + panneau ADVANCED.
// ─────────────────────────────────────────────────────────────────────────
class UncertainVoiceProcessor : public juce::AudioProcessor
{
public:
    UncertainVoiceProcessor();
    ~UncertainVoiceProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    // ---- pour l'editeur ----
    static constexpr int kTrace = VoiceEngine::kTrace;
    void copyTrace (float* dst, int n) const { engine.copyTrace (dst, n); }
    KeyDetector::Key getDetectedKey() const  { return engine.getKey(); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout makeLayout();

    VoiceEngine engine;

    std::atomic<float>* pMode    = nullptr;
    std::atomic<float>* pForce   = nullptr;
    std::atomic<float>* pMix     = nullptr;
    std::atomic<float>* pPitch   = nullptr;
    std::atomic<float>* pFormant = nullptr;
    std::atomic<float>* pAdv     = nullptr;
    std::atomic<float>* pVib     = nullptr;
    std::atomic<float>* pJit     = nullptr;
    std::atomic<float>* pGlide   = nullptr;
    std::atomic<float>* pKey     = nullptr;
    std::atomic<float>* pScale   = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UncertainVoiceProcessor)
};
