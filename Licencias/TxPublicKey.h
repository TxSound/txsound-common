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
// Clave de TxSound (creada el 12/12/2026 con la app). kid = 05f02a271a965543
// hex: 539a8f08a4d83a96542e970efabdb104f7594fe922172c125188d3638e8bae70
inline constexpr uint8_t kPublicKey[32] = {
    0x53, 0x9a, 0x8f, 0x08, 0xa4, 0xd8, 0x3a, 0x96,
    0x54, 0x2e, 0x97, 0x0e, 0xfa, 0xbd, 0xb1, 0x04,
    0xf7, 0x59, 0x4f, 0xe9, 0x22, 0x17, 0x2c, 0x12,
    0x51, 0x88, 0xd3, 0x63, 0x8e, 0x8b, 0xae, 0x70,
};
} // namespace txlic
