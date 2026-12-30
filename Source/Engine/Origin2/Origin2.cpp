#include "Origin2.h"
#include "Engine/Kick/KickSamples.h"
#include <BinaryData.h>

namespace valley::origin2
{
namespace
{
    fx::Unit unitFor (Shown s)
    {
        using U = fx::Unit;
        switch (s)
        {
            case Shown::percent:   return U::percent;
            case Shown::bipolar:   return U::bipolar;
            case Shown::dB:        return U::dB;
            case Shown::steps:     return U::steps;
            case Shown::semitones: return U::semitones;
            case Shown::cents:     return U::cents;
            case Shown::pan:       return U::pan;
            case Shown::degrees:   return U::degrees;
            case Shown::ms:        return U::ms;
            case Shown::hz:        return U::hz;
            case Shown::pitch:     return U::pitch;
            case Shown::choice:    return U::choice;
            case Shown::toggle:    return U::toggle;
            case Shown::count:     return U::count;
            case Shown::rate:      return U::perSecond;
            case Shown::slope:     return U::slope;
            case Shown::oddEven:   return U::oddEven;
            case Shown::plain:     return U::plain;
        }
        return U::plain;
    }

    /** Solo es para escuchar: no forma parte del sonido, así que ni se guarda en los presets ni cambia al pasar de A a B. */
    bool isSolo (int i)     { return i == subSolo || i == osc (0, oscSolo) || i == osc (1, oscSolo) || i == osc (2, oscSolo); }

    constexpr const char* patchFormat = "valley.origin2";
    constexpr int patchVersion = 1;

    /** Tracktion guarda los valores sin apuntarlos para deshacer: se apuntan aquí, todos juntos. */
    struct ManyValues final  : public juce::UndoableAction
    {
        struct Change { int index; float before, after; };
        ManyValues (Origin2& s, std::vector<Change> c)  : keep (&s), synth (s), changes (std::move (c)) {}
        bool perform() override     { for (auto& c : changes) synth.getParam (c.index).setParameter (c.after, juce::sendNotificationSync); return true; }
        bool undo() override        { for (auto& c : changes) synth.getParam (c.index).setParameter (c.before, juce::sendNotificationSync); return true; }
        int getSizeInUnits() override   { return (int) changes.size(); }

        te::Plugin::Ptr keep;
        Origin2& synth;
        std::vector<Change> changes;
    };
}

std::vector<fx::ParamSpec> makeSpecs()
{
    std::vector<fx::ParamSpec> list;
    for (auto& p : params())
    {
        fx::ParamSpec s;
        s.id = p.id;
        s.name = p.name;
        s.min = p.min;
        s.max = p.max;
        s.def = p.def;
        s.unit = unitFor (p.shown);
        s.centre = p.centre;
        for (auto& c : p.choices) s.choices.add (c);
        list.push_back (std::move (s));
    }
    return list;
}

//==============================================================================
/** Hace las tablas fuera del hilo de la interfaz: calcular una tarda más que un fotograma. Lo comparten todas las instancias. */
struct Origin2::Loader
{
    juce::ThreadPool pool { juce::ThreadPoolOptions().withThreadName ("Tablas de ORIGIN").withNumberOfThreads (1) };
    ~Loader()       { pool.removeAllJobs (true, 5000); }
};

struct Origin2::Grains
{
    juce::String id;
    int factory = 0;                                            // −1: es una muestra del usuario
    std::shared_ptr<const kick::Sample> raw;

    bool isMissing() const                  { return factory < 0 && raw == nullptr; }
    bool isReady() const                    { return factory >= 0 ? Textures::isReady (factory) : (raw == nullptr || ready.load (std::memory_order_acquire)); }
    /** La prepara quien llegue primero; los demás esperan. Nunca desde el hilo de audio. */
    std::shared_ptr<const Texture> get()
    {
        if (factory >= 0) return Textures::get (factory);
        if (raw == nullptr) return {};
        const juce::ScopedLock sl (lock);
        if (made == nullptr)
        {
            made = Texture::make (id.toStdString(), textureName (id).toStdString(), raw->L, raw->R, raw->sr, Texture::findRoot (raw->L, raw->R, raw->sr));
            ready.store (true, std::memory_order_release);
        }
        return made;
    }

private:
    juce::CriticalSection lock;
    std::shared_ptr<const Texture> made;
    std::atomic<bool> ready { false };
};

Origin2::Origin2 (te::PluginCreationInfo info)  : Effect (info, makeSpecs())
{
    quality.store (getQuality());
    for (int o = 0; o < numOscs; ++o) { refreshTable (o); refreshTexture (o); }
    refreshShapes();
    refreshDrawings();
    refreshInserts();
}

Origin2::~Origin2() = default;

/** Lo que sigue sonando al soltar: la nota y, si están puestos, los ecos y la reverb hasta −60 dB. Si la matriz los mueve, hasta donde pueda llevarlos. */
double Origin2::getTailLength() const
{
    auto& self = *const_cast<Origin2*> (this);
    const auto now_ = [&self] (int i) { return self.getParam (i).getCurrentValue(); };
    const auto most = [&] (int dest)
    {
        const int i = destParam (dest);
        const auto range = Range::of (origin2::params()[(size_t) i]);
        float more = 0;
        for (int k = 0; k < numRoutes; ++k)
            if (now_ (route (k, routeOn)) > 0.5f && juce::roundToInt (now_ (route (k, routeDest))) == dest) more += std::abs (now_ (route (k, routeAmount))) * 0.01f;
        return (double) (more > 0 ? range.from (std::min (1.0f, range.to (now_ (i)) + more)) : now_ (i));
    };
    const auto used = [&] (int on) { return now_ (fxp (on)) > 0.5f || self.getParam (fxp (on)).hasAutomationPoints(); };
    double seconds = now_ (env (0, envRelease)) * 0.001 + 0.3;
    if (used (dlyOn))
    {
        const double time = now_ (fxp (dlySync)) > 0.5f ? beatLengths[juce::roundToInt (now_ (fxp (dlyBeats)))] * 60.0 / std::max (20.0, edit.tempoSequence.getTempo (0)->getBpm()) : most (toDelayTime) * 0.001;
        const double back = std::min (0.98, 0.0098 * most (toDelayFeedback));
        seconds += std::min (Rack::longestDelay, time) * (1.0 + (back > 0.001 ? std::log (0.001) / std::log (back) : 0.0));
    }
    if (used (revOn)) seconds += most (toReverbDecay) * 0.001 + now_ (fxp (revPre)) * 0.001;
    for (int i = 0; i < numInserts; ++i)
        if (auto* p = getInsert (i); p != nullptr && used (insOn + i))
        {
            const auto* native = dynamic_cast<const fx::Effect*> (p);
            seconds += juce::jlimit (0.0, 30.0, native != nullptr ? native->tailSeconds() : p->getTailLength());
        }
    return juce::jlimit (0.05, 60.0, seconds);
}

void Origin2::restorePluginStateFromValueTree (const juce::ValueTree& v)
{
    Effect::restorePluginStateFromValueTree (v);
    for (auto* k : { &ids::table[0], &ids::table[1], &ids::table[2], &ids::texture[0], &ids::texture[1], &ids::texture[2], &ids::quality, &ids::presetName, &ids::presetPatch, &ids::macros, &ids::shapes, &ids::drawings, &ids::onB, &ids::otherSlot, &ids::beforeCompare })
        if (v.hasProperty (*k)) state.setProperty (*k, v[*k], nullptr);
        else state.removeProperty (*k, nullptr);
    if (v == state) return;
    for (int i = 0; i < numInserts; ++i) if (auto old = insertTree (i); old.isValid()) state.removeChild (old, nullptr);
    for (auto c : v)
        if (c.hasType (ids::insert))
        {
            auto copy = c.createCopy();
            te::EditItemID::remapIDs (copy, nullptr, edit);
            state.appendChild (copy, nullptr);
        }
    state.setProperty (ids::knobs, v.getProperty (ids::knobs, {}), nullptr);
}

void Origin2::valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& k)
{
    if (v == state)
    {
        for (int o = 0; o < numOscs; ++o)
        {
            if (k == ids::table[o])   refreshTable (o);
            if (k == ids::texture[o]) refreshTexture (o);
        }
        if (k == ids::quality) quality.store (getQuality());
        if (k == ids::shapes) refreshShapes();
        if (k == ids::drawings) refreshDrawings();
        if (k == ids::knobs)
        {
            refreshKnobs();
            if (running) handInserts (false);
        }
        Effect::valueTreePropertyChanged (v, k);
    }
}

