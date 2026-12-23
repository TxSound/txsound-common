// TxSound Licencias v2 — app emisora de licencias de toda la suite TxSound.
// Portatil: un solo .exe; sus datos viven en la MISMA carpeta que el .exe (pensado para una carpeta
// sincronizada con Google Drive/OneDrive compartida por TXSOUNDMADRID y TXSOUND-PCRAMALES, o un USB):
//
//   TxSound Licencias.exe
//   TxSound_clave_privada.txkey   clave privada CIFRADA (Argon2id + XChaCha20-Poly1305)
//   equipos.json                  "Mis equipos"
//   emitidas.csv                  registro de licencias emitidas (UTF-8, separador ';')
//   Licencias\*.txlic             una copia de cada licencia emitida
//
// Linea de ordenes:
//   --autotest            prueba completa sin interfaz (CI); codigo de salida 0 = bien
//   --snapshot <png>      guarda una captura de la ventana (documentacion / revision)
//   --id                  escribe el ID de este equipo en id-equipo.txt junto al .exe
#include <algorithm>
#include <cctype>
#include <cstring>
#include <set>

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_data_structures/juce_data_structures.h>

#include "TxIssuer.h"
#include "TxLicence.h"
#include "TxPublicKey.h"
#include "Logo.h"

using namespace juce;

namespace
{
String T (const char* utf8) { return String::fromUTF8 (utf8); }
String U (const std::string& s) { return String::fromUTF8 (s.c_str()); }
std::string S (const String& s) { return s.toStdString(); }   // juce::String -> UTF-8

const Colour bg1 { 0xff0a1020 }, bg2 { 0xff0d1b36 };
const Colour field { 0xff121829 }, line { 0xff232b40 }, txt { 0xffe8edf7 }, dim { 0xff8a95ab };
const Colour blue1 { 0xff4b8bff }, blue2 { 0xff2a62e8 }, good { 0xff3ddc97 }, bad { 0xffff6b6b }, amber { 0xfff2b23c };

bool embeddedKeyPresent()
{
    for (auto b : txlic::kPublicKey) if (b != 0) return true;
    return false;
}

// ---------------------------------------------------------------- carpeta de datos (portatil)
File dataFolder()
{
    if (auto env = SystemStats::getEnvironmentVariable ("TXLICENCIAS_DATA", {}); env.isNotEmpty())
        return File (env);
    auto dir = File::getSpecialLocation (File::currentExecutableFile).getParentDirectory();
    if (dir.hasWriteAccess()) return dir;
    return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("TxSound Licencias");
}

String percentEncode (const String& s)
{
    String out;
    const char* p = s.toRawUTF8();
    for (; *p; ++p)
    {
        const auto c = (unsigned char) *p;
        if (std::isalnum (c) || c == '-' || c == '_' || c == '.' || c == '~') out << (char) c;
        else out << "%" << String::toHexString ((int) c).paddedLeft ('0', 2).toUpperCase();
    }
    return out;
}

String csvField (String s)
{
    s = s.replace ("\"", "\"\"");
    return s.containsAnyOf (";\"\n\r") ? "\"" + s + "\"" : s;
}

// ---------------------------------------------------------------- Mis equipos
struct Team { String name; String id; };

struct Teams
{
    File file;
    Array<Team> list;

    void load()
    {
        list.clear();
        auto v = JSON::parse (file);
        if (auto* a = v.getArray())
            for (auto& e : *a)
                list.add ({ e["name"].toString(), e["id"].toString() });
    }
    bool save() const
    {
        Array<var> a;
        for (auto& t : list)
        {
            auto* o = new DynamicObject();
            o->setProperty ("name", t.name);
            o->setProperty ("id", t.id);
            a.add (var (o));
        }
        return file.replaceWithText (JSON::toString (var (a), false), false, false, "\r\n");
    }
    String nameFor (const txlic::Machine& m) const
    {
        for (auto& t : list)
        {
            txlic::Machine x;
            if (txlic::parseMachineId (S (t.id), x) && txlic::machinesMatch (x, m)) return t.name;
        }
        return {};
    }
};

// ---------------------------------------------------------------- aspecto
struct LicLaf : LookAndFeel_V4
{
    LicLaf()
    {
        setColour (PopupMenu::backgroundColourId, Colour (0xff141b2e));
        setColour (PopupMenu::textColourId, txt);
        setColour (PopupMenu::highlightedBackgroundColourId, blue2);
        setColour (PopupMenu::highlightedTextColourId, Colours::white);
        setColour (AlertWindow::backgroundColourId, Colour (0xff141b2e));
        setColour (AlertWindow::textColourId, txt);
        setColour (AlertWindow::outlineColourId, line);
        setColour (TextEditor::textColourId, txt);
        setColour (TextEditor::backgroundColourId, field);
        setColour (TextEditor::outlineColourId, line);
        setColour (TextEditor::focusedOutlineColourId, blue1);
        setColour (TextEditor::highlightColourId, blue2.withAlpha (0.5f));
        setColour (CaretComponent::caretColourId, blue1);
        setColour (Label::textColourId, txt);
        setColour (TextButton::textColourOffId, txt);
        setColour (TextButton::textColourOnId, txt);
        setColour (ScrollBar::thumbColourId, line.brighter (0.3f));
        setColour (TooltipWindow::backgroundColourId, Colour (0xff141b2e));
        setColour (TooltipWindow::textColourId, txt);
        setColour (TooltipWindow::outlineColourId, line);
    }

    void drawButtonBackground (Graphics& g, Button& b, const Colour&, bool hover, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool primary = (bool) b.getProperties().getWithDefault ("primary", false);
        const bool on = b.getToggleState() || primary;
        const float rad = jmin (14.0f, r.getHeight() / 2.0f);
        if (on)
        {
            g.setGradientFill (ColourGradient (blue1, 0, r.getY(), blue2, 0, r.getBottom(), false));
            g.fillRoundedRectangle (r, rad);
            if (hover || down) { g.setColour (Colours::white.withAlpha (down ? 0.16f : 0.08f)); g.fillRoundedRectangle (r, rad); }
        }
        else
        {
            g.setColour (field.brighter (hover ? 0.15f : 0.0f));
            g.fillRoundedRectangle (r, rad);
            g.setColour (line.brighter (hover ? 0.3f : 0.0f));
            g.drawRoundedRectangle (r, rad, 1.0f);
        }
        if (! b.isEnabled()) { g.setColour (bg1.withAlpha (0.5f)); g.fillRoundedRectangle (r, rad); }
    }

    Font getTextButtonFont (TextButton& b, int) override
    {
        const bool primary = (bool) b.getProperties().getWithDefault ("primary", false);
        return FontOptions (primary ? 16.5f : 14.0f, (b.getToggleState() || primary) ? Font::bold : Font::plain);
    }

    void drawButtonText (Graphics& g, TextButton& b, bool, bool) override
    {
        g.setFont (getTextButtonFont (b, b.getHeight()));
        g.setColour (b.isEnabled() ? txt : dim);
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (6, 0), Justification::centred, 1, 0.8f);
    }

    void fillTextEditorBackground (Graphics& g, int w, int h, TextEditor&) override
    {
        g.setColour (field);
        g.fillRoundedRectangle (0, 0, (float) w, (float) h, 14.0f);
    }

    void drawTextEditorOutline (Graphics& g, int w, int h, TextEditor& e) override
    {
        g.setColour (e.hasKeyboardFocus (true) && ! e.isReadOnly() ? blue1 : line);
        g.drawRoundedRectangle (0.5f, 0.5f, (float) w - 1.0f, (float) h - 1.0f, 14.0f, 1.0f);
    }

