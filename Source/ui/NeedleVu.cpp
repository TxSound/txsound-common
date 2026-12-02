#include "NeedleVu.h"

// Escala lineal en tension, como un VU real: el extremo izquierdo es 0 % y el derecho +3 VU (141 %)
float NeedleVu::position (float vu)
{
    vu = juce::jlimit (-40.0f, 4.0f, vu);
    return std::pow (10.0f, vu / 20.0f) / std::pow (10.0f, 3.0f / 20.0f);
}

void NeedleVu::setValueVu (float vu)
{
    // Aguja con inercia (masa-muelle amortiguado, ligera sobreoscilacion), en el dominio de la posicion
    const float target = juce::jlimit (-40.0f, 4.0f, vu);
    const float tp = position (target), dp = position (display);
    velocity = velocity * 0.55f + (tp - dp) * 0.35f;
    const float np = juce::jlimit (0.0f, 1.03f, dp + velocity);
    display = 20.0f * std::log10 (juce::jmax (1.0e-4f, np * std::pow (10.0f, 3.0f / 20.0f)));
    repaint();
}

void NeedleVu::paint (juce::Graphics& g)
{
    using namespace juce;
    auto r = getLocalBounds().toFloat();

    // Marco metalico con tornillos
    g.setGradientFill (ColourGradient (Colour (0xff3a4048), 0.0f, r.getY(), Colour (0xff0c0e11), 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (Colours::black);
    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
    for (auto p : { r.getTopLeft().translated (6, 6), r.getTopRight().translated (-6, 6),
                    r.getBottomLeft().translated (6, -6), r.getBottomRight().translated (-6, -6) })
    {
        g.setColour (Colour (0xff6b737e));
        g.fillEllipse (p.x - 3.0f, p.y - 3.0f, 6.0f, 6.0f);
        g.setColour (Colour (0xff2a2f35));
        g.drawLine (p.x - 2.0f, p.y, p.x + 2.0f, p.y, 1.0f);
    }

    // Esfera retroiluminada
    const auto f = r.reduced (11.0f, 10.0f);
    g.saveState();
    g.reduceClipRegion (f.toNearestInt());
    g.setGradientFill (ColourGradient (Colour (0xfffff4d8), f.getCentreX(), f.getY() + f.getHeight() * 0.75f,
                                       Colour (0xffcfae6c), f.getX(), f.getY(), true));
    g.fillRect (f);

    const Colour ink { 0xff2a2216 }, red { 0xffb8321e };
    const Point<float> pivot (f.getCentreX(), f.getBottom() + f.getHeight() * 0.38f);
    const float radius = f.getHeight() * 1.02f;
    const float A = jmin (0.78f, std::asin (jmin (0.95f, (f.getWidth() * 0.5f - 14.0f) / (radius + 20.0f))));
    auto angleFor = [&] (float vu) { return -A + 2.0f * A * position (vu); };
    auto angleForPct = [&] (float pct) { return -A + 2.0f * A * (pct / 100.0f) / std::pow (10.0f, 3.0f / 20.0f); };
    auto pointAt = [&] (float a, float rad) { return pivot.translated (rad * std::sin (a), -rad * std::cos (a)); };

    // Arcos: banda roja, escala principal y escala de porcentaje
    Path redBand, mainArc, pctArc;
    redBand.addCentredArc (pivot.x, pivot.y, radius + 4.0f, radius + 4.0f, 0.0f, angleFor (0.0f), A, true);
    mainArc.addCentredArc (pivot.x, pivot.y, radius, radius, 0.0f, -A, A, true);
    pctArc.addCentredArc (pivot.x, pivot.y, radius - 13.0f, radius - 13.0f, 0.0f, -A, angleForPct (100.0f), true);
    g.setColour (red);
    g.strokePath (redBand, PathStrokeType (6.0f));
    g.setColour (ink);
    g.strokePath (mainArc, PathStrokeType (1.2f));
    g.setColour (ink.withAlpha (0.65f));
    g.strokePath (pctArc, PathStrokeType (0.8f));

    // Marcas y numeros
    g.setFont (FontOptions (11.0f, Font::bold));
    for (float vu : { -20.0f, -10.0f, -7.0f, -5.0f, -3.0f, -2.0f, -1.0f, 0.0f, 1.0f, 2.0f, 3.0f })
    {
        const float a = angleFor (vu);
        g.setColour (vu > 0.0f ? red : ink);
        g.drawLine ({ pointAt (a, radius), pointAt (a, radius + 9.0f) }, 1.4f);
        const auto t = pointAt (a, radius + 20.0f);
        const String txt = vu > 0.0f ? "+" + String ((int) vu) : String ((int) std::abs (vu));
        g.drawText (txt, Rectangle<float> (t.x - 13.0f, t.y - 7.0f, 26.0f, 14.0f), Justification::centred);
    }
    for (float vu : { -15.0f, -8.0f, -6.0f, -4.0f, -2.5f, -1.5f, -0.5f, 0.5f, 1.5f, 2.5f })
    {
        const float a = angleFor (vu);
        g.setColour (vu > 0.0f ? red : ink);
        g.drawLine ({ pointAt (a, radius), pointAt (a, radius + 5.0f) }, 0.9f);
    }
    g.setFont (FontOptions (8.5f));
    g.setColour (ink.withAlpha (0.7f));
    for (float pct : { 0.0f, 20.0f, 40.0f, 60.0f, 80.0f, 100.0f })
    {
        const float a = angleForPct (pct);
        g.drawLine ({ pointAt (a, radius - 13.0f), pointAt (a, radius - 8.0f) }, 0.8f);
        const auto t = pointAt (a, radius - 22.0f);
        g.drawText (String ((int) pct), Rectangle<float> (t.x - 10.0f, t.y - 5.0f, 20.0f, 10.0f), Justification::centred);
    }

    // Rotulacion
    g.setColour (ink);
    g.setFont (FontOptions (22.0f, Font::bold));
    g.drawText ("VU", Rectangle<float> (f.getX(), f.getBottom() - 54.0f, f.getWidth(), 26.0f), Justification::centred);
    g.setFont (FontOptions (8.0f));
    g.setColour (ink.withAlpha (0.75f));
    g.drawText ("TX SOUND", Rectangle<float> (f.getX() + 8.0f, f.getY() + 5.0f, 80.0f, 10.0f), Justification::centredLeft);
    g.setFont (FontOptions (11.0f, Font::bold));
    g.drawText (label, Rectangle<float> (f.getX() + 8.0f, f.getBottom() - 18.0f, 30.0f, 14.0f), Justification::centredLeft);

    // Aguja con sombra
    const float a = angleFor (display);
    g.setColour (Colours::black.withAlpha (0.18f));
    g.drawLine ({ pivot.translated (3.0f, 0.0f), pointAt (a, radius + 8.0f).translated (3.0f, 4.0f) }, 2.0f);
    g.setColour (Colour (0xff111111));
    g.drawLine ({ pivot, pointAt (a, radius + 8.0f) }, 1.5f);

    // Cubierta del pivote
    const float hoodW = f.getWidth() * 0.30f;
    const auto hood = Rectangle<float> (f.getCentreX() - hoodW * 0.5f, f.getBottom() - hoodW * 0.2f, hoodW, hoodW * 0.6f);
    g.setGradientFill (ColourGradient (Colour (0xff2c3138), hood.getCentreX(), hood.getY(),
                                       Colour (0xff0b0c0e), hood.getCentreX(), hood.getBottom(), false));
    g.fillEllipse (hood);

    // Reflejo del cristal
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.30f), f.getX(), f.getY(),
                                       Colours::white.withAlpha (0.0f), f.getX() + f.getWidth() * 0.45f, f.getY() + f.getHeight() * 0.7f, false));
    g.fillRect (f);
    g.restoreState();
    g.setColour (Colours::black.withAlpha (0.6f));
    g.drawRect (f, 1.5f);
}
