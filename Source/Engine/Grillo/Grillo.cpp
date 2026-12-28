#include "Grillo.h"
#include "GrilloSamples.h"

#include <set>

namespace valley::grillo
{
namespace
{
    const juce::Identifier selectedId ("selected");

    json::Value parseText (const juce::String& text)
    {
        json::Value v;
        return json::parse (text.toStdString(), v) ? v : json::Value();
    }

    /** Busca una clave y la crea si no está. */
    json::Value& member (json::Value& object, const std::string& key)
    {
        object.type = json::Value::Type::object;

        for (auto& [k, v] : object.obj)
            if (k == key) return v;

        return object.obj.emplace_back (key, json::Value()).second;
    }

    json::Value number (double x)
    {
        json::Value v;
        v.type = json::Value::Type::number;
        v.num = x;
        return v;
    }

    json::Value boolean (bool b)
    {
        json::Value v;
        v.type = json::Value::Type::boolean;
        v.b = b;
        return v;
    }

    json::Value string (const juce::String& t)
    {
        json::Value v;
        v.type = json::Value::Type::string;
        v.str = t.toStdString();
        return v;
    }

    json::Value* element (json::Value* list, size_t i)
    {
        return list != nullptr && list->isArray() && i < list->arr.size() ? &list->arr[i] : nullptr;
    }

    const json::Value* element (const json::Value* list, size_t i)
    {
        return list != nullptr && list->isArray() && i < list->arr.size() ? &list->arr[i] : nullptr;
    }

    json::Value* child (json::Value& object, const char* key)   { return const_cast<json::Value*> (object.get (key)); }

    bool isTrue (const json::Value& v, const char* key)
    {
        auto* x = v.get (key);
        return x != nullptr && ((x->isBool() && x->b) || (x->isNumber() && x->num != 0));
    }

    /** Un valor con su unidad, como lo escribe el original. */
    juce::String formatValue (const Param& p, double v)
    {
        const juce::String unit = txt (p.unit != nullptr ? p.unit : "");
        const juce::String sign = v > 0 ? "+" : "";

        if (p.numOptions > 0)
            return txt (p.options[juce::jlimit (0, p.numOptions - 1, juce::roundToInt (v))]);

        if (unit == "%")   return juce::String (juce::roundToInt (v * 100)) + "%";
        if (unit == "dB")  return sign + juce::String (v, 1) + "dB";
        if (unit == "s")   return v < 1 ? juce::String (juce::roundToInt (v * 1000)) + "ms" : juce::String (v, 2) + "s";
        if (unit == "ms")  return juce::String (v, v < 10 ? 1 : 0) + "ms";
        if (unit == "ct")  return sign + juce::String (juce::roundToInt (v)) + "ct";
        if (unit == "st")  return sign + (std::abs (v - std::round (v)) < 0.01 ? juce::String (juce::roundToInt (v)) : juce::String (v, 2)) + "st";

        if (unit == "Hz")
        {
            if (v < 0)       return "-" + formatValue (p, -v);
            if (v >= 1000)   return juce::String (v / 1000, v >= 10000 ? 1 : 2) + "k";
            return juce::String (v, v < 10 ? 2 : v < 100 ? 1 : 0) + "Hz";
        }

        if (p.curve == Curve::integer)
            return juce::String (juce::roundToInt (v)) + unit;

        return (p.bipolar() ? sign : juce::String()) + juce::String (v, 2) + unit;
    }

    const Param& volumeParam()                          { return masterParams[0]; }

    constexpr double maxSampledSeconds = 600;           // como el original

    juce::String punchName (int id)                     { return id > 0 && id <= numPunch ? txt (punchNames[id - 1]) : juce::String ("NO"); }

    /** Los nombres del original van en mayúsculas: en los menús de Valley, solo la primera. */
    juce::String readable (const juce::String& name)
    {
        // Los que allí van cortados para que quepan debajo de su mando
        static const std::pair<const char*, const char*> whole[] =
        {
            { "DRY/WET", "Dry/Wet" }, { "ARP", "Arp" }, { "FREE MS", "Free Time" }, { "LFO", "LFO" }, { "RES", "Resonance" }, { "ENV", "Envelope" }, { "VAR", "Variation" },
            { "DEPTH", "Depth" }, { "FEEDBACK", "Feedback" }, { "FREQ", "Frequency" }, { "MID FREQ", "Mid Frequency" }
        };

        for (auto& [from, to] : whole)
            if (name == txt (from))
                return txt (to);

        // toLowerCase no toca las letras con acento en Windows
        const auto lower = name.substring (1).toLowerCase().replaceCharacters (txt ("ÁÉÍÓÚÑ"), txt ("áéíóúñ"));
        return (name.substring (0, 1) + lower).replace ("l/r", "L/R");
    }

    /** Valores distintos de un mando por pasos; 0 si es continuo. */
    int statesOf (const Param& p)
    {
        return p.curve == Curve::lin || p.curve == Curve::exp ? 0 : juce::roundToInt (p.max - p.min) + 1;
    }

    /** Cambia si el modulador va por voces, y eso obliga a rehacer el sonido: no puede ir con una curva. */
    bool canAutomate (const Param& p)                   { return std::string_view (p.id) != "trig"; }

    /** En qué submenú va cada mando de un sonido. */
    struct SoundGroup { const char* menu; const char* section; int first, last; };

    constexpr SoundGroup soundGroups[] =
    {
        { "Sample", "", si::start, si::loop },             { "Engine", "", si::engine, si::engine },
        { "Engine", "Stretch", si::st_speed, si::st_size },   { "Engine", "Granular", si::gr_pos, si::gr_width },
        { "Engine", "Wavetable", si::wt_pos, si::wt_bend },   { "Engine", "FM", si::fm_pos, si::fm_fb },
        { "Engine", "Additive", si::ad_pos, si::ad_str },      { "Engine", "Physical", si::ph_decay, si::ph_dry },
        { "Engine", "Vocoder", si::vc_car, si::vc_dry },      { "Oscillator", "", si::osc_wave, si::osc_det },
        { "Filter", "", si::flt_type, si::flvl },            { "Filter", "Filter Envelope", si::fa, si::fr },
        { "Amplitude", "", si::aa, si::ar },                  { "Amplitude", "", si::vsens, si::poly },
        { "Arpeggiator", "", si::arp_on, si::arp_gate }
    };
}

//==============================================================================
/** Un mando de Valley. Los que van por pasos (patrón, punch-in, tipos, encendidos) no tienen valores intermedios. */
class Grillo::HostParam  : public te::AutomatableParameter
{
public:
    HostParam (Grillo& g, const juce::String& id, const juce::String& name, juce::Range<float> range, int numStates)
        : te::AutomatableParameter (id, name, g, juce::NormalisableRange<float> (range.getStart(), range.getEnd())),
          states (numStates), step (states > 1 ? range.getLength() / (float) (states - 1) : 0.0f)
    {
    }

    ~HostParam() override                               { notifyListenersOfDeletion(); }

    bool isDiscrete() const override                    { return step > 0; }
    int getNumberOfStates() const override              { return states; }
    float getValueForState (int i) const override       { return valueRange.start + (float) i * step; }
    int getStateForValue (float v) const override       { return step > 0 ? juce::roundToInt ((v - valueRange.start) / step) : 0; }
    float snapToState (float v) const override          { return step > 0 ? getValueForState (getStateForValue (v)) : v; }

    /** Tiene curva de automatización. Tracktion no da por activa la que solo tiene un punto (es un valor fijo). */
    void checkCurve()                                   { auto& c = getCurve(); hasCurve.store (c.getNumPoints() > 0 && ! c.bypass.get()); }
    std::atomic<bool> hasCurve { false };
    Target target;                                      // solo los que se crean al usarlos

private:
    const int states;
    const float step;
};

//==============================================================================
/** La entrada de audio de Valley. La tarjeta la deja aquí cuando ya ha sonado todo lo demás y Grillo la lee en el
    bloque siguiente, así que llega un bloque tarde. */
class Grillo::Input  : public juce::AudioIODeviceCallback
{
public:
    explicit Input (juce::AudioDeviceManager& d)        : devices (d) {}
    ~Input() override                                   { close(); }

    void open()
    {
        if (opened.load())
            return;

        for (auto& r : ring) r.resize (size);
        opened.store (true, std::memory_order_release);
        devices.addAudioCallback (this);
    }

    void close()                                        { if (opened.exchange (false)) devices.removeAudioCallback (this); }
    bool isOpen() const                                 { return opened.load (std::memory_order_acquire); }

    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut, int n, const juce::AudioIODeviceCallbackContext&) override
    {
        for (int ch = 0; ch < numOut; ++ch)
            if (out[ch] != nullptr)
                juce::FloatVectorOperations::clear (out[ch], n);

        const auto w = written.load (std::memory_order_relaxed);
        const float g = gain.load (std::memory_order_relaxed);
        const int channel[] = { left.load (std::memory_order_relaxed), right.load (std::memory_order_relaxed) };

        for (int c = 0; c < 2; ++c)
        {
            // Si solo hay una entrada, va a los dos lados
            const int ch = juce::jmin (channel[c], numIn - 1);
            const auto* x = ch >= 0 ? in[ch] : nullptr;

            for (int i = 0; i < n; ++i)
                ring[c][(w + (uint64_t) i) % size] = x != nullptr ? x[i] * g : 0.0f;
        }

        block.store (n, std::memory_order_relaxed);
        written.store (w + (uint64_t) n, std::memory_order_release);
    }

    void audioDeviceAboutToStart (juce::AudioIODevice*) override {}
    void audioDeviceStopped() override {}

