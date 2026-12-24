#include "Kickopotamus.h"
#include "KickSamples.h"
#include "BinaryData.h"

namespace valley::kick
{
namespace
{
    const juce::Identifier kickId ("kick"), presetId ("preset"), notesId ("notes");

    constexpr int hatTr = 100, accTr = 101;   // el charles y el bombo de la previsualización van en sus propias ranuras
    constexpr int maxEvents = 128;            // por trozo de 1024 muestras
    const int rollVel[8] = { 24, 38, 52, 66, 80, 94, 110, 127 };   // REDOBLE de Suricaja, de flojo a fuerte

    double roundBpm (double bpm)              { return std::round (juce::jlimit (20.0, 999.0, bpm) * 1000.0) / 1000.0; }
    juce::String utf8 (const std::string& s)  { return juce::String::fromUTF8 (s.data(), (int) s.size()); }

    /** El bombo de acompañamiento de la escucha de Suricaja (Player.mkKick): un TONO grave con un clic de BAQUETA. */
    Kick accompanimentKick()
    {
        Kick K;
        K.bpm = 120; K.key = 33; K.len = 0;
        Part g, c;
        g.type = "golpe"; g.id = 1;
        g.p.num = { { "pA", 34 }, { "pT", 32 }, { "aD", 280 }, { "aC", 1.5 }, { "forma", 0.2 } };
        c.type = "baqueta"; c.id = 2; c.vol = -14;
        c.p.num = { { "tipo", 0 }, { "freq", 4200 }, { "dec", 4 }, { "ruido", 0.25 }, { "nDec", 3 } };
        K.parts = { g, c };
        return K;
    }
}

constexpr double Kickopotamus::levels[];

//==============================================================================
const PresetLibrary& PresetLibrary::get (Family family)
{
    auto load = [] (const void* data, int size, const char* firstStyle)
    {
        PresetLibrary l;
        l.firstStyle = firstStyle;
        juce::MemoryInputStream raw (data, (size_t) size, false);
        juce::GZIPDecompressorInputStream gz (&raw, false, juce::GZIPDecompressorInputStream::gzipFormat);
        juce::MemoryBlock mb;
        gz.readIntoMemoryBlock (mb);

        json::Value root;

        if (! json::parse (std::string ((const char*) mb.getData(), mb.getSize()), root) || ! root.isObject())
            return l;

        if (auto* st = root.get ("styles"); st != nullptr && st->isArray())
            for (auto& s : st->arr)
                l.styles.push_back ({ utf8 (s.stringOr ("id", "")), utf8 (s.stringOr ("name", "")) });

        if (auto* ps = root.get ("presets"); ps != nullptr && ps->isArray())
        {
            for (auto& p : ps->arr)
            {
                json::Value k;

                if (p.isString() && json::parse (p.str, k) && k.isObject())
                    l.presets.push_back ({ utf8 (k.stringOr ("name", "")), utf8 (k.stringOr ("style", "")), utf8 (p.str) });
            }
        }

        return l;
    };

    if (family == Family::caja)
    {
        static const PresetLibrary caja = load (BinaryData::CajaPresets_json_gz, BinaryData::CajaPresets_json_gzSize, "dnb");
        return caja;
    }

    static const PresetLibrary bombo = load (BinaryData::KickPresets_json_gz, BinaryData::KickPresets_json_gzSize, "rumble");
    return bombo;
}

juce::String PresetLibrary::styleName (const juce::String& id) const
{
    for (auto& s : styles)
        if (s.id == id)
            return s.name;

    return id == "libre" ? juce::String ("LIBRE") : id.toUpperCase();
}

int PresetLibrary::defaultIndex() const
{
    for (size_t i = 0; i < presets.size(); ++i)
        if (presets[i].style == firstStyle)
            return (int) i;

    return presets.empty() ? -1 : 0;
}

//==============================================================================
class Kickopotamus::RenderThread  : public juce::Thread
{
public:
    explicit RenderThread (Kickopotamus& k)  : juce::Thread ("Kickopotamus"), owner (k) {}
    ~RenderThread() override                 { stopThread (20000); }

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
                owner.publish (std::move (r));

            owner.jobDone (slot);
        }
    }

private:
    Kickopotamus& owner;
};

//==============================================================================
Kickopotamus::Kickopotamus (te::PluginCreationInfo info, Family f)
    : te::Plugin (info),
      family (f),
      golpes (f == Family::caja ? numLevels * numVariants : 1),
      refG (f == Family::caja ? (numLevels - 1) * numVariants : 0),
      numSlots (25 * golpes + 2), hatSlot (25 * golpes), accSlot (25 * golpes + 1),
      voicesUsed (f == Family::caja ? maxVoices : 4)
{
    slots.reset (new std::atomic<Rendered*>[(size_t) numSlots]);
    busy.assign ((size_t) numSlots, 0);

    for (int s = 0; s < numSlots; ++s)  slots[(size_t) s].store (nullptr);
    for (auto& u : inUse)  u.store (nullptr);

    // Nuevo: el bombo (o la caja) con el que arranca la página la primera vez
    if (state.getProperty (kickId).toString().isEmpty())
    {
        const auto& lib = presets();
        const int i = lib.defaultIndex();

        if (i >= 0)
        {
            state.setProperty (kickId, lib.presets[(size_t) i].json, nullptr);
            state.setProperty (presetId, i, nullptr);
        }
    }

    follow.store ((bool) state.getProperty (notesId, false));
    parseCurrentKick();
    startTimerHz (20);
}

Kickopotamus::~Kickopotamus()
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

    for (int s = 0; s < numSlots; ++s)
        delete slots[(size_t) s].exchange (nullptr);

    deleteRetired (true);
}

