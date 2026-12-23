// TxComprobarSuite <plugin.vst3> <0|1 activada por defecto> [version anterior.vst3 | -] [ventana | -] ["Parametro=0..1" ...]
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_cryptography/juce_cryptography.h>
#include <iostream>
#include <windows.h>
#include "licensing/Trial.h"
#include "TxLicence.h"

static int fallos = 0;
static void ver (bool ok, const juce::String& t)
{
    std::cout << (ok ? "bien   " : "FALLO  ") << t << std::endl;
    if (! ok) ++fallos;
}

static std::unique_ptr<juce::AudioPluginInstance> cargar (const juce::String& ruta)
{
    juce::VST3PluginFormat f;
    juce::OwnedArray<juce::PluginDescription> d;
    f.findAllTypesForFile (d, ruta);
    if (d.isEmpty()) return {};
    juce::String error;
    auto p = f.createInstanceFromDescription (*d[0], 48000.0, 512, error);
    if (p == nullptr) std::cout << error << std::endl;
    return p;
}

static juce::AudioProcessorParameter* param (juce::AudioProcessor& p, const juce::String& nombre)
{
    for (auto* x : p.getParameters()) if (x->getName (100) == nombre) return x;
    return nullptr;
}

/** Ruido rosado a -20 dB; devuelve salida - entrada en dB de los ultimos 2 s . */
static float medir (juce::AudioPluginInstance& p, double segundos, bool pico = false)
{
    const int canales = juce::jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels(), 2), n = 512;
    juce::AudioBuffer<float> b (canales, n);
    juce::MidiBuffer m;
    juce::Random r (7);
    float z[2] {};
    double in = 0, out = 0;
    const int bloques = (int) (segundos * 48000 / n);
    for (int k = 0; k < bloques; ++k)
    {
        b.clear();
        for (int i = 0; i < n; ++i)
            for (int c = 0; c < 2; ++c)
            {
                z[c] = 0.95f * z[c] + 0.05f * (r.nextFloat() * 2 - 1);
                b.setSample (c, i, z[c] * 1.0f);
            }
        const bool mide = k > bloques - (int) (2 * 48000 / n);
        if (mide) in = pico ? juce::jmax (in, std::pow ((double) b.getMagnitude (0, n), 2.0)) : in + std::pow (b.getRMSLevel (0, 0, n), 2.0);
        p.processBlock (b, m);
        if (mide) out = pico ? juce::jmax (out, std::pow ((double) b.getMagnitude (0, n), 2.0)) : out + std::pow (b.getRMSLevel (0, 0, n), 2.0);
        if (k % 50 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
    }
    return (float) (10.0 * std::log10 ((out + 1e-20) / (in + 1e-20)));
}

/** Con el bypass puesto sale la entrada, muestra a muestra, con el retraso que declara el plugin. Y sin clics al ponerlo. */
static void bypass (juce::AudioPluginInstance& p)
{
    auto* b = param (p, "Bypass del plugin");
    ver (b != nullptr && p.getBypassParameter() != nullptr && p.getBypassParameter() != b && b->getValue() < 0.5f, "tiene bypass, y viene quitado; el de la ranura sigue aparte");
    if (b == nullptr) return;
    if (b == nullptr) return;
    const int canales = juce::jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels(), 2), n = 480, bloques = 300, lat = p.getLatencySamples();
    juce::AudioBuffer<float> io (canales, n), entra (1, n * bloques), sale (1, n * bloques);
    juce::MidiBuffer m;
    juce::Random r (3);
    float z = 0;
    for (int i = 0; i < entra.getNumSamples(); ++i) { z = 0.97f * z + 0.03f * (r.nextFloat() * 2 - 1); entra.setSample (0, i, z); }
    for (int k = 0; k < bloques; ++k)
    {
        if (k == 100) b->setValueNotifyingHost (1.0f);
        if (k == 250) b->setValueNotifyingHost (0.0f);
        io.clear();
        for (int c = 0; c < 2; ++c) io.copyFrom (c, 0, entra, 0, k * n, n);
        p.processBlock (io, m);
        sale.copyFrom (0, k * n, io, 0, 0, n);
        if (k % 50 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
    }
    float peor = 0, salto = 0, normal = 0;
    for (int i = 110 * n; i < 250 * n; ++i) if (i >= lat) peor = juce::jmax (peor, std::abs (sale.getSample (0, i) - entra.getSample (0, i - lat)));
    for (int i = 60 * n + 1; i < bloques * n; ++i)
    {
        const float d = std::abs (sale.getSample (0, i) - sale.getSample (0, i - 1));
        const bool cambio = (i >= 100 * n && i < 102 * n) || (i >= 250 * n && i < 252 * n);
        (cambio ? salto : normal) = juce::jmax (cambio ? salto : normal, d);
    }
    ver (peor < 1.0e-6f, "con bypass sale la entrada exacta, a " + juce::String (lat) + " muestras [" + juce::String (peor, 7) + "]");
    ver (salto < normal * 1.6f + 0.002f, "ponerlo y quitarlo no hace clic [" + juce::String (salto, 4) + " / " + juce::String (normal, 4) + "]");
}