    /** En el hilo de audio de Grillo. */
    void read (float* l, float* r, int n)
    {
        const auto end = written.load (std::memory_order_acquire);
        const auto last = (uint64_t) block.load (std::memory_order_relaxed);

        // Recién abierta, o Grillo llevaba un rato sin sonar: lo viejo se salta
        if (end - position > 2 * last + 2048)
            position = end - juce::jmin (end, last);

        const bool ready = end - position >= (uint64_t) n;

        for (int i = 0; i < n; ++i)
        {
            l[i] = ready ? ring[0][(position + (uint64_t) i) % size] : 0.0f;
            r[i] = ready ? ring[1][(position + (uint64_t) i) % size] : 0.0f;
        }

        if (ready)
            position += (uint64_t) n;
    }

    std::atomic<int> left { 0 }, right { 1 };
    std::atomic<float> gain { 1.0f };

private:
    static constexpr uint64_t size = 1 << 16;
    juce::AudioDeviceManager& devices;
    std::vector<float> ring[2];
    std::atomic<bool> opened { false };
    std::atomic<uint64_t> written { 0 };
    std::atomic<int> block { 0 };
    uint64_t position = 0;
};

//==============================================================================
const juce::Identifier& Grillo::partId (int part)
{
    static const auto ids = []
    {
        std::array<juce::Identifier, numParts> a;

        for (int i = 0; i < numTracks; ++i)   a[(size_t) (soundPart + i)] = juce::Identifier ("sound" + juce::String (i + 1));
        for (int i = 0; i < numPatterns; ++i) a[(size_t) (patternPart + i)] = juce::Identifier ("pattern" + juce::String (i + 1));

        a[masterPart] = juce::Identifier ("master");
        a[generalPart] = juce::Identifier ("general");
        return a;
    }();

    return ids[(size_t) part];
}

/** Lo que vale una parte que no está guardada. Los patrones vacíos no se guardan: serían 6 KB cada uno. */
juce::String Grillo::defaultPart (int part)
{
    if (part < patternPart)
        return "{\"name\":\"\",\"mode\":\"" + juce::String (part < 8 ? "mel" : "chop")
                 + "\",\"zones\":[],\"slices\":[0],\"p\":{},\"mods\":[],\"fx\":[],\"nid\":1,\"mute\":false,\"solo\":false}";

    if (part == masterPart)
        return "{\"name\":\"MASTER\",\"p\":{},\"mods\":[],\"fx\":[],\"nid\":1}";

    if (part == generalPart)
        return "{\"v\":2,\"name\":\"\",\"bpm\":120,\"swing\":0,\"metro\":false,\"cur\":0,\"chain\":[0],\"chainMode\":false,\"midi\":{}}";

    static const juce::String empty = []
    {
        const auto list = [] (const juce::String& item, int n)
        {
            juce::StringArray items;
            for (int i = 0; i < n; ++i) items.add (item);
            return "[" + items.joinIntoString (",") + "]";
        };

        const auto track = "{\"len\":16,\"speed\":3,\"steps\":" + list ("null", stepsPerTrack) + ",\"lanes\":{}}";
        return "{\"len\":0,\"tracks\":" + list (track, numTracks) + ",\"master\":{\"lanes\":{},\"fx\":" + list ("0", stepsPerTrack) + "}}";
    }();

    return empty;
}

//==============================================================================
Grillo::Grillo (te::PluginCreationInfo info)
    : te::Plugin (info), input (std::make_unique<Input> (engine.getDeviceManager().deviceManager))
{
    const auto add = [this] (const juce::String& id, const juce::String& name, juce::Range<float> range, bool whole, std::function<juce::String (float)> text)
    {
        return te::AutomatableParameter::Ptr (addHostParam (id, name, range, whole ? juce::roundToInt (range.getLength()) + 1 : 0, std::move (text)));
    };

    slots.resize ((size_t) maxSlots);
    hostValues.resize ((size_t) maxSlots);

    const auto decibels = [] (float n)                  { return formatValue (volumeParam(), pDen (volumeParam(), n)); };

    patternParam = add ("pattern", txt ("Pattern"), { 1.0f, (float) numPatterns }, true, [] (float v) { return juce::String (juce::roundToInt (v)); });
    punchParam = add ("punch", "Punch-in", { 0.0f, (float) numPunch }, true, [] (float v) { return punchName (juce::roundToInt (v)); });
    volumes[numTracks] = add ("volMaster", txt ("Master Volume"), { 0.0f, 1.0f }, false, decibels);

    for (int i = 0; i < numTracks; ++i)
        volumes[(size_t) i] = add ("vol" + juce::String (i + 1), "Volume " + juce::String (i + 1), { 0.0f, 1.0f }, false, decibels);

    for (int i = 0; i < maxHostMacros; ++i)
        macros[(size_t) i] = add ("macro" + juce::String (i + 1), "Macro " + juce::String (i + 1), { 0.0f, 1.0f }, false,
                                  [] (float v) { return juce::String (juce::roundToInt (v * 100)) + "%"; });

    // Nuevo: el proyecto con el que arranca el original
    if (! state.hasProperty (partId (generalPart)))
    {
        const auto demo = parseText (Library::getDemoProject());

        for (int part = 0; part < numParts; ++part)
        {
            const auto text = part < patternPart ? element (demo.get ("sounds"), (size_t) part)
                            : part < masterPart  ? element (demo.get ("patterns"), (size_t) (part - patternPart))
                            : part == masterPart ? demo.get ("master") : nullptr;

            if (text != nullptr)
                if (const auto s = utf8 (toText (*text)); s != defaultPart (part))
                    state.setProperty (partId (part), s, nullptr);
        }

        auto general = demo;
        std::erase_if (general.obj, [] (auto& kv) { return kv.first == "sounds" || kv.first == "patterns" || kv.first == "master"; });
        state.setProperty (partId (generalPart), utf8 (toText (general)), nullptr);
    }

    selected.store (juce::jlimit (-1, numTracks - 1, (int) state.getProperty (selectedId, 0)));

    for (int part = 0; part < numParts; ++part)
        loadPart (part);

    // Las curvas que trae el proyecto, con sus mandos
    juce::StringArray automated;

    for (const auto& child : state)
        if (child.hasType (te::IDs::AUTOMATIONCURVE) && child.getNumChildren() > 0)
            automated.add (child[te::IDs::paramID].toString());

    for (auto& id : automated)
        if (getAutomatableParameterByID (id) == nullptr)
            createOnDemand (id);

    libraryRevision = Library::get().getRevision();
    startTimerHz (30);
}

Grillo::~Grillo()
{
    notifyListenersOfDeletion();
    stopTimer();

    const auto remove = [this] (te::AutomatableParameter::Ptr& p) { p->removeListener (this); };
    remove (patternParam); remove (punchParam);
    for (auto& p : volumes) remove (p);
    for (auto& p : macros) remove (p);
    for (auto& p : onDemand) p->removeListener (this);

    input->close();
    delete nextAudition.load();
    delete oldAudition.load();
    delete playingAudition;
}

void registerGrillo (te::Engine& e)
{
    e.getPluginManager().createBuiltInType<Grillo>();
}

//==============================================================================
// El proyecto, por partes
juce::String Grillo::getPart (int part) const
{
    const std::lock_guard l (modelLock);
    return parts[(size_t) part].text;
}

uint32_t Grillo::getPartRevision (int part) const
{
    const std::lock_guard l (modelLock);
    return parts[(size_t) part].revision;
}

bool Grillo::setPart (int part, const juce::String& text, bool undoable)
{
    if (! juce::isPositiveAndBelow (part, (int) numParts) || ! parseText (text).isObject())
        return false;

    auto* const undo = undoable ? getUndoManager() : nullptr;

    if (text == defaultPart (part))
        state.removeProperty (partId (part), undo);
    else
        state.setProperty (partId (part), text, undo);

    if (undo == nullptr)
        edit.markAsChanged();                           // lo que se deshace ya lo marca

    loadPart (part);                                    // normalmente ya lo ha hecho el aviso del ValueTree
    return true;
}

void Grillo::loadPart (int part)
{
    const std::lock_guard l (modelLock);
    auto& p = parts[(size_t) part];
    const auto stored = state.getProperty (partId (part)).toString();
    const auto text = stored.isNotEmpty() ? stored : defaultPart (part);

    if (text == p.text)
        return;

    auto value = parseText (text);

    if (! value.isObject())
        return;                                         // se queda el que había

    p.text = text;
    p.value = std::move (value);
    ++p.revision;
    ++revision;
    paramsPending = true;

    if (live != nullptr)
        deliver (*live, part, false);
}

void Grillo::storePart (int part, bool undoable)
{
    const std::lock_guard l (modelLock);
    auto& p = parts[(size_t) part];
    p.text = utf8 (toText (p.value));
    ++p.revision;
    ++revision;
    paramsPending = true;
    state.setProperty (partId (part), p.text, undoable ? getUndoManager() : nullptr);

    if (! undoable)
        edit.markAsChanged();

    if (live != nullptr)
        deliver (*live, part, false);
}

juce::String Grillo::getProject() const
{
    const std::lock_guard l (modelLock);
    const auto list = [this] (int first, int n)
    {
        juce::StringArray items;
        for (int i = 0; i < n; ++i) items.add (parts[(size_t) (first + i)].text);
        return "[" + items.joinIntoString (",") + "]";
    };

    return parts[generalPart].text.upToLastOccurrenceOf ("}", false, false)
             + ",\"sounds\":" + list (soundPart, numTracks) + ",\"master\":" + parts[masterPart].text
             + ",\"patterns\":" + list (patternPart, numPatterns) + "}";
}

