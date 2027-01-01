// Licencias limitadas de Connect, con permiso por sesion: emitir, renovar, retirar y devolver el permiso, y ver las horas.
// Lo incluye Main.cpp dentro de su espacio de nombres. Datos, en la carpeta de la app:
//   limitadas.json                    las licencias limitadas (aqui si estan los nombres; en el servicio, nunca)
//   servicio.json                     direccion del servicio y su clave PUBLICA
//   TxSound_clave_servicio.txkey      la privada del servicio, cifrada con contrasena. Hay que pegarla una vez en Cloudflare
#pragma once

struct PermitService
{
    String url, pub;
    bool ready() const { return url.isNotEmpty() && pub.length() == 64; }
};

// Sin ventanas: lo usan la app y su autotest
namespace permits
{
inline String oneLine (const String& s, int most) { return s.replaceCharacters ("\r\n\t", "   ").trim().substring (0, most); }

inline String b64 (const std::string& s) { return U (txlic::b64urlEncode ((const uint8_t*) s.data(), s.size())); }

inline std::string order (const String& what, const String& id, const String& reason, int64 now)
{
    if (what == "panel") return "TxSound orden v1\nhacer=panel\nt=" + std::to_string (now) + "\n";
    uint8_t r[16];
    txlic::randomBytes (r, sizeof (r));
    return "TxSound orden v1\nhacer=" + S (what) + "\nid=" + S (id) + "\nmotivo=" + S (oneLine (reason, 200)) + "\nt=" + std::to_string (now) + "\nu=" + txlic::toHex (r, 16) + "\n";
}

// Vacio si no contesta
inline var ask (const String& url, const String& body, int& status)
{
    status = 0;
    auto u = URL (url);
    if (body.isNotEmpty()) u = u.withPOSTData (body);
    auto s = u.createInputStream (URL::InputStreamOptions (body.isNotEmpty() ? URL::ParameterHandling::inPostData : URL::ParameterHandling::inAddress)
                                      .withConnectionTimeoutMs (10000).withStatusCode (&status).withNumRedirectsToFollow (0).withExtraHeaders ("Content-Type: application/json"));
    return s != nullptr ? JSON::parse (s->readEntireStreamAsString()) : var();
}

inline var send (const PermitService& sv, const String& what, const String& id, const String& reason, const txlic::SecretKey& key, int& status)
{
    const auto o = order (what, id, reason, Time::currentTimeMillis() / 1000);
    const auto f = txlic::signText (o, key);
    auto* j = new DynamicObject();
    j->setProperty ("orden", U (o));
    j->setProperty ("firma", U (txlic::b64urlEncode (f.data(), f.size())));
    return ask (sv.url + "/v1/orden", JSON::toString (var (j), true), status);
}

inline String panelLink (const PermitService& sv, const txlic::SecretKey& key)
{
    const auto o = order ("panel", {}, {}, Time::currentTimeMillis() / 1000);
    const auto f = txlic::signText (o, key);
    return sv.url + "/panel#" + b64 (o) + "." + U (txlic::b64urlEncode (f.data(), f.size()));
}

inline txlic::Licence make (const String& holder, const String& use, const String& contact, int expires, int installs, int64 revision, const String& serial, const PermitService& sv)
{
    txlic::Licence l;
    l.issued = txlic::todayLocal();
    l.serial = serial.isEmpty() ? txlic::newSerial (l.issued) : S (serial);
    l.holder = S (holder);
    l.use = S (use);
    l.contact = S (contact);
    l.expires = expires;
    l.installs = installs;
    l.revision = revision;
    l.perSession = l.anyMachine = true;   // que equipos la usan, y cuantos a la vez, lo lleva el servicio
    l.products = { txlic::kLimitedConnect };
    l.service = S (sv.url);
    txlic::fromHex (S (sv.pub), l.serviceKey);
    return l;
}

// Devuelve el texto de la licencia, comprobado con el mismo codigo que Connect; vacio si algo no vale
inline String sign (const txlic::Licence& l, const txlic::SecretKey& key)
{
    const auto tok = txlic::signLicence (l, key);
    const auto c = txlic::verify (tok, key.pub, txlic::kLimitedConnect, txlic::currentMachine(), txlic::todayLocal());
    return c.ok() && c.licence.perSession && c.licence.installs == l.installs && c.licence.service == l.service && c.licence.use == l.use ? U (tok) : String();
}
} // namespace permits

