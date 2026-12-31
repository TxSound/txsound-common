#include "ui/AssistantPanel.h"
#include "ui/AssistLookAndFeel.h"
#include "ui/Text.h"
#include "TxEdition.h"

namespace tx
{
using assist::Suggestion;
using assist::u8;

namespace
{
juce::String mark (int verdict)
{
    return verdict == 0 ? T ("✓") : verdict == 1 ? juce::String ("~") : T ("✗");
}

juce::String valueText (juce::RangedAudioParameter* p, float v)
{
    auto t = p->getText (p->convertTo0to1 (v), 24);
    if (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr) t = v > 0.5f ? T ("sí") : "no";
    const auto label = p->getLabel();
    return label.isNotEmpty() && ! t.endsWith (label) ? t + " " + label : t;
}

juce::String rowText (const assist::RowDef& r, float v)
{
    if (! assist::measured (v)) return T ("—");
    if (! r.names.empty())
    {
        const int i = juce::roundToInt (v);
        return juce::isPositiveAndBelow (i, (int) r.names.size()) ? u8 (r.names[(size_t) i]) : T ("—");
    }
    return u8 (assist::num (v, r.decimals)) + (r.unit.empty() ? juce::String() : " " + u8 (r.unit));
}

juce::Colour kindColour (const Suggestion& s)
{
    if (s.applied) return txui::ok;
    switch (s.kind)
    {
        case Suggestion::Action:    return txui::accent;
        case Suggestion::Optional:  return txui::warm;
        case Suggestion::Warning:   return txui::hot;
        case Suggestion::Info:      return txui::text;
        case Suggestion::NotNeeded: break;
    }
    return txui::dim;
}

juce::String kindText (const Suggestion& s)
{
    if (s.dismissed) return "DESCARTADA";
    if (s.applied) return "APLICADA";
    switch (s.kind)
    {
        case Suggestion::Action:    return "PROPUESTA";
        case Suggestion::Optional:  return "OPCIONAL";
        case Suggestion::Warning:   return "AVISO";
        case Suggestion::Info:      return T ("ANÁLISIS");
        case Suggestion::NotNeeded: break;
    }
    return "NO HACE FALTA";
}

const char* const audioFiles = "wav;aif;aiff;flac;ogg";
}

//==============================================================================
AssistTabs::AssistTabs (const juce::String& firstName)
{
    const juce::String names[] { firstName.isEmpty() ? juce::String ("Proceso") : firstName, "Asistente", "Analizador" };
    for (int i = 0; i < 3; ++i)
    {
        auto& b = buttons[i];
        b.setButtonText (names[i]);
        b.setComponentID (i == 0 ? "tab_process" : i == 1 ? "tab_assistant" : "tab_analyser");
        b.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 2 ? juce::Button::ConnectedOnRight : 0));
        b.setColour (juce::TextButton::buttonOnColourId, txui::accent.withAlpha (0.55f));
        b.onClick = [this, i] { setTab (i); if (onChange) onChange (i); };
        addAndMakeVisible (b);
    }
    setTab (0);
}

void AssistTabs::setTab (int t)
{
    current = juce::jlimit (0, 2, t);
    for (int i = 0; i < 3; ++i) buttons[i].setToggleState (i == current, juce::dontSendNotification);
}

void AssistTabs::resized()
{
    for (int i = 0, w = getWidth() / 3; i < 3; ++i) buttons[i].setBounds (i * w, 0, w - 1, getHeight());
}

//==============================================================================
class AssistantPanel::Card : public juce::Component
{
public:
    Card (AssistantPanel& o, int i) : owner (o), index (i)
    {
        for (auto* b : { &applyB, &dismissB, &showB }) addAndMakeVisible (b);
        applyB.onClick = [this] { if (auto* s = item()) owner.engine.apply (*s); };
        dismissB.onClick = [this] { if (auto* s = item()) { s->dismissed = ! s->dismissed; owner.engine.sendChangeMessage(); } };
        showB.onClick = [this] { if (auto* s = item()) if (owner.onShowSection) owner.onShowSection (u8 (s->section)); };
        applyB.setTooltip (T ("Pone estos valores en el plugin (se puede deshacer en el DAW)"));
        update();
    }

