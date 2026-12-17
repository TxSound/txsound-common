#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../TxEdition.h"

namespace tx
{
/** Nombre del plugin para la cabecera de la ventana: la educativa lleva «EDU», igual que la Pro lleva
    «Pro» (que ya viene en el nombre del plugin). No cambia el nombre que ve el DAW. */
inline juce::String headerTitle (const juce::String& pluginName)
{
    return pluginName + (kPro ? "" : " EDU");
}

/** Pinta el titulo con la fuente actual de g y devuelve la x donde acaba, para colocar el subtitulo. */
inline int drawHeaderTitle (juce::Graphics& g, const juce::String& pluginName, juce::Rectangle<int> area)
{
    const auto text = headerTitle (pluginName);
    g.drawText (text, area, juce::Justification::centredLeft);
    return area.getX() + juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), text);
}
} // namespace tx
