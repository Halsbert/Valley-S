#include "Granite.h"
#include "Engine/Kick/KickSamples.h"

namespace valley::granite
{
using fx::ParamSpec;
using fx::Unit;

namespace
{
    const juce::Identifier sampleKey { "graniteSample" }, lengthKey { "graniteCaptureLength" }, ownKey { "graniteOwnOutput" };

    const char* const mainNames[] = { "Position", "Scan", "Grain Size", "Shape", "Variation", "Transpose", "Spread", "LFO Freq", "LFO Amt", "Flt Freq", "Volume" };
    const char* const mainIds[] = { "gPos", "gScan", "gSize", "gShape", "gVar", "gTrans", "gSpread", "gLfoFreq", "gLfoAmt", "gFlt", "gVol" };
    const char* const sourceNames[] = { "Key", "Vel", "Note PB", "Slide", "Press", "Env 1", "Env 2", "LFO", "Rand" };
    const char* const sourceIds[] = { "Key", "Vel", "Bend", "Slide", "Press", "Env1", "Env2", "Lfo", "Rand" };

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

    /** El sonido con el que viene: 8 segundos en Do, para que las notas salgan afinadas (cuerdas, aire y golpes). */
    std::shared_ptr<const Sound> factory()
    {
        static const std::shared_ptr<const Sound> made = []
        {
            constexpr double sr = 48000.0;
            constexpr int n = (int) (8.0 * sr);
            std::vector<float> l ((size_t) n), r ((size_t) n);
            juce::Random rng (3107);
            constexpr double c3 = 261.6255653;

            struct Pluck { double at, pitch, bright, level, decay, pan; };
            const Pluck plucks[] = { { 0.02, 1.0, 9, 0.9, 1.6, -0.3 }, { 0.98, 1.5, 7, 0.6, 1.3, 0.4 }, { 1.72, 2.0, 5, 0.55, 1.5, -0.1 }, { 2.60, 0.5, 14, 1.0, 2.4, 0.1 },
                                     { 3.42, 1.0, 11, 0.7, 1.2, -0.5 }, { 4.10, 3.0, 3, 0.35, 1.0, 0.5 }, { 4.78, 0.75, 12, 0.8, 1.8, 0.0 }, { 5.66, 1.5, 9, 0.6, 1.3, 0.3 }, { 6.40, 1.0, 16, 0.9, 1.4, -0.2 } };
            for (auto& p : plucks)
                for (int h = 1; h <= 28; ++h)
                {
                    const double hz = c3 * p.pitch * h * std::sqrt (1.0 + 0.00012 * h * h);
                    if (hz > 15000) break;
                    const double level = 0.16 * p.level * std::exp (-(double) h / p.bright) / std::sqrt ((double) h) * std::abs (std::sin (0.62 * h)), fall = p.decay / (1.0 + 0.16 * h);
                    const double turn = juce::MathConstants<double>::twoPi * hz / sr, phase = rng.nextDouble() * 6.28, side = juce::jlimit (-1.0, 1.0, p.pan + 0.5 * std::sin (h * 1.7));
                    const int from = (int) (p.at * sr);
                    for (int i = from; i < n; ++i)
                    {
                        const double t = (i - from) / sr, e = std::exp (-t / fall) * (1.0 - std::exp (-t * 900.0));
                        if (t > 0.05 && e < 1.0e-4) break;
                        const auto x = (float) (level * e * std::sin (turn * (i - from) + phase));
                        l[(size_t) i] += x * (float) (1.0 - 0.5 * side);
                        r[(size_t) i] += x * (float) (1.0 + 0.5 * side);
                    }
                }

            // Debajo, un fondo que se va abriendo, con algo de aire
            float air[2] {};
            for (int i = 0; i < n; ++i)
            {
                const double t = i / sr, open = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * t / 8.0);
                double low[2] {};
                for (int h = 1; h <= 7; ++h)
                    for (int c = 0; c < 2; ++c)
                        low[c] += std::sin (juce::MathConstants<double>::twoPi * (c3 * 0.5 * h + (c == 0 ? 0.31 : -0.27) * h) * t + h * 0.9 * c) / (h * (1.0 + 2.6 * (1.0 - open)));
                for (int c = 0; c < 2; ++c)
                {
                    air[c] += 0.22f * (rng.nextFloat() - 0.5f - air[c]);
                    (c == 0 ? l : r)[(size_t) i] += (float) (0.030 * low[c]) + air[c] * (float) (0.02 + 0.06 * open);
                }
            }
            for (int i = 0; i < 480; ++i) { const float g = (float) i / 480.0f; for (auto* x : { &l, &r }) (*x)[(size_t) (n - 1 - i)] *= g; }
            return std::shared_ptr<const Sound> (Sound::make (l, r, sr));
        }();
        return made;
    }
}

