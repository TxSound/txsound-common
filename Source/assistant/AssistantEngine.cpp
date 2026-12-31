#include "assistant/AssistantEngine.h"
#include "ui/Text.h"

namespace tx::assist
{
namespace
{
std::vector<Rule> readRules (const juce::var& all, const char* section)
{
    std::vector<Rule> out;
    if (auto* list = all.getProperty (section, {}).getArray())
        for (auto& v : *list)
            if (auto* o = v.getDynamicObject())
            {
                Rule r;
                for (auto& p : o->getProperties())
                {
                    const auto key = p.name.toString().toStdString();
                    if (p.value.isArray())                  // [a, b] -> nombre.0, nombre.1
                        for (int i = 0; i < p.value.size(); ++i) r.num[key + "." + std::to_string (i)] = (float) (double) p.value[i];
                    else if (p.value.isString())            r.text[key] = p.value.toString().toStdString();
                    else                                    r.num[key] = (float) (double) p.value;
                }
                r.id = r.str ("id");
                r.name = r.str ("nombre", r.id);
                r.note = r.str ("nota");
                if (! r.id.empty()) out.push_back (r);
            }
    if (out.empty()) { out.push_back ({}); out.back().id = "general"; out.back().name = "General"; }
    return out;
}

const Rule& pick (const std::vector<Rule>& list, const juce::String& id)
{
    for (auto& r : list) if (u8 (r.id) == id) return r;
    for (auto& r : list) if (r.get ("defecto", 0.0f) > 0.0f) return r;
    return list.front();
}
}

AssistantEngine::AssistantEngine (juce::AudioProcessorValueTreeState& s, std::unique_ptr<Brain> b, Config c)
    : juce::Thread ("TxSound Asistente"), config (std::move (c)), state (s), worker (std::move (b))
{
    reloadRules();
}

AssistantEngine::~AssistantEngine()
{
    stopCapture();
    stopThread (15000);
    cancelPendingUpdate();
}

juce::File AssistantEngine::userRules() const
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
        .getChildFile ("TxSound").getChildFile (config.folder).getChildFile ("Asistente").getChildFile ("perfiles.json");
}

void AssistantEngine::reloadRules()
{
    juce::var rules;
    rulesOrigin = T ("Reglas de fábrica");
    if (const auto f = userRules(); f.existsAsFile())
    {
        rules = juce::JSON::parse (f.loadFileAsString());
        if (rules.getProperty ("fuentes", {}).isArray() && rules.getProperty ("objetivos", {}).isArray())
            rulesOrigin = T ("Tus reglas: ") + f.getFullPathName();
        else
        {
            rules = juce::var();
            rulesOrigin = T ("Tu perfiles.json tiene un error de formato: uso las reglas de fábrica.");
        }
    }
    if (rules.isVoid())
        rules = juce::JSON::parse (juce::String::fromUTF8 (config.rulesJson, config.rulesSize));

    sources = readRules (rules, "fuentes");
    objectives = readRules (rules, "objetivos");
    sourceId = u8 (pick (sources, sourceId).id);
    objectiveId = u8 (pick (objectives, objectiveId).id);
}

bool AssistantEngine::openRules()
{
    const auto f = userRules();
    if (! f.existsAsFile()
         && ! (f.getParentDirectory().createDirectory().wasOk() && f.replaceWithData (config.rulesJson, (size_t) config.rulesSize)))
        return false;
    reloadRules();
    return f.startAsProcess();
}

//==============================================================================
void AssistantEngine::prepare (double sampleRate, int numChannels, int numKeyChannels)
{
    const int channels = juce::jlimit (1, 2, numChannels), keys = config.usesKey ? juce::jlimit (0, 2, numKeyChannels) : 0;
    if (std::abs (sampleRate - hostRate) > 1.0 || channels != hostChannels || keys != hostKeyChannels)
        armed.store (false);
    hostRate = sampleRate;
    hostChannels = channels;
    hostKeyChannels = keys;
}

