// Pruebas del lado plugin (txsound-common): tx::DemoGate y tx::lic::Manager, con JUCE.
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "dsp/DemoGate.h"
#include "licensing/License.h"
#include "ui/LicenceFooter.h"

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (! (cond)) { ++failures; std::printf ("FALLO %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static void testDemoGate()
{
    const double sr = 48000.0;
    const int block = 512;
    juce::AudioBuffer<float> buf (2, block);
    tx::DemoGate gate;

    // 20 minutos de SILENCIO no gastan la gracia
    for (int i = 0; i < (int) (20 * 60 * sr / block); ++i) { buf.clear(); gate.apply (buf, 2, sr); }
    CHECK (gate.graceActive());
    CHECK (gate.secondsLeftInGrace() == 600);

    // 10 minutos de senal: durante la gracia el audio pasa intacto
    bool intact = true;
    for (int i = 0; i < (int) (tx::DemoGate::graceSeconds * sr / block) + 1; ++i)
    {
        for (int ch = 0; ch < 2; ++ch) juce::FloatVectorOperations::fill (buf.getWritePointer (ch), 0.5f, block);
        if (gate.graceActive()) { gate.apply (buf, 2, sr); intact &= buf.getSample (0, block - 1) == 0.5f; }
    }
    CHECK (intact);
    CHECK (! gate.graceActive());

    // despues: 1 s de hueco cada 60 s, con rampas (paso maximo de ganancia <= 1/rampa)
    const int total = (int) (125 * sr);
    std::vector<float> out; out.reserve ((size_t) total);
    for (int done = 0; done < total; done += block)
    {
        for (int ch = 0; ch < 2; ++ch) juce::FloatVectorOperations::fill (buf.getWritePointer (ch), 1.0f, block);
        gate.apply (buf, 2, sr);
        for (int k = 0; k < block; ++k) out.push_back (buf.getSample (1, k));
    }
    int silent = 0; float maxStep = 0.0f;
    for (size_t i = 1; i < out.size(); ++i)
    {
        silent += out[i] == 0.0f;
        maxStep = std::max (maxStep, std::abs (out[i] - out[i - 1]));
    }
    const double rampSamples = sr * tx::DemoGate::rampSeconds;
    CHECK (maxStep <= (float) (1.0 / rampSamples) + 1.0e-4f);   // sin clics
    CHECK (out[(size_t) (0.5 * sr)] == 0.0f);                    // centro del primer hueco
    CHECK (out[(size_t) (30 * sr)] == 1.0f);                     // fuera del hueco
    CHECK (out[(size_t) (60.5 * sr)] == 0.0f);                   // segundo hueco, 60 s despues
    const double expectedSilent = 3 * (sr * tx::DemoGate::dipSeconds - 2 * rampSamples);   // 3 huecos en 125 s
    CHECK (std::abs (silent - expectedSilent) < sr * 0.01);
    CHECK (gate.statusText().isNotEmpty());
}

static void testManager()
{
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("txlic-plugin-test");
    dir.deleteRecursively();
    dir.createDirectory();
   #if JUCE_WINDOWS
    _putenv_s ("TXSOUND_LICENCE_DIR", dir.getFullPathName().toRawUTF8());
   #else
    setenv ("TXSOUND_LICENCE_DIR", dir.getFullPathName().toRawUTF8(), 1);
   #endif
    struct TestLicence : tx::lic::Manager { TestLicence() : Manager ("strip") {} };
    TestLicence m;
    CHECK (! m.isLicensed());
    CHECK (m.getMachineCode().startsWith ("TX-") && m.getMachineCode().length() == 34);
    CHECK (m.summary().isNotEmpty());
    juce::String err;
    CHECK (! m.install ("texto sin licencia", err));
    CHECK (err.isNotEmpty());
    std::printf ("ID: %s  Estado: %s\n", m.getMachineCode().toRawUTF8(), m.summary().toRawUTF8());

   #if JUCE_WINDOWS   // en Linux no hay pantalla en el CI
    tx::LicenceFooter footer (m);
    footer.setSize (700, tx::LicenceFooter::preferredHeight);
    CHECK (footer.getHeight() == 30);
   #endif
    dir.deleteRecursively();
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    testDemoGate();
    testManager();
    std::printf ("%d comprobaciones, %d fallos\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
