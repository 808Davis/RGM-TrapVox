// Pruebas offline del alineador de voces (sin JUCE).
#include "../Source/DSP/VoiceAligner.h"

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

// Patrón de "sílabas": envolvente 0..1 con huecos. Misma semilla = mismo ritmo.
static std::vector<float> makeEnvelope (double seconds, unsigned seed)
{
    const size_t n = (size_t) (seconds * kSr);
    std::vector<float> env (n, 0.0f);
    std::mt19937 rng (seed);
    std::uniform_real_distribution<double> syl (0.12, 0.30), gap (0.10, 0.22);
    double t = 0.2;
    while (t < seconds - 0.4)
    {
        const double len = syl (rng);
        for (size_t i = (size_t) (t * kSr); i < (size_t) ((t + len) * kSr) && i < n; ++i)
        {
            const double u = ((double) i / kSr - t) / len;
            env[i] = (float) std::sin (kPi * u);              // sílaba suave
        }
        t += len + gap (rng);
    }
    return env;
}

// Portadora distinta para cada "cantante"
static std::vector<float> carrier (const std::vector<float>& env, double f0, unsigned seed)
{
    std::mt19937 rng (seed);
    std::normal_distribution<float> nd (0.0f, 1.0f);
    std::vector<float> x (env.size());
    double ph = 0;
    for (size_t i = 0; i < x.size(); ++i)
    {
        ph += 2.0 * kPi * f0 / kSr;
        float s = 0; for (int h = 1; h <= 8; ++h) s += std::sin ((float) std::fmod (h * ph, 2.0 * kPi)) / (float) h;
        x[i] = env[i] * (0.25f * s + 0.03f * nd (rng));
    }
    return x;
}

static std::vector<float> shifted (const std::vector<float>& x, long samples)
{
    std::vector<float> y (x.size(), 0.0f);
    for (size_t i = 0; i < x.size(); ++i)
    {
        const long j = (long) i - samples;
        if (j >= 0 && j < (long) x.size()) y[i] = x[(size_t) j];
    }
    return y;
}

// Retraso (en ms) de b respecto de a por correlación de envolventes de 1 ms.
static double lagMs (const std::vector<float>& a, const std::vector<float>& b, size_t from, size_t to)
{
    auto env = [&] (const std::vector<float>& v)
    {
        std::vector<double> e;
        for (size_t i = from; i + 48 <= to; i += 48)
        {
            double s = 0; for (size_t j = 0; j < 48; ++j) s += std::fabs (v[i + j]);
            e.push_back (s / 48.0);
        }
        return e;
    };
    const auto ea = env (a), eb = env (b);
    double best = -2; int bl = 0;
    for (int L = -60; L <= 60; ++L)
    {
        double s = 0, na = 0, nb = 0;
        for (size_t i = 60; i + 60 < ea.size(); ++i)
        {
            const double x = ea[(size_t) ((long) i - L)], y = eb[i];
            s += x * y; na += x * x; nb += y * y;
        }
        const double c = s / std::sqrt (na * nb + 1e-30);
        if (c > best) { best = c; bl = L; }
    }
    return (double) bl;
}

struct Result { std::vector<float> out; float offsetMs; float ncc; };

static Result runAlign (const std::vector<float>& dub, const std::vector<float>& guide, bool enabled)
{
    VoiceAligner al;
    al.prepare (kSr);
    al.setEnabled (enabled);
    Result r;
    r.out.resize (dub.size());
    for (size_t i = 0; i < dub.size(); ++i)
    {
        float l = dub[i], rr = dub[i];
        al.process (l, rr, guide[i]);
        r.out[i] = l;
    }
    r.offsetMs = al.getOffsetMs();
    r.ncc = al.getCorrelation();
    return r;
}

