#include "PitchCorrector.h"

namespace tv
{

namespace
{
    struct ScaleDef { int n; int deg[12]; };

    const ScaleDef kScales[PitchCorrector::kNumScales] =
    {
        { 12, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } },   // Chromatic
        {  7, { 0, 2, 4, 5, 7, 9, 11 } },                   // Major
        {  7, { 0, 2, 3, 5, 7, 8, 10 } },                   // Natural minor
        {  5, { 0, 3, 5, 7, 10 } },                         // Minor pentatonic
        {  5, { 0, 2, 4, 7, 9 } },                          // Major pentatonic
        {  7, { 0, 2, 3, 5, 7, 8, 11 } },                   // Harmonic minor
    };

    constexpr float kWMaxSec = 0.030f;
    constexpr float kLatSec  = 0.018f;
}

void PitchCorrector::prepare (double sampleRate)
{
    sr    = (float) sampleRate;
    decim = std::max (1, (int) std::lround (sampleRate / 24000.0));
    srD   = sr / (float) decim;
    hopD  = 128;
    tauMin = std::max (2, (int) (srD / 900.0f));
    tauMax = (int) (srD / 70.0f) + 1;
    yinW   = (int) (0.016f * srD);

    const int N = yinW + tauMax;
    x.assign ((size_t) N, 0.0f);
    cmnd.assign ((size_t) tauMax + 2, 1.0f);

    int rs = 1;
    while (rs < N + hopD + 8) rs <<= 1;
    ring.assign ((size_t) rs, 0.0f);
    ringMask = rs - 1;

    lat = (int) std::lround (kLatSec * sampleRate);
    const int maxD = (int) ((kLatSec + 0.5f * kWMaxSec + 0.008f) * sr);
    buf[0].prepare (maxD);
    buf[1].prepare (maxD);

    ratioCoef  = 1.0f - std::exp (-1.0f / (0.004f * sr));
    voicedCoef = 1.0f - std::exp (-1.0f / (0.008f * sr));
    wCoef      = 1.0f - std::exp (-1.0f / (0.250f * sr));
    ampCoef    = 1.0f - std::exp (-1.0f / (0.020f * sr));

    reset();
    setParams (key, scale, speed, amount);
}

void PitchCorrector::reset()
{
    std::fill (ring.begin(), ring.end(), 0.0f);
    buf[0].clear();
    buf[1].clear();
    ringW = decCount = hopCount = 0;
    decAcc = 0.0f;
    histN = 0;
    medianMidi = targetMidi = 60.0f;
    f0Smooth = 200.0f;
    unvoicedHops = 1000;
    haveTarget = false;
    corr = 0.0f;
    ratioTarget = ratioSm = 1.0f;
    voicedSm = ampSm = 0.0f;
    voicedTarget = false;
    wSm = wTarget = 0.018f * sr;
    phase = 0.0f;
}

void PitchCorrector::setParams (int k, int s, float spd, float amt) noexcept
{
    key    = std::min (std::max (k, 0), 11);
    scale  = std::min (std::max (s, 0), kNumScales - 1);
    speed  = clampf (spd, 0.0f, 1.0f);
    amount = clampf (amt, 0.0f, 1.0f);

    const float inv    = 1.0f - speed;
    const float tauMs  = 0.3f + 250.0f * inv * inv;
    const float hopMs  = 1000.0f * (float) (hopD * decim) / sr;
    alpha = 1.0f - std::exp (-hopMs / tauMs);
}

bool PitchCorrector::inScale (int note) const noexcept
{
    const int deg = (((note - key) % 12) + 12) % 12;
    const ScaleDef& s = kScales[scale];
    for (int i = 0; i < s.n; ++i)
        if (s.deg[i] == deg) return true;
    return false;
}

float PitchCorrector::pickTarget (float midi) noexcept
{
    const int center = (int) std::lround (midi);
    int best = center;
    float bestDist = 1.0e9f;
    for (int n = center - 3; n <= center + 3; ++n)
    {
        if (! inScale (n)) continue;
        const float d = std::fabs ((float) n - midi);
        if (d < bestDist) { bestDist = d; best = n; }
    }

    // Histéresis: no saltar de nota si la anterior sigue casi igual de cerca.
    if (haveTarget && best != lastTargetNote && inScale (lastTargetNote))
    {
        const float dPrev = std::fabs ((float) lastTargetNote - midi);
        if (dPrev < bestDist + 0.2f) best = lastTargetNote;
    }

    lastTargetNote = best;
    haveTarget = true;
    return (float) best;
}