void registerKickopotamus (te::Engine& e)
{
    e.getPluginManager().createBuiltInType<Kickopotamus>();
    e.getPluginManager().createBuiltInType<Suricaja>();
}

juce::String Kickopotamus::getPluginType()   { return isCaja() ? Suricaja::xmlTypeName : xmlTypeName; }

int Kickopotamus::trOfSlot (int s) const
{
    if (s == hatSlot) return hatTr;
    if (s == accSlot) return accTr;
    return s / golpes - 12;
}

//==============================================================================
juce::String Kickopotamus::getKickJson() const     { return state.getProperty (kickId).toString(); }
int Kickopotamus::getPresetIndex() const           { return (int) state.getProperty (presetId, -1); }
bool Kickopotamus::followsNotes() const            { return follow.load(); }

juce::String Kickopotamus::getKickName() const
{
    std::lock_guard<std::mutex> l (desiredLock);
    return desired.kick != nullptr ? utf8 (desired.kick->name) : juce::String();
}

juce::String Kickopotamus::getStyleId() const
{
    std::lock_guard<std::mutex> l (desiredLock);
    return desired.kick != nullptr ? utf8 (desired.kick->style) : juce::String();
}

double Kickopotamus::getLengthBeats() const
{
    std::lock_guard<std::mutex> l (desiredLock);
    return desired.kick != nullptr ? desired.kick->len : 1.0;
}

double Kickopotamus::getBpm() const
{
    std::lock_guard<std::mutex> l (desiredLock);
    return desired.bpm;
}

bool Kickopotamus::setKickJson (const juce::String& text, int preset, bool undoable)
{
    Kick test;

    if (! parseKick (text.toStdString(), test))
        return false;

    auto* um = undoable ? getUndoManager() : nullptr;

    if (state.getProperty (kickId).toString() != text)
        state.setProperty (kickId, text, um);

    if ((int) state.getProperty (presetId, -1) != preset)
        state.setProperty (presetId, preset, um);

    parseCurrentKick();
    return true;
}

void Kickopotamus::loadPreset (int index)
{
    const auto& lib = presets();

    if (index >= 0 && index < (int) lib.presets.size())
        setKickJson (lib.presets[(size_t) index].json, index, true);
}

void Kickopotamus::setFollowNotes (bool on)
{
    state.setProperty (notesId, on, getUndoManager());
}

void Kickopotamus::setCutNotes (bool on)
{
    // CORTAR va dentro de la caja (su «cut», como en Suricaja). Se cambia en el texto, sin tocar ni un decimal del resto
    auto text = getKickJson();
    const juce::String from = on ? "\"cut\":false" : "\"cut\":true", to = on ? "\"cut\":true" : "\"cut\":false";

    if (text.contains (from))
        text = text.replace (from, to);
    else if (! text.contains (to) && text.trimEnd().endsWithChar ('}'))
        text = text.trimEnd().dropLastCharacters (1) + "," + to + "}";
    else
        return;

    setKickJson (text, getPresetIndex(), true);
}

std::pair<int, float> Kickopotamus::hitFor (float velocity, int variant) const
{
    // El timbre, del nivel más cercano; el volumen, exacto: RANGO·(nivel − nivel calculado) dB
    const double L = velLevel (velocity, toqueCurva.load (std::memory_order_relaxed));
    int li = 0;

    for (int i = 1; i < numLevels; ++i)
        if (std::abs (levels[i] - L) < std::abs (levels[li] - L))
            li = i;

    const float gain = (float) db2g (toqueRango.load (std::memory_order_relaxed) * (L - levels[li]));
    return { li * numVariants + (variant & (numVariants - 1)), gain };
}

int Kickopotamus::variantAt (double beats)
{
    // La semicorchea donde cae la nota, revuelta: dos golpes seguidos casi nunca repiten variante
    auto x = (uint32_t) (int64_t) std::floor (beats * 4.0 + 0.5);
    x ^= x >> 16; x *= 0x85ebca6bu; x ^= x >> 13; x *= 0xc2b2ae35u; x ^= x >> 16;
    return (int) (x & 3u);
}

size_t Kickopotamus::getMemoryUsage() const
{
    size_t bytes = 0;

    for (int s = 0; s < numSlots; ++s)
        if (auto* r = slots[(size_t) s].load())
            bytes += (r->L.capacity() + r->R.capacity()) * sizeof (float);

    return bytes;
}

int Kickopotamus::transpositionFor (int midiNote) const
{
    if (! follow.load (std::memory_order_relaxed))
        return 0;

    // La nota del bombo (en cualquier octava) suena tal cual; las demás, a la octava más cercana
    const int d = midiNote - keyNote.load (std::memory_order_relaxed);
    const int m = ((d % 12) + 12) % 12;
    return m > 6 ? m - 12 : m;
}

void Kickopotamus::restorePluginStateFromValueTree (const juce::ValueTree& v)
{
    for (auto& id : { kickId, presetId, notesId })
        if (v.hasProperty (id))
            state.setProperty (id, v.getProperty (id), getUndoManager());
}

void Kickopotamus::valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& id)
{
    if (v == state)
    {
        if (id == kickId)
        {
            parseCurrentKick();
        }
        else if (id == notesId)
        {
            follow.store ((bool) state.getProperty (notesId, false));
            ++revision;
        }
        else if (id == presetId)
        {
            ++revision;
        }
    }

    te::Plugin::valueTreePropertyChanged (v, id);
}

void Kickopotamus::parseCurrentKick()
{
    const auto text = state.getProperty (kickId).toString();

    if (text == parsedText)
        return;

    auto k = std::make_shared<Kick>();

    if (! parseKick (text.toStdString(), *k))
        return;   // se queda el anterior

    auto samples = findSamples (*k);

    parsedText = text;
    keyNote.store ((int) std::lround (k->key));
    toqueRango.store (k->rango);
    toqueCurva.store (k->curva);
    cutOn.store (isCaja() && k->cut);

    {
        std::lock_guard<std::mutex> l (desiredLock);
        desired.kick = std::move (k);
        desired.samples = std::move (samples);
        desired.version = ++versionCounter;
        kickVersion.store (desired.version);
    }

    ++revision;
    wakeRenderer();
}

