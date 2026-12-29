// Autopruebas de llevar audio del arreglo a Kickopotamus, Suricaja, Percuspín y Grillo: que entre justo el trozo que se ve del
// clip, que suene como el motor suelto (que Tests/ compara con las páginas), que el proyecto no cambie ni se pare, que se
// guarde con él y se deshaga; y el gesto entero con el ratón, en la ventana principal y en las de los instrumentos.
#include "SelfTestArrange.h"
#include "ClipAudio.h"
#include "Effects/Estuario.h"
#include "Effects/Effects.h"
#include "Fades.h"
#include "Grillo/Grillo.h"
#include "Kick/KickSamples.h"
#include "Granite/Granite.h"
#include "Kick/Kickopotamus.h"
#include "Chameleon/Chameleon.h"
#include "Origin2/Origin2.h"
#include "Percu/Percuspin.h"
#include "../UI/AudioDrop.h"
#include "../UI/MainComponent.h"

namespace valley
{
namespace
{
    using kick::Kickopotamus;
    using grillo::Grillo;
    using percu::Percuspin;

    constexpr double fileRate = 44100.0;

    void pump (int ms = 60)   { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

    bool waitFor (const std::function<bool()>& done, int ms)
    {
        const auto limit = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
        while (! done() && juce::Time::getMillisecondCounter() < limit) pump (20);
        return done();
    }

    /** Cuatro segundos en estéreo, sin nada que se repita: así se sabe qué trozo ha entrado. */
    AudioPiece makeSource()
    {
        AudioPiece p;
        p.sampleRate = fileRate;
        juce::Random rnd (5);

        for (int i = 0; i < (int) (4 * fileRate); ++i)
        {
            const double t = i / fileRate;
            p.left.push_back ((float) (0.3 * std::sin (juce::MathConstants<double>::twoPi * (90.0 + 40.0 * t) * t)) + 0.05f * (rnd.nextFloat() - 0.5f));
            p.right.push_back ((float) (0.2 * std::sin (juce::MathConstants<double>::twoPi * 330.0 * t)) + 0.05f * (rnd.nextFloat() - 0.5f));
        }

        return p;
    }

    /** La mayor diferencia entre el trozo y la fuente desde esa muestra. */
    double difference (const AudioPiece& piece, const AudioPiece& source, int from, int count)
    {
        if (piece.length() != count || piece.right.empty())
            return 1.0;

        double d = 0;

        for (int i = 0; i < count; ++i)
            d = std::max ({ d, (double) std::abs (piece.left[(size_t) i] - source.left[(size_t) (from + i)]),
                               (double) std::abs (piece.right[(size_t) i] - source.right[(size_t) (from + i)]) });

        return d;
    }

    struct Scene
    {
        te::AudioTrack* clips = nullptr, * instrument = nullptr;
        te::WaveAudioClip* clip = nullptr;
        te::Plugin* plugin = nullptr;
    };

    /** A 120: una pista con el audio recortado (de los tiempos 1 a 3 de los 8 que dura) y otra con el instrumento. */
    Scene makeScene (AudioEngine& audio, const juce::File& wav, const char* instrumentType)
    {
        audio.newProject();
        audio.setBpm (120.0);
        Scene s;
        s.clips = audio.addAudioTrack();
        s.instrument = audio.addInstrumentTrack();
        s.plugin = audio.setNativeInstrument (*s.instrument, instrumentType);

        for (auto* t : audio.getTracks())
            if (t != s.clips && t != s.instrument)
                audio.deleteTrack (t);

        s.clip = audio.importAudio (wav, *s.clips, te::BeatPosition());

        if (s.clip != nullptr)
        {
            s.clip->setAutoTempo (false);
            s.clip->setStart (te::TimePosition::fromSeconds (0.5), true, false);
            s.clip->setEnd (te::TimePosition::fromSeconds (1.5), true);
            s.clip->setFadeIn ({});
            s.clip->setFadeOut ({});
        }

        pump (700);                                              // lo que el motor deja para después de crear pistas y clips
        audio.getEdit().getUndoManager().clearUndoHistory();
        return s;
    }

    juce::String stateOf (AudioEngine& audio)    { return audio.getEdit().state.toXmlString(); }

    template <typename Type>
    Type* findInstrument (AudioEngine& audio, te::AudioTrack** track = nullptr)
    {
        for (auto* t : audio.getTracks())
            if (auto* p = dynamic_cast<Type*> (AudioEngine::getInstrumentOf (*t)))
            {
                if (track != nullptr) *track = t;
                return p;
            }

        return nullptr;
    }

    constexpr int testPad = 5;   // en Percuspín, el pad que recibe la capa

    kick::Kick parsed (const Kickopotamus& k)
    {
        kick::Kick K;
        kick::parseKick (k.getKickJson().toStdString(), K);
        return K;
    }

    // Lo mismo para los tres: el sonido (en Percuspín, el del pad de la prueba), su nota y su JSON entero
    kick::Kick parsed (const Percuspin& p)          { return p.getKit().pads[(size_t) testPad].snd; }
    int noteOf (const Kickopotamus& k)              { return k.getKey(); }
    int noteOf (const Percuspin& p)                 { return p.getKit().pads[(size_t) testPad].note; }
    juce::String jsonOf (const Kickopotamus& k)     { return k.getKickJson(); }
    juce::String jsonOf (const Percuspin& p)        { return p.getKitJson(); }
    void setJson (Kickopotamus& k, const juce::String& j)                                         { k.setKickJson (j, 3, false); }
    void setJson (Percuspin& p, const juce::String& j)                                            { p.setKitJson (j, 3, false); }
    bool addLayer (Kickopotamus& k, const AudioPiece& a, juce::String& error)                     { return k.addSampleLayer (a, error); }
    bool addLayer (Percuspin& p, const AudioPiece& a, juce::String& error)                        { return p.addSampleLayer (testPad, a, error); }

    /** El golpe más fuerte con el motor suelto. */
    template <typename Instrument>
    kick::RenderResult hit (const Instrument& k, const juce::File& samplesFolder)
    {
        auto K = parsed (k);
        K.bpm = 120.0;                                           // el tempo del proyecto, no el del preset
        kick::SampleMap samples;

        for (auto& p : K.parts)
            if (! p.smpId.empty())
                if (auto s = kick::SampleStore::get().load (juce::String::fromUTF8 (p.smpId.c_str()), samplesFolder))
                    samples[p.smpId] = s;

        kick::RenderOptions o;
        o.samples = &samples;
        return kick::renderKick (K, o);
    }

    /** Lo que suena de verdad en la pista con una nota fuerte al principio, contra el motor suelto. */
    template <typename Instrument>
    double playedDifference (Instrument& k, te::AudioTrack& track, const juce::File& folder)
    {
        auto& tempo = track.edit.tempoSequence;
        for (auto* c : track.getClips()) c->removeFromParent();

        if (auto clip = track.insertMIDIClip ("nota", tempo.toTime (te::BeatRange (te::BeatPosition(), te::BeatDuration::fromBeats (4.0))), nullptr))
            clip->getSequence().addNote (noteOf (k), te::BeatPosition(), te::BeatDuration::fromBeats (0.5), 127, 0, nullptr);

        k.waitUntilReady (120000);
        const auto file = folder.getChildFile ("muestra_sonando.wav");
        file.deleteFile();
        juce::WavAudioFormat wav;
        te::Renderer::Parameters p (track.edit);
        p.destFile = file;
        p.audioFormat = &wav;
        p.bitDepth = 32;
        p.sampleRateForAudio = 48000.0;
        p.blockSizeForAudio = 512;
        p.time = { te::TimePosition(), te::TimePosition::fromSeconds (0.45) };
        p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { &track });
        p.usePlugins = true;
        p.useMasterPlugins = false;
        p.canRenderInMono = false;
        p.checkNodesForAudio = false;
        p.ditheringEnabled = false;
        te::Renderer::renderToFile ("muestra", p);

        std::vector<float> l, r;
        double sr = 0;
        auto ref = hit (k, k.getSamplesFolder());

        if constexpr (std::is_same_v<Instrument, Percuspin>)
        {
            // El pad pasa por su mezcla
            const auto& pad = k.getKit().pads[(size_t) testPad];
            const auto m = percu::mixOf (pad.vol, pad.pan);

            for (size_t i = 0; i < ref.outL.size(); ++i)
            {
                const auto a = ref.outL[i], b = ref.outR[i];
                ref.outL[i] = m.ll * a + m.rl * b;
                ref.outR[i] = m.lr * a + m.rr * b;
            }
        }

        if (! clipaudio::readWav (file, l, r, sr) || l.empty())
            return 1.0;

        double d = 0;

        for (size_t i = 0; i < l.size(); ++i)
        {
            const double a = i < ref.outL.size() ? ref.outL[i] : 0.0, b = i < ref.outR.size() ? ref.outR[i] : 0.0;
            d = std::max ({ d, std::abs (l[i] - a), std::abs ((r.empty() ? l[i] : r[i]) - b) });
        }

        return d;
    }

