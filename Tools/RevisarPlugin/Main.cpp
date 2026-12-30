// TxRevisarPlugin <plugin.vst3> <parte> [...]     Con TXSOUND_LICENCE_DIR en una carpeta propia, para no tocar la licencia del equipo.
//   formatos        44,1 a 192 kHz, bufer de 32 a 2048 y variable, mono y estereo
//   extremos        silencio, senal enorme, NaN e infinito: se recupera solo
//   estado          todos los parametros al azar, guardados y abiertos en otra copia: mismos valores y mismo sonido
//   automatizacion  cada parametro de golpe de un lado a otro: chasquidos
//   ventana         abrir y cerrar 40 veces: memoria y recursos de Windows
//   copias          8 a la vez en 8 hilos: mismo sonido que una sola. Y consumo
//   latencia        la declarada es la real. Y bypass, tambien al cambiarlo muchas veces
//   huella <wav>    el sonido con ajustes fijos, para compararlo con otra version
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <iostream>
#include <thread>
#include <windows.h>
#include <psapi.h>

using Plugin = std::unique_ptr<juce::AudioPluginInstance>;
static int fallos = 0;
static void ver (bool ok, const juce::String& t) { std::cout << (ok ? "bien   " : "FALLO  ") << t << std::endl; if (! ok) ++fallos; }
static void nota (const juce::String& t) { std::cout << "nota   " << t << std::endl; }
static void bombear (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

static juce::String ruta;
static LONG WINAPI reventar (EXCEPTION_POINTERS* e) { std::cout << "FALLO  el plugin se cierra de golpe, codigo " << std::hex << e->ExceptionRecord->ExceptionCode << std::endl; std::_Exit (3); }
static Plugin cargar (double hz = 48000.0, int bloque = 512)
{
    juce::VST3PluginFormat f;
    juce::OwnedArray<juce::PluginDescription> d;
    f.findAllTypesForFile (d, ruta);
    if (d.isEmpty()) return {};
    juce::String e;
    auto p = f.createInstanceFromDescription (*d[0], hz, bloque, e);
    if (p != nullptr) p->setPlayConfigDetails (p->getTotalNumInputChannels(), p->getTotalNumOutputChannels(), hz, bloque);
    return p;
}

static bool propio (juce::AudioProcessorParameter* x)
{
    const auto n = x->getName (100);
    return ! n.startsWith ("MIDI CC") && ! n.containsIgnoreCase ("bypass") && ! n.containsIgnoreCase ("Program");
}
static juce::String id (juce::AudioProcessorParameter* x) { auto* h = dynamic_cast<juce::HostedAudioProcessorParameter*> (x); return h != nullptr ? h->getParameterID() : juce::String(); }
static int canales (juce::AudioProcessor& p) { return juce::jmax (1, p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()); }

/** Musica de mentira: tonos, golpes y ruido, siempre la misma para el mismo instante. */
static float musica (juce::int64 i, double hz, int c)
{
    const double t = (double) i / hz, golpe = std::fmod (t, 0.5);
    const auto h = (juce::uint32) ((i * 2654435761LL + c * 97) ^ (i >> 7)) * 2246822519u;
    return (float) (0.12 * std::sin (t * 1382.3) + 0.08 * std::sin (t * 6911.5 + c) + 0.35 * std::exp (-golpe * 25.0) * std::sin (golpe * 690.0) + 0.03 * ((h >> 8) / 8388608.0 - 1.0));
}

struct Resultado { juce::AudioBuffer<float> audio; bool finito = true; float pico = 0; };

static Resultado pasar (juce::AudioProcessor& p, double hz, int total, std::function<int()> bloque, std::function<float (juce::int64, int)> senal, std::function<void (int)> antes = {})
{
    Resultado r;
    const int cs = p.getTotalNumOutputChannels(), max = 2048;
    r.audio.setSize (juce::jmax (1, cs), total);
    juce::AudioBuffer<float> b (canales (p), max);
    juce::MidiBuffer m;
    for (int pos = 0; pos < total;)
    {
        const int n = juce::jmin (total - pos, bloque());
        if (antes) antes (pos);
        juce::AudioBuffer<float> v (b.getArrayOfWritePointers(), b.getNumChannels(), n);
        v.clear();
        for (int c = 0; c < p.getTotalNumInputChannels(); ++c) for (int i = 0; i < n; ++i) v.setSample (c, i, senal (pos + i, c));
        m.clear();
        p.processBlock (v, m);
        for (int c = 0; c < cs; ++c)
            for (int i = 0; i < n; ++i)
            {
                const float x = v.getSample (c, i);
                if (! std::isfinite (x)) r.finito = false;
                r.pico = juce::jmax (r.pico, std::isfinite (x) ? std::abs (x) : 0.0f);
                r.audio.setSample (c, pos + i, std::isfinite (x) ? x : 0.0f);
            }
        pos += n;
    }
    juce::ignoreUnused (hz);
    return r;
}
static std::function<int()> fijo (int n) { return [n] { return n; }; }
static std::function<float (juce::int64, int)> musicaA (double hz) { return [hz] (juce::int64 i, int c) { return musica (i, hz, c); }; }

static float difiere (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int desde = 0)
{
    float peor = 0;
    for (int c = 0; c < juce::jmin (a.getNumChannels(), b.getNumChannels()); ++c)
        for (int i = desde; i < juce::jmin (a.getNumSamples(), b.getNumSamples()); ++i) peor = juce::jmax (peor, std::abs (a.getSample (c, i) - b.getSample (c, i)));
    return peor;
}
static juce::String db (float x) { return juce::String (juce::Decibels::gainToDecibels (x, -200.0f), 1) + " dB"; }

static void formatos()
{
    for (double hz : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        juce::StringArray mal;
        juce::String detalle;
        juce::AudioBuffer<float> ref;
        for (int bloque : { 512, 32, 64, 128, 1024, 2048, 0 })
        {
            auto p = cargar (hz, bloque == 0 ? 2048 : bloque);
            p->prepareToPlay (hz, bloque == 0 ? 2048 : bloque);
            juce::Random az (5);
            auto r = pasar (*p, hz, (int) (hz * 1.5), bloque == 0 ? std::function<int()> ([&] { return 1 + az.nextInt (2047); }) : fijo (bloque), musicaA (hz));
            const auto que = bloque == 0 ? juce::String ("variable") : juce::String (bloque);
            if (! r.finito || r.pico > 4.0f) mal.add (que + ": pico " + juce::String (r.pico));
            if (bloque == 512) ref = r.audio;
            else detalle << " " << que << "=" << db (difiere (ref, r.audio));
            p->releaseResources();
        }
        ver (mal.isEmpty(), juce::String (hz / 1000.0, 1) + " kHz " + mal.joinIntoString ("; ") + "  frente a 512:" + detalle);
    }
    // De una frecuencia a otra y vuelta, sin cargarlo de nuevo
    auto p = cargar(), q = cargar();
    p->prepareToPlay (48000, 512); auto a = pasar (*p, 48000, 48000, fijo (512), musicaA (48000)); p->releaseResources();
    p->prepareToPlay (192000, 2048); pasar (*p, 192000, 96000, fijo (2048), musicaA (192000)); p->releaseResources();
    p->prepareToPlay (48000, 512); auto b = pasar (*p, 48000, 48000, fijo (512), musicaA (48000));
    ver (b.finito && b.pico < 4.0f, "cambiar de frecuencia y volver [" + db (difiere (a.audio, b.audio)) + " frente a la primera vez]");

    auto m = cargar();
    juce::AudioProcessor::BusesLayout l = m->getBusesLayout();
    if (l.inputBuses.size() > 0) l.inputBuses.getReference (0) = juce::AudioChannelSet::mono();
    if (l.outputBuses.size() > 0) l.outputBuses.getReference (0) = juce::AudioChannelSet::mono();
    if (m->setBusesLayout (l))
    {
        m->prepareToPlay (48000, 512);
        auto r = pasar (*m, 48000, 96000, fijo (512), musicaA (48000));
        ver (r.finito && r.pico < 4.0f && r.pico > 0.001f, "en mono suena [" + db (r.pico) + "]");
    }
    else nota ("no admite mono");
}

static void ajustar (juce::AudioProcessor& p, int semilla)
{
    juce::Random r (semilla);
    for (auto* x : p.getParameters()) if (propio (x)) x->setValueNotifyingHost (r.nextFloat());
}

static void extremos()
{
    for (int vuelta = 0; vuelta < 10; ++vuelta)      // la segunda ronda, con la llave (sidechain) enchufada y los ajustes al azar
    {
        const int caso = vuelta % 5;
        const bool llave = vuelta >= 5;
        const char* nombre[] { "silencio", "+60 dB", "NaN", "infinito", "casi cero (desnormales)" };
        auto p = cargar(), limpio = cargar();
        for (auto* q : { p.get(), limpio.get() })
        {
            if (llave) { q->enableAllBuses(); ajustar (*q, 11 + caso); }
            q->prepareToPlay (48000, 512);
        }
        auto r = pasar (*p, 48000, 48000, fijo (512), [caso] (juce::int64 i, int c) -> float
        {
            if (caso == 0) return 0.0f;
            if (caso == 1) return 1000.0f * musica (i, 48000, c);
            if (caso == 4) return (i & 1) ? 1.0e-40f : -1.0e-41f;
            const float malo = caso == 2 ? std::numeric_limits<float>::quiet_NaN() : std::numeric_limits<float>::infinity();
            return i % 700 == 5 ? malo : musica (i, 48000, c);
        });
        // Despues, musica normal: a los 6 segundos tiene que sonar como en uno que no ha pasado por eso
        auto d = pasar (*p, 48000, 48000 * 8, fijo (512), musicaA (48000));
        auto l0 = pasar (*limpio, 48000, 48000, fijo (512), [] (juce::int64, int) { return 0.0f; });
        auto l = pasar (*limpio, 48000, 48000 * 8, fijo (512), musicaA (48000));
        float cola = 0, bueno = 0;
        const auto fin = pasar (*p, 48000, 48000, fijo (512), musicaA (48000));      // que lo malo pase de largo no es fallo del plugin; quedarse asi, si
        const auto finL = pasar (*limpio, 48000, 48000, fijo (512), musicaA (48000));
        cola = fin.audio.getMagnitude (0, 0, 48000); bueno = finL.audio.getMagnitude (0, 0, 48000);
        juce::ignoreUnused (d, l);
        const bool vuelve = std::abs (juce::Decibels::gainToDecibels (cola, -120.0f) - juce::Decibels::gainToDecibels (bueno, -120.0f)) < 1.5f;
        ver ((r.finito || caso == 2 || caso == 3) && fin.finito && vuelve && (caso != 0 || llave || r.pico < 0.001f),
             juce::String (llave ? "con llave y ajustes al azar, " : "") + nombre[caso] + (r.finito ? "" : ", deja pasar NaN") + (fin.finito ? "" : ", se queda en NaN") + ": despues " + db (cola) + ", normal " + db (bueno) + (caso == 0 ? ", en silencio " + db (r.pico) : juce::String()));
    }
}

static void azar (juce::AudioProcessor& p, int semilla) { ajustar (p, semilla); }

static void estado()
{
    for (int s = 1; s <= 6; ++s)
    {
        auto p = cargar();
        p->prepareToPlay (48000, 512);
        azar (*p, s);
        bombear (150);
        pasar (*p, 48000, 4800, fijo (512), musicaA (48000));
        bombear (50);
        juce::MemoryBlock m, m2;
        p->getStateInformation (m);
        auto a = cargar(), b = cargar();
        juce::StringArray mal;
        for (auto* q : { a.get(), b.get() }) { q->setStateInformation (m.getData(), (int) m.getSize()); }
        bombear (200);
        for (int i = 0; i < p->getParameters().size(); ++i)
        {
            auto* x = p->getParameters()[i]; auto* y = a->getParameters()[i];
            if (propio (x) && std::abs (x->getValue() - y->getValue()) > 1.0e-4f && x->getText (x->getValue(), 40) != y->getText (y->getValue(), 40)) mal.add (x->getName (40) + " " + x->getText (x->getValue(), 20) + "/" + y->getText (y->getValue(), 20));
        }
        a->getStateInformation (m2);
        for (auto* q : { a.get(), b.get() }) q->prepareToPlay (48000, 512);
        auto ra = pasar (*a, 48000, 96000, fijo (512), musicaA (48000)), rb = pasar (*b, 48000, 96000, fijo (512), musicaA (48000));
        // Un estado cortado o de otra cosa no lo rompe
        for (int corte : { 0, 1, 7, (int) m.getSize() / 2, (int) m.getSize() - 3 }) b->setStateInformation (m.getData(), juce::jmax (0, corte));
        auto rc = pasar (*b, 48000, 24000, fijo (512), musicaA (48000));
        ver (mal.isEmpty() && ra.finito && rc.finito, "ajustes al azar " + juce::String (s) + ": guardar y abrir [dos copias difieren " + db (difiere (ra.audio, rb.audio)) + ", pico " + db (ra.pico) + "] " + mal.joinIntoString ("; ").substring (0, 300));
    }
}

/** La mayor discontinuidad: la segunda diferencia de una senal grave y suave es minima, y un chasquido la dispara. */
static float brusco (const juce::AudioBuffer<float>& a, int desde, int hasta)
{
    float peor = 0;
    for (int c = 0; c < juce::jmin (2, a.getNumChannels()); ++c)
        for (int i = juce::jmax (2, desde); i < hasta; ++i) peor = juce::jmax (peor, std::abs (a.getSample (c, i) - 2 * a.getSample (c, i - 1) + a.getSample (c, i - 2)));
    return peor;
}

static void automatizacion()
{
    auto grave = [] (juce::int64 i, int) { return 0.25f * (float) std::sin ((double) i * juce::MathConstants<double>::twoPi * 110.0 / 48000.0); };
    auto base = cargar();
    int n = 0;
    juce::StringArray lista;
    for (int k = 0; k < base->getParameters().size(); ++k)
    {
        if (! propio (base->getParameters()[k])) continue;
        ++n;
        auto p = cargar (48000, 128);
        p->prepareToPlay (48000, 128);
        auto* x = p->getParameters()[k];
        const float v0 = x->getValue();
        float quieto = 0, mueve = 0;
        // Quieto en cada extremo, y despues saltando cada 50 ms
        for (float v : { 0.0f, 1.0f })
        {
            x->setValueNotifyingHost (v);
            auto r = pasar (*p, 48000, 48000, fijo (128), grave);
            quieto = juce::jmax (quieto, brusco (r.audio, 24000, 48000));
        }
        // Control: el mismo tramo sin mover nada (algun plugin tiene sus propios escalones)
        quieto = juce::jmax (quieto, brusco (pasar (*p, 48000, 48000, fijo (128), grave).audio, 2432, 48000));
        bool arriba = false;
        auto r = pasar (*p, 48000, 48000, fijo (128), [&, desfase = (juce::int64) 0] (juce::int64 i, int c) { return grave (i, c); }, [&] (int pos) { if (pos % 2432 == 0) { arriba = ! arriba; x->setValueNotifyingHost (arriba ? 0.0f : 1.0f); } });
        mueve = brusco (r.audio, 2432, 48000);
        if (mueve > juce::jmax (0.012f, quieto * 4.0f)) lista.add ((x->isDiscrete() && x->getNumSteps() < 50 ? "[opcion] " : "[MANDO] ") + x->getName (40) + " (" + id (x) + ") " + juce::String (mueve, 3) + " frente a " + juce::String (quieto, 4) + (p->getLatencySamples() != base->getLatencySamples() ? " cambia la latencia" : ""));
        juce::ignoreUnused (v0);
        if (! r.finito) ver (false, "NaN al automatizar " + x->getName (40));
        if (n % 10 == 0) bombear (1);
    }
    nota (juce::String (n) + " parametros; con salto al automatizar: " + juce::String (lista.size()));
    for (auto& l : lista) std::cout << "       " << l << std::endl;
}

// Automatizacion como la de un proyecto: de un extremo al otro en 250 ms, con un valor por bloque de 128
static void rampa()
{
    auto grave = [] (juce::int64 i, int) { return 0.25f * (float) std::sin ((double) i * juce::MathConstants<double>::twoPi * 110.0 / 48000.0); };
    auto base = cargar();
    int n = 0;
    juce::StringArray lista;
    for (int k = 0; k < base->getParameters().size(); ++k)
    {
        auto* b = base->getParameters()[k];
        if (! propio (b) || (b->isDiscrete() && b->getNumSteps() < 50)) continue;
        ++n;
        auto p = cargar (48000, 128);
        p->prepareToPlay (48000, 128);
        auto* x = p->getParameters()[k];
        float quieto = 0;
        for (float v : { 0.0f, 0.5f, 1.0f })
        {
            x->setValueNotifyingHost (v);
            pasar (*p, 48000, 24000, fijo (128), [&] (juce::int64 i, int c) { return grave (i, c); });
            quieto = juce::jmax (quieto, brusco (pasar (*p, 48000, 48000, fijo (128), [&] (juce::int64 i, int c) { return grave (i + 24000, c); }).audio, 2, 48000));
        }
        const float mueve = brusco (pasar (*p, 48000, 48000, fijo (128), [&] (juce::int64 i, int c) { return grave (i + 24000, c); },
            [&] (int pos) { const float f = (float) (pos % 24000) / 12000.0f; x->setValueNotifyingHost (f < 1 ? 1 - f : f - 1); }).audio, 2, 48000);
        if (mueve > juce::jmax (0.004f, quieto * 3.0f)) lista.add (x->getName (40) + " (" + id (x) + ") " + juce::String (mueve, 4) + " frente a " + juce::String (quieto, 4));
        if (n % 10 == 0) bombear (1);
    }
    nota (juce::String (n) + " mandos en rampa; con chasquido: " + juce::String (lista.size()));
    for (auto& l : lista) std::cout << "       " << l << std::endl;
}

// Un tono fijo durante 6 s sin tocar nada: donde hay escalones
static void tono()
{
    auto p = cargar (48000, 128);
    p->prepareToPlay (48000, 128);
    auto r = pasar (*p, 48000, 48000 * 6, fijo (128), [] (juce::int64 i, int) { return 0.25f * (float) std::sin ((double) i * juce::MathConstants<double>::twoPi * 110.0 / 48000.0); });
    juce::StringArray donde;
    for (int i = 4800; i < 48000 * 6; i += 480)
        if (const float x = brusco (r.audio, i, i + 480); x > 0.01f) donde.add (juce::String (i / 48) + " ms: " + juce::String (x, 3));
    nota ("latencia " + juce::String (p->getLatencySamples()) + "; escalones con un tono fijo: " + juce::String (donde.size()) + "  " + donde.joinIntoString (", ").substring (0, 600));
}

static void ventana()
{
    auto medida = [] { PROCESS_MEMORY_COUNTERS_EX m {}; GetProcessMemoryInfo (GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*) &m, sizeof (m)); return std::array<double, 4> { m.PrivateUsage / 1048576.0, (double) GetGuiResources (GetCurrentProcess(), GR_GDIOBJECTS), (double) GetGuiResources (GetCurrentProcess(), GR_USEROBJECTS), 0.0 }; };
    auto p = cargar();
    p->prepareToPlay (48000, 512);
    auto abrir = [&] (int veces)
    {
        for (int i = 0; i < veces; ++i)
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditorIfNeeded());
            if (ed == nullptr) return false;
            ed->setTopLeftPosition (-20000, 0);
            ed->addToDesktop (juce::ComponentPeer::windowIsTemporary);
            ed->setVisible (true);
            pasar (*p, 48000, 4800, fijo (512), musicaA (48000));
            bombear (i % 4 == 0 ? 120 : 15);
            ed->removeFromDesktop();
        }
        return true;
    };
    ver (abrir (10), "abre su ventana");
    bombear (400);
    const auto a = medida();
    abrir (40);
    bombear (400);
    auto b = medida();
    if (b[0] - a[0] >= 8)       // si sube, otras 80: lo que cuenta es si sigue subiendo
    {
        abrir (40); bombear (400); const auto m1 = medida();
        abrir (40); bombear (400); const auto m2 = medida();
        nota ("memoria tanda a tanda: " + juce::String (a[0], 1) + " " + juce::String (b[0], 1) + " " + juce::String (m1[0], 1) + " " + juce::String (m2[0], 1) + " MB");
        b = m2; b[0] = a[0] + m2[0] - m1[0];
    }
    ver (b[0] - a[0] < 8 && b[1] - a[1] < 20 && b[2] - a[2] < 20, "40 veces mas: memoria " + juce::String (a[0], 1) + " -> " + juce::String (b[0], 1) + " MB, GDI " + juce::String (a[1]) + " -> " + juce::String (b[1]) + ", ventanas " + juce::String (a[2]) + " -> " + juce::String (b[2]));
    // Quitarlo con la ventana recien cerrada, y ponerlo y quitarlo muchas veces
    p.reset();
    const auto c = medida();
    for (int i = 0; i < 30; ++i) { auto q = cargar(); q->prepareToPlay (48000, 512); pasar (*q, 48000, 1024, fijo (512), musicaA (48000)); if (i % 5 == 0) bombear (5); }
    bombear (300);
    const auto d = medida();
    ver (d[0] - c[0] < 20, "30 veces poner y quitar el plugin: memoria " + juce::String (c[0], 1) + " -> " + juce::String (d[0], 1) + " MB");
}

