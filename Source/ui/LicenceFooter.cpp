#include "LicenceFooter.h"
#include "TXLookAndFeel.h"
#include "Text.h"

namespace tx
{

LicenceFooter::LicenceFooter (lic::Manager& m, std::function<void()> changed)
    : lic (m), onChanged (std::move (changed))
{
    status.setFont (juce::FontOptions (13.0f));
    status.setMinimumHorizontalScale (0.85f);
    status.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (status);

    copy.setButtonText (T ("Copiar ID"));
    copy.setTooltip (T ("Copia el ID de este equipo para pedir la licencia: ") + lic.getMachineCode());
    copy.onClick = [this]
    {
        juce::SystemClipboard::copyTextToClipboard (lic.getMachineCode());   // siempre el ID completo
        showMessage (T ("ID copiado: ") + lic.getMachineCode(), false);
    };
    addAndMakeVisible (copy);

    paste.setButtonText (T ("Pegar licencia"));
    paste.setTooltip (T ("Instala la licencia copiada (el texto que empieza por TXL2.)"));
    paste.onClick = [this] { install (juce::SystemClipboard::getTextFromClipboard()); };
    addAndMakeVisible (paste);

    file.setButtonText (T ("Archivo…"));
    file.setTooltip (T ("Carga la licencia desde un archivo .txlic"));
    file.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> (T ("Licencia TxSound"), juce::File(), "*.txlic;*.txt");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safe = juce::Component::SafePointer<LicenceFooter> (this)] (const juce::FileChooser& fc)
            {
                if (safe == nullptr) return;
                const auto f = fc.getResult();
                if (f.existsAsFile()) safe->install (f.loadFileAsString());
            });
    };
    addAndMakeVisible (file);

    lic.addChangeListener (this);
    refresh();
    startTimerHz (2);
}

LicenceFooter::~LicenceFooter()
{
    stopTimer();
    lic.removeChangeListener (this);
}

void LicenceFooter::install (const juce::String& text)
{
    juce::String error;
    if (lic.install (text, error))
        showMessage (T ("Licencia instalada: ") + lic.summary(), false);
    else
        showMessage (T ("No se ha podido instalar: ") + error, true);
}

void LicenceFooter::showMessage (const juce::String& text, bool error)
{
    message = text;
    messageIsError = error;
    messageUntil = juce::Time::getMillisecondCounter() + 6000;
    refresh();
}

void LicenceFooter::timerCallback()
{
    if (message.isNotEmpty() && juce::Time::getMillisecondCounter() > messageUntil)
        message.clear();
    refresh();
}

void LicenceFooter::paint (juce::Graphics& g)
{
    g.setColour (juce::Colour (0xff15181c));
    g.fillRect (getLocalBounds());
    g.setColour (juce::Colour (0xff2a2f36));
    g.drawLine (0.0f, 0.5f, (float) getWidth(), 0.5f);
}

void LicenceFooter::resized()
{
    auto r = getLocalBounds().reduced (6, 3);
    file.setBounds (r.removeFromRight (78));
    r.removeFromRight (6);
    paste.setBounds (r.removeFromRight (112));
    r.removeFromRight (6);
    copy.setBounds (r.removeFromRight (84));
    r.removeFromRight (10);
    status.setBounds (r);
}

void LicenceFooter::refresh()
{
    juce::String t;
    juce::Colour c = txui::dim;

    if (message.isNotEmpty())
    {
        t = message;
        c = messageIsError ? txui::hot : txui::text;
    }
    else if (lic.isLicensed())
    {
        t = lic.summary();
        if (lic.expiresSoon())
        {
            const int d = lic.daysLeft();
            t << T (" — caduca ") << (d == 0 ? T ("hoy") : T ("en ") + juce::String (d) + (d == 1 ? T (" día") : T (" días")))
              << T (": pide la renovación");
            c = txui::hot;
        }
    }
    else
    {
        const auto& chk = lic.getCheck();
        const int d = lic.trialDaysLeft();
        t = lic.canEdit() ? T ("Demo completa: ") + (d == 1 ? T ("queda 1 día") : T ("quedan ") + juce::String (d) + T (" días"))
                          : T ("Demo terminada: suena con tus ajustes, edición bloqueada");
        if (chk.status != txlic::Status::None) t << T (" · ") << lic.summary();
        c = lic.canEdit() ? txui::warm : txui::hot;
    }

    status.setColour (juce::Label::textColourId, c);
    if (status.getText() != t)
        status.setText (t, juce::dontSendNotification);
}

} // namespace tx
