#include "DoctorView.h"
#include "ui/TXLookAndFeel.h"
#include "ui/Text.h"

namespace tx
{

namespace
{
    using namespace juce;
    String num (float v, int dec = 1)
    {
        const auto t = String (std::abs (v), dec).replace (".", ",");
        return v < 0.0f && t.containsAnyOf ("123456789") ? String (CharPointer_UTF8 ("\xe2\x88\x92")) + t : t;
    }
    String sgn (float v, int dec = 1) { return (v >= 0.0f ? "+" : "") + num (v, dec); }
    String hz (float f) { return f >= 1000.0f ? num (f / 1000.0f, f >= 10000.0f ? 0 : 1) + " kHz" : String (roundToInt (f)) + " Hz"; }

    const float levels[] = { -40.0f, -30.0f, -24.0f, -18.0f, -12.0f, -6.0f, 0.0f };
    const float freqs[] = { 100.0f, 1000.0f, 5000.0f };

    float xLog (Rectangle<float> r, float f, float lo = 20.0f, float hi = 20000.0f)
    {
        return r.getX() + r.getWidth() * std::log (f / lo) / std::log (hi / lo);
    }
    float yLin (Rectangle<float> r, float v, float lo, float hi)
    {
        return jmap (jlimit (lo, hi, v), lo, hi, r.getBottom(), r.getY());
    }

    void freqGrid (Graphics& g, Rectangle<float> r)
    {
        g.setFont (FontOptions (10.0f));
        for (float f : { 20.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 20000.0f })
        {
            const float x = xLog (r, f);
            g.setColour (txui::text.withAlpha (0.07f));
            g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
            g.setColour (txui::dim);
            g.drawText (f >= 1000.0f ? String ((int) (f / 1000.0f)) + "k" : String ((int) f), (int) x - 16, (int) r.getBottom() + 2, 32, 12, Justification::centred);
        }
    }

    void yGrid (Graphics& g, Rectangle<float> r, float lo, float hi, float step, const String& unit, bool right = false)
    {
        g.setFont (FontOptions (10.0f));
        for (float v = std::ceil (lo / step) * step; v <= hi + 0.01f; v += step)
        {
            const float y = yLin (r, v, lo, hi);
            if (! right)
            {
                g.setColour (txui::text.withAlpha (std::abs (v) < 0.01f ? 0.2f : 0.07f));
                g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
            }
            g.setColour (right ? txui::warm.withAlpha (0.8f) : txui::dim);
            const auto label = num (v, 0) + unit;
            if (right) g.drawText (label, (int) r.getRight() + 4, (int) y - 6, 40, 12, Justification::centredLeft);
            else       g.drawText (label, (int) r.getX() - 44, (int) y - 6, 40, 12, Justification::centredRight);
        }
    }

