#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace tx
{
enum class LogoColor { blanco, negro };   // blanco sobre fondos oscuros; negro sobre papel o fondos claros

/** El SVG tal cual (para incrustarlo en HTML). Originales en Resources/logo de txsound-common. */
juce::String logoSvg (LogoColor);

/** El logo, sin margenes, en una imagen cuadrada de px x px con fondo transparente. */
juce::Image logoImage (LogoColor, int px);

/** Logo de la cabecera. Se dibuja desde el SVG a la resolucion real de la pantalla y se guarda,
    porque los plugins repintan la cabecera muchas veces por segundo. */
class Logo
{
public:
    explicit Logo (LogoColor c = LogoColor::blanco) : color (c) {}
    void draw (juce::Graphics&, juce::Rectangle<float> area);

private:
    LogoColor color;
    juce::Image cache;
};
} // namespace tx
