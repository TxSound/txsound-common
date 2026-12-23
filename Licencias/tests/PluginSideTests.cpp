// Pruebas del lado plugin (txsound-common), con JUCE: demo de 30 dias, gestor, pie, capa de edicion y A/B.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "licensing/License.h"
#include "state/ABCompare.h"
#include "ui/EditionLayer.h"
#include "ui/LicenceFooter.h"

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (! (cond)) { ++failures; std::printf ("FALLO %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static void setFolder (const juce::File& dir)
{
   #if JUCE_WINDOWS
    _putenv_s ("TXSOUND_LICENCE_DIR", dir.getFullPathName().toRawUTF8());
   #else
    setenv ("TXSOUND_LICENCE_DIR", dir.getFullPathName().toRawUTF8(), 1);
   #endif
}

static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

static void testTrial (const juce::File& dir)
{
    using tx::lic::Trial;
    const int d0 = 20000;
    {
        Trial t (dir, "fx", "TX-A");
        CHECK (! t.started() && t.daysLeft (d0) == 30);             // escanear el plugin no gasta la demo
        CHECK (! dir.getChildFile ("fx.txt").existsAsFile());
        t.begin (d0);
        CHECK (t.started() && t.daysLeft (d0) == 30);
        CHECK (t.daysLeft (d0 + 29) == 1);
        CHECK (t.daysLeft (d0 + 30) == 0);
        CHECK (t.daysLeft (d0 + 400) == 0);
    }
    {
        Trial t (dir, "fx", "TX-A");                                // se recuerda, y atrasar el reloj no la alarga
        CHECK (t.started() && t.daysLeft (d0) == 0);
        t.begin (d0 + 500);
        CHECK (t.daysLeft (d0 + 500) == 0);
    }
    Trial other (dir, "smooth", "TX-A");
    CHECK (! other.started());                                      // cada plugin, la suya

    // Dos instancias a la vez: la segunda no la vuelve a empezar
    Trial a (dir, "pitch", "TX-A"), b (dir, "pitch", "TX-A");
    a.begin (d0);
    b.begin (d0 + 10);
    CHECK (b.daysLeft (d0 + 10) == 20);

    dir.getChildFile ("fx.txt").replaceWithText ("20000 20001 nada");  // danado: empieza de nuevo, no bloquea
    CHECK (Trial (dir, "fx", "TX-A").daysLeft (d0 + 900) == 30);
}

struct TestLicence : tx::lic::Manager { TestLicence() : Manager ("strip") {} };

static void testManager (const juce::File& dir)
{
    TestLicence m;
    CHECK (! m.isLicensed());
    CHECK (m.canEdit() && m.trialDaysLeft() == 30);
    CHECK (m.getMachineCode().startsWith ("TX-") && m.getMachineCode().length() == 34);
    CHECK (m.summary().isNotEmpty());
    juce::String err;
    CHECK (! m.install ("texto sin licencia", err));
    CHECK (err.isNotEmpty());
    CHECK (! dir.getChildFile ("demo/strip.txt").existsAsFile());
    m.windowOpened();
    CHECK (dir.getChildFile ("demo/strip.txt").existsAsFile());
    CHECK (m.canEdit() && m.trialDaysLeft() == 30);

    tx::LicenceFooter footer (m);
    footer.setSize (700, tx::LicenceFooter::preferredHeight);
    CHECK (footer.getHeight() == 30);
}

struct FakeHead : juce::AudioPlayHead
{
    bool playing = false;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setIsPlaying (playing); return p; }
};

static void testLayer (const juce::File& dir)
{
    // Panel con un mando, un boton permitido y uno solo Pro
    struct Panel : juce::Component { juce::Slider knob; juce::TextButton tab, proKnob; } panel;
    panel.setSize (900, 500);
    panel.addAndMakeVisible (panel.knob);     panel.knob.setBounds (100, 100, 80, 80);
    panel.addAndMakeVisible (panel.tab);      panel.tab.setBounds (300, 100, 80, 30);
    panel.addAndMakeVisible (panel.proKnob);  panel.proKnob.setBounds (500, 100, 80, 80);
    panel.setWantsKeyboardFocus (false);
    tx::TransportWatch transport;
    auto at = [&] (int x, int y) { return panel.getComponentAt (x, y); };

    {   // con la demo en marcha
        TestLicence m;
        tx::EditionLayer layer (panel, m, transport, "Prueba");
        panel.addAndMakeVisible (layer);
        layer.setBounds (panel.getLocalBounds());
        layer.allow ({ &panel.tab });
        panel.addToDesktop (0); panel.setVisible (true);
        layer.proOnly ({ &panel.proKnob });
        CHECK (! layer.isLocked());
        CHECK (at (140, 140) == &panel.knob || panel.knob.isParentOf (at (140, 140)));
        CHECK (at (310, 110) == &panel.tab);
        CHECK (at (540, 140) == &layer);                            // solo Pro: tapado en la EDU
        CHECK (at (300, 10) == &layer);                             // franja

        // Cartel: nunca con el transporte en marcha, y una vez por proceso
        FakeHead head;
        head.playing = true;
        for (int i = 0; i < 20; ++i) { transport.update (&head); pump (100); }
        CHECK (! layer.isCardVisible());
        head.playing = false;
        transport.update (&head);
        pump (1500);
        CHECK (layer.isCardVisible());
        head.playing = true;
        for (int i = 0; i < 6; ++i) { transport.update (&head); pump (100); }
        CHECK (! layer.isCardVisible());                            // al dar a reproducir se quita
        head.playing = false;
        transport.update (&head);
        pump (1500);
        CHECK (! layer.isCardVisible());                            // y no vuelve
        panel.removeFromDesktop();
    }

    // Demo terminada hace tiempo
    dir.getChildFile ("demo/strip.txt").deleteFile();
    {
        TestLicence probe;
        tx::lic::Trial (dir.getChildFile ("demo"), "strip", probe.getMachineCode()).begin (txlic::todayLocal() - 45);
    }
    {
        TestLicence m;
        CHECK (! m.canEdit() && m.trialDaysLeft() == 0);
        tx::EditionLayer layer (panel, m, transport, "Prueba");
        panel.addAndMakeVisible (layer);
        layer.setBounds (panel.getLocalBounds());
        layer.allow ({ &panel.tab });
        CHECK (layer.isLocked());
        CHECK (at (140, 140) == &layer);                            // el mando no recibe el raton
        CHECK (at (310, 110) == &panel.tab);                        // la pestana si
        CHECK (! panel.proKnob.getWantsKeyboardFocus() && panel.tab.getWantsKeyboardFocus());

        // La ayuda al pasar por encima sigue funcionando
        juce::Component* hovered = nullptr;
        layer.onHover = [&] (const juce::MouseEvent& e) { hovered = e.eventComponent; };
        const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), { 140.0f, 140.0f }, {}, 0, 0, 0, 0, 0, &layer, &layer,
                                  juce::Time::getCurrentTime(), { 140.0f, 140.0f }, juce::Time::getCurrentTime(), 0, false);
        layer.mouseMove (e);
        CHECK (hovered != nullptr && (hovered == &panel.knob || panel.knob.isParentOf (hovered)));
        panel.knob.setValue (0.4);                                  // la automatizacion y la sesion siguen mandando
        CHECK (panel.knob.getValue() == 0.4);
    }
    // Al desbloquear se devuelve el teclado: capa nueva con la demo borrada
    dir.getChildFile ("demo/strip.txt").deleteFile();
}