//==============================================================================
struct PermitPanel : Component, ListBoxModel
{
    struct Item { String serial, holder, use, contact, expires, token, withdrawn; int installs = 1; int64 revision = 1; };

    File data;
    std::function<bool()> unlock;                 // la clave de licencias
    const txlic::SecretKey& key;
    PermitService service;
    std::vector<Item> items;
    String renewing;                              // numero de la que se esta renovando
    Label lList, lHolder, lUse, lContact, lUntil, lInstalls, lService, state;
    TextEditor holder, use, contact, until, installs;
    TextButton issue, clear, renew, withdraw, giveBack, copy, hours, prepare, check;
    ListBox list { {}, this };

    PermitPanel (const File& folder, const txlic::SecretKey& k, std::function<bool()> u) : data (folder), unlock (std::move (u)), key (k)
    {
        auto label = [this] (Label& l, const String& t) { l.setText (t, dontSendNotification); l.setColour (Label::textColourId, dim); l.setFont (FontOptions (12.0f, Font::bold)); l.setBorderSize ({ 0, 4, 0, 0 }); addAndMakeVisible (l); };
        auto edit = [this] (TextEditor& e, const String& hint) { e.setFont (FontOptions (15.0f)); e.setTextToShowWhenEmpty (hint, dim.withAlpha (0.6f)); e.setIndents (14, 0); e.setJustification (Justification::centredLeft); addAndMakeVisible (e); };
        auto button = [this] (TextButton& b, const String& t, const String& tip, std::function<void()> f) { b.setButtonText (t); b.setTooltip (tip); b.onClick = std::move (f); addAndMakeVisible (b); };
        label (lHolder, "TITULAR");
        edit (holder, T ("Quién la va a usar"));
        label (lUse, "USO PERMITIDO");
        edit (use, T ("Por ejemplo, un proyecto"));
        label (lContact, T ("CON QUIÉN HABLAR SI HAY UN PROBLEMA"));
        edit (contact, T ("Nombre y teléfono o correo. Lo ve el cliente"));
        label (lUntil, T ("VÁLIDA HASTA (INCLUIDO)"));
        edit (until, "dd/mm/aaaa");
        label (lInstalls, "INSTALACIONES A LA VEZ");
        edit (installs, "1");
        installs.setInputRestrictions (3, "0123456789");
        button (issue, "Emitir licencia", {}, [this] { emit(); });
        issue.getProperties().set ("primary", true);
        button (clear, "Nueva", T ("Vacía los campos para emitir otra"), [this] { reset(); });
        label (lList, "LICENCIAS LIMITADAS");
        list.setRowHeight (44);
        list.setColour (ListBox::backgroundColourId, field);
        addAndMakeVisible (list);
        button (renew, "Renovar o cambiar", T ("Carga sus datos arriba. Conserva el número y las horas"), [this] { startRenewal(); });
        button (copy, "Copiar licencia", T ("Para mandarla otra vez"), [this] { if (auto* i = chosen()) { SystemClipboard::copyTextToClipboard (i->token); tell (T ("Licencia copiada."), good); } });
        button (withdraw, T ("Retirar permiso…"), T ("Que no pueda empezar más sesiones. Se puede devolver"), [this] { takeAway(); });
        button (giveBack, "Devolver permiso", {}, [this] { restore(); });
        button (hours, "Ver horas", T ("Abre en el navegador las horas por licencia y mes"), [this] { openHours(); });
        label (lService, "SERVICIO DE PERMISOS");
        button (prepare, T ("Preparar servicio…"), T ("Se hace una vez. Los pasos, en PONER-EN-MARCHA-PERMISO.md"), [this] { setUpService(); });
        button (check, "Comprobar servicio", {}, [this] { checkService(); });
        addAndMakeVisible (state);
        state.setFont (FontOptions (13.0f));
        state.setJustificationType (Justification::topLeft);
        state.setMinimumHorizontalScale (1.0f);
        load();
        list.updateContent();
        reset();
        enable();
        setSize (700, 800);
    }