    /** Ratón simulado: los avisos que recibiría el componente que se ha pulsado (no mueve el cursor del usuario). */
    struct Hand
    {
        juce::Component& target;
        juce::Point<float> downAt {};

        juce::MouseEvent event (juce::Point<float> p, bool moved, bool pressed) const
        {
            const auto now = juce::Time::getCurrentTime();
            return { juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys (pressed ? juce::ModifierKeys::leftButtonModifier : 0),
                     juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &target, &target, now, downAt, now, 1, moved };
        }

        void down (juce::Point<float> p)    { downAt = p; target.mouseDown (event (p, false, true)); }
        void drag (juce::Point<float> p)    { target.mouseDrag (event (p, true, true)); }
        void up (juce::Point<float> p)      { target.mouseUp (event (p, true, false)); }
    };

    /** La pantalla para las pruebas con ventanas. VALLEY_PANTALLA=1024x728 las hace como en GitHub, que tiene una de 1024 × 768. */
    juce::Rectangle<int> testScreen()
    {
        auto area = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea;
        const auto size = juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("VALLEY_PANTALLA", {}), "x", {});

        if (size.size() == 2)
            area = area.withSize (juce::jmin (area.getWidth(), size[0].getIntValue()), juce::jmin (area.getHeight(), size[1].getIntValue()));