    Suggestion* item() const
    {
        auto* r = owner.engine.getReport();
        return r != nullptr && juce::isPositiveAndBelow (index, (int) r->items.size()) ? &r->items[(size_t) index] : nullptr;
    }

    void update()
    {
        auto* s = item();
        if (s == nullptr) return;
        const bool canApply = ! s->params.empty() && s->kind != Suggestion::Info && ! owner.engine.proposalHidden();
        applyB.setVisible (canApply);
        applyB.setButtonText (s->applied ? "Otra vez" : "Aplicar");
        applyB.setEnabled (! s->dismissed);
        dismissB.setVisible (canApply);
        dismissB.setButtonText (s->dismissed ? "Recuperar" : "Descartar");
        showB.setVisible (! s->section.empty());
        layoutWidth = -1;
        repaint();
    }

    juce::AttributedString body() const
    {
        juce::AttributedString a;
        a.setWordWrap (juce::AttributedString::byWord);
        auto* s = item();
        if (s == nullptr) return a;
        const juce::FontOptions head (10.5f, juce::Font::bold), text (13.0f);
        const float alpha = s->dismissed ? 0.5f : 0.95f;
        auto section = [&] (const juce::String& label, const juce::String& t, juce::Colour c)
        {
            if (t.isEmpty()) return;
            a.append (label + "\n", head, c);
            a.append (t + "\n\n", text, txui::text.withAlpha (alpha));
        };
        auto& eng = owner.engine;
        const bool decides = s->kind != Suggestion::Warning && s->kind != Suggestion::Info;
        section ("MEDIDO", u8 (s->measured), txui::dim);
        if (eng.proposalHidden() && decides)
        {
            section ("TU TURNO", T ("¿Qué harías aquí? Mueve los mandos y pulsa «Comparar con mi ajuste»."), txui::warm);
            return a;
        }
        section (s->kind == Suggestion::Warning ? T ("RECOMENDACIÓN") : juce::String ("PROPUESTA"), u8 (s->proposal), kindColour (*s));
        if (eng.studentMode && eng.compared && decides && s->kind != Suggestion::Optional)
        {
            juce::String lines;
            int good = 0, total = 0;
            for (auto& p : s->params)
            {
                const juce::String id = u8 (p.first);
                auto* param = eng.state.getParameter (id);
                if (param == nullptr) continue;
                const float mine = eng.state.getRawParameterValue (id)->load();
                const int v = eng.brain().verdict (p.first, mine, p.second);
                ++total;
                good += v == 0 ? 1 : 0;
                lines << mark (v) << "  " << param->getName (40) << T (": tú ") << valueText (param, mine) << T ("  ·  propuesta ") << valueText (param, p.second) << "\n";
            }
            if (total > 0)
                section ("TU AJUSTE  (" + juce::String (good) + " de " + juce::String (total) + " dentro de margen)", lines.trimEnd(), txui::warm);
        }
        section (T ("POR QUÉ"), u8 (s->reason), txui::dim);
        return a;
    }

    int bodyTop() const { return applyB.isVisible() || dismissB.isVisible() || showB.isVisible() ? 68 : 44; }

    int heightFor (int w)
    {
        if (w != layoutWidth)
        {
            layout.createLayout (body(), (float) (w - 26));
            layoutWidth = w;
        }
        return bodyTop() + (int) std::ceil (layout.getHeight());
    }

    void paint (juce::Graphics& g) override
    {
        auto* s = item();
        if (s == nullptr) return;
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        txui::drawWell (g, r, 8.0f);
        const auto col = kindColour (*s);
        g.setColour (col.withAlpha (s->dismissed ? 0.3f : 0.9f));
        g.fillRoundedRectangle (r.removeFromLeft (4.0f).withTrimmedTop (6).withTrimmedBottom (6), 2.0f);

        g.setColour (txui::text.withAlpha (s->dismissed ? 0.5f : 1.0f));
        g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        g.drawText (u8 (s->title), 14, 6, getWidth() - 24, 20, juce::Justification::centredLeft);
        g.setColour (col.withAlpha (s->dismissed ? 0.5f : 1.0f));
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText (kindText (*s), 14, 26, 140, 12, juce::Justification::centredLeft);

        heightFor (getWidth());
        layout.draw (g, juce::Rectangle<float> (14.0f, (float) bodyTop(), (float) getWidth() - 26.0f, layout.getHeight()));
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 0).withTrimmedTop (40).removeFromTop (24);
        if (showB.isVisible()) { showB.setBounds (r.removeFromRight (64)); r.removeFromRight (6); }
        if (dismissB.isVisible()) { dismissB.setBounds (r.removeFromRight (88)); r.removeFromRight (6); }
        if (applyB.isVisible()) applyB.setBounds (r.removeFromRight (78));
    }

