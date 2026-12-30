#pragma once

#include <cmath>

namespace tx
{
/**
    Quita de la entrada lo que no es sonido (NaN, infinito o mas de +120 dBFS), que a veces manda otro plugin al fallar: una sola
    muestra asi se queda dentro de los filtros y los detectores, y el plugin ya no vuelve a sonar hasta cargarlo de nuevo.
    Lo demas no se toca. Al principio de processBlock, con todos los canales (tambien la llave).
*/
inline void sanear (float* const* x, int channels, int samples)
{
    constexpr float limit = 1.0e6f;
    for (int c = 0; c < channels; ++c)
    {
        bool bad = false;
        for (int i = 0; i < samples; ++i) bad |= ! (std::abs (x[c][i]) <= limit);
        if (bad)
            for (int i = 0; i < samples; ++i) if (! (std::abs (x[c][i]) <= limit)) x[c][i] = 0.0f;
    }
}
} // namespace tx
