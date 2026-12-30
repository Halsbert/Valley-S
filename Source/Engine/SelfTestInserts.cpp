// Autopruebas de los efectos de la biblioteca (los de Valley y un VST3) metidos en la cadena de ORIGIN.
// Las cuentas de la cadena se miden aparte, con efectos de mentira: Tests/Origin/medir_insertados.py.
#include "SelfTestArrange.h"
#include "ClipAudio.h"
#include "Kick/KickSamples.h"
#include "Effects/Estuario.h"
#include "NativeHelpers.h"
#include "Origin2/Origin2.h"
#include "UI/Origin2/OriginWindowTest.h"

namespace valley
{
namespace
{
    using namespace origin2;
    constexpr double rate = 48000.0;
    constexpr int block = 512;
    using Audio = juce::AudioBuffer<float>;
    using Notes = std::vector<std::pair<int, juce::MidiMessage>>;

    te::PluginRenderContext at (Audio& b, te::MidiMessageArray* midi, int k)
    {
        const auto start = te::TimePosition::fromSeconds (k * block / rate);
        return { &b, 0, block, midi, 0.0, { start, start + te::TimeDuration::fromSeconds (block / rate) }, false, false, false, false };
    }
    Audio play (Origin2& s, const Notes& events, int blocks, std::function<void (int)> each = {})
    {
        Audio out (2, blocks * block), b (2, block);
        for (int k = 0; k < blocks; ++k)
        {
            if (each) each (k);
            te::MidiMessageArray midi;
            for (auto& [when, m] : events) if (when == k) midi.addMidiMessage (m, 0.0, te::MPESourceID());
            b.clear();
            s.applyToBuffer (at (b, &midi, k));
            for (int c = 0; c < 2; ++c) out.copyFrom (c, k * block, b, c, 0, block);
        }
        return out;
    }
    /** Ese audio por un efecto suelto, en trozos de n. */
    Audio through (te::Plugin& p, const Audio& in, int n)
    {
        Audio out (2, in.getNumSamples()), b (2, n);
        for (int k = 0; k < in.getNumSamples() / n; ++k)
        {
            for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, in, c, k * n, n);
            p.applyToBuffer ({ &b, 0, n, nullptr, 0.0, { te::TimePosition::fromSeconds (k * n / rate), te::TimeDuration::fromSamples (n, rate) }, false, false, false, false });
            for (int c = 0; c < 2; ++c) out.copyFrom (c, k * n, b, c, 0, n);
        }
        return out;
    }
    float level (const Audio& b, int from, int to)      { return b.getMagnitude (from * block, (to - from) * block); }
    /** La mayor diferencia entre a y b por `scale`, con b `late` muestras más tarde. */
    float apart (const Audio& a, const Audio& b, int late = 0, float scale = 1.0f, int from = 0)
    {
        float worst = 0;
        for (int c = 0; c < 2; ++c) for (int i = from; i + late < std::min (a.getNumSamples(), b.getNumSamples()); ++i) worst = std::max (worst, std::abs (a.getSample (c, i) * scale - b.getSample (c, i + late)));
        return worst;
    }
    double rms (const Audio& a, const Audio* minus = nullptr)
    {
        double sum = 0;
        for (int c = 0; c < 2; ++c) for (int i = 0; i < a.getNumSamples(); ++i) { const double x = a.getSample (c, i) - (minus != nullptr ? minus->getSample (c, i) : 0.0f); sum += x * x; }
        return std::sqrt (sum / (2.0 * a.getNumSamples())) + 1.0e-12;
    }
    float inDb (double x)                               { return (float) (20.0 * std::log10 (std::max (1.0e-12, x))); }
    void wait (int ms)                                  { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
    std::pair<int, juce::MidiMessage> on (int k, int note, float velocity = 0.8f)       { return { k, juce::MidiMessage::noteOn (1, note, velocity) }; }
    std::pair<int, juce::MidiMessage> off (int k, int note)                             { return { k, juce::MidiMessage::noteOff (1, note) }; }
    int choiceOf (Origin2& s, int i)                    { return juce::roundToInt (s.getParam (i).getCurrentExplicitValue()); }
    Origin2* fresh (const te::Plugin::Ptr& p)           { return dynamic_cast<Origin2*> (p.get()); }
    Audio renderTrack (te::AudioTrack& track, const juce::File& file, double seconds)
    {
        file.deleteFile();
        juce::WavAudioFormat wav;
        te::Renderer::Parameters p (track.edit);
        p.destFile = file;
        p.audioFormat = &wav;
        p.bitDepth = 32;
        p.sampleRateForAudio = rate;
        p.blockSizeForAudio = block;
        p.time = { te::TimePosition(), te::TimePosition::fromSeconds (seconds) };
        p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { &track });
        p.usePlugins = true;
        p.useMasterPlugins = false;
        p.canRenderInMono = false;
        p.checkNodesForAudio = false;
        p.ditheringEnabled = false;
        te::Renderer::renderToFile ("dentro", p);
        AudioPiece piece;
        clipaudio::readFile (file, piece);
        Audio b (2, piece.length());
        if (piece.length() > 0) { b.copyFrom (0, 0, piece.left.data(), piece.length()); b.copyFrom (1, 0, (piece.right.empty() ? piece.left : piece.right).data(), piece.length()); }
        return b;
    }
}