        return area;
    }

    /** El sistema dice qué hay debajo del ratón: si alguien tiene otra ventana encima, la prueba no vale. Se pone la
        nuestra delante y, si no hay manera, se dice cuál estorba. */
    bool bringToFront (juce::Component& c, juce::Point<int> localPoint)
    {
        auto* top = c.getTopLevelComponent();
        const auto seen = [&]
        {
            auto* under = juce::Desktop::getInstance().findComponentAt (c.localPointToGlobal (localPoint));
            return under != nullptr && under->getTopLevelComponent() == top;
        };

        for (int i = 0; i < 30 && ! seen(); ++i)
        {
            top->setAlwaysOnTop (false);
            top->setAlwaysOnTop (true);
            top->toFront (false);
            pump (100);
        }

        return seen();
    }

    /** Cierra los avisos de la ventana principal (sin tarjeta de sonido, como en GitHub, dice que no hay audio): con uno
        abierto, Tracktion no abre las ventanas de los instrumentos. Devuelve sus títulos. */
    juce::StringArray closeAlerts()
    {
        juce::StringArray titles;

        for (int i = juce::TopLevelWindow::getNumTopLevelWindows(); --i >= 0;)
            if (auto* alert = dynamic_cast<juce::AlertWindow*> (juce::TopLevelWindow::getTopLevelWindow (i)))
            {
                titles.add (alert->getName());
                alert->exitModalState (0);
            }

        pump (200);
        return titles;
    }

    template <typename Type>
    Type* findChild (juce::Component& c)
    {
        for (auto* child : c.getChildren())
        {
            if (auto* found = dynamic_cast<Type*> (child); found != nullptr && child->isShowing()) return found;
            if (auto* found = findChild<Type> (*child)) return found;
        }

        return nullptr;
    }

   #if JUCE_WEB_BROWSER
    /** El centro de un pad de la página de Percuspín, en la ventana: se lo pregunta a la página, que antes baja hasta él
        (en una pantalla pequeña, los pads quedan fuera de la vista). */
    juce::Point<int> padInPage (juce::Component& editor, int pad)
    {
        auto place = editor.getLocalBounds().getCentre();
        bool done = false;

        if (auto* web = findChild<juce::WebBrowserComponent> (editor))
        {
            web->evaluateJavascript ("(() => { const p = document.querySelectorAll('#kitbar .pad')[" + juce::String (pad) + "]; p.scrollIntoView({ block: 'center', behavior: 'instant' }); const r = p.getBoundingClientRect(); return [(r.x + r.width / 2) / innerWidth, (r.y + r.height / 2) / innerHeight]; })()",
                                     [&] (juce::WebBrowserComponent::EvaluationResult r)
                                     {
                                         if (auto* v = r.getResult())
                                             place = { juce::roundToInt ((double) (*v)[0] * editor.getWidth()), juce::roundToInt ((double) (*v)[1] * editor.getHeight()) };
                                         done = true;
                                     });
            waitFor ([&] { return done; }, 5000);
        }

        return place;
    }
   #endif

    void picture (juce::Component& c, const juce::File& f)
    {
        f.deleteFile();
        if (auto os = f.createOutputStream())
            juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds()), *os);
    }
}

