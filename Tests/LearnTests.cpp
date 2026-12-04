// Pruebas de la base de «Aprender» (consola, sin JUCE). Senales sinteticas con la respuesta conocida.
#include "learn/Analysis.h"
#include "learn/LearnCapture.h"
#include <cmath>
#include <cstdio>
#include <random>

using namespace tx::learn;

static int failures = 0;
static void check (bool ok, const char* what)
{
    std::printf ("  [%s] %s\n", ok ? " OK " : "FALLO", what);
    if (! ok) ++failures;
}

static constexpr double pi = 3.14159265358979323846;

//==============================================================================
// Bombo con sangrado de un timbal grave: golpes a 120 BPM (dinamica 0 a -7 dB), timbal sangrando a -26 dB
static void testTrigger (double sr)
{
    std::printf ("Trigger a %.0f Hz\n", sr);
    std::mt19937 rng (1);
    std::normal_distribution<float> g;
    const int n = (int) (sr * 8.0);
    std::vector<float> x ((size_t) n);
    for (auto& v : x) v = 0.0003f * g (rng);                       // ruido ~ -70 dBFS
    auto kick = [&] (int at, float amp)
    {
        for (int i = 0; i < (int) (0.25 * sr) && at + i < n; ++i)
        {
            const double t = i / sr;
            const double f = 50.0 + 80.0 * std::exp (-t * 40.0);
            x[(size_t) (at + i)] += (float) (amp * std::exp (-t * 25.0) * std::sin (2 * pi * f * t * 1.4));
        }
    };
    auto tom = [&] (int at, float amp)   // timbal grave (dentro de la banda de deteccion)
    {
        for (int i = 0; i < (int) (0.3 * sr) && at + i < n; ++i)
            x[(size_t) (at + i)] += amp * (float) (std::exp (-i / sr * 12.0) * std::sin (2 * pi * 95.0 * i / sr));
    };
    const float vel[] { 1.0f, 0.55f, 0.8f, 0.45f };   // el mas debil: 0,36 (-9 dBFS)
    int expected = 0;
    for (int b = 0; b < 16; ++b)
    {
        kick ((int) (0.1 * sr + b * 0.5 * sr), 0.8f * vel[b % 4]);
        ++expected;
        if (b % 2 == 1) tom ((int) (0.35 * sr + b * 0.5 * sr), 0.05f);
    }
    const auto r = learnTrigger (x.data(), n, sr, 30.0, 150.0);
    std::printf ("    golpes %d (esperados %d), rechazados %d, umbral %.1f dB, mas debil %.1f, sangrado %.1f, separacion %.1f dB\n"
                 "    redisparo %.1f ms, intervalo min %.0f ms, confianza %.2f\n",
                 r.hits, expected, r.rejected, r.thresholdDb, r.weakestHitDb, r.strongestRejectedDb, r.separationDb,
                 r.retriggerMs, r.minIntervalMs, r.confidence);
    check (r.valid && r.hits == expected, "detecta todos los bombos y ningun golpe de mas");
    check (r.rejected == 8 && r.thresholdDb > r.strongestRejectedDb + 2.0f && r.thresholdDb < r.weakestHitDb - 2.0f, "rechaza los 8 golpes de sangrado; umbral entre el sangrado y el golpe mas debil");
    check (std::abs (r.minIntervalMs - 500.0f) < 5.0f && std::abs (r.retriggerMs - 80.0f) < 0.5f, "redisparo acotado (80 ms con negras a 120)");
    check (r.confidence > 0.7f, "confianza alta con separacion clara");

    // Redoble: semicorcheas a 150 BPM (100 ms) -> redisparo 50 ms
    std::vector<float> y ((size_t) n, 0.0f);
    for (auto& v : y) v = 0.0003f * g (rng);
    x.swap (y);
    for (int b = 0; b < 40; ++b) kick ((int) (0.1 * sr + b * 0.1 * sr), 0.6f + 0.2f * (float) (b % 2));
    const auto r2 = learnTrigger (x.data(), n, sr, 30.0, 150.0);
    std::printf ("    redoble: golpes %d, redisparo %.1f ms\n", r2.hits, r2.retriggerMs);
    check (r2.hits == 40 && std::abs (r2.retriggerMs - 50.0f) < 2.0f, "redoble a 100 ms: 40 golpes y redisparo 50 ms");
}

//==============================================================================
// Voz sintetica en una sala: rafagas de ruido con forma de silaba + cola difusa exponencial
// (energia de la cola = fuente filtrada por un polo con caida de 60 dB en RT60)
static void testReverb (double sr, float rt60, float drrDb)
{
    std::printf ("RT60 %.2f s, D/R %+.0f dB a %.0f Hz\n", rt60, drrDb, sr);
    std::mt19937 rng (7);
    std::normal_distribution<float> g;
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    const int n = (int) (sr * 20.0);
    std::vector<float> src ((size_t) n, 0.0f);
    int pos = (int) (0.2 * sr);
    while (pos < n - (int) sr)
    {
        const int len = (int) ((0.12 + 0.25 * u (rng)) * sr);
        const float amp = 0.1f + 0.2f * u (rng);
        const int fadeOut = (int) ((0.005 + 0.06 * u (rng)) * sr);   // finales de silaba secos y suaves
        for (int i = 0; i < len; ++i)
        {
            float e = std::min (1.0f, i / (float) (0.01 * sr));
            if (i > len - fadeOut) e *= (float) (len - i) / (float) fadeOut;
            src[(size_t) (pos + i)] = amp * e * g (rng);
        }
        pos += len + (int) ((0.05 + 0.9 * u (rng)) * sr);
    }
    const double a = std::pow (10.0, -6.0 / (rt60 * sr));
    const double k = std::pow (10.0, -drrDb / 10.0);   // energia de la cola en regimen = directa - D/R
    double erev = 0.0;
    std::vector<float> x ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        erev = a * erev + (1.0 - a) * k * (double) src[(size_t) i] * src[(size_t) i];
        x[(size_t) i] = src[(size_t) i] + (float) std::sqrt (erev) * g (rng) + 0.00005f * g (rng);
    }
    const auto r = learnReverb (x.data(), n, sr);
    const float err = std::abs (r.rt60 - rt60) / rt60;
    std::printf ("    estimado %.2f s (error %.0f %%), caidas %d, p10-p50 %.2f-%.2f s, confianza %.2f\n",
                 r.rt60, err * 100.0f, r.decays, r.rtLow, r.rtHigh, r.confidence);
    check (r.valid && err < 0.1f, "RT60 con error menor del 10 %");
}