    Path linePath (const std::vector<float>& xs, const std::vector<float>& ys, const std::function<Point<float> (float, float)>& map)
    {
        Path p;
        for (size_t i = 0; i < xs.size() && i < ys.size(); ++i)
        {
            const auto pt = map (xs[i], ys[i]);
            if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
        }
        return p;
    }
}

DoctorView::DoctorView (doctor::Host& h) : juce::Thread ("TxSound Analizador"), host (h)
{
    title.setText (T ("Analizador"), dontSendNotification);
    title.setFont (FontOptions (24.0f, Font::bold));
    title.setColour (Label::textColourId, txui::text);
    addAndMakeVisible (title);
    status.setJustificationType (Justification::centredRight);
    status.setColour (Label::textColourId, txui::dim);
    status.setFont (FontOptions (13.0f));
    addAndMakeVisible (status);

    const char* names[] = { "Respuesta", "Armónicos", "Transferencia", "Dinámica" };
    for (int i = 0; i < 4; ++i)
    {
        modeButtons[i].setButtonText (T (names[i]));
        modeButtons[i].setColour (TextButton::buttonOnColourId, txui::accent);
        modeButtons[i].onClick = [this, i] { mode = i; for (int k = 0; k < 4; ++k) modeButtons[k].setToggleState (k == mode, dontSendNotification);
                                             resized(); repaint(); if (! has[mode]) measure(); };
        addAndMakeVisible (modeButtons[i]);
    }
    modeButtons[0].setToggleState (true, dontSendNotification);

    for (auto* l : { &targetLabel, &levelLabel, &freqLabel })
    {
        l->setColour (Label::textColourId, txui::dim);
        l->setFont (FontOptions (12.0f, Font::bold));
        addAndMakeVisible (l);
    }
    targetLabel.setText (T ("MEDIR"), dontSendNotification);
    levelLabel.setText (T ("NIVEL"), dontSendNotification);
    freqLabel.setText (T ("FRECUENCIA"), dontSendNotification);
    for (float l : levels) levelBox.addItem (num (l, 0) + " dBFS", levelBox.getNumItems() + 1);
    levelBox.setSelectedItemIndex (3, dontSendNotification);   // -18 dBFS
    for (float f : freqs) freqBox.addItem (hz (f), freqBox.getNumItems() + 1);
    freqBox.setSelectedItemIndex (1, dontSendNotification);    // 1 kHz
    refreshTargets();
    for (auto* b : { &targetBox, &levelBox, &freqBox })
    {
        b->onChange = [this] { for (auto& x : has) x = false; measure(); };
        addAndMakeVisible (b);
    }
    measureButton.setButtonText (T ("Medir de nuevo"));
    measureButton.onClick = [this] { measure(); };
    addAndMakeVisible (measureButton);
    phaseToggle.setButtonText (T ("Fase"));
    phaseToggle.setToggleState (true, dontSendNotification);
    phaseToggle.onClick = [this] { repaint(); };
    addAndMakeVisible (phaseToggle);
    liveToggle.setButtonText (T ("En vivo"));
    liveToggle.setTooltip (T ("Vuelve a medir solo al cambiar un ajuste del plugin"));
    liveToggle.setToggleState (true, dontSendNotification);
    addAndMakeVisible (liveToggle);
    startTimer (250);
}

void DoctorView::timerCallback()
{
    if (! isShowing() || ! liveToggle.getToggleState()) return;
    const auto v = host.stateVersion();
    if (v != 0 && v != lastVersion)
    {
        lastVersion = v;
        pending = true;   // se mantiene la medida anterior en pantalla hasta tener la nueva
    }
    if (pending && ! isThreadRunning()) { pending = false; measure(); }
}

DoctorView::~DoctorView()
{
    stopThread (8000);
    cancelPendingUpdate();
}

void DoctorView::refreshTargets()
{
    const int cur = targetBox.getSelectedItemIndex();
    targetBox.clear (dontSendNotification);
    const auto t = host.targets();
    for (int i = 0; i < t.size(); ++i) targetBox.addItem (t[i], i + 1);
    targetBox.setSelectedItemIndex (jlimit (0, jmax (0, t.size() - 1), cur), dontSendNotification);
}

void DoctorView::measure()
{
    if (isThreadRunning())
    {
        signalThreadShouldExit();
        stopThread (8000);
        cancelPendingUpdate();
        device.reset();
    }
    lastVersion = host.stateVersion();
    device = host.createDevice (jmax (0, targetBox.getSelectedItemIndex()));
    if (device == nullptr) return;
    jobMode = mode;
    jobSr = host.sampleRate();
    jobChannels = jlimit (1, 8, host.numChannels());
    jobLevel = levels[jlimit (0, 6, levelBox.getSelectedItemIndex())];
    jobFreq = freqs[jlimit (0, 2, freqBox.getSelectedItemIndex())];
    jobTarget = targetBox.getText();
    status.setText (T ("Midiendo…"), dontSendNotification);
    startThread (Thread::Priority::low);
}

void DoctorView::run()
{
    auto exit = [this] { return threadShouldExit(); };
    auto& d = *device;
    switch (jobMode)
    {
        case ResponseMode:  { auto r = doctor::measureResponse (d, jobSr, jobChannels, jobLevel, exit); const ScopedLock sl (lock); response = std::move (r); break; }
        case HarmonicsMode: { auto r = doctor::measureHarmonics (d, jobSr, jobChannels, jobFreq, jobLevel, exit); const ScopedLock sl (lock); harmonics = std::move (r); break; }
        case TransferMode:  { auto r = doctor::measureTransfer (d, jobSr, jobChannels, jobFreq, exit); const ScopedLock sl (lock); transfer = std::move (r); break; }
        default:            { auto r = doctor::measureDynamics (d, jobSr, jobChannels, jobFreq, jobLevel - 12.0f, jobLevel + 8.0f, exit); const ScopedLock sl (lock); dynamics = std::move (r); break; }
    }
    if (! threadShouldExit())
    {
        has[jobMode] = true;
        measuredTarget[jobMode] = jobTarget;
    }
    triggerAsyncUpdate();
}

void DoctorView::handleAsyncUpdate()
{
    if (! isThreadRunning())
        device.reset();   // la copia del DSP se destruye en el hilo de mensajes
    status.setText (has[mode] ? T ("Medido: ") + measuredTarget[mode] + "  ·  " + num ((float) (jobSr / 1000.0), 1) + " kHz" : String(), dontSendNotification);
    repaint();
}

// ---------------------------------------------------------------------------
void DoctorView::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (36);
    title.setBounds (top.removeFromLeft (170));
    status.setBounds (top);
    r.removeFromTop (8);
    auto tabs = r.removeFromTop (30);
    const int tw = tabs.getWidth() / 4;
    for (int i = 0; i < 4; ++i) modeButtons[i].setBounds (tabs.removeFromLeft (tw).withTrimmedRight (4));
    r.removeFromTop (8);
    auto opt = r.removeFromTop (28);
    targetLabel.setBounds (opt.removeFromLeft (56));
    targetBox.setBounds (opt.removeFromLeft (190).reduced (0, 2));
    opt.removeFromLeft (12);
    levelLabel.setBounds (opt.removeFromLeft (52));
    levelBox.setBounds (opt.removeFromLeft (110).reduced (0, 2));
    opt.removeFromLeft (12);
    const bool needsFreq = mode != ResponseMode;
    freqLabel.setVisible (needsFreq);
    freqBox.setVisible (needsFreq);
    phaseToggle.setVisible (mode == ResponseMode);
    if (needsFreq)
    {
        freqLabel.setBounds (opt.removeFromLeft (90));
        freqBox.setBounds (opt.removeFromLeft (90).reduced (0, 2));
    }
    else
        phaseToggle.setBounds (opt.removeFromLeft (80));
    levelLabel.setText (mode == TransferMode ? T ("NIVEL") : mode == DynamicsMode ? T ("REFERENCIA") : T ("NIVEL"), dontSendNotification);
    levelBox.setEnabled (mode != TransferMode);
    measureButton.setBounds (opt.removeFromRight (130).reduced (0, 1));
    opt.removeFromRight (8);
    liveToggle.setBounds (opt.removeFromRight (90));
    r.removeFromTop (10);
    textArea = r.removeFromBottom (78);
    plotArea = r.withTrimmedBottom (6);
}

