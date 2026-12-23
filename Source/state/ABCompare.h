#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/GainMatch.h"

namespace tx
{
/**
    Comparar A y B (edicion Pro). Cada lado es el estado completo del plugin, tal como lo guarda en la sesion.

    «Nivel igualado»: GainMatch mide cuanto sube o baja la salida cada lado respecto a la entrada; el que suena mas fuerte
    se baja hasta el otro. Nunca sube nada. Vale mientras se compara: no se guarda en la sesion, y al desactivarlo el plugin
    vuelve a su nivel. Con «Compensar ganancia» activada los dos lados ya estan igualados y aqui no se corrige nada.

    Solo hilo de mensajes. El procesador llama a save() y load() en su estado.
*/
class ABCompare : private juce::Timer
{
public:
    ABCompare (juce::AudioProcessor& p, GainMatch& g) : proc (p), match (g) {}
    ~ABCompare() override { stopTimer(); }

    int current() const         { return slot; }
    bool isLevelMatched() const { return matched; }
    bool isRestoring() const    { return restoring; }

    void select (int wanted)
    {
        if (wanted == slot) return;
        juce::MemoryBlock here;
        capture (here);
        other.swapWith (here);          // here = el otro lado; other = el que se deja
        slot = wanted;
        std::swap (delta[0], delta[1]);
        std::swap (known[0], known[1]);
        if (here.getSize() > 0) apply (here);       // la primera vez, B empieza siendo una copia de A
        else { delta[0] = delta[1]; known[0] = known[1]; }
        match.restart();
        updateTrim();
    }

    /** El otro lado pasa a ser igual que el que suena. */
    void copyToOther()
    {
        capture (other);
        delta[1] = delta[0];
        known[1] = known[0];
        updateTrim();
    }

    bool hasOther() const       { return other.getSize() > 0; }

    void setLevelMatched (bool on)
    {
        matched = on;
        if (on) { match.restart(); startTimerHz (10); }
        else    { stopTimer(); known[0] = known[1] = false; }
        updateTrim();
    }

    /** Correccion que se aplica ahora (dB, 0 o negativa). */
    float trimDb() const        { return trim; }
    /** Falta oir uno de los dos lados unos segundos para poder igualar. */
    bool needsListening() const { return matched && hasOther() && ! (known[0] && known[1]); }

    void save (juce::ValueTree& s) const
    {
        if (restoring || capturing || other.getSize() == 0) return;
        juce::ValueTree t (type());
        t.setProperty ("slot", slot, nullptr);
        t.setProperty ("other", other.toBase64Encoding(), nullptr);
        s.appendChild (t, nullptr);
    }

    /** Antes de replaceState: saca del estado lo de A/B (no es del plugin). */
    void load (juce::ValueTree& s)
    {
        auto t = s.getChildWithName (type());
        if (t.isValid()) s.removeChild (t, nullptr);
        if (restoring) return;
        slot = t.isValid() ? juce::jlimit (0, 1, (int) t.getProperty ("slot", 0)) : 0;
        other.reset();
        if (t.isValid()) other.fromBase64Encoding (t.getProperty ("other").toString());
        known[0] = known[1] = false;
        match.restart();
        updateTrim();
    }

private:
    static juce::Identifier type()  { return "TXAB"; }

    void capture (juce::MemoryBlock& m)
    {
        const juce::ScopedValueSetter<bool> s (capturing, true);
        m.reset();
        proc.getStateInformation (m);
    }

    void apply (const juce::MemoryBlock& m)
    {
        // La compensacion es de la escucha, no de los ajustes: se queda como este
        std::vector<std::pair<juce::AudioProcessorParameter*, float>> keep;
        for (auto* p : proc.getParameters())
            if (auto* id = dynamic_cast<juce::AudioProcessorParameterWithID*> (p))
                if (id->paramID == "gm_on" || id->paramID == "gm_mode" || id->paramID == "tx_bypass")
                    keep.emplace_back (p, p->getValue());
        {
            const juce::ScopedValueSetter<bool> s (restoring, true);
            proc.setStateInformation (m.getData(), (int) m.getSize());
        }
        for (auto& [p, v] : keep) p->setValueNotifyingHost (v);
        proc.updateHostDisplay (juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged (true));
    }

    void timerCallback() override
    {
        if (match.isMeasured())
        {
            delta[0] = match.getDeltaDb();
            known[0] = true;
        }
        updateTrim();
    }

    void updateTrim()
    {
        // delta[0] = el que suena, delta[1] = el otro: solo se baja, hasta el mas flojo de los dos
        const bool can = matched && known[0] && known[1] && hasOther();
        trim = can ? juce::jlimit (-GainMatch::maxDb, 0.0f, delta[1] - delta[0]) : 0.0f;
        match.setTrimDb (trim);
    }

    juce::AudioProcessor& proc;
    GainMatch& match;
    juce::MemoryBlock other;
    int slot = 0;
    float delta[2] {}, trim = 0.0f;
    bool known[2] {}, matched = false, restoring = false, capturing = false;
};
} // namespace tx
