#include "LoudnessAnalyzer.h"

#include <algorithm>
#include <cmath>

namespace tx
{

namespace
{
    // Ponderacion K para cualquier frecuencia de muestreo (polos analogicos de BS.1770,
    // misma formulacion que pyloudnorm / libebur128 y que tx::LoudnessMeter)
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

    float binLevel (int b) { return -70.0f + (float) b * 0.1f; }
}

// ---------------------------------------------------------------------------
float LoudnessAnalyzer::Histogram::gatedLoudness (float relativeGateLU) const
{
    double sumE = 0.0;
    long n = 0;
    for (int b = 0; b < numBins; ++b) { sumE += energy[(size_t) b]; n += count[(size_t) b]; }
    if (n == 0) return floorLufs;

    const float gate = energyToLufs (sumE / (double) n) + relativeGateLU;
    double e2 = 0.0;
    long n2 = 0;
    for (int b = 0; b < numBins; ++b)
        if (binLevel (b) >= gate - 0.05f) { e2 += energy[(size_t) b]; n2 += count[(size_t) b]; }
    return n2 > 0 ? energyToLufs (e2 / (double) n2) : floorLufs;
}

float LoudnessAnalyzer::Histogram::range() const
{
    // Puerta relativa de -20 LU sobre la media en energia de los valores de corto plazo
    double sumE = 0.0;
    long n = 0;
    for (int b = 0; b < numBins; ++b) { sumE += energy[(size_t) b]; n += count[(size_t) b]; }
    if (n == 0) return 0.0f;
    const float gate = energyToLufs (sumE / (double) n) - 20.0f;

    long total = 0;
    int first = numBins;
    for (int b = 0; b < numBins; ++b)
        if (binLevel (b) >= gate - 0.05f && count[(size_t) b] > 0)
        {
            total += count[(size_t) b];
            first = std::min (first, b);
        }
    if (total < 2) return 0.0f;

    // Percentiles 10 y 95 (valor central de la casilla)
    auto percentile = [&] (double p)
    {
        const long target = (long) std::ceil (p * (double) total);
        long acc = 0;
        for (int b = first; b < numBins; ++b)
        {
            acc += count[(size_t) b];
            if (acc >= std::max (1L, target)) return binLevel (b) + 0.05f;
        }
        return binLevel (numBins - 1);
    };
    return std::max (0.0f, percentile (0.95) - percentile (0.10));
}

// ---------------------------------------------------------------------------
void LoudnessAnalyzer::prepare (double sampleRate, int numChannels, double maxHours)
{
    sr = sampleRate;
    nch = std::max (1, numChannels);
    shelf.assign ((size_t) nch, {});
    hp.assign ((size_t) nch, {});
    for (auto& f : shelf) { f.setChannels (1); f.c = kShelf (sr); }
    for (auto& f : hp)    { f.setChannels (1); f.c = kHighPass (sr); }
    tp.prepare (sr, nch);
    speechDet.prepare (sr);
    subBlockLen = std::max (1, (int) std::lround (sr * 0.1));
    history.assign ((size_t) std::max (600.0, maxHours * 36000.0), {});
    overs.assign (2000, {});
    reset();
}

void LoudnessAnalyzer::reset()
{
    for (auto& f : shelf) f.reset();
    for (auto& f : hp) f.reset();
    tp.reset();
    speechDet.reset();
    subCount = 0;
    subEnergy = 0.0;
    subTruePeak = 0.0f;
    sub.fill (0.0);
    subPos = subFill = 0;
    blocks.clear();
    dialogue.clear();
    shortTerms.clear();
    totalBlocks = speechBlocks = 0;
    historyCount.store (0, std::memory_order_release);
    overCount.store (0, std::memory_order_release);
    overOpen = false;
    samplePosition = nextPosition;

    for (auto* a : { &momentary, &shortTerm, &integrated, &integratedDialogue, &integratedDialogue1, &maxMomentary,
                     &maxShortTerm, &truePeakMax, &samplePeakMax, &recentTruePeak })
        a->store (floorLufs);
    lra.store (0.0f);
    speechPercent.store (0.0f);
    speechNow.store (false);
    measuredSamples.store (0);
    firstPosition.store (-1);
}

void LoudnessAnalyzer::process (const float* const* ch, int numChannels, int numSamples)
{
    if (resetRequested.exchange (false))
        reset();

    if (positionValid)
    {
        // Un salto en la linea de tiempo cierra el exceso abierto
        if (overOpen && nextPosition != samplePosition) closeOver();
        samplePosition = nextPosition;
        positionValid = false;
    }
    if (firstPosition.load() < 0) firstPosition.store (samplePosition);

    const int nc = std::min (numChannels, nch);
    const float thr = std::pow (10.0f, overThreshold.load() / 20.0f);
    float samplePeak = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        double e = 0.0;
        float peak = 0.0f, mono = 0.0f;
        for (int c = 0; c < nc; ++c)
        {
            const float x = ch[c][i];
            const float y = hp[(size_t) c].process (0, shelf[(size_t) c].process (0, x));
            e += (double) y * y;
            peak = std::max (peak, tp.processSample (c, x));
            samplePeak = std::max (samplePeak, std::abs (x));
            mono += x;
        }
        subEnergy += e;
        subTruePeak = std::max (subTruePeak, peak);

        if (speechDet.processSample (mono))
            speechNow.store (speechDet.isSpeech());

        // Excesos de pico verdadero (posicion corregida con el retraso del detector)
        const int64_t pos = samplePosition + i - TruePeakDetector::groupDelay();
        if (peak > thr)
        {
            const float db = gainToDb (peak);
            if (overOpen && pos - current.end <= (int64_t) (sr * 0.5))
            {
                current.end = pos;
                current.peak = std::max (current.peak, db);
            }
            else
            {
                if (overOpen) closeOver();
                overOpen = true;
                current = { pos, pos, db };
            }
        }

        if (++subCount >= subBlockLen)
        {
            samplePosition += i + 1;   // posicion al final del tramo (provisional)
            finishSubBlock();
            samplePosition -= i + 1;
        }
    }

