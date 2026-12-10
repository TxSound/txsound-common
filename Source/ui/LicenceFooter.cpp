#include "LicenceFooter.h"
#include "TXLookAndFeel.h"
#include "Text.h"

namespace tx
{

LicenceFooter::LicenceFooter (lic::Manager& m, std::function<void()> changed)
    : lic (m), onChanged (std::move (changed))
{
    status.setFont (juce::FontOptions (13.0f));
    status.setMinimumHorizontalScale (1.0f);
    status.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (status);

    copy.setButtonText (T ("Copiar ID"));
    copy.onClick = [this]
    {
        juce::SystemClipboard::copyTextToClipboard (lic.getMachineCode());   // siempre el ID completo, sin recortar
        status.setText (T ("ID copiado al portapapeles."), juce::dontSendNotification);
    };
    addAndMakeVisible (copy);

    paste.setButtonText (T ("Pegar licencia"));
    paste.onClick = [this]
    {
        juce::String error;
        const bool ok = lic.install (juce::SystemClipboard::getTextFromClipboard(), error);
        if (ok && onChanged) onChanged();
        refresh();
        if (! ok)
            status.setText (T ("No se ha podido instalar: ") + error, juce::dontSendNotification);
    };
    addAndMakeVisible (paste);

    refresh();
    startTimerHz (1);   // refresca la cuenta atras / el aviso de caducidad una vez por segundo
}

LicenceFooter::~LicenceFooter() { stopTimer(); }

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
    paste.setBounds (r.removeFromRight (118));
    r.removeFromRight (6);
    copy.setBounds (r.removeFromRight (88));
    r.removeFromRight (10);
    status.setBounds (r);
}

void LicenceFooter::refresh()
{
    const auto& i = lic.getInfo();
    const bool nearExpiry = i.daysLeft >= 0 && i.daysLeft <= 15;

    juce::String t;
    if (i.licensed())
    {
        t << lic.summary();
        if (nearExpiry)
            t << "  \xE2\x80\x94  " << T ("caduca en ") << i.daysLeft << (i.daysLeft == 1 ? T (" d\xC3\xAD" "a") : T (" d\xC3\xAD" "as"));
    }
    else
    {
        t << (i.state == tx::LicenseInfo::Demo ? T ("MODO DEMO") : lic.summary());
    }

    if (! i.licensed() && demoStatusText)
    {
        const auto extra = demoStatusText();
        if (extra.isNotEmpty())
            t << "  \xE2\x80\x94  " << extra;
    }

    status.setColour (juce::Label::textColourId, (! i.licensed() || nearExpiry) ? txui::hot : txui::dim);
    status.setText (t, juce::dontSendNotification);
}

} // namespace tx