static void copias()
{
    auto sola = cargar();
    sola->prepareToPlay (48000, 512);
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    auto ref = pasar (*sola, 48000, 48000 * 10, fijo (512), [] (juce::int64 i, int c) { return musica (i % 96000, 48000, c); });
    const auto t1 = juce::Time::getMillisecondCounterHiRes();
    auto nada = [] { juce::AudioBuffer<float> b (2, 512); volatile float x = 0; for (int i = 0; i < 480000; ++i) for (int c = 0; c < 2; ++c) x = musica (i % 96000, 48000, c); juce::ignoreUnused (x); };
    nada();
    const auto t2 = juce::Time::getMillisecondCounterHiRes();
    nota ("consumo a 48 kHz y 512: " + juce::String ((t1 - t0 - (t2 - t1)) / 100.0, 2) + " % de un nucleo");
    std::vector<Plugin> ps;
    for (int i = 0; i < 8; ++i) { ps.push_back (cargar()); ps.back()->prepareToPlay (48000, 512); }
    std::vector<Resultado> rs (8);
    std::vector<std::thread> hs;
    for (int i = 0; i < 8; ++i) hs.emplace_back ([&, i] { rs[(size_t) i] = pasar (*ps[(size_t) i], 48000, 48000 * 10, fijo (512), [] (juce::int64 k, int c) { return musica (k % 96000, 48000, c); }); });
    for (auto& h : hs) h.join();
    float peor = 0;
    bool fin = true;
    for (auto& r : rs) { peor = juce::jmax (peor, difiere (ref.audio, r.audio)); fin = fin && r.finito; }
    ver (fin, "8 copias en 8 hilos [frente a una sola: " + db (peor) + "]");
}

