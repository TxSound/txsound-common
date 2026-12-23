#pragma once

#include "doctor/DoctorHost.h"
#include "ui/AssistantPanel.h"
#include "ui/AssistLookAndFeel.h"
#include "ui/DoctorView.h"

namespace tx
{
/**
    Las pestañas Proceso / Asistente / Analizador, listas para poner en la ventana de un plugin.

        tx::AssistUi assist { proc.assistant, doctorHost };
        constructor:    assist.attach (*this);  assist.onTab = [this] { ajustar la ventana };  assist.marks.add (mando, id, seccion);
        resized():      assist.tabs.setBounds (…);  assist.layout (cuerpo);     // con el Asistente, le quita la columna derecha

    Con el Asistente la ventana se ensancha (extraWidth) y los mandos siguen igual. El Analizador tapa el cuerpo.
*/
class AssistUi
{
public:
    static constexpr int sideWidth = AssistantPanel::preferredWidth, gap = 10;

    AssistUi (assist::AssistantEngine& e, doctor::Host& host, const juce::String& firstTab = {})
        : tabs (firstTab), side (e), analyser (host), marks (e), engine (e)
    {
        analyser.setComponentID ("analyser");
        tabs.setTab (engine.tab);
        tabs.onChange = [this] (int t) { setTab (t); };
        side.onReportChanged = [this] { marks.refresh(); };
        side.onShowSection = [this] (const juce::String& s) { marks.flash (s); };
        cover.addAndMakeVisible (analyser);
    }

    void attach (juce::Component& panel)
    {
        panel.addAndMakeVisible (tabs);
        panel.addChildComponent (side);
        panel.addChildComponent (cover);
        show();
        if (engine.tab == 2) analyser.measure();        // se cerro con el Analizador a la vista
    }

    int tab() const         { return engine.tab; }
    int extraWidth() const  { return engine.tab == 1 ? sideWidth + gap : 0; }

    void setTab (int t)
    {
        engine.tab = juce::jlimit (0, 2, t);
        tabs.setTab (engine.tab);
        show();
        if (onTab) onTab();
        if (engine.tab == 2) analyser.measure();
    }

    /** Para los plugins que rehacen sus mandos: los nuevos quedan encima, y el Analizador los tiene que tapar. */
    void raise()    { side.toFront (false); cover.toFront (false); }

    /** «body»: lo que queda bajo las pestañas. */
    void layout (juce::Rectangle<int>& body)
    {
        cover.setBounds (body.expanded (4));
        analyser.setBounds (cover.getLocalBounds().reduced (4));
        if (engine.tab == 1)
        {
            side.setBounds (body.removeFromRight (sideWidth));
            body.removeFromRight (gap);
        }
    }

    std::function<void()> onTab;
    AssistTabs tabs;
    AssistantPanel side;
    DoctorView analyser;
    AssistMarks marks;

private:
    /** Fondo opaco: el Analizador ocupa el sitio de los mandos y no se ve nada detras. */
    struct Cover : juce::Component
    {
        void paint (juce::Graphics& g) override
        {
            const float h = getParentComponent() != nullptr ? (float) getParentComponent()->getHeight() : (float) getHeight();
            g.setGradientFill (juce::ColourGradient (txui::bgTop, 0.0f, (float) -getY(), txui::bgBottom, 0.0f, h - (float) getY(), false));
            g.fillAll();
        }
    };

    void show()
    {
        side.setVisible (engine.tab == 1);
        cover.setVisible (engine.tab == 2);
        marks.refresh();
    }

    assist::AssistantEngine& engine;
    Cover cover;
};

/** Pone la ventana al tamano de «w x h» con la escala guardada, que no cambia por abrir el Asistente. Mientras tanto,
    resized() no debe tocar la escala: para eso, «fitting». */
struct EditorFit
{
    bool fitting = false;

    void fit (juce::AudioProcessorEditor& ed, float uiScale, int w, int h)
    {
        const juce::ScopedValueSetter<bool> guard (fitting, true);
        float s = juce::jlimit (0.5f, 2.0f, uiScale);

        // Que quepa en la pantalla (con el Asistente es mas ancha)
        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            s = juce::jmax (0.5f, juce::jmin (s, 0.97f * (float) d->userArea.getWidth() / (float) w));

        ed.setResizable (true, true);
        ed.getConstrainer()->setFixedAspectRatio ((double) w / h);
        ed.setResizeLimits (w / 2, h / 2, w * 2, h * 2);
        ed.setSize (juce::roundToInt ((float) w * s), juce::roundToInt ((float) h * s));
        ed.resized();
    }
};
} // namespace tx
