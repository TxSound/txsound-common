// TxLicencias: herramienta de consola para generar claves y firmar licencias TxSound.
//
//   TxLicencias claves  <carpeta>
//       Crea txsound-privada.txkey (GUARDALA, no la compartas) y txsound-publica.txt.
//
//   TxLicencias firmar  <clave-privada.txkey> <producto> <nombre> <email> <tipo> <equipo1>[,<equipo2>] <salida.txlic>
//       producto: channelstrip | trigger | connect ...   tipo: Gratuita | Alumno | Comercial ...
//
//   TxLicencias comprobar <clave-publica.txt> <licencia.txlic> <producto> <equipo>

#include "licensing/License.h"
#include <iostream>

using namespace juce;

static int usage()
{
    std::cout << "Uso:\n"
                 "  TxLicencias claves <carpeta>\n"
                 "  TxLicencias firmar <privada.txkey> <producto> <nombre> <email> <tipo> <equipo1[,equipo2]> <salida.txlic>\n"
                 "  TxLicencias comprobar <publica.txt> <licencia.txlic> <producto> <equipo>\n";
    return 1;
}

int main (int argc, char* argv[])
{
    StringArray a;
    for (int i = 1; i < argc; ++i) a.add (String::fromUTF8 (argv[i]));
    if (a.isEmpty()) return usage();

    if (a[0] == "claves" && a.size() == 2)
    {
        File dir = File::getCurrentWorkingDirectory().getChildFile (a[1]);
        dir.createDirectory();
        auto priv = dir.getChildFile ("txsound-privada.txkey"), pub = dir.getChildFile ("txsound-publica.txt");
        if (priv.exists()) { std::cout << "Ya existe " << priv.getFullPathName() << ": no se sobrescribe.\n"; return 1; }
        String pu, pr;
        tx::lic::generateKeys (pu, pr);
        priv.replaceWithText (pr);
        pub.replaceWithText (pu);
        std::cout << "Clave privada: " << priv.getFullPathName() << "  (GUARDALA EN LUGAR SEGURO)\n"
                  << "Clave publica: " << pub.getFullPathName() << "  (esta es la que va en el plugin)\n";
        return 0;
    }

    if (a[0] == "firmar" && a.size() == 8)
    {
        RSAKey priv (File::getCurrentWorkingDirectory().getChildFile (a[1]).loadFileAsString().trim());
        if (! priv.isValid()) { std::cout << "Clave privada no valida.\n"; return 1; }
        tx::lic::Info in;
        in.product = a[2]; in.name = a[3]; in.email = a[4]; in.type = a[5];
        in.machines.addTokens (a[6].toUpperCase(), ",", "");
        in.machines.trim();
        in.machines.removeEmptyStrings();
        if (in.machines.isEmpty() || in.machines.size() > tx::lic::maxMachines) { std::cout << "Indica 1 o 2 codigos de equipo.\n"; return 1; }
        in.issued = Time::getCurrentTime().formatted ("%Y-%m-%d");
        auto out = File::getCurrentWorkingDirectory().getChildFile (a[7]);
        out.replaceWithText (tx::lic::sign (in, priv));
        std::cout << "Licencia creada: " << out.getFullPathName() << "\n";
        return 0;
    }

    if (a[0] == "comprobar" && a.size() == 5)
    {
        auto pub = File::getCurrentWorkingDirectory().getChildFile (a[1]).loadFileAsString().trim();
        auto text = File::getCurrentWorkingDirectory().getChildFile (a[2]).loadFileAsString();
        auto r = tx::lic::verify (text, pub, a[3], a[4].toUpperCase());
        std::cout << (r.valid ? "VALIDA: " + r.name + " (" + r.type + ")" : "NO VALIDA: " + r.error) << "\n";
        return r.valid ? 0 : 2;
    }
    return usage();
}