private:
    AssistantPanel& owner;
    int index;
    juce::TextButton applyB { "Aplicar" }, dismissB { "Descartar" }, showB { "Ver" };
    juce::TextLayout layout;
    int layoutWidth = -1;
};

class AssistantPanel::CardList : public juce::Component
{
public:
    explicit CardList (AssistantPanel& o) : owner (o) {}

    void rebuild (bool fresh)
    {
        const int want = owner.engine.hasReport() ? (int) owner.engine.getReport()->items.size() : 0;
        if (fresh || want != (int) cards.size())        // si es el mismo informe, no se destruye el boton que se esta pulsando
        {
            cards.clear();
            for (int i = 0; i < want; ++i)
                addAndMakeVisible (*cards.emplace_back (std::make_unique<Card> (owner, i)));
        }
        int y = 0;
        const int w = getWidth();
        for (auto& c : cards)
        {
            c->update();
            const int h = c->heightFor (w);
            c->setBounds (0, y, w, h);
            c->resized();
            y += h + 8;
        }
        setSize (w, juce::jmax (10, y));
    }

private:
    AssistantPanel& owner;
    std::vector<std::unique_ptr<Card>> cards;
};

//==============================================================================
AssistantPanel::AssistantPanel (assist::AssistantEngine& e) : engine (e), rows (e.brain().rows())
{
    setComponentID ("assistant");
    sourceLabel.setText (engine.config.sourceTitle, juce::dontSendNotification);
    objLabel.setText (engine.config.objectiveTitle, juce::dontSendNotification);
    for (auto* l : { &sourceLabel, &objLabel })
    {
        l->setColour (juce::Label::textColourId, txui::dim);
        l->setFont (juce::FontOptions (13.0f));
        l->setMinimumHorizontalScale (0.8f);
        addAndMakeVisible (l);
    }

    learnButton.setButtonText ("Aprender");
    fileButton.setButtonText (T ("Analizar archivo…"));
    rulesButton.setButtonText (T ("Reglas…"));
    applyAllButton.setButtonText ("Aplicar todo");
    compareButton.setButtonText ("Comparar con mi ajuste");
    studentToggle.setButtonText ("Modo alumno");
    ghostToggle.setButtonText ("Marcar en los mandos");
    ghostToggle.setTooltip (T ("Un punto naranja en cada mando, donde lo pondría el Asistente"));
    compareButton.setTooltip (T ("Simula la toma con los mandos como están ahora y la pone al lado de la propuesta"));
    rulesButton.setTooltip (T ("Abre el archivo con las fuentes y los objetivos, para cambiarlos o añadir los tuyos"));

    const std::pair<juce::Component*, const char*> all[] {
        { &sourceBox, "assistant_source" }, { &objBox, "assistant_objective" }, { &learnButton, "assistant_learn" }, { &fileButton, "assistant_file" },
        { &rulesButton, "assistant_rules" }, { &studentToggle, "assistant_student" }, { &ghostToggle, "assistant_ghosts" },
        { &applyAllButton, "assistant_applyall" }, { &compareButton, "assistant_compare" }, { &status, "assistant_status" }, { &cardView, "assistant_cards" } };
    for (auto& [c, id] : all) { c->setComponentID (id); addAndMakeVisible (c); }

    if (kPro)       // la Pro no tiene modo alumno
    {
        engine.studentMode = false;
        studentToggle.setVisible (false);
    }
    fileButton.setVisible (engine.config.allowFiles);

    sourceBox.onChange = [this] { if (const int i = sourceBox.getSelectedItemIndex(); i >= 0) engine.sourceId = u8 (engine.sources[(size_t) i].id); };
    objBox.onChange = [this] { if (const int i = objBox.getSelectedItemIndex(); i >= 0) engine.objectiveId = u8 (engine.objectives[(size_t) i].id); };
    learnButton.onClick = [this]
    {
        if (engine.isCapturing()) engine.analyseCapture();
        else                      engine.startCapture();
        updateButtons();
    };
    fileButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> (T ("Elige una toma para analizar"), juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
        {
            if (fc.getResult().existsAsFile()) engine.analyseFile (fc.getResult());
        });
    };
    rulesButton.onClick = [this]
    {
        const bool opened = engine.openRules();
        rebuildCombos();
        status.setText (opened ? T ("Reglas en ") + engine.userRules().getFullPathName() + T (". Se recargan en cada análisis.")
                               : T ("No se ha podido abrir ") + engine.userRules().getFullPathName(), juce::dontSendNotification);
    };
    studentToggle.setToggleState (engine.studentMode, juce::dontSendNotification);
    studentToggle.onClick = [this]
    {
        engine.studentMode = studentToggle.getToggleState();
        engine.compared = false;
        engine.sendChangeMessage();
    };
    ghostToggle.setToggleState (engine.showGhosts, juce::dontSendNotification);
    ghostToggle.onClick = [this] { engine.showGhosts = ghostToggle.getToggleState(); if (onReportChanged) onReportChanged(); };
    applyAllButton.onClick = [this] { engine.applyAll(); };
    compareButton.onClick = [this] { if (engine.compareCurrent()) engine.compared = true; };

    status.setColour (juce::Label::textColourId, txui::warm);
    status.setFont (juce::FontOptions (12.5f));
    status.setMinimumHorizontalScale (0.75f);
    status.setJustificationType (juce::Justification::centredLeft);

    cards = std::make_unique<CardList> (*this);
    cardView.setViewedComponent (cards.get(), false);
    cardView.setScrollBarsShown (true, false);

    rebuildCombos();
    engine.addChangeListener (this);
    rebuildCards();
    startTimerHz (4);
}

