#pragma once

/**
    Edicion del plugin que se compila (14 dic 2026).

    Cada plugin de la suite se compila en dos ediciones con el mismo codigo:
      - educativa (por defecto): ayuda didactica, modo alumno y ventana «Sobre estos plugins»;
      - Pro (TXSOUND_PRO=1 en el objetivo de CMake): sin la capa didactica, con el mismo DSP,
        analisis y Asistente. Lleva su propio codigo de producto en TxSound Licencias v2
        (strip-pro, fx-pro, ... ; ver Licencias/LEEME.md).

    Uso:  if constexpr (tx::kPro) { ... }   o   #if TXSOUND_PRO
*/
#ifndef TXSOUND_PRO
 #define TXSOUND_PRO 0
#endif

namespace tx
{
inline constexpr bool kPro = TXSOUND_PRO != 0;

/** Codigo de producto de TxSound Licencias v2 para esta edicion: "fx" -> "fx" o "fx-pro". */
inline const char* editionProduct (const char* eduCode, const char* proCode) { return kPro ? proCode : eduCode; }
} // namespace tx
