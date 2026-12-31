#include "Origin2.h"
#include "Engine/AudioEngine.h"

/*
    Los efectos de la biblioteca dentro de la cadena de ORIGIN.

    Cada uno es un te::Plugin de verdad (así se guarda, se deshace, tiene su ventana y su protección si falla), pero no está en la lista de la pista: lo lleva ORIGIN en su estado,
    <ORIGININSERT slot="0"><PLUGIN …/></ORIGININSERT>, y lo toca él, en el sitio de la cadena que le toque. Lo que Tracktion hace con los plugins de las pistas (iniciarlos,
    guardarlos, avisarles de que la canción arranca…) aquí se lo pasa ORIGIN a los suyos.

    Los de Valley se tocan en los mismos trozos de 32 muestras que el resto de la cadena, sin retraso. Los VST3, en trozos seguidos de 64: muchos no llevan bien los bloques que
    cambian de tamaño; son 64 muestras de retardo, que se compensan como el suyo.
*/
namespace valley::origin2
{
namespace
{
    constexpr int chunk = 64;
    const juce::Identifier valuesId { "values" }, insideId { "inside" }, typeId { "type" }, nameId { "name" }, changedId { "changed" }, samplesId { "samples" }, tagId { "tag" }, binaryId { "base64" }, chunkId { "state" };

    /** Lo que es de este proyecto o de esta pantalla, y no del sonido. */
    bool isLocal (const juce::Identifier& i)
    {
        static const std::set<juce::String> names { "id", "type", "enabled", "process", "frozen", "quickParamName", "masterPluginID", "sidechainSourceID", "remapOnTempoChange", "windowX", "windowY", "windowLocked", "baseClassState" };
        return names.count (i.toString()) > 0;
    }
    bool isLocalTree (const juce::ValueTree& t)
    {
        static const std::set<juce::String> names { "AUTOMATIONCURVE", "MACROPARAMETERS", "MODIFIERASSIGNMENTS", "SIDECHAINCONNECTIONS", "FACEPLATE" };
        return names.count (t.getType().toString()) > 0;
    }

    /** Los valores de un árbol, por orden alfabético: el orden en que se tocaron no cambia el texto. */
    juce::var valuesOf (const juce::ValueTree& t, bool whole)
    {
        juce::StringArray names;
        for (int i = 0; i < t.getNumProperties(); ++i)
            if (const auto n = t.getPropertyName (i); ! isLocal (n) && (whole || n != chunkId)) names.add (n.toString());
        names.sort (false);
        auto* o = new juce::DynamicObject();
        juce::var held (o);
        for (auto& n : names)
        {
            auto v = t[juce::Identifier (n)];
            if (auto* block = v.getBinaryData()) { auto* b = new juce::DynamicObject(); b->setProperty (binaryId, block->toBase64Encoding()); v = juce::var (b); }
            o->setProperty (n, v);
        }
        return held;
    }

    juce::var insideOf (const juce::ValueTree& t)
    {
        juce::Array<juce::var> list;
        for (auto c : t)
        {
            if (isLocalTree (c)) continue;
            auto* o = new juce::DynamicObject();
            juce::var held (o);
            o->setProperty (tagId, c.getType().toString());
            o->setProperty (valuesId, valuesOf (c, true));
            if (const auto more = insideOf (c); more.size() > 0) o->setProperty (insideId, more);
            list.add (held);
        }
        return list;
    }

    void fillTree (juce::ValueTree& t, const juce::var& values, const juce::var& inside)
    {
        if (auto* o = values.getDynamicObject())
            for (auto& p : o->getProperties())
            {
                if (isLocal (p.name)) continue;
                if (p.value.isObject())
                {
                    juce::MemoryBlock block;
                    if (block.fromBase64Encoding (p.value.getProperty (binaryId, {}).toString())) t.setProperty (p.name, juce::var (std::move (block)), nullptr);
                }
                else if (! p.value.isArray()) t.setProperty (p.name, p.value, nullptr);
            }
        for (int i = 0; i < inside.size(); ++i)
            if (const auto tag = inside[i].getProperty (tagId, {}).toString(); juce::Identifier::isValidIdentifier (tag))
            {
                juce::ValueTree c { juce::Identifier (tag) };
                if (isLocalTree (c)) continue;
                fillTree (c, inside[i][valuesId], inside[i][insideId]);
                t.appendChild (c, nullptr);
            }
    }

