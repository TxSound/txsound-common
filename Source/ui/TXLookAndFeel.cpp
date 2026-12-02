#include "TXLookAndFeel.h"

using namespace juce;

namespace txui
{
void drawPanel (Graphics& g, Rectangle<int> r, float radius)
{
    Path p;
    p.addRoundedRectangle (r.toFloat(), radius);
    DropShadow (Colours::black.withAlpha (0.55f), 14, { 0, 4 }).drawForPath (g, p);

    g.setGradientFill (ColourGradient (panelTop, 0.0f, (float) r.getY(), panelBottom, 0.0f, (float) r.getBottom(), false));
    g.fillPath (p);
    g.setColour (border);
    g.strokePath (p, PathStrokeType (1.0f));

    // Filo de luz en el borde superior
    g.setColour (Colours::white.withAlpha (0.07f));
    g.drawHorizontalLine (r.getY() + 1, (float) r.getX() + radius, (float) r.getRight() - radius);
}

void drawWell (Graphics& g, Rectangle<float> r, float radius)
{
    g.setColour (Colour (0xff0a0c0f));
    g.fillRoundedRectangle (r, radius);
    // Sombra interior arriba y luz abajo: sensacion de hundido
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.5f), 0.0f, r.getY(),
                                       Colours::transparentBlack, 0.0f, r.getY() + 10.0f, false));
    g.fillRoundedRectangle (r, radius);
    g.setColour (Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
}
}

TXLookAndFeel::TXLookAndFeel()
{
    setColour (Label::textColourId, txui::text);
    setColour (Slider::textBoxTextColourId, txui::text);
    setColour (Slider::textBoxBackgroundColourId, Colour (0xff0e1013));
    setColour (Slider::textBoxOutlineColourId, txui::border);
    setColour (TextButton::textColourOffId, txui::text);
    setColour (TextButton::textColourOnId, Colour (0xff04161b));
    setColour (ComboBox::textColourId, txui::text);
    setColour (ComboBox::arrowColourId, txui::accent);
    setColour (PopupMenu::backgroundColourId, Colour (0xff1c1f24));
    setColour (PopupMenu::textColourId, txui::text);
    setColour (PopupMenu::highlightedBackgroundColourId, txui::accent.withAlpha (0.25f));
    setColour (PopupMenu::highlightedTextColourId, Colours::white);
    setColour (PopupMenu::headerTextColourId, txui::accent);
    setColour (ToggleButton::textColourId, txui::text);
    setColour (TextEditor::textColourId, txui::text);
    setColour (ScrollBar::thumbColourId, txui::accent.withAlpha (0.5f));
}

void TXLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                      float start, float end, Slider&)
{
    const auto bounds = Rectangle<int> (x, y, w, h).toFloat().reduced (4.0f);
    const float radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float angle = start + pos * (end - start);
    const float arcR = radius - 3.0f;

    // Pista y aro de valor (con brillo)
    Path track, value;
    track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, start, end, true);
    value.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, start, angle, true);
    g.setColour (Colour (0xff0b0d10));
    g.strokePath (track, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (txui::accent.withAlpha (0.25f));
    g.strokePath (value, PathStrokeType (9.0f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (txui::accent);
    g.strokePath (value, PathStrokeType (4.0f, PathStrokeType::curved, PathStrokeType::rounded));

    // Cuerpo del mando: sombra, degradado radial, bisel
    const float kr = arcR - 9.0f;
    const auto knob = Rectangle<float> (kr * 2.0f, kr * 2.0f).withCentre (c);
    {
        Path shadow;
        shadow.addEllipse (knob);
        DropShadow (Colours::black.withAlpha (0.7f), 8, { 0, 3 }).drawForPath (g, shadow);
    }
    g.setGradientFill (ColourGradient (Colour (0xff4a525d), c.x - kr * 0.4f, c.y - kr * 0.6f,
                                       Colour (0xff15181c), c.x + kr * 0.5f, c.y + kr, true));
    g.fillEllipse (knob);
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.18f), c.x, knob.getY(),
                                       Colours::black.withAlpha (0.35f), c.x, knob.getBottom(), false));
    g.drawEllipse (knob.reduced (0.75f), 1.5f);
    // Cara superior ligeramente concava
    const auto face = knob.reduced (kr * 0.22f);
    g.setGradientFill (ColourGradient (Colour (0xff1c2025), c.x, face.getY(), Colour (0xff2b3138), c.x, face.getBottom(), false));
    g.fillEllipse (face);

    // Indicador
    const Point<float> p1 = c.getPointOnCircumference (kr * 0.35f, angle);
    const Point<float> p2 = c.getPointOnCircumference (kr * 0.88f, angle);
    g.setColour (txui::accent.withAlpha (0.35f));
    g.drawLine ({ p1, p2 }, 5.0f);
    g.setColour (Colours::white);
    g.drawLine ({ p1, p2 }, 2.2f);
}

void TXLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    const float rad = 6.0f;

    Colour top = on ? txui::accent.brighter (0.15f) : Colour (0xff353a43);
    Colour bottom = on ? txui::accent.darker (0.35f) : Colour (0xff23272d);
    if (over) { top = top.brighter (0.08f); bottom = bottom.brighter (0.08f); }
    if (down) std::swap (top, bottom);

    g.setGradientFill (ColourGradient (top, 0.0f, r.getY(), bottom, 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle (r, rad);
    g.setColour (on ? txui::accent.brighter (0.3f) : Colour (0xff0b0d10));
    g.drawRoundedRectangle (r, rad, 1.0f);
    g.setColour (Colours::white.withAlpha (on ? 0.25f : 0.08f));
    g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + rad, r.getRight() - rad);
}

void TXLookAndFeel::drawToggleButton (Graphics& g, ToggleButton& b, bool over, bool)
{
    // Interruptor tipo pastilla con LED, y el texto a la derecha
    auto r = b.getLocalBounds().toFloat();
    const bool compact = r.getWidth() < 120.0f;   // dentro de las columnas de bandas
    const float swW = compact ? 28.0f : 36.0f, swH = compact ? 14.0f : 18.0f, kd = swH - 4.0f;
    const auto sw = Rectangle<float> (compact ? 2.0f : 4.0f, r.getCentreY() - swH * 0.5f, swW, swH);
    const bool on = b.getToggleState();

    txui::drawWell (g, sw, swH * 0.5f);
    g.setColour (on ? txui::accent : Colour (0xff2a2f36));
    if (on) g.fillRoundedRectangle (sw.reduced (2.0f), swH * 0.5f - 2.0f);
    const float kx = on ? sw.getRight() - kd - 2.0f : sw.getX() + 2.0f;
    const auto knob = Rectangle<float> (kx, sw.getY() + 2.0f, kd, kd);
    g.setGradientFill (ColourGradient (Colour (0xffe8ecf0), knob.getCentreX(), knob.getY(),
                                       Colour (0xff9aa2ad), knob.getCentreX(), knob.getBottom(), false));
    g.fillEllipse (knob);

    g.setColour (over ? Colours::white : txui::text);
    g.setFont (FontOptions (compact ? 11.0f : 13.5f));
    g.drawFittedText (b.getButtonText(), r.withTrimmedLeft (compact ? 34.0f : 48.0f).toNearestInt(), Justification::centredLeft, 1, 0.75f);
}

void TXLookAndFeel::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box)
{
    auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setGradientFill (ColourGradient (Colour (0xff2f343c), 0.0f, 0.0f, Colour (0xff1e2227), 0.0f, (float) h, false));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (box.hasKeyboardFocus (true) ? txui::accent : Colour (0xff0b0d10));
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
    g.setColour (Colours::white.withAlpha (0.07f));
    g.drawHorizontalLine (1, 6.0f, (float) w - 6.0f);

    Path arrow;
    const float ax = (float) w - 18.0f, ay = (float) h * 0.5f;
    arrow.startNewSubPath (ax - 5.0f, ay - 2.5f);
    arrow.lineTo (ax, ay + 2.5f);
    arrow.lineTo (ax + 5.0f, ay - 2.5f);
    g.setColour (txui::accent);
    g.strokePath (arrow, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
}

void TXLookAndFeel::positionComboBoxText (ComboBox& box, Label& label)
{
    label.setBounds (8, 1, box.getWidth() - 34, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

void TXLookAndFeel::drawPopupMenuBackground (Graphics& g, int w, int h)
{
    g.fillAll (Colour (0xff1c1f24));
    g.setColour (txui::border);
    g.drawRect (0, 0, w, h);
}

void TXLookAndFeel::drawScrollbar (Graphics& g, ScrollBar&, int x, int y, int w, int h, bool vertical,
                                   int thumbStart, int thumbSize, bool over, bool)
{
    auto thumb = vertical ? Rectangle<int> (x + w / 2 - 2, thumbStart, 4, thumbSize)
                          : Rectangle<int> (thumbStart, y + h / 2 - 2, thumbSize, 4);
    g.setColour (txui::accent.withAlpha (over ? 0.8f : 0.45f));
    g.fillRoundedRectangle (thumb.toFloat(), 2.0f);
}
