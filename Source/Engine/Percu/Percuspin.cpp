#include "Percuspin.h"
#include "../Kick/KickSamples.h"
#include "BinaryData.h"

namespace valley::percu
{
namespace
{
    const juce::Identifier kitId ("percu"), presetId ("preset");
    const int rollVel[8] = { 24, 38, 52, 66, 80, 94, 110, 127 };   // REDOBLE de la página, de flojo a fuerte

    double roundBpm (double bpm)              { return std::round (juce::jlimit (20.0, 999.0, bpm) * 1000.0) / 1000.0; }
    juce::String utf8 (const std::string& s)  { return juce::String::fromUTF8 (s.data(), (int) s.size()); }
    double nowMs()                            { return juce::Time::getMillisecondCounterHiRes(); }
}

const kick::PresetLibrary& kits()
{
    static const auto lib = kick::PresetLibrary::load (BinaryData::PercuPresets_json_gz, BinaryData::PercuPresets_json_gzSize, "dnb");
    return lib;
}

//==============================================================================
class Percuspin::RenderThread  : public juce::Thread
{
public:
    explicit RenderThread (Percuspin& p)  : juce::Thread ("Percuspin"), owner (p) {}
    ~RenderThread() override              { stopThread (20000); }

    void run() override
    {
        while (! threadShouldExit())
        {
            int slot = 0;
            Desired d;

            if (! owner.nextJob (slot, d))
            {
                wait (1000);
                continue;
            }

            if (auto r = owner.renderOne (slot, d))
                owner.publish (slot, std::move (r));

            owner.jobDone (slot);
        }
    }

private:
    Percuspin& owner;
};

//==============================================================================
Percuspin::Percuspin (te::PluginCreationInfo info)  : te::Plugin (info)
{
    for (auto& s : slots)       s.store (nullptr);
    for (auto& u : inUse)       u.store (nullptr);
    for (auto& v : padVersion)  v.store (0);
    for (auto& c : hitCount)    c.store (0);
    for (auto& v : hitVelocity) v.store (0.0f);
    for (auto& s : hitSeconds)  s.store (0.4);
    mixRamp.resize ((size_t) chunk);

    // Nuevo: el kit con el que arranca la página la primera vez
    if (state.getProperty (kitId).toString().isEmpty())
    {
        if (const int i = kits().defaultIndex(); i >= 0)
        {
            state.setProperty (kitId, kits().presets[(size_t) i].json, nullptr);
            state.setProperty (presetId, i, nullptr);
        }
    }

    parseCurrentKit();
    startTimerHz (20);
}

Percuspin::~Percuspin()
{
    notifyListenersOfDeletion();
    stopTimer();

    // Primero se avisa a todos los hilos y después se paran: mientras tanto, uno puede estar avisando a los demás
    for (auto& t : renderThreads)
    {
        t->signalThreadShouldExit();
        t->notify();
    }

    for (auto& t : renderThreads)
        t->stopThread (20000);

    renderThreads.clear();

    for (auto& s : slots)
        delete s.exchange (nullptr);

    delete live.exchange (nullptr);
    deleteRetired (true);
}

void registerPercuspin (te::Engine& e)
{
    e.getPluginManager().createBuiltInType<Percuspin>();
}

//==============================================================================
juce::String Percuspin::getKitJson() const   { return state.getProperty (kitId).toString(); }
int Percuspin::getPresetIndex() const        { return (int) state.getProperty (presetId, -1); }
Kit Percuspin::getKit() const                { return kit != nullptr ? *kit : Kit(); }

double Percuspin::getBpm() const
{
    std::lock_guard<std::mutex> l (desiredLock);
    return desired.bpm;
}

void Percuspin::selectPad (int pad)
{
    pad = juce::jlimit (0, numPads - 1, pad);

    if (selectedPad.exchange (pad) != pad)
        ++revision;
}

bool Percuspin::setKitJson (const juce::String& text, int preset, bool undoable)
{
    Kit test;

    if (! parseKit (text.toStdString(), test))
        return false;

    auto* um = undoable ? getUndoManager() : nullptr;

    if (state.getProperty (kitId).toString() != text)
        state.setProperty (kitId, text, um);

    if ((int) state.getProperty (presetId, -1) != preset)
        state.setProperty (presetId, preset, um);

    parseCurrentKit();
    return true;
}

void Percuspin::loadPreset (int index)
{
    const auto& lib = kits();

    if (index >= 0 && index < (int) lib.presets.size())
        setKitJson (lib.presets[(size_t) index].json, index, true);
}

void Percuspin::restorePluginStateFromValueTree (const juce::ValueTree& v)
{
    for (auto& id : { kitId, presetId })
        if (v.hasProperty (id))
            state.setProperty (id, v.getProperty (id), getUndoManager());
}

void Percuspin::valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& id)
{
    if (v == state)
    {
        if (id == kitId)          parseCurrentKit();
        else if (id == presetId)  ++revision;
    }

    te::Plugin::valueTreePropertyChanged (v, id);
}