    /** El estado de un plugin, a partir de lo que dice el preset. */
    juce::ValueTree treeOf (const juce::var& w)
    {
        juce::ValueTree t (te::IDs::PLUGIN);
        t.setProperty (te::IDs::type, w.getProperty (typeId, {}).toString(), nullptr);
        fillTree (t, w[valuesId], w[insideId]);
        return t;
    }

    /** Solo se meten efectos: los de Valley que se ofrecen, y VST3 que no sean instrumentos. */
    bool isOffered (const juce::String& xmlType)
    {
        for (auto& t : fx::getEffectTypes()) if (xmlType == t.xmlType) return true;
        return false;
    }
}

//==============================================================================
struct Origin2::Insert final  : public Guest
{
    Insert (Origin2& o, te::Plugin::Ptr p)
        : plugin (std::move (p)), native (dynamic_cast<fx::Effect*> (plugin.get())), external (dynamic_cast<te::ExternalPlugin*> (plugin.get())), owner (o)
    {
        // Sitio para las notas de un trozo: en el hilo de audio no se pide memoria
        for (int i = 0; i < 128; ++i) notes.addMidiMessage (juce::MidiMessage::noteOff (1, 0), 0.0, te::createUniqueMPESourceID());
        notes.clear();
    }
    ~Insert() override          { stop(); }

    // ── Desde la interfaz
    void start (double sampleRate)
    {
        stop();
        rate = sampleRate;
        if (external != nullptr) if (auto* p = external->getAudioPluginInstance()) p->setNonRealtime (owner.edit.isRendering());
        plugin->baseClassInitialise ({ te::TimePosition(), rate, chunk });
        ready = true;
        hears = external != nullptr && external->takesMidiInput();
        for (auto& b : box) std::fill (std::begin (b), std::end (b), 0.0f);
        filled = 0;
    }
    void stop()                 { if (std::exchange (ready, false)) plugin->baseClassDeinitialise(); }
    int delay() const
    {
        if (! ready) return 0;
        return native != nullptr ? native->latencyInSamples() : chunk + juce::jlimit (0, (int) (2.0 * rate), juce::roundToInt (plugin->getLatencySeconds() * rate));
    }
    juce::ValueTree tree() const        { return plugin->state.getParent(); }

    /** Los mandos de un VST3, en un número: para saber si alguien los ha tocado sin pedirle el estado entero, que puede tardar. */
    juce::int64 signature() const
    {
        juce::int64 h = 17;
        for (auto* p : plugin->getAutomatableParameters()) h = h * 31 + juce::roundToInt (p->getCurrentExplicitValue() * 10000.0f);
        return h;
    }
    /** Recién puesto, un VST3 todavía cambia algunos por su cuenta: lo del primer segundo no cuenta. already: si venía ya tocado. */
    void settle (bool already = false)
    {
        if (external == nullptr) return;
        if (already) tree().setProperty (ids::touched, true, nullptr); else tree().removeProperty (ids::touched, nullptr);
        settled = juce::Time::getMillisecondCounter() + 1000;
        base = signature();
    }
    bool isTouched()
    {
        if (external == nullptr) return false;
        if ((bool) tree().getProperty (ids::touched, false)) return true;
        const auto now_ = signature();
        if (juce::Time::getMillisecondCounter() < settled) { base = now_; return false; }
        return now_ != base;
    }
    void save()
    {
        if (isTouched()) tree().setProperty (ids::touched, true, nullptr);
        plugin->flushPluginStateToValueTree();
        // Lo que se le está moviendo desde la matriz: el VST3 guarda lo movido, y aquí va lo del usuario
        juce::StringArray held;
        for (auto& k : owner.knobs)
            if (k.param != nullptr && external != nullptr && k.param->getPlugin() == plugin.get()) held.add (juce::String (k.param->getCurrentExplicitValue(), 7) + " " + k.param->paramID);
        if (held.isEmpty()) tree().removeProperty (ids::held, nullptr);
        else tree().setProperty (ids::held, held.joinIntoString ("|"), nullptr);
    }
    void restoreHeld()
    {
        for (auto& item : juce::StringArray::fromTokens (tree().getProperty (ids::held, {}).toString(), "|", {}))
            if (auto p = plugin->getAutomatableParameterByID (item.fromFirstOccurrenceOf (" ", false, false))) p->setParameter (juce::jlimit (0.0f, 1.0f, item.getFloatValue()), juce::sendNotificationSync);
    }
    juce::var patch (bool whole)
    {
        if (whole) save();
        auto* o = new juce::DynamicObject();
        juce::var result (o);
        o->setProperty (typeId, plugin->getPluginType());
        o->setProperty (nameId, plugin->getName());
        o->setProperty (valuesId, valuesOf (plugin->state, whole));
        if (const auto inside = insideOf (plugin->state); inside.size() > 0) o->setProperty (insideId, inside);
        if (external != nullptr)
        {
            o->setProperty (changedId, isTouched());
            if (const auto held = tree().getProperty (ids::held, {}).toString(); held.isNotEmpty()) o->setProperty (ids::held, held);
        }
        if (auto* user = dynamic_cast<kick::SampleUser*> (plugin.get()))
            if (const auto list = user->getSampleIds(); ! list.isEmpty()) o->setProperty (samplesId, juce::var (juce::Array<juce::var> (list.begin(), list.size())));
        return result;
    }

