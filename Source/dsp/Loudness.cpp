#include "Loudness.h"

namespace tx
{

namespace
{
    // Coeficientes de la ponderacion K para cualquier frecuencia de muestreo
    // (misma formulacion que pyloudnorm / libebur128, a partir de los polos analogicos de BS.1770)
    BiquadCoeffs kShelf (double fs)
    {
        const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
        const double K = std::tan (BiquadCoeffs::pi * f0 / fs);
        const double Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        return { (Vh + Vb * K / Q + K * K) / a0, 2.0 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0,
                 2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0 };
    }

    BiquadCoeffs kHighPass (double fs)
    {
        const double f0 = 38.13547087602444, Q = 0.5003270373238773;
        const double K = std::tan (BiquadCoeffs::pi * f0 / fs);
        const double a0 = 1.0 + K / Q + K * K;
        return { 1.0, -2.0, 1.0, 2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0 };
    }
}

void LoudnessMeter::prepare (double sampleRate, int numChannels)
{
    sr = sampleRate;
    shelf.assign ((size_t) numChannels, {});
    hp.assign ((size_t) numChannels, {});
    for (auto& f : shelf) { f.setChannels (1); f.c = kShelf (sr); }
    for (auto& f : hp)    { f.setChannels (1); f.c = kHighPass (sr); }
    subBlockLen = juce::jmax (1, juce::roundToInt (sr * 0.1));
    reset();
}

void LoudnessMeter::reset()
{
    for (auto& f : shelf) f.reset();
    for (auto& f : hp) f.reset();
    subCount = 0;
    subEnergy = 0.0;
    history.fill (0.0);
    histPos = histFill = 0;
    binEnergy.fill (0.0);
    binCount.fill (0);
    momentary.store (-100.0f);
    shortTerm.store (-100.0f);
    integrated.store (-100.0f);
}

void LoudnessMeter::process (const float* const* ch, int numChannels, int numSamples)
{
    if (resetRequested.exchange (false))
    {
        binEnergy.fill (0.0);
        binCount.fill (0);
        integrated.store (-100.0f);
    }

    const int nc = juce::jmin (numChannels, (int) shelf.size());
    for (int i = 0; i < numSamples; ++i)
    {
        double e = 0.0;
        for (int c = 0; c < nc; ++c)
        {
            const float y = hp[(size_t) c].process (0, shelf[(size_t) c].process (0, ch[c][i]));
            e += (double) y * y;
        }
        subEnergy += e;
        if (++subCount >= subBlockLen)
            finishSubBlock();
    }
}

void LoudnessMeter::finishSubBlock()
{
    history[(size_t) histPos] = subEnergy / (double) subCount;
    histPos = (histPos + 1) % (int) history.size();
    histFill = juce::jmin (histFill + 1, (int) history.size());
    subCount = 0;
    subEnergy = 0.0;

    auto meanOfLast = [this] (int count)
    {
        double s = 0.0;
        for (int k = 1; k <= count; ++k)
            s += history[(size_t) ((histPos - k + (int) history.size()) % (int) history.size())];
        return s / count;
    };

    if (histFill >= 4)
    {
        const double eM = meanOfLast (4);
        const float lM = energyToLufs (eM);
        momentary.store (lM);

        // Bloque de 400 ms (cada 100 ms: solapamiento del 75 %) para la integrada
        if (lM > -70.0f)
        {
            const int bin = juce::jlimit (0, numBins - 1, (int) ((lM + 70.0f) * 10.0f));
            binEnergy[(size_t) bin] += eM;
            binCount[(size_t) bin] += 1;
        }

        double sumE = 0.0;
        int n = 0;
        for (int b = 0; b < numBins; ++b) { sumE += binEnergy[(size_t) b]; n += binCount[(size_t) b]; }
        if (n > 0)
        {
            const float relGate = energyToLufs (sumE / n) - 10.0f;
            double e2 = 0.0;
            int n2 = 0;
            for (int b = 0; b < numBins; ++b)
                if (-70.0f + (float) b * 0.1f >= relGate - 0.05f) { e2 += binEnergy[(size_t) b]; n2 += binCount[(size_t) b]; }
            if (n2 > 0) integrated.store (energyToLufs (e2 / n2));
        }
    }
    if (histFill >= 30)
        shortTerm.store (energyToLufs (meanOfLast (30)));
    else if (histFill >= 4)
        shortTerm.store (energyToLufs (meanOfLast (histFill)));
}

} // namespace tx
