#pragma once
#include "PluginProcessor.h"

struct BrisaLook : juce::LookAndFeel_V4
{
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
};

class BrisaEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit BrisaEditor (BrisaProcessor&);
    ~BrisaEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    BrisaProcessor& proc;
    BrisaLook look;
    juce::Slider air, exciter;
    juce::TextButton k4 { "4K" };
    juce::AudioProcessorValueTreeState::SliderAttachment airLink, excLink;
    juce::AudioProcessorValueTreeState::ButtonAttachment k4Link;
    float shownReduction = 0;

    juce::dsp::FFT fft { BrisaProcessor::fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) BrisaProcessor::fftSize,
                                                 juce::dsp::WindowingFunction<float>::hann };
    std::array<float, BrisaProcessor::fftSize * 2> fftData {};
    std::array<float, 256> spectrum {};   // 0..1, escala logaritmica 20 Hz - 20 kHz
};
