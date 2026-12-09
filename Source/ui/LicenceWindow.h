#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "licensing/License.h"

namespace tx
{
/**
    Ventana de licencia comun a todos los plugins TxSound (kit unificado): ID completo del equipo,
    Copiar ID, Pegar licencia y estado. 'onChanged' se llama al instalar una licencia.
*/
void showLicenceWindow (juce::Component& around, juce::LookAndFeel& lnf, lic::Manager& manager,
                        const juce::String& productName, std::function<void()> onChanged);

/** Texto y color del boton de licencia de la cabecera. */
void styleLicenceButton (juce::TextButton& b, const lic::Manager& manager);
}
