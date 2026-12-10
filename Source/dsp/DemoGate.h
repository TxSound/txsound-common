#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include "licensing/License.h"   // tx::kDemoSeconds (kit unificado: 5 minutos de gracia)

namespace tx
{
/**
    Politica de demo unica para toda la suite TxSound (ver ThirdParty/kit_licencias/INTEGRACION.md,
    paso 5): sin licencia valida, cada plugin funciona completo durante kDemoSeconds (5 minutos)
    desde que se carga -- tiempo real, no tiempo de audio procesado --, y pasado ese plazo degrada
    metiendo 1 s de silencio cada 60 s, con rampas de 20 ms para no cortar nunca en seco.

    Uso tipico en el procesador:

        tx::DemoGate demoGate;
        ...
        if (! licence->isLicensed())
            demoGate.apply (buffer, numChannels, getSampleRate());

    secondsLeftInGrace() alimenta el aviso visible de la interfaz mientras dura la gracia;
    pasado ese plazo la interfaz debe avisar que el plugin esta en modo degradado.
*/
class DemoGate
{
public:
    DemoGate() : loadedMs (juce::Time::getMillisecondCounterHiRes()) {}

    /** true mientras el plugin funciona completo (gracia de 5 min desde la carga). */
    bool graceActive() const
    {
        return (juce::Time::getMillisecondCounterHiRes() - loadedMs) < (double) kDemoSeconds * 1000.0;
    }

    /** Segundos que quedan de gracia (0 si ya ha terminado). Solo para la interfaz (hilo de mensajes). */
    int secondsLeftInGrace() const
    {
        const double left = (double) kDemoSeconds - (juce::Time::getMillisecondCounterHiRes() - loadedMs) / 1000.0;
        return (int) juce::jmax (0.0, left);
    }

    /**
        Degradacion tras la gracia: 1 s de silencio cada 60 s con rampas de 20 ms (nunca un corte
        brusco). No hace nada mientras dura la gracia. Llamar solo cuando ! licencia->isLicensed().
    */
    void apply (juce::AudioBuffer<float>& buffer, int numChannels, double sampleRate)
    {
        if (graceActive())
            return;

        const double sr = juce::jmax (8000.0, sampleRate);
        const int64_t period = (int64_t) (sr * 60.0);   // cada 60 s
        const int64_t len    = (int64_t) (sr * 1.0);    // 1 s de silencio
        const int64_t ramp   = (int64_t) (sr * 0.02);   // rampas de 20 ms

        const int n = buffer.getNumSamples();
        for (int i = 0; i < n; ++i)
        {
            const int64_t pos = (counter + i) % period;
            if (pos >= len) continue;

            // 0 en los bordes del tramo de silencio, 1 en el centro: atenuacion suave, sin corte.
            const float edge = (float) juce::jmin (pos, len - pos) / (float) juce::jmax<int64_t> (1, ramp);
            const float attenuate = juce::jlimit (0.0f, 1.0f, edge);   // 1 = silencio total
            const float gain = 1.0f - attenuate;
            for (int ch = 0; ch < numChannels; ++ch)
                buffer.applyGain (ch, i, 1, gain);
        }
        counter = (counter + n) % period;
    }

private:
    double loadedMs;
    int64_t counter = 0;
};
} // namespace tx
