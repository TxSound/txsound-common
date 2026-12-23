#pragma once

#include "ui/TXLookAndFeel.h"

namespace tx
{
/** Aspecto TxSound + marca naranja en la posición que propone el Asistente («txGhost», 0-1)
    y aro de aviso cuando una tarjeta pide «Ver» ese control («txFlash»). */
class AssistLookAndFeel : public TXLookAndFeel
{
public:
    static constexpr const char* ghostProperty = "txGhost";
    static constexpr const char* flashProperty = "txFlash";

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float start, float end, juce::Slider& s) override
    {
        using namespace juce;
        const auto bounds = Rectangle<int> (x, y, w, h).toFloat().reduced (4.0f);
        const float radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto c = bounds.getCentre();
        if ((bool) s.getProperties()[flashProperty])
        {
            g.setColour (txui::warm.withAlpha (0.25f));
            g.fillEllipse (Rectangle<float> (radius * 2.3f, radius * 2.3f).withCentre (c));
        }
        TXLookAndFeel::drawRotarySlider (g, x, y, w, h, pos, start, end, s);
        const auto ghost = s.getProperties()[ghostProperty];
        if (ghost.isVoid())
            return;
        const float angle = start + jlimit (0.0f, 1.0f, (float) (double) ghost) * (end - start);
        const float d = jmax (5.0f, radius * 0.16f);
        const auto p = c.getPointOnCircumference (radius - 3.0f, angle);
        g.setColour (Colour (0xff0b0d10));
        g.fillEllipse (Rectangle<float> (d + 3.0f, d + 3.0f).withCentre (p));
        g.setColour (txui::warm);
        g.fillEllipse (Rectangle<float> (d, d).withCentre (p));
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox& b) override
    {
        TXLookAndFeel::drawComboBox (g, w, h, down, bx, by, bw, bh, b);
        outline (g, b, w, h);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& c, bool over, bool down) override
    {
        TXLookAndFeel::drawButtonBackground (g, b, c, over, down);
        outline (g, b, b.getWidth(), b.getHeight());
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool down) override
    {
        TXLookAndFeel::drawToggleButton (g, b, over, down);
        outline (g, b, b.getWidth(), b.getHeight());
    }

private:
    /** Selectores y botones: aviso con «Ver», y filo naranja si la propuesta es otra que la puesta («txGhost» = true). */
    static void outline (juce::Graphics& g, juce::Component& c, int w, int h)
    {
        const bool flash = (bool) c.getProperties()[flashProperty], ghost = (bool) c.getProperties()[ghostProperty];
        if (! flash && ! ghost) return;
        g.setColour (txui::warm.withAlpha (flash ? 1.0f : 0.7f));
        g.drawRoundedRectangle (juce::Rectangle<float> ((float) w, (float) h).reduced (1.0f), 6.0f, flash ? 2.5f : 1.2f);
    }
};
}
