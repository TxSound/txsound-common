#pragma once

#include <atomic>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

namespace tx
{
/**
    Politica de demo unica de la suite TxSound (sin licencia valida):

    - Gracia: el plugin funciona COMPLETO durante 10 minutos de SENAL procesada por carga
      (bloques con pico > -80 dBFS). No cuenta el tiempo con el transporte parado ni con silencio:
      en clase el plugin puede estar cargado mucho rato mientras se explica sin gastar la gracia.
    - Despues: 1 s de hueco cada 60 s, con rampas de 20 ms (nunca un corte seco, sin clics).
      Afecta igual a la exportacion offline. La interfaz avisa de cada hueco.

    Audio:      demoGate.apply (buffer, numChannels, sampleRate);   // solo si ! licence->isLicensed()
    Interfaz:   demoGate.statusText()  (hilo de mensajes; el pie de licencia lo muestra)
*/
class DemoGate
{
public:
    static constexpr double graceSeconds  = 10.0 * 60.0;
    static constexpr double periodSeconds = 60.0;
    static constexpr double dipSeconds    = 1.0;
    static constexpr double rampSeconds   = 0.020;

    /** Hilo de audio. No reserva memoria ni bloquea. */
    void apply (juce::AudioBuffer<float>& buffer, int numChannels, double sampleRate) noexcept
    {
        const double sr = juce::jmax (8000.0, sampleRate);
        const int n = buffer.getNumSamples();
        numChannels = juce::jmin (numChannels, buffer.getNumChannels());

        if (graceActive())
        {
            float peak = 0.0f;
            for (int ch = 0; ch < numChannels; ++ch)
                peak = juce::jmax (peak, buffer.getMagnitude (ch, 0, n));
            if (peak > 1.0e-4f)   // -80 dBFS
                signalSeconds.store (signalSeconds.load (std::memory_order_relaxed) + n / sr, std::memory_order_relaxed);
            dipping.store (false, std::memory_order_relaxed);
            return;
        }

        const auto period = (int64_t) (sr * periodSeconds);
        const auto len    = (int64_t) (sr * dipSeconds);
        const auto ramp   = juce::jmax<int64_t> (1, (int64_t) (sr * rampSeconds));
        bool any = false;

        for (int i = 0; i < n; ++i)
        {
            const int64_t pos = (counter + i) % period;
            if (pos >= len) continue;
            any = true;
            // 1 fuera del hueco, 0 en el centro: rampas de 20 ms en los dos bordes
            const float edge = (float) juce::jmin (pos, len - pos) / (float) ramp;
            const float gain = 1.0f - juce::jlimit (0.0f, 1.0f, edge);
            for (int ch = 0; ch < numChannels; ++ch)
                buffer.getWritePointer (ch)[i] *= gain;
        }
        counter = (counter + n) % period;
        dipping.store (any, std::memory_order_relaxed);
    }

    bool graceActive() const noexcept   { return signalSeconds.load (std::memory_order_relaxed) < graceSeconds; }
    int secondsLeftInGrace() const      { return (int) juce::jmax (0.0, graceSeconds - signalSeconds.load (std::memory_order_relaxed)); }
    bool isDipping() const noexcept     { return dipping.load (std::memory_order_relaxed); }

    /** Texto para el pie de licencia (hilo de mensajes). */
    juce::String statusText() const
    {
        if (graceActive())
        {
            const int s = secondsLeftInGrace();
            return juce::String::fromUTF8 ("completo durante ") + juce::String (s / 60) + ":"
                 + juce::String (s % 60).paddedLeft ('0', 2) + juce::String::fromUTF8 (" min de señal");
        }
        return isDipping() ? juce::String::fromUTF8 ("● HUECO DEMO (1 s)")
                           : juce::String::fromUTF8 ("1 s de silencio cada 60 s");
    }

private:
    std::atomic<double> signalSeconds { 0.0 };
    std::atomic<bool> dipping { false };
    int64_t counter = 0;   // solo hilo de audio
};
} // namespace tx