//==============================================================================
juce::String Origin2::getTableId (int o) const              { return state.getProperty (ids::table[o], Factory::id (0)).toString(); }

void Origin2::setTableId (int o, const juce::String& id)
{
    if (id != getTableId (o)) state.setProperty (ids::table[o], id, getUndoManager());
}

bool Origin2::isLoadingTable (int o) const
{
    return shown[(size_t) o] == nullptr || juce::String (shown[(size_t) o]->id) != getTableId (o);
}

void Origin2::refreshTable (int o)
{
    // Una tabla que ya no existe (o de una versión posterior) suena como la primera; el nombre guardado no se toca
    const int index = juce::jmax (0, Factory::indexOf (getTableId (o).toStdString()));
    chosen[(size_t) o].store (index);

    if (Factory::isReady (index))
    {
        shown[(size_t) o] = Factory::get (index);
        wanted[(size_t) o].store (shown[(size_t) o].get());
        return;
    }

    loader->pool.addJob ([index, o, safe = juce::WeakReference<Origin2> (this)]
    {
        Factory::get (index);
        juce::MessageManager::callAsync ([o, safe] { if (auto* synth = safe.get()) synth->refreshTable (o); });
    });
}

void Origin2::finishLoading()
{
    for (int o = 0; o < numOscs; ++o)
    {
        Factory::get (chosen[(size_t) o].load());
        refreshTable (o);
        if (auto g = grains[(size_t) o]) g->get();
        refreshTexture (o);
    }
}

//==============================================================================
juce::String Origin2::getTextureId (int o) const            { return state.getProperty (ids::texture[o], Textures::id (0)).toString(); }

void Origin2::setTextureId (int o, const juce::String& id)
{
    if (id != getTextureId (o)) state.setProperty (ids::texture[o], id, getUndoManager());
}

juce::String Origin2::textureName (const juce::String& id)
{
    if (isSample (id)) return id.fromFirstOccurrenceOf ("|", false, false);
    const int index = Textures::indexOf (id.toStdString());
    return index >= 0 ? juce::String (Textures::name (index)) : id;
}

bool Origin2::isTextureMissing (int o) const
{
    const auto g = grains[(size_t) o];
    return g != nullptr && g->isMissing();
}

juce::StringArray Origin2::getSampleIds() const
{
    // También las del otro lado del A/B y las del preset al que se vuelve con Compare; y las que use lo que lleve dentro
    juce::StringArray list;
    for (auto p : getGuests()) if (auto* user = dynamic_cast<kick::SampleUser*> (p)) list.mergeArray (user->getSampleIds());
    const auto add = [&list] (const juce::String& id) { if (isSample (id)) list.addIfNotAlreadyThere (id.upToFirstOccurrenceOf ("|", false, false)); };
    for (int o = 0; o < numOscs; ++o) add (getTextureId (o));
    for (auto* k : { &ids::otherSlot, &ids::beforeCompare, &ids::presetPatch, &ids::original })
        if (const auto text = state.getProperty (*k, {}).toString(); text.isNotEmpty())
        {
            const auto patch = juce::JSON::parse (text);
            const auto textures = patch.getProperty ("textures", {}), effects = patch.getProperty ("inserts", {});
            for (int i = 0; i < textures.size(); ++i) add (textures[i].toString());
            for (int i = 0; i < effects.size(); ++i)
                if (auto* ids_ = effects[i].getProperty ("samples", {}).getArray()) for (auto& id : *ids_) list.addIfNotAlreadyThere (id.toString());
        }
    return list;
}

int Origin2::getDropOscillator() const
{
    auto& self = *const_cast<Origin2*> (this);
    const auto value_ = [&self] (int o, int p) { return self.getParam (osc (o, p)).getCurrentExplicitValue(); };
    for (int o = 0; o < numOscs; ++o) if (value_ (o, oscOn) > 0.5f && juce::roundToInt (value_ (o, oscEngine)) == granular) return o;
    for (int o = 0; o < numOscs; ++o) if (value_ (o, oscOn) < 0.5f) return o;
    return 0;
}

bool Origin2::setSample (int o, const AudioPiece& piece, juce::String& error)
{
    float peak = 0;
    for (auto* c : { &piece.left, &piece.right })
        for (float x : *c) if (std::isfinite (x)) peak = juce::jmax (peak, std::abs (x));
    if (piece.isEmpty() || ! (piece.sampleRate > 0) || peak < 1.0e-6f)
    {
        error = txt ("The source is silent.");
        return false;
    }
    const auto id = piece.makeId();
    if (! kick::SampleStore::get().add (id, piece.left, piece.right, piece.sampleRate, maxSampleSeconds))
        juce::Logger::writeToLog (txt ("ORIGIN: could not save sample to ") + kick::SampleStore::get().getFolder().getFullPathName());

    if (auto* um = getUndoManager()) um->beginNewTransaction (txt ("ORIGIN Sample"));
    setMany ({ { osc (o, oscOn), 1.0f }, { osc (o, oscEngine), (float) granular } }, {}, false);
    setTextureId (o, id + "|" + piece.name.removeCharacters ("|\r\n").trim().substring (0, 60));
    return true;
}

void Origin2::refreshTexture (int o)
{
    const auto id = getTextureId (o);
    auto& mine = grains[(size_t) o];
    if (mine == nullptr || mine->id != id || (mine->isMissing() && kick::SampleStore::get().getRevision() > 0))
    {
        auto next = std::make_shared<Grains>();
        next->id = id;
        // Una de fábrica que ya no existe suena como la primera; el nombre guardado no se toca
        next->factory = isSample (id) ? -1 : juce::jmax (0, Textures::indexOf (id.toStdString()));
        if (next->factory < 0)
            next->raw = kick::SampleStore::get().load (id.upToFirstOccurrenceOf ("|", false, false), edit.editFileRetriever ? kick::SampleStore::projectSamples (edit.editFileRetriever()) : juce::File());
        const juce::ScopedLock sl (grainsLock);
        // La de antes puede estar sonando ya, aunque no se haya llegado a enseñar
        if (mine != nullptr && mine->factory < 0 && mine->isReady())
            if (auto before = mine->get(); before != nullptr && std::none_of (kept.begin(), kept.end(), [&] (auto& k) { return k.texture == before; })) kept.push_back ({ before });
        mine = next;
    }
    if (mine->isReady()) { publishTexture (o, mine->get()); return; }

    loader->pool.addJob ([o, wantedGrains = mine, safe = juce::WeakReference<Origin2> (this)]
    {
        wantedGrains->get();
        juce::MessageManager::callAsync ([o, safe] { if (auto* synth = safe.get()) synth->refreshTexture (o); });
    });
}

