#include "PluginEditor.h"

namespace
{
    const juce::Colour bg (0xff111318), panel (0xff1a1d24), accent (0xff4fd1c5),
                       dim (0xff6b7280), textCol (0xffe5e7eb);
    const char* noteNames[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
    const char* knobIds[]    = { "retune", "amount", "flex", "humanize", "vibrato", "vibrate", "formant", "transpose" };
    const char* knobLabels[] = { "RETUNE", "AMOUNT", "FLEX TUNE", "HUMANIZE", "VIBRATO", "VIB RATE", "FORMANT", "TRANSPOSE" };

    juce::String noteText (float midi)
    {
        if (midi < 0.f) return "--";
        const int n = (int) std::lround (midi);
        const int cents = (int) std::lround ((midi - (float) n) * 100.f);
        return juce::String (noteNames[((n % 12) + 12) % 12]) + juce::String (n / 12 - 1)
             + "  " + (cents >= 0 ? "+" : "") + juce::String (cents) + " ct";
    }
}

TuneforgeEditor::TuneforgeEditor (TuneforgeProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    keyBox.addItemList ({ "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" }, 1);
    scaleBox.addItemList (TuneforgeProcessor::scaleNames(), 1);
    addAndMakeVisible (keyBox);
    addAndMakeVisible (scaleBox);
    addAndMakeVisible (detectButton);
    addAndMakeVisible (applyButton);
    addAndMakeVisible (midiButton);

    detectButton.onClick = [this] { proc.engine.keyResetRequested = true; };
    applyButton.onClick  = [this] { if (keyEst.seconds >= kKeySeconds) proc.applyKey (keyEst.root, keyEst.minor); };

    auto& v = p.apvts;
    for (size_t i = 0; i < sliders.size(); ++i)
    {
        auto& s = sliders[i];
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 76, 18);
        s.setColour (juce::Slider::rotarySliderFillColourId, accent);
        s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (s);
        sliderAtts[i] = std::make_unique<SliderAtt> (v, knobIds[i], s);
    }
    keyAtt   = std::make_unique<ComboAtt>  (v, "key", keyBox);
    scaleAtt = std::make_unique<ComboAtt>  (v, "scale", scaleBox);
    midiAtt  = std::make_unique<ButtonAtt> (v, "midi", midiButton);

    inHist.fill (-1.f);
    outHist.fill (-1.f);
    setSize (820, 480);
    startTimerHz (30);
}

void TuneforgeEditor::timerCallback()
{
    const float out = proc.engine.displayOut.load();
    inHist[(size_t) histPos]  = proc.engine.displayIn.load();
    outHist[(size_t) histPos] = out;
    histPos = (histPos + 1) % kHist;
    if (out >= 0.f) viewCenter += (out - viewCenter) * 0.08f;

    float h[12];
    for (size_t i = 0; i < 12; ++i) h[i] = proc.engine.keyHist[i].load();
    keyEst = estimateKey (h);
    applyButton.setEnabled (keyEst.seconds >= kKeySeconds);
    repaint();
}

void TuneforgeEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    g.setColour (textCol);
    g.setFont (22.f);
    g.drawText ("TUNEFORGE", 16, 12, 200, 28, juce::Justification::centredLeft);

    g.setFont (15.f);
    g.setColour (dim);
    g.drawText ("IN  " + noteText (proc.engine.displayIn.load()), 420, 12, 180, 28, juce::Justification::centredRight);
    g.setColour (accent);
    g.drawText ("OUT  " + noteText (proc.engine.displayOut.load()), 610, 12, 194, 28, juce::Justification::centredRight);

    // Pitch graph with the active scale drawn as lines
    auto ga = graphArea.toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (ga, 8.f);
    const float range = 7.f;
    auto yFor = [&] (float midi) { return ga.getCentreY() - (midi - viewCenter) / range * ga.getHeight() * 0.5f; };
    const int key  = (int) proc.apvts.getRawParameterValue ("key")->load();
    const int mask = TuneforgeProcessor::scaleMask ((int) proc.apvts.getRawParameterValue ("scale")->load());

    g.setFont (11.f);
    for (int n = (int) std::floor (viewCenter - range); n <= (int) std::ceil (viewCenter + range); ++n)
    {
        const float y = yFor ((float) n);
        if (y < ga.getY() + 4.f || y > ga.getBottom() - 4.f) continue;
        const int pc = ((n % 12) + 12) % 12;
        const bool inScale = (mask >> ((pc - key + 12) % 12)) & 1;
        g.setColour (juce::Colours::white.withAlpha (inScale ? 0.16f : 0.04f));
        g.drawHorizontalLine ((int) y, ga.getX() + 36.f, ga.getRight() - 8.f);
        if (inScale)
        {
            g.setColour (dim);
            g.drawText (juce::String (noteNames[pc]) + juce::String (n / 12 - 1),
                        (int) ga.getX() + 6, (int) y - 7, 30, 14, juce::Justification::centredLeft);
        }
    }

    auto drawTrace = [&] (const std::array<float, kHist>& h, juce::Colour c, float thickness)
    {
        juce::Path path;
        bool penDown = false;
        for (int i = 0; i < kHist; ++i)
        {
            const float v = h[(size_t) ((histPos + i) % kHist)];
            if (v < 0.f) { penDown = false; continue; }
            const float x = ga.getX() + 36.f + (ga.getWidth() - 44.f) * (float) i / (float) (kHist - 1);
            const float y = juce::jlimit (ga.getY(), ga.getBottom(), yFor (v));
            if (penDown) path.lineTo (x, y); else { path.startNewSubPath (x, y); penDown = true; }
        }
        g.setColour (c);
        g.strokePath (path, juce::PathStrokeType (thickness));
    };
    drawTrace (inHist, dim, 1.5f);
    drawTrace (outHist, accent, 2.2f);

    // Labels
    g.setColour (dim);
    g.setFont (12.f);
    g.drawText ("KEY",          keyBox.getX(),       keyBox.getY() - 17, 100, 14, juce::Justification::left);
    g.drawText ("SCALE",        scaleBox.getX(),     scaleBox.getY() - 17, 100, 14, juce::Justification::left);
    g.drawText ("KEY DETECTOR", detectButton.getX(), detectButton.getY() - 17, 200, 14, juce::Justification::left);
    for (size_t i = 0; i < sliders.size(); ++i)
        g.drawText (knobLabels[i], sliders[i].getX(), sliders[i].getY() - 17, sliders[i].getWidth(), 14, juce::Justification::centred);

    // Detected key
    juce::String keyText;
    if (keyEst.seconds < kKeySeconds)
        keyText = "Listening... " + juce::String ((int) (100.f * keyEst.seconds / kKeySeconds)) + "%";
    else
        keyText = juce::String (noteNames[keyEst.root]) + (keyEst.minor ? " minor" : " major")
                + "  (" + juce::String ((int) std::lround (keyEst.confidence * 100.f)) + "%)";
    g.setColour (keyEst.seconds < kKeySeconds ? dim : accent);
    g.setFont (14.f);
    g.drawText (keyText, keyTextArea, juce::Justification::centred);
}

void TuneforgeEditor::resized()
{
    auto r = getLocalBounds().reduced (16);
    r.removeFromTop (40);
    graphArea = r.removeFromTop (200);
    r.removeFromTop (30);

    auto row = r.removeFromTop (26);
    keyBox.setBounds (row.removeFromLeft (80));        row.removeFromLeft (10);
    scaleBox.setBounds (row.removeFromLeft (170));     row.removeFromLeft (20);
    detectButton.setBounds (row.removeFromLeft (100)); row.removeFromLeft (6);
    keyTextArea = row.removeFromLeft (170);            row.removeFromLeft (6);
    applyButton.setBounds (row.removeFromLeft (80));   row.removeFromLeft (16);
    midiButton.setBounds (row);

    r.removeFromTop (32);
    const int w = r.getWidth() / (int) sliders.size();
    for (auto& s : sliders) s.setBounds (r.removeFromLeft (w).reduced (4, 0));
}
