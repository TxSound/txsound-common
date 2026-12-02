#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

namespace tx
{
/** Modo demo de los plugins TxSound: cada 10 s, 0,4 s de ruido a -24 dBFS con rampas de 20 ms. */
class DemoNoise
{
public:
    void apply (juce::AudioBuffer<float>& buffer, int numChannels, double sampleRate)
    {
        const double sr = juce::jmax (8000.0, sampleRate);
        const int64_t period = (int64_t) (sr * 10.0), len = (int64_t) (sr * 0.4), ramp = (int64_t) (sr * 0.02);
        const float amp = 0.063f;
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const int64_t pos = (counter + i) % period;
            if (pos >= len) continue;
            const float env = juce::jmin (1.0f, (float) juce::jmin (pos, len - pos) / (float) ramp);
            const float n = (random.nextFloat() * 2.0f - 1.0f) * amp * env;
            for (int ch = 0; ch < numChannels; ++ch)
                buffer.addSample (ch, i, n);
        }
        counter = (counter + buffer.getNumSamples()) % period;
    }

private:
    int64_t counter = 0;
    juce::Random random;
};
}
