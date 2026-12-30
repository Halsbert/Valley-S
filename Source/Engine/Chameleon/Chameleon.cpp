#include "Chameleon.h"
#include "ChameleonLibrary.h"
#include "Engine/AudioEngine.h"
#include "Engine/Kick/KickSamples.h"

namespace valley::chameleon
{
using fx::ParamSpec;
using fx::Unit;

namespace
{
    ParamSpec make (juce::String id, juce::String name, float low, float high, float def, Unit unit, float centre = 0.0f)
    {
        ParamSpec s;
        s.id = id; s.name = name; s.min = low; s.max = high; s.def = def; s.unit = unit; s.centre = centre;
        return s;
    }
    ParamSpec pick (juce::String id, juce::String name, juce::StringArray items, int def)
    {
        auto s = make (id, name, 0.0f, (float) (items.size() - 1), (float) def, Unit::choice);
        s.choices = items;
        return s;
    }
}

std::vector<ParamSpec> makeSpecs()
{
    std::vector<ParamSpec> s;
    const auto add = [&s] (ParamSpec p) { s.push_back (std::move (p)); };
    add (make ("chVolume", "Volume", -60, 12, 0, Unit::dB, -12));
    add (make ("chPan", "Pan", -100, 100, 0, Unit::pan));
    add (make ("chTranspose", "Transpose", -48, 48, 0, Unit::steps));
    add (make ("chTune", "Fine Tune", -100, 100, 0, Unit::cents));
    add (pick ("chMode", "Voice Mode", { "Poly", "Mono", "Legato" }, 0));
    add (make ("chGlide", "Glide", 0, 2000, 0, Unit::ms, 200));
    add (make ("chVoices", "Voices", 1, 64, 32, Unit::count));
    add (make ("chBend", "Bend Range", 0, 24, 2, Unit::steps));
    add (make ("chVel", "Velocity", 0, 100, 100, Unit::percent));
    add (make ("chStart", "Sample Start", 0, 100, 0, Unit::tenths));

    add (make ("chFltOn", "Filter", 0, 1, 0, Unit::toggle));
    add (pick ("chFltType", "Filter Type", { "LP 12", "LP 24", "BP 12", "HP 12", "HP 24", "Notch" }, 1));
    add (make ("chCutoff", "Cutoff", 20, 20000, 20000, Unit::hz, 632));
    add (make ("chRes", "Resonance", 0, 100, 0, Unit::percent));
    add (make ("chFltEnv", "Filter Env Amount", -100, 100, 0, Unit::amount));
    add (make ("chFltKey", "Filter Key Track", -200, 200, 0, Unit::amount));
    add (make ("chFltVel", "Filter Velocity", 0, 100, 0, Unit::percent));

    add (make ("chAmpA", "Amp Attack", 0, 20000, 0, Unit::ms, 400));
    add (make ("chAmpH", "Amp Hold", 0, 20000, 0, Unit::ms, 400));
    add (make ("chAmpD", "Amp Decay", 1, 60000, 1000, Unit::ms, 1500));
    add (make ("chAmpS", "Amp Sustain", 0, 100, 100, Unit::percent));
    add (make ("chAmpR", "Amp Release", 1, 60000, 120, Unit::ms, 800));
    for (auto [id, name] : { std::pair { "chFlt", "Filter " }, { "chMod", "Mod " } })
    {
        add (make (juce::String (id) + "A", juce::String (name) + "Attack", 0, 20000, 0, Unit::ms, 400));
        add (make (juce::String (id) + "D", juce::String (name) + "Decay", 1, 60000, 600, Unit::ms, 1500));
        add (make (juce::String (id) + "S", juce::String (name) + "Sustain", 0, 100, 0, Unit::percent));
        add (make (juce::String (id) + "R", juce::String (name) + "Release", 1, 60000, 300, Unit::ms, 800));
    }

    juce::StringArray notes;
    for (auto* t : noteNames) notes.add (t);
    for (int l = 1; l <= numLfos; ++l)
    {
        const auto id = "chLfo" + juce::String (l), name = "LFO " + juce::String (l) + " ";
        add (pick (id + "Shape", name + "Shape", { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "S&H", "Smooth Random" }, 0));
        add (make (id + "Rate", name + "Rate", 0.01f, 30, l == 1 ? 5.0f : 1.0f, Unit::hz, 2));
        add (make (id + "Sync", name + "Sync", 0, 1, 0, Unit::toggle));
        add (pick (id + "Note", name + "Note", notes, 8));
        add (pick (id + "Trigger", name + "Trigger", { "Free", "Note" }, 1));
        add (make (id + "Phase", name + "Phase", 0, 360, 0, Unit::degrees));
        add (make (id + "Fade", name + "Fade In", 0, 5000, 0, Unit::ms, 500));
    }

    const juce::StringArray sources { "None", "Velocity", "Key", "Random", "Mod Wheel", "Pitch Bend", "Pressure", "Slide", "Expression", "Filter Env", "Mod Env", "LFO 1", "LFO 2" },
                            dests { "None", "Pitch", "Cutoff", "Resonance", "Volume", "Pan", "Sample Start", "LFO 1 Rate", "LFO 2 Rate" };
    for (int r = 1; r <= numRoutes; ++r)
    {
        const auto id = "chMat" + juce::String (r), name = "Mod " + juce::String (r) + " ";
        // De serie, el vibrato de toda la vida: LFO 1 al tono, por la rueda
        add (pick (id + "Source", name + "Source", sources, r == 1 ? fromLfo1 : 0));
        add (pick (id + "Dest", name + "Destination", dests, r == 1 ? toPitch : 0));
        add (make (id + "Amount", name + "Amount", -100, 100, r == 1 ? 2.0f : 0.0f, Unit::amount));
        add (pick (id + "Via", name + "Via", sources, r == 1 ? fromWheel : 0));
    }
    add (make ("chLegTime", "Legato X-Fade", 5, 500, 60, Unit::ms, 80));
    add (make ("chLegAttack", "Legato Attack", 0, 100, 0, Unit::percent));
    jassert ((int) s.size() == numParams);
    return s;
}

//==============================================================================
namespace
{
    /** Solo lo que no está como de serie. */
    juce::var toVar (const Zone& z)
    {
        const Zone plain;
        auto* o = new juce::DynamicObject();
        const auto put = [o] (const char* k, auto v, auto def) { if (v != def) o->setProperty (k, v); };
        const auto real = [o] (const char* k, float v, float def) { if (v != def) o->setProperty (k, std::round ((double) v * 10000.0) / 10000.0); };
        o->setProperty ("s", z.sample);
        put ("lk", z.lowKey, plain.lowKey);         put ("hk", z.highKey, plain.highKey);       put ("r", z.root, plain.root);
        put ("lv", z.lowVel, plain.lowVel);         put ("hv", z.highVel, plain.highVel);
        put ("flv", z.fadeLowVel, 0);               put ("fhv", z.fadeHighVel, 0);              put ("flk", z.fadeLowKey, 0);   put ("fhk", z.fadeHighKey, 0);
        real ("t", z.tune, 0);                      real ("kt", z.keyTrack, plain.keyTrack);    real ("g", z.gain, 0);          real ("p", z.pan, 0);   real ("vt", z.velTrack, plain.velTrack);
        put ("a", z.start, 0);                      put ("b", z.end, 0);                        put ("l", (int) z.loop, 0);     put ("la", z.loopStart, 0);     put ("lb", z.loopEnd, 0);       put ("x", z.crossfade, 0);
        put ("rev", z.reverse, false);              put ("one", z.oneShot, false);              put ("gr", z.group, 0);         put ("off", z.offBy, 0);
        put ("sw", z.switchKey, -1);                real ("rd", z.fall, 0);
        put ("sp", z.seqPosition, 1);               put ("sl", z.seqLength, 1);                 real ("lr", z.lowRandom, 0);    real ("hr", z.highRandom, 1);   put ("tr", (int) z.trigger, 0);
        real ("ea", z.attack, -1);                  real ("eh", z.hold, -1);                    real ("ed", z.decay, -1);       real ("es", z.sustain, -1);     real ("er", z.release, -1);
        return o;
    }
    Zone zoneFrom (const juce::var& v)
    {
        Zone z;
        const auto whole = [&v] (const char* k, int def, int low, int high) { return juce::jlimit (low, high, (int) v.getProperty (k, def)); };
        const auto real = [&v] (const char* k, float def, float low, float high) { const auto x = (float) (double) v.getProperty (k, def); return std::isfinite (x) ? juce::jlimit (low, high, x) : def; };
        constexpr int most = 0x3fffffff;
        z.sample = whole ("s", -1, -1, 100000);
        z.lowKey = whole ("lk", 0, 0, 127);         z.highKey = whole ("hk", 127, 0, 127);      z.root = whole ("r", 60, 0, 127);
        z.lowVel = whole ("lv", 1, 0, 127);         z.highVel = whole ("hv", 127, 0, 127);
        z.fadeLowVel = whole ("flv", 0, 0, 127);    z.fadeHighVel = whole ("fhv", 0, 0, 127);   z.fadeLowKey = whole ("flk", 0, 0, 127);    z.fadeHighKey = whole ("fhk", 0, 0, 127);
        z.tune = real ("t", 0, -4800, 4800);        z.keyTrack = real ("kt", 100, -1200, 1200); z.gain = real ("g", 0, -96, 48);            z.pan = real ("p", 0, -100, 100);   z.velTrack = real ("vt", 100, -100, 100);
        z.start = whole ("a", 0, 0, most);          z.end = whole ("b", 0, 0, most);            z.loop = (Loop) whole ("l", 0, 0, 3);
        z.loopStart = whole ("la", 0, 0, most);     z.loopEnd = whole ("lb", 0, 0, most);       z.crossfade = whole ("x", 0, 0, most);
        z.reverse = v.getProperty ("rev", false);   z.oneShot = v.getProperty ("one", false);   z.group = whole ("gr", 0, 0, 100000);       z.offBy = whole ("off", 0, 0, 100000);
        z.seqPosition = whole ("sp", 1, 1, 128);    z.seqLength = whole ("sl", 1, 1, 128);      z.lowRandom = real ("lr", 0, 0, 1);         z.highRandom = real ("hr", 1, 0, 1);
        z.trigger = (Trigger) whole ("tr", 0, 0, 3);
        z.switchKey = whole ("sw", -1, -1, 127);  z.fall = real ("rd", 0, 0, 200);
        z.attack = real ("ea", -1, -1, 100000);     z.hold = real ("eh", -1, -1, 100000);       z.decay = real ("ed", -1, -1, 100000);      z.sustain = real ("es", -1, -1, 1);  z.release = real ("er", -1, -1, 100000);
        return z;
    }
}

juce::String Program::text() const
{
    if (isEmpty()) return {};
    auto* o = new juce::DynamicObject();
    const juce::var all (o);
    o->setProperty ("format", "chameleon");
    o->setProperty ("version", 1);
    o->setProperty ("name", name);
    if (folder.isNotEmpty()) o->setProperty ("folder", folder);
    o->setProperty ("quick", quick);
    if (quick)
    {
        o->setProperty ("play", (int) play);
        o->setProperty ("divisions", divisions);
        o->setProperty ("sensitivity", std::round (sensitivity * 1000.0) / 1000.0);
        juce::Array<juce::var> list;
        for (int s : slices) list.add (s);
        o->setProperty ("slices", list);
    }
    if (switches != Switches())
    {
        o->setProperty ("switches", juce::Array<juce::var> { switches.low, switches.high, switches.start });
        auto* names = new juce::DynamicObject();
        for (auto& [k, n] : switchNames) names->setProperty (juce::String (k), n);
        o->setProperty ("switchNames", names);
    }
    if (made != Made())
    {
        juce::Array<juce::var> m;
        for (float x : { made.attack, made.hold, made.decay, made.sustain, made.release }) m.add (std::round ((double) x * 10000.0) / 10000.0);
        o->setProperty ("made", m);
    }
    juce::Array<juce::var> refs, spots;
    for (auto& r : samples)
    {
        auto* x = new juce::DynamicObject();
        x->setProperty ("name", r.name);
        if (r.id.isNotEmpty())   x->setProperty ("id", r.id);
        if (r.path.isNotEmpty()) x->setProperty ("path", r.path);
        refs.add (x);
    }
    for (auto& z : zones) spots.add (toVar (z));
    o->setProperty ("samples", refs);
    o->setProperty ("zones", spots);
    return juce::JSON::toString (all, true, 6);
}

Program Program::read (const juce::String& s)
{
    Program p;
    juce::var v;
    if (s.isEmpty() || juce::JSON::parse (s, v).failed() || v.getProperty ("format", {}).toString() != "chameleon") return p;
    p.name = v.getProperty ("name", {}).toString();
    p.folder = v.getProperty ("folder", {}).toString();
    p.quick = v.getProperty ("quick", true);
    p.play = (Play) juce::jlimit (0, 2, (int) v.getProperty ("play", 0));
    p.divisions = juce::jlimit (0, 64, (int) v.getProperty ("divisions", 0));
    p.sensitivity = juce::jlimit (0.0f, 1.0f, (float) (double) v.getProperty ("sensitivity", 0.5));
    const auto list = v.getProperty ("slices", {});
    for (int i = 0; i < juce::jmin (128, list.size()); ++i) p.slices.push_back (juce::jmax (0, (int) list[i]));
    std::sort (p.slices.begin(), p.slices.end());
    const auto refs = v.getProperty ("samples", {}), spots = v.getProperty ("zones", {});
    for (int i = 0; i < refs.size(); ++i) p.samples.push_back ({ refs[i].getProperty ("id", {}).toString(), refs[i].getProperty ("path", {}).toString(), refs[i].getProperty ("name", {}).toString() });
    for (int i = 0; i < spots.size(); ++i)
        if (auto z = zoneFrom (spots[i]); z.sample >= 0 && z.sample < (int) p.samples.size()) p.zones.push_back (z);
    if (const auto sw = v.getProperty ("switches", {}); sw.size() == 3)
    {
        p.switches = { juce::jlimit (-1, 127, (int) sw[0]), juce::jlimit (-1, 127, (int) sw[1]), juce::jlimit (-1, 127, (int) sw[2]) };
        if (auto* names = v.getProperty ("switchNames", {}).getDynamicObject())
            for (auto& n : names->getProperties()) p.switchNames[juce::jlimit (0, 127, n.name.toString().getIntValue())] = n.value.toString();
    }
    if (const auto m = v.getProperty ("made", {}); m.size() == 5)
    {
        const auto at = [&m] (int i, double most) { const double x = m[i]; return std::isfinite (x) && x >= 0 ? (float) juce::jmin (x, most) : -1.0f; };
        p.made = { at (0, 100000), at (1, 100000), at (2, 100000), at (3, 1), at (4, 100000) };
    }
    if (p.quick && (p.zones.size() != 1 || p.samples.size() != 1)) p.quick = false;
    return p;
}

std::vector<Zone> Program::expanded (int length) const
{
    if (! quick || zones.empty()) return zones;
    auto z = zones.front();
    if (play == Play::classic) return { z };
    if (play == Play::oneShot) { z.oneShot = true; return { z }; }

    std::vector<Zone> all;
    const int last = z.end > 0 ? juce::jmin (z.end, length) : length;
    std::vector<int> at;
    for (int s : slices) if (s >= z.start && s < last && (at.empty() || s > at.back())) at.push_back (s);
    if (at.empty() || at.front() > z.start + 64) at.insert (at.begin(), z.start);
    for (size_t i = 0; i < at.size() && firstSlice + (int) i < 128; ++i)
    {
        auto one = z;
        one.lowKey = one.highKey = one.root = firstSlice + (int) i;
        one.start = at[i];
        one.end = i + 1 < at.size() ? at[i + 1] : last;
        one.loop = Loop::off;
        one.oneShot = z.oneShot;
        one.group = one.offBy = z.group;                        // con grupo, un corte calla al anterior
        all.push_back (one);
    }
    return all;
}

juce::File Program::fileOf (const Ref& r) const
{
    if (r.path.isEmpty()) return {};
    if (juce::File::isAbsolutePath (r.path)) return juce::File (r.path);
    return juce::File::isAbsolutePath (folder) ? juce::File (folder).getChildFile (r.path) : juce::File();
}

//==============================================================================
/** Una muestra del programa, leída o por leer. */
struct Chameleon::Slot
{
    Program::Ref ref;
    juce::File file;
    std::shared_ptr<const kick::Sample> raw;                    // si está en el almacén
    int levels = 1;
    std::atomic<bool> done { false }, dropped { false };
    std::shared_ptr<const Sample> sample;                       // se mira solo después de done
};

/** Lee los archivos aparte. Lo comparten todas las instancias: la misma muestra no se carga dos veces. */
struct Chameleon::Loader
{
    juce::ThreadPool pool { juce::ThreadPoolOptions().withThreadName ("Muestras de Chameleon").withNumberOfThreads (juce::jlimit (1, 4, juce::SystemStats::getNumCpus() / 3)) },
                     listening { juce::ThreadPoolOptions().withThreadName ("Reparto de Chameleon").withNumberOfThreads (1) };
    ~Loader()
    {
        listening.removeAllJobs (true, 20000);
        pool.removeAllJobs (true, 20000);
    }

