#include "Trial.h"

namespace tx::lic
{
Trial::Trial (juce::File folder, juce::String p, juce::String m)
    : file (folder.getChildFile (p + ".txt")), product (std::move (p)), machine (std::move (m))
{
    read();
}

juce::File Trial::defaultFolder()
{
    if (const auto test = juce::SystemStats::getEnvironmentVariable ("TXSOUND_LICENCE_DIR", {}); test.isNotEmpty())
        return juce::File (test).getChildFile ("demo");
   #if JUCE_WINDOWS
    return juce::File::getSpecialLocation (juce::File::windowsLocalAppData).getChildFile ("TxSound").getChildFile ("demo");
   #else
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("TxSound").getChildFile ("demo");
   #endif
}

juce::String Trial::seal (int a, int b) const
{
    return juce::String::toHexString ((product + "|" + machine + "|" + juce::String (a) + "|" + juce::String (b) + "|TxSound demo").hashCode64());
}

void Trial::read()
{
    juce::StringArray t;
    t.addTokens (file.loadFileAsString().trim(), " ", {});
    if (t.size() != 3) return;
    const int a = t[0].getIntValue(), b = t[1].getIntValue();
    if (a <= 0 || b < a || t[2] != seal (a, b)) return;
    first = a;
    last = b;
}

void Trial::write() const
{
    // Sin permiso de escritura la demo sigue valiendo en esta sesion
    if (file.getParentDirectory().createDirectory().wasOk())
        file.replaceWithText (juce::String (first) + " " + juce::String (last) + " " + seal (first, last) + "\n");
}

void Trial::begin (int today)
{
    if (first >= 0) return;
    read();                                 // otra instancia, u otro DAW, puede haberla empezado ya
    if (first >= 0) return;
    first = last = today;
    write();
}

int Trial::daysLeft (int today)
{
    if (first < 0) return days;
    if (today > last) { last = today; write(); }
    return juce::jlimit (0, days, days - (last - first));
}
} // namespace tx::lic
