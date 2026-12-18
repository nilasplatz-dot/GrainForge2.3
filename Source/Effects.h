#pragma once
#include <juce_dsp/juce_dsp.h>
#include <complex>
#include <vector>
#include <memory>
#include <cmath>

namespace fx
{
constexpr float kPi = juce::MathConstants<float>::pi;
inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }

//==============================================================================
// Linearer Parameter-Glaetter: gleitet pro Block vom letzten Wert zum neuen Zielwert (kein Zipper-Rauschen)
struct Ramp
{
    float cur = 0.0f, step = 0.0f;
    bool init = false;

    void begin (float target, int n)
    {
        if (! init) { cur = target; init = true; step = 0.0f; return; }
        step = (target - cur) / (float) juce::jmax (1, n);
    }
    float next() { cur += step; return cur; }
};

// RBJ-Biquad (Transposed Direct Form II), 2 Kanaele, allokationsfrei
struct Biquad
{
    float b0 = 1.f, b1 = 0.f, b2 = 0.f, a1 = 0.f, a2 = 0.f, z1[2] {}, z2[2] {};

    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0.0f; }

    void set (float nb0, float nb1, float nb2, float na0, float na1, float na2)
    {
        const float inv = 1.0f / na0;
        b0 = nb0 * inv; b1 = nb1 * inv; b2 = nb2 * inv; a1 = na1 * inv; a2 = na2 * inv;
    }
    void setPeak (float sr, float f, float q, float gainDb)
    {
        const float A = std::pow (10.0f, gainDb / 40.0f), w = 2.0f * kPi * juce::jmin (f, sr * 0.45f) / sr;
        const float c = std::cos (w), al = std::sin (w) / (2.0f * q);
        set (1.0f + al * A, -2.0f * c, 1.0f - al * A, 1.0f + al / A, -2.0f * c, 1.0f - al / A);
    }
    void setLowShelf (float sr, float f, float gainDb)
    {
        const float A = std::pow (10.0f, gainDb / 40.0f), w = 2.0f * kPi * juce::jmin (f, sr * 0.45f) / sr;
        const float c = std::cos (w), s = std::sin (w), t = 2.0f * std::sqrt (A) * (s * 0.70710678f);
        set (A * ((A + 1.0f) - (A - 1.0f) * c + t), 2.0f * A * ((A - 1.0f) - (A + 1.0f) * c), A * ((A + 1.0f) - (A - 1.0f) * c - t),
             (A + 1.0f) + (A - 1.0f) * c + t, -2.0f * ((A - 1.0f) + (A + 1.0f) * c), (A + 1.0f) + (A - 1.0f) * c - t);
    }
    void setHighShelf (float sr, float f, float gainDb)
    {
        const float A = std::pow (10.0f, gainDb / 40.0f), w = 2.0f * kPi * juce::jmin (f, sr * 0.45f) / sr;
        const float c = std::cos (w), s = std::sin (w), t = 2.0f * std::sqrt (A) * (s * 0.70710678f);
        set (A * ((A + 1.0f) + (A - 1.0f) * c + t), -2.0f * A * ((A - 1.0f) + (A + 1.0f) * c), A * ((A + 1.0f) + (A - 1.0f) * c - t),
             (A + 1.0f) - (A - 1.0f) * c + t, 2.0f * ((A - 1.0f) - (A + 1.0f) * c), (A + 1.0f) - (A - 1.0f) * c - t);
    }
    float process (int ch, float x)
    {
        const float y = b0 * x + z1[ch];
        z1[ch] = b1 * x - a1 * y + z2[ch];
        z2[ch] = b2 * x - a2 * y;
        return y;
    }
};

//==============================================================================
// Sample-by-sample STFT (Hann, 75% Overlap). Latenz = N Samples.
struct STFT
{
    int N = 1024, hop = 256, wp = 0, count = 0;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> win, inFifo, outAcc, frame;
    float alignedInput = 0.0f;   // Eingang, um N Samples verzoegert (zeitrichtig zum Ausgang)

