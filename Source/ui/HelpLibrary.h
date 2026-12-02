#pragma once

#include <juce_core/juce_core.h>

/**
    Textos didacticos cargados desde Resources/help/<idioma>.json.
    Los textos se editan sin tocar el codigo.
*/
class HelpLibrary
{
public:
    HelpLibrary();

    juce::String moduleTitle (const juce::String& moduleId) const;
    juce::String moduleSummary (const juce::String& moduleId) const;
    juce::String paramTitle (const juce::String& paramId) const;

    // Texto completo para un parametro en el modelo actual
    juce::String paramText (const juce::String& paramId, const juce::String& modelName, bool advanced) const;

private:
    static juce::String genericId (const juce::String& id);
    juce::var root;
};
