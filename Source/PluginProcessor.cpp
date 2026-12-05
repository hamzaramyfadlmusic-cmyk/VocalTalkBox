#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout TalkboxProcessor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    auto pct  = juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f);
    auto freq = juce::NormalisableRange<float>(40.0f, 800.0f, 0.1f, 0.4f);
    auto gain = juce::NormalisableRange<float>(-24.0f, 12.0f, 0.1f);
    auto form = juce::NormalisableRange<float>(0.5f, 2.0f, 0.001f);

    p.push_back(std::make_unique<juce::AudioParameterFloat>("mix",        "Mix",           pct,  0.9f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("intensity",  "Intensity",     pct,  0.85f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("formant",    "Formant Shift", form, 1.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("carrier",    "Carrier Freq",  freq, 110.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("pitchtrk",   "Pitch Track",   pct,  0.75f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("vowel",      "Vowel Morph",   pct,  0.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("resonance",  "Resonance",     pct,  0.35f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("brightness", "Brightness",    pct,  0.55f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("saturation", "Saturation",    pct,  0.15f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("outgain",    "Output Gain",   gain, 0.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("noisered",   "Noise Reduce",  pct,  0.2f));
    p.push_back(std::make_unique<juce::AudioParameterInt>  ("waveform",   "Waveform",      0, 3,  0));
    p.push_back(std::make_unique<juce::AudioParameterBool> ("stereo",     "Stereo",        true));
    p.push_back(std::make_unique<juce::AudioParameterBool> ("oversample", "Oversample",    false));
    return { p.begin(), p.end() };
}

TalkboxProcessor::TalkboxProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{}

bool TalkboxProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    if (l.getMainOutputChannelSet() != juce::AudioChannelSet::mono() &&
        l.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    return l.getMainInputChannelSet() == l.getMainOutputChannelSet();
}

void TalkboxProcessor::prepareToPlay (double sr, int block)
{
    sampleRate = sr;
    oversampler.initProcessing ((size_t) block);
    oversampler.reset();

    for (auto& e : engines) e.prepare (sr);

    dryBuf.setSize (2, block + 32);
    setLatencySamples (engines[0].getLatency());
}

TalkboxChannel::Params TalkboxProcessor::readParams (int ch)
{
    TalkboxChannel::Params p;
    p.intensity  = apvts.getRawParameterValue ("intensity") ->load();
    p.formant    = apvts.getRawParameterValue ("formant")   ->load();
    p.carrier    = apvts.getRawParameterValue ("carrier")   ->load();
    p.pitchTrk   = apvts.getRawParameterValue ("pitchtrk")  ->load();
    p.vowel      = apvts.getRawParameterValue ("vowel")     ->load();
    p.resonance  = apvts.getRawParameterValue ("resonance") ->load();
    p.brightness = apvts.getRawParameterValue ("brightness")->load();
    p.noiseRed   = apvts.getRawParameterValue ("noisered")  ->load();
    p.waveform   = (int) apvts.getRawParameterValue ("waveform")->load();
    p.detune     = (ch == 0) ? -4.0f : 4.0f;
    return p;
}

void TalkboxProcessor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDeNorm;

    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    const int N      = buf.getNumSamples();
    const bool stereoMode = (bool) apvts.getRawParameterValue ("stereo")    ->load();
    const bool doOS       = (bool) apvts.getRawParameterValue ("oversample")->load();

    for (int ch = numIn; ch < numOut; ++ch) buf.clear (ch, 0, N);

    dryBuf.setSize (numIn, N, false, false, true);
    for (int ch = 0; ch < numIn; ++ch)
        dryBuf.copyFrom (ch, 0, buf, ch, 0, N);

    float inPeak = 0.0f;
    for (int ch = 0; ch < numIn; ++ch)
        inPeak = juce::jmax (inPeak, buf.getMagnitude (ch, 0, N));
    inMeter.store (inPeak, std::memory_order_relaxed);

    if (doOS)
    {
        juce::dsp::AudioBlock<float> block (buf);
        auto subBlock = block.getSubsetChannelBlock (0, (size_t) numIn);
        auto osBlock  = oversampler.processSamplesUp (subBlock);

        const int osN = (int) osBlock.getNumSamples();
        auto p0 = readParams (0);
        auto p1 = readParams (stereoMode ? 1 : 0);
        engines[0].process (osBlock.getChannelPointer (0), osN, p0);
        if (numIn > 1)
            engines[1].process (osBlock.getChannelPointer (1), osN, p1);

        oversampler.processSamplesDown (subBlock);
    }
    else
    {
        for (int ch = 0; ch < numIn; ++ch)
        {
            auto p = readParams (stereoMode ? ch : 0);
            engines[ch].process (buf.getWritePointer (ch), N, p);
        }
    }

    const float sat = apvts.getRawParameterValue ("saturation")->load();
    if (sat > 0.001f)
    {
        const float drive = 1.0f + sat * 4.0f;
        const float comp  = 1.0f / std::tanh (drive);
        for (int ch = 0; ch < numOut; ++ch)
        {
            float* p = buf.getWritePointer (ch);
            for (int i = 0; i < N; ++i)
                p[i] = std::tanh (p[i] * drive) * comp;
        }
    }

    const float wet = apvts.getRawParameterValue ("mix")->load();
    const float dry = 1.0f - wet;
    for (int ch = 0; ch < numOut; ++ch)
    {
        float*       w = buf    .getWritePointer (ch);
        const float* d = dryBuf .getReadPointer  (juce::jmin (ch, dryBuf.getNumChannels()-1));
        for (int i = 0; i < N; ++i)
            w[i] = w[i] * wet + d[i] * dry;
    }

    const float gainDb  = apvts.getRawParameterValue ("outgain")->load();
    const float gainLin = juce::Decibels::decibelsToGain (gainDb);
    buf.applyGain (gainLin);

    float outPeak = 0.0f;
    for (int ch = 0; ch < numOut; ++ch)
        outPeak = juce::jmax (outPeak, buf.getMagnitude (ch, 0, N));
    outMeter.store (outPeak, std::memory_order_relaxed);

    const float* env = engines[0].envelope();
    const int   esz  = engines[0].envelopeSize();
    const int   vsz  = (int) visEnv.size();
    for (int b = 0; b < vsz; ++b)
    {
        int src = (int)((float) b / vsz * esz);
        visEnv[(size_t)b].store (env[src], std::memory_order_relaxed);
    }
}

juce::AudioProcessorEditor* TalkboxProcessor::createEditor()
{
    return new TalkboxEditor (*this);
}

void TalkboxProcessor::setCurrentProgram (int idx)
{
    if (idx < 0 || idx >= (int) kFactoryPresets.size()) return;
    currentProgram = idx;
    const auto& pr = kFactoryPresets[(size_t) idx];
    auto set = [&](const char* id, float v){
        if (auto* p = apvts.getParameter(id)) p->setValueNotifyingHost (p->convertTo0to1(v));
    };
    set ("mix",        pr.mix);
    set ("intensity",  pr.intensity);
    set ("formant",    pr.formant);
    set ("carrier",    pr.carrier);
    set ("pitchtrk",   pr.pitchTrk);
    set ("vowel",      pr.vowel);
    set ("resonance",  pr.resonance);
    set ("brightness", pr.brightness);
    set ("saturation", pr.saturation);
    set ("outgain",    pr.outGain);
    set ("noisered",   pr.noiseRed);
    if (auto* p = dynamic_cast<juce::AudioParameterInt*>(apvts.getParameter("waveform")))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) pr.waveform));
    if (auto* p = dynamic_cast<juce::AudioParameterBool*>(apvts.getParameter("stereo")))
        p->setValueNotifyingHost (pr.stereo ? 1.0f : 0.0f);
}

void TalkboxProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("currentProgram", currentProgram, nullptr);
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, dest);
}

void TalkboxProcessor::setStateInformation (const void* data, int size)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, size));
    if (!xml) return;
    auto state = juce::ValueTree::fromXml (*xml);
    apvts.replaceState (state);
    currentProgram = state.getProperty ("currentProgram", 0);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new TalkboxProcessor();
}
