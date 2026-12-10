#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "licensing/License.h"

namespace tx
{
/**
    Pie de ventana con el estado de la licencia, igual en todos los plugins TxSound (como TxSound
    Connect, INTEGRACION.md del kit de licencias, paso 4): texto de estado
    (tx::licenseSummary / "MODO DEMO", con aviso de caducidad a 15 dias), boton Copiar ID (el ID
    completo del equipo, sin recortar) y boton Pegar licencia. Se añade al fondo del editor de
    cada plugin -- no es una ventana aparte que haya que abrir.
*/
class LicenceFooter : public juce::Component, private juce::Timer
{
public:
    explicit LicenceFooter (lic::Manager& manager, std::function<void()> onChanged = nullptr);
    ~LicenceFooter() override;

    /**
        Texto adicional de la politica de demo de este plugin (cuenta atras de la gracia de
        5 minutos, o aviso de que ya esta degradado), que cada plugin rellena con su propio
        tx::DemoGate. Se llama desde el hilo de mensajes una vez por segundo. Vacio = nada.
    */
    void setDemoStatusText (std::function<juce::String()> fn) { demoStatusText = std::move (fn); }

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int preferredHeight = 30;

private:
    void timerCallback() override { refresh(); }
    void refresh();

    lic::Manager& lic;
    std::function<void()> onChanged;
    std::function<juce::String()> demoStatusText;
    juce::Label status;
    juce::TextButton copy, paste;
};
} // namespace tx