void AssistantEngine::pushAudio (const float* const* ch, int nc, int n, const float* const* key, int nk)
{
    writing.store (true);
    if (armed.load() && nc > 0 && n > 0)
    {
        bool silent = true;
        for (int c = 0; c < nc && silent; ++c)
            for (int i = 0; i < n && silent; ++i) silent = ch[c][i] == 0.0f;
        for (int c = 0; c < nk && silent; ++c)
            for (int i = 0; i < n && silent; ++i) silent = key[c][i] == 0.0f;

        for (int c = 0; c < nk && ! keyHeard.load(); ++c)
            for (int i = 0; i < n; ++i) if (std::abs (key[c][i]) > 1.0e-3f) { keyHeard.store (true); break; }

        const int pos = capPos.load();
        const int len = juce::jmin (n, capture.getNumSamples() - pos);
        if (! silent && len > 0)
        {
            for (int c = 0; c < capture.getNumChannels(); ++c)
                capture.copyFrom (c, pos, ch[juce::jmin (c, nc - 1)], len);
            for (int c = 0; c < captureKey.getNumChannels(); ++c)
                if (nk > 0) captureKey.copyFrom (c, pos, key[juce::jmin (c, nk - 1)], len);
                else        captureKey.clear (c, pos, len);
            capPos.store (pos + len);
        }
    }
    writing.store (false);
}

void AssistantEngine::startCapture()
{
    stopCapture();
    captureRate = hostRate;
    const int size = (int) (captureRate * config.maxSeconds);
    capture.setSize (hostChannels, size, false, true, false);
    captureKey.setSize (hostKeyChannels, hostKeyChannels > 0 ? size : 0, false, true, false);
    capPos.store (0);
    keyHeard.store (false);
    armed.store (true);
    sendChangeMessage();
}

void AssistantEngine::stopCapture()
{
    armed.store (false);
    while (writing.load())
        juce::Thread::yield();
    sendChangeMessage();
}

double AssistantEngine::capturedSeconds() const { return capPos.load() / juce::jmax (1.0, captureRate); }
bool AssistantEngine::captureFull() const { return capture.getNumSamples() > 0 && capPos.load() >= capture.getNumSamples(); }

juce::String AssistantEngine::captureProblem() const
{
    if (! config.usesKey) return {};
    if (hostKeyChannels == 0)                             return T ("La entrada lateral no está conectada: envíale la llave y vuelve a pulsar «Aprender».");
    if (capturedSeconds() > 2.0 && ! keyHeard.load())     return T ("No llega nada por la entrada lateral: comprueba el envío a la llave.");
    return {};
}

juce::String AssistantEngine::getStatus() const
{
    const juce::ScopedLock sl (resultLock);
    return status;
}

void AssistantEngine::setStatus (const juce::String& s)
{
    const juce::ScopedLock sl (resultLock);
    status = s;
}

//==============================================================================
Params AssistantEngine::currentParams() const
{
    Params out;
    for (auto* p : state.processor.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
            out[r->paramID.toStdString()] = r->convertFrom0to1 (r->getValue());
    return out;
}

void AssistantEngine::setParam (const juce::String& id, float v)
{
    if (auto* p = state.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (v));
        p->endChangeGesture();
    }
}

namespace
{
/** «Umbral −40,0 → −53,5 dBFS», con los mismos numeros que ensena el mando. Vacio: ya estaba ahi. */
juce::String changeOf (juce::RangedAudioParameter* p, float from, float to)
{
    if (p == nullptr) return {};
    const auto a = p->getText (p->convertTo0to1 (from), 24), b = p->getText (p->convertTo0to1 (to), 24);
    return a == b ? juce::String() : p->getName (40) + " " + a + T (" → ") + b + (p->getLabel().isNotEmpty() && ! b.endsWith (p->getLabel()) ? " " + p->getLabel() : juce::String());
}
}

