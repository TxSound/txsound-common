#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "licensing/License.h"

namespace tx
{
/**
    Pie de ventana con el estado de la licencia, igual en todos los plugins TxSound:
    estado (titular y caducidad, aviso a 30 dias, o los dias que quedan de demo),
    "Copiar ID", "Pegar licencia" y "Archivo..." (.txlic). Se coloca al fondo del editor.
*/
class LicenceFooter : public juce::Component, private juce::Timer, private juce::ChangeListener
{
public:
    explicit LicenceFooter (lic::Manager& manager, std::function<void()> onChanged = nullptr);
    ~LicenceFooter() override;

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
    juce::Label status;
    juce::TextButton copy, paste, file;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String message;
    bool messageIsError = false;
    juce::uint32 messageUntil = 0;
};
} // namespace tx