void Percuspin::parseCurrentKit()
{
    const auto text = state.getProperty (kitId).toString();

    if (text == parsedText)
        return;

    auto k = std::make_shared<Kit>();

    if (! parseKit (text.toStdString(), *k))
        return;   // se queda el anterior

    parsedText = text;
    samplesRevision = kick::SampleStore::get().getRevision();
    bool missing = false, calculate = false;
    std::array<PadSound, numPads> pads;

    {
        std::lock_guard<std::mutex> l (desiredLock);
        pads = desired.pads;
    }

    // Solo se recalculan los pads cuyo sonido o afinación han cambiado
    for (int i = 0; i < numPads; ++i)
    {
        const auto& p = k->pads[(size_t) i];
        auto& d = pads[(size_t) i];
        auto samples = findSamples (p.snd, missing);

        if (d.snd != nullptr && d.tune == p.tune && sameSound (*d.snd, p.snd) && d.samples != nullptr && *d.samples == *samples)
            continue;

        d.snd = std::make_shared<const kick::Kick> (p.snd);
        d.samples = std::move (samples);
        d.tune = p.tune;
        d.version = ++versionCounter;
        calculate = true;
    }

    samplesMissing = missing;

    // La caja de acompañamiento: la primera de Suricaja en ese estilo
    std::shared_ptr<const kick::Kick> snare;

    if (kit == nullptr || kit->style != k->style)
    {
        const auto& lib = kick::PresetLibrary::get (kick::Family::caja);
        int found = lib.defaultIndex();

        for (size_t i = lib.presets.size(); i-- > 0;)
            if (lib.presets[i].style == utf8 (k->style))
                found = (int) i;

        auto s = std::make_shared<kick::Kick>();

        if (found >= 0 && kick::parseKick (lib.presets[(size_t) found].json.toStdString(), *s))
            snare = std::move (s);
    }

    // Lo que no obliga a calcular: notas, cortes, mezcla y ritmos
    auto fresh = std::make_unique<Live>();
    fresh->serial = ++versionCounter;
    fresh->bars = bars (*k);

    for (int i = 0; i < numPads; ++i)
    {
        const auto& p = k->pads[(size_t) i];
        auto& q = fresh->pads[(size_t) i];
        q.note = p.note;
        q.grp = p.grp;
        q.cut = p.snd.cut;
        q.rango = p.snd.rango;
        q.curva = p.snd.curva;
        q.mix = mixOf (p.vol, p.pan);

        if (! k->isAudible (i))
            q.mix = { 0, 0, 0, 0 };
    }

    kit = std::move (k);

    {
        std::lock_guard<std::mutex> l (desiredLock);

        for (int i = 0; i < numPads; ++i)
            padVersion[(size_t) i].store (pads[(size_t) i].version);

        desired.pads = std::move (pads);

        if (snare != nullptr)
        {
            desired.snare = std::move (snare);
            desired.snareVersion = ++versionCounter;
        }
    }

    if (auto* old = live.exchange (fresh.release()))
        retire (old, [old] { delete old; });

    ++revision;

    if (calculate)
        wakeRenderer();
}

//==============================================================================
// Capas MUESTRA
juce::File Percuspin::getSamplesFolder() const
{
    return edit.editFileRetriever ? kick::SampleStore::projectSamples (edit.editFileRetriever()) : juce::File();
}

std::shared_ptr<const kick::SampleMap> Percuspin::findSamples (const kick::Kick& k, bool& missing) const
{
    auto found = std::make_shared<kick::SampleMap>();

    for (auto& p : k.parts)
    {
        if (p.type != "muestra" || p.smpId.empty() || found->count (p.smpId) != 0)
            continue;

        if (auto s = kick::SampleStore::get().load (utf8 (p.smpId), getSamplesFolder()))
            (*found)[p.smpId] = std::move (s);
        else
            missing = true;
    }

    return found;
}

void Percuspin::retrySamples()
{
    // El audio puede llegar después que el kit (lo manda la ventana a trozos) o aparecer en la carpeta
    if (! samplesMissing || (kick::SampleStore::get().getRevision() == samplesRevision && --samplesCountdown > 0))
        return;

    samplesCountdown = 60;
    parsedText.clear();
    parseCurrentKit();
}

juce::StringArray Percuspin::getSampleIds() const
{
    juce::StringArray ids;

    if (kit != nullptr)
        for (auto& pad : kit->pads)
            for (auto& p : pad.snd.parts)
                if (p.type == "muestra" && ! p.smpId.empty())
                    ids.addIfNotAlreadyThere (utf8 (p.smpId));

    return ids;
}

bool Percuspin::addSampleLayer (int pad, const AudioPiece& piece, juce::String& error)
{
    if (piece.isEmpty())
    {
        error = txt ("No se ha podido leer ese audio.");
        return false;
    }

    pad = juce::jlimit (0, numPads - 1, pad);

    if (kit != nullptr && (int) kit->pads[(size_t) pad].snd.parts.size() >= maxLayers)
    {
        error = txt ("El pad ") + juce::String (pad + 1) + txt (" ya tiene ") + juce::String (maxLayers) + txt (" capas, que es el máximo. Quita una para añadir este audio.");
        return false;
    }

    const auto id = piece.makeId();
    auto text = getKitJson().toStdString();
    const auto [from, size] = findSound (text, pad);
    const auto sound = size > 0 ? kick::withSampleLayer (utf8 (text.substr (from, size)), id, piece.name.toUpperCase().substring (0, 28), true) : juce::String();

    if (sound.isEmpty())
    {
        error = txt ("No se ha podido añadir el audio.");
        return false;
    }

    text.replace (from, size, sound.toStdString());

    if (! kick::SampleStore::get().add (id, piece.left, piece.right, piece.sampleRate))
        juce::Logger::writeToLog (getName() + txt (": la muestra no se ha podido guardar en ") + kick::SampleStore::get().getFolder().getFullPathName());

    if (auto* um = getUndoManager())
        um->beginNewTransaction (txt ("Añadir audio a ") + getName());

    selectPad (pad);
    return setKitJson (utf8 (text), -1, true);
}

//==============================================================================
// Golpes
int Percuspin::golpeFor (float velocity, double curva, int variant)
{
    // El timbre, del nivel más cercano (como Suricaja)
    const double level = kick::velLevel (velocity, curva);
    int li = 0;

    for (int i = 1; i < numLevels; ++i)
        if (std::abs (kick::Kickopotamus::levels[i] - level) < std::abs (kick::Kickopotamus::levels[li] - level))
            li = i;

    return li * numVariants + (variant & (numVariants - 1));
}

float Percuspin::gainFor (float velocity, double curva, double rango, int g)
{
    // Y el volumen, exacto: RANGO·(nivel − nivel calculado) dB
    return (float) kick::db2g (rango * (kick::velLevel (velocity, curva) - kick::Kickopotamus::levels[g / numVariants]));
}

