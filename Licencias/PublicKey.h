#pragma once
// Clave PUBLICA de TxSound Licencias v2 (Ed25519). La incrustan los plugins y la app.
// UNICA fuente de verdad: no copiar este valor a ningun otro sitio.
//
// Mientras kPublicKey sea todo ceros, los plugins quedan en modo demo con el aviso
// "Compilacion sin clave de licencias" y la app ofrece "Crear clave nueva".
// Al cambiarla, TODAS las licencias emitidas antes dejan de valer y hay que recompilar
// todos los plugins (ver Licencias/LEEME.md, "Claves y copias de seguridad").
#include <cstdint>

namespace txlic
{
inline constexpr uint8_t kPublicKey[32] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};
} // namespace txlic