bool Grillo::setProject (const juce::String& text)
{
    const auto project = parseText (text);
    auto *sounds = project.get ("sounds"), *patterns = project.get ("patterns"), *master = project.get ("master");

    if (sounds == nullptr || ! sounds->isArray() || patterns == nullptr || ! patterns->isArray())
        return false;

    for (int i = 0; i < numTracks; ++i)
    {
        auto* v = element (sounds, (size_t) i);
        setPart (soundPart + i, v != nullptr && v->isObject() ? utf8 (toText (*v)) : defaultPart (soundPart + i));
    }

    for (int i = 0; i < numPatterns; ++i)
    {
        auto* v = element (patterns, (size_t) i);
        setPart (patternPart + i, v != nullptr && v->isObject() ? utf8 (toText (*v)) : defaultPart (patternPart + i));
    }

    setPart (masterPart, master != nullptr && master->isObject() ? utf8 (toText (*master)) : defaultPart (masterPart));

    auto general = project;
    std::erase_if (general.obj, [] (auto& kv) { return kv.first == "sounds" || kv.first == "patterns" || kv.first == "master"; });
    return setPart (generalPart, utf8 (toText (general)));
}

void Grillo::beginChange (const juce::String& what)
{
    edit.getUndoManager().beginNewTransaction ("Grillo: " + what);
}

void Grillo::restorePluginStateFromValueTree (const juce::ValueTree& v)
{
    for (int part = 0; part < numParts; ++part)
    {
        if (v.hasProperty (partId (part)))
            state.setProperty (partId (part), v.getProperty (partId (part)), getUndoManager());
        else if (v.hasProperty (partId (generalPart)))
            state.removeProperty (partId (part), getUndoManager());
    }

    if (v.hasProperty (selectedId))
        state.setProperty (selectedId, v.getProperty (selectedId), nullptr);
}

void Grillo::valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& id)
{
    if (v == state)
    {
        for (int part = 0; part < numParts; ++part)
            if (id == partId (part))
                loadPart (part);

        if (id == selectedId)
        {
            selected.store (juce::jlimit (-1, numTracks - 1, (int) state.getProperty (selectedId, 0)));
            ++revision;
        }
    }

    te::Plugin::valueTreePropertyChanged (v, id);
}

//==============================================================================
// Leer y cambiar cosas sueltas
juce::String Grillo::getProjectName() const
{
    const std::lock_guard l (modelLock);
    return utf8 (parts[generalPart].value.stringOr ("name", ""));
}

juce::String Grillo::getSoundName (int sound) const
{
    if (sound < 0)
        return txt ("MASTER");

    const std::lock_guard l (modelLock);
    const auto name = utf8 (parts[(size_t) (soundPart + sound)].value.stringOr ("name", ""));
    return name.isNotEmpty() ? name : "SOUND " + juce::String (sound + 1);
}

juce::StringArray Grillo::getSamplesOf (int sound) const
{
    const std::lock_guard l (modelLock);
    juce::StringArray ids;

    if (sound >= 0)
        if (auto* zones = parts[(size_t) (soundPart + sound)].value.get ("zones"))
            for (auto& z : zones->arr)
                if (const auto id = utf8 (z.stringOr ("sid", "")); id.isNotEmpty())
                    ids.addIfNotAlreadyThere (id);

    return ids;
}

juce::StringArray Grillo::getAllSamples() const
{
    juce::StringArray ids;

    for (int i = 0; i < numTracks; ++i)
        ids.mergeArray (getSamplesOf (i));

    return ids;
}