    void paint (Graphics& g) override { g.setGradientFill (ColourGradient (bg2, 0, 0, bg1, (float) getWidth(), (float) getHeight(), false)); g.fillAll(); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (28, 20);
        auto pair = [&r] (Label& la, Component& a, Label& lb, Component& b, int percent)
        {
            auto row = r.removeFromTop (64);
            auto left = row.removeFromLeft (row.getWidth() * percent / 100 - 6);
            row.removeFromLeft (12);
            la.setBounds (left.removeFromTop (20)); a.setBounds (left);
            lb.setBounds (row.removeFromTop (20)); b.setBounds (row);
            r.removeFromTop (12);
        };
        pair (lHolder, holder, lUse, use, 50);
        lContact.setBounds (r.removeFromTop (20)); contact.setBounds (r.removeFromTop (44)); r.removeFromTop (12);
        pair (lUntil, until, lInstalls, installs, 50);
        auto row = r.removeFromTop (46);
        clear.setBounds (row.removeFromRight (110)); row.removeFromRight (10); issue.setBounds (row);
        r.removeFromTop (16);
        auto foot = r.removeFromBottom (128);
        lList.setBounds (r.removeFromTop (20));
        auto actions = r.removeFromBottom (34);
        r.removeFromBottom (10);
        list.setBounds (r);
        const int w = (actions.getWidth() - 4 * 8) / 5;
        for (auto* b : { &renew, &copy, &withdraw, &giveBack, &hours }) { b->setBounds (actions.removeFromLeft (w)); actions.removeFromLeft (8); }
        foot.removeFromTop (14);
        lService.setBounds (foot.removeFromTop (20));
        row = foot.removeFromTop (34);
        prepare.setBounds (row.removeFromLeft (170)); row.removeFromLeft (8); check.setBounds (row.removeFromLeft (170));
        foot.removeFromTop (8);
        state.setBounds (foot);
    }

    // ------------------------------------------------------------------ lista
    int getNumRows() override { return (int) items.size(); }
    void paintListBoxItem (int n, Graphics& g, int w, int h, bool on) override
    {
        if (n >= (int) items.size()) return;
        const auto& i = items[(size_t) n];
        if (on) { g.setColour (blue2.withAlpha (0.45f)); g.fillRect (0, 0, w, h); }
        g.setColour (txt); g.setFont (FontOptions (14.5f, Font::bold));
        g.drawText (i.holder + (i.use.isNotEmpty() ? T (" · ") + i.use : String()), 12, 3, w - 24, 20, Justification::centredLeft);
        const int day = txlic::parseDate (S (i.expires));
        const bool over = day < txlic::todayLocal();
        g.setColour (i.withdrawn.isNotEmpty() || over ? bad : dim); g.setFont (FontOptions (12.5f));
        g.drawText (i.serial + T (" · ") + (over ? T ("caducó el ") : T ("hasta ")) + U (txlic::formatDateEs (day)) + T (" · ") + String (i.installs) + T (" a la vez")
                        + (i.withdrawn.isNotEmpty() ? T (" · PERMISO RETIRADO: ") + i.withdrawn : String()), 12, 22, w - 24, 18, Justification::centredLeft);
    }
    void selectedRowsChanged (int) override { enable(); }
    Item* chosen() { const int n = list.getSelectedRow(); return n >= 0 && n < (int) items.size() ? &items[(size_t) n] : nullptr; }
    void enable()
    {
        auto* i = chosen();
        for (auto* b : { &renew, &copy }) b->setEnabled (i != nullptr);
        withdraw.setEnabled (i != nullptr && i->withdrawn.isEmpty());
        giveBack.setEnabled (i != nullptr && i->withdrawn.isNotEmpty());
        for (auto* b : { &issue, &check, &hours }) b->setEnabled (service.ready());
        if (! service.ready()) tell (T ("Antes de emitir hay que poner en marcha el servicio de permisos. Los pasos están en PONER-EN-MARCHA-PERMISO.md."), amber);
    }

