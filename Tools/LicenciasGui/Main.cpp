// TxSound Licencias: app grafica unica para emitir las licencias de TODA la suite TxSound.
// Mismo formato que los plugins (codigo de equipo de 16 caracteres, firma RSA-2048, .txlic).
//
//   TxSoundLicencias.exe                       -> interfaz
//   TxSoundLicencias.exe --autotest            -> prueba de emision sin interfaz (CI)
//   TxSoundLicencias.exe --snapshot fichero.png -> captura de la ventana (documentacion)

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_data_structures/juce_data_structures.h>
#include "LicenceIssuer.h"
#include "licensing/PublicKey.h"
#include "ui/TXLookAndFeel.h"
#include "ui/Text.h"

using namespace juce;
using tx::T;

namespace
{
    File defaultKeyFile()
    {
       #if JUCE_WINDOWS
        return File ("C:\\TxSound\\Claves\\txsound-privada.txkey");
       #else
        return File::getSpecialLocation (File::userHomeDirectory).getChildFile ("TxSound/Claves/txsound-privada.txkey");
       #endif
    }

    File defaultOutFolder()
    {
       #if JUCE_WINDOWS
        return File ("C:\\TxSound\\Licencias");
       #else
        return File::getSpecialLocation (File::userHomeDirectory).getChildFile ("TxSound/Licencias");
       #endif
    }

    constexpr const char* allProductsLabel = "Todos los productos (un archivo por producto)";
}

