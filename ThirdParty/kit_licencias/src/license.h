#pragma once
#include <string>

namespace tx {

// Offline licences signed with Ed25519 (TxSound private key; only the public key is in the plugin).
//
// Licence text:  TXS1.<base64url(payload)>.<base64url(signature)>
// Payload (UTF-8, one key=value per line):
//   v=1
//   to=<holder>
//   hw=<30 hex: 3 x 40-bit component hashes>   or  *   (any machine)
//   exp=YYYY-MM-DD   or  never
//   iss=YYYY-MM-DD
//   prod=connect,strip,...  or  *  (all TxSound plugins). Missing = connect (first licences)
//
// One shared licence store for every TxSound plugin: %APPDATA%\TxSound\licencia.txt
// (and C:\ProgramData\TxSound\licencia.txt), one licence per line.
//
// A machine matches when at least 2 of its 3 components match the licence.

constexpr int kDemoSeconds = 5 * 60; // demo: 5 minutes per plugin session

struct LicenseInfo
{
	enum State { Demo, Valid, Expired, WrongMachine, BadClock, Invalid, WrongProduct };
	State state = Demo;
	std::string holder;  // UTF-8
	std::string expires; // "YYYY-MM-DD" or "never"
	int daysLeft = -1;   // -1 = never expires
	std::string products; // "connect,strip" or "*"
	bool licensed () const { return state == Valid; }
};

void setLicenseProduct (const char* code); // call once at load, e.g. "connect", "strip", "midi"
const char* licenseProduct ();
std::string machineId ();                               // "XXXXX-XXXXX-XXXXX-XXXXX-XXXXX-XXXXX"
LicenseInfo checkLicense ();                            // reads the stored licence (user, then machine-wide)
LicenseInfo verifyLicenseText (const std::string& txt); // does not store
bool installLicense (const std::string& txt, LicenseInfo& out, std::string& error); // verifies + stores (UTF-8 error)
std::string licenseSummary (const LicenseInfo& li);     // short UTF-8 line for UI

} // namespace tx
