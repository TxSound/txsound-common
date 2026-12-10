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

    // Paleta azul noche (como la app anterior de Connect)
    const Colour bg1 { 0xff0a1020 }, bg2 { 0xff0d1b36 };
    const Colour field { 0xff121829 }, line { 0xff232b40 }, txt { 0xffe8edf7 }, dim { 0xff8a95ab };
    const Colour blue1 { 0xff4b8bff }, blue2 { 0xff2a62e8 }, good { 0xff3ddc97 }, bad { 0xffff6b6b }, amber { 0xfff2b23c };

    struct LicLaf : LookAndFeel_V4
    {
        LicLaf()
        {
            setColour (PopupMenu::backgroundColourId, Colour (0xff141b2e));
            setColour (PopupMenu::textColourId, txt);
            setColour (PopupMenu::highlightedBackgroundColourId, blue2);
            setColour (AlertWindow::backgroundColourId, Colour (0xff141b2e));
            setColour (AlertWindow::textColourId, txt);
            setColour (TextEditor::textColourId, txt);
            setColour (TextEditor::highlightColourId, blue2.withAlpha (0.5f));
            setColour (CaretComponent::caretColourId, blue1);
        }

        void drawButtonBackground (Graphics& g, Button& b, const Colour&, bool hover, bool down) override
        {
            auto r = b.getLocalBounds().toFloat().reduced (0.5f);
            const bool primary = (bool) b.getProperties().getWithDefault ("primary", false);
            const bool on = b.getToggleState() || primary;
            if (on)
            {
                g.setGradientFill (ColourGradient (blue1, 0, r.getY(), blue2, 0, r.getBottom(), false));
                g.fillRoundedRectangle (r, 12.0f);
                if (hover || down) { g.setColour (Colours::white.withAlpha (down ? 0.16f : 0.08f)); g.fillRoundedRectangle (r, 12.0f); }
            }
            else
            {
                g.setColour (field.brighter (hover ? 0.12f : 0.0f));
                g.fillRoundedRectangle (r, 12.0f);
                g.setColour (line);
                g.drawRoundedRectangle (r, 12.0f, 1.0f);
            }
        }

        Font getTextButtonFont (TextButton& b, int) override
        {
            return FontOptions ((bool) b.getProperties().getWithDefault ("primary", false) ? 16.0f : 14.0f,
                                (b.getToggleState() || (bool) b.getProperties().getWithDefault ("primary", false)) ? Font::bold : Font::plain);
        }

        void drawButtonText (Graphics& g, TextButton& b, bool, bool) override
        {
            g.setFont (getTextButtonFont (b, b.getHeight()));
            g.setColour (txt);
            g.drawText (b.getButtonText(), b.getLocalBounds(), Justification::centred);
        }

        void fillTextEditorBackground (Graphics& g, int w, int h, TextEditor&) override
        {
            g.setColour (field);
            g.fillRoundedRectangle (0, 0, (float) w, (float) h, 12.0f);
        }

        void drawTextEditorOutline (Graphics& g, int w, int h, TextEditor& e) override
        {
            g.setColour (e.hasKeyboardFocus (true) ? blue1 : line);
            g.drawRoundedRectangle (0.5f, 0.5f, (float) w - 1.0f, (float) h - 1.0f, 12.0f, 1.0f);
        }
    };

    /** Indicador de estado de la clave (arriba a la derecha). */
    struct Pill : Component, SettableTooltipClient
    {
        String text; Colour colour = good;
        std::function<void()> onClick;
        void paint (Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (colour.withAlpha (0.14f));
            g.fillRoundedRectangle (r, r.getHeight() / 2);
            g.setColour (colour.withAlpha (0.7f));
            g.drawRoundedRectangle (r, r.getHeight() / 2, 1.0f);
            g.setColour (colour);
            g.setFont (FontOptions (13.0f, Font::bold));
            g.drawText (T ("●  ") + text, getLocalBounds(), Justification::centred);
        }
        void mouseUp (const MouseEvent& e) override { if (e.mouseWasClicked() && onClick) onClick(); }
        MouseCursor getMouseCursor() override { return MouseCursor::PointingHandCursor; }
    };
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
        keyPath = settings->getValue ("keyPath", defaultKeyFile().getFullPathName());
        outFolder = settings->getValue ("outFolder", defaultOutFolder().getFullPathName());

        auto section = [this] (Label& l, const String& t)
        {
            l.setText (t, dontSendNotification);
            l.setColour (Label::textColourId, dim);
            l.setFont (FontOptions (12.0f, Font::bold));
            addAndMakeVisible (l);
        };
        auto edit = [this] (TextEditor& e, const String& hint, float size = 15.0f)
        {
            e.setFont (FontOptions (size));
            e.setTextToShowWhenEmpty (hint, dim.withAlpha (0.6f));
            e.setIndents (14, 0);
            e.setJustification (Justification::centredLeft);
            e.setColour (TextEditor::backgroundColourId, Colours::transparentBlack);
            addAndMakeVisible (e);
        };

        addAndMakeVisible (pill);
        pill.onClick = [this] { chooseKey(); };

        section (lName, "TITULAR");
        edit (nameEdit, T ("p. ej. Ana López – Ondas 2027"));
        section (lEmail, T ("CORREO (OPCIONAL)"));
        edit (emailEdit, "alumno@correo.com");

        section (lId, "ID DEL EQUIPO");
        edit (idEdit, "XXXX-XXXX-XXXX-XXXX", 15.0f);
        addAndMakeVisible (pasteBtn);   pasteBtn.setButtonText ("Pegar");
        pasteBtn.onClick = [this] { idEdit.setText (SystemClipboard::getTextFromClipboard().trim(), true); };
        addAndMakeVisible (teamsBtn);   teamsBtn.setButtonText (T ("Equipos ▾"));
        teamsBtn.onClick = [this] { showTeams(); };
        addAndMakeVisible (idHint);
        idHint.setText (T ("Lo copia el usuario con «Copiar ID» en la ventana Licencia de cualquier plugin TxSound."), dontSendNotification);
        idHint.setColour (Label::textColourId, dim);
        idHint.setFont (FontOptions (12.5f));

        section (lValid, "VALIDEZ");
        const std::pair<const char*, int> valid[] = { { "6 meses", 6 }, { "12 meses", 12 }, { "24 meses", 24 }, { "Perpetua", 0 } };
        const int lastMonths = settings->getIntValue ("months", 0);
        for (auto& v : valid)
        {
            auto* b = validBtns.add (new TextButton (v.first));
            b->setClickingTogglesState (true);
            b->setRadioGroupId (101);
            b->getProperties().set ("months", v.second);
            b->setToggleState (v.second == lastMonths, dontSendNotification);
            addAndMakeVisible (b);
        }

        section (lProd, "PLUGINS");
        int n = 0;
        const auto* p = txissue::products (n);
        for (int i = 0; i < n; ++i)
        {
            auto* b = prodBtns.add (new TextButton (T (p[i].label)));
            b->setClickingTogglesState (true);
            b->getProperties().set ("id", String (p[i].id));
            b->setToggleState (settings->getValue ("prod_" + String (p[i].id), i == 0 ? "1" : "0") == "1", dontSendNotification);
            b->onClick = [this] { syncAll(); };
            addAndMakeVisible (b);
        }
        addAndMakeVisible (allBtn);
        allBtn.setButtonText ("Todos");
        allBtn.setClickingTogglesState (true);
        allBtn.onClick = [this] { for (auto* b : prodBtns) b->setToggleState (allBtn.getToggleState(), dontSendNotification); };
        syncAll();

        addAndMakeVisible (genBtn);
        genBtn.setButtonText ("Generar licencia");
        genBtn.getProperties().set ("primary", true);
        genBtn.onClick = [this] { create ({}); };

        addAndMakeVisible (out);
        out.setMultiLine (true);
        out.setReadOnly (true);
        out.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 12.5f, Font::plain));
        out.setIndents (12, 8);
        out.setColour (TextEditor::backgroundColourId, Colours::transparentBlack);
        out.setScrollbarsShown (true);

        addAndMakeVisible (mailBtn);   mailBtn.setButtonText ("Correo");
        mailBtn.setTooltip (T ("Abre un correo nuevo y muestra el archivo .txlic para adjuntarlo"));
        mailBtn.onClick = [this] { openMail(); };
        addAndMakeVisible (copyBtn);   copyBtn.setButtonText ("Copiar");
        copyBtn.setTooltip ("Copia el texto de la licencia");
        copyBtn.onClick = [this] { SystemClipboard::copyTextToClipboard (lastText); };

        section (lLast, T ("ÚLTIMAS EMITIDAS"));
        addAndMakeVisible (lastLine);
        lastLine.setColour (Label::textColourId, txt);
        lastLine.setFont (FontOptions (13.0f));
        addAndMakeVisible (folderBtn); folderBtn.setButtonText ("Carpeta");
        folderBtn.onClick = [this] { chooseOut(); };
        addAndMakeVisible (logBtn);    logBtn.setButtonText ("Registro");
        logBtn.onClick = [this] { auto f = logFile(); if (f.existsAsFile()) f.startAsProcess(); else say (T ("Todavía no hay licencias emitidas.")); };

        refreshKeyStatus();
        refreshLast();
        setSize (600, 820);
    }

    ~MainComponent() override { setLookAndFeel (nullptr); }

    void paint (Graphics& g) override
    {
        g.setGradientFill (ColourGradient (bg2, 0, 0, bg1, (float) getWidth(), (float) getHeight(), false));
        g.fillAll();

        // Logotipo
        auto logo = Rectangle<float> (32, 24, 56, 56);
        g.setColour (Colour (0xff05080f));
        g.fillEllipse (logo);
        g.setColour (blue1);
        g.drawEllipse (logo.reduced (1.5f), 2.0f);
        g.setColour (txt);
        g.setFont (FontOptions (19.0f, Font::bold));
        g.drawText ("TX", logo.toNearestInt(), Justification::centred);

        g.setFont (FontOptions (24.0f, Font::bold));
        g.drawText ("TXSOUND LICENCIAS", 100, 24, 330, 32, Justification::centredLeft);
        g.setColour (dim);
        g.setFont (FontOptions (13.5f));
        g.drawText ("Licencias para los plugins TxSound", 100, 54, 330, 20, Justification::centredLeft);

        g.setColour (line);
        g.fillRect (0, 92, getWidth(), 1);
        g.fillRect (32, getHeight() - 78, getWidth() - 64, 1);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (32, 0);
        pill.setBounds (getWidth() - 32 - 132, 38, 132, 30);
        r.removeFromTop (110);

        {   // titular + correo
            auto row = r.removeFromTop (18 + 46);
            auto left = row.removeFromLeft (row.getWidth() * 55 / 100 - 6);
            row.removeFromLeft (12);
            lName.setBounds (left.removeFromTop (18)); nameEdit.setBounds (left);
            lEmail.setBounds (row.removeFromTop (18)); emailEdit.setBounds (row);
        }
        r.removeFromTop (14);
        {   // id del equipo
            lId.setBounds (r.removeFromTop (18));
            auto row = r.removeFromTop (46);
            teamsBtn.setBounds (row.removeFromRight (110)); row.removeFromRight (8);
            pasteBtn.setBounds (row.removeFromRight (84)); row.removeFromRight (8);
            idEdit.setBounds (row);
            idHint.setBounds (r.removeFromTop (28));
        }
        r.removeFromTop (6);
        {   // validez
            lValid.setBounds (r.removeFromTop (18));
            auto row = r.removeFromTop (38);
            const int w = (row.getWidth() - 3 * 8) / 4;
            for (auto* b : validBtns) { b->setBounds (row.removeFromLeft (w)); row.removeFromLeft (8); }
        }
        r.removeFromTop (16);
        {   // plugins: 4 por fila
            lProd.setBounds (r.removeFromTop (18));
            const int w = (r.getWidth() - 3 * 8) / 4;
            Array<TextButton*> all;
            for (auto* b : prodBtns) all.add (b);
            all.add (&allBtn);
            for (int i = 0; i < all.size(); i += 4)
            {
                auto row = r.removeFromTop (38);
                for (int j = i; j < jmin (i + 4, all.size()); ++j) { all[j]->setBounds (row.removeFromLeft (w)); row.removeFromLeft (8); }
                r.removeFromTop (8);
            }
        }
        r.removeFromTop (6);
        genBtn.setBounds (r.removeFromTop (50));
        r.removeFromTop (14);
        {
            auto bottom = r.removeFromBottom (r.getHeight()).withTrimmedBottom (88);
            auto btnRow = bottom.removeFromBottom (34);
            bottom.removeFromBottom (8);
            out.setBounds (bottom);
            copyBtn.setBounds (btnRow.removeFromRight (100)); btnRow.removeFromRight (8);
            mailBtn.setBounds (btnRow.removeFromRight (100));
        }
        {
            auto foot = getLocalBounds().reduced (32, 0).removeFromBottom (68);
            auto btns = foot.removeFromRight (190);
            logBtn.setBounds (btns.removeFromRight (92).withSizeKeepingCentre (92, 34)); btns.removeFromRight (8);
            folderBtn.setBounds (btns.removeFromRight (90).withSizeKeepingCentre (90, 34));
            lLast.setBounds (foot.removeFromTop (30).withTrimmedTop (12));
            lastLine.setBounds (foot.removeFromTop (22));
        }
    }

    void writeSnapshot (const File& f)
    {
        nameEdit.setText (T ("Ana López – Ondas 2027"));
        emailEdit.setText ("ana@ondas.es");
        idEdit.setText ("SXZC-2HC2-QMRU-WV7N");
        for (auto* b : validBtns) b->setToggleState (b->getButtonText() == "12 meses", dontSendNotification);
        for (auto* b : prodBtns) b->setToggleState (b->getButtonText() == "Strip" || b->getButtonText() == "Smooth", dontSendNotification);
        syncAll();
        out.setText (T ("✓ channelstrip → C:\\TxSound\\Licencias\\Ana López – Ondas 2027 - channelstrip.txlic\n✓ smooth → C:\\TxSound\\Licencias\\Ana López – Ondas 2027 - smooth.txlic"));
        lastLine.setText (T ("Chema - TXSOUNDMADRID  ·  todos  ·  perpetua  ·  2026-12-04"), dontSendNotification);
        auto img = createComponentSnapshot (getLocalBounds(), true, 1.0f);
        f.deleteFile();
        FileOutputStream os (f);
        PNGImageFormat().writeImageToStream (img, os);
    }

