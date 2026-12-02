#pragma once

// Clave publica de TxSound para verificar licencias.
// Mientras este vacia, el plugin funciona completo (no se exige licencia).
// Se rellena con la salida de "TxLicencias claves" (la clave PRIVADA nunca va al repositorio).
namespace tx::lic
{
inline constexpr const char* publicKeyText = "";
}