static void latencia()
{
    auto p = cargar();
    p->prepareToPlay (48000, 512);
    juce::Random az (3);
    std::vector<float> ruido (48000 * 6);
    float z = 0;
    for (auto& x : ruido) { z = 0.5f * z + 0.5f * (az.nextFloat() * 2 - 1); x = z * 0.05f; }
    auto r = pasar (*p, 48000, (int) ruido.size(), fijo (512), [&] (juce::int64 i, int) { return ruido[(size_t) i]; });
    const int dice = p->getLatencySamples(), desde = 48000 * 4, largo = 24000;
    int mejor = 0; double top = 0, eo = 0;
    for (int d = 0; d < 12000; ++d)
    {
        double s = 0;
        for (int i = 0; i < largo; i += (d % 2 == 0 ? 3 : 3)) s += r.audio.getSample (0, desde + i) * ruido[(size_t) (desde + i - d)];
        if (std::abs (s) > top) { top = std::abs (s); mejor = d; }
    }
    for (int i = 0; i < largo; ++i) eo += r.audio.getSample (0, desde + i) * r.audio.getSample (0, desde + i);
    if (eo < 1e-9) nota ("de serie no deja pasar la senal: latencia declarada " + juce::String (dice));
    else ver (std::abs (mejor - dice) <= 2, "latencia declarada " + juce::String (dice) + ", medida " + juce::String (mejor));

    juce::AudioProcessorParameter* b = nullptr;
    for (auto* x : p->getParameters()) if (x->getName (100) == "Bypass del plugin") b = x;
    if (b == nullptr) { nota ("sin bypass propio"); return; }
    auto grave = [] (juce::int64 i, int) { return 0.25f * (float) std::sin ((double) i * juce::MathConstants<double>::twoPi * 110.0 / 48000.0); };
    auto quieto = pasar (*p, 48000, 48000, fijo (128), grave);
    bool on = false;
    auto mueve = pasar (*p, 48000, 96000, fijo (128), [&] (juce::int64 i, int c) { return grave (i, c); }, [&] (int pos) { if (pos % 1280 == 0) b->setValueNotifyingHost ((on = ! on) ? 1.0f : 0.0f); });
    ver (brusco (mueve.audio, 1280, 96000) < juce::jmax (0.012f, brusco (quieto.audio, 24000, 48000) * 4.0f), "bypass cada 27 ms sin saltos [" + juce::String (brusco (mueve.audio, 1280, 96000), 4) + " frente a " + juce::String (brusco (quieto.audio, 24000, 48000), 4) + "]");
}