void DoctorView::paint (Graphics& g)
{
    txui::drawWell (g, plotArea.toFloat(), 6.0f);
    auto plot = plotArea.toFloat().reduced (12.0f).withTrimmedLeft (36.0f).withTrimmedBottom (12.0f).withTrimmedRight (mode == ResponseMode || mode == TransferMode ? 36.0f : 6.0f);
    {
        const ScopedLock sl (lock);
        if (! has[mode])
        {
            g.setColour (txui::dim);
            g.setFont (FontOptions (14.0f));
            g.drawText (isThreadRunning() ? T ("Midiendo…") : T ("Pulsa «Medir de nuevo»"), plotArea, Justification::centred);
        }
        else switch (mode)
        {
            case ResponseMode:  drawResponse (g, plot); break;
            case HarmonicsMode: drawHarmonics (g, plot); break;
            case TransferMode:  drawTransfer (g, plot); break;
            default:            drawDynamics (g, plot); break;
        }
    }
    g.setColour (txui::dim);
    g.setFont (FontOptions (12.5f));
    g.drawFittedText (explanation(), textArea.reduced (4, 2), Justification::topLeft, 5);
}

void DoctorView::drawResponse (Graphics& g, Rectangle<float> r)
{
    const auto& m = response;
    float lo = -12.0f, hi = 12.0f;
    for (float v : m.magDb) { lo = std::min (lo, v); hi = std::max (hi, v); }
    lo = std::floor ((lo - 3.0f) / 6.0f) * 6.0f; hi = std::ceil ((hi + 3.0f) / 6.0f) * 6.0f;
    lo = std::max (lo, -60.0f); hi = std::min (hi, 36.0f);
    freqGrid (g, r);
    yGrid (g, r, lo, hi, (hi - lo) > 36.0f ? 12.0f : 6.0f, " dB");
    if (phaseToggle.getToggleState())
    {
        yGrid (g, r, -180.0f, 180.0f, 90.0f, juce::String (CharPointer_UTF8 ("\xc2\xb0")), true);
        Path ph;
        for (size_t i = 0; i < m.freqHz.size(); ++i)
        {
            const Point<float> pt (xLog (r, m.freqHz[i]), yLin (r, m.phaseDeg[i], -180.0f, 180.0f));
            if (i == 0 || std::abs (m.phaseDeg[i] - m.phaseDeg[i - 1]) > 180.0f) ph.startNewSubPath (pt); else ph.lineTo (pt);
        }
        g.setColour (txui::warm.withAlpha (0.75f));
        g.strokePath (ph, PathStrokeType (1.2f));
    }
    g.setColour (txui::accent);
    g.strokePath (linePath (m.freqHz, m.magDb, [&] (float f, float v) { return Point<float> (xLog (r, f), yLin (r, v, lo, hi)); }), PathStrokeType (2.2f));
    float mx = -200.0f, mn = 200.0f, fmx = 0.0f, fmn = 0.0f;
    for (size_t i = 0; i < m.magDb.size(); ++i)
    {
        if (m.magDb[i] > mx) { mx = m.magDb[i]; fmx = m.freqHz[i]; }
        if (m.magDb[i] < mn) { mn = m.magDb[i]; fmn = m.freqHz[i]; }
    }
    g.setColour (txui::text);
    g.setFont (FontOptions (11.5f, Font::bold));
    g.drawText (T ("máx. ") + sgn (mx) + " dB (" + hz (fmx) + T (")  ·  mín. ") + sgn (mn) + " dB (" + hz (fmn) + ")  ·  "
                + T ("señal de prueba ") + num (m.levelDb, 0) + " dBFS", r.withHeight (14).translated (0, 2).withTrimmedRight (6), Justification::centredRight);
}