    static bool sixteen (const std::vector<float>& l, const std::vector<float>& r)
    {
        for (auto* c : { &l, &r })
            for (float v : *c) if (const float x = v * 32768.0f; x != std::round (x)) return false;
        return true;
    }

    void read (Slot& s)
    {
        const auto key = s.ref.id.isNotEmpty() ? "id " + s.ref.id : s.file.getFullPathName() + "|" + juce::String (s.file.getLastModificationTime().toMilliseconds()) + "|" + juce::String (s.file.getSize());
        {
            const juce::ScopedLock sl (cacheLock);
            if (auto it = cache.find (key); it != cache.end())
                if (auto found = it->second.lock(); found != nullptr && ((int) found->levels.size() >= s.levels || found->length < 256)) { s.sample = found; return; }
        }
        AudioPiece piece;
        const std::vector<float>* l = &piece.left, *r = &piece.right;
        double rate = 0;
        if (s.raw != nullptr) { l = &s.raw->L; r = &s.raw->R; rate = s.raw->sr; }
        else if (s.file.existsAsFile() && clipaudio::readFile (s.file, piece, maxSampleSeconds)) rate = piece.sampleRate;
        else return;
        s.sample = Sample::make (*l, *r, rate, sixteen (*l, *r), s.levels);
        s.raw.reset();
        const juce::ScopedLock sl (cacheLock);
        cache[key] = s.sample;
    }

private:
    juce::CriticalSection cacheLock;
    std::map<juce::String, std::weak_ptr<const Sample>> cache;
};

//==============================================================================
Chameleon::Chameleon (te::PluginCreationInfo info)  : Effect (info, makeSpecs())
{
    upgrade();
    refresh (Program::read (state[programKey].toString()));
}

/** Un proyecto de cuando los mandos de la envolvente no movían las zonas que traen la suya (hasta el 30-12-2026): suena como sonaba con los mandos donde están, y desde ahí, ya las mueven. */
void Chameleon::adopt (Program& p) const
{
    if (p.made != Made()) return;
    auto& self = *const_cast<Chameleon*> (this);
    const auto any = [&p] (float Zone::* what) { return std::any_of (p.zones.begin(), p.zones.end(), [what] (const Zone& z) { return z.trigger != Trigger::release && z.*what >= 0; }); };
    const auto here = [&] (float Zone::* what, int param, float scale) { return any (what) ? self.getParam (param).getCurrentExplicitValue() * scale : -1.0f; };
    p.made = { here (&Zone::attack, ampA, 1), here (&Zone::hold, ampH, 1), here (&Zone::decay, ampD, 1), here (&Zone::sustain, ampS, 0.01f), here (&Zone::release, ampR, 1) };
}

void Chameleon::upgrade()
{
    auto p = Program::read (state[programKey].toString());
    if (p.made != Made()) return;
    adopt (p);
    if (p.made != Made()) state.setProperty (programKey, p.text(), nullptr);
}

Chameleon::~Chameleon()
{
    if (importing != nullptr) importing->store (true);
    for (auto& s : slots) s->dropped.store (true);
    engine.reset();                                             // suelta las muestras que tuviera cogidas
}

double Chameleon::getTailLength() const
{
    auto& self = *const_cast<Chameleon*> (this);
    double most = self.getParam (ampR).getCurrentValue();
    bool alone = false;
    for (auto& z : shown.zones) { most = juce::jmax (most, (double) z.release); alone = alone || z.oneShot || z.trigger == Trigger::release; }
    alone = alone || (shown.quick && shown.play == Program::Play::oneShot);
    if (alone) for (auto& s : slots) if (s->done.load() && s->sample != nullptr) most = juce::jmax (most, 1000.0 * s->sample->seconds());
    return juce::jlimit (0.05, 60.0, most * 0.001 + 0.05);
}

void Chameleon::restorePluginStateFromValueTree (const juce::ValueTree& v)
{
    Effect::restorePluginStateFromValueTree (v);
    if (v.hasProperty (programKey)) state.setProperty (programKey, v[programKey], nullptr);
    else state.removeProperty (programKey, nullptr);
    upgrade();
}

void Chameleon::valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& k)
{
    if (v == state && k == programKey) refresh (Program::read (state[programKey].toString()));
    Effect::valueTreePropertyChanged (v, k);
}