//==============================================================================
std::vector<ParamSpec> makeSpecs()
{
    std::vector<ParamSpec> s;
    const auto add = [&] (ParamSpec p) { s.push_back (std::move (p)); };

    add (make (mainIds[position], mainNames[position], 0, 100, 0, Unit::tenths));
    add (make (mainIds[scan], mainNames[scan], 0, 4, 1, Unit::times, 1.0f));
    add (make (mainIds[grainSize], mainNames[grainSize], 2, 2000, 120, Unit::ms, 63.0f));
    add (make (mainIds[shape], mainNames[shape], 0, 100, 50, Unit::amount));
    add (make (mainIds[variation], mainNames[variation], 0, 100, 0, Unit::tenths));
    add (make (mainIds[transpose], mainNames[transpose], -48, 48, 0, Unit::count));
    add (make (mainIds[spread], mainNames[spread], 0, 12, 0, Unit::semitones, 1.0f));
    add (make (mainIds[lfoFreq], mainNames[lfoFreq], 0.01f, 20, 1, Unit::hz, 0.45f));
    add (make (mainIds[lfoAmt], mainNames[lfoAmt], 0, 100, 100, Unit::percent));
    add (make (mainIds[fltFreq], mainNames[fltFreq], 20, 20000, 20000, Unit::hz, 632.0f));
    add (make (mainIds[volume], mainNames[volume], -60, 12, -12, Unit::dB, -12.0f));

    for (int m = 0; m < numMains; ++m)
        for (int c = 0; c < numSources; ++c)
        {
            if (! hasMod[m][c]) continue;
            const auto id = juce::String (mainIds[m]) + sourceIds[c], name = juce::String (mainNames[m]) + " " + sourceNames[c];
            if (m == scan && c == key)                              add (make (id, name, 0, 1, 0, Unit::toggle));
            else if (m == transpose && c != key)                    add (make (id, name, -48, 48, c == notePB ? 2.0f : 0.0f, Unit::semitones));
            else if (m == volume && (c == vel || c == lfo))         add (make (id, name, -48, 48, c == vel ? 12.0f : 0.0f, Unit::dB));
            else add (make (id, name, -200, 200, c == key && (m == transpose || m == fltFreq) ? 100.0f : 0.0f, Unit::amount));
        }

    add (make ("gPosVar", "Variation Pos", 0, 2000, 1000, Unit::ms, 400.0f));
    add (make ("gScanDist", "Scan Distance", 0, 100, 100, Unit::percent));
    add (make ("gScanLoop", "Scan Loop", 0, 1, 1, Unit::toggle));
    add (make ("gDensity", "Density", 1, 20, 4, Unit::count));
    add (make ("gReverse", "Reverse", 0, 100, 0, Unit::percent));
    add (make ("gSizeVar", "Variation Grain", -100, 100, 0, Unit::amount));
    add (make ("gTune", "Tune", -1, 1, 0, Unit::semitones));
    add (make ("gPitchVar", "Variation Tr", -24, 24, 0, Unit::semitones));
    add (make ("gVolVar", "Variation Vol", -36, 36, 0, Unit::dB));
    add (make ("gLfoQuant", "LFO Quant", 0, 100, 0, Unit::amount));
    add (make ("gLfoWheel", "Use Mod Wheel", 0, 1, 0, Unit::toggle));

    for (int e = 1; e <= 2; ++e)
    {
        const auto id = "gEnv" + juce::String (e), name = "Env " + juce::String (e);
        add (make (id + "Key", name + " Rate Key", -200, 200, 0, Unit::amount));
        add (make (id + "A", name + " A", 0.1f, 30000, 10, Unit::ms, 400.0f));
        add (make (id + "D", name + " D", 1, 60000, 1000, Unit::ms, 1500.0f));
        add (make (id + "S", name + " S", -60, 0, e == 1 ? 0.0f : -60.0f, Unit::dB, -12.0f));
        add (make (id + "R", name + " R", 1, 60000, 600, Unit::ms, 1500.0f));
    }

    add (pick ("gLfoMode", "LFO Mode", { "Hz", "Note", "Ratio" }, 0));
    {
        juce::StringArray notes;
        for (auto* t : noteNames) notes.add (t);
        add (pick ("gLfoNote", "LFO Note", notes, 5));
    }
    add (make ("gLfoRatio", "LFO Ratio", 0.05f, 16, 1, Unit::times, 1.0f));
    add (pick ("gLfoShape", "LFO Shape", { "Sine", "Tri", "Up", "Down", "Rect", "S&H", "Rand", "Move" }, 0));
    add (pick ("gLfoPhaseMode", "LFO Phase Mode", { "Free", "Phase" }, 0));
    add (make ("gLfoPhase", "LFO Phase", 0, 360, 0, Unit::degrees));
    add (make ("gLfoStereo", "LFO Stereo", 0, 180, 0, Unit::degrees));

    add (make ("gFltOn", "Filter", 0, 1, 1, Unit::toggle));
    add (pick ("gFltType", "Flt Type", { "LP 12", "LP 24", "LP+HP", "LP+No", "Notch", "No+No", "HP+No", "HP 12", "HP 24" }, 1));
    add (make ("gFltRes", "Res", 0.3f, 10, 1, Unit::plain, 2.0f));
    add (make ("gFltWidth", "Width", -48, 48, 0, Unit::semitones));

    add (pick ("gMode", "Grain Mode", { "Classic", "Loop", "Cloud" }, 0));
    add (make ("gMono", "Mono", 0, 1, 0, Unit::toggle));
    add (make ("gGlide", "Glide", 0, 2000, 1, Unit::ms, 200.0f));
    add (make ("gHold", "Hold", 0, 1, 0, Unit::toggle));

    jassert ((int) s.size() == numParams);
    return s;
}

