#pragma once

#include "Biquad.h"
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>

namespace tx
{

/**
    Medidor de sonoridad segun ITU-R BS.1770-4 / EBU R128.
      - Ponderacion K (shelf de agudos + paso alto RLB)
      - Momentanea (400 ms), corto plazo (3 s) e integrada con puerta absoluta (-70 LUFS)
        y relativa (-10 LU), en bloques de 400 ms con solapamiento del 75 %.
    Se alimenta desde el hilo de audio; las lecturas son atomicas.
*/
class LoudnessMeter
{
public:
    void prepare (double sampleRate, int numChannels);
    void reset();
    void resetIntegrated() { resetRequested.store (true); }

    // Procesa un bloque (canales separados). Para estereo, peso 1 por canal.
    void process (const float* const* channels, int numChannels, int numSamples);

    float getMomentary() const  { return momentary.load(); }
    float getShortTerm() const  { return shortTerm.load(); }
    float getIntegrated() const { return integrated.load(); }

    static float energyToLufs (double e) { return e > 1.0e-12 ? (float) (-0.691 + 10.0 * std::log10 (e)) : -100.0f; }

private:
    void finishSubBlock();

    double sr = 48000.0;
    std::vector<Biquad> shelf, hp;
    int subBlockLen = 4800, subCount = 0;
    double subEnergy = 0.0;

    // Energia media de los ultimos 30 sub-bloques de 100 ms
    std::array<double, 30> history {};
    int histPos = 0, histFill = 0;

    // Integrada: histograma de bloques de 400 ms (0,1 LU por casilla, de -70 a +5 LUFS)
    static constexpr int numBins = 750;
    std::array<double, numBins> binEnergy {};
    std::array<int, numBins> binCount {};
    std::atomic<bool> resetRequested { false };

    std::atomic<float> momentary { -100.0f }, shortTerm { -100.0f }, integrated { -100.0f };
};

} // namespace tx
