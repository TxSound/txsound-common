#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace tx
{
/**
    Preferencias compartidas por toda la suite TxSound (todos los plugins, todos los hosts):
    Documentos/TxSound/TxSound.settings (XML de juce::PropertiesFile).
*/
juce::File sharedSettingsFile();

/** Texto comun de la suite (Resources/help/es.json de txsound-common). */
juce::var commonText();
juce::String commonText (const char* key);

/**
    Abre la ventana «Sobre estos plugins». Devuelve la ventana (se borra sola al cerrarla).
    productName: nombre del plugin (p. ej. "TxSound Pitch"); version puede ir vacia.
*/
juce::DialogWindow* showAboutWindow (juce::Component& around, juce::LookAndFeel& lnf,
                                     const juce::String& productName, const juce::String& version = {});

/**
    Boton «i» de la cabecera, junto a Licencia. Se encarga de todo:
      - al pulsarlo abre la ventana «Sobre estos plugins»;
      - no se abre sola: el aviso de cada sesion es el cartel de tx::EditionLayer;
      - si el editor se cierra con la ventana abierta, la cierra.

    Uso en el editor:
        tx::AboutButton aboutButton;              // miembro
        addAndMakeVisible (aboutButton);          // constructor
        aboutButton.setBounds (h.removeFromRight (30).reduced (0, 6));   // resized(), junto a Licencia

    El nombre y la version salen de JucePlugin_Name y JucePlugin_VersionString; se pueden dar a mano.
*/
class AboutButton : public juce::TextButton
{
public:
    AboutButton();
    AboutButton (const juce::String& productName, const juce::String& version);
    ~AboutButton() override;

    void open();

private:
    juce::String product, version;
    juce::Component::SafePointer<juce::DialogWindow> window;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AboutButton)
};

} // namespace tx