int main()
{
    std::printf ("TrapVox align tests @ %.0f Hz\n", kSr);
    const double secs = 24.0;
    const int base = (int) std::lround (0.030 * kSr);

    const auto env = makeEnvelope (secs, 7);
    const auto guide = carrier (env, 200.0, 1);

    struct Case { const char* name; double lateMs; };
    for (Case cs : { Case { "toma 12 ms TARDE", 12.0 }, Case { "toma 18 ms TEMPRANO", -18.0 }, Case { "toma 25 ms TARDE", 25.0 } })
    {
        std::printf ("[%s]\n", cs.name);
        const long late = (long) std::lround (cs.lateMs * kSr / 1000.0);
        const auto dub = carrier (shifted (env, late), 237.0, 2);

        const auto res = runAlign (dub, guide, true);
        const auto guideDelayed = shifted (guide, base);   // la latencia fija del plugin
        const double before = cs.lateMs;
        const double after  = lagMs (guideDelayed, res.out, (size_t) (12.0 * kSr), (size_t) (secs * kSr));

        std::printf ("  desfase antes: %+.1f ms | despues: %+.1f ms | desplazamiento aplicado: %+.1f ms (NCC %.2f)\n",
                     before, after, res.offsetMs, res.ncc);
        CHECK (std::fabs (after) <= 2.0, "no quedo alineada (%.1f ms)", after);
        CHECK (std::fabs (res.offsetMs + cs.lateMs) < 2.0, "el desplazamiento reportado no coincide");
    }

    // Desactivado: no mueve nada (solo la latencia fija)
    {
        std::printf ("[desactivado]\n");
        const long late = (long) std::lround (0.015 * kSr);
        const auto dub = carrier (shifted (env, late), 237.0, 2);
        const auto res = runAlign (dub, guide, false);
        double maxDiff = 0;
        for (size_t i = (size_t) base; i < dub.size(); ++i)
            maxDiff = std::max (maxDiff, (double) std::fabs (res.out[i] - dub[i - (size_t) base]));
        std::printf ("  diferencia maxima vs. original retardado: %.2e\n", maxDiff);
        CHECK (maxDiff < 1e-5, "desactivado altera la señal");
        CHECK (std::fabs (res.offsetMs) < 0.01, "desactivado reporta desplazamiento");
    }

    // Sin guía (silencio): no se mueve
    {
        std::printf ("[sin guia]\n");
        const auto dub = carrier (shifted (env, (long) std::lround (0.015 * kSr)), 237.0, 2);
        const std::vector<float> silent (dub.size(), 0.0f);
        const auto res = runAlign (dub, silent, true);
        std::printf ("  desplazamiento = %+.2f ms\n", res.offsetMs);
        CHECK (std::fabs (res.offsetMs) < 0.01, "se movio sin guia");
    }

    // La guía y la toma son idénticas: debe quedarse en 0
    {
        std::printf ("[toma identica a la guia]\n");
        const auto res = runAlign (guide, guide, true);
        std::printf ("  desplazamiento = %+.2f ms\n", res.offsetMs);
        CHECK (std::fabs (res.offsetMs) < 1.0, "se movio con senales ya alineadas");
    }

    // Sin saltos bruscos mientras suena: la derivada del retardo está limitada
    {
        std::printf ("[sin glitches]\n");
        const auto dub = carrier (shifted (env, (long) std::lround (0.020 * kSr)), 237.0, 2);
        VoiceAligner al; al.prepare (kSr); al.setEnabled (true);
        float prev = al.getOffsetMs(), maxStepMs = 0; bool loud = false; float worstLoud = 0;
        for (size_t i = 0; i < dub.size(); ++i)
        {
            float l = dub[i], r = dub[i];
            al.process (l, r, guide[i]);
            const float cur = al.getOffsetMs();
            const float step = std::fabs (cur - prev);
            loud = std::fabs (dub[i]) > 0.02f;
            if (loud) worstLoud = std::max (worstLoud, step);
            maxStepMs = std::max (maxStepMs, step);
            prev = cur;
        }
        std::printf ("  paso maximo por muestra con voz sonando: %.5f ms (%.4f muestras)\n", worstLoud, worstLoud * kSr / 1000.0);
        CHECK (worstLoud * kSr / 1000.0 <= 0.0035, "el retardo cambia demasiado rapido con voz sonando");
    }

    std::printf ("\n%s (%d fallos)\n", failures == 0 ? "TODO OK" : "HAY FALLOS", failures);
    return failures == 0 ? 0 : 1;
}