void Origin2::publishTexture (int o, std::shared_ptr<const Texture> t)
{
    shownTexture[(size_t) o] = t;
    if (t != nullptr && Textures::indexOf (t->id) < 0 && std::none_of (kept.begin(), kept.end(), [&] (auto& k) { return k.texture == t; })) kept.push_back ({ t });
    wantedTexture[(size_t) o].store (t.get(), std::memory_order_release);
    if (waitingToHear == o && t != nullptr) audition (o);

    // Las que ya nadie pide se apuntan para que el audio diga cuándo las ha soltado; las tachadas se borran
    for (size_t i = kept.size(); i-- > 0;)
    {
        auto& k = kept[i];
        const auto* p = k.texture.get();
        const auto slot = std::find_if (leaving.begin(), leaving.end(), [p] (auto& x) { return x.load() == p; });
        if (std::any_of (wantedTexture.begin(), wantedTexture.end(), [p] (auto& w) { return w.load() == p; }))
        {
            if (slot != leaving.end()) slot->store (nullptr);
            k.leaving = false;
        }
        else if (! k.leaving)
        {
            if (auto empty = std::find_if (leaving.begin(), leaving.end(), [] (auto& x) { return x.load() == nullptr; }); empty != leaving.end()) { empty->store (p, std::memory_order_release); k.leaving = true; }
        }
        else if (slot == leaving.end()) kept.erase (kept.begin() + (std::ptrdiff_t) i);
    }
}

void Origin2::audition (int o)
{
    const auto t = shownTexture[(size_t) o];
    waitingToHear = t == nullptr && ! isTextureMissing (o) ? o : -1;
    if (t == nullptr) return;
    heardNext.store (t.get(), std::memory_order_relaxed);
    listening.store (true, std::memory_order_relaxed);
    heardSerial.fetch_add (1, std::memory_order_release);
}

void Origin2::stopAudition()
{
    waitingToHear = -1;
    heardNext.store (nullptr, std::memory_order_relaxed);
    heardSerial.fetch_add (1, std::memory_order_release);
}

/** Suma lo que se está escuchando. Entra y sale en 5 ms. */
void Origin2::renderAudition (float* L, float* R, int n)
{
    const float ramp = 1.0f / (float) (0.005 * rate);
    for (int i = 0; i < n; ++i)
    {
        // Una petición nueva espera a que la de antes se haya apagado
        const bool asked = heardSerial.load (std::memory_order_acquire) != heardSeen;
        if (heard == nullptr || (asked && heardGain <= 0))
        {
            if (! asked) return;
            heardSeen = heardSerial.load (std::memory_order_acquire);
            heard = heardNext.load (std::memory_order_relaxed);
            heardAt = 0;
            heardGain = 0;
            heardLeft = heard != nullptr && heard->sound != nullptr ? (int) (std::min (4.0, heard->sound->seconds()) * rate) : 0;
            if (heardLeft <= 0) { heard = nullptr; listening.store (false, std::memory_order_relaxed); return; }
        }
        const auto& sound = *heard->sound;
        heardGain = juce::jlimit (0.0f, 1.0f, heardGain + (asked || heardLeft <= (int) (0.005 * rate) ? -ramp : ramp));
        const int at = juce::jmin ((int) heardAt, sound.length - 1);
        const float t = (float) (heardAt - at);
        // Va normalizada a 0 dB: a la mitad suena como el resto
        const auto read = [&] (int c) { const float* x = sound.levels[0].data[c].data() + granite::Sound::pad + at; return 0.5f * heardGain * (x[0] + t * (x[1] - x[0])); };
        const float left = read (0);
        L[i] += left;
        R[i] += sound.stereo ? read (1) : left;
        heardAt += sound.sampleRate / rate;
        if (--heardLeft <= 0 || heardAt >= sound.length) { heard = nullptr; heardGain = 0; if (! asked) listening.store (false, std::memory_order_relaxed); }
    }
}

void Origin2::setQuality (int q)                            { state.setProperty (ids::quality, q, getUndoManager()); }

void Origin2::setMany (const std::vector<std::pair<int, float>>& wanted_, const juce::String& undoName, bool newStep)
{
    auto* um = getUndoManager();
    if (um != nullptr && newStep) um->beginNewTransaction (undoName);
    std::vector<ManyValues::Change> changes;
    for (auto [i, v] : wanted_)
        if (const float before = getParam (i).getCurrentExplicitValue(); before != v) changes.push_back ({ i, before, v });
    if (changes.empty()) return;
    auto action = std::make_unique<ManyValues> (*this, std::move (changes));
    if (um != nullptr) um->perform (action.release());
    else action->perform();
}

juce::String Origin2::getMacroName (int m) const
{
    const auto names = juce::StringArray::fromTokens (state.getProperty (ids::macros, {}).toString(), "|", {});
    return names[m].isNotEmpty() ? names[m] : "Macro " + juce::String (m + 1);
}

void Origin2::setMacroName (int m, const juce::String& name)
{
    auto names = juce::StringArray::fromTokens (state.getProperty (ids::macros, {}).toString(), "|", {});
    while (names.size() < numMacros) names.add ({});
    names.set (m, name.removeCharacters ("|\r\n").trim().substring (0, 14));
    const auto text = names.joinIntoString ("|");
    state.setProperty (ids::macros, text.containsOnly ("|") ? juce::String() : text, getUndoManager());
}

//==============================================================================
// Lo dibujado se guarda como texto, uno por LFO y separados por «|» (LfoCurve::text). Vacío: el de serie, un seno. Los primeros dibujos, de 32 puntos fijos, se siguen leyendo.
Origin2::Shape Origin2::shapeOf (int shape)
{
    constexpr float round = 0.188f;             // un cuarto de seno, a un 4 % como mucho
    switch (shape)
    {
        case triangle: return LfoCurve::of ({ { 0, 0 }, { 0.25f, 1 }, { 0.75f, -1 }, { 1, 0 } });
        case sawUp:    return LfoCurve::of ({ { 0, -1 }, { 1, 1 } });
        case sawDown:  return LfoCurve::of ({ { 0, 1 }, { 1, -1 } });
        case square:   return LfoCurve::of ({ { 0, 1 }, { 0.5f, 1 }, { 0.5f, -1 }, { 1, -1 } });
        case sampleHold:
        case smoothRandom:
        {
            // Al azar: unos pasos, siempre los mismos
            static constexpr float steps[] = { 0.6f, -0.35f, 0.9f, -0.8f, 0.15f, -0.1f, 0.7f, -0.55f };
            std::vector<LfoCurve::Point> all;
            for (int i = 0; i < 8; ++i)
            {
                all.push_back ({ (float) i / 8.0f, steps[i], 0 });
                if (shape == sampleHold) all.push_back ({ (float) (i + 1) / 8.0f, steps[i], 0 });
            }
            if (shape == smoothRandom) all.push_back ({ 1, steps[0], 0 });
            LfoCurve c;
            c.fill (all);
            return c;
        }
        default:       return LfoCurve::of ({ { 0, 0, round }, { 0.25f, 1, -round }, { 0.5f, 0, round }, { 0.75f, -1, -round }, { 1, 0 } });
    }
}

Origin2::Shape Origin2::getShape (int l) const
{
    LfoCurve c;
    if (! c.read (juce::StringArray::fromTokens (state.getProperty (ids::shapes, {}).toString(), "|", {})[l].toStdString())) return shapeOf (sine);
    return c;
}

