#include <cstring>
#include "HelpLibrary.h"
#include "BinaryData.h"
#include "TxCommonData.h"

HelpLibrary::HelpLibrary()
{
    root = juce::JSON::parse (juce::String::fromUTF8 (BinaryData::es_json, BinaryData::es_jsonSize));

    // Los textos comunes (pestanas y Asistente), salvo los que el plugin traiga ya
    const auto shared = juce::JSON::parse (juce::String::fromUTF8 (TxCommonData::es_json, TxCommonData::es_jsonSize))["params"];

    if (auto* own = root["params"].getDynamicObject())
        if (auto* common = shared.getDynamicObject())
            for (auto& p : common->getProperties())
                if (! own->hasProperty (p.name))
                    own->setProperty (p.name, p.value);
}

juce::String HelpLibrary::moduleTitle (const juce::String& id) const
{
    return root["modules"][juce::Identifier (id)]["title"].toString();
}

juce::String HelpLibrary::moduleSummary (const juce::String& id) const
{
    return root["modules"][juce::Identifier (id)]["summary"].toString();
}

// Los parametros repetidos por banda comparten texto: eq_b2_gain -> eq_b_gain
juce::String HelpLibrary::genericId (const juce::String& id)
{
    const int b = id.indexOf ("_b");
    if (b >= 0 && b + 3 < id.length() && juce::CharacterFunctions::isDigit (id[b + 2]) && id[b + 3] == '_')
        return id.substring (0, b + 2) + id.substring (b + 3);
    // Multibanda: mbc_lo_thr -> mbc_band_thr
    for (auto* k : { "mbc_lo_", "mbc_mid_", "mbc_hi_" })
        if (id.startsWith (k))
            return "mbc_band_" + id.substring ((int) std::strlen (k));
    return id;
}

juce::String HelpLibrary::paramTitle (const juce::String& id) const
{
    auto t = root["params"][juce::Identifier (id)]["title"].toString();
    if (t.isEmpty())
    {
        t = root["params"][juce::Identifier (genericId (id))]["title"].toString();
        const int b = id.indexOf ("_b");
        if (t.isNotEmpty() && id.startsWith ("mbc_"))
            t << (id.startsWith ("mbc_lo_") ? " (graves)" : id.startsWith ("mbc_mid_") ? " (medios)" : " (agudos)");
        else if (t.isNotEmpty() && genericId (id) != id)
            t << " " << juce::String::charToString (id[b + 2]);
    }
    return t;
}

juce::String HelpLibrary::paramText (const juce::String& id, const juce::String& model, bool advanced) const
{
    auto p = root["params"][juce::Identifier (id)];
    if (p.isVoid())
        p = root["params"][juce::Identifier (genericId (id))];   // eq_b2_gain -> eq_b_gain
    if (p.isVoid())
        return {};

    juce::String s;
    s << juce::String::fromUTF8 ("QUÉ HACE\n") << p["what"].toString() << "\n\n";
    s << juce::String::fromUTF8 ("PARA QUÉ SIRVE\n") << p["why"].toString();

    const auto modelText = p["models"][juce::Identifier (model)].toString();
    if (modelText.isNotEmpty())
        s << "\n\nEN ESTE MODELO (" << model << ")\n" << modelText;

    const auto adv = p["advanced"].toString();
    if (advanced && adv.isNotEmpty())
        s << juce::String::fromUTF8 ("\n\nDETALLE TÉCNICO\n") << adv;

    return s;
}