juce::File Chameleon::projectFolder() const
{
    return edit.editFileRetriever ? kick::SampleStore::projectSamples (edit.editFileRetriever()) : juce::File();
}

void Chameleon::setProgram (const Program& p, const juce::String& undoName, bool newStep)
{
    const auto text = p.text();
    if (text == state[programKey].toString()) { refresh (p); return; }
    if (auto* um = getUndoManager(); um != nullptr && newStep) um->beginNewTransaction (undoName);
    state.setProperty (programKey, text, getUndoManager());
}

void Chameleon::preview (const Program& p)                      { refresh (p); }
void Chameleon::cancelPreview()                                 { refresh (Program::read (state[programKey].toString())); }
void Chameleon::clearProgram()                                  { setProgram ({}, "Clear Chameleon"); }

//==============================================================================
void Chameleon::refresh (const Program& p)
{
    std::vector<std::shared_ptr<Slot>> next, fresh;
    {
        const juce::ScopedLock sl (lock);
        std::map<juce::String, std::shared_ptr<Slot>> before;
        for (auto& s : slots) before[s->ref.id + "|" + s->file.getFullPathName()] = s;

        // Cuánto sube cada muestra: cuántas versiones a mitad de frecuencia hacen falta
        std::vector<double> rise (p.samples.size(), 10.0);
        for (auto& z : p.zones) if (z.sample >= 0 && z.sample < (int) rise.size()) rise[(size_t) z.sample] = juce::jmax (rise[(size_t) z.sample], (z.highKey - z.root) * std::abs (z.keyTrack) * 0.01 + z.tune * 0.01 + 2.0);

        for (size_t i = 0; i < p.samples.size(); ++i)
        {
            const auto& ref = p.samples[i];
            const auto file = p.fileOf (ref);
            const int levels = Sample::levelsFor (rise[i], 48000.0);
            const auto it = before.find (ref.id + "|" + file.getFullPathName());
            // Una que faltaba se vuelve a buscar; una que ahora hay que subir más, se rehace
            if (it != before.end() && ! (it->second->done.load() && it->second->sample == nullptr) && it->second->levels >= levels) { next.push_back (it->second); continue; }
            auto s = std::make_shared<Slot>();
            s->ref = ref;
            s->file = file;
            s->levels = levels;
            if (ref.id.isNotEmpty()) s->raw = kick::SampleStore::get().load (ref.id, projectFolder());
            if (s->raw == nullptr && ! file.existsAsFile()) s->done.store (true);
            else fresh.push_back (s);
            if (it != before.end() && it->second->done.load()) s->sample = it->second->sample;      // la de antes, mientras tanto
            next.push_back (s);
            before[ref.id + "|" + file.getFullPathName()] = s;
        }
        for (auto& s : slots) if (std::find (next.begin(), next.end(), s) == next.end()) s->dropped.store (true);
        slots = std::move (next);
        shown = p;
        loadingCount.store ((int) std::count_if (slots.begin(), slots.end(), [] (auto& s) { return ! s->done.load(); }));
    }
    ++revision;
    for (auto& s : fresh)
        loader->pool.addJob ([s, safe = juce::WeakReference<Chameleon> (this), shared = loader.operator->()]
        {
            if (! s->dropped.load())
            {
                Slot mine;
                mine.ref = s->ref; mine.file = s->file; mine.raw = s->raw; mine.levels = s->levels;
                shared->read (mine);
                s->raw.reset();
                s->sample = mine.sample;
            }
            s->done.store (true, std::memory_order_release);
            juce::MessageManager::callAsync ([safe] { if (auto* c = safe.get()) c->collect(); });
        });
    build();
}

