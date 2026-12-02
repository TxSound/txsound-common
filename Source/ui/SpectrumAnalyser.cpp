#include "SpectrumAnalyser.h"
#include "ui/Text.h"

using tx::T;

namespace
{
constexpr float minDb = -90.0f, maxDb = 0.0f;
const juce::Colour removeCol { 0xfff29a3c };
const juce::Colour addCol    { 0xff3cc8e6 };
const juce::Colour sameCol   { 0xff4caf6a };
}

SpectrumAnalyser::SpectrumAnalyser()
{
    window.resize ((size_t) fftSize);
    for (int i = 0; i < fftSize; ++i)
        window[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) (fftSize - 1));
    fftData.resize ((size_t) fftSize * 2);
    in.levelDb.fill (minDb);
    out.levelDb.fill (minDb);
}

void SpectrumAnalyser::update (tx::AnalyserFifo& inFifo, tx::AnalyserFifo& outFifo, double sampleRate)
{
    auto feed = [] (Channel& c)
    {
        return [&c] (const float* d, int n)
        {
            for (int i = 0; i < n; ++i)
            {
                c.ring[(size_t) c.writePos] = d[i];
                c.writePos = (c.writePos + 1) % fftSize;
            }
        };
    };
    inFifo.pull (feed (in));
    outFifo.pull (feed (out));

    if (sampleRate > 0.0)
    {
        computeBands (in, sampleRate);
        computeBands (out, sampleRate);
    }
    repaint();
}

void SpectrumAnalyser::computeBands (Channel& c, double sr)
{
    // Ultimas fftSize muestras, en orden, con ventana de Hann
    for (int i = 0; i < fftSize; ++i)
        fftData[(size_t) i] = c.ring[(size_t) ((c.writePos + i) % fftSize)] * window[(size_t) i];
    std::fill (fftData.begin() + fftSize, fftData.end(), 0.0f);
    fft.performFrequencyOnlyForwardTransform (fftData.data(), true);

    // Escala: un seno de amplitud 1 da 0 dB (ganancia coherente de Hann = 0,5; ENBW = 1,5 bins)
    const float ampScale = 2.0f / ((float) fftSize * 0.5f);
    const float binHz = (float) sr / (float) fftSize;
    const float half = std::pow (2.0f, 1.0f / 6.0f);

    for (int b = 0; b < numBands; ++b)
    {
        const float fc = bandCentre (b);
        int lo = (int) std::ceil (fc / half / binHz);
        int hi = (int) std::floor (fc * half / binHz);
        lo = juce::jlimit (1, fftSize / 2 - 1, lo);
        hi = juce::jlimit (1, fftSize / 2 - 1, hi);
        if (hi < lo) lo = hi = juce::jlimit (1, fftSize / 2 - 1, juce::roundToInt (fc / binHz));

        float power = 0.0f;
        for (int k = lo; k <= hi; ++k)
        {
            const float a = fftData[(size_t) k] * ampScale;
            power += a * a;
        }
        power /= 1.5f;
        const float db = juce::jmax (minDb, 10.0f * std::log10 (power + 1e-12f));

        // Subida inmediata, caida suave (unos 20 dB/s a 20 fps)
        float& level = c.levelDb[(size_t) b];
        level = db > level ? db : juce::jmax (db, level - 1.0f);
    }
}

void SpectrumAnalyser::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (r, 4.0f);

    auto plot = r.reduced (6.0f).withTrimmedBottom (16.0f).withTrimmedTop (14.0f);
    auto yFor = [&] (float db) { return juce::jmap (db, minDb, maxDb, plot.getBottom(), plot.getY()); };

    // Rejilla de niveles
    for (float db = -80.0f; db <= -10.0f; db += 20.0f)
    {
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawHorizontalLine (juce::roundToInt (yFor (db)), plot.getX(), plot.getRight());
    }

    const float barW = plot.getWidth() / (float) numBands;
    for (int b = 0; b < numBands; ++b)
    {
        const float x = plot.getX() + (float) b * barW;
        const float o = out.levelDb[(size_t) b];
        const float i = in.levelDb[(size_t) b];
        const float diff = o - i;
        const bool active = juce::jmax (o, i) > minDb + 6.0f;

        auto col = ! active ? sameCol.withAlpha (0.4f)
                            : diff < -1.0f ? removeCol : diff > 1.0f ? addCol : sameCol;
        g.setColour (col.withAlpha (0.85f));
        g.fillRect (juce::Rectangle<float> (x + 1.5f, yFor (o), barW - 3.0f, plot.getBottom() - yFor (o)));

        // Marca de la entrada
        g.setColour (juce::Colours::white.withAlpha (0.8f));
        g.fillRect (juce::Rectangle<float> (x + 1.5f, yFor (i) - 1.0f, barW - 3.0f, 2.0f));
    }

    // Etiquetas de nivel, encima de las barras
    g.setFont (juce::FontOptions (10.0f));
    for (float db = -80.0f; db <= -10.0f; db += 20.0f)
    {
        auto lr = juce::Rectangle<float> (plot.getX() + 2.0f, yFor (db) - 6.0f, 26.0f, 12.0f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRect (lr);
        g.setColour (juce::Colours::white.withAlpha (0.75f));
        g.drawText (juce::String ((int) db), lr, juce::Justification::centred);
    }

    // Frecuencias de referencia
    g.setColour (juce::Colours::white.withAlpha (0.5f));
    const std::pair<int, const char*> labels[] = { { 0, "20" }, { 7, "100" }, { 14, "500" }, { 17, "1k" },
                                                   { 24, "5k" }, { 27, "10k" }, { 30, "20k" } };
    for (auto& [band, text] : labels)
        g.drawText (text, juce::Rectangle<float> (plot.getX() + (float) band * barW - 10.0f, plot.getBottom() + 2.0f, barW + 20.0f, 12.0f),
                    juce::Justification::centred);

    // Leyenda
    auto legend = r.reduced (8.0f, 2.0f).removeFromTop (14.0f);
    g.setFont (juce::FontOptions (11.0f));
    auto item = [&] (juce::Colour c, const juce::String& t, float w)
    {
        auto a = legend.removeFromRight (w);
        g.setColour (c);
        g.fillRect (a.removeFromLeft (10.0f).reduced (0.0f, 2.0f));
        g.setColour (juce::Colours::white.withAlpha (0.7f));
        g.drawText (t, a.withTrimmedLeft (4.0f), juce::Justification::centredLeft);
    };
    item (addCol, T ("añade"), 60.0f);
    item (removeCol, "quita", 55.0f);
    item (juce::Colours::white, "entrada", 70.0f);
    if (legend.getWidth() > 70.0f)
    {
        g.setColour (juce::Colours::white.withAlpha (0.7f));
        g.drawText (T ("ESPECTRO"), legend, juce::Justification::centredLeft);
    }
}
