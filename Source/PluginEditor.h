#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

class LabelledKnob : public juce::Component
{
public:
    LabelledKnob (const juce::String& label,
                  const juce::String& paramId,
                  juce::AudioProcessorValueTreeState& apvts)
        : labelText (label)
    {
        knob.setSliderStyle (juce::Slider::RotaryVerticalDrag);
        knob.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 56, 16);
        knob.setColour (juce::Slider::rotarySliderFillColourId,    juce::Colour (0xFF9955FF));
        knob.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xFF33BBFF));
        knob.setColour (juce::Slider::thumbColourId,               juce::Colours::white);
        knob.setColour (juce::Slider::textBoxTextColourId,         juce::Colour (0xFFCCDDFF));
        knob.setColour (juce::Slider::textBoxOutlineColourId,      juce::Colours::transparentBlack);
        addAndMakeVisible (knob);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>
                         (apvts, paramId, knob);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        knob.setBounds (r.removeFromTop (r.getHeight() - 18));
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (juce::Colour (0xFF99AACC));
        g.setFont (11.0f);
        g.drawText (labelText, getLocalBounds().removeFromBottom (16),
                    juce::Justification::centred, true);
    }

    juce::Slider knob;
private:
    juce::String labelText;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

class LevelMeter : public juce::Component, public juce::Timer
{
public:
    std::atomic<float>* source = nullptr;
    void timerCallback() override { repaint(); }
    void paint (juce::Graphics& g) override
    {
        const float v = source ? juce::jlimit (0.0f, 1.0f, source->load()) : 0.0f;
        const int h = getHeight(), w = getWidth();
        g.fillAll (juce::Colour (0xFF111122));
        const int fill = (int)(v * h);
        const juce::Colour col = v < 0.75f ? juce::Colour(0xFF33CC88)
                                            : v < 0.9f ? juce::Colour(0xFFFFCC00)
                                                        : juce::Colour(0xFFFF3344);
        g.setColour (col);
        g.fillRect (0, h - fill, w, fill);
        g.setColour (juce::Colours::black.withAlpha(0.3f));
        for (int y = 0; y < h; y += 4) g.fillRect (0, y, w, 1);
    }
};

class FormantVisualiser : public juce::Component, public juce::Timer
{
public:
    std::array<std::atomic<float>, 64>* envData = nullptr;
    void timerCallback() override { repaint(); }
    void paint (juce::Graphics& g) override
    {
        const int w = getWidth(), h = getHeight();
        g.fillAll (juce::Colour (0xFF090912));
        g.setColour (juce::Colour (0xFF1A1A30));
        g.drawRect (getLocalBounds());
        if (!envData) return;

        juce::Path p;
        for (int i = 0; i < 64; ++i)
        {
            const float x = (float)i / 63.0f * w;
            const float v = juce::jlimit (0.0f, 1.0f, (*envData)[(size_t)i].load());
            const float y = h - v * (h - 4.0f) - 2.0f;
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        p.lineTo ((float)w, (float)h);
        p.lineTo (0.0f, (float)h);
        p.closeSubPath();

        juce::ColourGradient grad (juce::Colour(0xFF6633FF), 0, (float)h,
                                   juce::Colour(0xFF33AAFF), 0, 0, false);
        g.setGradientFill (grad);
        g.fillPath (p);
        g.setColour (juce::Colour (0xFFAABBFF).withAlpha(0.7f));
        g.strokePath (p, juce::PathStrokeType (1.4f));
    }
};

class TalkboxEditor : public juce::AudioProcessorEditor
{
public:
    explicit TalkboxEditor (TalkboxProcessor&);
    ~TalkboxEditor() override;
    void paint  (juce::Graphics&) override;
    void resized() override;

private:
    TalkboxProcessor& proc;

    LabelledKnob bigKnob { "TALKBOX INTENSITY", "intensity", proc.apvts };

    LabelledKnob kMix      { "Mix",         "mix",        proc.apvts };
    LabelledKnob kFormant  { "Formant",     "formant",    proc.apvts };
    LabelledKnob kCarrier  { "Carrier Hz",  "carrier",    proc.apvts };
    LabelledKnob kPitch    { "Pitch Track", "pitchtrk",   proc.apvts };
    LabelledKnob kVowel    { "Vowel Morph", "vowel",      proc.apvts };
    LabelledKnob kRes      { "Resonance",   "resonance",  proc.apvts };
    LabelledKnob kBright   { "Brightness",  "brightness", proc.apvts };
    LabelledKnob kSat      { "Saturation",  "saturation", proc.apvts };
    LabelledKnob kGain     { "Output Gain", "outgain",    proc.apvts };
    LabelledKnob kNoise    { "Noise Red.",  "noisered",   proc.apvts };

    juce::ToggleButton btnStereo    { "Stereo" };
    juce::ToggleButton btnOversample{ "2x OS"  };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>
        attStereo, attOS;

    juce::ComboBox waveCombo;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attWave;

    juce::ComboBox presetCombo;

    LevelMeter        inMeter, outMeter;
    FormantVisualiser visualiser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TalkboxEditor)
};
