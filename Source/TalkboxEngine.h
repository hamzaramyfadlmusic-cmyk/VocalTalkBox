#pragma once
#include <JuceHeader.h>
#include <vector>
#include <array>
#include <cmath>

// One independent STFT cross-synthesis talkbox voice (one audio channel).
class TalkboxChannel
{
public:
    struct Params
    {
        float intensity = 0.8f;   // 0=voice reconstruction, 1=full synth carrier
        float formant   = 1.0f;   // envelope frequency scale (0.5..2.0)
        float carrier   = 110.f;  // fixed carrier Hz when pitch tracking is off
        float pitchTrk  = 0.7f;   // 0..1 amount of tracked pitch
        float vowel     = 0.0f;   // 0..1 morph through A E I O U (0 = off)
        float resonance = 0.3f;   // envelope peak sharpening
        float brightness= 0.5f;   // 0.5 = flat, >0.5 brighter
        float noiseRed  = 0.2f;   // input gate + spectral floor
        int   waveform  = 0;      // 0 saw, 1 square, 2 sine, 3 custom
        float detune    = 0.0f;   // stereo spread (cents) for this channel
    };

    void prepare (double sampleRate, int order = 10, int hopSize = 256)
    {
        sr   = sampleRate;
        fo   = order;
        size = 1 << order;
        half = size / 2;
        hop  = hopSize;
        fft  = std::make_unique<juce::dsp::FFT> (fo);

        window.resize (size);
        for (int n = 0; n < size; ++n)
            window[n] = 0.5f * (1.0f - std::cos (juce::MathConstants<float>::twoPi * n / (size - 1)));

        // WOLA normalisation for Hann analysis+synthesis at 75% overlap (mean(Hann^2)=0.375).
        winNorm = (float) hop / (0.375f * size);

        inputRing .assign (size, 0.0f);
        carrierRing.assign(size, 0.0f);
        hpRing    .assign (size, 0.0f);
        outputRing.assign (size, 0.0f);

        specV.assign (2 * size, 0.0f);
        specC.assign (2 * size, 0.0f);
        pw   .assign (2 * size, 0.0f);
        magV .assign (half + 1, 0.0f);
        magC .assign (half + 1, 0.0f);
        env  .assign (half + 1, 0.0f);
        cenv .assign (half + 1, 0.0f);
        envF .assign (half + 1, 0.0f);
        tmp  .assign (half + 1, 0.0f);
        buildVowelTemplates();

        inWrite = outRead = ctr = 0;
        phase = 0.0; lpState = 0.0f; oscFreq = 110.0f;
        loud = 0.0f; unvoiced = 0.0f;
        smoothW = juce::jmax (4, (int) std::round (260.0 / (sr / size))); // ~260 Hz
        latency = size;
    }

    void reset()
    {
        std::fill (inputRing.begin(),  inputRing.end(),  0.0f);
        std::fill (carrierRing.begin(),carrierRing.end(),0.0f);
        std::fill (hpRing.begin(),     hpRing.end(),     0.0f);
        std::fill (outputRing.begin(), outputRing.end(), 0.0f);
        inWrite = outRead = ctr = 0; phase = 0.0; lpState = 0.0f;
    }

    int  getLatency() const { return latency; }
    float getLoudness() const { return loud; }
    const float* envelope() const { return envF.data(); }
    int   envelopeSize() const { return half + 1; }

    // Process one channel in place. Returns fully-wet talkbox signal.
    void process (float* x, int num, const Params& p)
    {
        cur = p;
        for (int i = 0; i < num; ++i)
        {
            const float in = x[i];

            const float c = oscillator (p);

            lpState += 0.015f * (in - lpState);
            const float hp = in - lpState;

            inputRing  [inWrite] = in;
            carrierRing[inWrite] = c;
            hpRing     [inWrite] = hp;
            inWrite = (inWrite + 1) % size;

            x[i] = outputRing[outRead];
            outputRing[outRead] = 0.0f;
            outRead = (outRead + 1) % size;

            if (++ctr >= hop) { ctr = 0; processFrame (p); }
        }
    }

private:
    float oscillator (const Params& p)
    {
        const double inc = (double) oscFreq / sr;
        phase += inc;
        if (phase >= 1.0) phase -= 1.0;
        const float t = (float) phase;
        float v = 0.0f;
        auto blep = [inc](double tt)
        {
            if (tt < inc)            { double q = tt / inc;        return (float)(q + q - q*q - 1.0); }
            else if (tt > 1.0 - inc) { double q = (tt - 1.0)/inc;  return (float)(q*q + q + q + 1.0); }
            return 0.0f;
        };
        switch (p.waveform)
        {
            case 1: {
                v = t < 0.5f ? 1.0f : -1.0f;
                v += blep (phase);
                double p2 = phase + 0.5; if (p2 >= 1.0) p2 -= 1.0;
                v -= blep (p2);
            } break;
            case 2:   v = std::sin (juce::MathConstants<float>::twoPi * t); break;
            case 3: {
                float saw = 2.0f * t - 1.0f - blep (phase);
                float sq  = (t < 0.5f ? 1.0f : -1.0f);
                v = 0.6f * saw + 0.4f * sq;
            } break;
            default:  v = 2.0f * t - 1.0f - blep (phase); break;
        }
        return v;
    }