/** Ha llegado alguna. */
void Chameleon::collect()
{
    const int left = (int) std::count_if (slots.begin(), slots.end(), [] (auto& s) { return ! s->done.load (std::memory_order_acquire); });
    // De una librería llegan de una en una: el mapa se rehace cada pocas y al final
    if (left == loadingCount.load()) return;
    const bool enough = left == 0 || loadingCount.load() - left >= 24;
    if (! enough) return;
    loadingCount.store (left);
    ++revision;
    build();
}

void Chameleon::build()
{
    const juce::ScopedLock sl (lock);
    std::vector<std::shared_ptr<const Sample>> samples;
    for (auto& s : slots) samples.push_back (s->done.load (std::memory_order_acquire) ? s->sample : nullptr);
    const int length = ! samples.empty() && samples.front() != nullptr ? samples.front()->length : 0;
    publish (Map::make (samples, shown.expanded (length), shown.quick ? Switches() : shown.switches, shown.made, kept.empty() ? nullptr : kept.back().get()));
}

void Chameleon::finishLoading()
{
    for (;;)
    {
        bool all = true;
        {
            const juce::ScopedLock sl (lock);
            for (auto& s : slots) all = all && s->done.load (std::memory_order_acquire);
        }
        if (all) break;
        juce::Thread::sleep (2);
    }
    loadingCount.store (0);
    ++revision;
    build();
}

void Chameleon::publish (std::shared_ptr<const Map> m)
{
    kept.push_back (m);
    wanted.store (m.get());
    tidy();
    if (kept.size() > 1 && juce::MessageManager::existsAndIsCurrentThread()) startTimer (700);
}

/** Borra los mapas que ya no lee nadie. Sus muestras, cuando ninguna voz las tenga cogidas. */
void Chameleon::tidy()
{
    const juce::ScopedLock sl (lock);
    for (size_t i = kept.size(); i-- > 0;)
    {
        const auto* m = kept[i].get();
        if (m == wanted.load() || m == using_.load() || m == taking.load()) continue;
        const auto& now_ = kept.back()->samples;
        if (std::all_of (m->samples.begin(), m->samples.end(), [&] (auto& s) { return s == nullptr || s->inUse.load() == 0 || std::find (now_.begin(), now_.end(), s) != now_.end(); }))
            kept.erase (kept.begin() + (std::ptrdiff_t) i);
    }
}

void Chameleon::timerCallback()
{
    tidy();
    if (kept.size() <= 1) stopTimer();
}

const Map* Chameleon::claim()
{
    for (;;)
    {
        auto* m = wanted.load();
        taking.store (m);
        if (wanted.load() == m) return m;
    }
}

//==============================================================================
std::shared_ptr<const Sample> Chameleon::getSample (int i) const
{
    return i >= 0 && i < (int) slots.size() && slots[(size_t) i]->done.load (std::memory_order_acquire) ? slots[(size_t) i]->sample : nullptr;
}

int Chameleon::getNumMissing() const    { return (int) std::count_if (slots.begin(), slots.end(), [] (auto& s) { return s->done.load() && s->sample == nullptr; }); }

double Chameleon::getMegabytes() const
{
    double n = 0;
    std::set<const Sample*> seen;
    for (auto& s : slots) if (s->done.load() && s->sample != nullptr && seen.insert (s->sample.get()).second) n += (double) s->sample->bytes();
    return n / (1024.0 * 1024.0);
}

bool Chameleon::hasExternal() const     { return std::any_of (shown.samples.begin(), shown.samples.end(), [] (auto& r) { return r.id.isEmpty(); }); }

