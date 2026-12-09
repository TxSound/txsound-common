#include "License.h"

namespace tx::lic
{

Manager::Manager (const char* productCode) : productId (productCode)
{
    tx::setLicenseProduct (productCode);
    code = juce::String::fromUTF8 (tx::machineId().c_str());
    refresh();
    startTimer (30 * 60 * 1000);   // el kit pide volver a comprobar cada ~30 min
}

Manager::~Manager() { stopTimer(); }

void Manager::refresh()
{
    tx::setLicenseProduct (productId.toRawUTF8());
    info = tx::checkLicense();
    licensed.store (info.licensed());
}

bool Manager::install (const juce::String& text, juce::String& error)
{
    tx::setLicenseProduct (productId.toRawUTF8());
    tx::LicenseInfo li;
    std::string err;
    const bool ok = tx::installLicense (text.toStdString(), li, err);
    if (ok)
    {
        info = li;
        licensed.store (true);
    }
    else
        error = juce::String::fromUTF8 (err.c_str());
    return ok;
}

juce::String Manager::summary() const
{
    return juce::String::fromUTF8 (tx::licenseSummary (info).c_str());
}

} // namespace tx::lic