//==============================================================================
// Capas MUESTRA
juce::File Kickopotamus::getSamplesFolder() const
{
    return edit.editFileRetriever ? SampleStore::projectSamples (edit.editFileRetriever()) : juce::File();
}

std::shared_ptr<const SampleMap> Kickopotamus::findSamples (const Kick& k)
{
    auto found = std::make_shared<SampleMap>();
    auto& store = SampleStore::get();
    samplesMissing = false;
    samplesRevision = store.getRevision();

    for (auto& p : k.parts)
    {
        if (p.type != "muestra" || p.smpId.empty() || found->count (p.smpId) != 0)
            continue;

        if (auto s = store.load (utf8 (p.smpId), getSamplesFolder()))
            (*found)[p.smpId] = std::move (s);
        else
            samplesMissing = true;
    }

    return found;
}

void Kickopotamus::retrySamples()
{
    // El audio puede llegar después que el bombo (lo manda la ventana a trozos) o aparecer en la carpeta
    if (! samplesMissing || (SampleStore::get().getRevision() == samplesRevision && --samplesCountdown > 0))
        return;

    samplesCountdown = 60;
    std::shared_ptr<const Kick> k;
    size_t had = 0;

    {
        std::lock_guard<std::mutex> l (desiredLock);
        k = desired.kick;
        had = desired.samples != nullptr ? desired.samples->size() : 0;
    }

    if (k == nullptr)
        return;

    auto samples = findSamples (*k);

    if (samples->size() == had)
        return;

    {
        std::lock_guard<std::mutex> l (desiredLock);
        desired.samples = std::move (samples);
        desired.version = ++versionCounter;
        kickVersion.store (desired.version);
    }

    ++revision;
    wakeRenderer();
}

juce::StringArray Kickopotamus::getSampleIds() const
{
    std::lock_guard<std::mutex> l (desiredLock);
    juce::StringArray ids;

    if (desired.kick != nullptr)
        for (auto& p : desired.kick->parts)
            if (p.type == "muestra" && ! p.smpId.empty())
                ids.addIfNotAlreadyThere (utf8 (p.smpId));

    return ids;
}

bool Kickopotamus::addSampleLayer (const AudioPiece& piece, juce::String& error)
{
    if (piece.isEmpty())
    {
        error = txt ("No se ha podido leer ese audio.");
        return false;
    }

    {
        std::lock_guard<std::mutex> l (desiredLock);

        if (desired.kick != nullptr && (int) desired.kick->parts.size() >= maxLayers)
        {
            error = getName() + txt (" ya tiene ") + juce::String (maxLayers) + txt (" capas, que es el máximo. Quita una para añadir este audio.");
            return false;
        }
    }

    const auto id = piece.makeId();
    const auto json = withSampleLayer (getKickJson(), id, piece.name.toUpperCase().substring (0, 28), isCaja());

    if (json.isEmpty())
    {
        error = txt ("No se ha podido añadir el audio.");
        return false;
    }

    if (! SampleStore::get().add (id, piece.left, piece.right, piece.sampleRate))
        juce::Logger::writeToLog (getName() + txt (": la muestra no se ha podido guardar en ") + SampleStore::get().getFolder().getFullPathName());

    if (auto* um = getUndoManager())
        um->beginNewTransaction (txt ("Añadir audio a ") + getName());

    return setKickJson (json, -1, true);
}

void Kickopotamus::saveSamplesWith (te::Edit& e, const juce::File& project)
{
    juce::StringArray ids;

    for (auto* p : te::getAllPlugins (e, false))
        if (auto* k = dynamic_cast<Kickopotamus*> (p))
            ids.mergeArray (k->getSampleIds());

    if (! ids.isEmpty())
        if (const int failed = SampleStore::get().copyTo (SampleStore::projectSamples (project), ids); failed > 0)
            juce::Logger::writeToLog (juce::String (failed) + txt (" muestras no se han podido copiar con el proyecto"));
}

//==============================================================================
// Cálculo en segundo plano
bool Kickopotamus::isStale (const Rendered* r, const Desired& d, int slot) const
{
    if (r == nullptr || r->sr != d.sr)
        return true;

    if (slot == hatSlot || slot == accSlot)
        return false;   // el charles y el bombo de acompañamiento solo dependen de la frecuencia de muestreo

    return r->version != d.version || std::abs (r->bpm - d.bpm) > 1.0e-6;
}

