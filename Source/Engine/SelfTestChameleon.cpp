// Autopruebas de Chameleon dentro de Valley: parámetros, muestras, carpetas, guardar, exportar, deshacer y la ventana.
// El motor y el reparto se miden aparte, con sus límites: Tests/Chameleon.
#include "SelfTestArrange.h"
#include "Chameleon/Chameleon.h"
#include "ClipAudio.h"
#include "Kick/KickSamples.h"
#include "UI/Chameleon/ChameleonEditor.h"
#include "UI/Chameleon/ChameleonView.h"

namespace valley
{
namespace
{
    using namespace chameleon;
    constexpr double rate = 48000.0;
    using Audio = juce::AudioBuffer<float>;

    Audio play (Chameleon& s, std::vector<std::pair<int, juce::MidiMessage>> events, int blocks)
    {
        constexpr int block = 512;
        Audio out (2, blocks * block), b (2, block);
        for (int k = 0; k < blocks; ++k)
        {
            te::MidiMessageArray midi;
            for (auto& [at, m] : events) if (at == k) midi.addMidiMessage (m, 0.0, te::MPESourceID());
            b.clear();
            const auto start = te::TimePosition::fromSeconds (k * block / rate);
            s.applyToBuffer (te::PluginRenderContext (&b, juce::AudioChannelSet::stereo(), 0, block, &midi, 0.0, { start, start + te::TimeDuration::fromSeconds (block / rate) }, false, false, false, false));
            for (int c = 0; c < 2; ++c) out.copyFrom (c, k * block, b, c, 0, block);
        }
        return out;
    }
    std::pair<int, juce::MidiMessage> on (int k, int note, float velocity = 1.0f)       { return { k, juce::MidiMessage::noteOn (1, note, velocity) }; }
    std::pair<int, juce::MidiMessage> off (int k, int note)                             { return { k, juce::MidiMessage::noteOff (1, note) }; }
    std::pair<int, juce::MidiMessage> stop()                                            { return { 0, juce::MidiMessage::allSoundOff (1) }; }

    double pitchOf (const Audio& b, int from, int to)
    {
        std::vector<float> x (b.getReadPointer (0) + from * 512, b.getReadPointer (0) + to * 512);
        return findPitch (x, {}, rate).note();
    }
    AudioPiece tone (double note, double seconds, const juce::String& name, double level = 0.5, double sampleRate = 44100.0)
    {
        AudioPiece p;
        p.name = name;
        p.sampleRate = sampleRate;
        p.left.resize ((size_t) (seconds * sampleRate));
        const double w = juce::MathConstants<double>::twoPi * 440.0 * std::exp2 ((note - 69.0) / 12.0) / sampleRate;
        for (size_t i = 0; i < p.left.size(); ++i) { const double t = (double) i; p.left[i] = (float) (level * (0.7 * std::sin (w * t) + 0.2 * std::sin (2 * w * t + 0.4) + 0.1 * std::sin (3 * w * t + 1)) * std::min (1.0, t / 200.0)); }
        return p;
    }
    void wait (int ms)      { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
    bool waitFor (const std::function<bool()>& f, int ms)
    {
        for (const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms; juce::Time::getMillisecondCounter() < end;) { if (f()) return true; wait (10); }
        return f();
    }
    void picture (juce::Component& c, const juce::File& f, float scale = 1.0f)
    {
        f.deleteFile();
        juce::FileOutputStream out (f);
        juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds(), true, scale), out);
    }
    juce::MouseEvent mouse (juce::Component& c, juce::Point<float> at, juce::Point<float> from, int mods = juce::ModifierKeys::leftButtonModifier, int clicks = 1)
    {
        const auto now = juce::Time::getCurrentTime();
        return { juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (mods), juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation, juce::MouseInputSource::defaultRotation,
                 juce::MouseInputSource::defaultTiltX, juce::MouseInputSource::defaultTiltY, &c, &c, now, from, now, clicks, at != from };
    }
    void dragOn (juce::Component& c, juce::Point<float> from, juce::Point<float> to)
    {
        c.mouseDown (mouse (c, from, from));
        for (int i = 1; i <= 4; ++i) c.mouseDrag (mouse (c, from + (to - from) * (0.25f * (float) i), from));
        c.mouseUp (mouse (c, to, from));
    }
}

