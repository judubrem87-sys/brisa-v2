#include "PluginEditor.h"

namespace
{
    const juce::Colour white (0xfff7faf8), green (0xff17b866), black (0xff0b0f0d);
}

void BrisaLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                  float start, float end, juce::Slider& s)
{
    const auto centre = juce::Rectangle<int> (x, y, w, h).toFloat().getCentre();
    const float r = (float) juce::jmin (w, h) * 0.5f - 6.0f;
    const float angle = start + pos * (end - start);

    auto arc = [&] (float to)
    {
        juce::Path p;
        p.addCentredArc (centre.x, centre.y, r, r, 0, start, to, true);
        return p;
    };
    const juce::PathStrokeType thin (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    g.setColour (black.withAlpha (0.10f));
    g.strokePath (arc (end), thin);
    if (pos > 0)
    {
        g.setColour (green.withAlpha (0.22f));
        g.strokePath (arc (angle), juce::PathStrokeType (12.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (green);
        g.strokePath (arc (angle), thin);
    }

    const float body = r - 12.0f;
    const auto circle = juce::Rectangle<float> (body * 2, body * 2).withCentre (centre);
    juce::Path disc;
    disc.addEllipse (circle);
    juce::DropShadow (black.withAlpha (0.28f), 16, { 0, 6 }).drawForPath (g, disc);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white, centre.x, circle.getY(),
                                             juce::Colour (0xffdfe8e3), centre.x, circle.getBottom(), false));
    g.fillPath (disc);

    g.setColour (black);
    g.drawLine ({ centre.getPointOnCircumference (body - 16.0f, angle),
                  centre.getPointOnCircumference (body - 5.0f, angle) }, 4.0f);
    g.setFont (juce::Font (juce::FontOptions (30.0f)));
    g.drawText (juce::String (juce::roundToInt (s.getValue())),
                juce::Rectangle<float> (90, 36).withCentre (centre), juce::Justification::centred);
}

BrisaEditor::BrisaEditor (BrisaProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      airLink (p.apvts, "air", air), excLink (p.apvts, "exciter", exciter),
      k4Link (p.apvts, "k4", k4)
{
    for (auto* s : { &air, &exciter })
    {
        s->setSliderStyle (juce::Slider::RotaryVerticalDrag);
        s->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s->setLookAndFeel (&look);
        addAndMakeVisible (s);
    }
    air.setDoubleClickReturnValue (true, 25.0);
    exciter.setDoubleClickReturnValue (true, 0.0);
    k4.setClickingTogglesState (true);
    k4.setColour (juce::TextButton::buttonColourId, white);
    k4.setColour (juce::TextButton::buttonOnColourId, green);
    k4.setColour (juce::TextButton::textColourOffId, black);
    k4.setColour (juce::TextButton::textColourOnId, black);
    addAndMakeVisible (k4);
    setSize (780, 420);
    startTimerHz (30);
}

BrisaEditor::~BrisaEditor()
{
    air.setLookAndFeel (nullptr);
    exciter.setLookAndFeel (nullptr);
}

void BrisaEditor::resized()
{
    k4.setBounds (470, 16, 70, 32);
    air.setBounds (580, 56, 160, 160);
    exciter.setBounds (580, 232, 160, 160);
}

void BrisaEditor::timerCallback()
{
    shownReduction += 0.35f * (proc.reductionDb.load() - shownReduction);

    std::array<float, 256> next {};
    if (proc.scopeReady.load (std::memory_order_acquire))
    {
        fftData.fill (0.0f);
        std::copy (proc.scopeBlock.begin(), proc.scopeBlock.end(), fftData.begin());
        proc.scopeReady.store (false, std::memory_order_release);
        window.multiplyWithWindowingTable (fftData.data(), (size_t) BrisaProcessor::fftSize);
        fft.performFrequencyOnlyForwardTransform (fftData.data());

        const float binHz = (float) proc.getSampleRate() / (float) BrisaProcessor::fftSize;
        for (size_t i = 0; i < next.size(); ++i)
        {
            const float hz = 20.0f * std::pow (1000.0f, (float) i / 255.0f);
            const float bin = juce::jlimit (0.0f, (float) BrisaProcessor::fftSize / 2 - 2, hz / binHz);
            const int k = (int) bin;
            const float mag = juce::jmap (bin - (float) k, fftData[(size_t) k], fftData[(size_t) k + 1])
                              / (float) (BrisaProcessor::fftSize / 2);
            next[i] = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (mag) + 90.0f) / 90.0f);
        }
    }
    for (size_t i = 0; i < next.size(); ++i)   // sube rapido, cae lento
        spectrum[i] = juce::jmax (next[i], spectrum[i] * 0.90f);

    repaint (20, 72, 520, 328);
}