double Percuspin::limitFor (int referenceSamples, double sr)
{
    return sr > 0 ? referenceSamples / sr * 1.15 + 0.1 : 0.0;
}

size_t Percuspin::getMemoryUsage() const
{
    size_t bytes = 0;

    for (auto& s : slots)
        if (auto* r = s.load())
            bytes += (r->L.capacity() + r->R.capacity()) * sizeof (float);

    return bytes;
}

//==============================================================================
// Cálculo en segundo plano
bool Percuspin::isWanted (int slot, const Desired& d) const
{
    if (slot < noteSlot)    return d.pads[(size_t) (slot / golpes)].snd != nullptr;
    if (slot < kickSlot)    return d.notePad >= 0 && (d.noteMask & (1u << (slot - noteSlot))) != 0;
    if (slot == kickSlot)   return d.kickWanted;
    return d.snareWanted && d.snare != nullptr;
}

bool Percuspin::isStale (const Rendered* r, int slot, const Desired& d) const
{
    if (r == nullptr || r->sr != d.sr)
        return true;

    if (slot == kickSlot)
        return false;   // solo depende de la frecuencia de muestreo

    if (std::abs (r->bpm - d.bpm) > 1.0e-6)
        return true;

    if (slot == snareSlot)
        return r->version != d.snareVersion;

    const int pad = slot < noteSlot ? slot / golpes : d.notePad;
    return r->pad != pad || r->version != d.pads[(size_t) pad].version || (slot >= noteSlot && r->g != d.noteG);
}

bool Percuspin::nextJob (int& slot, Desired& d)
{
    std::lock_guard<std::mutex> l (desiredLock);

    if (desired.sr <= 0 || desired.bpm <= 0)
        return false;

    // Primero la nota pedida en el teclado de la página y el acompañamiento; después, el golpe de referencia de cada pad
    // (de él salen las ganancias de los demás) y luego el resto, empezando por el último pad tocado
    int best = -1;
    uint64_t bestPriority = 0;

    for (int s = 0; s < numSlots; ++s)
    {
        if (busy[(size_t) s] != 0 || ! isWanted (s, desired) || ! isStale (slots[(size_t) s].load(), s, desired))
            continue;

        uint64_t priority = (uint64_t) 1 << 60;

        if (s < noteSlot)
        {
            const int pad = s / golpes, g = s % golpes, ref = pad * golpes + refG;

            if (g != refG && (busy[(size_t) ref] != 0 || isStale (slots[(size_t) ref].load(), ref, desired)))
                continue;

            priority = ((uint64_t) (g == refG ? 1 : 0) << 48) | ((uint64_t) lastPlayed[(size_t) pad] << 12) | (uint64_t) ((g + 1) * 8 + (numPads - 1 - pad));
        }

        if (best < 0 || priority > bestPriority)
        {
            best = s;
            bestPriority = priority;
        }
    }

    if (best < 0)
        return false;

    slot = best;
    busy[(size_t) best] = 1;
    d = desired;
    return true;
}

void Percuspin::jobDone (int slot)
{
    {
        std::lock_guard<std::mutex> l (desiredLock);
        busy[(size_t) slot] = 0;
    }

    // Al acabar una referencia, los demás golpes de ese pad ya se pueden calcular
    for (auto& t : renderThreads)
        t->notify();
}

std::unique_ptr<Percuspin::Rendered> Percuspin::renderOne (int slot, const Desired& d) const
{
    auto r = std::make_unique<Rendered>();
    r->sr = d.sr;
    r->bpm = d.bpm;

    auto keepAudio = [&r] (kick::RenderResult& res)
    {
        r->n = juce::jmax (0, juce::jmin (res.n, (int) res.outL.size(), (int) res.outR.size()));
        r->L = std::move (res.outL);
        r->R = std::move (res.outR);
        r->L.shrink_to_fit();
        r->R.shrink_to_fit();
    };

    try
    {
        kick::RenderOptions o;
        o.sr = d.sr;

        if (slot == kickSlot)
        {
            auto res = kick::renderKick (kick::accompanimentKick(), o);
            kick::gain (res.outL, 0.6);
            kick::gain (res.outR, 0.6);
            keepAudio (res);
            return r;
        }

        if (slot == snareSlot)
        {
            r->version = d.snareVersion;

            if (d.snare != nullptr)
            {
                auto k = *d.snare;
                k.bpm = d.bpm;
                auto res = kick::renderKick (k, o);
                keepAudio (res);
            }

            return r;
        }

        const bool note = slot >= noteSlot;
        r->pad = note ? d.notePad : slot / golpes;
        r->g = note ? d.noteG : slot % golpes;
        r->tr = note ? slot - noteSlot - 12 : 0;
        const auto& pad = d.pads[(size_t) r->pad];
        r->version = pad.version;

        if (pad.snd == nullptr)
            return {};

        kick::Kick k = *pad.snd;
        k.bpm = d.bpm;   // el tempo del proyecto, no el del kit
        o.tr = pad.tune + r->tr;
        o.samples = pad.samples.get();

        double gIn = 1, ag = 1, rl = 0;
        int refN = 0;

        if (r->g != refG)
        {
            // Un golpe flojo o una variante, con las ganancias del golpe de referencia (en el teclado, el de esa nota)
            if (note)
            {
                const auto res = kick::renderKick (k, o);
                gIn = res.refGIn; ag = res.refAg; rl = res.refL; refN = res.n;
            }
            else
            {
                const int refSlot = slot - r->g + refG;
                const Rendered* ref = slots[(size_t) refSlot].load();

                if (isStale (ref, refSlot, d))
                    return {};

                gIn = ref->refGIn; ag = ref->refAg; rl = ref->refL; refN = ref->n;
            }

            o.lvl = kick::Kickopotamus::levels[r->g / numVariants];
            o.vari = r->g % numVariants;
            o.hasRef = true;
            o.refGIn = gIn; o.refAg = ag; o.refL = rl;
            o.maxSeconds = limitFor (refN, d.sr);
        }

        auto res = kick::renderKick (k, o);
        r->refGIn = res.refGIn; r->refAg = res.refAg; r->refL = res.refL;
        keepAudio (res);
    }
    catch (...)
    {
        // Sin memoria: ese golpe queda mudo (y no se reintenta sin parar)
        r->n = 0;
        r->L.clear();
        r->R.clear();
    }

    return r;
}