bool Grillo::setSampleOf (int sound, const AudioPiece& piece, juce::String& error)
{
    if (piece.isEmpty() || ! juce::isPositiveAndBelow (sound, numTracks))
    {
        error = txt ("Could not read the audio.");
        return false;
    }

    auto& library = Library::get();
    const auto id = piece.makeId();
    const auto name = piece.name.toUpperCase().substring (0, 24);

    Sample smp;
    smp.left = piece.left;
    smp.right = piece.right;
    smp.sampleRate = piece.sampleRate;
    const auto a = analyseForLibrary (smp);

    // El mismo trozo otra vez: ya está en la biblioteca, con su ficha
    if (library.load (id, getSamplesFolder()) == nullptr)
    {
        // La ficha, como la que escribe la página (App.addSample)
        const auto list = [] (const auto& values)
        {
            json::Value v;
            v.type = json::Value::Type::array;
            for (auto x : values) v.arr.push_back (number (x));
            return v;
        };

        json::Value info, key, feat;
        member (info, "id") = string (id);
        member (info, "name") = string (name);
        member (info, "sr") = number (piece.sampleRate);
        member (info, "dur") = number (a.dur);
        member (info, "src") = string ("VALLEY");
        member (info, "created") = number ((double) juce::Time::currentTimeMillis());
        member (info, "bpm") = number (a.bpm);

        if (a.keyRoot >= 0)
        {
            static const char* const notes[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            member (key, "root") = number (a.keyRoot);
            member (key, "minor") = boolean (a.keyMinor);
            member (key, "conf") = number (a.keyConfidence);
            member (key, "name") = string (juce::String (notes[a.keyRoot]) + (a.keyMinor ? " m" : ""));
        }

        member (info, "key") = key;
        member (info, "slices") = list (a.slices);

        for (auto& [what, x] : { std::pair<const char*, double> { "dur", a.dur }, { "rms", a.rms }, { "peak", a.peak }, { "centroid", a.centroid },
                                 { "flatness", a.flatness }, { "zcr", a.zcr }, { "attack", a.attack }, { "mx", a.mx }, { "my", a.my } })
            member (feat, what) = number (x);

        member (feat, "cat") = string (utf8 (a.category));
        member (info, "feat") = feat;
        member (info, "root") = number (a.root);
        member (info, "cents") = number (a.cents);
        member (info, "mini") = list (a.mini);

        if (! library.add (id, utf8 (toText (info)), piece.left, piece.right, piece.sampleRate))
            juce::Logger::writeToLog (txt ("Grillo: could not save sample to ") + library.getFolder().getFullPathName());
    }

    beginChange (txt ("audio in ") + getSoundName (sound));
    const std::lock_guard l (modelLock);
    auto& value = parts[(size_t) (soundPart + sound)].value;

    // Como App.assign: en melódico, con la nota del audio; en troceado, con sus cortes
    const auto mode = value.stringOr ("mode", "");
    const bool melodic = mode == "mel";
    json::Value zone, slices;
    member (zone, "sid") = string (id);
    member (zone, "root") = number (melodic ? a.root : 60);
    member (zone, "cents") = number (melodic ? a.cents : 0);
    member (zone, "lo") = number (0);
    member (zone, "hi") = number (127);
    member (zone, "vlo") = number (0);
    member (zone, "vhi") = number (127);

    // La página cambia la primera zona y deja las demás; aquí igual
    auto& all = member (value, "zones");
    all.type = json::Value::Type::array;
    if (all.arr.empty()) all.arr.push_back (zone); else all.arr[0] = zone;

    slices.type = json::Value::Type::array;
    if (mode == "chop") for (double x : a.slices) slices.arr.push_back (number (x)); else slices.arr.push_back (number (0));
    member (value, "slices") = slices;
    auto& p = member (value, "p");
    member (p, "start") = number (0);
    member (p, "len") = number (1);

    const auto old = utf8 (value.stringOr ("name", ""));

    if (old.isEmpty() || (old.startsWith ("SOUND ") && old.substring (6).containsOnly ("0123456789")) || (old.startsWith ("SONIDO ") && old.substring (7).containsOnly ("0123456789")))
        member (value, "name") = string (name.substring (0, 14));

    storePart (soundPart + sound);
    return true;
}

Grillo::Steps Grillo::getSteps (int sound, int pattern) const
{
    const std::lock_guard l (modelLock);
    Steps found;

    if (const auto* track = element (parts[(size_t) (patternPart + pattern)].value.get ("tracks"), (size_t) sound))
    {
        found.length = juce::jlimit (1, stepsPerTrack, (int) track->numberOr ("len", 16));

        if (const auto* steps = track->get ("steps"))
            for (size_t i = 0; i < steps->arr.size() && i < (size_t) stepsPerTrack; ++i)
                if (steps->arr[i].isObject())
                    found.notes |= (uint64_t) 1 << i;
    }

    return found;
}

bool Grillo::isPatternEmpty (int pattern) const
{
    for (int i = 0; i < numTracks; ++i)
        if (getSteps (i, pattern).notes != 0)
            return false;

    return true;
}

bool Grillo::getFlag (int sound, const char* id) const
{
    const std::lock_guard l (modelLock);
    return sound >= 0 && isTrue (parts[(size_t) (soundPart + sound)].value, id);
}

void Grillo::setFlag (int sound, const char* id, bool on)
{
    const std::lock_guard l (modelLock);

    if (sound < 0 || getFlag (sound, id) == on)
        return;

    member (parts[(size_t) (soundPart + sound)].value, id) = boolean (on);
    storePart (soundPart + sound);
}

bool Grillo::isChainOn() const
{
    const std::lock_guard l (modelLock);
    return isTrue (parts[generalPart].value, "chainMode");
}

void Grillo::setChainOn (bool on)
{
    const std::lock_guard l (modelLock);

    if (isChainOn() == on)
        return;

    member (parts[generalPart].value, "chainMode") = boolean (on);
    storePart (generalPart);
}

std::vector<int> Grillo::getChain() const
{
    const std::lock_guard l (modelLock);
    std::vector<int> chain;

    if (const auto* c = parts[generalPart].value.get ("chain"))
        for (auto& p : c->arr)
            if (p.isNumber())
                chain.push_back (juce::jlimit (0, numPatterns - 1, (int) p.num));

    return chain;
}

Grillo::Found Grillo::findParam (const ParamRef& ref)
{
    Found f;
    f.part = ref.sound < 0 ? (int) masterPart : soundPart + ref.sound;

    if (f.part >= masterPart + 1 || (ref.sound >= numTracks))
        return {};

    auto& holder = parts[(size_t) f.part].value;
    const auto id = ref.id.toStdString();
    const auto dot = id.find ('.');

    if (dot == std::string::npos)
    {
        const auto& list = ref.sound < 0 ? masterParams : soundParams;
        const int i = list.indexOf (id);
        if (i < 0) return {};
        f.param = &list[i];
        f.values = &member (holder, "p");
        return f;
    }

    const auto module = findModule (ref.sound, utf8 (id.substr (0, dot)));
    const int i = module.params != nullptr ? module.params->indexOf (id.substr (dot + 1)) : -1;
    if (i < 0) return {};
    f.param = &(*module.params)[i];
    f.values = &member (*module.value, "p");
    return f;
}

Grillo::Module Grillo::findModule (int sound, const juce::String& id)
{
    const bool isFx = id.startsWithChar ('f');
    auto* list = child (parts[(size_t) (sound < 0 ? (int) masterPart : soundPart + sound)].value, isFx ? "fx" : "mods");
    const int owner = id.substring (1).getIntValue();

    if (list == nullptr || ! list->isArray())
        return {};

    for (auto& o : list->arr)
    {
        if ((int) o.numberOr ("id", -1) != owner)
            continue;

        const auto type = o.stringOr ("type", "");

        if (isFx) { for (auto& t : fxTypes)  if (type == t.id) return { &o, &t.params, t.name }; }
        else      { for (auto& t : modTypes) if (type == t.id) return { &o, &t.params, t.name }; }

        return {};
    }

    return {};
}

double Grillo::getParam (const ParamRef& ref) const
{
    const std::lock_guard l (modelLock);
    const auto f = const_cast<Grillo*> (this)->findParam (ref);
    return f.param != nullptr ? pNorm (*f.param, f.values->numberOr (f.param->id, f.param->def)) : -1.0;
}

void Grillo::setParam (const ParamRef& ref, double n)
{
    const std::lock_guard l (modelLock);
    const auto f = findParam (ref);

    if (f.param == nullptr)
        return;

    double v = pDen (*f.param, juce::jlimit (0.0, 1.0, n));

    if (f.param->curve != Curve::lin && f.param->curve != Curve::exp)
        v = std::round (v);

    if (f.values->numberOr (f.param->id, f.param->def) == v)
        return;

    member (*f.values, f.param->id) = number (v);
    storePart (f.part);
}

juce::String Grillo::getParamLabel (const ParamRef& ref) const
{
    const std::lock_guard l (modelLock);
    const auto f = const_cast<Grillo*> (this)->findParam (ref);
    return f.param != nullptr ? txt (f.param->label) : juce::String();
}

juce::String Grillo::getParamText (const ParamRef& ref) const
{
    const std::lock_guard l (modelLock);
    const auto f = const_cast<Grillo*> (this)->findParam (ref);
    return f.param != nullptr ? formatValue (*f.param, f.values->numberOr (f.param->id, f.param->def)) : juce::String();
}

std::vector<ParamRef> Grillo::getMacros (int sound) const
{
    const std::lock_guard l (modelLock);
    std::vector<ParamRef> found;

    if (auto* mods = parts[(size_t) (sound < 0 ? (int) masterPart : soundPart + sound)].value.get ("mods"))
        for (auto& m : mods->arr)
            if (m.stringOr ("type", "") == "macro")
                found.push_back ({ sound, "m" + juce::String ((int) m.numberOr ("id", 0)) + ".val" });

    return found;
}

void Grillo::setSelected (int sound)
{
    sound = juce::jlimit (-1, numTracks - 1, sound);

    if (sound != getSelected())
        state.setProperty (selectedId, sound, nullptr);
}

int Grillo::getPattern() const
{
    const std::lock_guard l (modelLock);
    return juce::jlimit (0, numPatterns - 1, (int) parts[generalPart].value.numberOr ("cur", 0));
}

void Grillo::setPattern (int pattern)
{
    const std::lock_guard l (modelLock);
    pattern = juce::jlimit (0, numPatterns - 1, pattern);

    if (pattern == getPattern())
        return;

    member (parts[generalPart].value, "cur") = number (pattern);
    storePart (generalPart, false);                     // elegir patrón no es un cambio que se quiera deshacer
}

//==============================================================================
// Mandos que automatiza Valley
te::AutomatableParameter* Grillo::findHostParam (const ParamRef& ref) const
{
    if (ref.id == "vol")
        return &getVolumeParam (ref.sound);

    const std::lock_guard l (modelLock);

    if (auto* mods = parts[(size_t) (ref.sound < 0 ? (int) masterPart : soundPart + ref.sound)].value.get ("mods"))
        for (auto& m : mods->arr)
            if (ref.id == "m" + juce::String ((int) m.numberOr ("id", 0)) + ".val" && m.stringOr ("type", "") == "macro")
                if (const int host = (int) m.numberOr ("host", 0); host >= 1 && host <= maxHostMacros)
                    return macros[(size_t) (host - 1)].get();

    for (auto& p : onDemand)
        if (p->target.sound == ref.sound && p->target.id == ref.id)
            return p.get();

    return nullptr;
}

Grillo::HostParam* Grillo::addHostParam (const juce::String& id, const juce::String& name, juce::Range<float> range, int states, std::function<juce::String (float)> text)
{
    auto* host = new HostParam (*this, id, name, range, states);
    te::AutomatableParameter::Ptr p (host);
    p->valueToStringFunction = std::move (text);
    p->stringToValueFunction = [] (const juce::String& s) { return s.getFloatValue(); };
    addAutomatableParameter (p);
    p->addListener (this);
    host->checkCurve();
    return host;
}

juce::String Grillo::getHostId (const ParamRef& ref)
{
    return (ref.sound < 0 ? juce::String ("master") : "s" + juce::String (ref.sound + 1)) + "." + ref.id;
}

std::optional<Grillo::Target> Grillo::findTarget (const juce::String& id) const
{
    Target t;

    if (id == "swing")
    {
        t.id = id;
        t.value.what = HostValue::swing;
        return t;
    }

    const auto owner = id.upToFirstOccurrenceOf (".", false, false);
    t.id = id.fromFirstOccurrenceOf (".", false, false);

    if (owner != "master")
    {
        t.sound = owner.substring (1).getIntValue() - 1;

        if (! owner.startsWithChar ('s') || ! juce::isPositiveAndBelow (t.sound, numTracks))
            return std::nullopt;
    }

    t.value.sound = (int8_t) t.sound;

    if (t.id == "mute" || t.id == "solo")
    {
        t.value.what = t.id == "mute" ? HostValue::mute : HostValue::solo;
        return t.sound >= 0 ? std::optional (t) : std::nullopt;
    }

    const std::lock_guard l (modelLock);
    auto& self = const_cast<Grillo&> (*this);

    if (t.id.endsWith (".active"))
    {
        const auto module = t.id.upToFirstOccurrenceOf (".", false, false);
        t.value.what = HostValue::active;
        t.value.id.kind = module.startsWithChar ('f') ? ParamId::fx : ParamId::mod;
        t.value.id.owner = module.substring (1).getIntValue();
        return self.findModule (t.sound, module).value != nullptr ? std::optional (t) : std::nullopt;
    }

    t.info = self.findParam ({ t.sound, t.id }).param;
    t.value.id = parseParamId (t.id.toStdString(), t.sound < 0);
    return t.info != nullptr && canAutomate (*t.info) && t.value.id.kind != ParamId::none ? std::optional (t) : std::nullopt;
}

Grillo::HostParam* Grillo::createOnDemand (const juce::String& id)
{
    const auto target = findTarget (id);
    const int slot = numSlots.load (std::memory_order_relaxed);

    if (! target || slot >= maxSlots)
        return nullptr;

    HostParam* p = nullptr;

    if (const auto* info = target->info)
        p = addHostParam (id, readable (txt (info->label)), { 0.0f, 1.0f }, statesOf (*info), [info] (float v) { return formatValue (*info, pDen (*info, v)); });
    else if (target->value.what == HostValue::swing)
        p = addHostParam (id, "Swing", { 0.0f, 1.0f }, 0, [] (float v) { return juce::String (juce::roundToInt (50 + v * 25)) + "%"; });
    else
        p = addHostParam (id, target->value.what == HostValue::mute ? "Mute" : target->value.what == HostValue::solo ? "Solo" : "On",
                          { 0.0f, 1.0f }, 2, [] (float v) { return v >= 0.5f ? txt ("YES") : juce::String ("NO"); });

    p->target = *target;
    onDemand.push_back (p);

    if (const double v = getTargetValue (*target); v >= 0 && p->getCurve().getNumPoints() == 0)
    {
        const juce::ScopedValueSetter<bool> guard (syncing, true);
        p->setParameter ((float) v, juce::dontSendNotification);
    }

    slots[(size_t) slot] = { p, target->value };
    numSlots.store (slot + 1, std::memory_order_release);
    ++revision;                                         // la vista vuelve a mirar qué mandos lleva Valley
    return p;
}

te::AutomatableParameter* Grillo::findParameter (const juce::String& id) const
{
    if (auto p = getAutomatableParameterByID (id))
        return p.get();

    // Los volúmenes y las macros con número ya tienen el suyo
    const auto target = findTarget (id);
    return target ? findHostParam ({ target->sound, target->id }) : nullptr;
}

te::AutomatableParameter* Grillo::useParameter (const juce::String& id)
{
    auto* const p = findParameter (id);
    return p != nullptr ? p : createOnDemand (id);
}

double Grillo::getTargetValue (const Target& t) const
{
    if (t.info != nullptr)
        return getParam ({ t.sound, t.id });

    const std::lock_guard l (modelLock);

    if (t.value.what == HostValue::swing)
        return juce::jlimit (0.0, 1.0, parts[generalPart].value.numberOr ("swing", 0));

    if (t.value.what != HostValue::active)
        return getFlag (t.sound, t.id == "mute" ? "mute" : "solo") ? 1 : 0;

    const auto module = const_cast<Grillo&> (*this).findModule (t.sound, t.id.upToFirstOccurrenceOf (".", false, false));
    return module.value == nullptr ? -1 : module.value->get ("on") == nullptr || isTrue (*module.value, "on") ? 1 : 0;
}

void Grillo::setTargetValue (const Target& t, float v)
{
    if (t.info != nullptr)
        return setParam ({ t.sound, t.id }, v);

    const std::lock_guard l (modelLock);
    const double old = getTargetValue (t);

    if (old < 0)
        return;

    if (t.value.what == HostValue::swing)
    {
        if (std::abs (old - v) < 1.0e-6)
            return;

        member (parts[generalPart].value, "swing") = number (v);
        return storePart (generalPart);
    }

    if (t.value.what != HostValue::active)
        return setFlag (t.sound, t.id == "mute" ? "mute" : "solo", v >= 0.5f);

    if ((old >= 0.5) == (v >= 0.5f))
        return;

    member (*findModule (t.sound, t.id.upToFirstOccurrenceOf (".", false, false)).value, "on") = boolean (v >= 0.5f);
    storePart (t.sound < 0 ? (int) masterPart : soundPart + t.sound);
}

bool Grillo::getFlagNow (int sound, const char* id) const
{
    if (auto* p = findHostParam ({ sound, id }))
        if (const float v = valueOf (*p, edit.getAutomationRecordManager().isReadingAutomation()); v >= 0)
            return v >= 0.5f;

    return getFlag (sound, id);
}

/** «Retardo», o «Retardo 2» si es el segundo de ese sonido. */
juce::String Grillo::getModuleName (int sound, const juce::String& id) const
{
    const std::lock_guard l (modelLock);
    const auto module = const_cast<Grillo&> (*this).findModule (sound, id);

    if (module.value == nullptr)
        return {};

    int same = 0;

    if (auto* list = parts[(size_t) (sound < 0 ? (int) masterPart : soundPart + sound)].value.get (id.startsWithChar ('f') ? "fx" : "mods"))
        for (auto& o : list->arr)
        {
            if (o.stringOr ("type", "") == module.value->stringOr ("type", "")) ++same;
            if (&o == module.value) break;
        }

    return readable (txt (module.name)) + (same > 1 ? " " + juce::String (same) : juce::String());
}

std::vector<ParameterCatalogue::Entry> Grillo::getCatalogue() const
{
    const std::lock_guard l (modelLock);
    std::vector<Entry> list;

    list.push_back ({ "pattern", txt ("Pattern"), {}, {} });
    list.push_back ({ "punch", "Punch-in", {}, {} });
    list.push_back ({ "swing", "Swing", {}, {} });

    for (int i = 0; i < maxHostMacros; ++i)
        list.push_back ({ macros[(size_t) i]->paramID, getHostParamName (*macros[(size_t) i]), { "Macros" }, {} });

    for (int sound = -1; sound < numTracks; ++sound)
    {
        const auto name = sound < 0 ? txt ("Master") : juce::String (sound + 1) + txt (" · ") + getSoundName (sound);
        const auto add = [&] (const juce::String& id, const juce::String& label, juce::StringArray path = {}, const juce::String& section = {})
        {
            path.insert (0, name);
            list.push_back ({ getHostId ({ sound, id }), label, path, section });
        };

        list.push_back ({ getVolumeParam (sound).paramID, "Volume", { name }, {} });

        if (sound >= 0)
        {
            add ("pan", "Pan");
            add ("mute", "Mute");
            add ("solo", "Solo");

            for (auto& g : soundGroups)
                for (int i = g.first; i <= g.last; ++i)
                    add (soundParams[i].id, readable (txt (soundParams[i].label)), { txt (g.menu) }, txt (g.section));
        }

        const auto& holder = parts[(size_t) (sound < 0 ? (int) masterPart : soundPart + sound)].value;

        for (const char kind : { 'f', 'm' })
            if (auto* modules = holder.get (kind == 'f' ? "fx" : "mods"); modules != nullptr && modules->isArray())
                for (auto& o : modules->arr)
                {
                    const auto id = juce::String::charToString ((juce::juce_wchar) kind) + juce::String ((int) o.numberOr ("id", -1));
                    const auto module = const_cast<Grillo&> (*this).findModule (sound, id);

                    if (module.value != &o)
                        continue;

                    const juce::StringArray path { kind == 'f' ? "Effects" : "Modulators", getModuleName (sound, id) };
                    add (id + ".active", "On", path);

                    for (int i = 0; i < module.params->n; ++i)
                        if (canAutomate ((*module.params)[i]))
                            add (id + "." + (*module.params)[i].id, readable (txt ((*module.params)[i].label)), path);
                }
    }

    return list;
}

juce::StringArray Grillo::getMovedParams (int part, const juce::String& json) const
{
    const auto next = parseText (json);
    const std::lock_guard l (modelLock);
    const auto& now = parts[(size_t) part].value;
    juce::StringArray moved;

    if (part == generalPart)
    {
        if (std::abs (next.numberOr ("swing", 0) - now.numberOr ("swing", 0)) > 1.0e-9)
            moved.add ("swing");

        return moved;
    }

    if (part >= patternPart && part < masterPart)
        return moved;

    const int sound = part == masterPart ? -1 : part - soundPart;

    const auto compare = [&] (const json::Value& a, const json::Value& b, const ParamList& params, const juce::String& prefix)
    {
        static const json::Value none;
        const auto *pa = a.get ("p"), *pb = b.get ("p");

        for (int i = 0; i < params.n; ++i)
            if (const auto& p = params[i]; (pa != nullptr ? pa : &none)->numberOr (p.id, p.def) != (pb != nullptr ? pb : &none)->numberOr (p.id, p.def))
                moved.add (getHostId ({ sound, prefix + p.id }));
    };

    compare (now, next, sound < 0 ? masterParams : soundParams, {});

    for (auto* flag : { "mute", "solo" })
        if (sound >= 0 && isTrue (now, flag) != isTrue (next, flag))
            moved.add (getHostId ({ sound, flag }));

    for (const char kind : { 'f', 'm' })
    {
        const auto *a = now.get (kind == 'f' ? "fx" : "mods"), *b = next.get (kind == 'f' ? "fx" : "mods");

        if (a == nullptr || b == nullptr || a->arr.size() != b->arr.size())
            continue;

        for (size_t i = 0; i < a->arr.size(); ++i)
        {
            const auto &x = a->arr[i], &y = b->arr[i];
            const int id = (int) x.numberOr ("id", -1);
            const auto name = juce::String::charToString ((juce::juce_wchar) kind) + juce::String (id);

            if (id != (int) y.numberOr ("id", -2) || x.stringOr ("type", "") != y.stringOr ("type", ""))
                continue;

            if (const auto module = const_cast<Grillo&> (*this).findModule (sound, name); module.params != nullptr)
                compare (x, y, *module.params, name + ".");

            const auto on = [] (const json::Value& v) { return v.get ("on") == nullptr || isTrue (v, "on"); };

            if (on (x) != on (y))
                moved.add (getHostId ({ sound, name + ".active" }));
        }
    }

    // Cargar un sonido o repartir valores al azar no es mover un mando
    if (moved.size() > 4)
        moved.clear();

    return moved;
}

bool Grillo::setPartFromWindow (int part, const juce::String& json, bool undoable)
{
    juce::Array<te::AutomatableParameter*> moved;

    if (edit.getAutomationRecordManager().isWritingAutomation())
        for (auto& id : getMovedParams (part, json))
            if (auto* p = useParameter (id))
            {
                // Antes de cambiarlo: al grabar, el primer punto es lo que valía
                if (moving.emplace (id, p).second)
                    gesture (*p, Gesture::begin);

                moved.add (p);
            }

    const bool ok = setPart (part, json, undoable);

    for (auto* p : moved)
        followProject (*p);

    return ok;
}

void Grillo::finishWindowChange()
{
    for (auto& [id, p] : std::exchange (moving, {}))
        gesture (*p, Gesture::end);
}

void Grillo::followProject (te::AutomatableParameter& p)
{
    double v = -1;

    for (int i = -1; i < numTracks; ++i)
        if (&p == &getVolumeParam (i))
            v = getParam ({ i, "vol" });

    for (auto& h : onDemand)
        if (h.get() == &p)
            v = getTargetValue (h->target);

    for (int s = -1; s < numTracks; ++s)
        for (auto& ref : getMacros (s))
            if (findHostParam (ref) == &p)
                v = getParam (ref);

    const juce::ScopedValueSetter<bool> guard (syncing, true);

    if (v >= 0)
        p.setParameter ((float) v, juce::sendNotificationSync);
}

juce::String Grillo::getHostParamName (te::AutomatableParameter& p) const
{
    for (int i = 0; i < numTracks; ++i)
        if (&p == volumes[(size_t) i].get())
            return p.getParameterName() + txt (" · ") + getSoundName (i);

    // Una macro se llama como los sonidos que la tienen asignada
    for (int k = 0; k < maxHostMacros; ++k)
    {
        if (&p != macros[(size_t) k].get())
            continue;

        juce::StringArray users;

        for (int s = -1; s < numTracks; ++s)
            for (auto& ref : getMacros (s))
                if (findHostParam (ref) == &p)
                    users.addIfNotAlreadyThere (getSoundName (s));

        return p.getParameterName() + txt (" · ") + (users.isEmpty() ? txt ("unassigned") : users.joinIntoString (", "));
    }

    for (auto& h : onDemand)
    {
        const auto& t = h->target;

        if (h.get() != &p || t.value.what == HostValue::swing)
            continue;

        auto name = t.sound < 0 ? txt ("Master") : getSoundName (t.sound);

        if (t.id.containsChar ('.'))
        {
            const auto module = getModuleName (t.sound, t.id.upToFirstOccurrenceOf (".", false, false));
            return name + txt (" · ") + (module.isEmpty() ? txt ("(removed)") : module) + txt (" · ") + p.getParameterName();
        }

        // «Posición» la hay en cuatro motores: se dice de cuál
        if (t.info != nullptr)
            for (auto& g : soundGroups)
                if (const int i = soundParams.indexOf (t.info->id); i >= g.first && i <= g.last && std::string_view (g.menu) != "Sample" && t.id != "engine")
                    name << txt (" · ") << (*g.section != 0 ? txt (g.section) : txt (g.menu));

        return name + txt (" · ") + p.getParameterName();
    }

    return p.getParameterName();
}

/** Los mandos de Valley enseñan lo que vale el de Grillo (y de ahí sale el primer punto de automatización). */
void Grillo::syncHostParams()
{
    const auto& transport = edit.getTransport();

    // Grabando automatización no se tocan: se escribirían en su carril
    if (transport.isPlaying() && edit.getAutomationRecordManager().isWritingAutomation())
        return;

    paramsPending = false;
    const juce::ScopedValueSetter<bool> guard (syncing, true);

    const auto set = [] (te::AutomatableParameter& p, double v)
    {
        // Con automatización manda su curva (y tocar el valor movería su punto si solo tiene uno)
        if (p.getCurve().getNumPoints() == 0 && std::abs (p.getCurrentValue() - (float) v) > 1.0e-6f)
            p.setParameter ((float) v, juce::dontSendNotification);
    };

    for (int i = -1; i < numTracks; ++i)
        set (getVolumeParam (i), getParam ({ i, "vol" }));

    set (*patternParam, getPattern() + 1);

    for (auto& p : onDemand)
        if (const double v = getTargetValue (p->target); v >= 0)
            set (*p, v);

    std::array<double, maxHostMacros> values;
    values.fill (-1.0);

    for (int s = numTracks; --s >= -1;)
        for (auto& ref : getMacros (s))
            if (auto* p = findHostParam (ref))
                for (int k = 0; k < maxHostMacros; ++k)
                    if (p == macros[(size_t) k].get())
                        values[(size_t) k] = getParam (ref);

    for (int k = 0; k < maxHostMacros; ++k)
        if (values[(size_t) k] >= 0)
            set (*macros[(size_t) k], values[(size_t) k]);
}

/** Alguien ha movido un mando de Valley (no la automatización): va al proyecto de Grillo. */
void Grillo::parameterChanged (te::AutomatableParameter& p, float v)
{
    if (syncing)
        return;

    for (int i = -1; i < numTracks; ++i)
        if (&p == &getVolumeParam (i))
            return setParam ({ i, "vol" }, v);

    if (&p == patternParam.get())
        return setPattern (juce::roundToInt (v) - 1);

    for (auto& h : onDemand)
        if (h.get() == &p)
            return setTargetValue (h->target, v);

    if (&p != punchParam.get())
        for (int s = -1; s < numTracks; ++s)
            for (auto& ref : getMacros (s))
                if (findHostParam (ref) == &p)
                    setParam (ref, v);
}

void Grillo::curveHasChanged (te::AutomatableParameter& p)
{
    static_cast<HostParam&> (p).checkCurve();
    paramsPending = true;                               // sin curva, vuelve a valer lo del proyecto

    if (&p == patternParam.get())
        patternChangesPending = true;
    else
        pointTimesPending = true;
}

std::vector<double> Grillo::findPointTimes() const
{
    std::vector<double> times;

    visitAllAutomatableParams ([&] (te::AutomatableParameter& p)
    {
        // El patrón lleva su propia lista, y los punch-in entran como los escritos en el patrón: al empezar un bloque
        if (&p == patternParam.get() || &p == punchParam.get())
            return;

        const auto& curve = p.getCurve();

        if (! curve.bypass.get())
            for (int i = 0; i < curve.getNumPoints(); ++i)
                times.push_back (curve.getPointTime (i).inSeconds());
    });

    std::sort (times.begin(), times.end());
    times.erase (std::unique (times.begin(), times.end()), times.end());
    return times;
}

/** Lo que pide Valley (0-1), o negativo si ese mando lo lleva Grillo. */
float Grillo::valueOf (const te::AutomatableParameter& p, bool reading)
{
    return reading && (p.isAutomationActive() || static_cast<const HostParam&> (p).hasCurve.load (std::memory_order_relaxed)) ? p.getCurrentValue() : -1.0f;
}

double Grillo::stepsAt (te::TimePosition t) const
{
    te::tempo::Sequence::Position pos (edit.tempoSequence.getInternalSequence());
    pos.set (t);
    return pos.getPPQTime() * 4.0;
}

/** La curva del patrón, convertida en una lista de cambios: qué patrón empieza en qué semicorchea. */
void Grillo::findPatternChanges()
{
    patternChangesPending = false;
    patternChanges.clear();
    const auto& curve = patternParam->getCurve();
    const int n = curve.getNumPoints();

    if (n == 0 || curve.bypass.get() || ! edit.getAutomationRecordManager().isReadingAutomation())
        return;

    const double end = std::min (100000.0, stepsAt (curve.getPointTime (n - 1)) + 1.0);
    te::tempo::Sequence::Position pos (edit.tempoSequence.getInternalSequence());

    for (double step = 0; step <= end; step += 1.0)
    {
        // Un pelo después de la semicorchea: un punto puesto justo en ella ya cuenta
        pos.setPPQTime (step / 4.0 + 1.0e-4);
        const int pattern = juce::jlimit (0, numPatterns - 1, juce::roundToInt (te::getValueAt (*patternParam, pos.getTime())) - 1);

        if (patternChanges.empty() || patternChanges.back().pattern != pattern)
            patternChanges.push_back ({ step, pattern });
    }
}

void Grillo::deliverPatternChanges (Live& l, bool direct)
{
    auto list = std::make_unique<std::vector<PatternChange>> (patternChanges);

    if (direct)
        l.engine.setPatternChanges (list.release());
    else
        delete l.mail.changes.exchange (list.release());
}

//==============================================================================
// Del proyecto al motor
Grillo::Mailbox::~Mailbox()
{
    for (auto& s : sounds)   delete s.load();
    for (auto& p : patterns) delete p.load();
    delete changes.load();
    delete global.load();
    delete times.load();
}

/** En el hilo de audio, al empezar cada bloque. */
void Grillo::Mailbox::collect (Engine& e)
{
    const auto take = [] (auto& box)                    { return box.load (std::memory_order_relaxed) != nullptr ? box.exchange (nullptr, std::memory_order_acquire) : nullptr; };

    for (int i = 0; i <= numTracks; ++i)
        if (auto* s = take (sounds[(size_t) i]))        e.setSound (i < numTracks ? i : -1, s);

    for (int i = 0; i < numPatterns; ++i)
        if (auto* p = take (patterns[(size_t) i]))      e.setPattern (i, p);

    if (auto* g = take (global))
    {
        e.setGlobal (*g, false);
        Engine::Garbage old;
        old.global = g;
        e.discard (old);
    }

    if (auto* c = take (changes))                       e.setPatternChanges (c);
}

juce::File Grillo::getSamplesFolder() const
{
    return edit.editFileRetriever ? Library::projectSamples (edit.editFileRetriever()) : juce::File();
}

void Grillo::deliver (Live& l, int part, bool direct)
{
    const auto& value = parts[(size_t) part].value;

    if (part == generalPart)
    {
        auto g = std::make_unique<Engine::Global> (Compiler::global (value));
        if (direct) l.engine.setGlobal (*g, true);
        else        delete l.mail.global.exchange (g.release());
        return;
    }

    if (part >= patternPart && part < masterPart)
    {
        auto p = Compiler::pattern (value);
        if (direct) l.engine.setPattern (part - patternPart, p.release());
        else        delete l.mail.patterns[(size_t) (part - patternPart)].exchange (p.release());
        return;
    }

    const int track = part == masterPart ? -1 : part - soundPart;
    auto& box = l.mail.sounds[(size_t) (track < 0 ? numTracks : track)];
    const std::unique_ptr<Sound> unread (box.exchange (nullptr));
    std::string scriptError;

    auto s = l.compiler.sound (track, value, [this] (const std::string& id) -> SamplePtr
    {
        const auto name = utf8 (id);
        auto found = Library::get().load (name, getSamplesFolder());
        if (found == nullptr) missing.addIfNotAlreadyThere (name); else missing.removeString (name);
        return found;
    }, &scriptError);

    // El anterior no ha llegado al motor: los efectos nuevos que llevaba pasan a este
    if (unread != nullptr)
        for (auto& f : s->fx)
            for (auto& o : unread->fx)
                if (f.fx == nullptr && o.fx != nullptr && o.id == f.id && o.type == f.type)
                    f.fx = std::move (o.fx);

    // Un error en un modulador SCRIPT se avisa una vez, no con cada cambio del sonido
    auto& lastError = scriptErrors[(size_t) (track < 0 ? numTracks : track)];

    if (const auto error = utf8 (scriptError); error != lastError)
    {
        lastError = error;
        if (error.isNotEmpty() && messages.size() < 20) messages.add ("SCRIPT: " + error);
    }

    if (direct) l.engine.setSound (track, s.release());
    else        box.store (s.release(), std::memory_order_release);
}

void Grillo::initialise (const te::PluginInitialisationInfo& info)
{
    // Un motor nuevo cada vez: al exportar siempre se parte de cero y dos exportaciones salen iguales
    const std::lock_guard l (modelLock);
    auto fresh = std::make_unique<Live> (info.sampleRate);

    for (int part = 0; part < numParts; ++part)
        deliver (*fresh, part, true);

    if (patternChangesPending)
        findPatternChanges();

    deliverPatternChanges (*fresh, true);
    fresh->pointTimes = new std::vector<double> (findPointTimes());
    pointTimesPending = false;
    updateLoopEnd();

    if (sampling)
        sampledTotal = sampledSoFar;                    // lo que se estaba grabando termina aquí

    {
        const juce::SpinLock::ScopedLockType audio (liveLock);
        std::swap (live, fresh);
        held.fill ({});
        statusCountdown = 0;
    }
}

void Grillo::saveSamplesWith (te::Edit& edit, const juce::File& project)
{
    juce::StringArray ids;

    for (auto* p : te::getAllPlugins (edit, false))
        if (auto* g = dynamic_cast<Grillo*> (p))
            ids.mergeArray (g->getAllSamples());

    if (! ids.isEmpty())
        Library::get().copyTo (Library::projectSamples (project), ids);
}

//==============================================================================
// En directo
void Grillo::noteOn (int sound, int note, float velocity)
{
    int s1, n1, s2, n2;
    noteFifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0) notes[(size_t) s1] = { sound, note, velocity };
    noteFifo.finishedWrite (n1);
}