    void init (int order)
    {
        N = 1 << order; hop = N / 4;
        fft = std::make_unique<juce::dsp::FFT> (order);
        win.resize ((size_t) N);
        for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * kPi * (float) i / (float) N);
        inFifo.assign ((size_t) N, 0.0f);
        outAcc.assign ((size_t) N, 0.0f);
        frame.assign ((size_t) N * 2, 0.0f);
        wp = 0; count = 0; alignedInput = 0.0f;
    }

    void reset()
    {
        std::fill (inFifo.begin(), inFifo.end(), 0.0f);
        std::fill (outAcc.begin(), outAcc.end(), 0.0f);
        wp = 0; count = 0; alignedInput = 0.0f;
    }

    template <class Fn>
    float process (float x, Fn&& fn)
    {
        alignedInput = inFifo[(size_t) wp];
        inFifo[(size_t) wp] = x;
        const float y = outAcc[(size_t) wp];
        outAcc[(size_t) wp] = 0.0f;
        wp = (wp + 1) % N;

        if (++count >= hop)
        {
            count = 0;
            for (int i = 0; i < N; ++i)
                frame[(size_t) i] = inFifo[(size_t) ((wp + i) % N)] * win[(size_t) i];
            std::fill (frame.begin() + N, frame.end(), 0.0f);

            fft->performRealOnlyForwardTransform (frame.data());
            fn (frame.data());
            fft->performRealOnlyInverseTransform (frame.data());

            const float scale = 1.0f / 1.5f;   // Hann^2 bei 75% Overlap
            for (int i = 0; i < N; ++i)
                outAcc[(size_t) ((wp + i) % N)] += frame[(size_t) i] * win[(size_t) i] * scale;
        }
        return y;
    }
};

inline std::complex<float>* bins (float* d) { return reinterpret_cast<std::complex<float>*> (d); }

//==============================================================================
// Formant-Verschiebung: Spektralhuellkurve schaetzen und verschieben, Feinstruktur (Tonhoehe) bleibt.
struct FormantShift
{
    std::vector<float> mag, env, pre;
    void prepare (int N) { mag.assign ((size_t) N / 2 + 2, 0.f); env = mag; pre.assign ((size_t) N / 2 + 3, 0.f); }

    void apply (float* d, int N, float ratio)
    {
        auto* c = bins (d);
        const int nb = N / 2 + 1, W = 6;
        pre[0] = 0.0f;
        for (int k = 0; k < nb; ++k) { mag[(size_t) k] = std::abs (c[k]); pre[(size_t) k + 1] = pre[(size_t) k] + mag[(size_t) k]; }
        for (int k = 0; k < nb; ++k)
        {
            const int a = std::max (0, k - W), b = std::min (nb, k + W + 1);
            env[(size_t) k] = (pre[(size_t) b] - pre[(size_t) a]) / (float) (b - a) + 1.0e-7f;
        }
        // von oben nach unten, damit wir die originale Huellkurve (env) nicht ueberschreiben
        for (int k = 0; k < nb; ++k)
        {
            const float src = (float) k / ratio;
            const int i0 = (int) src;
            float shifted = 1.0e-7f;
            if (i0 + 1 < nb)
            {
                const float f = src - (float) i0;
                shifted = env[(size_t) i0] * (1.0f - f) + env[(size_t) i0 + 1] * f;
            }
            c[k] *= juce::jmin (8.0f, shifted / env[(size_t) k]);
        }
    }
};

//==============================================================================
struct SpectralOp
{
    std::vector<float> mag, pre;
    std::vector<std::complex<float>> tmp;
    void prepare (int N) { mag.assign ((size_t) N / 2 + 2, 0.f); pre.assign ((size_t) N / 2 + 3, 0.f); tmp.assign ((size_t) N / 2 + 2, {}); }