//==============================================================================
Granite::Granite (te::PluginCreationInfo info)  : Effect (info, makeSpecs())
{
    ownOutput.store ((bool) state.getProperty (ownKey, false));
    refresh();
}

Granite::~Granite() = default;

double Granite::getTailLength() const
{
    return juce::jlimit (0.05, 60.0, const_cast<Granite*> (this)->getParam (env1R).getCurrentValue() * 0.001 + 0.01);
}

void Granite::restorePluginStateFromValueTree (const juce::ValueTree& v)
{
    Effect::restorePluginStateFromValueTree (v);
    for (auto& k : { sampleKey, lengthKey, ownKey })
        if (v.hasProperty (k)) state.setProperty (k, v[k], nullptr);
        else state.removeProperty (k, nullptr);
}

void Granite::valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& k)
{
    if (v == state && k == sampleKey) { taken = {}; refresh(); }
    if (v == state && k == ownKey)
    {
        const bool on = state.getProperty (ownKey, false);
        if (on) makeRing (rate);
        ownOutput.store (on);
    }
    Effect::valueTreePropertyChanged (v, k);
}

//==============================================================================
juce::StringArray Granite::getSampleIds() const
{
    return sourceId.isEmpty() ? juce::StringArray() : juce::StringArray { sourceId };
}

void Granite::refresh()
{
    const auto text = state[sampleKey].toString();
    const auto id = text.upToFirstOccurrenceOf ("|", false, false);
    label = id.isEmpty() ? txt ("Cuerdas en Do") : text.fromFirstOccurrenceOf ("|", false, false);

    if (loaded && ! missing && id == sourceId && taken.isEmpty()) { publish (kept.front()); return; }

    loaded = true;
    sourceId = id;
    std::shared_ptr<const Sound> s;
    if (id.isEmpty()) s = factory();
    else if (auto raw = kick::SampleStore::get().load (id, edit.editFileRetriever ? kick::SampleStore::projectSamples (edit.editFileRetriever()) : juce::File()))
        s = Sound::make (raw->L, raw->R, raw->sr);
    missing = s == nullptr;

    // La primera de la lista es siempre la guardada: a ella vuelve Cancelar
    if (! kept.empty() && std::count (kept.begin() + 1, kept.end(), kept.front()) == 0) kept.push_back (kept.front());
    if (kept.empty()) kept.push_back (s); else kept.front() = s;
    publish (s);
}

