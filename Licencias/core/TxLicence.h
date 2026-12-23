#pragma once
// TxSound Licencias v2 — nucleo comun (sin JUCE). Lo usan la app emisora, las pruebas y los plugins.
// UNA sola fuente de verdad: formato, ID de equipo, verificacion y almacen salen de aqui.
//
// Licencia:   TXL2.<base64url(payload)>.<base64url(firma Ed25519, 64 bytes)>
// Firma:      Ed25519 (RFC 8032) sobre  "TxSound licence v2\n" + payload
// Payload:    texto UTF-8, una clave=valor por linea, en este orden:
//               v=2
//               kid=<16 hex: SHA-512(clave publica)[0..8)>
//               id=<numero de serie>
//               to=<titular>
//               iss=AAAA-MM-DD
//               exp=AAAA-MM-DD | never
//               prod=* | strip,fx,...
//               tipo=edu | pro | cortesia | lote   (desde el 23 dic 2026; las licencias anteriores no la llevan)
//               hw=* | TX-XXXX-XXXX-XXXX-XXXX-XXXX-XXXX-C,TX-...
//
// ID de equipo: 3 huellas de 40 bits (MachineGuid, UUID SMBIOS, serie del volumen de Windows),
// en base32 Crockford (24 caracteres) + 1 caracter de control. Un equipo coincide con la licencia
// si coinciden al menos 2 de sus 3 huellas (tolera cambiar placa base O reinstalar Windows O
// formatear el disco, pero no dos de ellas a la vez).

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace txlic
{

// ---------------------------------------------------------------- productos de la suite
struct Product { const char* code; const char* name; };

// Codigos FIJOS. No cambiar nunca un codigo existente; los nuevos se anaden al final.
inline constexpr Product kProducts[] = {
    { "strip",   "Channel Strip" },
    { "fx",      "FX" },
    { "trigger", "Trigger" },
    { "pitch",   "Pitch" },
    { "denoise", "DeNoise" },
    { "ducker",  "Ducker" },
    { "smooth",  "Smooth" },
    { "entrega", "Medidor de entrega" },
    { "connect", "Connect" },
    { "midi",    "MIDI" },
    // 14 dic 2026: modulos sueltos del Channel Strip y ediciones Pro (sin la capa didactica)
    { "modulos",     "Módulos Strip" },
    { "strip-pro",   "Strip Pro" },
    { "fx-pro",      "FX Pro" },
    { "trigger-pro", "Trigger Pro" },
    { "pitch-pro",   "Pitch Pro" },
    { "denoise-pro", "DeNoise Pro" },
    { "ducker-pro",  "Ducker Pro" },
    { "smooth-pro",  "Smooth Pro" },
    { "entrega-pro", "Entrega Pro" },
    { "modulos-pro", "Módulos Pro" },
    // 23 dic 2026: ecualizador grafico de 32 bandas
    { "geq",         "EQ Gráfica" },
    { "geq-pro",     "EQ Gráfica Pro" },
    // 23 dic 2026: copiar la curva de una referencia, y masterizar
    { "cloner",      "EQ Cloner" },
    { "cloner-pro",  "EQ Cloner Pro" },
    { "master",      "Masterizador" },
    { "master-pro",  "Masterizador Pro" },
};
const char* productName (std::string_view code);   // nullptr si el codigo no existe
bool isKnownProduct (std::string_view code);

// ---------------------------------------------------------------- equipo
struct Machine
{
    std::array<uint64_t, 3> part {};   // 40 bits cada una; 0 = huella no disponible
    int available() const;
    bool operator== (const Machine& o) const { return part == o.part; }   // C++17 (Connect)
    bool operator!= (const Machine& o) const { return part != o.part; }
};

Machine currentMachine();                                    // equipo actual (Windows real; Linux para pruebas)
Machine machineFromComponents (const std::string c[3]);      // hash de 3 textos (vacio = no disponible)
std::string formatMachineId (const Machine&);                // "TX-XXXX-XXXX-XXXX-XXXX-XXXX-XXXX-C"
bool parseMachineId (std::string_view text, Machine& out, std::string* error = nullptr);   // tolera minusculas, espacios, O/0, I/L/1
bool machinesMatch (const Machine& licensed, const Machine& here);                       // >= 2 de 3 (o todas las disponibles si hay menos)

// ---------------------------------------------------------------- fechas (dias desde 1970-01-01)
int todayLocal();
int parseDate (std::string_view ymd);        // -1 si no es AAAA-MM-DD valida
std::string formatDate (int days);           // "AAAA-MM-DD"
std::string formatDateEs (int days);         // "DD/MM/AAAA"
int addMonths (int days, int months);        // fin de mes ajustado (31 ene + 1 mes = 28/29 feb)

// ---------------------------------------------------------------- licencia
inline constexpr int kNever = 0x7fffffff;

// Tipos de licencia. Informan (titulo y pie de los plugins, registro): lo que abre cada una sale de sus productos.
//   edu       gratuita y perpetua, hasta 2 equipos, solo ediciones EDU
//   pro       la de pago
//   cortesia  funciona como la Pro, a nombre del destinatario
//   lote      codigos EDU para un centro: uno por puesto, sin atarlos a un equipo
inline constexpr const char* kTypes[] = { "edu", "pro", "cortesia", "lote" };
inline constexpr int kMaxEduMachines = 2;
const char* typeName (std::string_view type);        // "EDU", "Pro", "Cortesía", "EDU (centro)"; "" si no se conoce
bool isProProduct (std::string_view code);           // los que acaban en -pro, y Connect
std::vector<std::string> productsForType (std::string_view type);   // los que ofrece la app para ese tipo

struct Licence
{
    std::string keyId;                  // 16 hex
    std::string serial;
    std::string holder;                 // UTF-8
    std::string type;                   // vacio en las licencias antiguas
    int issued = 0;
    int expires = kNever;
    std::vector<std::string> products;  // {"*"} = toda la suite (actual y futura)
    std::vector<Machine> machines;      // vacio + anyMachine = cualquier equipo
    bool anyMachine = false;

    bool coversProduct (std::string_view code) const;
    bool coversMachine (const Machine& m) const;
};

std::string serializePayload (const Licence&);
bool parsePayload (std::string_view payload, Licence& out);

std::string keyIdOf (const uint8_t publicKey[32]);

enum class Status
{
    None,          // no hay licencia
    Valid,
    Expired,
    OtherMachine,
    OtherProduct,
    OtherKey,      // firmada con otra clave (otra emision o clave antigua)
    Corrupt,       // texto roto o manipulado
    NoKey          // este binario no lleva clave publica (compilacion de desarrollo)
};

struct Check
{
    Status status = Status::None;
    Licence licence;
    int daysLeft = -1;   // -1 = perpetua
    bool ok() const { return status == Status::Valid; }
};

// Extrae los tokens TXL2 de un texto cualquiera (correo, archivo .txlic, portapapeles).
// Tolera saltos de linea y espacios dentro del token (correos que cortan lineas largas).
std::vector<std::string> extractTokens (std::string_view text);

// Verificacion pura (sin E/S): la usan el plugin y las pruebas.
Check verify (std::string_view token, const uint8_t publicKey[32], std::string_view product,
              const Machine& here, int today);

// Solo firma, formato y caducidad (sin producto ni equipo): "Comprobar licencia" de la app.
Check inspect (std::string_view token, const uint8_t publicKey[32], int today);

// Mejor resultado de entre todos los tokens del texto para este producto/equipo.
Check verifyBest (std::string_view text, const uint8_t publicKey[32], std::string_view product,
                  const Machine& here, int today);

std::string statusText (const Check&);   // linea corta en espanol (UTF-8) para la interfaz

// ---------------------------------------------------------------- almacen por usuario
// %APPDATA%\TxSound\licencias.txt (y, solo lectura, %PROGRAMDATA%\TxSound\licencias.txt).
// Una licencia por linea; lo comparten todos los plugins y todas sus instancias.
struct Store
{
    std::string userFile;      // UTF-8
    std::string machineFile;   // UTF-8, puede estar vacio
    static Store systemDefault();

    std::string readAll() const;           // contenido de los dos archivos
    int64_t stamp() const;                 // cambia cuando cambia cualquiera de los dos (para refrescar barato)
    // Verifica y guarda (conserva las demas licencias, sin duplicar por numero de serie).
    bool install (std::string_view text, const uint8_t publicKey[32], std::string_view product,
                  const Machine& here, int today, Check& result, std::string& errorUtf8) const;
};

// Utilidades
std::string b64urlEncode (const uint8_t* data, size_t n);
bool b64urlDecode (std::string_view in, std::vector<uint8_t>& out);
std::string toHex (const uint8_t* p, size_t n);
bool fromHex (std::string_view hex, std::vector<uint8_t>& out);

} // namespace txlic