bool Kickopotamus::nextJob (int& slot, Desired& d)
{
    std::lock_guard<std::mutex> l (desiredLock);

    if (desired.kick == nullptr || desired.sr <= 0 || desired.bpm <= 0)
        return false;

    // Primero el golpe tal cual, después el charles (y el bombo de acompañamiento) y luego las notas, la última tocada
    // primero. En Suricaja, de cada nota primero el golpe de referencia: de él salen las ganancias de los demás
    int best = -1;
    uint64_t bestPriority = 0;

    for (int s = 0; s < numSlots; ++s)
    {
        const int bit = bitOfSlot (s);

        if ((desired.wanted & (1u << bit)) == 0 || busy[(size_t) s] != 0 || ! isStale (slots[(size_t) s].load(), desired, s))
            continue;

        const int g = s < hatSlot ? s % golpes : refG;   // el charles y el bombo de acompañamiento no tienen referencia

        if (g != refG)
        {
            const int ref = s - g + refG;

            if (busy[(size_t) ref] != 0 || isStale (slots[(size_t) ref].load(), desired, ref))
                continue;   // primero la referencia
        }

        const uint64_t noteP = bit == 12 ? 0xffffffffu : s == hatSlot ? 0xfffffffeu : s == accSlot ? 0xfffffffdu : lastPlayed[(size_t) bit];
        const uint64_t priority = (noteP << 8) | (uint64_t) (g == refG ? 255 : 200 - g);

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

void Kickopotamus::jobDone (int slot)
{
    {
        std::lock_guard<std::mutex> l (desiredLock);
        busy[(size_t) slot] = 0;
    }

    // Al acabar una referencia, los demás golpes de esa nota ya se pueden calcular
    for (auto& t : renderThreads)
        t->notify();
}

std::unique_ptr<Rendered> Kickopotamus::renderOne (int slot, const Desired& d) const
{
    const int tr = trOfSlot (slot);
    auto r = std::make_unique<Rendered>();
    r->tr = tr;
    r->slot = slot;
    r->g = slot < hatSlot ? slot % golpes : refG;
    r->sr = d.sr;
    r->bpm = d.bpm;
    r->version = d.version;

    try
    {
        if (tr == hatTr)
        {
            // El charles del contratiempo de Bombo (Player.mkHat)
            const int n = (int) iround (d.sr * 0.06);
            F32 x = noise (n, 7, 0);
            highpass (x, d.sr, 7000, 0.8, 24);

            for (int i = 0; i < n; ++i)
                x[(size_t) i] = (float) ((double) x[(size_t) i] * std::pow (1.0 - (double) i / n, 3) * 0.5);

            r->R = x;
            r->L = std::move (x);
            r->n = n;
            return r;
        }

        if (tr == accTr)
        {
            RenderOptions o;
            o.sr = d.sr;
            auto res = renderKick (accompanimentKick(), o);
            gain (res.outL, 0.6);
            gain (res.outR, 0.6);
            r->n = juce::jmax (0, juce::jmin (res.n, (int) res.outL.size(), (int) res.outR.size()));
            r->L = std::move (res.outL);
            r->R = std::move (res.outR);
            return r;
        }

        if (d.kick == nullptr)
            return {};

        Kick k = *d.kick;
        k.bpm = d.bpm;   // el tempo del proyecto, no el del preset

        RenderOptions o;
        o.sr = d.sr;
        o.tr = tr;
        o.samples = d.samples.get();

        if (r->g != refG)
        {
            // Suricaja: un golpe flojo o una variante, con las ganancias del golpe de referencia
            const Rendered* ref = slots[(size_t) (slot - r->g + refG)].load();

            if (isStale (ref, d, slot - r->g + refG))
                return {};

            o.lvl = levels[r->g / numVariants];
            o.vari = r->g % numVariants;
            o.hasRef = true;
            o.refGIn = ref->refGIn; o.refAg = ref->refAg; o.refL = ref->refL;
        }

        auto res = renderKick (k, o);
        r->refGIn = res.refGIn; r->refAg = res.refAg; r->refL = res.refL;

        r->n = juce::jmax (0, juce::jmin (res.n, (int) res.outL.size(), (int) res.outR.size()));
        r->L = std::move (res.outL);
        r->R = std::move (res.outR);
        r->lenBeats = k.len;
        r->fadeSamples = juce::jmax (1, (int) std::lround (k.outFade * 0.001 * d.sr));
    }
    catch (...)
    {
        return {};
    }

    return r;
}

void Kickopotamus::publish (std::unique_ptr<Rendered> r)
{
    auto& slot = slots[(size_t) r->slot];
    Rendered* fresh = r.release();
    Rendered* current = slot.load();

    do
    {
        // Ya hay uno de un bombo más nuevo (p. ej. calculado al exportar): este sobra
        if (current != nullptr && current->version > fresh->version)
        {
            delete fresh;
            return;
        }
    }
    while (! slot.compare_exchange_weak (current, fresh));

    if (current != nullptr)
    {
        std::lock_guard<std::mutex> l (retiredLock);
        retired.push_back ({ current, juce::Time::getMillisecondCounterHiRes() });
    }
}

const Rendered* Kickopotamus::renderNow (int slot, double bpm)
{
    Desired d;

    {
        std::lock_guard<std::mutex> l (desiredLock);
        d = desired;
    }

    d.bpm = bpm;
    d.sr = sampleRate;

    // Suricaja: antes, su golpe de referencia
    if (const int g = slot < hatSlot ? slot % golpes : refG; g != refG)
        if (const int ref = slot - g + refG; isStale (slots[(size_t) ref].load(), d, ref))
            renderNow (ref, bpm);

    if (auto r = renderOne (slot, d))
        publish (std::move (r));

    return slots[(size_t) slot].load();
}

void Kickopotamus::deleteRetired (bool all)
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    std::vector<Rendered*> gone;

    {
        std::lock_guard<std::mutex> l (retiredLock);

        for (auto it = retired.begin(); it != retired.end();)
        {
            bool keep = false;

            if (! all)
            {
                // El audio puede estar tocándolo: se espera a que lo suelte (y un margen, por si acaba de cogerlo)
                keep = now - it->time < 1500.0;

                for (auto& u : inUse)
                    keep = keep || u.load() == it->r;
            }

            if (keep)
            {
                ++it;
            }
            else
            {
                gone.push_back (it->r);
                it = retired.erase (it);
            }
        }
    }

    for (auto* r : gone)
        delete r;
}

void Kickopotamus::wakeRenderer()
{
    if (renderThreads.empty())
    {
        // Suricaja calcula 20 golpes por nota: varios hilos (sin quitarle al audio los núcleos que necesita)
        const int n = isCaja() ? juce::jlimit (1, 4, juce::SystemStats::getNumCpus() / 4) : 1;

        // La lista se llena entera antes de arrancar ninguno: los hilos la recorren para avisarse
        for (int i = 0; i < n; ++i)
            renderThreads.push_back (std::make_unique<RenderThread> (*this));

        for (auto& t : renderThreads)
            t->startThread (juce::Thread::Priority::normal);
    }

    for (auto& t : renderThreads)
        t->notify();
}

bool Kickopotamus::isCalculating() const
{
    std::lock_guard<std::mutex> l (desiredLock);

    if (desired.kick == nullptr || desired.sr <= 0 || desired.bpm <= 0)
        return false;

    for (int s = 0; s < numSlots; ++s)
        if ((desired.wanted & (1u << bitOfSlot (s))) != 0 && isStale (slots[(size_t) s].load(), desired, s))
            return true;

    return false;
}

bool Kickopotamus::waitUntilReady (int timeoutMs)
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

uint32_t Kickopotamus::scanClipNotes() const
{
    uint32_t mask = 0;

    if (auto* t = dynamic_cast<te::AudioTrack*> (getOwnerTrack()))
        for (auto* c : t->getClips())
            if (auto* mc = dynamic_cast<te::MidiClip*> (c))
                for (auto* n : mc->getSequence().getNotes())
                    mask |= 1u << (transpositionFor (n->getNoteNumber()) + 12);

    return mask;
}

void Kickopotamus::timerCallback()
{
    deleteRetired (false);
    retrySamples();

    // Se calcula con el tempo del proyecto donde está el cursor y a la frecuencia de la tarjeta
    double bpm = 0.0;

    bpm = roundBpm (edit.tempoSequence.getBpmAt (edit.getTransport().getPosition()));

    uint32_t wanted = (1u << 12) | (1u << hatBit) | (isCaja() ? 1u << accBit : 0u);
    const uint32_t played = playedMask.exchange (0);

    if (follow.load())
    {
        if (--clipScanCountdown <= 0)
        {
            clipNotesMask = scanClipNotes();
            clipScanCountdown = 20;
        }

        wanted |= clipNotesMask;
    }
    else
    {
        clipScanCountdown = 0;
    }

    bool changed = false;

    {
        std::lock_guard<std::mutex> l (desiredLock);

        if (played != 0)
        {
            ++playSerial;

            for (int s = 0; s < 25; ++s)
                if ((played & (1u << s)) != 0)
                    lastPlayed[(size_t) s] = playSerial;
        }

        // Las notas tocadas hace poco también se tienen preparadas
        if (follow.load())
            for (int s = 0; s < 25; ++s)
                if (lastPlayed[(size_t) s] != 0)
                    wanted |= 1u << s;

        // Hasta que el motor no lo prepara no se sabe a qué frecuencia va a sonar
        const double sr = baseClassNeedsInitialising() ? 0.0 : sampleRate;

        if (desired.bpm != bpm || desired.sr != sr || desired.wanted != wanted)
        {
            if (desired.bpm != bpm)
                ++revision;   // la interfaz enseña el tempo

            desired.bpm = bpm;
            desired.sr = sr;
            desired.wanted = wanted;
            changed = true;
        }
    }

    if (changed || (renderThreads.empty() && desired.kick != nullptr))
        wakeRenderer();
    else if (! renderThreads.empty() && isCalculating())
        for (auto& t : renderThreads)
            t->notify();
}

double Kickopotamus::getTailLength() const
{
    if (auto* r = slots[(size_t) slotIndex (0, refG)].load(); r != nullptr && r->sr > 0)
        return r->n / r->sr;

    return 1.0;
}

std::vector<float> Kickopotamus::getOverview (int points) const
{
    std::vector<float> out ((size_t) juce::jmax (0, points), 0.0f);
    auto* r = slots[(size_t) slotIndex (0, refG)].load();

    if (r == nullptr || r->n <= 0 || points <= 0)
        return out;

    for (int p = 0; p < points; ++p)
    {
        const int a = (int) ((int64_t) p * r->n / points), b = juce::jmax (a + 1, (int) ((int64_t) (p + 1) * r->n / points));
        float m = 0.0f;

        for (int i = a; i < b && i < r->n; ++i)
            m = std::max ({ m, std::abs (r->L[(size_t) i]), std::abs (r->R[(size_t) i]) });

        out[(size_t) p] = m;
    }

    return out;
}

Kickopotamus::HitInfo Kickopotamus::getLastHit() const
{
    return { hitCount.load(), hitVelocity.load(), hitTr.load(), hitSeconds.load() };
}

//==============================================================================
// Previsualización
void Kickopotamus::pushCommand (const Command& c)
{
    std::lock_guard<std::mutex> l (commandWriteLock);
    int s1, n1, s2, n2;
    commandFifo.prepareToWrite (1, s1, n1, s2, n2);

    if (n1 > 0)
        commands[(size_t) s1] = c;
    else if (n2 > 0)
        commands[(size_t) s2] = c;

    commandFifo.finishedWrite (n1 + n2);
}

void Kickopotamus::auditionHit (int tr, float velocity)
{
    tr = juce::jlimit (-12, 12, tr);
    playedMask.fetch_or (1u << (tr + 12));
    timerCallback();   // que se ponga a calcular esa nota ya

    Command c;
    c.type = cmdHit;
    c.tr = tr;
    c.vel = juce::jlimit (0.0f, 1.0f, velocity);
    c.version = kickVersion.load();
    pushCommand (c);
}

void Kickopotamus::setPreviewPattern (bool on, uint32_t snareSteps, uint32_t kickSteps, bool kick, bool withHat, float velocity)
{
    previewLoopUi.store (on);
    Command c;
    c.type = cmdPattern;
    c.a = on ? 1.0f : 0.0f;
    c.b = withHat ? 1.0f : 0.0f;
    c.snare = snareSteps;
    c.kick = kickSteps;
    c.kickOn = kick;
    c.vel = juce::jlimit (0.0f, 1.0f, velocity);
    pushCommand (c);
}

void Kickopotamus::auditionRoll()
{
    Command c;
    c.type = cmdRoll;
    pushCommand (c);
}

void Kickopotamus::setPreviewLoop (bool on, bool withHat)
{
    previewLoopUi.store (on);
    Command c;
    c.type = cmdLoop;
    c.a = on ? 1.0f : 0.0f;
    c.b = withHat ? 1.0f : 0.0f;
    pushCommand (c);
}

void Kickopotamus::setPreviewMonitor (int band, float volume)
{
    Command c;
    c.type = cmdMonitor;
    c.tr = juce::jlimit (0, 3, band);
    c.a = juce::jlimit (0.0f, 2.0f, volume);
    pushCommand (c);
}

void Kickopotamus::setMonitorFilters (int band)
{
    // Como la escucha de banda de Bombo (dos biquads de WebAudio; su Q va en dB)
    const double q = std::pow (10.0, 0.707 / 20.0);
    Bq c[2] = { bq::lp (sampleRate, 110, q), bq::lp (sampleRate, 110, q) };

    if (band == 2)  { c[0] = bq::hp (sampleRate, 110, q); c[1] = bq::lp (sampleRate, 900, q); }
    if (band == 3)  { c[0] = bq::hp (sampleRate, 110, q); c[1] = bq::hp (sampleRate, 110, q); }

    for (int i = 0; i < 2; ++i)
    {
        auto& f = monitorFilters[(size_t) i];
        f.b0 = c[i].b0; f.b1 = c[i].b1; f.b2 = c[i].b2; f.a1 = c[i].a1; f.a2 = c[i].a2;
        f.z1[0] = f.z1[1] = f.z2[0] = f.z2[1] = 0.0;
    }
}

//==============================================================================
// Hilo de audio
void Kickopotamus::initialise (const te::PluginInitialisationInfo&)
{
    panic.store (true);
}

void Kickopotamus::reset()      { panic.store (true); }
void Kickopotamus::midiPanic()  { panic.store (true); }

const Rendered* Kickopotamus::rendererFor (int tr, int g, bool offline, double bpm)
{
    const int s = slotIndex (tr, g);
    const Rendered* r = slots[(size_t) s].load (std::memory_order_acquire);

    if (offline)
    {
        // Exportar o congelar: el golpe exacto, aunque haya que calcularlo aquí (no es tiempo real)
        if (r == nullptr || r->version != kickVersion.load() || std::abs (r->bpm - bpm) > 1.0e-6 || r->sr != sampleRate)
            r = renderNow (s, bpm);

        return r;
    }

    playedMask.fetch_or (1u << (juce::jlimit (-12, 12, tr) + 12), std::memory_order_relaxed);

    // Mientras se calcula, suena lo más parecido: la referencia de esa nota, el mismo golpe sin transponer o su referencia
    if (r == nullptr && g != refG) r = slots[(size_t) slotIndex (tr, refG)].load (std::memory_order_acquire);
    if (r == nullptr && tr != 0)   r = slots[(size_t) slotIndex (0, g)].load (std::memory_order_acquire);
    if (r == nullptr && tr != 0)   r = slots[(size_t) slotIndex (0, refG)].load (std::memory_order_acquire);

    return r;
}

void Kickopotamus::startHit (int tr, float velocity, int variant, bool preview, bool offline, double bpm)
{
    if (! isCaja())
    {
        startVoice (rendererFor (tr, 0, offline, bpm), preview ? 1.0f : velocity, preview, tr, velocity);
        return;
    }

    auto [g, gain] = hitFor (velocity, variant);
    const Rendered* r = rendererFor (tr, g, offline, bpm);

    // Si suena otro golpe mientras se calcula el suyo, el volumen se corrige con el nivel de ese golpe
    if (r != nullptr && r->g != g)
        gain = (float) db2g (toqueRango.load (std::memory_order_relaxed)
                             * (velLevel (velocity, toqueCurva.load (std::memory_order_relaxed)) - levels[r->g / numVariants]));

    startVoice (r, gain, preview, tr, velocity);
}

void Kickopotamus::startVoice (const Rendered* r, float gain, bool preview, int tr, float velocity)
{
    if (r == nullptr || r->n <= 0)
        return;

    // La nota nueva corta las que suenan con el fundido final (siempre en Bombo; en Suricaja, con CORTAR)
    const bool cut = ! isCaja() || cutOn.load (std::memory_order_relaxed);
    int free = -1;

    for (int i = 0; i < voicesUsed; ++i)
    {
        auto& v = voices[(size_t) i];

        if (v.r == nullptr)
        {
            if (free < 0)
                free = i;

            continue;
        }

        if (cut && v.fadeLeft < 0)
        {
            v.fadeTotal = juce::jmax (1, r->fadeSamples);
            v.fadeLeft = v.fadeTotal;
        }
    }

    if (free < 0)
    {
        // Redoble rapidísimo: se sustituye la que antes acaba de apagarse o, si ninguna se apaga, la más antigua
        free = 0;

        for (int i = 1; i < voicesUsed; ++i)
        {
            const auto& a = voices[(size_t) i];
            const auto& b = voices[(size_t) free];

            if (a.fadeLeft >= 0 ? (b.fadeLeft < 0 || a.fadeLeft < b.fadeLeft) : (b.fadeLeft < 0 && a.pos > b.pos))
                free = i;
        }
    }

    auto& v = voices[(size_t) free];
    v.r = r;
    v.pos = 0;
    v.fadeLeft = -1;
    v.fadeTotal = 1;
    v.gain = gain;
    v.preview = preview;
    inUse[(size_t) free].store (r, std::memory_order_release);

    hitVelocity.store (velocity, std::memory_order_relaxed);
    hitTr.store (tr, std::memory_order_relaxed);
    hitSeconds.store (r->n / r->sr, std::memory_order_relaxed);
    hitCount.fetch_add (1, std::memory_order_release);
}

void Kickopotamus::fadeAllVoices()
{
    rollStep = -1;

    for (auto& v : voices)
        if (v.r != nullptr && v.fadeLeft < 0)
        {
            v.fadeTotal = juce::jmax (1, v.r->fadeSamples);
            v.fadeLeft = v.fadeTotal;
        }
}

void Kickopotamus::renderVoices (float* L, float* R, int from, int to)
{
    for (int vi = 0; vi < voicesUsed; ++vi)
    {
        auto& v = voices[(size_t) vi];

        if (v.r == nullptr)
            continue;

        float* dl = v.preview ? previewL : L;
        float* dr = v.preview ? previewR : R;
        const float* sl = v.r->L.data();
        const float* sr = v.r->R.data();
        const int n = v.r->n;

        for (int i = from; i < to && v.pos < n; ++i)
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

            dl[i] += g * sl[v.pos];
            dr[i] += g * sr[v.pos];
            ++v.pos;
        }

        if (v.pos >= n)
        {
            v.r = nullptr;
            inUse[(size_t) vi].store (nullptr, std::memory_order_release);
        }
    }

    // El charles de la previsualización no pasa por la escucha de banda (como en Bombo)
    if (hat.r != nullptr)
    {
        const float vol = monitorVolume;

        for (int i = from; i < to && hat.pos < hat.r->n; ++i, ++hat.pos)
        {
            L[i] += vol * hat.r->L[(size_t) hat.pos];
            R[i] += vol * hat.r->R[(size_t) hat.pos];
        }

        if (hat.pos >= hat.r->n)
        {
            hat.r = nullptr;
            inUse[(size_t) maxVoices].store (nullptr, std::memory_order_release);
        }
    }

    // Y el bombo de acompañamiento de Suricaja
    if (acc.r != nullptr)
    {
        const float vol = monitorVolume;

        for (int i = from; i < to && acc.pos < acc.r->n; ++i, ++acc.pos)
        {
            L[i] += vol * acc.r->L[(size_t) acc.pos];
            R[i] += vol * acc.r->R[(size_t) acc.pos];
        }

        if (acc.pos >= acc.r->n)
        {
            acc.r = nullptr;
            inUse[(size_t) maxVoices + 1].store (nullptr, std::memory_order_release);
        }
    }
}