void Grillo::noteOff (int sound, int note)              { noteOn (sound, note, 0.0f); }

const Status& Grillo::getStatus()
{
    if ((freshStatus.load (std::memory_order_relaxed) & 4) != 0)
        readStatus = freshStatus.exchange (readStatus, std::memory_order_acq_rel) & 3;

    return statuses[(size_t) readStatus];
}

void Grillo::audition (const juce::String& sampleId)
{
    auto a = std::make_unique<Audition>();

    if (sampleId.isNotEmpty())
        a->sample = Library::get().load (sampleId, getSamplesFolder());

    delete oldAudition.exchange (nullptr);
    delete nextAudition.exchange (a.release());
}

/** Tal cual y algo más baja (0,8), como en el original: no pasa por ningún sonido ni por el máster. */
void Grillo::playAudition (float* L, float* R, int n)
{
    // La anterior se borra fuera del hilo de audio: hasta que la recojan, la nueva espera
    if (nextAudition.load (std::memory_order_relaxed) != nullptr && oldAudition.load (std::memory_order_relaxed) == nullptr)
    {
        auto* const previous = std::exchange (playingAudition, nextAudition.exchange (nullptr, std::memory_order_acquire));
        oldAudition.store (previous, std::memory_order_release);
    }

    if (playingAudition == nullptr || playingAudition->sample == nullptr)
        return;

    auto& a = *playingAudition;
    const auto& s = *a.sample;
    const int length = s.length();
    const double step = s.sampleRate / sampleRate;

    for (int i = 0; i < n && a.position < length; ++i, a.position += step)
    {
        const int k = (int) a.position;
        const float f = (float) (a.position - k);

        const auto at = [k, f, length] (const float* x)
        {
            const float x1 = x[k];
            if (f == 0) return x1;
            const float x0 = k > 0 ? x[k - 1] : 0, x2 = k + 1 < length ? x[k + 1] : 0, x3 = k + 2 < length ? x[k + 2] : 0;
            const float c1 = 0.5f * (x2 - x0), c2 = x0 - 2.5f * x1 + 2 * x2 - 0.5f * x3, c3 = 0.5f * (x3 - x0) + 1.5f * (x1 - x2);
            return ((c3 * f + c2) * f + c1) * f + x1;
        };

        const float l = 0.8f * at (s.L()), r = 0.8f * at (s.R());
        L[i] += R != nullptr ? l : 0.5f * (l + r);
        if (R != nullptr) R[i] += r;
    }
}