void Percuspin::retire (const void* p, std::function<void()> destroy)
{
    std::lock_guard<std::mutex> l (retiredLock);
    retired.push_back ({ std::move (destroy), p, nowMs() });
}

void Percuspin::publish (int s, std::unique_ptr<Rendered> r)
{
    auto& slot = slots[(size_t) s];
    Rendered* fresh = r.release();
    Rendered* current = slot.load();

    do
    {
        // Ya hay uno de un sonido más nuevo (p. ej. calculado al exportar): este sobra
        if (s < noteSlot && current != nullptr && current->version > fresh->version)
        {
            delete fresh;
            return;
        }
    }
    while (! slot.compare_exchange_weak (current, fresh));

    if (current != nullptr)
        retire (current, [current] { delete current; });
}

const Percuspin::Rendered* Percuspin::renderNow (int slot, double bpm)
{
    Desired d;

    {
        std::lock_guard<std::mutex> l (desiredLock);
        d = desired;
    }

    d.bpm = bpm;
    d.sr = sampleRate;

    // Antes, el golpe de referencia de ese pad
    if (const int g = slot % golpes; g != refG)
        if (const int ref = slot - g + refG; isStale (slots[(size_t) ref].load(), ref, d))
            renderNow (ref, bpm);

    if (auto r = renderOne (slot, d))
        publish (slot, std::move (r));

    return slots[(size_t) slot].load();
}

void Percuspin::deleteRetired (bool all)
{
    std::vector<Retired> gone;

    {
        std::lock_guard<std::mutex> l (retiredLock);

        for (auto it = retired.begin(); it != retired.end();)
        {
            bool keep = false;

            if (! all)
            {
                // El audio puede estar usándolo: se espera a que lo suelte (y un margen, por si acaba de cogerlo)
                keep = nowMs() - it->time < 1500.0;

                for (auto& u : inUse)
                    keep = keep || u.load() == it->p;
            }

            if (keep)
            {
                ++it;
            }
            else
            {
                gone.push_back (std::move (*it));
                it = retired.erase (it);
            }
        }
    }

    for (auto& r : gone)
        r.destroy();
}

void Percuspin::wakeRenderer()
{
    if (renderThreads.empty())
    {
        const int n = juce::jlimit (1, 4, juce::SystemStats::getNumCpus() / 4);

        // La lista se llena entera antes de arrancar ninguno: los hilos la recorren para avisarse
        for (int i = 0; i < n; ++i)
            renderThreads.push_back (std::make_unique<RenderThread> (*this));

        for (auto& t : renderThreads)
            t->startThread (juce::Thread::Priority::normal);
    }

    for (auto& t : renderThreads)
        t->notify();
}

bool Percuspin::isCalculating() const
{
    std::lock_guard<std::mutex> l (desiredLock);

    if (desired.sr <= 0 || desired.bpm <= 0)
        return false;

    for (int s = 0; s < numSlots; ++s)
        if (isWanted (s, desired) && isStale (slots[(size_t) s].load(), s, desired))
            return true;

    return false;
}

bool Percuspin::waitUntilReady (int timeoutMs)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;

    while (juce::Time::getMillisecondCounter() < end)
    {
        timerCallback();

        if (! isCalculating())
            return true;

        juce::Thread::sleep (5);
    }

    return ! isCalculating();
}

void Percuspin::timerCallback()
{
    deleteRetired (false);
    retrySamples();

    // Se calcula con el tempo del proyecto donde está el cursor y a la frecuencia de la tarjeta
    const double bpm = roundBpm (edit.tempoSequence.getBpmAt (edit.getTransport().getPosition()));
    const uint32_t played = playedMask.exchange (0);
    bool changed = false;

    {
        std::lock_guard<std::mutex> l (desiredLock);

        if (played != 0)
        {
            ++playSerial;

            for (int p = 0; p < numPads; ++p)
                if ((played & (1u << p)) != 0)
                    lastPlayed[(size_t) p] = playSerial;
        }

        // Hasta que el motor no lo prepara no se sabe a qué frecuencia va a sonar
        const double sr = baseClassNeedsInitialising() ? 0.0 : sampleRate;

        if (desired.bpm != bpm || desired.sr != sr)
        {
            if (desired.bpm != bpm)
                ++revision;   // la interfaz enseña el tempo

            desired.bpm = bpm;
            desired.sr = sr;
            changed = true;
        }
    }

    if (changed || renderThreads.empty())
        wakeRenderer();
    else if (isCalculating())
        for (auto& t : renderThreads)
            t->notify();
}

double Percuspin::getTailLength() const
{
    double longest = 0.0;

    for (int p = 0; p < numPads; ++p)
        if (auto* r = slots[(size_t) (p * golpes + refG)].load(); r != nullptr && r->sr > 0)
            longest = std::max (longest, r->n / r->sr);

    return longest > 0 ? longest : 3.0;
}

std::vector<float> Percuspin::getOverview (int pad, int points) const
{
    std::vector<float> out ((size_t) juce::jmax (0, points), 0.0f);
    auto* r = slots[(size_t) (juce::jlimit (0, numPads - 1, pad) * golpes + refG)].load();

    if (r == nullptr || r->n <= 0 || points <= 0)
        return out;

    for (int p = 0; p < points; ++p)
    {
        const int a = (int) ((int64_t) p * r->n / points), b = juce::jmax (a + 1, (int) ((int64_t) (p + 1) * r->n / points));

        for (int i = a; i < b && i < r->n; ++i)
            out[(size_t) p] = std::max ({ out[(size_t) p], std::abs (r->L[(size_t) i]), std::abs (r->R[(size_t) i]) });
    }

    return out;
}

