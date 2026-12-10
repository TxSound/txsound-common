#pragma once

#include <juce_core/juce_core.h>

// Los textos con acentos se escriben con \u00XX o directamente en UTF-8: exige /utf-8 en MSVC.
static_assert (sizeof ("\u00f1") == 3, "Compila con /utf-8: los literales deben ser UTF-8");

namespace tx
{
/** Texto con acentos escrito en el codigo fuente (UTF-8). */
inline juce::String T (const char* utf8) { return juce::String::fromUTF8 (utf8); }
}