void runSampleTests (AudioEngine& audio, const juce::File& folder, const SelfTestCheck& check)
{
    std::cout << txt ("  ..    Audio del arreglo en los instrumentos").toStdString() << std::endl;
    const auto source = makeSource();
    const auto wav = folder.getChildFile ("arrastrar.wav");
    check (clipaudio::writeWav (wav, source.left, source.right, source.sampleRate), "arrastrar audio: crear el archivo");
    const auto say = [&] (bool ok, const juce::String& what)    { check (ok, txt ("arrastrar audio: ") + what); };
    const int from = (int) (0.5 * fileRate), count = (int) fileRate;

    //--- 1. El trozo
    AudioPiece piece;
    {
        auto s = makeScene (audio, wav, Kickopotamus::xmlTypeName);
        say (s.clip != nullptr && s.plugin != nullptr, "preparar el proyecto");
        if (s.clip == nullptr || s.plugin == nullptr) return;

        s.clips->setMute (true);
        const auto before = stateOf (audio);
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        const bool ok = clipaudio::readClip (*s.clip, piece);
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0, d = difference (piece, source, from, count);
        say (ok && d < 1.0e-6, fmt ("solo el trozo que se ve, aunque la pista esté silenciada (%d muestras de %d, diferencia %.1e, %.0f ms)", piece.length(), count, d, ms));
        say (stateOf (audio) == before && ! audio.getEdit().getUndoManager().canUndo(), txt ("sacarlo no cambia el proyecto"));

        AudioPiece again, half;
        clipaudio::readClip (*s.clip, again);
        say (again.makeId() == piece.makeId(), txt ("el mismo trozo tiene siempre el mismo identificador"));
        say (clipaudio::readClip (*s.clip, half, 0.25) && std::abs (half.length() - count / 4) <= 1 && half.makeId() != piece.makeId(), txt ("con un máximo de segundos"));

        s.clip->setGainDB (-6.0f);
        s.clip->setFadeOut (te::TimeDuration::fromSeconds (0.5));
        AudioPiece quiet;
        clipaudio::readClip (*s.clip, quiet);
        const double g = quiet.length() == count ? quiet.left[1000] / piece.left[1000] : 0.0;
        say (std::abs (g - 0.5012) < 0.001 && std::abs (quiet.left.back()) < 0.002f, fmt ("con la ganancia y los fundidos del clip (%.4f)", g));

        auto midi = s.instrument->insertMIDIClip ("midi", { te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, nullptr);
        say (! clipaudio::canRead (midi.get()), txt ("de un clip MIDI no se saca nada"));
    }

    {
        auto* track = audio.addAudioTrack();
        auto* e = track ? dynamic_cast<fx::Effect*> (audio.addEffect (track->pluginList, "valleyEstuario")) : nullptr;
        auto* ir = dynamic_cast<fx::ImpulseEditor*> (e);
        say (ir && e->getNumParams() == 12, "Estuario: crear el efecto");
        if (ir)
        {
            juce::String error;
            say (audiodrop::give (*e, piece, error) && ! ir->missing && std::abs (ir->duration-1) < 0.001,
                 "Estuario: impulso del tramo visible");
            ir->editImpulse (0.25f, 0.75f, true);
            audio.getEdit().getUndoManager().undo();
            say (! ir->reversed && ir->begin == 0, "Estuario: deshacer el recorte");
            audio.getEdit().getUndoManager().redo();
            say (ir->reversed && ir->begin == 0.25f && ir->end == 0.75f, "Estuario: rehacer el recorte");
            const auto render = [&] (int block, float route, float balance, float mix)
            {
                e->getParam (0).setParameter (route, juce::dontSendNotification);
                e->getParam (1).setParameter (balance, juce::dontSendNotification);
                e->getParam (11).setParameter (mix, juce::dontSendNotification);
                e->baseClassInitialise ({ te::TimePosition(), 48000, block });
                juce::AudioBuffer<float> data (2, 72000);
                data.clear();
                data.setSample (0, 0, 1);
                data.setSample (1, 0, 1);
                for (int i = 0; i < data.getNumSamples(); i += block)
                {
                    const int countNow = std::min (block, data.getNumSamples()-i);
                    e->applyToBuffer (te::PluginRenderContext (&data, i, countNow, nullptr, 0.0,
                        { te::TimePosition::fromSeconds (i / 48000.), te::TimePosition::fromSeconds ((i+countNow) / 48000.) },
                        false, false, false, false));
                }
                e->baseClassDeinitialise();
                return data;
            };
            auto dry = render (128, 0, 0, 0);
            say (dry.getSample (0,0) == 1 && dry.getMagnitude (1, 71999) == 0, "Estuario: mezcla seca exacta");
            auto conv = render (257, 0, 0, 100);
            say (conv.getMagnitude (0, 700) == 0 && conv.getMagnitude (768, 24000) > 0.0001f
                && conv.getMagnitude (30000, 42000) < 0.00001f, "Estuario: pre-delay, IR a 44,1 kHz recortada y remuestreada a 48 kHz");
            auto para = render (512, 0, 100, 100);
            auto series = render (64, 1, 100, 100);
            const auto p = para.getRMSLevel (0, 30000, 40000), s = series.getRMSLevel (0, 30000, 40000);
            say (p > 1.e-7f && s > 1.e-7f && std::abs (p-s) > 1.e-9f && std::isfinite (p+s),
                 "Estuario: colas distintas en paralelo y serie");
            const auto project = folder.getChildFile ("Estuario" + juce::String (projectExtension));
            bool saved = false, done = false;
            audio.saveProjectAs (project, [&] (bool ok) { saved = ok; done = true; });
            waitFor ([&] { return done; }, 5000);
            say (saved && kick::SampleStore::projectSamples (project).getChildFile (piece.makeId()+".wav").existsAsFile(),
                 "Estuario: WAV copiado con el proyecto");
            audio.newProject();
            bool restored = false;
            if (audio.openProject (project))
                for (auto* plugin : te::getAllPlugins (audio.getEdit(), false))
                    if (auto* editor = dynamic_cast<fx::ImpulseEditor*> (plugin))
                        restored = ! editor->missing && editor->reversed && editor->begin == 0.25f && editor->end == 0.75f;
            say (restored, "Estuario: abrir de nuevo el impulso y sus ajustes");
        }
    }

    //--- 2. Kickopotamus, Suricaja y Percuspín
    const auto layers = [&] (const char* type, auto* kind)
    {
        using Instrument = std::remove_pointer_t<decltype (kind)>;
        auto s = makeScene (audio, wav, type);
        auto* k = dynamic_cast<Instrument*> (s.plugin);
        if (k == nullptr) { say (false, "crear el instrumento"); return; }
        const auto name = k->getName() + ": ";
        k->loadPreset (3);
        audio.getEdit().getUndoManager().clearUndoHistory();
        const auto before = jsonOf (*k);
        const auto had = parsed (*k).parts.size();
        juce::String error;
        const bool added = addLayer (*k, piece, error);
        const auto K = parsed (*k);
        say (added && K.parts.size() == had + 1 && K.parts.back().type == "muestra" && K.parts.back().smpId == piece.makeId().toStdString()
               && k->getSampleIds().size() == 1 && ! k->isMissingSamples(), name + "una capa MUESTRA más");

        const double d = playedDifference (*k, *s.instrument, folder);
        const auto with = hit (*k, {});
        setJson (*k, before);
        const auto without = hit (*k, {});
        double change = 0;
        for (size_t i = 0; i < std::min (with.outL.size(), without.outL.size()); ++i) change = std::max (change, (double) std::abs (with.outL[i] - without.outL[i]));
        say (d < 1.0e-5 && change > 0.01, name + fmt ("suena como el motor suelto, con la capa (diferencia %.1e; la capa cambia %.2f)", d, change));

        // Deshacer de una vez (después de un render, el motor vuelve a apuntar sus entradas de audio: se le deja acabar)
        pump (700);
        audio.getEdit().getUndoManager().clearUndoHistory();
        addLayer (*k, piece, error);
        const auto json = jsonOf (*k);
        audio.getEdit().getUndoManager().undo();
        pump();
        const bool undone = jsonOf (*k) == before;
        audio.getEdit().getUndoManager().redo();
        pump();
        say (undone && jsonOf (*k) == json, name + "deshacer y rehacer, de una vez");

        // Guardar, mover la carpeta del proyecto a otro sitio y quitar el audio de la biblioteca, como en otro ordenador
        const auto home = folder.getChildFile ("proyecto_muestra"), moved = folder.getChildFile ("proyecto_movido");
        home.deleteRecursively();
        moved.deleteRecursively();
        home.createDirectory();
        bool saved = false, finished = false;
        audio.saveProjectAs (home.getChildFile ("con muestra" + juce::String (projectExtension)), [&] (bool ok) { saved = ok; finished = true; });
        waitFor ([&] { return finished; }, 5000);
        const auto inProject = kick::SampleStore::projectSamples (home.getChildFile ("con muestra" + juce::String (projectExtension))).getChildFile (piece.makeId() + ".wav");
        say (saved && inProject.existsAsFile(), name + "al guardar, el audio va a la carpeta del proyecto");
        const auto reference = hit (*k, {});
        audio.newProject();
        kick::SampleStore::get().getFolder().getChildFile (piece.makeId() + ".wav").deleteFile();
        say (home.moveFileTo (moved) && audio.openProject (moved.getChildFile ("con muestra" + juce::String (projectExtension))), name + "abrirlo desde otra carpeta");
        te::AudioTrack* track = nullptr;
        auto* again = findInstrument<Instrument> (audio, &track);

        if (again != nullptr)
        {
            const double d2 = playedDifference (*again, *track, folder);
            const auto now = hit (*again, again->getSamplesFolder());
            say (jsonOf (*again) == json && ! again->isMissingSamples() && now.outL == reference.outL && d2 < 1.0e-5, name + fmt ("vuelve igual y suena igual (diferencia %.1e)", d2));

            // Diez capas como mucho
            int n = 0;
            while (n < 20 && addLayer (*again, piece, error)) ++n;
            say ((int) parsed (*again).parts.size() == Instrument::maxLayers && error.contains ("10"), name + "no pasa de 10 capas, y dice por qué");
        }
        else
            say (false, name + "vuelve al abrirlo");
    };
    layers (Kickopotamus::xmlTypeName, (Kickopotamus*) nullptr);
    layers (kick::Suricaja::xmlTypeName, (Kickopotamus*) nullptr);
    layers (Percuspin::xmlTypeName, (Percuspin*) nullptr);

    //--- 3. Grillo
    {
        auto s = makeScene (audio, wav, Grillo::xmlTypeName);
        auto* g = dynamic_cast<Grillo*> (s.plugin);
        if (g == nullptr) { say (false, "crear Grillo"); return; }
        audio.getEdit().getUndoManager().clearUndoHistory();
        const auto before = g->getProject();
        const auto soundNow = [&] (int i) { return juce::JSON::parse (g->getProject())["sounds"][i]; };
        juce::String error;
        const bool added = g->setSampleOf (4, piece, error);
        const auto id = piece.makeId();
        const auto smp = grillo::Library::get().load (id, {});
        say (added && soundNow (4)["zones"][0]["sid"].toString() == id && g->getAllSamples().contains (id), "Grillo: entra en el sonido elegido");
        say (smp != nullptr && smp->left == piece.left && smp->right == piece.right && smp->sampleRate == piece.sampleRate, "Grillo: el audio de la biblioteca es exactamente el del clip");

        const auto info = juce::JSON::parse (grillo::Library::get().getFolder().getChildFile (id + ".json").loadFileAsString());
        say (info["id"].toString() == id && (double) info["dur"] == piece.seconds() && info["mini"].size() == 128 && info["feat"]["cat"].toString().isNotEmpty() && info["slices"].size() > 0,
             "Grillo: con su ficha (" + info["feat"]["cat"].toString() + ", " + juce::String (info["slices"].size()) + " cortes)");

        const auto after = g->getProject();
        audio.getEdit().getUndoManager().undo();
        pump();
        const bool undone = g->getProject() == before;
        audio.getEdit().getUndoManager().redo();
        pump();
        say (undone && g->getProject() == after, "Grillo: deshacer y rehacer, de una vez");
    }
}

void runDropTests (AudioEngine& audio, const juce::File& folder, const SelfTestCheck& check)
{
    std::cout << txt ("  ..    Arrastrar un clip a los instrumentos, con el ratón").toStdString() << std::endl;
    const auto say = [&] (bool ok, const juce::String& what)    { check (ok, txt ("arrastrar un clip: ") + what); };
    const auto source = makeSource();
    const auto wav = folder.getChildFile ("arrastrar.wav");
    clipaudio::writeWav (wav, source.left, source.right, source.sampleRate);

    // La ventana de verdad (se ve un momento): qué hay debajo del ratón lo dice el sistema
    struct Window  : juce::DocumentWindow
    {
        explicit Window (AudioEngine& a)  : DocumentWindow ("Valley S. (autoprueba)", juce::Colours::black, 0)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent (a), true);
            const auto screen = testScreen();
            setBounds (screen.withSizeKeepingCentre (juce::jmin (1500, screen.getWidth()), juce::jmin (900, screen.getHeight())));
            setAlwaysOnTop (true);
            setVisible (true);
        }
    };

    audio.newProject();
    Window window (audio);
    pump (300);
    juce::StringArray alerts;

    // El aviso de que no hay audio sale un poco después que la ventana
    waitFor ([&] { alerts.addArray (closeAlerts()); return audio.getAudioReport().ok || ! alerts.isEmpty(); }, 5000);
    say (closeAlerts().isEmpty(), txt ("ningún aviso abierto") + (alerts.isEmpty() ? juce::String() : txt (" (cerrado: ") + alerts.joinIntoString (", ") + ")"));
    auto* area = findChild<TrackArea> (window);
    say (area != nullptr, txt ("la ventana principal, con su arreglo"));
    if (area == nullptr) return;

    const auto inArea = [&] (juce::Component& c, juce::Point<int> p) { return area->getLocalPoint (&c, p).toFloat(); };
    const auto clipCentre = [&] (Scene& s) { return juce::Point<float> (area->getXForBeat (2.0), area->getRowCentre (*s.clips)); };

    {
        auto s = makeScene (audio, wav, Kickopotamus::xmlTypeName);
        auto* track = audio.addAudioTrack();
        auto* e = track ? audio.addEffect (track->pluginList, "valleyEstuario") : nullptr;
        auto* ir = dynamic_cast<fx::ImpulseEditor*> (e);
        if (ir && s.clip)
        {
            const auto original = s.clip->state.toXmlString();
            audio.selectTrack (track);
            pump (200);
            Hand hand { *area };
            const auto start = clipCentre (s);
            hand.down (start);
            hand.drag (start + juce::Point<float> (90,0));
            hand.drag ({ start.x, (float) area->getHeight()+60 });
            pump (250);
            auto* module = dynamic_cast<juce::Component*> (findChild<AudioDropTarget> (window));
            if (module && module->getComponentID() == "estuarioRack")
            {
                const juce::Point<int> point (110, 40);
                bringToFront (*module, point);
                const auto dest = inArea (*module, point);
                hand.drag (dest);
                hand.up (dest);
                pump (150);
                picture (*module, folder.getChildFile ("Estuario.png"));
                if (auto* button = dynamic_cast<juce::Button*> (module->getParentComponent()->findChildWithID ("openEstuario")))
                    button->triggerClick();
                pump (400);
                bool opened = false;
                for (int i = 0; i < juce::TopLevelWindow::getNumTopLevelWindows(); ++i)
                    if (auto* w = dynamic_cast<juce::DocumentWindow*> (juce::TopLevelWindow::getTopLevelWindow (i)))
                        if (auto* page = w->getContentComponent(); page && page->getComponentID() == "estuarioEditor")
                        {
                            opened = true;
                            picture (*page, folder.getChildFile ("Estuario-editor.png"));
                            w->closeButtonPressed();
                            break;
                        }
                say (opened, "Estuario: abrir la ventana ampliada");
            }
            else hand.up (start);
            say (std::abs (ir->duration-1) < 0.001 && s.clip->state.toXmlString() == original,
                 "Estuario: gesto desde otra pista, sin desplazar el clip");
        }
        else say (false, "Estuario: escena de arrastre");
    }

    for (const char* type : { Kickopotamus::xmlTypeName, kick::Suricaja::xmlTypeName, Percuspin::xmlTypeName, Grillo::xmlTypeName, granite::Granite::xmlTypeName, chameleon::Chameleon::xmlTypeName, origin2::Origin2::xmlTypeName })
    {
        auto s = makeScene (audio, wav, type);
        if (s.clip == nullptr || s.plugin == nullptr) { say (false, "preparar el proyecto"); continue; }
        const auto name = s.plugin->getName() + ": ";
        const te::Plugin::Ptr keep (s.plugin);
        auto* k = dynamic_cast<kick::SampleUser*> (s.plugin);
        auto* pe = dynamic_cast<Percuspin*> (s.plugin);
        auto* g = dynamic_cast<Grillo*> (s.plugin);
        // En Percuspín, si el audio está en ese pad
        const auto inPad = [&] (int pad, const juce::String& id)
        {
            const auto kit = pe->getKit();
            return std::any_of (kit.pads[(size_t) pad].snd.parts.begin(), kit.pads[(size_t) pad].snd.parts.end(), [&] (auto& p) { return p.smpId == id.toStdString(); });
        };
        // Las muestras propias (en Grillo, la nueva sustituye a la de fábrica de ese sonido)
        const auto own = [&]
        {
            auto ids = k != nullptr ? k->getSampleIds() : g->getAllSamples();
            for (int i = ids.size(); --i >= 0;) if (ids[i].startsWith ("fabrica")) ids.remove (i);
            return ids;
        };
        const auto count = [&] { return own().size(); };
        const auto clipPlace = [&] { return s.clip->state.toXmlString() + s.clip->getTrack()->itemID.toString(); };
        AudioPiece expected;
        clipaudio::readClip (*s.clip, expected);

        // Desde la pista del instrumento: al pulsar el clip se va su módulo; al bajar del arreglo, vuelve
        audio.selectTrack (s.instrument);
        pump (150);
        say (findChild<AudioDropTarget> (window) != nullptr, name + txt ("su módulo está a la vista"));
        const int before = count();
        const auto place = clipPlace();
        Hand hand { *area };
        const auto start = clipCentre (s);
        hand.down (start);
        pump (150);
        say (audio.getSelectedTrack() == s.clips && findChild<AudioDropTarget> (window) == nullptr, name + "pulsar el clip elige su pista");
        hand.drag (start + juce::Point<float> (90.0f, 0.0f));
        say (clipPlace() != place, name + "dentro del arreglo, el clip se mueve");
        const juce::Point<float> below (start.x, (float) area->getHeight() + 60.0f);
        hand.drag (below);
        pump (200);
        auto* target = findChild<AudioDropTarget> (window);
        auto* module = dynamic_cast<juce::Component*> (target);
        say (module != nullptr && audio.getSelectedTrack() == s.instrument, name + txt ("al salir del arreglo se ve el módulo"));

        if (module != nullptr)
        {
            // En el de Percuspín, sobre su pad 7: entra ahí y no en el elegido
            const auto inside = pe != nullptr ? juce::Point<int> (juce::roundToInt (module->getWidth() * 0.81), module->getHeight() - 60)
                                              : juce::Point<int> (module->getWidth() / 5, module->getHeight() / 2);
            say (bringToFront (*module, inside), name + txt ("ninguna otra ventana tapa el módulo"));
            const auto over = inArea (*module, inside);
            hand.drag (over);
            say (clipPlace() == place, name + "encima del módulo, el clip vuelve a su sitio");
            picture (window, folder.getChildFile ("arrastrar_" + s.plugin->getName() + ".png"));
            hand.up (over);
            pump (100);
            const auto ids = own();
            say (count() == before + 1 && ids.contains (expected.makeId()) && clipPlace() == place, name + "al soltarlo entra su audio, y el clip sigue igual");
            if (pe != nullptr)
                say (inPad (6, expected.makeId()) && pe->getSelectedPad() == 6, name + txt ("en el pad de debajo del ratón"));
            audio.getEdit().getUndoManager().undo();
            pump (100);
            say (count() == before && clipPlace() == place, name + "un solo paso para deshacerlo");
        }
        else
            hand.up (start);

        // Sobre la cabecera de la pista del instrumento
        hand.down (start);
        hand.drag (start + juce::Point<float> (40.0f, 0.0f));
        const juce::Point<float> header (60.0f, area->getRowCentre (*s.instrument));
        hand.drag (header);
        hand.up (header);
        pump (100);
        say (count() == before + 1 && clipPlace() == place && audio.getSelectedTrack() == s.instrument, name + "soltado en la cabecera de su pista");

        // Pasar por encima y volver: es un movimiento normal
        hand.down (start);
        hand.drag (start + juce::Point<float> (40.0f, 0.0f));
        hand.drag (header);
        hand.drag (start + juce::Point<float> (0.5f, 0.0f));
        const auto end = start + juce::Point<float> (area->getXForBeat (4.0) - area->getXForBeat (2.0), 0.0f);
        hand.drag (end);
        hand.up (end);
        pump (100);
        say (count() == before + 1 && std::abs (s.clip->getPosition().getStart().inSeconds() - 1.5) < 1.0e-6 && s.clip->getTrack() == s.clips,
             name + fmt ("si vuelve al arreglo, solo se mueve (a %.3f s)", s.clip->getPosition().getStart().inSeconds()));
        s.clip->setStart (te::TimePosition::fromSeconds (0.5), false, true);
        pump();

        // Granite no tiene ventana: todo está en su módulo. La de Chameleon se prueba en SelfTestChameleon.cpp
        if (juce::String (type) == granite::Granite::xmlTypeName || juce::String (type) == chameleon::Chameleon::xmlTypeName) continue;
        const auto openWindow = [&]
        {
            keep->showWindowExplicitly();
            juce::Component* editor = nullptr;
            waitFor ([&]
            {
                for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i)
                    if (auto* c = juce::Desktop::getInstance().getComponent (i); c != &window && c->isShowing())
                        if (auto* t = findChild<AudioDropTarget> (*c))
                            editor = dynamic_cast<juce::Component*> (t);
                return editor != nullptr;
            }, 3000);
            return editor;
        };

        if (auto* synth = dynamic_cast<origin2::Origin2*> (s.plugin))
        {
            // Su ventana no es una página: se suelta en OSC C, que es el que se ilumina, y va a sus granos
            if (auto* editor = openWindow())
            {
                editor->getTopLevelComponent()->setAlwaysOnTop (true);
                editor->getTopLevelComponent()->setTopLeftPosition (0, 30);
                pump (300);
                s.clip->setGainDB (-3.0f);
                AudioPiece other;
                clipaudio::readClip (*s.clip, other);
                const juce::Point<int> inside (900, 200);
                say (bringToFront (*editor, inside), name + txt ("ninguna otra ventana tapa la suya"));
                const auto over = inArea (*editor, inside);
                hand.down (start);
                hand.drag (start + juce::Point<float> (40.0f, 0.0f));
                hand.drag (over);
                pump (200);
                picture (*editor, folder.getChildFile ("arrastrar_ORIGIN 2_ventana.png"));
                hand.up (over);
                pump (200);
                say (synth->getTextureId (2).startsWith (other.makeId()) && ! synth->getTextureId (1).startsWith (other.makeId()), name + "soltado en su ventana, encima de OSC C");
                keep->windowState->closeWindowExplicitly();
                pump (200);
            }
            else say (false, name + txt ("abrir su ventana"));
            continue;
        }

       #if JUCE_WEB_BROWSER
        // En su ventana, con la página abierta
        if (auto* editor = openWindow())
        {
            const auto screen = testScreen();
            editor->setSize (juce::jmin (editor->getWidth(), screen.getWidth() - 40), juce::jmin (editor->getHeight(), screen.getHeight() - 90));
            editor->getTopLevelComponent()->setAlwaysOnTop (true);
            editor->getTopLevelComponent()->setTopLeftPosition (0, 30);   // en pantallas pequeñas no cabe entera
            const auto opened = juce::Time::getMillisecondCounter();
            const bool loaded = waitFor ([&] { return (bool) editor->getProperties()["pageReady"]; }, 30000);
            say (loaded, name + fmt ("su página carga (%d ms)", (int) (juce::Time::getMillisecondCounter() - opened)));   // la primera vez tarda más
            pump (700);
            s.clip->setGainDB (-3.0f);                              // otro trozo: otro identificador
            AudioPiece other;
            clipaudio::readClip (*s.clip, other);
            // En la de Grillo, sobre su pad 10 (está a la izquierda): entra ahí y no en el sonido elegido
            const auto inside = g != nullptr ? juce::Point<int> (juce::roundToInt (editor->getWidth() * 0.1), juce::roundToInt (editor->getHeight() * 0.63))
                              : pe != nullptr ? padInPage (*editor, 2)
                                             : editor->getLocalBounds().getCentre();
            say (bringToFront (*editor, inside), name + txt ("ninguna otra ventana tapa la suya"));
            const auto over = inArea (*editor, inside);

            // Mientras se suelta, la página no deja de mandar cambios de su bombo: no deben borrar la capa nueva
            if (k != nullptr)
                if (auto* web = findChild<juce::WebBrowserComponent> (*editor))
                    web->evaluateJavascript ("(() => { let i = 0; const t = setInterval(() => { App.K.parts[0].vol = -3 - (++i % 50) / 100; App.touch(); if (i > 400) clearInterval(t); }, 5); })()");
            hand.down (start);
            hand.drag (start + juce::Point<float> (40.0f, 0.0f));
            hand.drag (over);
            pump (300);
            hand.up (over);
            waitFor ([&] { return own().contains (other.makeId()); }, 3000);
            const auto ids = own();
            say (ids.contains (other.makeId()), name + "soltado en su ventana");

            // La página recibe la capa nueva y no la pisa con lo que tenía
            pump (2500);
            say (own().contains (other.makeId()), name + txt ("su página se queda con ella"));
            if (g != nullptr)
                say (juce::JSON::parse (g->getProject())["sounds"][9]["zones"][0]["sid"].toString() == other.makeId() && g->getSelected() == 9, name + txt ("en el pad de debajo del ratón"));

            if (pe != nullptr)
                say (inPad (2, other.makeId()) && pe->getSelectedPad() == 2, name + txt ("en el pad de la página que hay debajo del ratón"));

            keep->windowState->closeWindowExplicitly();
            pump (200);
        }
        else
            say (false, name + txt ("abrir su ventana"));
       #endif
    }
}
}