/** Un «plugin» que solo cambia la ganancia. */
struct Gain : juce::AudioProcessor
{
    juce::AudioProcessorValueTreeState state;
    tx::GainMatch match;
    tx::ABCompare ab { *this, match };
    static juce::AudioProcessorValueTreeState::ParameterLayout layout()
    {
        juce::AudioProcessorValueTreeState::ParameterLayout l;
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID ("gain", 1), "Ganancia", -24.0f, 24.0f, 0.0f));
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID ("gm_on", 1), "Compensar", false));
        return l;
    }
    Gain() : AudioProcessor (BusesProperties().withInput ("a", juce::AudioChannelSet::stereo()).withOutput ("b", juce::AudioChannelSet::stereo())),
             state (*this, nullptr, "G", layout()) {}
    const juce::String getName() const override { return "Gain"; }
    void prepareToPlay (double sr, int) override { match.prepare (sr, 2, 0); }
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        match.measureInput (b.getArrayOfReadPointers(), 2, b.getNumSamples());
        b.applyGain (juce::Decibels::decibelsToGain (state.getRawParameterValue ("gain")->load()));
        match.process (b.getArrayOfWritePointers(), 2, b.getNumSamples(), state.getRawParameterValue ("gm_on")->load() > 0.5f, tx::GainMatch::lufs);
    }
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& m) override
    {
        auto s = state.copyState();
        ab.save (s);
        copyXmlToBinary (*s.createXml(), m);
    }
    void setStateInformation (const void* d, int n) override
    {
        auto s = juce::ValueTree::fromXml (*getXmlFromBinary (d, n));
        ab.load (s);
        state.replaceState (s);
    }
    float gain() const { return state.getRawParameterValue ("gain")->load(); }
    void set (float db) { auto* p = state.getParameter ("gain"); p->setValueNotifyingHost (p->convertTo0to1 (db)); }
};

