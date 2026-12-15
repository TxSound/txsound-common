#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace tx::learn
{

/**
    Captura de audio para el boton «Aprender» (C++ puro, sin JUCE).

    - prepare() reserva la memoria (en prepareToPlay o en el hilo de mensajes con el audio parado):
      el hilo de audio nunca reserva ni libera.
    - start() / stop() desde la interfaz; push() desde processBlock: solo copia (mezcla a mono).
    - Los bloques en silencio digital no cuentan (transporte parado en hosts que siguen llamando
      a processBlock, huecos entre regiones).
    - Al llenarse (maxSeconds) se para sola.
    - take() devuelve lo grabado; se analiza en un hilo aparte con las funciones de Analysis.h.

    El reinicio de la posicion lo hace el propio hilo de audio al ver el estado «armed»,
    asi que start() y push() nunca escriben a la vez la misma variable.
*/
class LearnCapture
{
public:
    enum class State : int { idle, armed, recording, done };

    void prepare (double sampleRate, double maxSeconds = 45.0)
    {
        sr = sampleRate;
        buffer.assign ((size_t) std::max (1.0, std::ceil (sampleRate * maxSeconds)), 0.0f);
        written.store (0);
        state.store ((int) State::idle);
    }

    void start()  { state.store ((int) State::armed); }
    void stop()   { int s = (int) State::recording; if (! state.compare_exchange_strong (s, (int) State::done)) { s = (int) State::armed; state.compare_exchange_strong (s, (int) State::idle); } }
    void cancel() { state.store ((int) State::idle); }

    State getState() const       { return (State) state.load(); }
    bool isActive() const        { const auto s = getState(); return s == State::armed || s == State::recording; }
    double getSampleRate() const { return sr; }
    double getSeconds() const    { return (double) written.load() / sr; }
    double getMaxSeconds() const { return (double) buffer.size() / sr; }
    double getProgress() const   { return buffer.empty() ? 0.0 : (double) written.load() / (double) buffer.size(); }

    /** Hilo de audio. channels: punteros a cada canal (como getArrayOfReadPointers()). */
    void push (const float* const* channels, int numChannels, int numSamples) noexcept
    {
        int s = state.load (std::memory_order_acquire);
        if (s == (int) State::armed && state.compare_exchange_strong (s, (int) State::recording))
        {
            written.store (0, std::memory_order_relaxed);
            s = (int) State::recording;
        }
        if (s != (int) State::recording || numChannels <= 0 || numSamples <= 0)
            return;

        bool silent = true;
        for (int c = 0; c < numChannels && silent; ++c)
            for (int i = 0; i < numSamples; ++i)
                if (channels[c][i] != 0.0f) { silent = false; break; }
        if (silent)
            return;

        const int64_t pos = written.load (std::memory_order_relaxed);
        const int n = (int) std::min<int64_t> (numSamples, (int64_t) buffer.size() - pos);
        const float g = 1.0f / (float) numChannels;
        float* out = buffer.data() + pos;
        for (int i = 0; i < n; ++i)
        {
            float v = 0.0f;
            for (int c = 0; c < numChannels; ++c) v += channels[c][i];
            out[i] = v * g;
        }
        written.store (pos + n, std::memory_order_release);
        if (pos + n >= (int64_t) buffer.size())
        {
            int r = (int) State::recording;
            state.compare_exchange_strong (r, (int) State::done);
        }
    }

    /** Copia de lo grabado (mono). Llamar con la captura parada (estado done). */
    std::vector<float> take() const
    {
        const auto n = (size_t) written.load (std::memory_order_acquire);
        return std::vector<float> (buffer.begin(), buffer.begin() + (std::ptrdiff_t) std::min (n, buffer.size()));
    }

private:
    double sr = 48000.0;
    std::vector<float> buffer;
    std::atomic<int64_t> written { 0 };
    std::atomic<int> state { (int) State::idle };
};

} // namespace tx::learn
