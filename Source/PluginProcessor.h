#pragma once
#include <JuceHeader.h>
#include "TalkboxEngine.h"
#include "Presets.h"

class TalkboxProcessor : public juce::AudioProcessor
{
public:
    TalkboxProcessor();
    ~TalkboxProcessor() override = default;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Vocal Talkbox"; }

    bool acceptsMidi()  const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return (int) kFactoryPresets.size(); }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int i) override { return kFactoryPresets[(size_t) i].name; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    std::atomic<float> inMeter { 0 }, outMeter { 0 };
    std::array<std::atomic<float>, 64> visEnv {};

private:
    std::array<TalkboxChannel, 2> engines;
    juce::dsp::Oversampling<float> oversampler {
        2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR };

    juce::AudioBuffer<float> dryBuf;
    int currentProgram = 0;
    double sampleRate = 48000.0;

    TalkboxChannel::Params readParams (int ch);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TalkboxProcessor)
};