    // ── En el hilo de audio
    void process (float* L, float* R, int n, int place) override
    {
        if (native != nullptr) return run (L, R, n, place);
        for (int i = 0; i < n; ++i)
        {
            std::swap (L[i], box[0][filled]);           // sale lo del trozo anterior, ya hecho
            std::swap (R[i], box[1][filled]);
            if (++filled < chunk) continue;
            filled = 0;
            run (box[0], box[1], chunk, place + i + 1 - chunk);
        }
    }
    void restart() override
    {
        plugin->reset();
        for (auto& b : box) std::fill (std::begin (b), std::end (b), 0.0f);
        filled = 0;
    }
    int rest() const override
    {
        // Los de Valley lo saben. De un VST3 no hay que fiarse: muchos dicen que no tienen cola, y son un delay
        return (int) (rate * (native != nullptr ? native->tailSeconds() : juce::jlimit (6.0f, 30.0f, tail.load (std::memory_order_relaxed))));
    }

    te::Plugin::Ptr plugin;
    fx::Effect* const native;
    te::ExternalPlugin* const external;
    bool ready = false;
    std::atomic<float> tail { 0 };

private:
    void run (float* L, float* R, int n, int place)
    {
        const auto* fc = owner.context;
        if (fc == nullptr) return;
        float* channels[] { L, R };
        juce::AudioBuffer<float> audio (channels, 2, n);
        const auto start = fc->editTime.getStart() + te::TimeDuration::fromSamples (place, rate);
        if (hears)
        {
            // Las notas que han llegado en este trozo: hay efectos que van con ellas
            notes.clear();
            const auto first = owner.clock + place;
            const unsigned total = owner.numHeard, most = (unsigned) owner.heardNotes.size();
            int room = 128;
            for (unsigned i = total > most ? total - most : 0; i < total && room > 0; ++i)
                if (const auto& h = owner.heardNotes[i % most]; h.at >= first && h.at < first + n) { notes.addMidiMessage (juce::MidiMessage (h.bytes, h.size, 0.0), (double) (h.at - first) / rate, source); --room; }
        }
        plugin->applyToBufferWithAutomation ({ &audio, 0, n, hears ? &notes : nullptr, 0.0, { start, te::TimeDuration::fromSamples (n, rate) }, fc->isPlaying, fc->isScrubbing, fc->isRendering, false });
    }