    void drawAlertBox (Graphics& g, AlertWindow& w, const Rectangle<int>& textArea, TextLayout& tl) override
    {
        g.setColour (Colour (0xff141b2e));
        g.fillRoundedRectangle (w.getLocalBounds().toFloat(), 16.0f);
        g.setColour (line);
        g.drawRoundedRectangle (w.getLocalBounds().toFloat().reduced (0.5f), 16.0f, 1.0f);
        tl.draw (g, textArea.withTrimmedLeft (8).toFloat());
    }
};

struct Pill : Component, SettableTooltipClient
{
    String text; Colour colour = amber;
    std::function<void()> onClick;
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (colour.withAlpha (0.14f));
        g.fillRoundedRectangle (r, r.getHeight() / 2);
        g.setColour (colour.withAlpha (0.75f));
        g.drawRoundedRectangle (r, r.getHeight() / 2, 1.0f);
        g.setColour (colour);
        g.setFont (FontOptions (13.0f, Font::bold));
        g.drawText (T ("●  ") + text, getLocalBounds(), Justification::centred);
    }
    void mouseUp (const MouseEvent& e) override { if (e.mouseWasClicked() && onClick) onClick(); }
    MouseCursor getMouseCursor() override { return MouseCursor::PointingHandCursor; }
};

