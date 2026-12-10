#pragma once

#include "Biquad.h"
#include "SpeechDetector.h"
#include "TruePeak.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace tx
{

/**
    Analizador de sonoridad completo para entrega (EBU R128 / ITU-R BS.1770-4):
      - Momentanea (400 ms) y corto plazo (3 s) con sus maximos.
      - Integrada de programa (puerta absoluta -70 LUFS y relativa -10 LU).
      - Integrada de dialogo: misma medida solo sobre los bloques con voz (SpeechDetector), en dos
        variantes: con puerta relativa (BS.1770-4) y sin ella (BS.1770-1, la que pide Netflix).
      - LRA segun EBU Tech 3342 (corto plazo cada 100 ms, puertas -70 LUFS y -20 LU, p10-p95).
      - Pico verdadero (TruePeakDetector) y pico de muestra, con lista de excesos sobre un umbral.
      - Historial cada 100 ms (M, S, pico verdadero del tramo, voz) para graficas e informes.
    Mono y estereo (peso 1 por canal; sin canales envolventes).

    Hilos: process() en el hilo de audio (sin reservas de memoria); las lecturas son atomicas.
    El historial y los excesos se escriben antes de publicar su contador (release), asi que
    la interfaz puede leer [0, getHistoryCount()) y [0, getOverCount()) sin bloqueos.
    reset() no debe llamarse a la vez que process(): desde otros hilos, usar requestReset().
*/
class LoudnessAnalyzer
{
public:
    struct HistoryPoint
    {
        float momentary = -100.0f, shortTerm = -100.0f, truePeak = -100.0f;
        bool speech = false;
        int64_t position = 0;   // muestra de la linea de tiempo al final del tramo
    };

    struct Over
    {
        int64_t start = 0, end = 0;   // muestras de la linea de tiempo
        float peak = -100.0f;         // dBTP
    };

    static constexpr float floorLufs = -100.0f;

    void prepare (double sampleRate, int numChannels, double maxHours = 6.0);
    void reset();
    void requestReset() { resetRequested.store (true); }

    /** Posicion en la linea de tiempo (muestras) de la primera muestra del proximo bloque.
        Si no se llama, la posicion avanza sola con cada bloque. */
    void setTimelinePosition (int64_t samplePos) { nextPosition = samplePos; positionValid = true; }

    /** Umbral de los excesos de pico verdadero (dBTP). */
    void setOverThreshold (float dBTP) { overThreshold.store (dBTP); }

    void process (const float* const* channels, int numChannels, int numSamples);

    // Lecturas (dB / LUFS / LU; -100 = sin dato)
    float getMomentary() const        { return momentary.load(); }
    float getShortTerm() const        { return shortTerm.load(); }
    float getIntegrated() const       { return integrated.load(); }
    float getIntegratedDialogue() const { return integratedDialogue.load(); }
    float getIntegratedDialogue1770_1() const { return integratedDialogue1.load(); }
    float getLRA() const              { return lra.load(); }
    float getMaxMomentary() const     { return maxMomentary.load(); }
    float getMaxShortTerm() const     { return maxShortTerm.load(); }
    float getTruePeak() const         { return truePeakMax.load(); }
    float getSamplePeak() const       { return samplePeakMax.load(); }
    float getRecentTruePeak() const   { return recentTruePeak.load(); }   // ultimo tramo de 100 ms
    float getSpeechPercent() const    { return speechPercent.load(); }
    bool  isSpeechNow() const         { return speechNow.load(); }
    double getMeasuredSeconds() const { return (double) measuredSamples.load() / sr; }
    double getSampleRate() const      { return sr; }
    int64_t getFirstPosition() const  { return firstPosition.load(); }

    int getHistoryCount() const { return historyCount.load (std::memory_order_acquire); }
    const HistoryPoint& getHistory (int i) const { return history[(size_t) i]; }
    int getOverCount() const    { return overCount.load (std::memory_order_acquire); }
    Over getOver (int i) const  { return overs[(size_t) i]; }
    bool historyIsFull() const  { return historyCount.load() >= (int) history.size(); }

    static float energyToLufs (double e) { return e > 1.0e-12 ? (float) (-0.691 + 10.0 * std::log10 (e)) : floorLufs; }
    static float gainToDb (float g)      { return g > 1.0e-6f ? 20.0f * std::log10 (g) : floorLufs; }

private:
    static constexpr int numBins = 750;   // 0,1 LU por casilla, de -70 a +5 LUFS
    struct Histogram
    {
        std::array<double, numBins> energy {};
        std::array<int, numBins> count {};
        void clear() { energy.fill (0.0); count.fill (0); }
        void add (float lufs, double e)
        {
            const int b = std::clamp ((int) ((lufs + 70.0f) * 10.0f), 0, numBins - 1);
            energy[(size_t) b] += e;
            count[(size_t) b] += 1;
        }
        float gatedLoudness (float relativeGateLU) const;
        float range() const;   // LRA (Tech 3342)
    };

    void finishSubBlock();
    void closeOver();

    double sr = 48000.0;
    int nch = 2;
    std::vector<Biquad> shelf, hp;
    TruePeakDetector tp;
    SpeechDetector speechDet;

    int subBlockLen = 4800, subCount = 0;
    double subEnergy = 0.0;
    float subTruePeak = 0.0f;
    std::array<double, 30> sub {};
    int subPos = 0, subFill = 0;

    Histogram blocks, dialogue, shortTerms;
    int totalBlocks = 0, speechBlocks = 0;

    std::vector<HistoryPoint> history;
    std::atomic<int> historyCount { 0 };

    std::vector<Over> overs;
    std::atomic<int> overCount { 0 };
    bool overOpen = false;
    Over current;

    int64_t nextPosition = 0, samplePosition = 0;
    bool positionValid = false;

    std::atomic<bool> resetRequested { false };
    std::atomic<float> overThreshold { -1.0f };
    std::atomic<float> momentary { floorLufs }, shortTerm { floorLufs }, integrated { floorLufs },
                       integratedDialogue { floorLufs }, integratedDialogue1 { floorLufs }, lra { 0.0f }, maxMomentary { floorLufs },
                       maxShortTerm { floorLufs }, truePeakMax { floorLufs }, samplePeakMax { floorLufs },
                       recentTruePeak { floorLufs }, speechPercent { 0.0f };
    std::atomic<bool> speechNow { false };
    std::atomic<int64_t> measuredSamples { 0 }, firstPosition { -1 };
};

} // namespace tx