    void apply (float* d, int N, float gateDb, float reduction, float smear, int shiftBins)
    {
        auto* c = bins (d);
        const int nb = N / 2 + 1;
        const float norm = 4.0f / (float) N;
        const float thr = dbToGain (gateDb);
        const float gain = 1.0f - reduction;

        for (int k = 0; k < nb; ++k)
            if (std::abs (c[k]) * norm < thr) c[k] *= gain;

        if (shiftBins != 0)
        {
            for (int k = 0; k < nb; ++k) tmp[(size_t) k] = c[k];
            for (int k = 0; k < nb; ++k)
            {
                const int s = k - shiftBins;
                c[k] = (s >= 0 && s < nb) ? tmp[(size_t) s] : std::complex<float> (0.f, 0.f);
            }
        }

        if (smear > 0.001f)
        {
            const int W = 1 + (int) (smear * 14.0f);
            pre[0] = 0.f;
            for (int k = 0; k < nb; ++k) { mag[(size_t) k] = std::abs (c[k]); pre[(size_t) k + 1] = pre[(size_t) k] + mag[(size_t) k]; }
            for (int k = 0; k < nb; ++k)
            {
                const int a = std::max (0, k - W), b = std::min (nb, k + W + 1);
                const float avg = (pre[(size_t) b] - pre[(size_t) a]) / (float) (b - a);
                const float g = avg / (mag[(size_t) k] + 1.0e-9f);
                c[k] *= juce::jlimit (0.0f, 6.0f, 1.0f + smear * (g - 1.0f));
            }
        }
    }
};

//==============================================================================
// "Lossy": MP3-aehnlich (Maskierungsschwelle, Bandbegrenzung, grobe Quantisierung der Betraege)
struct LossyOp
{
    std::vector<float> mag;
    void prepare (int N) { mag.assign ((size_t) N / 2 + 2, 0.f); }

    void apply (float* d, int N, float lossy, float sr)
    {
        auto* c = bins (d);
        const int nb = N / 2 + 1;
        float peak = 0.f;
        for (int k = 0; k < nb; ++k) { mag[(size_t) k] = std::abs (c[k]); peak = std::max (peak, mag[(size_t) k]); }

        const float thr = peak * dbToGain (-(20.0f + (1.0f - lossy) * 60.0f));
        const float cutHz = juce::jmap (lossy, 0.0f, 1.0f, 20000.0f, 4500.0f);
        const int cutBin = juce::jmin (nb, (int) ((float) nb * cutHz / (sr * 0.5f)));
        const float stepLn = lossy * 8.0f * 0.115129f;   // bis 8 dB Quantisierungsschritt

        for (int k = 0; k < nb; ++k)
        {
            const float m = mag[(size_t) k];
            if (k >= cutBin || m < thr || m < 1.0e-9f) { c[k] = { 0.f, 0.f }; continue; }   // m ~ 0 (Stille): sonst log(0) -> NaN
            if (stepLn > 1.0e-5f)
            {
                const float q = std::round (std::log (m) / stepLn) * stepLn;
                c[k] *= std::exp (q) / m;
            }
        }
    }
};

//==============================================================================
// Pitch-Shifter (Zeitbereich, zwei ueberblendete Lesekoepfe), 0..+24 Halbtoene
struct PitchShifter
{
    static constexpr int kSize = 8192, kWin = 2048;
    std::vector<float> buf;
    int w = 0;
    float phase = 0.f;

    void reset() { buf.assign (kSize, 0.f); w = 0; phase = 0.f; }

    float read (float delay) const
    {
        float rp = (float) w - delay;
        while (rp < 0.f) rp += (float) kSize;
        const int i0 = (int) rp & (kSize - 1);
        const int i1 = (i0 + 1) & (kSize - 1);
        const float f = rp - std::floor (rp);
        return buf[(size_t) i0] * (1.f - f) + buf[(size_t) i1] * f;
    }

    float process (float x, float ratio)
    {
        buf[(size_t) w] = x;
        phase += (1.0f - ratio) / (float) kWin;
        phase -= std::floor (phase);
        float p2 = phase + 0.5f; p2 -= std::floor (p2);

        const float g1 = std::sin (kPi * phase), g2 = std::sin (kPi * p2);
        const float y = read (phase * (float) kWin + 2.0f) * g1 * g1
                      + read (p2 * (float) kWin + 2.0f) * g2 * g2;
        w = (w + 1) & (kSize - 1);
        return y;
    }
};

