#pragma once

// Bloques de DSP puros (C++ estándar, sin JUCE) para poder probarlos offline.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace tv
{

constexpr double kPi    = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

inline float dbToGain (float db) noexcept { return std::exp (db * 0.115129254649702f); }
inline float gainToDb (float g) noexcept  { return 8.68588963806504f * std::log (std::max (g, 1.0e-6f)); }
inline float lerpf (float a, float b, float t) noexcept { return a + (b - a) * t; }
inline float clampf (float v, float lo, float hi) noexcept { return std::min (std::max (v, lo), hi); }

//==============================================================================
// Biquad RBJ (forma transpuesta II, estado en double). Sin asignaciones de memoria.
struct Biquad
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    double z1 = 0.0, z2 = 0.0;

    void reset() noexcept { z1 = z2 = 0.0; }

    inline float process (float x) noexcept
    {
        const double in = (double) x;
        const double y  = b0 * in + z1;
        z1 = b1 * in - a1 * y + z2;
        z2 = b2 * in - a2 * y;
        return (float) y;
    }

    void copyCoefficientsFrom (const Biquad& o) noexcept
    {
        b0 = o.b0; b1 = o.b1; b2 = o.b2; a1 = o.a1; a2 = o.a2;
    }

    void setHighPass (double sr, double freq, double q = 0.70710678) noexcept
    {
        const Trig t (sr, freq, q);
        setRaw ((1.0 + t.cosw) * 0.5, -(1.0 + t.cosw), (1.0 + t.cosw) * 0.5,
                1.0 + t.alpha, -2.0 * t.cosw, 1.0 - t.alpha);
    }

    void setLowPass (double sr, double freq, double q = 0.70710678) noexcept
    {
        const Trig t (sr, freq, q);
        setRaw ((1.0 - t.cosw) * 0.5, 1.0 - t.cosw, (1.0 - t.cosw) * 0.5,
                1.0 + t.alpha, -2.0 * t.cosw, 1.0 - t.alpha);
    }

    void setPeak (double sr, double freq, double q, double gainDb) noexcept
    {
        const Trig t (sr, freq, q);
        const double A = std::pow (10.0, gainDb / 40.0);
        setRaw (1.0 + t.alpha * A, -2.0 * t.cosw, 1.0 - t.alpha * A,
                1.0 + t.alpha / A, -2.0 * t.cosw, 1.0 - t.alpha / A);
    }

    void setLowShelf (double sr, double freq, double gainDb) noexcept
    {
        const Trig t (sr, freq, 0.70710678);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double s = 2.0 * std::sqrt (A) * t.alpha;
        setRaw (A * ((A + 1.0) - (A - 1.0) * t.cosw + s),
                2.0 * A * ((A - 1.0) - (A + 1.0) * t.cosw),
                A * ((A + 1.0) - (A - 1.0) * t.cosw - s),
                (A + 1.0) + (A - 1.0) * t.cosw + s,
                -2.0 * ((A - 1.0) + (A + 1.0) * t.cosw),
                (A + 1.0) + (A - 1.0) * t.cosw - s);
    }

    void setHighShelf (double sr, double freq, double gainDb) noexcept
    {
        const Trig t (sr, freq, 0.70710678);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double s = 2.0 * std::sqrt (A) * t.alpha;
        setRaw (A * ((A + 1.0) + (A - 1.0) * t.cosw + s),
                -2.0 * A * ((A - 1.0) + (A + 1.0) * t.cosw),
                A * ((A + 1.0) + (A - 1.0) * t.cosw - s),
                (A + 1.0) - (A - 1.0) * t.cosw + s,
                2.0 * ((A - 1.0) - (A + 1.0) * t.cosw),
                (A + 1.0) - (A - 1.0) * t.cosw - s);
    }

private:
    struct Trig
    {
        double cosw, sinw, alpha;
        Trig (double sr, double f, double q) noexcept
        {
            f = std::min (std::max (f, 5.0), sr * 0.45);
            const double w0 = kTwoPi * f / sr;
            cosw  = std::cos (w0);
            sinw  = std::sin (w0);
            alpha = sinw / (2.0 * q);
        }
    };

    void setRaw (double nb0, double nb1, double nb2, double na0, double na1, double na2) noexcept
    {
        const double inv = 1.0 / na0;
        b0 = nb0 * inv; b1 = nb1 * inv; b2 = nb2 * inv;
        a1 = na1 * inv; a2 = na2 * inv;
    }
};

//==============================================================================
// Línea de retardo circular con interpolación lineal.
// read(d): muestra empujada hace d muestras (d = 1 es la última que entró). d >= 1.
class DelayBuf
{
public:
    void prepare (int maxDelaySamples)
    {
        int n = 4;
        while (n < maxDelaySamples + 4) n <<= 1;
        buf.assign ((size_t) n, 0.0f);
        mask = n - 1;
        w = 0;
    }

