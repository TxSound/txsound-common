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

        codeLabel.setText (T ("ID de este equipo"), juce::dontSendNotification);
        codeLabel.setColour (juce::Label::textColourId, txui::dim);
        addAndMakeVisible (codeLabel);

        // ID completo del kit, sin recortar: campo de solo lectura (seleccionable) en monoespaciada
        code.setReadOnly (true);
        code.setCaretVisible (false);
        code.setJustification (juce::Justification::centredLeft);
        code.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff111418));
        code.setColour (juce::TextEditor::outlineColourId, juce::Colour (0xff2a2f36));
        code.setColour (juce::TextEditor::textColourId, juce::Colours::white);
        addAndMakeVisible (code);

        copy.setButtonText ("Copiar ID");
        copy.onClick = [this]
        {
            juce::SystemClipboard::copyTextToClipboard (lic.getMachineCode());   // siempre el ID completo
            refresh (T ("ID copiado al portapapeles."));
        };
        addAndMakeVisible (copy);

        paste.setButtonText (T ("Pegar licencia"));
        paste.onClick = [this] { apply (juce::SystemClipboard::getTextFromClipboard()); };
        addAndMakeVisible (paste);

        load.setButtonText (T ("Cargar desde archivo…"));
        load.onClick = [this] { chooseFile(); };
        addAndMakeVisible (load);

        info.setMultiLine (true);
        info.setReadOnly (true);
        info.setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
        info.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        info.setColour (juce::TextEditor::textColourId, txui::text);
        info.setFont (juce::FontOptions (14.0f));
        addAndMakeVisible (info);
        lic.refresh();
        refresh();
        setSize (620, 380);
    }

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
        // Fuente que hace caber los 35 caracteres del ID en el ancho disponible (nunca se recorta)
        const auto id = lic.getMachineCode();
        float size = 20.0f;
        const juce::Font probe (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size, juce::Font::bold));
        const float w = juce::GlyphArrangement::getStringWidth (probe, id);
        if (w > 0.0f) size = juce::jlimit (11.0f, 20.0f, size * (float) (line.getWidth() - 16) / w);
        code.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size, juce::Font::bold));
        code.setText (id, false);
        r.removeFromTop (10);
        auto buttons = r.removeFromBottom (34);
        paste.setBounds (buttons.removeFromLeft (160));
        buttons.removeFromLeft (10);
        load.setBounds (buttons.removeFromLeft (200));
        r.removeFromBottom (10);
        info.setBounds (r);
    }

private:
    void refresh (const juce::String& extra = {})
    {
        const auto& i = lic.getInfo();
        juce::String t;
        t << lic.summary() << "\n\n";
        if (i.licensed())
        {
            title.setText (T ("Licencia activa"), juce::dontSendNotification);
            t << T ("Titular: ") << juce::String::fromUTF8 (i.holder.c_str()) << "\n"
              << T ("Caduca: ") << (i.expires == "never" ? T ("nunca") : juce::String (i.expires)) << "\n"
              << T ("Plugins incluidos: ") << (i.products == "*" ? T ("todos los de TxSound") : juce::String (i.products));
            if (i.daysLeft >= 0 && i.daysLeft <= 15)
                t << "\n\n" << T ("Atención: la licencia caduca en ") << i.daysLeft << (i.daysLeft == 1 ? T (" día.") : T (" días."));
        }
        else
        {
            title.setText (T ("MODO DEMO"), juce::dontSendNotification);
            t << T ("Sin licencia, el plugin funciona completo pero mete un ruido cada 10 segundos.\n\n"
                    "Para activarlo: pulsa «Copiar ID» y envíaselo a TxSound. Recibirás una licencia (un texto que empieza "
                    "por TXS1.): cópiala y pulsa «Pegar licencia». La misma licencia sirve para todos los plugins TxSound que incluya.");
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
        chooser = std::make_unique<juce::FileChooser> (T ("Licencia TxSound"), juce::File(), "*.txt;*.lic;*.txlic");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this] (const juce::FileChooser& fc)
            {
                const auto f = fc.getResult();
                if (f.existsAsFile()) apply (f.loadFileAsString());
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
    const int left = manager.getInfo().daysLeft;
    b.setButtonText (demo ? T ("DEMO · Activar") : (left >= 0 && left <= 15 ? T ("Licencia · ") + juce::String (left) + " d" : T ("Licencia")));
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
