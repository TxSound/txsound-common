#pragma once

#include <atomic>
#include <juce_events/juce_events.h>
#include "kit_licencias/src/license.h"   // ThirdParty/kit_licencias (kit unificado, sin modificar)

namespace tx::lic
{

/**
    Licencias TxSound: capa fina sobre el kit unificado de licencias
    (ThirdParty/kit_licencias, ver su INTEGRACION.md). El kit es el UNICO sistema de la suite:
    el ID del equipo, la verificacion (Ed25519, 2 de 3 huellas) y el almacen comun
    %APPDATA%\TxSound\licencia.txt salen siempre de el, sin recalcular ni recortar nada aqui.

    Cada plugin define su clase con el codigo de producto del kit y la usa con SharedResourcePointer:

        struct StripLicence : tx::lic::Manager { StripLicence() : Manager ("strip") {} };

    checkLicense() hace E/S de disco: se llama al crear el gestor y cada 30 min desde el hilo de
    mensajes; el procesado de audio solo lee isLicensed() (atomico).
*/
class Manager : private juce::Timer
{
public:
    explicit Manager (const char* productCode);
    ~Manager() override;

    bool isLicensed() const                  { return licensed.load(); }
    bool isEnforcing() const                 { return true; }
    const tx::LicenseInfo& getInfo() const   { return info; }   // solo desde el hilo de mensajes

    /** ID completo del equipo tal como lo da el kit (35 caracteres, 6 grupos). Copiar ID copia esto. */
    juce::String getMachineCode() const      { return code; }

    /** Verifica e instala una licencia (texto TXS1....). Devuelve false y rellena 'error' si no vale. */
    bool install (const juce::String& text, juce::String& error);

    /** Vuelve a leer el almacen de licencias. */
    void refresh();

    /** Linea de estado corta del kit (UTF-8 ya convertido). */
    juce::String summary() const;

    const juce::String& getProductId() const { return productId; }

private:
    void timerCallback() override { refresh(); }

    juce::String productId, code;
    tx::LicenseInfo info;
    std::atomic<bool> licensed { false };
};

} // namespace tx::lic
