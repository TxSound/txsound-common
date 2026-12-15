#pragma once

#include <array>
#include <cstdint>
#include <vector>

/**
    Analisis compartido para el boton «Aprender» (C++ puro, sin JUCE: sirve tambien en las
    pruebas de consola de cada plugin). Cada funcion recibe audio mono (LearnCapture::take())
    y devuelve medidas + la propuesta del parametro critico. Los textos que lo explican al
    alumno van en el es.json de cada plugin; aqui solo hay numeros.

      Trigger  -> learnTrigger : umbral y redisparo
      DeNoise  -> learnReverb  : RT60 de la sala
      Pitch    -> learnKey     : tonalidad, modo y La de referencia

    El Asistente del Channel Strip puede ir moviendo aqui sus medidas generales (percentiles,
    nivel activo, ruido de fondo) cuando se fusione la rama 'asistente'.
*/
namespace tx::learn
{

float toDb (double amplitude);                       // 20 log10, con suelo en -200 dB
float percentile (std::vector<float> v, float pct);  // 0..100 (copia)

//==============================================================================
/** Niveles en ventanas (RMS, dBFS) y estadisticas de la parte con senal. */
struct LevelStats
{
    bool valid = false;
    double seconds = 0.0;
    float peakDb = -200.0f;
    float noiseFloorDb = -200.0f;     // percentil 5 de las ventanas (pausas)
    float activeGateDb = -200.0f;     // por encima, la ventana cuenta como «senal»
    float activeFraction = 0.0f;
    float activeRmsDb = -200.0f;
    float p10 = -200.0f, p50 = -200.0f, p90 = -200.0f;   // de la parte activa
};

std::vector<float> windowRmsDb (const float* x, int n, double sampleRate, double windowMs, double hopMs);
LevelStats levelStats (const float* x, int n, double sampleRate, double windowMs = 50.0);

//==============================================================================
/** Trigger: golpes detectados en la toma y propuesta de umbral y redisparo. */
struct TriggerLearn
{
    bool valid = false;
    int hits = 0;                     // golpes que superan el umbral propuesto
    int rejected = 0;                 // picos por debajo (sangrado, notas fantasma, ruido)
    float thresholdDb = -30.0f;       // propuesta (escala de la envolvente de deteccion: pico, dBFS)
    float retriggerMs = 30.0f;        // propuesta
    float weakestHitDb = -200.0f, loudestHitDb = -200.0f;
    float strongestRejectedDb = -200.0f;
    float separationDb = 0.0f;        // weakestHit - strongestRejected (o - ruido de fondo si no hay)
    float noiseFloorDb = -200.0f;     // de la envolvente de deteccion
    float minIntervalMs = 0.0f, medianIntervalMs = 0.0f;
    float confidence = 0.0f;          // 0..1: separacion clara y golpes suficientes
    std::vector<int64_t> hitPositions;   // inicio de cada golpe (muestras, resolucion 1 ms)
};

/** hpfHz / lpfHz: los mismos filtros de llave del detector (24 dB/oct) para medir en la misma escala. */
TriggerLearn learnTrigger (const float* x, int n, double sampleRate, double hpfHz = 30.0, double lpfHz = 12000.0);

//==============================================================================
/** DeNoise: tiempo de reverberacion estimado a ciegas en las caidas libres de la toma. */
struct ReverbLearn
{
    bool valid = false;
    float rt60 = 0.6f;                // propuesta (s)
    int decays = 0;                   // caidas libres usadas
    float rtLow = 0.0f, rtHigh = 0.0f;   // percentiles 10 y 50 de las caidas (dispersion)
    float noiseFloorDb = -200.0f;
    float confidence = 0.0f;
};

ReverbLearn learnReverb (const float* x, int n, double sampleRate);

//==============================================================================
/** Pitch: afinacion de la toma, tonalidad y La de referencia. */
struct KeyLearn
{
    bool valid = false;
    int root = 0;                     // 0 = Do ... 11 = Si
    bool minor = false;
    float confidence = 0.0f;          // 0..1: distancia entre la mejor tonalidad y la segunda
    int secondRoot = 0;  bool secondMinor = false;
    float tuningCents = 0.0f;         // desviacion media respecto a La 440 (-50..+50)
    float referenceHz = 440.0f;       // 440 * 2^(tuningCents/1200)
    float voicedSeconds = 0.0f;
    float f0Median = 0.0f, f0Low = 0.0f, f0High = 0.0f;   // percentiles 50, 5 y 95 (tesitura)
    std::array<float, 12> chroma {};  // peso de cada clase de nota (suma 1), ya corregida la afinacion
};

KeyLearn learnKey (const float* x, int n, double sampleRate);

/**
    Fraccion del peso de 'chroma' que cae dentro de cada mascara de clases de nota
    (bit 0 = Do). Sirve para elegir la escala del plugin que mejor encaja con la toma.
*/
std::vector<float> scaleFit (const std::array<float, 12>& chroma, const std::vector<uint16_t>& masks);

//==============================================================================
/** Seguimiento de f0 (YIN). Una medida cada hopMs; 0 = sin tono. Publico para otros usos (Strip, Pitch). */
std::vector<float> trackPitch (const float* x, int n, double sampleRate, double hopMs = 10.0,
                               float minHz = 60.0f, float maxHz = 1100.0f);

} // namespace tx::learn