void PitchCorrector::detect() noexcept
{
    const int N = yinW + tauMax;
    for (int i = 0; i < N; ++i)
        x[(size_t) i] = ring[(size_t) ((ringW - N + i) & ringMask)];

    // Puerta de nivel (RMS de la ventana)
    float e = 0.0f;
    for (int i = 0; i < N; ++i) e += x[(size_t) i] * x[(size_t) i];
    const bool loudEnough = std::sqrt (e / (float) N) > 0.002f;

    bool voiced = false;
    float f0 = 0.0f;

    if (loudEnough)
    {
        // YIN: función diferencia + media acumulada normalizada
        float run = 0.0f;
        cmnd[0] = 1.0f;
        const float* a = x.data();
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            const float* b = a + tau;
            float s = 0.0f;
            for (int j = 0; j < yinW; ++j) { const float d = a[j] - b[j]; s += d * d; }
            run += s;
            cmnd[(size_t) tau] = run > 1.0e-12f ? s * (float) tau / run : 1.0f;
        }

        int tau = -1;
        for (int t = tauMin; t < tauMax; ++t)
        {
            if (cmnd[(size_t) t] < 0.15f)
            {
                while (t + 1 < tauMax && cmnd[(size_t) (t + 1)] < cmnd[(size_t) t]) ++t;
                tau = t;
                break;
            }
        }
        if (tau < 0)
        {
            int best = tauMin;
            for (int t = tauMin; t < tauMax; ++t)
                if (cmnd[(size_t) t] < cmnd[(size_t) best]) best = t;
            if (cmnd[(size_t) best] < 0.30f) tau = best;
        }

        if (tau > 0)
        {
            float tauF = (float) tau;
            if (tau > 1 && tau < tauMax)
            {
                const float p = cmnd[(size_t) (tau - 1)], q = cmnd[(size_t) tau], r = cmnd[(size_t) (tau + 1)];
                const float den = p - 2.0f * q + r;
                if (std::fabs (den) > 1.0e-9f) tauF += 0.5f * (p - r) / den;
            }
            f0 = srD / tauF;
            voiced = f0 >= 70.0f && f0 <= 900.0f;
        }
    }

    if (voiced)
    {
        unvoicedHops = 0;
        const float midi = 69.0f + 12.0f * std::log2 (f0 / 440.0f);

        // Mediana de 3 para ignorar picos aislados
        if (histN == 0) { hist[0] = hist[1] = hist[2] = midi; }
        else            { hist[0] = hist[1]; hist[1] = hist[2]; hist[2] = midi; }
        ++histN;
        const float lo = std::min (hist[0], std::min (hist[1], hist[2]));
        const float hi = std::max (hist[0], std::max (hist[1], hist[2]));
        medianMidi = hist[0] + hist[1] + hist[2] - lo - hi;

        targetMidi = pickTarget (medianMidi);
        const float err = targetMidi - medianMidi;
        corr += (err - corr) * alpha;

        f0Smooth += (f0 - f0Smooth) * f0Coef;
        voicedTarget = true;

        ratioTarget = std::exp2 (amount * corr / 12.0f);

        // Ventana pitch-sincrónica: W = 2·k·P (≈ 20 ms)
        const float P = sr / f0Smooth;
        const float Wmax = kWMaxSec * sr;
        int k = std::max (1, (int) std::lround ((0.020f * sr) / (2.0f * P)));
        while (k > 1 && 2.0f * (float) k * P > Wmax) --k;
        wTarget = std::min (2.0f * (float) k * P, Wmax);
    }
    else
    {
        ++unvoicedHops;
        if (unvoicedHops > 8)                // ~45 ms de gracia
        {
            voicedTarget = false;
            corr *= 0.7f;
            ratioTarget = 1.0f;
            histN = 0;
        }
        if (unvoicedHops > 40) haveTarget = false;
    }
}

void PitchCorrector::process (float& l, float& r) noexcept
{
    buf[0].push (l);
    buf[1].push (r);

    // Alimentar el detector (mono, decimado)
    decAcc += 0.5f * (l + r);
    if (++decCount >= decim)
    {
        ring[(size_t) (ringW & ringMask)] = decAcc / (float) decim;
        ++ringW;
        decAcc = 0.0f;
        decCount = 0;
        if (++hopCount >= hopD) { hopCount = 0; detect(); }
    }

    ratioSm  += (ratioTarget - ratioSm) * ratioCoef;
    voicedSm += ((voicedTarget ? 1.0f : 0.0f) - voicedSm) * voicedCoef;
    ampSm    += ((amount > 0.001f ? 1.0f : 0.0f) - ampSm) * ampCoef;
    wSm      += (wTarget - wSm) * wCoef;

    phase += (1.0f - ratioSm) / wSm;
    if (phase >= 1.0f) phase -= 1.0f;
    else if (phase < 0.0f) phase += 1.0f;

    float p2 = phase + 0.5f;
    if (p2 >= 1.0f) p2 -= 1.0f;

    const float base = (float) lat - 0.5f * wSm;
    const float d1 = base + phase * wSm;
    const float d2 = base + p2 * wSm;
    const float w1 = 0.5f - 0.5f * std::cos (6.2831853f * phase);
    const float w2 = 1.0f - w1;
    const float g  = voicedSm * ampSm;

    float* io[2] = { &l, &r };
    for (int c = 0; c < 2; ++c)
    {
        const float dry = buf[c].read ((float) (lat + 1));
        if (g > 0.0005f)
        {
            const float wet = w1 * buf[c].readCubic (d1 + 1.0f) + w2 * buf[c].readCubic (d2 + 1.0f);
            *io[c] = dry + (wet - dry) * g;
        }
        else
        {
            *io[c] = dry;
        }
    }
}

} // namespace tv
