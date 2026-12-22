// TxComprobarSuite <plugin.vst3> <0|1 activada por defecto> [version anterior.vst3 | -] [ventana | -] ["Parametro=0..1" ...]
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <iostream>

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

/** Ruido rosado a -20 dB; devuelve salida - entrada en dB de los ultimos 2 s (corto: la demo no silencia hasta los 10 minutos). */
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

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI gui;
    juce::StringArray a (argv + 1, argc - 1);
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
        ver (viejo != nullptr && param (*viejo, "Compensar ganancia") == nullptr, "version anterior, sin compensacion");
        if (viejo != nullptr)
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