void runChameleonTests (AudioEngine& audio, const juce::File& folder, const SelfTestCheck& check)
{
    std::cout << "  ..    Chameleon" << std::endl;
    const auto say = [&] (bool ok, const juce::String& what)    { check (ok, "Chameleon: " + what); };
    const auto files = folder.getChildFile ("chameleon");
    files.deleteRecursively();
    files.createDirectory();

    const auto specs = makeSpecs();
    {
        juce::StringArray ids, names;
        for (auto& s : specs) { ids.addIfNotAlreadyThere (s.id); names.addIfNotAlreadyThere (s.name); }
        say ((int) specs.size() == numParams && ids.size() == numParams && names.size() == numParams, fmt ("%d parámetros, cada uno con su id y su nombre", (int) numParams));
        say (specs[(size_t) route (0, routeSource)].choices.size() == numSources && specs[(size_t) route (0, routeDest)].choices.size() == numDests && specs[(size_t) lfo (0, lfoShape)].choices.size() == numLfoShapes
              && specs[(size_t) filterType].choices.size() == numFilterTypes && specs[(size_t) lfo (0, lfoNote)].choices.size() == (int) std::size (noteBeats), txt ("un nombre para cada opción"));
    }

    audio.newProject();
    for (auto* each : audio.getTracks()) audio.deleteTrack (each);
    audio.setBpm (120.0);
    auto* track = audio.addInstrumentTrack();
    auto* inTrack = track != nullptr ? dynamic_cast<Chameleon*> (audio.setNativeInstrument (*track, Chameleon::xmlTypeName)) : nullptr;
    say (inTrack != nullptr, "se pone en una pista");
    if (inTrack == nullptr) return;
    // Para tocarlo a mano, uno suelto: el de la pista puede estar tocándolo la tarjeta
    te::Plugin::Ptr keep;
    const auto loose = [&] (juce::ValueTree state = {})
    {
        keep = state.isValid() ? audio.getEdit().getPluginCache().createNewPlugin (state) : audio.getEdit().getPluginCache().createNewPlugin (Chameleon::xmlTypeName, {});
        auto* c = dynamic_cast<Chameleon*> (keep.get());
        if (c != nullptr) { c->finishLoading(); c->baseClassInitialise ({ te::TimePosition(), rate, 512 }); }
        return c;
    };
    auto* s = loose();
    if (s == nullptr) { say (false, "se crea uno suelto"); return; }
    auto* um = &audio.getEdit().getUndoManager();
    say (play (*s, { on (0, 60) }, 20).getMagnitude (0, 20 * 512) == 0.0f, txt ("vacío, calla"));

    //--- Una muestra
    juce::String error;
    const auto piece = tone (64.3, 2.0, "Mi nota");
    say (s->setSample (piece, error) && waitFor ([&] { return s->getNumLoading() == 0 && s->getSample (0) != nullptr; }, 4000), "entra una muestra");
    {
        const auto& z = s->getProgram().zones.front();
        const auto a = play (*s, { stop(), on (1, 60) }, 60), b = play (*s, { stop(), on (1, 72) }, 40);
        say (z.root == 64 && std::abs (z.tune + 30.0f) < 2.0f && std::abs (pitchOf (a, 10, 50) - 60.0) < 0.03 && std::abs (pitchOf (b, 10, 35) - 72.0) < 0.03,
             fmt ("se afina sola: grabada en 64,3, tocando Do suena %.2f y una octava más arriba, %.2f", pitchOf (a, 10, 50), pitchOf (b, 10, 35)));
        say (s->getSampleIds().size() == 1 && ! s->hasExternal(), "y va con el proyecto");
        um->undo();
        const bool gone = s->getProgram().isEmpty();
        um->redo();
        waitFor ([&] { return s->getNumLoading() == 0; }, 4000);
        say (gone && s->getSample (0) != nullptr, "un solo paso de deshacer");
        AudioPiece silent = piece;
        std::fill (silent.left.begin(), silent.left.end(), 0.0f);
        say (! s->setSample (silent, error) && error.isNotEmpty() && s->getProgram().name == "Mi nota", "un silencio no entra, y se dice");
    }

    //--- Guardar y volver a abrir
    {
        auto p = s->getProgram();
        auto& z = p.zones.front();
        z.loop = Loop::forward; z.loopStart = 20000; z.loopEnd = 60000; z.crossfade = 3000; z.gain = -2.5f; z.reverse = false; z.start = 100;
        s->setProgram (p, "prueba");
        say (Program::read (p.text()) == p, "lo que se guarda se vuelve a leer igual");
        Program odd;
        for (auto* t : { "", "{", "{\"format\":\"chameleon\"}", "{\"format\":\"chameleon\",\"samples\":[{}],\"zones\":[{\"s\":9},{\"s\":0,\"lk\":999,\"t\":\"x\",\"a\":-5}]}", "[1,2]" }) odd = Program::read (t);
        say (odd.isEmpty(), "un texto roto no pasa nada");

        for (auto* c : { s, inTrack }) { c->getParam (cutoff).setParameter (900.0f, juce::sendNotificationSync); c->getParam (filterOn).setParameter (1.0f, juce::sendNotificationSync); }
        inTrack->setProgram (p, "prueba");
        const auto project = folder.getChildFile (juce::String ("chameleon") + projectExtension);
        bool saved = false;
        audio.saveProjectAs (project, [&saved] (bool ok) { saved = ok; });
        wait (200);
        const bool beside = kick::SampleStore::projectSamples (project).getNumberOfChildFiles (juce::File::findFiles) == 1;
        play (*s, { stop() }, 20);                              // que los mandos acaben de llegar
        const auto before = play (*s, { stop(), on (1, 60) }, 60);
        s->baseClassDeinitialise();
        keep = nullptr;
        s = inTrack = nullptr;
        const bool opened = audio.openProject (project);
        for (auto* t : audio.getTracks()) if (auto* c = dynamic_cast<Chameleon*> (AudioEngine::getInstrumentOf (*t))) { inTrack = c; track = t; }
        say (saved && beside && opened && inTrack != nullptr && inTrack->getProgram() == p && std::abs (inTrack->getParam (cutoff).getCurrentValue() - 900.0f) < 0.5f, "un proyecto guardado vuelve igual, con su muestra al lado");
        if (inTrack == nullptr) return;
        um = &audio.getEdit().getUndoManager();
        s = loose (inTrack->state.createCopy());
        waitFor ([&] { return s->getNumLoading() == 0; }, 4000);
        const auto after = play (*s, { stop(), on (1, 60) }, 60);
        float worst = 0;
        for (int i = 512; i < after.getNumSamples(); ++i) worst = juce::jmax (worst, std::abs (after.getSample (0, i) - before.getSample (0, i)));
        say (worst < 1.0e-5f && after.getMagnitude (0, after.getNumSamples()) > 0.01f, fmt ("y suena igual (%.7f)", worst));
        s->getParam (filterOn).setParameter (0.0f, juce::sendNotificationSync);
        s->getParam (cutoff).setParameter (20000.0f, juce::sendNotificationSync);
    }

    //--- Exportar nada más abrir: espera a las muestras
    {
        juce::MidiMessageSequence notes;
        auto clip = track->insertMIDIClip ("c", { te::TimePosition(), te::TimePosition::fromSeconds (2.0) }, nullptr);
        if (clip != nullptr) clip->getSequence().addNote (60, te::BeatPosition(), te::BeatDuration::fromBeats (2.0), 127, 0, nullptr);
        juce::WavAudioFormat wav;
        te::Renderer::Parameters p (track->edit);
        p.destFile = files.getChildFile ("render.wav");
        p.audioFormat = &wav;
        p.bitDepth = 24; p.sampleRateForAudio = rate; p.blockSizeForAudio = 512;
        p.time = { te::TimePosition(), te::TimePosition::fromSeconds (1.0) };
        p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { track });
        p.usePlugins = true; p.useMasterPlugins = false; p.canRenderInMono = false; p.checkNodesForAudio = false;
        inTrack->cancelPreview();
        te::Renderer::renderToFile ("chameleon", p);
        AudioPiece heard;
        clipaudio::readFile (p.destFile, heard);
        float early = 0;
        for (size_t i = 500; i < 5000 && i < heard.left.size(); ++i) early = juce::jmax (early, std::abs (heard.left[i]));
        say (early > 0.05f, fmt ("exportar suena desde el principio (%.2f)", early));
        if (clip != nullptr) clip->removeFromParent();
    }

    //--- Una carpeta: 5 notas × 2 fuerzas × 2 tomas, con el nombre una octava más abajo de lo que suena, y una articulación más
    const auto library = files.getChildFile ("Cuerda");
    {
        library.getChildFile ("sus").createDirectory();
        library.getChildFile ("stac").createDirectory();
        static constexpr const char* names[] { "C2", "G2", "C3", "G3", "C4" };
        static constexpr int notes[] { 48, 55, 60, 67, 72 };
        for (int n = 0; n < 5; ++n)
            for (int v = 1; v <= 2; ++v)
                for (int r = 1; r <= 2; ++r)
                {
                    const auto t = tone (notes[n], 3.2, {}, 0.2 * v + 0.01 * r);
                    clipaudio::writeWav (library.getChildFile ("sus").getChildFile (juce::String ("Str_") + names[n] + "_v" + juce::String (v) + "_rr" + juce::String (r) + ".wav"), t.left, {}, t.sampleRate);
                }
        for (int n = 0; n < 5; ++n) { const auto t = tone (notes[n], 0.3, {}); clipaudio::writeWav (library.getChildFile ("stac").getChildFile (juce::String ("Str_") + names[n] + "_v1_rr1.wav"), t.left, {}, t.sampleRate); }
        library.getChildFile ("leeme.txt").replaceWithText ("nada");
        library.getChildFile ("roto.wav").replaceWithText ("esto no es audio");

        Chameleon::ImportResult r;
        bool done = false;
        s->import ({ library }, 0, [&] (Chameleon::ImportResult x) { r = x; done = true; });
        const bool came = waitFor ([&] { return done; }, 15000);
        say (came && r.error.isEmpty() && r.pitched && r.program.zones.size() == 20 && r.layers == 2 && r.takes == 2 && r.stems.size() == 3 && r.stems[0].contains ("sus"),
             fmt ("una carpeta se reparte: %d zonas, %d capas, %d tomas, %d articulaciones", (int) r.program.zones.size(), r.layers, r.takes, r.stems.size()));
        s->apply (r);
        waitFor ([&] { return s->getNumLoading() == 0; }, 8000);
        bool right = true;
        for (int n : { 48, 52, 57, 60, 66, 72, 76 }) right = right && std::abs (pitchOf (play (*s, { stop(), on (1, n) }, 60), 10, 50) - n) < 0.05;
        const auto level = [&] (float v) { return play (*s, { stop(), on (1, 60, v) }, 30).getMagnitude (0, 5120, 9000); };
        say (right && level (1.0f) > level (0.3f) * 1.5f, "y cada tecla da su nota, aunque los nombres digan una octava menos");
        const float one = level (1.0f), two = level (1.0f), three = level (1.0f);
        say (std::abs (one - three) < 1.0e-4f && std::abs (one - two) > 0.003f, fmt ("las tomas se alternan (%.3f, %.3f, %.3f)", one, two, three));
        say (s->getSampleIds().size() == 20 && ! s->hasExternal(), "lo corto se mete en el proyecto");

        // Una librería larga se queda en su sitio
        auto far = r;
        far.program.name = "Lejos";
        s->setProgram (far.program, "prueba");
        waitFor ([&] { return s->getNumLoading() == 0; }, 8000);
        say (s->hasExternal() && s->getSampleIds().isEmpty() && s->getNumMissing() == 0 && std::abs (pitchOf (play (*s, { stop(), on (1, 60) }, 60), 10, 50) - 60) < 0.05, "y una larga se lee desde su carpeta");
        const auto moved = files.getChildFile ("Otro sitio");
        library.getChildFile ("sus").moveFileTo (moved);
        s->clearProgram();
        s->setProgram (far.program, "prueba");
        waitFor ([&] { return s->getNumLoading() == 0; }, 8000);
        const int lost = s->getNumMissing(), found = s->locate (files);
        waitFor ([&] { return s->getNumLoading() == 0; }, 8000);
        say (lost == 20 && found == 20 && s->getNumMissing() == 0, fmt ("si se mueve la carpeta, se dice (%d) y se vuelven a encontrar (%d)", lost, found));
        s->embed();
        waitFor ([&] { return s->getNumLoading() == 0; }, 8000);
        say (! s->hasExternal() && s->getSampleIds().size() == 20, "y se pueden copiar dentro del proyecto");
        done = false;
        s->import ({ files.getChildFile ("no existe") }, 0, [&] (Chameleon::ImportResult x) { r = x; done = true; });
        waitFor ([&] { return done; }, 5000);
        say (done && r.error.isNotEmpty(), "una carpeta sin audio se dice: " + r.error);
    }

    //--- Cambiar de instrumento sin parar mientras suena
    {
        const auto full = s->getProgram();
        juce::Random rnd (4);
        for (int i = 0; i < 60; ++i)
        {
            play (*s, { on (0, 40 + rnd.nextInt (40)), on (1, 40 + rnd.nextInt (40)) }, 3);
            if (i % 3 == 0) s->setSample (tone (50 + i % 20, 0.2 + 0.01 * i, "t" + juce::String (i)), error);
            else if (i % 3 == 1) s->setProgram (full, "prueba");
            else { auto p = full; p.zones.resize ((size_t) (1 + rnd.nextInt (19))); p.samples.resize (20); s->preview (p); }
            wait (3);
        }
        s->setProgram (full, "prueba");
        waitFor ([&] { return s->getNumLoading() == 0; }, 8000);
        play (*s, { stop() }, 20);
        waitFor ([&] { return false; }, 1600);
        int held = 0;
        for (int i = 0; i < 20; ++i) if (auto x = s->getSample (i)) held += x->inUse.load();
        say (held == 0 && std::abs (pitchOf (play (*s, { on (0, 60) }, 60), 10, 50) - 60) < 0.05, "cambiar de instrumento 60 veces mientras suena no deja nada colgado");
        play (*s, { stop() }, 20);
    }

    //--- La ventana
    {
        ui::Canvas canvas (audio, *s);
        canvas.setVisible (true);
        const auto frames = [&] (int n) { for (int i = 0; i < n; ++i) { play (*s, {}, 2); canvas.tick(); } };
        frames (3);
        std::set<int> reached;
        std::function<void (juce::Component&)> walk = [&] (juce::Component& c) { for (auto* child : c.getChildren()) { if (auto* d = dynamic_cast<faces::Dial*> (child)) reached.insert (d->link.index); walk (*child); } };
        walk (canvas);
        int choices = 0;
        for (auto& spec : specs) choices += spec.unit == fx::Unit::choice || spec.unit == fx::Unit::toggle;
        say ((int) reached.size() + choices == numParams, fmt ("la ventana llega a todos los mandos (%d y %d de elegir)", (int) reached.size(), choices));

        play (*s, { on (0, 60, 0.9f), on (0, 67, 0.7f) }, 12);
        canvas.tick();
        picture (canvas, folder.getChildFile ("chameleon_instrumento.png"));

        s->getParam (filterOn).setParameter (1.0f, juce::sendNotificationSync);
        s->getParam (cutoff).setParameter (2500.0f, juce::sendNotificationSync);
        s->getParam (resonance).setParameter (45.0f, juce::sendNotificationSync);
        s->getParam (ampA).setParameter (80.0f, juce::sendNotificationSync);
        s->getParam (ampS).setParameter (60.0f, juce::sendNotificationSync);

        // Arrastrar una zona: un paso de deshacer, y se oye mientras tanto
        auto& map = canvas.getMap();
        canvas.getShared().choose (0);
        const auto was = s->getProgram();
        const auto b = map.boundsOf (was.zones[0]);
        dragOn (map, b.getCentre(), b.getCentre().translated (map.grid().getWidth() / 128.0f * 5.0f, 0));
        const auto now = s->getProgram().zones[0];
        um->undo();
        say (now.lowKey == was.zones[0].lowKey + 5 && now.root == was.zones[0].root + 5 && s->getProgram() == was, "mover una zona cinco teclas, y deshacerlo de una vez");
        dragOn (map, { b.getRight() - 1.0f, b.getCentreY() }, { b.getRight() - 1.0f - map.grid().getWidth() / 128.0f * 3.0f, b.getCentreY() });
        say (s->getProgram().zones[0].highKey == was.zones[0].highKey - 3 && s->getProgram().zones[0].root == was.zones[0].root, "o estirarla por el borde");
        um->undo();
        canvas.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
        const int left = (int) s->getProgram().zones.size();
        um->undo();
        say (left == 19 && s->getProgram().zones.size() == 20, "Suprimir quita la zona elegida");

        picture (canvas, folder.getChildFile ("chameleon_instrumento.png"));
        s->getParam (filterOn).setParameter (0.0f, juce::sendNotificationSync);
        s->getParam (ampA).setParameter (0.0f, juce::sendNotificationSync);

        // La vista rápida
        play (*s, { stop() }, 4);
        s->setSample (piece, error);
        waitFor ([&] { return s->getNumLoading() == 0; }, 4000);
        frames (3);
        auto& wave = canvas.getWave();
        const float y = (float) wave.getHeight() * 0.5f;
        dragOn (wave, { wave.xOf (0), y }, { wave.xOf (22050), y });
        const int start_ = s->getProgram().zones[0].start;
        say (std::abs (start_ - 22050) < 400, fmt ("arrastrar el principio en la onda (%d)", start_));
        canvas.getShared().editZones ([] (Zone& z) { z.loop = Loop::forward; z.loopStart = 40000; z.loopEnd = 70000; z.crossfade = 6000; }, "prueba");
        frames (2);
        dragOn (wave, { wave.xOf (70000), 20.0f }, { wave.xOf (60000), 20.0f });
        say (std::abs (s->getProgram().zones[0].loopEnd - 60000) < 400, "y el final del bucle");
        play (*s, { on (0, 64) }, 60);
        canvas.tick();
        picture (canvas, folder.getChildFile ("chameleon_rapida.png"));
        play (*s, { stop() }, 4);

        // Cortes: 8 golpes
        AudioPiece beat;
        beat.name = "Break 120";
        beat.sampleRate = rate;
        beat.left.assign (96000, 0.0f);
        juce::Random rnd (9);
        for (int h = 0; h < 8; ++h)
            for (int i = 0; i < 9000; ++i)
                beat.left[(size_t) (h * 12000 + 30 + i)] = (float) ((h % 2 == 0 ? 0.8 * std::sin (0.012 * i + 9 * (1 - std::exp (-i / 700.0))) : 0.6 * (rnd.nextDouble() * 2 - 1)) * std::exp (-i / 1700.0));
        s->setSample (beat, error);
        waitFor ([&] { return s->getNumLoading() == 0; }, 4000);
        canvas.getShared().edit ([&] (Program& p) { p.play = Program::Play::slice; p.slices = s->findSlices (0, 0.5f); }, "prueba");
        frames (3);
        const auto third = play (*s, { stop(), on (1, Program::firstSlice + 3) }, 30);
        double sum = 0;
        for (int i = 600; i < 2600; ++i) sum += std::abs (third.getSample (0, i) - third.getSample (0, i - 1));
        say (s->getProgram().slices.size() == 8 && sum / 2000 > 0.05, fmt ("un ritmo se corta por sus golpes (%d) y cada uno va a su tecla", (int) s->getProgram().slices.size()));
        play (*s, { on (0, Program::firstSlice + 2) }, 8);
        canvas.tick();
        picture (canvas, folder.getChildFile ("chameleon_cortes.png"));
        canvas.showQuick (false);
        say (! s->getProgram().quick && s->getProgram().zones.size() == 8 && s->getProgram().zones[3].lowKey == Program::firstSlice + 3, "y los cortes pasan a zonas");
        um->undo();
        say (s->getProgram().quick && s->getProgram().slices.size() == 8, "y vuelven");

        // Soltar una carpeta y un archivo en la ventana
        play (*s, { stop() }, 4);
        canvas.filesDropped ({ files.getChildFile ("Otro sitio").getFullPathName() }, 300, 200);
        say (waitFor ([&] { return ! s->isImporting() && s->getNumLoading() == 0 && s->getProgram().zones.size() == 20; }, 15000), "soltar una carpeta en la ventana");
        canvas.tick();
        const int before = (int) s->getProgram().zones.size();
        const auto spot = canvas.getMap().getPosition() + juce::Point<int> (juce::roundToInt (canvas.getMap().getWidth() * 100.5f / 128.0f), 60);
        canvas.filesDropped ({ library.getChildFile ("stac").getChildFile ("Str_C4_v1_rr1.wav").getFullPathName() }, spot.x, spot.y);
        say ((int) s->getProgram().zones.size() == before + 1 && s->getProgram().zones.back().lowKey == 100 && s->getProgram().zones.back().root == 100, txt ("soltar un archivo en una tecla añade una zona ahí"));
        waitFor ([&] { return s->getNumLoading() == 0; }, 4000);
        frames (2);
        const double t = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < 5; ++i) canvas.createComponentSnapshot (canvas.getLocalBounds(), true, 1.0f);
        std::cout << "  ..    Chameleon, la ventana entera: " << (juce::Time::getMillisecondCounterHiRes() - t) / 5 << " ms por dibujo" << std::endl;
        picture (canvas, folder.getChildFile ("chameleon_200.png"), 2.0f);

        auto rack = ui::createRackView (audio, *s);
        rack->setSize (760, 196);
        picture (*rack, folder.getChildFile ("chameleon_fila.png"));
    }

    //--- Una librería de verdad, si se dice dónde está
    if (const juce::File real (juce::SystemStats::getEnvironmentVariable ("VALLEY_CHAMELEON_LIBRERIA", {})); real.isDirectory())
    {
        ui::Canvas canvas (audio, *s);
        canvas.setVisible (true);
        const double t = juce::Time::getMillisecondCounterHiRes();
        canvas.import ({ real });
        const bool done = waitFor ([&] { return ! s->isImporting(); }, 60000);
        const double mapped = juce::Time::getMillisecondCounterHiRes();
        waitFor ([&] { return s->getNumLoading() == 0; }, 60000);
        say (done && s->getNumMissing() == 0 && ! s->getProgram().zones.empty(), fmt ("%s: %d zonas, repartida en %.1f s y cargada en %.1f más, %.0f MB", real.getFileName().toRawUTF8(), (int) s->getProgram().zones.size(), (mapped - t) * 0.001, (juce::Time::getMillisecondCounterHiRes() - mapped) * 0.001, s->getMegabytes()));
        play (*s, { on (0, 60, 0.8f), on (0, 64, 0.6f), on (0, 67, 0.7f) }, 40);
        canvas.getShared().choose ((int) s->getProgram().zones.size() / 2);
        canvas.tick();
        picture (canvas, folder.getChildFile ("chameleon_libreria.png"));
    }

    s->baseClassDeinitialise();
    keep = nullptr;
    audio.newProject();
}
}