static void huella (const juce::String& salida)
{
    juce::AudioBuffer<float> todo (2, 48000 * 3 * 9);
    todo.clear();
    for (int s = 0; s < 9; ++s)
    {
        auto p = cargar();
        if (s > 0) azar (*p, 100 + s);
        bombear (100);
        juce::MemoryBlock m;
        p->getStateInformation (m);
        auto q = cargar();
        q->setStateInformation (m.getData(), (int) m.getSize());
        bombear (100);
        q->prepareToPlay (48000, 512);
        auto r = pasar (*q, 48000, 48000 * 3, fijo (512), musicaA (48000));
        for (int c = 0; c < 2; ++c) todo.copyFrom (c, s * 48000 * 3, r.audio, juce::jmin (c, r.audio.getNumChannels() - 1), 0, 48000 * 3);
    }
    juce::File f (juce::File::getCurrentWorkingDirectory().getChildFile (salida));
    f.deleteFile();
    juce::WavAudioFormat w;
    std::unique_ptr<juce::AudioFormatWriter> e (w.createWriterFor (f.createOutputStream().release(), 48000.0, 2, 32, {}, 0));
    ver (e != nullptr && e->writeFromAudioSampleBuffer (todo, 0, todo.getNumSamples()), "huella " + f.getFileName());
}

int main (int argc, char** argv)
{
    SetErrorMode (SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    SetUnhandledExceptionFilter (reventar);
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 3 || juce::SystemStats::getEnvironmentVariable ("TXSOUND_LICENCE_DIR", {}).isEmpty()) { std::cout << "uso: TxRevisarPlugin <vst3> <parte>, con TXSOUND_LICENCE_DIR" << std::endl; return 2; }
    ruta = juce::String::fromUTF8 (argv[1]);
    const juce::String que (argv[2]);
    if (cargar() == nullptr) { ver (false, "carga"); return 1; }
    if (que == "formatos") formatos();
    if (que == "extremos") extremos();
    if (que == "estado") estado();
    if (que == "automatizacion") automatizacion();
    if (que == "rampa") rampa();
    if (que == "tono") tono();
    if (que == "ventana") ventana();
    if (que == "copias") copias();
    if (que == "latencia") latencia();
    if (que == "huella") huella (argc > 3 ? argv[3] : "huella.wav");
    std::cout << (fallos == 0 ? "Todo bien" : "FALLOS: " + std::to_string (fallos)) << std::endl;
    std::cout.flush();
    std::_Exit (fallos == 0 ? 0 : 1);       // sin esperar a los hilos de los plugins
}