Percuspin::HitInfo Percuspin::getLastHit (int pad) const
{
    const auto i = (size_t) juce::jlimit (0, numPads - 1, pad);
    return { hitCount[i].load(), hitVelocity[i].load(), hitSeconds[i].load() };
}

//==============================================================================
// Escucha
void Percuspin::pushCommand (const Command& c)
{
    std::lock_guard<std::mutex> l (commandWriteLock);
    int s1, n1, s2, n2;
    commandFifo.prepareToWrite (1, s1, n1, s2, n2);

    if (n1 > 0)       commands[(size_t) s1] = c;
    else if (n2 > 0)  commands[(size_t) s2] = c;

    commandFifo.finishedWrite (n1 + n2);
}

void Percuspin::auditionHit (int pad, float velocity)
{
    pad = juce::jlimit (0, numPads - 1, pad);
    playedMask.fetch_or (1u << pad);
    timerCallback();   // que se ponga a calcular ese pad ya

    Command c;
    c.type = cmdHit;
    c.pad = pad;
    c.vel = juce::jlimit (0.0f, 1.0f, velocity);
    c.version = padVersion[(size_t) pad].load();
    pushCommand (c);
}

void Percuspin::auditionNote (int pad, int semitones, float velocity)
{
    pad = juce::jlimit (0, numPads - 1, pad);
    semitones = juce::jlimit (-12, 12, semitones);
    velocity = juce::jlimit (0.0f, 1.0f, velocity);

    if (semitones == 0)
        return auditionHit (pad, velocity);

    Command c;
    c.type = cmdNote;
    c.pad = pad;
    c.tr = semitones;
    c.vel = velocity;

    {
        std::lock_guard<std::mutex> l (desiredLock);
        const auto& snd = desired.pads[(size_t) pad].snd;
        const int g = golpeFor (velocity, snd != nullptr ? snd->curva : 0.0, 0);

        if (desired.notePad != pad || desired.noteG != g)
            desired.noteMask = 0;

        desired.notePad = pad;
        desired.noteG = g;
        desired.noteMask |= 1u << (semitones + 12);
        c.version = desired.pads[(size_t) pad].version;
        c.kick = (uint32_t) g;
    }

    wakeRenderer();
    pushCommand (c);
}

void Percuspin::auditionRoll (int pad)
{
    Command c;
    c.type = cmdRoll;
    c.pad = juce::jlimit (0, numPads - 1, pad);
    pushCommand (c);
}

void Percuspin::setPreviewLoop (bool on, uint32_t kickSteps, uint32_t snareSteps, bool withKick, bool withSnare, float velocity)
{
    bool wake = false;

    {
        std::lock_guard<std::mutex> l (desiredLock);
        wake = (withKick && ! desired.kickWanted) || (withSnare && ! desired.snareWanted);
        desired.kickWanted = desired.kickWanted || withKick;
        desired.snareWanted = desired.snareWanted || withSnare;
    }

    if (wake)
        wakeRenderer();

    Command c;
    c.type = cmdLoop;
    c.a = on ? 1.0f : 0.0f;
    c.kick = kickSteps;
    c.snare = snareSteps;
    c.kickOn = withKick;
    c.snareOn = withSnare;
    c.vel = juce::jlimit (0.0f, 1.0f, velocity);
    pushCommand (c);
}

void Percuspin::setPreviewMonitor (int band, float volume)
{
    Command c;
    c.type = cmdMonitor;
    c.pad = juce::jlimit (0, 3, band);
    c.a = juce::jlimit (0.0f, 2.0f, volume);
    pushCommand (c);
}

void Percuspin::setMonitorFilters (int band)
{
    // La escucha de banda de la página: dos biquads de WebAudio (su Q va en dB)
    const double q = std::pow (10.0, 0.707 / 20.0);
    kick::Bq c[2] = { kick::bq::lp (sampleRate, 110, q), kick::bq::lp (sampleRate, 110, q) };

    if (band == 2)  { c[0] = kick::bq::hp (sampleRate, 110, q); c[1] = kick::bq::lp (sampleRate, 900, q); }
    if (band == 3)  { c[0] = kick::bq::hp (sampleRate, 110, q); c[1] = kick::bq::hp (sampleRate, 110, q); }

    for (int i = 0; i < 2; ++i)
    {
        auto& f = monitorFilters[(size_t) i];
        f.b0 = c[i].b0; f.b1 = c[i].b1; f.b2 = c[i].b2; f.a1 = c[i].a1; f.a2 = c[i].a2;
        f.z1[0] = f.z1[1] = f.z2[0] = f.z2[1] = 0.0;
    }
}

//==============================================================================
// Hilo de audio
void Percuspin::initialise (const te::PluginInitialisationInfo&)
{
    panic.store (true);
    snapMix.store (true);
}

void Percuspin::readCommands()
{
    int s1, n1, s2, n2;
    commandFifo.prepareToRead (commandFifo.getNumReady(), s1, n1, s2, n2);

    for (int k = 0; k < n1 + n2; ++k)
    {
        const auto& c = commands[(size_t) (k < n1 ? s1 + k : s2 + k - n1)];

        if (c.type == cmdHit || c.type == cmdNote)
        {
            // Un hueco libre o, si no hay, el que menos iba a esperar
            auto* p = &pending[0];

            for (auto& q : pending)
                if (q.wait < p->wait)
                    p = &q;

            p->c = c;
            p->wait = (int) (sampleRate * (c.type == cmdNote ? 3.0 : 0.6));   // si tarda más, suena lo que haya
        }
        else if (c.type == cmdRoll)
        {
            rollStep = 0;
            rollNext = 0;
            rollPad = c.pad;
        }
        else if (c.type == cmdLoop)
        {
            const bool on = c.a > 0.5f;

            if (on && ! loopOn)
            {
                loopPos = 0;   // el primer paso, ya
                loopIndex = loopBarNumber = 0;
                loopStep = 0;
                loopHits.fill (0);
            }

            loopOn = on;
            loopKick = c.kick;
            loopSnare = c.snare;
            loopKickOn = c.kickOn;
            loopSnareOn = c.snareOn;
            loopVel = c.vel;
        }
        else if (c.type == cmdMonitor)
        {
            if (c.pad != monitorBand)
                setMonitorFilters (c.pad);

            monitorBand = c.pad;
            monitorVolume = c.a;
        }
    }

    commandFifo.finishedRead (n1 + n2);
}

