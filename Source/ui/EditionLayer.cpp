#if defined (_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#endif
#include "EditionLayer.h"
#include "TXLookAndFeel.h"
#include "Text.h"

#if JUCE_WINDOWS
 #include <process.h>
 #define TX_GETPID _getpid
#else
 #include <unistd.h>
 #define TX_GETPID getpid
#endif
#include <cstdlib>

namespace tx
{
namespace
{
    constexpr const char* kShop = "https://txsound.es/";
    const juce::Colour eduBack { 0xff17424f };

    // Una vez por proceso del DAW entre todos los plugins de la suite: cada uno es una DLL con sus propias variables,
    // asi que la marca va en el entorno del proceso (con su numero, porque los procesos hijos heredan el entorno).
    const char* const kCardVar = "TXSOUND_CARTEL";

    juce::String thisProcess()  { return juce::String ((int) TX_GETPID()); }

    bool cardAlreadyShown()
    {
        return juce::SystemStats::getEnvironmentVariable (kCardVar, {}) == thisProcess();
    }

    void markCardShown()
    {
       #if JUCE_WINDOWS
        // El del sistema (no _putenv): la copia de la CRT es de cada DLL
        SetEnvironmentVariableA (kCardVar, thisProcess().toRawUTF8());
       #else
        setenv (kCardVar, thisProcess().toRawUTF8(), 1);
       #endif
    }

    juce::String plural (int n)     { return juce::String (n) + (n == 1 ? T (" día") : T (" días")); }
}

// ============================================================================================== cartel
class EditionLayer::Card : public juce::Component
{
public:
    Card (EditionLayer& o)
    {
        const bool ok = o.licence.isLicensed(), can = o.licence.canEdit();
        if (kPro)
        {
            title = can ? T ("Demo completa: quedan ") + plural (o.licence.trialDaysLeft()) : T ("La demo ha terminado");
            body = can ? T ("Puedes usarlo entero, sin límites ni ruidos. Al acabar los 30 días tus sesiones seguirán sonando igual; "
                            "solo se bloqueará la edición hasta que instales la licencia.")
                       : T ("Tus sesiones suenan igual, con los ajustes guardados. Para volver a editar, instala la licencia.");
        }
        else
        {
            title = T ("Edición educativa (EDU)");
            body = ok ? T ("Para aprender y practicar. Suena y mide igual que la Pro, pero no incluye licencia comercial: "
                           "para trabajos que cobras necesitas la Pro.")
                 : can ? T ("Demo completa: quedan ") + plural (o.licence.trialDaysLeft())
                             + T (". Después tus sesiones seguirán sonando igual y solo se bloqueará la edición. "
                                  "La licencia EDU es gratuita, no caduca y vale para 2 equipos: pídela a TxSound o a tu centro.")
                       : T ("La demo ha terminado. Tus sesiones suenan igual, con los ajustes guardados. Para volver a editar, "
                            "instala la licencia EDU: es gratuita, no caduca y vale para 2 equipos.");
        }

        ok_.setButtonText (T ("Entendido"));
        ok_.onClick = [&o] { juce::MessageManager::callAsync ([safe = SafePointer<EditionLayer> (&o)] { if (safe != nullptr) safe->hideCard(); }); };
        addAndMakeVisible (ok_);
        if (! ok)
        {
            activate.setButtonText (T ("Activar licencia…"));
            activate.onClick = [&o]
            {
                juce::MessageManager::callAsync ([safe = SafePointer<EditionLayer> (&o)]
                {
                    if (safe == nullptr) return;
                    safe->hideCard();
                    if (safe != nullptr && safe->onActivate) safe->onActivate();
                });
            };
            addAndMakeVisible (activate);
        }
        if (! kPro)
        {
            shop.setButtonText (T ("Comprar Pro"));
            shop.onClick = [] { EditionLayer::openShop(); };
            addAndMakeVisible (shop);
        }
        setSize (460, 214);
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (juce::Colour (0xff20252c));
        g.fillRoundedRectangle (r, 10.0f);
        g.setColour (txui::accent);
        g.drawRoundedRectangle (r, 10.0f, 1.5f);

        auto t = getLocalBounds().reduced (22, 18);
        g.setColour (txui::text);
        g.setFont (juce::FontOptions (19.0f, juce::Font::bold));
        g.drawText (title, t.removeFromTop (26), juce::Justification::centredLeft);
        t.removeFromTop (8);
        t.removeFromBottom (42);
        g.setColour (txui::text.withAlpha (0.9f));
        juce::AttributedString s;
        s.append (body, juce::FontOptions (15.0f), txui::text.withAlpha (0.9f));
        s.setLineSpacing (3.0f);
        s.draw (g, t.toFloat());
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (22, 16).removeFromBottom (32);
        ok_.setBounds (r.removeFromRight (110));
        r.removeFromRight (8);
        if (activate.getParentComponent() != nullptr) { activate.setBounds (r.removeFromRight (150)); r.removeFromRight (8); }
        if (shop.getParentComponent() != nullptr) shop.setBounds (r.removeFromLeft (110));
    }

