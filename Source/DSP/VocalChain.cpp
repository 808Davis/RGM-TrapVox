#include "VocalChain.h"

namespace tv
{

void VocalChain::prepare (double sampleRate)
{
    sr = sampleRate;
    chunkSmooth = 1.0f - std::exp (-(float) kChunk / (float) (sr * 0.015));

    comp.prepare (sr);
    smashComp.prepare (sr);
    limiter.prepare (sr);
    delay.prepare (sr);
    reverb.prepare (sr);
    tune.prepare (sr);
    align.prepare (sr);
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
        exLim[c].setLowPass (sr, 17000.0);
    }
    rvHp.setHighPass (sr, 200.0);

    // Smash: compresión muy fuerte y rápida (solo para mezclar en paralelo)
    smashComp.setParams (-38.0f, 10.0f, 0.4f, 70.0f, 6.0f, 14.0f);

    reset();
}

void VocalChain::reset()
{
    for (int c = 0; c < 2; ++c)
    {
        hpf[c].reset(); mudF[c].reset(); bodyF[c].reset(); presF[c].reset(); airF[c].reset();
        brightHi[c].reset(); brightLo[c].reset(); dc[c].reset(); deLp[c].reset();
        exLp[c].reset(); exHp[c].reset(); exLim[c].reset();
        sat[c].reset(); exTube[c].reset(); exTrans[c].reset();
    }
    rvHp.reset();
    comp.reset();
    smashComp.reset();
    limiter.reset();
    delay.reset();
    reverb.reset();
    tune.reset();
    align.reset();
    dbl.clear();
    pre.clear();

    deEnv = duckEnv = 0.0f;
    lfoA = 0.0f; lfoB = 0.37f;

    for (Sm* s : { &sHpf, &sComp, &sPunch, &sMud, &sBody, &sPres, &sAir, &sBright, &sDeess, &sFb,
                   &sRvbSize, &sRvbDamp, &sRvbPre, &sIn, &sOut, &sDrive, &sDbl, &sDly, &sRvb, &sDuck,
                   &sCrisp, &sCrispF, &sColor, &sSmash, &sTuneSpeed, &sTuneAmt })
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

    // Afinación / alineación
    tune.setParams (p.tuneKey, p.tuneScale, smooth (sTuneSpeed, p.tuneSpeed), smooth (sTuneAmt, p.tuneAmount));
    align.setEnabled (p.alignOn);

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

    // Bright: inclinación espectral (agudos arriba, bajo-medios un poco abajo)
    {
        const double b = (double) smooth (sBright, p.bright);
        brightHi[0].setHighShelf (sr, 5000.0, 7.0 * b);
        brightHi[1].copyCoefficientsFrom (brightHi[0]);
        brightLo[0].setLowShelf (sr, 300.0, -2.0 * b);
        brightLo[1].copyCoefficientsFrom (brightLo[0]);
    }

    // Crisp (excitador): banda alta -> saturación -> solo armónicos agudos
    {
        const float f = smooth (sCrispF, p.crispFreq);
        exLp[0].setLowPass (sr, (double) f);
        exLp[1].copyCoefficientsFrom (exLp[0]);
        exHp[0].setHighPass (sr, (double) f * 0.6);
        exHp[1].copyCoefficientsFrom (exHp[0]);
        crispColorNow = smooth (sColor, p.crispColor);
    }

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
    cur.crisp = smooth (sCrisp, p.crisp);
    cur.smash = smooth (sSmash, p.smash);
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

void VocalChain::processChunk (float* l, float* r, const float* guide, int len, const VocalParams& p,
                               BlockMeters& m)
{
    const float invLen = 1.0f / (float) len;
    const bool  ping   = p.dlyPingPong;
    const float srF    = (float) sr;
    static const float tanhBias = std::tanh (0.5f);

    for (int i = 0; i < len; ++i)
    {
        const float t      = (float) (i + 1) * invLen;
        const float gIn    = lerpf (prev.in,    cur.in,    t);
        const float gOut   = lerpf (prev.out,   cur.out,   t);
        const float gDrv   = lerpf (prev.drive, cur.drive, t);
        const float gDbl   = lerpf (prev.dbl,   cur.dbl,   t);
        const float gDly   = lerpf (prev.dly,   cur.dly,   t);
        const float gRvb   = lerpf (prev.rvb,   cur.rvb,   t);
        const float gDuck  = lerpf (prev.duck,  cur.duck,  t);
        const float gCrisp = lerpf (prev.crisp, cur.crisp, t);
        const float gSmash = lerpf (prev.smash, cur.smash, t);

        float xl = l[i], xr = r[i];
        m.inPeak = std::max (m.inPeak, std::max (std::fabs (xl), std::fabs (xr)));

        // 0) Alineación con la guía (retardo variable)
        align.process (xl, xr, guide != nullptr ? guide[i] : 0.0f);

        xl *= gIn;
        xr *= gIn;

        // 1) HPF
        xl = hpf[0].process (xl);
        xr = hpf[1].process (xr);

        // 2) Afinación (latencia fija)
        tune.process (xl, xr);

        // 3) Compresor (detector enlazado)
        {
            const float g = comp.process (std::max (std::fabs (xl), std::fabs (xr)));
            xl *= g;
            xr *= g;
            m.maxGrDb = std::max (m.maxGrDb, comp.getGrDb());
        }

        // 4) EQ + Bright
        xl = airF[0].process (presF[0].process (bodyF[0].process (mudF[0].process (xl))));
        xr = airF[1].process (presF[1].process (bodyF[1].process (mudF[1].process (xr))));
        xl = brightLo[0].process (brightHi[0].process (xl));
        xr = brightLo[1].process (brightHi[1].process (xr));

        // 5) Saturación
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

        // 6) Crisp: excitador de armónicos (banda alta saturada, tubo <-> transistor)
        if (gCrisp > 0.0005f)
        {
            const float G = 6.0f;
            const float bl = xl - exLp[0].process (xl);
            const float br = xr - exLp[1].process (xr);

            const float tubeL  = exTube[0].process (bl * G + 0.5f) - tanhBias;
            const float tubeR  = exTube[1].process (br * G + 0.5f) - tanhBias;
            const float transL = exTrans[0].process (bl * G);
            const float transR = exTrans[1].process (br * G);

            float el = lerpf (tubeL, transL, crispColorNow) * (1.0f / G);
            float er = lerpf (tubeR, transR, crispColorNow) * (1.0f / G);
            el = exLim[0].process (exHp[0].process (el));
            er = exLim[1].process (exHp[1].process (er));

            xl += el * gCrisp * 1.6f;
            xr += er * gCrisp * 1.6f;
        }

        // 7) Smash: compresión paralela agresiva
        if (gSmash > 0.0005f)
        {
            const float g = smashComp.process (std::max (std::fabs (xl), std::fabs (xr)));
            const float dry = 1.0f - 0.25f * gSmash;
            const float wet = 0.5f * gSmash * g;
            xl *= dry + wet;
            xr *= dry + wet;
        }

        // 8) De-esser (resta de banda alta dinámica)
        {
            const float bl = xl - deLp[0].process (xl);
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

        // 9) Doubler estéreo (dos retardos modulados del mono)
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

        // 10) Ducking: nivel de la voz seca
        const float vl = std::max (std::fabs (xl), std::fabs (xr));
        {
            const float c = vl > duckEnv ? duckAtk : duckRel;
            duckEnv = vl + c * (duckEnv - vl);
        }
        const float duckOver = clampf ((gainToDb (duckEnv) + 45.0f) / 30.0f, 0.0f, 1.0f);
        const float duckGain = 1.0f - gDuck * duckOver * 0.85f;

        // 11) Delay
        float dyl = 0.0f, dyr = 0.0f;
        delay.process (xl, xr, fbNow, ping, dyl, dyr);

        // 12) Reverb (entrada: voz + parte del delay, filtrada y con pre-delay)
        float rin = 0.5f * (xl + xr) + 0.25f * gDly * (dyl + dyr);
        rin = rvHp.process (rin);
        const float preOut = pre.read (preSamp);
        pre.push (rin);
        float wl = 0.0f, wr = 0.0f;
        reverb.process (preOut, wl, wr);

        float ol  = xl + (dyl * gDly + wl * gRvb) * duckGain;
        float orr = xr + (dyr * gDly + wr * gRvb) * duckGain;

        // 13) Salida
        ol  *= gOut;
        orr *= gOut;
        if (p.limiter) limiter.process (ol, orr);

        l[i] = ol;
        r[i] = orr;
        m.outPeak = std::max (m.outPeak, std::max (std::fabs (ol), std::fabs (orr)));
    }

    m.alignMs   = align.getOffsetMs();
    m.guideSeen = align.guideSeen();
    m.detMidi   = tune.getDetectedMidi();
    m.tgtMidi   = tune.getTargetMidi();

    // Protección: si algo se vuelve inestable, silencio y reinicio.
    if (! std::isfinite (l[len - 1]) || ! std::isfinite (r[len - 1]))
    {
        reset();
        std::fill (l, l + len, 0.0f);
        std::fill (r, r + len, 0.0f);
    }
}

BlockMeters VocalChain::process (float* left, float* right, int numSamples, const VocalParams& p,
                                 const float* guide)
{
    BlockMeters m;
    int pos = 0;
    while (pos < numSamples)
    {
        const int len = std::min (kChunk, numSamples - pos);
        updateChunk (p);
        processChunk (left + pos, right + pos, guide != nullptr ? guide + pos : nullptr, len, p, m);
        pos += len;
    }
    return m;
}

} // namespace tv
