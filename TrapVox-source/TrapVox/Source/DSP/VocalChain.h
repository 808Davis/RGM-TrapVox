#pragma once

#include "Primitives.h"

namespace tv
{

// Orden de la cadena:
//   Input -> HPF -> Compresor -> EQ (mud / body / presence / air) -> Saturación (ADAA)
//         -> De-esser -> Doubler estéreo -> [Delay + Reverb con ducking] -> Output -> Limitador
struct VocalParams
{
    float inGainDb   = 0.0f;
    float hpfHz      = 80.0f;

    float comp       = 0.5f;   // 0..1  (macro: threshold + ratio + makeup)
    float punch      = 0.5f;   // 0..1  (ataque: 0 rápido ... 1 lento = más punch)

    float mudCut     = 0.2f;   // 0..1  (recorte en 300 Hz, hasta -6 dB)
    float bodyDb     = 0.0f;   // low shelf 150 Hz
    float presenceDb = 2.0f;   // peak 3.2 kHz
    float airDb      = 2.0f;   // high shelf 11 kHz

    float drive      = 0.2f;   // 0..1
    float deess      = 0.3f;   // 0..1
    float doubler    = 0.0f;   // 0..1

    float dlyMix      = 0.0f;  // 0..1 (curva cuadrática)
    float dlyFeedback = 0.35f; // 0..0.9
    float dlyTimeSec  = 0.4f;  // segundos (el procesador lo calcula desde el tempo)
    bool  dlyPingPong = true;

    float rvbMix     = 0.0f;   // 0..1 (curva cuadrática)
    float rvbSize    = 0.5f;   // 0..1  -> RT60 0.4 .. 4.5 s
    float rvbDamp    = 0.5f;   // 0..1  (0 brillante, 1 oscuro)
    float rvbPreMs   = 30.0f;  // 0..120 ms

    float duck       = 0.5f;   // 0..1  (los efectos bajan cuando canta la voz)

    bool  limiter    = true;
    float outGainDb  = 0.0f;
};

struct BlockMeters
{
    float inPeak  = 0.0f;   // lineal
    float outPeak = 0.0f;   // lineal
    float maxGrDb = 0.0f;   // reducción máxima del compresor (dB, positivo)
};

class VocalChain
{
public:
    void prepare (double sampleRate);
    void reset();

    // Procesa L/R in-place.
    BlockMeters process (float* left, float* right, int numSamples, const VocalParams& p);

private:
    static constexpr int kChunk = 32;

    struct Sm    { float v = 0.0f; bool init = false; };
    struct Gains { float in = 1.0f, out = 1.0f, drive = 0.0f, dbl = 0.0f, dly = 0.0f, rvb = 0.0f, duck = 0.0f; };

    float smooth (Sm& s, float target) noexcept;
    void  updateChunk (const VocalParams& p);
    void  processChunk (float* l, float* r, int len, const VocalParams& p, BlockMeters& m);

    double sr = 48000.0;
    float  chunkSmooth = 0.1f;
    bool   first = true;

    Sm sHpf, sComp, sPunch, sMud, sBody, sPres, sAir, sDeess, sFb, sRvbSize, sRvbDamp, sRvbPre,
       sIn, sOut, sDrive, sDbl, sDly, sRvb, sDuck;
    Gains prev, cur;

    Biquad hpf[2], mudF[2], bodyF[2], presF[2], airF[2], dc[2], deLp[2];
    Biquad rvHp;
    AdaaTanh sat[2];
    Compressor comp;
    Limiter limiter;
    StereoDelay delay;
    FdnReverb reverb;
    DelayBuf dbl, pre;

    float deEnv = 0.0f, deAtk = 0.9f, deRel = 0.99f, deThresh = 200.0f;
    float duckEnv = 0.0f, duckAtk = 0.9f, duckRel = 0.99f;
    float lfoA = 0.0f, lfoB = 0.37f, lfoIncA = 0.0f, lfoIncB = 0.0f;
    float fbNow = 0.35f, preSamp = 100.0f;
};

} // namespace tv
