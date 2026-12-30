// Autopruebas de Chameleon dentro de Valley: parámetros, muestras, carpetas, guardar, exportar, deshacer y la ventana.
// El motor y el reparto se miden aparte, con sus límites: Tests/Chameleon.
#include "SelfTestArrange.h"
#include "Chameleon/Chameleon.h"
#include "Chameleon/ChameleonLibrary.h"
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
    /** Un servidor web de andar por casa: da los archivos de una carpeta. Lo que lleve «falla» en el nombre, la primera vez no. */
    struct Server final  : public juce::Thread
    {
        explicit Server (juce::File f)  : juce::Thread ("Servidor de prueba"), folder (std::move (f))   { ready = listener.createListener (0, "127.0.0.1"); startThread(); }
        ~Server() override                              { signalThreadShouldExit(); listener.close(); stopThread (4000); }
        juce::String address() const                    { return "http://127.0.0.1:" + juce::String (listener.getBoundPort()) + "/"; }
        void run() override
        {
            while (! threadShouldExit())
            {
                std::unique_ptr<juce::StreamingSocket> s (listener.waitForNextConnection());
                if (s == nullptr) return;
                juce::String request;
                char c;
                while (! request.endsWith ("\r\n\r\n") && request.length() < 4000 && s->read (&c, 1, true) == 1) request << juce::String::charToString ((juce::juce_wchar) (unsigned char) c);
                const auto path = juce::URL::removeEscapeChars (request.fromFirstOccurrenceOf ("GET /", false, false).upToFirstOccurrenceOf (" HTTP", false, false));
                ++requests;
                juce::MemoryBlock data;
                const auto file = folder.getChildFile (path);
                const bool good = file.existsAsFile() && ! (path.contains ("falla") && failed++ == 0) && file.loadFileAsData (data);
                const auto head = juce::String (good ? "HTTP/1.1 200 OK" : "HTTP/1.1 503 No") + "\r\nContent-Length: " + juce::String (data.getSize()) + "\r\nConnection: close\r\n\r\n";
                s->write (head.toRawUTF8(), (int) head.getNumBytesAsUTF8());
                if (data.getSize() > 0) s->write (data.getData(), (int) data.getSize());
            }
        }
        juce::File folder;
        juce::StreamingSocket listener;
        bool ready = false;
        std::atomic<int> requests { 0 }, failed { 0 };
    };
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

    //--- Un SFZ, con sus cambios de articulación, y el bucle que trae el archivo
    const auto shelf = files.getChildFile ("Estante");
    {
        const auto wavs = shelf.getChildFile ("Muestras #1");
        wavs.createDirectory();
        for (auto [name, note] : { std::pair { "Largo Do", 60 }, { "Corto Do (falla)", 60 }, { "Largo Sol", 67 } }) { const auto t = tone (note, 1.0, {}, note == 60 ? 0.4 : 0.3); clipaudio::writeWav (wavs.getChildFile (juce::String (name) + ".wav"), t.left, {}, t.sampleRate); }
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> out (wavs.getChildFile ("Con bucle.wav").createOutputStream());
            const auto t = tone (72, 0.5, {});
            const std::unordered_map<juce::String, juce::String> loop { { "NumSampleLoops", "1" }, { "Loop0Start", "4000" }, { "Loop0End", "15999" }, { "Loop0Type", "0" } };
            if (auto writer = wav.createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (44100).withNumChannels (1).withBitsPerSample (16).withMetadataValues (loop)))
            {
                const float* const data[] { t.left.data() };
                writer->writeFromFloatArrays (data, 1, (int) t.left.size());
            }
        }
        shelf.getChildFile ("Mapa.txt").replaceWithText ("<region> sample=Largo Sol.wav lokey=64 hikey=71 pitch_keycenter=67\n<region> sample=Con bucle.wav key=72\n");
        shelf.getChildFile ("Prueba.sfz").replaceWithText (txt ("// Una prueba\n<control> default_path=Muestras #1\\\n<global> sw_lokey=24 sw_hikey=25 sw_default=24 cutoff=500\n<group> sw_last=24 sw_label=Largo\n<region> sample=Largo Do.wav lokey=48 hikey=63 pitch_keycenter=60\n#include \"Mapa.txt\"\n"
                                                                 "<group> sw_last=25 sw_label=Corto\n<region> sample=Corto Do (falla).wav lokey=48 hikey=71 pitch_keycenter=60 ampeg_release=0.01 volume=-6\n"));
        Chameleon::ImportResult r;
        bool done = false;
        s->open (shelf.getChildFile ("Prueba.sfz"), [&] (Chameleon::ImportResult x) { r = x; done = true; });
        waitFor ([&] { return done; }, 8000);
        say (r.error.isEmpty() && r.program.zones.size() == 4 && r.unreadable == 0 && r.program.switchNames.size() == 2 && r.note.contains ("cutoff"), txt ("un SFZ se abre, y dice lo que no hace: ") + r.note + r.error);
        s->getParam (ampS).setParameter (10.0f, juce::sendNotificationSync);
        const auto was = s->getProgram();
        s->apply (r);
        const bool clean = s->getParam (ampS).getCurrentValue() == 100.0f;
        um->undo();
        say (clean && s->getProgram() == was && std::abs (s->getParam (ampS).getCurrentValue() - 10.0f) < 0.01f, "un instrumento ya hecho entra con los mandos de serie, y se deshace de una vez");
        um->redo();
        waitFor ([&] { return s->getNumLoading() == 0; }, 8000);
        const auto sound = [&] (int note) { return play (*s, { stop(), on (1, note) }, 50); };
        const auto a = sound (62);
        play (*s, { on (0, 25), off (1, 25) }, 4);
        const auto b = sound (62);
        play (*s, { on (0, 24), off (1, 24) }, 4);
        say (std::abs (pitchOf (a, 10, 50) - 62) < 0.05 && std::abs (pitchOf (b, 10, 50) - 62) < 0.05 && std::abs (a.getMagnitude (0, 9000, 8000) / b.getMagnitude (0, 9000, 8000) - 1.995f) < 0.06f && std::abs (pitchOf (sound (69), 10, 50) - 69) < 0.05, txt ("cada tecla y cada articulación, lo suyo"));
        const auto looped = play (*s, { stop(), on (1, 72) }, 150);
        const auto& z = s->getProgram().zones[2];
        say (z.loop == Loop::forward && z.loopStart == 4000 && z.loopEnd == 16000 && looped.getMagnitude (0, 140 * 512, 5000) > 0.2f, "y el bucle que trae el WAV");
        say (Program::read (s->getProgram().text()) == s->getProgram(), "y se guarda entero");

        // Guardar y abrir un instrumento
        s->getParam (cutoff).setParameter (1234.0f, juce::sendNotificationSync);
        const auto before = s->getProgram();
        const auto file = files.getChildFile ("Mis cosas").getChildFile (juce::String ("Prueba guardada") + Chameleon::extension);
        const bool saved = s->save (file, error);
        s->clearProgram();
        s->getParam (cutoff).setParameter (20000.0f, juce::sendNotificationSync);
        const bool loaded = s->load (file, error);
        waitFor ([&] { return s->getNumLoading() == 0; }, 8000);
        auto now = s->getProgram();
        now.name = before.name;
        now.samples = before.samples;
        now.folder = before.folder;
        say (saved && loaded && now == before && s->getNumMissing() == 0 && std::abs (s->getParam (cutoff).getCurrentValue() - 1234.0f) < 1.0f && file.getParentDirectory().getChildFile ("Prueba guardada Samples").getNumberOfChildFiles (juce::File::findFiles) == 4, "un instrumento guardado vuelve igual, con sus muestras al lado" + error);
        um->undo();
        say (s->getProgram().isEmpty() && s->getParam (cutoff).getCurrentValue() > 19000.0f, "y cargarlo se deshace de una vez, mandos incluidos");
        say (! s->load (shelf.getChildFile ("Mapa.txt"), error) && error.isNotEmpty(), "otro archivo no entra: " + error);
        s->getParam (cutoff).setParameter (20000.0f, juce::sendNotificationSync);

        // Dos articulaciones en una carpeta, a la vez
        done = false;
        library.getChildFile ("sus").createDirectory();
        for (auto& f : files.getChildFile ("Otro sitio").findChildFiles (juce::File::findFiles, false, "*.wav")) f.copyFileTo (library.getChildFile ("sus").getChildFile (f.getFileName()));
        library.getChildFile ("roto.wav").deleteFile();
        s->import ({ library }, Chameleon::allArticulations, [&] (Chameleon::ImportResult x) { r = x; done = true; });
        waitFor ([&] { return done; }, 15000);
        s->apply (r);
        waitFor ([&] { return s->getNumLoading() == 0; }, 8000);
        const int first = r.program.switches.low;
        const auto held = sound (60);
        play (*s, { on (0, first + 1), off (1, first + 1) }, 4);
        const auto brief = sound (60);
        say (r.canSwitch && r.program.switchNames.size() == 2 && r.program.zones.size() == 25 && first >= 0 && held.getMagnitude (0, 40 * 512, 5000) > 0.05f && brief.getMagnitude (0, 5120, 3000) > 0.05f && brief.getMagnitude (0, 40 * 512, 5000) < 1.0e-4f,
             fmt ("una carpeta con dos articulaciones, con teclas para cambiar (desde %s)", fx::noteName (first).toRawUTF8()));
    }

    //--- La biblioteca: bajar uno, con un fallo por el camino
    {
        const auto& all = Library::catalogue();
        std::set<juce::String> paths;
        bool fine = true;
        for (auto& i : all) { fine = fine && i.files > 0 && i.name.isNotEmpty() && i.base.startsWith ("https://raw.githubusercontent.com/") && i.path.endsWith (".sfz") && i.local.isAChildOf (Chameleon::libraryFolder()); paths.insert (i.set + "/" + i.path); }
        int maps = 0, fonts = 0;
        for (auto& i : all) { maps += i.map.isNotEmpty(); fonts += i.font.isNotEmpty(); fine = fine && i.by.isNotEmpty() && i.license.isNotEmpty() && i.group != "Other" && (i.font.isEmpty() || i.font.endsWith (".sf2")); }
        say (fine && maps > 25 && fonts > 8 && all.size() > 340 && paths.size() == all.size() && Library::groups().size() >= 8, fmt ("el catálogo trae %d instrumentos", (int) all.size()));

        Server server (shelf);
        LibraryItem item;
        item.name = "Prueba";
        item.set = "Autoprueba";
        item.path = "Prueba.sfz";
        item.base = server.address();
        item.files = 4;
        item.local = Chameleon::libraryFolder().getChildFile (item.set).getChildFile (item.path);
        const auto here = Chameleon::libraryFolder().getChildFile (item.set);
        here.deleteRecursively();
        Library library_;
        auto d = library_.start (item);
        const bool came = waitFor ([&] { return d->state.load() > Library::Download::running; }, 20000);
        bool same = true;
        for (auto* n : { "Prueba.sfz", "Mapa.txt", "Muestras #1/Largo Do.wav", "Muestras #1/Corto Do (falla).wav", "Muestras #1/Largo Sol.wav", "Muestras #1/Con bucle.wav" }) same = same && here.getChildFile (n).hasIdenticalContentTo (shelf.getChildFile (n));
        say (server.ready && came && d->state.load() == Library::Download::done && same && server.failed.load() > 1, fmt ("se baja entero, y si algo falla se vuelve a pedir (%d de %d)  ", d->finished.load(), d->total.load()) + d->error);
        const int asked = server.requests.load();
        here.getChildFile ("Muestras #1/Largo Sol.wav").deleteFile();
        here.getChildFile ("Prueba.sfz").deleteFile();
        d = library_.start (item);
        waitFor ([&] { return d->state.load() > Library::Download::running; }, 20000);
        say (d->state.load() == Library::Download::done && server.requests.load() - asked == 3, fmt ("lo que ya está no se vuelve a bajar (%d peticiones)", server.requests.load() - asked));
        item.path = "../../fuera.sfz";
        d = library_.start (item);
        waitFor ([&] { return d->state.load() > Library::Download::running; }, 20000);
        say (d->state.load() == Library::Download::failed, "y nada se sale de su carpeta");
        item.path = "No existe.sfz";
        d = library_.start (item);
        waitFor ([&] { return d->state.load() > Library::Download::running; }, 20000);
        say (d->state.load() == Library::Download::failed && d->error.isNotEmpty(), txt ("si no hay conexión, se dice: ") + d->error);

        const auto earlier = s->getProgram();
        bool done = false;
        Chameleon::ImportResult r;
        // Con el mapa en el catálogo: solo se bajan las muestras
        const int before = server.requests.load();
        item.path = "Muestras #1/Hecho aquí.sfz";
        item.map = "<region> sample=Con bucle.wav key=60\n<region> sample=Largo Do.wav key=61\n";
        item.local = here.getChildFile (item.path);
        here.deleteRecursively();
        d = library_.start (item);
        waitFor ([&] { return d->state.load() > Library::Download::running; }, 20000);
        say (d->state.load() == Library::Download::done && server.requests.load() - before == 2 && item.local.loadFileAsString() == item.map && s->importSource (item.local) && s->getProgram().zones.size() == 2, txt ("con el mapa en el catálogo, se bajan sus muestras y se abre  ") + d->error);

        // Un SoundFont: el de la biblioteca y uno del usuario
        const auto font = shelf.getChildFile ("Prueba.sf2");
        {
            juce::MemoryOutputStream pcm, shdr, whole;
            for (int i = 0; i < 48000; ++i) pcm.writeShort ((short) (12000 * std::sin (juce::MathConstants<double>::twoPi * 440.0 * i / 48000)));
            const auto name = [] (juce::OutputStream& o, const char* n) { char t[20] {}; std::strncpy (t, n, 19); o.write (t, 20); };
            const auto shorts = [] (juce::OutputStream& o, std::initializer_list<int> v) { for (int x : v) o.writeShort ((short) x); };
            const auto chunk = [] (juce::OutputStream& o, const char* id, const juce::MemoryOutputStream& body) { o.write (id, 4); o.writeInt ((int) body.getDataSize()); o.write (body.getData(), body.getDataSize()); };
            name (shdr, "La");
            for (int x : { 0, 48000, 0, 48000, 48000 }) shdr.writeInt (x);
            shdr.writeByte (69); shdr.writeByte (0); shorts (shdr, { 0, 1 });
            shdr.write (juce::MemoryBlock (46, true).getData(), 46);
            juce::MemoryOutputStream phdr, pbag, pgen, inst, ibag, igen, sdta, pdta;
            for (int i = 0; i < 3; ++i) { name (phdr, i == 0 ? "Uno" : i == 1 ? "Dos" : "EOP"); shorts (phdr, { i, 0, i, 0, 0, 0, 0, 0, 0 }); shorts (pbag, { i, 0 }); }
            shorts (pgen, { 41, 0, 41, 1, 0, 0 });
            for (int i = 0; i < 3; ++i) { name (inst, "I"); shorts (inst, { i }); shorts (ibag, { i, 0 }); }
            shorts (igen, { 53, 0, 53, 0, 0, 0 });
            sdta.write ("sdta", 4); chunk (sdta, "smpl", pcm);
            pdta.write ("pdta", 4);
            for (auto [id, body] : { std::pair { "phdr", &phdr }, { "pbag", &pbag }, { "pgen", &pgen }, { "inst", &inst }, { "ibag", &ibag }, { "igen", &igen }, { "shdr", &shdr } }) chunk (pdta, id, *body);
            whole.write ("sfbk", 4); chunk (whole, "LIST", sdta); chunk (whole, "LIST", pdta);
            juce::FileOutputStream out (font);
            chunk (out, "RIFF", whole);
        }
        item.path = "Fuente.sfz";
        item.map = {};
        item.font = "Prueba.sf2";
        item.local = here.getChildFile (item.path);
        d = library_.start (item);
        waitFor ([&] { return d->state.load() > Library::Download::running; }, 20000);
        const bool opened = d->state.load() == Library::Download::done && s->importSource (item.local);
        say (opened && here.findChildFiles (juce::File::findFiles, false).size() == 1 && std::abs (pitchOf (play (*s, { on (0, 69) }, 60), 10, 50) - 69) < 0.05, "un SoundFont de la biblioteca se baja, se saca y suena  " + d->error);
        play (*s, { stop() }, 20);
        done = false;
        s->import ({ font }, 1, [&] (Chameleon::ImportResult x) { r = x; done = true; });
        waitFor ([&] { return done; }, 15000);
        const auto unpacked = Chameleon::libraryFolder().getChildFile ("SoundFonts").getChildFile ("Prueba");
        const auto when = unpacked.getChildFile ("Dos.sfz").getLastModificationTime();
        done = false;
        auto first_ = r;
        s->import ({ font }, 0, [&] (Chameleon::ImportResult x) { r = x; done = true; });
        waitFor ([&] { return done; }, 15000);
        say (first_.stems.size() == 2 && first_.program.name == "Dos" && r.program.name == "Uno" && r.program.zones.size() == 1 && when == unpacked.getChildFile ("Dos.sfz").getLastModificationTime(), "y uno que se abre a mano: se elige el instrumento, y no se saca dos veces  " + r.error);
        unpacked.deleteRecursively();
        font.deleteFile();
        here.deleteRecursively();
        s->setProgram (earlier, "prueba");
        waitFor ([&] { return s->getNumLoading() == 0; }, 8000);
    }

    //--- Todo el catálogo, con sus repositorios en una carpeta: bajarlo, abrirlo y tocarlo como lo haría Alberto
    if (const juce::File repos (juce::SystemStats::getEnvironmentVariable ("VALLEY_CHAMELEON_CATALOGO", {})); repos.isDirectory())
    {
        Server server (repos);
        const auto earlier = s->getProgram();
        Library lib;
        int count = 0, bad = 0;
        for (auto i : Library::catalogue())
        {
            const auto place = juce::StringArray::fromTokens (i.base, "/", {})[4];
            if (! repos.getChildFile (place).isDirectory()) continue;
            i.set = "Autoprueba";
            i.base = server.address() + place + "/";
            i.local = Chameleon::libraryFolder().getChildFile (i.set).getChildFile (i.path);
            i.local.deleteFile();
            const auto t = juce::Time::getMillisecondCounterHiRes();
            auto d = lib.start (i);
            waitFor ([&] { return d->state.load() > Library::Download::running; }, 120000);
            const bool open = d->state.load() == Library::Download::done && s->importSource (i.local);
            const auto took = juce::Time::getMillisecondCounterHiRes() - t;
            // Diez teclas repartidas: el nivel de cada una, lo que tarda en oírse y si sigue sonando mucho después de soltar
            float peak = 0;
            juce::MemoryBlock heard;
            int silent = 0, held = 0, asked = 0;
            const auto prog = s->getProgram();
            std::set<int> notes;
            for (auto& z : prog.zones) if (z.trigger != Trigger::release) for (int k = z.lowKey; k <= z.highKey; ++k) if (k >= 21 && k <= 108) notes.insert (k);
            const std::vector<int> all_ (notes.begin(), notes.end());
            for (int n = 0; open && n < juce::jmin (10, (int) all_.size()); ++n)
            {
                const int note = all_[(size_t) n * (all_.size() - 1) / (size_t) juce::jmax (1, juce::jmin (10, (int) all_.size()) - 1)];
                const auto x = play (*s, { on (0, note, 0.8f) }, 60);
                const float m = x.getMagnitude (0, x.getNumSamples());
                ++asked;
                {
                    // Lo que ha sonado, en crudo (16 bits, estéreo): para oírlos sin abrir Valley
                    juce::MemoryOutputStream o (heard, true);
                    for (int k = 0; k < x.getNumSamples(); ++k) for (int c = 0; c < 2; ++c) o.writeShort ((short) juce::jlimit (-32767, 32767, juce::roundToInt (x.getSample (juce::jmin (c, x.getNumChannels() - 1), k) * 32767.0f * juce::jmin (1.0f, (float) (x.getNumSamples() - k) / 2000.0f))));
                }
                silent += m < 0.002f;
                peak = juce::jmax (peak, m);
                const auto tail = play (*s, { off (0, note) }, 1000);
                held += tail.getMagnitude (tail.getNumSamples() - 4000, 4000) > 0.01f;
                play (*s, { stop() }, 20);
            }
            folder.getChildFile ("catalogo").createDirectory();
            folder.getChildFile ("catalogo").getChildFile (juce::File::createLegalFileName (i.name) + ".pcm").replaceWithData (heard.getData(), heard.getSize());
            const bool good = open && s->getNumMissing() == 0 && peak < 4.0f && silent * 2 < asked && held == 0;
            ++count;
            bad += ! good;
            std::cout << (good ? "  ..    " : "  MAL   ") << i.name << ": " << prog.zones.size() << " zonas, pico " << juce::String (juce::Decibels::gainToDecibels (peak), 1) << " dB, mudas " << silent << "/" << asked << ", colgadas " << held << ", " << juce::String (took / 1000, 1) << " s, " << juce::roundToInt (s->getMegabytes()) << " MB  " << d->error << std::endl;
            Chameleon::libraryFolder().getChildFile ("Autoprueba").deleteRecursively();
        }
        s->setProgram (earlier, "prueba");
        waitFor ([&] { return s->getNumLoading() == 0; }, 8000);
        say (count > 0 && bad == 0, fmt ("%d instrumentos del catálogo, bajados, abiertos y tocados (%d mal)", count, bad));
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
        say (left == (int) was.zones.size() - 1 && s->getProgram() == was, "Suprimir quita la zona elegida");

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

        canvas.showLibrary (true);
        auto& panel = canvas.getLibrary();
        const int everything = panel.getNumShown();
        panel.pick ("Bowed Strings");
        const int strings = panel.getNumShown();
        canvas.tick();
        picture (canvas, folder.getChildFile ("chameleon_biblioteca.png"));
        {
            // Todas las familias se ven y se pueden pulsar: ni fuera de la ventana, ni debajo de otra cosa, ni demasiado bajas
            juce::StringArray hidden;
            auto names = Library::groups();
            names.addArray ({ "All", "Installed", "My Instruments" });
            for (auto& n : names)
            {
                bool seen = false;
                for (auto* c : panel.getChildren())
                    if (auto* b = dynamic_cast<ui::Push*> (c); b != nullptr && b->getName() == n)
                        seen = b->getHeight() >= 15 && panel.getLocalBounds().contains (b->getBounds()) && panel.getComponentAt (b->getBounds().getCentre()) == b
                               && std::none_of (panel.getChildren().begin(), panel.getChildren().end(), [b] (auto* o) { return o != b && o->isVisible() && o->getBounds().intersects (b->getBounds()); });
                if (! seen) hidden.add (n);
            }
            say (hidden.isEmpty() && names.contains ("World Winds"), fmt ("las %d familias de la biblioteca se ven  ", names.size()) + hidden.joinIntoString (", "));
        }
        panel.pick ("World Winds");
        canvas.tick();
        picture (canvas, folder.getChildFile ("chameleon_vientos.png"));
        say (everything > 250 && strings > 20 && strings < 60, fmt ("la biblioteca, por familias (%d, y %d de cuerda)", everything, strings));
        canvas.showLibrary (false);

        auto rack = ui::createRackView (audio, *s);
        rack->setSize (760, 196);
        picture (*rack, folder.getChildFile ("chameleon_fila.png"));
    }

    //--- Que haga caso: lo que Alberto tocaba y no cambiaba nada (30-12-2026)
    {
        play (*s, { stop() }, 4);
        // Un instrumento como los de la biblioteca: dos teclas, dos fuerzas, dos tomas y su propia envolvente
        const auto lib = files.getChildFile ("Biblioteca");
        lib.createDirectory();
        juce::String sfz ("<global> ampeg_attack=0.02 ampeg_release=0.6\n");
        for (auto [note, low, high] : { std::tuple { 48, 0, 53 }, { 60, 54, 127 } })
            for (int layer = 0; layer < 2; ++layer)
                for (int take = 1; take <= 2; ++take)
                {
                    const auto name = "n" + juce::String (note) + "_" + juce::String (layer) + juce::String (take) + ".wav";
                    const auto t = tone (note, 3.0 + 0.2 * take, {}, 0.2 + 0.2 * layer + 0.02 * take);
                    clipaudio::writeWav (lib.getChildFile (name), t.left, {}, t.sampleRate);
                    sfz << "<region> sample=" << name << " lokey=" << low << " hikey=" << high << " pitch_keycenter=" << note << (layer == 0 ? " hivel=70" : " lovel=71") << " seq_length=2 seq_position=" << take << (note == 48 ? " ampeg_release=1.2" : "") << "\n";
                }
        lib.getChildFile ("Arco.sfz").replaceWithText (sfz);

        ui::Canvas canvas (audio, *s);
        canvas.setVisible (true);
        auto& shared = canvas.getShared();
        const auto frames = [&] (int n) { for (int i = 0; i < n; ++i) { play (*s, {}, 2); canvas.tick(); } };
        const auto ready = [&] { return waitFor ([&] { return ! s->isImporting() && s->getNumLoading() == 0; }, 15000); };

        // La biblioteca: se abre, se carga algo y se vuelve
        canvas.showLibrary (true);
        canvas.openFile (lib.getChildFile ("Arco.sfz"));
        const bool came = ready() && s->getProgram().zones.size() == 8;
        frames (2);
        auto& back = canvas.getLibrary().getBack();
        const bool there = canvas.isLibraryShown() && back.isVisible() && canvas.getLibrary().getLocalBounds().contains (back.getBounds());
        const auto click = [&] (juce::Component& c) { const auto at = c.getLocalBounds().toFloat().getCentre(); c.mouseDown (mouse (c, at, at)); c.mouseUp (mouse (c, at, at)); };
        click (back);
        const bool out = ! canvas.isLibraryShown();
        canvas.showLibrary (true);
        canvas.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
        const bool escaped = ! canvas.isLibraryShown();
        canvas.showLibrary (true);
        const auto had = s->getProgram();
        canvas.showQuick (true);
        say (came && there && out && escaped && ! canvas.isLibraryShown() && s->getProgram() == had, txt ("de la biblioteca se vuelve con Back, con Escape o con una pestaña, y no se pierde lo cargado"));

        // Tocar en su teclado, con otra pista elegida
        {
            ui::Canvas own (audio, *inTrack);
            auto* other = audio.addInstrumentTrack();
            audio.selectTrack (other);
            auto& keys = own.getMap();
            const juce::Point<float> key ((float) keys.getWidth() * 60.5f / 128.0f, (float) keys.getHeight() - 8.0f);
            keys.mouseDown (mouse (keys, key, key));
            const bool mine = audio.getSelectedTrack() == track;
            keys.mouseUp (mouse (keys, key, key));
            if (other != nullptr) audio.deleteTrack (other);
            say (other != nullptr && mine, txt ("su teclado lo toca a él, aunque la pista elegida sea otra"));
        }

        // Lo que se toca es lo que se ve, y mover su final cambia lo que suena
        auto& wave = canvas.getWave();
        const auto length = [&] (int note, float velocity) { const auto a = play (*s, { stop(), on (1, note, velocity) }, 340); int last = 0; for (int i = 0; i < a.getNumSamples(); ++i) if (std::abs (a.getSample (0, i)) > 0.01f) last = i; canvas.tick(); return (last - 512) / rate; };
        play (*s, { stop() }, 4);
        shared.choose (0);
        const double whole = length (48, 1.0f);
        const auto* seen = shared.zone();
        const bool followed = seen != nullptr && seen->root == 48 && seen->highVel == 127 && seen->lowVel == 71;
        const float half = (float) wave.getHeight() * 0.7f;
        const auto was = s->getProgram();
        dragOn (wave, { wave.xOf (shared.sample()->length) - 7.0f, half }, { wave.xOf (44100) - 7.0f, half });         // a siete puntos de la línea: también se coge
        const auto cut = s->getProgram();
        const int edited = shared.front();
        const double brief = length (48, 1.0f), next = length (48, 1.0f);
        say (followed && std::abs (cut.zones[(size_t) edited].end - 44100) < 400 && std::abs (juce::jmin (brief, next) - 1.0) < 0.05 && whole > 2.5,
             fmt ("la zona que se toca es la que se ve, y al mover su final dura %.2f s en vez de %.2f", juce::jmin (brief, next), whole));
        um->undo();
        say (s->getProgram() == was, "de un solo paso de deshacer");

        // Con All Zones, todas a la vez y cada una con lo suyo
        shared.everyZone = true;
        shared.choose (1);
        frames (1);
        dragOn (wave, { wave.xOf (0), half }, { wave.xOf (22050), half });
        bool all = true;
        for (auto& z : s->getProgram().zones) all = all && std::abs (z.start - s->getProgram().zones[1].start) <= 1 && z.start > 21600;
        dragOn (wave, { wave.xOf (shared.sample()->length), half }, { wave.xOf (66150), half });
        std::set<int> ends;
        for (auto& z : s->getProgram().zones) ends.insert (z.end - z.start);
        um->undo(); um->undo();
        say (all && ends.size() == 1 && *ends.begin() > 43000 && *ends.begin() < 45000 && s->getProgram() == was, "con All Zones, Start y End cambian en todas a la vez");
        shared.everyZone = false;
        shared.choose (0);

        // Otra vez en el mismo sitio, la toma de debajo; y suena mientras se aguanta
        auto& map = canvas.getMap();
        const auto spot = map.boundsOf (was.zones[0]).getCentre();
        shared.choose (7);
        std::set<int> found;
        bool heard = true;
        for (int i = 0; i < 2; ++i)
        {
            map.mouseDown (mouse (map, spot, spot));
            heard = heard && play (*s, {}, 20).getMagnitude (0, 20 * 512) > 0.005f;
            map.mouseUp (mouse (map, spot, spot));
            wait (220);
            play (*s, {}, 200);
            found.insert (shared.front());
        }
        say (heard && found.size() == 2 && s->getProgram() == was, "una zona suena al pulsarla, y otro clic pasa a la toma de debajo");
        play (*s, { stop() }, 4);

        // Todos los mandos: o cambian lo que suena, o dicen por qué no
        std::vector<ui::Knob*> knobs;
        std::function<void (juce::Component&)> walk = [&] (juce::Component& c) { for (auto* child : c.getChildren()) { if (auto* k = dynamic_cast<ui::Knob*> (child)) knobs.push_back (k); walk (*child); } };
        walk (canvas);
        const auto phrase = [&]
        {
            play (*s, { stop() }, 4);
            s->setProgram (was, "prueba");                      // y las tomas, desde la primera
            { auto p = was; p.name << " "; s->preview (p); }
            return play (*s, { on (0, 62, 0.9f), on (30, 65, 0.8f), off (36, 62), on (50, 50, 0.5f), off (56, 65), off (90, 50) }, 170);
        };
        const auto differ = [&] (const Audio& a, const Audio& b) { float most = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < a.getNumSamples(); ++i) most = juce::jmax (most, std::abs (a.getSample (c, i) - b.getSample (c, i))); return most; };
        juce::StringArray deaf, quiet;
        int moved = 0;
        for (int mode : { (int) poly, (int) legato })
            for (bool bright : { false, true })
            {
                s->getParam (voiceMode).setParameter ((float) mode, juce::sendNotificationSync);
                if (bright)
                {
                    s->getParam (filterOn).setParameter (1, juce::sendNotificationSync);
                    s->getParam (cutoff).setParameter (900, juce::sendNotificationSync);
                    s->getParam (filterEnv).setParameter (60, juce::sendNotificationSync);
                    s->getParam (ampS).setParameter (40, juce::sendNotificationSync);
                    s->getParam (ampD).setParameter (300, juce::sendNotificationSync);
                    s->getParam (fltD).setParameter (200, juce::sendNotificationSync);
                    s->getParam (fltS).setParameter (30, juce::sendNotificationSync);
                    s->getParam (modS).setParameter (50, juce::sendNotificationSync);
                    s->getParam (route (1, routeSource)).setParameter ((float) fromModEnv, juce::sendNotificationSync);
                    s->getParam (route (1, routeDest)).setParameter ((float) toPan, juce::sendNotificationSync);
                    s->getParam (route (1, routeAmount)).setParameter (80, juce::sendNotificationSync);
                    s->getParam (route (2, routeSource)).setParameter ((float) fromLfo2, juce::sendNotificationSync);
                    s->getParam (route (2, routeDest)).setParameter ((float) toVolume, juce::sendNotificationSync);
                    s->getParam (route (2, routeAmount)).setParameter (30, juce::sendNotificationSync);
                }
                frames (1);
                const auto plain = phrase();
                if (differ (plain, phrase()) > 1.0e-6f) deaf.add ("(la frase no se repite)");
                for (auto* k : knobs)
                {
                    auto& param = s->getParam (k->link.index);
                    const float value = param.getCurrentValue(), at = param.getCurrentNormalisedValue();
                    const auto name = specs[(size_t) k->link.index].name + (mode == legato ? " (Legato)" : "") + (bright ? " (con todo)" : "");
                    if (k->idle && k->idle().isNotEmpty()) { quiet.addIfNotAlreadyThere (specs[(size_t) k->link.index].name); continue; }
                    if (k->link.index == Param::voices || k->link.index == bendRange) continue;                      // con tres notas y sin rueda no se notan: se prueban en el motor
                    param.setNormalisedParameter (at > 0.5f ? 0.15f : 0.85f, juce::sendNotificationSync);
                    if (k->touched) k->touched();
                    if (differ (plain, phrase()) < 1.0e-3f) deaf.add (name);
                    ++moved;
                    param.setParameter (value, juce::sendNotificationSync);
                    if (! bright) s->getParam (filterOn).setParameter (0, juce::sendNotificationSync);
                }
            }
        say (deaf.isEmpty() && moved > 90, fmt ("cada mando de la ventana cambia lo que suena (%d movimientos) o dice por qué no. ", moved) + (deaf.isEmpty() ? "Avisan, cuando toca: " + quiet.joinIntoString (", ") : "No hacen nada: " + deaf.joinIntoString (", ")));
        for (int i = 0; i < numParams; ++i) s->getParam (i).setParameter (specs[(size_t) i].def, juce::sendNotificationSync);
        play (*s, { stop() }, 4);
        s->setProgram (was, "prueba");
        ready();

        // Una zona que dice más de lo que hay (el archivo es otro, más corto): se corta y se toca igual
        {
            auto p = was;
            p.quick = true;
            p.zones = { p.zones[0] };
            p.samples = { p.samples[(size_t) p.zones[0].sample] };
            p.zones[0].sample = 0;
            p.zones[0].start = 40000000;
            p.zones[0].end = 9000;
            s->setProgram (p, "prueba");
            ready();
            const auto cuts = s->findSlices (0, 0.5f).size() + s->findSlices (8, 0.5f).size();
            play (*s, { stop(), on (1, 60) }, 20);
            say (cuts >= 2, txt ("una zona que dice más de lo que mide su muestra no rompe nada"));
            s->setProgram (was, "prueba");
            ready();
        }

        // Cutoff, con el filtro apagado, lo enciende; y se deshace todo junto
        ui::Knob* cut_ = nullptr;
        for (auto* k : knobs) if (k->link.index == cutoff) cut_ = k;
        if (cut_ != nullptr)
        {
            cut_->onDragStart();
            cut_->setValue (0.4, juce::sendNotificationSync);
            cut_->onDragEnd();
        }
        const bool lit = s->getParam (filterOn).getCurrentValue() > 0.5f && s->getParam (cutoff).getCurrentValue() < 5000;
        um->undo();
        say (cut_ != nullptr && lit && s->getParam (filterOn).getCurrentValue() < 0.5f && s->getParam (cutoff).getCurrentValue() > 19000, "mover Cutoff enciende el filtro, y se deshace de una vez");

        // Un proyecto de antes: suena igual al abrirlo, y ahora Release hace caso
        {
            auto older = was;
            older.made = {};
            s->setProgram (older, "prueba");
            s->getParam (ampR).setParameter (120, juce::sendNotificationSync);
            const auto tail = [&] (Chameleon& c) { const auto a = play (c, { stop(), on (1, 62), off (40, 62) }, 160); return a.getRMSLevel (0, 60 * 512, 512); };
            const float then = tail (*s);
            s->flushPluginStateToValueTree();
            const auto state = s->state.createCopy();
            const te::Plugin::Ptr mine (s);                     // loose suelta el que había
            auto* c = loose (state);
            const te::Plugin::Ptr also (c);
            const bool loaded = c != nullptr && waitFor ([&] { return c->getNumLoading() == 0; }, 6000);
            float now = 0, brief_ = 0;
            if (loaded) { now = tail (*c); c->getParam (ampR).setParameter (30, juce::sendNotificationSync); brief_ = tail (*c); }
            say (loaded && std::abs (now / then - 1) < 0.02f && brief_ < now * 0.2f, fmt ("un instrumento de antes suena igual al abrirlo (%.4f y %.4f), y su Release ya hace caso (%.4f)", then, now, brief_));
            if (c != nullptr) c->baseClassDeinitialise();
            keep = mine;
        }
        s->setProgram (was, "prueba");
        ready();
        frames (2);
        play (*s, { on (0, 62), on (0, 50) }, 20);
        canvas.tick();
        picture (canvas, folder.getChildFile ("chameleon_arco.png"));
        play (*s, { stop() }, 4);
    }

    //--- Una librería de verdad, si se dice dónde está
    if (const juce::File real (juce::SystemStats::getEnvironmentVariable ("VALLEY_CHAMELEON_LIBRERIA", {})); real.exists())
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
        for (bool every : { false, true })
        {
            canvas.getShared().everyZone = every;
            auto tick = juce::Time::getMillisecondCounterHiRes();
            for (int i = 0; i < 20; ++i) canvas.getShared().editZones ([i] (Zone& z) { z.start = 100 * i; }, "prueba", false);
            const double each = (juce::Time::getMillisecondCounterHiRes() - tick) / 20;
            tick = juce::Time::getMillisecondCounterHiRes();
            canvas.getShared().editZones ([] (Zone& z) { z.start = 500; }, "prueba");
            std::cout << "  ..    arrastrar " << (every ? "todas las zonas" : "una zona") << ": " << each << " ms por movimiento y " << (juce::Time::getMillisecondCounterHiRes() - tick) << " al soltar" << std::endl;
        }
    }

    s->baseClassDeinitialise();
    keep = nullptr;
    audio.newProject();
}
}
