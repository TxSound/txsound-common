#pragma once

#include <juce_core/juce_core.h>

namespace tx
{

/**
    Cola sin bloqueos para enviar audio (mono) del hilo de audio a la interfaz.
    Si la interfaz no lee a tiempo, las muestras sobrantes se descartan.
*/
class AnalyserFifo
{
public:
    explicit AnalyserFifo (int capacity = 32768) : fifo (capacity), data ((size_t) capacity) {}

    void push (const float* samples, int num)
    {
        int s1, n1, s2, n2;
        fifo.prepareToWrite (num, s1, n1, s2, n2);
        if (n1 > 0) std::copy (samples, samples + n1, data.begin() + s1);
        if (n2 > 0) std::copy (samples + n1, samples + n1 + n2, data.begin() + s2);
        fifo.finishedWrite (n1 + n2);
    }

    // Lee todo lo disponible y lo pasa a 'sink' en trozos
    template <typename Sink>
    void pull (Sink&& sink)
    {
        int s1, n1, s2, n2;
        fifo.prepareToRead (fifo.getNumReady(), s1, n1, s2, n2);
        if (n1 > 0) sink (data.data() + s1, n1);
        if (n2 > 0) sink (data.data() + s2, n2);
        fifo.finishedRead (n1 + n2);
    }

private:
    juce::AbstractFifo fifo;
    std::vector<float> data;
};

} // namespace tx