    // ------------------------------------------------------------------ datos
    void load()
    {
        const auto s = JSON::parse (data.getChildFile ("servicio.json"));
        service = { s["direccion"].toString(), s["clave"].toString() };
        items.clear();
        const auto v = JSON::parse (data.getChildFile ("limitadas.json"));
        if (auto* a = v.getArray())
            for (auto& e : *a)
                items.push_back ({ e["numero"].toString(), e["titular"].toString(), e["uso"].toString(), e["contacto"].toString(), e["hasta"].toString(), e["licencia"].toString(), e["retirada"].toString(), (int) e["instalaciones"], (int64) e["revision"] });
    }
    bool save()
    {
        Array<var> a;
        for (auto& i : items)
        {
            auto* o = new DynamicObject();
            o->setProperty ("numero", i.serial); o->setProperty ("titular", i.holder); o->setProperty ("uso", i.use); o->setProperty ("contacto", i.contact);
            o->setProperty ("hasta", i.expires); o->setProperty ("instalaciones", i.installs); o->setProperty ("revision", i.revision); o->setProperty ("retirada", i.withdrawn); o->setProperty ("licencia", i.token);
            a.add (var (o));
        }
        const bool ok = data.getChildFile ("limitadas.json").replaceWithText (JSON::toString (var (a)));
        if (! ok) say (T ("No se ha podido guardar en ") + data.getFullPathName());
        list.updateContent(); list.repaint(); enable();
        return ok;
    }

    // ------------------------------------------------------------------ emitir y renovar
    void reset()
    {
        renewing.clear();
        for (auto* e : { &holder, &use, &contact, &until }) e->clear();
        if (! items.empty()) contact.setText (items.front().contact, false);
        installs.setText ("1", false);
        issue.setButtonText ("Emitir licencia");
    }
    void startRenewal()
    {
        auto* i = chosen();
        if (i == nullptr) return;
        renewing = i->serial;
        holder.setText (i->holder); use.setText (i->use); contact.setText (i->contact); installs.setText (String (i->installs));
        const int day = txlic::parseDate (S (i->expires));
        until.setText (U (txlic::formatDateEs (day)));
        issue.setButtonText (T ("Renovar ") + renewing);
        tell (T ("Cambia la fecha o lo que haga falta y pulsa «Renovar». Conserva el número y las horas; el cliente tiene que pegar la licencia nueva."), dim);
    }
    void emit()
    {
        const auto h = permits::oneLine (holder.getText(), 80), u = permits::oneLine (use.getText(), 120), c = permits::oneLine (contact.getText(), 120);
        if (h.isEmpty() || u.isEmpty() || c.isEmpty()) return tell (T ("Faltan datos: hacen falta el titular, el uso permitido y con quién hablar."), bad);
        const auto p = StringArray::fromTokens (until.getText().trim(), "/-.", {});
        const int day = p.size() == 3 ? txlic::parseDate (S (p[2].paddedLeft ('0', 4) + "-" + p[1].paddedLeft ('0', 2) + "-" + p[0].paddedLeft ('0', 2))) : -1;
        if (day < 0) return tell (T ("La fecha no se entiende. Escríbela como 31/03/2027."), bad);
        if (day < txlic::todayLocal()) return tell (T ("Esa fecha ya ha pasado."), bad);
        const int n = installs.getText().getIntValue();
        if (n < 1) return tell (T ("Tiene que haber al menos una instalación."), bad);
        if (! unlock()) return;
        Item old;
        for (auto& i : items) if (i.serial == renewing && renewing.isNotEmpty()) old = i;
        const auto l = permits::make (h, u, c, day, n, old.serial.isEmpty() ? 1 : old.revision + 1, old.serial, service);
        const auto tok = permits::sign (l, key);
        if (tok.isEmpty()) return say (T ("La licencia no supera la comprobación y no se ha guardado. Mira que no haya símbolos raros en los datos."));
        items.erase (std::remove_if (items.begin(), items.end(), [&] (auto& i) { return i.serial == old.serial && old.serial.isNotEmpty(); }), items.end());
        items.insert (items.begin(), { U (l.serial), h, u, c, U (txlic::formatDate (day)), tok, old.withdrawn, n, l.revision });
        if (! save()) return;
        list.selectRow (0);
        SystemClipboard::copyTextToClipboard (tok);
        const bool still = old.withdrawn.isNotEmpty();
        reset();
        tell (T ("Licencia ") + U (l.serial) + T (" emitida y copiada. El cliente la pega en Connect, con «Pegar licencia».") + (still ? T (" OJO: su permiso sigue retirado; pulsa «Devolver permiso» para que funcione.") : String()), still ? amber : good);
    }