//==============================================================================
class MainComponent : public Component
{
public:
    MainComponent()
    {
        setLookAndFeel (&laf);
        data = dataFolder();
        data.createDirectory();
        teams.file = data.getChildFile ("equipos.json");
        teams.load();

        PropertiesFile::Options o;
        o.applicationName = "TxSound Licencias";
        o.filenameSuffix = ".ajustes";
        settings = std::make_unique<PropertiesFile> (data.getChildFile ("TxSound Licencias.ajustes"), o);
        keyFile = resolveKeyPath (settings->getValue ("clave", "TxSound_clave_privada.txkey"));

        auto section = [this] (Label& l, const String& t)
        {
            l.setText (t, dontSendNotification);
            l.setColour (Label::textColourId, dim);
            l.setFont (FontOptions (12.0f, Font::bold));
            l.setBorderSize ({ 0, 4, 0, 0 });
            addAndMakeVisible (l);
        };
        auto edit = [this] (TextEditor& e, const String& hint, float size = 15.0f)
        {
            e.setFont (FontOptions (size));
            e.setTextToShowWhenEmpty (hint, dim.withAlpha (0.6f));
            e.setIndents (14, 0);
            e.setJustification (Justification::centredLeft);
            addAndMakeVisible (e);
        };

        addAndMakeVisible (pill);
        pill.onClick = [this] { keyMenu(); };

        section (lType, "TIPO DE LICENCIA");
        const std::pair<const char*, const char*> types[] = {
            { "edu",      "Gratuita y perpetua, hasta 2 equipos, solo ediciones EDU" },
            { "pro",      "La de pago: ediciones Pro y Connect" },
            { "cortesia", "Funciona como la Pro, a nombre del destinatario" },
            { "lote",     "Para centros: varios códigos EDU de una vez, uno por puesto, sin atarlos a un equipo" } };
        for (auto& ty : types)
        {
            auto* b = typeBtns.add (new TextButton (T (txlic::typeName (ty.first))));
            b->setTooltip (T (ty.second));
            b->setClickingTogglesState (true);
            b->setRadioGroupId (102);
            b->getProperties().set ("type", String (ty.first));
            b->onClick = [this, b] { if (b->getToggleState()) typeChanged(); };
            addAndMakeVisible (b);
        }
        section (lCount, T ("CÓDIGOS"));
        edit (countEdit, "20");
        countEdit.setInputRestrictions (3, "0123456789");
        countEdit.setText ("20", false);
        countEdit.setJustification (Justification::centred);
        countEdit.setTooltip (T ("Cuántos códigos hay que hacer para el centro (hasta 500)"));

        section (lName, "TITULAR");
        edit (nameEdit, T ("p. ej. Chema – TxSound"));
        nameEdit.setText (settings->getValue ("titular"), false);
        section (lEmail, T ("CORREO (OPCIONAL)"));
        edit (emailEdit, "correo@ejemplo.com");

        section (lId, T ("ID DE LOS EQUIPOS (uno o varios)"));
        edit (idEdit, "TX-XXXX-XXXX-XXXX-XXXX-XXXX-XXXX-X", 14.5f);
        idEdit.setMultiLine (true, false);
        idEdit.setReturnKeyStartsNewLine (true);
        idEdit.setJustification (Justification::topLeft);
        idEdit.setIndents (14, 10);
        idEdit.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 14.0f, Font::plain));
        idEdit.onTextChange = [this] { updateIdHint(); };
        addAndMakeVisible (pasteBtn);   pasteBtn.setButtonText ("Pegar");
        pasteBtn.setTooltip (T ("Pega el ID copiado con «Copiar ID» en el plugin (se añade a los que ya haya)"));
        pasteBtn.onClick = [this] { addIdText (SystemClipboard::getTextFromClipboard().trim()); };
        addAndMakeVisible (teamsBtn);   teamsBtn.setButtonText (T ("Mis equipos ▾"));
        teamsBtn.onClick = [this] { teamsMenu(); };
        addAndMakeVisible (idHint);
        idHint.setColour (Label::textColourId, dim);
        idHint.setFont (FontOptions (12.5f));
        idHint.setJustificationType (Justification::topLeft);
        idHint.setBorderSize ({ 6, 4, 0, 0 });
        idHint.setMinimumHorizontalScale (1.0f);

        section (lValid, "VALIDEZ");
        const std::pair<const char*, int> valid[] = { { "6 meses", 6 }, { "12 meses", 12 }, { "24 meses", 24 }, { "Perpetua", 0 } };
        const int lastMonths = settings->getIntValue ("meses", 12);
        for (auto& v : valid)
        {
            auto* b = validBtns.add (new TextButton (v.first));
            b->setClickingTogglesState (true);
            b->setRadioGroupId (101);
            b->getProperties().set ("months", v.second);
            b->setToggleState (v.second == lastMonths, dontSendNotification);
            b->onClick = [this] { updateIdHint(); };
            addAndMakeVisible (b);
        }

        section (lProd, "PLUGINS");
        const auto savedProd = StringArray::fromTokens (settings->getValue ("productos", "*"), ",", {});
        for (auto& p : txlic::kProducts)
        {
            auto* b = prodBtns.add (new TextButton (String (p.code) == "entrega" ? String ("Entrega") : T (p.name)));
            b->setClickingTogglesState (true);
            b->getProperties().set ("code", String (p.code));
            b->setToggleState (savedProd.contains (p.code) || savedProd.contains ("*"), dontSendNotification);
            b->onClick = [this] { allBtn.setToggleState (false, dontSendNotification); };
            addAndMakeVisible (b);
        }
        addAndMakeVisible (allBtn);
        allBtn.setButtonText ("Todos");
        allBtn.setTooltip (T ("Toda la suite, incluidos los plugins que salgan más adelante"));
        allBtn.setClickingTogglesState (true);
        allBtn.setToggleState (savedProd.contains ("*"), dontSendNotification);
        allBtn.onClick = [this] { for (auto* b : prodBtns) b->setToggleState (allBtn.getToggleState(), dontSendNotification); };

        addAndMakeVisible (genBtn);
        genBtn.setButtonText ("Generar licencia");
        genBtn.getProperties().set ("primary", true);
        genBtn.onClick = [this] { generate(); };

        addAndMakeVisible (out);
        out.setMultiLine (true);
        out.setReadOnly (true);
        out.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 12.0f, Font::plain));
        out.setIndents (12, 10);
        out.setScrollbarsShown (true);
        out.setTextToShowWhenEmpty (T ("Aquí aparecerá la licencia generada."), dim.withAlpha (0.6f));

        addAndMakeVisible (mailBtn);   mailBtn.setButtonText ("Correo");
        mailBtn.setTooltip (T ("Abre un correo nuevo con la licencia en el texto"));
        mailBtn.onClick = [this] { openMail(); };
        addAndMakeVisible (copyBtn);   copyBtn.setButtonText ("Copiar");
        copyBtn.setTooltip ("Copia la licencia al portapapeles");
        copyBtn.onClick = [this] { if (lastToken.isNotEmpty()) { SystemClipboard::copyTextToClipboard (lastToken); flash (T ("Licencia copiada al portapapeles.")); } };
        addAndMakeVisible (saveBtn);   saveBtn.setButtonText ("Guardar .txlic");
        saveBtn.onClick = [this] { saveTxlic(); };

        section (lLast, T ("ÚLTIMAS EMITIDAS"));
        addAndMakeVisible (lastLine);
        lastLine.setFont (FontOptions (13.0f));
        lastLine.setJustificationType (Justification::topLeft);
        addAndMakeVisible (logBtn);    logBtn.setButtonText ("Registro");
        logBtn.setTooltip (T ("Abre emitidas.csv (Excel)"));
        logBtn.onClick = [this] { auto f = logFile(); if (f.existsAsFile()) f.startAsProcess(); else say ("Registro", T ("Todavía no hay licencias emitidas.")); };
        addAndMakeVisible (checkBtn);  checkBtn.setButtonText (T ("Comprobar licencia…"));
        checkBtn.onClick = [this] { checkLicence(); };
        addAndMakeVisible (folderBtn); folderBtn.setButtonText ("Carpeta");
        folderBtn.setTooltip (data.getFullPathName());
        folderBtn.onClick = [this] { data.startAsProcess(); };

        updateIdHint();
        refreshKeyStatus();
        refreshLast();
        for (auto* b : typeBtns)
            if (b->getProperties()["type"].toString() == settings->getValue ("tipo", "edu"))
                b->setToggleState (true, dontSendNotification);
        if (settings->containsKey ("tipo")) showTypeControls();
        else                                typeChanged();
        setSize (660, 1004);
    }

    tx::Logo logo;

    ~MainComponent() override { setLookAndFeel (nullptr); }

    void paint (Graphics& g) override
    {
        g.setGradientFill (ColourGradient (bg2, 0, 0, bg1, (float) getWidth(), (float) getHeight(), false));
        g.fillAll();

        logo.draw (g, { 32.0f, 22.0f, 58.0f, 58.0f });
        g.setColour (txt);

        g.setFont (FontOptions (25.0f, Font::bold));
        g.drawText ("TxSound Licencias", 104, 24, 340, 32, Justification::centredLeft);
        g.setColour (dim);
        g.setFont (FontOptions (13.5f));
        g.drawText (T ("Licencias de la suite de plugins TxSound · formato v2"), 104, 54, 360, 20, Justification::centredLeft);

        g.setColour (line);
        g.fillRect (0, 98, getWidth(), 1);
        g.fillRect (32, lastSep, getWidth() - 64, 1);

        if (flashText.isNotEmpty())
        {
            g.setColour (good);
            g.setFont (FontOptions (13.0f, Font::bold));
            g.drawText (flashText, flashArea, Justification::centredLeft);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (32, 0);
        pill.setBounds (getWidth() - 32 - 168, 36, 168, 32);
        r.removeFromTop (116);

        {   // tipo
            auto row = r.removeFromTop (20 + 38);
            auto right = row.removeFromRight (90);
            row.removeFromRight (8);
            lCount.setBounds (right.removeFromTop (20)); countEdit.setBounds (right);
            lType.setBounds (row.removeFromTop (20));
            const int w = (row.getWidth() - 3 * 8) / 4;
            for (auto* b : typeBtns) { b->setBounds (row.removeFromLeft (w)); row.removeFromLeft (8); }
        }
        r.removeFromTop (14);
        {   // titular + correo
            auto row = r.removeFromTop (20 + 44);
            auto left = row.removeFromLeft (row.getWidth() * 55 / 100 - 6);
            row.removeFromLeft (12);
            lName.setBounds (left.removeFromTop (20)); nameEdit.setBounds (left);
            lEmail.setBounds (row.removeFromTop (20)); emailEdit.setBounds (row);
        }
        r.removeFromTop (14);
        {   // equipos
            lId.setBounds (r.removeFromTop (20));
            auto row = r.removeFromTop (78);
            auto right = row.removeFromRight (132);
            row.removeFromRight (10);
            idEdit.setBounds (row);
            pasteBtn.setBounds (right.removeFromTop (36));
            right.removeFromTop (6);
            teamsBtn.setBounds (right.removeFromTop (36));
            idHint.setBounds (r.removeFromTop (42));
        }
        r.removeFromTop (6);
        {   // validez
            lValid.setBounds (r.removeFromTop (20));
            auto row = r.removeFromTop (38);
            const int w = (row.getWidth() - 3 * 8) / 4;
            for (auto* b : validBtns) { b->setBounds (row.removeFromLeft (w)); row.removeFromLeft (8); }
        }
        r.removeFromTop (14);
        {   // plugins: 5 por fila, "Todos" el ultimo
            lProd.setBounds (r.removeFromTop (20));
            Array<Component*> all;
            for (auto* b : prodBtns) all.add (b);
            all.add (&allBtn);
            const int perRow = 5, w = (r.getWidth() - (perRow - 1) * 8) / perRow;
            for (int i = 0; i < all.size(); i += perRow)
            {
                auto row = r.removeFromTop (34);
                for (int k = i; k < jmin (i + perRow, all.size()); ++k) { all[k]->setBounds (row.removeFromLeft (w)); row.removeFromLeft (8); }
                r.removeFromTop (8);
            }
        }
        r.removeFromTop (8);
        genBtn.setBounds (r.removeFromTop (50));
        r.removeFromTop (12);
        out.setBounds (r.removeFromTop (72));
        r.removeFromTop (8);
        {
            auto row = r.removeFromTop (34);
            saveBtn.setBounds (row.removeFromRight (130)); row.removeFromRight (8);
            copyBtn.setBounds (row.removeFromRight (96)); row.removeFromRight (8);
            mailBtn.setBounds (row.removeFromRight (96));
            flashArea = row.withTrimmedLeft (4);
        }
        r.removeFromTop (16);
        lastSep = r.getY();
        r.removeFromTop (12);
        lLast.setBounds (r.removeFromTop (20));
        auto row = r.removeFromTop (40);
        folderBtn.setBounds (row.removeFromRight (90).withSizeKeepingCentre (90, 34)); row.removeFromRight (8);
        checkBtn.setBounds (row.removeFromRight (150).withSizeKeepingCentre (150, 34)); row.removeFromRight (8);
        logBtn.setBounds (row.removeFromRight (96).withSizeKeepingCentre (96, 34)); row.removeFromRight (10);
        lastLine.setBounds (row);
    }

    // ------------------------------------------------------------------ autotest (CI)
    static int autotest()
    {
        auto tmp = File::getSpecialLocation (File::tempDirectory).getChildFile ("txlicencias-autotest-" + String (Random::getSystemRandom().nextInt (1 << 30)));
        tmp.createDirectory();
        int fails = 0;
        String log;
        auto say = [&log] (const String& t) { log << t << "\r\n"; Logger::writeToLog (t); };
        auto check = [&fails, &say] (bool ok, const char* what) { say (String (ok ? "ok     " : "FALLO  ") + what); if (! ok) ++fails; };

        txlic::SecretKey key;
        check (txlic::generateKey (key), "generar clave");
        const auto file = txlic::encryptKeyFile (key, "contraseña-autotest", { 1024, 2 });
        check (tmp.getChildFile ("k.txkey").replaceWithText (U (file)), "guardar .txkey");
        txlic::SecretKey back;
        check (txlic::decryptKeyFile (S (tmp.getChildFile ("k.txkey").loadFileAsString()), "contraseña-autotest", back)
                   == txlic::KeyFileResult::Ok, "abrir .txkey");

        const auto here = txlic::currentMachine();
        check (here.available() >= 2, "huellas del equipo");
        txlic::Licence l;
        l.serial = txlic::newSerial (txlic::todayLocal());
        l.holder = S (T ("Prueba automática ñ"));
        l.issued = txlic::todayLocal();
        l.expires = txlic::addMonths (l.issued, 12);
        l.products = { "strip" };
        l.machines = { here };
        const auto tok = txlic::signLicence (l, back);
        const auto c = txlic::verify (tok, key.pub, "strip", here, txlic::todayLocal());
        check (c.ok(), "verificar licencia emitida en este equipo");
        check (U (c.licence.holder) == T ("Prueba automática ñ"), "titular UTF-8");
        check (percentEncode (U (tok)).contains (U (tok).substring (0, 20)), "correo");

        txlic::Store st; st.userFile = S (tmp.getChildFile ("licencias.txt").getFullPathName());
        txlic::Check r; std::string err;
        check (st.install (tok, key.pub, "strip", here, txlic::todayLocal(), r, err), "instalar en el almacen");

        say ("ID de este equipo: " + U (txlic::formatMachineId (here)) + " (" + String (here.available()) + " huellas)");
        say (String ("Clave publica incrustada: ") + (embeddedKeyPresent() ? U (txlic::keyIdOf (txlic::kPublicKey)) : "ninguna (desarrollo)"));
        say ("Carpeta de datos: " + dataFolder().getFullPathName());
        tmp.deleteRecursively();
        say (fails == 0 ? "AUTOTEST OK" : "AUTOTEST CON FALLOS");
        File::getCurrentWorkingDirectory().getChildFile ("txlicencias-autotest.log").replaceWithText (log);
        return fails;
    }

private:
    // ------------------------------------------------------------------ clave
    enum class KeyState { Missing, Damaged, Locked, Ready, Mismatch, NotIntegrated };

    File resolveKeyPath (const String& p) const
    {
        return File::isAbsolutePath (p) ? File (p) : data.getChildFile (p);
    }

    void setKeyPath (const File& f)
    {
        keyFile = f;
        settings->setValue ("clave", f.isAChildOf (data) ? f.getRelativePathFrom (data) : f.getFullPathName());
        settings->saveIfNeeded();
    }

    KeyState keyState() const
    {
        if (! keyFile.existsAsFile()) return KeyState::Missing;
        uint8_t pub[32];
        if (! txlic::keyFilePublic (S (keyFile.loadFileAsString()), pub)) return KeyState::Damaged;
        if (embeddedKeyPresent() && std::memcmp (pub, txlic::kPublicKey, 32) != 0) return KeyState::Mismatch;
        if (! key.valid) return KeyState::Locked;
        return embeddedKeyPresent() ? KeyState::Ready : KeyState::NotIntegrated;
    }

    void refreshKeyStatus()
    {
        switch (keyState())
        {
            case KeyState::Missing:       pill.text = "Sin clave";           pill.colour = amber; break;
            case KeyState::Damaged:       pill.text = T ("Clave dañada"); pill.colour = bad; break;
            case KeyState::Locked:        pill.text = "Clave bloqueada";     pill.colour = amber; break;
            case KeyState::Ready:         pill.text = "Clave lista";         pill.colour = good; break;
            case KeyState::Mismatch:      pill.text = "Clave distinta";      pill.colour = bad; break;
            case KeyState::NotIntegrated: pill.text = "Clave sin integrar";  pill.colour = amber; break;
        }
        String tip;
        tip << "Archivo: " << keyFile.getFullPathName() << "\n";
        tip << T ("Clave de los plugins (incrustada): ") << (embeddedKeyPresent() ? U (txlic::keyIdOf (txlic::kPublicKey)) : T ("ninguna"));
        pill.setTooltip (tip);
        pill.repaint();
    }

    bool unlock()
    {
        if (key.valid) return true;
        const auto state = keyState();
        if (state == KeyState::Missing)
        {
            if (AlertWindow::showOkCancelBox (MessageBoxIconType::QuestionIcon, "Sin clave",
                    T ("No hay ninguna clave privada en esta carpeta:\n") + data.getFullPathName()
                    + T ("\n\n¿Quieres abrir una existente (por ejemplo, la copia del USB)?\n"
                         "Si es la primera vez, usa «Crear clave nueva» en el indicador de arriba a la derecha."),
                    "Abrir clave…", "Cancelar", this))
                openKey();
            return key.valid;
        }
        if (state == KeyState::Damaged) { say (T ("Clave dañada"), T ("El archivo de clave no tiene un formato válido:\n") + keyFile.getFullPathName()); return false; }
        if (state == KeyState::Mismatch)
        {
            say ("Clave distinta",
                 T ("La clave de este archivo NO corresponde a la clave pública incrustada en los plugins.\n"
                    "Las licencias que emitieras con ella no funcionarían.\n\n")
                 + T ("Archivo: ") + keyFile.getFullPathName() + "\n"
                 + T ("Clave del archivo: ") + filePubId() + "\n"
                 + T ("Clave de los plugins: ") + U (txlic::keyIdOf (txlic::kPublicKey)));
            return false;
        }

        String pw;
        if (! askPassword (T ("Desbloquear la clave"), T ("Contraseña de la clave privada:"), false, pw)) return false;
        const auto r = txlic::decryptKeyFile (S (keyFile.loadFileAsString()), S (pw), key);
        pw = String::repeatedString (" ", pw.length());
        if (r == txlic::KeyFileResult::WrongPassword) { say (T ("Contraseña incorrecta"), T ("La contraseña no es correcta.")); return false; }
        if (r != txlic::KeyFileResult::Ok) { say (T ("Clave dañada"), T ("No se ha podido abrir la clave.")); return false; }
        refreshKeyStatus();
        if (keyState() == KeyState::NotIntegrated) showPublicKeyInfo();
        return true;
    }

    String filePubId() const
    {
        uint8_t pub[32];
        return txlic::keyFilePublic (S (keyFile.loadFileAsString()), pub) ? U (txlic::keyIdOf (pub)) : String ("?");
    }

    String filePubHex() const
    {
        uint8_t pub[32];
        return txlic::keyFilePublic (S (keyFile.loadFileAsString()), pub) ? U (txlic::toHex (pub, 32)) : String();
    }

    void keyMenu()
    {
        PopupMenu m;
        const auto st = keyState();
        m.addSectionHeader (pill.text);
        m.addItem (1, "Desbloquear", st == KeyState::Locked || st == KeyState::Missing);
        m.addItem (2, "Bloquear", key.valid);
        m.addSeparator();
        m.addItem (3, T ("Abrir otra clave…"));
        m.addItem (4, T ("Exportar copia cifrada… (USB / Drive)"), key.valid);
        m.addItem (5, T ("Cambiar contraseña…"), key.valid);
        m.addItem (6, T ("Copiar clave pública"), st != KeyState::Missing && st != KeyState::Damaged);
        m.addSeparator();
        m.addItem (7, T ("Crear clave nueva…"), ! embeddedKeyPresent() || st == KeyState::Missing);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (pill), [this] (int r)
        {
            switch (r)
            {
                case 1: unlock(); break;
                case 2: key.wipe(); refreshKeyStatus(); break;
                case 3: openKey(); break;
                case 4: exportKey(); break;
                case 5: changePassword(); break;
                case 6: SystemClipboard::copyTextToClipboard (filePubHex()); flash (T ("Clave pública copiada (no es secreta).")); break;
                case 7: createKey(); break;
                default: break;
            }
        });
    }

    bool askPassword (const String& title, const String& prompt, bool confirm, String& result)
    {
        AlertWindow w (title, prompt, MessageBoxIconType::NoIcon, this);
        w.setLookAndFeel (&laf);
        w.addTextEditor ("p1", {}, T ("Contraseña"), true);
        if (confirm) w.addTextEditor ("p2", {}, T ("Repítela"), true);
        w.addButton ("Aceptar", 1, KeyPress (KeyPress::returnKey));
        w.addButton ("Cancelar", 0, KeyPress (KeyPress::escapeKey));
        for (;;)
        {
            if (w.runModalLoop() != 1) return false;
            const auto a = w.getTextEditorContents ("p1");
            if (! confirm) { result = a; return a.isNotEmpty(); }
            if (a.length() < 12) { say (T ("Contraseña"), T ("Usa al menos 12 caracteres (mejor una frase).")); continue; }
            if (a != w.getTextEditorContents ("p2")) { say (T ("Contraseña"), T ("Las dos contraseñas no coinciden.")); continue; }
            result = a;
            return true;
        }
    }

    void createKey()
    {
        if (embeddedKeyPresent() && keyState() != KeyState::Missing) return;
        if (keyFile.existsAsFile()
            && ! AlertWindow::showOkCancelBox (MessageBoxIconType::WarningIcon, "Crear clave nueva",
                   T ("Ya hay una clave en esta carpeta. Una clave nueva invalida TODAS las licencias emitidas "
                      "y obliga a recompilar todos los plugins.\n\n¿Seguro?"), "Crear otra", "Cancelar", this))
            return;
        if (! AlertWindow::showOkCancelBox (MessageBoxIconType::InfoIcon, "Crear clave nueva",
                T ("Se va a generar la clave privada de TxSound Licencias. Se hace UNA sola vez.\n\n"
                   "• Se guarda cifrada con tu contraseña (Argon2id + XChaCha20-Poly1305).\n"
                   "• Sin la contraseña no se puede usar: apúntala aparte (gestor de contraseñas o papel).\n"
                   "• Después haz copias del archivo .txkey en Drive y en un USB.\n"
                   "• Perderla obliga a rehacer todos los plugins y todas las licencias."),
                "Continuar", "Cancelar", this))
            return;

        String pw;
        if (! askPassword ("Nueva clave", T ("Elige la contraseña de la clave privada (mínimo 12 caracteres):"), true, pw)) return;
        txlic::SecretKey k;
        if (! txlic::generateKey (k)) { say ("Error", T ("No se ha podido generar la clave (generador aleatorio de Windows).")); return; }
        MouseCursor::showWaitCursor();
        const auto text = txlic::encryptKeyFile (k, S (pw));
        MouseCursor::hideWaitCursor();
        auto f = data.getChildFile ("TxSound_clave_privada.txkey");
        if (f.existsAsFile()) f = f.getNonexistentSibling();
        if (text.empty() || ! f.replaceWithText (U (text)))
        {
            say ("Error", T ("No se ha podido guardar la clave en ") + f.getFullPathName());
            return;
        }
        setKeyPath (f);
        txlic::keyFromSeed (k.seed, key);
        refreshKeyStatus();
        say ("Clave creada",
             T ("Clave guardada (cifrada) en:\n") + f.getFullPathName()
             + T ("\n\nAhora:\n1. «Exportar copia cifrada…» a un USB.\n"
                  "2. Comprueba que esta carpeta se sincroniza con Drive (TXSOUNDMADRID y TXSOUND-PCRAMALES).\n"
                  "3. Copia la clave PÚBLICA y pásasela a Claude para integrarla en los plugins."));
        showPublicKeyInfo();
    }

    void showPublicKeyInfo()
    {
        const auto hex = filePubHex();
        SystemClipboard::copyTextToClipboard (hex);
        say (T ("Clave pública"),
             T ("Los plugins todavía no llevan ninguna clave incrustada.\n\n"
                "Clave PÚBLICA de este archivo (ya copiada al portapapeles; no es secreta):\n\n")
             + hex + T ("\n\nPásasela a Claude para integrarla en Licencias/TxPublicKey.h. "
                        "Hasta entonces el indicador mostrará «Clave sin integrar»."));
    }

    void openKey()
    {
        FileChooser fc ("Abrir clave privada", data, "*.txkey");
        if (! fc.browseForFileToOpen()) return;
        uint8_t pub[32];
        if (! txlic::keyFilePublic (S (fc.getResult().loadFileAsString()), pub))
        {
            say (T ("Clave dañada"), T ("Ese archivo no es una clave de TxSound Licencias v2."));
            return;
        }
        auto f = fc.getResult();
        if (! f.isAChildOf (data)
            && AlertWindow::showOkCancelBox (MessageBoxIconType::QuestionIcon, "Abrir clave",
                   T ("¿Copiar la clave a la carpeta de la app?\n") + data.getFullPathName()
                   + T ("\n(Así la tendrás en los dos ordenadores si la carpeta se sincroniza.)"), "Copiar", "Usarla donde está", this))
        {
            auto dest = data.getChildFile (f.getFileName());
            if (dest.existsAsFile() && dest.loadFileAsString() != f.loadFileAsString()) dest = dest.getNonexistentSibling();
            if (f.copyFileTo (dest)) f = dest;
        }
        key.wipe();
        setKeyPath (f);
        refreshKeyStatus();
        unlock();
    }

    void exportKey()
    {
        FileChooser fc ("Exportar copia cifrada de la clave", File::getSpecialLocation (File::userDesktopDirectory).getChildFile (keyFile.getFileName()), "*.txkey");
        if (! fc.browseForFileToSave (true)) return;
        if (keyFile.copyFileTo (fc.getResult()) && fc.getResult().loadFileAsString() == keyFile.loadFileAsString())
            say ("Copia hecha", T ("Copia cifrada guardada y comprobada en:\n") + fc.getResult().getFullPathName());
        else
            say ("Error", T ("No se ha podido hacer la copia."));
    }

    void changePassword()
    {
        String pw;
        if (! askPassword (T ("Cambiar contraseña"), T ("Nueva contraseña (mínimo 12 caracteres):"), true, pw)) return;
        const auto text = txlic::encryptKeyFile (key, S (pw));
        auto backup = keyFile.getSiblingFile (keyFile.getFileNameWithoutExtension() + "_anterior.txkey");
        keyFile.copyFileTo (backup);
        if (! text.empty() && keyFile.replaceWithText (U (text)))
            say (T ("Contraseña cambiada"), T ("Hecho. La versión anterior (con la contraseña antigua) queda en:\n")
                 + backup.getFullPathName() + T ("\nBórrala cuando hayas actualizado las copias del USB y de Drive."));
        else
            say ("Error", T ("No se ha podido guardar."));
    }

    // ------------------------------------------------------------------ equipos
    void addIdText (const String& text)
    {
        if (text.isEmpty()) return;
        auto cur = idEdit.getText().trim();
        idEdit.setText (cur.isEmpty() ? text : cur + "\n" + text, true);
    }

    // Devuelve los equipos del campo; 'problems' explica los que no valen.
    std::vector<txlic::Machine> parseIds (StringArray& names, String& problems) const
    {
        std::vector<txlic::Machine> v;
        auto items = StringArray::fromTokens (idEdit.getText(), ",;\n\r", {});
        items.trim(); items.removeEmptyStrings();
        for (auto& s : items)
        {
            txlic::Machine m; std::string err;
            if (! txlic::parseMachineId (S (s), m, &err)) { problems << s.substring (0, 18) << T ("…: ") << U (err) << "\n"; continue; }
            if (std::find (v.begin(), v.end(), m) != v.end()) continue;
            v.push_back (m);
            auto n = teams.nameFor (m);
            if (txlic::machinesMatch (m, txlic::currentMachine())) n = n.isEmpty() ? T ("este ordenador") : n + T (" (este)");
            names.add (n.isEmpty() ? U (txlic::formatMachineId (m)).substring (0, 12) + T ("…") : n);
        }
        return v;
    }

    void updateIdHint()
    {
        StringArray names; String problems;
        const auto v = parseIds (names, problems);
        if (problems.isNotEmpty()) { idHint.setColour (Label::textColourId, bad); idHint.setText (problems.trim(), dontSendNotification); return; }
        idHint.setColour (Label::textColourId, v.empty() ? dim : good);
        if (v.empty())
            idHint.setText (T ("Lo copia el usuario con «Copiar ID» en el pie de cualquier plugin TxSound. "
                               "Varios equipos: uno por línea (o «Mis equipos»)."), dontSendNotification);
        else
            idHint.setText (String (v.size()) + (v.size() == 1 ? " equipo: " : " equipos: ") + names.joinIntoString (", "), dontSendNotification);
    }

    void teamsMenu()
    {
        PopupMenu m;
        const auto hereId = U (txlic::formatMachineId (txlic::currentMachine()));
        if (teams.list.isEmpty()) m.addItem (-1, T ("(todavía no hay equipos guardados)"), false);
        for (int i = 0; i < teams.list.size(); ++i)
            m.addItem (100 + i, teams.list[i].name + "   " + teams.list[i].id.substring (0, 12) + T ("…"));
        m.addItem (1, "Todos mis equipos", teams.list.size() > 1);
        m.addSeparator();
        m.addItem (2, T ("Añadir este ordenador (") + SystemStats::getComputerName() + ")");
        m.addItem (3, T ("Guardar los IDs escritos en Mis equipos…"), idEdit.getText().trim().isNotEmpty());
        PopupMenu del;
        for (int i = 0; i < teams.list.size(); ++i) del.addItem (200 + i, teams.list[i].name);
        m.addSubMenu ("Quitar", del, ! teams.list.isEmpty());
        m.addSeparator();
        m.addItem (4, T ("Copiar el ID de este ordenador"));

        m.showMenuAsync (PopupMenu::Options().withTargetComponent (teamsBtn), [this, hereId] (int r)
        {
            if (r >= 200) { teams.list.remove (r - 200); teams.save(); updateIdHint(); return; }
            if (r >= 100) { addIdText (teams.list[r - 100].id); return; }
            if (r == 1) { for (auto& t : teams.list) addIdText (t.id); return; }
            if (r == 4) { SystemClipboard::copyTextToClipboard (hereId); flash ("ID copiado."); return; }
            if (r == 2) { addTeam (SystemStats::getComputerName(), hereId); return; }
            if (r == 3)
            {
                StringArray names; String problems;
                auto items = StringArray::fromTokens (idEdit.getText(), ",;\n\r", {});
                items.trim(); items.removeEmptyStrings();
                for (auto& s : items)
                {
                    txlic::Machine mm;
                    if (! txlic::parseMachineId (S (s), mm) || teams.nameFor (mm).isNotEmpty()) continue;
                    AlertWindow w ("Mis equipos", T ("Nombre para el equipo ") + U (txlic::formatMachineId (mm)), MessageBoxIconType::NoIcon, this);
                    w.setLookAndFeel (&laf);
                    w.addTextEditor ("n", {}, "Nombre");
                    w.addButton ("Guardar", 1, KeyPress (KeyPress::returnKey));
                    w.addButton ("Saltar", 0, KeyPress (KeyPress::escapeKey));
                    if (w.runModalLoop() == 1 && w.getTextEditorContents ("n").trim().isNotEmpty())
                        addTeam (w.getTextEditorContents ("n").trim(), U (txlic::formatMachineId (mm)));
                }
            }
        });
    }

    void addTeam (const String& name, const String& id)
    {
        txlic::Machine m;
        if (! txlic::parseMachineId (S (id), m)) return;
        for (auto& t : teams.list)
        {
            txlic::Machine x;
            if (txlic::parseMachineId (S (t.id), x) && x == m) { t.name = name; teams.save(); updateIdHint(); return; }
        }
        teams.load();   // la otra maquina puede haber anadido equipos (carpeta sincronizada)
        teams.list.add ({ name, U (txlic::formatMachineId (m)) });
        if (! teams.save()) say ("Error", T ("No se ha podido guardar ") + teams.file.getFullPathName());
        updateIdHint();
        flash (name + T (" añadido a Mis equipos."));
    }

    // ------------------------------------------------------------------ emision
    int selectedMonths() const
    {
        for (auto* b : validBtns) if (b->getToggleState()) return (int) b->getProperties()["months"];
        return -1;
    }

    String selectedType() const
    {
        for (auto* b : typeBtns) if (b->getToggleState()) return b->getProperties()["type"].toString();
        return "edu";
    }

    void showTypeControls()
    {
        const bool batch = selectedType() == "lote";
        lCount.setVisible (batch);
        countEdit.setVisible (batch);
        idEdit.setEnabled (! batch);
        idEdit.setAlpha (batch ? 0.35f : 1.0f);
        pasteBtn.setEnabled (! batch);
        teamsBtn.setEnabled (! batch);
        nameEdit.setTextToShowWhenEmpty (batch ? T ("p. ej. Escuela de sonido – grupo A") : T ("p. ej. Chema – TxSound"), dim.withAlpha (0.6f));
        genBtn.setButtonText (batch ? T ("Generar códigos") : T ("Generar licencia"));
    }

    /** Al cambiar de tipo se proponen sus plugins y su validez; luego se pueden cambiar a mano. */
    void typeChanged()
    {
        const auto type = selectedType();
        const auto codes = txlic::productsForType (S (type));
        for (auto* b : prodBtns)
            b->setToggleState (std::find (codes.begin(), codes.end(), S (b->getProperties()["code"].toString())) != codes.end(), dontSendNotification);
        allBtn.setToggleState (false, dontSendNotification);
        if (type == "edu" || type == "cortesia")
            for (auto* b : validBtns) b->setToggleState ((int) b->getProperties()["months"] == 0, dontSendNotification);
        showTypeControls();
        updateIdHint();
    }

    /** Lote para un centro: N licencias EDU con su numero de puesto. Salen en un CSV (para repartirlas) y en .txlic sueltos. */
    void generateBatch (const String& holder, int months, const std::vector<std::string>& prods)
    {
        const int count = countEdit.getText().getIntValue();
        if (count < 1 || count > 500) { say (T ("Códigos"), T ("Escribe cuántos códigos hacen falta (de 1 a 500).")); return; }
        if (! unlock()) return;

        const auto issued = txlic::todayLocal();
        auto dir = data.getChildFile ("Licencias").getChildFile (File::createLegalFileName (T ("Lote ") + holder + " " + U (txlic::formatDate (issued)))).getNonexistentSibling();
        if (! dir.createDirectory()) { say (T ("Códigos"), T ("No se ha podido crear la carpeta ") + dir.getFullPathName()); return; }

        String csv = String::fromUTF8 ("\xEF\xBB\xBF") + "Puesto;Serie;Titular;Caduca;Licencia\r\n";
        std::set<std::string> serials;
        for (int i = 1; i <= count; ++i)
        {
            const auto place = String (i).paddedLeft ('0', String (count).length());
            txlic::Licence l;
            l.type = "lote";
            l.issued = issued;
            do l.serial = txlic::newSerial (issued); while (! serials.insert (l.serial).second);
            l.holder = S (holder + T (" · puesto ") + place);
            l.expires = months == 0 ? txlic::kNever : txlic::addMonths (issued, months);
            l.products = prods;
            l.anyMachine = true;
            const auto tok = txlic::signLicence (l, key);
            if (! txlic::verify (tok, key.pub, prods[0], txlic::currentMachine(), issued).ok())
            { say ("Error interno", T ("Un código no supera la verificación. No se ha seguido.")); return; }

            lastToken = U (tok);
            dir.getChildFile ("puesto " + place + " " + U (l.serial) + ".txlic").replaceWithText (lastToken + "\r\n");
            csv << place << ";" << U (l.serial) << ";" << csvField (U (l.holder)) << ";"
                << (l.expires == txlic::kNever ? T ("perpetua") : U (txlic::formatDateEs (l.expires))) << ";" << lastToken << "\r\n";
            appendLog (l, emailEdit.getText().trim(), { T ("cualquiera (lote)") }, prods);
        }
        const auto list = dir.getChildFile ("codigos.csv");
        list.replaceWithText (csv);

        lastHolder = holder;
        lastSerial = "lote";
        lastToken = {};         // aqui no hay una licencia que copiar o mandar: es la carpeta
        out.setText (String (count) + T (" códigos EDU para ") + holder + "\n\n" + dir.getFullPathName() + "\n\n"
                     + T ("codigos.csv: la lista completa (se abre en Excel).\nUn .txlic por puesto, para mandarlos sueltos."), false);
        flash (String (count) + T (" códigos generados."));
        refreshLast();
        dir.revealToUser();
    }

    void generate()
    {
        const auto type = selectedType();
        const auto holder = nameEdit.getText().trim();
        if (holder.isEmpty()) { say ("Falta el titular", T ("Escribe el nombre del titular.")); return; }
        if (holder.length() > 80) { say ("Titular", T ("El titular es demasiado largo (máximo 80 caracteres).")); return; }

        const bool batch = type == "lote";
        StringArray names; String problems;
        const auto machines = batch ? std::vector<txlic::Machine>() : parseIds (names, problems);
        if (problems.isNotEmpty()) { say ("ID no valido", problems); return; }
        if (type == "edu" && (int) machines.size() > txlic::kMaxEduMachines)
        { say ("Demasiados equipos", T ("Una licencia EDU vale para 2 equipos como máximo.")); return; }
        if (! batch && machines.empty()) { say ("Falta el equipo", T ("Pega el ID del equipo (o elige «Mis equipos»).")); return; }
        if (machines.size() > 8) { say ("Demasiados equipos", T ("Máximo 8 equipos por licencia.")); return; }

        const int months = selectedMonths();
        if (months < 0) { say ("Falta la validez", T ("Elige 6, 12, 24 meses o Perpetua.")); return; }

        std::vector<std::string> prods;
        if (allBtn.getToggleState()) prods = { "*" };
        else for (auto* b : prodBtns) if (b->getToggleState()) prods.push_back (S (b->getProperties()["code"].toString()));
        if (prods.empty()) { say ("Faltan los plugins", T ("Elige al menos un plugin (o «Todos»).")); return; }
        if ((type == "edu" || batch) && (prods[0] == "*" || std::any_of (prods.begin(), prods.end(), [] (const auto& p) { return txlic::isProProduct (p); })))
        { say ("Plugins", T ("Una licencia EDU no puede incluir ediciones Pro ni Connect. «Todos» también las incluye: elige los plugins uno a uno.")); return; }

        settings->setValue ("tipo", type);
        if (batch)
        {
            generateBatch (holder, months, prods);
            settings->saveIfNeeded();
            return;
        }

        if (! unlock()) return;
        if (keyState() == KeyState::NotIntegrated
            && ! AlertWindow::showOkCancelBox (MessageBoxIconType::WarningIcon, "Clave sin integrar",
                   T ("Los plugins todavía no llevan esta clave pública: la licencia solo funcionará "
                      "con plugins compilados después de integrarla.\n\n¿Generarla de todos modos?"),
                   "Generar", "Cancelar", this))
            return;

        txlic::Licence l;
        l.type = S (type);
        l.issued = txlic::todayLocal();
        l.serial = txlic::newSerial (l.issued);
        l.holder = S (holder);
        l.expires = months == 0 ? txlic::kNever : txlic::addMonths (l.issued, months);
        l.products = prods;
        l.machines = machines;
        const auto tok = txlic::signLicence (l, key);

        // autocomprobacion: se verifica con el MISMO codigo que los plugins
        const auto c = txlic::verify (tok, key.pub, prods[0] == "*" ? "strip" : prods[0], machines[0], l.issued);
        if (! c.ok()) { say ("Error interno", T ("La licencia generada no supera la verificación. No se ha guardado.")); return; }

        lastToken = U (tok);
        lastHolder = holder;
        lastSerial = U (l.serial);

        String summary;
        summary << lastToken << "\n\n"
                << T (txlic::typeName (l.type)) << T (" · serie ") << lastSerial << T (" · ") << holder << T (" · ")
                << (l.expires == txlic::kNever ? T ("perpetua") : T ("hasta ") + U (txlic::formatDateEs (l.expires))) << "\n"
                << "Plugins: " << productList (prods) << "\n"
                << "Equipos: " << names.joinIntoString (", ");
        out.setText (summary, false);

        // copia .txlic y registro
        auto dir = data.getChildFile ("Licencias");
        dir.createDirectory();
        auto f = dir.getChildFile (File::createLegalFileName (lastSerial + " " + holder) + ".txlic");
        f.replaceWithText (lastToken + "\r\n");
        appendLog (l, emailEdit.getText().trim(), names, prods);

        settings->setValue ("meses", months);
        settings->setValue ("titular", holder);
        StringArray ps; for (auto& p : prods) ps.add (U (p));
        settings->setValue ("productos", ps.joinIntoString (","));
        settings->saveIfNeeded();

        SystemClipboard::copyTextToClipboard (lastToken);
        flash (T ("Licencia generada y copiada."));
        refreshLast();
    }

    static String productList (const std::vector<std::string>& prods)
    {
        if (prods.size() == 1 && prods[0] == "*") return T ("todos (toda la suite)");
        StringArray s;
        for (auto& p : prods) s.add (T (txlic::productName (p) ? txlic::productName (p) : p.c_str()));
        return s.joinIntoString (", ");
    }

    File logFile() const { return data.getChildFile ("emitidas.csv"); }

    void appendLog (const txlic::Licence& l, const String& email, const StringArray& names, const std::vector<std::string>& prods)
    {
        auto f = logFile();
        if (! f.existsAsFile())
            f.replaceWithText (String::fromUTF8 ("\xEF\xBB\xBF") + "Fecha;Serie;Titular;Correo;Caduca;Plugins;Equipos;IDs;Emitida en;Licencia\r\n");
        StringArray ids;
        for (auto& m : l.machines) ids.add (U (txlic::formatMachineId (m)));
        StringArray row;
        row.add (U (txlic::formatDateEs (l.issued)));
        row.add (U (l.serial));
        row.add (csvField (U (l.holder)));
        row.add (csvField (email));
        row.add (l.expires == txlic::kNever ? T ("perpetua") : U (txlic::formatDateEs (l.expires)));
        row.add (csvField (T (txlic::typeName (l.type)) + ": " + productList (prods)));
        row.add (csvField (names.joinIntoString (", ")));
        row.add (csvField (ids.joinIntoString (" ")));
        row.add (csvField (SystemStats::getComputerName()));
        row.add (lastToken);
        f.appendText (row.joinIntoString (";") + "\r\n", false, false, nullptr);
    }

    void refreshLast()
    {
        auto lines = StringArray::fromLines (logFile().loadFileAsString());
        lines.removeEmptyStrings();
        if (lines.size() <= 1) { lastLine.setText (T ("Todavía no hay licencias emitidas."), dontSendNotification); lastLine.setColour (Label::textColourId, dim); return; }
        StringArray f; f.addTokens (lines[lines.size() - 1], ";", "\"");
        String t;
        t << (lines.size() - 1) << T (" emitidas · última: ") << f[2].unquoted() << T (" (") << f[0] << ")";
        lastLine.setText (t, dontSendNotification);
        lastLine.setColour (Label::textColourId, txt);
    }

    void openMail()
    {
        if (lastToken.isEmpty()) { say ("Correo", T ("Genera primero una licencia.")); return; }
        String body;
        body << "Hola" << (lastHolder.isNotEmpty() ? " " + lastHolder.upToFirstOccurrenceOf (" ", false, false) : String()) << ",\r\n\r\n"
             << T ("Esta es tu licencia de los plugins TxSound (serie ") << lastSerial << "):\r\n\r\n"
             << lastToken << "\r\n\r\n"
             << T ("Para instalarla: copia todo el texto de la licencia y, en cualquier plugin TxSound, "
                   "pulsa «Pegar licencia» en el pie de la ventana. Sirve para todos los plugins incluidos "
                   "y se guarda para tu usuario de Windows.\r\n\r\nUn saludo,\r\nTxSound");
        const String url = "mailto:" + percentEncode (emailEdit.getText().trim())
                         + "?subject=" + percentEncode (T ("Licencia TxSound · ") + lastSerial)
                         + "&body=" + percentEncode (body);
        URL (url).launchInDefaultBrowser();
    }

    void saveTxlic()
    {
        if (lastToken.isEmpty()) { say ("Guardar", T ("Genera primero una licencia.")); return; }
        FileChooser fc ("Guardar licencia", File::getSpecialLocation (File::userDesktopDirectory)
                            .getChildFile (File::createLegalFileName ("Licencia TxSound " + lastHolder) + ".txlic"), "*.txlic");
        if (fc.browseForFileToSave (true) && fc.getResult().replaceWithText (lastToken + "\r\n"))
            flash ("Guardada.");
    }

    void checkLicence()
    {
        AlertWindow w (T ("Comprobar licencia"), T ("Pega una o varias licencias (o el texto de un correo):"), MessageBoxIconType::NoIcon, this);
        w.setLookAndFeel (&laf);
        w.addTextEditor ("t", SystemClipboard::getTextFromClipboard().contains ("TXL2.") ? SystemClipboard::getTextFromClipboard() : String(), "Licencia");
        if (auto* e = w.getTextEditor ("t")) { e->setMultiLine (true, true); e->setSize (520, 120); }
        w.addButton ("Comprobar", 1);
        w.addButton ("Cerrar", 0, KeyPress (KeyPress::escapeKey));
        if (w.runModalLoop() != 1) return;

        uint8_t pub[32] {};
        if (embeddedKeyPresent()) std::memcpy (pub, txlic::kPublicKey, 32);
        else if (! txlic::keyFilePublic (S (keyFile.loadFileAsString()), pub)) { say ("Comprobar", T ("No hay clave con la que comprobar.")); return; }

        const auto text = S (w.getTextEditorContents ("t"));
        const auto toks = txlic::extractTokens (text);
        if (toks.empty()) { say ("Comprobar", T ("No hay ninguna licencia TXL2 en el texto.")); return; }
        const auto here = txlic::currentMachine();
        String r;
        for (auto& t : toks)
        {
            const auto c = txlic::inspect (t, pub, txlic::todayLocal());
            const auto& l = c.licence;
            r << T ("• ");
            switch (c.status)
            {
                case txlic::Status::Valid:    r << T ("Firma correcta, vigente"); break;
                case txlic::Status::Expired:  r << T ("Firma correcta, CADUCADA"); break;
                case txlic::Status::OtherKey: r << T ("Firmada con OTRA clave (") << U (l.keyId) << ")"; break;
                default:                      r << T ("DAÑADA o manipulada"); break;
            }
            r << "\n";
            if (c.status == txlic::Status::Valid || c.status == txlic::Status::Expired || c.status == txlic::Status::OtherKey)
            {
                r << T ("   Serie ") << U (l.serial) << T (" · ") << U (l.holder) << (l.type.empty() ? String() : T (" · tipo ") + T (txlic::typeName (l.type))) << "\n"
                  << T ("   Emitida ") << U (txlic::formatDateEs (l.issued)) << T (" · ")
                  << (l.expires == txlic::kNever ? T ("perpetua") : T ("caduca ") + U (txlic::formatDateEs (l.expires))
                      + (c.status == txlic::Status::Valid ? T (" (quedan ") + String (c.daysLeft) + T (" días)") : String())) << "\n"
                  << "   Plugins: " << productList (l.products) << "\n";
                StringArray eq;
                if (l.anyMachine) eq.add ("cualquier equipo");
                for (auto& m : l.machines)
                {
                    auto n = teams.nameFor (m);
                    if (txlic::machinesMatch (m, here)) n = (n.isEmpty() ? String() : n + " ") + T ("(este ordenador)");
                    eq.add (n.isEmpty() ? U (txlic::formatMachineId (m)) : n);
                }
                r << "   Equipos: " << eq.joinIntoString (", ") << "\n";
            }
        }
        say (T ("Resultado"), r.trim());
    }

    // ------------------------------------------------------------------ util
    void say (const String& title, const String& msg)
    {
        AlertWindow::showMessageBox (MessageBoxIconType::NoIcon, title, msg, "Aceptar", this);
    }

    void flash (const String& t)
    {
        flashText = t;
        repaint (flashArea);
        Timer::callAfterDelay (3500, [safe = SafePointer<MainComponent> (this), t]
        {
            if (safe != nullptr && safe->flashText == t) { safe->flashText.clear(); safe->repaint (safe->flashArea); }
        });
    }

    LicLaf laf;
    File data, keyFile;
    Teams teams;
    std::unique_ptr<PropertiesFile> settings;
    txlic::SecretKey key;

    Pill pill;
    Label lName, lEmail, lId, idHint, lValid, lProd, lLast, lastLine;
    TextEditor nameEdit, emailEdit, idEdit, out;
    TextButton pasteBtn, teamsBtn, allBtn, genBtn, mailBtn, copyBtn, saveBtn, logBtn, checkBtn, folderBtn;
    OwnedArray<TextButton> validBtns, prodBtns, typeBtns;
    Label lType, lCount;
    TextEditor countEdit;
    String lastToken, lastHolder, lastSerial, flashText;
    Rectangle<int> flashArea;
    int lastSep = 0;
    TooltipWindow tooltips { this, 500 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};

