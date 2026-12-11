#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

class TuneforgeEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TuneforgeEditor (TuneforgeProcessor&);
    ~TuneforgeEditor() override { stopTimer(); }
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;
    static constexpr int kHist = 150;          // 5 s of pitch history at 30 fps
    static constexpr float kKeySeconds = 6.f;  // singing needed before trusting the key

    TuneforgeProcessor& proc;
    juce::ComboBox keyBox, scaleBox;
    juce::TextButton detectButton { "Listen again" }, applyButton { "Use key" };
    juce::ToggleButton midiButton { "MIDI sets notes" };
    std::array<juce::Slider, 8> sliders;
    std::array<std::unique_ptr<SliderAtt>, 8> sliderAtts;
    std::unique_ptr<ComboAtt> keyAtt, scaleAtt;
    std::unique_ptr<ButtonAtt> midiAtt;

    KeyEstimate keyEst;
    std::array<float, kHist> inHist {}, outHist {};
    int histPos = 0;
    float viewCenter = 60.f;
    juce::Rectangle<int> graphArea, keyTextArea;
};