juce::StringArray Chameleon::getSampleIds() const
{
    juce::StringArray ids;
    for (auto& r : shown.samples) if (r.id.isNotEmpty()) ids.addIfNotAlreadyThere (r.id);
    return ids;
}

namespace
{
    juce::String tidyName (const juce::String& s)       { return s.removeCharacters ("|\r\n").trim().substring (0, 80); }

    /** Guarda un audio en el almacén y da su identificador; vacío si no suena nada. */
    juce::String store (const AudioPiece& piece)
    {
        float peak = 0;
        for (auto* c : { &piece.left, &piece.right })
            for (float x : *c) if (std::isfinite (x)) peak = juce::jmax (peak, std::abs (x));
        if (piece.isEmpty() || ! (piece.sampleRate > 0) || peak < 1.0e-6f) return {};
        const auto id = piece.makeId();
        if (! kick::SampleStore::get().add (id, piece.left, piece.right, piece.sampleRate, Chameleon::maxSampleSeconds))
            juce::Logger::writeToLog (txt ("Chameleon: could not save sample to ") + kick::SampleStore::get().getFolder().getFullPathName());
        return id;
    }

    /** La zona de una muestra suelta, con su nota. */
    Zone zoneFor (const AudioPiece& piece)
    {
        Zone z;
        z.sample = 0;
        const auto named = readName (piece.name.toStdString());
        if (const auto p = findPitch (piece.left, piece.right, piece.sampleRate); p.hz > 0)
        {
            z.root = juce::jlimit (0, 127, juce::roundToInt (p.note()));
            z.tune = (float) juce::jlimit (-50.0, 50.0, 100.0 * (z.root - p.note()));
        }
        else if (named.note >= 0 && named.note < 128) z.root = named.note;
        return z;
    }
}

bool Chameleon::setSample (const AudioPiece& piece, juce::String& error)
{
    const auto id = store (piece);
    if (id.isEmpty()) { error = txt ("The source is silent."); return false; }
    Program p;
    // La forma de tocarla se queda como estaba: así se prueban varias seguidas
    if (shown.quick && ! shown.isEmpty()) { p.play = shown.play; p.divisions = shown.divisions; p.sensitivity = shown.sensitivity; }
    p.name = tidyName (piece.name);
    p.samples.push_back ({ id, {}, p.name });
    p.zones.push_back (zoneFor (piece));
    if (shown.quick && ! shown.zones.empty()) { p.zones[0].oneShot = shown.zones[0].oneShot; p.zones[0].group = shown.zones[0].group; }
    if (p.play == Program::Play::slice)
        p.slices = findHits (piece.left, piece.right, piece.sampleRate, p.sensitivity);
    setProgram (p, "Chameleon Sample");
    return true;
}

bool Chameleon::addSample (const AudioPiece& piece, int key, juce::String& error)
{
    if (shown.isEmpty() || shown.quick) return setSample (piece, error);
    const auto id = store (piece);
    if (id.isEmpty()) { error = txt ("The source is silent."); return false; }
    auto p = shown;
    auto z = zoneFor (piece);
    if (key >= 0) z.lowKey = z.highKey = z.root = key;
    else z.lowKey = z.highKey = z.root;
    if (key >= 0) z.tune = 0;
    z.sample = (int) p.samples.size();
    p.samples.push_back ({ id, {}, tidyName (piece.name) });
    p.zones.push_back (z);
    setProgram (p, "Add Zone");
    return true;
}

std::vector<int> Chameleon::findSlices (int divisions, float sensitivity) const
{
    const auto s = getSample (0);
    if (s == nullptr || shown.zones.empty()) return {};
    const auto& z = shown.zones.front();
    // Si la muestra es más corta de lo que dice la zona (se ha cambiado el archivo), el trozo puede quedarse en nada
    const int from = juce::jlimit (0, juce::jmax (0, s->length - 1), z.start), to = juce::jmax (from, z.end > 0 ? juce::jmin (z.end, s->length) : s->length);
    if (to - from < 64) return { from };
    std::vector<int> at;
    if (divisions > 0)
    {
        for (int i = 0; i < divisions; ++i)
        {
            const int here = from + (int) ((juce::int64) (to - from) * i / divisions);
            at.push_back (i == 0 ? here : nearestZero (*s, here, (int) (s->rate * 0.002)));
        }
        return at;
    }
    std::vector<float> l ((size_t) (to - from)), r (s->stereo ? l.size() : 0);
    for (int i = from; i < to; ++i) { l[(size_t) (i - from)] = s->at (0, i); if (s->stereo) r[(size_t) (i - from)] = s->at (1, i); }
    for (int h : findHits (l, r, s->rate, sensitivity)) at.push_back (from + h);
    if (at.size() > 92) at.resize (92);
    return at;
}

//==============================================================================
namespace
{
    /** El bucle que trae un WAV o un AIFF. false si no trae ninguno. */
    bool loopIn (const juce::AudioFormatReader& reader, Zone& z)
    {
        const auto& m = reader.metadataValues;
        if (m.getValue ("NumSampleLoops", "0").getIntValue() < 1 && ! m.containsKey ("Loop0Start")) return false;
        const auto a = m.getValue ("Loop0Start", "-1").getLargeIntValue(), b = m.getValue ("Loop0End", "-1").getLargeIntValue();
        if (a < 0 || b <= a + 8 || b >= reader.lengthInSamples) return false;
        z.loop = m.getValue ("Loop0Type", "0").getIntValue() == 1 ? Loop::alternate : z.loop == Loop::sustain ? Loop::sustain : Loop::forward;
        z.loopStart = (int) a;
        z.loopEnd = (int) b + 1;
        return true;
    }

