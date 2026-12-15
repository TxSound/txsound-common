#pragma once

#include <atomic>
#include <juce_events/juce_events.h>
#include "TxLicence.h"   // Licencias/core: nucleo unico de TxSound Licencias v2

namespace tx::lic
{

/**
    Licencia de un plugin TxSound (TxSound Licencias v2, ver Licencias/LEEME.md).

    Una instancia por plugin y proceso, compartida por todas sus instancias:

        struct StripLicence : tx::lic::Manager { StripLicence() : Manager ("strip") {} };
        juce::SharedResourcePointer<StripLicence> licence;

    Toda la E/S y la verificacion criptografica ocurren en el HILO DE MENSAJES (al crearse y
    cuando cambia %APPDATA%\TxSound\licencias.txt, que se vigila cada 3 s con un stat barato,
    o al cambiar de dia). El procesado de audio solo lee isLicensed(), un atomico.
    Si otro plugin TxSound instala una licencia, esta instancia la ve en <= 3 s.
*/
class Manager : public juce::ChangeBroadcaster, private juce::Timer
{
public:
    explicit Manager (const char* productCode);
    ~Manager() override;

    /** Seguro desde el hilo de audio. */
    bool isLicensed() const noexcept               { return licensed.load (std::memory_order_relaxed); }

    // ---- solo hilo de mensajes ----
    const txlic::Check& getCheck() const           { return check; }
    int daysLeft() const                           { return check.daysLeft; }          // -1 = perpetua
    bool expiresSoon() const                       { return check.ok() && check.daysLeft >= 0 && check.daysLeft <= 30; }
    juce::String getMachineCode() const            { return machineCode; }              // "TX-XXXX-...-C", completo
    juce::String summary() const;                                                       // linea corta de estado
    juce::String holder() const                    { return juce::String::fromUTF8 (check.licence.holder.c_str()); }
    juce::String productsText() const;
    const juce::String& getProductId() const       { return productId; }

    /** Verifica y guarda en el almacen comun (texto pegado o contenido de un .txlic). */
    bool install (const juce::String& text, juce::String& error);

    /** Vuelve a leer el almacen y verificar. */
    void refresh();

private:
    void timerCallback() override;

    juce::String productId, machineCode;
    txlic::Machine machine;
    txlic::Store store;
    txlic::Check check;
    int64_t lastStamp = -1;
    int lastDay = 0;
    std::atomic<bool> licensed { false };
};

} // namespace tx::lic