    void smooth (const std::vector<float>& inp, std::vector<float>& out, int w)
    {
        const int n = (int) inp.size();
        tmp.assign (n, 0.0f);
        auto pass = [n, w](const float* s, float* d)
        {
            float acc = 0.0f;
            for (int i = 0; i < w && i < n; ++i) acc += s[i];
            for (int i = 0; i < n; ++i)
            {
                const int add = i + w, sub = i - w - 1;
                if (add < n)         acc += s[add];
                if (sub >= 0)        acc -= s[sub];
                const int lo = juce::jmax (0, i - w), hi = juce::jmin (n - 1, i + w);
                d[i] = acc / (float) (hi - lo + 1);
            }
        };
        pass (inp.data(), tmp.data());
        pass (tmp.data(), out.data());
    }

    void processFrame (const Params& p)
    {
        for (int k = 0; k < size; ++k)
        {
            const int idx = (inWrite + k) % size;
            const float w = window[k];
            specV[k] = inputRing[idx]   * w;  specV[k + size] = 0.0f;
            specC[k] = carrierRing[idx] * w;  specC[k + size] = 0.0f;
        }
        fft->performRealOnlyForwardTransform (specV.data());
        fft->performRealOnlyForwardTransform (specC.data());

        float energy = 0.0f;
        for (int b = 0; b <= half; ++b)
        {
            const float vr = specV[2*b], vi = specV[2*b+1];
            const float cr = specC[2*b], ci = specC[2*b+1];
            magV[b] = std::sqrt (vr*vr + vi*vi);
            magC[b] = std::sqrt (cr*cr + ci*ci);
            energy += magV[b] * magV[b];
        }

        float targetLoud = std::sqrt (energy / (half + 1)) * 0.5f;
        const float gateThr = 0.0005f + cur.noiseRed * 0.02f;
        float gate = juce::jlimit (0.0f, 1.0f, (targetLoud - gateThr) / (gateThr + 1e-6f));
        gate = gate * gate;
        targetLoud *= gate;
        loud += 0.3f * (targetLoud - loud);

        for (int b = 0; b <= half; ++b)
        {
            const float m = magV[b];
            pw[2*b] = m * m; pw[2*b+1] = 0.0f;
        }
        mirror (pw);
        fft->performRealOnlyInverseTransform (pw.data());
        trackPitch (p);

        smooth (magV, env,  smoothW);
        smooth (magC, cenv, smoothW);
        buildEnvF (p);

        const float intensity = juce::jlimit (0.0f, 1.0f, cur.intensity);
        for (int b = 0; b <= half; ++b)
        {
            const float e  = env[b]  + 1e-9f;
            const float ce = cenv[b] + 1e-9f;
            const float vRe = specV[2*b] / e,  vIm = specV[2*b+1] / e;
            const float cRe = specC[2*b] / ce, cIm = specC[2*b+1] / ce;
            const float exRe = (1.0f - intensity) * vRe + intensity * cRe;
            const float exIm = (1.0f - intensity) * vIm + intensity * cIm;
            const float g = envF[b] * loud;
            specV[2*b]   = exRe * g;
            specV[2*b+1] = exIm * g;
        }
        mirror (specV);
        fft->performRealOnlyInverseTransform (specV.data());

        const float conson = unvoiced * 0.6f * intensity;
        for (int k = 0; k < size; ++k)
        {
            const int o   = (outRead + k) % size;
            const int idx = (inWrite + k) % size;
            outputRing[o] += (specV[k] * winNorm + hpRing[idx] * conson) * window[k];
        }
    }