    // ------------------------------------------------------------------ retirar y devolver
    bool tellService (const String& what, const Item& i, const String& reason)
    {
        int status = 0;
        MouseCursor::showWaitCursor();
        const auto r = permits::send (service, what, i.serial, reason, key, status);
        MouseCursor::hideWaitCursor();
        if (status == 200 && (bool) r["ok"]) return true;
        say (status == 0 ? T ("El servicio no responde. No se ha cambiado nada: comprueba la conexión y vuelve a probar.")
                         : status == 403 ? T ("El servicio no acepta la orden. No se ha cambiado nada. Comprueba la hora de este ordenador y que la clave de licencias sea la misma que pusiste en el servicio.")
                                         : T ("El servicio ha contestado con un error (") + String (status) + T ("). No se ha cambiado nada."));
        return false;
    }
    void takeAway()
    {
        auto* i = chosen();
        if (i == nullptr || ! service.ready()) return;
        AlertWindow w (T ("Retirar el permiso de ") + i->holder,
                       T ("Qué va a pasar:\n\n"
                          "• No podrá empezar sesiones nuevas en cuanto Connect hable con el servicio.\n"
                          "• Si ahora hay una sesión en marcha, NO se corta: termina cuando ellos la terminen.\n"
                          "• Un equipo sin conexión con el servicio puede seguir empezando sesiones hasta 7 días desde su último permiso.\n"
                          "• Las horas ya hechas no se borran. Puedes devolver el permiso cuando quieras.\n\n"
                          "El motivo lo verá el cliente en Connect, tal como lo escribas:"), MessageBoxIconType::NoIcon, this);
        w.setLookAndFeel (&getLookAndFeel());
        w.addTextEditor ("m", {}, "Motivo");
        w.addButton ("Retirar permiso", 1);
        w.addButton ("Cancelar", 0, KeyPress (KeyPress::escapeKey));
        String reason;
        do
        {
            if (w.runModalLoop() != 1) return;
            reason = permits::oneLine (w.getTextEditorContents ("m"), 200);
            if (reason.isEmpty()) say (T ("Escribe el motivo: es lo que va a leer el cliente."));
        } while (reason.isEmpty());
        if (! unlock() || ! tellService ("retirar", *i, reason)) return;
        i->withdrawn = reason;
        if (save()) tell (T ("Permiso retirado."), good);
    }
    void restore()
    {
        auto* i = chosen();
        if (i == nullptr || ! service.ready() || ! unlock() || ! tellService ("devolver", *i, {})) return;
        i->withdrawn.clear();
        if (save()) tell (T ("Permiso devuelto: ya puede empezar sesiones."), good);
    }
    void openHours()
    {
        if (service.ready() && unlock()) URL::createWithoutParsing (permits::panelLink (service, key)).launchInDefaultBrowser();
    }