void Origin2::setShape (int l, const Shape& shape, bool newStep)
{
    auto* um = getUndoManager();
    if (um != nullptr && newStep) um->beginNewTransaction (txt ("Edit LFO Shape"));
    auto list = juce::StringArray::fromTokens (state.getProperty (ids::shapes, {}).toString(), "|", {});
    while (list.size() < numLfos) list.add ({});
    list.set (l, shape == shapeOf (sine) ? juce::String() : juce::String (shape.text()));
    const auto all = list.joinIntoString ("|");
    state.setProperty (ids::shapes, all.containsOnly ("|") ? juce::String() : all, um);
}

// Los filtros dibujados, igual: uno por filtro, separados por «|» (FilterDrawing::text). Vacío: el de serie
FilterDrawing Origin2::getFilterDrawing (int f) const
{
    FilterDrawing d;
    if (! d.read (juce::StringArray::fromTokens (state.getProperty (ids::drawings, {}).toString(), "|", {})[f].toStdString())) return FilterDrawing::initial();
    return d;
}

void Origin2::setFilterDrawing (int f, const FilterDrawing& drawing, bool newStep)
{
    auto* um = getUndoManager();
    if (um != nullptr && newStep) um->beginNewTransaction ("Edit Filter Drawing");
    auto list = juce::StringArray::fromTokens (state.getProperty (ids::drawings, {}).toString(), "|", {});
    while (list.size() < numFilters) list.add ({});
    list.set (f, drawing == FilterDrawing::initial() ? juce::String() : juce::String (drawing.text()));
    const auto all = list.joinIntoString ("|");
    state.setProperty (ids::drawings, all.containsOnly ("|") ? juce::String() : all, um);
}

void Origin2::refreshDrawings()
{
    for (int f = 0; f < numFilters; ++f) engine.setDrawing (f, getFilterDrawing (f));
}

const std::vector<LfoShapes::Item>& LfoShapes::factory()
{
    static const auto list = []
    {
        std::vector<Item> items;
        const auto add = [&items] (const char* group, const char* name, std::vector<LfoCurve::Point> points, float loop = -1)
        {
            LfoCurve c;
            c.fill (std::move (points));
            for (int i = 0; loop >= 0 && i < c.size; ++i) if (std::abs (c.points[(size_t) i].x - loop) < 1.0e-5f) c.loop = i;
            items.push_back ({ name, group, c, {} });
        };
        for (auto [name, shape] : { std::pair { "Sine", (int) sine }, { "Triangle", (int) triangle }, { "Saw Up", (int) sawUp }, { "Saw Down", (int) sawDown }, { "Square", (int) square } }) items.push_back ({ name, "Basic", Origin2::shapeOf (shape), {} });
        add ("Basic", "Pulse 25 %", { { 0, 1 }, { 0.25f, 1 }, { 0.25f, -1 }, { 1, -1 } });
        // Para apartar el volumen o el filtro con el bombo
        add ("Duck", "Soft Pump", { { 0, -1, 0.35f }, { 0.6f, 1, 0 }, { 1, 1 } });
        add ("Duck", "Hard Pump", { { 0, -1, 0 }, { 0.12f, -1, -0.25f }, { 0.45f, 1, 0 }, { 1, 1 } });
        add ("Duck", "Late Swell", { { 0, -1, -0.45f }, { 1, 1 } });
        add ("Bass", "Talk", { { 0, -1, -0.2f }, { 0.2f, 1, 0.2f }, { 0.4f, -0.2f, 0.2f }, { 0.6f, 0.7f, 0.25f }, { 1, -1 } });
        add ("Bass", "Double Growl", { { 0, -1, 0.25f }, { 0.25f, 0.9f, -0.2f }, { 0.5f, -1, 0.25f }, { 0.65f, 1, 0.3f }, { 1, -1 } });
        add ("Bass", "Pluck and Hold", { { 0, 1, 0.55f }, { 0.35f, -0.4f, 0 }, { 0.8f, -0.4f, 0.2f }, { 1, -1 } });
        for (int n : { 4, 8, 16 })
        {
            std::vector<LfoCurve::Point> gate, stairs;
            for (int i = 0; i < n; ++i)
            {
                const float a = (float) i / (float) n, b = (float) (i + 1) / (float) n, half = 0.5f * (a + b), y = -1.0f + 2.0f * (float) i / (float) (n - 1);
                for (LfoCurve::Point p : { LfoCurve::Point { a, 1 }, { half, 1 }, { half, -1 }, { b, -1 } }) gate.push_back (p);
                stairs.push_back ({ a, y });
                stairs.push_back ({ b, y });
            }
            add ("Rhythm", ("Gate x" + std::to_string (n)).c_str(), gate);
            if (n < 16) add ("Rhythm", ("Stairs x" + std::to_string (n)).c_str(), stairs);
        }
        add ("Rhythm", "Dotted Pulses", { { 0, 1, 0.4f }, { 0.375f, -1 }, { 0.375f, 1, 0.4f }, { 0.75f, -1 }, { 0.75f, 1, 0.4f }, { 1, -1 } });
        add ("Envelope", "Hit, then Wobble", { { 0, 1, 0.5f }, { 0.4f, -0.6f, 0 }, { 0.55f, 0.1f, 0 }, { 0.7f, -0.6f, 0 }, { 0.85f, 0.1f, 0 }, { 1, -0.6f } }, 0.4f);
        add ("Envelope", "Rise, then Pulse", { { 0, -1, -0.3f }, { 0.5f, 1, 0.3f }, { 0.75f, 0, 0 }, { 0.75f, 1, 0.3f }, { 1, 0 } }, 0.5f);
        return items;
    }();
    return list;
}

juce::File LfoShapes::folder()      { return Presets::folder().getChildFile ("LFO Shapes"); }

std::vector<LfoShapes::Item> LfoShapes::user()
{
    std::vector<Item> items;
    auto files = folder().findChildFiles (juce::File::findFiles, false, juce::String ("*") + extension);
    std::sort (files.begin(), files.end(), [] (auto& a, auto& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });
    for (auto& f : files)
        if (LfoCurve c; f.getSize() < 65536 && c.read (f.loadFileAsString().trim().toStdString())) items.push_back ({ f.getFileNameWithoutExtension(), "User", c, f });
    return items;
}

bool LfoShapes::write (const juce::File& f, const LfoCurve& c, juce::String& error)
{
    if (f.getParentDirectory().createDirectory().wasOk() && f.replaceWithText (juce::String (c.text()) + "\n", false, false, "\n")) return true;
    error = "The shape could not be saved in " + f.getParentDirectory().getFullPathName();
    return false;
}

void Origin2::refreshShapes()
{
    for (int l = 0; l < numLfos; ++l) engine.setCurve (l, getShape (l));
}

//==============================================================================
juce::var Origin2::makePatch (bool whole) const
{
    auto* values = new juce::DynamicObject();
    const auto& specs = getSpecs();
    for (int i = 0; i < (int) specs.size(); ++i)
    {
        if (isSolo (i)) continue;
        const auto& s = specs[(size_t) i];
        const float v = const_cast<Origin2*> (this)->getParam (i).getCurrentExplicitValue();
        if (std::abs (v - s.def) > 1.0e-6f * (s.max - s.min)) values->setProperty (s.id, v);
    }
    juce::Array<juce::var> tables, textures;
    for (int o = 0; o < numOscs; ++o) { tables.add (getTableId (o)); textures.add (getTextureId (o)); }

    auto* patch = new juce::DynamicObject();
    patch->setProperty ("format", patchFormat);
    patch->setProperty ("version", patchVersion);
    patch->setProperty ("name", getPresetName());
    patch->setProperty ("tables", tables);
    if (std::any_of (textures.begin(), textures.end(), [] (auto& t) { return t.toString() != Textures::id (0); })) patch->setProperty ("textures", textures);
    if (const auto macros = state.getProperty (ids::macros, {}).toString(); macros.isNotEmpty())
        patch->setProperty ("macros", juce::StringArray::fromTokens (macros, "|", {}));
    if (const auto shapes = state.getProperty (ids::shapes, {}).toString(); shapes.isNotEmpty())
        patch->setProperty ("shapes", juce::StringArray::fromTokens (shapes, "|", {}));
    if (const auto drawings = state.getProperty (ids::drawings, {}).toString(); drawings.isNotEmpty())
        patch->setProperty ("filters", juce::StringArray::fromTokens (drawings, "|", {}));
    if (const auto inside = insertsPatch (whole); inside.size() > 0)
    {
        patch->setProperty ("inserts", inside);
        if (const auto moved = knobText(); moved.isNotEmpty()) patch->setProperty ("knobs", juce::StringArray::fromTokens (moved, "|", {}));
    }
    patch->setProperty ("params", juce::var (values));
    return juce::var (patch);
}