    /** Un SFZ, listo para tocar. */
    Chameleon::ImportResult fromSfz (const juce::File& file, juce::AudioFormatManager& formats, const std::atomic<bool>& stop)
    {
        Chameleon::ImportResult result;
        const auto folder = file.getParentDirectory();
        const auto read = [&folder] (const std::string& name, std::string& text)
        {
            const auto f = folder.getChildFile (juce::String::fromUTF8 (name.c_str()));
            if (! f.existsAsFile() || f.getSize() > 40000000) return false;
            juce::MemoryBlock data;
            if (! f.loadFileAsData (data)) return false;
            text.assign (static_cast<const char*> (data.getData()), data.getSize());
            // Los hechos en Windows pueden venir en Latin-1
            if (! juce::CharPointer_UTF8::isValidString (text.c_str(), (int) text.size()))
            {
                juce::String s;
                for (char c : text) s += (juce::juce_wchar) (unsigned char) c;
                text = s.toStdString();
            }
            return true;
        };
        auto sfz = readSfz (file.getFileName().toStdString(), read);
        result.error = juce::String::fromUTF8 (sfz.error.c_str());
        result.pitched = result.asMade = true;
        auto& p = result.program;
        p.quick = false;
        p.name = file.getFileNameWithoutExtension();
        p.folder = folder.getFullPathName();
        p.switches = sfz.switches;
        for (auto& [k, n] : sfz.switchNames) p.switchNames[k] = juce::String::fromUTF8 (n.c_str());

        std::vector<int> index (sfz.samples.size(), -1);
        std::vector<std::unique_ptr<juce::AudioFormatReader>> readers;
        int missing = 0;
        for (size_t i = 0; i < sfz.samples.size() && ! stop.load(); ++i)
        {
            const auto path = juce::String::fromUTF8 (sfz.samples[i].path.c_str());
            const auto f = juce::File::isAbsolutePath (path) ? juce::File (path) : folder.getChildFile (path);
            std::unique_ptr<juce::AudioFormatReader> reader (f.existsAsFile() ? formats.createReaderFor (f) : nullptr);
            if (reader == nullptr) ++missing;
            // Las que faltan también se apuntan: así se pueden buscar después
            index[i] = (int) p.samples.size();
            p.samples.push_back ({ {}, f.isAChildOf (folder) ? f.getRelativePathFrom (folder) : f.getFullPathName(), f.getFileNameWithoutExtension() });
            // Solo la cabecera: con 1700 archivos abiertos a la vez, Windows se queja
            for (size_t k = 0; k < sfz.zones.size(); ++k)
            {
                auto& z = sfz.zones[k];
                if (z.sample != (int) i || reader == nullptr) continue;
                if (z.crossfade > 0) z.crossfade = (int) (z.crossfade * reader->sampleRate / 48000.0);
                if (sfz.loopFromFile[k]) loopIn (*reader, z);
            }
        }
        for (auto z : sfz.zones) { z.sample = index[(size_t) z.sample]; if (z.sample >= 0) p.zones.push_back (z); }
        const auto usual = [] (const char* id) { for (auto& s : makeSpecs()) if (s.id == id) return s.def; return 0.0f; };
        p.made = Made::take (p.zones, { usual ("chAmpA"), usual ("chAmpH"), usual ("chAmpD"), usual ("chAmpS") * 0.01f, usual ("chAmpR") });
        const auto fit = [] (float& x, const char* id) { for (auto& s : makeSpecs()) if (s.id == id && x >= 0) x = juce::jlimit (s.min, s.max, x); };
        fit (p.made.attack, "chAmpA");
        fit (p.made.hold, "chAmpH");
        fit (p.made.decay, "chAmpD");
        fit (p.made.release, "chAmpR");
        for (int k = 0; k < 128; ++k)
        {
            std::set<int> layers;
            for (auto& z : p.zones) { if (z.lowKey <= k && z.highKey >= k) layers.insert (z.lowVel); result.takes = juce::jmax (result.takes, z.seqLength); }
            result.layers = juce::jmax (result.layers, (int) layers.size());
            if (p.zones.size() > 3000) break;
        }
        result.unreadable = missing;
        if (missing > 0 && missing == (int) sfz.samples.size()) result.error = "The samples of this SFZ are not where it says.";
        if (! sfz.ignored.empty())
        {
            juce::StringArray names;
            for (auto& i : sfz.ignored) names.add (juce::String (i));
            result.note = "Not supported here: " + names.joinIntoString (", ");
        }
        return result;
    }
}

//==============================================================================
void Chameleon::import (const juce::Array<juce::File>& dropped, int articulation, std::function<void (ImportResult)> done)
{
    if (importing != nullptr) importing->store (true);
    auto stop = importing = std::make_shared<std::atomic<bool>> (false);
    loader->listening.addJob ([dropped, articulation, done, stop, safe = juce::WeakReference<Chameleon> (this)]
    {
        ImportResult result;
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        juce::Array<juce::File> files, sfz;
        bool fonts = false;                                         // vienen de un SoundFont: ya traen su orden
        constexpr int most = 4000;
        for (auto& f : dropped)
        {
            if (f.isDirectory())
            {
                for (const auto& e : juce::RangedDirectoryIterator (f, true, "*", juce::File::findFiles))
                {
                    if (e.getFile().hasFileExtension ("sfz") && sfz.size() < 300) sfz.add (e.getFile());
                    if (! stop->load() && files.size() < most && AudioEngine::isAudioFile (e.getFile()) && ! e.getFile().getFileName().startsWith ("._")) files.add (e.getFile());
                }
            }
            else if (f.hasFileExtension ("sfz")) sfz.add (f);
            else if (f.hasFileExtension ("sf2"))                    // sus instrumentos, como los SFZ de una carpeta
            {
                const auto made = Library::unpack (f, result.error, *stop);
                if (made.size() > 1) fonts = true;
                sfz.addArray (made);
            }
            else if (AudioEngine::isAudioFile (f)) files.add (f);
        }
        const auto deliver = [&]
        {
            result.chosen = articulation;
            juce::MessageManager::callAsync ([result, done, stop, safe]
            {
                auto* c = safe.get();
                if (c == nullptr || stop->load() || c->importing != stop) return;
                c->importing.reset();
                if (done) done (result);
            });
        };

        // Con un SFZ ya está repartido por quien la hizo; si hay varios, se elige como las articulaciones
        if (! sfz.isEmpty())
        {
            if (! fonts) std::sort (sfz.begin(), sfz.end(), [] (auto& a, auto& b) { return a.getFullPathName().compareNatural (b.getFullPathName()) < 0; });
            const int which = juce::jlimit (0, sfz.size() - 1, articulation);
            result = fromSfz (sfz[which], formats, *stop);
            if (sfz.size() > 1) for (auto& f : sfz) { result.stems.add (f.getFileNameWithoutExtension()); result.files.push_back (0); }
            deliver();
            return;
        }
        if (result.error.isNotEmpty() && files.isEmpty()) { deliver(); return; }
        std::sort (files.begin(), files.end(), [] (auto& a, auto& b) { return a.getFullPathName().compareNatural (b.getFullPathName()) < 0; });

        // La carpeta de la que cuelga todo
        juce::File base = files.isEmpty() ? juce::File() : files[0].getParentDirectory();
        for (auto& f : files) while (! f.isAChildOf (base) && base != base.getParentDirectory()) base = base.getParentDirectory();
        std::vector<ImportFile> names;
        for (auto& f : files) names.push_back ({ f.getRelativePathFrom (base).replaceCharacter ('\\', '/').toStdString(), -1 });

        const bool every = articulation == allArticulations;
        for (int i : every ? toListenAll (names) : toListen (names, articulation))
        {
            if (stop->load()) break;
            AudioPiece piece;
            if (! clipaudio::readFile (files[i], piece, 6.0)) continue;
            if (const auto p = findPitch (piece.left, piece.right, piece.sampleRate); p.hz > 0) names[(size_t) i].heard = p.note();
        }
        if (! stop->load())
        {
            const auto r = every ? arrangeAll (names) : arrange (names, articulation);
            result.canSwitch = r.whole > 1;
            result.program.switches = r.switches;
            for (auto& [k, n] : r.switchNames) result.program.switchNames[k] = juce::String::fromUTF8 (n.c_str());
            result.pitched = r.pitched;
            result.layers = r.layers;
            result.takes = r.takes;
            for (auto& s : r.stems) result.stems.add (juce::String::fromUTF8 (s.c_str()));
            result.files = r.files;
            auto& p = result.program;
            p.quick = false;
            p.folder = base.getFullPathName();
            p.name = base.getFileName();
            std::map<int, int> index;
            std::map<int, Zone> loops;                          // el bucle que traiga cada archivo
            for (auto z : r.zones)
            {
                if (index.count (z.sample) == 0)
                {
                    const auto& f = files.getReference (z.sample);
                    // Que se pueda abrir; leerla entera ya se hará
                    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
                    if (reader == nullptr || reader->lengthInSamples < 16) { ++result.unreadable; index[z.sample] = -1; continue; }
                    index[z.sample] = (int) p.samples.size();
                    p.samples.push_back ({ {}, f.getRelativePathFrom (base), f.getFileNameWithoutExtension() });
                    if (r.pitched) loopIn (*reader, loops[z.sample]);
                }
                if (index[z.sample] < 0) continue;
                if (const auto& own = loops[z.sample]; own.loop != Loop::off) { z.loop = own.loop; z.loopStart = own.loopStart; z.loopEnd = own.loopEnd; }
                z.sample = index[z.sample];
                p.zones.push_back (z);
            }
            if (p.zones.empty()) result.error = files.isEmpty() ? "No audio files found." : "None of the files could be read.";
        }
        deliver();
    });
}