const Percuspin::Rendered* Percuspin::readyFor (const Command& c) const
{
    if (c.type == cmdNote)
    {
        const auto* r = slots[(size_t) (noteSlot + c.tr + 12)].load (std::memory_order_acquire);
        return r != nullptr && r->pad == c.pad && r->g == (int) c.kick && r->version >= c.version ? r : nullptr;
    }

    // Vale cualquier golpe de ese pad al día: el que toque se elige al sonar
    const auto* r = slots[(size_t) (c.pad * golpes + refG)].load (std::memory_order_acquire);
    return r != nullptr && r->version >= c.version ? r : nullptr;
}

const Percuspin::Rendered* Percuspin::rendererFor (int pad, int g, bool offline, double bpm)
{
    const int s = pad * golpes + g;
    const Rendered* r = slots[(size_t) s].load (std::memory_order_acquire);
    const uint64_t version = padVersion[(size_t) pad].load();

    if (offline)
    {
        // Exportar o congelar: el golpe exacto, aunque haya que calcularlo aquí (no es tiempo real)
        if (r == nullptr || r->version != version || std::abs (r->bpm - bpm) > 1.0e-6 || r->sr != sampleRate)
            r = renderNow (s, bpm);

        return r;
    }

    playedMask.fetch_or (1u << pad, std::memory_order_relaxed);

    // Mientras se calcula suena la referencia, si ya es del sonido nuevo
    if (r == nullptr || r->version != version)
        if (const auto* ref = slots[(size_t) (pad * golpes + refG)].load (std::memory_order_acquire); ref != nullptr && (r == nullptr || ref->version == version))
            r = ref;

    return r;
}

void Percuspin::startHit (const Live& lv, const Event& ev, bool offline, double bpm)
{
    const auto& p = lv.pads[(size_t) ev.pad];
    const bool silent = p.mix.ll == 0 && p.mix.rr == 0 && p.mix.rl == 0 && p.mix.lr == 0;

    // Al exportar, un pad en silencio no se calcula (pero corta a los de su grupo igual)
    const Rendered* r = offline && silent ? nullptr : rendererFor (ev.pad, golpeFor (ev.vel, p.curva, ev.vari), offline, bpm);

    // El volumen, según el golpe que suene de verdad (puede ser otro mientras se calcula el suyo)
    startVoice (lv, r, ev.pad, r != nullptr ? gainFor (ev.vel, p.curva, p.rango, r->g) : 0.0f, ev.type != padHit, ev.vel);
}

void Percuspin::startVoice (const Live& lv, const Rendered* r, int pad, float gain, bool preview, float velocity)
{
    const auto& p = lv.pads[(size_t) pad];
    int free = -1;

    for (int i = 0; i < maxVoices; ++i)
    {
        auto& v = voices[(size_t) i];

        if (v.r == nullptr)
        {
            if (free < 0)
                free = i;

            continue;
        }

        // CORTAR: el golpe anterior del mismo pad. GRUPO: los de los demás pads de su grupo
        if (v.fadeLeft < 0 && (v.pad == pad ? p.cut : p.grp != 0 && lv.pads[(size_t) v.pad].grp == p.grp))
            v.fadeLeft = v.fadeTotal = juce::jmax (1, juce::roundToInt (sampleRate * 0.005));
    }

    if (r == nullptr || r->n <= 0)
        return;

    if (free < 0)
    {
        // Todas ocupadas: se sustituye la que antes acaba de apagarse o, si ninguna se apaga, la más antigua
        free = 0;

        for (int i = 1; i < maxVoices; ++i)
        {
            const auto& a = voices[(size_t) i];
            const auto& b = voices[(size_t) free];

            if (a.fadeLeft >= 0 ? (b.fadeLeft < 0 || a.fadeLeft < b.fadeLeft) : (b.fadeLeft < 0 && a.pos > b.pos))
                free = i;
        }
    }

    voices[(size_t) free] = { r, pad, 0, -1, 1, gain, preview };
    inUse[(size_t) free].store (r, std::memory_order_release);

    hitVelocity[(size_t) pad].store (velocity, std::memory_order_relaxed);
    hitSeconds[(size_t) pad].store (r->n / r->sr, std::memory_order_relaxed);
    hitCount[(size_t) pad].fetch_add (1, std::memory_order_release);
}

void Percuspin::fadeAllVoices()
{
    rollStep = -1;

    for (auto& v : voices)
        if (v.r != nullptr && v.fadeLeft < 0)
            v.fadeLeft = v.fadeTotal = juce::jmax (1, juce::roundToInt (sampleRate * 0.005));
}

void Percuspin::moveMix (const Live& lv, int num, bool snap)
{
    // Como en la página: cada pad va hacia su volumen y su panorama con una constante de 8 ms
    const float k = (float) (1.0 - std::exp (-1.0 / (0.008 * sampleRate)));

    for (size_t p = 0; p < (size_t) numPads; ++p)
    {
        const auto& to = lv.pads[p].mix;
        auto& m = mix[p];
        const float far = std::max ({ std::abs (m.ll - to.ll), std::abs (m.rl - to.rl), std::abs (m.lr - to.lr), std::abs (m.rr - to.rr) });
        mixMoving[p] = ! snap && far > 1.0e-5f;

        if (! mixMoving[p])
        {
            m = to;
            continue;
        }

        for (int i = 0; i < num; ++i)
        {
            m.ll += k * (to.ll - m.ll);
            m.rl += k * (to.rl - m.rl);
            m.lr += k * (to.lr - m.lr);
            m.rr += k * (to.rr - m.rr);
            mixRamp[(size_t) i][p] = m;
        }
    }
}

