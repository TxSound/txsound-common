#pragma once

#include "doctor/PluginDoctor.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <cstring>

namespace tx::doctor
{
/** Lo comun a los Host de los plugins: frecuencia, canales y «ha cambiado algun ajuste». Falta decir que se mide. */
class ProcessorHost : public Host
{
public:
    explicit ProcessorHost (juce::AudioProcessor& p) : processor (p) {}
    double sampleRate() const override { return processor.getSampleRate() > 0.0 ? processor.getSampleRate() : 48000.0; }
    int numChannels() const override   { return juce::jlimit (1, 2, processor.getMainBusNumOutputChannels()); }

    juce::uint64 stateVersion() const override
    {
        juce::uint64 h = 1469598103934665603ull;
        for (auto* p : processor.getParameters())
        {
            const float v = p->getValue();
            juce::uint32 bits;
            std::memcpy (&bits, &v, sizeof bits);
            h = (h ^ bits) * 1099511628211ull;
        }
        return h | 1u;
    }

protected:
    juce::AudioProcessor& processor;
};

/** Un Device hecho con funciones, para no escribir una clase por cada cosa que se mide. */
struct LambdaDevice : Device
{
    std::function<void (double, int)> onPrepare;
    std::function<void()> onReset;
    std::function<void (juce::AudioBuffer<float>&)> onProcess;
    std::function<int()> onLatency;

    void prepare (double sr, int ch) override                { if (onPrepare) onPrepare (sr, ch); }
    void reset() override                                    { if (onReset) onReset(); }
    void process (juce::AudioBuffer<float>& b) override      { if (onProcess) onProcess (b); }
    int latencySamples() const override                      { return onLatency ? onLatency() : 0; }
};
} // namespace tx::doctor
