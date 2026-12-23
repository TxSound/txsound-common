// Pruebas de la compensacion de ganancia (consola, sin JUCE).
#include "dsp/GainMatch.h"
#include <cstdio>
#include <functional>
#include <random>

using tx::GainMatch;
static int failures = 0;
static void check (bool ok, const char* what, double v = 0.0)
{
    std::printf ("  [%s] %s (%.3f)\n", ok ? " OK " : "FALLO", what, v);
    if (! ok) ++failures;
}

using Signal = std::vector<float>;
static double level (const Signal& x, int from, int mode)
{
    double e = 0, p = 0;
    for (size_t i = (size_t) from; i < x.size(); ++i) { e += (double) x[i] * x[i]; p = std::max (p, (double) std::abs (x[i])); }
    return mode == GainMatch::peak ? 20 * std::log10 (p) : 10 * std::log10 (e / (double) (x.size() - (size_t) from));
}

/** Pasa x por un «plugin» (fx) con su latencia, en bloques irregulares. */
static Signal run (GainMatch& g, const Signal& x, double sr, int latency, bool on, int mode, std::function<float (float)> fx)
{
    g.prepare (sr, 2, latency);
    Signal y (x.size()), l, r;
    std::mt19937 rng (3);
    for (size_t at = 0; at < x.size();)
    {
        const int n = (int) std::min (x.size() - at, (size_t) (1 + rng() % 700));
        l.assign (x.begin() + (long) at, x.begin() + (long) at + n);
        const float* in[] { l.data(), l.data() };
        g.measureInput (in, 2, n);
        for (int i = 0; i < n; ++i) { const long k = (long) at + i - latency; l[(size_t) i] = k < 0 ? 0.0f : fx (x[(size_t) k]); }
        r = l;
        float* out[] { l.data(), r.data() };
        g.process (out, 2, n, on, mode);
        std::copy (l.begin(), l.end(), y.begin() + (long) at);
        at += (size_t) n;
    }
    return y;
}