void Percuspin::renderVoices (float* L, float* R, int from, int to)
{
    for (int vi = 0; vi < maxVoices; ++vi)
    {
        auto& v = voices[(size_t) vi];

        if (v.r == nullptr)
            continue;

        float* dl = v.preview ? previewL : L;
        float* dr = v.preview ? previewR : R;
        const float* sl = v.r->L.data();
        const float* sr = v.r->R.data();
        const int n = v.r->n;
        const auto pad = (size_t) v.pad;
        const bool moving = mixMoving[pad];
        const Mix still = mix[pad];

        for (int i = from; i < to && v.pos < n; ++i, ++v.pos)
        {
            float g = v.gain;

            if (v.fadeLeft >= 0)
            {
                if (v.fadeLeft == 0)
                {
                    v.pos = n;
                    break;
                }

                g *= (float) v.fadeLeft / (float) v.fadeTotal;
                --v.fadeLeft;
            }

            const Mix& m = moving ? mixRamp[(size_t) i][pad] : still;
            const float a = g * sl[v.pos], b = g * sr[v.pos];
            dl[i] += m.ll * a + m.rl * b;
            dr[i] += m.lr * a + m.rr * b;
        }

        if (v.pos >= n)
        {
            v.r = nullptr;
            inUse[(size_t) vi].store (nullptr, std::memory_order_release);
        }
    }

    // El bombo y la caja de acompañamiento no pasan por la escucha de banda (como en la página)
    for (size_t k = 0; k < aux.size(); ++k)
    {
        auto& x = aux[k];

        if (x.r == nullptr)
            continue;

        for (int i = from; i < to && x.pos < x.r->n; ++i, ++x.pos)
        {
            L[i] += monitorVolume * x.gain * x.r->L[(size_t) x.pos];
            R[i] += monitorVolume * x.gain * x.r->R[(size_t) x.pos];
        }

        if (x.pos >= x.r->n)
        {
            x.r = nullptr;
            inUse[(size_t) maxVoices + k].store (nullptr, std::memory_order_release);
        }
    }
}

void Percuspin::addPreviewEvents (const Live& lv, int num, double beatSamples, Event* events, int& count)
{
    auto add = [&] (double pos, int type, int pad, float vel, int vari)
    {
        if (count < maxEvents)
            events[count++] = { juce::jlimit (0, num - 1, (int) pos), type, pad, vel, vari };
    };

    const double bar = beatSamples * 4.0;

    if (loopOn && bar > 64.0 && ! lv.bars.empty())
    {
        // Los ritmos han cambiado: se sigue por donde iba el compás
        if (loopSerial != lv.serial)
        {
            const auto& hits = lv.bars[loopBarNumber % lv.bars.size()];
            loopSerial = lv.serial;
            loopIndex = 0;

            while (loopIndex < hits.size() && hits[loopIndex].at < loopPos)
                ++loopIndex;
        }

        for (int guard = 0; guard < 64; ++guard)
        {
            const auto& hits = lv.bars[loopBarNumber % lv.bars.size()];

            for (; loopIndex < hits.size() && (hits[loopIndex].at - loopPos) * bar < num; ++loopIndex)
            {
                const auto& h = hits[loopIndex];
                add ((h.at - loopPos) * bar, previewHit, h.pad, h.force * loopVel, ++loopHits[(size_t) h.pad]);
            }

            for (; loopStep < 16 && (loopStep / 16.0 - loopPos) * bar < num; ++loopStep)
            {
                const double at = (loopStep / 16.0 - loopPos) * bar;
                if (loopKickOn && ((loopKick >> loopStep) & 1u) != 0)    add (at, accKick, 0, 1.0f, 0);
                if (loopSnareOn && ((loopSnare >> loopStep) & 1u) != 0)  add (at, accSnare, 0, 0.55f, 0);
            }

            if ((1.0 - loopPos) * bar >= num)
                break;

            loopPos -= 1.0;
            ++loopBarNumber;
            loopIndex = 0;
            loopStep = 0;
        }

        loopPos += num / bar;
    }

    if (rollStep >= 0 && beatSamples > 4.0)
    {
        // REDOBLE: ocho semicorcheas de flojo a fuerte, cada una con su variante
        for (; rollStep >= 0 && rollNext < num; rollNext += beatSamples / 4.0)
        {
            add (rollNext, previewHit, rollPad, rollVel[rollStep] / 127.0f, rollStep);
            rollStep = rollStep + 1 < 8 ? rollStep + 1 : -1;
        }

        rollNext -= num;
    }
}

void Percuspin::processChunk (const Live& lv, float* L, float* R, int num, const Event* events, int numEvents, bool offline, double bpm)
{
    std::fill (previewL, previewL + num, 0.0f);
    std::fill (previewR, previewR + num, 0.0f);
    moveMix (lv, num, snapMix.exchange (false) || offline);
    int done = 0;

    auto startAux = [this] (size_t k, int slot, float gain)
    {
        if (auto* r = slots[(size_t) slot].load (std::memory_order_acquire); r != nullptr && r->n > 0)
        {
            aux[k] = { r, 0, gain };
            inUse[(size_t) maxVoices + k].store (r, std::memory_order_release);
        }
    };

    for (int e = 0; e < numEvents; ++e)
    {
        const auto& ev = events[e];
        const int at = juce::jlimit (0, num, ev.pos);

        if (at > done)
        {
            renderVoices (L, R, done, at);
            done = at;
        }

        switch (ev.type)
        {
            case padHit:
            case previewHit:
                startHit (lv, ev, offline, bpm);
                break;

            case previewNote:
                if (auto* r = slots[(size_t) (noteSlot + ev.vari + 12)].load (std::memory_order_acquire); r != nullptr && r->pad == ev.pad)
                {
                    const auto& p = lv.pads[(size_t) ev.pad];
                    startVoice (lv, r, ev.pad, gainFor (ev.vel, p.curva, p.rango, r->g), true, ev.vel);
                }
                break;

            case accKick:   startAux (0, kickSlot, ev.vel);   break;
            case accSnare:  startAux (1, snareSlot, ev.vel);  break;

            case fadeAll:
            default:
                fadeAllVoices();
                break;
        }
    }

    if (done < num)
        renderVoices (L, R, done, num);

    // Escucha: solo la banda elegida y con su volumen
    for (int ch = 0; ch < 2; ++ch)
    {
        float* p = ch == 0 ? previewL : previewR;
        float* out = ch == 0 ? L : R;

        if (monitorBand != 0)
        {
            for (auto& f : monitorFilters)
            {
                double z1 = f.z1[ch], z2 = f.z2[ch];

                for (int i = 0; i < num; ++i)
                {
                    const double v = p[i], y = f.b0 * v + z1;
                    z1 = f.b1 * v - f.a1 * y + z2;
                    z2 = f.b2 * v - f.a2 * y;
                    p[i] = (float) y;
                }

                f.z1[ch] = z1;
                f.z2[ch] = z2;
            }
        }

        for (int i = 0; i < num; ++i)
            out[i] += monitorVolume * p[i];
    }
}

