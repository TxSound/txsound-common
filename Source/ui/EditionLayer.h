#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "licensing/License.h"
#include "dsp/TransportWatch.h"
#include "../TxEdition.h"

namespace tx
{
/**
    Todo lo que cambia en la ventana segun la edicion y la licencia, igual en todos los plugins. Es una capa transparente
    del tamano del panel, siempre encima, que deja pasar el raton salvo donde hace falta:

      - Franja EDU: «EDU – Uso educativo, sin licencia comercial · Comprar Pro», arriba del todo (stripHeight).
      - Edicion bloqueada: sin licencia y con la demo terminada, los mandos no responden. El audio no cambia, la ayuda
        sigue saliendo al pasar por encima y lo que se marque con allow() (pestanas, Analizador, licencia) funciona.
      - Cartel informativo: una vez por sesion del DAW entre todos los plugins TxSound, nunca con el transporte en marcha.
      - Funciones solo Pro: en la EDU se ven, con su valor, pero con la etiqueta PRO y sin poder tocarlas.

    Uso en el panel:
        tx::EditionLayer edition { *this, *proc.licence, proc.transport, proc.getName() };   // el ultimo miembro
        constructor, al final:  addAndMakeVisible (edition);  edition.allow ({ &footer, &licenceButton });
                                edition.onHover = [this] (const auto& e) { mouseEnter (e); };
        resized():              edition.setBounds (getLocalBounds());  full.removeFromTop (tx::EditionLayer::stripHeight);
*/
class EditionLayer : public juce::Component, private juce::Timer, private juce::ChangeListener
{
public:
    static constexpr int stripHeight = kPro ? 0 : 22;

    EditionLayer (juce::Component& panel, lic::Manager&, const TransportWatch&, juce::String productName);
    ~EditionLayer() override;

    /** Siguen funcionando con la edicion bloqueada. */
    void allow (std::initializer_list<juce::Component*> list);
    /** Solo Pro: en la EDU se ensenan con la etiqueta PRO y sin responder. En la Pro no hace nada. */
    void proOnly (std::initializer_list<juce::Component*> list);

    /** Pasa el raton por encima de un mando tapado (para la ayuda). El evento llega ya referido a ese mando. */
    std::function<void (const juce::MouseEvent&)> onHover;
    /** Abre la ventana de licencia (boton «Activar» del cartel). */
    std::function<void()> onActivate;

    bool isLocked() const       { return locked; }
    void notify (const juce::String& text);     // aviso breve abajo

    /** Para las capturas y las pruebas: que el cartel no salga solo. */
    static void suppressCard();
    void showCard();
    bool isCardVisible() const  { return card != nullptr; }

    void paint (juce::Graphics&) override;
    void resized() override;
    bool hitTest (int x, int y) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override {}

    static void openShop();

private:
    class Card;
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void refresh();
    void hideCard();
    void setKeyboardLocked (bool);
    juce::Component* underneath (juce::Point<int> p);
    bool isAllowed (const juce::Component*) const;
    bool isOverPro (juce::Point<int>) const;
    juce::String lockedText() const;

    juce::Component& panel;
    lic::Manager& licence;
    const TransportWatch& transport;
    juce::String product;
    std::vector<juce::Component::SafePointer<juce::Component>> allowed, pro, noKeys;
    juce::TextButton buy;
    std::unique_ptr<Card> card;
    juce::String toast, proLayout;
    juce::uint32 toastUntil = 0;
    juce::Component* lastHover = nullptr;
    bool locked = false;
    int shownTicks = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EditionLayer)
};

/** En la EDU, marca como solo Pro un elemento de un desplegable (sigue pudiendo estar elegido en una sesion guardada). */
void proOnlyItem (juce::ComboBox& box, int itemId);
} // namespace tx
