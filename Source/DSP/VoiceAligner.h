#pragma once

#include "Primitives.h"

namespace tv
{

// Alinea en el tiempo una toma (doble/coro) con una voz guía que llega por sidechain.
//   * compara las envolventes de amplitud (1 kHz) de la toma y de la guía
//   * busca el desfase de máxima correlación (±30 ms) cada 100 ms
//   * aplica ese desfase con un retardo variable; mientras suena la toma solo se mueve
//     muy despacio (sin cambiar el tono), y en los silencios salta directo
// Latencia fija: 30 ms (margen para poder adelantar la toma).
class VoiceAligner
{
public:
    void prepare (double sampleRate);
    void reset();

    int   getLatencySamples() const noexcept { return base; }
    void  setEnabled (bool on) noexcept { enabled = on; }

    // l/r: toma (in-place). guide: muestra mono de la voz guía (0 si no hay).
    void process (float& l, float& r, float guide) noexcept;

    // Desplazamiento actual de la toma en ms (negativo = la adelanta).
    float getOffsetMs() const noexcept { return (dCur - (float) base) * 1000.0f / sr; }
    float getCorrelation() const noexcept { return lastNcc; }
    bool  guideSeen() const noexcept { return guideActive; }

private:
    void envStep (float dubAbs, float guideAbs) noexcept;
    void estimate() noexcept;

    static constexpr int kLagMax = 30;      // ms (muestras de envolvente)
    static constexpr int kWindow = 1500;    // ms de correlación
    static constexpr int kEnvSize = 4096;   // potencia de 2 >= kWindow + 2*kLagMax

    float sr = 48000.0f;
    int   base = 1440;
    int   envDecim = 48, envCount = 0, sinceEst = 0, quietCount = 0, filled = 0;
    float accD = 0.0f, accG = 0.0f, envD = 0.0f, envG = 0.0f;
    float envK = 0.08f;
    bool  enabled = false, guideActive = false;

    std::vector<float> dArr, gArr, dw, gw;
    int envW = 0;

    float dCur = 1440.0f, targetDelay = 1440.0f, slew = 0.003f, lastNcc = 0.0f;
    DelayBuf buf[2];
};

} // namespace tv