void Percuspin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0 || fc.destBuffer->getNumChannels() < 1)
        return;

    auto& dest = *fc.destBuffer;
    const int start = fc.bufferStartSample, total = fc.bufferNumSamples;

    for (int ch = 0; ch < dest.getNumChannels(); ++ch)
        dest.clear (ch, start, total);

    // El kit de este bloque, marcado para que nadie lo borre mientras tanto
    const Live* lv = live.load (std::memory_order_acquire);
    inUse[(size_t) maxVoices + 2].store (lv, std::memory_order_release);

    if (lv == nullptr)
        return;

    // OJO: en el hilo de audio, la secuencia interna (edit.tempoSequence.getBpmAt coge el cerrojo de la tarjeta)
    const auto& tempo = edit.tempoSequence.getInternalSequence();
    const auto t0 = fc.editTime.getStart();
    const double bpm = roundBpm (tempo.getBpmAt (t0));
    const bool offline = fc.isRendering, byPosition = fc.isPlaying || offline;   // la variante, según dónde cae la nota

    readCommands();

    if (panic.exchange (false))
        fadeAllVoices();

    float* L = dest.getWritePointer (0, start);
    float* R = dest.getNumChannels() > 1 ? dest.getWritePointer (1, start) : nullptr;
    float monoR[chunk];
    const auto* midi = fc.bufferForMidiMessages;

    for (int c0 = 0; c0 < total; c0 += chunk)
    {
        const int num = juce::jmin (chunk, total - c0);
        Event events[maxEvents];
        int numEvents = 0;

        auto add = [&] (int pos, int type, int pad, float vel, int vari = 0)
        {
            if (numEvents < maxEvents)
                events[numEvents++] = { pos, type, pad, vel, vari };
        };

        if (c0 == 0 && midi != nullptr && midi->isAllNotesOff)
            add (0, fadeAll, 0, 0);

        if (midi != nullptr)
        {
            for (auto& m : *midi)
            {
                // Como el 4OSC de Tracktion: si el tiempo redondea al final del bloque, se queda en la última muestra
                const int pos = juce::jlimit (start, start + total - 1, juce::roundToInt (m.getTimeStamp() * sampleRate)) - start - c0;

                if (pos < 0 || pos >= num)
                    continue;

                if (m.isNoteOn())
                {
                    // La nota toca todos los pads que la tengan
                    for (int p = 0; p < numPads; ++p)
                    {
                        if (lv->pads[(size_t) p].note != m.getNoteNumber())
                            continue;

                        const int vari = byPosition ? kick::Kickopotamus::variantAt (tempo.toBeats (t0 + te::TimeDuration::fromSeconds ((c0 + pos) / sampleRate)).inBeats())
                                                    : (roundRobin[(size_t) p] = (roundRobin[(size_t) p] + 1) & (numVariants - 1));
                        add (pos, padHit, p, m.getFloatVelocity(), vari);
                    }
                }
                else if (m.isAllNotesOff() || m.isAllSoundOff())
                    add (pos, fadeAll, 0, 0);
            }
        }

        // La escucha, nunca al exportar: no va en el archivo
        if (! offline)
        {
            if (c0 == 0)
            {
                for (auto& p : pending)
                {
                    if (p.wait < 0)
                        continue;

                    if (readyFor (p.c) != nullptr || (p.wait -= total) < 0)
                    {
                        if (p.c.type == cmdHit)
                            add (0, previewHit, p.c.pad, p.c.vel);
                        else if (readyFor (p.c) != nullptr)
                            add (0, previewNote, p.c.pad, p.c.vel, p.c.tr);

                        p.wait = -1;
                    }
                }
            }

            addPreviewEvents (*lv, num, sampleRate * 60.0 / bpm, events, numEvents);
        }

        // En orden y, a la vez, por pads: así un corte entre dos golpes simultáneos no depende de cómo lleguen
        auto before = [] (const Event& a, const Event& b)
        {
            return a.pos != b.pos ? a.pos < b.pos : a.type == b.type && a.type <= previewHit && a.pad < b.pad;
        };

        for (int i = 1; i < numEvents; ++i)
            for (int j = i; j > 0 && before (events[j], events[j - 1]); --j)
                std::swap (events[j], events[j - 1]);

        float* l = L + c0;
        float* r = R != nullptr ? R + c0 : monoR;

        if (R == nullptr)
            std::fill (monoR, monoR + num, 0.0f);

        double evBpm = bpm;

        if (offline && numEvents > 0)
            evBpm = roundBpm (tempo.getBpmAt (t0 + te::TimeDuration::fromSeconds ((c0 + events[0].pos) / sampleRate)));

        processChunk (*lv, l, r, num, events, numEvents, offline, evBpm);

        if (R == nullptr)
            for (int i = 0; i < num; ++i)
                l[i] = 0.5f * (l[i] + monoR[i]);
    }
}
}
