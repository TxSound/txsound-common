#include "LicenceWindow.h"
#include "TXLookAndFeel.h"
#include "Text.h"
#include "../TxEdition.h"

namespace tx
{
namespace
{
class LicenceComponent : public juce::Component, private juce::ChangeListener
{
public:
    LicenceComponent (lic::Manager& m, std::function<void()> changed) : lic (m), onChanged (std::move (changed))
    {
        title.setFont (juce::FontOptions (20.0f, juce::Font::bold));
        addAndMakeVisible (title);

        codeLabel.setText (T ("ID de este equipo"), juce::dontSendNotification);
        codeLabel.setColour (juce::Label::textColourId, txui::dim);
        addAndMakeVisible (codeLabel);

        code.setReadOnly (true);
        code.setCaretVisible (false);
        code.setJustification (juce::Justification::centredLeft);
        code.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff111418));
        code.setColour (juce::TextEditor::outlineColourId, juce::Colour (0xff2a2f36));
        code.setColour (juce::TextEditor::textColourId, juce::Colours::white);
        code.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 17.0f, juce::Font::bold));
        code.setText (lic.getMachineCode(), false);
        addAndMakeVisible (code);

        copy.setButtonText ("Copiar ID");
        copy.onClick = [this]
        {
            juce::SystemClipboard::copyTextToClipboard (lic.getMachineCode());
            refresh (T ("ID copiado al portapapeles."));
        };
        addAndMakeVisible (copy);

        paste.setButtonText (T ("Pegar licencia"));
        paste.onClick = [this] { apply (juce::SystemClipboard::getTextFromClipboard()); };
        addAndMakeVisible (paste);

        load.setButtonText (T ("Cargar archivo .txlic…"));
        load.onClick = [this] { chooseFile(); };
        addAndMakeVisible (load);

        info.setMultiLine (true);
        info.setReadOnly (true);
        info.setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
        info.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        info.setColour (juce::TextEditor::textColourId, txui::text);
        info.setFont (juce::FontOptions (14.0f));
        addAndMakeVisible (info);

        lic.addChangeListener (this);
        lic.refresh();
        refresh();
        setSize (620, 380);
    }

    ~LicenceComponent() override { lic.removeChangeListener (this); }

    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff1b1f24)); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (20);
        title.setBounds (r.removeFromTop (30));
        r.removeFromTop (8);
        codeLabel.setBounds (r.removeFromTop (18));
        auto line = r.removeFromTop (36);
        copy.setBounds (line.removeFromRight (100).reduced (0, 4));
        line.removeFromRight (8);
        code.setBounds (line);
        r.removeFromTop (10);
        auto buttons = r.removeFromBottom (34);
        paste.setBounds (buttons.removeFromLeft (160));
        buttons.removeFromLeft (10);
        load.setBounds (buttons.removeFromLeft (210));
        r.removeFromBottom (10);
        info.setBounds (r);
    }

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }

    void refresh (const juce::String& extra = {})
    {
        const auto& c = lic.getCheck();
        juce::String t;
        if (lic.isLicensed())
        {
            title.setText (T ("Licencia activa"), juce::dontSendNotification);
            title.setColour (juce::Label::textColourId, txui::accent);
            t << T ("Titular: ") << lic.holder() << "\n";
            if (lic.typeText().isNotEmpty()) t << T ("Tipo: ") << lic.typeText() << "\n";
            t
              << T ("Validez: ") << (c.licence.expires == txlic::kNever ? T ("perpetua")
                                    : T ("hasta el ") + juce::String::fromUTF8 (txlic::formatDateEs (c.licence.expires).c_str())
                                      + T (" (quedan ") + juce::String (c.daysLeft) + T (" días)")) << "\n"
              << T ("Plugins incluidos: ") << lic.productsText() << "\n"
              << T ("Número de serie: ") << juce::String::fromUTF8 (c.licence.serial.c_str());
            if (lic.expiresSoon())
                t << "\n\n" << T ("Atención: la licencia caduca pronto. Pide la renovación con el mismo ID.");
        }
        else
        {
            const int d = lic.trialDaysLeft();
            title.setText (d == 0 ? T ("La demo ha terminado")
                                  : T ("Demo completa: ") + (d == 1 ? T ("queda 1 día") : T ("quedan ") + juce::String (d) + T (" días")),
                           juce::dontSendNotification);
            title.setColour (juce::Label::textColourId, txui::hot);
            if (c.status != txlic::Status::None) t << lic.summary() << "\n\n";
            t << T ("Sin licencia, el plugin funciona completo durante 30 días. Después sigue cargando y sonando igual, "
                    "con los ajustes guardados en tus sesiones, pero no se puede editar.\n\n"
                    "Para activarlo: pulsa «Copiar ID» y envíaselo a TxSound. Recibirás una licencia "
                    "(un texto que empieza por TXL2. o un archivo .txlic): cópiala y pulsa «Pegar licencia», "
                    "o cárgala con el archivo. Una misma licencia sirve para todos los plugins TxSound que incluya.");
            if (! kPro)
                t << T ("\n\nLa licencia EDU es gratuita, no caduca y vale para 2 equipos.");
        }
        if (extra.isNotEmpty()) t << "\n\n" << extra;
        info.setText (t, false);
    }

    void apply (const juce::String& text)
    {
        juce::String err;
        const bool ok = lic.install (text, err);
        refresh (ok ? T ("Licencia instalada correctamente.") : T ("No se ha podido instalar: ") + err);
        if (onChanged) onChanged();
    }

    void chooseFile()
    {
        chooser = std::make_unique<juce::FileChooser> (T ("Licencia TxSound"), juce::File(), "*.txlic;*.txt");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safe = juce::Component::SafePointer<LicenceComponent> (this)] (const juce::FileChooser& fc)
            {
                if (safe == nullptr) return;
                const auto f = fc.getResult();
                if (f.existsAsFile()) safe->apply (f.loadFileAsString());
            });
    }

    lic::Manager& lic;
    std::function<void()> onChanged;
    juce::Label title, codeLabel;
    juce::TextEditor code;
    juce::TextButton copy, paste, load;
    juce::TextEditor info;
    std::unique_ptr<juce::FileChooser> chooser;
};
} // namespace

void styleLicenceButton (juce::TextButton& b, const lic::Manager& manager)
{
    const bool demo = ! manager.isLicensed();
    const bool soon = manager.expiresSoon();
    b.setButtonText (demo ? (manager.canEdit() ? T ("Demo · ") + juce::String (manager.trialDaysLeft()) + " d" : T ("Activar licencia"))
                          : (soon ? T ("Licencia · ") + juce::String (manager.daysLeft()) + " d" : T ("Licencia")));
    const auto col = (demo || soon) ? txui::hot : juce::Colour (0xff2a2f36);
    b.setColour (juce::TextButton::buttonColourId, col);
    b.setColour (juce::TextButton::buttonOnColourId, col);
}

void showLicenceWindow (juce::Component& around, juce::LookAndFeel& lnf, lic::Manager& manager,
                        const juce::String& productName, std::function<void()> onChanged)
{
    auto* content = new LicenceComponent (manager, std::move (onChanged));
    content->setLookAndFeel (&lnf);
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (content);
    o.dialogTitle = productName + T (" · Licencia");
    o.dialogBackgroundColour = juce::Colour (0xff1b1f24);
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.componentToCentreAround = &around;
    o.launchAsync();
}

} // namespace tx