//==============================================================================
// Entrada de audio y grabación de muestras
juce::StringArray Grillo::getInputNames() const
{
    juce::StringArray names;

    if (auto* device = engine.getDeviceManager().deviceManager.getCurrentAudioDevice())
    {
        const auto all = device->getInputChannelNames();
        const auto active = device->getActiveInputChannels();

        for (int i = 0; i < all.size(); ++i)
            if (active[i])
                names.add (all[i]);
    }

    return names;
}

bool Grillo::openInput()
{
    if (getInputNames().isEmpty())
        return false;

    input->open();
    return true;
}

void Grillo::closeInput()                               { input->close(); }
bool Grillo::isInputOpen() const                        { return input->isOpen(); }

void Grillo::setInput (int left, int right, float gain)
{
    input->left.store (juce::jmax (0, left));
    input->right.store (juce::jmax (0, right));
    input->gain.store (gain);
}

void Grillo::orderSampling (SamplingOrder order)
{
    int s1, n1, s2, n2;
    samplingFifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0) samplingOrders[(size_t) s1] = order;
    samplingFifo.finishedWrite (n1);
}

void Grillo::startSampling (bool fromOutput, double threshold)
{
    if (sampling)
        return;

    const std::lock_guard l (modelLock);

    if (live != nullptr)                                // lo que quedara sin leer de la anterior
        for (float a[512], b[512]; live->engine.readSampled (a, b, 512) > 0;) {}

    sampling = true;
    sampledSoFar = 0;
    sampledTotal = -1;
    samplingStopped = 0;
    orderSampling ({ true, fromOutput, threshold });
}