    Origin2& owner;
    double rate = 48000;
    float box[2][chunk] {};
    int filled = 0;
    bool hears = false;
    te::MidiMessageArray notes;
    const te::MPESourceID source = te::createUniqueMPESourceID();
    juce::int64 base = 0;
    juce::uint32 settled = 0;
};

/** Lo que toca el audio, de una pieza. Mientras vive, viven los efectos que lleva. */
struct Origin2::Chain final  : public GuestList
{
    struct Knob { te::AutomatableParameter::Ptr param; fx::Effect* native = nullptr; int index = -1; };
    void move (int t, float offset) override
    {
        const auto& k = knobs[(size_t) t];
        if (k.native != nullptr)        k.native->push (k.index, offset);
        else if (k.param != nullptr)    te::ExternalPlugin::valleyMove (*k.param, offset);
    }
    bool operator== (const Chain& c) const
    {
        for (size_t t = 0; t < knobs.size(); ++t) if (knobs[t].param != c.knobs[t].param) return false;
        return inserts == c.inserts && latency == c.latency;
    }

    std::array<std::shared_ptr<Insert>, numInserts> inserts;
    std::array<Knob, numGuestKnobs> knobs;
    bool leaving = false;
};

/** Otro contenido para un efecto que ya está puesto (al cargar un preset, al pasar de A a B…). */
struct Origin2::ContentChange final  : public juce::UndoableAction
{
    ContentChange (Origin2& o, int i, juce::var a, juce::var b)  : keep (&o), synth (o), slot ((size_t) i), before (std::move (a)), after (std::move (b)) {}
    bool perform() override             { give (after); return true; }
    bool undo() override                { give (before); return true; }
    int getSizeInUnits() override       { return 100; }

    void give (const juce::var& w)
    {
        const auto in = synth.inserts[slot];
        if (in == nullptr) return;
        const auto v = treeOf (w);
        const auto plugin = in->plugin;
        auto* native = dynamic_cast<fx::Effect*> (plugin.get());
        if (native != nullptr)
            for (int i = 0; i < native->getNumParams(); ++i)
            {
                const auto& s = native->getSpecs()[(size_t) i];
                native->getParam (i).setParameter (juce::jlimit (s.min, s.max, (float) v.getProperty (juce::Identifier (s.id), s.def)), juce::sendNotificationSync);
            }
        else
            for (int i = 0; i < v.getNumProperties(); ++i)
                if (const auto n = v.getPropertyName (i); n != te::IDs::type) plugin->state.setProperty (n, v[n], nullptr);
        plugin->restorePluginStateFromValueTree (v);
        auto parent = plugin->state.getParent();
        const auto held = w.getProperty (ids::held, {}).toString();
        if (held.isEmpty()) parent.removeProperty (ids::held, nullptr); else parent.setProperty (ids::held, held, nullptr);
        in->restoreHeld();
        in->settle ((bool) w.getProperty (changedId, false));
    }