bool Origin2::applyPatch (const juce::var& patch, const juce::String& undoName, juce::String& note)
{
    note = {};
    if (patch.getProperty ("format", {}).toString() != patchFormat)
    {
        note = txt ("This is not an ORIGIN preset.");
        return false;
    }
    const auto values = patch.getProperty ("params", {}), tables = patch.getProperty ("tables", {}), textures = patch.getProperty ("textures", {});
    auto* um = getUndoManager();
    const auto& specs = getSpecs();
    std::vector<std::pair<int, float>> wantedValues;
    int known = 0;
    for (int i = 0; i < (int) specs.size(); ++i)
    {
        const auto& s = specs[(size_t) i];
        const auto given = values.getProperty (juce::Identifier (s.id), {});
        const bool has = given.isDouble() || given.isInt() || given.isInt64() || given.isBool();
        known += values.hasProperty (juce::Identifier (s.id)) ? 1 : 0;
        if (isSolo (i)) continue;
        wantedValues.push_back ({ i, has && std::isfinite ((double) given) ? juce::jlimit (s.min, s.max, (float) (double) given) : s.def });
    }
    setMany (wantedValues, undoName);
    for (int o = 0; o < numOscs; ++o)
    {
        auto id = tables.size() > o ? tables[o].toString() : juce::String (Factory::id (0));
        if (Factory::indexOf (id.toStdString()) < 0)
        {
            note << "Wavetable \"" << id << "\" is not available. ";
            id = Factory::id (0);
        }
        setTableId (o, id);

        auto audio = textures.size() > o ? textures[o].toString() : juce::String (Textures::id (0));
        if (! isSample (audio) && Textures::indexOf (audio.toStdString()) < 0)
        {
            note << "Grain texture \"" << audio << "\" is not available. ";
            audio = Textures::id (0);
        }
        setTextureId (o, audio);
        if (isTextureMissing (o)) note << "Sample \"" << textureName (audio) << "\" could not be found. ";
    }
    juce::StringArray macros;
    const auto given = patch.getProperty ("macros", {});
    for (int m = 0; m < numMacros; ++m) macros.add (m < given.size() ? given[m].toString().removeCharacters ("|\r\n").substring (0, 14) : juce::String());
    const auto names = macros.joinIntoString ("|");
    state.setProperty (ids::macros, names.containsOnly ("|") ? juce::String() : names, um);

    juce::StringArray shapes;
    const auto drawn_ = patch.getProperty ("shapes", {});
    for (int l = 0; l < numLfos; ++l) shapes.add (l < drawn_.size() ? drawn_[l].toString().retainCharacters ("#-0123456789 ").trim() : juce::String());
    const auto drawing = shapes.joinIntoString ("|");
    state.setProperty (ids::shapes, drawing.containsOnly ("|") ? juce::String() : drawing, um);

    juce::StringArray filters;
    const auto drawnFilters = patch.getProperty ("filters", {});
    for (int f = 0; f < numFilters; ++f) filters.add (f < drawnFilters.size() ? drawnFilters[f].toString().retainCharacters ("-0123456789 ").trim() : juce::String());
    const auto filterText = filters.joinIntoString ("|");
    state.setProperty (ids::drawings, filterText.containsOnly ("|") ? juce::String() : filterText, um);

    applyInserts (patch, note);

    auto* object = values.getDynamicObject();
    if (const int unknown = (object != nullptr ? object->getProperties().size() : 0) - known; unknown > 0)
        note << unknown << (unknown == 1 ? " setting was" : " settings were") << " made with a newer version and ignored.";
    note = note.trim();
    return true;
}

bool Origin2::loadPreset (const juce::var& patch, juce::String& note)
{
    if (! applyPatch (patch, txt ("Load ORIGIN Preset"), note)) return false;
    settleInserts();
    auto* um = getUndoManager();
    setMany ({ { osc (0, oscSolo), 0.0f }, { osc (1, oscSolo), 0.0f }, { osc (2, oscSolo), 0.0f }, { (int) subSolo, 0.0f } }, {}, false);
    state.removeProperty (ids::beforeCompare, um);
    state.setProperty (ids::presetName, patch.getProperty ("name", "Init").toString(), um);
    state.setProperty (ids::presetPatch, juce::JSON::toString (makePatch(), true), um);
    return true;
}

void Origin2::setPresetName (const juce::String& name)
{
    settleInserts();                            // recién guardado: así es como está
    state.setProperty (ids::presetName, name, getUndoManager());
    state.setProperty (ids::presetPatch, juce::JSON::toString (makePatch(), true), getUndoManager());
}

juce::String Origin2::soundText (const juce::var& p)
{
    juce::String text;
    for (auto* part : { "params", "tables", "textures", "shapes" }) text << juce::JSON::toString (p.getProperty (part, {}), true);
    if (p.hasProperty ("filters")) text << juce::JSON::toString (p["filters"], true);
    // Lo de dentro: los de Valley, por sus valores; un VST3, por si alguien lo ha tocado (dos veces seguidas puede no dar el mismo estado)
    const auto inside = p.getProperty ("inserts", {});
    for (int i = 0; i < inside.size(); ++i)
        if (const auto& w = inside[i]; w.isObject())
            text << i << w["type"].toString() << w["name"].toString() << (w.hasProperty ("changed") ? w["changed"].toString() : juce::JSON::toString (w["values"], true) + juce::JSON::toString (w.getProperty ("inside", {}), true));
    if (p.hasProperty ("knobs")) text << juce::JSON::toString (p["knobs"], true);
    return text;
}

bool Origin2::isEdited() const
{
    const auto now_ = makePatch (false);
    const auto text = state.getProperty (ids::presetPatch, {}).toString();
    if (text.getCharPointer() != readPreset.getCharPointer())
    {
        readPreset = text;
        const auto was = juce::JSON::parse (text);
        readPresetSound = was.isVoid() ? juce::String() : soundText (was);
    }
    if (readPresetSound.isEmpty())
    {
        // Recién puesto: el sonido de serie
        auto* object = now_["params"].getDynamicObject();
        bool changed = (object != nullptr && object->getProperties().size() > 0) || now_.hasProperty ("shapes") || now_.hasProperty ("filters") || now_.hasProperty ("inserts");
        for (int o = 0; o < numOscs; ++o) changed = changed || getTableId (o) != Factory::id (0) || getTextureId (o) != Textures::id (0);
        return changed;
    }
    return soundText (now_) != readPresetSound;
}

//==============================================================================
Recipe Origin2::getRecipe() const
{
    Recipe r;
    const auto parts = juce::StringArray::fromTokens (state.getProperty (ids::recipe, {}).toString(), " ", {});
    if (parts.size() == 3)
    {
        r.seed = (uint32_t) juce::jlimit ((juce::int64) 1, (juce::int64) 999999, parts[0].getLargeIntValue());
        r.amount = juce::jlimit (0.0f, 100.0f, parts[1].getFloatValue());
        r.locks = (unsigned) parts[2].getIntValue() & ((1u << numLocks) - 1);
    }
    return r;
}