void Grillo::stopSampling()
{
    if (! sampling || samplingStopped != 0)
        return;

    samplingStopped = juce::jmax ((juce::uint32) 1, juce::Time::getMillisecondCounter());
    orderSampling ({});
}

bool Grillo::readSampled (std::vector<float>& left, std::vector<float>& right)
{
    left.clear();
    right.clear();

    if (! sampling)
        return false;

    const std::lock_guard l (modelLock);
    const bool ended = sampledTotal >= 0;               // el aviso sale después de la última muestra

    if (live != nullptr)
    {
        constexpr int most = 1 << 15;
        left.resize (most);
        right.resize (most);
        const int n = live->engine.readSampled (left.data(), right.data(), most);
        left.resize ((size_t) n);
        right.resize ((size_t) n);
        sampledSoFar += n;
    }

    // Con la tarjeta parada, el aviso de que ha terminado no llegaría nunca
    const bool stuck = left.empty() && samplingStopped != 0 && juce::Time::getMillisecondCounter() - samplingStopped > 1000;

    if ((ended && (left.empty() || sampledSoFar >= sampledTotal)) || stuck)
        sampling = false;

    return sampling;
}

//==============================================================================
void Grillo::updateLoopEnd()
{
    auto& transport = edit.getTransport();
    loopEnd.store (transport.looping ? stepsAt (transport.getLoopRange().getEnd()) : INFINITY);
}

void Grillo::handleNotice (const Notice& n)
{
    if (n.type == Notice::recordingEnded)
        sampledTotal = (int64_t) n.value;

    if (n.type == Notice::soundHealed && messages.size() < 20)
        messages.add ((n.a >= 0 ? "SOUND " + juce::String (n.a + 1) : juce::String ("MASTER")) + " RETRIGGER");

    if (n.type != Notice::stepRecorded && n.type != Notice::punchRecorded)
        return;

    if (onStepRecorded != nullptr && onStepRecorded (n))
        return;

    // Todo lo que se graba en una pasada se deshace de una vez
    if (recordedRun < 0)
    {
        beginChange ("record into pattern");
        recordedRun = 1;
    }

    const std::lock_guard l (modelLock);
    const int part = patternPart + juce::jlimit (0, numPatterns - 1, n.a);
    auto& pattern = parts[(size_t) part].value;

    if (n.type == Notice::punchRecorded)
    {
        if (auto* master = child (pattern, "master"))
            if (auto* slot = element (child (*master, "fx"), (size_t) n.b))
                *slot = number (n.c);
    }
    else if (auto* track = element (child (pattern, "tracks"), (size_t) n.b))
    {
        if (auto* step = element (child (*track, "steps"), (size_t) n.c))
        {
            if (! step->isObject())
            {
                *step = parseText ("{\"n\":[],\"v\":0.8,\"l\":1,\"p\":1,\"r\":1,\"u\":0,\"c\":0,\"k\":{}}");
                member (*step, "v") = number (n.value);
            }

            auto& list = member (*step, "n");
            list.type = json::Value::Type::array;

            if (std::none_of (list.arr.begin(), list.arr.end(), [&n] (auto& x) { return x.num == n.d; }))
                list.arr.push_back (number (n.d));
        }
    }

    storePart (part);
}

/** Controles MIDI asignados en Grillo («Aprender MIDI CC»): van al mando que tengan. */
void Grillo::handleController (const Controller& c)
{
    const auto key = (juce::String (c.channel) + ":" + juce::String (c.number)).toStdString();
    ParamRef ref;

    if (const auto learned = std::exchange (learning, nullptr))
    {
        beginChange ("learn a MIDI control");
        const std::lock_guard l (modelLock);
        json::Value target;
        member (target, "s") = number (learned->sound);
        member (target, "id") = string (learned->id);
        member (member (parts[generalPart].value, "midi"), key) = std::move (target);
        storePart (generalPart);
        messages.add ("CC " + juce::String (c.number) + " ASSIGNED");
        return;
    }

    {
        const std::lock_guard l (modelLock);
        const auto* map = parts[generalPart].value.get ("midi");
        const auto* target = map != nullptr ? map->get (key) : nullptr;

        if (target == nullptr || ! target->isObject())
            return;

        ref = { (int) target->numberOr ("s", 0), utf8 (target->stringOr ("id", "")) };
    }

    // Como en el original: lo que se mueve seguido se deshace de una vez
    if (const auto now = juce::Time::getMillisecondCounter(); now - std::exchange (lastControllerTime, now) > 500)
        beginChange ("adjust a control via MIDI");

    if (auto* p = findHostParam (ref))
        p->setParameter ((float) c.value / 127.0f, juce::sendNotification);
    else
        setParam (ref, c.value / 127.0);
}

