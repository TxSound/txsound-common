#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "doctor/PluginDoctor.h"

namespace tx
{

/**
    Panel del analizador (tipo «Plugin Doctor»): mide el plugin con señales internas y dibuja
    respuesta en frecuencia y fase, armónicos, curva de transferencia y respuesta dinámica.

    Integración en un plugin:
        1. Implementar tx::doctor::Host (qué se puede medir y cómo crear la copia del DSP).
        2. Crear tx::DoctorView (host) en el editor y mostrarla (p. ej. con un botón «Analizador»).
    La medida corre en un hilo aparte; la copia del DSP se crea y se destruye en el hilo de mensajes.
*/
class DoctorView : public juce::Component,
                   private juce::Thread,
                   private juce::AsyncUpdater,
                   private juce::Timer
{
public:
    explicit DoctorView (doctor::Host& host);
    ~DoctorView() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** Vuelve a medir con los ajustes actuales del plugin (p. ej. al volver a mostrar el panel). */
    void measure();
    void refreshTargets();

    enum Mode { ResponseMode = 0, HarmonicsMode, TransferMode, DynamicsMode };

private:
    void run() override;
    void handleAsyncUpdate() override;
    void timerCallback() override;
    void drawResponse (juce::Graphics&, juce::Rectangle<float>);
    void drawHarmonics (juce::Graphics&, juce::Rectangle<float>);
    void drawTransfer (juce::Graphics&, juce::Rectangle<float>);
    void drawDynamics (juce::Graphics&, juce::Rectangle<float>);
    juce::String explanation() const;

    doctor::Host& host;
    juce::Label title, status;
    juce::ComboBox targetBox, levelBox, freqBox;
    juce::Label levelLabel, freqLabel, targetLabel;
    juce::TextButton modeButtons[4], measureButton;
    juce::ToggleButton phaseToggle, liveToggle;
    juce::uint64 lastVersion = 0;
    bool pending = false;
    int mode = ResponseMode;

    // Trabajo en curso
    std::unique_ptr<doctor::Device> device;
    int jobMode = 0;
    double jobSr = 48000.0;
    int jobChannels = 2;
    float jobLevel = -18.0f, jobFreq = 1000.0f;
    juce::String jobTarget;

    juce::CriticalSection lock;
    doctor::Response response;
    doctor::Harmonics harmonics;
    doctor::Transfer transfer;
    doctor::Dynamics dynamics;
    bool has[4] {};
    juce::String measuredTarget[4];
    juce::Rectangle<int> plotArea, textArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DoctorView)
};

} // namespace tx