    void trackPitch (const Params& p)
    {
        const int loLag = juce::jmax (2, (int)(sr / 500.0));
        const int hiLag = juce::jmin (half - 1, (int)(sr / 70.0));
        const float r0  = pw[0] + 1e-9f;
        float best = 0.0f; int bestLag = 0;
        for (int lag = loLag; lag <= hiLag; ++lag)
            if (pw[lag] > best) { best = pw[lag]; bestLag = lag; }
        const float conf = juce::jlimit (0.0f, 1.0f, best / r0);
        unvoiced = 1.0f - conf;
        float f0 = bestLag > 0 ? (float)(sr / bestLag) : p.carrier;
        const float amt = p.pitchTrk * conf;
        float target = (1.0f - amt) * p.carrier + amt * f0;
        target *= std::pow (2.0f, p.detune / 1200.0f);
        oscFreq += 0.25f * (target - oscFreq);
    }

    void buildEnvF (const Params& p)
    {
        const float r = juce::jlimit (0.5f, 2.0f, p.formant);
        for (int b = 0; b <= half; ++b)
        {
            float src = b / r;
            int i0 = (int) src; float f = src - i0;
            i0 = juce::jlimit (0, half, i0);
            int i1 = juce::jmin (half, i0 + 1);
            envF[b] = env[i0] * (1.0f - f) + env[i1] * f;
        }
        if (p.vowel > 0.001f)
        {
            float pos = p.vowel * 4.0f;
            int vi = juce::jlimit (0, 3, (int) pos);
            float vf = pos - vi;
            const float blend = p.vowel;
            for (int b = 0; b <= half; ++b)
            {
                float t = vowels[vi][b] * (1.0f - vf) + vowels[vi + 1][b] * vf;
                envF[b] = envF[b] * (1.0f - blend) + t * envF[b] * blend;
                envF[b] = juce::jmax (envF[b], 1e-6f);
            }
        }
        if (p.resonance > 0.001f)
        {
            float mean = 0.0f;
            for (int b = 0; b <= half; ++b) { envF[b] = std::log (envF[b] + 1e-6f); mean += envF[b]; }
            mean /= (half + 1);
            const float k = 1.0f + p.resonance * 1.6f;
            for (int b = 0; b <= half; ++b) envF[b] = std::exp (mean + (envF[b] - mean) * k);
        }
        const float tiltDb = (p.brightness - 0.5f) * 24.0f;
        for (int b = 0; b <= half; ++b)
        {
            const float frac = (float) b / half;
            envF[b] *= std::pow (10.0f, (tiltDb * frac) / 20.0f);
        }
        if (p.noiseRed > 0.001f)
        {
            float mx = 0.0f; for (int b = 0; b <= half; ++b) mx = juce::jmax (mx, envF[b]);
            const float fl = mx * p.noiseRed * 0.02f;
            for (int b = 0; b <= half; ++b) envF[b] = juce::jmax (0.0f, envF[b] - fl);
        }
        float m = 0.0f; for (int b = 0; b <= half; ++b) m += envF[b];
        m = (m / (half + 1)) + 1e-9f;
        for (int b = 0; b <= half; ++b) envF[b] /= m;
    }

    void mirror (std::vector<float>& s)
    {
        s[1] = 0.0f;
        s[2*half+1] = 0.0f;
        for (int b = 1; b < half; ++b)
        {
            s[2*(size-b)]   =  s[2*b];
            s[2*(size-b)+1] = -s[2*b+1];
        }
    }

    void buildVowelTemplates()
    {
        const float F[5][3] = {
            {730,1090,2440},{530,1840,2480},{270,2290,3010},{570,840,2410},{300,870,2240} };
        vowels.assign (5, std::vector<float> (half + 1, 0.0f));
        for (int v = 0; v < 5; ++v)
            for (int b = 0; b <= half; ++b)
            {
                const float f = (float) b * (float) sr / size;
                float a = 0.03f;
                for (int k = 0; k < 3; ++k)
                {
                    const float bw = 90.0f + 40.0f * k;
                    const float d  = (f - F[v][k]) / bw;
                    a += 1.0f / (1.0f + d * d);
                }
                vowels[v][b] = a;
            }
    }

    std::unique_ptr<juce::dsp::FFT> fft;
    double sr = 48000.0; int fo = 10, size = 1024, half = 512, hop = 256;
    std::vector<float> window; float winNorm = 1.0f;
    std::vector<float> inputRing, carrierRing, hpRing, outputRing;
    std::vector<float> specV, specC, pw, magV, magC, env, cenv, envF, tmp;
    std::vector<std::vector<float>> vowels;
    int inWrite = 0, outRead = 0, ctr = 0, smoothW = 6, latency = 1024;
    double phase = 0.0; float oscFreq = 110.0f, lpState = 0.0f;
    float loud = 0.0f, unvoiced = 0.0f;
    Params cur;
};
