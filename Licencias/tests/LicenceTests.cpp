// Pruebas de extremo a extremo de TxSound Licencias v2.
// Generan su PROPIO par de claves (nunca la clave real), firman con el codigo de la app
// (TxIssuer) y verifican con el MISMO codigo que compilan los plugins (TxLicence).
#include "TxIssuer.h"
#include "TxLicence.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

extern "C" {
#include "monocypher-ed25519.h"
}

using namespace txlic;

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (! (cond)) { ++failures; std::printf ("FALLO %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_STATUS(c, s) do { ++checks; if ((c).status != (s)) { ++failures; std::printf ("FALLO %s:%d  estado %d, esperado %d (%s)\n", __FILE__, __LINE__, (int) (c).status, (int) (s), #s); } } while (0)

static Machine machine (const char* a, const char* b, const char* c)
{
    const std::string comp[3] = { a, b, c };
    return machineFromComponents (comp);
}

static void testEd25519Vector()
{
    // RFC 8032, 7.1, TEST 1: comprueba que Monocypher compila bien en este compilador
    std::vector<uint8_t> seed, pub, sig;
    fromHex ("9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60", seed);
    fromHex ("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", pub);
    fromHex ("e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b", sig);
    SecretKey k;
    keyFromSeed (seed.data(), k);
    CHECK (std::memcmp (k.pub, pub.data(), 32) == 0);
    uint8_t out[64];
    crypto_ed25519_sign (out, k.secret, nullptr, 0);
    CHECK (std::memcmp (out, sig.data(), 64) == 0);
}

static void testTypes()
{
    SecretKey k; generateKey (k);
    const Machine here = machine ("a", "b", "c");
    Licence l;
    l.serial = "S"; l.holder = "Centro \xC3\xB1"; l.issued = todayLocal(); l.anyMachine = true;
    for (const char* t : kTypes)
    {
        l.type = t;
        l.products = productsForType (t);
        CHECK (! l.products.empty());
        const auto c = verify (signLicence (l, k), k.pub, l.products[0], here, todayLocal());
        CHECK_STATUS (c, Status::Valid);
        CHECK (c.licence.type == t);
        CHECK (statusText (c).find (typeName (t)) != std::string::npos);
    }
    // Las EDU no abren ninguna Pro ni Connect; Pro y Cortesia abren lo mismo
    for (const char* t : { "edu", "lote" })
    {
        l.type = t; l.products = productsForType (t);
        const auto tok = signLicence (l, k);
        CHECK_STATUS (verify (tok, k.pub, "ducker", here, todayLocal()), Status::Valid);
        CHECK_STATUS (verify (tok, k.pub, "ducker-pro", here, todayLocal()), Status::OtherProduct);
        CHECK_STATUS (verify (tok, k.pub, "connect", here, todayLocal()), Status::OtherProduct);
    }
    CHECK (productsForType ("pro") == productsForType ("cortesia"));
    CHECK (isProProduct ("connect") && isProProduct ("fx-pro") && ! isProProduct ("fx"));

    // Una licencia anterior, sin tipo, sigue valiendo y se lee igual
    l.type.clear(); l.products = { "*" };
    const auto old = verify (signLicence (l, k), k.pub, "fx-pro", here, todayLocal());
    CHECK_STATUS (old, Status::Valid);
    CHECK (old.licence.type.empty() && statusText (old).rfind ("Licencia: ", 0) == 0);
}

static void testMachineId()
{
    const Machine m = machine ("guid-madrid", "uuid-placa-madrid", "1A2B3C4D");
    const std::string id = formatMachineId (m);
    CHECK (id.size() == 2 + 6 * 5 + 2);   // TX + 6 x "-XXXX" + "-C"
    CHECK (id.rfind ("TX-", 0) == 0);

    Machine back;
    CHECK (parseMachineId (id, back));
    CHECK (back == m);

    // tolerancia al copiar: minusculas, espacios, sin guiones, O por 0
    std::string sloppy;
    for (char c : id) if (c != '-') sloppy += (char) std::tolower ((unsigned char) c);
    sloppy.insert (6, "  ");
    CHECK (parseMachineId (sloppy, back) && back == m);

    // un caracter mal tecleado lo detecta el caracter de control
    std::string typo = id;
    typo[5] = typo[5] == 'A' ? 'B' : 'A';
    std::string err;
    CHECK (! parseMachineId (typo, back, &err));
    CHECK (! err.empty());
    CHECK (! parseMachineId ("TX-1234", back));

    // equipo actual: estable entre llamadas y con al menos 2 huellas en Windows
    const Machine here1 = currentMachine(), here2 = currentMachine();
    CHECK (here1 == here2);
   #ifdef _WIN32
    CHECK (here1.available() >= 2);
    std::printf ("ID de este equipo de CI: %s (%d huellas)\n", formatMachineId (here1).c_str(), here1.available());
   #endif
}

static void testDates()
{
    const int d = parseDate ("2026-01-31");
    CHECK (d > 0);
    CHECK (formatDate (addMonths (d, 1)) == "2026-02-28");
    CHECK (formatDate (addMonths (parseDate ("2027-12-10"), 24)) == "2029-12-10");
    CHECK (formatDate (addMonths (parseDate ("2028-01-31"), 1)) == "2028-02-29");
    CHECK (parseDate ("2026-02-30") == -1);
    CHECK (parseDate ("26-02-01") == -1);
    CHECK (formatDateEs (parseDate ("2026-12-10")) == "10/12/2026");
}

static void testLicences()
{
    SecretKey key, otherKey;
    CHECK (generateKey (key) && key.valid);
    CHECK (generateKey (otherKey));
    CHECK (std::memcmp (key.pub, otherKey.pub, 32) != 0);

    const Machine madrid = machine ("guid-madrid", "uuid-madrid", "AAAA0001");
    const Machine ramales = machine ("guid-ramales", "uuid-ramales", "BBBB0002");
    const Machine portatil = machine ("guid-portatil", "uuid-portatil", "CCCC0003");
    const int today = parseDate ("2026-12-10");

    Licence l;
    l.serial = newSerial (today);
    l.holder = "José María Álvarez (TxSound)";
    l.issued = today;
    l.expires = addMonths (today, 12);
    l.products = { "strip", "fx" };
    l.machines = { madrid, ramales };

    const std::string tok = signLicence (l, key);
    CHECK (tok.rfind ("TXL2.", 0) == 0);

    // valida en los dos equipos, para los dos productos, con el titular UTF-8 intacto
    auto c = verify (tok, key.pub, "strip", madrid, today);
    CHECK_STATUS (c, Status::Valid);
    CHECK (c.licence.holder == l.holder);
    CHECK (c.daysLeft == 365);
    CHECK_STATUS (verify (tok, key.pub, "fx", ramales, today), Status::Valid);

    // otro equipo / otro producto
    CHECK_STATUS (verify (tok, key.pub, "strip", portatil, today), Status::OtherMachine);
    CHECK_STATUS (verify (tok, key.pub, "pitch", madrid, today), Status::OtherProduct);

    // ediciones Pro y modulos sueltos (14 dic 2026): codigos propios; la edicion educativa no abre la Pro
    // ni al reves, y los sueltos no se abren con "strip"
    for (const char* code : { "modulos", "modulos-pro", "strip-pro", "fx-pro", "trigger-pro", "pitch-pro",
                              "denoise-pro", "ducker-pro", "smooth-pro", "entrega-pro" })
        CHECK (isKnownProduct (code));
    CHECK_STATUS (verify (tok, key.pub, "strip-pro", madrid, today), Status::OtherProduct);
    CHECK_STATUS (verify (tok, key.pub, "modulos", madrid, today), Status::OtherProduct);
    {
        Licence pro = l; pro.serial = "PRO"; pro.products = { "strip-pro", "modulos-pro" };
        const auto t = signLicence (pro, key);
        CHECK_STATUS (verify (t, key.pub, "strip-pro", madrid, today), Status::Valid);
        CHECK_STATUS (verify (t, key.pub, "modulos-pro", madrid, today), Status::Valid);
        CHECK_STATUS (verify (t, key.pub, "strip", madrid, today), Status::OtherProduct);
        CHECK_STATUS (verify (t, key.pub, "modulos", madrid, today), Status::OtherProduct);
    }

    // tolerancia: 2 de 3 huellas (reinstalar Windows cambia MachineGuid y nada mas)
    CHECK_STATUS (verify (tok, key.pub, "strip", machine ("guid-NUEVO", "uuid-madrid", "AAAA0001"), today), Status::Valid);
    CHECK_STATUS (verify (tok, key.pub, "strip", machine ("guid-madrid", "uuid-NUEVA", "AAAA0001"), today), Status::Valid);
    // pero no 1 de 3
    CHECK_STATUS (verify (tok, key.pub, "strip", machine ("guid-NUEVO", "uuid-NUEVA", "AAAA0001"), today), Status::OtherMachine);
    // equipo sin UUID SMBIOS (maquina virtual): con 2 huellas disponibles deben coincidir las 2
    {
        Licence v = l; v.machines = { machine ("g-vm", "", "VOL1") };
        const auto t = signLicence (v, key);
        CHECK_STATUS (verify (t, key.pub, "strip", machine ("g-vm", "", "VOL1"), today), Status::Valid);
        CHECK_STATUS (verify (t, key.pub, "strip", machine ("g-vm", "", "VOL2"), today), Status::OtherMachine);
    }

    // caducidad: ultimo dia valido, dia siguiente caducada
    CHECK_STATUS (verify (tok, key.pub, "strip", madrid, l.expires), Status::Valid);
    CHECK (verify (tok, key.pub, "strip", madrid, l.expires).daysLeft == 0);
    CHECK_STATUS (verify (tok, key.pub, "strip", madrid, l.expires + 1), Status::Expired);

    // perpetua y para todos los productos y cualquier equipo
    {
        Licence p = l; p.expires = kNever; p.products = { "*" }; p.machines = {}; p.anyMachine = true;
        const auto t = signLicence (p, key);
        const auto r = verify (t, key.pub, "midi", portatil, today + 10000);
        CHECK_STATUS (r, Status::Valid);
        CHECK (r.daysLeft == -1);
        CHECK_STATUS (verify (t, key.pub, "strip-pro", portatil, today), Status::Valid);   // "*" abre tambien las Pro
        CHECK_STATUS (verify (t, key.pub, "modulos-pro", portatil, today), Status::Valid);
    }

    // "Comprobar" de la app: solo firma y caducidad, sin producto ni equipo
    CHECK_STATUS (inspect (tok, key.pub, today), Status::Valid);
    CHECK_STATUS (inspect (tok, key.pub, l.expires + 1), Status::Expired);
    CHECK_STATUS (inspect (signLicence (l, otherKey), key.pub, today), Status::OtherKey);

    // firmada con otra clave
    CHECK_STATUS (verify (signLicence (l, otherKey), key.pub, "strip", madrid, today), Status::OtherKey);

    // manipulada: cualquier byte del payload cambiado, o kid falsificado
    {
        const auto dot = tok.find ('.', 5);
        int bad = 0, n = 0;
        for (size_t i = 5; i < dot; i += 7, ++n)
        {
            std::string t = tok;
            t[i] = t[i] == 'A' ? 'B' : 'A';
            const auto s = verify (t, key.pub, "strip", madrid, today).status;
            bad += s == Status::Corrupt || s == Status::OtherKey;
        }
        CHECK (bad == n);

        // payload reescrito por un atacante con kid correcto pero sin la clave privada
        Licence forged = l; forged.expires = kNever; forged.products = { "*" };
        forged.keyId = keyIdOf (key.pub);
        const std::string p = serializePayload (forged);
        std::string t = "TXL2." + b64urlEncode ((const uint8_t*) p.data(), p.size()) + tok.substr (dot);
        CHECK_STATUS (verify (t, key.pub, "strip", madrid, today), Status::Corrupt);

        // firma manipulada / truncada
        std::string s = tok; s.back() = s.back() == 'A' ? 'Q' : 'A';
        CHECK_STATUS (verify (s, key.pub, "strip", madrid, today), Status::Corrupt);
        CHECK_STATUS (verify (tok.substr (0, tok.size() - 10), key.pub, "strip", madrid, today), Status::Corrupt);
    }

    // pegada desde un correo: texto alrededor y lineas cortadas cada 60 caracteres, con citas '>'
    {
        std::string mail = "Hola,\r\naquí tienes tu licencia:\r\n\r\n";
        for (size_t i = 0; i < tok.size(); i += 60) mail += "> " + tok.substr (i, 60) + "\r\n";
        mail += "\r\nUn saludo.\r\n";
        CHECK_STATUS (verifyBest (mail, key.pub, "strip", madrid, today), Status::Valid);
    }

    // sin clave publica incrustada (compilacion de desarrollo)
    {
        const uint8_t zero[32] = {};
        CHECK_STATUS (verify (tok, zero, "strip", madrid, today), Status::NoKey);
        CHECK_STATUS (verifyBest ("", zero, "strip", madrid, today), Status::NoKey);
    }

    // texto vacio / basura
    CHECK_STATUS (verifyBest ("", key.pub, "strip", madrid, today), Status::None);
    CHECK_STATUS (verifyBest ("TXL2.QUJD.zzz", key.pub, "strip", madrid, today), Status::Corrupt);

    // varias licencias en el mismo texto: gana la valida de mayor duracion
    {
        Licence a = l; a.serial = "A"; a.expires = addMonths (today, 6);
        Licence b = l; b.serial = "B"; b.expires = addMonths (today, 24);
        Licence x = l; x.serial = "X"; x.products = { "pitch" };
        const std::string all = signLicence (x, key) + "\n" + signLicence (a, key) + "\n" + signLicence (b, key);
        const auto r = verifyBest (all, key.pub, "strip", madrid, today);
        CHECK_STATUS (r, Status::Valid);
        CHECK (r.licence.serial == "B");
    }

    // almacen compartido por usuario
    {
        namespace fs = std::filesystem;
        const fs::path dir = fs::temp_directory_path() / ("txlic-test-" + std::to_string (std::rand()));
        fs::create_directories (dir);
        Store s; s.userFile = (dir / "licencias.txt").string();
        Check r; std::string err;

        CHECK (! s.install ("nada", key.pub, "strip", madrid, today, r, err));
        CHECK (! err.empty());
        CHECK (! s.install (signLicence (l, otherKey), key.pub, "strip", madrid, today, r, err));

        const int64_t st0 = s.stamp();
        CHECK (s.install (tok, key.pub, "strip", madrid, today, r, err));
        CHECK (s.stamp() != st0);
        CHECK_STATUS (verifyBest (s.readAll(), key.pub, "strip", madrid, today), Status::Valid);
        CHECK_STATUS (verifyBest (s.readAll(), key.pub, "fx", madrid, today), Status::Valid);

        // otra licencia (otro producto) se anade sin borrar la primera; reinstalar no duplica
        Licence d = l; d.serial = "OTRA"; d.products = { "denoise" };
        CHECK (s.install (signLicence (d, key), key.pub, "denoise", madrid, today, r, err));
        CHECK (s.install (tok, key.pub, "strip", madrid, today, r, err));
        CHECK (extractTokens (s.readAll()).size() == 2);
        CHECK_STATUS (verifyBest (s.readAll(), key.pub, "denoise", madrid, today), Status::Valid);
        CHECK_STATUS (verifyBest (s.readAll(), key.pub, "strip", madrid, today), Status::Valid);
        fs::remove_all (dir);
    }
}

static void testKeyFile()
{
    SecretKey key;
    generateKey (key);
    const KdfParams fast { 256, 2 };   // mas rapido en las pruebas; la app usa 64 MiB
    const std::string file = encryptKeyFile (key, "contraseña larga de prueba", fast);
    CHECK (! file.empty());
    CHECK (file.find (toHex (key.seed, 32)) == std::string::npos);   // la semilla nunca en claro

    uint8_t pub[32];
    CHECK (keyFilePublic (file, pub) && std::memcmp (pub, key.pub, 32) == 0);

    SecretKey back;
    CHECK (decryptKeyFile (file, "contraseña larga de prueba", back) == KeyFileResult::Ok);
    CHECK (std::memcmp (back.pub, key.pub, 32) == 0 && std::memcmp (back.secret, key.secret, 64) == 0);
    CHECK (decryptKeyFile (file, "otra", back) == KeyFileResult::WrongPassword);
    CHECK (decryptKeyFile ("basura", "x", back) == KeyFileResult::BadFormat);

    // cambiar la clave publica declarada (para enganar a la comprobacion) invalida el archivo
    std::string evil = file;
    const auto at = evil.find ("pub=") + 4;
    evil[at] = evil[at] == '0' ? '1' : '0';
    CHECK (decryptKeyFile (evil, "contraseña larga de prueba", back) != KeyFileResult::Ok);

    // con los parametros reales (64 MiB) tambien funciona
    const std::string real = encryptKeyFile (key, "pw-real-0123456789");
    CHECK (real.find ("kdf=argon2id,65536,3,1") != std::string::npos);
    CHECK (decryptKeyFile (real, "pw-real-0123456789", back) == KeyFileResult::Ok);

    // una licencia firmada con la clave recuperada verifica con la publica original
    Licence l; l.serial = "K"; l.holder = "x"; l.issued = todayLocal(); l.products = { "*" }; l.anyMachine = true;
    CHECK_STATUS (verify (signLicence (l, back), key.pub, "strip", Machine {}, todayLocal()), Status::Valid);
}

int main()
{
    testEd25519Vector();
    testTypes();
    testMachineId();
    testDates();
    testLicences();
    testKeyFile();
    std::printf ("%d comprobaciones, %d fallos\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