    void clear() noexcept
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        w = 0;
    }

    void push (float x) noexcept
    {
        buf[(size_t) w] = x;
        w = (w + 1) & mask;
    }

    float read (float d) const noexcept
    {
        const int   di   = (int) d;
        const float frac = d - (float) di;
        const int   i0   = (w - di) & mask;
        const int   i1   = (i0 - 1) & mask;
        return buf[(size_t) i0] * (1.0f - frac) + buf[(size_t) i1] * frac;
    }

    // Interpolación cúbica (Catmull-Rom). Requiere d >= 2.
    float readCubic (float d) const noexcept
    {
        const int   di = (int) d;
        const float f  = d - (float) di;
        const float y0 = buf[(size_t) ((w - di + 1) & mask)];
        const float y1 = buf[(size_t) ((w - di)     & mask)];
        const float y2 = buf[(size_t) ((w - di - 1) & mask)];
        const float y3 = buf[(size_t) ((w - di - 2) & mask)];
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }

private:
    std::vector<float> buf;
    int mask = 3;
    int w = 0;
};

//==============================================================================
// Compresor feed-forward con rodilla suave. Trabaja con el nivel pico enlazado (L/R).
class Compressor
{
public:
    void prepare (double sampleRate) { sr = sampleRate; reset(); }
    void reset() noexcept { grDb = 0.0f; }

    void setParams (float thresholdDb, float ratioIn, float attackMs, float releaseMs,
                    float kneeDbIn, float makeupDbIn) noexcept
    {
        thr    = thresholdDb;
        ratio  = std::max (ratioIn, 1.0f);
        knee   = std::max (kneeDbIn, 0.1f);
        makeup = makeupDbIn;
        atk = std::exp (-1.0f / (float) (0.001 * (double) attackMs  * sr));
        rel = std::exp (-1.0f / (float) (0.001 * (double) releaseMs * sr));
    }

    // Devuelve la ganancia lineal (incluye el makeup).
    float process (float level) noexcept
    {
        const float over  = gainToDb (level) - thr;
        const float slope = 1.0f - 1.0f / ratio;
        float target;

        if (2.0f * over < -knee)                    target = 0.0f;
        else if (2.0f * std::fabs (over) <= knee)   { const float t = over + 0.5f * knee; target = slope * t * t / (2.0f * knee); }
        else                                        target = slope * over;

        const float c = target > grDb ? atk : rel;
        grDb = target + c * (grDb - target);
        return dbToGain (makeup - grDb);
    }

    float getGrDb() const noexcept { return grDb; }

private:
    double sr = 48000.0;
    float thr = 0.0f, ratio = 1.0f, knee = 6.0f, makeup = 0.0f;
    float atk = 0.0f, rel = 0.0f, grDb = 0.0f;
};

//==============================================================================
// tanh con antialiasing por antiderivada (ADAA de 1er orden): sin latencia ni oversampling.
class AdaaTanh
{
public:
    void reset() noexcept { x1 = 0.0; }

    float process (float xin) noexcept
    {
        const double x  = (double) xin;
        const double dx = x - x1;
        double y;
        if (std::fabs (dx) < 1.0e-5) y = std::tanh (0.5 * (x + x1));
        else                         y = (logCosh (x) - logCosh (x1)) / dx;
        x1 = x;
        return (float) y;
    }

private:
    static double logCosh (double x) noexcept
    {
        const double a = std::fabs (x);
        return a + std::log1p (std::exp (-2.0 * a)) - 0.6931471805599453;
    }
    double x1 = 0.0;
};

//==============================================================================
// Limitador de pico (ataque instantáneo, release suave) a -0.3 dBFS.
class Limiter
{
public:
    void prepare (double sampleRate)
    {
        rel = std::exp (-1.0f / (float) (0.080 * sampleRate));
        reset();
    }
    void reset() noexcept { gain = 1.0f; }

    void process (float& l, float& r) noexcept
    {
        const float peak   = std::max (std::fabs (l), std::fabs (r));
        const float target = peak > ceiling ? ceiling / peak : 1.0f;
        if (target < gain) gain = target;
        else               gain = target + rel * (gain - target);
        l *= gain;
        r *= gain;
    }

private:
    float ceiling = 0.96605f;   // -0.3 dBFS
    float rel = 0.999f;
    float gain = 1.0f;
};

//==============================================================================
// Delay estéreo con filtros en el feedback (repeticiones más oscuras) y modo ping-pong.
class StereoDelay
{
public:
    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        maxDelay = 4.0f * sr;
        dl.prepare ((int) maxDelay + 8);
        dr.prepare ((int) maxDelay + 8);
        timeCoef = 1.0f - std::exp (-1.0f / (0.06f * sr));

