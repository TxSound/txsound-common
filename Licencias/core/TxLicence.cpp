// TxSound Licencias v2 — nucleo comun. Ver TxLicence.h.
// Este archivo se compila con /utf-8 en MSVC: los literales con acentos son UTF-8.
#include "TxLicence.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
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
 #include <shlobj.h>
 #include <knownfolders.h>
#else
 #include <sys/stat.h>
 #include <unistd.h>
#endif

static_assert (sizeof ("ñ") == 3, "Compila con /utf-8: los literales deben ser UTF-8");

namespace txlic
{

// ================================================================ productos
const char* productName (std::string_view code)
{
    for (auto& p : kProducts)
        if (code == p.code) return p.name;
    return nullptr;
}

bool isKnownProduct (std::string_view code) { return productName (code) != nullptr; }

// ================================================================ utilidades
static const char* kB64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

std::string b64urlEncode (const uint8_t* d, size_t n)
{
    std::string s;
    uint32_t acc = 0; int bits = 0;
    for (size_t i = 0; i < n; ++i)
    {
        acc = (acc << 8) | d[i]; bits += 8;
        while (bits >= 6) { bits -= 6; s += kB64[(acc >> bits) & 63]; }
    }
    if (bits > 0) s += kB64[(acc << (6 - bits)) & 63];
    return s;
}

static int b64Value (char c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '-') return 62;
    if (c == '_') return 63;
    return -1;
}

bool b64urlDecode (std::string_view in, std::vector<uint8_t>& out)
{
    out.clear();
    uint32_t acc = 0; int bits = 0;
    for (char c : in)
    {
        const int v = b64Value (c);
        if (v < 0) return false;
        acc = (acc << 6) | (uint32_t) v; bits += 6;
        if (bits >= 8) { bits -= 8; out.push_back ((uint8_t) ((acc >> bits) & 0xFF)); }
    }
    // los bits sobrantes deben ser cero (rechaza codificaciones no canonicas)
    return bits < 6 && (acc & ((1u << bits) - 1)) == 0;
}

std::string toHex (const uint8_t* p, size_t n)
{
    static const char* d = "0123456789abcdef";
    std::string s;
    for (size_t i = 0; i < n; ++i) { s += d[p[i] >> 4]; s += d[p[i] & 15]; }
    return s;
}

bool fromHex (std::string_view hex, std::vector<uint8_t>& out)
{
    out.clear();
    auto v = [] (char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1; };
    std::string clean;
    for (char c : hex) if (! std::isspace ((unsigned char) c)) clean += c;
    if (clean.size() % 2) return false;
    for (size_t i = 0; i < clean.size(); i += 2)
    {
        const int a = v (clean[i]), b = v (clean[i + 1]);
        if (a < 0 || b < 0) return false;
        out.push_back ((uint8_t) (a * 16 + b));
    }
    return true;
}

static std::string trim (std::string_view s)
{
    size_t a = 0, b = s.size();
    while (a < b && std::isspace ((unsigned char) s[a])) ++a;
    while (b > a && std::isspace ((unsigned char) s[b - 1])) --b;
    return std::string (s.substr (a, b - a));
}

static std::vector<std::string> split (std::string_view s, char sep)
{
    std::vector<std::string> v;
    size_t start = 0;
    for (size_t i = 0; i <= s.size(); ++i)
        if (i == s.size() || s[i] == sep)
        {
            auto t = trim (s.substr (start, i - start));
            if (! t.empty()) v.push_back (t);
            start = i + 1;
        }
    return v;
}

// ================================================================ fechas
static int daysFromCivil (int y, unsigned m, unsigned d)
{
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned) (y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int) doe - 719468;
}