void Grillo::timerCallback()
{
    {
        const std::lock_guard l (modelLock);

        if (live != nullptr)
        {
            Engine::Garbage g;
            while (live->engine.takeGarbage (g)) g.destroy();

            Notice n;
            while (live->engine.takeNotice (n)) handleNotice (n);

            if (std::exchange (wasReading, edit.getAutomationRecordManager().isReadingAutomation()) != wasReading)
                patternChangesPending = true;

            if (patternChangesPending)
            {
                findPatternChanges();
                deliverPatternChanges (*live, false);
            }

            if (std::exchange (pointTimesPending, false))
                delete live->mail.times.exchange (new std::vector<double> (findPointTimes()));

            // Muestras nuevas en la biblioteca (o que faltaban y han aparecido)
            const auto now = Library::get().getRevision();
            const bool retry = ! missing.isEmpty() && ticks % 60 == 0;

            if (now != libraryRevision || retry)
            {
                libraryRevision = now;

                for (int i = 0; i < numTracks; ++i)
                    if (! getSamplesOf (i).isEmpty() && (! retry || std::any_of (missing.begin(), missing.end(), [ids = getSamplesOf (i)] (auto& id) { return ids.contains (id); })))
                        deliver (*live, soundPart + i, false);
            }
        }
    }

    {
        int s1, n1, s2, n2;
        controllerFifo.prepareToRead (controllerFifo.getNumReady(), s1, n1, s2, n2);
        for (int i = 0; i < n1; ++i) handleController (controllers[(size_t) (s1 + i)]);
        for (int i = 0; i < n2; ++i) handleController (controllers[(size_t) (s2 + i)]);
        controllerFifo.finishedRead (n1 + n2);
    }

    updateLoopEnd();
    delete oldAudition.exchange (nullptr);

    if (! edit.getTransport().isPlaying())
        recordedRun = -1;

    if (paramsPending)
        syncHostParams();

    if (++ticks % 150 == 0)
        Library::get().releaseUnused();
}

//==============================================================================
// Hilo de audio
void Grillo::midiNoteOn (Engine& e, int note, float velocity, int offset)
{
    auto& h = held[(size_t) note];
    midiNoteOff (e, note, offset);

    const int sound = selected.load (std::memory_order_relaxed);

    if (sound < 0)
    {
        // Con el máster elegido, las notas son los punch-in
        const int id = ((note - 36) % 16 + 16) % 16 + 1;
        e.setPunch (id);
        h = { sound, id };
        return;
    }

    const auto& s = e.soundAt (sound);
    const int slices = std::max (1, (int) s.slices.size());
    h = { sound, s.chop ? ((note - 36) % slices + slices) % slices : note };
    e.noteOn (sound, h.note, velocity, offset);
}

void Grillo::midiNoteOff (Engine& e, int note, int offset)
{
    auto& h = held[(size_t) note];

    if (h.sound == -1)      e.setPunch (livePunch.load (std::memory_order_relaxed));
    else if (h.sound >= 0)  e.noteOff (h.sound, h.note, offset);

    h = {};
}

void Grillo::readHostParams (Engine& e, bool reading)
{
    for (int i = 0; i <= numTracks; ++i)     e.setHostVolume (i, valueOf (*volumes[(size_t) i], reading));
    for (int i = 0; i < maxHostMacros; ++i)  e.setHostMacro (i, valueOf (*macros[(size_t) i], reading));

    e.setHostPunch (juce::roundToInt (punchParam->getCurrentValue()));

    int num = 0;

    for (int i = 0, n = numSlots.load (std::memory_order_acquire); i < n; ++i)
    {
        const auto& s = slots[(size_t) i];

        if (const float v = valueOf (*s.param, reading); v >= 0)
        {
            hostValues[(size_t) num] = s.value;
            hostValues[(size_t) num++].value = v;
        }
    }

    e.setHostValues (hostValues.data(), num);
}

void Grillo::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0 || fc.destBuffer->getNumChannels() < 1)
        return;

    auto& dest = *fc.destBuffer;
    const int start = fc.bufferStartSample, total = fc.bufferNumSamples;

    for (int ch = 0; ch < dest.getNumChannels(); ++ch)
        dest.clear (ch, start, total);

    // Solo está cogido el instante en que se cambia de motor (otra frecuencia de muestreo): ahí no suena nada todavía
    const juce::SpinLock::ScopedTryLockType access (liveLock);

    if (! access.isLocked() || live == nullptr)
        return;

    auto& e = live->engine;
    live->mail.collect (e);

    if (live->mail.times.load (std::memory_order_relaxed) != nullptr)
    {
        Engine::Garbage old;
        old.times = std::exchange (live->pointTimes, live->mail.times.exchange (nullptr, std::memory_order_acquire));
        if (old.times != nullptr) e.discard (old);
    }

    if (panic.exchange (false))
    {
        e.panic();
        held.fill ({});
    }

    if (fc.bufferForMidiMessages != nullptr && fc.bufferForMidiMessages->isAllNotesOff)
    {
        e.allNotesOff();
        held.fill ({});
    }

    // Lo que se toca en la ventana
    {
        int s1, n1, s2, n2;
        noteFifo.prepareToRead (noteFifo.getNumReady(), s1, n1, s2, n2);

        for (int i = 0; i < n1 + n2; ++i)
        {
            const auto& n = notes[(size_t) (i < n1 ? s1 + i : s2 + i - n1)];
            if (n.velocity > 0) e.noteOn (n.sound, n.note, n.velocity);
            else                e.noteOff (n.sound, n.note);
        }

        noteFifo.finishedRead (n1 + n2);
    }

    // Grabar una muestra: empezar y parar
    {
        int s1, n1, s2, n2;
        samplingFifo.prepareToRead (samplingFifo.getNumReady(), s1, n1, s2, n2);

        for (int i = 0; i < n1 + n2; ++i)
        {
            const auto& o = samplingOrders[(size_t) (i < n1 ? s1 + i : s2 + i - n1)];
            if (o.start) e.startSampling (o.fromOutput, o.threshold, maxSampledSeconds);
            else         e.stopSampling();
        }

        samplingFifo.finishedRead (n1 + n2);
    }

    const bool hasInput = input->isOpen() && ! fc.isRendering;
    e.setMonitoring (hasInput && monitoring.load (std::memory_order_relaxed));

    if (std::none_of (held.begin(), held.end(), [] (auto& h) { return h.sound == -1; }))
        e.setPunch (livePunch.load (std::memory_order_relaxed));

    e.setSelected (selected.load (std::memory_order_relaxed));
    e.setRecording (recording.load (std::memory_order_relaxed) && ! fc.isRendering);

    // OJO: en el hilo de audio, la secuencia interna (edit.tempoSequence.toBeats coge el cerrojo de la tarjeta)
    te::tempo::Sequence::Position position (edit.tempoSequence.getInternalSequence());
    const auto t0 = fc.editTime.getStart();
    const bool rolling = fc.isPlaying && ! fc.isScrubbing;
    const bool reading = edit.getAutomationRecordManager().isReadingAutomation();
    const bool automated = rolling && reading && isAutomationNeeded();
    const double loop = fc.isRendering ? INFINITY : loopEnd.load (std::memory_order_relaxed);
    float* const L = dest.getWritePointer (0, start);
    float* const R = dest.getNumChannels() > 1 ? dest.getWritePointer (1, start) : nullptr;
    float mono[BS], inL[BS], inR[BS];

    for (int done = 0; done < total;)
    {
        int num = std::min (BS, total - done);
        const auto t = t0 + te::TimeDuration::fromSamples (done, sampleRate);

        // Los valores se leen algo más de una muestra después: un punto puesto justo aquí ya cuenta. Y donde hay otro
        // punto se corta el trozo, para leerlos otra vez
        if (automated)
        {
            const double from = t.inSeconds(), ahead = 1.1 / sampleRate;
            updateParameterStreams (te::TimePosition::fromSeconds (from + ahead));

            if (const auto* times = live->pointTimes)
                if (const auto next = std::upper_bound (times->begin(), times->end(), from + ahead); next != times->end() && *next < from + num / sampleRate)
                    num = juce::jlimit (1, num, (int) std::floor ((*next - from) * sampleRate + 1.0e-4));
        }

        readHostParams (e, reading);
        position.set (t);
        const double steps = position.getPPQTime() * 4.0;

        // Al exportar, Tracktion toca antes un rato para calentar los plugins (más o menos largo según el bloque).
        // El tema empieza de cero, y así el archivo sale siempre igual: los LFO libres y el azar dependen de lo de antes
        if (fc.isRendering && rolling && (! e.isPlaying() || (lastSteps < 0 && steps >= 0)))
            e.reset();

        lastSteps = steps;

        e.followHost (rolling, steps, position.getTempo(), steps < loop ? loop : INFINITY);

        if (fc.bufferForMidiMessages != nullptr)
        {
            for (auto& m : *fc.bufferForMidiMessages)
            {
                // Como el 4OSC de Tracktion: si el tiempo redondea al final del bloque, se queda en la última muestra
                const int at = juce::jlimit (0, total - 1, juce::roundToInt (m.getTimeStamp() * sampleRate)) - done;

                if (at < 0 || at >= num)
                    continue;

                if (m.isNoteOn())                                   midiNoteOn (e, m.getNoteNumber(), m.getFloatVelocity(), at);
                else if (m.isNoteOff())                             midiNoteOff (e, m.getNoteNumber(), at);
                else if (m.isAllNotesOff() || m.isAllSoundOff())    { e.allNotesOff(); held.fill ({}); }
                else if (m.isController())
                {
                    int s1, n1, s2, n2;
                    controllerFifo.prepareToWrite (1, s1, n1, s2, n2);
                    if (n1 > 0) controllers[(size_t) s1] = { m.getChannel() - 1, m.getControllerNumber(), m.getControllerValue() };
                    controllerFifo.finishedWrite (n1);
                }
            }
        }

        float* const l = L + done;
        float* const r = R != nullptr ? R + done : mono;
        if (hasInput) input->read (inL, inR, num);
        e.process (hasInput ? inL : nullptr, hasInput ? inR : nullptr, l, r, num);

        if (R == nullptr)
            for (int i = 0; i < num; ++i) l[i] = 0.5f * (l[i] + r[i]);

        done += num;
    }

    if (! fc.isRendering)
        playAudition (L, R, total);

    // Unas 60 veces por segundo, el estado para la pantalla
    if ((statusCountdown -= total) <= 0 && ! fc.isRendering)
    {
        statusCountdown = (int) (sampleRate / 60.0);
        e.fillStatus (statuses[(size_t) writeStatus]);
        writeStatus = freshStatus.exchange (writeStatus | 4, std::memory_order_acq_rel) & 3;
    }
}
}
