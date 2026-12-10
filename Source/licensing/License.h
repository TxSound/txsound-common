#pragma once

#include <juce_core/juce_core.h>
#include <juce_cryptography/juce_cryptography.h>

namespace tx::lic
{

/**
    Licencias TxSound (sin servidor).

    - Cada equipo tiene un codigo (16 caracteres, derivado del identificador unico de Windows).
    - El archivo de licencia (.txlic) es texto con los datos y una firma RSA-2048 sobre su SHA-256.
      Solo la clave privada de TxSound puede firmar; el plugin lleva la clave publica y verifica.
    - Una licencia admite hasta 2 codigos de equipo.
    - El mismo esquema sirve para todos los productos TxSound (campo 'producto').
*/
constexpr const char* header = "TXSOUND-LICENCIA-1";
constexpr int maxMachines = 2;

struct Info
{
    bool valid = false;
    juce::String error;
    juce::String product, name, email, type, issued;
    juce::String expires;   // AAAA-MM-DD; vacio = perpetua (la linea 'caduca' solo se firma si existe)
    juce::StringArray machines;
};

/** Codigo de este equipo, p. ej. "K7QF-2M9X-ADW3-R8TZ". */
juce::String machineCode();

/** Texto que se firma (todas las lineas salvo la firma). */
juce::String canonicalBody (const Info& info);

/** Crea el archivo de licencia firmado (lo usa la herramienta de licencias). */
juce::String sign (const Info& info, const juce::RSAKey& privateKey);

/** Lee y verifica un archivo de licencia para un producto y un codigo de equipo. */
Info verify (const juce::String& text, const juce::String& publicKey, const juce::String& product, const juce::String& thisMachine);

/** Genera un par de claves (texto). */
void generateKeys (juce::String& publicKey, juce::String& privateKey);

/**
    Estado de la licencia de un producto en este equipo. Se comparte entre todas las instancias:
    cada plugin define su clase con el producto y la carpeta y la usa con SharedResourcePointer,

        struct TriggerLicence : tx::lic::Manager { TriggerLicence() : Manager ("trigger", "Trigger") {} };

    Archivo: %APPDATA%\TxSound\<carpeta>\licencia.txlic
*/
class Manager
{
public:
    Manager (const char* productId, const char* folderName);
    virtual ~Manager() = default;

    bool isLicensed() const          { return ! enforcing || info.valid; }
    bool isEnforcing() const         { return enforcing; }   // false si el binario no lleva clave publica
    const Info& getInfo() const      { return info; }
    juce::String getMachineCode() const { return code; }

    /** Instala una licencia (texto del .txlic). Devuelve el resultado de la verificacion. */
    Info install (const juce::String& text);

    juce::File licenceFile() const;
    const juce::String& getProductId() const { return productId; }

private:
    juce::String productId, folder;
    juce::String code;
    Info info;
    bool enforcing = false;
};

} // namespace tx::lic