//==============================================================================
// Melodia en La menor, desafinada +20 cents (La = 445 Hz), con armonicos, vibrato y ligados
static void testKey (double sr)
{
    std::printf ("Tonalidad a %.0f Hz\n", sr);
    std::mt19937 rng (3);
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    std::normal_distribution<float> g;
    const int melody[] { 57, 60, 64, 62, 60, 59, 57, 64, 65, 64, 62, 60, 59, 56, 57, 69, 67, 65, 64, 62, 60, 59, 57, 52, 57, 60, 59, 57 };
    const double cents = 20.0;
    std::vector<float> x;
    double ph = 0.0;
    for (int rep = 0; rep < 2; ++rep)
        for (int m : melody)
        {
            const double f = 440.0 * std::pow (2.0, (m - 69 + cents / 100.0) / 12.0);
            const int len = (int) ((0.25 + 0.35 * u (rng)) * sr);
            for (int i = 0; i < len; ++i)
            {
                const double t = i / sr;
                const double vib = 1.0 + 0.012 * std::sin (2 * pi * 5.5 * t) * std::min (1.0, t / 0.2);
                ph += 2 * pi * f * vib / sr;
                const double env = std::min (1.0, t / 0.02) * std::min (1.0, (len - i) / (0.03 * sr));
                const double s = std::sin (ph) + 0.5 * std::sin (2 * ph) + 0.3 * std::sin (3 * ph) + 0.15 * std::sin (4 * ph);
                x.push_back ((float) (0.2 * env * s) + 0.001f * g (rng));
            }
            for (int i = 0; i < (int) (0.04 * sr); ++i) x.push_back (0.001f * g (rng));
        }
    const auto r = learnKey (x.data(), (int) x.size(), sr);
    static const char* names[] { "Do", "Do#", "Re", "Mib", "Mi", "Fa", "Fa#", "Sol", "Lab", "La", "Sib", "Si" };
    std::printf ("    %s %s (segunda: %s %s), confianza %.2f, afinacion %+.1f cents -> La = %.1f Hz, tono %.1f s, f0 %.0f-%.0f Hz\n",
                 names[r.root], r.minor ? "menor" : "mayor", names[r.secondRoot], r.secondMinor ? "menor" : "mayor",
                 r.confidence, r.tuningCents, r.referenceHz, r.voicedSeconds, r.f0Low, r.f0High);
    check (r.valid && r.root == 9 && r.minor, "La menor");
    check (std::abs (r.tuningCents - 20.0f) < 3.0f, "La de referencia 445 Hz (+-3 cents)");
    const auto fit = scaleFit (r.chroma, { 0x0AB5 /* Do mayor = La menor natural */, 0x0B5A /* Re mayor */ });
    std::printf ("    encaje con Do mayor / La menor: %.2f; con Re mayor: %.2f\n", fit[0], fit[1]);
    check (fit[0] > 0.9f && fit[1] < fit[0], "encaje de escala (las notas caen en la escala de La menor natural; el Sol# armonico queda fuera)");
}

//==============================================================================
static void testCapture()
{
    std::printf ("Captura\n");
    LearnCapture c;
    c.prepare (1000.0, 1.0);          // 1000 muestras
    std::vector<float> block (100, 0.5f), zero (100, 0.0f);
    const float* ch[2] { block.data(), block.data() };
    const float* z[2] { zero.data(), zero.data() };
    c.push (ch, 2, 100);
    check (c.getSeconds() == 0.0, "no graba antes de start()");
    c.start();
    c.push (z, 2, 100);
    check (c.getState() == LearnCapture::State::recording && c.getSeconds() == 0.0, "el silencio digital no cuenta");
    for (int i = 0; i < 15; ++i) c.push (ch, 2, 100);
    check (c.getState() == LearnCapture::State::done && c.take().size() == 1000, "se para sola al llenarse");
    check (c.take()[999] == 0.5f, "mezcla a mono (media de canales)");
    c.start();
    c.push (ch, 1, 100);
    c.stop();
    check (c.getState() == LearnCapture::State::done && c.take().size() == 100, "start() reinicia y stop() conserva lo grabado");
    c.start(); c.stop();
    check (c.getState() == LearnCapture::State::idle, "stop() antes de recibir audio vuelve a reposo");
}

int main()
{
    testCapture();
    for (double sr : { 44100.0, 48000.0, 96000.0 }) testTrigger (sr);
    for (float rt : { 0.3f, 0.6f, 1.2f })
        for (float drr : { 0.0f, 10.0f }) testReverb (48000.0, rt, drr);
    testReverb (44100.0, 0.8f, 5.0f);
    for (double sr : { 44100.0, 48000.0, 96000.0 }) testKey (sr);
    std::printf (failures == 0 ? "\nTODAS LAS PRUEBAS SUPERADAS\n" : "\n%d PRUEBAS FALLIDAS\n", failures);
    return failures == 0 ? 0 : 1;
}
