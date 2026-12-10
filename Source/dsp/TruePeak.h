#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace tx
{

/**
    Detector de pico verdadero (ITU-R BS.1770-4, anexo 2) por sobremuestreo polifasico.

    - Factor: 8x hasta 48 kHz, 4x hasta 96 kHz, 2x por encima (BS.1770 pide al menos 4x
      a 48 kHz; con 8x el error de pico entre muestras baja de ~0,7 dB a ~0,2 dB en el peor caso).
    - Filtro: sinc con ventana de Kaiser (beta 8), 48 coeficientes por fase, corte en la Nyquist
      original: plano a +-0,05 dB hasta 20 kHz a 44,1 kHz en todas las fases. La fase 0 reproduce la
      muestra original y esta tambien cuenta: TP >= pico de muestra.
    - processSample() devuelve el maximo absoluto de las L muestras interpoladas que caen entre
      la muestra anterior y la actual, retrasadas groupDelay() muestras.
    Sin reservas de memoria en el hilo de audio (todo en prepare()).
*/
class TruePeakDetector
{
public:
    static constexpr int tapsPerPhase = 48;

    void prepare (double sampleRate, int numChannels)
    {
        factor = sampleRate <= 48000.5 ? 8 : (sampleRate <= 96000.5 ? 4 : 2);
        buildKernel();
        hist.assign ((size_t) numChannels, std::vector<float> ((size_t) tapsPerPhase * 2, 0.0f));
        pos.assign ((size_t) numChannels, 0);
    }

    void reset()
    {
        for (auto& h : hist) std::fill (h.begin(), h.end(), 0.0f);
        std::fill (pos.begin(), pos.end(), 0);
    }

    int getFactor() const { return factor; }

    /** Retraso del detector respecto a la entrada (en muestras de la frecuencia original) */
    static constexpr int groupDelay() { return tapsPerPhase / 2; }

    /** Pico absoluto (lineal) interpolado en el intervalo que termina en esta muestra. */
    inline float processSample (int ch, float x)
    {
        auto& h = hist[(size_t) ch];
        int& p = pos[(size_t) ch];
        // Linea doble: la ventana de tapsPerPhase muestras siempre es contigua
        h[(size_t) p] = x;
        h[(size_t) (p + tapsPerPhase)] = x;
        p = (p + 1) % tapsPerPhase;
        const float* w = h.data() + p;   // w[0] = mas antigua, w[taps-1] = actual

        float peak = 0.0f;
        for (int ph = 0; ph < factor; ++ph)
        {
            const float* k = kernel.data() + (size_t) ph * tapsPerPhase;
            float acc = 0.0f;
            for (int t = 0; t < tapsPerPhase; ++t)
                acc += k[t] * w[t];
            peak = std::max (peak, std::abs (acc));
        }
        return std::max (peak, std::abs (w[tapsPerPhase / 2 - 1]));
    }

private:
    static double besselI0 (double x)
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 30; ++k)
        {
            term *= (x / (2.0 * k)) * (x / (2.0 * k));
            sum += term;
        }
        return sum;
    }

    void buildKernel()
    {
        // Prototipo de N = L * taps coeficientes a la frecuencia sobremuestreada.
        // La fase ph calcula el punto situado ph/L muestras despues de w[taps/2 - 1].
        constexpr double pi = 3.14159265358979323846;
        const int L = factor, N = L * tapsPerPhase;
        const double beta = 8.0, i0b = besselI0 (beta), fc = 1.0;
        kernel.assign ((size_t) N, 0.0f);
        for (int ph = 0; ph < L; ++ph)
        {
            double sum = 0.0;
            std::vector<double> k ((size_t) tapsPerPhase);
            for (int t = 0; t < tapsPerPhase; ++t)
            {
                // distancia (en muestras originales) entre el punto buscado y la muestra t
                const double d = (double) (tapsPerPhase / 2 - 1 - t) + (double) ph / L;
                const double sinc = std::abs (d) < 1e-12 ? 1.0 : std::sin (pi * fc * d) / (pi * fc * d);
                const double r = d / (tapsPerPhase / 2.0);
                const double win = std::abs (r) >= 1.0 ? 0.0 : besselI0 (beta * std::sqrt (1.0 - r * r)) / i0b;
                k[(size_t) t] = sinc * win;
                sum += k[(size_t) t];
            }
            for (int t = 0; t < tapsPerPhase; ++t)   // ganancia unidad en continua por fase
                kernel[(size_t) (ph * tapsPerPhase + t)] = (float) (k[(size_t) t] / sum);
        }
    }

    int factor = 8;
    std::vector<float> kernel;
    std::vector<std::vector<float>> hist;
    std::vector<int> pos;
};

} // namespace tx
