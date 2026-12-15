#pragma once

#include "Primitives.h"

namespace tv
{

// Afinador en tiempo real:
//   * detección de pitch YIN (sobre la señal mono, a ~24 kHz)
//   * cuantización a una tonalidad/escala con histéresis
//   * "retune speed" (0 = lento/natural ... 1 = instantáneo, efecto robótico)
//   * cambio de tono por doble línea de retardo con ventana pitch-sincrónica (2 periodos)
// Latencia fija: ver getLatencySamples().
class PitchCorrector
{
public:
    static constexpr int kNumScales = 6;

    void prepare (double sampleRate);
    void reset();
    int  getLatencySamples() const noexcept { return lat; }

    // key 0..11 (C..B), scale 0..5, speed 0..1 (1 = instantáneo), amount 0..1
    void setParams (int key, int scale, float speed, float amount) noexcept;

    void process (float& l, float& r) noexcept;

    // Notas MIDI (con decimales) o -1 si no hay voz detectada.
    float getDetectedMidi() const noexcept { return voicedTarget ? medianMidi : -1.0f; }
    float getTargetMidi()   const noexcept { return voicedTarget ? targetMidi : -1.0f; }

private:
    void  detect() noexcept;
    bool  inScale (int note) const noexcept;
    float pickTarget (float midi) noexcept;

    // ---- configuración
    float sr = 48000.0f, srD = 24000.0f;
    int   decim = 2, hopD = 128, tauMin = 26, tauMax = 344, yinW = 384;
    int   lat = 864;
    int   key = 0, scale = 0;
    float speed = 0.7f, amount = 0.0f, alpha = 0.5f;
    float ratioCoef = 0.01f, voicedCoef = 0.01f, wCoef = 0.0001f, ampCoef = 0.01f, f0Coef = 0.3f;

    // ---- detección
    std::vector<float> ring, x, cmnd;
    int   ringW = 0, ringMask = 0, decCount = 0, hopCount = 0;
    float decAcc = 0.0f;
    float hist[3] { 60.0f, 60.0f, 60.0f };
    int   histN = 0;
    float medianMidi = 60.0f, targetMidi = 60.0f, f0Smooth = 200.0f;
    int   lastTargetNote = 0, unvoicedHops = 1000;
    bool  haveTarget = false;

    // ---- corrección
    float corr = 0.0f;          // semitonos
    float ratioTarget = 1.0f, ratioSm = 1.0f;
    float voicedSm = 0.0f, ampSm = 0.0f;
    bool  voicedTarget = false;
    float wSm = 864.0f, wTarget = 864.0f, phase = 0.0f;

    DelayBuf buf[2];
};

} // namespace tv
