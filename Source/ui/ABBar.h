#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "TXLookAndFeel.h"
#include "Text.h"
#include "state/ABCompare.h"

namespace tx
{
/** Comparar A y B, en el pie de la ventana (solo Pro). */
class ABBar : public juce::Component, private juce::Timer
{
public:
    static constexpr int preferredWidth = 250;

    explicit ABBar (ABCompare& c) : ab (c)
    {
        a.setTooltip (T ("Ajustes A. Los cambios que hagas se quedan en el lado que está sonando"));
        b.setTooltip (T ("Ajustes B. La primera vez es una copia de A"));
        a.onClick = [this] { ab.select (0); refresh(); };
        b.onClick = [this] { ab.select (1); refresh(); };
        copy.onClick = [this] { ab.copyToOther(); refresh(); };
        level.setButtonText (T ("Nivel igualado"));
        level.setTooltip (T ("Baja el que suena más fuerte hasta el otro, para comparar sin que gane el volumen. Escucha cada lado unos segundos"));
        level.onClick = [this] { ab.setLevelMatched (level.getToggleState()); refresh(); };
        for (auto* c2 : { (juce::Component*) &a, (juce::Component*) &b, (juce::Component*) &copy, (juce::Component*) &level })
            addAndMakeVisible (c2);
        refresh();
        startTimerHz (5);
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (juce::Colour (0xff15181c));
        g.fillRect (getLocalBounds());
        g.setColour (juce::Colour (0xff2a2f36));
        g.drawLine (0.0f, 0.5f, (float) getWidth(), 0.5f);
        g.drawVerticalLine (getWidth() - 1, 6.0f, (float) getHeight() - 6.0f);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (6, 3);
        a.setBounds (r.removeFromLeft (30));
        r.removeFromLeft (2);
        b.setBounds (r.removeFromLeft (30));
        r.removeFromLeft (4);
        copy.setBounds (r.removeFromLeft (44));
        r.removeFromLeft (6);
        level.setBounds (r);
    }

private:
    void timerCallback() override { refresh(); }

    void refresh()
    {
        const bool isA = ab.current() == 0;
        a.setColour (juce::TextButton::buttonColourId, isA ? txui::accent.darker (0.5f) : juce::Colour (0xff2a2f36));
        b.setColour (juce::TextButton::buttonColourId, isA ? juce::Colour (0xff2a2f36) : txui::warm.darker (0.5f));
        copy.setButtonText (isA ? T ("A→B") : T ("B→A"));
        copy.setTooltip (isA ? T ("Copia A en B") : T ("Copia B en A"));
        level.setToggleState (ab.isLevelMatched(), juce::dontSendNotification);
        level.setButtonText (ab.needsListening() ? T ("Escucha A y B…")
                             : ab.trimDb() < -0.05f ? T ("Igualado ") + juce::String (ab.trimDb(), 1).replaceCharacter ('.', ',') + " dB"
                                                    : T ("Nivel igualado"));
    }

    ABCompare& ab;
    juce::TextButton a { "A" }, b { "B" }, copy;
    juce::ToggleButton level;
};
} // namespace tx