struct SimpleDelay
{
    std::vector<float> b;
    int w = 0;
    void prepare (int n) { b.assign ((size_t) n, 0.f); w = 0; }
    void reset() { std::fill (b.begin(), b.end(), 0.0f); w = 0; }
    float process (float x, int d)
    {
        const int size = (int) b.size();
        b[(size_t) w] = x;
        const float y = b[(size_t) ((w - d + size) % size)];
        w = (w + 1) % size;
        return y;
    }
};

//==============================================================================
class DelayFx
{
public:
    struct Params { bool ping = true; float timeSec = 0.3f, fb = 0.4f, pitch = 0.f, formant = 0.f, mix = 0.3f; };

    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        size = (int) (sr * 12.5f) + 8;
        for (int c = 0; c < 2; ++c)
        {
            line[c].assign ((size_t) size, 0.f);
            ps[c].reset();
            st[c].init (10);
            fs[c].prepare (1024);
        }
        wp = 0; dSmooth = sr * 0.3f; first = true;
    }

    void reset()
    {
        for (int c = 0; c < 2; ++c) { std::fill (line[c].begin(), line[c].end(), 0.0f); ps[c].reset(); st[c].reset(); }
        wp = 0; first = true;
    }

    void process (float* l, float* r, int n, const Params& p)
    {
        const bool doPitch = p.pitch > 0.01f, doFormant = p.formant > 0.01f;
        const float pr = std::pow (2.0f, p.pitch / 12.0f), fr = std::pow (2.0f, p.formant / 12.0f);
        const float target = juce::jlimit (1.0f, (float) size - 8.0f, p.timeSec * sr - (doFormant ? 1024.0f : 0.0f));
        const float fb = juce::jlimit (0.0f, 0.95f, p.fb);
        if (first) { dSmooth = target; first = false; }   // beim Einschalten nicht von der alten Zeit "einfliegen"
        mixR.begin (juce::jlimit (0.0f, 1.0f, p.mix), n);

        for (int i = 0; i < n; ++i)
        {
            dSmooth += (target - dSmooth) * 0.002f;
            float rp = (float) wp - dSmooth;
            if (rp < 0.f) rp += (float) size;
            const int i0 = (int) rp % size, i1 = (i0 + 1) % size;
            const float f = rp - std::floor (rp);
            float tap[2];
            for (int c = 0; c < 2; ++c)
                tap[c] = line[c][(size_t) i0] * (1.f - f) + line[c][(size_t) i1] * f;

            float pr_[2] = { tap[0], tap[1] };
            for (int c = 0; c < 2; ++c)
            {
                if (doPitch)   pr_[c] = ps[c].process (pr_[c], pr);
                if (doFormant) pr_[c] = st[c].process (pr_[c], [&] (float* d) { fs[c].apply (d, 1024, fr); });
                pr_[c] = juce::jlimit (-4.f, 4.f, pr_[c]);
            }

            const float inL = l[i], inR = r[i];
            float wl, wr;
            if (p.ping) { const float mono = 0.5f * (inL + inR); wl = mono + pr_[1] * fb; wr = pr_[0] * fb; }
            else        { wl = inL + pr_[0] * fb; wr = inR + pr_[1] * fb; }
            if (! std::isfinite (wl)) wl = 0.0f;   // ein einziges NaN darf sich nie in der Feedback-Schleife festsetzen
            if (! std::isfinite (wr)) wr = 0.0f;
            line[0][(size_t) wp] = wl;
            line[1][(size_t) wp] = wr;
            wp = (wp + 1) % size;

            const float m = mixR.next();
            l[i] = inL * (1.f - m) + pr_[0] * m;
            r[i] = inR * (1.f - m) + pr_[1] * m;
        }
    }

private:
    float sr = 44100.f, dSmooth = 0.f;
    int size = 0, wp = 0;
    bool first = true;
    std::vector<float> line[2];
    PitchShifter ps[2];
    STFT st[2];
    FormantShift fs[2];
    Ramp mixR;
};

