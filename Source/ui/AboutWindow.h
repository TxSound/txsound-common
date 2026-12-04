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

/** true si la ventana no se ha marcado con «No volver a mostrar». */
bool aboutShouldOpenAutomatically();

/**
    Boton «i» de la cabecera, junto a Licencia. Se encarga de todo:
      - al pulsarlo abre la ventana «Sobre estos plugins»;
      - la primera vez que se abre un plugin de la suite (en este proceso del host) la abre sola,
        salvo que se haya marcado «No volver a mostrar»;
      - si el editor se cierra con la ventana abierta, la cierra.

    Uso en el editor:
        tx::AboutButton aboutButton;              // miembro
        addAndMakeVisible (aboutButton);          // constructor
        aboutButton.setBounds (h.removeFromRight (30).reduced (0, 6));   // resized(), junto a Licencia

    El nombre y la version salen de JucePlugin_Name y JucePlugin_VersionString; se pueden dar a mano.
*/
class AboutButton : public juce::TextButton,
                    private juce::Timer
{
public:
    AboutButton();
    AboutButton (const juce::String& productName, const juce::String& version);
    ~AboutButton() override;

    /** Pon false para que no se abra sola (p. ej. en herramientas de capturas). */
    void setOpensAutomatically (bool shouldOpen) { autoOpen = shouldOpen; }

    void open();

    void parentHierarchyChanged() override;

private:
    void scheduleFirstOpen();
    void timerCallback() override;

    juce::String product, version;
    juce::Component::SafePointer<juce::DialogWindow> window;
    bool autoOpen = true, firstOpenScheduled = false;
    int triesLeft = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AboutButton)
};

} // namespace tx
