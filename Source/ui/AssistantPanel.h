#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "assistant/AssistantEngine.h"

namespace tx
{
/** Selector de pestañas «Proceso / Asistente / Analizador» de los plugins con Asistente. */
class AssistTabs : public juce::Component
{
public:
    explicit AssistTabs (const juce::String& firstName = {});
    void setTab (int);                          // sin avisar
    int tab() const { return current; }
    std::function<void (int)> onChange;
    void resized() override;
    static constexpr int preferredWidth = 330, preferredHeight = 28;

private:
    juce::TextButton buttons[3];
    int current = 0;
};

/**
    Panel del Asistente, comun a los plugins TxSound.

    Fuente y objetivo -> Aprender (captura mientras suena la pista) o un archivo -> tabla Entrada / Tu ajuste /
    Propuesta y tarjetas con lo medido, la propuesta y el porqué. Modo alumno (solo EDU): esconde las propuestas
    hasta que el alumno mueve los mandos y pulsa «Comparar con mi ajuste».
*/
class AssistantPanel : public juce::Component,
                       public juce::FileDragAndDropTarget,
                       private juce::ChangeListener,
                       private juce::Timer
{
public:
    static constexpr int preferredWidth = 490;

    explicit AssistantPanel (assist::AssistantEngine&);
    ~AssistantPanel() override;

    std::function<void()> onReportChanged;                    // valores fantasma
    std::function<void (const juce::String&)> onShowSection;  // «Ver»: resalta los mandos de esa sección

    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragOver = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    class Card;
    class CardList;

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void rebuildCombos();
    void rebuildCards();
    void updateButtons();

    assist::AssistantEngine& engine;
    const std::vector<assist::RowDef> rows;
    juce::Label sourceLabel, objLabel, status;
    juce::ComboBox sourceBox, objBox;
    juce::TextButton learnButton, fileButton, rulesButton, applyAllButton, compareButton;
    juce::ToggleButton studentToggle, ghostToggle;
    juce::Viewport cardView;
    std::unique_ptr<CardList> cards;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> summaryArea;
    juce::String shownReport;
    double heardSeconds = 0.0;              // para analizar solo cuando deja de llegar senal
    juce::uint32 heardAt = 0;
    bool dragOver = false;
};

/** Marcas de la propuesta en los mandos y resaltado de «Ver». El editor registra cada mando con su parametro y su seccion. */
class AssistMarks : private juce::Timer
{
public:
    explicit AssistMarks (assist::AssistantEngine& e) : engine (e) {}
    void add (juce::Component&, const juce::String& paramId, const juce::String& section = {});
    void remove (juce::Component& c)                { items.erase (std::remove_if (items.begin(), items.end(), [&c] (const Item& i) { return i.comp.getComponent() == &c; }), items.end()); }
    void refresh();                                 // onReportChanged
    void flash (const juce::String& section);       // onShowSection

private:
    void timerCallback() override;
    struct Item { juce::Component::SafePointer<juce::Component> comp; juce::String id, section; };
    assist::AssistantEngine& engine;
    std::vector<Item> items;
};
} // namespace tx