//==============================================================================
class MainComponent : public Component
{
public:
    MainComponent()
    {
        setLookAndFeel (&laf);

        PropertiesFile::Options o;
        o.applicationName = "TxSound Licencias";
        o.folderName = "TxSound";
        o.filenameSuffix = ".settings";
        o.osxLibrarySubFolder = "Application Support";
        settings = std::make_unique<PropertiesFile> (o);

        auto addLabel = [this] (Label& l, const String& t)
        {
            l.setText (t, dontSendNotification);
            l.setColour (Label::textColourId, txui::dim);
            l.setFont (FontOptions (13.0f));
            addAndMakeVisible (l);
        };
        auto setupEdit = [this] (TextEditor& e, const String& tip = {})
        {
            e.setFont (FontOptions (14.5f));
            e.setColour (TextEditor::backgroundColourId, Colour (0xff0d0f12));
            e.setColour (TextEditor::textColourId, txui::text);
            e.setColour (TextEditor::outlineColourId, txui::border);
            e.setColour (TextEditor::focusedOutlineColourId, txui::accent);
            e.setTooltip (tip);
            addAndMakeVisible (e);
        };

        addLabel (lKey, "Clave privada de TxSound (.txkey)");
        setupEdit (keyEdit);
        keyEdit.setText (settings->getValue ("keyPath", defaultKeyFile().getFullPathName()), dontSendNotification);
        keyEdit.onTextChange = [this] { refreshKeyStatus(); };
        addAndMakeVisible (keyBrowse);
        keyBrowse.setButtonText (T ("Examinar…"));
        keyBrowse.onClick = [this] { browseKey(); };
        addAndMakeVisible (keyStatus);
        keyStatus.setFont (FontOptions (12.5f));

        addLabel (lProduct, "Producto");
        addAndMakeVisible (productBox);
        productBox.setEditableText (true);
        int n = 0;
        const auto* p = txissue::products (n);
        productBox.addItem (T (allProductsLabel), 1);
        for (int i = 0; i < n; ++i) productBox.addItem (T (p[i].label), i + 2);
        productBox.setSelectedId (2, dontSendNotification);   // Channel Strip

        addLabel (lType, "Tipo de licencia");
        addAndMakeVisible (typeBox);
        typeBox.setEditableText (true);
        for (auto* t : { "Profesor", "Alumno", "Gratuita", "Comercial", "Beta" }) typeBox.addItem (t, typeBox.getNumItems() + 1);
        typeBox.setText (settings->getValue ("type", "Profesor"), dontSendNotification);

        addLabel (lName, "Nombre del titular");
        setupEdit (nameEdit);
        addLabel (lEmail, "Correo");
        setupEdit (emailEdit);

        addLabel (lM1, "ID del equipo 1  (16 caracteres, p. ej. SXZC-2HC2-QMRU-WV7N)");
        setupEdit (m1Edit, T ("Se copia con «Copiar ID» en la ventana Licencia del plugin"));
        addLabel (lM2, "ID del equipo 2 (opcional)");
        setupEdit (m2Edit);
        addAndMakeVisible (thisPc);
        thisPc.setButtonText ("Este equipo");
        thisPc.setTooltip (T ("Rellena el ID 1 con el código de este ordenador"));
        thisPc.onClick = [this] { m1Edit.setText (tx::lic::machineCode()); };

        addLabel (lOut, T ("Carpeta de salida (aquí también se guarda el registro de licencias emitidas)"));
        setupEdit (outEdit);
        outEdit.setText (settings->getValue ("outFolder", defaultOutFolder().getFullPathName()), dontSendNotification);
        addAndMakeVisible (outBrowse);
        outBrowse.setButtonText (T ("Examinar…"));
        outBrowse.onClick = [this] { browseOut(); };

        for (auto* b : { &createBtn, &checkBtn, &openBtn }) addAndMakeVisible (*b);
        createBtn.setButtonText ("Crear licencia");
        createBtn.setColour (TextButton::buttonColourId, txui::accent.darker (0.5f));
        createBtn.onClick = [this] { create(); };
        checkBtn.setButtonText (T ("Comprobar un .txlic…"));
        checkBtn.onClick = [this] { check(); };
        openBtn.setButtonText ("Abrir carpeta");
        openBtn.onClick = [this] { File (outEdit.getText()).createDirectory(); File (outEdit.getText()).revealToUser(); };

        addAndMakeVisible (log);
        log.setMultiLine (true);
        log.setReadOnly (true);
        log.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 12.5f, Font::plain));
        log.setColour (TextEditor::backgroundColourId, Colour (0xff0d0f12));
        log.setColour (TextEditor::textColourId, txui::text);
        log.setColour (TextEditor::outlineColourId, txui::border);
        log.setText (T ("Licencias de toda la suite TxSound, en un solo sitio.\n"
                        "1) Pega el ID del equipo (botón «Copiar ID» del plugin) · 2) elige producto · 3) Crear licencia.\n"
                        "Después, en el plugin: Licencia → Cargar archivo de licencia…"));

        refreshKeyStatus();
        setSize (760, 700);
    }

    ~MainComponent() override { setLookAndFeel (nullptr); }

    void paint (Graphics& g) override
    {
        g.setGradientFill (ColourGradient (txui::bgTop, 0, 0, txui::bgBottom, 0, (float) getHeight(), false));
        g.fillAll();
        g.setColour (txui::text);
        g.setFont (FontOptions (22.0f, Font::bold));
        g.drawText ("TxSound Licencias", 20, 12, 400, 30, Justification::centredLeft);
        g.setColour (txui::dim);
        g.setFont (FontOptions (12.5f));
        g.drawText (T ("Emisión de licencias de toda la suite · formato común v1"), 20, 40, 500, 18, Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (20);
        r.removeFromTop (46);

        auto row = [&r] (Label& l, int h = 28)
        {
            l.setBounds (r.removeFromTop (18));
            return r.removeFromTop (h);
        };

        {
            auto b = row (lKey);
            keyBrowse.setBounds (b.removeFromRight (100)); b.removeFromRight (8);
            keyEdit.setBounds (b);
            keyStatus.setBounds (r.removeFromTop (20));
        }
        r.removeFromTop (6);
        {
            auto left = r.removeFromTop (18 + 30);
            auto a = left.removeFromLeft (left.getWidth() / 2 - 6);
            left.removeFromLeft (12);
            lProduct.setBounds (a.removeFromTop (18)); productBox.setBounds (a.removeFromTop (28));
            lType.setBounds (left.removeFromTop (18));   typeBox.setBounds (left.removeFromTop (28));
        }
        r.removeFromTop (8);
        {
            auto both = r.removeFromTop (18 + 30);
            auto a = both.removeFromLeft (both.getWidth() / 2 - 6);
            both.removeFromLeft (12);
            lName.setBounds (a.removeFromTop (18));   nameEdit.setBounds (a.removeFromTop (28));
            lEmail.setBounds (both.removeFromTop (18)); emailEdit.setBounds (both.removeFromTop (28));
        }
        r.removeFromTop (8);
        {
            auto b = row (lM1);
            thisPc.setBounds (b.removeFromRight (100)); b.removeFromRight (8);
            m1Edit.setBounds (b);
        }
        r.removeFromTop (8);
        m2Edit.setBounds (row (lM2));
        r.removeFromTop (8);
        {
            auto b = row (lOut);
            outBrowse.setBounds (b.removeFromRight (100)); b.removeFromRight (8);
            outEdit.setBounds (b);
        }
        r.removeFromTop (12);
        {
            auto b = r.removeFromTop (36);
            createBtn.setBounds (b.removeFromLeft (170)); b.removeFromLeft (10);
            checkBtn.setBounds (b.removeFromLeft (170));  b.removeFromLeft (10);
            openBtn.setBounds (b.removeFromLeft (130));
        }
        r.removeFromTop (12);
        log.setBounds (r);
    }

    void writeSnapshot (const File& f)
    {
        nameEdit.setText ("Chema");
        emailEdit.setText ("chema@ejemplo.com");
        m1Edit.setText ("SXZC-2HC2-QMRU-WV7N");
        println ("Listo: licencia de Channel Strip creada en C:\\TxSound\\Licencias\\Chema - channelstrip.txlic");
        auto img = createComponentSnapshot (getLocalBounds(), true, 1.0f);
        f.deleteFile();
        FileOutputStream os (f);
        PNGImageFormat().writeImageToStream (img, os);
    }

private:
    void println (const String& s) { log.moveCaretToEnd(); log.insertTextAtCaret ("\n" + s); }

    String publicKeyForCheck() const
    {
        // Clave publica que llevan los plugins (txsound-common/Source/licensing/PublicKey.h)
        return tx::lic::publicKeyText;
    }

    void refreshKeyStatus()
    {
        const File f (keyEdit.getText().trim());
        if (! f.existsAsFile())
        {
            keyStatus.setText ("No se encuentra el archivo de la clave privada.", dontSendNotification);
            keyStatus.setColour (Label::textColourId, txui::hot);
            keyOk = false;
            return;
        }
        RSAKey priv (f.loadFileAsString().trim());
        if (! priv.isValid())
        {
            keyStatus.setText (T ("El archivo no contiene una clave privada válida."), dontSendNotification);
            keyStatus.setColour (Label::textColourId, txui::hot);
            keyOk = false;
            return;
        }
        // Prueba de firma con la clave publica de los plugins
        tx::lic::Info t;
        t.product = "prueba"; t.name = "x"; t.email = "x"; t.type = "x"; t.issued = "2000-01-01";
        t.machines.add ("AAAA-AAAA-AAAA-AAAA");
        const bool match = tx::lic::verify (tx::lic::sign (t, priv), publicKeyForCheck(), "prueba", "AAAA-AAAA-AAAA-AAAA").valid;
        keyOk = true;
        keyStatus.setText (match ? T ("Clave privada correcta: corresponde a la clave pública que llevan los plugins.")
                                 : T ("Atención: esta clave privada NO corresponde a la clave pública de los plugins. Las licencias no serían válidas."),
                           dontSendNotification);
        keyStatus.setColour (Label::textColourId, match ? txui::ok : txui::warm);
    }

    void browseKey()
    {
        chooser = std::make_unique<FileChooser> ("Clave privada de TxSound", File (keyEdit.getText()), "*.txkey;*.*");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& c)
        {
            if (c.getResult() != File()) { keyEdit.setText (c.getResult().getFullPathName()); refreshKeyStatus(); }
        });
    }

    void browseOut()
    {
        chooser = std::make_unique<FileChooser> ("Carpeta de salida", File (outEdit.getText()));
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [this] (const FileChooser& c)
        {
            if (c.getResult() != File()) outEdit.setText (c.getResult().getFullPathName());
        });
    }

    void create()
    {
        refreshKeyStatus();
        if (! keyOk) { println (T ("✗ Falta una clave privada válida.")); return; }
        if (nameEdit.getText().trim().isEmpty()) { println (T ("✗ Escribe el nombre del titular.")); return; }

        StringArray machines;
        for (auto* e : { &m1Edit, &m2Edit })
        {
            if (e->getText().trim().isEmpty()) continue;
            String why;
            const auto m = txissue::normaliseMachine (e->getText(), why);
            if (m.isEmpty()) { println (T ("✗ ") + why); return; }
            machines.add (m);
        }
        if (machines.isEmpty()) { println (T ("✗ Pega el ID del equipo (botón «Copiar ID» del plugin).")); return; }
        if (machines.size() == 2 && machines[0] == machines[1]) machines.remove (1);

        txissue::Request rq;
        rq.privateKeyText = File (keyEdit.getText().trim()).loadFileAsString();
        rq.publicKeyText = publicKeyForCheck();
        rq.name = nameEdit.getText(); rq.email = emailEdit.getText(); rq.type = typeBox.getText();
        rq.machines = machines;
        rq.outFolder = File (outEdit.getText().trim());

        const auto sel = productBox.getText().trim();
        if (sel == T (allProductsLabel))
        {
            int n = 0; const auto* p = txissue::products (n);
            for (int i = 0; i < n; ++i) rq.productIds.add (p[i].id);
        }
        else
        {
            const auto id = txissue::productIdFor (sel);
            if (id.isEmpty()) { println (T ("✗ Elige un producto.")); return; }
            rq.productIds.add (id);
        }

        for (const auto& r : txissue::issue (rq))
            println (r.ok ? T ("✓ ") + r.product + T (" → ") + r.file.getFullPathName() : T ("✗ ") + (r.product.isEmpty() ? String() : r.product + ": ") + r.message);

        settings->setValue ("keyPath", keyEdit.getText().trim());
        settings->setValue ("outFolder", outEdit.getText().trim());
        settings->setValue ("type", typeBox.getText());
        settings->saveIfNeeded();
    }

    void check()
    {
        chooser = std::make_unique<FileChooser> ("Licencia a comprobar", File (outEdit.getText()), "*.txlic");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& c)
        {
            if (c.getResult() == File()) return;
            println (c.getResult().getFileName() + ": " + txissue::describe (c.getResult().loadFileAsString(), publicKeyForCheck()));
        });
    }

    TXLookAndFeel laf;
    std::unique_ptr<PropertiesFile> settings;
    std::unique_ptr<FileChooser> chooser;
    bool keyOk = false;

    Label lKey, lProduct, lType, lName, lEmail, lM1, lM2, lOut, keyStatus;
    TextEditor keyEdit, nameEdit, emailEdit, m1Edit, m2Edit, outEdit, log;
    ComboBox productBox, typeBox;
    TextButton keyBrowse, outBrowse, thisPc, createBtn, checkBtn, openBtn;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};

