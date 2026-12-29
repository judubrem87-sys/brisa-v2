#include "PluginProcessor.h"
#include "PluginEditor.h"

BrisaProcessor::BrisaProcessor()
    : AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Out", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", layout()) {}

juce::AudioProcessorValueTreeState::ParameterLayout BrisaProcessor::layout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto add = [&l] (const char* id, const char* name, float lo, float hi, float def, float centre)
    {
        juce::NormalisableRange<float> r (lo, hi);
        if (centre > 0) r.setSkewForCentre (centre);
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, r, def));
    };
    add ("air",     "Brillo",    0, 100, 25, 0);
    add ("exciter", "Excitador", 0, 100, 0, 0);
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "k4", 1 }, "4K", false));
    return l;
}

bool BrisaProcessor::isBusesLayoutSupported (const BusesLayout& b) const
{
    auto out = b.getMainOutputChannelSet();
    return out == b.getMainInputChannelSet()
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void BrisaProcessor::prepareToPlay (double sr, int block)
{
    maxBlock = juce::jmax (1, block);
    const auto ch = (juce::uint32) juce::jmax (1, getTotalNumOutputChannels());
    os = std::make_unique<juce::dsp::Oversampling<float>> (ch, 2,
            juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
    os->initProcessing ((size_t) maxBlock);
    setLatencySamples (juce::roundToInt (os->getLatencyInSamples()));

    airHP.prepare ({ sr, (juce::uint32) maxBlock, ch });
    airHP.setType (juce::dsp::FirstOrderTPTFilterType::highpass);
    airHP.setCutoffFrequency (6000.0f);
    airHP.reset();
    for (auto* f : { &excIn, &excOut })
    {
        f->prepare ({ sr * 4, (juce::uint32) maxBlock * 4, ch });
        f->setType (juce::dsp::StateVariableTPTFilterType::highpass);
        f->reset();
    }
    excIn.setCutoffFrequency (2500.0f);
    excOut.setCutoffFrequency (4000.0f);
    excRelease = std::exp (-1.0f / (0.050f * (float) sr * 4));
    excEnv[0] = excEnv[1] = 0.0f;

    for (auto* f : { &k4Shelf, &k4Dc })
    {
        f->prepare ({ sr * 4, (juce::uint32) maxBlock * 4, ch });
        f->setType (juce::dsp::FirstOrderTPTFilterType::highpass);
        f->reset();
    }
    k4Shelf.setCutoffFrequency (10000.0f);
    k4Dc.setCutoffFrequency (20.0f);
    k4Mix.reset (sr * 4, 0.02);
    k4Mix.setCurrentAndTargetValue (apvts.getRawParameterValue ("k4")->load());

    airGain.reset (sr, 0.03);
    drive.reset (sr * 4, 0.03);
    airGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("air")->load() * 0.18f));
    drive.setCurrentAndTargetValue (apvts.getRawParameterValue ("exciter")->load() * 0.01f);
    attack  = std::exp (-1.0f / (0.002f * (float) sr));
    release = std::exp (-1.0f / (0.080f * (float) sr));
    env = 0.0f;
}

void BrisaProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    auto p = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };

    const float air = p ("air") * 0.01f;
    airGain.setTargetValue (juce::Decibels::decibelsToGain (air * 18.0f));
    drive.setTargetValue (p ("exciter") * 0.01f);

    k4Mix.setTargetValue (p ("k4"));

    // La compresion crece con la perilla y nunca quita mas del 60 % del realce
    const float threshold    = -24.0f - 6.0f * air;
    const float slope        = 1.0f - 1.0f / (1.0f + 2.0f * air);
    const float maxAllowedDb = 0.6f * 18.0f * air;
    const int ch = buffer.getNumChannels();
    float maxReduction = 0.0f;

    juce::dsp::AudioBlock<float> whole (buffer);
    for (size_t start = 0; start < whole.getNumSamples(); start += (size_t) maxBlock)
    {
        auto block = whole.getSubBlock (start, juce::jmin ((size_t) maxBlock, whole.getNumSamples() - start));

        // 1) Brillo + compresion dinamica solo en la banda realzada (estereo enlazado)
        for (size_t i = 0; i < block.getNumSamples(); ++i)
        {
            float high[2] {}, peak = 0.0f;
            const float g = airGain.getNextValue();
            for (int c = 0; c < ch; ++c)
            {
                high[c] = airHP.processSample (c, block.getSample (c, (int) i));
                peak = juce::jmax (peak, std::abs (high[c] * g));
            }
            const float coef = peak > env ? attack : release;
            env = peak + coef * (env - peak);

            const float over = juce::jmax (0.0f, juce::Decibels::gainToDecibels (env) - threshold);
            const float reduction = juce::jmin (over * slope, maxAllowedDb);
            maxReduction = juce::jmax (maxReduction, reduction);
            const float total = g * juce::Decibels::decibelsToGain (-reduction);

            for (int c = 0; c < ch; ++c)
                block.addSample (c, (int) i, high[c] * (total - 1.0f));
        }

        // 2) Excitador en paralelo, sobremuestreado 4x e independiente del nivel de entrada
        auto up = os->processSamplesUp (block);
        for (size_t i = 0; i < up.getNumSamples(); ++i)
        {
            const float amt = drive.getNextValue();
            const float k4 = k4Mix.getNextValue();
            for (int c = 0; c < ch; ++c)
            {
                const float x = up.getSample (c, (int) i);
                const float h = excIn.processSample (c, x);
                excEnv[c] = juce::jmax (std::abs (h), excEnv[c] * excRelease);
                const float n = h / (excEnv[c] + 1.0e-9f);
                const float shaped = 0.6f * (2.0f * n * n - 1.0f) + 0.6f * (4.0f * n * n * n - 3.0f * n); // 2o y 3er armonico
                const float wet = excOut.processSample (c, shaped * excEnv[c]);
                float out = x + amt * wet;

                // Modo 4K: +3 dB en agudos y saturacion suave (2o y 3er armonico) segun el nivel
                const float bright = out + 0.41f * k4Shelf.processSample (c, out);
                const float v = juce::jlimit (-1.2f, 1.2f, bright);
                const float colour = k4Dc.processSample (c, 0.15f * v * v - 0.10f * v * v * v);
                out += k4 * (bright + colour - out);
                up.setSample (c, (int) i, out);
            }
        }
        os->processSamplesDown (block);
    }
    reductionDb.store (maxReduction);

    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        float mono = 0.0f;
        for (int k = 0; k < ch; ++k)
            mono += buffer.getSample (k, i) / (float) ch;
        fifo[(size_t) fifoPos] = mono;
        if (++fifoPos == fftSize)
        {
            fifoPos = 0;
            if (! scopeReady.load (std::memory_order_acquire))
            {
                scopeBlock = fifo;
                scopeReady.store (true, std::memory_order_release);
            }
        }
    }
}

void BrisaProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void BrisaProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* BrisaProcessor::createEditor() { return new BrisaEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BrisaProcessor(); }