bool Chameleon::importSource (const juce::File& f)
{
    juce::String error;
    if (f.hasFileExtension ("sfz"))
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        const std::atomic<bool> stop { false };
        const auto r = fromSfz (f, formats, stop);
        if (r.error.isNotEmpty() || r.program.zones.empty()) return false;
        apply (r);
    }
    else if (f.hasFileExtension (extension))    { if (! load (f, error)) return false; }
    else
    {
        AudioPiece piece;
        if (! clipaudio::readFile (f, piece, maxSampleSeconds) || ! setSample (piece, error)) return false;
    }
    finishLoading();
    return getNumMissing() == 0;
}

void Chameleon::apply (const ImportResult& r, bool newStep)
{
    if (r.program.zones.empty()) return;
    auto p = r.program;
    // Lo corto se mete en el proyecto; una librería se queda donde está
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    double seconds = 0;
    for (auto& ref : p.samples)
        if (std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (p.fileOf (ref))); reader != nullptr && seconds <= embeddedSeconds) seconds += (double) reader->lengthInSamples / juce::jmax (1.0, reader->sampleRate);
    if (seconds <= embeddedSeconds)
    {
        for (auto& ref : p.samples)
        {
            AudioPiece piece;
            if (! clipaudio::readFile (p.fileOf (ref), piece, maxSampleSeconds)) continue;
            if (const auto id = store (piece); id.isNotEmpty()) { ref.id = id; ref.path = {}; }
        }
        if (std::all_of (p.samples.begin(), p.samples.end(), [] (auto& x) { return x.path.isEmpty(); })) p.folder = {};
    }
    if (r.asMade && newStep)
    {
        // Un instrumento ya hecho suena como lo hicieron, no con el filtro del de antes
        if (auto* um = getUndoManager()) um->beginNewTransaction ("Chameleon Instrument");
        std::vector<float> plain;
        for (auto& spec : getSpecs()) plain.push_back (spec.def);
        // Y los de la envolvente, donde dice el instrumento: se ve lo que hace, y al moverlos cambia
        for (auto [i, x] : { std::pair { (int) ampA, p.made.attack }, { (int) ampH, p.made.hold }, { (int) ampD, p.made.decay }, { (int) ampS, p.made.sustain * 100.0f }, { (int) ampR, p.made.release } })
            if (x >= 0) plain[(size_t) i] = x;
        setAll (plain);
        newStep = false;
    }
    setProgram (p, "Chameleon Instrument", newStep);
}

//==============================================================================
juce::File Chameleon::libraryFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (appFolderName()).getChildFile ("Chameleon");
}

bool Chameleon::save (const juce::File& file, juce::String& error)
{
    error = {};
    if (shown.isEmpty()) { error = "There are no samples to save."; return false; }
    if (getNumLoading() > 0) finishLoading();
    auto p = shown;
    p.name = file.getFileNameWithoutExtension();
    const auto beside = file.getParentDirectory().getChildFile (p.name + " Samples");
    if (file.getParentDirectory().createDirectory().failed()) { error = "The folder could not be created."; return false; }
    // Las que van dentro del proyecto, a una carpeta a su lado; las de una librería, donde están
    std::set<juce::String> taken;
    for (size_t i = 0; i < p.samples.size(); ++i)
    {
        auto& ref = p.samples[i];
        if (ref.id.isEmpty()) { ref.path = p.fileOf (ref).getFullPathName(); continue; }
        const auto raw = kick::SampleStore::get().load (ref.id, projectFolder());
        if (raw == nullptr) { error = "\"" + ref.name + "\" is missing."; return false; }
        auto name = juce::File::createLegalFileName (ref.name.isNotEmpty() ? ref.name : "Sample " + juce::String ((int) i + 1)).trim();
        for (int n = 2; ! taken.insert (name.toLowerCase()).second; ++n) name = juce::File::createLegalFileName (ref.name).trim() + " " + juce::String (n);
        const auto to = beside.getChildFile (name + ".wav");
        if (beside.createDirectory().failed() || ! clipaudio::writeWav (to, raw->L, raw->R, raw->sr)) { error = to.getFullPathName() + " could not be written."; return false; }
        ref.id = {};
        ref.path = to.getRelativePathFrom (file.getParentDirectory()).replaceCharacter ('\\', '/');
    }
    p.folder = {};
    auto* o = new juce::DynamicObject();
    const juce::var all (o);
    o->setProperty ("format", "chameleon-instrument");
    o->setProperty ("version", 1);
    o->setProperty ("program", juce::JSON::parse (p.text()));
    auto* values = new juce::DynamicObject();
    for (int i = 0; i < numParams; ++i) values->setProperty (getSpecs()[(size_t) i].id, getParam (i).getCurrentExplicitValue());
    o->setProperty ("params", values);
    if (! file.replaceWithText (juce::JSON::toString (all), false, false, "\n")) { error = file.getFullPathName() + " could not be written."; return false; }
    return true;
}

/** Todos los mandos a la vez, dentro del paso de deshacer que esté abierto. */
void Chameleon::setAll (const std::vector<float>& to)
{
    struct Values final  : public juce::UndoableAction
    {
        te::Plugin::Ptr keep; Chameleon* c = nullptr; std::vector<float> before, after;
        void put (const std::vector<float>& x) { for (int i = 0; i < numParams; ++i) c->getParam (i).setParameter (x[(size_t) i], juce::sendNotificationSync); }
        bool perform() override { put (after); return true; }
        bool undo() override    { put (before); return true; }
    };
    auto values = std::make_unique<Values>();
    values->keep = this;
    values->c = this;
    values->after = to;
    for (int i = 0; i < numParams; ++i) values->before.push_back (getParam (i).getCurrentExplicitValue());
    if (auto* um = getUndoManager()) um->perform (values.release());
    else values->perform();
}

