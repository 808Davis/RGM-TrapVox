// Pruebas offline del afinador (sin JUCE).
#include "../Source/DSP/PitchCorrector.h"

#include <cstdio>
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

// Tono "vocal": 12 armónicos con caída 1/h. freqAt(t) en Hz.
template <typename F>
static std::vector<float> makeTone (double seconds, F freqAt, float amp = 0.3f)
{
    const size_t n = (size_t) (seconds * kSr);
    std::vector<float> x (n);
    double ph = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        ph += 2.0 * kPi * freqAt ((double) i / kSr) / kSr;
        float s = 0.0f;
        for (int h = 1; h <= 12; ++h) s += std::sin ((float) std::fmod (h * ph, 2.0 * kPi)) / (float) h;
        x[i] = s * amp * 0.5f;
    }
    return x;
}

static std::vector<float> runTune (const std::vector<float>& in, int key, int scale, float speed, float amount,
                                   int* latOut = nullptr)
{
    PitchCorrector pc;
    pc.prepare (kSr);
    pc.setParams (key, scale, speed, amount);
    if (latOut) *latOut = pc.getLatencySamples();
    std::vector<float> out (in.size());
    for (size_t i = 0; i < in.size(); ++i)
    {
        float l = in[i], r = in[i];
        pc.process (l, r);
        out[i] = l;
    }
    return out;
}

// Pitch por autocorrelación normalizada en torno a "expect".
static double measureHz (const std::vector<float>& v, size_t start, size_t len, double expect)
{
    const int lo = (int) (kSr / expect * 0.85), hi = (int) (kSr / expect * 1.15) + 1;
    std::vector<double> c ((size_t) hi + 3, 0.0);
    for (int lag = lo - 1; lag <= hi + 1; ++lag)
    {
        double xy = 0, xx = 0, yy = 0;
        for (size_t i = start; i < start + len; ++i)
        {
            const double a = v[i], b = v[i + (size_t) lag];
            xy += a * b; xx += a * a; yy += b * b;
        }
        c[(size_t) lag] = xy / std::sqrt (xx * yy + 1e-30);
    }
    int best = lo;
    for (int lag = lo; lag <= hi; ++lag) if (c[(size_t) lag] > c[(size_t) best]) best = lag;
    const double p = c[(size_t) best - 1], q = c[(size_t) best], r = c[(size_t) best + 1];
    const double den = p - 2.0 * q + r;
    const double lagF = (double) best + (std::fabs (den) > 1e-12 ? 0.5 * (p - r) / den : 0.0);
    return kSr / lagF;
}

static double cents (double f, double ref) { return 1200.0 * std::log2 (f / ref); }

static double rms (const std::vector<float>& v, size_t a, size_t b)
{
    double s = 0.0;
    for (size_t i = a; i < b; ++i) s += (double) v[i] * v[i];
    return std::sqrt (s / (double) (b - a));
}