//==============================================================================
static int runAutotest()
{
    int fails = 0;
    auto check = [&fails] (bool ok, const char* what) { std::cout << (ok ? "  ok   " : "  FALLO ") << what << "\n"; if (! ok) ++fails; };

    String why;
    check (txissue::normaliseMachine ("sxzc 2hc2 qmru wv7n", why) == "SXZC-2HC2-QMRU-WV7N", "normaliza el codigo de 16");
    check (txissue::normaliseMachine ("SXZC2HC2QMRUWV7N", why) == "SXZC-2HC2-QMRU-WV7N", "acepta sin guiones");
    check (txissue::normaliseMachine ("ABCDE-12345-ABCDE-12345-ABCDE-12345", why).isEmpty() && why.contains ("30"), "avisa del formato antiguo de 30");
    check (txissue::normaliseMachine ("SXZC-2HC2-QMRU-WV70", why).isEmpty() && why.contains ("ambig") == false && why.isNotEmpty(), "rechaza caracteres ambiguos (0)");
    check (txissue::productIdFor ("Channel Strip") == "channelstrip" && txissue::productIdFor ("Mi Plugin 2") == "miplugin2", "ids de producto");

    String pu, pr;
    tx::lic::generateKeys (pu, pr);

    const auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("txlic-autotest");
    dir.deleteRecursively();

    txissue::Request rq;
    rq.privateKeyText = pr; rq.publicKeyText = pu;
    rq.productIds = { "channelstrip", "trigger" };
    rq.name = "Chema Prueba"; rq.email = "a@b.c"; rq.type = "Profesor";
    rq.machines = { "SXZC-2HC2-QMRU-WV7N" };
    rq.outFolder = dir;
    const auto res = txissue::issue (rq);
    check (res.size() == 2 && res[0].ok && res[1].ok, "emite una licencia por producto");

    const auto text = res[0].file.loadFileAsString();
    check (tx::lic::verify (text, pu, "channelstrip", "SXZC-2HC2-QMRU-WV7N").valid, "el plugin la acepta para su equipo");
    check (! tx::lic::verify (text, pu, "channelstrip", "AAAA-AAAA-AAAA-AAAA").valid, "no vale para otro equipo");
    check (! tx::lic::verify (text, pu, "trigger", "SXZC-2HC2-QMRU-WV7N").valid, "no vale para otro producto");
    check (! tx::lic::verify (text.replace ("Profesor", "Comercial"), pu, "channelstrip", "SXZC-2HC2-QMRU-WV7N").valid, "detecta una licencia manipulada");
    check (txissue::describe (text, pu).startsWith (T ("VÁLIDA")), "describe una licencia valida");
    check (dir.getChildFile ("licencias-emitidas.csv").loadFileAsString().contains ("SXZC-2HC2-QMRU-WV7N"), "anota el registro csv");

    // Clave privada que no corresponde a la publica: debe rechazarse
    String pu2, pr2;
    tx::lic::generateKeys (pu2, pr2);
    rq.privateKeyText = pr2;
    const auto bad = txissue::issue (rq);
    check (! bad.isEmpty() && ! bad[0].ok, "rechaza una clave privada que no es la de los plugins");

    dir.deleteRecursively();
    std::cout << (fails == 0 ? "TODO CORRECTO\n" : "HAY FALLOS\n");
    return fails == 0 ? 0 : 1;
}

class LicenciasApp : public JUCEApplication
{
public:
    const String getApplicationName() override    { return "TxSound Licencias"; }
    const String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override    { return true; }

    void initialise (const String& cmd) override
    {
        const auto args = StringArray::fromTokens (cmd, true);
        if (args.contains ("--autotest")) { setApplicationReturnValue (runAutotest()); quit(); return; }

        window = std::make_unique<Window>();
        const int i = args.indexOf ("--snapshot");
        if (i >= 0 && i + 1 < args.size())
        {
            window->content->writeSnapshot (File::getCurrentWorkingDirectory().getChildFile (args[i + 1].unquoted()));
            quit();
        }
    }

    void shutdown() override { window.reset(); }
    void systemRequestedQuit() override { quit(); }

private:
    struct Window : DocumentWindow
    {
        Window() : DocumentWindow ("TxSound Licencias", txui::bgBottom, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            content = new MainComponent();
            setContentOwned (content, true);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }
        void closeButtonPressed() override { JUCEApplication::getInstance()->systemRequestedQuit(); }
        MainComponent* content = nullptr;
    };

    std::unique_ptr<Window> window;
};

START_JUCE_APPLICATION (LicenciasApp)
