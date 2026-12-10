#include "License.h"
#include "PublicKey.h"
#include "ui/Text.h"

namespace tx::lic
{

namespace
{
    juce::BigInteger hashOf (const juce::String& body)
    {
        const juce::SHA256 sha (body.toUTF8());
        juce::BigInteger v;
        v.loadFromMemoryBlock (sha.getRawData());
        return v;
    }

    juce::String clean (const juce::String& s) { return s.removeCharacters ("\r\n=").trim(); }
}

juce::String machineCode()
{
    // Identificador estable del sistema; se resume y se codifica en base 32 (sin caracteres ambiguos)
    const auto id = juce::SystemStats::getUniqueDeviceID() + "|TxSound";
    const juce::SHA256 sha (id.toUTF8());
    const auto raw = sha.getRawData();
    static const char* alphabet = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    juce::String out;
    for (int i = 0; i < 16; ++i)
    {
        if (i > 0 && i % 4 == 0) out << "-";
        out << alphabet[static_cast<unsigned char> (raw[i]) % 32];
    }
    return out;
}

juce::String canonicalBody (const Info& in)
{
    juce::String s;
    s << header << "\n"
      << "producto=" << clean (in.product) << "\n"
      << "nombre=" << clean (in.name) << "\n"
      << "email=" << clean (in.email) << "\n"
      << "tipo=" << clean (in.type) << "\n"
      << "equipos=" << in.machines.joinIntoString (",") << "\n"
      << "emitida=" << clean (in.issued) << "\n";
    if (in.expires.isNotEmpty())   // las licencias perpetuas conservan el formato original (compatibles con plugins anteriores)
        s << "caduca=" << clean (in.expires) << "\n";
    return s;
}

juce::String sign (const Info& info, const juce::RSAKey& privateKey)
{
    auto body = canonicalBody (info);
    auto v = hashOf (body);
    privateKey.applyToValue (v);
    return body + "firma=" + v.toString (16) + "\n";
}

Info verify (const juce::String& text, const juce::String& publicKey, const juce::String& product, const juce::String& thisMachine)
{
    Info r;
    auto lines = juce::StringArray::fromLines (text.trim());
    lines.trim();
    lines.removeEmptyStrings();
    if (lines.isEmpty() || lines[0] != header) { r.error = "No es un archivo de licencia TxSound."; return r; }

    juce::String sig;
    for (int i = 1; i < lines.size(); ++i)
    {
        const auto key = lines[i].upToFirstOccurrenceOf ("=", false, false).trim();
        const auto val = lines[i].fromFirstOccurrenceOf ("=", false, false).trim();
        if      (key == "producto") r.product = val;
        else if (key == "nombre")   r.name = val;
        else if (key == "email")    r.email = val;
        else if (key == "tipo")     r.type = val;
        else if (key == "emitida")  r.issued = val;
        else if (key == "caduca")   r.expires = val;
        else if (key == "equipos")  { r.machines.addTokens (val, ",", ""); r.machines.trim(); r.machines.removeEmptyStrings(); }
        else if (key == "firma")    sig = val;
    }
    if (sig.isEmpty()) { r.error = tx::T ("La licencia no está firmada."); return r; }

    juce::RSAKey pub (publicKey);
    if (! pub.isValid()) { r.error = tx::T ("Clave pública no válida."); return r; }
    juce::BigInteger v;
    v.parseString (sig, 16);
    pub.applyToValue (v);
    if (v != hashOf (canonicalBody (r))) { r.error = tx::T ("Firma incorrecta: el archivo se ha modificado o no es de TxSound."); return r; }

    if (r.product != product) { r.error = "Esta licencia es de otro producto (" + r.product + ")."; return r; }
    if (r.machines.size() > maxMachines) { r.error = tx::T ("Licencia no válida (demasiados equipos)."); return r; }
    if (! r.machines.contains (thisMachine)) { r.error = tx::T ("Esta licencia no es para este equipo (código ") + thisMachine + ")"; return r; }

    if (r.expires.isNotEmpty() && juce::Time::getCurrentTime().formatted ("%Y-%m-%d") > r.expires)
    { r.error = tx::T ("La licencia caducó el ") + r.expires + "."; return r; }

    r.valid = true;
    return r;
}

void generateKeys (juce::String& publicKey, juce::String& privateKey)
{
    juce::RSAKey pub, priv;
    juce::Random r;   // semilla del sistema
    int seeds[16];
    for (auto& s : seeds) s = r.nextInt() ^ (int) juce::Time::getHighResolutionTicks();
    juce::RSAKey::createKeyPair (pub, priv, 2048, seeds, 16);
    publicKey = pub.toString();
    privateKey = priv.toString();
}

// ---------------------------------------------------------------------------
juce::File Manager::licenceFile() const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
             .getChildFile ("TxSound").getChildFile (folder).getChildFile ("licencia.txlic");
}

Manager::Manager (const char* product, const char* folderName)
    : productId (product), folder (folderName)
{
    code = machineCode();
    enforcing = juce::String (publicKeyText).isNotEmpty();
    const auto f = licenceFile();
    if (f.existsAsFile())
        info = verify (f.loadFileAsString(), publicKeyText, productId, code);
}

Info Manager::install (const juce::String& text)
{
    auto r = verify (text, publicKeyText, productId, code);
    if (r.valid)
    {
        const auto f = licenceFile();
        f.getParentDirectory().createDirectory();
        if (! f.replaceWithText (text.trim() + "\n"))
            r.error = "No se ha podido guardar la licencia en " + f.getFullPathName();
        info = r;
    }
    return r;
}

} // namespace tx::lic
