#include "license.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sstream>
#include <vector>

extern "C" {
#include "monocypher-ed25519.h"
}

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace tx {

// TxSound public key (Ed25519)
static const uint8_t kPub[32] = {0x53, 0x81, 0xa3, 0x8c, 0x02, 0xe4, 0x37, 0xba, 0x14, 0x44, 0xf7, 0x05, 0xd0, 0x44, 0x33, 0x99,
                                 0x16, 0x8a, 0xad, 0x50, 0x27, 0xf2, 0x5b, 0xfa, 0xd6, 0x6d, 0xf2, 0x0a, 0x53, 0x87, 0xb8, 0x67};

static std::string gProduct = "connect";
void setLicenseProduct (const char* code)
{
	if (code && *code)
		gProduct = code;
}
const char* licenseProduct () { return gProduct.c_str (); }

// ---------------------------------------------------------------- helpers
static std::string trim (std::string s)
{
	auto ws = [] (char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\0'; };
	while (!s.empty () && ws (s.back ()))
		s.pop_back ();
	size_t i = 0;
	while (i < s.size () && ws (s[i]))
		++i;
	return s.substr (i);
}

static bool b64urlDecode (const std::string& in, std::vector<uint8_t>& out)
{
	out.clear ();
	uint32_t acc = 0;
	int bits = 0;
	for (char c : in)
	{
		int v;
		if (c >= 'A' && c <= 'Z')
			v = c - 'A';
		else if (c >= 'a' && c <= 'z')
			v = c - 'a' + 26;
		else if (c >= '0' && c <= '9')
			v = c - '0' + 52;
		else if (c == '-' || c == '+')
			v = 62;
		else if (c == '_' || c == '/')
			v = 63;
		else if (c == '=' || c == ' ' || c == '\r' || c == '\n' || c == '\t')
			continue;
		else
			return false;
		acc = (acc << 6) | (uint32_t)v;
		bits += 6;
		if (bits >= 8)
		{
			bits -= 8;
			out.push_back ((uint8_t)((acc >> bits) & 0xFF));
		}
	}
	return true;
}

static std::string hexOf (const uint8_t* p, size_t n)
{
	static const char* d = "0123456789ABCDEF";
	std::string s;
	for (size_t i = 0; i < n; ++i)
	{
		s += d[p[i] >> 4];
		s += d[p[i] & 15];
	}
	return s;
}

static std::string compHash (const std::string& v)
{
	std::string in = "txsound|" + v;
	uint8_t h[64];
	crypto_sha512 (h, (const uint8_t*)in.data (), in.size ());
	return hexOf (h, 5); // 40 bits -> 10 hex
}

static int todayYmd ()
{
	time_t t = time (nullptr);
	struct tm lt;
#ifdef _WIN32
	localtime_s (&lt, &t);
#else
	localtime_r (&t, &lt);
#endif
	return (lt.tm_year + 1900) * 10000 + (lt.tm_mon + 1) * 100 + lt.tm_mday;
}

static int parseYmd (const std::string& s)
{
	int y = 0, m = 0, d = 0;
	if (sscanf (s.c_str (), "%d-%d-%d", &y, &m, &d) != 3)
		return 0;
	return y * 10000 + m * 100 + d;
}

static long daysFromYmd (int ymd)
{
	int y = ymd / 10000, m = (ymd / 100) % 100, d = ymd % 100;
	// days from civil (Howard Hinnant)
	y -= m <= 2;
	long era = (y >= 0 ? y : y - 399) / 400;
	unsigned yoe = (unsigned)(y - era * 400);
	unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097 + (long)doe - 719468;
}

// ---------------------------------------------------------------- machine components
#ifdef _WIN32
static std::string regString (HKEY root, const wchar_t* path, const wchar_t* name)
{
	wchar_t buf[256];
	DWORD sz = sizeof (buf);
	if (RegGetValueW (root, path, name, RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, buf, &sz) != ERROR_SUCCESS)
		return {};
	char out[512];
	int n = WideCharToMultiByte (CP_UTF8, 0, buf, -1, out, sizeof (out), nullptr, nullptr);
	return n > 0 ? std::string (out) : std::string ();
}

static std::string smbiosUuid ()
{
	UINT sz = GetSystemFirmwareTable ('RSMB', 0, nullptr, 0);
	if (!sz)
		return {};
	std::vector<uint8_t> b (sz);
	if (GetSystemFirmwareTable ('RSMB', 0, b.data (), sz) != sz || sz < 8)
		return {};
	uint32_t len = *(uint32_t*)(b.data () + 4);
	const uint8_t* p = b.data () + 8;
	const uint8_t* end = p + std::min<size_t> (len, sz - 8);
	while (p + 4 <= end)
	{
		uint8_t type = p[0], hl = p[1];
		if (hl < 4 || p + hl > end)
			break;
		if (type == 1 && hl >= 0x18)
		{
			const uint8_t* u = p + 8;
			bool all0 = true, allF = true;
			for (int i = 0; i < 16; ++i)
			{
				all0 &= u[i] == 0;
				allF &= u[i] == 0xFF;
			}
			if (all0 || allF)
				return {};
			return hexOf (u, 16);
		}
		// skip formatted area + string set (double NUL)
		const uint8_t* s = p + hl;
		while (s + 1 < end && !(s[0] == 0 && s[1] == 0))
			++s;
		p = s + 2;
	}
	return {};
}

static std::string volumeSerial ()
{
	wchar_t win[MAX_PATH];
	if (!GetWindowsDirectoryW (win, MAX_PATH) || wcslen (win) < 3)
		return {};
	wchar_t root[4] = {win[0], L':', L'\\', 0};
	DWORD serial = 0;
	if (!GetVolumeInformationW (root, nullptr, 0, &serial, nullptr, nullptr, nullptr, 0))
		return {};
	char b[16];
	snprintf (b, sizeof (b), "%08lX", (unsigned long)serial);
	return b;
}

static void components (std::string c[3])
{
	c[0] = regString (HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Cryptography", L"MachineGuid");
	c[1] = smbiosUuid ();
	c[2] = volumeSerial ();
}
#else
static void components (std::string c[3])
{
	std::ifstream f ("/etc/machine-id");
	std::getline (f, c[0]);
	char h[256] = {0};
	gethostname (h, sizeof (h) - 1);
	c[1] = h;
	c[2] = "linux";
}
#endif

static void componentHashes (std::string h[3])
{
	std::string c[3];
	components (c);
	for (int i = 0; i < 3; ++i)
		h[i] = c[i].empty () ? std::string () : compHash (c[i]);
}

std::string machineId ()
{
	std::string h[3];
	componentHashes (h);
	std::string all;
	for (auto& x : h)
		all += x.empty () ? std::string ("0000000000") : x;
	std::string out;
	for (size_t i = 0; i < all.size (); ++i)
	{
		if (i && i % 5 == 0)
			out += '-';
		out += all[i];
	}
	return out;
}

// ---------------------------------------------------------------- storage
#ifdef _WIN32
static std::wstring folder (int csidl)
{
	wchar_t p[MAX_PATH];
	if (SHGetFolderPathW (nullptr, csidl, nullptr, 0, p) != S_OK)
		return {};
	return std::wstring (p) + L"\\TxSound";
}
static std::wstring userDir () { return folder (CSIDL_APPDATA); }
static std::wstring machineDir () { return folder (CSIDL_COMMON_APPDATA); }
static std::string readFile (const std::wstring& path)
{
	std::ifstream f (path.c_str (), std::ios::binary);
	if (!f)
		return {};
	std::stringstream ss;
	ss << f.rdbuf ();
	return ss.str ();
}
static bool writeFile (const std::wstring& dir, const std::wstring& name, const std::string& data)
{
	CreateDirectoryW (dir.c_str (), nullptr);
	std::ofstream f ((dir + L"\\" + name).c_str (), std::ios::binary | std::ios::trunc);
	if (!f)
		return false;
	f << data;
	return (bool)f;
}
static int regLastSeen ()
{
	DWORD v = 0, sz = sizeof (v);
	if (RegGetValueW (HKEY_CURRENT_USER, L"Software\\TxSound", L"ls", RRF_RT_REG_DWORD, nullptr, &v, &sz) != ERROR_SUCCESS)
		return 0;
	return (int)v;
}
static void regSetLastSeen (int ymd)
{
	HKEY k;
	if (RegCreateKeyExW (HKEY_CURRENT_USER, L"Software\\TxSound", 0, nullptr, 0, KEY_SET_VALUE, nullptr, &k, nullptr) ==
	    ERROR_SUCCESS)
	{
		DWORD v = (DWORD)ymd;
		RegSetValueExW (k, L"ls", 0, REG_DWORD, (const BYTE*)&v, sizeof (v));
		RegCloseKey (k);
	}
}
#define TXPATH(x) x
#else
static std::string homeDir ()
{
	const char* h = getenv ("HOME");
	return std::string (h ? h : "/tmp") + "/.txsound";
}
static std::string userDir () { return homeDir (); }
static std::string machineDir () { return "/etc/txsound"; }
static std::string readFile (const std::string& path)
{
	std::ifstream f (path, std::ios::binary);
	if (!f)
		return {};
	std::stringstream ss;
	ss << f.rdbuf ();
	return ss.str ();
}
static bool writeFile (const std::string& dir, const std::string& name, const std::string& data)
{
	mkdir (dir.c_str (), 0755);
	std::ofstream f (dir + "/" + name, std::ios::binary | std::ios::trunc);
	if (!f)
		return false;
	f << data;
	return (bool)f;
}
static int regLastSeen () { return 0; }
static void regSetLastSeen (int) {}
#endif

#ifdef _WIN32
#define SEP L"\\"
#define LIT(s) L##s
#else
#define SEP "/"
#define LIT(s) s
#endif

// Anti clock-rollback: highest date ever seen, kept in two places.
static int lastSeen ()
{
	int a = atoi (trim (readFile (userDir () + SEP LIT ("estado.dat"))).c_str ());
	return std::max (a, regLastSeen ());
}
static void touchLastSeen (int today)
{
	if (today > lastSeen ())
	{
		writeFile (userDir (), LIT ("estado.dat"), std::to_string (today));
		regSetLastSeen (today);
	}
}

// ---------------------------------------------------------------- verification
LicenseInfo verifyLicenseText (const std::string& raw)
{
	LicenseInfo li;
	li.state = LicenseInfo::Invalid;
	std::string t = trim (raw);
	// tolerate text around it (e-mail bodies): find "TXS1."
	size_t at = t.find ("TXS1.");
	if (at == std::string::npos)
		return li;
	t = t.substr (at + 5);
	size_t endTok = t.find_first_of (" \r\n\t\"'<>");
	if (endTok != std::string::npos)
		t = t.substr (0, endTok);
	size_t dot = t.find ('.');
	if (dot == std::string::npos)
		return li;
	std::vector<uint8_t> payload, sig;
	if (!b64urlDecode (t.substr (0, dot), payload) || !b64urlDecode (t.substr (dot + 1), sig) || sig.size () != 64 ||
	    payload.empty ())
		return li;
	if (crypto_ed25519_check (sig.data (), kPub, payload.data (), payload.size ()) != 0)
		return li;

	std::string to, hw, exp, prod = "connect";
	std::istringstream ss (std::string (payload.begin (), payload.end ()));
	std::string line;
	while (std::getline (ss, line))
	{
		line = trim (line);
		size_t eq = line.find ('=');
		if (eq == std::string::npos)
			continue;
		std::string k = line.substr (0, eq), v = line.substr (eq + 1);
		if (k == "to")
			to = v;
		else if (k == "hw")
			hw = v;
		else if (k == "exp")
			exp = v;
		else if (k == "prod")
			prod = v;
	}
	li.holder = to;
	li.expires = exp.empty () ? "never" : exp;
	li.products = prod;
	{
		bool ok = prod == "*";
		std::stringstream ps (prod);
		std::string item;
		while (!ok && std::getline (ps, item, ','))
			ok = trim (item) == gProduct || trim (item) == "*";
		if (!ok)
		{
			li.state = LicenseInfo::WrongProduct;
			return li;
		}
	}

	// machine
	if (hw != "*")
	{
		std::string clean;
		for (char c : hw)
			if (isxdigit ((unsigned char)c))
				clean += (char)toupper ((unsigned char)c);
		if (clean.size () != 30)
			return li;
		std::string h[3];
		componentHashes (h);
		int match = 0;
		for (int i = 0; i < 3; ++i)
			if (!h[i].empty () && clean.compare ((size_t)i * 10, 10, h[i]) == 0)
				++match;
		if (match < 2)
		{
			li.state = LicenseInfo::WrongMachine;
			return li;
		}
	}

	// dates
	int today = todayYmd ();
	int seen = lastSeen ();
	if (seen && daysFromYmd (today) < daysFromYmd (seen) - 1)
	{
		li.state = LicenseInfo::BadClock;
		return li;
	}
	touchLastSeen (today);
	if (li.expires != "never")
	{
		int e = parseYmd (li.expires);
		if (!e)
			return li;
		long left = daysFromYmd (e) - daysFromYmd (today);
		li.daysLeft = (int)std::max (-1L, left);
		if (left < 0)
		{
			li.daysLeft = 0;
			li.state = LicenseInfo::Expired;
			return li;
		}
	}
	li.state = LicenseInfo::Valid;
	return li;
}

static std::vector<std::string> licenceLines (const std::string& text)
{
	std::vector<std::string> v;
	size_t pos = 0;
	while ((pos = text.find ("TXS1.", pos)) != std::string::npos)
	{
		size_t end = text.find_first_of (" \r\n\t\"'<>", pos);
		v.push_back (text.substr (pos, end == std::string::npos ? std::string::npos : end - pos));
		if (end == std::string::npos)
			break;
		pos = end;
	}
	return v;
}

static int rank (LicenseInfo::State s)
{
	switch (s)
	{
		case LicenseInfo::Valid: return 9;
		case LicenseInfo::Expired: return 5;
		case LicenseInfo::BadClock: return 4;
		case LicenseInfo::WrongMachine: return 3;
		case LicenseInfo::WrongProduct: return 1;
		case LicenseInfo::Invalid: return 1;
		default: return 0;
	}
}

LicenseInfo checkLicense ()
{
	LicenseInfo best;
	best.state = LicenseInfo::Demo;
	bool any = false;
	for (const std::string& text :
	     {readFile (userDir () + SEP LIT ("licencia.txt")), readFile (machineDir () + SEP LIT ("licencia.txt"))})
	{
		for (auto& line : licenceLines (text))
		{
			LicenseInfo li = verifyLicenseText (line);
			if (li.licensed ())
				return li;
			// licences for other TxSound plugins are not a problem for this one
			if (li.state == LicenseInfo::WrongProduct)
				continue;
			if (!any || rank (li.state) > rank (best.state))
				best = li;
			any = true;
		}
	}
	return best;
}

bool installLicense (const std::string& txt, LicenseInfo& out, std::string& error)
{
	out = verifyLicenseText (txt);
	switch (out.state)
	{
		case LicenseInfo::Valid: break;
		case LicenseInfo::Expired: error = "Esa licencia est\xC3\xA1 caducada"; return false;
		case LicenseInfo::WrongMachine: error = "Esa licencia es de otro equipo"; return false;
		case LicenseInfo::BadClock: error = "Revisa la fecha y hora de Windows"; return false;
		case LicenseInfo::WrongProduct: error = "Esa licencia no incluye este plugin"; return false;
		default: error = "No hay una licencia v\xC3\xA1lida en el portapapeles"; return false;
	}
	auto news = licenceLines (txt);
	std::string t = news.empty () ? std::string () : news.front ();
	for (auto& l : news)
		if (verifyLicenseText (l).licensed ())
			t = l;
	// shared store: keep the licences of other TxSound plugins, newest first
	std::string store = t + "\n";
	int kept = 0;
	for (auto& l : licenceLines (readFile (userDir () + SEP LIT ("licencia.txt"))))
		if (l != t && kept++ < 30)
			store += l + "\n";
	if (!writeFile (userDir (), LIT ("licencia.txt"), store))
	{
		error = "No se pudo guardar la licencia";
		return false;
	}
	return true;
}

static std::string fmtDate (const std::string& ymd)
{
	int v = parseYmd (ymd);
	if (!v)
		return ymd;
	char b[16];
	snprintf (b, sizeof (b), "%02d/%02d/%04d", v % 100, (v / 100) % 100, v / 10000);
	return b;
}

std::string licenseSummary (const LicenseInfo& li)
{
	switch (li.state)
	{
		case LicenseInfo::Valid:
			if (li.expires == "never")
				return "Licencia: " + li.holder;
			return "Licencia: " + li.holder + " \xC2\xB7 hasta " + fmtDate (li.expires);
		case LicenseInfo::Expired: return "Licencia caducada el " + fmtDate (li.expires);
		case LicenseInfo::WrongMachine: return "La licencia es de otro equipo";
		case LicenseInfo::BadClock: return "Fecha de Windows incorrecta";
		case LicenseInfo::Invalid: return "Licencia no v\xC3\xA1lida";
		case LicenseInfo::WrongProduct: return "La licencia no incluye este plugin";
		default: return "Sin licencia";
	}
}

} // namespace tx
