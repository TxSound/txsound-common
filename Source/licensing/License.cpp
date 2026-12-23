#include "License.h"
#include "TxPublicKey.h"

namespace tx::lic
{

Manager::Manager (const char* productCode)
    : productId (productCode),
      machine (txlic::currentMachine()),
      store (txlic::Store::systemDefault()),
      trial (Trial::defaultFolder(), productCode, juce::String::fromUTF8 (txlic::formatMachineId (machine).c_str()))
{
    jassert (txlic::isKnownProduct (productCode));   // codigo de Licencias/core/TxLicence.h (kProducts)
    machineCode = juce::String::fromUTF8 (txlic::formatMachineId (machine).c_str());
    refresh();
    startTimer (3000);
}

Manager::~Manager() { stopTimer(); }

void Manager::refresh()
{
    lastStamp = store.stamp();
    lastDay = txlic::todayLocal();
    check = txlic::verifyBest (store.readAll(), txlic::kPublicKey, productId.toStdString(), machine, lastDay);
    licensed.store (check.ok(), std::memory_order_relaxed);
    if (! check.ok()) trialDays.store (trial.daysLeft (lastDay), std::memory_order_relaxed);
    sendChangeMessage();
}

void Manager::windowOpened()
{
    if (isLicensed() || trial.started()) return;
    trial.begin (txlic::todayLocal());
    refresh();
}

void Manager::timerCallback()
{
    if (store.stamp() != lastStamp || txlic::todayLocal() != lastDay)
        refresh();
}

bool Manager::install (const juce::String& text, juce::String& error)
{
    std::string err;
    txlic::Check result;
    const bool ok = store.install (text.toStdString(), txlic::kPublicKey, productId.toStdString(), machine,
                                   txlic::todayLocal(), result, err);
    if (! ok)
    {
        error = juce::String::fromUTF8 (err.c_str());
        return false;
    }
    refresh();
    return true;
}

juce::String Manager::summary() const
{
    return juce::String::fromUTF8 (txlic::statusText (check).c_str());
}

juce::String Manager::productsText() const
{
    juce::StringArray s;
    for (auto& p : check.licence.products)
    {
        if (p == "*") return juce::String::fromUTF8 ("todos los plugins TxSound");
        const char* n = txlic::productName (p);
        s.add (juce::String::fromUTF8 (n ? n : p.c_str()));
    }
    return s.joinIntoString (", ");
}

} // namespace tx::lic