static double run (Gain& p, double seconds)
{
    juce::AudioBuffer<float> b (2, 480);
    juce::MidiBuffer m;
    juce::Random r (3);
    double last = 0;
    const int blocks = (int) (seconds * 100);
    for (int k = 0; k < blocks; ++k)
    {
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 480; ++i) b.setSample (c, i, (r.nextFloat() - 0.5f) * 0.2f);
        const double in = b.getRMSLevel (0, 0, 480);
        p.processBlock (b, m);
        last = 20.0 * std::log10 (b.getRMSLevel (0, 0, 480) / in);
        if (k % 10 == 0) pump (12);                                 // el temporizador del A/B
    }
    return last;
}

static void testAB()
{
    Gain p;
    p.prepareToPlay (48000.0, 480);
    p.set (6.0f);
    CHECK (p.ab.current() == 0 && ! p.ab.hasOther());
    p.ab.select (1);
    CHECK (std::abs (p.gain() - 6.0f) < 0.01f);                     // B empieza igual que A
    p.set (-3.0f);
    p.ab.select (0);
    CHECK (std::abs (p.gain() - 6.0f) < 0.01f);
    p.ab.select (1);
    CHECK (std::abs (p.gain() + 3.0f) < 0.01f);

    // Sin igualar, cada lado a su nivel; igualado, el fuerte baja hasta el flojo y el flojo no se toca
    CHECK (std::abs (run (p, 2.0) + 3.0) < 0.1);
    p.ab.setLevelMatched (true);
    run (p, 3.0);
    CHECK (p.ab.needsListening());
    p.ab.select (0);
    const double a = run (p, 4.0);
    CHECK (std::abs (a + 3.0) < 0.15);
    CHECK (std::abs (p.ab.trimDb() + 9.0f) < 0.15f);
    p.ab.select (1);
    const double b = run (p, 4.0);
    CHECK (std::abs (b + 3.0) < 0.15 && std::abs (p.ab.trimDb()) < 0.15f);
    p.ab.select (0);
    p.ab.setLevelMatched (false);
    CHECK (std::abs (run (p, 2.0) - 6.0) < 0.1);

    // Se guarda con la sesion: el otro lado y cual sonaba
    p.ab.select (1);
    juce::MemoryBlock m;
    p.getStateInformation (m);
    Gain q;
    q.prepareToPlay (48000.0, 480);
    q.setStateInformation (m.getData(), (int) m.getSize());
    CHECK (q.ab.current() == 1 && std::abs (q.gain() + 3.0f) < 0.01f);
    q.ab.select (0);
    CHECK (std::abs (q.gain() - 6.0f) < 0.01f);
    q.ab.copyToOther();
    q.ab.select (1);
    CHECK (std::abs (q.gain() - 6.0f) < 0.01f);

    // La compensacion no cambia al pasar de un lado al otro
    q.state.getParameter ("gm_on")->setValueNotifyingHost (1.0f);
    q.ab.select (0);
    CHECK (q.state.getRawParameterValue ("gm_on")->load() > 0.5f);
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("txlic-plugin-test", {}, false);
    dir.createDirectory();
    setFolder (dir);
    testTrial (dir.getChildFile ("trial"));
    testManager (dir);
    testLayer (dir);
    testAB();
    dir.deleteRecursively();
    std::printf ("%d comprobaciones, %d fallos\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
