// Autopruebas de Grillo dentro de Valley: que suene como su motor suelto (que Tests/Grillo compara con el original),
// en su sitio, al tempo y con el bucle del proyecto, y que se guarde, se deshaga y se automatice.
#include "SelfTestArrange.h"
#include "Grillo/Grillo.h"
#include "../UI/GrilloView.h"
#include "../UI/ParameterBox.h"

namespace valley
{
namespace
{
    using grillo::Grillo;
    using Audio = juce::AudioBuffer<float>;

    constexpr double rate = 48000.0;

    //==============================================================================
    // Proyectos de Grillo para las pruebas
    juce::String hat (const juce::String& extra = {}, const juce::String& params = {})
    {
        return "{\"name\":\"HAT\",\"mode\":\"chop\",\"zones\":[{\"sid\":\"fabrica-hat\",\"root\":60,\"cents\":0,\"lo\":0,\"hi\":127,\"vlo\":0,\"vhi\":127}],"
               "\"slices\":[0],\"p\":{" + params + "}," + (extra.isEmpty() ? juce::String ("\"mods\":[],\"fx\":[]") : extra) + ",\"nid\":9,\"mute\":false,\"solo\":false}";
    }

    juce::String bell (const juce::String& sample = "fabrica-campana")
    {
        return "{\"name\":\"CAMPANA\",\"mode\":\"mel\",\"zones\":[{\"sid\":\"" + sample + "\",\"root\":60,\"cents\":0,\"lo\":0,\"hi\":127,\"vlo\":0,\"vhi\":127}],"
               "\"slices\":[0],\"p\":{},\"mods\":[],\"fx\":[],\"nid\":1,\"mute\":false,\"solo\":false}";
    }

    /** Un patrón de 16 pasos donde solo toca el primer sonido, en esos pasos. */
    juce::String pattern (std::initializer_list<int> steps, const juce::String& punch = {})
    {
        const auto track = [] (std::initializer_list<int> on)
        {
            juce::StringArray items;

            for (int i = 0; i < grillo::stepsPerTrack; ++i)
                items.add (std::find (on.begin(), on.end(), i) != on.end() ? "{\"n\":[0],\"v\":0.8,\"l\":1,\"p\":1,\"r\":1,\"u\":0,\"c\":0,\"k\":{}}" : "null");

            return "{\"len\":16,\"speed\":3,\"steps\":[" + items.joinIntoString (",") + "],\"lanes\":{}}";
        };

        juce::StringArray tracks;

        for (int i = 0; i < grillo::numTracks; ++i)
            tracks.add (i == 0 ? track (steps) : track ({}));

        juce::StringArray fx;

        for (int i = 0; i < grillo::stepsPerTrack; ++i)
            fx.add ("0");

        return "{\"len\":0,\"tracks\":[" + tracks.joinIntoString (",") + "],\"master\":{\"lanes\":{},\"fx\":["
                 + (punch.isEmpty() ? fx.joinIntoString (",") : punch) + "]}}";
    }

    juce::String project (const juce::String& sounds, const juce::String& patterns, const juce::String& general = "\"cur\":0,\"chain\":[0],\"chainMode\":false")
    {
        return "{\"v\":2,\"name\":\"PRUEBA\",\"bpm\":120,\"swing\":0,\"metro\":false," + general + ",\"midi\":{},\"sounds\":[" + sounds
                 + "],\"master\":{\"name\":\"MASTER\",\"p\":{},\"mods\":[],\"fx\":[],\"nid\":1},\"patterns\":[" + patterns + "]}";
    }

    //==============================================================================
    /** El motor suelto, como lo usa el comparador con el original. */
    struct Reference
    {
        explicit Reference (const juce::String& text)
        {
            grillo::json::Value p;
            grillo::json::parse (text.toStdString(), p);
            const auto find = [] (const std::string& id) { return grillo::Library::get().load (grillo::utf8 (id), {}); };

            for (int i = 0; i < grillo::numTracks; ++i)
                if (auto* s = p.get ("sounds"); s != nullptr && i < (int) s->arr.size())
                    engine.setSound (i, compiler.sound (i, s->arr[(size_t) i], find).release());

            engine.setSound (-1, compiler.sound (-1, *p.get ("master"), find).release());

            for (int i = 0; i < grillo::numPatterns; ++i)
                if (auto* s = p.get ("patterns"); s != nullptr && i < (int) s->arr.size())
                    engine.setPattern (i, grillo::Compiler::pattern (s->arr[(size_t) i]).release());

            engine.setGlobal (grillo::Compiler::global (p), true);
        }

        /** onBlock (posición) se llama antes de cada bloque de 128. */
        Audio run (double seconds, const std::function<void (int)>& onBlock = {})
        {
            Audio out (2, (int) (seconds * rate) / grillo::BS * grillo::BS);

            for (int i = 0; i < out.getNumSamples(); i += grillo::BS)
            {
                if (onBlock) onBlock (i);
                engine.process (nullptr, nullptr, out.getWritePointer (0, i), out.getWritePointer (1, i), grillo::BS);
            }

            return out;
        }

        grillo::Engine engine { rate };
        grillo::Compiler compiler { rate };
    };

    Audio render (te::AudioTrack& track, const juce::File& folder, double from, double to, int block = 512)
    {
        auto file = folder.getChildFile ("grillo.wav");
        file.deleteFile();
        juce::WavAudioFormat wav;

        te::Renderer::Parameters p (track.edit);
        p.destFile = file;
        p.audioFormat = &wav;
        p.bitDepth = 32;
        p.sampleRateForAudio = rate;
        p.blockSizeForAudio = block;
        p.time = { te::TimePosition::fromSeconds (from), te::TimePosition::fromSeconds (to) };
        p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { &track });
        p.usePlugins = true;
        p.useMasterPlugins = false;
        p.canRenderInMono = false;
        p.checkNodesForAudio = false;
        p.ditheringEnabled = false;
        te::Renderer::renderToFile ("grillo", p);

        Audio b;
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();