//==============================================================================
class ReverbFx
{
public:
    struct Params { float roomSize = 0.5f, damping = 0.5f, width = 1.f, preMs = 10.f, mix = 0.3f; };

    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        reverb.setSampleRate (sampleRate);
        reverb.reset();
        for (int c = 0; c < 2; ++c) pre[c].prepare ((int) (sr * 0.5f) + 8);
        tmp[0].assign (256, 0.f); tmp[1].assign (256, 0.f);
    }

    void reset()
    {
        reverb.reset();
        for (auto& d : pre) d.reset();
    }

    void process (float* l, float* r, int n, const Params& p)
    {
        juce::Reverb::Parameters rp;
        rp.roomSize = p.roomSize; rp.damping = p.damping; rp.width = p.width;
        rp.wetLevel = 0.33f; rp.dryLevel = 0.0f; rp.freezeMode = 0.0f;
        reverb.setParameters (rp);

        const int d = juce::jlimit (0, (int) (sr * 0.45f), (int) (p.preMs * 0.001f * sr));
        mixR.begin (juce::jlimit (0.0f, 1.0f, p.mix), n);

        // In begrenzten Teilbloecken arbeiten: der interne Scratch-Puffer ist nur 256 Samples gross.
        int offset = 0;
        while (offset < n)
        {
            const int count = juce::jmin ((int) tmp[0].size(), n - offset);
            for (int i = 0; i < count; ++i)
            {
                tmp[0][(size_t) i] = pre[0].process (l[offset + i], d);
                tmp[1][(size_t) i] = pre[1].process (r[offset + i], d);
            }
            reverb.processStereo (tmp[0].data(), tmp[1].data(), count);
            for (int i = 0; i < count; ++i)
            {
                const float wet = mixR.next();
                l[offset + i] = l[offset + i] * (1.0f - wet) + tmp[0][(size_t) i] * wet;
                r[offset + i] = r[offset + i] * (1.0f - wet) + tmp[1][(size_t) i] * wet;
            }
            offset += count;
        }
    }

private:
    float sr = 44100.f;
    juce::Reverb reverb;
    SimpleDelay pre[2];
    std::vector<float> tmp[2];
    Ramp mixR;
};

//==============================================================================
class DistortionFx
{
public:
    void prepare (double sampleRate) { sr = (float) sampleRate; reset(); }
    void reset() { for (auto& v : lp) v = 0; for (auto& v : x1) v = 0; for (auto& v : y1) v = 0; }

    void process (float* ch0, float* ch1, int n, int type, float driveDb, float toneHz, float outDb, float mix)
    {
        const float drive = dbToGain (driveDb), outG = dbToGain (outDb);
        const float a = 1.0f - std::exp (-2.0f * kPi * juce::jmin (toneHz, sr * 0.45f) / sr);
        float* data[2] = { ch0, ch1 };
        mixR.begin (juce::jlimit (0.0f, 1.0f, mix), n);
        const float m0 = mixR.cur, dm = mixR.step;
        for (int c = 0; c < 2; ++c)
        {
            float m = m0;
            for (int i = 0; i < n; ++i)
            {
                m += dm;
                const float in = data[c][i];
                float x = in * drive, y;
                switch (type)
                {
                    case 0:  y = std::tanh (x); break;
                    case 1:  y = juce::jlimit (-1.f, 1.f, x); break;
                    case 2:  y = x >= 0.f ? std::tanh (x) : std::tanh (x * 0.55f) * 1.4f; break;
                    default: y = std::sin (x * 1.2f); break;
                }
                lp[c] += a * (y - lp[c]);
                y = lp[c];
                const float dc = y - x1[c] + 0.995f * y1[c];   // DC-Blocker
                x1[c] = y; y1[c] = dc;
                data[c][i] = in * (1.f - m) + dc * outG * m;
            }
        }
        mixR.cur = m0 + dm * (float) n;
    }

private:
    float sr = 44100.f, lp[2] {}, x1[2] {}, y1[2] {};
    Ramp mixR;
};

