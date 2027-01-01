#pragma once
// TxSound Licencias v2 — emision (solo la app emisora y las pruebas; los plugins NO lo compilan).
// Clave privada Ed25519 guardada SIEMPRE cifrada: Argon2id (64 MiB, 3 pasadas) + XChaCha20-Poly1305.

#include "TxLicence.h"

namespace txlic
{

struct SecretKey
{
    uint8_t seed[32] {};
    uint8_t secret[64] {};   // formato Monocypher (semilla + publica)
    uint8_t pub[32] {};
    bool valid = false;
    void wipe();
    ~SecretKey() { wipe(); }
};

bool randomBytes (uint8_t* out, size_t n);
bool generateKey (SecretKey& out);
void keyFromSeed (const uint8_t seed[32], SecretKey& out);

// Rellena keyId con la clave y firma. Devuelve el token TXL2.
std::string signLicence (Licence l, const SecretKey& key);

// Firma un texto suelto. Cada uso empieza por su propia primera linea («TxSound ficha v1», «TxSound orden v1»): una firma
// de una cosa nunca vale para otra.
std::vector<uint8_t> signText (const std::string& text, const SecretKey& key);

std::string newSerial (int today);   // "TXS-AAAAMMDD-XXXX"

// ---------------------------------------------------------------- archivo .txkey
struct KdfParams { uint32_t blocks = 65536, passes = 3; };   // 64 MiB

std::string encryptKeyFile (const SecretKey& key, std::string_view password, KdfParams p = {});

enum class KeyFileResult { Ok, BadFormat, WrongPassword };
KeyFileResult decryptKeyFile (std::string_view fileText, std::string_view password, SecretKey& out);

// Lee la clave publica que el archivo declara (sin contrasena), para avisar antes de pedirla.
bool keyFilePublic (std::string_view fileText, uint8_t pub[32]);

} // namespace txlic
