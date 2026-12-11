#include "PluginProcessor.h"
#include "PluginEditor.h"

TuneforgeProcessor::TuneforgeProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    pKey       = apvts.getRawParameterValue ("key");
    pScale     = apvts.getRawParameterValue ("scale");
    pRetune    = apvts.getRawParameterValue ("retune");
    pAmount    = apvts.getRawParameterValue ("amount");
    pFlex      = apvts.getRawParameterValue ("flex");
    pHumanize  = apvts.getRawParameterValue ("humanize");
    pVibrato   = apvts.getRawParameterValue ("vibrato");
    pVibRate   = apvts.getRawParameterValue ("vibrate");
    pFormant   = apvts.getRawParameterValue ("formant");
    pTranspose = apvts.getRawParameterValue ("transpose");
    pMidi      = apvts.getRawParameterValue ("midi");
}

juce::StringArray TuneforgeProcessor::scaleNames()
{
    return { "Chromatic", "Major", "Natural Minor", "Harmonic Minor", "Dorian", "Phrygian",
             "Lydian", "Mixolydian", "Major Pentatonic", "Minor Pentatonic", "Blues" };
}

int TuneforgeProcessor::scaleMask (int index)
{
    static const std::array<int, 11> masks = []
    {
        const std::vector<std::vector<int>> degrees {
            { 0,1,2,3,4,5,6,7,8,9,10,11 }, { 0,2,4,5,7,9,11 }, { 0,2,3,5,7,8,10 },
            { 0,2,3,5,7,8,11 }, { 0,2,3,5,7,9,10 }, { 0,1,3,5,7,8,10 }, { 0,2,4,6,7,9,11 },
            { 0,2,4,5,7,9,10 }, { 0,2,4,7,9 }, { 0,3,5,7,10 }, { 0,3,5,6,7,10 } };
        std::array<int, 11> m {};
        for (size_t i = 0; i < m.size(); ++i) for (int d : degrees[i]) m[i] |= 1 << d;
        return m;
    }();
    return masks[(size_t) juce::jlimit (0, (int) masks.size() - 1, index)];
}

juce::AudioProcessorValueTreeState::ParameterLayout TuneforgeProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "key", 1 }, "Key",
        StringArray { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" }, 0));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "scale", 1 }, "Scale", scaleNames(), 0));
    auto addFloat = [&p] (const char* id, const char* name, float lo, float hi, float step, float def,
                          const char* unit, float skew = 1.f)
    {
        const int decimals = step < 1.f ? 1 : 0;
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name,
            NormalisableRange<float> (lo, hi, step, skew), def,
            AudioParameterFloatAttributes().withStringFromValueFunction (
                [unit, decimals] (float v, int) { return String (v, decimals) + " " + unit; })));
    };
    addFloat ("retune",   "Retune Speed",  0.f, 400.f, 1.f, 20.f, "ms", 0.4f);
    addFloat ("amount",   "Amount",        0.f, 100.f, 1.f, 100.f, "%");
    addFloat ("flex",     "Flex Tune",     0.f, 100.f, 1.f, 0.f, "%");
    addFloat ("humanize", "Humanize",      0.f, 100.f, 1.f, 0.f, "%");
    addFloat ("vibrato",  "Vibrato Depth", 0.f, 60.f,  1.f, 0.f, "ct");
    addFloat ("vibrate",  "Vibrato Rate",  3.f, 8.f,   0.1f, 5.5f, "Hz");
    addFloat ("formant",  "Formant",       -4.f, 4.f,  0.1f, 0.f, "st");
    p.push_back (std::make_unique<AudioParameterInt>  (ParameterID { "transpose", 1 }, "Transpose", -12, 12, 0));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "midi", 1 }, "MIDI Target", false));
    return { p.begin(), p.end() };
}

void TuneforgeProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
    heldNotes.fill (0);
    setLatencySamples (engine.latencySamples());
}

bool TuneforgeProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return layouts.getMainInputChannelSet() == out
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void TuneforgeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        if (msg.isNoteOn())       ++heldNotes[(size_t) msg.getNoteNumber()];
        else if (msg.isNoteOff()) heldNotes[(size_t) msg.getNoteNumber()] = std::max (0, heldNotes[(size_t) msg.getNoteNumber()] - 1);
        else if (msg.isAllNotesOff() || msg.isAllSoundOff()) heldNotes.fill (0);
    }

    AutoTuneEngine::Settings s;
    s.key       = (int) pKey->load();
    s.scaleMask = scaleMask ((int) pScale->load());
    s.retuneMs  = pRetune->load();
    s.amount       = pAmount->load() * 0.01f;
    s.flex         = pFlex->load() * 0.01f;
    s.humanize     = pHumanize->load() * 0.01f;
    s.vibratoCents = pVibrato->load();
    s.vibratoRate  = pVibRate->load();
    s.formant      = pFormant->load();
    s.transpose = pTranspose->load();
    s.midiMode  = pMidi->load() > 0.5f;
    for (int n = 0; n < 128; ++n) if (heldNotes[(size_t) n] > 0) s.midiMask |= 1 << (n % 12);

    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    engine.process (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), buffer.getNumSamples(), s);
}

void TuneforgeProcessor::applyKey (int root, bool minor)
{
    auto set = [this] (const char* id, float value)
    {
        if (auto* param = apvts.getParameter (id))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 (value));
            param->endChangeGesture();
        }
    };
    set ("key", (float) root);
    set ("scale", minor ? 2.f : 1.f);   // Natural Minor / Major
}

juce::AudioProcessorEditor* TuneforgeProcessor::createEditor() { return new TuneforgeEditor (*this); }

void TuneforgeProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void TuneforgeProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TuneforgeProcessor(); }