void Origin2::storeRecipe (const Recipe& r, juce::UndoManager* um)
{
    state.setProperty (ids::recipe, juce::String (r.seed) + " " + juce::String (juce::roundToInt (r.amount)) + " " + juce::String (r.locks), um);
}

bool Origin2::isVaried() const
{
    const auto key = state.getProperty (ids::variation, {}).toString();
    return key.isNotEmpty() && key == juce::String::toHexString (soundText (makePatch (false)).hashCode64());
}

void Origin2::vary (const Recipe& recipe)
{
    auto* um = getUndoManager();
    const auto original = isVaried() ? juce::JSON::parse (state.getProperty (ids::original, {}).toString()) : makePatch();
    juce::String note;
    // Primero el original, y encima lo que cambia: todo, en el mismo paso
    applyPatch (original, "ORIGIN Variation", note);

    Sound s;
    for (int i = 0; i < numParams; ++i) s.params[(size_t) i] = getParam (i).getCurrentExplicitValue();
    std::array<std::shared_ptr<const Texture>, numOscs> alive;
    for (int o = 0; o < numOscs; ++o)
    {
        s.tables[(size_t) o] = juce::jmax (0, Factory::indexOf (getTableId (o).toStdString()));
        if (juce::roundToInt (s.params[(size_t) osc (o, oscEngine)]) == granular && s.params[(size_t) osc (o, oscOn)] > 0.5f)
            if (const auto g = grains[(size_t) o]) alive[(size_t) o] = g->get();                // si se está preparando, se espera
        s.textures[(size_t) o] = alive[(size_t) o].get();
    }
    for (int l = 0; l < numLfos; ++l) s.curves[(size_t) l] = getShape (l);
    for (int f = 0; f < numFilters; ++f) s.drawings[(size_t) f] = getFilterDrawing (f);

    const auto next = variation (s, recipe);
    std::vector<std::pair<int, float>> changed;
    for (int i = 0; i < numParams; ++i) if (next.params[(size_t) i] != s.params[(size_t) i]) changed.push_back ({ i, next.params[(size_t) i] });
    setMany (changed, {}, false);
    for (int o = 0; o < numOscs; ++o) if (next.tables[(size_t) o] != s.tables[(size_t) o]) setTableId (o, Factory::id (next.tables[(size_t) o]));

    storeRecipe (recipe, um);
    state.setProperty (ids::original, juce::JSON::toString (original, true), um);
    state.setProperty (ids::variation, juce::String::toHexString (soundText (makePatch (false)).hashCode64()), um);
}

void Origin2::backToOriginal()
{
    if (! isVaried()) return;
    auto* um = getUndoManager();
    juce::String note;
    applyPatch (juce::JSON::parse (state.getProperty (ids::original, {}).toString()), "ORIGIN: Original", note);
    state.removeProperty (ids::original, um);
    state.removeProperty (ids::variation, um);
}

//==============================================================================
/** El sonido de este lado, con el preset del que salió: el nombre y Compare van con cada uno. Con Compare puesto, el del usuario y no el que se oye. */
juce::String Origin2::makeSlot() const
{
    auto patch = isComparing() ? juce::JSON::parse (state[ids::beforeCompare].toString()) : makePatch();
    if (auto* o = patch.getDynamicObject()) o->setProperty ("loaded", state.getProperty (ids::presetPatch, {}).toString());
    return juce::JSON::toString (patch, true);
}

void Origin2::chooseSlot (bool b)
{
    if (b == isOnB()) return;
    auto* um = getUndoManager();
    const auto here = makeSlot();
    const auto there = juce::JSON::parse (state.getProperty (ids::otherSlot, {}).toString());
    juce::String note;
    // La primera vez el otro lado está vacío: empieza con una copia de este
    applyPatch (there.isVoid() ? juce::JSON::parse (here) : there, b ? "ORIGIN: B" : "ORIGIN: A", note);
    if (! there.isVoid())
    {
        const auto loaded = there.getProperty ("loaded", {}).toString();
        state.setProperty (ids::presetName, there.getProperty ("name", "Init").toString(), um);
        if (loaded.isNotEmpty()) state.setProperty (ids::presetPatch, loaded, um);
        else state.removeProperty (ids::presetPatch, um);
    }
    state.removeProperty (ids::beforeCompare, um);
    state.setProperty (ids::otherSlot, here, um);
    state.setProperty (ids::onB, b, um);
}

void Origin2::copyToOtherSlot()
{
    auto* um = getUndoManager();
    if (um != nullptr) um->beginNewTransaction (isOnB() ? "ORIGIN: Copy B to A" : "ORIGIN: Copy A to B");
    state.setProperty (ids::otherSlot, makeSlot(), um);
}

void Origin2::compare (bool on)
{
    if (on == isComparing()) return;
    auto* um = getUndoManager();
    juce::String note;
    if (on)
    {
        const auto mine = juce::JSON::toString (makePatch(), true);
        auto original = juce::JSON::parse (state.getProperty (ids::presetPatch, {}).toString());
        if (original.isVoid())
        {
            auto* init = new juce::DynamicObject();
            init->setProperty ("format", patchFormat);
            original = juce::var (init);
        }
        applyPatch (original, txt ("Compare with Preset"), note);
        state.setProperty (ids::beforeCompare, mine, um);
        return;
    }
    const auto mine = juce::JSON::parse (state.getProperty (ids::beforeCompare, {}).toString());
    applyPatch (mine, txt ("Back from Compare"), note);
    state.removeProperty (ids::beforeCompare, um);
}

//==============================================================================
void Origin2::prepare (double sr, int)
{
    // El audio está parado: las tablas entran ya, aunque haya que calcularlas (al exportar no puede faltar ninguna)
    engine.dropGuests();
    engine.setOversampling (quality.load() == 1 ? 4 : 2);
    engine.prepare (sr);
    // Y los efectos que lleva dentro, con él
    wantedChain.store (nullptr);
    for (auto& x : goneChains) x.store (nullptr);
    chains.clear();
    startInserts();
    for (int o = 0; o < numOscs; ++o)
    {
        auto* table = Factory::get (chosen[(size_t) o].load()).get();
        wanted[(size_t) o].store (table);       // si no, el primer bloque volvería a poner la de antes
        engine.setTable (o, table);

        // El audio de los granos, solo si hace falta: hacerlo tarda más
        std::shared_ptr<Grains> audio;
        { const juce::ScopedLock sl (grainsLock); audio = grains[(size_t) o]; }
        auto& motor = getParam (osc (o, oscEngine));
        if (audio != nullptr && (audio->isReady() || juce::roundToInt (motor.getCurrentValue()) == granular || motor.hasAutomationPoints()))
        {
            const auto t = audio->get();        // sigue vivo: `grains` o `kept` lo guardan
            wantedTexture[(size_t) o].store (t.get());
            engine.setTexture (o, t.get());
        }
    }
}