//==============================================================================
class BitcrusherFx
{
public:
    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        for (int c = 0; c < 2; ++c) { st[c].init (9); lop[c].prepare (512); al[c].prepare (2048); hold[c] = 0; phase[c] = 1.f; }
    }

    void reset()
    {
        for (int c = 0; c < 2; ++c) { st[c].reset(); al[c].reset(); hold[c] = 0; phase[c] = 1.f; }
    }

    void process (float* ch0, float* ch1, int n, float bits, float rateHz, float lossy, float mix)
    {
        float* data[2] = { ch0, ch1 };
        const float q = std::pow (2.0f, juce::jmax (1.0f, bits) - 1.0f);
        const float inc = juce::jlimit (0.01f, 1.0f, rateHz / sr);
        const bool useLossy = lossy > 0.001f;
        mixR.begin (juce::jlimit (0.0f, 1.0f, mix), n);
        const float m0 = mixR.cur, dm = mixR.step;

        for (int c = 0; c < 2; ++c)
        {
            float m = m0;
            for (int i = 0; i < n; ++i)
            {
                m += dm;
                const float in = data[c][i];
                phase[c] += inc;
                if (phase[c] >= 1.f) { phase[c] -= 1.f; hold[c] = std::round (in * q) / q; }
                float y = hold[c];
                float dry = in;
                if (useLossy)
                {
                    y = st[c].process (y, [&] (float* d) { lop[c].apply (d, 512, lossy, sr); });
                    dry = al[c].process (in, 512);
                }
                data[c][i] = dry * (1.f - m) + y * m;
            }
        }
        mixR.cur = m0 + dm * (float) n;
    }

private:
    float sr = 44100.f, hold[2] {}, phase[2] {};
    STFT st[2];
    LossyOp lop[2];
    SimpleDelay al[2];
    Ramp mixR;
};

//==============================================================================
class SpectralFx
{
public:
    void prepare (double)
    {
        for (int c = 0; c < 2; ++c) { st[c].init (10); op[c].prepare (1024); al[c].prepare (2048); }
    }

    void reset() { for (int c = 0; c < 2; ++c) { st[c].reset(); al[c].reset(); } }

    void process (float* ch0, float* ch1, int n, float gateDb, float reduction, float smear, int shift, float mix)
    {
        float* data[2] = { ch0, ch1 };
        mixR.begin (juce::jlimit (0.0f, 1.0f, mix), n);
        const float m0 = mixR.cur, dm = mixR.step;
        for (int c = 0; c < 2; ++c)
        {
            float m = m0;
            for (int i = 0; i < n; ++i)
            {
                m += dm;
                const float in = data[c][i];
                const float y = st[c].process (in, [&] (float* d) { op[c].apply (d, 1024, gateDb, reduction, smear, shift); });
                const float dry = al[c].process (in, 1024);
                data[c][i] = dry * (1.f - m) + y * m;
            }
        }
        mixR.cur = m0 + dm * (float) n;
    }

private:
    STFT st[2];
    SpectralOp op[2];
    SimpleDelay al[2];
    Ramp mixR;
};

//==============================================================================
class FlangerFx
{
public:
    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        for (auto& b : buf) b.assign (4096, 0.f);
        w = 0; phase = 0.f;
    }
    void reset() { for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f); w = 0; }

    void process (float* ch0, float* ch1, int n, float rate, float depth, float delayMs, float fb, float mix)
    {
        float* data[2] = { ch0, ch1 };
        const float base = delayMs * 0.001f * sr;
        mixR.begin (juce::jlimit (0.0f, 1.0f, mix), n);
        for (int i = 0; i < n; ++i)
        {
            const float m = mixR.next();
            phase += rate / sr; phase -= std::floor (phase);
            for (int c = 0; c < 2; ++c)
            {
                const float lfo = std::sin (2.0f * kPi * (phase + 0.25f * (float) c));
                const float d = juce::jlimit (1.0f, 4000.0f, base * (1.0f + depth * 0.9f * lfo));
                float rp = (float) w - d; if (rp < 0.f) rp += 4096.f;
                const int i0 = (int) rp & 4095, i1 = (i0 + 1) & 4095;
                const float f = rp - std::floor (rp);
                const float del = buf[c][(size_t) i0] * (1.f - f) + buf[c][(size_t) i1] * f;
                const float in = data[c][i];
                { const float fbv = juce::jlimit (-2.f, 2.f, del * fb); buf[c][(size_t) w] = std::isfinite (fbv) ? in + fbv : 0.0f; }
                data[c][i] = in * (1.f - 0.5f * m) + del * m * 0.7f;
            }
            w = (w + 1) & 4095;
        }
    }