static void civilFromDays (int z, int& y, unsigned& m, unsigned& d)
{
    z += 719468;
    const int era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = (unsigned) (z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y = (int) yoe + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp < 10 ? mp + 3 : mp - 9;
    y += (m <= 2);
}

static unsigned daysInMonth (int y, unsigned m)
{
    static const unsigned dm[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    return (m == 2 && leap) ? 29 : dm[m - 1];
}

int todayLocal()
{
    const time_t t = time (nullptr);
    struct tm lt {};
   #ifdef _WIN32
    localtime_s (&lt, &t);
   #else
    localtime_r (&t, &lt);
   #endif
    return daysFromCivil (lt.tm_year + 1900, (unsigned) lt.tm_mon + 1, (unsigned) lt.tm_mday);
}

int parseDate (std::string_view s)
{
    if (s.size() != 10 || s[4] != '-' || s[7] != '-') return -1;
    for (int i : { 0, 1, 2, 3, 5, 6, 8, 9 }) if (! std::isdigit ((unsigned char) s[(size_t) i])) return -1;
    const int y = std::stoi (std::string (s.substr (0, 4)));
    const unsigned m = (unsigned) std::stoi (std::string (s.substr (5, 2)));
    const unsigned d = (unsigned) std::stoi (std::string (s.substr (8, 2)));
    if (y < 2000 || m < 1 || m > 12 || d < 1 || d > daysInMonth (y, m)) return -1;
    return daysFromCivil (y, m, d);
}

std::string formatDate (int days)
{
    int y; unsigned m, d; civilFromDays (days, y, m, d);
    char b[32]; snprintf (b, sizeof (b), "%04d-%02u-%02u", y, m, d);
    return b;
}

std::string formatDateEs (int days)
{
    int y; unsigned m, d; civilFromDays (days, y, m, d);
    char b[32]; snprintf (b, sizeof (b), "%02u/%02u/%04d", d, m, y);
    return b;
}

int addMonths (int days, int months)
{
    int y; unsigned m, d; civilFromDays (days, y, m, d);
    int total = y * 12 + (int) m - 1 + months;
    const int ny = total / 12; const unsigned nm = (unsigned) (total % 12) + 1;
    return daysFromCivil (ny, nm, std::min (d, daysInMonth (ny, nm)));
}

// ================================================================ equipo
int Machine::available() const
{
    int n = 0;
    for (auto p : part) n += p != 0;
    return n;
}

static uint64_t hash40 (int index, const std::string& value)
{
    const std::string in = "TxSound-HW-v2|" + std::to_string (index) + "|" + value;
    uint8_t h[64];
    crypto_sha512 (h, (const uint8_t*) in.data(), in.size());
    uint64_t v = 0;
    for (int i = 0; i < 5; ++i) v = (v << 8) | h[i];
    return v == 0 ? 1 : v;
}

Machine machineFromComponents (const std::string c[3])
{
    Machine m;
    for (int i = 0; i < 3; ++i)
        m.part[(size_t) i] = trim (c[i]).empty() ? 0 : hash40 (i, trim (c[i]));
    return m;
}

static const char* kB32 = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";   // Crockford

static char checkChar (const std::string& body24)
{
    const std::string in = "TxSound-ID-check|" + body24;
    uint8_t h[64];
    crypto_sha512 (h, (const uint8_t*) in.data(), in.size());
    return kB32[h[0] & 31];
}

std::string formatMachineId (const Machine& m)
{
    // 3 x 40 bits = 120 bits = 24 caracteres base32
    std::string body;
    for (auto p : m.part)
        for (int s = 35; s >= 0; s -= 5)
            body += kB32[(p >> s) & 31];
    std::string out = "TX";
    for (size_t i = 0; i < body.size(); i += 4) out += "-" + body.substr (i, 4);
    out += "-";
    out += checkChar (body);
    return out;
}

bool parseMachineId (std::string_view text, Machine& out, std::string* error)
{
    std::string s;
    for (char c : text)
    {
        if (c == '-' || std::isspace ((unsigned char) c)) continue;
        c = (char) std::toupper ((unsigned char) c);
        if (c == 'O') c = '0';
        if (c == 'I' || c == 'L') c = '1';
        s += c;
    }
    if (s.rfind ("TX", 0) == 0) s = s.substr (2);
    auto fail = [&] (const char* e) { if (error) *error = e; return false; };
    if (s.size() != 25) return fail ("El ID debe tener 25 caracteres después de «TX»");
    for (char c : s) if (! std::strchr (kB32, c)) return fail ("El ID contiene caracteres no válidos");
    const std::string body = s.substr (0, 24);
    if (checkChar (body) != s[24]) return fail ("El ID no es correcto (falla el carácter de control): revísalo o vuelve a copiarlo");
    Machine m;
    for (int i = 0; i < 3; ++i)
    {
        uint64_t v = 0;
        for (int k = 0; k < 8; ++k) v = (v << 5) | (uint64_t) (std::strchr (kB32, body[(size_t) (i * 8 + k)]) - kB32);
        m.part[(size_t) i] = v;
    }
    if (m.available() == 0) return fail ("El ID está vacío");
    out = m;
    return true;
}

bool machinesMatch (const Machine& lic, const Machine& here)
{
    const int need = std::min (2, lic.available());
    if (need == 0) return false;
    int k = 0;
    for (size_t i = 0; i < 3; ++i)
        if (lic.part[i] != 0 && lic.part[i] == here.part[i]) ++k;
    return k >= need;
}

#ifdef _WIN32
static std::string wideToUtf8 (const wchar_t* w)
{
    if (! w) return {};
    const int n = WideCharToMultiByte (CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string s ((size_t) n - 1, '\0');
    WideCharToMultiByte (CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
    return s;
}

static std::wstring utf8ToWide (const std::string& s)
{
    const int n = MultiByteToWideChar (CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (n <= 1) return {};
    std::wstring w ((size_t) n - 1, L'\0');
    MultiByteToWideChar (CP_UTF8, 0, s.c_str(), -1, w.data(), n);
    return w;
}

static std::string machineGuid()
{
    wchar_t buf[256]; DWORD sz = sizeof (buf);
    if (RegGetValueW (HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Cryptography", L"MachineGuid",
                      RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, buf, &sz) != ERROR_SUCCESS)
        return {};
    return wideToUtf8 (buf);
}

static std::string smbiosUuid()
{
    constexpr DWORD kRSMB = 0x52534D42;   // 'RSMB' (sin constante multicaracter: MinGW avisa)
    const UINT sz = GetSystemFirmwareTable (kRSMB, 0, nullptr, 0);
    if (sz < 8) return {};
    std::vector<uint8_t> b (sz);
    if (GetSystemFirmwareTable (kRSMB, 0, b.data(), sz) != sz) return {};
    uint32_t len; std::memcpy (&len, b.data() + 4, 4);
    const uint8_t* p = b.data() + 8;
    const uint8_t* end = p + std::min<size_t> (len, sz - 8);
    while (p + 4 <= end)
    {
        const uint8_t type = p[0], hl = p[1];
        if (hl < 4 || p + hl > end) break;
        if (type == 1 && hl >= 0x18)
        {
            const uint8_t* u = p + 8;
            bool all0 = true, allF = true;
            for (int i = 0; i < 16; ++i) { all0 &= u[i] == 0; allF &= u[i] == 0xFF; }
            if (all0 || allF) return {};
            return toHex (u, 16);
        }
        if (type == 127) break;
        const uint8_t* s = p + hl;   // area de cadenas, termina en doble NUL
        while (s + 1 < end && ! (s[0] == 0 && s[1] == 0)) ++s;
        p = s + 2;
    }
    return {};
}

static std::string systemVolumeSerial()
{
    wchar_t win[MAX_PATH];
    if (! GetWindowsDirectoryW (win, MAX_PATH) || wcslen (win) < 3) return {};
    const wchar_t root[4] = { win[0], L':', L'\\', 0 };
    DWORD serial = 0;
    if (! GetVolumeInformationW (root, nullptr, 0, &serial, nullptr, nullptr, nullptr, 0) || serial == 0) return {};
    char b[16]; snprintf (b, sizeof (b), "%08lX", (unsigned long) serial);
    return b;
}

Machine currentMachine()
{
    const std::string c[3] = { machineGuid(), smbiosUuid(), systemVolumeSerial() };
    return machineFromComponents (c);
}
#else
Machine currentMachine()
{
    std::string c[3];
    std::ifstream f ("/etc/machine-id"); std::getline (f, c[0]);
    char h[256] = {}; gethostname (h, sizeof (h) - 1); c[1] = h;
    c[2] = "";
    return machineFromComponents (c);
}
#endif

// ================================================================ licencia
bool Licence::coversProduct (std::string_view code) const
{
    for (auto& p : products) if (p == code || (p == "*" && code != kLimitedConnect)) return true;
    return false;
}

bool Licence::coversMachine (const Machine& m) const
{
    if (anyMachine) return true;
    for (auto& lm : machines) if (machinesMatch (lm, m)) return true;
    return false;
}

static std::string clean (std::string s)   // un valor no puede romper el formato
{
    for (auto& c : s) if (c == '\n' || c == '\r') c = ' ';
    return trim (s);
}

std::string serializePayload (const Licence& l)
{
    std::string s;
    s += "v=2\n";
    s += "kid=" + l.keyId + "\n";
    s += "id=" + clean (l.serial) + "\n";
    s += "to=" + clean (l.holder) + "\n";
    s += "iss=" + formatDate (l.issued) + "\n";
    s += "exp=" + (l.expires == kNever ? std::string ("never") : formatDate (l.expires)) + "\n";
    std::string p;
    for (auto& x : l.products) p += (p.empty() ? "" : ",") + x;
    s += "prod=" + p + "\n";
    std::string h;
    if (l.anyMachine) h = "*";
    else for (auto& m : l.machines) h += (h.empty() ? "" : ",") + formatMachineId (m);
    s += "hw=" + h + "\n";
    if (l.perSession)
    {
        s += "perm=1\n";
        s += "use=" + clean (l.use) + "\n";
        s += "con=" + clean (l.contact) + "\n";
        s += "inst=" + std::to_string (l.installs) + "\n";
        s += "rev=" + std::to_string (l.revision) + "\n";
        s += "srv=" + clean (l.service) + "\n";
        s += "spk=" + toHex (l.serviceKey.data(), l.serviceKey.size()) + "\n";
        s += "fch=" + b64urlEncode (l.slip.data(), l.slip.size()) + "\n";
    }
    return s;
}

std::string slipText (const Licence& l)
{
    return "TxSound ficha v1\nid=" + clean (l.serial)
         + "\nexp=" + (l.expires == kNever ? std::string ("never") : formatDate (l.expires))
         + "\ninst=" + std::to_string (l.installs)
         + "\nrev=" + std::to_string (l.revision) + "\n";
}

static bool parseCount (std::string_view v, int64_t lo, int64_t hi, int64_t& out)
{
    if (v.empty() || v.size() > 12) return false;
    int64_t n = 0;
    for (char c : v) { if (c < '0' || c > '9') return false; n = n * 10 + (c - '0'); }
    out = n;
    return n >= lo && n <= hi;
}

bool parsePayload (std::string_view payload, Licence& out)
{
    Licence l;
    bool haveV = false, haveKid = false, haveIss = false, haveExp = false, haveProd = false, haveHw = false;
    std::istringstream ss { std::string (payload) };
    std::string line;
    while (std::getline (ss, line))
    {
        if (! line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        const auto eq = line.find ('=');
        if (eq == std::string::npos) return false;
        const std::string k = line.substr (0, eq), v = line.substr (eq + 1);
        if (k == "v") { if (v != "2") return false; haveV = true; }
        else if (k == "kid") { l.keyId = v; haveKid = v.size() == 16; }
        else if (k == "id") l.serial = v;
        else if (k == "to") l.holder = v;
        else if (k == "iss") { l.issued = parseDate (v); haveIss = l.issued >= 0; }
        else if (k == "exp")
        {
            if (v == "never") l.expires = kNever;
            else { l.expires = parseDate (v); if (l.expires < 0) return false; }
            haveExp = true;
        }
        else if (k == "prod") { l.products = split (v, ','); haveProd = ! l.products.empty(); }
        else if (k == "hw")
        {
            if (v == "*") l.anyMachine = true;
            else for (auto& id : split (v, ','))
            {
                Machine m;
                if (! parseMachineId (id, m)) return false;
                l.machines.push_back (m);
            }
            haveHw = l.anyMachine || ! l.machines.empty();
        }
        else if (k == "perm") { if (v != "1") return false; l.perSession = true; }
        else if (k == "use") l.use = v;
        else if (k == "con") l.contact = v;
        else if (k == "inst") { int64_t n = 0; if (! parseCount (v, 1, 1000, n)) return false; l.installs = (int) n; }
        else if (k == "rev") { if (! parseCount (v, 0, 99999999999, l.revision)) return false; }
        else if (k == "srv") l.service = v;
        else if (k == "spk") { if (! fromHex (v, l.serviceKey) || l.serviceKey.size() != 32) return false; }
        else if (k == "fch") { if (! b64urlDecode (v, l.slip) || l.slip.size() != 64) return false; }
        // claves desconocidas: se ignoran (compatibilidad hacia delante dentro de v=2)
    }
    if (! (haveV && haveKid && haveIss && haveExp && haveProd && haveHw)) return false;
    if (l.perSession && (l.service.empty() || l.serviceKey.size() != 32 || l.slip.size() != 64)) return false;
    out = std::move (l);
    return true;
}

std::string keyIdOf (const uint8_t pub[32])
{
    uint8_t h[64];
    crypto_sha512 (h, pub, 32);
    return toHex (h, 8);
}

static const char kSignPrefix[] = "TxSound licence v2\n";

std::vector<std::string> extractTokens (std::string_view text)
{
    std::vector<std::string> out;
    size_t pos = 0;
    while ((pos = text.find ("TXL2.", pos)) != std::string_view::npos)
    {
        size_t i = pos + 5;
        std::string payload, sig;
        // payload: caracteres base64url (se saltan espacios y saltos de linea) hasta el '.'
        bool okDot = false;
        for (; i < text.size(); ++i)
        {
            const char c = text[i];
            if (c == '.') { okDot = true; ++i; break; }
            if (c == ' ' || c == '\r' || c == '\n' || c == '\t' || c == '>') continue;   // '>' = cita de correo
            if (b64Value (c) < 0) break;
            payload += c;
        }
        // firma: exactamente 86 caracteres base64url (64 bytes)
        if (okDot)
            for (; i < text.size() && sig.size() < 86; ++i)
            {
                const char c = text[i];
                if (c == ' ' || c == '\r' || c == '\n' || c == '\t' || c == '>') continue;
                if (b64Value (c) < 0) break;
                sig += c;
            }
        if (okDot && ! payload.empty())
            out.push_back ("TXL2." + payload + "." + sig);
        pos = std::max (i, pos + 5);
    }
    return out;
}

static Check verifyImpl (std::string_view token, const uint8_t pub[32], const std::string_view* product,
                         const Machine* here, int today)
{
    Check c;
    bool keyPresent = false;
    for (int i = 0; i < 32; ++i) keyPresent |= pub[i] != 0;
    if (! keyPresent) { c.status = Status::NoKey; return c; }

    const auto toks = extractTokens (token);
    if (toks.empty()) { c.status = Status::None; return c; }
    const std::string& t = toks.front();

    c.status = Status::Corrupt;
    const auto dot = t.find ('.', 5);
    std::vector<uint8_t> payload, sig;
    if (dot == std::string::npos || ! b64urlDecode (std::string_view (t).substr (5, dot - 5), payload)
        || ! b64urlDecode (std::string_view (t).substr (dot + 1), sig) || sig.size() != 64 || payload.empty())
        return c;

    const std::string text (payload.begin(), payload.end());
    Licence l;
    if (! parsePayload (text, l)) return c;
    if (l.keyId != keyIdOf (pub)) { c.licence = l; c.status = Status::OtherKey; return c; }

    std::vector<uint8_t> msg (kSignPrefix, kSignPrefix + sizeof (kSignPrefix) - 1);
    msg.insert (msg.end(), payload.begin(), payload.end());
    if (crypto_ed25519_check (sig.data(), pub, msg.data(), msg.size()) != 0) return c;

    c.licence = l;
    if (product && ! l.coversProduct (*product)) { c.status = Status::OtherProduct; return c; }
    if (here && ! l.coversMachine (*here))       { c.status = Status::OtherMachine; return c; }
    if (l.expires != kNever)
    {
        c.daysLeft = l.expires - today;
        if (c.daysLeft < 0) { c.daysLeft = 0; c.status = Status::Expired; return c; }
    }
    c.status = Status::Valid;
    return c;
}

Check verify (std::string_view token, const uint8_t pub[32], std::string_view product, const Machine& here, int today)
{
    return verifyImpl (token, pub, &product, &here, today);
}

Check inspect (std::string_view token, const uint8_t pub[32], int today)
{
    return verifyImpl (token, pub, nullptr, nullptr, today);
}

static int rank (Status s)
{
    switch (s)
    {
        case Status::Valid:        return 9;
        case Status::Expired:      return 7;
        case Status::OtherMachine: return 6;
        case Status::OtherProduct: return 4;
        case Status::OtherKey:     return 3;
        case Status::Corrupt:      return 2;
        case Status::NoKey:        return 10;
        default:                   return 0;
    }
}

Check verifyBest (std::string_view text, const uint8_t pub[32], std::string_view product, const Machine& here, int today)
{
    Check best;
    for (auto& t : extractTokens (text))
    {
        Check c = verify (t, pub, product, here, today);
        const bool better = rank (c.status) > rank (best.status)
            || (c.ok() && best.ok() && (c.daysLeft < 0 || (best.daysLeft >= 0 && c.daysLeft > best.daysLeft)));
        if (better) best = std::move (c);
    }
    if (best.status == Status::None)
        best = verify ("", pub, product, here, today);   // NoKey si el binario no tiene clave
    return best;
}

std::string statusText (const Check& c)
{
    switch (c.status)
    {
        case Status::Valid:
            if (c.licence.perSession)
                return "Licencia para " + c.licence.holder + (c.licence.use.empty() ? std::string() : " · " + c.licence.use)
                     + (c.licence.expires == kNever ? std::string (" · sin caducidad") : " · válida hasta " + formatDateEs (c.licence.expires));
            return "Licencia: " + c.licence.holder
                 + (c.licence.expires == kNever ? std::string (" · perpetua")
                                                : " · hasta " + formatDateEs (c.licence.expires));
        case Status::Expired:      return "Licencia caducada el " + formatDateEs (c.licence.expires);
        case Status::OtherMachine: return "La licencia es de otro equipo";
        case Status::OtherProduct: return "La licencia no incluye este plugin";
        case Status::OtherKey:     return "Licencia de otro sistema (clave distinta): pide una nueva";
        case Status::Corrupt:      return "Licencia dañada o incompleta";
        case Status::NoKey:        return "Compilación sin clave de licencias (desarrollo)";
        default:                   return "Sin licencia";
    }
}

// ================================================================ almacen
#ifdef _WIN32
static std::string knownFolder (REFKNOWNFOLDERID id)
{
    PWSTR p = nullptr;
    std::string s;
    if (SUCCEEDED (SHGetKnownFolderPath (id, 0, nullptr, &p))) s = wideToUtf8 (p);
    CoTaskMemFree (p);
    return s;
}
static std::string readFileUtf8Path (const std::string& path)
{
    std::ifstream f (utf8ToWide (path).c_str(), std::ios::binary);
    std::stringstream ss; ss << f.rdbuf(); return ss.str();
}
static int64_t fileStamp (const std::string& path)
{
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (! GetFileAttributesExW (utf8ToWide (path).c_str(), GetFileExInfoStandard, &a)) return 0;
    return ((int64_t) a.ftLastWriteTime.dwHighDateTime << 32 | a.ftLastWriteTime.dwLowDateTime) ^ ((int64_t) a.nFileSizeLow << 7);
}
static bool writeFileAtomic (const std::string& path, const std::string& data)
{
    const std::wstring w = utf8ToWide (path);
    const auto slash = w.find_last_of (L"\\/");
    if (slash != std::wstring::npos) SHCreateDirectoryExW (nullptr, w.substr (0, slash).c_str(), nullptr);
    const std::wstring tmp = w + L".tmp";
    {
        std::ofstream f (tmp.c_str(), std::ios::binary | std::ios::trunc);
        if (! f) return false;
        f << data;
        if (! f) return false;
    }
    return MoveFileExW (tmp.c_str(), w.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}
#else
static std::string readFileUtf8Path (const std::string& path)
{
    std::ifstream f (path, std::ios::binary);
    std::stringstream ss; ss << f.rdbuf(); return ss.str();
}
static int64_t fileStamp (const std::string& path)
{
    struct stat st {};
    if (stat (path.c_str(), &st) != 0) return 0;
    return ((int64_t) st.st_mtim.tv_sec * 1000000000 + st.st_mtim.tv_nsec) ^ ((int64_t) st.st_size << 7);
}
static void mkdirs (const std::string& dir)
{
    for (size_t i = 1; i <= dir.size(); ++i)
        if (i == dir.size() || dir[i] == '/') mkdir (dir.substr (0, i).c_str(), 0755);
}
static bool writeFileAtomic (const std::string& path, const std::string& data)
{
    const auto slash = path.find_last_of ('/');
    if (slash != std::string::npos) mkdirs (path.substr (0, slash));
    const std::string tmp = path + ".tmp";
    {
        std::ofstream f (tmp, std::ios::binary | std::ios::trunc);
        if (! f) return false;
        f << data;
        if (! f) return false;
    }
    return rename (tmp.c_str(), path.c_str()) == 0;
}
#endif

Store Store::systemDefault()
{
    Store s;
    if (const char* dir = std::getenv ("TXSOUND_LICENCE_DIR"); dir && *dir)   // pruebas
    {
        s.userFile = std::string (dir) + "/licencias.txt";
        return s;
    }
   #ifdef _WIN32
    s.userFile = knownFolder (FOLDERID_RoamingAppData) + "\\TxSound\\licencias.txt";
    const auto pd = knownFolder (FOLDERID_ProgramData);
    if (! pd.empty()) s.machineFile = pd + "\\TxSound\\licencias.txt";
   #else
    const char* h = std::getenv ("HOME");
    s.userFile = std::string (h ? h : "/tmp") + "/.txsound/licencias.txt";
   #endif
    return s;
}

std::string Store::readAll() const
{
    std::string t = readFileUtf8Path (userFile);
    if (! machineFile.empty()) t += "\n" + readFileUtf8Path (machineFile);
    return t;
}

int64_t Store::stamp() const
{
    return (int64_t) ((uint64_t) fileStamp (userFile) * 31u + (uint64_t) (machineFile.empty() ? 0 : fileStamp (machineFile)));
}

static std::string serialOf (const std::string& token)
{
    const auto dot = token.find ('.', 5);
    std::vector<uint8_t> p;
    Licence l;
    if (dot != std::string::npos && b64urlDecode (std::string_view (token).substr (5, dot - 5), p)
        && parsePayload (std::string (p.begin(), p.end()), l))
        return l.serial;
    return {};
}

bool Store::install (std::string_view text, const uint8_t pub[32], std::string_view product, const Machine& here,
                     int today, Check& result, std::string& error) const
{
    result = verifyBest (text, pub, product, here, today);
    switch (result.status)
    {
        case Status::Valid: break;
        case Status::None:         error = "No hay ninguna licencia TxSound (TXL2…) en el texto"; return false;
        case Status::Expired:      error = "Esa licencia está caducada"; return false;
        case Status::OtherMachine: error = "Esa licencia es de otro equipo (comprueba el ID)"; return false;
        case Status::OtherProduct: error = "Esa licencia no incluye este plugin"; return false;
        case Status::OtherKey:     error = "Esa licencia es de otro sistema de licencias (clave distinta)"; return false;
        case Status::NoKey:        error = "Este plugin se ha compilado sin clave de licencias"; return false;
        default:                   error = "La licencia está dañada o incompleta (cópiala entera)"; return false;
    }

    // el token concreto que ha dado el resultado valido
    std::string good;
    for (auto& t : extractTokens (text))
        if (auto c = verify (t, pub, product, here, today); c.ok() && c.licence.serial == result.licence.serial) { good = t; break; }

    std::string store = good + "\n";
    int kept = 0;
    for (auto& t : extractTokens (readFileUtf8Path (userFile)))
    {
        if (t == good || (! result.licence.serial.empty() && serialOf (t) == result.licence.serial)) continue;
        if (kept++ >= 50) break;
        store += t + "\n";
    }
    if (! writeFileAtomic (userFile, store))
    {
        error = "No se ha podido guardar la licencia en " + userFile;
        return false;
    }
    return true;
}

} // namespace txlic
