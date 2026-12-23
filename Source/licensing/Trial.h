#pragma once

#include <juce_core/juce_core.h>

namespace tx::lic
{
/**
    Demo de un plugin sin licencia: COMPLETA durante 30 dias. Despues carga y suena igual, con sus ajustes, y solo se bloquea
    la edicion. Nunca hay silencios ni ruido.

    Los 30 dias empiezan la primera vez que se abre la ventana del plugin (que el DAW lo escanee o cargue una sesion no
    gasta la demo). Un archivo por producto en %LOCALAPPDATA%\TxSound\demo, o en TXSOUND_LICENCE_DIR\demo en las pruebas.

    Es disuasorio, como el resto del sistema: si el archivo falta o no se entiende, la demo empieza de nuevo. Atrasar el
    reloj no la alarga (cuenta el dia mas alto que se ha visto).
*/
class Trial
{
public:
    static constexpr int days = 30;

    Trial (juce::File folder, juce::String product, juce::String machineCode);
    static juce::File defaultFolder();

    /** Empieza la demo si no habia empezado. today: dias desde 1970. */
    void begin (int today);

    /** Anota el dia (para el reloj atrasado) y devuelve los que quedan: 30 si no ha empezado, 0 si ha terminado. */
    int daysLeft (int today);
    bool started() const    { return first >= 0; }

private:
    void read();
    void write() const;
    juce::String seal (int a, int b) const;

    juce::File file;
    juce::String product, machine;
    int first = -1, last = -1;
};
} // namespace tx::lic