juce::StringArray AssistantEngine::put (const std::vector<Suggestion*>& list)
{
    juce::StringArray changed;
    const auto before = currentParams();
    for (auto* s : list)
    {
        for (auto& p : s->params) setParam (u8 (p.first), p.second);
        s->applied = true;
    }
    const auto after = currentParams();
    for (auto& [id, v] : after)
        if (const auto i = before.find (id); i != before.end())
            if (const auto t = changeOf (state.getParameter (u8 (id)), i->second, v); t.isNotEmpty()) changed.add (t);
    return changed;
}

void AssistantEngine::sayApplied (const juce::StringArray& changed)
{
    setStatus (changed.isEmpty() ? T ("No ha cambiado nada: los mandos ya estaban en esos valores.") : T ("Cambiado: ") + changed.joinIntoString (T (" · ")));
    sendChangeMessage();
}

juce::String AssistantEngine::summary() const
{
    if (! hasReport()) return {};
    juce::StringArray changes;
    const auto now = currentParams();
    for (auto& [id, v] : now)
        if (float to = 0.0f; report->proposedValue (id, to))
            if (const auto t = changeOf (state.getParameter (u8 (id)), v, to); t.isNotEmpty()) changes.add (t);
    const auto heard = T ("Medidos ") + juce::String (juce::roundToInt (report->seconds)) + " s. ";
    if (proposalHidden()) return heard + T ("Ahora te toca a ti: ajusta los mandos y compara.");
    if (changes.isEmpty()) return heard + T ("No hay nada que cambiar: tus mandos ya están donde los pondría.");
    return heard + T ("Aún no se ha tocado nada. Con «Aplicar todo»: ") + changes.joinIntoString (T (" · "));
}

void AssistantEngine::apply (Suggestion& s)
{
    sayApplied (put ({ &s }));
}

void AssistantEngine::applyAll()
{
    std::vector<Suggestion*> list;
    if (hasReport())
        for (auto& s : report->items)
            if (s.appliesWithAll() && ! s.dismissed) list.push_back (&s);
    sayApplied (put (list));
}

bool AssistantEngine::launch (Job j)
{
    if (isThreadRunning()) return false;
    job = j;
    workParams = currentParams();
    workSource = pick (sources, sourceId);
    workObjective = pick (objectives, objectiveId);
    worker->prepareOnMessageThread();
    setStatus (j == Job::Compare ? T ("Simulando tu ajuste…") : T ("Analizando…"));
    startThread (juce::Thread::Priority::low);
    sendChangeMessage();
    return true;
}

bool AssistantEngine::analyseCapture()
{
    if (isThreadRunning()) return false;
    stopCapture();
    const int n = capPos.load();
    if (n < (int) (captureRate * config.minSeconds))
    {
        setStatus (T ("Captura demasiado corta: reproduce al menos ") + juce::String (juce::roundToInt (config.minSeconds)) + T (" segundos con señal."));
        sendChangeMessage();
        return false;
    }
    Take t;
    for (int c = 0; c < capture.getNumChannels(); ++c)
        t.main.emplace_back (capture.getReadPointer (c), capture.getReadPointer (c) + n);
    for (int c = 0; c < captureKey.getNumChannels(); ++c)
        t.key.emplace_back (captureKey.getReadPointer (c), captureKey.getReadPointer (c) + n);
    t.sampleRate = captureRate;
    t.origin = (T ("Toma capturada (") + juce::String (n / captureRate, 1).replace (".", ",") + " s)").toStdString();
    return analyseTake (std::move (t));
}

bool AssistantEngine::analyseTake (Take t)
{
    if (isThreadRunning() || t.samples() == 0) return false;
    reloadRules();                  // por si ha cambiado las suyas
    work = std::move (t);
    studentValid = false;
    compared = false;
    return launch (Job::Advise);
}

