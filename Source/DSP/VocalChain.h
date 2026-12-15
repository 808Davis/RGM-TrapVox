#pragma once

#include "Primitives.h"
#include "PitchCorrector.h"
#include "VoiceAligner.h"

namespace tv
{

// Orden de la cadena:
//   Input -> Align (sidechain) -> Gain -> HPF -> Tune -> Compresor -> EQ (mud/body/presence/air/bright)
//         -> Drive -> Crisp (excitador) -> Smash (compresión paralela) -> De-esser -> Doubler
//         -> [ Delay + Reverb con ducking ] -> Output -> Limitador
struct VocalParams
{
    float inGainDb   = 0.0f;
    float hpfHz      = 80.0f;

    // Afinación
    int   tuneKey    = 0;      // 0..11 (C..B)
    int   tuneScale  = 0;      // 0..5
    float tuneSpeed  = 0.7f;   // 0..1 (1 = instantáneo)
    float tuneAmount = 0.0f;   // 0..1 (0 = apagado)

    // Alineación con la guía (sidechain)
    bool  alignOn    = false;

    float comp       = 0.5f;   // 0..1  (macro: threshold + ratio + makeup)
    float punch      = 0.5f;   // 0..1  (ataque: 0 rápido ... 1 lento = más punch)
    float smash      = 0.0f;   // 0..1  (compresión paralela agresiva)

    float mudCut     = 0.2f;   // 0..1  (recorte en 300 Hz, hasta -6 dB)
    float bodyDb     = 0.0f;   // low shelf 150 Hz
    float presenceDb = 2.0f;   // peak 3.2 kHz
    float airDb      = 2.0f;   // high shelf 11 kHz
    float bright     = 0.0f;   // 0..1  (inclinación hacia agudos)

    float drive      = 0.2f;   // 0..1
    float crisp      = 0.0f;   // 0..1  (excitador de armónicos)
    float crispFreq  = 4500.0f;// Hz
    float crispColor = 0.5f;   // 0 = tubo (armónicos pares) ... 1 = transistor (impares)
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
    float inPeak   = 0.0f;    // lineal
    float outPeak  = 0.0f;    // lineal
    float maxGrDb  = 0.0f;    // reducción máxima del compresor (dB, positivo)
    float alignMs  = 0.0f;    // desplazamiento actual del alineador
    bool  guideSeen = false;  // hay voz guía por el sidechain
    float detMidi  = -1.0f;   // nota detectada (MIDI con decimales) o -1
    float tgtMidi  = -1.0f;   // nota objetivo o -1
};

class VocalChain
{
public:
    void prepare (double sampleRate);
    void reset();

    // Latencia total que hay que informar al host (afinador + alineador).
    int getLatencySamples() const noexcept { return align.getLatencySamples() + tune.getLatencySamples(); }

    // Procesa L/R in-place. "guide" es la voz guía mono (sidechain) o nullptr.
    BlockMeters process (float* left, float* right, int numSamples, const VocalParams& p,
                         const float* guide = nullptr);

private:
    static constexpr int kChunk = 32;

    struct Sm    { float v = 0.0f; bool init = false; };
    struct Gains { float in = 1.0f, out = 1.0f, drive = 0.0f, dbl = 0.0f, dly = 0.0f, rvb = 0.0f,
                         duck = 0.0f, crisp = 0.0f, smash = 0.0f; };

    float smooth (Sm& s, float target) noexcept;
    void  updateChunk (const VocalParams& p);
    void  processChunk (float* l, float* r, const float* guide, int len, const VocalParams& p, BlockMeters& m);

    double sr = 48000.0;
    float  chunkSmooth = 0.1f;
    bool   first = true;

    Sm sHpf, sComp, sPunch, sMud, sBody, sPres, sAir, sBright, sDeess, sFb, sRvbSize, sRvbDamp, sRvbPre,
       sIn, sOut, sDrive, sDbl, sDly, sRvb, sDuck, sCrisp, sCrispF, sColor, sSmash, sTuneSpeed, sTuneAmt;
    Gains prev, cur;

    Biquad hpf[2], mudF[2], bodyF[2], presF[2], airF[2], brightHi[2], brightLo[2], dc[2], deLp[2];
    Biquad exLp[2], exHp[2], exLim[2];
    Biquad rvHp;
    AdaaTanh sat[2], exTube[2], exTrans[2];
    Compressor comp, smashComp;
    Limiter limiter;
    StereoDelay delay;
    FdnReverb reverb;
    PitchCorrector tune;
    VoiceAligner align;
    DelayBuf dbl, pre;

    float crispAmt = 0.0f, crispColorNow = 0.5f;
    float deEnv = 0.0f, deAtk = 0.9f, deRel = 0.99f, deThresh = 200.0f;
    float duckEnv = 0.0f, duckAtk = 0.9f, duckRel = 0.99f;
    float lfoA = 0.0f, lfoB = 0.37f, lfoIncA = 0.0f, lfoIncB = 0.0f;
    float fbNow = 0.35f, preSamp = 100.0f;
};

} // namespace tv