AssistantPanel::~AssistantPanel()
{
    engine.removeChangeListener (this);
}

void AssistantPanel::rebuildCombos()
{
    auto fill = [] (juce::ComboBox& box, const std::vector<assist::Rule>& list, const juce::String& chosen)
    {
        box.clear (juce::dontSendNotification);
        for (size_t i = 0; i < list.size(); ++i)
        {
            box.addItem (u8 (list[i].name), (int) i + 1);
            if (u8 (list[i].id) == chosen) box.setSelectedId ((int) i + 1, juce::dontSendNotification);
        }
    };
    fill (sourceBox, engine.sources, engine.sourceId);
    fill (objBox, engine.objectives, engine.objectiveId);
}

void AssistantPanel::rebuildCards()
{
    auto* rep = engine.getReport();
    const auto now = rep == nullptr ? juce::String() : juce::String::toHexString ((juce::pointer_sized_int) rep);
    const int w = juce::jmax (100, cardView.getWidth() - cardView.getScrollBarThickness() - 2);
    if (cards->getWidth() != w) cards->setSize (w, 10);
    cards->rebuild (now != shownReport);
    if (now != shownReport) cardView.setViewPosition (0, 0);
    shownReport = now;
    updateButtons();
    repaint();
}

void AssistantPanel::updateButtons()
{
    const bool busy = engine.isBusy(), hasRep = engine.hasReport();
    if (engine.isCapturing())
        learnButton.setButtonText ("Parar y analizar (" + u8 (assist::num (engine.capturedSeconds(), 1)) + " s)");
    else
        learnButton.setButtonText (busy ? T ("Analizando…") : juce::String ("Aprender"));
    learnButton.setColour (juce::TextButton::buttonColourId, engine.isCapturing() ? txui::hot.withAlpha (0.6f) : juce::Colour (0xff2b3038));
    learnButton.setEnabled (! busy);
    fileButton.setEnabled (! busy && ! engine.isCapturing());
    applyAllButton.setEnabled (hasRep && ! busy && ! engine.proposalHidden());
    compareButton.setEnabled (hasRep && ! busy);
}

void AssistantPanel::changeListenerCallback (juce::ChangeBroadcaster*)
{
    status.setText (engine.getStatus(), juce::dontSendNotification);
    status.setTooltip (engine.getStatus());         // si no cabe entero
    rebuildCombos();
    studentToggle.setToggleState (engine.studentMode, juce::dontSendNotification);
    rebuildCards();
    if (onReportChanged) onReportChanged();
}

