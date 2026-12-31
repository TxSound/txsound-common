#pragma once

#include "assistant/AssistCore.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include <juce_audio_processors/juce_audio_processors.h>

namespace tx::assist
{
inline juce::String u8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }

/** Lo que cambia de un plugin a otro. */
struct Config
{
    juce::String folder;                    // Documentos/TxSound/<folder>/Asistente/perfiles.json
    const char* rulesJson = nullptr;        // las reglas de fabrica (BinaryData::perfiles_json)
    int rulesSize = 0;
    double maxSeconds = 45.0, minSeconds = 3.0, maxFileSeconds = 120.0;
    bool usesKey = false;                   // captura tambien la entrada lateral
    bool allowFiles = true;                 // ofrecer «Analizar archivo» y arrastrar
    juce::String sourceTitle { "Fuente" }, objectiveTitle { "Objetivo" };
    juce::String intro;                     // lo que dice el panel antes del primer analisis
    juce::String listening;                 // mientras captura (sin nada: el texto general)
};

/**
    Asistente comun de los plugins TxSound: captura la entrada (y la llave), analiza en un hilo aparte con el
    Brain del plugin y guarda el ultimo informe. Vive en el procesador: sobrevive a cerrar el editor.

    La memoria se reserva en el hilo de mensajes al pulsar «Aprender»; el hilo de audio solo copia muestras y
    se salta los bloques en silencio digital (transporte parado).
*/
class AssistantEngine : public juce::ChangeBroadcaster,
                        private juce::Thread,
                        private juce::AsyncUpdater
{
public:
    AssistantEngine (juce::AudioProcessorValueTreeState&, std::unique_ptr<Brain>, Config);
    ~AssistantEngine() override;

    // ---- Captura ---------------------------------------------------------------------
    void prepare (double sampleRate, int numChannels, int numKeyChannels = 0);
    void pushAudio (const float* const* channels, int numChannels, int numSamples,
                    const float* const* key = nullptr, int numKeyChannels = 0);     // hilo de audio
    void startCapture();
    void stopCapture();
    bool isCapturing() const { return armed.load(); }
    double capturedSeconds() const;
    bool captureFull() const;
    /** Lo que impide aprender mientras se captura: la entrada lateral sin conectar o sin senal. Vacio: todo va bien. */
    juce::String captureProblem() const;

    // ---- Analisis (hilo de mensajes) -------------------------------------------------
    bool analyseCapture();
    bool analyseFile (const juce::File&);
    bool analyseTake (Take);                // para las pruebas y para quien ya tiene la toma
    bool compareCurrent();                  // «tu ajuste»
    bool isBusy() const { return isThreadRunning(); }
    juce::String getStatus() const;

    Report* getReport() { return report.get(); }
    bool hasReport() const { return report != nullptr && report->valid; }
    /** Los numeros de «Tu ajuste»: los de la ultima comparacion o, si no hay, los que habia al analizar. */
    const Outcome& mine() const { return studentValid ? studentOutcome : report->now; }

    Params currentParams() const;
    void setParam (const juce::String& id, float value);
    void apply (Suggestion&);
    void applyAll();
    bool proposalHidden() const { return studentMode && ! compared; }

    // ---- Lo que recuerda la sesion del DAW -------------------------------------------
    void save (juce::ValueTree&) const;
    void restore (const juce::ValueTree&);

    juce::String sourceId, objectiveId;
    bool studentMode = false, showGhosts = true, compared = false;
    int tab = 0;                            // 0 proceso, 1 asistente, 2 analizador

    // ---- Reglas ----------------------------------------------------------------------
    std::vector<Rule> sources, objectives;
    juce::String rulesOrigin;
    void reloadRules();
    juce::File userRules() const;
    bool openRules();                       // crea la copia del usuario si no esta y la abre

    const Config config;
    juce::AudioProcessorValueTreeState& state;
    Brain& brain() { return *worker; }

private:
    enum class Job { None, Advise, AdviseFile, Compare };
    void run() override;
    void handleAsyncUpdate() override;
    bool launch (Job);
    void setStatus (const juce::String&);
    juce::StringArray put (const std::vector<Suggestion*>&);        // los mandos que han cambiado de verdad
    void sayApplied (const juce::StringArray&);
    juce::String summary() const;           // que se propone cambiar, o que no hace falta nada

    std::unique_ptr<Brain> worker;
    juce::AudioBuffer<float> capture, captureKey;
    std::atomic<int> capPos { 0 };
    std::atomic<bool> armed { false }, writing { false }, keyHeard { false };
    double captureRate = 48000.0, hostRate = 48000.0;
    int hostChannels = 2, hostKeyChannels = 0;

    Job job = Job::None;
    Take work;
    juce::File workFile;
    Params workParams;
    Rule workSource, workObjective;

    juce::CriticalSection resultLock;
    std::unique_ptr<Report> pendingReport, report;
    Outcome pendingStudent, studentOutcome;
    bool pendingStudentValid = false, studentValid = false;
    juce::String status;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AssistantEngine)
};
} // namespace tx::assist