void Kickopotamus::processChunk (float* L, float* R, int num, const Event* events, int numEvents, bool offline, double bpm)
{
    std::fill (previewL, previewL + num, 0.0f);
    std::fill (previewR, previewR + num, 0.0f);
    int done = 0;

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
            case noteOn:
                startHit (transpositionFor (ev.note), ev.vel, ev.vari, false, offline, bpm);
                break;

            case previewHit:
                startHit (ev.note, ev.vel, ev.vari, true, false, bpm);
                break;

            case hatHit:
                if (auto* h = slots[(size_t) hatSlot].load (std::memory_order_acquire))
                {
                    hat.r = h;
                    hat.pos = 0;
                    inUse[(size_t) maxVoices].store (h, std::memory_order_release);
                }
                break;

            case accHit:
                if (auto* h = slots[(size_t) accSlot].load (std::memory_order_acquire))
                {
                    acc.r = h;
                    acc.pos = 0;
                    inUse[(size_t) maxVoices + 1].store (h, std::memory_order_release);
                }
                break;

            case fadeAll:
            default:
                fadeAllVoices();
                break;
        }
    }

    if (done < num)
        renderVoices (L, R, done, num);

    // Previsualización: solo la banda elegida y con su volumen
    const float vol = monitorVolume;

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
            out[i] += vol * p[i];
    }
}

