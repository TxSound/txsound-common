// TxSound Licencias v2 — emision. Ver TxIssuer.h.
#include "TxIssuer.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>

extern "C" {
#include "monocypher.h"
#include "monocypher-ed25519.h"
}

#ifdef _WIN32
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
 #include <bcrypt.h>
#else
 #include <fstream>
#endif

namespace txlic
{

void SecretKey::wipe()
{
    crypto_wipe (seed, sizeof (seed));
    crypto_wipe (secret, sizeof (secret));
    valid = false;
}

bool randomBytes (uint8_t* out, size_t n)
{
   #ifdef _WIN32
    return BCryptGenRandom (nullptr, out, (ULONG) n, BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
   #else
    std::ifstream f ("/dev/urandom", std::ios::binary);
    f.read ((char*) out, (std::streamsize) n);
    return (bool) f;
   #endif
}

void keyFromSeed (const uint8_t seed[32], SecretKey& out)
{
    std::memcpy (out.seed, seed, 32);
    uint8_t tmp[32];
    std::memcpy (tmp, seed, 32);   // crypto_ed25519_key_pair borra la semilla que recibe
    crypto_ed25519_key_pair (out.secret, out.pub, tmp);
    out.valid = true;
}

bool generateKey (SecretKey& out)
{
    uint8_t seed[32];
    if (! randomBytes (seed, 32)) return false;
    keyFromSeed (seed, out);
    crypto_wipe (seed, 32);
    return true;
}

static const char kSignPrefix[] = "TxSound licence v2\n";

std::vector<uint8_t> signText (const std::string& text, const SecretKey& key)
{
    std::vector<uint8_t> sig (64);
    crypto_ed25519_sign (sig.data(), key.secret, (const uint8_t*) text.data(), text.size());
    return sig;
}

std::string signLicence (Licence l, const SecretKey& key)
{
    l.keyId = keyIdOf (key.pub);
    if (l.perSession) l.slip = signText (slipText (l), key);
    const std::string payload = serializePayload (l);
    std::string msg = std::string (kSignPrefix) + payload;
    uint8_t sig[64];
    crypto_ed25519_sign (sig, key.secret, (const uint8_t*) msg.data(), msg.size());
    return "TXL2." + b64urlEncode ((const uint8_t*) payload.data(), payload.size()) + "." + b64urlEncode (sig, 64);
}

std::string newSerial (int today)
{
    uint8_t r[2] = {};
    randomBytes (r, 2);
    std::string d = formatDate (today);
    d.erase (std::remove (d.begin(), d.end(), '-'), d.end());
    std::string h = toHex (r, 2);
    for (auto& c : h) c = (char) std::toupper ((unsigned char) c);
    return "TXS-" + d + "-" + h;
}

// ---------------------------------------------------------------- archivo .txkey
static const char kHeader[] = "TxSound clave privada (cifrada) v2";

static void deriveKey (uint8_t key[32], std::string_view password, const uint8_t salt[16], KdfParams p, bool& ok)
{
    ok = false;
    void* work = std::malloc ((size_t) p.blocks * 1024);
    if (! work) return;
    crypto_argon2_config cfg { CRYPTO_ARGON2_ID, p.blocks, p.passes, 1 };
    crypto_argon2_inputs in { (const uint8_t*) password.data(), salt, (uint32_t) password.size(), 16 };
    crypto_argon2 (key, 32, work, cfg, in, crypto_argon2_no_extras);
    crypto_wipe (work, (size_t) p.blocks * 1024);
    std::free (work);
    ok = true;
}

static std::string adFor (const uint8_t pub[32]) { return "TxSound key v2|" + toHex (pub, 32); }

std::string encryptKeyFile (const SecretKey& k, std::string_view password, KdfParams p)
{
    uint8_t salt[16], nonce[24], key[32], mac[16], ct[32];
    if (! randomBytes (salt, 16) || ! randomBytes (nonce, 24)) return {};
    bool ok;
    deriveKey (key, password, salt, p, ok);
    if (! ok) return {};
    const std::string ad = adFor (k.pub);
    crypto_aead_lock (ct, mac, key, nonce, (const uint8_t*) ad.data(), ad.size(), k.seed, 32);
    crypto_wipe (key, 32);

    uint8_t blob[48];
    std::memcpy (blob, mac, 16);
    std::memcpy (blob + 16, ct, 32);
    std::ostringstream s;
    s << kHeader << "\n"
      << "# Ed25519 - Argon2id + XChaCha20-Poly1305. Sin la contrasena no sirve de nada.\n"
      << "# Guarda copias en Drive y en un USB; la contrasena, aparte.\n"
      << "pub=" << toHex (k.pub, 32) << "\n"
      << "kid=" << keyIdOf (k.pub) << "\n"
      << "kdf=argon2id," << p.blocks << "," << p.passes << ",1\n"
      << "salt=" << b64urlEncode (salt, 16) << "\n"
      << "nonce=" << b64urlEncode (nonce, 24) << "\n"
      << "data=" << b64urlEncode (blob, 48) << "\n";
    return s.str();
}

struct Parsed { std::vector<uint8_t> pub, salt, nonce, data; KdfParams p; };

static bool parseKeyFile (std::string_view text, Parsed& out)
{
    if (text.find (kHeader) == std::string_view::npos) return false;
    std::istringstream ss { std::string (text) };
    std::string line;
    bool kdf = false;
    while (std::getline (ss, line))
    {
        if (! line.empty() && line.back() == '\r') line.pop_back();
        const auto eq = line.find ('=');
        if (line.empty() || line[0] == '#' || eq == std::string::npos) continue;
        const std::string k = line.substr (0, eq), v = line.substr (eq + 1);
        if (k == "pub") fromHex (v, out.pub);
        else if (k == "salt") b64urlDecode (v, out.salt);
        else if (k == "nonce") b64urlDecode (v, out.nonce);
        else if (k == "data") b64urlDecode (v, out.data);
        else if (k == "kdf")
        {
            unsigned b = 0, t = 0, l = 0;
            if (std::sscanf (v.c_str(), "argon2id,%u,%u,%u", &b, &t, &l) == 3 && b >= 8 && b <= (1u << 22) && t >= 1 && t <= 64 && l == 1)
            { out.p.blocks = b; out.p.passes = t; kdf = true; }
        }
    }
    return kdf && out.pub.size() == 32 && out.salt.size() == 16 && out.nonce.size() == 24 && out.data.size() == 48;
}

bool keyFilePublic (std::string_view text, uint8_t pub[32])
{
    Parsed p;
    if (! parseKeyFile (text, p)) return false;
    std::memcpy (pub, p.pub.data(), 32);
    return true;
}

KeyFileResult decryptKeyFile (std::string_view text, std::string_view password, SecretKey& out)
{
    Parsed p;
    if (! parseKeyFile (text, p)) return KeyFileResult::BadFormat;
    uint8_t key[32], seed[32];
    bool ok;
    deriveKey (key, password, p.salt.data(), p.p, ok);
    if (! ok) return KeyFileResult::BadFormat;
    const std::string ad = adFor (p.pub.data());
    const int r = crypto_aead_unlock (seed, p.data.data(), key, p.nonce.data(), (const uint8_t*) ad.data(), ad.size(),
                                      p.data.data() + 16, 32);
    crypto_wipe (key, 32);
    if (r != 0) return KeyFileResult::WrongPassword;
    keyFromSeed (seed, out);
    crypto_wipe (seed, 32);
    if (std::memcmp (out.pub, p.pub.data(), 32) != 0) { out.wipe(); return KeyFileResult::BadFormat; }
    return KeyFileResult::Ok;
}

} // namespace txlic
