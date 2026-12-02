#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** Paleta y aspecto de TX Sound: hardware moderno con relieve (estilo B). */
namespace txui
{
    const juce::Colour bgTop       { 0xff1b1e23 };
    const juce::Colour bgBottom    { 0xff0d0f12 };
    const juce::Colour panelTop    { 0xff252930 };
    const juce::Colour panelBottom { 0xff191c21 };
    const juce::Colour border      { 0xff30353e };
    const juce::Colour text        { 0xffe6eaef };
    const juce::Colour dim         { 0xff98a1ae };
    const juce::Colour accent      { 0xff3cc8e6 };   // cian
    const juce::Colour warm        { 0xfff29a3c };   // naranja: reduccion, lo que se quita
    const juce::Colour ok          { 0xff52c48a };
    const juce::Colour hot         { 0xffe5533d };

    // Panel con degradado, filo de luz arriba y sombra
    void drawPanel (juce::Graphics& g, juce::Rectangle<int> r, float radius = 10.0f);
    // Hueco hundido (pantallas, medidores)
    void drawWell (juce::Graphics& g, juce::Rectangle<float> r, float radius = 6.0f);
}

class TXLookAndFeel : public juce::LookAndFeel_V4
{
public:
    TXLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool highlighted, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;

    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::FontOptions (14.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return juce::FontOptions (13.5f, juce::Font::bold); }
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                        int thumbStart, int thumbSize, bool over, bool down) override;
};
