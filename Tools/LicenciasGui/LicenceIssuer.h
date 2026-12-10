#pragma once

#include "licensing/License.h"
#include "ui/Text.h"

/**
    Emision de licencias TxSound (logica de la app grafica, sin interfaz para poder probarla).
    Formato comun de toda la suite: codigo de equipo de 16 caracteres, firma RSA-2048, .txlic.
*/
namespace txissue
{
using tx::T;

struct Product { const char* label; const char* id; };

inline const Product* products (int& n)
{
    static const Product list[] = {
        { "Strip",    "channelstrip" },
        { "FX",       "fx"           },
        { "Trigger",  "trigger"      },
        { "Pitch",    "pitch"        },
        { "DeNoise",  "denoise"      },
        { "Connect",  "connect"      },
        { "Ducker",   "ducker"       },
        { "Medidor",  "medidor"      },
        { "MIDI",     "midi"         },
        { "Smooth",   "smooth"       },
    };
    n = (int) (sizeof (list) / sizeof (list[0]));
    return list;
}

/** Devuelve el id de producto para lo escrito en el desplegable (etiqueta conocida o id libre). */
inline juce::String productIdFor (const juce::String& typed)
{
    int n = 0;
    const auto* p = products (n);
    const auto t = typed.trim();
    for (int i = 0; i < n; ++i)
        if (t.equalsIgnoreCase (juce::String::fromUTF8 (p[i].label)) || t.equalsIgnoreCase (p[i].id)) return p[i].id;
    return t.toLowerCase().retainCharacters ("abcdefghijklmnopqrstuvwxyz0123456789_-");
}

/** Normaliza un codigo de equipo escrito a mano. Devuelve "" si no es valido; 'why' explica el motivo. */
inline juce::String normaliseMachine (const juce::String& typed, juce::String& why)
{
    auto raw = typed.toUpperCase().retainCharacters ("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789");
    if (raw.length() == 16)
    {
        // alfabeto sin caracteres ambiguos (sin I, O, 0, 1)
        if (raw.containsAnyOf ("IO01"))
        {
            why = T ("El código contiene I, O, 0 o 1, que no se usan en los códigos de equipo TxSound. Revisa cómo lo has copiado.");
            return {};
        }
        return raw.substring (0, 4) + "-" + raw.substring (4, 8) + "-" + raw.substring (8, 12) + "-" + raw.substring (12, 16);
    }
    if (raw.length() == 30)
        why = T ("Ese código tiene 30 caracteres: es del sistema antiguo de TxSound Connect. Los plugins de la suite usan 16 (4 grupos de 4); cópialo del botón «Copiar ID» de la ventana Licencia del plugin.");
    else if (raw.isEmpty())
        why = {};
    else
        why = T ("El código de equipo debe tener 16 caracteres (4 grupos de 4); este tiene ") + juce::String (raw.length()) + ".";
    return {};
}

struct Request
{
    juce::String privateKeyText;              // contenido de txsound-privada.txkey
    juce::String publicKeyText;               // clave publica con la que se comprueba (la del plugin)
    juce::StringArray productIds;
    juce::String name, email, type;
    juce::StringArray machines;               // ya normalizados, 1 o 2
    int months = 0;                           // 0 = perpetua
    juce::File outFolder;
};

struct Issued
{
    juce::String product;
    juce::File file;
    bool ok = false;
    juce::String message;
};

inline juce::File licenceFileName (const juce::File& folder, const juce::String& name, const juce::String& product)
{
    auto who = juce::File::createLegalFileName (name.trim()).retainCharacters (
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 _-");
    if (who.isEmpty()) who = "licencia";
    return folder.getChildFile (who + " - " + product + ".txlic");
}

/** Fecha AAAA-MM-DD resultante de sumar 'months' meses a hoy (a fin de mes se ajusta al ultimo dia). */
inline juce::String expiryAfter (int months, juce::Time now = juce::Time::getCurrentTime())
{
    if (months <= 0) return {};
    const int idx = now.getYear() * 12 + now.getMonth() + months;
    const int y = idx / 12, m = idx % 12;
    static const int dm[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    const int dim = (m == 1 && leap) ? 29 : dm[m];
    return juce::Time (y, m, juce::jmin (now.getDayOfMonth(), dim), 0, 0).formatted ("%Y-%m-%d");
}

/** Firma una licencia por producto, la comprueba con la clave publica y anota el registro. */
inline juce::Array<Issued> issue (const Request& rq)
{
    juce::Array<Issued> out;
    const juce::RSAKey priv (rq.privateKeyText.trim());
    if (! priv.isValid())
    {
        out.add ({ {}, {}, false, T ("La clave privada no es válida.") });
        return out;
    }
    if (rq.machines.isEmpty() || rq.machines.size() > tx::lic::maxMachines)
    {
        out.add ({ {}, {}, false, T ("Indica 1 o 2 códigos de equipo.") });
        return out;
    }
    if (! rq.outFolder.createDirectory())
    {
        out.add ({ {}, {}, false, "No se puede crear la carpeta " + rq.outFolder.getFullPathName() });
        return out;
    }

    const auto log = rq.outFolder.getChildFile ("licencias-emitidas.csv");
    for (const auto& pid : rq.productIds)
    {
        tx::lic::Info in;
        in.product = pid; in.name = rq.name.trim(); in.email = rq.email.trim(); in.type = rq.type.trim();
        in.machines = rq.machines;
        in.expires = expiryAfter (rq.months);
        in.issued = juce::Time::getCurrentTime().formatted ("%Y-%m-%d");

        const auto text = tx::lic::sign (in, priv);
        Issued r;
        r.product = pid;

        // Comprobacion cruzada con la clave publica indicada (la que lleva el plugin)
        if (rq.publicKeyText.isNotEmpty())
        {
            const auto chk = tx::lic::verify (text, rq.publicKeyText, pid, rq.machines[0]);
            if (! chk.valid)
            {
                r.message = T ("La licencia no pasa la verificación con la clave pública del plugin (") + chk.error
                            + T ("). ¿La clave privada es la de la suite?");
                out.add (r);
                continue;
            }
        }

        r.file = licenceFileName (rq.outFolder, rq.name, pid);
        if (! r.file.replaceWithText (text))
        {
            r.message = "No se ha podido escribir " + r.file.getFullPathName();
            out.add (r);
            continue;
        }

        if (! log.existsAsFile())
            log.appendText (juce::String (juce::CharPointer_UTF8 ("\xEF\xBB\xBF")) + "fecha;producto;nombre;email;tipo;caduca;equipos;archivo\n");
        log.appendText (in.issued + ";" + pid + ";" + in.name + ";" + in.email + ";" + in.type + ";" + (in.expires.isEmpty() ? juce::String ("perpetua") : in.expires) + ";"
                        + in.machines.joinIntoString (",") + ";" + r.file.getFileName() + "\n");
        r.ok = true;
        out.add (r);
    }
    return out;
}

/** Describe una licencia ya emitida (para el boton Comprobar). */
inline juce::String describe (const juce::String& text, const juce::String& publicKey)
{
    const auto r0 = tx::lic::verify (text, publicKey, {}, {});
    if (r0.product.isEmpty())
        return T ("NO VÁLIDA: ") + r0.error;
    const auto r1 = tx::lic::verify (text, publicKey, r0.product, r0.machines.isEmpty() ? juce::String() : r0.machines[0]);
    juce::String s = r1.valid ? T ("VÁLIDA") : T ("NO VÁLIDA (") + r1.error + ")";
    s << T (" · producto ") << r0.product << T (" · ") << r0.name << " <" << r0.email << T ("> · ") << r0.type
      << T (" · equipos ") << r0.machines.joinIntoString (", ") << T (" · emitida ") << r0.issued;
    return s;
}

} // namespace txissue