void Granite::publish (std::shared_ptr<const Sound> s)
{
    shown = s;
    ++revision;
    if (s != nullptr && std::find (kept.begin(), kept.end(), s) == kept.end()) kept.push_back (s);
    wanted.store (s.get());

    // Se sueltan las que ya no usa nadie
    for (size_t i = kept.size(); i-- > 1;)
        if (auto* p = kept[i].get(); p != wanted.load() && p != using_.load() && p != taking.load())
            kept.erase (kept.begin() + (std::ptrdiff_t) i);
}

/** La muestra que toca, marcada como en uso antes de fiarse de ella. */
const Sound* Granite::claim()
{
    for (;;)
    {
        auto* s = wanted.load();
        taking.store (s);
        if (wanted.load() == s) return s;
    }
}

bool Granite::setSample (const AudioPiece& piece, juce::String& error)
{
    float peak = 0.0f;
    for (auto* c : { &piece.left, &piece.right })
        for (float x : *c) if (std::isfinite (x)) peak = juce::jmax (peak, std::abs (x));
    if (piece.isEmpty() || ! (piece.sampleRate > 0) || peak < 1.0e-6f)
    {
        error = txt ("Ese audio está en silencio.");
        return false;
    }

    const auto id = piece.makeId();
    if (! kick::SampleStore::get().add (id, piece.left, piece.right, piece.sampleRate, maxSeconds))
        juce::Logger::writeToLog (txt ("Granite: la muestra no se ha podido guardar en ") + kick::SampleStore::get().getFolder().getFullPathName());

    if (auto* um = getUndoManager()) um->beginNewTransaction (txt ("Muestra de Granite"));
    const juce::String value = id + "|" + piece.name;
    if (state[sampleKey].toString() == value) cancelCapture();
    else state.setProperty (sampleKey, value, getUndoManager());
    return true;
}

void Granite::clearSample()
{
    if (auto* um = getUndoManager()) um->beginNewTransaction (txt ("Muestra de Granite"));
    state.setProperty (sampleKey, "", getUndoManager());
}

//==============================================================================
void Granite::makeRing (double sampleRate)
{
    if (auto* r = ring.load(); r != nullptr && r->rate == sampleRate) return;
    auto r = std::make_unique<Ring>();
    r->rate = sampleRate;
    const auto size = (size_t) juce::nextPowerOfTwo ((int) (sampleRate * (longestCapture + 1)));
    r->left = std::vector<std::atomic<float>> (size);
    r->right = std::vector<std::atomic<float>> (size);
    ring.store (r.get());
    rings.push_back (std::move (r));
}

void Granite::setOwnOutput (bool on)            { state.setProperty (ownKey, on, nullptr); }
int Granite::getCaptureSeconds() const          { return juce::jlimit (1, longestCapture, (int) state.getProperty (lengthKey, 4)); }
void Granite::setCaptureSeconds (int s)         { state.setProperty (lengthKey, s, nullptr); }

bool Granite::capture (juce::String& error)
{
    auto* r = ring.load();
    const auto end = r != nullptr ? r->written.load() : 0;
    const auto n = (int) juce::jmin (end, (juce::int64) (r != nullptr ? r->rate * getCaptureSeconds() : 0));
    AudioPiece p;
    p.sampleRate = r != nullptr ? r->rate : 0;
    p.name = "Captura " + juce::Time::getCurrentTime().formatted ("%H.%M.%S");
    float peak = 0.0f;

    if (n > 0)
    {
        const auto mask = (juce::int64) r->left.size() - 1;
        p.left.resize ((size_t) n);
        p.right.resize ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const auto at = (size_t) ((end - n + i) & mask);
            p.left[(size_t) i] = r->left[at].load (std::memory_order_relaxed);
            p.right[(size_t) i] = r->right[at].load (std::memory_order_relaxed);
            peak = juce::jmax (peak, std::abs (p.left[(size_t) i]), std::abs (p.right[(size_t) i]));
        }
    }

    if (peak < 1.0e-4f)
    {
        error = isListening() ? txt ("Todavía no ha sonado nada en la fuente.") : txt ("Elige primero la fuente.");
        return false;
    }

    taken = std::move (p);
    publish (Sound::make (taken.left, taken.right, taken.sampleRate));
    return true;
}

bool Granite::saveCapture (juce::String& error)
{
    if (taken.isEmpty()) return false;
    const auto piece = taken;
    return setSample (piece, error);
}

void Granite::cancelCapture()
{
    if (taken.isEmpty()) return;
    taken = {};
    publish (kept.front());
}