private:
    File logFile() const { return File (outFolder).getChildFile ("licencias-emitidas.csv"); }
    File teamsFile() const { return File (outFolder).getChildFile ("equipos.csv"); }

    void say (const String& s) { out.setText (s, dontSendNotification); }

    void syncAll()
    {
        bool every = true;
        for (auto* b : prodBtns) every = every && b->getToggleState();
        allBtn.setToggleState (every, dontSendNotification);
    }

    void refreshKeyStatus()
    {
        keyOk = false;
        const File f (keyPath);
        if (! f.existsAsFile())
        {
            pill.text = "Elegir clave"; pill.colour = bad;
            pill.setTooltip ("No se encuentra " + f.getFullPathName() + ". Pulsa para elegir txsound-privada.txkey (p. ej. en tu USB).");
        }
        else
        {
            RSAKey priv (f.loadFileAsString().trim());
            if (! priv.isValid()) { pill.text = T ("Clave no válida"); pill.colour = bad; }
            else
            {
                tx::lic::Info t;
                t.product = "prueba"; t.name = "x"; t.email = "x"; t.type = "x"; t.issued = "2000-01-01";
                t.machines.add ("AAAA-AAAA-AAAA-AAAA");
                const bool match = tx::lic::verify (tx::lic::sign (t, priv), tx::lic::publicKeyText, "prueba", "AAAA-AAAA-AAAA-AAAA").valid;
                keyOk = true;
                pill.text = match ? "Clave lista" : "Clave distinta";
                pill.colour = match ? good : amber;
                pill.setTooltip (match ? f.getFullPathName()
                                       : T ("Esta clave privada NO corresponde a la clave pública que llevan los plugins: las licencias no serían válidas."));
            }
        }
        pill.repaint();
    }

    void refreshLast()
    {
        String last;
        if (logFile().existsAsFile())
        {
            auto lines = StringArray::fromLines (logFile().loadFileAsString());
            lines.removeEmptyStrings();
            if (lines.size() > 1)
            {
                // fecha;producto;nombre;email;tipo;caduca;equipos;archivo
                auto c = StringArray::fromTokens (lines[lines.size() - 1], ";", "");
                if (c.size() >= 7) last = c[2] + "  ·  " + c[1] + "  ·  " + c[5] + "  ·  " + c[0];
            }
        }
        lastLine.setText (last.isEmpty() ? T ("Todavía no hay licencias emitidas.") : last, dontSendNotification);
    }

    //------------------------------------------------------------------ equipos
    StringArray readTeams() const   // "nombre;ID"
    {
        StringArray a;
        if (teamsFile().existsAsFile()) a = StringArray::fromLines (teamsFile().loadFileAsString());
        a.removeEmptyStrings();
        return a;
    }

    void showTeams()
    {
        auto teams = readTeams();
        PopupMenu m;
        for (int i = 0; i < teams.size(); ++i)
            m.addItem (100 + i, teams[i].upToFirstOccurrenceOf (";", false, false) + "   " + teams[i].fromFirstOccurrenceOf (";", false, false));
        if (! teams.isEmpty()) m.addSeparator();
        m.addItem (1, T ("Este equipo (") + SystemStats::getComputerName() + ")");
        m.addItem (2, T ("Guardar el ID actual en «Mis equipos»…"));
        if (! teams.isEmpty()) m.addItem (3, T ("Crear licencias para todos mis equipos"));

        m.showMenuAsync (PopupMenu::Options().withTargetComponent (teamsBtn), [this, teams] (int r)
        {
            if (r >= 100) idEdit.setText (teams[r - 100].fromFirstOccurrenceOf (";", false, false));
            else if (r == 1) idEdit.setText (tx::lic::machineCode());
            else if (r == 2) saveTeam();
            else if (r == 3) create (teams);
        });
    }

    void saveTeam()
    {
        String why;
        const auto id = txissue::normaliseMachine (idEdit.getText(), why);
        if (id.isEmpty()) { say (T ("✗ ") + (why.isEmpty() ? T ("Primero escribe o pega el ID del equipo.") : why)); return; }
        auto* w = new AlertWindow (T ("Guardar equipo"), T ("Nombre del equipo (p. ej. TXSOUNDMADRID, Cantabria, portátil):"), MessageBoxIconType::NoIcon);
        w->addTextEditor ("n", SystemStats::getComputerName());
        w->addButton ("Guardar", 1, KeyPress (KeyPress::returnKey));
        w->addButton ("Cancelar", 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([this, w, id] (int res)
        {
            if (res == 1)
            {
                const auto name = w->getTextEditorContents ("n").trim().removeCharacters (";\r\n");
                if (name.isNotEmpty())
                {
                    auto teams = readTeams();
                    for (int i = teams.size(); --i >= 0;)
                        if (teams[i].fromFirstOccurrenceOf (";", false, false) == id) teams.remove (i);
                    teams.add (name + ";" + id);
                    File (outFolder).createDirectory();
                    teamsFile().replaceWithText (teams.joinIntoString ("\n") + "\n");
                    say (T ("✓ Guardado «") + name + "» en " + teamsFile().getFullPathName());
                }
            }
        }), true);
    }

    //------------------------------------------------------------------ elegir clave / carpeta
    void chooseKey()
    {
        chooser = std::make_unique<FileChooser> ("Clave privada de TxSound (txsound-privada.txkey)", File (keyPath), "*.txkey;*.*");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& c)
        {
            if (c.getResult() == File()) return;
            keyPath = c.getResult().getFullPathName();
            settings->setValue ("keyPath", keyPath);
            settings->saveIfNeeded();
            refreshKeyStatus();
        });
    }

    void chooseOut()
    {
        chooser = std::make_unique<FileChooser> ("Carpeta de salida (aquí se guardan las licencias, el registro y «Mis equipos»)", File (outFolder));
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [this] (const FileChooser& c)
        {
            if (c.getResult() == File()) return;
            outFolder = c.getResult().getFullPathName();
            settings->setValue ("outFolder", outFolder);
            settings->saveIfNeeded();
            refreshLast();
            say (T ("Carpeta de salida: ") + outFolder);
        });
    }

    //------------------------------------------------------------------ emitir
    void create (const StringArray& teams)   // teams vacio = usar el ID escrito
    {
        refreshKeyStatus();
        if (! keyOk) { say (T ("✗ Falta la clave privada. Pulsa «Elegir clave» (arriba a la derecha) y selecciona txsound-privada.txkey.")); return; }
        if (nameEdit.getText().trim().isEmpty() && teams.isEmpty()) { say (T ("✗ Escribe el titular.")); return; }

        // equipos a emitir: cada entrada es una licencia
        Array<std::pair<String, String>> jobs;   // nombre del archivo/titular, ID
        if (teams.isEmpty())
        {
            StringArray machines;
            String why;
            const auto m = txissue::normaliseMachine (idEdit.getText(), why);
            if (m.isEmpty()) { say (T ("✗ ") + (why.isEmpty() ? T ("Pega el ID del equipo (botón «Copiar ID» del plugin).") : why)); return; }
            jobs.add ({ nameEdit.getText().trim(), m });
        }
        else
        {
            const auto owner = nameEdit.getText().trim();
            for (auto& t : teams)
                jobs.add ({ (owner.isEmpty() ? String() : owner + " - ") + t.upToFirstOccurrenceOf (";", false, false),
                            t.fromFirstOccurrenceOf (";", false, false) });
        }

        int months = 0;
        for (auto* b : validBtns) if (b->getToggleState()) months = (int) b->getProperties()["months"];
        StringArray ids;
        for (auto* b : prodBtns) if (b->getToggleState()) ids.add (b->getProperties()["id"].toString());
        if (ids.isEmpty()) { say (T ("✗ Elige al menos un plugin.")); return; }

        String report;
        lastText.clear();
        lastFile = File();
        for (auto& job : jobs)
        {
            txissue::Request rq;
            rq.privateKeyText = File (keyPath).loadFileAsString();
            rq.publicKeyText = tx::lic::publicKeyText;
            rq.name = job.first; rq.email = emailEdit.getText();
            rq.type = months == 0 ? String ("Perpetua") : String (months) + " meses";
            rq.months = months;
            rq.machines.add (job.second);
            rq.productIds = ids;
            rq.outFolder = File (outFolder);
            for (const auto& r : txissue::issue (rq))
            {
                if (r.ok)
                {
                    report << T ("✓ ") << r.product << " → " << r.file.getFullPathName() << "\n";
                    lastText << r.file.loadFileAsString() << "\n";
                    lastFile = r.file;
                }
                else report << T ("✗ ") << (r.product.isEmpty() ? String() : r.product + ": ") << r.message << "\n";
            }
        }
        say (report.trim());
        settings->setValue ("months", months);
        for (auto* b : prodBtns) settings->setValue ("prod_" + b->getProperties()["id"].toString(), b->getToggleState() ? "1" : "0");
        settings->saveIfNeeded();
        refreshLast();
    }

    void openMail()
    {
        if (lastFile == File()) { say (T ("Primero genera una licencia.")); return; }
        lastFile.revealToUser();
        URL u ("mailto:" + emailEdit.getText().trim());
        u = u.withParameter ("subject", T ("Tu licencia TxSound"))
             .withParameter ("body", T ("Hola:\n\nAdjunto tu licencia de TxSound (archivo .txlic). En el plugin: Licencia → Cargar archivo de licencia… y elige el archivo.\n\nUn saludo."));
        u.launchInDefaultBrowser();
    }

    LicLaf laf;
    TooltipWindow tooltips { this, 400 };
    std::unique_ptr<PropertiesFile> settings;
    std::unique_ptr<FileChooser> chooser;
    String keyPath, outFolder, lastText;
    File lastFile;
    bool keyOk = false;

    Pill pill;
    Label lName, lEmail, lId, lValid, lProd, lLast, idHint, lastLine;
    TextEditor nameEdit, emailEdit, idEdit, out;
    OwnedArray<TextButton> validBtns, prodBtns;
    TextButton pasteBtn, teamsBtn, allBtn, genBtn, mailBtn, copyBtn, folderBtn, logBtn;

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
    check (txissue::productIdFor ("Strip") == "channelstrip" && txissue::productIdFor ("Mi Plugin 2") == "miplugin2", "ids de producto");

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

    // Validez
    check (! text.contains ("caduca="), "perpetua: formato original (compatible con plugins anteriores)");
    check (txissue::expiryAfter (12, Time (2026, 11, 10, 0, 0)) == "2027-12-10", "caducidad a 12 meses");
    check (txissue::expiryAfter (6, Time (2026, 6, 31, 0, 0)) == "2027-01-31" && txissue::expiryAfter (6, Time (2026, 7, 31, 0, 0)) == "2027-02-28", "ajuste a fin de mes");
    {
        auto rq2 = rq; rq2.productIds = { "channelstrip" }; rq2.months = 6; rq2.name = "Con caducidad";
        const auto r2 = txissue::issue (rq2);
        const auto t2 = r2[0].file.loadFileAsString();
        check (r2[0].ok && t2.contains ("caduca=") && tx::lic::verify (t2, pu, "channelstrip", "SXZC-2HC2-QMRU-WV7N").valid, "licencia con caducidad valida");
        check (! tx::lic::verify (t2.replace (tx::lic::verify (t2, pu, "channelstrip", "SXZC-2HC2-QMRU-WV7N").expires, "2099-01-01"), pu, "channelstrip", "SXZC-2HC2-QMRU-WV7N").valid, "no se puede alargar la caducidad");

        tx::lic::Info old; old.product = "channelstrip"; old.name = "x"; old.email = "x"; old.type = "x";
        old.issued = "2020-01-01"; old.expires = "2021-01-01"; old.machines.add ("SXZC-2HC2-QMRU-WV7N");
        const auto exp = tx::lic::verify (tx::lic::sign (old, RSAKey (pr)), pu, "channelstrip", "SXZC-2HC2-QMRU-WV7N");
        check (! exp.valid && exp.error.contains ("caducó"), "rechaza una licencia caducada");
    }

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
        Window() : DocumentWindow ("TxSound Licencias", Colour (0xff0a1020), DocumentWindow::allButtons)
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