    te::Plugin::Ptr keep;
    Origin2& synth;
    size_t slot;
    juce::var before, after;
};

//==============================================================================
juce::ValueTree Origin2::insertTree (int i) const
{
    for (auto c : state) if (c.hasType (ids::insert) && (int) c.getProperty (ids::slot, -1) == i) return c;
    return {};
}

te::Plugin* Origin2::getInsert (int i) const                    { return juce::isPositiveAndBelow (i, numInserts) && inserts[(size_t) i] != nullptr ? inserts[(size_t) i]->plugin.get() : nullptr; }

te::Plugin::Array Origin2::getGuests() const
{
    te::Plugin::Array list;
    for (auto& in : inserts) if (in != nullptr) list.add (in->plugin);
    return list;
}

juce::String Origin2::getFxName (int kind) const
{
    if (auto* p = getInsert (kind - fxInsert)) return p->getName();
    return fxName (kind);
}

int Origin2::getInsertLatency (int i) const                     { return inserts[(size_t) i] != nullptr ? inserts[(size_t) i]->delay() : 0; }

bool Origin2::isMissing (te::Plugin& p)
{
    auto* e = dynamic_cast<te::ExternalPlugin*> (&p);
    return e != nullptr && (e->isMissing() || e->getAudioPluginInstance() == nullptr);
}

void Origin2::refreshInserts()
{
    for (int i = 0; i < numInserts; ++i)
    {
        auto& mine = inserts[(size_t) i];
        const auto wanted_ = insertTree (i).getChildWithName (te::IDs::PLUGIN);
        if (mine != nullptr ? mine->plugin->state == wanted_ : ! wanted_.isValid()) continue;
        mine = nullptr;                                         // el que suene sigue vivo en su lista
        const auto type = wanted_[te::IDs::type].toString();
        if (! wanted_.isValid() || (type != te::ExternalPlugin::xmlTypeName && ! isOffered (type))) continue;
        auto p = edit.getPluginCache().getOrCreatePluginFor (wanted_);
        if (p == nullptr || p->isSynth()) continue;
        mine = std::make_shared<Insert> (*this, p);
        if (! edit.isLoading())
        {
            p->initialiseFully();
            mine->restoreHeld();
        }
        mine->settle ((bool) insertTree (i).getProperty (ids::touched, false));
        if (owner != nullptr) owner->watchPluginParameters (*p);
        if (running) mine->start (rate);
    }
    refreshKnobs();
    if (running) handInserts (true);
}

void Origin2::initialiseFully()
{
    Effect::initialiseFully();
    for (auto& in : inserts)
        if (in != nullptr)
        {
            in->plugin->initialiseFully();
            in->restoreHeld();
            in->settle ((bool) in->tree().getProperty (ids::touched, false));
            if (owner != nullptr) owner->watchPluginParameters (*in->plugin);
        }
    refreshKnobs();
}

void Origin2::refreshKnobs()
{
    const auto list = juce::StringArray::fromTokens (knobText(), "|", {});
    for (int t = 0; t < numGuestKnobs; ++t)
    {
        auto& k = knobs[(size_t) t];
        k = {};
        const auto id = list[t].fromFirstOccurrenceOf (" ", false, false);
        if (id.isEmpty()) continue;
        k.insert = juce::jlimit (0, numInserts - 1, list[t].getIntValue());
        if (auto* p = getInsert (k.insert)) k.param = p->getAutomatableParameterByID (id);
        if (k.param != nullptr && ! canModulate (*k.param)) k.param = nullptr;
    }
}

bool Origin2::canModulate (te::AutomatableParameter& p)
{
    if (auto* e = dynamic_cast<fx::Effect*> (p.getPlugin()))
    {
        for (int i = 0; i < e->getNumParams(); ++i)
            if (&e->getParam (i) == &p) { const auto unit = e->getSpecs()[(size_t) i].unit; return unit != fx::Unit::choice && unit != fx::Unit::toggle; }
        return false;
    }
    return te::ExternalPlugin::valleyCanMove (p);
}

void Origin2::handInserts (bool restart)
{
    auto next = std::make_shared<Chain>();
    for (int i = 0; i < numInserts; ++i)
        if (const auto& in = inserts[(size_t) i]; in != nullptr && in->ready)
        {
            in->tail = in->native != nullptr ? 0.0f : (float) in->plugin->getTailLength();
            next->inserts[(size_t) i] = in;
            next->guests[(size_t) i] = in.get();
            next->latency[(size_t) i] = in->delay();
        }
    for (int t = 0; t < numGuestKnobs; ++t)
    {
        const auto& k = knobs[(size_t) t];
        if (k.param == nullptr || next->inserts[(size_t) k.insert] == nullptr) continue;
        auto& to = next->knobs[(size_t) t];
        to.param = k.param;
        to.native = next->inserts[(size_t) k.insert]->native;
        for (int i = 0; to.native != nullptr && i < to.native->getNumParams(); ++i) if (&to.native->getParam (i) == k.param.get()) to.index = i;
    }
    auto* now_ = static_cast<Chain*> (wantedChain.load());
    if (now_ != nullptr && *now_ == *next) return;
    next->fit();
    chains.push_back (next);
    wantedChain.store (next.get(), std::memory_order_release);
    collectChains();
    if (std::exchange (late, next->late()) != next->late() && restart) edit.restartPlayback();
}

/** Con el audio parado y la frecuencia ya sabida. */
void Origin2::startInserts()
{
    running = true;
    for (auto& in : inserts) if (in != nullptr) in->start (rate);
    late = 0;
    handInserts (false);
    engine.setGuests (wantedChain.load());
}

void Origin2::collectChains()
{
    for (size_t i = chains.size(); i-- > 0;)
    {
        auto& c = *chains[i];
        if (&c == wantedChain.load()) continue;
        if (! c.leaving)
        {
            if (auto empty = std::find_if (goneChains.begin(), goneChains.end(), [] (auto& x) { return x.load() == nullptr; }); empty != goneChains.end()) { empty->store (&c, std::memory_order_release); c.leaving = true; }
        }
        else if (std::none_of (goneChains.begin(), goneChains.end(), [&c] (auto& x) { return x.load() == &c; })) chains.erase (chains.begin() + (std::ptrdiff_t) i);
    }
    if (chains.size() > 1) juce::Timer::callAfterDelay (250, [safe = juce::WeakReference<Origin2> (this)] { if (auto* s = safe.get()) s->collectChains(); });
}

void Origin2::initialiseWithoutStopping (const te::PluginInitialisationInfo& info)
{
    Effect::initialiseWithoutStopping (info);
    handInserts (false);                                        // un VST3 puede haber cambiado su retardo
}

void Origin2::deinitialise()
{
    // El audio ya no pasa por aquí
    running = false;
    engine.dropGuests();
    wantedChain.store (nullptr);
    for (auto& x : goneChains) x.store (nullptr);
    chains.clear();
    for (auto& in : inserts) if (in != nullptr) in->stop();
    Effect::deinitialise();
}

void Origin2::reset()
{
    Effect::reset();
    for (auto& in : inserts) if (in != nullptr && in->ready) in->plugin->reset();
}

void Origin2::midiPanic()
{
    panic.store (true);
    for (auto& in : inserts) if (in != nullptr) in->plugin->midiPanic();
}

void Origin2::trackPropertiesChanged()
{
    Effect::trackPropertiesChanged();
    if (auto* t = getOwnerTrack())
        for (auto& in : inserts)
            if (in != nullptr && in->external != nullptr)
                if (auto* p = in->external->getAudioPluginInstance()) p->updateTrackProperties ({ t->getName(), t->getColour().getARGB() });
}

void Origin2::flushPluginStateToValueTree()
{
    Effect::flushPluginStateToValueTree();
    for (auto& in : inserts) if (in != nullptr) in->save();
}

void Origin2::valueTreeChildAdded (juce::ValueTree& parent, juce::ValueTree& child)
{
    if (parent != state) return;                                // lo que pase dentro de uno de ellos es cosa suya
    Effect::valueTreeChildAdded (parent, child);
    if (child.hasType (ids::insert)) refreshInserts();
}

void Origin2::valueTreeChildRemoved (juce::ValueTree& parent, juce::ValueTree& child, int index)
{
    if (parent != state) return;
    Effect::valueTreeChildRemoved (parent, child, index);
    if (child.hasType (ids::insert)) refreshInserts();
}

//==============================================================================
int Origin2::addInsert (const juce::String& xmlType, juce::String& error, int instead)
{
    if (! isOffered (xmlType)) { error = "This effect can't go inside ORIGIN."; return -1; }
    if (auto* um = getUndoManager()) um->beginNewTransaction ("Add Effect to ORIGIN");
    auto p = edit.getPluginCache().createNewPlugin (xmlType, {});
    if (p == nullptr) { error = "The effect could not be created."; return -1; }
    // Existing sessions without muModel retain the original five-control circuit.
    if (xmlType == "valleyMutation")
        if (auto* fxUnit = dynamic_cast<fx::Effect*> (p.get()))
            fxUnit->startNewInstance();

    return putInsert (p, instead, error);
}

int Origin2::addInsert (const juce::PluginDescription& d, juce::String& error, int instead)
{
    if (d.isInstrument) { error = d.name + " is an instrument. Only effects fit in the chain."; return -1; }
    if (auto* um = getUndoManager()) um->beginNewTransaction ("Add " + d.name + " to ORIGIN");
    auto p = edit.getPluginCache().createNewPlugin (te::ExternalPlugin::create (edit.engine, d));
    if (p == nullptr || isMissing (*p))
    {
        error = d.name + " could not be opened.";
        if (auto* e = dynamic_cast<te::ExternalPlugin*> (p.get())) error << " " << e->getLoadError();
        return -1;
    }
    return putInsert (p, instead, error);
}

int Origin2::putInsert (te::Plugin::Ptr p, int instead, juce::String& error)
{
    int i = instead;
    if (i < 0) for (i = 0; i < numInserts && inserts[(size_t) i] != nullptr;) ++i;
    if (i >= numInserts) { error = juce::String (numInserts) + " effects are already in the chain. Remove or replace one."; return -1; }
    auto* um = getUndoManager();
    if (auto old = insertTree (i); old.isValid())
    {
        if (inserts[(size_t) i] != nullptr) inserts[(size_t) i]->save();         // al deshacer vuelve como estaba
        releaseKnobs (i);
        state.removeChild (old, um);
    }
    if (instead < 0)
    {
        // El último de la cadena
        std::array<float, numFxParams> now_ {};
        for (int k = 0; k < numFx; ++k) now_[(size_t) (fxSlot + k)] = getParam (fxp (fxSlot + k)).getCurrentExplicitValue();
        const auto order = Rack::orderOf (now_.data());
        std::vector<std::pair<int, float>> values { { fxp (insOn + i), 1.0f }, { fxp (insMix + i), 100.0f }, { fxp (fxLane + fxInsert + i), 0.0f }, { fxp (fxSlot + numFx - 1), (float) (fxInsert + i) } };
        int at = 0;
        for (int k : order) if (k != fxInsert + i) values.push_back ({ fxp (fxSlot + at++), (float) k });
        setMany (values, {}, false);
    }
    juce::ValueTree tree (ids::insert);
    tree.setProperty (ids::slot, i, nullptr);
    tree.appendChild (p->state, nullptr);
    state.addChild (tree, -1, um);
    if (inserts[(size_t) i] == nullptr) { state.removeChild (tree, um); error = p->getName() + " can't go inside ORIGIN."; return -1; }
    return i;
}

void Origin2::releaseKnobs (int i)
{
    std::vector<std::pair<int, float>> values;
    auto list = juce::StringArray::fromTokens (knobText(), "|", {});
    const auto forget = [&] (int dest)
    {
        for (int r = 0; r < numRoutes; ++r)
            if (juce::roundToInt (getParam (route (r, routeDest)).getCurrentExplicitValue()) == dest)
                for (auto [p, v] : { std::pair { (int) routeSource, 0.0f }, { routeDest, 0.0f }, { routeAmount, 0.0f }, { routeOn, 1.0f } }) values.push_back ({ route (r, p), v });
    };
    forget (toInsertMix + i);
    for (int t = 0; t < numGuestKnobs; ++t)
        if (t < list.size() && list[t].isNotEmpty() && list[t].getIntValue() == i) { forget (toGuest + t); list.set (t, {}); }
    setMany (values, {}, false);
    const auto text = list.joinIntoString ("|");
    state.setProperty (ids::knobs, text.containsOnly ("|") ? juce::String() : text, getUndoManager());
}

void Origin2::removeInsert (int i)
{
    auto tree = insertTree (i);
    if (! tree.isValid()) return;
    auto* um = getUndoManager();
    if (um != nullptr) um->beginNewTransaction ("Remove " + getFxName (fxInsert + i));
    if (inserts[(size_t) i] != nullptr) inserts[(size_t) i]->save();
    releaseKnobs (i);
    setMany ({ { fxp (insOn + i), 1.0f }, { fxp (insMix + i), 100.0f }, { fxp (fxLane + fxInsert + i), 0.0f } }, {}, false);
    state.removeChild (tree, um);
}

int Origin2::destFor (int insert, const te::AutomatableParameter& p, bool create)
{
    for (int t = 0; t < numGuestKnobs; ++t) if (knobs[(size_t) t].insert == insert && knobs[(size_t) t].param == &p) return toGuest + t;
    if (! create || p.paramID.containsChar ('|')) return noDest;
    // Uno libre: vacío, o que ya no lo mueva nada
    const auto used = [this] (int t) { for (int r = 0; r < numRoutes; ++r) if (juce::roundToInt (getParam (route (r, routeDest)).getCurrentExplicitValue()) == toGuest + t) return true; return false; };
    for (bool empty : { true, false })
        for (int t = 0; t < numGuestKnobs; ++t)
            if ((knobs[(size_t) t].insert < 0) == empty && ! used (t))
            {
                auto list = juce::StringArray::fromTokens (knobText(), "|", {});
                while (list.size() < numGuestKnobs) list.add ({});
                list.set (t, juce::String (insert) + " " + p.paramID);
                state.setProperty (ids::knobs, list.joinIntoString ("|"), getUndoManager());
                return knobs[(size_t) t].param == &p ? toGuest + t : (int) noDest;
            }
    return noDest;
}

juce::String Origin2::getDestName (int d) const
{
    if (d >= toGuest)
    {
        const auto& k = knobs[(size_t) (d - toGuest)];
        if (k.param != nullptr) return getFxName (fxInsert + k.insert) + " " + k.param->getParameterName();
    }
    else if (d >= toInsertMix && getInsert (d - toInsertMix) != nullptr) return getFxName (fxInsert + d - toInsertMix) + " Mix";
    return destNames()[(size_t) d];
}

//==============================================================================
juce::var Origin2::insertsPatch (bool whole) const
{
    juce::Array<juce::var> list;
    bool any = false;
    for (auto& in : inserts) { list.add (in != nullptr ? in->patch (whole) : juce::var()); any = any || in != nullptr; }
    return any ? juce::var (list) : juce::var();
}

void Origin2::settleInserts()                                   { for (auto& in : inserts) if (in != nullptr) in->settle(); }

void Origin2::applyInserts (const juce::var& patch, juce::String& note)
{
    auto* um = getUndoManager();
    const auto given = patch.getProperty ("inserts", {});
    const auto textOf = [] (const juce::var& w) { return juce::JSON::toString (w[valuesId], true) + juce::JSON::toString (w[insideId], true); };
    for (int i = 0; i < numInserts; ++i)
    {
        const auto w = i < given.size() ? given[i] : juce::var();
        const auto type = w.getProperty (typeId, {}).toString();
        const auto mine = inserts[(size_t) i];
        const auto is = [&] (const juce::Identifier& p) { return mine->plugin->state[p].toString() == w[valuesId].getProperty (p, {}).toString(); };
        if (mine != nullptr && type == mine->plugin->getPluginType())
        {
            const auto now_ = mine->patch (true);
            if (mine->external == nullptr || (is (te::IDs::uid) && is (te::IDs::name)))
            {
                // El mismo efecto: se queda puesto, con lo que diga el preset
                if (textOf (now_) != textOf (w))
                {
                    auto change = std::make_unique<ContentChange> (*this, i, now_, w);
                    if (um != nullptr) um->perform (change.release()); else change->perform();
                }
                continue;
            }
        }
        if (auto old = insertTree (i); old.isValid())
        {
            if (mine != nullptr) mine->save();
            state.removeChild (old, um);
        }
        if (type.isEmpty()) continue;
        const auto name = w.getProperty (nameId, type).toString();
        te::Plugin::Ptr p = type == te::ExternalPlugin::xmlTypeName || isOffered (type) ? edit.getPluginCache().createNewPlugin (treeOf (w)) : te::Plugin::Ptr();
        if (p == nullptr || p->isSynth())
        {
            note << "Effect \"" << name << "\" is not available. ";
            continue;
        }
        juce::ValueTree tree (ids::insert);
        tree.setProperty (ids::slot, i, nullptr);
        if (const auto held = w.getProperty (ids::held, {}).toString(); held.isNotEmpty()) tree.setProperty (ids::held, held, nullptr);
        if ((bool) w.getProperty (changedId, false)) tree.setProperty (ids::touched, true, nullptr);
        tree.appendChild (p->state, nullptr);
        state.addChild (tree, -1, um);
        if (isMissing (*p)) note << "\"" << name << "\" is not installed here: the sound goes through it unchanged, and its settings are kept. ";
    }
    juce::StringArray list;
    const auto wantedKnobs = patch.getProperty ("knobs", {});
    for (int t = 0; t < numGuestKnobs; ++t) list.add (t < wantedKnobs.size() ? wantedKnobs[t].toString().removeCharacters ("|\r\n") : juce::String());
    const auto text = list.joinIntoString ("|");
    state.setProperty (ids::knobs, text.containsOnly ("|") ? juce::String() : text, um);
}
}