private:
    float sr = 44100.f, phase = 0.f;
    int w = 0;
    std::vector<float> buf[2];
    Ramp mixR;
};


//==============================================================================
class DynamicsFx
{
public:
    void prepare (double sampleRate) { sr = (float) sampleRate; reset(); }
    void reset() { env = 0.0f; }

    void process (float* l, float* r, int n, int mode, float thresholdDb, float ratio,
                  float attackMs, float releaseMs, float makeupDb)
    {
        const float a = std::exp (-1.0f / (0.001f * juce::jmax (0.1f, attackMs) * sr));
        const float rel = std::exp (-1.0f / (0.001f * juce::jmax (1.0f, releaseMs) * sr));
        const float safeRatio = juce::jmax (1.0f, ratio);
        makeupR.begin (dbToGain (makeupDb), n);
        for (int i = 0; i < n; ++i)
        {
            const float mono = 0.5f * (std::abs (l[i]) + std::abs (r[i]));
            const float c = mono > env ? a : rel;
            env = c * env + (1.0f - c) * mono;
            const float db = juce::Decibels::gainToDecibels (juce::jmax (1.0e-6f, env));
            const float overDb = db - thresholdDb;
            float gainDb = 0.0f;
            if (mode == 0)
            {
                if (overDb > 0.0f) gainDb = -overDb * (1.0f - 1.0f / safeRatio);
            }
            else
            {
                // OTT-inspirierte Kennlinie: oberhalb abwaerts, unterhalb aufwaerts (max. +12 dB), ein Detektor
                const float downDb = overDb > 0.0f ? -overDb * (1.0f - 1.0f / safeRatio) : 0.0f;
                const float upDb = overDb < 0.0f ? juce::jmin (12.0f, -overDb * 0.35f) : 0.0f;
                gainDb = downDb + upDb;
            }
            const float g = dbToGain (gainDb) * makeupR.next();
            l[i] *= g; r[i] *= g;
        }
    }
private:
    float sr = 44100.0f, env = 0.0f;
    Ramp makeupR;
};

// 3-Band-EQ: Low-Shelf 200 Hz, Mid-Glocke 1.2 kHz, High-Shelf 5 kHz (echte Biquads)
class SimpleEqFx
{
public:
    void prepare (double sampleRate) { sr = (float) sampleRate; lastLow = lastMid = lastHigh = 1.0e9f; reset(); }
    void reset() { lo.reset(); mid.reset(); hi.reset(); }

    void process (float* l, float* r, int n, float lowDb, float midDb, float highDb)
    {
        if (lowDb != lastLow)   { lo.setLowShelf (sr, 200.0f, lowDb);        lastLow = lowDb; }
        if (midDb != lastMid)   { mid.setPeak (sr, 1200.0f, 0.7f, midDb);    lastMid = midDb; }
        if (highDb != lastHigh) { hi.setHighShelf (sr, 5000.0f, highDb);     lastHigh = highDb; }
        for (int i = 0; i < n; ++i)
        {
            l[i] = hi.process (0, mid.process (0, lo.process (0, l[i])));
            r[i] = hi.process (1, mid.process (1, lo.process (1, r[i])));
        }
    }
private:
    float sr = 44100.0f, lastLow = 1.0e9f, lastMid = 1.0e9f, lastHigh = 1.0e9f;
    Biquad lo, mid, hi;
};