void AssistantPanel::timerCallback()
{
    if (engine.isCapturing())
    {
        updateButtons();

        // Llena, o ya no suena nada: se analiza sin tener que volver a pulsar
        const auto clock = juce::Time::getMillisecondCounter();
        if (const double s = engine.capturedSeconds(); s != heardSeconds || s < engine.config.minSeconds) { heardSeconds = s; heardAt = clock; }
        const auto problem = engine.captureProblem();
        if (problem.isEmpty() && (engine.captureFull() || clock - heardAt > 3000))
        {
            engine.analyseCapture();
            updateButtons();
            return;
        }
        const auto least = juce::String (juce::roundToInt (engine.config.minSeconds));
        status.setText (problem.isNotEmpty() ? problem : engine.captureFull() ? T ("Captura llena: pulsa «Parar y analizar».")
                        : engine.config.listening.isNotEmpty() ? engine.config.listening
                        : T ("Escuchando la entrada… reproduce la pista (mínimo ") + least + T (" s con señal)."), juce::dontSendNotification);
    }
    else if (engine.isBusy())
        status.setText (engine.getStatus(), juce::dontSendNotification);
}

bool AssistantPanel::isInterestedInFileDrag (const juce::StringArray& files)
{
    if (! engine.config.allowFiles) return false;
    for (auto& f : files)
        if (juce::File (f).hasFileExtension (audioFiles)) return ! engine.isBusy();
    return false;
}

void AssistantPanel::filesDropped (const juce::StringArray& files, int, int)
{
    dragOver = false;
    for (auto& f : files)
        if (juce::File (f).hasFileExtension (audioFiles))
        {
            engine.stopCapture();
            engine.analyseFile (juce::File (f));
            break;
        }
    repaint();
}

