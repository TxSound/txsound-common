#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "TXLookAndFeel.h"
#include "Text.h"
#include "dsp/GainMatch.h"

namespace tx
{
/** Parametros de la compensacion de ganancia: los mismos en todos los plugins. */
namespace gainmatch
{
    constexpr const char* onId = "gm_on";
    constexpr const char* modeId = "gm_mode";
    constexpr const char* bypassId = "tx_bypass";

    /** onByDefault: activada al insertar el plugin (el Ducker y el Medidor de Entrega, no: ahi el cambio de nivel es el fin). */
    inline void addParameters (juce::AudioProcessorValueTreeState::ParameterLayout& l, bool onByDefault)
    {
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID (onId, 1), T ("Compensar ganancia"), onByDefault));
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID (modeId, 1), T ("Compensar por"),
                                                             juce::StringArray { "Pico", "RMS", "LUFS" }, (int) GainMatch::lufs));
        // Aparte del de la ranura, que sigue siendo del programa: el plugin no lo declara en getBypassParameter(). Si lo hiciera, JUCE
        // no leeria el que llevan las sesiones guardadas antes, y un plugin en bypass se abriria sonando
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID (bypassId, 1), "Bypass del plugin", false));
    }

    inline bool isParameter (const juce::String& id)    { return id == onId || id == modeId || id == bypassId; }

    /** Antes de replaceState: una sesion guardada sin esta funcion se abre con ella apagada, para que suene igual. */
    inline void migrate (juce::ValueTree& state)
    {
        if (state.getChildWithProperty ("id", onId).isValid())
            return;

        juce::ValueTree p ("PARAM");
        p.setProperty ("id", onId, nullptr);
        p.setProperty ("value", 0.0f, nullptr);
        state.appendChild (p, nullptr);
    }
}

/** Mando de la compensacion, en el pie de la ventana: activar, con que medida y cuanto corrige ahora. */
class GainMatchBar : public juce::Component, private juce::Timer
{
public:
    GainMatchBar (juce::AudioProcessorValueTreeState& s, const GainMatch& g) : match (g)
    {
        bypass.setButtonText ("Bypass");
        bypass.setTooltip (T ("Oír la señal tal como entra, sin el plugin. Va a la vez que ella: ni salta ni se adelanta. Es el mismo bypass que enseña el DAW."));
        bypass.setClickingTogglesState (true);
        bypass.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffd9822b));
        bypass.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
        bypass.setComponentID ("tx_bypass");
        addAndMakeVisible (bypass);
        bypassAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, gainmatch::bypassId, bypass);
        on.setButtonText (T ("Compensar ganancia"));
        on.setTooltip (T ("Deja la salida al mismo nivel que la entrada, para comparar sin que gane lo que suena más fuerte"));
        mode.setTooltip (T ("Con qué se igualan: pico, valor eficaz (RMS) o sonoridad (LUFS)"));
        mode.addItemList ({ "Pico", "RMS", "LUFS" }, 1);
        value.setFont (juce::FontOptions (13.0f));
        value.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (on);
        addAndMakeVisible (mode);
        addAndMakeVisible (value);
        onAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, gainmatch::onId, on);
        modeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (s, gainmatch::modeId, mode);
        timerCallback();
        startTimerHz (10);
    }

    static constexpr int preferredWidth = 408;

    void paint (juce::Graphics& g) override
    {
        g.setColour (juce::Colour (0xff15181c));        // como el pie de licencia
        g.fillRect (getLocalBounds());
        g.setColour (juce::Colour (0xff2a2f36));
        g.drawLine (0.0f, 0.5f, (float) getWidth(), 0.5f);
        g.drawVerticalLine (getWidth() - 1, 6.0f, (float) getHeight() - 6.0f);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (6, 3);
        bypass.setBounds (r.removeFromLeft (72));
        r.removeFromLeft (6);
        r.removeFromRight (4);
        value.setBounds (r.removeFromRight (66));
        r.removeFromRight (4);
        mode.setBounds (r.removeFromRight (76));
        r.removeFromRight (4);
        on.setBounds (r);
    }

private:
    void timerCallback() override
    {
        const bool active = on.getToggleState();
        const float db = match.getGainDb();
        const auto t = ! active ? juce::String (T ("—"))
                                : (db > 0.05f ? "+" : "") + juce::String (std::abs (db) < 0.05f ? 0.0f : db, 1).replaceCharacter ('.', ',') + " dB";
        value.setColour (juce::Label::textColourId, active ? txui::accent : txui::dim);
        mode.setEnabled (active);
        if (value.getText() != t)
            value.setText (t, juce::dontSendNotification);
    }

    const GainMatch& match;
    juce::TextButton bypass;
    juce::ToggleButton on;
    juce::ComboBox mode;
    juce::Label value;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAttachment, bypassAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modeAttachment;
};
} // namespace tx