juce::PluginDescription findTestPlugin (AudioEngine& audio)
{
    const auto path = juce::SystemStats::getEnvironmentVariable ("VALLEY_TEST_VST3", {});
    if (path.isEmpty() || ! juce::File (path).exists()) return {};
    juce::OwnedArray<juce::PluginDescription> found;
    for (auto* f : audio.getPluginFormats().getFormats()) if (f->getName() == "VST3") audio.getKnownPlugins().scanAndAddFile (path, true, found, *f);
    for (auto& d : audio.getExternalPlugins (false)) if (d.name == "Valley Test Gain") return d;
    return {};
}

void runInsertTests (AudioEngine& audio, const juce::File& folder, const SelfTestCheck& check)
{
    std::cout << "  ..    ORIGIN, con efectos dentro" << std::endl;
    const auto say = [&] (bool ok, const juce::String& what)    { check (ok, "ORIGIN, dentro: " + what); };
    audio.newProject();
    for (auto* each : audio.getTracks()) audio.deleteTrack (each);
    audio.setBpm (120.0);
    auto& edit = audio.getEdit();
    auto& undo = edit.getUndoManager();
    juce::String error;

    // Para tocarlos a mano, sueltos: los de una pista puede estar tocándolos la tarjeta
    const auto loose = [&] (juce::ValueTree state = {})
    {
        auto p = state.isValid() ? edit.getPluginCache().createNewPlugin (state) : edit.getPluginCache().createNewPlugin (Origin2::xmlTypeName, {});
        if (auto* o = fresh (p)) { o->finishLoading(); o->baseClassInitialise ({ te::TimePosition(), rate, block }); }
        return p;
    };
    // Con los mandos ya en su sitio, desde el principio
    const auto restart = [] (te::Plugin& p) { p.baseClassDeinitialise(); p.baseClassInitialise ({ te::TimePosition(), rate, block }); };
    // Un sonido con de todo por dentro, flojo para no llegar al techo de la salida, y sin nada al azar
    const auto simple = [] (Origin2& o)
    {
        std::vector<std::pair<int, float>> v { { volume, 0.0f }, { velocity, 0.0f }, { osc (0, oscOn), 1.0f }, { osc (0, oscPosition), 60.0f }, { osc (0, oscLevel), -14.0f }, { osc (0, oscRandom), 0.0f }, { filterOn, 0.0f }, { env (0, envRelease), 120.0f } };
        o.setMany (v, "test");
    };
    const Notes phrase { on (0, 45), on (12, 57), off (30, 45), off (40, 57) };
    auto plain = loose();
    simple (*fresh (plain));
    restart (*plain);
    const auto dry = play (*fresh (plain), phrase, 90);

    //--- Uno por uno, todos los de Valley: dentro suena como suelto, con lo que sale de las voces y en los mismos trozos de 32
    {
        constexpr float down = 0.0630957f;              // el volumen de ORIGIN va detrás de la cadena: a −24 dB, por mucho que suba el efecto no se llega al techo de la salida
        juce::StringArray wrong, silent, notes;
        double worst = -200;
        juce::String worstName;
        int count = 0;
        for (auto& type : fx::getEffectTypes())
        {
            auto p = loose();
            auto& o = *fresh (p);
            simple (o);
            o.setMany ({ { (int) volume, -24.0f } }, "test");
            const int i = o.addInsert (type.xmlType, error);
            auto* inside = o.getInsert (i);
            if (i != 0 || inside == nullptr || o.getFxName (fxInsert) != type.name) { wrong.add (type.name + ": no entra " + error); continue; }
            ++count;
            restart (o);
            const auto x = play (o, phrase, 90);
            auto alone = edit.getPluginCache().createNewPlugin (type.xmlType, {});
            const auto reference = [&] (int n)
            {
                alone->baseClassInitialise ({ te::TimePosition(), rate, 64 });
                auto y = through (*alone, dry, n);
                alone->baseClassDeinitialise();
                y.applyGain (down);
                return y;
            };
            const auto y = reference (32);
            const auto large = reference (512);
            alone->baseClassInitialise ({ te::TimePosition(), rate, 64 });
            const int late = dynamic_cast<fx::Effect*> (alone.get())->latencyInSamples();
            alone->baseClassDeinitialise();
            const auto difference = inDb (rms (x, &y) / rms (y));
            notes.add (type.name + fmt (" %.0f (%.0f)", difference, inDb (rms (large, &y) / rms (y))));
            if (o.latencyInSamples() != Engine::latency + late) wrong.add (type.name + fmt (": dice %d de retardo y son %d", o.latencyInSamples(), Engine::latency + late));
            if (level (x, 2, 28) < 0.004f * down) silent.add (type.name);
            if (difference > worst) { worst = difference; worstName = type.name; }
            p->baseClassDeinitialise();
        }
        std::cout << "        diferencia con llevarlo suelto, en dB (y la suya propia entre trozos de 32 y de 512): " << notes.joinIntoString (", ") << std::endl;
        say (wrong.isEmpty() && silent.isEmpty() && count == (int) fx::getEffectTypes().size(), fmt ("caben los %d efectos de Valley, y suenan  ", count) + (wrong.isEmpty() ? juce::String() : wrong.joinIntoString (" / ")) + (silent.isEmpty() ? juce::String() : "  mudos: " + silent.joinIntoString (", ")));
        say (worst < -100.0, txt ("y suenan como sueltos: el que más cambia, ") + worstName + fmt (" (%.0f dB)", worst));
    }

    //--- Sitios, nombres y límites
    {
        auto p = loose();
        auto& o = *fresh (p);
        simple (o);
        const auto order = [&o] { std::array<float, numFxParams> v {}; for (int k = 0; k < numFx; ++k) v[(size_t) (fxSlot + k)] = o.getParam (fxp (fxSlot + k)).getCurrentValue(); return Rack::orderOf (v.data()); };
        const char* const four[] = { "Auto Filter", "Redux", "Utility", "EQ Eight" };
        const auto typeOf = [] (const juce::String& name) { for (auto& t : fx::getEffectTypes()) if (t.name == name) return juce::String (t.xmlType); return juce::String(); };
        bool last = true;
        for (int i = 0; i < 4; ++i) last = last && o.addInsert (typeOf (four[i]), error) == i && order()[(size_t) numFx - 1] == fxInsert + i;
        const int fifth = o.addInsert (typeOf ("Gate"), error);
        say (last && fifth == -1 && error.isNotEmpty() && o.getGuests().size() == 4, txt ("cada uno entra el último de la cadena; caben cuatro, y al quinto dice que no: ") + error);
        restart (o);
        const auto wet = play (o, phrase, 60);
        const int middle = o.addInsert (typeOf ("Saturator"), error, 1);
        say (middle == 1 && o.getFxName (fxInsert + 1) == "Saturator" && o.getFxName (fxInsert) == "Auto Filter" && order()[(size_t) numFx - 1] == fxInsert + 3, "cambiar uno por otro lo deja en su sitio");
        undo.undo();
        say (o.getFxName (fxInsert + 1) == "Redux", "y se deshace de una vez");
        o.removeInsert (0);
        say (o.getInsert (0) == nullptr && o.getFxName (fxInsert) == "Insert 1" && o.getGuests().size() == 3, "quitarlo lo quita");
        undo.undo();
        restart (o);
        const auto again = play (o, phrase, 60);
        say (o.getGuests().size() == 4 && apart (wet, again) < 1.0e-6f, fmt ("y al deshacer vuelve con todo: suena igual (%.0f dB)", inDb (apart (wet, again))));
        juce::String no;
        say (o.addInsert (Origin2::xmlTypeName, no) == -1 && o.addInsert ("4osc", no) == -1 && o.addInsert ("nada", no) == -1, "un instrumento no entra");
        p->baseClassDeinitialise();
    }

    //--- La matriz les mueve los mandos: lo que se oye cambia, lo guardado no
    const auto knobOf = [] (te::Plugin& e, const juce::String& name) -> te::AutomatableParameter* { for (auto* a : e.getAutomatableParameters()) if (a->getParameterName().containsIgnoreCase (name)) return a; return nullptr; };
    const auto connect = [] (Origin2& o, int r, int from, int dest, float amount) { o.setMany ({ { route (r, routeSource), (float) from }, { route (r, routeDest), (float) dest }, { route (r, routeAmount), amount }, { route (r, routeOn), 1.0f } }, "test"); };
    {
        auto p = loose(), q = loose();
        auto &o = *fresh (p), &r = *fresh (q);
        for (auto* each : { &o, &r }) { simple (*each); each->addInsert ("valleyUtility", error); }
        auto* gain = o.getInsert (0) != nullptr ? knobOf (*o.getInsert (0), "Gain") : nullptr;
        say (gain != nullptr, "Utility tiene su Gain");
        if (gain == nullptr) return;
        const float was = gain->getCurrentValue();
        const int dest = o.destFor (0, *gain, true);
        connect (o, 0, fromMacro, dest, 20.0f);
        o.setMany ({ { (int) macro0, 100.0f } }, "test");
        // Lo mismo, puesto a mano en el otro
        auto* other = knobOf (*r.getInsert (0), "Gain");
        other->setParameter (other->valueRange.convertFrom0to1 (juce::jmin (1.0f, other->valueRange.convertTo0to1 (was) + 0.2f)), juce::sendNotificationSync);
        for (auto* each : { &o, &r }) restart (*each);
        const auto a = play (o, phrase, 60), b = play (r, phrase, 60);
        say (dest == toGuest && o.getDestName (dest) == "Utility Gain" && apart (a, b, 0, 1.0f, 2048) < 2.0e-4f && level (a, 2, 28) > 1.2f * level (dry, 2, 28) && gain->getCurrentValue() == was,
             txt ("un macro le mueve Gain, suena como ponerlo a mano y el suyo no cambia: ") + o.getDestName (dest) + fmt (" (a %.0f dB)", inDb (apart (a, b, 0, 1.0f, 2048))));
        // Con un LFO: se mueve de verdad, y no hay saltos entre trozos de 32 (−40 dB de una muestra a otra sería un escalón)
        connect (o, 0, fromLfo, dest, 40.0f);
        const auto c = play (o, phrase, 60);
        float low = 10, high = 0;
        for (int k = 2; k < 28; ++k) { low = std::min (low, level (c, k, k + 1)); high = std::max (high, level (c, k, k + 1)); }
        say (high > 1.5f * low && gain->getCurrentValue() == was, fmt ("y un LFO: va de %.3f a %.3f", low, high));
        // Al quitarlo de la cadena se va lo que lo movía, y al deshacer vuelve todo
        const int more = o.destFor (0, *knobOf (*o.getInsert (0), "Pan"), true);
        connect (o, 1, fromMacro + 1, more, 30.0f);
        connect (o, 2, fromMacro + 1, toInsertMix, -30.0f);
        o.removeInsert (0);
        const bool gone = choiceOf (o, route (0, routeDest)) == noDest && choiceOf (o, route (1, routeDest)) == noDest && choiceOf (o, route (2, routeDest)) == noDest && o.getGuestKnob (0).insert < 0;
        undo.undo();
        const bool back = choiceOf (o, route (0, routeDest)) == dest && choiceOf (o, route (1, routeDest)) == more && choiceOf (o, route (2, routeDest)) == toInsertMix && o.getGuestKnob (0).param == gain;
        say (gone && back, txt ("al quitarlo se quitan sus rutas, y al deshacer vuelven, de una vez"));
        // No quedan más de ocho
        int given = 0;
        for (auto* a_ : o.getInsert (0)->getAutomatableParameters()) if (Origin2::canModulate (*a_) && o.destFor (0, *a_, true) != noDest) ++given;
        o.addInsert ("valleyEqEight", error);
        for (auto* a_ : o.getInsert (1) != nullptr ? o.getInsert (1)->getAutomatableParameters() : juce::Array<te::AutomatableParameter*>())
            if (const int d = o.destFor (1, *a_, true); d != noDest) { ++given; connect (o, 3 + given % 12, fromMacro, d, 5.0f); }
        say (given >= numGuestKnobs && o.getGuestKnob (numGuestKnobs - 1).param != nullptr, fmt ("caben %d mandos de fuera en la matriz a la vez", (int) numGuestKnobs));
        for (auto& each : { p, q }) each->baseClassDeinitialise();
    }

    //--- Viajan: con el preset (también a un archivo), con el proyecto y de A a B
    {
        auto p = loose();
        auto& o = *fresh (p);
        simple (o);
        o.addInsert ("valleyAutoFilter", error);
        o.addInsert ("valleyEstuario", error);
        o.addInsert ("valleySaturator", error);
        auto* cutoff = knobOf (*o.getInsert (0), "Freq");
        if (cutoff != nullptr) { cutoff->setParameter (cutoff->valueRange.convertFrom0to1 (0.45f), juce::sendNotificationSync); connect (o, 0, fromLfo, o.destFor (0, *cutoff, true), 25.0f); }
        o.setMany ({ { fxp (insMix + 1), 70.0f }, { fxp (fxLane + fxInsert + 2), 1.0f }, { fxp (fxSlot + 0), (float) (fxInsert + 2) }, { fxp (fxSlot + numFx - 1), 0.0f } }, "test");
        AudioPiece room;
        room.name = "Tubo";
        room.sampleRate = 48000;
        for (int i = 0; i < 9000; ++i) room.left.push_back ((float) std::exp (-i / 1500.0) * (float) std::sin (i * 0.31 + 2.0e-5 * i * i));
        auto* ir = dynamic_cast<fx::ImpulseEditor*> (o.getInsert (1));
        say (cutoff != nullptr && ir != nullptr && ir->setImpulse (room, error), txt ("un filtro con un LFO, una reverb con su muestra y una saturación por el carril B"));
        const auto again = [&] (Origin2& x) { wait (150); restart (x); wait (400); return play (x, phrase, 90); };
        const auto x = again (o);
        say (o.getSampleIds().size() == 1 && level (x, 60, 85) > 1.0e-4f, "y la muestra cuenta como suya");

        const auto file = folder.getChildFile ("con efectos.origin");
        file.deleteFile();
        const auto patch = o.makePatch();
        const bool wrote = Presets::write (file, patch, "con efectos", error);
        auto q = loose();
        juce::String note;
        const bool loaded = fresh (q)->loadPreset (Presets::read (file, error), note);
        const auto y = again (*fresh (q));
        say (wrote && loaded && note.isEmpty() && fresh (q)->getGuests().size() == 3 && ! fresh (q)->isEdited() && fresh (q)->getDestName (toGuest).startsWith ("Auto Filter") && apart (x, y) < 1.0e-5f,
             fmt ("en un preset, en su archivo (%d kB), con sus mandos en la matriz: suena igual (%.0f dB)  ", (int) (file.getSize() / 1024), inDb (apart (x, y))) + note + error);
        say (Presets::tagsOf (patch).contains ("Auto Filter"), txt ("y se puede buscar por el nombre de lo que lleva dentro"));

        auto r = loose (o.state.createCopy());
        const auto z = again (*fresh (r));
        say (fresh (r)->getGuests().size() == 3 && apart (x, z) < 1.0e-5f, fmt ("al abrir el proyecto suena igual (%.0f dB)", inDb (apart (x, z))));

        // Un cambio en uno de ellos cuenta como tocado, y Compare y A/B lo llevan
        auto& t = *fresh (q);
        auto* drive = knobOf (*t.getInsert (2), "Drive");
        const float before = drive->getCurrentValue();
        drive->setParameter (before + 6.0f, juce::sendNotificationSync);
        const bool edited = t.isEdited();
        t.compare (true);
        const float original = knobOf (*t.getInsert (2), "Drive")->getCurrentValue();
        t.compare (false);
        const float mine = knobOf (*t.getInsert (2), "Drive")->getCurrentValue();
        say (edited && original == before && mine == before + 6.0f, "tocar uno cuenta, y Compare lo lleva y lo trae");
        t.chooseSlot (true);
        t.removeInsert (0);
        t.addInsert ("valleyRedux", error, 1);
        const bool onB = t.getInsert (0) == nullptr && t.getFxName (fxInsert + 1) == "Redux";
        t.chooseSlot (false);
        const bool onA = t.getFxName (fxInsert) == "Auto Filter" && t.getFxName (fxInsert + 1) == "Estuario" && t.getDestName (toGuest).startsWith ("Auto Filter");
        t.chooseSlot (true);
        say (onB && onA && t.getInsert (0) == nullptr && t.getFxName (fxInsert + 1) == "Redux", "cada lado de A/B, con los suyos");

        // Un preset sin nada dentro los quita; deshacer los devuelve
        t.loadPreset (Presets::factory()[0].patch, note);
        const bool none = t.getGuests().isEmpty();
        undo.undo();
        say (none && t.getGuests().size() == 2 && t.getFxName (fxInsert + 1) == "Redux", "cargar otro preset los cambia, y se deshace");

        // Las variaciones no los tocan
        auto v = loose();
        auto& w = *fresh (v);
        w.loadPreset (Presets::read (file, error), note);
        w.vary ({ 7, 40.0f, lockSub | lockTuning | lockLevel });
        const bool varied = w.isVaried() && w.getGuests().size() == 3;
        const auto values = juce::JSON::toString (w.makePatch()["inserts"], true) == juce::JSON::toString (o.makePatch()["inserts"], true);
        w.backToOriginal();
        say (varied && values && ! w.isVaried() && ! w.isEdited(), txt ("las variaciones los dejan como están"));
        for (auto& each : { p, q, r, v }) each->baseClassDeinitialise();
    }

    //--- Uno que no está en este ordenador: no se pierde
    {
        auto* values = new juce::DynamicObject();
        for (auto [k, v] : { std::pair { "name", "Efecto Que Falta" }, { "manufacturer", "Nadie" }, { "uid", "1234abcd" }, { "filename", "C:\\VST3\\Falta.vst3" }, { "state", "4.Yes4" } }) values->setProperty (k, v);
        auto* effect = new juce::DynamicObject();
        effect->setProperty ("type", "vst");
        effect->setProperty ("name", "Efecto Que Falta");
        effect->setProperty ("values", juce::var (values));
        auto p = loose();
        auto& o = *fresh (p);
        simple (o);
        auto patch = o.makePatch();
        patch.getDynamicObject()->setProperty ("inserts", juce::Array<juce::var> { juce::var(), juce::var (effect) });
        juce::String note;
        const bool ok = o.loadPreset (patch, note);
        restart (o);
        const auto x = play (o, phrase, 60);
        const auto kept = o.makePatch()["inserts"][1];
        const int late = o.getInsertLatency (1);
        say (ok && note.contains ("Efecto Que Falta") && o.getInsert (1) != nullptr && Origin2::isMissing (*o.getInsert (1)) && apart (dry, x, late) < 1.0e-6f && kept["values"]["state"].toString() == "4.Yes4",
             txt ("un preset con un VST3 que no está lo dice, deja pasar el sonido y guarda sus ajustes: ") + note);
        p->baseClassDeinitialise();
    }

    //--- Un VST3 de verdad: el de prueba, una ganancia con 10 ms de retardo
    const auto tester = findTestPlugin (audio);
    if (tester.name.isEmpty()) std::cout << "  --    ORIGIN, dentro: sin VST3 de prueba (VALLEY_TEST_VST3)" << std::endl;
    else
    {
        constexpr int late = 480 + 64;                          // lo suyo y el trozo de 64 en el que se toca
        auto p = loose();
        auto& o = *fresh (p);
        simple (o);
        const int i = o.addInsert (tester, error);
        auto* ext = dynamic_cast<te::ExternalPlugin*> (o.getInsert (0));
        say (i == 0 && ext != nullptr && ext->getAudioPluginInstance() != nullptr && o.getFxName (fxInsert) == "Valley Test Gain", "un VST3 entra en la cadena  " + error);
        if (ext == nullptr || ext->getAudioPluginInstance() == nullptr) return;
        auto* gain = knobOf (*ext, "Gain");
        restart (o);
        const auto half = play (o, phrase, 60);
        say (o.getInsertLatency (0) == late && o.latencyInSamples() == Engine::latency + late && apart (dry, half, late, 0.5f) < 1.0e-6f,
             fmt ("suena por él, a la mitad como dice, y ORIGIN declara lo que tarda (%d muestras): %.0f dB", o.latencyInSamples(), inDb (apart (dry, half, late, 0.5f))));
        o.setMany ({ { fxp (insMix), 50.0f } }, "test");
        restart (o);
        const auto mixed = play (o, phrase, 60);
        o.setMany ({ { fxp (insMix), 100.0f }, { fxp (insOn), 0.0f } }, "test");
        restart (o);
        const auto bypassed = play (o, phrase, 60);
        o.setMany ({ { fxp (insOn), 1.0f } }, "test");
        say (apart (dry, mixed, late, 0.75f) < 1.0e-6f && apart (dry, bypassed, late) < 1.0e-6f, fmt ("a medias no hay filtro peine, y apagado sale lo de siempre, en el mismo sitio (%.0f y %.0f dB)", inDb (apart (dry, mixed, late, 0.75f)), inDb (apart (dry, bypassed, late))));

        // La matriz se lo mueve, y lo que haga el usuario en su ventana mientras tanto es lo que se guarda
        const int dest = o.destFor (0, *gain, true);
        connect (o, 0, fromMacro, dest, 30.0f);
        o.setMany ({ { (int) macro0, 100.0f } }, "test");
        restart (o);
        const auto more = play (o, phrase, 60);
        wait (80);
        say (dest != noDest && o.getDestName (dest) == "Valley Test Gain Gain" && apart (dry, more, late, 0.8f, 4096) < 1.0e-5f && std::abs (gain->getCurrentValue() - 0.5f) < 1.0e-5f,
             fmt ("la matriz le mueve un mando: sale por 0,8 (%.0f dB) y el suyo sigue en %.2f", inDb (apart (dry, more, late, 0.8f, 4096)), gain->getCurrentValue()));
        auto* raw = ext->getAudioPluginInstance()->getParameters()[0];
        raw->beginChangeGesture();
        raw->setValueNotifyingHost (0.25f);
        raw->endChangeGesture();
        play (o, { on (0, 50), off (4, 50) }, 12);              // el audio vuelve a poner lo movido antes de que llegue el aviso
        wait (80);
        const float told = gain->getCurrentValue();
        restart (o);
        const auto moved = play (o, phrase, 60);
        say (std::abs (told - 0.25f) < 1.0e-5f && apart (dry, moved, late, 0.55f, 4096) < 1.0e-5f, fmt ("si el usuario lo mueve a la vez en la ventana del plugin, vale lo suyo (%.2f) y la matriz suma encima (%.0f dB)", told, inDb (apart (dry, moved, late, 0.55f, 4096))));

        // Guardar con el mando movido: vuelve lo del usuario, no lo movido
        o.flushPluginStateToValueTree();
        auto q = loose (o.state.createCopy());
        auto& c = *fresh (q);
        restart (c);
        const auto copied = play (c, phrase, 60);
        const float kept = c.getInsert (0) != nullptr ? knobOf (*c.getInsert (0), "Gain")->getCurrentValue() : -1.0f;
        say (std::abs (kept - 0.25f) < 1.0e-4f && apart (moved, copied, 0, 1.0f, 4096) < 1.0e-4f, fmt ("al guardar y abrir el proyecto suena igual, y el mando sigue donde lo dejó el usuario (%.2f; %.0f dB)", kept, inDb (apart (moved, copied, 0, 1.0f, 4096))));

        // Con el preset, y de A a B sin volver a cargarlo
        juce::String note;
        auto r = loose();
        const bool loaded = fresh (r)->loadPreset (juce::JSON::parse (juce::JSON::toString (o.makePatch())), note);
        wait (30);
        const bool same = loaded && note.isEmpty() && fresh (r)->getInsert (0) != nullptr && std::abs (knobOf (*fresh (r)->getInsert (0), "Gain")->getCurrentValue() - 0.25f) < 1.0e-4f && ! fresh (r)->isEdited();
        auto& t = *fresh (r);
        auto* before = t.getInsert (0);
        wait (1100);                                            // recién cargado, un VST3 aún cambia mandos por su cuenta: lo del primer segundo no cuenta
        t.chooseSlot (true);
        knobOf (*t.getInsert (0), "Gain")->setParameter (0.9f, juce::sendNotificationSync);
        const bool edited = t.isEdited();
        t.chooseSlot (false);
        wait (30);
        const float onA = knobOf (*t.getInsert (0), "Gain")->getCurrentValue();
        t.chooseSlot (true);
        wait (30);
        const float onB = knobOf (*t.getInsert (0), "Gain")->getCurrentValue();
        say (same, "va en el preset, con su estado  " + note);
        say (edited && t.getInsert (0) == before && std::abs (onA - 0.25f) < 1.0e-4f && std::abs (onB - 0.9f) < 1.0e-4f, fmt ("tocarlo cuenta como cambio, y A y B llevan cada uno el suyo sin cargarlo otra vez (%.2f y %.2f)", onA, onB));

        // Quitarlo y deshacer: vuelve con su valor, y el retardo va y viene
        gain->setParameter (0.7f, juce::sendNotificationSync);
        o.removeInsert (0);
        const int without = o.latencyInSamples();
        undo.undo();
        wait (30);
        say (without == Engine::latency && o.latencyInSamples() == Engine::latency + late && o.getInsert (0) != nullptr && std::abs (knobOf (*o.getInsert (0), "Gain")->getCurrentValue() - 0.7f) < 1.0e-4f, "quitarlo devuelve el retardo, y deshacer lo trae con su valor");
        for (auto& each : { p, q, r }) each->baseClassDeinitialise();

        // En una pista: es de esa pista, sus mandos se pueden automatizar desde el arreglo, y al exportar cae en su sitio
        auto* track = audio.addInstrumentTrack();
        auto* s = dynamic_cast<Origin2*> (audio.setNativeInstrument (*track, Origin2::xmlTypeName));
        simple (*s);
        s->addInsert (tester, error);
        auto* mine = knobOf (*s->getInsert (0), "Gain");
        say (AudioEngine::getTrackOf (*mine) == track && AudioEngine::getTrackParameters (*track).contains (mine) && AudioEngine::getParameterDisplayName (*mine) == "ORIGIN / Valley Test Gain: Gain", "en su pista, sus mandos salen entre los que se automatizan: " + AudioEngine::getParameterDisplayName (*mine));
        audio.selectTrack (track);
        auto clip = track->insertMIDIClip ("dentro", { te::TimePosition(), te::TimePosition::fromSeconds (2.0) }, nullptr);
        if (clip != nullptr) clip->getSequence().addNote (45, te::BeatPosition(), te::BeatDuration::fromBeats (3), 100, 0, nullptr);
        const auto file = folder.getChildFile ("dentro.wav");
        const auto exported = renderTrack (*track, file, 2.0);
        mine->getCurve().addPoint (te::TimePosition(), 0.0f, 0.0f, nullptr);
        mine->getCurve().addPoint (te::TimePosition::fromSeconds (1.0), 1.0f, 0.0f, nullptr);
        const auto rising = renderTrack (*track, file, 2.0);
        mine->getCurve().clear (nullptr);
        s->removeInsert (0);
        const auto alone = renderTrack (*track, file, 2.0);
        const auto near = [&] (double when) { const int a = (int) (when * rate); return rising.getMagnitude (a, 2400) / std::max (1.0e-6f, alone.getMagnitude (a, 2400)); };
        say (apart (alone, exported, 0, 0.5f) < 1.0e-5f && alone.getMagnitude (0, 48000) > 0.05f, fmt ("al exportar cae en su sitio, con el retardo compensado (%.0f dB)", inDb (apart (alone, exported, 0, 0.5f))));
        say (std::abs (near (0.25) - 0.27f) < 0.05f && std::abs (near (0.75) - 0.77f) < 0.05f, fmt ("y la automatización del arreglo le llega: a la cuarta parte vale %.2f y a los tres cuartos, %.2f", near (0.25), near (0.75)));

        // Si falla, se queda fuera y ORIGIN sigue sonando
        if (nativeCanGuard())
        {
            auto f = loose();
            auto& w = *fresh (f);
            simple (w);
            w.addInsert (tester, error);
            restart (w);
            knobOf (*w.getInsert (0), "Crash")->setParameter (1.0f, juce::sendNotificationSync);
            play (w, phrase, 20);
            const auto after = play (w, phrase, 60);
            say (Origin2::isMissing (*w.getInsert (0)) && level (after, 10, 28) > 0.02f, txt ("si el plugin falla se queda apartado, y ORIGIN sigue sonando sin él"));
            f->baseClassDeinitialise();
        }
        audio.deleteTrack (track);
    }

    //--- Al duplicar la pista, cada una con los suyos
    if (auto* track = audio.addInstrumentTrack())
    {
        auto* a = dynamic_cast<Origin2*> (audio.setNativeInstrument (*track, Origin2::xmlTypeName));
        juce::String error;
        a->addInsert ("valleyAutoFilter", error);
        if (tester.name.isNotEmpty()) a->addInsert (tester, error);
        auto* cutoff = knobOf (*a->getInsert (0), "Frequency");
        cutoff->setNormalisedParameter (0.4f, juce::sendNotificationSync);
        if (auto* p = a->getInsert (1)) knobOf (*p, "Gain")->setNormalisedParameter (0.3f, juce::sendNotificationSync);
        const int dest = a->destFor (0, *cutoff, true);
        a->setMany ({ { route (0, routeOn), 1.0f }, { route (0, routeSource), (float) fromLfo }, { route (0, routeDest), (float) dest }, { route (0, routeAmount), 20.0f } }, "prueba");
        juce::StringArray wrong;
        const auto compare = [&] (te::AudioTrack* other, const juce::String& how)
        {
            auto* b = other != nullptr ? dynamic_cast<Origin2*> (AudioEngine::getInstrumentOf (*other)) : nullptr;
            if (b == nullptr || b == a || b->getGuests().size() != a->getGuests().size()) { wrong.add (how + txt (": no lleva los mismos")); return; }
            for (int i = 0; i < 2; ++i)
            {
                auto *x = a->getInsert (i), *y = b->getInsert (i);
                if (x == nullptr) continue;
                if (y == nullptr || x == y || x->itemID == y->itemID || AudioEngine::getTrackOf (*y->getAutomatableParameters().getFirst()) != other) { wrong.add (how + ": el mismo efecto en las dos"); return; }
                for (int k = 0; k < x->getAutomatableParameters().size(); ++k)
                    if (std::abs (x->getAutomatableParameters()[k]->getCurrentValue() - y->getAutomatableParameters()[k]->getCurrentValue()) > 1.0e-3f) wrong.addIfNotAlreadyThere (how + ": cambia " + x->getAutomatableParameters()[k]->getParameterName());
            }
            const auto knob = b->getGuestKnob (dest - toGuest);
            if (knob.param == nullptr || knob.param->getPlugin() != b->getInsert (0)) wrong.add (how + txt (": la matriz mueve el de la otra"));
            const float was = cutoff->getCurrentValue();
            knobOf (*b->getInsert (0), "Frequency")->setNormalisedParameter (0.9f, juce::sendNotificationSync);
            if (cutoff->getCurrentValue() != was) wrong.add (how + ": al tocar uno cambia el otro");
        };
        auto* twin = audio.duplicateTrack (*track, true);
        compare (twin, "duplicar");
        te::AudioTrack* like = nullptr;
        if (auto clip = track->insertMIDIClip ("tomas", { te::TimePosition(), te::TimePosition::fromSeconds (2.0) }, nullptr))
        {
            clip->getSequence().addNote (45, te::BeatPosition(), te::BeatDuration::fromBeats (3), 100, 0, nullptr);
            for (int n : { 48, 52 })
            {
                juce::MidiMessageSequence notes;
                notes.addEvent (juce::MidiMessage::noteOn (1, n, 0.8f), 0.0);
                notes.addEvent (juce::MidiMessage::noteOff (1, n), 1.0);
                clip->addTake (notes, te::MidiList::NoteAutomationType::none);
            }
            like = audio.takeToNewTrack (*clip, 0, false);
        }
        compare (like, "sacar una toma");
        say (wrong.isEmpty(), txt ("al duplicar la pista, o al sacar una toma, cada una lleva los suyos con sus valores  ") + wrong.joinIntoString (" / "));
        for (auto* t : { twin, like, track }) if (t != nullptr) audio.deleteTrack (t);
    }

    //--- Desde la ventana
    if (auto* track = audio.addInstrumentTrack())
    {
        ui::checkInserts (audio, *track, tester, folder, say);
        audio.deleteTrack (track);
    }

    //--- Lo que cuestan, en trozos de 32 (en este ordenador)
    {
        juce::StringArray costs;
        const auto time = [&] (te::Plugin& p, int n)
        {
            Audio b (2, n);
            juce::Random rnd (3);
            const auto start = juce::Time::getHighResolutionTicks();
            const int times = 48000 / n;
            for (int k = 0; k < times; ++k)
            {
                for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) b.setSample (c, i, 0.2f * (rnd.nextFloat() - 0.5f));
                const auto t = te::TimePosition::fromSeconds (k * n / rate);
                p.applyToBuffer ({ &b, 0, n, nullptr, 0.0, { t, te::TimeDuration::fromSamples (n, rate) }, false, false, false, false });
            }
            return 100.0 * juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start);
        };
        for (auto& type : fx::getEffectTypes())
        {
            auto p = edit.getPluginCache().createNewPlugin (type.xmlType, {});
            p->baseClassInitialise ({ te::TimePosition(), rate, 64 });
            const double small = time (*p, 32);
            p->baseClassDeinitialise();
            p->baseClassInitialise ({ te::TimePosition(), rate, block });
            const double large = time (*p, block);
            p->baseClassDeinitialise();
            costs.add (type.name + fmt (" %.1f (%.1f)", small, large));
        }
        std::cout << txt ("        % de un núcleo dentro (y suelto, en bloques de 512): ") << costs.joinIntoString (", ") << std::endl;
    }
}
}
