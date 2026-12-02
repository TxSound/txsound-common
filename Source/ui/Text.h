#pragma once

#include <juce_core/juce_core.h>

namespace tx
{
/** Texto con acentos escrito en el codigo fuente (UTF-8). */
inline juce::String T (const char* utf8) { return juce::String::fromUTF8 (utf8); }
}