        if (std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (file)); r != nullptr)
        {
            b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, b.getNumSamples(), 0, true, true);
        }

        return b;
    }

    /** La mayor diferencia, en las mismas unidades que la señal. */
    double difference (const Audio& a, const Audio& b, int from = 0, int to = std::numeric_limits<int>::max(), int offsetInB = 0)
    {
        double worst = 0;

        for (int ch = 0; ch < 2; ++ch)
            for (int i = from; i < std::min ({ to, a.getNumSamples(), b.getNumSamples() - offsetInB }); ++i)
                worst = std::max (worst, (double) std::abs (a.getSample (std::min (ch, a.getNumChannels() - 1), i) - b.getSample (std::min (ch, b.getNumChannels() - 1), i + offsetInB)));

        return worst;
    }

    /** Dónde empieza cada golpe (después de un rato en silencio). */
    std::vector<int> onsets (const Audio& b, int quiet = 1500)
    {
        std::vector<int> found;

        for (int i = 0, last = -quiet - 1; i < b.getNumSamples(); ++i)
            if (std::abs (b.getSample (0, i)) > 1.0e-4f)
            {
                if (i - last > quiet) found.push_back (i);
                last = i;
            }

        return found;
    }

    /** Compara dónde caen los golpes con dónde deberían (en muestras). Devuelve el mayor error, o -1 si no son los mismos. */
    double onsetError (const std::vector<int>& found, const std::vector<double>& expected)
    {
        if (found.size() != expected.size() || found.empty())
        {
            std::cout << "        golpes en";
            for (auto i : found) std::cout << " " << i - found[0];
            std::cout << std::endl;
            return -1;
        }

        double worst = 0;

        for (size_t i = 0; i < found.size(); ++i)
            worst = std::max (worst, std::abs ((found[i] - found[0]) - (expected[i] - expected[0])));

        return worst;
    }

    /** Un Grillo que no está en ninguna pista, tocado bloque a bloque como lo haría Valley. */
    struct Player
    {
        Player (te::Edit& e, const juce::String& text)  : edit (e)
        {
            plugin = dynamic_cast<Grillo*> (e.getPluginCache().createNewPlugin (Grillo::xmlTypeName, {}).get());
            jassert (plugin != nullptr);
            keep = plugin;
            plugin->setProject (text);
            plugin->baseClassInitialise ({ te::TimePosition(), rate, 512 });
        }

        ~Player()                                       { plugin->baseClassDeinitialise(); }

        /** Toca desde esa posición (en muestras) y lo añade a out. */
        void play (int position, int num, bool rolling = true, std::function<void (te::MidiMessageArray&, int)> midi = {})
        {
            Audio block (2, 512);

            while (num > 0)
            {
                const int n = std::min (num, 512);
                te::MidiMessageArray messages;
                if (midi) midi (messages, position);
                block.clear();
                const auto start = te::TimePosition::fromSamples (position, rate);
                plugin->applyToBuffer ({ &block, 0, n, &messages, 0.0, { start, te::TimeDuration::fromSamples (n, rate) }, rolling, false, false, false });

                const int at = out.getNumSamples();
                out.setSize (2, at + n, true, true);
                for (int ch = 0; ch < 2; ++ch) out.copyFrom (ch, at, block, ch, 0, n);
                position += n;
                num -= n;
            }
        }

        te::Edit& edit;
        te::Plugin::Ptr keep;
        Grillo* plugin = nullptr;
        Audio out { 2, 0 };
    };
}

