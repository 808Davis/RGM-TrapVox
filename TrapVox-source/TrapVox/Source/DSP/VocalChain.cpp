#include "VocalChain.h"

namespace tv
{

void VocalChain::prepare (double sampleRate)
{
    sr = sampleRate;
    chunkSmooth = 1.0f - std::exp (-(float) kChunk / (float) (sr * 0.015));

    comp.prepare (sr);
    limiter.prepare (sr);
    delay.prepare (sr);
    reverb.prepare (sr);
    dbl.prepare ((int) (0.05 * sr));
    pre.prepare ((int) (0.13 * sr));

    deAtk   = std::exp (-1.0f / (float) (0.0003 * sr));
    deRel   = std::exp (-1.0f / (float) (0.030  * sr));
    duckAtk = std::exp (-1.0f / (float) (0.004  * sr));
    duckRel = std::exp (-1.0f / (float) (0.200  * sr));

    lfoIncA = 0.43f / (float) sr;
    lfoIncB = 0.31f / (float) sr;

    for (int c = 0; c < 2; ++c)
    {
        dc[c].setHighPass (sr, 15.0);
        deLp[c].setLowPass (sr, 5500.0);
    }
    rvHp.setHighPass (sr, 200.0);

    reset();
}

void VocalChain::reset()
{
    for (int c = 0; c < 2; ++c)
    {
        hpf[c].reset(); mudF[c].reset(); bodyF[c].reset(); presF[c].reset();
        airF[c].reset(); dc[c].reset(); deLp[c].reset(); sat[c].reset();
    }
    rvHp.reset();
    comp.reset();
    limiter.reset();
    delay.reset();
    reverb.reset();
    dbl.clear();
    pre.clear();

    deEnv = duckEnv = 0.0f;
    lfoA = 0.0f; lfoB = 0.37f;

    for (Sm* s : { &sHpf, &sComp, &sPunch, &sMud, &sBody, &sPres, &sAir, &sDeess, &sFb,
                   &sRvbSize, &sRvbDamp, &sRvbPre, &sIn, &sOut, &sDrive, &sDbl, &sDly, &sRvb, &sDuck })
        s->init = false;

    first = true;
}

float VocalChain::smooth (Sm& s, float target) noexcept
{
    if (! s.init) { s.v = target; s.init = true; }
    else          { s.v += (target - s.v) * chunkSmooth; }
    return s.v;
}

void VocalChain::updateChunk (const VocalParams& p)
{
    const float srF = (float) sr;

    // HPF
    hpf[0].setHighPass (sr, smooth (sHpf, p.hpfHz));
    hpf[1].copyCoefficientsFrom (hpf[0]);

    // Compresor (macro)
    {
        const float c     = smooth (sComp, p.comp);
        const float punch = smooth (sPunch, p.punch);
        const float thr   = lerpf (-8.0f, -32.0f, c);
        const float ratio = c < 0.001f ? 1.0f : lerpf (1.5f, 8.0f, c);
        const float makeup = c < 0.001f ? 0.0f : 0.35f * (-thr) * (1.0f - 1.0f / ratio);
        const float attackMs = 0.5f * std::pow (70.0f, punch);   // 0.5 .. 35 ms
        comp.setParams (thr, ratio, attackMs, 100.0f, 8.0f, makeup);
    }

    // EQ
    mudF[0].setPeak (sr, 300.0, 1.0, -6.0 * (double) smooth (sMud, p.mudCut));
    mudF[1].copyCoefficientsFrom (mudF[0]);
    bodyF[0].setLowShelf (sr, 150.0, (double) smooth (sBody, p.bodyDb));
    bodyF[1].copyCoefficientsFrom (bodyF[0]);
    presF[0].setPeak (sr, 3200.0, 0.8, (double) smooth (sPres, p.presenceDb));
    presF[1].copyCoefficientsFrom (presF[0]);
    airF[0].setHighShelf (sr, 11000.0, (double) smooth (sAir, p.airDb));
    airF[1].copyCoefficientsFrom (airF[0]);

    // De-esser
    {
        const float a = smooth (sDeess, p.deess);
        deThresh = a < 0.001f ? 200.0f : lerpf (-20.0f, -42.0f, a);
    }

    // Ganancias (se interpolan dentro del chunk)
    prev = cur;
    cur.in    = dbToGain (smooth (sIn,  p.inGainDb));
    cur.out   = dbToGain (smooth (sOut, p.outGainDb));
    cur.drive = smooth (sDrive, p.drive);
    cur.dbl   = smooth (sDbl,   p.doubler);
    const float dm = smooth (sDly, p.dlyMix);
    const float rm = smooth (sRvb, p.rvbMix);
    cur.dly   = dm * dm;
    cur.rvb   = rm * rm;
    cur.duck  = smooth (sDuck, p.duck);
    if (first) { prev = cur; first = false; }

    // Efectos
    fbNow = smooth (sFb, p.dlyFeedback);
    delay.setTime ((float) (p.dlyTimeSec * sr));

    const float size = smooth (sRvbSize, p.rvbSize);
    const float damp = smooth (sRvbDamp, p.rvbDamp);
    reverb.setParams (lerpf (0.4f, 4.5f, size),
                      1800.0f * std::pow (14000.0f / 1800.0f, 1.0f - damp));
    preSamp = clampf (smooth (sRvbPre, p.rvbPreMs) * 0.001f * srF, 2.0f, 0.125f * srF);
}

void VocalChain::processChunk (float* l, float* r, int len, const VocalParams& p, BlockMeters& m)
{
    const float invLen = 1.0f / (float) len;
    const bool  ping   = p.dlyPingPong;
    const float srF    = (float) sr;

    for (int i = 0; i < len; ++i)
    {
        const float t     = (float) (i + 1) * invLen;
        const float gIn   = lerpf (prev.in,    cur.in,    t);
        const float gOut  = lerpf (prev.out,   cur.out,   t);
        const float gDrv  = lerpf (prev.drive, cur.drive, t);
        const float gDbl  = lerpf (prev.dbl,   cur.dbl,   t);
        const float gDly  = lerpf (prev.dly,   cur.dly,   t);
        const float gRvb  = lerpf (prev.rvb,   cur.rvb,   t);
        const float gDuck = lerpf (prev.duck,  cur.duck,  t);

        float xl = l[i], xr = r[i];
        m.inPeak = std::max (m.inPeak, std::max (std::fabs (xl), std::fabs (xr)));
        xl *= gIn;
        xr *= gIn;

        // 1) HPF
        xl = hpf[0].process (xl);
        xr = hpf[1].process (xr);

        // 2) Compresor (detector enlazado)
        {
            const float g = comp.process (std::max (std::fabs (xl), std::fabs (xr)));
            xl *= g;
            xr *= g;
            m.maxGrDb = std::max (m.maxGrDb, comp.getGrDb());
        }

        // 3) EQ
        xl = airF[0].process (presF[0].process (bodyF[0].process (mudF[0].process (xl))));
        xr = airF[1].process (presF[1].process (bodyF[1].process (mudF[1].process (xr))));

        // 4) Saturación
        if (gDrv > 0.0005f)
        {
            const float G      = 1.0f + gDrv * 8.0f;
            const float bias   = 0.12f * gDrv;
            const float makeup = 0.3f / std::tanh (0.3f * G);
            const float tb     = std::tanh (bias);
            const float wl = (sat[0].process (xl * G + bias) - tb) * makeup;
            const float wr = (sat[1].process (xr * G + bias) - tb) * makeup;
            xl += (wl - xl) * gDrv;
            xr += (wr - xr) * gDrv;
        }
        xl = dc[0].process (xl);
        xr = dc[1].process (xr);

        // 5) De-esser (resta de banda alta dinámica)
        {
            const float bl = xl - deLp[0].process (xl);   // banda alta complementaria (fase ~0 arriba)
            const float br = xr - deLp[1].process (xr);
            const float lvl = std::max (std::fabs (bl), std::fabs (br));
            const float c = lvl > deEnv ? deAtk : deRel;
            deEnv = lvl + c * (deEnv - lvl);

            const float over = gainToDb (deEnv) - deThresh;
            if (over > 0.0f)
            {
                const float grDb = std::min (over * 0.8f, 14.0f);
                const float k = 1.0f - dbToGain (-grDb);
                xl -= bl * k;
                xr -= br * k;
            }
        }

        // 6) Doubler estéreo (dos retardos modulados del mono)
        {
            const float mono = 0.5f * (xl + xr);
            lfoA += lfoIncA; if (lfoA >= 1.0f) lfoA -= 1.0f;
            lfoB += lfoIncB; if (lfoB >= 1.0f) lfoB -= 1.0f;
            const float dA = (13.0f + 0.9f * std::sin (6.2831853f * lfoA)) * 0.001f * srF;
            const float dB = (21.0f + 1.2f * std::sin (6.2831853f * lfoB)) * 0.001f * srF;
            const float yA = dbl.read (dA);
            const float yB = dbl.read (dB);
            dbl.push (mono);
            xl += yA * gDbl * 0.75f;
            xr += yB * gDbl * 0.75f;
        }

        // 7) Ducking: nivel de la voz seca
        const float vl = std::max (std::fabs (xl), std::fabs (xr));
        {
            const float c = vl > duckEnv ? duckAtk : duckRel;
            duckEnv = vl + c * (duckEnv - vl);
        }
        const float duckOver = clampf ((gainToDb (duckEnv) + 45.0f) / 30.0f, 0.0f, 1.0f);
        const float duckGain = 1.0f - gDuck * duckOver * 0.85f;

        // 8) Delay
        float dyl = 0.0f, dyr = 0.0f;
        delay.process (xl, xr, fbNow, ping, dyl, dyr);

        // 9) Reverb (entrada: voz + parte del delay, filtrada y con pre-delay)
        float rin = 0.5f * (xl + xr) + 0.25f * gDly * (dyl + dyr);
        rin = rvHp.process (rin);
        const float preOut = pre.read (preSamp);
        pre.push (rin);
        float wl = 0.0f, wr = 0.0f;
        reverb.process (preOut, wl, wr);

        float ol = xl + (dyl * gDly + wl * gRvb) * duckGain;
        float orr = xr + (dyr * gDly + wr * gRvb) * duckGain;

        // 10) Salida
        ol  *= gOut;
        orr *= gOut;
        if (p.limiter) limiter.process (ol, orr);

        l[i] = ol;
        r[i] = orr;
        m.outPeak = std::max (m.outPeak, std::max (std::fabs (ol), std::fabs (orr)));
    }

    // Protección: si algo se vuelve inestable, silencio y reinicio.
    if (! std::isfinite (l[len - 1]) || ! std::isfinite (r[len - 1]))
    {
        reset();
        std::fill (l, l + len, 0.0f);
        std::fill (r, r + len, 0.0f);
    }
}

BlockMeters VocalChain::process (float* left, float* right, int numSamples, const VocalParams& p)
{
    BlockMeters m;
    int pos = 0;
    while (pos < numSamples)
    {
        const int len = std::min (kChunk, numSamples - pos);
        updateChunk (p);
        processChunk (left + pos, right + pos, len, p, m);
        pos += len;
    }
    return m;
}

} // namespace tv