void Origin2::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0) return;

    numEvents = nextEvent = blockPosition = 0;
    context = &fc;                              // los de dentro miran aquí la hora de la canción
    if (panic.exchange (false)) engine.reset();
    if (const int q = quality.load(); true) engine.requestOversampling (q == 1 || (q == 2 && fc.isRendering) ? 4 : 2);

    if (auto* midi = fc.bufferForMidiMessages)
    {
        const auto add = [this] (const Midi& m)
        {
            if (numEvents >= (int) events.size()) return;
            // En orden y sin pedir memoria: casi siempre ya vienen ordenados
            int i = numEvents++;
            for (; i > 0 && events[(size_t) i - 1].position > m.position; --i) events[(size_t) i] = events[(size_t) i - 1];
            events[(size_t) i] = m;
        };
        if (midi->isAllNotesOff) add ({ Midi::allNotesOff, 0, 1, 0, 0 });
        for (auto& message : *midi)
        {
            // Como el 4OSC de Tracktion: si el tiempo redondea al final del bloque, se queda en la última muestra
            const int at = juce::jlimit (0, fc.bufferNumSamples - 1, juce::roundToInt (message.getTimeStamp() * rate) - fc.bufferStartSample);
            if (Midi m; Midi::read (message.getRawData(), message.getRawDataSize(), at, m)) add (m);
            if (const int size = message.getRawDataSize(); size > 0 && size <= 3)
            {
                auto& h = heardNotes[numHeard++ % heardNotes.size()];
                h.at = clock + at;
                h.size = size;
                std::copy_n (message.getRawData(), size, h.bytes);
            }
        }
    }

    Effect::applyToBuffer (fc);
    engine.publish (view, now.data());
    clock += fc.bufferNumSamples;
    context = nullptr;
}

void Origin2::process (float* L, float* R, int n, const fx::BlockInfo& bi)
{
    for (int i = 0; i < numParams; ++i) now[(size_t) i] = value (i);
    // En cada modelo de filtro Morph dice otra cosa: al cambiar de uno a otro va en seco, sin pasar por lo que hay en medio (el que se va se queda con el suyo)
    for (int f = 0; f < numFilters; ++f)
    {
        auto& [model, left] = switched[(size_t) f];
        if (const int m = choiceOf (flt (f, fltModel)); m != model) { if (model >= 0) left = (int) (0.04 * rate); model = m; }
        if (left > 0) { now[(size_t) flt (f, fltMorph)] = getParam (flt (f, fltMorph)).getCurrentValue(); left -= n; }
    }
    for (int o = 0; o < numOscs; ++o)
    {
        if (auto* t = wanted[(size_t) o].load (std::memory_order_acquire)) engine.setTable (o, t);
        engine.setTexture (o, wantedTexture[(size_t) o].load (std::memory_order_acquire));
    }
    engine.setGuests (wantedChain.load (std::memory_order_acquire));
    for (auto& x : goneChains)
        if (auto* c = x.load (std::memory_order_acquire); c != nullptr && ! engine.usesGuests (c)) x.compare_exchange_strong (c, nullptr);
    for (auto& x : leaving)
        if (auto* t = x.load (std::memory_order_acquire); t != nullptr && ! engine.usesTexture (t) && heard != t && heardSerial.load (std::memory_order_acquire) == heardSeen) x.compare_exchange_strong (t, nullptr);
    std::fill (L, L + n, 0.0f);
    std::fill (R, R + n, 0.0f);

    for (int done = 0; done < n;)
    {
        const int here = blockPosition + done;
        for (; nextEvent < numEvents && events[(size_t) nextEvent].position <= here; ++nextEvent) engine.handle (events[(size_t) nextEvent], now.data());
        const int m = nextEvent < numEvents ? std::min (n - done, events[(size_t) nextEvent].position - here) : n - done;
        engine.setPlace (here);
        engine.render (L + done, R + done, m, now.data(), { bi.bpm, bi.beat + done * bi.bpm / (60.0 * rate), bi.playing });
        done += m;
    }
    renderAudition (L, R, n);
    blockPosition += n;
}

void registerOrigin2 (te::Engine& e, AudioEngine& a)
{
    Origin2::owner = &a;
    // Las grabaciones de fábrica van dentro del programa
    Textures::setRecordings ([] (const std::string& id, std::vector<float>& l, std::vector<float>& r, double& sampleRate)
    {
        const bool piano = id == "piano";
        juce::FlacAudioFormat flac;
        std::unique_ptr<juce::AudioFormatReader> reader (flac.createReaderFor (new juce::MemoryInputStream (piano ? BinaryData::piano_flac : BinaryData::glasses_flac, (size_t) (piano ? BinaryData::piano_flacSize : BinaryData::glasses_flacSize), false), true));
        if (reader == nullptr) return false;
        const int n = (int) reader->lengthInSamples;
        juce::AudioBuffer<float> audio (2, n);
        if (! reader->read (&audio, 0, n, 0, true, true)) return false;
        l.assign (audio.getReadPointer (0), audio.getReadPointer (0) + n);
        r.assign (audio.getReadPointer (1), audio.getReadPointer (1) + n);
        sampleRate = reader->sampleRate;
        return true;
    });
    e.getPluginManager().createBuiltInType<Origin2>();
}

//==============================================================================
const std::vector<Presets::Item>& Presets::factory()
{
    static const auto list = []
    {
        std::vector<Item> items;
        const auto all = juce::JSON::parse (juce::String::fromUTF8 (BinaryData::Origin2Presets_json, BinaryData::Origin2Presets_jsonSize));
        if (auto* array = all.getArray())
            for (auto& p : *array)
                items.push_back ({ p["name"].toString(), p["category"].toString(), p["about"].toString(), p, {} });
        return items;
    }();
    return list;
}

juce::File Presets::folder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (appFolderName()).getChildFile ("ORIGIN");
}

std::vector<Presets::Item> Presets::user()
{
    std::vector<Item> items;
    auto files = folder().findChildFiles (juce::File::findFiles, true, juce::String ("*") + extension);
    std::sort (files.begin(), files.end(), [] (auto& a, auto& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });
    for (auto& f : files) items.push_back ({ f.getFileNameWithoutExtension(), "User", {}, {}, f });
    return items;
}

namespace
{
    constexpr juce::int64 largestPreset = 96 * 1024 * 1024;         // tres muestras de un minuto en estéreo caben

