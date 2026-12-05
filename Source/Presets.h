#pragma once
#include <array>

struct TalkboxPreset
{
    const char* name;
    float mix, intensity, formant, carrier, pitchTrk, vowel,
          resonance, brightness, saturation, outGain, noiseRed;
    int   waveform;   // 0 saw 1 square 2 sine 3 custom
    int   stereo;     // 0 mono 1 stereo
};

static const std::array<TalkboxPreset, 6> kFactoryPresets = {{
    // name                  mix   int    form  carr  pTrk  vow   res   brt   sat   gain  nr    wf st
    {"Classic Talkbox",      1.0f, 0.85f, 1.00f, 110, 0.75f, 0.0f, 0.35f, 0.55f, 0.15f, 0.f, 0.20f, 0, 1},
    {"Modern Hip-Hop",       1.0f, 0.90f, 1.05f, 130, 0.85f, 0.0f, 0.45f, 0.62f, 0.25f, 0.f, 0.25f, 3, 1},
    {"Funk Talkbox",         0.95f,0.80f, 1.00f,  98, 0.70f, 0.0f, 0.40f, 0.58f, 0.20f, 0.f, 0.15f, 0, 1},
    {"Dark Robotic",         1.0f, 1.00f, 0.85f,  70, 0.30f, 0.0f, 0.30f, 0.35f, 0.30f, 0.f, 0.30f, 1, 0},
    {"Hyperpop",             1.0f, 0.95f, 1.25f, 200, 0.95f, 0.0f, 0.55f, 0.78f, 0.35f, 0.f, 0.20f, 3, 1},
    {"Vintage Electronic",   0.9f, 0.75f, 0.95f, 120, 0.60f, 0.0f, 0.50f, 0.45f, 0.40f, 0.f, 0.25f, 2, 0},
}};
