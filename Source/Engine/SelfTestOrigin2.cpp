// Autopruebas de ORIGIN dentro de Valley: parámetros, presets, tablas, A/B, deshacer, guardar, exportar, notas y la ventana.
// El sonido del motor se mide aparte, con sus límites: Tests/Origin/medir_motor.py.
#include "SelfTestArrange.h"
#include "ClipAudio.h"
#include "Kick/KickSamples.h"
#include "Origin2/Origin2.h"
#include "UI/Origin2/OriginWindowTest.h"

namespace valley
{
namespace
{
    using namespace origin2;
    constexpr double rate = 48000.0;
    using Audio = juce::AudioBuffer<float>;

    Audio play (Origin2& s, std::vector<std::pair<int, juce::MidiMessage>> events, int blocks, std::function<void (int)> each = {})
    {
        constexpr int block = 512;
        Audio out (2, blocks * block), b (2, block);
        for (int k = 0; k < blocks; ++k)
        {
            if (each) each (k);
            te::MidiMessageArray midi;
            for (auto& [at, m] : events) if (at == k) midi.addMidiMessage (m, 0.0, te::MPESourceID());
            b.clear();
            const auto start = te::TimePosition::fromSeconds (k * block / rate);
            s.applyToBuffer (te::PluginRenderContext (&b, juce::AudioChannelSet::stereo(), 0, block, &midi, 0.0, { start, start + te::TimeDuration::fromSeconds (block / rate) }, false, false, false, false));
            for (int c = 0; c < 2; ++c) out.copyFrom (c, k * block, b, c, 0, block);
        }
        return out;
    }
    std::pair<int, juce::MidiMessage> on (int k, int note, float velocity = 0.8f)       { return { k, juce::MidiMessage::noteOn (1, note, velocity) }; }
    std::pair<int, juce::MidiMessage> off (int k, int note)                             { return { k, juce::MidiMessage::noteOff (1, note) }; }