    /** Una muestra en un trozo de texto: FLAC de 24 bits, bajada si pasa de 0 dB, con su ganancia aparte. */
    juce::var pack (const kick::Sample& s)
    {
        const int channels = s.R.empty() ? 1 : 2, n = (int) s.L.size();
        float peak = 1;
        for (auto* c : { &s.L, &s.R }) for (float x : *c) peak = juce::jmax (peak, std::abs (x));
        juce::AudioBuffer<float> audio (channels, n);
        for (int c = 0; c < channels; ++c) audio.copyFrom (c, 0, c == 0 ? s.L.data() : s.R.data(), n, 1.0f / peak);
        juce::MemoryBlock block;
        {
            std::unique_ptr<juce::OutputStream> out = std::make_unique<juce::MemoryOutputStream> (block, false);
            juce::FlacAudioFormat flac;
            // FLAC no admite cualquier frecuencia: la de verdad va al lado
            auto writer = flac.createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (48000).withNumChannels (channels).withBitsPerSample (24));
            if (writer == nullptr || ! writer->writeFromAudioSampleBuffer (audio, 0, n)) return {};
        }
        auto* o = new juce::DynamicObject();
        o->setProperty ("rate", s.sr);
        o->setProperty ("gain", peak);
        o->setProperty ("flac", juce::Base64::toBase64 (block.getData(), block.getSize()));
        return juce::var (o);
    }

    /** Lo contrario, al almacén de Valley. Puede venir de cualquiera: lo que no tenga sentido no entra. */
    bool unpack (const juce::String& id, const juce::var& packed)
    {
        const double rate = packed.getProperty ("rate", 0.0), gain = packed.getProperty ("gain", 1.0);
        juce::MemoryOutputStream bytes;
        if (! (rate >= 4000 && rate <= 400000 && gain >= 1 && gain < 1000) || ! juce::Base64::convertFromBase64 (bytes, packed.getProperty ("flac", {}).toString())) return false;
        juce::FlacAudioFormat flac;
        std::unique_ptr<juce::AudioFormatReader> reader (flac.createReaderFor (new juce::MemoryInputStream (bytes.getMemoryBlock(), true), true));
        if (reader == nullptr || reader->lengthInSamples < 1 || reader->lengthInSamples > (juce::int64) (Origin2::maxSampleSeconds * rate) + 1 || reader->numChannels < 1 || reader->numChannels > 2) return false;
        juce::AudioBuffer<float> audio ((int) reader->numChannels, (int) reader->lengthInSamples);
        if (! reader->read (&audio, 0, audio.getNumSamples(), 0, true, true)) return false;
        audio.applyGain ((float) gain);
        const auto channel = [&] (int c) { return std::vector<float> (audio.getReadPointer (c), audio.getReadPointer (c) + audio.getNumSamples()); };
        kick::SampleStore::get().add (id, channel (0), audio.getNumChannels() > 1 ? channel (1) : std::vector<float>(), rate, Origin2::maxSampleSeconds);
        return true;
    }

    juce::StringArray samplesOf (const juce::var& patch)
    {
        juce::StringArray list;
        const auto textures = patch.getProperty ("textures", {});
        for (int i = 0; i < textures.size(); ++i)
            if (const auto id = textures[i].toString(); Origin2::isSample (id) && ! id.startsWithChar ('|')) list.addIfNotAlreadyThere (id.upToFirstOccurrenceOf ("|", false, false));
        // Y las que lleven los efectos de dentro (la respuesta de Estuario)
        const auto inside = patch.getProperty ("inserts", {});
        for (int i = 0; i < inside.size(); ++i)
            if (auto* ids = inside[i].getProperty ("samples", {}).getArray()) for (auto& id : *ids) if (juce::Identifier::isValidIdentifier (id.toString())) list.addIfNotAlreadyThere (id.toString());
        return list;
    }
}

juce::StringArray Presets::tagsOf (const juce::var& patch)
{
    const auto values = patch.getProperty ("params", {});
    const auto of = [&] (int i) { const auto& s = params()[(size_t) i]; return (float) (double) values.getProperty (juce::Identifier (s.id), s.def); };
    const auto option = [&] (int i) { return juce::roundToInt (of (i)); };
    juce::StringArray tags;
    for (int o = 0; o < numOscs; ++o)
    {
        if (of (osc (o, oscOn)) < 0.5f) continue;
        static constexpr const char* engines[] = { "Wavetable", "Granular", "Harmonic" }, * const mods[] = { "", "PM", "FM", "AM", "Ring", "Sync" };
        tags.addIfNotAlreadyThere (engines[juce::jlimit (0, 2, option (osc (o, oscEngine)))]);
        if (const int m = option (osc (o, oscModType)); m > 0 && m < numModTypes && of (osc (o, oscModAmount)) != 0) tags.addIfNotAlreadyThere (mods[m]);
        if (of (osc (o, oscUnison)) > 1.5f) tags.addIfNotAlreadyThere ("Unison");
        if (of (osc (o, oscFold)) > 0) tags.addIfNotAlreadyThere ("Fold");
    }
    if (of (subOn) > 0.5f) tags.add ("Sub");
    if (const int m = option (mode); m != poly) tags.add (m == mono ? "Mono" : "Legato");
    for (int f = 0; f < numFilters; ++f)
        if (of (flt (f, fltOn)) > 0.5f)
        {
            const int m = option (flt (f, fltModel));
            static constexpr const char* families[] = { "Ladder", "Analog Filter", "SVF", "SVF", "SVF", "SVF", "Dual Filter", "Filter EQ", "Formant", "Comb", "Flanger", "Phaser", "Resonator", "Digital Filter" };
            static_assert (std::size (families) == (size_t) Family::numFamilies);
            tags.addIfNotAlreadyThere (families[(int) modelInfo (m).family]);
        }
    if (of (satOn) > 0.5f) tags.add ("Saturated");
    for (int r = 0; r < numRoutes; ++r)
        if (of (route (r, routeOn)) > 0.5f && option (route (r, routeDest)) != noDest)
        {
            const int from = option (route (r, routeSource));
            if (from >= fromLfo && from < fromEnv) tags.addIfNotAlreadyThere ("LFO");
            if (from == fromSeq) tags.addIfNotAlreadyThere ("Sequencer");
            if (from == fromPressure || from == fromSlide) tags.addIfNotAlreadyThere ("MPE");
        }
    static constexpr const char* fxTags[] = { "Drive", "EQ", "Multiband", "Chorus", "Phaser", "Delay", "Reverb" };
    for (int k = 0; k < numOwnFx; ++k) if (of (fxp (fxOnParam[k])) > 0.5f) tags.add (fxTags[k]);
    const auto inside = patch.getProperty ("inserts", {});
    for (int i = 0; i < juce::jmin (numInserts, inside.size()); ++i)
        if (const auto name = inside[i].getProperty ("name", {}).toString(); name.isNotEmpty() && of (fxp (insOn + i)) > 0.5f) tags.addIfNotAlreadyThere (name);
    return tags;
}

juce::var Presets::read (const juce::File& f, juce::String& error)
{
    error = {};
    if (! f.existsAsFile())                         { error = f.getFileName() + " could not be found."; return {}; }
    if (f.getSize() > largestPreset)                 { error = f.getFileName() + " is too large to be a preset."; return {}; }
    juce::var patch;
    if (juce::JSON::parse (f.loadFileAsString(), patch).failed() || patch.getProperty ("format", {}).toString() != patchFormat)
    {
        error = f.getFileName() + " is not an ORIGIN preset.";
        return {};
    }
    // Las muestras que falten aquí, de dentro del archivo
    const auto samples = patch.getProperty ("samples", {});
    for (auto& id : samplesOf (patch))
        if (samples.hasProperty (juce::Identifier (id)) && kick::SampleStore::get().load (id, {}) == nullptr) unpack (id, samples[juce::Identifier (id)]);
    // El nombre es el del archivo: si alguien lo cambia fuera, manda ese
    if (auto* o = patch.getDynamicObject())
    {
        o->setProperty ("name", f.getFileNameWithoutExtension());
        o->removeProperty ("samples");
    }
    return patch;
}

bool Presets::write (const juce::File& f, const juce::var& patch, const juce::String& name, juce::String& error, const juce::File& projectSamples)
{
    error = {};
    juce::StringArray absent;
    auto copy = patch.clone();
    if (auto* o = copy.getDynamicObject())
    {
        o->setProperty ("name", name);
        auto* samples = new juce::DynamicObject();
        const juce::var held (samples);
        for (auto& id : samplesOf (patch))
        {
            const auto s = kick::SampleStore::get().load (id, projectSamples);
            const auto packed = s != nullptr ? pack (*s) : juce::var();
            if (packed.isObject()) samples->setProperty (juce::Identifier (id), packed); else absent.add (id);
        }
        if (samples->getProperties().size() > 0) o->setProperty ("samples", held);
    }
    // replaceWithText escribe aparte y cambia el nombre al final: si se corta a medias, el de antes sigue entero
    if (f.getParentDirectory().createDirectory().failed() || ! f.replaceWithText (juce::JSON::toString (copy), false, false, "\n"))
    {
        error = f.getFullPathName() + " could not be written.";
        return false;
    }
    if (! absent.isEmpty()) error = "Saved, but " + juce::String (absent.size()) + (absent.size() == 1 ? " sample was" : " samples were") + " not found and could not go inside the preset.";
    return true;
}
}