bool AssistantEngine::analyseFile (const juce::File& file)
{
    if (isThreadRunning()) return false;
    reloadRules();
    workFile = file;
    studentValid = false;
    compared = false;
    return launch (Job::AdviseFile);
}

bool AssistantEngine::compareCurrent()
{
    if (isThreadRunning() || ! hasReport() || work.samples() == 0) return false;
    return launch (Job::Compare);
}

void AssistantEngine::run()
{
    const auto exit = [this] { return threadShouldExit(); };

    if (job == Job::AdviseFile)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (workFile));
        if (reader == nullptr || reader->lengthInSamples <= 0)
        {
            work = {};
            setStatus (T ("No puedo leer ese archivo (usa WAV, AIFF, FLAC u Ogg)."));
            triggerAsyncUpdate();
            return;
        }
        const int ch = (int) juce::jlimit (1u, 2u, reader->numChannels);
        const auto len = (int) juce::jmin (reader->lengthInSamples, (juce::int64) (reader->sampleRate * config.maxFileSeconds));
        juce::AudioBuffer<float> b (ch, len);
        reader->read (&b, 0, len, 0, true, ch > 1);
        work = {};
        for (int c = 0; c < ch; ++c) work.main.emplace_back (b.getReadPointer (c), b.getReadPointer (c) + len);
        work.sampleRate = reader->sampleRate;
        work.fromFile = true;
        juce::String o = workFile.getFileName();
        o << "  (" << juce::String (len / work.sampleRate, 1).replace (".", ",") << " s"
          << (reader->lengthInSamples > len ? T (", primeros ") + juce::String (juce::roundToInt (config.maxFileSeconds / 60.0)) + " minutos" : juce::String()) << ")";
        work.origin = o.toStdString();
    }

    if (job == Job::Compare)
    {
        auto o = worker->simulate (work, workParams, *report, exit);
        if (exit()) return;
        const juce::ScopedLock sl (resultLock);
        pendingStudent = std::move (o);
        pendingStudentValid = true;
        status = {};
    }
    else
    {
        auto rep = std::make_unique<Report> (worker->advise (work, workSource, workObjective, workParams, exit,
                                                            [this] (const std::string& s) { setStatus (u8 (s)); }));
        if (exit()) return;
        rep->origin = work.origin;
        rep->seconds = work.seconds();
        rep->sourceId = workSource.id;          rep->sourceName = workSource.name;
        rep->objectiveId = workObjective.id;    rep->objectiveName = workObjective.name;
        const juce::ScopedLock sl (resultLock);
        status = rep->valid ? juce::String() : u8 (rep->error);
        pendingReport = std::move (rep);
    }
    triggerAsyncUpdate();
}

void AssistantEngine::handleAsyncUpdate()
{
    waitForThreadToExit (2000);     // ya ha dejado el resultado: que el panel no lo vea «ocupado»
    {
        const juce::ScopedLock sl (resultLock);
        if (pendingReport != nullptr)
        {
            const bool good = pendingReport->valid;
            if (good || report == nullptr)
                report = std::move (pendingReport);
            pendingReport.reset();
            if (good) status = summary();
        }
        if (pendingStudentValid)
        {
            studentOutcome = std::move (pendingStudent);
            studentValid = true;
            pendingStudentValid = false;
        }
    }
    sendChangeMessage();
}

//==============================================================================
void AssistantEngine::save (juce::ValueTree& t) const
{
    t.setProperty ("uiTab", tab, nullptr);
    t.setProperty ("asSource", sourceId, nullptr);
    t.setProperty ("asObjective", objectiveId, nullptr);
}

void AssistantEngine::restore (const juce::ValueTree& t)
{
    tab = juce::jlimit (0, 2, (int) t.getProperty ("uiTab", tab));
    sourceId = u8 (pick (sources, t.getProperty ("asSource", sourceId).toString()).id);
    objectiveId = u8 (pick (objectives, t.getProperty ("asObjective", objectiveId).toString()).id);
    sendChangeMessage();
}
} // namespace tx::assist
