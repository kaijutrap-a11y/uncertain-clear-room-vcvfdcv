#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

class UncertainVoiceEditor : public juce::AudioProcessorEditor,
                             private juce::Timer
{
public:
    explicit UncertainVoiceEditor (UncertainVoiceProcessor&);
    ~UncertainVoiceEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override { repaint(); }
    void drawTrace (juce::Graphics&, juce::Rectangle<float>);
    void applyAdvancedVisibility();
    void syncModeButtons();

    UncertainVoiceProcessor& proc;

    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    juce::TextButton mTransparent { "TRANSPARENT" }, mPop { "POP" }, mRobot { "ROBOT" };
    juce::Slider pitch  { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
    juce::Slider formant{ juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
    juce::Slider force, mix, vibrato, jitter, glide;
    juce::ComboBox keyBox, scaleBox;
    juce::ToggleButton advBtn { "ADVANCED" };

    juce::Label title, hint, keyLabel, keySub, modeDesc, advTitle;
    juce::Label lPitch, lFormant, lForce, lMix, lVib, lJit, lGlide, lKey, lScale;

    std::unique_ptr<SA> aPitch, aFormant, aForce, aMix, aVib, aJit, aGlide;
    std::unique_ptr<BA> aAdv;
    std::unique_ptr<CA> aKey, aScale;

    static constexpr int kW = 440;
    static constexpr int kHsimple = 520;
    static constexpr int kHadv    = 790;

    const juce::Colour cBg   { 0xff0A0B10 };
    const juce::Colour cPan  { 0xff131521 };
    const juce::Colour cPan2 { 0xff0F1119 };
    const juce::Colour cLine { 0xff232637 };
    const juce::Colour cText { 0xffEDEEF4 };
    const juce::Colour cDim  { 0xff8A8FA3 };
    const juce::Colour cRaw  { 0xffFFB454 };
    const juce::Colour cCta  { 0xffB98CFF };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UncertainVoiceEditor)
};
