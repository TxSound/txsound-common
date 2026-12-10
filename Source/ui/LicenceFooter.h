#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "licensing/License.h"

namespace tx
{
/**
    Pie de ventana con el estado de la licencia, igual en todos los plugins TxSound:
    estado (titular y caducidad, aviso a 30 dias, o MODO DEMO con el estado de la demo),
    "Copiar ID", "Pegar licencia" y "Archivo..." (.txlic). Se coloca al fondo del editor.
*/
class LicenceFooter : public juce::Component, private juce::Timer, private juce::ChangeListener
{
public:
    explicit LicenceFooter (lic::Manager& manager, std::function<void()> onChanged = nullptr);
    ~LicenceFooter() override;

    /** Texto de la demo de este plugin (p. ej. [this] { return proc.demoGate.statusText(); }). */
    void setDemoStatusText (std::function<juce::String()> fn) { demoStatusText = std::move (fn); refresh(); }

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int preferredHeight = 30;

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); if (onChanged) onChanged(); }
    void refresh();
    void showMessage (const juce::String& text, bool error);
    void install (const juce::String& text);

    lic::Manager& lic;
    std::function<void()> onChanged;
    std::function<juce::String()> demoStatusText;
    juce::Label status;
    juce::TextButton copy, paste, file;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String message;
    bool messageIsError = false;
    juce::uint32 messageUntil = 0;
};
} // namespace tx
