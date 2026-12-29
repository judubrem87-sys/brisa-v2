#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

class BrisaProcessor : public juce::AudioProcessor
{
public:
    BrisaProcessor();
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Brisa"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float> reductionDb { 0.0f };

    // Datos para el visor de espectro (se llenan en audio, se leen en la interfaz)
    static constexpr int fftOrder = 11, fftSize = 1 << fftOrder;
    std::array<float, fftSize> scopeBlock {};
    std::atomic<bool> scopeReady { false };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    juce::dsp::FirstOrderTPTFilter<float> airHP, k4Shelf, k4Dc;
    juce::dsp::StateVariableTPTFilter<float> excIn, excOut;
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    juce::SmoothedValue<float> airGain, drive, k4Mix;
    float env = 0.0f, excEnv[2] {}, excRelease = 0.0f, attack = 0.0f, release = 0.0f;
    int maxBlock = 512, fifoPos = 0;
    std::array<float, fftSize> fifo {};
};