//==============================================================================
void runGrilloTests (AudioEngine& audio, const juce::File& folder, const SelfTestCheck& check)
{
    std::cout << "  ..    Grillo" << std::endl;
    audio.newProject();

    for (auto* t : audio.getTracks())
        audio.deleteTrack (t);

    auto& edit = audio.getEdit();
    audio.setBpm (104.0);
    auto* t = audio.addInstrumentTrack();
    auto* g = t != nullptr ? dynamic_cast<Grillo*> (audio.setNativeInstrument (*t, Grillo::xmlTypeName)) : nullptr;
    check (g != nullptr && AudioEngine::getInstrumentOf (*t) == g, "Grillo: es el instrumento de la pista");

    if (g == nullptr)
        return;

    {
        // Un archivo dañado, con miles de niveles, se rechaza sin agotar la pila y se queda lo que había
        const auto before = g->getPart (0);
        const bool taken = g->setPart (0, "{\"p\":" + juce::String::repeatedString ("[", 20000) + juce::String::repeatedString ("]", 20000) + "}");
        check (! taken && g->getPart (0) == before, txt ("Grillo: un proyecto dañado con miles de niveles se rechaza"));

        const auto valid = [] (const char* number) { grillo::json::Value v; return grillo::json::parse (std::string ("[") + number + "]", v); };
        bool strict = valid ("-0") && valid ("0.25") && valid ("1E-5") && valid ("-12e3");
        for (auto* n : { "nan", "inf", "-inf", "0x10", "+1", ".5" }) strict = strict && ! valid (n);
        check (strict, txt ("Grillo: lee los números como JavaScript (sin «nan», «inf» ni «0x10»)"));
    }

    {
        // Números imposibles: antes, un tempo o un largo así dejaban al motor repartiendo pasos sin fin
        Reference broken (project (hat ({}, "\"vol\":1e999,\"cut\":-1e300").replace ("\"root\":60", "\"root\":-1e300").replace ("\"slices\":[0]", "\"slices\":[1e300,-5]"),
                                   pattern ({ 0, 3, 5, 8 }).replace ("\"len\":0", "\"len\":1e-300").replace ("\"l\":1,", "\"l\":1e300,").replace ("\"u\":0", "\"u\":-1e300"),
                                   "\"cur\":-7,\"chain\":[0,1e9],\"chainMode\":true").replace ("\"bpm\":120", "\"bpm\":1e300").replace ("\"swing\":0", "\"swing\":-1e300"));
        broken.engine.play();
        const auto a = broken.run (0.5);
        bool finite = true;
        for (int i = 0; i < a.getNumSamples(); ++i) finite = finite && std::isfinite (a.getSample (0, i)) && std::isfinite (a.getSample (1, i));

        // Una muestra de audio suelta no se puede tocar: el motor lee también las de al lado
        grillo::json::Value sound;
        grillo::json::parse (bell().toStdString(), sound);
        const auto tiny = std::make_shared<grillo::Sample>();
        tiny->left = { 0.5f };
        const auto compiled = broken.compiler.sound (1, sound, [&tiny] (const std::string&) -> grillo::SamplePtr { return tiny; });

        check (finite && a.getMagnitude (0, a.getNumSamples()) <= 1.0f && compiled->zones.size() == 1 && compiled->zones[0].sample == nullptr,
               txt ("Grillo: con números imposibles y audios de una sola muestra, ni se bloquea ni se sale de la memoria"));
    }

    check (g->getSoundName (0) == "BAJO" && g->getSoundName (8) == "BREAK" && g->getAllSamples().size() == 11 && ! g->isPatternEmpty (0),
           fmt ("Grillo: empieza con el proyecto de demostración del original (%d muestras)", g->getAllSamples().size()));

    // 1. Exportar en Valley da lo mismo que el motor suelto
    {
        Reference loose (g->getProject());
        loose.engine.play();
        const auto expected = loose.run (4.6);
        const auto a = render (*t, folder, 0.0, 4.6, 512), b = render (*t, folder, 0.0, 4.6, 256);
        const double peak = expected.getMagnitude (0, expected.getNumSamples());
        const double d1 = difference (a, expected), d2 = difference (a, b);

        check (peak > 0.1 && a.getNumSamples() >= expected.getNumSamples() && d1 < 1.0e-6,
               fmt ("Grillo: la demo exportada es igual que el motor comparado con el original (pico %.2f, diferencia %.1e)", peak, d1));
        check (d2 == 0.0, fmt ("Grillo: igual con bloques de 512 y de 256 (diferencia %.1e)", d2));

        // El motor va por trozos de 128, como el original. Con bloques que no son múltiplos, los trozos son otros: los
        // sonidos con azar (granular, probabilidad…) salen distintos, y los demás, casi iguales
        g->setProject (project (hat() + "," + bell(), pattern ({ 0, 4, 6, 8, 12, 15 })));
        const auto c = render (*t, folder, 0.0, 2.3, 512), d = render (*t, folder, 0.0, 2.3, 441);
        const double d3 = difference (c, d);
        check (d3 < 0.01, fmt ("Grillo: con bloques de 441, casi igual (diferencia %.1f dB)", 20.0 * std::log10 (std::max (d3, 1.0e-9) / c.getMagnitude (0, c.getNumSamples()))));
    }

    // 2. Cada paso, en su sitio: tempo del proyecto, cambios de tempo y empezando por la mitad
    {
        audio.setBpm (97.0);
        g->setProject (project (hat(), pattern ({ 0, 4, 8, 12 })));

        const auto eightBeats = [&edit]
        {
            std::vector<double> at;
            for (int b = 0; b < 8; ++b) at.push_back (edit.tempoSequence.toTime (te::BeatPosition::fromBeats (b)).inSeconds() * rate);
            return at;
        };

        // Hasta poco antes del noveno golpe
        const auto play = [&] { return onsets (render (*t, folder, 0.0, edit.tempoSequence.toTime (te::BeatPosition::fromBeats (7.9)).inSeconds())); };

        const double e1 = onsetError (play(), eightBeats());
        check (e1 >= 0 && e1 <= 1.0, fmt ("Grillo: a 97 BPM los pasos caen en su muestra (error %.1f)", e1));

        edit.tempoSequence.insertTempo (te::BeatPosition::fromBeats (3.0), 143.0, 1.0f);
        const double e2 = onsetError (play(), eightBeats());
        check (e2 >= 0 && e2 <= 1.0, fmt ("Grillo: con un cambio a 143 BPM en el tiempo 4, también (error %.1f)", e2));

        edit.tempoSequence.getTempo (0)->setCurve (0.0f);    // ahora sube poco a poco de 97 a 143
        const double e3 = onsetError (play(), eightBeats());
        check (e3 >= 0 && e3 <= 2.0, fmt ("Grillo: con el tempo subiendo poco a poco, también (error %.1f)", e3));

        edit.tempoSequence.removeTempo (1, false);
        audio.setBpm (120.0);

        // De la mitad en adelante: el primer golpe es el del tiempo 4 (a 1,5 s)
        const auto whole = render (*t, folder, 0.0, 4.0), half = render (*t, folder, 1.25, 4.0);
        const auto first = onsets (whole), later = onsets (half);
        const int start = (int) (1.25 * rate);
        bool same = first.size() == 8 && later.size() == 5;
        for (size_t i = 0; same && i < later.size(); ++i) same = std::abs (later[i] + start - first[i + 3]) <= 1;
        check (same, fmt ("Grillo: empezando por la mitad suena lo mismo que en ese sitio (%d golpes)", (int) later.size()));
    }

    // 3. Cadena de patrones: depende de la posición, no de lo que haya sonado antes
    {
        g->setProject (project (hat(), pattern ({ 0 }) + "," + pattern ({ 0, 8 }) + "," + pattern ({ 4, 8, 12 }), "\"cur\":0,\"chain\":[0,1,2],\"chainMode\":true"));
        const auto whole = onsets (render (*t, folder, 0.0, 8.0));
        const auto third = onsets (render (*t, folder, 4.0, 8.0));
        // Compases de 2 s: patrón 1, patrón 2, patrón 3 y vuelta al 1
        const double e1 = onsetError (whole, { 0, 96000, 144000, 216000, 240000, 264000, 288000 });
        const double e2 = onsetError (third, { 24000, 48000, 72000, 96000 });
        check (e1 >= 0 && e1 <= 1.0 && e2 >= 0 && e2 <= 1.0, fmt ("Grillo: la cadena sigue la posición de Valley (errores %.1f y %.1f)", e1, e2));
    }

    // 4. El bucle de Valley (3 tiempos, con un patrón de 4) y los saltos
    {
        auto& transport = edit.getTransport();
        transport.setLoopRange (edit.tempoSequence.toTime (te::BeatRange (te::BeatPosition(), te::BeatDuration::fromBeats (3.0))));
        transport.looping = true;
        Player p (edit, project (hat(), pattern ({ 0, 4, 8, 12 })));
        p.plugin->update();

        for (int lap = 0; lap < 3; ++lap)
            p.play (0, 72000);

        const double e1 = onsetError (onsets (p.out), { 0, 24000, 48000, 72000, 96000, 120000, 144000, 168000, 192000 });
        check (e1 >= 0 && e1 <= 1.0, fmt ("Grillo: sigue el bucle de Valley sin golpes de más ni de menos (error %.1f)", e1));
        transport.looping = false;

        Player q (edit, project (hat(), pattern ({ 0, 4, 8, 12 })));
        q.play (0, 30000);                              // golpes en 0 y 24000
        q.play (96000 * 5 + 40000, 40000);              // del compás 6: el siguiente es el 48000, 8000 muestras después
        q.play (0, 20000, false);                       // parado: nada
        const double e2 = onsetError (onsets (q.out), { 0, 24000, 38000, 62000 });
        check (e2 >= 0 && e2 <= 1.0, fmt ("Grillo: al saltar de sitio se coloca donde toca, y parado no suena (error %.1f)", e2));
    }

    // 5. Notas MIDI: tocan el sonido elegido, en su muestra
    {
        g->setProject (project (hat() + "," + bell(), pattern ({})));
        g->setSelected (1);
        auto clip = t->insertMIDIClip ("notas", edit.tempoSequence.toTime (te::BeatRange (te::BeatPosition(), te::BeatDuration::fromBeats (8.0))), nullptr);
        auto& notes = clip->getSequence();
        notes.addNote (64, te::BeatPosition::fromBeats (0.5), te::BeatDuration::fromBeats (1.0), 100, 0, nullptr);
        notes.addNote (55, te::BeatPosition::fromBeats (2.0), te::BeatDuration::fromBeats (0.5), 64, 0, nullptr);

        // Tracktion suelta las notas 0,1 ms antes (5 muestras), para que no se pisen con la siguiente
        Reference ref (g->getProject());
        const auto expected = ref.run (3.0, [&ref] (int at)
        {
            const auto in = [at] (int x) { return x >= at && x < at + grillo::BS; };
            if (in (12000)) ref.engine.noteOn (1, 64, 100 / 127.0f, 12000 - at);
            if (in (35995)) ref.engine.noteOff (1, 64, 35995 - at);
            if (in (48000)) ref.engine.noteOn (1, 55, 64 / 127.0f, 48000 - at);
            if (in (59995)) ref.engine.noteOff (1, 55, 59995 - at);
        });

        const auto out = render (*t, folder, 0.0, 3.0);
        const double d = difference (out, expected);
        check (expected.getMagnitude (0, expected.getNumSamples()) > 0.05 && d < 1.0e-6, fmt ("Grillo: las notas MIDI tocan el sonido elegido, en su muestra (diferencia %.1e)", d));

        // En un sonido troceado, cada nota desde DO1 es un corte
        g->setSelected (0);
        notes.clear (nullptr);
        notes.addNote (36, te::BeatPosition::fromBeats (1.0), te::BeatDuration::fromBeats (0.5), 127, 0, nullptr);
        notes.addNote (52, te::BeatPosition::fromBeats (2.0), te::BeatDuration::fromBeats (0.5), 127, 0, nullptr);
        const double e = onsetError (onsets (render (*t, folder, 0.0, 2.0)), { 24000, 48000 });
        check (e >= 0 && e <= 1.0, fmt ("Grillo: en un sonido troceado, las notas tocan sus cortes (error %.1f)", e));
        clip->removeFromParent();
    }

    // 6. Deshacer: solo cambia lo que cambió
    {
        g->setProject (project (hat() + "," + bell(), pattern ({ 0, 4 })));
        auto& undo = edit.getUndoManager();
        const auto before = g->getProject();
        const auto soundRevision = g->getPartRevision (1), otherRevision = g->getPartRevision (0);

        g->beginChange ("corte");
        g->setParam ({ 1, "cut" }, 0.25);
        g->setParam ({ 1, "cut" }, 0.35);
        g->beginChange ("silenciar");
        g->setMuted (0, true);
        const bool changed = g->isMuted (0) && std::abs (g->getParam ({ 1, "cut" }) - 0.35) < 1.0e-6 && g->getPartRevision (1) > soundRevision;
        undo.undo();
        const bool first = ! g->isMuted (0) && std::abs (g->getParam ({ 1, "cut" }) - 0.35) < 1.0e-6;
        undo.undo();
        check (changed && first && g->getProject() == before, "Grillo: deshacer devuelve cada cambio por separado");
        const auto untouched = g->getPartRevision (0);
        undo.redo();
        check (std::abs (g->getParam ({ 1, "cut" }) - 0.35) < 1.0e-6 && g->getPartRevision (0) == untouched && untouched > otherRevision, txt ("Grillo: rehacer, sin tocar los demás sonidos"));
        undo.undo();
    }

    // 7. Automatización desde Valley
    {
        const auto at = [&edit] (double beat) { return edit.tempoSequence.toTime (te::BeatPosition::fromBeats (beat)); };
        const auto silenceFrom = [] (const Audio& b, double seconds) { const int i = (int) (seconds * rate); return b.getMagnitude (i, b.getNumSamples() - i); };

        g->setProject (project (hat(), pattern ({ 0, 4, 8, 12 }) + "," + pattern ({ 0, 2, 4, 6, 8, 10, 12, 14 })));
        g->update();
        const auto plain = render (*t, folder, 0.0, 4.0);

        // Volumen
        auto& volume = g->getVolumeParam (0);
        volume.getCurve().addPoint (at (0.0), volume.getCurrentValue(), 1.0f, nullptr);
        volume.getCurve().addPoint (at (3.5), 0.0f, 0.0f, nullptr);
        volume.updateStream();
        const auto quiet = render (*t, folder, 0.0, 4.0);
        check (difference (plain, quiet, 0, 70000) < 1.0e-6 && silenceFrom (quiet, 2.0) < 0.002f * plain.getMagnitude (0, plain.getNumSamples()),
               fmt ("Grillo: el volumen de un sonido se automatiza (%.4f → %.6f)", plain.getMagnitude (96000, 90000), silenceFrom (quiet, 2.0)));
        volume.getCurve().clear (nullptr);
        volume.updateStream();

        // Patrón: el 1 en el primer compás y el 2 en el segundo
        auto& patternParam = g->getPatternParam();
        patternParam.getCurve().addPoint (at (0.0), 1.0f, 1.0f, nullptr);
        patternParam.getCurve().addPoint (at (4.0), 2.0f, 1.0f, nullptr);
        patternParam.updateStream();
        const std::vector<double> expected { 0, 24000, 48000, 72000, 96000, 108000, 120000, 132000, 144000, 156000, 168000, 180000 };
        const double e1 = onsetError (onsets (render (*t, folder, 0.0, 4.0)), expected);
        const double e2 = onsetError (onsets (render (*t, folder, 3.0, 4.0)), { 144000, 156000, 168000, 180000 });
        check (e1 >= 0 && e1 <= 1.0 && e2 >= 0 && e2 <= 1.0, fmt ("Grillo: el patrón se automatiza, también empezando por la mitad (errores %.1f y %.1f)", e1, e2));
        patternParam.getCurve().clear (nullptr);
        patternParam.updateStream();

        // Punch-in: igual que ponerlo en los pasos del patrón
        juce::StringArray fx;
        for (int i = 0; i < grillo::stepsPerTrack; ++i) fx.add (i >= 8 && i < 12 ? "9" : "0");
        auto& punch = g->getPunchParam();
        punch.getCurve().addPoint (at (0.0), 0.0f, 1.0f, nullptr);
        punch.getCurve().addPoint (at (2.0), 9.0f, 1.0f, nullptr);
        punch.getCurve().addPoint (at (3.0), 0.0f, 1.0f, nullptr);
        punch.updateStream();
        const auto automated = render (*t, folder, 0.0, 2.0);
        punch.getCurve().clear (nullptr);
        punch.updateStream();
        g->setProject (project (hat(), pattern ({ 0, 4, 8, 12 }, fx.joinIntoString (","))));
        const auto written = render (*t, folder, 0.0, 2.0);
        const double dp = difference (automated, written), effect = difference (automated, plain);
        check (dp < 1.0e-6 && effect > 0.01, fmt ("Grillo: los punch-in se automatizan, igual que escritos en el patrón (diferencia %.1e, efecto %.2f)", dp, effect));

        // Macro: automatizada a 0,7 suena como el proyecto con la macro a 0,7
        const auto withMacro = [] (double v)
        {
            return hat ("\"mods\":[{\"id\":3,\"type\":\"macro\",\"on\":true,\"host\":1,\"p\":{\"val\":" + juce::String (v) + "},\"routes\":[{\"to\":\"cut\",\"d\":-1}]}],\"fx\":[]");
        };

        g->setProject (project (withMacro (0.7), pattern ({ 0, 4, 8, 12 })));
        const auto fixed = render (*t, folder, 0.0, 2.0);
        g->setProject (project (withMacro (0.0), pattern ({ 0, 4, 8, 12 })));
        const auto off = render (*t, folder, 0.0, 2.0);
        auto& macro = g->getMacroParam (0);
        macro.getCurve().addPoint (at (0.0), 0.7f, 1.0f, nullptr);
        macro.updateStream();
        const auto driven = render (*t, folder, 0.0, 2.0);
        const double dm = difference (fixed, driven), em = difference (fixed, off);
        check (dm < 1.0e-4 && em > 0.01, fmt ("Grillo: las macros se automatizan (diferencia %.1e, efecto %.2f)", dm, em));
        macro.getCurve().clear (nullptr);
        macro.updateStream();

        // Mover un mando de Valley cambia el proyecto de Grillo, y al revés
        volume.setParameter (0.5f, juce::sendNotificationSync);
        const bool toProject = std::abs (g->getParam ({ 0, "vol" }) - 0.5) < 1.0e-4;
        g->setParam ({ 0, "vol" }, 0.9);
        g->update();
        check (toProject && std::abs (volume.getCurrentValue() - 0.9f) < 1.0e-4f, "Grillo: los mandos de Valley y los de Grillo van juntos");
        check (audio.getParameterDisplayName (volume) == txt ("Grillo: Volumen 1 · HAT") && audio.getParameterDisplayName (macro) == txt ("Grillo: Macro 1 · HAT"),
               txt ("Grillo: los carriles dicen qué sonido mueven"));
    }

    // 7b. Todos los demás mandos también se automatizan desde Valley
    {
        const auto at = [&edit] (double beat) { return edit.tempoSequence.toTime (te::BeatPosition::fromBeats (beat)); };
        const auto rich = hat ("\"mods\":[{\"id\":3,\"type\":\"lfo\",\"on\":true,\"p\":{\"rate\":3,\"amt\":0.5},\"routes\":[{\"to\":\"pan\",\"d\":0.8}]}],"
                               "\"fx\":[{\"id\":4,\"type\":\"delay\",\"on\":true,\"p\":{\"mix\":0.4}},{\"id\":5,\"type\":\"drive\",\"on\":true,\"p\":{}}]", "\"cut\":6000");
        const auto withMaster = project (rich + "," + bell(), pattern ({ 0, 1, 4, 7, 8, 12 })).replace ("\"name\":\"MASTER\",\"p\":{},\"mods\":[],\"fx\":[]",
                                                                                                "\"name\":\"MASTER\",\"p\":{},\"mods\":[],\"fx\":[{\"id\":1,\"type\":\"eq\",\"on\":true,\"p\":{}}]");
        g->setProject (withMaster);
        g->update();

        const auto list = g->getCatalogue();
        const int before = g->getNumAutomatableParameters();
        std::set<juce::String> ids;
        for (auto& e : list) ids.insert (e.id);
        // 3 generales, 16 macros y, por sonido, 68 mandos más silenciar y solo; más el máster y los cuatro módulos
        check (ids.size() == list.size() && list.size() == (size_t) (3 + 16 + 16 * 70 + 1 + (1 + 9) + (1 + 6) + (1 + 5) + (1 + 4)) && before < 40,
               fmt ("Grillo: %d mandos para automatizar, y solo %d creados", (int) list.size(), before));

        // Con una curva fija suena igual que con el mando puesto ahí
        struct Case { const char* id; float value; const char* name; };
        juce::StringArray different, silent, wrongNames;
        double worst = 0;

        for (const auto& c : { Case { "s1.cut", 0.35f, "HAT · Filtro · Corte" }, { "s1.start", 0.1f, "HAT · Inicio" }, { "s1.flt_type", 1.0f / 95.0f, "HAT · Filtro · Tipo" },
                               { "s1.aa", 0.6f, "HAT · Amplitud · Ataque" }, { "s1.pan", 0.1f, "HAT · Panorama" }, { "s1.f4.mix", 0.9f, "HAT · Retardo · Mezcla" },
                               { "s1.f4.active", 0.0f, "HAT · Retardo · Encendido" }, { "s1.m3.amt", 1.0f, "HAT · LFO · Cantidad" }, { "s1.m3.active", 0.0f, "HAT · LFO · Encendido" },
                               { "s1.f5.type", 1.0f, "HAT · Saturación · Tipo" }, { "s1.mute", 1.0f, "HAT · Silenciar" }, { "s2.solo", 1.0f, "CAMPANA · Solo" },
                               { "s1.arp_on", 1.0f, "HAT · Arpegiador · Arpegio" }, { "master.f1.low", 0.9f, "Máster · Ecualizador · Graves" }, { "swing", 1.0f, "Swing" } })
        {
            g->setProject (withMaster);
            g->update();
            const auto plain = render (*t, folder, 0.0, 2.0);
            auto* p = g->useParameter (c.id);

            if (p == nullptr)
            {
                different.add (juce::String (c.id) + txt (" no existe"));
                continue;
            }

            if (AudioEngine::getParameterDisplayName (*p) != "Grillo: " + txt (c.name))
                wrongNames.add (AudioEngine::getParameterDisplayName (*p));

            p->setParameter (c.value, juce::sendNotificationSync);
            const auto fixed = render (*t, folder, 0.0, 2.0);
            g->setProject (withMaster);
            g->update();
            p->getCurve().addPoint (at (0.0), c.value, 1.0f, nullptr);
            p->updateStream();
            const auto driven = render (*t, folder, 0.0, 2.0);
            p->getCurve().clear (nullptr);
            p->updateStream();
            g->update();
            const double d = difference (fixed, driven), effect = difference (plain, driven), back = difference (plain, render (*t, folder, 0.0, 2.0));
            worst = std::max (worst, d);
            if (d > 1.0e-4 || back > 1.0e-6) different.add (juce::String (c.id) + fmt (" (%.1e, %.1e)", d, back));
            if (effect < 0.005)              silent.add (c.id);
        }

        check (different.isEmpty(), fmt ("Grillo: automatizado suena como con el mando puesto ahí (la mayor diferencia, %.1e) ", worst) + different.joinIntoString (", "));
        check (silent.isEmpty(), txt ("Grillo: y todos se notan ") + silent.joinIntoString (", "));
        check (wrongNames.isEmpty(), txt ("Grillo: cada carril dice sonido, efecto y mando ") + wrongNames.joinIntoString (", "));

        // Un salto justo en una nota: esa nota ya lo lleva, y la anterior no. INICIO solo cuenta al empezar cada nota
        {
            const auto text = project (hat(), pattern ({ 0, 3, 6, 9, 12 }));
            auto* p = g->useParameter ("s1.start");
            g->setProject (text);
            g->update();
            const auto plain = render (*t, folder, 0.0, 2.0);
            p->setParameter (0.2f, juce::sendNotificationSync);
            const auto fixed = render (*t, folder, 0.0, 2.0);
            g->setProject (text);
            g->update();
            p->getCurve().addPoint (at (0.0), 0.0f, 1.0f, nullptr);
            p->getCurve().addPoint (at (1.5), 0.2f, 1.0f, nullptr);
            p->updateStream();
            double worstBefore = 0, worstAfter = 0;

            for (const int block : { 512, 300, 1024 })
            {
                const auto jump = render (*t, folder, 0.0, 2.0, block);
                worstBefore = std::max (worstBefore, difference (plain, jump, 0, 35990));
                worstAfter = std::max (worstAfter, difference (fixed, jump, 54000, 96000));
                // La nota del salto, desde su primera muestra (el final de la anterior ya no suena)
                worstAfter = std::max (worstAfter, difference (fixed, jump, 36000, 36200) > 2.0 * difference (fixed, plain, 30000, 35990) + 1.0e-4 ? 1.0 : 0.0);
            }

            check (worstBefore < 1.0e-5 && worstAfter < 1.0e-4 && difference (plain, fixed, 36000, 40000) > 0.01,
                   fmt ("Grillo: un salto en una nota cae en esa nota (antes %.1e, después %.1e)", worstBefore, worstAfter));

            // Guardado dentro del proyecto: al volver a crearlo tiene el mando y su curva
            auto copy = g->state.createCopy();
            copy.removeProperty (te::IDs::id, nullptr);
            const te::Plugin::Ptr again = edit.getPluginCache().createNewPlugin (copy);
            auto* restored = again != nullptr ? again->getAutomatableParameterByID ("s1.start").get() : nullptr;
            check (restored != nullptr && restored->getCurve().getNumPoints() == 2 && again->getNumAutomatableParameters() == 36 + 0,
                   fmt ("Grillo: al abrir un proyecto vuelven los mandos con curva y solo esos (%d)", again != nullptr ? again->getNumAutomatableParameters() : 0));
            p->getCurve().clear (nullptr);
            p->updateStream();
            g->update();
        }

        // El menú: ofrece todo y crea el que se elige
        {
            ParameterBox box;
            te::AutomatableParameter* chosen = nullptr;
            box.getGroups = [&] { return std::vector<ParameterBox::Group> { { g, g->getAutomatableParameters(), [] (te::AutomatableParameter& x) { return AudioEngine::getParameterDisplayName (x); } } }; };
            g->setProject (withMaster);
            g->update();
            auto* p = g->useParameter ("s1.f4.fb");
            p->getCurve().addPoint (at (0.0), 0.5f, 1.0f, nullptr);
            std::vector<std::function<te::AutomatableParameter*()>> actions;
            const auto start = juce::Time::getMillisecondCounterHiRes();
            const auto menu = box.createMenu (actions);
            const double took = juce::Time::getMillisecondCounterHiRes() - start;
            juce::StringArray path, dotted;
            int items = 0;

            for (juce::PopupMenu::MenuItemIterator i (menu, true); i.next();)
            {
                auto& item = i.getItem();
                if (item.itemID > 0) ++items;
                if (item.text.startsWith (txt ("●"))) dotted.add (item.text.substring (2));
                if (item.text == "Resonancia" && chosen == nullptr) chosen = actions[(size_t) item.itemID - 1]();
            }

            check (items == (int) actions.size() && items == (int) list.size() + 1 && chosen != nullptr && chosen->paramID == "s1.res"
                     && dotted.joinIntoString ("/") == txt ("Grillo: HAT · Retardo · Feedback/Grillo/1 · HAT/Efectos/Retardo/Feedback"),
                   fmt ("Grillo: el menú ofrece %d mandos por submenús (%.1f ms) ", items, took) + dotted.joinIntoString ("/"));
            p->getCurve().clear (nullptr);
            p->updateStream();
        }

        g->setProject (project (hat(), pattern ({ 0, 4, 8, 12 })));
        g->update();
    }

    // 8. Grabar en el patrón lo que se toca, y deshacerlo
    {
        Player p (edit, project (hat() + "," + bell(), pattern ({})));
        const auto before = p.plugin->getPart (Grillo::patternPart);
        p.plugin->setSelected (1);
        p.plugin->setRecording (true);
        p.play (0, 96000, true, [] (te::MidiMessageArray& m, int position)
        {
            if (position <= 24100 && position + 512 > 24100)
                m.addMidiMessage (juce::MidiMessage::noteOn (1, 67, 0.5f), (24100 - position) / rate, te::MPESourceID());
            if (position <= 30000 && position + 512 > 30000)
                m.addMidiMessage (juce::MidiMessage::noteOff (1, 67), (30000 - position) / rate, te::MPESourceID());
        });

        const auto heard = onsets (p.out);
        p.plugin->update();
        const auto after = p.plugin->getPart (Grillo::patternPart);
        p.play (0, 96000);
        const bool recorded = p.plugin->getSteps (1, 0).notes != 0 && after.contains ("\"n\":[67]");
        const auto twice = onsets (p.out);
        edit.getUndoManager().undo();
        check (recorded && heard.size() == 1 && twice.size() == 2 && std::abs (twice[1] - 96000 - 24000) <= 2 && p.plugin->getPart (Grillo::patternPart) == before,
               fmt ("Grillo: graba en el patrón lo que se toca (%d y %d notas) y se deshace", (int) heard.size(), (int) twice.size()));
    }

    // 9. Lo que usa la ventana: aprender un control MIDI, elegir patrón, escuchar una muestra y remuestrear
    {
        Player p (edit, project (hat() + "," + bell(), pattern ({}) + "," + pattern ({ 4, 8 })));
        auto& undo = edit.getUndoManager();
        const auto before = p.plugin->getProject(), sound = p.plugin->getPart (1);

        const auto move = [&p] (int value)
        {
            p.play (0, 512, false, [value] (te::MidiMessageArray& m, int) { m.addMidiMessage (juce::MidiMessage::controllerEvent (3, 74, value), 0, te::MPESourceID()); });
            p.plugin->update();
        };

        move (10);
        const bool ignored = p.plugin->getProject() == before;
        p.plugin->learnController ({ 1, "cut" });
        move (20);
        const bool learned = ! p.plugin->isLearning() && p.plugin->takeMessages().contains ("CC 74 ASIGNADO") && p.plugin->getPart (1) == sound
                              && p.plugin->getPart (Grillo::generalPart).contains ("\"2:74\":{\"s\":1,\"id\":\"cut\"}");
        move (127);
        const bool high = p.plugin->getParam ({ 1, "cut" }) == 1.0;
        move (0);
        const bool low = p.plugin->getParam ({ 1, "cut" }) == 0.0;
        undo.undo();
        const bool once = p.plugin->getPart (1) == sound && p.plugin->getPart (Grillo::generalPart).contains ("2:74");
        undo.undo();
        check (ignored && learned && high && low && once && p.plugin->getProject() == before, txt ("Grillo: un control MIDI aprende su mando, lo mueve y se deshace de una vez"));

        p.plugin->beginChange ("corte");
        p.plugin->setParam ({ 1, "cut" }, 0.2);
        p.plugin->setPattern (1);
        undo.undo();
        check (p.plugin->getPattern() == 1 && p.plugin->getPart (1) == sound, txt ("Grillo: elegir patrón no cuenta al deshacer"));

        // Remuestrear: lo grabado es lo que ha sonado. Devuelve dónde empieza dentro de lo que ha sonado, o -1
        const auto record = [&p] (double threshold, int length)
        {
            std::vector<float> l, r, left, right;
            p.plugin->startSampling (true, threshold);
            p.play (0, length);
            p.plugin->stopSampling();
            p.play (length, 512);

            for (bool more = true; more;)
            {
                p.plugin->update();
                more = p.plugin->readSampled (left, right);
                l.insert (l.end(), left.begin(), left.end());
                r.insert (r.end(), right.begin(), right.end());
            }

            const int n = (int) l.size(), total = p.out.getNumSamples();

            for (int at = 0; n > 0 && at + n <= total; ++at)
                if (std::equal (l.begin(), l.end(), p.out.getReadPointer (0, at)) && std::equal (r.begin(), r.end(), p.out.getReadPointer (1, at)))
                    return std::pair (at, n);

            return std::pair (-1, n);
        };

        p.out.setSize (2, 0);
        p.play (90000, 3000);
        const auto [start, length] = record (0.0, 60000);
        const auto hits = onsets (p.out);
        check (hits.size() == 2 && start >= 3000 && start <= 3128 && std::abs (length - 60000) <= 128,
               fmt ("Grillo: remuestrear graba justo lo que suena (desde %d, %d muestras)", start - 3000, length));

        p.out.setSize (2, 0);
        const auto [first, rest] = record (0.01, 60000);
        const auto again = onsets (p.out);
        check (again.size() == 2 && first >= 0 && first <= again[0] && again[0] - first <= 600 && first + rest >= 60000,
               fmt ("Grillo: con umbral empieza al sonar algo, con lo de justo antes (%d muestras antes)", again.empty() ? -1 : again[0] - first));
    }

    // 10. Guardar y abrir; las muestras propias van con el proyecto
    {
        auto& library = grillo::Library::get();
        const juce::String id ("autoprueba-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()));
        std::vector<float> tone ((size_t) (0.5 * rate));
        for (size_t i = 0; i < tone.size(); ++i) tone[i] = (float) (0.6 * std::sin (2.0 * juce::MathConstants<double>::pi * 261.6256 * (double) i / rate));
        check (library.add (id, "{\"id\":\"" + id + "\",\"name\":\"TONO\",\"sr\":48000,\"dur\":0.5}", tone, {}, rate), txt ("Grillo: añadir una muestra a la biblioteca"));

        // Escucharla en la biblioteca: tal cual, algo más baja, sin pasar por ningún sonido
        {
            Player p (edit, project (hat(), pattern ({})));
            p.plugin->audition (id);
            p.play (0, 9600, false);
            double worst = 0;
            for (int i = 0; i < 9600; ++i)
                worst = std::max ({ worst, (double) std::abs (p.out.getSample (0, i) - 0.8f * tone[(size_t) i]), (double) std::abs (p.out.getSample (1, i) - 0.8f * tone[(size_t) i]) });
            p.plugin->audition ({});
            p.play (9600, 1024, false);
            check (worst < 1.0e-6 && p.out.getMagnitude (9600, 1024) == 0.0f, fmt ("Grillo: escuchar una muestra de la biblioteca, y callarla (diferencia %.1e)", worst));
        }

        g->setProject (project (bell (id), pattern ({ 0, 8 })));
        g->setSelected (0);
        const auto json = g->getProject();
        const auto original = render (*t, folder, 0.0, 2.0);
        check (original.getMagnitude (0, original.getNumSamples()) > 0.05f, "Grillo: la muestra propia suena");

        const auto file = folder.getChildFile ("grillo-guardado" + juce::String (projectExtension));
        const auto samples = grillo::Library::projectSamples (file);
        samples.deleteRecursively();
        bool saved = false;
        audio.saveProjectAs (file, [&saved] (bool ok) { saved = ok; });
        const auto limit = juce::Time::getMillisecondCounter() + 5000;
        while (! saved && juce::Time::getMillisecondCounter() < limit)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);

        check (saved && samples.getChildFile (id + ".wav").existsAsFile() && samples.getChildFile (id + ".json").existsAsFile(),
               "Grillo: al guardar, las muestras van a la carpeta del proyecto");

        // Como en otro ordenador: sin esa muestra en la biblioteca
        audio.newProject();
        library.getFolder().getChildFile (id + ".wav").deleteFile();
        library.getFolder().getChildFile (id + ".json").deleteFile();
        library.releaseUnused();
        check (library.load (id, {}) == nullptr, txt ("Grillo: la muestra ya no está en la biblioteca"));
        check (audio.openProject (file), "Grillo: abrir el proyecto guardado");

        te::AudioTrack* reopened = nullptr;
        Grillo* again = nullptr;

        for (auto* tr : audio.getTracks())
            if (auto* found = dynamic_cast<Grillo*> (AudioEngine::getInstrumentOf (*tr)))
            {
                reopened = tr;
                again = found;
            }

        check (again != nullptr && again->getProject() == json && again->getSelected() == 0, "Grillo: el proyecto vuelve igual");

        if (again != nullptr)
        {
            const double d = difference (original, render (*reopened, folder, 0.0, 2.0));
            check (d == 0.0, fmt ("Grillo: suena igual al abrirlo, con la muestra del proyecto (diferencia %.1e)", d));
        }
    }

    // 11. Su vista en la fila de dispositivos, en el sitio más justo y con espacio, manejada con el ratón
    {
        audio.newProject();
        auto* track = audio.addInstrumentTrack();
        auto* g = track != nullptr ? dynamic_cast<Grillo*> (audio.setNativeInstrument (*track, Grillo::xmlTypeName)) : nullptr;
        auto view = createGrilloView (audio, *g);
        view->setVisible (true);                                // sin ventana, pero el ratón la encuentra

        for (const int height : { 300, 178 })
        {
            view->setSize (884, height);
            juce::StringArray wrong;

            for (auto* a : view->getChildren())
                for (auto* b : view->getChildren())
                    if (a->isVisible() && b->isVisible() && (! view->getLocalBounds().contains (a->getBounds()) || a->getBounds().isEmpty() || (a != b && a->getBounds().intersects (b->getBounds()))))
                        wrong.addIfNotAlreadyThere (a->getBounds().toString());

            check (wrong.isEmpty() && view->getNumChildComponents() == 4 + 16 + 16 + 8, fmt ("Grillo: su vista cabe en %d píxeles de alto  ", height) + wrong.joinIntoString (" / "));

            if (auto os = folder.getChildFile ("grillo_fila_" + juce::String (height) + ".png").createOutputStream(); os != nullptr && os->setPosition (0) && os->truncate().wasOk())
                juce::PNGImageFormat().writeImageToStream (view->createComponentSnapshot (view->getLocalBounds(), true, 2.0f), *os);
        }

        // El mismo aviso que daría el ratón; los botones, su clic
        juce::Component* target = nullptr;
        const auto event = [&] (juce::Point<float> p, juce::Point<float> from, bool right)
        {
            const auto now = juce::Time::getCurrentTime();
            return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), target->getLocalPoint (view.get(), p), right ? juce::ModifierKeys::rightButtonModifier : juce::ModifierKeys::leftButtonModifier,
                                     juce::MouseInputSource::defaultPressure, 0, 0, 0, 0, target, target, now, target->getLocalPoint (view.get(), from), now, 1, p != from);
        };
        const auto press = [&] (juce::Point<float> p, juce::Point<float> to)
        {
            target = view->getComponentAt (p);

            if (auto* b = dynamic_cast<juce::Button*> (target))
            {
                b->onClick();
            }
            else if (target != nullptr)
            {
                target->mouseDown (event (p, p, false));
                if (to != p) target->mouseDrag (event (to, p, false));
                target->mouseUp (event (to, p, false));
            }

            juce::MessageManager::getInstance()->runDispatchLoopUntil (80);
        };
        const auto click = [&] (float x, float y) { press ({ x, y }, { x, y }); };
        auto& undo = audio.getEdit().getUndoManager();
        const auto demo = g->getProject();

        click (330, 110);                                       // el pad 9
        const bool pad = g->getSelected() == 8;
        click (670, 40);                                        // el patrón 2
        const bool pattern2 = g->getPattern() == 1;
        g->setPattern (0);
        click (860, 17);                                        // la cadena
        const bool chain = g->isChainOn() != juce::JSON::parse (demo)["chainMode"].operator bool();
        undo.undo();
        check (pad && pattern2 && chain && g->getProject() == demo, txt ("Grillo: desde la fila se eligen sonido y patrón y se enciende la cadena"));

        const double cut = g->getParam ({ 8, "cut" }), volume = g->getVolumeParam (8).getCurrentNormalisedValue();
        press ({ 656, 108 }, { 656, 126 });                     // el corte, hacia abajo
        const double moved = g->getParam ({ 8, "cut" });
        undo.undo();
        const bool cutUndone = g->getParam ({ 8, "cut" }) == cut;
        press ({ 781, 145 }, { 781, 163 });                     // el volumen, que es un mando de Valley
        const double quieter = g->getVolumeParam (8).getCurrentNormalisedValue();
        undo.undo();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (80);
        check (std::abs (cut - moved - 0.1) < 1.0e-3 && cutUndone && std::abs (volume - quieter - 0.1) < 1.0e-3 && std::abs (g->getVolumeParam (8).getCurrentNormalisedValue() - volume) < 1.0e-6,
               fmt ("Grillo: los mandos de la fila mueven los suyos y se deshacen de una vez (%.3f, %.3f)", moved - cut, quieter - volume));

        click (70, 156);                                        // GRABAR
        const bool armed = g->isRecording();
        click (70, 156);
        check (armed && ! g->isRecording(), "Grillo: GRABAR en la fila");

        view.reset();
        audio.newProject();
    }

    // 12. La entrada de audio de Valley, con una tarjeta virtual a la que los bloques se los da la prueba.
    // Solo con un perfil aparte: Valley recuerda la última tarjeta, y no se toca la que tenga elegida quien la use
    if (juce::SystemStats::getEnvironmentVariable ("VALLEY_PERFIL", {}).isEmpty())
    {
        std::cout << txt ("  ..    Grillo: sin VALLEY_PERFIL no se prueba la entrada de audio") << std::endl;
    }
    else
    {
        // Entra por los canales 3 y 4: los dos primeros comparten memoria con la salida
        auto& hosted = audio.getEngine().getDeviceManager().getHostedAudioDeviceInterface();
        te::HostedAudioDeviceInterface::Parameters card;
        card.sampleRate = rate;
        card.blockSize = 256;
        card.inputChannels = 4;
        hosted.initialise (card);
        hosted.prepareToPlay (rate, 256);
        audio.newProject();
        auto* track = audio.addInstrumentTrack();
        auto* in = track != nullptr ? dynamic_cast<Grillo*> (audio.setNativeInstrument (*track, Grillo::xmlTypeName)) : nullptr;
        check (in != nullptr && in->getInputNames().size() == 4, "Grillo: ve las entradas de Valley");

        if (in != nullptr)
        {
            in->setProject (project (hat(), pattern ({})));
            in->setInput (3, 2, 2.0f);                  // los dos canales cambiados y al doble
            audio.getTransport().play (false);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);

            juce::Random noise (7);
            std::vector<float> given[2];
            Audio block (4, 256);
            juce::MidiBuffer midi;

            // Toca unos bloques con ruido en la entrada y devuelve lo más alto que sale
            const auto run = [&] (int blocks)
            {
                float peak = 0;

                for (int b = 0; b < blocks; ++b)
                {
                    block.clear();

                    for (int ch = 0; ch < 2; ++ch)
                        for (int i = 0; i < 256; ++i)
                        {
                            block.setSample (2 + ch, i, 0.2f * (noise.nextFloat() - 0.5f));
                            given[ch].push_back (block.getSample (2 + ch, i));
                        }

                    hosted.processBlock (block, midi);
                    peak = std::max ({ peak, block.getMagnitude (0, 0, 256), block.getMagnitude (1, 0, 256) });
                }

                return peak;
            };

            check (in->openInput() && in->isInputOpen(), "Grillo: abre la entrada");
            const float quiet = run (20);
            in->startSampling (false, 0.0);
            const float recording = run (60);
            in->stopSampling();
            run (4);

            std::vector<float> l, r, left, right;

            for (bool more = true; more;)
            {
                in->update();
                more = in->readSampled (left, right);
                l.insert (l.end(), left.begin(), left.end());
                r.insert (r.end(), right.begin(), right.end());
            }

            const auto same = [] (float recorded, float original) { return recorded == original * 2.0f; };
            int at = -1;

            for (size_t i = 0; ! l.empty() && at < 0 && i + l.size() <= given[0].size(); ++i)
                if (std::equal (l.begin(), l.end(), given[1].begin() + (int) i, same) && std::equal (r.begin(), r.end(), given[0].begin() + (int) i, same))
                    at = (int) i;

            check (at >= 0 && l.size() == 60 * 256, fmt ("Grillo: graba la entrada tal cual, con su ganancia (desde %d, %d muestras)", at - 20 * 256, (int) l.size()));

            in->setMonitoring (true);
            const float heard = run (20);
            in->setMonitoring (false);
            run (4);
            const float after = run (20);
            check (quiet == 0.0f && recording == 0.0f && heard > 0.05f && after == 0.0f, fmt ("Grillo: la entrada solo se oye si se pide (%.3f)", heard));

            in->closeInput();
            audio.getTransport().stop (false, true);

            // Con la automatización de Valley encendida, lo que se mueve en su ventana mientras suena se graba en la pista
            te::AutomatableParameter* touched = nullptr;
            audio.onParameterTouched = [&touched] (te::AutomatableParameter& p) { touched = &p; };
            const auto cutAt = [] (int hz) { return hat ({}, "\"cut\":" + juce::String (hz)); };
            in->setPart (Grillo::soundPart, cutAt (8000));
            in->update();
            in->setPartFromWindow (Grillo::soundPart, cutAt (7000), true);
            in->finishWindowChange();
            const bool nothing = touched == nullptr && in->findParameter ("s1.cut") == nullptr;

            audio.setAutomationMode (true);
            audio.getTransport().setPosition (te::TimePosition());
            audio.getTransport().play (false);

            // Al paso del reloj: Tracktion apunta cada cambio donde cree que va la canción
            const auto live = [&] (int blocks)
            {
                for (int i = 0; i < blocks; ++i)
                {
                    run (4);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (21);
                }
            };

            live (20);
            std::vector<te::TimePosition> times;

            for (int i = 0; i < 10; ++i)
            {
                in->setPartFromWindow (Grillo::soundPart, cutAt (6000 - i * 500), true);
                live (5);
                times.push_back (audio.getTransport().getPosition());
            }

            in->finishWindowChange();
            live (5);
            audio.getTransport().stop (false, false);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            auto* cut = in->findParameter ("s1.cut");
            const int points = cut != nullptr ? cut->getCurve().getNumPoints() : 0;
            float highest = 0, lowest = 1;

            for (int i = 0; i < points; ++i)
            {
                highest = std::max (highest, cut->getCurve().getPointValue (i));
                lowest = std::min (lowest, cut->getCurve().getPointValue (i));
            }

            const auto& info = grillo::soundParams[grillo::soundParams.indexOf ("cut")];
            double off = 0;

            // Tracktion quita los puntos que sobran: lo que cuenta es que la curva pase por donde estuvo el mando
            for (size_t i = 0; cut != nullptr && i + 1 < times.size(); ++i)
                off = std::max (off, std::abs (te::getValueAt (*cut, times[i]) - grillo::pNorm (info, 6000 - (double) i * 500)));

            check (nothing && cut != nullptr && touched == cut && points >= 3 && off < 0.05 && std::abs (highest - grillo::pNorm (info, 7000)) < 1.0e-3 && std::abs (lowest - grillo::pNorm (info, 1500)) < 1.0e-3,
                   fmt ("Grillo: lo que se mueve en su ventana se graba en la pista (%d puntos, de %.3f a %.3f, a %.3f como mucho)", points, highest, lowest, off));
            audio.setAutomationMode (false);
            audio.onParameterTouched = nullptr;
        }

        audio.newProject();
    }
}
}