int main()
{
    std::printf ("TrapVox pitch tests @ %.0f Hz\n", kSr);

    // 1) Latencia y camino seco exacto cuando amount = 0
    {
        std::printf ("[1] latencia y camino seco\n");
        auto in = makeTone (1.0, [] (double) { return 200.0; });
        int lat = 0;
        auto out = runTune (in, 0, 0, 1.0f, 0.0f, &lat);
        double maxDiff = 0;
        for (size_t i = (size_t) lat; i < in.size(); ++i)
            maxDiff = std::max (maxDiff, (double) std::fabs (out[i] - in[i - (size_t) lat]));
        std::printf ("  latencia = %d muestras (%.1f ms), diferencia maxima = %.2e\n", lat, 1000.0 * lat / kSr, maxDiff);
        CHECK (maxDiff < 1e-6, "con amount=0 la salida no es el original retardado");
    }

    // 2) Snap cromático
    {
        std::printf ("[2] cromatico: 230 Hz -> 233.08 Hz (A#3)\n");
        auto in = makeTone (3.0, [] (double) { return 230.0; });
        auto out = runTune (in, 0, 0, 1.0f, 1.0f);
        const double f = measureHz (out, (size_t) (2.0 * kSr), (size_t) (0.5 * kSr), 233.0);
        std::printf ("  salida = %.2f Hz (%.1f cents de 233.08)\n", f, cents (f, 233.08));
        CHECK (std::fabs (cents (f, 233.08)) < 8.0, "no cayo en la nota (%.1f cents)", cents (f, 233.08));
    }

    // 3) La escala importa: La mayor
    {
        std::printf ("[3] La mayor: 231 Hz -> 220 Hz (A3), no A#3\n");
        auto in = makeTone (3.0, [] (double) { return 231.0; });
        auto out = runTune (in, 9, 1, 1.0f, 1.0f);
        const double f = measureHz (out, (size_t) (2.0 * kSr), (size_t) (0.5 * kSr), 222.0);
        std::printf ("  salida = %.2f Hz (%.1f cents de 220)\n", f, cents (f, 220.0));
        CHECK (std::fabs (cents (f, 220.0)) < 8.0, "escala ignorada (%.1f cents)", cents (f, 220.0));
    }

    // 4) Do pentatónica menor: 190 Hz -> G3 (196 Hz)
    {
        std::printf ("[4] Do pent. menor: 190 Hz -> 196 Hz (G3)\n");
        auto in = makeTone (3.0, [] (double) { return 190.0; });
        auto out = runTune (in, 0, 3, 1.0f, 1.0f);
        const double f = measureHz (out, (size_t) (2.0 * kSr), (size_t) (0.5 * kSr), 195.0);
        std::printf ("  salida = %.2f Hz (%.1f cents de 196.00)\n", f, cents (f, 196.0));
        CHECK (std::fabs (cents (f, 196.0)) < 8.0, "no cayo en G3 (%.1f cents)", cents (f, 196.0));
    }

    // 5) Vibrato: con speed=1 se aplana; con speed bajo se conserva parte
    {
        std::printf ("[5] vibrato +-40 cents sobre A3\n");
        auto vib = [] (double t) { return 220.0 * std::pow (2.0, 0.4 / 12.0 * std::sin (2.0 * kPi * 5.5 * t)); };
        auto in = makeTone (4.0, vib);

        auto spread = [&] (const std::vector<float>& v)
        {
            double s = 0, s2 = 0; int n = 0;
            for (double t = 2.0; t < 3.6; t += 0.025)
            {
                const double f = measureHz (v, (size_t) (t * kSr), (size_t) (0.025 * kSr), 220.0);
                const double c = cents (f, 220.0);
                s += c; s2 += c * c; ++n;
            }
            const double m = s / n;
            return std::sqrt (std::max (0.0, s2 / n - m * m));
        };

        const double sIn   = spread (in);
        const double sFast = spread (runTune (in, 9, 0, 1.0f, 1.0f));
        const double sSlow = spread (runTune (in, 9, 0, 0.2f, 1.0f));
        std::printf ("  desviacion (cents RMS): entrada %.1f | speed 100%% %.1f | speed 20%% %.1f\n", sIn, sFast, sSlow);
        CHECK (sFast < sIn * 0.5, "speed=1 no aplana el vibrato");
        CHECK (sSlow > sFast, "speed bajo deberia conservar mas vibrato que speed alto");
    }

    // 6) Ruido (sin tono): casi igual al original retardado, sin cambio de nivel
    {
        std::printf ("[6] ruido sin tono\n");
        std::mt19937 rng (42);
        std::normal_distribution<float> nd (0.0f, 0.1f);
        std::vector<float> in ((size_t) (3.0 * kSr));
        for (auto& s : in) s = nd (rng);
        int lat = 0;
        auto out = runTune (in, 0, 0, 1.0f, 1.0f, &lat);
        double num = 0, den = 0;
        for (size_t i = (size_t) (0.5 * kSr); i < in.size(); ++i)
        {
            const double d = out[i] - in[i - (size_t) lat];
            num += d * d; den += (double) in[i] * in[i];
        }
        const double relErr = std::sqrt (num / den);
        std::printf ("  error relativo vs. original retardado = %.3f\n", relErr);
        CHECK (relErr < 0.25, "el ruido se esta procesando (%.3f)", relErr);
    }

    // 7) Nivel con voz corregida
    {
        std::printf ("[7] nivel con correccion activa\n");
        auto in = makeTone (3.0, [] (double) { return 230.0; });
        auto out = runTune (in, 0, 0, 1.0f, 1.0f);
        const double a = rms (in, (size_t) (2.0 * kSr), (size_t) (2.8 * kSr));
        const double b = rms (out, (size_t) (2.0 * kSr), (size_t) (2.8 * kSr));
        std::printf ("  RMS entrada %.4f -> salida %.4f (%.2f dB)\n", a, b, 20.0 * std::log10 (b / a));
        CHECK (std::fabs (20.0 * std::log10 (b / a)) < 1.0, "el nivel cambia mas de 1 dB");
    }

    // 8) Estéreo idéntico en ambos canales
    {
        std::printf ("[8] estereo coherente\n");
        auto in = makeTone (1.5, [] (double) { return 230.0; });
        PitchCorrector pc; pc.prepare (kSr); pc.setParams (0, 0, 1.0f, 1.0f);
        double maxDiff = 0;
        for (float s : in) { float l = s, r = s; pc.process (l, r); maxDiff = std::max (maxDiff, (double) std::fabs (l - r)); }
        CHECK (maxDiff < 1e-6, "L y R difieren (%.2e)", maxDiff);
    }

    // 9) Otras frecuencias de muestreo
    for (double sr : { 44100.0, 96000.0 })
    {
        std::printf ("[9] sample rate %.0f Hz: 230 Hz -> 233.08 Hz\n", sr);
        const size_t n = (size_t) (3.0 * sr);
        std::vector<float> in (n);
        double ph = 0;
        for (size_t i = 0; i < n; ++i)
        {
            ph += 2.0 * kPi * 230.0 / sr;
            float s = 0; for (int h = 1; h <= 12; ++h) s += std::sin ((float) std::fmod (h * ph, 2.0 * kPi)) / (float) h;
            in[i] = 0.15f * s;
        }
        PitchCorrector pc; pc.prepare (sr); pc.setParams (0, 0, 1.0f, 1.0f);
        std::vector<float> out (n);
        for (size_t i = 0; i < n; ++i) { float l = in[i], r = in[i]; pc.process (l, r); out[i] = l; }
        // autocorrelación a este sr
        const int lo = (int) (sr / 233.0 * 0.9), hi = (int) (sr / 233.0 * 1.1) + 1;
        const size_t a = (size_t) (2.0 * sr), len = (size_t) (0.5 * sr);
        std::vector<double> c ((size_t) hi + 3, 0.0);
        for (int lag = lo - 1; lag <= hi + 1; ++lag)
        {
            double xy = 0, xx = 0, yy = 0;
            for (size_t i = a; i < a + len; ++i) { const double p = out[i], q = out[i + (size_t) lag]; xy += p * q; xx += p * p; yy += q * q; }
            c[(size_t) lag] = xy / std::sqrt (xx * yy + 1e-30);
        }
        int best = lo; for (int lag = lo; lag <= hi; ++lag) if (c[(size_t) lag] > c[(size_t) best]) best = lag;
        const double p = c[(size_t) best - 1], q = c[(size_t) best], r = c[(size_t) best + 1];
        const double den = p - 2.0 * q + r;
        const double f = sr / ((double) best + (std::fabs (den) > 1e-12 ? 0.5 * (p - r) / den : 0.0));
        std::printf ("  salida = %.2f Hz (%.1f cents)\n", f, cents (f, 233.08));
        CHECK (std::fabs (cents (f, 233.08)) < 10.0, "falla a %.0f Hz", sr);
    }

    std::printf ("\n%s (%d fallos)\n", failures == 0 ? "TODO OK" : "HAY FALLOS", failures);
    return failures == 0 ? 0 : 1;
}