/** La ventana de un VST3 es una ventana de Windows dentro de la nuestra: se le pide que se pinte, fuera de la pantalla. */
static juce::Image retratar (juce::Component& c)
{
    c.setTopLeftPosition (-20000, 0);
    c.addToDesktop (juce::ComponentPeer::windowIsTemporary);
    c.setVisible (true);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (900);
    auto h = (HWND) c.getWindowHandle();
    RECT r {};
    GetClientRect (h, &r);
    const int w = r.right, a = r.bottom;
    if (w <= 0 || a <= 0) return {};
    auto dc = GetDC (h), mem = CreateCompatibleDC (dc);
    auto bmp = CreateCompatibleBitmap (dc, w, a);
    auto antes = SelectObject (mem, bmp);
    PrintWindow (h, mem, 2 | PW_CLIENTONLY);
    BITMAPINFO bi {};
    bi.bmiHeader = { sizeof (BITMAPINFOHEADER), w, -a, 1, 32, BI_RGB, 0, 0, 0, 0, 0 };
    std::vector<juce::uint32> px ((size_t) (w * a));
    SelectObject (mem, antes);
    GetDIBits (mem, bmp, 0, (UINT) a, px.data(), &bi, DIB_RGB_COLORS);
    DeleteObject (bmp); DeleteDC (mem); ReleaseDC (h, dc);
    juce::Image img (juce::Image::RGB, w, a, true);
    juce::Image::BitmapData d (img, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < a; ++y) for (int x = 0; x < w; ++x) d.setPixelColour (x, y, juce::Colour (px[(size_t) (y * w + x)] | 0xff000000u));
    c.removeFromDesktop();
    return img;
}

/** --bloqueo <plugin.vst3> <producto> <activa|terminada> <captura.png>
    Con TXSOUND_LICENCE_DIR en una carpeta propia: deja la demo recien empezada o ya terminada, abre una sesion guardada con
    ajustes cambiados, comprueba que se conservan y escribe una huella del audio. Las dos huellas tienen que coincidir. */