void DoctorView::drawHarmonics (Graphics& g, Rectangle<float> r)
{
    const auto& m = harmonics;
    freqGrid (g, r);
    yGrid (g, r, -140.0f, 0.0f, 20.0f, "");
    g.setColour (txui::accent.withAlpha (0.9f));
    g.strokePath (linePath (m.spectrumFreq, m.spectrumDb, [&] (float f, float v) { return Point<float> (xLog (r, f), yLin (r, v, -140.0f, 0.0f)); }), PathStrokeType (1.4f));
    // Etiquetas de los armonicos
    const float fundDb = m.levelDb + m.gainDb;
    g.setFont (FontOptions (10.5f, Font::bold));
    for (size_t k = 0; k < m.harmonicsDb.size(); ++k)
    {
        const float f = m.freqHz * (float) (k + 2);
        if (f > 20000.0f || m.harmonicsDb[k] < -140.0f) continue;
        const float v = fundDb + m.harmonicsDb[k];
        if (v < -135.0f) continue;
        const float x = xLog (r, f), y = yLin (r, v, -140.0f, 0.0f);
        g.setColour (k == 0 ? txui::warm : txui::text.withAlpha (0.8f));
        g.drawText ("H" + String ((int) k + 2), (int) x - 12, (int) y - 16, 24, 12, Justification::centred);
    }
    String hs;
    for (size_t k = 0; k < std::min<size_t> (4, m.harmonicsDb.size()); ++k)
        hs << "H" << (int) k + 2 << " " << (m.harmonicsDb[k] < -140.0f ? String ("--") : num (m.harmonicsDb[k], 0) + " dB") << "   ";
    g.setColour (txui::text);
    g.setFont (FontOptions (11.5f, Font::bold));
    g.drawText ("THD " + num (m.thdPercent, m.thdPercent < 0.1f ? 3 : 2) + " %   ·   " + hs + T ("·  ganancia ") + sgn (m.gainDb) + " dB",
                r.withHeight (14).translated (0, 2).withTrimmedRight (6), Justification::centredRight);
}