    float level (const Audio& b, int fromBlock, int toBlock)     { return b.getMagnitude (fromBlock * 512, (toBlock - fromBlock) * 512); }
    float apart (const Audio& a, const Audio& b)
    {
        float worst = 0;
        for (int c = 0; c < 2; ++c) for (int i = 0; i < std::min (a.getNumSamples(), b.getNumSamples()); ++i) worst = std::max (worst, std::abs (a.getSample (c, i) - b.getSample (c, i)));
        return worst;
    }
    /** Cuánto cambia de una muestra a la siguiente respecto al nivel: sube con el brillo. */
    float brightness (const Audio& b, int from, int to)
    {
        double rise = 0, power = 1.0e-12;
        for (int i = from * 512 + 1; i < to * 512; ++i) { const double x = b.getSample (0, i), d = x - b.getSample (0, i - 1); rise += d * d; power += x * x; }
        return (float) std::sqrt (rise / power);
    }
    /** Un tono con armónicos: lo que grabaría alguien tocando una nota. */
    AudioPiece tone (double hz, double seconds, const juce::String& name, double sampleRate = 44100.0)
    {
        AudioPiece p;
        p.name = name;
        p.sampleRate = sampleRate;
        p.left.resize ((size_t) (seconds * sampleRate));
        for (size_t i = 0; i < p.left.size(); ++i)
        {
            const double t = (double) i / sampleRate, x = juce::MathConstants<double>::twoPi * hz * t;
            p.left[i] = (float) (0.4 * std::min (1.0, t * 40.0) * (0.5 * std::sin (x) + 0.6 * std::sin (2 * x + 0.4) + 0.3 * std::sin (3 * x + 1.0) + 0.1 * std::sin (5 * x)));
        }
        return p;
    }
    /** La frecuencia que suena, por cómo se repite la onda. */
    double pitchOf (const Audio& b, int from, int to)
    {
        std::vector<float> x (b.getReadPointer (0) + from * 512, b.getReadPointer (0) + to * 512);
        return Texture::findRoot (x, {}, rate);
    }
    std::vector<float> values (Origin2& s)
    {
        std::vector<float> v;
        for (int i = 0; i < s.getNumParams(); ++i) v.push_back (s.getParam (i).getCurrentExplicitValue());
        return v;
    }
    Audio render (te::AudioTrack& track, const juce::File& file, double seconds)
    {
        file.deleteFile();
        juce::WavAudioFormat wav;
        te::Renderer::Parameters p (track.edit);
        p.destFile = file;
        p.audioFormat = &wav;
        p.bitDepth = 32;
        p.sampleRateForAudio = rate;
        p.blockSizeForAudio = 512;
        p.time = { te::TimePosition(), te::TimePosition::fromSeconds (seconds) };
        p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { &track });
        p.usePlugins = true;
        p.useMasterPlugins = false;
        p.canRenderInMono = false;
        p.checkNodesForAudio = false;
        p.ditheringEnabled = false;
        te::Renderer::renderToFile ("origin2", p);
        AudioPiece piece;
        clipaudio::readFile (file, piece);
        Audio b (2, piece.length());
        if (piece.length() > 0) { b.copyFrom (0, 0, piece.left.data(), piece.length()); b.copyFrom (1, 0, (piece.right.empty() ? piece.left : piece.right).data(), piece.length()); }
        return b;
    }
    void wait (int ms)      { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
}

void runOrigin2Tests (AudioEngine& audio, const juce::File& folder, const SelfTestCheck& check)
{
    std::cout << "  ..    ORIGIN" << std::endl;
    const auto say = [&] (bool ok, const juce::String& what)    { check (ok, "ORIGIN: " + what); };

    //--- Los parámetros y los valores escritos a mano
    const auto specs = makeSpecs();
    {
        juce::StringArray ids, names;
        for (auto& s : specs) { ids.addIfNotAlreadyThere (s.id); names.addIfNotAlreadyThere (s.name); }
        say ((int) specs.size() == numParams && ids.size() == numParams && names.size() == numParams, fmt ("%d parámetros, cada uno con su id y su nombre", (int) numParams));
        say ((int) sourceNames().size() == numSources && (int) destNames().size() == numDests, "un nombre para cada origen y cada destino de la matriz");

        struct Typed { int index; const char* text; float expected; };
        juce::StringArray wrong;
        for (auto t : { Typed { filterCutoff, "1.2k", hzToPitch (1200) }, { filterCutoff, "440 hz", 69 }, { filterCutoff, "A4", 69 }, { filterCutoff, "f#2", 42 }, { filterCutoff, "99999", highestCutoff }, { volume, "-6 dB", -6 },
                        { volume, "-inf", -60 }, { osc (0, oscPan), "30 L", -30 }, { osc (0, oscPan), "c", 0 }, { osc (0, oscSemi), "+7", 7 }, { osc (0, oscSemi), "1 oct", 12 }, { osc (0, oscFine), "3,5", 3.5f },
                        { env (0, envAttack), "1.5 s", 1500 }, { env (0, envAttack), "20", 20 }, { filterModel, "SVF Notch 12", (float) svfNotch }, { lfo (0, lfoShape), "saw d", (float) sawDown }, { lfo (0, lfoSync), "off", 0 },
                        { env (0, envSustain), "nada", 42 }, { env (0, envSustain), "", 42 } })
            if (std::abs (fx::Effect::parse (specs[(size_t) t.index], t.text, 42.0f) - t.expected) > 0.02f) wrong.add (t.text);
        say (wrong.isEmpty(), "los valores escritos a mano se entienden con su unidad  " + wrong.joinIntoString (" / "));

        // Lo que se escribe en pantalla, vuelto a leer, da el mismo valor (hasta donde llegan los decimales)
        for (int i = 0; i < numParams; ++i)
            for (float t : { 0.0f, 0.23f, 0.5f, 0.81f, 1.0f })
            {
                const auto& s = specs[(size_t) i];
                const float v = Range::of (params()[(size_t) i]).from (t), stepped = s.choices.isEmpty() && s.unit != fx::Unit::toggle ? v : std::round (v);
                const auto once = fx::Effect::format (s, stepped);
                if (fx::Effect::format (s, fx::Effect::parse (s, once, -12345.0f)) != once) wrong.addIfNotAlreadyThere (s.id + " " + once);
            }
        say (wrong.isEmpty(), txt ("y todo lo que se enseña se puede volver a escribir  ") + wrong.joinIntoString (" / "));

        // Los modelos de filtro: cada uno en su familia, y su Morph se lee y se escribe con sus palabras
        int listed = 0;
        juce::StringArray lost, briefs;
        for (int f = 0; f < (int) Family::numFamilies; ++f)
            for (int m : byFamily ((Family) f))
            {
                ++listed;
                briefs.addIfNotAlreadyThere (juce::String (familyName ((Family) f)) + "/" + modelInfo (m).brief);
                for (float v : { 0.0f, 12.5f, 25.0f, 50.0f, 75.0f, 100.0f, modelInfo (m).start })
                {
                    float back = -1;
                    const auto text = morphText (m, v);
                    if (text.find (" - ") != std::string::npos) continue;           // entre dos acordes: no es un valor que se escriba
                    if (! morphValue (m, text, back) || morphText (m, back) != text) lost.addIfNotAlreadyThere (juce::String (modelInfo (m).name) + " " + text);
                }
            }
        float vowel = -1, chord = -1, octave = -1, nothing = 33;
        const bool typed = morphValue (formant, "i", vowel) && vowel == 50 && morphValue (chordStrings, "major 7", chord) && std::abs (chord - 87.5f) < 0.01f && morphValue (lowHigh, "-2 oct", octave) && octave == 25
                        && ! morphValue (lowHigh, "nada", nothing) && nothing == 33;
        say (listed == numFilterModels && briefs.size() == numFilterModels && specs[filterModel].choices.size() == numFilterModels && lost.isEmpty() && typed,
             fmt ("los %d modelos de filtro están en el menú, cada uno una vez, y su mando se escribe en vocales, octavas, acordes…  ", (int) numFilterModels) + lost.joinIntoString (" / "));
    }

    juce::String error_;
    audio.newProject();
    for (auto* each : audio.getTracks()) audio.deleteTrack (each);
    audio.setBpm (120.0);
    auto* track = audio.addInstrumentTrack();
    auto* s = track == nullptr ? nullptr : dynamic_cast<Origin2*> (audio.setNativeInstrument (*track, Origin2::xmlTypeName));
    say (s != nullptr && AudioEngine::getInstrumentOf (*track) == s, txt ("se pone en una pista como los demás instrumentos"));
    if (s == nullptr) return;
    te::Plugin::Ptr keep (s);
    auto& undo = audio.getEdit().getUndoManager();
    // Para tocarlo a mano, uno suelto: el de la pista puede estar tocándolo la tarjeta
    const auto loose = [&] (juce::ValueTree state = {})
    {
        auto p = state.isValid() ? audio.getEdit().getPluginCache().createNewPlugin (state) : audio.getEdit().getPluginCache().createNewPlugin (Origin2::xmlTypeName, {});
        if (auto* o = dynamic_cast<Origin2*> (p.get())) { o->finishLoading(); o->baseClassInitialise ({ te::TimePosition(), rate, 512 }); }
        return p;
    };
    const auto fresh = [] (te::Plugin::Ptr p) { return dynamic_cast<Origin2*> (p.get()); };

    //--- Se cambia de tabla y se exporta antes de que esté hecha: suena la pedida, no la de antes. (Va lo primero: después ya están todas)
    {
        int waiting = 1;
        while (waiting < Factory::count() && Factory::isReady (waiting)) ++waiting;
        auto p = loose();
        auto& o = *fresh (p);
        const auto restart = [&o] { o.baseClassDeinitialise(); o.baseClassInitialise ({ te::TimePosition(), rate, 512 }); };
        o.setTableId (0, Factory::id (waiting));
        restart();
        const auto soon = play (o, { on (0, 48) }, 12);
        o.finishLoading();
        restart();
        const auto later = play (o, { on (0, 48) }, 12);
        say (waiting < Factory::count() && level (soon, 2, 12) > 0.02f && apart (soon, later) < 1.0e-6f, fmt ("al exportar nada más cambiar de tabla suena la nueva (diferencia %.6f)", apart (soon, later)));
    }

    //--- Los presets
    {
        juce::StringArray bad;
        juce::String note, error;
        for (auto& item : Presets::factory())
        {
            const bool ok = s->loadPreset (item.patch, note);
            if (! ok || note.isNotEmpty() || s->isEdited() || s->getPresetName() != item.name) bad.add (item.name + " (" + note + ")");
            auto p = loose (s->state.createCopy());
            const auto b = play (*fresh (p), { on (0, 48), on (0, 55), off (60, 48), off (60, 55) }, 90);
            if (level (b, 10, 60) < 0.02f || level (b, 0, 90) > 1.0f) bad.add (item.name + fmt (" suena a %.3f", level (b, 10, 60)));
        }
        say (Presets::factory().size() >= 13 && bad.isEmpty(), fmt ("los %d presets se cargan enteros y suenan  ", (int) Presets::factory().size()) + bad.joinIntoString (" / "));

        s->loadPreset (Presets::factory()[1].patch, note);
        const auto file = folder.getChildFile ("Prueba" + juce::String (Presets::extension));
        const bool wrote = Presets::write (file, s->makePatch(), "Prueba", error);
        const auto patch = Presets::read (file, error);
        const auto before = values (*s);
        const auto table = s->getTableId (0), macro = s->getMacroName (0);
        s->loadPreset (Presets::factory()[0].patch, note);
        const bool changed = values (*s) != before && s->getTableId (0) != table && s->getMacroName (0) != macro;
        s->loadPreset (patch, note);
        say (wrote && changed && values (*s) == before && s->getTableId (0) == table && s->getMacroName (0) == macro && s->getPresetName() == "Prueba", "guardar un preset y abrirlo devuelve el mismo sonido, su tabla y sus macros");

        const auto junk = folder.getChildFile ("no_es_un_preset.origin");
        junk.replaceWithText ("{ \"format\": \"otra cosa\" }");
        const bool rejected = Presets::read (junk, error).isVoid() && error.contains ("not an ORIGIN preset");
        junk.replaceWithText ("esto no es JSON {{{");
        const bool broken = Presets::read (junk, error).isVoid() && error.isNotEmpty();
        auto newer = patch.clone();
        newer["params"].getDynamicObject()->setProperty ("oscZWarp", 3.0);
        newer["params"].getDynamicObject()->setProperty ("filterRes", 5000.0);
        newer.getDynamicObject()->setProperty ("tables", juce::Array<juce::var> { "una-que-no-existe", "basic", "basic" });
        s->loadPreset (newer, note);
        say (rejected && broken && note.contains ("1 setting") && note.contains ("una-que-no-existe") && s->getParam (filterRes).getCurrentExplicitValue() == 100.0f && s->getTableId (0) == "basic",
             txt ("un archivo ajeno o roto se rechaza, y de uno más nuevo se pone lo que se puede y se avisa  ") + note);
    }

    //--- Un cambio grande es un solo paso de deshacer
    {
        juce::String note;
        s->loadPreset (Presets::factory()[2].patch, note);
        const auto first = values (*s);
        const auto name = s->getPresetName(), table = s->getTableId (0);
        s->loadPreset (Presets::factory()[9].patch, note);
        const auto second = values (*s);
        undo.undo();
        const bool back = values (*s) == first && s->getPresetName() == name && s->getTableId (0) == table;
        undo.redo();
        const bool again = values (*s) == second && s->getPresetName() == Presets::factory()[9].name;
        undo.undo();
        bool sounding = true;       // el valor guardado y el que suena, los dos
        for (int i = 0; i < numParams; ++i) sounding = sounding && std::abs ((float) s->state.getProperty (juce::Identifier (specs[(size_t) i].id), specs[(size_t) i].def) - s->getParam (i).getCurrentValue()) < 1.0e-4f;
        say (first != second && back && again && sounding, "cargar un preset se deshace y se rehace de una vez, lo que suena y lo que se guarda");
    }

    //--- A/B y Compare
    {
        juce::String note;
        s->loadPreset (Presets::factory()[3].patch, note);
        const auto a = values (*s);
        s->chooseSlot (true);
        const bool copied = values (*s) == a && s->isOnB();
        s->setMany ({ { filterCutoff, 40.0f }, { osc (1, oscSemi), 5.0f } }, "prueba");
        const auto b = values (*s);
        s->chooseSlot (false);
        const bool isA = values (*s) == a;
        s->chooseSlot (true);
        const bool isB = values (*s) == b;
        undo.undo();
        const bool undone = values (*s) == a && ! s->isOnB();
        undo.redo();
        say (copied && b != a && isA && isB && undone && values (*s) == b, "A y B guardan cada uno su sonido, y el cambio se deshace");
        s->compare (true);
        const bool original = values (*s) == a && s->isComparing();
        s->compare (false);
        say (original && values (*s) == b && ! s->isComparing() && s->isEdited(), txt ("Compare deja oír el preset como estaba y devuelve el tuyo"));

        // Cada lado, con su nombre y su preset de partida. Y cambiar de lado con Compare puesto no mezcla los dos
        s->loadPreset (Presets::factory()[5].patch, note);
        s->chooseSlot (false);
        s->setMany ({ { filterCutoff, 55.0f } }, "prueba");
        const auto mine = values (*s);
        const bool named = s->getPresetName() == Presets::factory()[3].name && s->isEdited();
        s->compare (true);
        s->chooseSlot (true);
        const bool other = s->getPresetName() == Presets::factory()[5].name && ! s->isComparing() && ! s->isEdited();
        s->chooseSlot (false);
        const bool kept = values (*s) == mine && s->getPresetName() == Presets::factory()[3].name;
        s->compare (true);
        const bool own = values (*s) == a;
        s->compare (false);
        say (named && other && kept && own && values (*s) == mine, txt ("cada lado de A/B lleva su nombre y su preset, también si se cambia con Compare puesto"));
    }

    //--- Guardar el proyecto, abrirlo y exportar
    {
        juce::String note;
        s->loadPreset (Presets::factory()[1].patch, note);
        s->chooseSlot (true);
        s->setMany ({ { macro0 + 2, 33.0f } }, "prueba");
        s->setMacroName (2, "Fuerza");
        s->setSample (1, tone (261.63, 1.0, "Do de prueba"), note);
        auto& tempo = track->edit.tempoSequence;
        if (auto clip = track->insertMIDIClip ("origin2", tempo.toTime (te::BeatRange (te::BeatPosition(), te::BeatDuration::fromBeats (4.0))), nullptr))
            for (int i = 0; i < 4; ++i) clip->getSequence().addNote (36 + 3 * i, te::BeatPosition::fromBeats (i), te::BeatDuration::fromBeats (0.8), 100, 0, nullptr);
        s->getParam (filterCutoff).getCurve().addPoint (te::TimePosition(), 50.0f, 0.0f, nullptr);
        s->getParam (filterCutoff).getCurve().addPoint (te::TimePosition::fromSeconds (1.9), 110.0f, 0.0f, nullptr);
        const auto before = render (*track, folder.getChildFile ("origin2.wav"), 2.0);
        const auto wanted = s->makePatch();
        const auto file = folder.getChildFile ("origin2" + juce::String (projectExtension));
        bool saved = false;
        audio.saveProjectAs (file, [&saved] (bool ok) { saved = ok; });
        wait (200);
        const auto ids = s->getSampleIds();
        // Como en otro ordenador: la muestra solo está al lado del proyecto
        const auto beside = kick::SampleStore::projectSamples (file);
        const bool travels = saved && ids.size() == 1 && beside.getNumberOfChildFiles (juce::File::findFiles) >= 1;
        keep = nullptr;
        s = nullptr;
        const bool opened = audio.openProject (file);
        for (auto* t : audio.getTracks()) if (auto* found = dynamic_cast<Origin2*> (AudioEngine::getInstrumentOf (*t))) { s = found; track = t; }
        say (travels, "al guardar el proyecto, la muestra se copia a su lado");
        say (opened && s != nullptr && s->getTextureId (1).endsWith ("|Do de prueba") && ! s->isTextureMissing (1) && juce::JSON::toString (s->makePatch()) == juce::JSON::toString (wanted) && s->isOnB() && s->getMacroName (2) == "Fuerza", txt ("al volver a abrir el proyecto están el sonido, la tabla, las macros y A/B"));
        if (s == nullptr) return;
        keep = s;
        const auto after = render (*track, folder.getChildFile ("origin2.wav"), 2.0);
        say (before.getNumSamples() > 90000 && before.getMagnitude (0, before.getNumSamples()) > 0.05f && apart (before, after) < 1.0e-5f,
             fmt ("y exporta lo mismo, con su automatización (diferencia %.7f)", apart (before, after)));

        // Uno con el primer ORIGIN, que se borró: se abre, conserva las notas, no suena y dice en qué pista
        const auto old = folder.getChildFile (juce::String ("origin antiguo") + projectExtension);
        old.replaceWithText (file.loadFileAsString().replace ("valleyOrigin2", "valleyOrigin"));
        const auto title = track->getName();
        int notes = 0;
        keep = nullptr;
        s = nullptr;
        const bool openedOld = audio.openProject (old);
        const auto lost = audio.getTracksWithRemovedInstrument();
        for (auto* t : audio.getTracks())
            if (t->getName() == title)
                for (auto* c : t->getClips()) if (auto* m = dynamic_cast<te::MidiClip*> (c)) notes += m->getSequence().getNumNotes();
        const bool again = audio.openProject (file);
        for (auto* t : audio.getTracks()) if (auto* found = dynamic_cast<Origin2*> (AudioEngine::getInstrumentOf (*t))) { s = found; track = t; }
        say (openedOld && again && s != nullptr && lost.size() == 1 && lost[0] == title && notes > 0 && audio.getTracksWithRemovedInstrument().isEmpty(), fmt ("un proyecto con el primer ORIGIN se abre con sus notas (%d) y dice en qué pista falta", notes));
        if (s == nullptr) return;
        keep = s;
        say (s->getParam (filterCutoff).getCurve().getNumPoints() == 2, "la curva de Cutoff sigue en su sitio");
    }

    //--- Tablas: se calculan aparte y entran cuando están, sin parar el sonido
    {
        auto p = loose();
        auto& o = *fresh (p);
        o.setTableId (0, "tabla-inventada");
        const auto b = play (o, { on (0, 48) }, 20);
        say (level (b, 4, 20) > 0.02f && o.getTableId (0) == "tabla-inventada", "una tabla que no existe suena con la primera y no pierde su nombre");
        int waited = 0;
        o.setTableId (0, "breath");
        while (o.isLoadingTable (0) && waited < 5000) { wait (20); waited += 20; }
        say (! o.isLoadingTable (0) && o.getTable (0) != nullptr && o.getTable (0)->id == "breath", "elegir otra tabla la calcula en otro hilo y la pone sola");
    }

    //--- Los tres motores suenan afinados, y al volver a uno está como se dejó
    {
        auto p = loose();
        auto& o = *fresh (p);
        o.setMany ({ { osc (0, oscPosition), 0.0f }, { osc (0, focus), 0.0f }, { osc (0, grainSize), 1000.0f }, { osc (0, grainDensity), 1.0f }, { osc (0, grainJitter), 0.0f }, { osc (0, grainSpray), 0.0f } }, "prueba");     // un grano detrás de otro
        o.setTextureId (0, "felt");
        o.finishLoading();
        juce::StringArray heard;
        bool right = true;
        for (int e : { (int) wavetable, (int) granular, (int) harmonic })
        {
            o.setMany ({ { osc (0, oscEngine), (float) e } }, "prueba");
            play (o, { { 0, juce::MidiMessage::allSoundOff (1) } }, 4);
            const auto b = play (o, { on (0, 57) }, 70);
            const double hz = pitchOf (b, 20, 70);
            right = right && level (b, 20, 70) > 0.02f && std::abs (12.0 * std::log2 (juce::jmax (1.0, hz) / 220.0)) < 0.15;
            heard.add (fmt ("%.1f Hz", hz));
        }
        say (right, txt ("tabla, granos y armónico dan la misma nota (La, 220 Hz)  ") + heard.joinIntoString (" / "));
        p->baseClassDeinitialise();
    }

    //--- Una muestra suya: entra afinada en un paso de deshacer, va con el proyecto y con los presets, y si falta se dice
    {
        s->loadPreset (Presets::factory()[0].patch, error_);
        const auto before = values (*s);
        const auto piece = tone (329.63, 2.0, "Mi grabado");
        juce::String error;
        const int target = s->getDropOscillator();
        const bool added = s->setSample (target, piece, error);
        const auto now = [&] (int param) { return juce::roundToInt (s->getParam (osc (target, param)).getCurrentExplicitValue()); };
        auto& steps = audio.getEdit().getUndoManager();         // el proyecto se ha vuelto a abrir: es otro
        const bool set = added && now (oscEngine) == granular && now (oscOn) == 1 && Origin2::textureName (s->getTextureId (target)) == "Mi grabado" && s->getSampleIds().size() == 1;
        steps.undo();
        const bool undone = values (*s) == before && ! Origin2::isSample (s->getTextureId (target)) && s->getSampleIds().isEmpty();
        steps.redo();
        say (set && undone && s->getSampleIds().size() == 1, "una muestra suya enciende los granos de un oscilador, y se deshace de una vez");

        auto p = loose (s->state.createCopy());
        auto& o = *fresh (p);
        o.setMany ({ { osc (0, oscOn), target == 0 ? 1.0f : 0.0f }, { osc (target, grainSpray), 0.0f }, { osc (target, grainSize), 1000.0f }, { osc (target, grainDensity), 1.0f }, { osc (target, grainJitter), 0.0f }, { osc (target, oscPosition), 40.0f } }, "prueba");
        const auto root = o.getTexture (target) != nullptr ? o.getTexture (target)->rootHz : 0.0f;
        const double hz = pitchOf (play (o, { on (0, 57) }, 70), 20, 70);
        say (std::abs (root - 329.63f) < 1.0f && std::abs (12.0 * std::log2 (juce::jmax (1.0, hz) / 220.0)) < 0.15, fmt ("y se afina sola: grabada en %.1f Hz, tocada en La suena a %.1f Hz", root, hz));
        p->baseClassDeinitialise();

        const auto patch = s->makePatch();
        s->setMany ({ { osc (0, oscSolo), 1.0f } }, "prueba");
        const bool soloFree = juce::JSON::toString (s->makePatch()) == juce::JSON::toString (patch);
        s->loadPreset (Presets::factory()[0].patch, error_);
        const bool soloOff = s->getParam (osc (0, oscSolo)).getCurrentExplicitValue() == 0.0f;
        s->loadPreset (patch, error_);
        say (soloFree && soloOff && error_.isEmpty() && s->getSampleIds().size() == 1 && Origin2::textureName (s->getTextureId (target)) == "Mi grabado", "un preset se lleva la muestra, y los Solo no se guardan");

        // Dentro del archivo: en otro ordenador, donde no está, suena igual. (Aquí, con otro nombre: el almacén no lo conoce)
        {
            const auto file = folder.getChildFile ("Con muestra.origin"), moved = folder.getChildFile ("Con muestra, en otro sitio.origin");
            juce::String lost;
            const bool wrote = Presets::write (file, patch, "Con muestra", error) && error.isEmpty();
            const auto id = s->getSampleIds()[0], other = "vprueba" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64());
            auto& store = kick::SampleStore::get();
            const auto original = store.load (id, {});
            moved.replaceWithText (file.loadFileAsString().replace (id, other));
            const bool absent = store.load (other, {}) == nullptr;
            const auto back = Presets::read (moved, error);
            const auto arrived = store.load (other, {});
            float worst = 1;
            if (original != nullptr && arrived != nullptr && original->L.size() == arrived->L.size() && original->R.size() == arrived->R.size() && original->sr == arrived->sr)
            {
                worst = 0;
                for (size_t i = 0; i < original->L.size(); ++i) worst = juce::jmax (worst, std::abs (original->L[i] - arrived->L[i]));
            }
            say (wrote && absent && worst < 1.0e-6f && ! back.hasProperty ("samples"), fmt ("un preset lleva sus muestras dentro, y donde no están aparecen iguales (diferencia %.7f; el archivo, %d KB)", worst, (int) (file.getSize() / 1024)));

            // Uno manipulado no mete nada raro
            const auto fake = "vfalsa" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64());
            auto broken = juce::JSON::parse (file).clone();
            auto* sample = new juce::DynamicObject();
            sample->setProperty ("rate", 1.0e12); sample->setProperty ("gain", -4); sample->setProperty ("flac", "AAAA");
            auto* samples = new juce::DynamicObject();
            samples->setProperty (juce::Identifier (fake), juce::var (sample));
            broken.getDynamicObject()->setProperty ("samples", juce::var (samples));
            broken.getDynamicObject()->setProperty ("textures", juce::Array<juce::var> { fake + "|x", "choir", "choir" });
            moved.replaceWithText (juce::JSON::toString (broken));
            const auto odd = Presets::read (moved, error);
            say (odd.isObject() && store.load (fake, {}) == nullptr, "y uno con una muestra manipulada se abre sin ella");
            const bool still = Presets::write (moved, odd, "Sin muestra", lost);
            say (still && lost.contains ("1 sample was not found"), "al guardar sin tener una muestra, se dice");
        }