static int bloqueo (const juce::StringArray& a)
{
    const juce::File base (juce::SystemStats::getEnvironmentVariable ("TXSOUND_LICENCE_DIR", {}));
    if (a.size() < 5 || ! base.isDirectory()) { std::cout << "falta TXSOUND_LICENCE_DIR" << std::endl; return 2; }
    const bool terminada = a[3] == "terminada";
    const int hoy = (int) (juce::Time::getCurrentTime().toMilliseconds() / 86400000);
    tx::lic::Trial demo (tx::lic::Trial::defaultFolder(), a[2], juce::String (txlic::formatMachineId (txlic::currentMachine())));
    demo.begin (terminada ? hoy - 45 : hoy);
    ver (demo.daysLeft (hoy) == (terminada ? 0 : 30), "demo " + a[3]);

    // Con la mitad de los ajustes al azar algun plugin se queda mudo (una escucha de llave, una puerta): se prueba otro grupo
    for (int grupo = 1; grupo <= 5; ++grupo)
    {
    auto p = cargar (a[1]);
    if (p == nullptr) { ver (false, "carga"); return 1; }
    auto& ps = p->getParameters();
    for (int i = 0; i < ps.size(); ++i)
        if (i % 5 == grupo % 5 && ! ps[i]->getName (100).startsWith ("MIDI CC") && ! ps[i]->getName (100).containsIgnoreCase ("bypass"))
            ps[i]->setValueNotifyingHost (0.6f);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    juce::MemoryBlock sesion;
    p->getStateInformation (sesion);

    auto q = cargar (a[1]);
    q->enableAllBuses();
    q->setStateInformation (sesion.getData(), (int) sesion.getSize());
    juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
    juce::StringArray distintos;
    for (int i = 0; i < ps.size(); ++i)
    {
        // En un mando de opciones, el host guarda 0,6 y el plugin la opcion mas cercana: se compara lo que se lee
        auto *x = ps[i], *y = q->getParameters()[i];
        if (std::abs (x->getValue() - y->getValue()) > 1.0e-4f && x->getText (x->getValue(), 60) != y->getText (y->getValue(), 60))
            distintos.add (x->getName (60) + " " + x->getText (x->getValue(), 60) + " / " + y->getText (y->getValue(), 60));
    }

    q->prepareToPlay (48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (q->createEditorIfNeeded());
    juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
    const int canales = juce::jmax (q->getTotalNumInputChannels(), q->getTotalNumOutputChannels(), 2);
    juce::AudioBuffer<float> b (canales, 512);
    juce::MidiBuffer midi;
    juce::Random r (11);
    juce::MemoryOutputStream todo;
    float pico = 0;
    for (int k = 0; k < 470; ++k)       // 5 s
    {
        b.clear();
        for (int i = 0; i < 512; ++i) for (int c = 0; c < 2; ++c) b.setSample (c, i, 0.2f * (r.nextFloat() * 2 - 1) * (k % 90 < 45 ? 1.0f : 0.05f));
        q->processBlock (b, midi);
        pico = juce::jmax (pico, b.getMagnitude (0, 512));
        for (int c = 0; c < juce::jmin (2, q->getTotalNumOutputChannels()); ++c) todo.write (b.getReadPointer (c), 512 * sizeof (float));
    }
    if (pico <= 0.001f && grupo < 5) continue;
    ver (distintos.isEmpty(), "la sesion abre con todos sus ajustes " + distintos.joinIntoString ("; "));
    ver (pico > 0.001f, "suena, con el grupo " + juce::String (grupo));
    std::cout << "huella " << juce::MD5 (todo.getData(), todo.getDataSize()).toHexString() << std::endl;
    if (ed != nullptr)
    {
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        const auto img = retratar (*ed);
        const juce::File f (a[4]);
        f.deleteFile();
        juce::FileOutputStream os (f);
        juce::PNGImageFormat().writeImageToStream (img, os);
    }
    ed.reset();
    break;
    }
    return fallos == 0 ? 0 : 1;
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI gui;
    juce::StringArray a (argv + 1, argc - 1);
    if (a.size() > 0 && a[0] == "--bloqueo") return bloqueo (a);
    if (a.size() < 2) return 2;

    auto p = cargar (a[0]);
    if (p == nullptr) { ver (false, "carga " + a[0]); return 1; }
    ver (true, "carga " + p->getName() + " " + p->getPluginDescription().version);
    p->enableAllBuses();
    p->prepareToPlay (48000.0, 512);

    auto* on = param (*p, "Compensar ganancia");
    auto* modo = param (*p, "Compensar por");
    ver (on != nullptr && modo != nullptr, "tiene los dos parametros");
    if (on == nullptr || modo == nullptr) return 1;
    const bool porDefecto = a[1] == "1";
    ver ((on->getValue() > 0.5f) == porDefecto, juce::String ("al insertarlo viene ") + (porDefecto ? "activada" : "desactivada"));
    ver (modo->getText (modo->getValue(), 20) == "LUFS", "y mide por LUFS");

    bypass (*p);

    if (a.size() > 4)
    {
        for (int i = 4; i < a.size(); ++i)
        {
            auto* x = param (*p, a[i].upToLastOccurrenceOf ("=", false, false));
            ver (x != nullptr, "parametro " + a[i]);
            if (x != nullptr) x->setValueNotifyingHost (a[i].fromLastOccurrenceOf ("=", false, false).getFloatValue());
        }
        on->setValueNotifyingHost (0.0f);
        const float sin = medir (*p, 8.0);
        ver (std::abs (sin) > 2.0f, "sin compensar cambia el nivel [" + juce::String (sin, 2) + " dB]");
        on->setValueNotifyingHost (1.0f);
        for (int i = 0; i < 3; ++i)
        {
            modo->setValueNotifyingHost ((float) i / 2.0f);
            const float con = medir (*p, 9.0, i == 0);
            ver (std::abs (con) < (i == 0 ? 2.0f : 0.7f), juce::String ("compensada por ") + modo->getText (modo->getValue(), 20) + " [" + juce::String (con, 2) + " dB]");
        }
    }
    else
        for (auto* x : p->getParameters()) if (! x->getName (100).startsWith ("MIDI CC")) std::cout << "       " << x->getName (100) << " = " << x->getValue() << std::endl;

    if (a.size() > 3 && a[3] != "-")
    {
        on->setValueNotifyingHost (1.0f);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditorIfNeeded());
        ver (ed != nullptr, "ventana " + (ed != nullptr ? juce::String (ed->getWidth()) + " x " + juce::String (ed->getHeight()) : juce::String()));
    }

    // Una sesion hecha con la version anterior se abre con la compensacion apagada
    if (a.size() > 2 && a[2] != "-")
    {
        auto viejo = cargar (a[2]);
        ver (viejo != nullptr, "version anterior: abre");
        if (viejo != nullptr && param (*viejo, "Compensar ganancia") != nullptr)
        {
            // Una sesion de la version anterior, con todos los ajustes movidos: tiene que abrirse con los mismos
            juce::Random azar (7);
            for (auto* x : viejo->getParameters()) if (! x->getName (100).startsWith ("MIDI CC") && ! x->getName (100).containsIgnoreCase ("bypass")) x->setValueNotifyingHost (azar.nextFloat());
            juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
            juce::MemoryBlock s;
            viejo->getStateInformation (s);
            // La referencia es la propia version anterior con esa sesion recien abierta: ya con los selectores redondeados
            auto antes = cargar (a[2]), nuevo = cargar (a[0]);
            for (auto* q : { antes.get(), nuevo.get() }) q->setStateInformation (s.getData(), (int) s.getSize());
            juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
            juce::StringArray distintos;
            int n = 0;
            // Por identificador: en FX varios se llaman igual
            const auto id = [] (juce::AudioProcessorParameter* x) { auto* h = dynamic_cast<juce::HostedAudioProcessorParameter*> (x); return h != nullptr ? h->getParameterID() : juce::String(); };
            for (auto* x : antes->getParameters())
            {
                if (x->getName (100).startsWith ("MIDI CC")) continue;
                juce::AudioProcessorParameter* y = nullptr;
                for (auto* z : nuevo->getParameters()) if (id (z) == id (x)) { y = z; break; }
                ++n;
                if (y == nullptr || std::abs (x->getValue() - y->getValue()) > 0.002f) distintos.add (x->getName (100) + " " + juce::String (x->getValue(), 3) + "/" + (y ? juce::String (y->getValue(), 3) : juce::String ("no esta")));
            }
            ver (distintos.isEmpty(), "sesion de la version anterior: los " + juce::String (n) + " ajustes iguales " + distintos.joinIntoString (", "));

            if (auto* b = viejo->getBypassParameter())
                for (float puesto : { 1.0f, 0.0f })
                {
                    b->setValueNotifyingHost (puesto);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
                    juce::MemoryBlock m;
                    viejo->getStateInformation (m);
                    auto otro = cargar (a[0]);
                    otro->setStateInformation (m.getData(), (int) m.getSize());
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
                    auto* c = otro->getBypassParameter();
                    ver (c != nullptr && std::abs (c->getValue() - puesto) < 0.01f, puesto > 0.5f ? "sesion de la version anterior en bypass: se abre en bypass" : "y sin bypass, sonando");
                }
        }
        else if (viejo != nullptr)
        {
            juce::MemoryBlock s;
            viejo->getStateInformation (s);
            on->setValueNotifyingHost (1.0f);
            p->setStateInformation (s.getData(), (int) s.getSize());
            juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
            ver (on->getValue() < 0.5f, "sesion anterior: se abre apagada");
        }
    }
    on->setValueNotifyingHost (1.0f);
    modo->setValueNotifyingHost (0.5f);
    juce::MemoryBlock s;
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    p->getStateInformation (s);
    auto q = cargar (a[0]);
    q->setStateInformation (s.getData(), (int) s.getSize());
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
    ver (param (*q, "Compensar ganancia")->getValue() > 0.5f && std::abs (param (*q, "Compensar por")->getValue() - 0.5f) < 0.01f, "sesion nueva: recuerda activada y RMS");
    std::cout << (fallos == 0 ? "Todo bien" : "fallos: " + juce::String (fallos)) << std::endl;
    return fallos == 0 ? 0 : 1;
}
