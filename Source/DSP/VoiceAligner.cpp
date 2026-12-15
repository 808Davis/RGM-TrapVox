#include "VoiceAligner.h"

namespace tv
{

void VoiceAligner::prepare (double sampleRate)
{
    sr = (float) sampleRate;
    base = (int) std::lround (0.030 * sampleRate);
    envDecim = std::max (1, (int) std::lround (sampleRate / 1000.0));
    envK = 1.0f - std::exp (-1.0f / 12.0f);      // ~12 ms de suavizado (en pasos de 1 ms)
    slew = 0.003f;                               // 0.3 % = ~5 cents mientras suena

    buf[0].prepare (2 * base + 64);
    buf[1].prepare (2 * base + 64);

    dArr.assign ((size_t) kEnvSize, 0.0f);
    gArr.assign ((size_t) kEnvSize, 0.0f);
    dw.assign ((size_t) kWindow + 2 * kLagMax, 0.0f);
    gw.assign ((size_t) kWindow + 2 * kLagMax, 0.0f);
    reset();
}

void VoiceAligner::reset()
{
    buf[0].clear();
    buf[1].clear();
    std::fill (dArr.begin(), dArr.end(), 0.0f);
    std::fill (gArr.begin(), gArr.end(), 0.0f);
    envW = envCount = sinceEst = quietCount = filled = 0;
    accD = accG = envD = envG = 0.0f;
    dCur = targetDelay = (float) base;
    lastNcc = 0.0f;
    guideActive = false;
}

void VoiceAligner::envStep (float dubAbs, float guideAbs) noexcept
{
    envD += envK * (dubAbs - envD);
    envG += envK * (guideAbs - envG);
    dArr[(size_t) (envW & (kEnvSize - 1))] = envD;
    gArr[(size_t) (envW & (kEnvSize - 1))] = envG;
    ++envW;
    if (filled < kEnvSize) ++filled;

    quietCount = envD < 0.003f ? quietCount + 1 : 0;

    if (++sinceEst >= 100) { sinceEst = 0; estimate(); }
}

void VoiceAligner::estimate() noexcept
{
    const int M = kWindow + 2 * kLagMax;
    if (filled < M) return;

    for (int i = 0; i < M; ++i)
    {
        const size_t idx = (size_t) ((envW - M + i) & (kEnvSize - 1));
        dw[(size_t) i] = dArr[idx];
        gw[(size_t) i] = gArr[idx];
    }

    // Actividad de la guía y de la toma en la ventana
    double sg = 0.0, sd = 0.0;
    for (int i = 0; i < M; ++i) { sg += gw[(size_t) i]; sd += dw[(size_t) i]; }
    guideActive = (sg / M) > 0.0008;
    if (! guideActive || (sd / M) < 0.0008) return;

    // Medias
    double md = 0.0;
    for (int i = kLagMax; i < kLagMax + kWindow; ++i) md += dw[(size_t) i];
    md /= kWindow;

    double dd = 0.0;
    for (int i = kLagMax; i < kLagMax + kWindow; ++i) { const double v = dw[(size_t) i] - md; dd += v * v; }
    if (dd < 1.0e-12) return;

    // C(L) = sum_t g[t-L] * d[t]  (máximo en L = retraso de la toma respecto a la guía)
    double c[2 * kLagMax + 3];
    int bestIdx = -1;
    double bestVal = -2.0;

    for (int L = -kLagMax - 1; L <= kLagMax + 1; ++L)
    {
        double mg = 0.0;
        for (int i = kLagMax; i < kLagMax + kWindow; ++i) mg += gw[(size_t) (i - L)];
        mg /= kWindow;

        double gg = 0.0, gd = 0.0;
        for (int i = kLagMax; i < kLagMax + kWindow; ++i)
        {
            const double gv = gw[(size_t) (i - L)] - mg;
            gg += gv * gv;
            gd += gv * (dw[(size_t) i] - md);
        }
        const double ncc = gd / std::sqrt (gg * dd + 1.0e-30);
        c[L + kLagMax + 1] = ncc;
        if (L >= -kLagMax && L <= kLagMax && ncc > bestVal) { bestVal = ncc; bestIdx = L; }
    }

    lastNcc = (float) bestVal;
    if (bestVal < 0.30 || bestIdx < -kLagMax || bestIdx > kLagMax) return;

    // Refinamiento parabólico
    const double p = c[bestIdx - 1 + kLagMax + 1], q = c[bestIdx + kLagMax + 1], r = c[bestIdx + 1 + kLagMax + 1];
    const double den = p - 2.0 * q + r;
    const double Lf = (double) bestIdx + (std::fabs (den) > 1.0e-12 ? 0.5 * (p - r) / den : 0.0);

    // La toma va "Lf" ms tarde -> hay que quitarle retardo.
    const float want = (float) base - (float) Lf * (sr / 1000.0f);
    const float clamped = clampf (want, 1.0f, (float) (2 * base) - 1.0f);
    targetDelay += 0.6f * (clamped - targetDelay);
}

void VoiceAligner::process (float& l, float& r, float guide) noexcept
{
    accD += std::fabs (0.5f * (l + r));
    accG += std::fabs (guide);
    if (++envCount >= envDecim)
    {
        envStep (accD / (float) envDecim, accG / (float) envDecim);
        accD = accG = 0.0f;
        envCount = 0;
    }

    buf[0].push (l);
    buf[1].push (r);

    const float tgt = enabled ? targetDelay : (float) base;

    // Silencio sostenido (> 80 ms, más que el retardo máximo): se puede saltar sin que se oiga.
    if (quietCount > (int) (0.080f * 1000.0f)) dCur = tgt;
    else                                       dCur += clampf (tgt - dCur, -slew, slew);

    l = buf[0].readCubic (dCur + 1.0f);
    r = buf[1].readCubic (dCur + 1.0f);
}

} // namespace tv
