// AssistCore.h: lo comun al Asistente de los plugins TxSound (C++ puro, sin JUCE; textos en UTF-8).
//
// El motor (AssistantEngine) captura la toma, la analiza en un hilo aparte y guarda el informe; el panel
// (AssistantPanel) lo ensena. Lo propio de cada plugin va en un Brain: que mide, que propone y como
// comprueba por simulacion que la propuesta funciona.
#pragma once

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace tx::assist
{
using Audio = std::vector<std::vector<float>>;                    // canales (1 o 2)
using Params = std::map<std::string, float>;                      // id del parametro -> valor real
using ExitFn = std::function<bool()>;
using ProgressFn = std::function<void (const std::string&)>;

/** Una fuente o un objetivo de Resources/assistant/perfiles.json. Los numeros y textos propios de cada plugin van por nombre. */
struct Rule
{
    std::string id, name, note;
    std::map<std::string, float> num;
    std::map<std::string, std::string> text;

    float get (const std::string& key, float def) const        { const auto i = num.find (key);  return i != num.end()  ? i->second : def; }
    std::string str (const std::string& key, const std::string& def = {}) const { const auto i = text.find (key); return i != text.end() ? i->second : def; }
    bool has (const std::string& key) const                    { return num.count (key) > 0 || text.count (key) > 0; }
};

/** Lo que se analiza. «key» es la llave (entrada lateral), con las mismas muestras que «main»; vacia si no hay. */
struct Take
{
    Audio main, key;
    double sampleRate = 48000.0;
    std::string origin;
    bool fromFile = false;

    int samples() const     { return main.empty() ? 0 : (int) main[0].size(); }
    double seconds() const  { return samples() / sampleRate; }
};

constexpr float notMeasured = std::numeric_limits<float>::quiet_NaN();
inline bool measured (float v) { return ! std::isnan (v); }

/** Una fila de la tabla Entrada / Tu ajuste / Propuesta. */
struct RowDef
{
    std::string name, unit;
    int decimals = 1;
    std::vector<std::string> names;     // si no esta vacio, el valor es un indice: tonalidades, perfiles…
};

using Outcome = std::vector<float>;     // un valor por fila; notMeasured donde no aplica

struct Suggestion
{
    enum Kind { Action, NotNeeded, Optional, Warning, Info };
    std::string section;                // para «Ver»: los mandos que se resaltan. Vacia: sin «Ver»
    std::string title, measured, proposal, reason;
    std::vector<std::pair<std::string, float>> params;
    Kind kind = Action;
    bool applied = false, dismissed = false;
    bool appliesWithAll() const { return (kind == Action || kind == NotNeeded) && ! params.empty(); }
};

struct Report
{
    bool valid = false;
    std::string error;
    std::string sourceId, objectiveId, sourceName, objectiveName, origin;
    double seconds = 0.0;
    Params proposed;                    // los ajustes de partida con la propuesta encima
    Outcome base, now, prop;            // sin el plugin, con los ajustes de ahora y con la propuesta
    std::vector<Suggestion> items;
    std::map<std::string, float> facts; // medidas que el Brain necesita al simular otra vez (tu ajuste)

    bool proposedValue (const std::string& id, float& value) const
    {
        for (auto& s : items)
            if (! s.dismissed && s.kind != Suggestion::Optional && s.kind != Suggestion::Warning)
                for (auto& p : s.params)
                    if (p.first == id) { value = p.second; return true; }
        return false;
    }
};

/** Lo propio de cada plugin. Todo menos prepareOnMessageThread se llama desde el hilo de analisis. */
struct Brain
{
    virtual ~Brain() = default;

    virtual std::vector<RowDef> rows() const = 0;
    virtual Report advise (const Take&, const Rule& source, const Rule& objective, const Params& current, const ExitFn&, const ProgressFn&) = 0;
    /** Los mismos numeros de la tabla con otros ajustes: es lo que compara el modo alumno. */
    virtual Outcome simulate (const Take&, const Params&, const Report&, const ExitFn&) = 0;
    /** 0: como la propuesta, 1: cerca, 2: lejos. */
    virtual int verdict (const std::string& id, float mine, float proposed) const { (void) id; return std::abs (mine - proposed) < 0.5f ? 0 : 2; }

    /** Hilo de mensajes, justo antes de analizar. */
    virtual void prepareOnMessageThread() {}
};

// ---- Utilidades para los Brain ---------------------------------------------------------

inline float gainToDb (float g)     { return g > 1.0e-10f ? 20.0f * std::log10 (g) : -200.0f; }
inline float dbToGain (float db)    { return std::pow (10.0f, db / 20.0f); }

/** «−3,5»: coma decimal y signo menos de verdad. */
std::string num (double v, int decimals = 1);
std::string signedNum (double v, int decimals = 1);     // con + delante si es positivo
std::string hz (double f);

/** 0 dentro de «ok», 1 dentro de «near», 2 fuera. */
inline int within (float distance, float ok, float near)    { const float d = std::abs (distance); return d <= ok ? 0 : d <= near ? 1 : 2; }
inline float octaves (float a, float b)                     { return std::log2 (std::max (1.0f, a) / std::max (1.0f, b)); }

/** El valor de un parametro, o el de fabrica si no esta. */
inline float value (const Params& p, const std::string& id, float def = 0.0f)   { const auto i = p.find (id); return i != p.end() ? i->second : def; }

/** El trozo de hasta «seconds» con mas senal. */
Take excerpt (const Take&, double seconds);

float peakDb (const Audio&);
float rmsDb (const Audio&);
/** Nivel eficaz (dB) de cada tramo de «frameSeconds», con los canales sumados en potencia. */
std::vector<float> frameLevels (const Audio&, double sampleRate, double frameSeconds);
float percentile (std::vector<float> values, float p);  // p de 0 a 1

/** Potencia con ponderacion K (BS.1770) de cada tramo, sumando canales. «delay»: muestras que se saltan (latencia). */
std::vector<double> weightedPower (const Audio&, double sampleRate, double frameSeconds, int delay = 0);
inline double lufs (double weightedMeanSquare)  { return weightedMeanSquare > 1.0e-12 ? -0.691 + 10.0 * std::log10 (weightedMeanSquare) : -120.0; }
} // namespace tx::assist