int main()
{
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("%.0f Hz\n", sr);
        std::mt19937 rng (1);
        std::normal_distribution<float> noise (0.0f, 0.1f);
        Signal x ((size_t) (sr * 8));
        for (auto& v : x) v = std::clamp (noise (rng), -0.4f, 0.4f);
        GainMatch g;
        const int half = (int) x.size() / 2;

        for (int mode : { GainMatch::peak, GainMatch::rms, GainMatch::lufs })
            for (float db : { 9.0f, -12.0f })
            {
                const float k = std::pow (10.0f, db / 20.0f);
                const auto y = run (g, x, sr, 2048, true, mode, [k] (float v) { return v * k; });
                check (std::abs (level (y, half, mode) - level (x, half, mode)) < 0.2, "un cambio de nivel queda compensado", level (y, half, mode) - level (x, half, mode));
                check (std::abs (g.getGainDb() + db) < 0.2, "y dice cuanto corrige", g.getGainDb());
            }

        // Saturar cambia el factor de cresta: cada modo iguala lo suyo
        auto sat = [] (float v) { return std::tanh (v * 8.0f); };
        for (int mode : { GainMatch::peak, GainMatch::rms })
        {
            const auto y = run (g, x, sr, 0, true, mode, sat);
            check (std::abs (level (y, half, mode) - level (x, half, mode)) < 0.3, mode == GainMatch::peak ? "saturacion, pico" : "saturacion, RMS", level (y, half, mode) - level (x, half, mode));
        }

        const auto off = run (g, x, sr, 100, false, GainMatch::lufs, [] (float v) { return v * 4.0f; });
        bool same = true;
        for (size_t i = 100; i < x.size(); ++i) same = same && off[i] == x[i - 100] * 4.0f;
        check (same && g.getGainDb() == 0.0f, "desactivada, la senal sale identica");

        // Golpes y pausas, con latencia larga: ni las pausas ni el desfase mueven la ganancia
        Signal voice = x;
        for (size_t i = 0; i < voice.size(); ++i) if ((i / (size_t) (sr * 0.5)) % 2) voice[i] *= 0.0005f;
        run (g, voice, sr, 4096, true, GainMatch::rms, [] (float v) { return v * 2.0f; });
        check (std::abs (g.getGainDb() + 6.02f) < 0.2, "con pausas y latencia", g.getGainDb());

        // Se corta la entrada y queda cola: quieta
        Signal cut = x;
        std::fill (cut.begin() + half, cut.end(), 0.0f);
        const auto tail = run (g, cut, sr, 0, true, GainMatch::lufs, [] (float v) { return v == 0.0f ? 0.001f : v * 2.0f; });
        check (std::abs (g.getGainDb() + 6.02f) < 0.2, "en silencio la ganancia no se mueve", g.getGainDb());

        run (g, x, sr, 0, true, GainMatch::rms, [] (float v) { return v * 0.0001f; });
        check (g.getGainDb() == 0.0f, "una salida casi muda no se levanta", g.getGainDb());
        run (g, x, sr, 0, true, GainMatch::rms, [] (float v) { return v * 0.01f; });
        check (g.getGainDb() <= 24.01f, "nunca mas de 24 dB", g.getGainDb());

        // Escuchar «lo que se quita» un rato no estropea lo aprendido, y mientras tanto no corrige
        run (g, x, sr, 0, true, GainMatch::rms, [] (float v) { return v * 2.0f; });
        {
            Signal a (x.begin(), x.begin() + (long) sr), b (a);
            const float* in[] { a.data() }; float* out[] { b.data() };
            for (auto& v : b) v *= 0.01f;
            g.measureInput (in, 1, (int) a.size());
            g.process (out, 1, (int) b.size(), true, GainMatch::rms, true);
            check (std::abs (b.back() - a.back() * 0.01f) < 1.0e-6f && g.getGainDb() == 0.0f, "escuchando otra cosa, no corrige");
            for (size_t i = 0; i < a.size(); ++i) b[i] = a[i] * 2.0f;
            g.measureInput (in, 1, (int) a.size());
            g.process (out, 1, (int) b.size(), true, GainMatch::rms);
            check (std::abs (g.getGainDb() + 6.02f) < 0.1, "y al volver sigue donde estaba", g.getGainDb());
        }

        // Bypass: la entrada exacta con la latencia, bloques de cualquier tamano, y al quitarlo la salida intacta
        {
            std::atomic<float> on { 0.0f };
            GainMatch b;
            b.setBypass (&on);
            b.prepare (sr, 1, 700);
            std::vector<float> in (120000), o (120000);
            for (size_t i = 0; i < in.size(); ++i) in[i] = (float) std::sin ((double) i * 0.031) * 0.5f;
            const int sizes[] { 1, 480, 64, 4096, 33, 1024 };
            size_t at = 0;
            for (int k = 0; at < in.size(); ++k)
            {
                const int n = (int) std::min<size_t> ((size_t) sizes[k % 6], in.size() - at);
                on = at > 30000 && at < 80000 ? 1.0f : 0.0f;
                const float* i1[] { in.data() + at };
                b.measureInput (i1, 1, n);
                for (int i = 0; i < n; ++i) o[at + (size_t) i] = at + (size_t) i >= 700 ? in[at + (size_t) i - 700] * 0.3f : 0.0f;       // el «plugin»
                float* o1[] { o.data() + at };
                b.process (o1, 1, n, false, GainMatch::lufs);
                at += (size_t) n;
            }
            double wrong = 0, wet = 0, step = 0;
            for (size_t i = 40000; i < 79000; ++i) wrong = std::max (wrong, (double) std::abs (o[i] - in[i - 700]));
            for (size_t i = 90000; i < 120000; ++i) wet = std::max (wet, (double) std::abs (o[i] - in[i - 700] * 0.3f));
            for (size_t i = 5000; i < o.size(); ++i) step = std::max (step, (double) std::abs (o[i] - o[i - 1]));
            check (wrong == 0.0, "bypass: la entrada exacta, con su latencia", wrong);
            check (wet == 0.0, "bypass quitado: la salida intacta", wet);
            check (step < 0.02, "bypass: sin saltos", step);
        }

        g.prepare (sr, 1, 64);
        float bad[] { NAN, INFINITY, 0.1f }; float* p[] { bad };
        g.measureInput (p, 1, 3); g.process (p, 1, 3, true, 1);
        check (std::isfinite (g.getGainDb()), "un NaN no la estropea");
    }
    std::printf (failures ? "\n%d fallos\n" : "\nTodo bien\n", failures);
    return failures != 0;
}