        lpL.setLowPass (sampleRate, 4500.0);  lpR.copyCoefficientsFrom (lpL);
        hpL.setHighPass (sampleRate, 180.0);  hpR.copyCoefficientsFrom (hpL);
        reset();
    }

    void reset() noexcept
    {
        dl.clear(); dr.clear();
        lpL.reset(); lpR.reset(); hpL.reset(); hpR.reset();
        initTime = false;
    }

    void setTime (float samples) noexcept
    {
        target = clampf (samples, 2.0f, maxDelay);
        if (! initTime) { cur = target; initTime = true; }
    }

    void process (float inL, float inR, float fb, bool pingPong, float& outL, float& outR) noexcept
    {
        cur += (target - cur) * timeCoef;
        const float yl = dl.read (cur);
        const float yr = dr.read (cur);
        const float fl = hpL.process (lpL.process (yl)) * fb;
        const float fr = hpR.process (lpR.process (yr)) * fb;

        if (pingPong) { dl.push (0.5f * (inL + inR) + fr); dr.push (fl); }
        else          { dl.push (inL + fl);               dr.push (inR + fr); }

        outL = yl;
        outR = yr;
    }

private:
    float sr = 48000.0f, maxDelay = 192000.0f, timeCoef = 0.001f;
    float cur = 1000.0f, target = 1000.0f;
    bool initTime = false;
    DelayBuf dl, dr;
    Biquad lpL, lpR, hpL, hpR;
};

//==============================================================================
// Reverb FDN de 8 líneas (matriz Householder) con difusores allpass, damping y modulación.
class FdnReverb
{
public:
    static constexpr int N = 8;

    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        static const float lineMs[N] = { 29.7f, 37.1f, 41.1f, 43.7f, 53.3f, 61.7f, 71.3f, 79.1f };
        static const float lfoHz[N]  = { 0.11f, 0.17f, 0.23f, 0.29f, 0.13f, 0.19f, 0.31f, 0.37f };
        modDepth = 0.0005f * sr;

        for (int i = 0; i < N; ++i)
        {
            base[i] = lineMs[i] * 0.001f * sr;
            line[i].prepare ((int) (base[i] + modDepth) + 16);
            lfoInc[i]   = lfoHz[i] / sr;
            lfoPhase[i] = (float) i / (float) N;
        }

        static const float apMs[4] = { 5.3f, 7.9f, 11.7f, 16.1f };
        for (int i = 0; i < 4; ++i)
        {
            apLen[i] = (float) (int) (apMs[i] * 0.001f * sr);
            ap[i].prepare ((int) apLen[i] + 4);
        }

        lastT60 = -1.0f;
        setParams (2.0f, 8000.0f);
        reset();
    }

    void reset() noexcept
    {
        for (int i = 0; i < N; ++i) { line[i].clear(); dz[i] = 0.0f; }
        for (int i = 0; i < 4; ++i) ap[i].clear();
    }

    void setParams (float t60Sec, float dampHz) noexcept
    {
        if (std::fabs (t60Sec - lastT60) < 1.0e-6f && std::fabs (dampHz - lastDamp) < 1.0e-3f) return;
        lastT60 = t60Sec; lastDamp = dampHz;
        const float t60 = std::max (t60Sec, 0.05f);
        for (int i = 0; i < N; ++i)
            fb[i] = std::pow (10.0f, -3.0f * (base[i] / sr) / t60);
        dampA = 1.0f - std::exp (-(float) kTwoPi * std::min (dampHz, 0.45f * sr) / sr);
    }

    void process (float in, float& outL, float& outR) noexcept
    {
        float x = in;
        for (int i = 0; i < 4; ++i)
        {
            const float d = ap[i].read (apLen[i]);
            const float w = x + apG * d;
            ap[i].push (w);
            x = d - apG * w;
        }

        static const float sL[N] = { 1, -1, 1, -1, 1, -1, 1, -1 };
        static const float sR[N] = { 1, 1, -1, -1, 1, 1, -1, -1 };

        float v[N];
        float sum = 0.0f, oL = 0.0f, oR = 0.0f;

        for (int i = 0; i < N; ++i)
        {
            lfoPhase[i] += lfoInc[i];
            if (lfoPhase[i] >= 1.0f) lfoPhase[i] -= 1.0f;
            const float mod = std::sin (6.2831853f * lfoPhase[i]) * modDepth;

            float s = line[i].read (base[i] + mod);
            dz[i] += dampA * (s - dz[i]);
            s = dz[i] * fb[i];

            v[i] = s;
            sum += s;
            oL += sL[i] * s;
            oR += sR[i] * s;
        }

        const float k = 2.0f / (float) N;
        for (int i = 0; i < N; ++i)
            line[i].push (v[i] - k * sum + x * inGain);

        outL = oL * outScale;
        outR = oR * outScale;
    }

private:
    float sr = 48000.0f;
    float base[N] {}, lfoInc[N] {}, lfoPhase[N] {}, fb[N] {}, dz[N] {};
    DelayBuf line[N];
    DelayBuf ap[4];
    float apLen[4] {};
    float modDepth = 24.0f, dampA = 0.5f;
    float lastT60 = -1.0f, lastDamp = -1.0f;
    const float apG = 0.6f;
    const float inGain = 0.5f;
    const float outScale = 0.5f;
};

} // namespace tv