void Kickopotamus::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0 || fc.destBuffer->getNumChannels() < 1)
        return;

    auto& dest = *fc.destBuffer;
    const int start = fc.bufferStartSample, total = fc.bufferNumSamples;

    for (int ch = 0; ch < dest.getNumChannels(); ++ch)
        dest.clear (ch, start, total);

    // OJO: en el hilo de audio, la secuencia interna (edit.tempoSequence.getBpmAt coge el cerrojo de la tarjeta)
    const auto& tempo = edit.tempoSequence.getInternalSequence();
    const auto t0 = fc.editTime.getStart();
    const double bpm = roundBpm (tempo.getBpmAt (t0));
    const bool offline = fc.isRendering;

    // Órdenes de la ventana de Bombo
    {
        int s1, n1, s2, n2;
        const int ready = commandFifo.getNumReady();
        commandFifo.prepareToRead (ready, s1, n1, s2, n2);

        for (int k = 0; k < n1 + n2; ++k)
        {
            const auto& c = commands[(size_t) (k < n1 ? s1 + k : s2 + k - n1)];

            if (c.type == cmdHit)
            {
                pendingHit = true;
                pendingTr = c.tr;
                pendingVel = c.vel;
                pendingVersion = c.version;
                pendingWait = (int) (sampleRate * 0.6);   // si tarda más, suena lo que haya
            }
            else if (c.type == cmdLoop)
            {
                const bool on = c.a > 0.5f;

                if (on && ! previewLoop)
                    previewPhase = 0;   // el primer golpe, ya

                previewLoop = on;
                previewHat = c.b > 0.5f;
            }
            else if (c.type == cmdPattern)
            {
                const bool on = c.a > 0.5f;

                if (on && ! previewLoop)
                {
                    loopNext = 0;   // el primer paso, ya
                    loopStep = 0;
                    loopHits = 0;
                }

                previewLoop = on;
                previewHat = c.b > 0.5f;
                loopSnare = c.snare;
                loopKick = c.kick;
                loopKickOn = c.kickOn;
                loopVel = c.vel;
            }
            else if (c.type == cmdRoll)
            {
                rollStep = 0;
                rollNext = 0;
            }
            else if (c.type == cmdMonitor)
            {
                if (c.tr != monitorBand)
                    setMonitorFilters (c.tr);

                monitorBand = c.tr;
                monitorVolume = c.a;
            }
        }

        commandFifo.finishedRead (n1 + n2);
    }

    if (panic.exchange (false))
        fadeAllVoices();

    float* L = dest.getWritePointer (0, start);
    float* R = dest.getNumChannels() > 1 ? dest.getWritePointer (1, start) : nullptr;
    float monoR[chunk];

    const auto* midi = fc.bufferForMidiMessages;
    const Rendered* r0 = slots[(size_t) slotIndex (0, refG)].load (std::memory_order_acquire);
    const bool byPosition = fc.isPlaying || offline;   // Suricaja: variante según dónde cae la nota
    const double beatSamples = sampleRate * 60.0 / bpm;
    const double period = beatSamples * (r0 != nullptr && r0->lenBeats == 2 ? 2.0 : 1.0);   // como Player.tick

    for (int c0 = 0; c0 < total; c0 += chunk)
    {
        const int num = juce::jmin (chunk, total - c0);
        Event events[maxEvents];
        int numEvents = 0;

        auto add = [&] (int pos, int type, int note, float vel, int vari = 0)
        {
            if (numEvents < maxEvents)
                events[numEvents++] = { pos, type, note, vel, vari };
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
                    int vari = 0;

                    if (isCaja())
                    {
                        if (byPosition)
                            vari = variantAt (tempo.toBeats (t0 + te::TimeDuration::fromSeconds ((c0 + pos) / sampleRate)).inBeats());
                        else
                            vari = roundRobin = (roundRobin + 1) & (numVariants - 1);
                    }

                    add (pos, noteOn, m.getNoteNumber(), m.getFloatVelocity(), vari);
                }
                else if (m.isAllNotesOff() || m.isAllSoundOff())
                    add (pos, fadeAll, 0, 0);
            }
        }

        // Previsualización (nunca al exportar: no va en el archivo)
        if (! offline && pendingHit && c0 == 0)
        {
            const int g = isCaja() ? hitFor (pendingVel, 0).first : 0;
            auto* r = slots[(size_t) slotIndex (pendingTr, g)].load (std::memory_order_acquire);

            if ((r != nullptr && r->version >= pendingVersion) || pendingWait <= 0)
            {
                add (0, previewHit, pendingTr, pendingVel);
                pendingHit = false;
            }
            else
            {
                pendingWait -= total;
            }
        }

        if (! offline && isCaja() && previewLoop && beatSamples > 4.0)
        {
            // Como el Player de Suricaja: un compás en semicorcheas con el ritmo del estilo; cada caja, la variante siguiente
            const double s16 = beatSamples / 4.0;

            for (; loopNext < num; loopNext += s16, ++loopStep)
            {
                const int st = loopStep % 16, at = juce::jlimit (0, num - 1, (int) loopNext);
                if ((loopSnare >> st) & 1u)              add (at, previewHit, 0, loopVel, loopHits++ % numVariants);
                if (loopKickOn && ((loopKick >> st) & 1u)) add (at, accHit, 0, 1.0f);
                if (previewHat && st % 4 == 2)           add (at, hatHit, 0, 1.0f);
            }

            loopNext -= num;
        }

        if (! offline && isCaja() && rollStep >= 0 && beatSamples > 4.0)
        {
            // REDOBLE: ocho semicorcheas de flojo a fuerte, cada una con su variante
            for (; rollStep >= 0 && rollNext < num; rollNext += beatSamples / 4.0)
            {
                add (juce::jlimit (0, num - 1, (int) rollNext), previewHit, 0, rollVel[rollStep] / 127.0f, rollStep % numVariants);
                rollStep = rollStep + 1 < 8 ? rollStep + 1 : -1;
            }

            if (rollStep >= 0)
                rollNext -= num;
        }

        if (! offline && ! isCaja() && previewLoop && period > 1.0)
        {
            // Como Player.tick: un golpe por vuelta y el charles en los contratiempos
            const double p = previewPhase;

            for (int k = 0; ; ++k)
            {
                const double hit = k * period - p;

                if (hit >= num)
                    break;

                if (hit >= 0)
                    add ((int) hit, previewHit, 0, 1.0f);

                if (previewHat)
                    for (double b = 0.5; b < period / beatSamples; b += 1.0)
                        if (const double h = hit + b * beatSamples; h >= 0 && h < num)
                            add ((int) h, hatHit, 0, 1.0f);
            }

            previewPhase = std::fmod (p + num, period);
        }

        // En orden (los MIDI ya lo están; los de la previsualización, no siempre)
        for (int i = 1; i < numEvents; ++i)
            for (int j = i; j > 0 && events[j].pos < events[j - 1].pos; --j)
                std::swap (events[j], events[j - 1]);

        float* l = L + c0;
        float* r = R != nullptr ? R + c0 : monoR;

        if (R == nullptr)
            std::fill (monoR, monoR + num, 0.0f);

        double evBpm = bpm;

        if (offline && numEvents > 0)
            evBpm = roundBpm (tempo.getBpmAt (t0 + te::TimeDuration::fromSeconds ((c0 + events[0].pos) / sampleRate)));

        processChunk (l, r, num, events, numEvents, offline, evBpm);

        if (R == nullptr)
            for (int i = 0; i < num; ++i)
                l[i] = 0.5f * (l[i] + monoR[i]);
    }
}
}
