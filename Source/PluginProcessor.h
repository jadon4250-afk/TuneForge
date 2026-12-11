#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "DSP/AutoTuneEngine.h"
#include "DSP/KeyDetector.h"

class TuneforgeProcessor : public juce::AudioProcessor
{
public:
    TuneforgeProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                      { return true; }
    const juce::String getName() const override          { return "Tuneforge"; }
    bool acceptsMidi() const override                    { return true; }
    bool producesMidi() const override                   { return false; }
    double getTailLengthSeconds() const override         { return 0.0; }
    int getNumPrograms() override                        { return 1; }
    int getCurrentProgram() override                     { return 0; }
    void setCurrentProgram (int) override                {}
    const juce::String getProgramName (int) override     { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::StringArray scaleNames();
    static int scaleMask (int index);
    void applyKey (int root, bool minor);   // message thread only

    juce::AudioProcessorValueTreeState apvts;
    AutoTuneEngine engine;   // editor reads engine.displayIn / displayOut

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    std::array<int, 128> heldNotes {};
    std::atomic<float> *pKey, *pScale, *pRetune, *pAmount, *pFlex, *pHumanize, *pVibrato, *pVibRate, *pFormant, *pTranspose, *pMidi;
};