bool Chameleon::load (const juce::File& file, juce::String& error)
{
    error = {};
    juce::var v;
    if (file.getSize() > 40000000 || juce::JSON::parse (file.loadFileAsString(), v).failed() || v.getProperty ("format", {}).toString() != "chameleon-instrument") { error = file.getFileName() + " is not a Chameleon instrument."; return false; }
    auto p = Program::read (juce::JSON::toString (v.getProperty ("program", {}), true));
    if (p.isEmpty()) { error = file.getFileName() + " has no samples."; return false; }
    p.name = file.getFileNameWithoutExtension();
    p.folder = file.getParentDirectory().getFullPathName();
    ImportResult r;
    r.program = p;
    if (auto* um = getUndoManager()) um->beginNewTransaction ("Load Instrument");
    std::vector<float> values;
    const auto params = v.getProperty ("params", {});
    for (auto& spec : getSpecs())
    {
        const auto x = (float) (double) params.getProperty (spec.id, spec.def);
        values.push_back (std::isfinite (x) ? juce::jlimit (spec.min, spec.max, x) : spec.def);
    }
    setAll (values);
    adopt (r.program);
    apply (r, false);
    return true;
}

int Chameleon::locate (const juce::File& folder)
{
    std::multimap<juce::String, juce::File> found;
    for (const auto& e : juce::RangedDirectoryIterator (folder, true, "*", juce::File::findFiles))
        if (AudioEngine::isAudioFile (e.getFile())) found.insert ({ e.getFile().getFileName().toLowerCase(), e.getFile() });
    auto p = shown;
    int count = 0;
    for (size_t i = 0; i < p.samples.size() && i < slots.size(); ++i)
    {
        auto& ref = p.samples[i];
        if (! slots[i]->done.load() || slots[i]->sample != nullptr || ref.path.isEmpty()) continue;
        const auto wantedPath = ref.path.replaceCharacter ('\\', '/').toLowerCase(), name = wantedPath.fromLastOccurrenceOf ("/", false, false);
        // De las que se llaman igual, la que comparta más carpetas
        int best = -1;
        juce::File chosen;
        for (auto [it, end] = found.equal_range (name); it != end; ++it)
        {
            const auto a = juce::StringArray::fromTokens (wantedPath, "/", {}), b = juce::StringArray::fromTokens (it->second.getFullPathName().replaceCharacter ('\\', '/').toLowerCase(), "/", {});
            int same = 0;
            while (same < a.size() && same < b.size() && a[a.size() - 1 - same] == b[b.size() - 1 - same]) ++same;
            if (same > best) { best = same; chosen = it->second; }
        }
        if (best < 0) continue;
        ref.path = chosen.getFullPathName();
        ++count;
    }
    if (count > 0) setProgram (p, "Locate Samples");
    return count;
}

void Chameleon::embed()
{
    auto p = shown;
    for (auto& ref : p.samples)
    {
        if (ref.id.isNotEmpty()) continue;
        AudioPiece piece;
        if (! clipaudio::readFile (p.fileOf (ref), piece, maxSampleSeconds)) continue;
        if (const auto id = store (piece); id.isNotEmpty()) { ref.id = id; ref.path = {}; }
    }
    if (std::all_of (p.samples.begin(), p.samples.end(), [] (auto& x) { return x.path.isEmpty(); })) p.folder = {};
    setProgram (p, "Copy Samples to Project");
}

//==============================================================================
void Chameleon::prepare (double sr, int)
{
    if (edit.isRendering()) finishLoading();                    // al exportar no se espera a nadie después
    engine.prepare (sr);
    auto* m = claim();
    engine.setMap (m);
    using_.store (m);
}

void Chameleon::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0) return;
    numEvents = nextEvent = blockPosition = 0;
    if (panic.exchange (false)) engine.reset();

    if (auto* midi = fc.bufferForMidiMessages)
    {
        const auto add = [&] (Midi::Type type, int at, int channel, int noteNumber, float value_)
        {
            if (numEvents >= (int) events.size()) return;
            // En orden y sin pedir memoria: casi siempre ya vienen ordenados
            int i = numEvents++;
            for (; i > 0 && events[(size_t) i - 1].position > at; --i) events[(size_t) i] = events[(size_t) i - 1];
            events[(size_t) i] = { type, at, channel, noteNumber, value_ };
        };
        if (midi->isAllNotesOff) add (Midi::allNotesOff, 0, 1, 0, 0);
        if (const auto t = trial.load(); t != std::exchange (trialSeen, t))
        {
            const int zone = (int) ((t >> 8) & 0xffffff) - 1;
            add (zone >= 0 ? Midi::tryZone : Midi::stopTrying, 0, 1, juce::jmax (0, zone), (float) (t & 0xff) / 127.0f);
        }
        for (auto& m : *midi)
        {
            // Como el 4OSC de Tracktion: si el tiempo redondea al final del bloque, se queda en la última muestra
            const int at = juce::jlimit (0, fc.bufferNumSamples - 1, juce::roundToInt (m.getTimeStamp() * rate) - fc.bufferStartSample), ch = m.getChannel();
            if (m.isNoteOn())                   add (Midi::noteOn, at, ch, m.getNoteNumber(), m.getFloatVelocity());
            else if (m.isNoteOff())             add (Midi::noteOff, at, ch, m.getNoteNumber(), 0);
            else if (m.isPitchWheel())          add (Midi::bend, at, ch, 0, juce::jlimit (-1.0f, 1.0f, (float) (m.getPitchWheelValue() - 8192) / 8191.0f));
            else if (m.isChannelPressure())     add (Midi::press, at, ch, 0, (float) m.getChannelPressureValue() / 127.0f);
            else if (m.isAftertouch())          add (Midi::notePress, at, ch, m.getNoteNumber(), (float) m.getAfterTouchValue() / 127.0f);
            else if (m.isAllNotesOff())         add (Midi::allNotesOff, at, ch, 0, 0);
            else if (m.isAllSoundOff())         add (Midi::allSoundOff, at, ch, 0, 0);
            else if (m.isController())
            {
                const float v = (float) m.getControllerValue() / 127.0f;
                if (m.getControllerNumber() == 1)       add (Midi::wheel, at, ch, 0, v);
                else if (m.getControllerNumber() == 11) add (Midi::expression, at, ch, 0, v);
                else if (m.getControllerNumber() == 74) add (Midi::slide, at, ch, 0, v);
                else if (m.getControllerNumber() == 64) add (Midi::sustain, at, ch, 0, v);
            }
        }
    }
    Effect::applyToBuffer (fc);
    engine.publish (view);
}

void Chameleon::process (float* L, float* R, int n, const fx::BlockInfo& bi)
{
    for (int i = 0; i < numParams; ++i) now[(size_t) i] = value (i);
    if (wanted.load (std::memory_order_acquire) != engine.getMap())
    {
        auto* m = claim();
        engine.setMap (m);
        using_.store (m);
    }
    std::fill (L, L + n, 0.0f);
    std::fill (R, R + n, 0.0f);

    for (int done = 0; done < n;)
    {
        const int here = blockPosition + done;
        for (; nextEvent < numEvents && events[(size_t) nextEvent].position <= here; ++nextEvent) engine.handle (events[(size_t) nextEvent], now.data());
        const int m = nextEvent < numEvents ? std::min (n - done, events[(size_t) nextEvent].position - here) : n - done;
        engine.render (L + done, R + done, m, now.data(), { bi.bpm, bi.beat + done * bi.bpm / (60.0 * rate), bi.playing });
        done += m;
    }
    blockPosition += n;
}

void registerChameleon (te::Engine& e, AudioEngine& a)
{
    Chameleon::owner = &a;
    e.getPluginManager().createBuiltInType<Chameleon>();
}
}