    juce::String title, body;
    juce::TextButton ok_, activate, shop;
};

// ============================================================================================== capa
EditionLayer::EditionLayer (juce::Component& p, lic::Manager& l, const TransportWatch& t, juce::String name)
    : panel (p), licence (l), transport (t), product (std::move (name))
{
    if (! kPro)
    {
        buy.setButtonText (T ("Comprar Pro"));
        buy.setTooltip (T ("Abre la web de TxSound"));
        buy.setComponentID ("edition_buy");
        buy.setWantsKeyboardFocus (false);
        buy.onClick = [] { openShop(); };
        addAndMakeVisible (buy);
    }
    setAlwaysOnTop (true);          // aunque el panel cree mandos despues
    setWantsKeyboardFocus (false);
    licence.windowOpened();
    licence.addChangeListener (this);
    startTimerHz (4);
}

EditionLayer::~EditionLayer()
{
    stopTimer();
    licence.removeChangeListener (this);
}

void EditionLayer::openShop()       { juce::URL (kShop).launchInDefaultBrowser(); }
void EditionLayer::suppressCard()   { markCardShown(); }

void EditionLayer::allow (std::initializer_list<juce::Component*> list)
{
    for (auto* c : list) allowed.emplace_back (c);
    refresh();
}

void EditionLayer::proOnly (std::initializer_list<juce::Component*> list)
{
    if (kPro) return;
    for (auto* c : list) pro.emplace_back (c);
    repaint();
}

void EditionLayer::notify (const juce::String& text)
{
    toast = text;
    toastUntil = juce::Time::getMillisecondCounter() + 3500;
    repaint();
}

juce::String EditionLayer::lockedText() const
{
    return kPro ? T ("Edición bloqueada: la demo ha terminado. Suena con tus ajustes; instala la licencia para editar.")
                : T ("Edición bloqueada: la demo ha terminado. Suena con tus ajustes; instala la licencia EDU (gratuita) para editar.");
}

void EditionLayer::refresh()
{
    const bool now = ! licence.canEdit();
    if (now != locked)
    {
        locked = now;
        repaint();
    }
    setKeyboardLocked (locked);
}

void EditionLayer::setKeyboardLocked (bool shouldLock)
{
    if (! shouldLock)
    {
        for (auto& c : noKeys) if (c != nullptr) c->setWantsKeyboardFocus (true);
        noKeys.clear();
        return;
    }
    // Con el tabulador se podria llegar a un mando tapado y moverlo con las flechas
    std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
    {
        for (auto* child : c.getChildren())
        {
            if (child == this || isAllowed (child)) continue;
            if (child->getWantsKeyboardFocus())
            {
                child->setWantsKeyboardFocus (false);
                if (child->hasKeyboardFocus (false)) child->giveAwayKeyboardFocus();
                noKeys.emplace_back (child);
            }
            walk (*child);
        }
    };
    walk (panel);
}

void EditionLayer::timerCallback()
{
    refresh();

    if (toast.isNotEmpty() && juce::Time::getMillisecondCounter() > toastUntil)
    {
        toast.clear();
        repaint();
    }
    if (! pro.empty())                  // los mandos Pro pueden moverse o esconderse
    {
        juce::String now;
        for (auto& c : pro)
            if (c != nullptr && c->isShowing()) now << getLocalArea (c, c->getLocalBounds()).toString() << "|";
        if (now != proLayout) { proLayout = now; repaint(); }
    }

    // Cartel: con la ventana a la vista, parado y solo una vez por sesion del DAW
    const bool wanted = ! kPro || ! licence.isLicensed();
    if (transport.isPlaying())
        hideCard();
    else if (card == nullptr && wanted && isShowing() && ! cardAlreadyShown() && ++shownTicks > 2)
        showCard();
}

void EditionLayer::showCard()
{
    markCardShown();
    card = std::make_unique<Card> (*this);
    addAndMakeVisible (*card);
    resized();
}

void EditionLayer::hideCard()
{
    if (card == nullptr) return;
    card.reset();
    repaint();
}

void EditionLayer::resized()
{
    if (! kPro)
        buy.setBounds (getWidth() - 106, 2, 100, stripHeight - 4);
    if (card != nullptr)
        card->setCentrePosition (getLocalBounds().getCentre());
}

bool EditionLayer::isAllowed (const juce::Component* c) const
{
    for (auto* x = c; x != nullptr && x != &panel; x = x->getParentComponent())
        for (auto& a : allowed)
            if (a.getComponent() == x) return true;
    return false;
}

bool EditionLayer::isOverPro (juce::Point<int> p) const
{
    for (auto& c : pro)
        if (c != nullptr && c->isShowing() && getLocalArea (c, c->getLocalBounds()).contains (p))
            return true;
    return false;
}

juce::Component* EditionLayer::underneath (juce::Point<int> p)
{
    // Los hermanos de debajo, de delante atras
    for (int i = panel.getNumChildComponents(); --i >= 0;)
    {
        auto* c = panel.getChildComponent (i);
        if (c == this || ! c->isVisible()) continue;
        if (auto* hit = c->getComponentAt (c->getLocalPoint (this, p))) return hit;
    }
    return nullptr;
}

bool EditionLayer::hitTest (int x, int y)
{
    const juce::Point<int> p (x, y);
    if (card != nullptr && card->getBounds().contains (p)) return true;
    if (! kPro && y < stripHeight) return true;
    if (isOverPro (p)) return true;
    return locked && ! isAllowed (underneath (p));
}

void EditionLayer::mouseMove (const juce::MouseEvent& e)
{
    auto* c = underneath (e.getPosition());
    if (c == lastHover) return;
    lastHover = c;
    if (c != nullptr && onHover) onHover (e.getEventRelativeTo (c));
}

void EditionLayer::mouseDown (const juce::MouseEvent& e)
{
    if (! kPro && e.y < stripHeight) return;
    if (locked)                          notify (lockedText());
    else if (isOverPro (e.getPosition())) notify (T ("Solo en la edición Pro. Aquí se conserva el valor de la sesión."));
}

void EditionLayer::paint (juce::Graphics& g)
{
    if (! kPro)
    {
        const auto r = getLocalBounds().removeFromTop (stripHeight);
        g.setColour (eduBack);
        g.fillRect (r);
        g.setColour (txui::text);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (T ("EDU – Uso educativo, sin licencia comercial"), r.reduced (12, 0), juce::Justification::centredLeft);
    }

    for (auto& c : pro)
        if (c != nullptr && c->isShowing())
        {
            const auto area = getLocalArea (c, c->getLocalBounds());
            g.setColour (txui::bgBottom.withAlpha (0.45f));
            g.fillRoundedRectangle (area.toFloat(), 4.0f);
            const auto tag = juce::Rectangle<int> (area.getRight() - 32, area.getY(), 32, 14);
            g.setColour (txui::warm);
            g.fillRoundedRectangle (tag.toFloat(), 3.0f);
            g.setColour (juce::Colours::black);
            g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
            g.drawText ("PRO", tag, juce::Justification::centred);
        }

    if (toast.isNotEmpty())
    {
        juce::Font f (juce::FontOptions (14.0f, juce::Font::bold));
        const int w = juce::jmin (getWidth() - 40, juce::GlyphArrangement::getStringWidthInt (f, toast) + 36);
        const juce::Rectangle<int> r ((getWidth() - w) / 2, getHeight() - 78, w, 34);
        g.setColour (juce::Colour (0xf0201a17));
        g.fillRoundedRectangle (r.toFloat(), 8.0f);
        g.setColour (txui::warm);
        g.drawRoundedRectangle (r.toFloat(), 8.0f, 1.2f);
        g.setColour (txui::text);
        g.setFont (f);
        g.drawFittedText (toast, r.reduced (10, 0), juce::Justification::centred, 1);
    }
}

void proOnlyItem (juce::ComboBox& box, int itemId)
{
    if (kPro) return;
    const int i = box.indexOfItemId (itemId);
    if (i < 0) return;
    box.changeItemText (itemId, box.getItemText (i) + "  (Pro)");
    box.setItemEnabled (itemId, false);
}
} // namespace tx