        auto elsewhere = patch.clone();
        elsewhere.getDynamicObject()->setProperty ("textures", juce::Array<juce::var> { txt ("v0000|Otra grabación"), "choir", "una-que-no-existe" });
        s->loadPreset (elsewhere, error_);
        say (error_.contains (txt ("Otra grabación")) && error_.contains ("una-que-no-existe") && s->isTextureMissing (0) && s->getTextureId (2) == "choir", txt ("una muestra que no está se dice por su nombre  ") + error_);
        s->loadPreset (Presets::factory()[0].patch, error_);

        // Cambiar de muestra sin parar mientras suenan granos: nada se borra antes de tiempo, y lo que ya no usa nadie se suelta
        auto q = loose();
        auto& live = *fresh (q);
        live.setMany ({ { osc (0, oscEngine), (float) granular }, { osc (0, grainDensity), 60.0f }, { env (0, envRelease), 5.0f } }, "prueba");
        bool finite = true;
        const auto b = play (live, { on (0, 48), on (0, 55), on (0, 60) }, 240, [&] (int k) { if (k % 12 == 4) { live.setSample (0, tone (200.0 + 20.0 * (k / 12), 0.4, "Vuelta " + juce::String (k)), error); live.finishLoading(); } });
        for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) finite = finite && std::isfinite (b.getSample (c, i));
        live.setTextureId (0, "choir");
        live.finishLoading();
        play (live, { { 0, juce::MidiMessage::allSoundOff (1) } }, 20);
        live.refreshSamples();
        play (live, {}, 2);
        live.refreshSamples();
        say (finite && level (b, 200, 240) > 0.02f && live.getNumKept() == 0, fmt ("veinte muestras seguidas mientras suena: sin cortes, y al acabar quedan %d en memoria", live.getNumKept()));
        q->baseClassDeinitialise();
    }

    //--- Variaciones: de la misma semilla, la misma; siempre desde el original; y cada una, un paso de deshacer
    {
        auto& steps = audio.getEdit().getUndoManager();
        s->loadPreset (Presets::factory()[1].patch, error_);
        const auto original = values (*s);
        const auto drawn = [&] { juce::String t; for (int o = 0; o < numOscs; ++o) t << s->getTableId (o) << " "; return t; };
        const auto tables = drawn();
        Recipe r;
        r.seed = 7;
        r.amount = 60;
        s->vary (r);
        const auto seven = values (*s);
        const auto sevenTables = drawn();
        const bool changed = seven != original && s->isVaried() && s->getRecipe().seed == 7;
        steps.undo();
        const bool undone = values (*s) == original && drawn() == tables && ! s->isVaried();
        steps.redo();
        const bool redone = values (*s) == seven && s->isVaried();
        r.seed = 8;
        s->vary (r);
        const bool other = values (*s) != seven;
        r.seed = 7;
        s->vary (r);
        const bool same_ = values (*s) == seven && drawn() == sevenTables;
        say (changed && undone && redone && other && same_, fmt ("una variación se deshace de una vez, y su semilla la devuelve igual  (%d%d%d%d%d)", (int) changed, (int) undone, (int) redone, (int) other, (int) same_));
        bool locked = seven[(size_t) volume] == original[(size_t) volume] && seven[(size_t) subLevel] == original[(size_t) subLevel] && seven[(size_t) subOctave] == original[(size_t) subOctave];
        for (int o = 0; o < numOscs; ++o) for (int p : { (int) oscSemi, (int) oscFine, (int) oscLevel }) locked = locked && seven[(size_t) osc (o, p)] == original[(size_t) osc (o, p)];
        say (locked, "con sus candados puestos, Sub, Tuning y Level no se mueven");
        s->backToOriginal();
        say (values (*s) == original && drawn() == tables && ! s->isVaried(), txt ("y Original devuelve el sonido del que salió"));

        // Retocada, es otro sonido: la siguiente sale de él
        s->vary (r);
        s->setMany ({ { filterCutoff, 50.0f } }, "prueba");
        const auto touched = values (*s);
        const bool left = ! s->isVaried();
        r.seed = 9;
        s->vary (r);
        s->backToOriginal();
        say (left && values (*s) == touched, txt ("si se retoca una variación, la siguiente parte de lo retocado"));
        s->loadPreset (Presets::factory()[0].patch, error_);
    }

    //--- Oír una muestra tal cual: suena sin tocar nada, calla al pararla y se puede cambiar mientras
    {
        auto p = loose();
        auto& o = *fresh (p);
        juce::String error;
        o.setSample (0, tone (440.0, 3.0, "Para escuchar"), error);
        o.finishLoading();
        o.audition (0);
        const auto a = play (o, {}, 40);
        const bool on_ = o.isAuditioning();
        o.setSample (0, tone (660.0, 3.0, "Otra"), error);
        o.finishLoading();
        o.audition (0);
        const auto b = play (o, {}, 40);
        for (int k = 0; k < 6; ++k) { o.refreshSamples(); play (o, {}, 2); }
        o.stopAudition();
        play (o, {}, 2);
        const auto c = play (o, {}, 20);
        const double first = pitchOf (a, 5, 40), second = pitchOf (b, 5, 40);
        say (on_ && std::abs (first - 440.0) < 3.0 && std::abs (second - 660.0) < 4.0 && ! o.isAuditioning() && level (c, 0, 20) < 1.0e-6f, fmt ("una muestra se oye tal cual desde su botón (%.0f y %.0f Hz) y calla al pararla", first, second));
        p->baseClassDeinitialise();
    }

    //--- La matriz mueve el sonido, y tocar
    {
        auto p = loose(), q = loose();
        auto &a = *fresh (p), &b = *fresh (q);
        for (auto* o : { &a, &b }) o->setMany ({ { filterCutoff, hzToPitch (300) } }, "prueba");
        b.setMany ({ { macro0, 100.0f }, { route (0, routeSource), (float) fromMacro }, { route (0, routeDest), (float) toCutoff }, { route (0, routeAmount), 50.0f } }, "prueba");
        const float dull = brightness (play (a, { on (0, 48) }, 40), 20, 40), open = brightness (play (b, { on (0, 48) }, 40), 20, 40);
        say (open > 1.6f * dull, fmt ("una macro conectada a Cutoff abre el filtro (brillo %.3f → %.3f)", dull, open));

        const auto pedal = play (a, { { 0, juce::MidiMessage::allNotesOff (1) }, { 20, juce::MidiMessage::controllerEvent (1, 64, 127) }, on (20, 60), off (24, 60), { 60, juce::MidiMessage::controllerEvent (1, 64, 0) } }, 130);
        say (level (pedal, 40, 60) > 0.02f && level (pedal, 110, 130) < 1.0e-4f, "el pedal sostiene la nota y al soltarlo se apaga");
        play (a, { on (0, 60), on (0, 64) }, 10);
        a.midiPanic();
        say (level (play (a, {}, 40), 30, 40) < 1.0e-5f, txt ("el botón de pánico lo calla todo"));

        // Cambiar el sobremuestreo con notas puestas: ni saltos ni silencio para siempre
        bool finite = true;
        const auto quality = play (a, { on (0, 50), on (40, 53), on (80, 57) }, 120, [&] (int k) { if (k == 20) a.setQuality (1); if (k == 60) a.setQuality (0); });
        for (int c = 0; c < 2; ++c) for (int i = 0; i < quality.getNumSamples(); ++i) finite = finite && std::isfinite (quality.getSample (c, i));
        float jump = 0;
        for (int i = 1; i < quality.getNumSamples(); ++i) jump = std::max (jump, std::abs (quality.getSample (0, i) - quality.getSample (0, i - 1)));
        say (finite && level (quality, 100, 120) > 0.02f && jump < 0.12f, fmt ("cambiar de 2x a 4x tocando no hace clic (salto mayor %.3f)", jump));
        for (auto& each : { p, q }) each->baseClassDeinitialise();
    }

    //--- Los dos filtros y la saturación, dentro de Valley
    {
        const auto hear = [&] (std::vector<std::pair<int, float>> values_, int note = 36)
        {
            auto p = loose();
            fresh (p)->setMany (values_, "prueba");
            const auto b = play (*fresh (p), { on (0, note) }, 60);
            p->baseClassDeinitialise();
            return b;
        };
        const auto strength = [] (const Audio& b) { return juce::Decibels::gainToDecibels (b.getRMSLevel (0, 20 * 512, 40 * 512), -200.0f); };
        const auto plain = hear ({ { filterCutoff, highestCutoff }, { filterRes, 0.0f } });
        const std::pair<int, float> open { filterCutoff, highestCutoff }, flat { filterRes, 0.0f };
        const auto second = hear ({ open, flat, { flt (1, fltOn), 1.0f }, { flt (1, fltModel), (float) svfLow24 }, { flt (1, fltCutoff), hzToPitch (300) }, { flt (1, fltRes), 0.0f } });
        const auto away = hear ({ { osc (0, oscRoute), (float) direct } }), around = hear ({ { osc (0, oscRoute), (float) direct }, { flt (1, fltOn), 1.0f }, { flt (1, fltCutoff), hzToPitch (300) } });
        say (brightness (second, 20, 60) < 0.4f * brightness (plain, 20, 60) && level (away, 20, 60) > 0.02f && apart (away, around) == 0.0f,
             fmt ("el filtro 2 en serie oscurece (brillo %.3f → %.3f), y lo que va directo no pasa por él", brightness (plain, 20, 60), brightness (second, 20, 60)));

        juce::StringArray heard;
        bool even = true;
        for (int type : { (int) warmSat, (int) softSat, (int) foldSat })
        {
            const auto b = hear ({ open, flat, { satOn, 1.0f }, { satType, (float) type }, { satDrive, 24.0f } });
            const float moved = strength (b) - strength (plain);
            even = even && std::abs (moved) < 3.0f && apart (b, plain) > 0.02f;
            heard.add (fmt ("%+.1f dB", moved));
        }
        say (even, txt ("la saturación a 24 dB cambia el sonido y deja el volumen parecido  ") + heard.joinIntoString (" / "));

        // Un sonido guardado antes de que existieran los dos filtros: lo nuevo, apagado, y lo demás en su sitio
        juce::String ignored;
        s->loadPreset (Presets::factory()[2].patch, ignored);
        s->flushPluginStateToValueTree();
        auto older = s->state.createCopy();
        int removed = 0;
        const auto isNew = [] (const juce::String& id) { return id.startsWith ("filter2") || id == "filterMorph" || id == "filterLink" || id.startsWith ("sat"); };
        for (auto& spec : specs) if (isNew (spec.id)) { older.removeProperty (juce::Identifier (spec.id), nullptr); ++removed; }
        auto p = loose (older), q = loose (s->state.createCopy());
        const auto x = play (*fresh (p), { on (0, 48), on (0, 55) }, 60), y = play (*fresh (q), { on (0, 48), on (0, 55) }, 60);
        const bool off_ = fresh (p)->getParam (flt (1, fltOn)).getCurrentValue() == 0.0f && fresh (p)->getParam (satOn).getCurrentValue() == 0.0f && fresh (p)->getParam (satDrive).getCurrentValue() == specs[(size_t) satDrive].def;
        say (removed == 21 && off_ && level (x, 10, 60) > 0.02f && apart (x, y) == 0.0f, fmt ("un sonido de antes de la fase 3 se abre con sus %d mandos nuevos apagados y suena igual", removed));
        for (auto& each : { p, q }) each->baseClassDeinitialise();
    }

    //--- El retardo que declara es el que tiene: al exportar, la nota cae en su sitio con todo apagado, con todo puesto y con cada calidad
    {
        juce::StringArray moved;
        s->getParam (filterCutoff).getCurve().clear (nullptr);
        for (int turn = 0; turn < 3; ++turn)
        {
            s->loadPreset (Presets::factory()[0].patch, error_);
            s->setMany ({ { osc (0, oscRoute), (float) (turn == 0 ? direct : throughFilter) }, { filterCutoff, highestCutoff }, { flt (1, fltOn), turn == 2 ? 1.0f : 0.0f }, { flt (1, fltCutoff), highestCutoff }, { satOn, turn == 2 ? 1.0f : 0.0f } }, "prueba");
            s->setQuality (turn == 1 ? 1 : 0);
            s->finishLoading();
            auto& tempo = track->edit.tempoSequence;
            while (! track->getClips().isEmpty()) track->getClips().getLast()->removeFromParent();
            if (auto clip = track->insertMIDIClip ("retardo", tempo.toTime (te::BeatRange (te::BeatPosition(), te::BeatDuration::fromBeats (4.0))), nullptr))
                clip->getSequence().addNote (48, te::BeatPosition(), te::BeatDuration::fromBeats (3.0), 100, 0, nullptr);
            s->flushPluginStateToValueTree();
            const auto exported = render (*track, folder.getChildFile ("retardo.wav"), 1.0);
            auto p = loose (s->state.createCopy());
            const auto raw = play (*fresh (p), { on (0, 48, 100.0f / 127.0f) }, 90);
            p->baseClassDeinitialise();
            float best = 1.0e9f;
            int at = -1;
            for (int d = 0; d < 40; ++d)
            {
                float sum = 0;
                for (int i = 0; i < 30000; ++i) sum += std::abs (exported.getSample (0, i) - raw.getSample (0, i + d));
                if (sum < best) { best = sum; at = d; }
            }
            if (at != s->latencyInSamples() || best > 3.0f || level (raw, 10, 60) < 0.02f) moved.add (fmt ("%d: %d muestras, distinta en %.3f", turn, at, best));
        }
        s->setQuality (0);
        say (moved.isEmpty(), fmt ("el retardo que declara (%d muestras) es el que se compensa al exportar  ", s->latencyInSamples()) + moved.joinIntoString (" / "));
    }

    //--- La fase 4 dentro de Valley: lo que ya había suena igual, lo dibujado viaja, el transporte no se despega y la cola se exporta entera
    {
        s->getParam (filterCutoff).getCurve().clear (nullptr);
        juce::String ignored;
        s->loadPreset (Presets::factory()[7].patch, ignored);
        s->flushPluginStateToValueTree();
        auto older = s->state.createCopy();
        int removed = 0;
        const auto isNew = [] (const juce::String& id) { return id.startsWith ("fx") || id.startsWith ("seq") || id.startsWith ("follow") || (id.startsWith ("lfo") && (id.endsWith ("Smooth") || id.endsWith ("Delay") || id.endsWith ("Rise"))) || (id.startsWith ("mod") && (id.endsWith ("Curve") || id.endsWith ("Via"))); };
        for (auto& spec : specs) if (isNew (spec.id)) { older.removeProperty (juce::Identifier (spec.id), nullptr); ++removed; }
        auto p = loose (older), q = loose (s->state.createCopy());
        const auto x = play (*fresh (p), { on (0, 48), on (0, 55) }, 60), y = play (*fresh (q), { on (0, 48), on (0, 55) }, 60);
        say (removed == numFxParams + numSteps + 5 + 3 + 3 * numLfos + 2 * numRoutes && level (x, 10, 60) > 0.02f && apart (x, y) == 0.0f && fresh (p)->getParam (fxp (fxSlot + 6)).getCurrentValue() == 6.0f,
             fmt ("un sonido de antes de la fase 4 se abre con sus %d mandos nuevos en su sitio y suena igual", removed));
        for (auto& each : { p, q }) each->baseClassDeinitialise();

        // Lo dibujado: al preset, al proyecto, a cada lado de A/B, y se deshace
        s->loadPreset (Presets::factory()[0].patch, ignored);
        LfoCurve steep;
        steep.read ("# 2 0 750 -300 32000 -500 0 32000 1000 450 71999 120 0 96000 -1000 0");
        const auto same = [] (const LfoCurve& a, const LfoCurve& b) { return a == b; };
        const auto before = s->getShape (3);
        s->setShape (3, steep);
        const bool set = same (s->getShape (3), steep) && s->isEdited();
        const auto patch = s->makePatch();
        const bool side = s->isOnB();
        s->chooseSlot (! side);
        s->setShape (3, before);
        const bool other = same (s->getShape (3), before);
        s->chooseSlot (side);
        const bool back = same (s->getShape (3), steep);
        s->flushPluginStateToValueTree();
        auto copy = loose (s->state.createCopy());
        const bool travels = same (fresh (copy)->getShape (3), steep);
        copy->baseClassDeinitialise();
        s->loadPreset (Presets::factory()[1].patch, ignored);
        const bool cleared = same (s->getShape (3), Origin2::shapeOf (sine));
        s->loadPreset (patch, ignored);
        // Un filtro dibujado, igual
        {
            FilterDrawing mine;
            mine.nodes[0] = { FilterDrawing::highpass, { { -2.0f, 6.0f }, { 1.0f, -3.0f } } };
            mine.nodes[2] = { FilterDrawing::bell, { { 0.5f, 18.25f }, { 3.0f, -30.0f } } };
            const auto was = s->getFilterDrawing (1);
            FilterDrawing read;
            const bool written = read.read (mine.text()) && read == mine && ! read.read ("9 0 0 0 0") && read == mine;
            s->setFilterDrawing (1, mine);
            const bool stays = s->getFilterDrawing (1) == mine && s->getFilterDrawing (0) == FilterDrawing::initial() && s->isEdited();
            const auto patch_ = s->makePatch();
            s->setFilterDrawing (1, was);
            const bool gone = s->getFilterDrawing (1) == was && ! s->makePatch().hasProperty ("filters");
            juce::String note_;
            const bool loaded = s->applyPatch (patch_, "prueba", note_) && s->getFilterDrawing (1) == mine;
            s->flushPluginStateToValueTree();
            const auto copy_ = s->state.createCopy();
            auto other_ = loose (copy_);
            const bool project = fresh (other_)->getFilterDrawing (1) == mine;
            other_->baseClassDeinitialise();
            // Y suena lo dibujado: un pico de 18 dB en el corte de un seno, y nada donde no hay puntos
            FilterDrawing lone;
            lone.nodes[0] = { FilterDrawing::bell, { { 0.0f, 18.0f }, { 2.0f, 18.0f } } };
            const auto loud = [&] (float morph)
            {
                auto p = loose();
                fresh (p)->setFilterDrawing (0, lone);
                fresh (p)->setMany ({ { osc (0, oscPosition), 0.0f }, { osc (0, oscLevel), -20.0f }, { filterModel, (float) drawnFilter }, { filterCutoff, 69.0f }, { filterMorph, morph } }, "prueba");
                const auto b = play (*fresh (p), { on (0, 69) }, 60);
                p->baseClassDeinitialise();
                return juce::Decibels::gainToDecibels (b.getRMSLevel (0, 20 * 512, 40 * 512), -200.0f);
            };
            const float up = loud (0.0f), down_ = loud (100.0f);
            say (written && stays && gone && loaded && project && up - down_ > 14.0f && up - down_ < 18.5f,
                 fmt ("un filtro dibujado va con el preset y con el proyecto, y suena como se dibuja: %.1f dB de un dibujo al otro  (%d%d%d%d%d)", up - down_, (int) written, (int) stays, (int) gone, (int) loaded, (int) project));
            s->loadPreset (patch, ignored);
        }
        say (set && other && back && travels && cleared && same (s->getShape (3), steep), fmt ("un LFO dibujado va con el preset, con el proyecto y con cada lado de A/B  (%d%d%d%d%d)", (int) set, (int) other, (int) back, (int) travels, (int) cleared));

        // Las formas de fábrica y las guardadas, y veinte mil ediciones al azar: siempre en orden, de 0 a 1, y partir un tramo no cambia la forma
        {
            bool fine = LfoShapes::factory().size() >= 20;
            for (auto& item : LfoShapes::factory()) { LfoCurve c; fine = fine && item.shape.size >= 2 && c.read (item.shape.text()) && std::abs (c.at (0.37f) - item.shape.at (0.37f)) < 0.01f; }
            const auto file = folder.getChildFile ("formas/Prueba.lfo");
            juce::String problem;
            LfoCurve again, broken = steep;
            fine = fine && LfoShapes::write (file, steep, problem) && again.read (file.loadFileAsString().trim().toStdString()) && again == steep && ! broken.read ("# 1 0 nada") && ! broken.read ("") && broken == steep;
            say (fine, fmt ("las %d formas de LFO de fábrica se guardan y se abren igual, y una que no se entiende no toca nada  ", (int) LfoShapes::factory().size()) + problem);

            juce::Random rnd (2026);
            LfoCurve c = steep;
            juce::String wrong;
            for (int i = 0; i < 20000 && wrong.isEmpty(); ++i)
            {
                const float x = rnd.nextFloat(), y = 2.0f * rnd.nextFloat() - 1.0f;
                const int what = rnd.nextInt (9);
                std::vector<bool> marked;
                for (int k = 0; k < c.size; ++k) marked.push_back (rnd.nextInt (4) == 0);
                const auto old = c;
                if (what == 0 && c.split (x) >= 0) { for (int k = 0; k <= 50; ++k) if (std::abs (c.at ((float) k / 50.0f) - old.at ((float) k / 50.0f)) > 0.002f && std::abs (old.before ((float) k / 50.0f) - old.at ((float) k / 50.0f)) < 0.002f) wrong = "partir cambia la forma"; }
                else if (what == 1) c.remove (marked);
                else if (what == 2) c.move (marked, 0.5f * y, x - 0.5f);
                else if (what == 3) c.flipAcross();
                else if (what == 4) c.twice();
                else if (what == 5) c.stamp (std::min (x, 0.9f), std::min (1.0f, x + 0.1f + 0.2f * rnd.nextFloat()), { { 0, y, y }, { 0.5f, -y, 0 }, { 0.5f, y, 0 }, { 1, 0, 0 } });
                else if (what == 6) { LfoCurve d; if (! d.read (c.text())) wrong = "no se vuelve a leer"; c = d; }
                else if (what == 7) c.points[(size_t) rnd.nextInt (c.size)].bend = y;
                else c.loop = rnd.nextInt (c.size) - 1;
                if (c.size < 2 || c.size > LfoCurve::most || c.points[0].x != 0.0f || c.points[(size_t) c.size - 1].x != 1.0f || c.loop >= c.size) wrong = fmt ("tamaño o extremos, al hacer %d", what);
                for (int k = 1; k < c.size; ++k) if (! (c.points[(size_t) k].x >= c.points[(size_t) k - 1].x) || std::abs (c.points[(size_t) k].y) > 1.0001f) wrong = fmt ("orden, al hacer %d", what);
                if (! std::isfinite (c.at (x)) || std::abs (c.at (x)) > 1.0001f) wrong = fmt ("valor, al hacer %d", what);
            }
            say (wrong.isEmpty(), "veinte mil ediciones de LFO al azar dejan la forma en orden  " + wrong);
        }

        // Un LFO cuadrado y el secuenciador, enganchados a la canción, con un cambio de tempo en medio: cada corte cae donde dice la canción
        auto& tempo = track->edit.tempoSequence;
        const auto bare = [&] (std::vector<std::pair<int, float>> more)
        {
            auto* init = new juce::DynamicObject();
            init->setProperty ("format", "valley.origin2");
            juce::var none (init);
            if (! s->applyPatch (none, "prueba", ignored)) say (false, "el sonido de serie se puede poner con un preset vacío: " + ignored);
            std::vector<std::pair<int, float>> values_ { { filterOn, 0.0f }, { osc (0, oscPosition), 0.0f }, { env (0, envAttack), 0.0f }, { env (0, envRelease), 5.0f }, { volume, 0.0f } };
            values_.insert (values_.end(), more.begin(), more.end());
            s->setMany (values_, "prueba");
            s->finishLoading();
        };
        const auto notes = [&] (double beats, int note)
        {
            while (! track->getClips().isEmpty()) track->getClips().getLast()->removeFromParent();
            if (auto clip = track->insertMIDIClip ("fase4", tempo.toTime (te::BeatRange (te::BeatPosition(), te::BeatDuration::fromBeats (beats + 1.0))), nullptr))
                clip->getSequence().addNote (note, te::BeatPosition(), te::BeatDuration::fromBeats (beats), 127, 0, nullptr);
            s->flushPluginStateToValueTree();
        };
        juce::StringArray late;
        double worst = 0, drift = 0;
        int cuts = 0;
        for (int which = 0; which < 2; ++which)
        {
            std::vector<std::pair<int, float>> values_ { { route (0, routeDest), (float) toLevel }, { route (0, routeAmount), -60.0f } };
            if (which == 0) for (auto v : { std::pair { route (0, routeSource), (float) fromLfo }, { lfo (0, lfoShape), (float) square }, { lfo (0, lfoSync), 1.0f }, { lfo (0, lfoBeats), 9.0f }, { lfo (0, lfoTrigger), (float) freeRunning } }) values_.push_back (v);
            else
            {
                values_.push_back ({ route (0, routeSource), (float) fromSeq });
                values_.push_back ({ seqBeats, 12.0f });
                for (int i = 0; i < numSteps; ++i) values_.push_back ({ seqStep0 + i, i % 2 == 0 ? 100.0f : -100.0f });
            }
            bare (values_);
            notes (15.0, 84);
            const auto oldBpm = tempo.getTempo (0)->getBpm();
            tempo.getTempo (0)->setBpm (120.0);
            auto second = tempo.insertTempo (te::BeatPosition::fromBeats (4.0), 87.0, 0.0f), third = tempo.insertTempo (te::BeatPosition::fromBeats (9.0), 163.0, 0.0f);
            notes (15.0, 84);
            const auto b = render (*track, folder.getChildFile ("tempo.wav"), 7.0);
            std::pair<double, double> range[2] { { 1.0e9, -1.0e9 }, { 1.0e9, -1.0e9 } };
            // Cada media negra, el nivel sube o baja: se busca el corte alrededor de donde le toca
            for (int half = 1; half < 28; ++half)
            {
                const int at = (int) (tempo.toTime (te::BeatPosition::fromBeats (0.5 * half)).inSeconds() * rate);
                if (at + 1200 >= b.getNumSamples()) break;
                const auto level_ = [&] (int from) { return b.getRMSLevel (0, from, 48); };
                const float left = b.getRMSLevel (0, at - 1000, 700), right = b.getRMSLevel (0, at + 300, 700), middle = std::sqrt (left * right);
                int crossing = -1;
                for (int i = at - 600; i < at + 600 && crossing < 0; i += 4) if ((level_ (i) > middle) != (left > middle)) crossing = i + 24;
                if (crossing < 0 || std::max (left, right) < 4.0f * std::min (left, right)) late.add (fmt ("%d: no hay corte en %.1f", which, 0.5 * half));
                else
                {
                    // El secuenciador llega a cada paso en el 2 % de lo que dura (en seco sería un clic): su mitad cae un 1 % después
                    const double due = at + (which == 1 ? 0.01 * (tempo.toTime (te::BeatPosition::fromBeats (0.5 * half + 0.5)).inSeconds() * rate - at) : 0.0);
                    const double off = (crossing - due) / rate * 1000.0;
                    worst = std::max (worst, std::abs (off));
                    // Al subir y al bajar se cruza en sitios distintos: la deriva se mira entre los que van en el mismo sentido
                    auto& [least, most] = range[half % 2];
                    least = std::min (least, off);
                    most = std::max (most, off);
                    drift = std::max (drift, most - least);
                    ++cuts;
                }
            }
            third->removeFromEdit();
            second->removeFromEdit();
            tempo.getTempo (0)->setBpm (oldBpm);
        }
        say (late.isEmpty() && cuts >= 50 && worst < 3.0 && drift < 1.5, fmt ("con dos cambios de tempo, los %d cortes de un LFO y del secuenciador caen en su sitio (el que más se va, %.2f ms; entre el primero y el último, %.2f)  ", cuts, worst, drift) + late.joinIntoString (" / "));

        // La cola: el instrumento la declara, y al exportar está
        bare ({ { fxp (revOn), 1.0f }, { fxp (revDecay), 3000.0f }, { fxp (revMix), 60.0f }, { fxp (dlyOn), 1.0f }, { fxp (dlySync), 0.0f }, { fxp (dlyTime), 400.0f }, { fxp (dlyFeedback), 60.0f } });
        const double tail = s->getTailLength();
        notes (1.0, 48);
        const auto rung = render (*track, folder.getChildFile ("cola.wav"), 8.0);
        const float after = rung.getMagnitude (0, (int) (2.5 * rate), 4800), gone = rung.getMagnitude (0, rung.getNumSamples() - 4800, 4800);
        s->setMany ({ { fxp (revOn), 0.0f }, { fxp (dlyOn), 0.0f } }, "prueba");
        say (tail > 6.0 && tail < 12.0 && s->getTailLength() < 1.0 && after > 0.003f && gone < 0.2f * after, fmt ("la reverb y el delay dejan su cola al exportar, y la declaran (%.1f s)", tail));
    }

    ui::checkWindow (audio, *track, folder, say);
    keep = nullptr;
    audio.newProject();
}
}