//==============================================================================
class TxLicenciasApp : public JUCEApplication
{
public:
    const String getApplicationName() override    { return "TxSound Licencias"; }
    const String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override    { return true; }

    void initialise (const String& cmd) override
    {
        auto args = StringArray::fromTokens (cmd, true);
        args.trim();
        if (args.contains ("--autotest"))
        {
            setApplicationReturnValue (MainComponent::autotest() == 0 ? 0 : 1);
            quit();
            return;
        }
        if (args.contains ("--id"))
        {
            dataFolder().getChildFile ("id-equipo.txt").replaceWithText (U (txlic::formatMachineId (txlic::currentMachine())) + "\r\n");
            quit();
            return;
        }
        if (const int i = args.indexOf ("--snapshot"); i >= 0)
        {
            MainComponent c;
            auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
            FileOutputStream os (File::getCurrentWorkingDirectory().getChildFile (args[i + 1].unquoted()));
            if (os.openedOk()) { os.setPosition (0); os.truncate(); PNGImageFormat().writeImageToStream (img, os); }
            quit();
            return;
        }
        window = std::make_unique<Window>();
    }

    void shutdown() override { window = nullptr; }
    void systemRequestedQuit() override { quit(); }

    struct Window : DocumentWindow
    {
        Window() : DocumentWindow ("TxSound Licencias", bg1, DocumentWindow::closeButton | DocumentWindow::minimiseButton)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent(), true);
            centreWithSize (getWidth(), getHeight());
            setResizable (false, false);
            setVisible (true);
        }
        void closeButtonPressed() override { JUCEApplication::getInstance()->systemRequestedQuit(); }
    };

    std::unique_ptr<Window> window;
};
} // namespace

START_JUCE_APPLICATION (TxLicenciasApp)
