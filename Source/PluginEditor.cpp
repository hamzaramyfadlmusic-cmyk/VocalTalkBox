#include "PluginEditor.h"

TalkboxEditor::TalkboxEditor (TalkboxProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setSize (740, 460);
    setResizable (true, true);
    setResizeLimits (620, 380, 1200, 740);

    waveCombo.addItemList ({"Saw", "Square", "Sine", "Custom"}, 1);
    waveCombo.setSelectedId (1);
    attWave = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>
                  (proc.apvts, "waveform", waveCombo);
    addAndMakeVisible (waveCombo);

    for (int i = 0; i < proc.getNumPrograms(); ++i)
        presetCombo.addItem (proc.getProgramName (i), i + 1);
    presetCombo.setSelectedId (proc.getCurrentProgram() + 1);
    presetCombo.onChange = [this]{ proc.setCurrentProgram (presetCombo.getSelectedId() - 1); };
    addAndMakeVisible (presetCombo);

    attStereo = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>
                    (proc.apvts, "stereo", btnStereo);
    attOS     = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>
                    (proc.apvts, "oversample", btnOversample);
    for (auto* b : { &btnStereo, &btnOversample })
    {
        b->setColour (juce::ToggleButton::tickColourId,         juce::Colour (0xFF9955FF));
        b->setColour (juce::ToggleButton::tickDisabledColourId, juce::Colour (0xFF445566));
        addAndMakeVisible (b);
    }

    for (auto* k : { &bigKnob, &kMix, &kFormant, &kCarrier, &kPitch, &kVowel,
                     &kRes, &kBright, &kSat, &kGain, &kNoise })
        addAndMakeVisible (k);
    bigKnob.knob.setColour (juce::Slider::rotarySliderFillColourId, juce::Colour(0xFFCC44FF));

    inMeter .source = &proc.inMeter;
    outMeter.source = &proc.outMeter;
    inMeter .startTimerHz (30);
    outMeter.startTimerHz (30);
    addAndMakeVisible (inMeter);
    addAndMakeVisible (outMeter);

    visualiser.envData = &proc.visEnv;
    visualiser.startTimerHz (30);
    addAndMakeVisible (visualiser);
}

TalkboxEditor::~TalkboxEditor()
{
    inMeter .stopTimer();
    outMeter.stopTimer();
    visualiser.stopTimer();
}

void TalkboxEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xFF0D0D1A));
    juce::ColourGradient bg (juce::Colour(0xFF13102A), 0, 0,
                              juce::Colour(0xFF0A1225), (float)getWidth(), (float)getHeight(), true);
    g.setGradientFill (bg);
    g.fillRect (getLocalBounds());

    g.setColour (juce::Colour (0xFF1A0A33));
    g.fillRect (0, 0, getWidth(), 36);
    g.setColour (juce::Colour (0xFFAA55FF));
    g.setFont (juce::FontOptions().withHeight (18.0f).withStyle ("Bold"));
    g.drawText ("VOCAL TALKBOX", 12, 0, 200, 36, juce::Justification::centredLeft);
    g.setColour (juce::Colour (0xFF445566));
    g.setFont (11.0f);
    g.drawText ("by YourName", getWidth() - 90, 0, 80, 36, juce::Justification::centredRight);

    g.setColour (juce::Colour (0xFF2A1A44));
    g.fillRect (0, 36, getWidth(), 1);
    g.setColour (juce::Colour (0xFF221133));
    g.fillRoundedRectangle (bigKnob.getBounds().expanded(10).toFloat(), 12.0f);

    g.setColour (juce::Colour (0xFF6644AA));
    g.setFont (10.0f);
    g.drawText ("SIGNAL",    kMix.getX(),     kMix.getY() - 14, 120, 12, juce::Justification::left);
    g.drawText ("FORMANT",   kFormant.getX(), kFormant.getY() - 14, 160, 12, juce::Justification::left);
    g.drawText ("CHARACTER", kRes.getX(),     kRes.getY() - 14, 160, 12, juce::Justification::left);
}

void TalkboxEditor::resized()
{
    const int W = getWidth(), H = getHeight();

    presetCombo  .setBounds (220, 6, 180, 24);
    waveCombo    .setBounds (410, 6, 100, 24);
    btnStereo    .setBounds (520, 6,  70, 24);
    btnOversample.setBounds (595, 6,  60, 24);

    inMeter .setBounds (8,      52, 10, H - 100);
    outMeter.setBounds (W - 18, 52, 10, H - 100);

    const int bigSz = juce::jlimit (90, 130, H / 3);
    bigKnob.setBounds (W/2 - bigSz/2, 44, bigSz, bigSz + 20);

    const int kW = juce::jlimit (58, 76, (W - 60) / 7);
    const int kH = kW + 20;

    const int row1y = 50;
    kMix    .setBounds (22,             row1y, kW, kH);
    kCarrier.setBounds (22 + kW + 4,    row1y, kW, kH);

    const int rx = W/2 + bigSz/2 + 14;
    kFormant.setBounds (rx,             row1y, kW, kH);
    kPitch  .setBounds (rx + kW + 4,    row1y, kW, kH);
    kVowel  .setBounds (rx + kW*2 + 8,  row1y, kW, kH);

    const int row2y = bigKnob.getBottom() + 14;
    const int row2x = 22;
    kRes   .setBounds (row2x,                  row2y, kW, kH);
    kBright.setBounds (row2x + kW + 4,         row2y, kW, kH);
    kSat   .setBounds (row2x + (kW + 4) * 2,   row2y, kW, kH);
    kGain  .setBounds (row2x + (kW + 4) * 3,   row2y, kW, kH);
    kNoise .setBounds (row2x + (kW + 4) * 4,   row2y, kW, kH);

    const int visY = row2y + kH + 10;
    visualiser.setBounds (22, visY, W - 44, H - visY - 8);
}
