#include "LicenceWindow.h"
#include "TXLookAndFeel.h"
#include "Text.h"

namespace tx
{
namespace
{
class LicenceComponent : public juce::Component
{
public:
    LicenceComponent (lic::Manager& m, std::function<void()> changed) : lic (m), onChanged (std::move (changed))
    {
        title.setFont (juce::FontOptions (20.0f, juce::Font::bold));
        title.setColour (juce::Label::textColourId, txui::accent);
        addAndMakeVisible (title);

        codeLabel.setText (T ("Código de este equipo"), juce::dontSendNotification);
        codeLabel.setColour (juce::Label::textColourId, txui::dim);
        addAndMakeVisible (codeLabel);
        code.setText (lic.getMachineCode(), juce::dontSendNotification);
        code.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 22.0f, juce::Font::bold));
        code.setColour (juce::Label::textColourId, juce::Colours::white);
        addAndMakeVisible (code);

        copy.setButtonText ("Copiar");
        copy.onClick = [this] { juce::SystemClipboard::copyTextToClipboard (lic.getMachineCode()); };
        addAndMakeVisible (copy);

        load.setButtonText (T ("Cargar archivo de licencia…"));
        load.onClick = [this] { chooseFile(); };
        addAndMakeVisible (load);

        paste.setButtonText (T ("Pegar licencia"));
        paste.onClick = [this] { apply (juce::SystemClipboard::getTextFromClipboard()); };
        addAndMakeVisible (paste);

        info.setMultiLine (true);
        info.setReadOnly (true);
        info.setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
        info.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        info.setColour (juce::TextEditor::textColourId, txui::text);
        info.setFont (juce::FontOptions (14.0f));
        addAndMakeVisible (info);
        refresh();
        setSize (520, 360);
    }

    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff1b1f24)); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (20);
        title.setBounds (r.removeFromTop (30));
        r.removeFromTop (8);
        codeLabel.setBounds (r.removeFromTop (18));
        auto line = r.removeFromTop (36);
        copy.setBounds (line.removeFromRight (90).reduced (0, 4));
        code.setBounds (line);
        r.removeFromTop (10);
        auto buttons = r.removeFromBottom (34);
        load.setBounds (buttons.removeFromLeft (240));
        buttons.removeFromLeft (10);
        paste.setBounds (buttons.removeFromLeft (150));
        r.removeFromBottom (10);
        info.setBounds (r);
    }

private:
    void refresh (const juce::String& extra = {})
    {
        juce::String t;
        if (! lic.isEnforcing())
        {
            title.setText (T ("Versión completa"), juce::dontSendNotification);
            t << T ("Esta compilación no exige licencia.");
        }
        else if (lic.getInfo().valid)
        {
            const auto& i = lic.getInfo();
            title.setText (T ("Licencia activa"), juce::dontSendNotification);
            t << T ("A nombre de: ") << i.name << "\n" << T ("Tipo: ") << i.type << "\n"
              << T ("Emitida: ") << i.issued << (i.expires.isNotEmpty() ? T (" · Caduca: ") + i.expires : T (" · Perpetua")) << "\n" << T ("Equipos: ") << i.machines.joinIntoString (", ");
        }
        else
        {
            title.setText (T ("Modo demo"), juce::dontSendNotification);
            t << T ("Sin licencia, el plugin funciona completo pero mete un ruido cada 10 segundos.\n\n"
                    "Para activarlo: copia el código de este equipo y envíaselo a TxSound (si vas a usarlo en dos equipos, "
                    "envía los dos códigos). Recibirás un archivo .txlic: cárgalo con el botón de abajo o copia su texto y pulsa «Pegar licencia».");
            if (lic.getInfo().error.isNotEmpty())
                t << "\n\n" << T ("Licencia instalada no válida: ") << lic.getInfo().error;
        }
        if (extra.isNotEmpty()) t << "\n\n" << extra;
        info.setText (t, false);
        load.setVisible (lic.isEnforcing());
        paste.setVisible (lic.isEnforcing());
    }

    void apply (const juce::String& text)
    {
        const auto r = lic.install (text);
        refresh (r.valid ? T ("Licencia instalada correctamente.") : T ("No se ha podido instalar: ") + r.error);
        if (onChanged) onChanged();
    }

    void chooseFile()
    {
        chooser = std::make_unique<juce::FileChooser> (T ("Archivo de licencia TxSound"), juce::File(), "*.txlic");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this] (const juce::FileChooser& fc)
            {
                const auto f = fc.getResult();
                if (f.existsAsFile()) apply (f.loadFileAsString());
            });
    }

    lic::Manager& lic;
    std::function<void()> onChanged;
    juce::Label title, codeLabel, code;
    juce::TextButton copy, load, paste;
    juce::TextEditor info;
    std::unique_ptr<juce::FileChooser> chooser;
};
} // namespace

void styleLicenceButton (juce::TextButton& b, const lic::Manager& manager)
{
    const bool demo = ! manager.isLicensed();
    b.setButtonText (demo ? T ("DEMO · Activar") : T ("Licencia"));
    b.setColour (juce::TextButton::buttonColourId, demo ? txui::hot : juce::Colour (0xff2a2f36));
    b.setColour (juce::TextButton::buttonOnColourId, demo ? txui::hot : juce::Colour (0xff2a2f36));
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
