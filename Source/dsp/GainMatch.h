#pragma once

#include "KWeighting.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace tx
{
/**
    Compensacion de ganancia, igual en todos los plugins TxSound: deja la salida al nivel de la entrada para comparar sin
    que gane lo que suena mas fuerte.

        prepare (sr, canales, latencia)          // la latencia del plugin, en muestras
        measureInput (datos, canales, n)         // antes de procesar
        process (datos, canales, n, activa, modo)// lo ultimo, antes de la demo

    Compara ventanas de unos 3 s, por tramos de 10 ms y con la entrada retrasada lo mismo que el plugin. Con silencio o muy
    por debajo del nivel del programa no mide: la ganancia se queda quieta, sin subir el ruido de las pausas ni las colas.
    Tambien lleva el bypass del plugin (setBypass): al final suena la entrada tal cual, retrasada lo mismo que el plugin y con un
    fundido de 10 ms. El plugin sigue trabajando por dentro, asi que al volver no hay que esperar a nada.
    Medida la salida ANTES de compensar: no se realimenta. Corrige como mucho 24 dB. No reserva memoria en el hilo de audio.
*/
class GainMatch
{
public:
    enum Mode { peak = 0, rms = 1, lufs = 2 };
    static constexpr float maxDb = 24.0f;
    static constexpr int maxBlock = 32768;          // con bloques mayores no hay bypass, pero nada se rompe

    /** El parametro «Bypass» del plugin (> 0,5: activado). Antes de prepare(). */
    void setBypass (const std::atomic<float>* p)    { bypass = p; }

    void prepare (double sampleRate, int numChannels, int latencySamples)
    {
        sr = sampleRate > 0.0 ? sampleRate : 48000.0;
        channels = std::max (1, numChannels);
        cellLength = std::max (1, (int) std::lround (sr * 0.01));
        latency = std::max (0, latencySamples);
        delay.assign ((size_t) (latency / cellLength + 2), {});
        for (auto* m : { &in, &out })
        {
            m->shelf.setChannels (channels);
            m->high.setChannels (channels);
            m->shelf.c = kweight::shelf (sr);
            m->high.c = kweight::highPass (sr);
        }
        window.assign ((size_t) windowCells, {});
        gainStep = 1.0 - std::exp (-1.0 / (0.05 * sr));     // el cambio de ganancia, suave (50 ms)
        dryLength = latency + maxBlock;
        dry.assign ((size_t) dryLength * (size_t) channels, 0.0f);
        fadeStep = (float) (1.0 / (0.01 * sr));
        reset();
    }

    void reset()
    {
        in.reset();
        out.reset();
        // La salida va retrasada: su primer tramo empieza donde empieza el de la entrada
        skip = latency;
        std::fill (dry.begin(), dry.end(), 0.0f);
        dryAt = pending = 0;
        fade = wantsBypass() ? 1.0f : 0.0f;
        written = read = 0;
        std::fill (window.begin(), window.end(), Pair {});
        windowPos = windowFill = 0;
        target = 0.0;
        gain = 1.0;
        shownDb.store (0.0f, std::memory_order_relaxed);
    }

    void measureInput (const float* const* x, int nc, int n)
    {
        pending = n <= maxBlock ? n : 0;
        for (int ch = 0; ch < std::min (nc, channels) && pending > 0; ++ch)
        {
            auto* d = dry.data() + (size_t) ch * (size_t) dryLength;
            const int first = std::min (n, dryLength - dryAt);
            std::copy (x[ch], x[ch] + first, d + dryAt);
            std::copy (x[ch] + first, x[ch] + n, d);
        }
        if (pending > 0) dryAt = (dryAt + n) % dryLength;

        for (int i = 0; i < n; ++i)
            if (in.add (x, std::min (nc, channels), i, cellLength))
            {
                delay[(size_t) (written % (int64_t) delay.size())] = in.take();
                ++written;
            }
    }

    /** listening: suena otra cosa que la salida normal (lo que se quita, un solo, el modo envio): no mide ni corrige, y al
        volver sigue con lo que ya sabia. */
    void process (float* const* x, int nc, int n, bool enabled, int mode, bool listening = false)
    {
        enabled = enabled && ! listening;
        const int c = std::min (nc, channels);
        if (restartWanted.exchange (false))
        {
            windowPos = windowFill = 0;
            settle = settleCells;
        }
        const double trim = listening ? 1.0 : std::pow (10.0, trimDb.load (std::memory_order_relaxed) / 20.0);
        if (mode != lastMode) { lastMode = mode; updateTarget(); }

        for (int i = 0; i < n; ++i)
        {
            if (skip > 0)
                --skip;
            else if (out.add (x, c, i, cellLength))
            {
                const Cell o = out.take();
                if (read < written)
                {
                    const Cell& e = delay[(size_t) (read % (int64_t) delay.size())];
                    ++read;
                    if (settle > 0) --settle;           // justo despues de cambiar de ajustes, colas y rampas
                    else if (! listening) { push ({ e, o }); updateTarget(); }
                }
            }

            const double wanted = enabled ? std::pow (10.0, target / 20.0) : trim;
            gain += (wanted - gain) * gainStep;
            if (wanted == 1.0 && std::abs (gain - 1.0) < 1.0e-6) gain = 1.0;    // desactivada: la senal, intacta
            if (gain != 1.0)
                for (int ch = 0; ch < nc; ++ch) x[ch][i] = (float) (x[ch][i] * gain);
        }
        shownDb.store (enabled ? (float) (20.0 * std::log10 (std::max (1.0e-6, gain))) : 0.0f, std::memory_order_relaxed);
        applyBypass (x, c, n);
    }

    bool isBypassed() const         { return wantsBypass(); }

    // ---- comparar A y B con el nivel igualado (tx::ABCompare; hilo de mensajes) ----
    /** Han cambiado los ajustes: olvida lo medido y vuelve a medir (la compensacion se queda donde estaba hasta saber mas). */
    void restart()                  { measured.store (false); restartWanted.store (true); }
    bool isMeasured() const         { return measured.load() && ! restartWanted.load(); }
    /** Salida menos entrada en dB, sin compensar. */
    float getDeltaDb() const        { return deltaDb.load(); }
    /** Ajuste para comparar; no se aplica con la compensacion activada (ya estan igualados). */
    void setTrimDb (float db)       { trimDb.store (db); }

    /** Lo que esta sumando o restando ahora (para la interfaz). */
    float getGainDb() const { return shownDb.load (std::memory_order_relaxed); }

private:
    bool wantsBypass() const        { return bypass != nullptr && bypass->load (std::memory_order_relaxed) > 0.5f; }

    /** La entrada, en su sitio, en lugar de la salida. Con el bypass quitado no toca nada. */
    void applyBypass (float* const* x, int nc, int n)
    {
        const float wanted = wantsBypass() ? 1.0f : 0.0f;
        if (pending != n || dryLength <= 0) { fade = wanted; return; }
        if (fade == 0.0f && wanted == 0.0f) return;

        int from = dryAt - n - latency;
        while (from < 0) from += dryLength;

        for (int i = 0; i < n; ++i)
        {
            fade = wanted > fade ? std::min (wanted, fade + fadeStep) : std::max (wanted, fade - fadeStep);
            for (int ch = 0; ch < nc; ++ch)
            {
                const float d = dry[(size_t) ch * (size_t) dryLength + (size_t) from];
                x[ch][i] = fade >= 1.0f ? d : x[ch][i] + fade * (d - x[ch][i]);
            }
            if (++from == dryLength) from = 0;
        }
    }

    const std::atomic<float>* bypass = nullptr;
    std::vector<float> dry;                             // la entrada de cada canal, seguida
    int dryLength = 0, dryAt = 0, pending = 0;
    float fade = 0.0f, fadeStep = 0.002f;

    struct Cell { double peak = 0.0, energy = 0.0, k = 0.0; };
    struct Pair { Cell in, out; };

    struct Meter
    {
        Biquad shelf, high;
        Cell cell;
        int count = 0;

        void reset() { shelf.reset(); high.reset(); cell = {}; count = 0; }

        bool add (const float* const* x, int nc, int i, int length)
        {
            for (int ch = 0; ch < nc; ++ch)
            {
                const float v = std::isfinite (x[ch][i]) ? x[ch][i] : 0.0f;
                const double y = high.process (ch, shelf.process (ch, v));
                cell.peak = std::max (cell.peak, (double) std::abs (v));
                cell.energy += (double) v * v;
                cell.k += y * y;
            }
            return ++count >= length;
        }

        Cell take()
        {
            Cell c = cell;
            c.energy /= count;
            c.k /= count;
            cell = {};
            count = 0;
            return c;
        }
    };

    static constexpr int windowCells = 300;             // 3 s
    static constexpr int minCells = 10;                 // 100 ms de senal antes de corregir
    static constexpr int sureCells = 100;               // 1 s para dar por buena la diferencia al comparar A y B
    static constexpr int settleCells = 20;              // 200 ms tras cambiar de ajustes

    void push (const Pair& p)
    {
        if (p.in.energy < 1.0e-6) return;               // entrada por debajo de -60 dBFS: silencio
        window[(size_t) windowPos] = p;
        windowPos = (windowPos + 1) % windowCells;
        windowFill = std::min (windowFill + 1, windowCells);
    }

    void updateTarget()
    {
        if (windowFill < minCells) return;
        double mean = 0.0;
        for (int i = 0; i < windowFill; ++i) mean += window[(size_t) i].in.energy;
        const double gate = mean / windowFill * 0.03;   // 15 dB por debajo de la media: pausas y colas no cuentan

        double a = 0.0, b = 0.0;
        for (int i = 0; i < windowFill; ++i)
        {
            const auto& p = window[(size_t) i];
            if (p.in.energy < gate) continue;
            if (lastMode == peak)     { a = std::max (a, p.in.peak * p.in.peak); b = std::max (b, p.out.peak * p.out.peak); }
            else if (lastMode == rms) { a += p.in.energy; b += p.out.energy; }
            else                      { a += p.in.k;      b += p.out.k; }
        }
        // Salida casi muda (un mute, un solo): no se intenta levantar
        if (a <= 0.0 || b <= a * 1.0e-5) return;
        target = std::clamp (10.0 * std::log10 (a / b), (double) -maxDb, (double) maxDb);
        if (windowFill >= sureCells)
        {
            deltaDb.store ((float) (10.0 * std::log10 (b / a)), std::memory_order_relaxed);
            if (! restartWanted.load (std::memory_order_relaxed)) measured.store (true, std::memory_order_relaxed);
        }
    }

    double sr = 48000.0;
    int channels = 2, cellLength = 480, latency = 0, skip = 0;
    Meter in, out;
    std::vector<Cell> delay;                            // tramos de entrada a la espera de los de salida
    int64_t written = 0, read = 0;
    std::vector<Pair> window;
    int windowPos = 0, windowFill = 0, lastMode = lufs;
    double target = 0.0, gain = 1.0, gainStep = 0.0;
    std::atomic<float> shownDb { 0.0f }, deltaDb { 0.0f }, trimDb { 0.0f };
    std::atomic<bool> measured { false }, restartWanted { false };
    int settle = 0;
};
} // namespace tx
