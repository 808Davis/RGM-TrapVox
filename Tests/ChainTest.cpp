// Pruebas offline de la cadena de voz (sin JUCE).
#include "../Source/DSP/VocalChain.h"

#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

using namespace tv;

static int failures = 0;

#define CHECK(cond, ...)                                      \
    do {                                                      \
        if (! (cond)) {                                       \
            ++failures;                                       \
            std::printf ("  FAIL: ");                         \
            std::printf (__VA_ARGS__);                        \
            std::printf ("\n");                               \
        }                                                     \
    } while (0)

static constexpr double kSr = 48000.0;

static int chainLatency()
{
    VocalChain c;
    c.prepare (kSr);
    return c.getLatencySamples();
}

// Parámetros "neutros": todo plano, sin efectos.
static VocalParams neutral()
{
    VocalParams p;
    p.inGainDb = 0; p.hpfHz = 20; p.comp = 0; p.punch = 0.5f; p.mudCut = 0;
    p.bodyDb = 0; p.presenceDb = 0; p.airDb = 0; p.drive = 0; p.deess = 0; p.doubler = 0;
    p.dlyMix = 0; p.dlyFeedback = 0; p.dlyPingPong = false; p.dlyTimeSec = 0.25f;
    p.rvbMix = 0; p.rvbPreMs = 0; p.duck = 0; p.limiter = false; p.outGainDb = 0;
    p.smash = 0; p.bright = 0; p.crisp = 0; p.tuneAmount = 0; p.alignOn = false;
    return p;
}

static void run (const VocalParams& p, std::vector<float>& l, std::vector<float>& r, int block = 512)
{
    VocalChain chain;
    chain.prepare (kSr);
    const int n = (int) l.size();
    for (int pos = 0; pos < n; pos += block)
    {
        const int len = std::min (block, n - pos);
        chain.process (l.data() + pos, r.data() + pos, len, p);
    }
}

static double rms (const std::vector<float>& v, size_t a, size_t b)
{
    double s = 0.0;
    for (size_t i = a; i < b && i < v.size(); ++i) s += (double) v[i] * v[i];
    return std::sqrt (s / (double) std::max<size_t> (1, b - a));
}

static double peak (const std::vector<float>& v)
{
    double m = 0.0;
    for (float x : v) m = std::max (m, (double) std::fabs (x));
    return m;
}

static bool allFinite (const std::vector<float>& v)
{
    for (float x : v) if (! std::isfinite (x)) return false;
    return true;
}

// Señal tipo voz: armónicos con vibrato + ráfagas de ruido agudo (sibilancia) + silencios.
static std::vector<float> makeVoice (double seconds, float level)
{
    const size_t n = (size_t) (seconds * kSr);
    std::vector<float> x (n);
    std::mt19937 rng (1234);
    std::normal_distribution<float> nd (0.0f, 1.0f);
    double ph = 0.0;
    float hpState = 0.0f;
    for (size_t i = 0; i < n; ++i)
    {
        const double t = (double) i / kSr;
        const double f0 = 180.0 * (1.0 + 0.01 * std::sin (2.0 * kPi * 5.0 * t));
        ph += 2.0 * kPi * f0 / kSr;
        float s = 0.0f;
        for (int h = 1; h <= 10; ++h) s += std::sin ((float) (h * ph)) / (float) h;
        const double gate = 0.5 + 0.5 * std::sin (2.0 * kPi * 1.5 * t);
        s *= (float) gate * 0.35f;

        // "s" sibilante: ruido filtrado pasa-altos, cada 1 s durante 120 ms
        const double ph1 = std::fmod (t, 1.0);
        float ss = 0.0f;
        const float nz = nd (rng);
        hpState += 0.35f * (nz - hpState);
        if (ph1 > 0.7 && ph1 < 0.82) ss = (nz - hpState) * 0.25f;

        x[i] = (s + ss) * level;
    }
    return x;
}