void AssistantPanel::paint (juce::Graphics& g)
{
    txui::drawPanel (g, getLocalBounds(), 10.0f);
    g.setColour (txui::text);
    g.setFont (juce::FontOptions (17.0f, juce::Font::bold));
    g.drawText ("Asistente", 14, 8, 200, 22, juce::Justification::centredLeft);
    g.setColour (txui::dim);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText (engine.rulesOrigin.upToFirstOccurrenceOf (":", false, false), getWidth() - 214, 10, 200, 18, juce::Justification::centredRight);

    const auto r = summaryArea.toFloat();
    txui::drawWell (g, r, 6.0f);
    if (! engine.hasReport())
    {
        g.setColour (txui::dim);
        g.setFont (juce::FontOptions (13.0f));
        g.drawFittedText (engine.config.intro.isNotEmpty() ? engine.config.intro
                            : T ("Elige la fuente y el objetivo, pulsa «Aprender» y reproduce la pista (o arrastra aquí un archivo de audio). "
                                 "El análisis propone ajustes y comprueba por simulación que funcionan."),
                          summaryArea.reduced (10, 6), juce::Justification::centredLeft, 6);
    }
    else
    {
        auto& rep = *engine.getReport();
        const auto& now = engine.mine();
        const float nameW = 150.0f, colW = (r.getWidth() - nameW - 6.0f) / 3.0f;
        const auto cell = [&] (int c, float y, float h) { return juce::Rectangle<float> (r.getX() + nameW + (float) c * colW, y, colW, h); };
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.setColour (txui::dim);
        const char* heads[] = { "Entrada", "Tu ajuste", "Propuesta" };
        for (int c = 0; c < 3; ++c) g.drawText (heads[c], cell (c, r.getY() + 4.0f, 14.0f), juce::Justification::centred);

        float y = r.getY() + 20.0f;
        for (size_t i = 0; i < rows.size(); ++i, y += 17.0f)
        {
            const auto at = [i] (const assist::Outcome& o) { return i < o.size() ? o[i] : assist::notMeasured; };
            g.setFont (juce::FontOptions (12.5f));
            g.setColour (txui::text);
            g.drawFittedText (u8 (rows[i].name), juce::Rectangle<float> (r.getX() + 10.0f, y, nameW - 12.0f, 16.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
            g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
            const auto put = [&] (int c, const juce::String& t) { g.drawFittedText (t, cell (c, y, 16.0f).reduced (2.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.7f); };
            put (0, rowText (rows[i], at (rep.base)));
            g.setColour (txui::warm);
            put (1, rowText (rows[i], at (now)));
            g.setColour (txui::accent);
            put (2, engine.proposalHidden() ? juce::String ("?") : rowText (rows[i], at (rep.prop)));
        }
        g.setColour (txui::dim);
        g.setFont (juce::FontOptions (10.5f));
        g.drawFittedText (u8 (rep.origin) + T ("  ·  ") + u8 (rep.sourceName) + T ("  ·  ") + u8 (rep.objectiveName),
                          juce::Rectangle<float> (r.getX() + 10.0f, r.getBottom() - 16.0f, r.getWidth() - 20.0f, 13.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
    }
    if (dragOver)
    {
        g.setColour (txui::accent.withAlpha (0.2f));
        g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (4), 10.0f);
        g.setColour (txui::accent);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (4), 10.0f, 2.0f);
    }
}

void AssistantPanel::resized()
{
    auto r = getLocalBounds().reduced (12, 8);
    r.removeFromTop (28);
    auto line = [&r] (int h, int gap) { auto row = r.removeFromTop (h); r.removeFromTop (gap); return row; };
    for (auto [label, box] : { std::pair<juce::Label*, juce::ComboBox*> (&sourceLabel, &sourceBox), { &objLabel, &objBox } })
    {
        auto row = line (28, 4);
        label->setBounds (row.removeFromLeft (76));
        box->setBounds (row.reduced (0, 1));
    }
    {
        auto row = line (28, 6);
        learnButton.setBounds (row.removeFromLeft (178));
        row.removeFromLeft (6);
        fileButton.setBounds (row.removeFromLeft (150));
        row.removeFromLeft (6);
        rulesButton.setBounds (row);
    }
    {
        auto row = line (24, 0);
        if (! kPro) studentToggle.setBounds (row.removeFromLeft (140));
        ghostToggle.setBounds (row.removeFromLeft (210));
    }
    status.setBounds (line (20, 0));
    summaryArea = line (juce::jmax (92, 40 + 17 * (int) rows.size()), 6);
    {
        auto row = line (28, 8);
        applyAllButton.setBounds (row.removeFromLeft (130));
        row.removeFromLeft (6);
        compareButton.setBounds (row.removeFromLeft (200));
    }
    cardView.setBounds (r);
    rebuildCards();
}

//==============================================================================
void AssistMarks::add (juce::Component& c, const juce::String& id, const juce::String& section)
{
    items.erase (std::remove_if (items.begin(), items.end(), [] (const Item& i) { return i.comp == nullptr; }), items.end());     // mandos que ya no existen
    items.push_back ({ &c, id, section });
}

void AssistMarks::refresh()
{
    for (auto& i : items)
        if (i.comp != nullptr)
        {
            float v = 0.0f;
            auto* p = engine.state.getParameter (i.id);
            const bool show = p != nullptr && engine.showGhosts && ! engine.proposalHidden() && engine.hasReport()
                               && engine.getReport()->proposedValue (i.id.toStdString(), v);
            juce::var ghost;
            if (show)
            {
                if (auto* s = dynamic_cast<juce::Slider*> (i.comp.getComponent())) ghost = (double) s->valueToProportionOfLength (v);
                else ghost = std::abs (p->convertTo0to1 (v) - p->getValue()) > 1.0e-3f;
            }
            i.comp->getProperties().set (AssistLookAndFeel::ghostProperty, ghost);
            i.comp->repaint();
        }
}

void AssistMarks::flash (const juce::String& section)
{
    timerCallback();
    for (auto& i : items)
        if (i.comp != nullptr && i.section == section)
        {
            i.comp->getProperties().set (AssistLookAndFeel::flashProperty, true);
            i.comp->repaint();
        }
    startTimer (1800);
}

void AssistMarks::timerCallback()
{
    stopTimer();
    for (auto& i : items)
        if (i.comp != nullptr && i.comp->getProperties().contains (AssistLookAndFeel::flashProperty))
        {
            i.comp->getProperties().remove (AssistLookAndFeel::flashProperty);
            i.comp->repaint();
        }
}
} // namespace tx