void DoctorView::drawTransfer (Graphics& g, Rectangle<float> r)
{
    const auto& m = transfer;
    const float lo = -60.0f, hi = 12.0f;
    auto xIn = [&] (float v) { return jmap (v, -60.0f, 6.0f, r.getX(), r.getRight()); };
    g.setFont (FontOptions (10.0f));
    for (float v = -60.0f; v <= 6.01f; v += 6.0f)
    {
        g.setColour (txui::text.withAlpha (0.07f));
        g.drawVerticalLine ((int) xIn (v), r.getY(), r.getBottom());
        g.setColour (txui::dim);
        g.drawText (num (v, 0), (int) xIn (v) - 16, (int) r.getBottom() + 2, 32, 12, Justification::centred);
    }
    yGrid (g, r, lo, hi, 6.0f, "");
    // THD (escala logaritmica a la derecha: 0,001 % .. 100 %)
    auto yThd = [&] (float p) { return jmap (std::log10 (jlimit (0.001f, 100.0f, p)), -3.0f, 2.0f, r.getBottom(), r.getY()); };
    g.setFont (FontOptions (10.0f));
    for (float p : { 0.01f, 0.1f, 1.0f, 10.0f, 100.0f })
    {
        g.setColour (txui::warm.withAlpha (0.8f));
        g.drawText (num (p, p < 1.0f ? (p < 0.1f ? 2 : 1) : 0) + " %", (int) r.getRight() + 4, (int) yThd (p) - 6, 44, 12, Justification::centredLeft);
    }
    // Referencia 1:1
    Path ref;
    ref.startNewSubPath (xIn (-60.0f), yLin (r, -60.0f, lo, hi));
    ref.lineTo (xIn (6.0f), yLin (r, 6.0f, lo, hi));
    const float dashes[] = { 4.0f, 4.0f };
    Path dashed;
    PathStrokeType (1.0f).createDashedStroke (dashed, ref, dashes, 2);
    g.setColour (txui::text.withAlpha (0.35f));
    g.fillPath (dashed);
    g.setColour (txui::warm.withAlpha (0.85f));
    g.strokePath (linePath (m.inDb, m.thdPercent, [&] (float a, float p) { return Point<float> (xIn (a), yThd (p)); }), PathStrokeType (1.4f));
    g.setColour (txui::accent);
    g.strokePath (linePath (m.inDb, m.outDb, [&] (float a, float b) { return Point<float> (xIn (a), yLin (r, b, lo, hi)); }), PathStrokeType (2.2f));
    g.setColour (txui::text);
    g.setFont (FontOptions (11.5f, Font::bold));
    g.drawText (T ("entrada (dBFS) → salida (dBFS)  ·  THD en naranja  ·  ") + hz (m.freqHz), r.withHeight (14).translated (0, 2).withTrimmedRight (6), Justification::centredRight);
}