void BrisaEditor::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (juce::Colours::white, 0, 0,
                                             juce::Colour (0xffe6eee9), 0, (float) getHeight(), false));
    g.fillAll();
    g.setColour (black);
    g.setFont (juce::Font (juce::FontOptions (26.0f)).withExtraKerningFactor (0.45f));
    g.drawText ("BRISA", 24, 14, 220, 36, juce::Justification::centredLeft);

    const juce::Rectangle<float> card (20, 72, 520, 328), plot (36, 88, 488, 260);
    g.setGradientFill (juce::ColourGradient (black, 0, card.getY(), juce::Colour (0xff10231a), 0, card.getBottom(), false));
    g.fillRoundedRectangle (card, 18.0f);

    g.setFont (juce::Font (juce::FontOptions (11.0f)));
    const std::pair<float, const char*> marks[] { { 100.0f, "100" }, { 1000.0f, "1k" }, { 10000.0f, "10k" } };
    for (auto& m : marks)
    {
        const float x = plot.getX() + plot.getWidth() * std::log (m.first / 20.0f) / std::log (1000.0f);
        g.setColour (white.withAlpha (0.10f));
        g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
        g.setColour (white.withAlpha (0.5f));
        g.drawText (m.second, (int) x - 20, (int) plot.getBottom() + 2, 40, 14, juce::Justification::centred);
    }

    juce::Path line;
    for (size_t i = 0; i < spectrum.size(); ++i)
    {
        const juce::Point<float> p (plot.getX() + plot.getWidth() * (float) i / 255.0f,
                                    plot.getBottom() - spectrum[i] * plot.getHeight());
        if (i == 0) line.startNewSubPath (p); else line.lineTo (p);
    }
    auto fill = line;
    fill.lineTo (plot.getBottomRight());
    fill.lineTo (plot.getBottomLeft());
    fill.closeSubPath();
    g.setGradientFill (juce::ColourGradient (green.withAlpha (0.55f), 0, plot.getY(),
                                             green.withAlpha (0.04f), 0, plot.getBottom(), false));
    g.fillPath (fill);
    g.setColour (green.brighter (0.4f));
    g.strokePath (line, juce::PathStrokeType (1.6f));

    // Medidor de reduccion de ganancia
    g.setColour (white.withAlpha (0.6f));
    g.drawText ("GR", 36, 374, 24, 14, juce::Justification::centredLeft);
    g.setColour (white.withAlpha (0.12f));
    g.fillRoundedRectangle (64.0f, 378.0f, 460.0f, 5.0f, 2.5f);
    g.setColour (green);
    g.fillRoundedRectangle (64.0f, 378.0f, 460.0f * juce::jlimit (0.0f, 1.0f, shownReduction / 12.0f), 5.0f, 2.5f);

    g.setColour (black);
    g.setFont (juce::Font (juce::FontOptions (12.0f)).withExtraKerningFactor (0.15f));
    g.drawText ("BRILLO + COMP", 560, 208, 200, 18, juce::Justification::centred);
    g.drawText ("EXCITADOR", 560, 384, 200, 18, juce::Justification::centred);
}
