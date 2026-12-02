#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "dsp/AnalyserFifo.h"

/**
    Analizador por bandas de 1/3 de octava (31 bandas, 20 Hz - 20 kHz).

    Barras = salida de la cadena. Marca fina = entrada.
    Color de la barra segun lo que hacen los procesos en esa banda:
      ambar  -> el proceso quita nivel (compresion, filtrado)
      cian   -> el proceso anade nivel (saturacion, realce)
      verde  -> sin cambio apreciable (menos de 1 dB)
*/
class SpectrumAnalyser : public juce::Component
{
public:
    static constexpr int fftOrder = 12;
    static constexpr int fftSize = 1 << fftOrder;   // 4096
    static constexpr int numBands = 31;

    SpectrumAnalyser();

    // Llamar desde el temporizador de la interfaz
    void update (tx::AnalyserFifo& inFifo, tx::AnalyserFifo& outFifo, double sampleRate);

    void paint (juce::Graphics&) override;

    static float bandCentre (int band) { return 1000.0f * std::pow (2.0f, (float) (band - 17) / 3.0f); }

private:
    struct Channel
    {
        std::vector<float> ring = std::vector<float> ((size_t) fftSize, 0.0f);
        int writePos = 0;
        std::array<float, numBands> levelDb {};
    };

    void computeBands (Channel& c, double sampleRate);

    juce::dsp::FFT fft { fftOrder };
    std::vector<float> window, fftData;
    Channel in, out;
};