void DoctorView::drawDynamics (Graphics& g, Rectangle<float> r)
{
    const auto& m = dynamics;
    if (m.timeMs.empty()) return;
    const float tMax = m.timeMs.back();
    const float lo = m.lowDb - 30.0f, hi = m.highDb + 12.0f;
    auto xT = [&] (float t) { return jmap (t, 0.0f, tMax, r.getX(), r.getRight()); };
    g.setFont (FontOptions (10.0f));
    for (float t = 0.0f; t <= tMax; t += 250.0f)
    {
        g.setColour (txui::text.withAlpha (0.07f));
        g.drawVerticalLine ((int) xT (t), r.getY(), r.getBottom());
        g.setColour (txui::dim);
        g.drawText (String ((int) t) + " ms", (int) xT (t) - 24, (int) r.getBottom() + 2, 48, 12, Justification::centred);
    }
    yGrid (g, r, lo, hi, 6.0f, "");
    g.setColour (txui::text.withAlpha (0.45f));
    g.strokePath (linePath (m.timeMs, m.inDb, [&] (float t, float v) { return Point<float> (xT (t), yLin (r, v, lo, hi)); }), PathStrokeType (1.2f));
    g.setColour (txui::accent);
    g.strokePath (linePath (m.timeMs, m.outDb, [&] (float t, float v) { return Point<float> (xT (t), yLin (r, v, lo, hi)); }), PathStrokeType (2.0f));
    String info = T ("gris: entrada · cian: salida  ·  ganancia ") + sgn (m.gainLowDb) + " dB / " + sgn (m.gainHighDb) + " dB";
    if (m.attackMs >= 0.0f) info << T ("  ·  ataque ") << num (m.attackMs, 0) << " ms";
    if (m.releaseMs >= 0.0f) info << T ("  ·  release ") << num (m.releaseMs, 0) << " ms";
    if (m.attackMs < 0.0f) info << T ("  ·  sin cambio de ganancia con el nivel");
    g.setColour (txui::text);
    g.setFont (FontOptions (11.5f, Font::bold));
    g.drawText (info, r.withHeight (14).translated (0, 2).withTrimmedRight (6), Justification::centredRight);
}

String DoctorView::explanation() const
{
    switch (mode)
    {
        case ResponseMode:
            return T ("Respuesta en frecuencia (cian) y fase (naranja) a la salida, medidas con un barrido exponencial de 20 Hz a 20 kHz al nivel elegido. "
                      "La distorsión del barrido queda fuera de la medida. En procesos dinámicos la curva depende del nivel: compara distintos niveles. "
                      "La fase ya descuenta la latencia del plugin; en procesos dinámicos que actúan durante el barrido (compresor, de-esser) no es fiable: mide a un nivel por debajo de su umbral.");
        case HarmonicsMode:
            return T ("Espectro de la salida con una senoidal pura: todo lo que aparece además del tono es lo que añade el proceso. "
                      "H2, H4… (pares) suenan cálidos, como una válvula; H3, H5… (impares), más ásperos, como un transistor o un recorte. "
                      "THD = suma de todos los armónicos respecto al tono.");
        case TransferMode:
            return T ("Nivel de salida frente a nivel de entrada con una senoidal que sube de −60 a +6 dBFS. La línea discontinua es 1:1 (sin proceso). "
                      "Donde la curva se tumba, el proceso comprime; donde se aplana del todo, limita o recorta. En naranja, la distorsión a cada nivel.");
        default:
            return T ("Salto de nivel: 0,6 s a la referencia −12 dB, 1 s a la referencia +8 dB y vuelta. Gris: entrada; cian: salida. "
                      "En un compresor se ve el ataque (cuánto tarda en reducir tras el salto) y el release (cuánto tarda en recuperar). "
                      "Se miden hasta el 90 % del cambio de ganancia (como en los analizadores de plugins): salen más largos que los tiempos del mando, que suelen ser constantes de tiempo.");
    }
}

} // namespace tx