//==============================================================================
void Granite::prepare (double sr, int)
{
    if (isListening()) makeRing (sr);
    engine.prepare (sr);
    // El audio está parado: la muestra entra ya
    auto* s = claim();
    engine.setSound (s);
    using_.store (s);
    swapGain = 1.0f;
}

void Granite::record (const float* l, const float* r, int n)
{
    auto* to = ring.load (std::memory_order_acquire);
    if (to == nullptr) return;
    const auto at = to->written.load (std::memory_order_relaxed), mask = (juce::int64) to->left.size() - 1;
    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        to->left[(size_t) ((at + i) & mask)].store (l[i], std::memory_order_relaxed);
        to->right[(size_t) ((at + i) & mask)].store (r[i], std::memory_order_relaxed);
        peak = juce::jmax (peak, std::abs (l[i]), std::abs (r[i]));
    }
    to->written.store (at + n, std::memory_order_release);
    inputLevel.store (juce::jmax (peak, inputLevel.load (std::memory_order_relaxed) * std::exp (-(float) n / (float) (0.25 * rate))), std::memory_order_relaxed);
}

void Granite::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0) return;

    numEvents = nextEvent = blockPosition = 0;
    if (panic.exchange (false)) engine.reset();

    if (auto* midi = fc.bufferForMidiMessages)
    {
        const auto add = [&] (Midi::Type type, int at, int channel, int noteNumber, float value)
        {
            if (numEvents >= (int) events.size()) return;
            // En orden y sin pedir memoria: casi siempre ya vienen ordenados
            int i = numEvents++;
            for (; i > 0 && events[(size_t) i - 1].position > at; --i) events[(size_t) i] = events[(size_t) i - 1];
            events[(size_t) i] = { type, at, channel, noteNumber, value };
        };
        if (midi->isAllNotesOff) add (Midi::allNotesOff, 0, 1, 0, 0);
        const int start = fc.bufferStartSample, last = start + fc.bufferNumSamples - 1;
        for (auto& m : *midi)
        {
            // Como el 4OSC de Tracktion: si el tiempo redondea al final del bloque, se queda en la última muestra
            const int at = juce::jlimit (start, last, juce::roundToInt (m.getTimeStamp() * rate)) - start, ch = m.getChannel();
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
                else if (m.getControllerNumber() == 74) add (Midi::slide, at, ch, 0, v);
                else if (m.getControllerNumber() == 64) add (Midi::sustain, at, ch, 0, v);
            }
        }
    }

    Effect::applyToBuffer (fc);
    engine.publish (view);
}

void Granite::process (float* L, float* R, int n, const fx::BlockInfo& bi)
{
    if (! ownOutput.load (std::memory_order_relaxed) && scL != nullptr) record (scL, scR, n);

    for (int i = 0; i < numParams; ++i) now[(size_t) i] = value (i);
    std::fill (L, L + n, 0.0f);
    std::fill (R, R + n, 0.0f);

    // Al cambiar de muestra, lo que suena se apaga en 4 ms, y la nueva entra igual
    const bool changing = wanted.load (std::memory_order_acquire) != engine.getSound();
    if (changing && (engine.isSilent() || swapGain <= 0.0f))
    {
        auto* s = claim();
        engine.setSound (s);
        using_.store (s);
    }

    for (int done = 0; done < n;)
    {
        while (nextEvent < numEvents && events[(size_t) nextEvent].position <= blockPosition + done)
            engine.handle (events[(size_t) nextEvent++], now.data());
        const int until = nextEvent < numEvents ? juce::jmin (n, events[(size_t) nextEvent].position - blockPosition) : n;
        engine.render (L + done, R + done, until - done, now.data(), bi.bpm);
        done = until;
    }
    blockPosition += n;

    const float target = wanted.load (std::memory_order_relaxed) != engine.getSound() ? 0.0f : 1.0f;
    if (swapGain != target || target < 1.0f)
    {
        const float step = (float) (1.0 / (0.004 * rate)) * (target > swapGain ? 1.0f : -1.0f);
        for (int i = 0; i < n; ++i)
        {
            swapGain = juce::jlimit (0.0f, 1.0f, swapGain + step);
            L[i] *= swapGain;
            R[i] *= swapGain;
        }
    }

    if (ownOutput.load (std::memory_order_relaxed)) record (L, R, n);
}

void registerGranite (te::Engine& e)            { e.getPluginManager().createBuiltInType<Granite>(); }
}