int main()
{
    std::printf ("TrapVox DSP tests @ %.0f Hz\n", kSr);

    // 1) Estabilidad con parámetros extremos
    {
        std::printf ("[1] estabilidad con parametros extremos\n");
        auto in = makeVoice (6.0, 1.0f);
        auto l = in, r = in;
        VocalParams p;
        p.inGainDb = 12; p.hpfHz = 300; p.comp = 1; p.punch = 1; p.mudCut = 1; p.bodyDb = 6;
        p.presenceDb = 9; p.airDb = 9; p.drive = 1; p.deess = 1; p.doubler = 1;
        p.dlyMix = 1; p.dlyFeedback = 0.9f; p.dlyPingPong = true; p.dlyTimeSec = 0.2f;
        p.rvbMix = 1; p.rvbSize = 1; p.rvbDamp = 0; p.rvbPreMs = 120; p.duck = 1;
        p.limiter = true; p.outGainDb = 12;
        run (p, l, r, 333);
        CHECK (allFinite (l) && allFinite (r), "salida no finita");
        CHECK (peak (l) <= 0.9661 + 1e-4 && peak (r) <= 0.9661 + 1e-4,
               "el limitador dejo pasar %.4f / %.4f", peak (l), peak (r));
        std::printf ("  pico L=%.4f R=%.4f\n", peak (l), peak (r));
    }

    // 2) Cadena neutra ~ transparente
    {
        std::printf ("[2] cadena neutra casi transparente\n");
        auto in = makeVoice (3.0, 0.5f);
        auto l = in, r = in;
        run (neutral(), l, r);
        const double a = rms (in, 48000, in.size()), b = rms (l, 48000, l.size());
        const double diffDb = 20.0 * std::log10 (b / a);
        std::printf ("  diferencia RMS: %.3f dB\n", diffDb);
        CHECK (std::fabs (diffDb) < 0.5, "la cadena neutra altera el nivel %.3f dB", diffDb);
    }

    // 3) Timing del delay (stereo, sin ping-pong)
    {
        std::printf ("[3] tiempo del delay\n");
        std::vector<float> l ((size_t) (2.0 * kSr), 0.0f), r = l;
        l[1000] = r[1000] = 0.5f;
        auto p = neutral();
        p.dlyMix = 1.0f; p.dlyTimeSec = 0.25f; p.dlyFeedback = 0.0f; p.dlyPingPong = false;
        run (p, l, r);
        // buscar el eco (ignorando el impulso directo)
        size_t best = 0; float bv = 0;
        for (size_t i = (size_t) chainLatency() + 5000; i < l.size(); ++i) if (std::fabs (l[i]) > bv) { bv = std::fabs (l[i]); best = i; }
        const long expected = 1000 + chainLatency() + (long) std::lround (0.25 * kSr);
        std::printf ("  eco en %zu (esperado %ld), nivel %.3f\n", best, expected, bv);
        CHECK (std::labs ((long) best - expected) <= 3, "eco fuera de tiempo");
        CHECK (bv > 0.3f, "eco demasiado bajo (%.3f)", bv);
    }

    // 4) Ping-pong: el segundo eco aparece en el canal contrario
    {
        std::printf ("[4] ping-pong\n");
        std::vector<float> l ((size_t) (2.0 * kSr), 0.0f), r = l;
        l[1000] = r[1000] = 0.5f;
        auto p = neutral();
        p.dlyMix = 1.0f; p.dlyTimeSec = 0.2f; p.dlyFeedback = 0.8f; p.dlyPingPong = true;
        run (p, l, r);
        const long d = (long) std::lround (0.2 * kSr);
        const long L0 = 1000 + chainLatency();
        auto at = [&] (const std::vector<float>& v, long c) { double m = 0; for (long i = c - 40; i <= c + 40; ++i) m = std::max (m, (double) std::fabs (v[(size_t) i])); return m; };
        const double l1 = at (l, L0 + d), r1 = at (r, L0 + d);
        const double l2 = at (l, L0 + 2 * d), r2 = at (r, L0 + 2 * d);
        std::printf ("  eco1 L=%.3f R=%.3f | eco2 L=%.3f R=%.3f\n", l1, r1, l2, r2);
        CHECK (l1 > 0.3 && r1 < 0.1, "primer eco deberia estar solo a la izquierda");
        CHECK (r2 > 0.05 && l2 < r2, "segundo eco deberia ir a la derecha");
    }

    // 5) Reverb: decae y es estable
    {
        std::printf ("[5] reverb: decaimiento\n");
        std::vector<float> l ((size_t) (14.0 * kSr), 0.0f), r = l;
        l[100] = r[100] = 0.5f;
        auto p = neutral();
        p.rvbMix = 1.0f; p.rvbSize = 0.5f; p.rvbDamp = 0.3f; p.rvbPreMs = 0.0f;
        run (p, l, r);
        const double e1 = rms (l, (size_t) (0.5 * kSr), (size_t) (0.75 * kSr));
        const double e2 = rms (l, (size_t) (1.5 * kSr), (size_t) (1.75 * kSr));
        const double e3 = rms (l, (size_t) (12.0 * kSr), (size_t) (14.0 * kSr));
        const double slope = (20.0 * std::log10 (e2 / e1)) / 1.0;  // dB/s (ventanas separadas 1 s)
        const double t60 = -60.0 / slope;
        std::printf ("  RMS 0.5s=%.5f  1.5s=%.5f  12s=%.7f  -> pendiente %.1f dB/s (RT60~%.2f s, objetivo ~%.2f s)\n",
                     e1, e2, e3, slope, t60, lerpf (0.4f, 4.5f, 0.5f));
        CHECK (e2 < e1, "la reverb no decae");
        CHECK (e3 < 1.0e-3, "la cola sigue demasiado alta tras 12 s");
        CHECK (t60 > 0.8 && t60 < 5.0, "RT60 fuera de rango (%.2f)", t60);
    }

    // 6) Calibración de niveles de FX con una voz sintetica
    {
        std::printf ("[6] niveles relativos de FX (voz sintetica)\n");
        auto in = makeVoice (8.0, 0.5f);
        auto lDry = in, rDry = in;
        auto p = neutral();
        run (p, lDry, rDry);
        const double dryRms = rms (lDry, 48000, lDry.size());

        auto lR = in, rR = in;
        auto pr = neutral(); pr.rvbMix = 1.0f; pr.rvbSize = 0.5f; pr.rvbPreMs = 30;
        run (pr, lR, rR);
        // el wet es lo que sobra tras restar el seco
        std::vector<float> wet (lR.size());
        for (size_t i = 0; i < wet.size(); ++i) wet[i] = lR[i] - lDry[i];
        std::printf ("  reverb (mix 100%%): wet/dry = %.2f dB\n", 20.0 * std::log10 (rms (wet, 48000, wet.size()) / dryRms));

        auto lD = in, rD = in;
        auto pd = neutral(); pd.dlyMix = 1.0f; pd.dlyFeedback = 0.4f; pd.dlyTimeSec = 0.3f;
        run (pd, lD, rD);
        for (size_t i = 0; i < wet.size(); ++i) wet[i] = lD[i] - lDry[i];
        std::printf ("  delay  (mix 100%%): wet/dry = %.2f dB\n", 20.0 * std::log10 (rms (wet, 48000, wet.size()) / dryRms));
    }

    // 7) Compresor: reduce el rango dinamico
    {
        std::printf ("[7] compresor\n");
        const size_t n = (size_t) (2.0 * kSr);
        std::vector<float> loud (n), quiet (n);
        for (size_t i = 0; i < n; ++i)
        {
            const float s = std::sin ((float) (2.0 * kPi * 440.0 * (double) i / kSr));
            loud[i] = 0.7f * s; quiet[i] = 0.05f * s;
        }
        auto p = neutral(); p.comp = 1.0f; p.punch = 0.2f;
        auto l1 = loud, r1 = loud, l2 = quiet, r2 = quiet;
        run (p, l1, r1); run (p, l2, r2);
        auto p0 = neutral();
        auto l3 = loud, r3 = loud, l4 = quiet, r4 = quiet;
        run (p0, l3, r3); run (p0, l4, r4);
        const double rangeOff = 20.0 * std::log10 (rms (l3, 48000, n) / rms (l4, 48000, n));
        const double rangeOn  = 20.0 * std::log10 (rms (l1, 48000, n) / rms (l2, 48000, n));
        std::printf ("  rango dinamico: sin comp %.1f dB -> con comp %.1f dB\n", rangeOff, rangeOn);
        CHECK (rangeOn < rangeOff - 6.0, "el compresor no reduce el rango");
    }

    // 8) De-esser: baja la sibilancia
    {
        std::printf ("[8] de-esser\n");
        const size_t n = (size_t) (2.0 * kSr);
        std::vector<float> x (n);
        for (size_t i = 0; i < n; ++i)
            x[i] = 0.25f * std::sin ((float) (2.0 * kPi * 7500.0 * (double) i / kSr))
                 + 0.2f  * std::sin ((float) (2.0 * kPi * 200.0  * (double) i / kSr));
        auto p0 = neutral(), p1 = neutral(); p1.deess = 1.0f;
        auto la = x, ra = x, lb = x, rb = x;
        run (p0, la, ra); run (p1, lb, rb);
        const double a = rms (la, 48000, n), b = rms (lb, 48000, n);
        std::printf ("  RMS sin de-esser %.4f -> con de-esser %.4f (%.1f dB)\n", a, b, 20.0 * std::log10 (b / a));
        CHECK (b < a * 0.85, "el de-esser casi no actua");
    }

    // 9) Ducking: con voz, los efectos bajan
    {
        std::printf ("[9] ducking de efectos\n");
        auto in = makeVoice (6.0, 0.5f);
        auto p = neutral(); p.rvbMix = 1.0f; p.rvbSize = 0.7f; p.rvbPreMs = 0;
        auto lA = in, rA = in, lB = in, rB = in;
        auto pA = p; pA.duck = 0.0f;
        auto pB = p; pB.duck = 1.0f;
        run (pA, lA, rA); run (pB, lB, rB);
        const double a = rms (lA, 48000, lA.size()), b = rms (lB, 48000, lB.size());
        std::printf ("  RMS sin duck %.4f -> con duck %.4f\n", a, b);
        CHECK (b < a, "el ducking no reduce el nivel");
    }

    // 10) Bloques de distintos tamaños dan el mismo resultado
    {
        std::printf ("[10] independencia del tamaño de bloque\n");
        auto in = makeVoice (2.0, 0.5f);
        VocalParams p;
        p.dlyMix = 0.4f; p.rvbMix = 0.4f; p.doubler = 0.5f;
        auto l1 = in, r1 = in, l2 = in, r2 = in;
        run (p, l1, r1, 64);
        run (p, l2, r2, 480);
        double maxDiff = 0;
        for (size_t i = 0; i < in.size(); ++i) maxDiff = std::max (maxDiff, (double) std::fabs (l1[i] - l2[i]));
        std::printf ("  diferencia maxima: %.2e\n", maxDiff);
        CHECK (maxDiff < 1.0e-3, "el resultado depende del tamaño de bloque (%.2e)", maxDiff);
    }


    // 11) Crisp: añade energía en agudos que no existía (excitador)
    {
        std::printf ("[11] crisp (excitador)\n");
        const size_t n = (size_t) (2.0 * kSr);
        std::vector<float> x (n);
        for (size_t i = 0; i < n; ++i)   // fundamental 3 kHz + graves; casi nada por encima de 8 kHz
            x[i] = 0.25f * std::sin ((float) (2.0 * kPi * 3000.0 * (double) i / kSr))
                 + 0.20f * std::sin ((float) (2.0 * kPi * 200.0  * (double) i / kSr));

        auto harm = [] (const std::vector<float>& v, double f)
        {
            double re = 0, im = 0;
            for (size_t i = 24000; i < v.size(); ++i) { const double w = 2.0 * kPi * f * (double) i / kSr; re += v[i] * std::cos (w); im += v[i] * std::sin (w); }
            return std::sqrt (re * re + im * im) / (double) (v.size() - 24000);
        };

        auto p0 = neutral(), p1 = neutral(); p1.crisp = 1.0f; p1.crispFreq = 3000.0f;
        auto la = x, ra = x, lb = x, rb = x;
        run (p0, la, ra); run (p1, lb, rb);
        const double a = harm (la, 6000.0) + harm (la, 9000.0);
        const double b = harm (lb, 6000.0) + harm (lb, 9000.0);
        const double fund0 = harm (la, 200.0), fund1 = harm (lb, 200.0);
        std::printf ("  armonicos 6k+9k: %.6f -> %.6f | graves 200 Hz: %.4f -> %.4f\n", a, b, fund0, fund1);
        CHECK (b > a * 50.0 + 0.001, "el excitador no genera armonicos agudos");
        CHECK (std::fabs (fund1 / fund0 - 1.0) < 0.05, "el excitador altera los graves");

        // tubo (pares) vs transistor (impares): 2º armónico (6 kHz) vs 3º (9 kHz)
        auto tone = [&] (float color)
        {
            auto p = neutral(); p.crisp = 1.0f; p.crispFreq = 3000.0f; p.crispColor = color;
            auto l = x, r = x; run (p, l, r);
            auto mag = [&] (double f)
            {
                double re = 0, im = 0;
                for (size_t i = 24000; i < l.size(); ++i) { const double w = 2.0 * kPi * f * (double) i / kSr; re += l[i] * std::cos (w); im += l[i] * std::sin (w); }
                return std::sqrt (re * re + im * im) / (double) (l.size() - 24000);
            };
            return std::pair<double, double> { mag (6000.0), mag (9000.0) };
        };
        const auto tube = tone (0.0f), trans = tone (1.0f);
        std::printf ("  tubo:       2º=%.5f 3º=%.5f (2º/3º = %.1f)\n", tube.first, tube.second, tube.first / (tube.second + 1e-12));
        std::printf ("  transistor: 2º=%.5f 3º=%.5f (2º/3º = %.1f)\n", trans.first, trans.second, trans.first / (trans.second + 1e-12));
        CHECK (tube.first / (tube.second + 1e-12) > 2.0 * trans.first / (trans.second + 1e-12),
               "tubo no favorece armonicos pares frente a transistor");
        CHECK (allFinite (lb) && allFinite (rb), "crisp no finito");
    }

    // 12) Smash: sube el nivel de pasajes suaves (densidad) sin pasarse en los fuertes
    {
        std::printf ("[12] smash\n");
        const size_t n = (size_t) (4.0 * kSr);
        std::vector<float> x (n);
        for (size_t i = 0; i < n; ++i)
        {
            const float amp = (i / 48000) % 2 == 0 ? 0.5f : 0.03f;
            x[i] = amp * std::sin ((float) (2.0 * kPi * 440.0 * (double) i / kSr));
        }
        auto p0 = neutral(), p1 = neutral(); p1.smash = 1.0f;
        auto la = x, ra = x, lb = x, rb = x;
        run (p0, la, ra); run (p1, lb, rb);
        const double loud0 = rms (la, 24000, 40000), soft0 = rms (la, 72000, 88000);
        const double loud1 = rms (lb, 24000, 40000), soft1 = rms (lb, 72000, 88000);
        const double r0 = 20.0 * std::log10 (loud0 / soft0), r1 = 20.0 * std::log10 (loud1 / soft1);
        std::printf ("  rango fuerte/suave: %.1f dB -> %.1f dB\n", r0, r1);
        CHECK (r1 < r0 - 3.0, "smash no reduce el rango");
        CHECK (allFinite (lb), "smash no finito");
    }

    // 13) Bright: inclina el espectro hacia agudos
    {
        std::printf ("[13] bright\n");
        std::mt19937 rng (5);
        std::normal_distribution<float> nd (0.0f, 0.1f);
        std::vector<float> x ((size_t) (2.0 * kSr));
        for (auto& s : x) s = nd (rng);
        auto p0 = neutral(), p1 = neutral(); p1.bright = 1.0f;
        auto la = x, ra = x, lb = x, rb = x;
        run (p0, la, ra); run (p1, lb, rb);
        auto band = [] (const std::vector<float>& v, bool high)
        {
            Biquad f; if (high) f.setHighPass (kSr, 6000.0); else f.setLowPass (kSr, 250.0);
            double s = 0; for (size_t i = 0; i < v.size(); ++i) { const float y = f.process (v[i]); if (i > 24000) s += (double) y * y; }
            return std::sqrt (s / (double) (v.size() - 24000));
        };
        const double hi = 20.0 * std::log10 (band (lb, true) / band (la, true));
        const double lo = 20.0 * std::log10 (band (lb, false) / band (la, false));
        std::printf ("  agudos %+.1f dB, graves %+.1f dB\n", hi, lo);
        CHECK (hi > 3.0, "bright no abre agudos");
        CHECK (lo < -0.5, "bright no recorta graves");
    }

    // 14) Afinación dentro de la cadena: la latencia declarada es la real
    {
        std::printf ("[14] afinacion dentro de la cadena\n");
        const size_t n = (size_t) (3.0 * kSr);
        std::vector<float> x (n);
        double ph = 0;
        for (size_t i = 0; i < n; ++i)
        {
            ph += 2.0 * kPi * 230.0 / kSr;
            float s = 0; for (int h = 1; h <= 12; ++h) s += std::sin ((float) std::fmod (h * ph, 2.0 * kPi)) / (float) h;
            x[i] = 0.15f * s;
        }
        auto p = neutral(); p.tuneAmount = 1.0f; p.tuneSpeed = 1.0f; p.tuneKey = 0; p.tuneScale = 0;
        auto l = x, r = x; run (p, l, r);

        const int lo = (int) (kSr / 233.0 * 0.9), hi = (int) (kSr / 233.0 * 1.1) + 1;
        const size_t a = (size_t) (2.2 * kSr), len = (size_t) (0.5 * kSr);
        std::vector<double> c ((size_t) hi + 3, 0.0);
        for (int lag = lo - 1; lag <= hi + 1; ++lag)
        {
            double xy = 0, xx = 0, yy = 0;
            for (size_t i = a; i < a + len; ++i) { const double u = l[i], v = l[i + (size_t) lag]; xy += u * v; xx += u * u; yy += v * v; }
            c[(size_t) lag] = xy / std::sqrt (xx * yy + 1e-30);
        }
        int best = lo; for (int lag = lo; lag <= hi; ++lag) if (c[(size_t) lag] > c[(size_t) best]) best = lag;
        const double q0 = c[(size_t) best - 1], q1 = c[(size_t) best], q2 = c[(size_t) best + 1];
        const double den = q0 - 2.0 * q1 + q2;
        const double f = kSr / ((double) best + (std::fabs (den) > 1e-12 ? 0.5 * (q0 - q2) / den : 0.0));
        std::printf ("  230 Hz -> %.2f Hz (objetivo 233.08), latencia total %d muestras\n", f, chainLatency());
        CHECK (std::fabs (1200.0 * std::log2 (f / 233.08)) < 10.0, "la afinacion no funciona dentro de la cadena");
        CHECK (chainLatency() == 864 + 1440, "latencia inesperada");
    }

    std::printf ("\n%s (%d fallos)\n", failures == 0 ? "TODO OK" : "HAY FALLOS", failures);
    return failures == 0 ? 0 : 1;
}