    samplePosition += numSamples;
    nextPosition = samplePosition;
    measuredSamples.fetch_add (numSamples);
    if (samplePeak > 0.0f)
        samplePeakMax.store (std::max (samplePeakMax.load(), gainToDb (samplePeak)));
}

void LoudnessAnalyzer::closeOver()
{
    const int n = overCount.load (std::memory_order_relaxed);
    if (n < (int) overs.size())
    {
        overs[(size_t) n] = current;
        overCount.store (n + 1, std::memory_order_release);
    }
    overOpen = false;
}

void LoudnessAnalyzer::finishSubBlock()
{
    sub[(size_t) subPos] = subEnergy / (double) subCount;
    subPos = (subPos + 1) % (int) sub.size();
    subFill = std::min (subFill + 1, (int) sub.size());
    subCount = 0;
    subEnergy = 0.0;

    const float tpDb = gainToDb (subTruePeak);
    recentTruePeak.store (tpDb);
    if (subTruePeak > 0.0f)
        truePeakMax.store (std::max (truePeakMax.load(), tpDb));
    subTruePeak = 0.0f;

    // Un exceso que lleva mas de 0,5 s sin repetirse se cierra
    if (overOpen && samplePosition - current.end > (int64_t) (sr * 0.5))
        closeOver();

    auto meanOfLast = [this] (int count)
    {
        double s = 0.0;
        for (int k = 1; k <= count; ++k)
            s += sub[(size_t) ((subPos - k + (int) sub.size()) % (int) sub.size())];
        return s / count;
    };

    const bool isSpeech = speechDet.isSpeech();
    HistoryPoint hpnt;
    hpnt.truePeak = tpDb;
    hpnt.speech = isSpeech;
    hpnt.position = samplePosition;

    if (subFill >= 4)
    {
        // Bloque de 400 ms (cada 100 ms: solapamiento del 75 %)
        const double eM = meanOfLast (4);
        const float lM = energyToLufs (eM);
        momentary.store (lM);
        maxMomentary.store (std::max (maxMomentary.load(), lM));
        hpnt.momentary = lM;

        if (lM > -70.0f)
        {
            blocks.add (lM, eM);
            ++totalBlocks;
            if (isSpeech)
            {
                dialogue.add (lM, eM);
                ++speechBlocks;
            }
        }
        integrated.store (blocks.gatedLoudness (-10.0f));
        integratedDialogue.store (dialogue.gatedLoudness (-10.0f));
        integratedDialogue1.store (dialogue.gatedLoudness (-1000.0f));   // sin puerta relativa
        speechPercent.store (totalBlocks > 0 ? 100.0f * (float) speechBlocks / (float) totalBlocks : 0.0f);
    }

    if (subFill >= 30)
    {
        const double eS = meanOfLast (30);
        const float lS = energyToLufs (eS);
        shortTerm.store (lS);
        maxShortTerm.store (std::max (maxShortTerm.load(), lS));
        hpnt.shortTerm = lS;
        if (lS > -70.0f)
        {
            shortTerms.add (lS, eS);
            lra.store (shortTerms.range());
        }
    }
    else if (subFill >= 4)
    {
        shortTerm.store (energyToLufs (meanOfLast (subFill)));   // indicacion mientras se llena
    }

    const int n = historyCount.load (std::memory_order_relaxed);
    if (n < (int) history.size())
    {
        history[(size_t) n] = hpnt;
        historyCount.store (n + 1, std::memory_order_release);
    }
}

} // namespace tx