    // ------------------------------------------------------------------ servicio
    void setUpService()
    {
        const auto keyFile = data.getChildFile ("TxSound_clave_servicio.txkey");
        const bool have = keyFile.existsAsFile();
        AlertWindow w (T ("Preparar el servicio"), have ? T ("La clave del servicio ya existe. Con su contraseña se vuelve a copiar, para pegarla en Cloudflare, y puedes corregir la dirección.")
                                                        : T ("Se crea la clave del servicio: distinta de la de licencias, y guardada aquí cifrada con una contraseña.\nAl aceptar queda copiada: pégala en Cloudflare, en el secreto SERVICIO_CLAVE."), MessageBoxIconType::NoIcon, this);
        w.setLookAndFeel (&getLookAndFeel());
        w.addTextEditor ("u", service.url.isEmpty() ? "https://" : service.url, T ("Dirección del servicio"));
        w.addTextEditor ("p", {}, T ("Contraseña (mínimo 12)"), true);
        if (! have) w.addTextEditor ("q", {}, T ("Repítela"), true);
        w.addButton ("Aceptar", 1, KeyPress (KeyPress::returnKey));
        w.addButton ("Cancelar", 0, KeyPress (KeyPress::escapeKey));
        while (w.runModalLoop() == 1)
        {
            const auto u = w.getTextEditorContents ("u").trim().trimCharactersAtEnd ("/"), p = w.getTextEditorContents ("p");
            if (! u.startsWith ("https://") || u.length() < 12 || u.substring (8).containsAnyOf ("/ ?#")) { say (T ("La dirección tiene que ser como https://nombre.cuenta.workers.dev, sin nada detrás.")); continue; }
            if (p.length() < 12) { say (T ("La contraseña tiene que tener al menos 12 caracteres.")); continue; }
            if (! have && p != w.getTextEditorContents ("q")) { say (T ("Las dos contraseñas no coinciden.")); continue; }
            txlic::SecretKey k;
            if (have)
            {
                if (txlic::decryptKeyFile (S (keyFile.loadFileAsString()), S (p), k) != txlic::KeyFileResult::Ok) { say (T ("La contraseña no es correcta.")); continue; }
            }
            else
            {
                if (! txlic::generateKey (k)) return say (T ("No se ha podido crear la clave."));
                const auto text = txlic::encryptKeyFile (k, S (p));
                if (text.empty() || ! keyFile.replaceWithText (U (text))) return say (T ("No se ha podido guardar la clave en ") + keyFile.getFullPathName());
            }
            if (! items.empty() && service.ready() && u != service.url
                && ! AlertWindow::showOkCancelBox (MessageBoxIconType::WarningIcon, T ("Cambiar la dirección"), T ("Las licencias ya emitidas llevan dentro la dirección de antes y seguirán preguntando allí. Habría que renovarlas todas."), "Cambiarla", "Cancelar", this))
                return;
            service = { u, U (txlic::toHex (k.pub, 32)) };
            auto* o = new DynamicObject();
            o->setProperty ("direccion", service.url); o->setProperty ("clave", service.pub);
            if (! data.getChildFile ("servicio.json").replaceWithText (JSON::toString (var (o)))) return say (T ("No se ha podido guardar."));
            SystemClipboard::copyTextToClipboard (U (txlic::b64urlEncode (k.seed, 32)) + "." + U (txlic::b64urlEncode (k.pub, 32)));
            enable();
            return tell (T ("Clave del servicio copiada. Pégala en Cloudflare, en el secreto SERVICIO_CLAVE, y luego copia cualquier otra cosa para que no se quede en el portapapeles."), amber);
        }
    }
    void checkService()
    {
        int status = 0;
        MouseCursor::showWaitCursor();
        const auto r = permits::ask (service.url + "/salud", {}, status);
        MouseCursor::hideWaitCursor();
        if (status == 0) return tell (T ("El servicio no responde. Comprueba la dirección y la conexión."), bad);
        if (status != 200 || ! (bool) r["ok"]) return tell (T ("El servicio contesta, pero no está bien montado (") + String (status) + T ("). Repasa los dos secretos y la base de datos."), bad);
        if (r["clave"].toString() != service.pub) return tell (T ("El servicio funciona, pero con otra clave. Vuelve a pegar SERVICIO_CLAVE, con «Preparar servicio»."), bad);
        const auto off = std::abs ((int64) r["hora"] - Time::currentTimeMillis() / 1000);
        if (off > 300) return tell (T ("El servicio está bien, pero el reloj de este ordenador va mal: ponlo en hora o no aceptará órdenes."), amber);
        if (! unlock()) return;
        // Una orden que no cambia nada: comprueba que la clave de licencias del servicio es la buena
        permits::send (service, "ver", "TXS-20270101-AAAA", {}, key, status);
        if (status == 403) return tell (T ("El servicio funciona, pero tiene otra clave pública de licencias. Repasa LICENCIAS_PUB."), bad);
        tell (status == 200 ? T ("El servicio está en marcha y todo coincide.") : T ("El servicio contesta con un error (") + String (status) + ").", status == 200 ? good : bad);
    }

    void tell (const String& t, Colour c) { state.setText (t, dontSendNotification); state.setColour (Label::textColourId, c); }
    void say (const String& t) { AlertWindow::showMessageBox (MessageBoxIconType::NoIcon, "Permisos de Connect", t, "Aceptar", this); }
};