//==============================================================================
// Beat-Repeat: Zyklus = 4 Scheiben. Scheibe 1 laeuft live durch (und wird aufgenommen), Scheibe 2-4 wiederholen sie.
// Im Tempo-Sync-Modus rastet der Zyklus am Host-Takt (PPQ) ein.
class StutterFx
{
public:
    static constexpr int kRepeats = 4;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        for (auto& b : buffer) b.assign ((size_t) (sampleRate * 4.0) + 8, 0.0f);
        reset();
    }
    void reset() { for (auto& b : buffer) std::fill (b.begin(), b.end(), 0.0f); pos = 0; }

    // hostCycleFrac: Position im Zyklus (0..1) aus dem Host-PPQ, oder < 0 fuer freien Lauf
    void process (float* l, float* r, int n, int slice, double hostCycleFrac, float mix)
    {
        const int maxSlice = (int) buffer[0].size() - 1;
        slice = juce::jlimit (64, maxSlice, slice);
        const int64_t cycle = (int64_t) slice * kRepeats;
        if (hostCycleFrac >= 0.0) pos = (int64_t) (hostCycleFrac * (double) cycle) % cycle;
        else if (pos >= cycle) pos %= cycle;
        mixR.begin (juce::jlimit (0.0f, 1.0f, mix), n);

        const int fadeLen = juce::jmin (48, slice / 4);
        for (int i = 0; i < n; ++i)
        {
            const int idx = (int) (pos % slice);
            const float inL = l[i], inR = r[i];
            float oL = inL, oR = inR;
            if (pos < slice)                       // Aufnahme-Scheibe: live durchreichen und mitschreiben
            {
                buffer[0][(size_t) idx] = inL; buffer[1][(size_t) idx] = inR;
            }
            else                                   // Wiederholungen
            {
                float g = 1.0f;
                if (idx < fadeLen)               g = (float) idx / (float) fadeLen;
                else if (idx > slice - fadeLen)  g = (float) (slice - idx) / (float) fadeLen;
                oL = buffer[0][(size_t) idx] * g; oR = buffer[1][(size_t) idx] * g;
            }
            const float m = mixR.next();
            l[i] = inL * (1.0f - m) + oL * m;
            r[i] = inR * (1.0f - m) + oR * m;
            if (++pos >= cycle) pos = 0;
        }
    }
private:
    double sr = 44100.0;
    int64_t pos = 0;
    std::vector<float> buffer[2];
    Ramp mixR;
};

//==============================================================================
struct NoiseGen
{
    juce::Random rng;
    float b0 = 0, b1 = 0, b2 = 0, brown = 0, lp = 0, pop = 0, phase = 0, tone = 0;

    void seed (int64_t s) { rng.setSeed (s); }

    float next (int type, float sr, float toneCoef)
    {
        const float w = rng.nextFloat() * 2.0f - 1.0f;
        float y = 0.f;
        switch (type)
        {
            case 1: y = w * 0.5f; break;
            case 2: b0 = 0.99765f * b0 + w * 0.0990460f; b1 = 0.96300f * b1 + w * 0.2965164f; b2 = 0.57000f * b2 + w * 1.0526913f;
                    y = (b0 + b1 + b2 + w * 0.1848f) * 0.15f; break;
            case 3: brown = (brown + 0.02f * w) / 1.02f; y = brown * 3.5f; break;
            case 4: if (rng.nextFloat() < 18.0f / sr) pop = (rng.nextFloat() * 2.f - 1.f) * (0.4f + rng.nextFloat() * 0.6f);
                    pop *= 0.90f; y = pop + w * 0.004f; break;
            case 5: if (rng.nextFloat() < 500.0f / sr) pop = 0.3f + rng.nextFloat() * 0.7f;
                    pop *= 0.992f; y = w * pop * 0.6f + w * 0.02f; break;
            case 6: brown = (brown + 0.02f * w) / 1.02f;
                    phase += 0.17f / sr; phase -= std::floor (phase);
                    lp += (0.003f + 0.012f * (0.5f + 0.5f * std::sin (2.f * kPi * phase))) * (brown * 3.5f - lp);
                    y = lp * 3.0f; break;
            default: return 0.f;
        }
        tone += toneCoef * (y - tone);
        return tone;
    }
};

} // namespace fx
