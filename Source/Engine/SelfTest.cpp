/*
    Autoprueba de Valley S.  (Valley S.exe --selftest <carpeta>)

    Crea un proyecto con de todo, lo guarda, lo vuelve a abrir y comprueba que no
    se ha perdido nada. Después exporta a WAV (y a MP3 si está disponible).
    Escribe el resultado en la consola y sale con código 0 si todo fue bien.
*/

#include "AudioEngine.h"
#include "Comping.h"
#include "Exporter.h"
#include "Loudness.h"
#include "Effects/Effects.h"
#include "Kick/Kickopotamus.h"
#include "SelfTestArrange.h"
#include <iostream>

namespace valley
{

namespace
{
    class SelfTest  : private juce::Timer
    {
    public:
        explicit SelfTest (juce::File dir)  : folder (dir)
        {
            folder.createDirectory();
            juce::MessageManager::callAsync ([this] { run(); });
        }

    private:
        juce::File folder;
        std::unique_ptr<AudioEngine> audio;
        std::unique_ptr<Exporter> exporter;
        int failures = 0;
        bool exportDone = false;
        juce::String exportError;

        void check (bool ok, const juce::String& what)
        {
            std::cout << (ok ? "  OK    " : "  FALLO ") << what.toStdString() << std::endl;

            if (! ok)
                ++failures;
        }

        SelfTestCheck checker()    { return [this] (bool ok, const juce::String& what) { check (ok, what); }; }

        void run()
        {
            std::cout << "== Autoprueba de Valley S. ==" << std::endl;
            audio = std::make_unique<AudioEngine>();

            // VALLEY_SIN_TARJETA=1: como en GitHub, que no tiene tarjeta de sonido
            if (juce::SystemStats::getEnvironmentVariable ("VALLEY_SIN_TARJETA", {}).isNotEmpty())
            {
                audio->getDeviceManager().closeAudioDevice();
                audio->refreshAudioReport();   // la ventana principal avisa de que no hay audio, como allí
            }

            // VALLEY_SELFTEST_SOLO=kick, caja, percu, grillo, muestras, arrastrar, calidad, pistas, fundidos, warp, cortar, manejar, caras, topobajo, granite, chameleon, origin o insertados: solo esas pruebas (para ir más rápido mientras se trabaja en ello)
            const auto only = juce::SystemStats::getEnvironmentVariable ("VALLEY_SELFTEST_SOLO", {});

            if (only.isNotEmpty())
            {
                if (only == "kick")          runKickTests();
                else if (only == "caja")     runCajaTests (*audio, folder, checker());
                else if (only == "percu")    runPercuTests (*audio, folder, checker());
                else if (only == "grillo")   runGrilloTests (*audio, folder, checker());
                else if (only == "muestras") runSampleTests (*audio, folder, checker());
                else if (only == "arrastrar") runDropTests (*audio, folder, checker());
                else if (only == "calidad")  runQualityTests();
                else if (only == "pistas")   runTrackDragTests (*audio, folder, checker());
                else if (only == "fundidos") runFadeTests (*audio, folder, checker());
                else if (only == "warp")     runWarpTests (*audio, folder, checker());
                else if (only == "cortar")   runCutTests (*audio, folder, checker());
                else if (only == "manejar")  runUseTests (*audio, folder, checker());
                else if (only == "caras")    runFaceTests (*audio, folder, checker());
                else if (only == "topobajo") runTopobajoTests (*audio, folder, checker());
                else if (only == "granite")  runGraniteTests (*audio, folder, checker());
                else if (only == "chameleon") runChameleonTests (*audio, folder, checker());
                else if (only == "origin")   runOrigin2Tests (*audio, folder, checker());
                else if (only == "insertados") runInsertTests (*audio, folder, checker());
                else                         check (false, "VALLEY_SELFTEST_SOLO: no hay pruebas con ese nombre");

                std::cout << (failures == 0 ? "== TODO BIEN ==" : "== HAY FALLOS ==") << std::endl;
                audio.reset();
                juce::JUCEApplicationBase::getInstance()->setApplicationReturnValue (failures == 0 ? 0 : 1);
                juce::JUCEApplicationBase::quit();
                return;
            }

            auto& edit = audio->getEdit();
            auto& tempo = edit.tempoSequence;

            // --- Construye un proyecto ---
            audio->setBpm (97.0);
            audio->setTimeSignature ("3/4");
            audio->setCycleRange ({ te::BeatPosition::fromBeats (3.0), te::BeatPosition::fromBeats (9.0) });
            audio->setCycleOn (true);
            audio->setMetronomeOn (true);

            auto* track2 = audio->addInstrumentTrack();
            auto* track1 = audio->getTracks().getFirst();
            track1->setName ("Bajo");

            // --- Modo automatización y «último parámetro tocado» ---
            {
                te::AutomatableParameter* touched = nullptr;
                audio->onParameterTouched = [&touched] (te::AutomatableParameter& p) { touched = &p; };
                audio->setAutomationMode (true);
                check (edit.getAutomationRecordManager().isWritingAutomation(), "modo automatización: escribe automatización");

                auto params = AudioEngine::getTrackParameters (*track2);
                te::AutomatableParameter* cutoff = nullptr;

                for (auto* p : params)
                    if (p->paramID == "filterFreq")
                        cutoff = p;

                check (params.size() > 5 && cutoff != nullptr, "parámetros de la pista");

                if (cutoff != nullptr)
                {
                    audio->beginParameterGesture (*cutoff);
                    audio->endParameterGesture (*cutoff);
                    check (touched == cutoff && audio->getLastTouchedParameter() == cutoff
                             && AudioEngine::getTrackOf (*cutoff) == track2, "último parámetro tocado");
                    check (AudioEngine::getParameterDisplayName (*cutoff).endsWith (txt ("Filter Cutoff")), "nombre del parámetro");
                }

                if (auto* vp = track2->getVolumePlugin())
                    check (AudioEngine::getParameterDisplayName (*vp->volParam) == txt ("Track Volume"), "nombre del volumen de pista");

                audio->setAutomationMode (false);
                audio->onParameterTouched = nullptr;
                check (! edit.getAutomationRecordManager().isWritingAutomation(), "modo automatización desactivado");
            }

            if (auto* vp = track1->getVolumePlugin())
                vp->setVolumeDb (-6.0f);

            auto clip = track1->insertMIDIClip ("Mi clip", tempo.toTime (te::BeatRange (te::BeatPosition::fromBeats (3.0),
                                                                                       te::BeatDuration::fromBeats (6.0))), nullptr);
            auto& seq = clip->getSequence();
            seq.addNote (48, te::BeatPosition::fromBeats (0.0), te::BeatDuration::fromBeats (1.0), 100, 0, nullptr);
            seq.addNote (55, te::BeatPosition::fromBeats (1.5), te::BeatDuration::fromBeats (0.37), 64, 0, nullptr);
            seq.getNotes()[1]->setMute (true, nullptr);

            // Una toma más
            juce::MidiMessageSequence take;
            take.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 90), tempo.toTime (te::BeatPosition::fromBeats (3.5)).inSeconds());
            take.addEvent (juce::MidiMessage::noteOff (1, 60), tempo.toTime (te::BeatPosition::fromBeats (4.5)).inSeconds());
            take.updateMatchedPairs();
            clip->addTake (take, te::MidiList::NoteAutomationType::none);
            clip->setCurrentTake (0);

            // Cuantización, swing y escala del clip
            auto q = clip->getQuantisation();
            q.setType ("1/4 beat");
            q.setProportion (0.5f);
            clip->setQuantisation (q);
            clip->setGrooveTemplate ("Basic 8th Swing");
            clip->setGrooveStrength (0.4f);
            clip->state.setProperty ("valleyScaleRoot", 2, nullptr);
            clip->state.setProperty ("valleyScaleIndex", 1, nullptr);

            // Automatización del corte del filtro dentro del clip
            te::AutomatableParameter* cutoff = nullptr;

            if (auto* synth = AudioEngine::getInstrumentOf (*track1))
                for (auto* p : synth->getAutomatableParameters())
                    if (p->paramID == "filterFreq")
                        cutoff = p;

            check (cutoff != nullptr, "el sinte tiene corte de filtro");

            if (cutoff != nullptr)
            {
                cutoff->getCurve().addPoint (tempo.toTime (te::BeatPosition::fromBeats (4.0)), 40.0f, 0.0f, nullptr);
                cutoff->getCurve().addPoint (tempo.toTime (te::BeatPosition::fromBeats (7.0)), 110.0f, 0.0f, nullptr);
            }

            // Swing disponible
            check (audio->getEngine().getGrooveTemplateManager().getTemplateNames().contains ("Basic 8th Swing"), "plantillas de swing disponibles");

            // Audio: genera un loop de 2 compases a 100 BPM (golpes cada tiempo) y lo importa
            auto loopFile = folder.getChildFile ("loop100.wav");
            loopSource = loopFile;
            {
                loopFile.deleteFile();
                const double sr = 44100.0, bpm = 100.0;
                const int numSamples = (int) (sr * 60.0 / bpm * 8.0);
                juce::AudioBuffer<float> buf (2, numSamples);
                buf.clear();

                for (int beat = 0; beat < 8; ++beat)
                {
                    auto start = (int) (beat * sr * 60.0 / bpm);

                    for (int i = 0; i < 4000 && start + i < numSamples; ++i)
                    {
                        auto v = std::sin (i * 2.0 * juce::MathConstants<double>::pi * 110.0 / sr) * std::exp (-i / 800.0) * 0.8;
                        buf.setSample (0, start + i, (float) v);
                        buf.setSample (1, start + i, (float) v);
                    }
                }

                juce::WavAudioFormat wav;
                std::unique_ptr<juce::OutputStream> os (loopFile.createOutputStream());
                std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0));

                if (w != nullptr)
                {
                    os.release();
                    w->writeFromAudioSampleBuffer (buf, 0, numSamples);
                }
            }

            auto* audioTrack = audio->addAudioTrack();
            check (audioTrack != nullptr && AudioEngine::isAudioTrack (*audioTrack), "pista de audio");

            if (audioTrack != nullptr)
            {
                auto* wc = audio->importAudio (loopFile, *audioTrack, te::BeatPosition::fromBeats (0.0));
                check (wc != nullptr, "importar audio");

                if (wc != nullptr)
                {
                    auto detected = ClipHelpers::getClipBpm (*wc);
                    std::cout << "        BPM detectado: " << detected << std::endl;
                    check (wc->getAutoTempo(), "warp activado al importar un loop");
                    check (std::abs (detected - 100.0) < 2.0 || std::abs (detected - 200.0) < 4.0 || std::abs (detected - 50.0) < 1.0,
                           "BPM detectado cerca de 100");
                    ClipHelpers::setClipBpm (*wc, 100.0);
                    ClipHelpers::setWarpMode (*wc, ClipHelpers::WarpMode::complex);
                    wc->setPitchChange (3.0f);
                    wc->setGainDB (-3.0f);

                    // A 97 BPM el clip de 8 tiempos debe durar 8 tiempos del proyecto
                    auto lengthBeats = wc->getLengthInBeats().inBeats();
                    std::cout << "        Duración del clip en tiempos: " << lengthBeats << std::endl;
                    check (std::abs (lengthBeats - 8.0) < 0.2, "el loop sigue el tempo del proyecto");

                    auto& wtm = wc->getWarpTimeManager();
                    wc->setWarpTime (true);
                    auto idx = wtm.insertMarker (te::WarpMarker (te::TimePosition::fromSeconds (1.2), te::TimePosition::fromSeconds (1.2)));
                    wtm.moveMarker (idx, te::TimePosition::fromSeconds (1.3));
                    check (wtm.getMarkers().size() >= 1, "marcador de warp");
                }
            }

            // Envolventes de clip de audio, inicio del sample y «warp como loop»
            if (audioTrack != nullptr)
            {
                auto envPlugins = audio->ensureClipEnvelopePlugins (*audioTrack);
                check (envPlugins.size() == 2, "envolventes de clip creadas");
                check (audioTrack->getVolumePlugin() != nullptr
                         && ! audioTrack->getVolumePlugin()->state.hasProperty ("valleyRole"), "el fader de la pista sigue siendo el último");

                if (envPlugins.size() == 2)
                {
                    auto* gainParam = envPlugins[0]->getAutomatableParameters()[0];
                    auto& gc = gainParam->getCurve();
                    gc.addPoint (tempo.toTime (te::BeatPosition::fromBeats (1.0)), 0.2f, 0.0f, nullptr);
                    gc.addPoint (tempo.toTime (te::BeatPosition::fromBeats (5.0)), 0.9f, 0.0f, nullptr);
                }

                // Segundo clip: mismo loop, warp como 4 compases (en 3/4 => 150 BPM), empezando más tarde
                if (auto* wc2 = audio->importAudio (loopFile, *audioTrack, te::BeatPosition::fromBeats (24.0)))
                {
                    ClipHelpers::warpAsBarLoop (*wc2, 4);
                    ClipHelpers::setStartWarpSeconds (*wc2, 0.6);
                    check (std::abs (ClipHelpers::getClipBpm (*wc2) - 150.0) < 1.0, "warp como loop de 4 compases (en 3/4)");
                    check (std::abs (ClipHelpers::getStartWarpSeconds (*wc2) - 0.6) < 0.01, "inicio del sample");
                    wc2->setName ("loop2");

                    // Beats propio con sus ajustes (se comprueban tras reabrir)
                    ClipHelpers::setWarpMode (*wc2, ClipHelpers::WarpMode::beats);
                    auto bp = ClipHelpers::getStretchParams (*wc2);
                    bp.preserveBeats = 0.25;
                    bp.loopMode = 2;
                    bp.envelope = 80.0;
                    ClipHelpers::setStretchParams (*wc2, bp);

                    if (envPlugins.size() == 2)
                        audio->normaliseClipEnvelopes (*audioTrack, *envPlugins[0]->getAutomatableParameters()[0]);
                }
            }

            // Autoguardado con copias
            audio->autosaveNow();
            check (! audio->getAutosaveCopies().isEmpty(), "autoguardado");

            // La automatización se mueve con el clip (de la pista 1 a la 2, 6 tiempos más tarde)
            audio->transferAutomation (*track1, clip->getEditBeatRange(), *track2, 6.0, true);

            // Efectos: Auto Filter en la pista 1 y Limiter en el máster (se comprueban tras reabrir)
            if (auto* af = audio->addEffect (track1->pluginList, "valleyAutoFilter"))
                if (auto* fp = findParam (*af, "freq"))
                    fp->setParameter (500.0f, juce::sendNotificationSync);

            if (auto* lim = audio->addEffect (audio->getMasterPlugins(), "valleyLimiter"))
                if (auto* cp = findParam (*lim, "ceiling"))
                    cp->setParameter (-1.0f, juce::sendNotificationSync);

            {
                auto plugins = track1->pluginList.getPlugins();
                int fxIndex = -1, volIndex = -1;

                for (int i = 0; i < plugins.size(); ++i)
                {
                    if (dynamic_cast<fx::Effect*> (plugins[i].get()) != nullptr)  fxIndex = i;
                    if (plugins[i].get() == track1->getVolumePlugin())             volIndex = i;
                }

                check (fxIndex >= 0 && fxIndex < volIndex, "el efecto va antes del fader");
            }

            // --- Guarda y vuelve a abrir ---
            clip = nullptr;   // el proyecto se va a cerrar: no hay que quedarse con sus clips
            auto file = folder.getChildFile ("autoprueba.valleys");
            file.deleteFile();
            check (te::EditFileOperations (edit).writeToFile (file, false) && file.existsAsFile(), "guardar el proyecto");
            check (audio->openProject (file), "abrir el proyecto guardado");

            auto& e2 = audio->getEdit();
            auto tracks = audio->getTracks();
            check (tracks.size() == 3, "3 pistas (2 de sinte y 1 de audio)");
            check (tracks.size() > 0 && tracks[0]->getName() == "Bajo", "nombre de pista");
            check (std::abs (audio->getBpm() - 97.0) < 0.01, "tempo 97");
            check (audio->getTimeSignature() == "3/4", "compás 3/4");
            check (audio->isCycleOn(), "ciclo activado");
            check (std::abs (audio->getCycleRange().getStart().inBeats() - 3.0) < 0.01, "inicio del ciclo");
            check (audio->isMetronomeOn(), "metrónomo");

            if (tracks.size() == 3)
            {
                check (AudioEngine::isAudioTrack (*tracks[2]) && AudioEngine::getInstrumentOf (*tracks[2]) == nullptr,
                       "la pista de audio sigue sin sinte");

                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (tracks[2]->getClips().getFirst()))
                {
                    check (ClipHelpers::getWarpMode (*wc) == ClipHelpers::WarpMode::complex, "modo de warp guardado");
                    check (std::abs (wc->getPitchChange() - 3.0f) < 0.01f, "transposición guardada");
                    std::cout << "        BPM tras reabrir: " << ClipHelpers::getClipBpm (*wc) << std::endl;
                    check (std::abs (ClipHelpers::getClipBpm (*wc) - 100.0) < 0.1, "BPM del audio guardado");
                    check (wc->getWarpTime() && wc->getWarpTimeManager().getMarkers().size() >= 1, "marcadores de warp guardados");

                    int roles = 0;
                    te::AutomatableParameter* gainParam = nullptr;

                    for (auto* p : tracks[2]->pluginList.getPlugins())
                    {
                        if (p->state.hasProperty ("valleyRole"))
                            ++roles;

                        if (p->state.getProperty ("valleyRole").toString() == "clipGain")
                            gainParam = p->getAutomatableParameters()[0];
                    }

                    check (roles == 2, "envolventes de clip guardadas");
                    // 2 puntos del primer clip + 1 punto neutro al principio del segundo
                    check (gainParam != nullptr && gainParam->getCurve().getNumPoints() == 3, "puntos de la envolvente de ganancia");

                    for (auto* cl : tracks[2]->getClips())
                        if (cl->getName() == "loop2")
                            if (auto* ac = dynamic_cast<te::AudioClipBase*> (cl))
                                check (std::abs (ClipHelpers::getClipBpm (*ac) - 150.0) < 1.0
                                         && std::abs (ClipHelpers::getStartWarpSeconds (*ac) - 0.6) < 0.01, "segundo clip guardado (BPM e inicio)");
                }
                else
                {
                    check (false, "el clip de audio sigue ahí");
                }

                if (auto* vp = tracks[0]->getVolumePlugin())
                    check (std::abs (vp->getVolumeDb() + 6.0f) < 0.1f, "volumen -6 dB");

                {
                    auto fxs = AudioEngine::getEffects (tracks[0]->pluginList);
                    auto* fp = fxs.size() == 1 ? findParam (*fxs[0], "freq") : nullptr;
                    check (fp != nullptr && fxs[0]->getPluginType() == "valleyAutoFilter" && std::abs (fp->getCurrentValue() - 500.0f) < 1.0f,
                           "efecto de pista guardado con su ajuste");

                    auto mfx = AudioEngine::getEffects (audio->getMasterPlugins());
                    auto* cp = mfx.size() == 1 ? findParam (*mfx[0], "ceiling") : nullptr;
                    check (cp != nullptr && std::abs (cp->getCurrentValue() + 1.0f) < 0.01f, "efecto del máster guardado");
                }

                check (AudioEngine::getInstrumentOf (*tracks[0]) != nullptr && AudioEngine::getInstrumentOf (*tracks[1]) != nullptr,
                       "cada pista de sinte conserva su sinte");

                auto* mc = dynamic_cast<te::MidiClip*> (tracks[0]->getClips().getFirst());
                check (mc != nullptr && mc->getName() == "Mi clip", "clip y su nombre");

                if (mc != nullptr)
                {
                    check (mc->getNumTakes (false) == 2, "2 tomas");
                    auto& notes = mc->getSequence().getNotes();
                    check (notes.size() == 2, "2 notas en la toma actual");

                    if (notes.size() == 2)
                    {
                        check (notes[1]->isMute(), "nota silenciada");
                        check (std::abs (notes[1]->getLengthBeats().inBeats() - 0.37) < 0.001, "duración libre de la nota");
                        check (notes[1]->getVelocity() == 64, "velocidad de la nota");
                    }

                    check (mc->getQuantisation().getType (false) == "1/4 beat", "cuantización del clip");
                    check (std::abs (mc->getQuantisation().getProportion() - 0.5f) < 0.01f, "fuerza de cuantización");
                    check (mc->getGrooveTemplate() == "Basic 8th Swing", "swing del clip");
                    check ((int) mc->state.getProperty ("valleyScaleRoot", -1) == 2, "escala del clip");
                }

                auto countPoints = [] (te::AudioTrack& t)
                {
                    int n = 0;

                    if (auto* synth = AudioEngine::getInstrumentOf (t))
                        for (auto* p : synth->getAutomatableParameters())
                            if (p->paramID == "filterFreq")
                                n = p->getCurve().getNumPoints();

                    return n;
                };

                for (auto* t : tracks)
                    for (auto* clip : t->getClips())
                        if (auto* ac = dynamic_cast<te::WaveAudioClip*> (clip); ac != nullptr && ac->getName() == "loop2")
                        {
                            auto bp = ClipHelpers::getStretchParams (*ac);
                            check (ClipHelpers::getWarpMode (*ac) == ClipHelpers::WarpMode::beats
                                     && (int) ac->getTimeStretchMode() == valley::stretch::modeBeats
                                     && std::abs (bp.preserveBeats - 0.25) < 1.0e-6 && bp.loopMode == 2
                                     && std::abs (bp.envelope - 80.0) < 1.0e-6,
                                   "modo Beats propio y sus ajustes guardados");
                        }

                check (countPoints (*tracks[0]) == 2, "automatización guardada");
                check (countPoints (*tracks[1]) == 2, "automatización copiada con el clip");
            }

            juce::ignoreUnused (e2);

            // --- Exporta ---
            exporter = std::make_unique<Exporter> (audio->getEdit());
            ExportSettings s;
            s.range = ExportSettings::Range::song;
            exporter->start (folder.getChildFile ("autoprueba.wav"), s, [this] (juce::String err)
            {
                exportError = err;
                exportDone = true;
            });

            startTimer (100);
        }

        //==============================================================================
        // Modos de warp propios: se exporta el mismo loop con cada uno y se mide
        struct StretchCase
        {
            ClipHelpers::WarpMode mode;
            float semitones;
            juce::String name;
            bool looped = false;     // clip en bucle y alargado a 3 vueltas
            bool tone = false;       // tono sostenido: la costura del bucle no debe notarse
            int hits = 6;            // golpes que se comprueban (cada 0,8 s)
        };

        std::vector<StretchCase> stretchCases;
        size_t stretchIndex = 0;
        bool inStretchTests = false;
        juce::File loopSource;

        void startStretchTests()
        {
            inStretchTests = true;
            stretchCases = { { ClipHelpers::WarpMode::beats, 0.0f, "Beats" },
                             { ClipHelpers::WarpMode::texture, 0.0f, "Texture" },
                             { ClipHelpers::WarpMode::tones, 0.0f, "Tones" },
                             { ClipHelpers::WarpMode::tones, 12.0f, "Tones +12" },
                             { ClipHelpers::WarpMode::complexPro, 0.0f, "Complex Pro" },
                             { ClipHelpers::WarpMode::complexPro, 12.0f, "Complex Pro +12" },
                             { ClipHelpers::WarpMode::beats, 0.0f, "Beats en bucle", true, false, 24 },
                             { ClipHelpers::WarpMode::texture, 0.0f, "Texture en bucle", true, false, 24 },
                             { ClipHelpers::WarpMode::tones, 0.0f, "Tones en bucle", true, false, 24 },
                             { ClipHelpers::WarpMode::complexPro, 0.0f, "Complex Pro en bucle", true, false, 24 },
                             { ClipHelpers::WarpMode::complexPro, 0.0f, "Complex Pro: costura del bucle", true, true, 0 },
                             { ClipHelpers::WarpMode::texture, 0.0f, "Texture: costura del bucle", true, true, 0 },
                             { ClipHelpers::WarpMode::tones, 0.0f, "Tones: costura del bucle", true, true, 0 } };
            stretchIndex = 0;

            audio->newProject();
            audio->setBpm (75.0);
            audio->setTimeSignature ("4/4");
            auto* track = audio->addAudioTrack();
            auto* clip = track != nullptr ? audio->importAudio (loopSource, *track, te::BeatPosition()) : nullptr;
            check (clip != nullptr, "modos propios: clip de prueba");

            if (clip == nullptr)
            {
                finishAll();
                return;
            }

            ClipHelpers::setClipBpm (*clip, 100.0);
            startNextStretchCase();
        }

        te::WaveAudioClip* getStretchClip()
        {
            for (auto* t : audio->getTracks())
                for (auto* c : t->getClips())
                    if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                        return wc;

            return nullptr;
        }

        /** Tono sostenido de 8 tiempos a 100 BPM que empalma exacto consigo mismo (1056 ciclos de 220 Hz). */
        juce::File makeToneLoop()
        {
            auto f = folder.getChildFile ("tono100.wav");
            f.deleteFile();
            const double sr = 44100.0;
            const int numSamples = (int) (sr * 4.8);
            juce::AudioBuffer<float> buf (2, numSamples);

            for (int i = 0; i < numSamples; ++i)
            {
                const double t = i / sr;
                const auto v = (float) (0.4 * std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * t));
                buf.setSample (0, i, v);
                buf.setSample (1, i, v);
            }

            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0));

            if (w != nullptr)
            {
                os.release();
                w->writeFromAudioSampleBuffer (buf, 0, numSamples);
            }

            return f;
        }

        /** 8 tiempos a 100 BPM con un golpe en cada corchea. */
        juce::File makeEighthsLoop()
        {
            auto f = folder.getChildFile ("corcheas100.wav");
            f.deleteFile();
            const double sr = 44100.0;
            const int numSamples = (int) (sr * 4.8);
            juce::AudioBuffer<float> buf (2, numSamples);
            buf.clear();

            for (int k = 0; k < 16; ++k)
            {
                const int start = (int) std::lround (k * 0.3 * sr);

                for (int i = 0; i < 3000 && start + i < numSamples; ++i)
                {
                    const auto v = (float) (std::sin (i * 2.0 * juce::MathConstants<double>::pi * 110.0 / sr) * std::exp (-i / 600.0) * 0.8);
                    buf.setSample (0, start + i, v);
                    buf.setSample (1, start + i, v);
                }
            }

            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0));

            if (w != nullptr)
            {
                os.release();
                w->writeFromAudioSampleBuffer (buf, 0, numSamples);
            }

            return f;
        }

        void startNextStretchCase()
        {
            if (stretchIndex < stretchCases.size() && stretchCases[stretchIndex].tone
                && (stretchIndex == 0 || ! stretchCases[stretchIndex - 1].tone))
            {
                // Proyecto nuevo con el tono sostenido
                audio->newProject();
                audio->setBpm (75.0);
                audio->setTimeSignature ("4/4");

                if (auto* track = audio->addAudioTrack())
                    if (auto* c = audio->importAudio (makeToneLoop(), *track, te::BeatPosition()))
                        ClipHelpers::setClipBpm (*c, 100.0);
            }

            auto* clip = getStretchClip();

            if (stretchIndex >= stretchCases.size() || clip == nullptr)
            {
                startEffectTests();
                return;
            }

            const auto& sc = stretchCases[stretchIndex];

            // Bucle de los 8 tiempos del archivo y el clip alargado a tres vueltas (24 tiempos a 75 BPM)
            if (sc.looped && ! clip->isLooping())
            {
                clip->setAutoTempo (true);
                clip->setLoopRangeBeats ({ te::BeatPosition(), te::BeatDuration::fromBeats (8.0) });
                clip->setEnd (te::TimePosition::fromSeconds (19.2), false);
            }

            ClipHelpers::setWarpMode (*clip, sc.mode);
            clip->setPitchChange (sc.semitones);

            // Para medir el tono puro: sin conservar formantes (con un seno solo, conservarlos lo atenúa)
            auto p = ClipHelpers::getStretchParams (*clip);
            p.formants = sc.semitones != 0.0f ? 0.0 : 100.0;
            p.flux = sc.tone ? 0.0 : 20.0;   // con un seno puro, el azar de Flux hace batidos propios (no es la costura)
            ClipHelpers::setStretchParams (*clip, p);

            exportDone = false;
            exportError = {};
            exporter = std::make_unique<Exporter> (audio->getEdit());
            ExportSettings es;
            es.range = ExportSettings::Range::song;
            es.sampleRate = 44100.0;
            exporter->start (folder.getChildFile ("estirado" + juce::String ((int) stretchIndex) + ".wav"), es, [this] (juce::String err)
            {
                exportError = err;
                exportDone = true;
            });
        }

        /** Golpes del loop (cada tiempo a 100 BPM) exportados a 75 BPM: deben caer cada 0,8 s. */
        void checkStretchResult()
        {
            const auto& sc = stretchCases[stretchIndex];
            auto file = folder.getChildFile ("estirado" + juce::String ((int) stretchIndex) + ".wav");
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (file));
            check (exportDone && exportError.isEmpty() && r != nullptr, sc.name + ": exportar");

            if (r == nullptr)
                return;

            juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, b.getNumSamples(), 0, true, true);
            const double sr = r->sampleRate;
            const float* x = b.getReadPointer (0);
            const int n = b.getNumSamples();

            double sum = 0.0;

            for (int i = 0; i < n; ++i)
                sum += (double) x[i] * x[i];

            const double rms = std::sqrt (sum / std::max (1, n));
            check (rms > 0.02, sc.name + juce::String::formatted (": suena (RMS %.3f)", rms));

            if (sc.looped)
                check (n > (int) (sr * 19.0), sc.name + juce::String::formatted (": dura las 3 vueltas (%.1f s)", n / sr));

            // Tono sostenido en bucle: el nivel no puede caer en las costuras (cada 6,4 s)
            if (sc.tone)
            {
                const int blk = (int) (sr * 0.01);
                std::vector<double> lv;

                const int last = std::min (n, (int) (sr * 18.9));   // el clip acaba a los 19,2 s (luego viene la cola)

                for (int i = (int) (sr * 0.3); i + blk < last; i += blk)
                {
                    double e = 0.0;

                    for (int j = 0; j < blk; ++j)
                        e += (double) x[i + j] * x[i + j];

                    lv.push_back (std::sqrt (e / blk));
                }

                if (! lv.empty())
                {
                    auto sorted = lv;
                    std::sort (sorted.begin(), sorted.end());
                    const double median = std::max (1.0e-9, sorted[sorted.size() / 2]);
                    const double worst = 20.0 * std::log10 (std::max (1.0e-9, sorted.front()) / median);
                    check (worst > -2.0, sc.name + fmt (": sin bajón al dar la vuelta (peor %.1f dB)", worst));
                }

                return;
            }

            // Golpes: la energía (bloques de 1 ms) supera el 20 % del máximo tras un tramo tranquilo
            const int block = (int) (sr * 0.001);
            std::vector<float> env;

            for (int i = 0; i + block <= n; i += block)
            {
                double e = 0.0;

                for (int j = 0; j < block; ++j)
                    e += (double) x[i + j] * x[i + j];

                env.push_back ((float) std::sqrt (e / block));
            }

            const float peak = env.empty() ? 0.0f : *std::max_element (env.begin(), env.end());
            std::vector<double> hits;
            int quiet = 1000;

            for (size_t i = 0; i < env.size(); ++i)
            {
                if (env[i] > 0.2f * peak && quiet > 150)
                {
                    hits.push_back ((double) i * block / sr);
                    quiet = 0;
                }
                else if (env[i] < 0.05f * peak)
                {
                    ++quiet;
                }
            }

            const double tolerance = sc.mode == ClipHelpers::WarpMode::texture || sc.mode == ClipHelpers::WarpMode::tones ? 0.030 : 0.012;
            int good = 0, expected = 0;
            double worst = 0.0;

            for (int k = 0; k < sc.hits; ++k)
            {
                const double t = k * 0.8;
                ++expected;
                double best = 1.0e9;

                for (auto h : hits)
                    best = std::min (best, std::abs (h - t));

                worst = std::max (worst, best);

                if (best < tolerance)
                    ++good;
            }

            check (good == expected, sc.name + fmt (": golpes a tiempo a 75 BPM (peor desvío %.1f ms)", worst * 1000.0));

            // Con +12 semitonos el tono de 110 Hz tiene que pasar a 220 Hz
            if (sc.semitones != 0.0f)
            {
                const int order = 15, size = 1 << order;
                const int start = (int) (sr * 0.81);   // justo después de un golpe

                if (start + size < n)
                {
                    juce::dsp::FFT fft (order);
                    std::vector<float> data ((size_t) (2 * size), 0.0f);

                    for (int i = 0; i < size; ++i)
                        data[(size_t) i] = x[start + i] * (float) (0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * i / size));

                    fft.performFrequencyOnlyForwardTransform (data.data(), true);
                    int bestBin = 1;

                    for (int k = 1; k < size / 2; ++k)
                        if (data[(size_t) k] > data[(size_t) bestBin])
                            bestBin = k;

                    const double freq = bestBin * sr / size;
                    check (std::abs (freq - 220.0) < 9.0, sc.name + juce::String::formatted (": tono a %.1f Hz (esperado 220)", freq));
                }
            }
        }

        //==============================================================================
        // Efectos: se exporta un tono con cada efecto y se mide lo que debe hacer
        static te::AutomatableParameter* findParam (te::Plugin& p, const juce::String& id)
        {
            for (auto* param : p.getAutomatableParameters())
                if (param->paramID == id)
                    return param;

            return nullptr;
        }

        struct EffectStats
        {
            double rmsL = 0, rmsR = 0, peak = 0, h3 = -200, modulation = 1;
            bool finite = true;
        };

        struct EffectCase
        {
            juce::String name;
            juce::String type;                                   // vacío = referencia sin efecto
            std::vector<std::pair<juce::String, float>> params;
            std::function<juce::String (EffectStats&)> verify;   // devuelve el problema (vacío si va bien)
        };

        std::vector<EffectCase> effectCases;
        size_t effectIndex = 0;
        bool inEffectTests = false;
        double refRms = 0.0;

        /** Reposo en silencio: el Delay no corta sus repeticiones, se duerme tras la cola y despierta con sonido. */
        void checkSleepOnSilence()
        {
            auto* t = audio->addAudioTrack();
            auto* fxp = t != nullptr ? dynamic_cast<fx::Effect*> (audio->addEffect (t->pluginList, "valleyDelay")) : nullptr;
            check (fxp != nullptr, "reposo: crear Delay");

            if (fxp == nullptr)
                return;

            auto& d = *fxp;
            auto set = [&d] (int i, float v) { d.getParam (i).setParameter (v, juce::dontSendNotification); };
            set (0, 0.0f); set (3, 500.0f); set (4, 500.0f); set (5, 0.0f); set (7, 0.0f); set (11, 100.0f);

            const double sr = 48000.0;
            const int bs = 512;
            d.baseClassInitialise ({ te::TimePosition(), sr, bs });
            juce::AudioBuffer<float> b (2, bs);
            double tPos = 0.0;

            auto block = [&] (bool tone)
            {
                for (int i = 0; i < bs; ++i)
                {
                    const float v = tone ? 0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * (tPos + i / sr)) : 0.0f;
                    b.setSample (0, i, v);
                    b.setSample (1, i, v);
                }

                te::PluginRenderContext rc (&b, 0, bs, nullptr, 0.0,
                                            { te::TimePosition::fromSeconds (tPos), te::TimePosition::fromSeconds (tPos + bs / sr) },
                                            true, false, false, false);
                d.applyToBuffer (rc);
                tPos += bs / sr;
                return std::max (b.getMagnitude (0, 0, bs), b.getMagnitude (1, 0, bs));
            };

            for (int k = 0; k < 10; ++k)
                block (true);

            float echo = 0.0f;
            for (int k = 0; k < 75; ++k)   // ~0,8 s de silencio: llega la repetición de 500 ms
                echo = std::max (echo, block (false));

            check (echo > 0.1f && ! d.isSleeping(), fmt ("reposo: la repetición del Delay no se corta (%.3f)", echo));

            for (int k = 0; k < 500; ++k)  // ~5,3 s más: pasa la cola y se duerme
                block (false);

            check (d.isSleeping(), "reposo: el Delay se duerme tras su cola");

            float wake = 0.0f;
            for (int k = 0; k < 60; ++k)   // vuelve el sonido: despierta y suena la repetición
                wake = std::max (wake, block (k < 5));

            check (! d.isSleeping() && wake > 0.1f, juce::String::formatted ("reposo: despierta con sonido (%.3f)", wake));

            d.baseClassDeinitialise();
            audio->deleteTrack (t);
        }

        /** Girar un mando de golpe no hace clic: el cambio se reparte en unos milisegundos (sin "zipper"). */
        void checkParameterSmoothing()
        {
            auto* t = audio->addAudioTrack();
            auto* fxp = t != nullptr ? dynamic_cast<fx::Effect*> (audio->addEffect (t->pluginList, "valleySaturator")) : nullptr;
            check (fxp != nullptr, "suavizado: crear Saturator");

            if (fxp == nullptr)
                return;

            auto& d = *fxp;
            auto set = [&d] (int i, float v) { d.getParam (i).setParameter (v, juce::dontSendNotification); };
            set (0, 0.0f); set (1, 5.0f); set (2, 0.0f); set (3, 0.0f); set (4, 0.0f); set (5, 100.0f);   // curva digital: ganancia limpia

            const double sr = 48000.0;
            const int bs = 512;
            d.baseClassInitialise ({ te::TimePosition(), sr, bs });
            juce::AudioBuffer<float> b (2, bs);
            double tPos = 0.0;
            float last = 0.0f, worstJump = 0.0f;

            auto block = [&]
            {
                for (int i = 0; i < bs; ++i)
                {
                    const float v = 0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * (tPos + i / sr));
                    b.setSample (0, i, v);
                    b.setSample (1, i, v);
                }

                te::PluginRenderContext rc (&b, 0, bs, nullptr, 0.0,
                                            { te::TimePosition::fromSeconds (tPos), te::TimePosition::fromSeconds (tPos + bs / sr) },
                                            false, false, false, false);
                d.applyToBuffer (rc);
                tPos += bs / sr;

                for (int i = 0; i < bs; ++i)
                {
                    const float y = b.getSample (0, i);
                    worstJump = std::max (worstJump, std::abs (y - last));
                    last = y;
                }

                return b.getMagnitude (0, 0, bs);
            };

            for (int k = 0; k < 10; ++k)
                block();

            worstJump = 0.0f;
            set (2, -24.0f);   // de 0 a -24 dB de golpe, a media onda

            float settled = 0.0f;
            for (int k = 0; k < 12; ++k)
                settled = block();

            // La onda sola cambia como mucho 0,5·2π·220/48000 = 0,014 por muestra; un salto seco serían ~0,45
            check (worstJump < 0.06f, fmt ("suavizado: bajar 24 dB de golpe no hace clic (mayor salto %.3f; sin suavizar ~0,45)", worstJump));
            check (std::abs (settled - 0.5f * 0.0631f) < 0.004f, fmt ("suavizado: llega al valor pedido (%.4f, esperado 0,0316)", settled));

            d.baseClassDeinitialise();
            audio->deleteTrack (t);
        }

        void startEffectTests()
        {
            checkSleepOnSilence();
            checkParameterSmoothing();
            inStretchTests = false;
            inEffectTests = true;
            effectIndex = 0;

            effectCases = {
                { "referencia", {}, {}, [] (EffectStats& s) { return s.rmsL > 0.2 ? juce::String() : juce::String::formatted ("RMS %.3f", s.rmsL); } },
                { "Utility -6 dB", "valleyUtility", { { "gain", -6.0f } }, [this] (EffectStats& s)
                    { const double r = s.rmsL / refRms; return std::abs (r - 0.501) < 0.03 ? juce::String() : fmt ("relación %.3f", r); } },
                { "Utility panorama a la derecha", "valleyUtility", { { "pan", 100.0f } }, [this] (EffectStats& s)
                    { return s.rmsL < 0.01 * refRms && std::abs (s.rmsR / refRms - 1.0) < 0.05 ? juce::String()
                                 : juce::String::formatted ("I %.3f D %.3f", s.rmsL / refRms, s.rmsR / refRms); } },
                { "Limiter no pasa del techo", "valleyLimiter", { { "gain", 12.0f }, { "ceiling", -6.0f } }, [this] (EffectStats& s)
                    { return s.peak <= 0.5013 && s.rmsL > refRms * 1.05 ? juce::String() : juce::String::formatted ("pico %.4f RMS %.3f", s.peak, s.rmsL / refRms); } },
                { "Gate cierra bajo el umbral", "valleyGate", { { "threshold", -3.0f } }, [this] (EffectStats& s)
                    { return s.rmsL < 0.02 * refRms ? juce::String() : juce::String::formatted ("RMS %.3f", s.rmsL / refRms); } },
                { "Gate abre sobre el umbral", "valleyGate", { { "threshold", -20.0f } }, [this] (EffectStats& s)
                    { return s.rmsL > 0.95 * refRms ? juce::String() : juce::String::formatted ("RMS %.3f", s.rmsL / refRms); } },
                { "Redux a 3 bits", "valleyRedux", { { "bits", 3.0f } }, [this] (EffectStats& s)
                    { return s.rmsL > 0.5 * refRms && s.h3 > -40.0 ? juce::String() : juce::String::formatted ("RMS %.3f h3 %.1f dB", s.rmsL / refRms, s.h3); } },
                { "Overdrive satura", "valleyOverdrive", { { "drive", 100.0f } }, [] (EffectStats& s)
                    { return s.h3 > -25.0 && s.rmsL > 0.05 ? juce::String() : juce::String::formatted ("h3 %.1f dB RMS %.3f", s.h3, s.rmsL); } },
                { "Auto Filter recorta encima del corte", "valleyAutoFilter", { { "freq", 100.0f }, { "res", 0.0f } }, [this] (EffectStats& s)
                    { return s.rmsL < 0.4 * refRms && s.rmsL > 0.05 * refRms ? juce::String() : juce::String::formatted ("RMS %.3f", s.rmsL / refRms); } },
                { "Chorus-Ensemble", "valleyChorus", { { "mode", 1.0f } }, [this] (EffectStats& s)
                    { return s.rmsL > 0.3 * refRms ? juce::String() : juce::String::formatted ("RMS %.3f", s.rmsL / refRms); } },
                { "Phaser-Flanger", "valleyPhaser", {}, [this] (EffectStats& s)
                    { return s.rmsL > 0.2 * refRms ? juce::String() : juce::String::formatted ("RMS %.3f", s.rmsL / refRms); } },
                { "Flanger", "valleyPhaser", { { "mode", 1.0f }, { "feedback", 60.0f } }, [this] (EffectStats& s)
                    { return s.rmsL > 0.1 * refRms ? juce::String() : juce::String::formatted ("RMS %.3f", s.rmsL / refRms); } },
                { "Auto Pan modula", "valleyAutoPan", { { "sync", 0.0f }, { "rate", 4.0f } }, [] (EffectStats& s)
                    { return s.modulation > 4.0 ? juce::String() : fmt ("modulación %.1f", s.modulation); } },
                { "Tuner deja pasar el sonido", "valleyTuner", {}, [this] (EffectStats& s)
                    { return std::abs (s.rmsL / refRms - 1.0) < 0.01 ? juce::String() : juce::String::formatted ("RMS %.3f", s.rmsL / refRms); } },
                { "EQ Eight sin tocar no cambia el sonido", "valleyEqEight", {}, [this] (EffectStats& s)
                    { return std::abs (s.rmsL / refRms - 1.0) < 0.03 ? juce::String() : fmt ("relación %.3f", s.rmsL / refRms); } },
                { "EQ Eight campana +6 dB en 220 Hz", "valleyEqEight", { { "b3freq", 220.0f }, { "b3gain", 6.0f }, { "b3q", 1.0f } }, [this] (EffectStats& s)
                    { const double r = s.rmsL / refRms; return r > 1.85 && r < 2.15 ? juce::String() : fmt ("relación %.3f", r); } },
                { "EQ Eight corte de graves a 1 kHz", "valleyEqEight", { { "b1on", 1.0f }, { "b1freq", 1000.0f } }, [this] (EffectStats& s)
                    { return s.rmsL < 0.03 * refRms ? juce::String() : juce::String::formatted ("RMS %.3f", s.rmsL / refRms); } },
                { "Compressor comprime", "valleyCompressor", { { "threshold", -30.0f }, { "ratio", 10.0f } }, [this] (EffectStats& s)
                    { return s.rmsL < 0.5 * refRms && s.rmsL > 0.02 * refRms && s.finite ? juce::String() : juce::String::formatted ("RMS %.3f", s.rmsL / refRms); } },
                { "Glue Compressor comprime", "valleyGlue", { { "threshold", -30.0f }, { "ratio", 2.0f } }, [this] (EffectStats& s)
                    { return s.rmsL < 0.6 * refRms && s.rmsL > 0.02 * refRms && s.finite ? juce::String() : juce::String::formatted ("RMS %.3f", s.rmsL / refRms); } },
                { "Delay repite el sonido", "valleyDelay", { { "mix", 100.0f }, { "feedback", 0.0f }, { "filter", 0.0f } }, [this] (EffectStats& s)
                    { const double r = s.rmsL / refRms; return r > 0.8 && r < 1.2 ? juce::String() : fmt ("relación %.3f", r); } },
                { "Saturator satura", "valleySaturator", { { "drive", 24.0f } }, [] (EffectStats& s)
                    { return s.h3 > -30.0 && s.rmsL > 0.05 && s.finite ? juce::String() : juce::String::formatted ("h3 %.1f dB RMS %.3f", s.h3, s.rmsL); } },
                { "Transient no cambia un tono continuo", "valleyTransient", { { "attack", 100.0f }, { "sustain", 50.0f } }, [this] (EffectStats& s)
                    { const double r = s.rmsL / refRms; return r > 0.8 && r < 1.3 && s.finite ? juce::String() : fmt ("relación %.3f", r); } },
                { "groove", "", {}, {} },   // último: groove en un clip de audio (proyecto propio)
            };

            audio->newProject();
            audio->setBpm (100.0);
            audio->setTimeSignature ("4/4");

            if (auto* track = audio->addAudioTrack())
                if (auto* c = audio->importAudio (folder.getChildFile ("tono100.wav"), *track, te::BeatPosition()))
                {
                    ClipHelpers::setClipBpm (*c, 100.0);
                    ClipHelpers::setWarpMode (*c, ClipHelpers::WarpMode::complexPro);
                    checkUnlinkedEnvelope (*track, *c);
                }

            startNextEffectCase();
        }

        /** Envolvente desligada de 1 tiempo: lo dibujado en el primer tiempo se repite hasta el final. */
        void checkUnlinkedEnvelope (te::AudioTrack& track, te::WaveAudioClip& clip)
        {
            auto envs = audio->ensureClipEnvelopePlugins (track);
            te::AutomatableParameter* gainParam = nullptr;

            for (auto* p : envs)
                if (auto* vp = dynamic_cast<te::VolumeAndPanPlugin*> (p))
                    gainParam = vp->volParam.get();

            if (gainParam == nullptr)
            {
                check (false, "envolvente desligada: parámetro de ganancia");
                return;
            }

            auto& ts = audio->getEdit().tempoSequence;
            auto* um = &audio->getEdit().getUndoManager();
            const double bs = ts.toBeats (clip.getPosition().getStart()).inBeats();
            auto timeAt = [&ts] (double b) { return ts.toTime (te::BeatPosition::fromBeats (b)); };
            auto& curve = gainParam->getCurve();
            curve.addPoint (timeAt (bs), 0.3f, 0.0f, um);
            curve.addPoint (timeAt (bs + 0.5), 0.8f, 0.0f, um);

            ClipHelpers::setEnvelopeLoopBeats (clip, 1.0);
            ClipHelpers::applyEnvelopeLoop (clip, *gainParam);
            ClipHelpers::applyEnvelopeLoop (clip, *gainParam);   // dos veces: no debe duplicar puntos
            const int points = curve.getNumPoints();

            bool same = true;

            for (int k = 1; k < 7; ++k)
                for (double f : { 0.1, 0.25, 0.5, 0.75, 0.9 })
                    same = same && std::abs (curve.getValueAt (timeAt (bs + k + f), 0.0f) - curve.getValueAt (timeAt (bs + f), 0.0f)) < 0.01f;

            check (same, "envolvente desligada: el patrón se repite");
            check (points == 2 + 7 * 3, fmt ("envolvente desligada: sin puntos de más (%d)", points));

            // Volver a ligarla deja la envolvente como está; luego se limpia para las pruebas de efectos
            ClipHelpers::setEnvelopeLoopBeats (clip, 0.0);
            curve.clear (um);
        }

        te::AudioTrack* getEffectTrack()
        {
            for (auto* t : audio->getTracks())
                if (AudioEngine::isAudioTrack (*t) && ! t->getClips().isEmpty())
                    return t;

            return nullptr;
        }

        void startNextEffectCase()
        {
            auto* track = getEffectTrack();

            if (effectIndex >= effectCases.size() || track == nullptr)
            {
                check (track != nullptr, "efectos: pista de prueba");
                startPluginTests();
                return;
            }

            for (auto* e : AudioEngine::getEffects (track->pluginList))
                audio->removeEffect (*e);

            const auto& ec = effectCases[effectIndex];

            // Groove: corcheas a 100 BPM con «Basic 8th Swing»; las de contratiempo deben llegar tarde
            if (ec.name == "groove")
            {
                audio->newProject();
                audio->setBpm (100.0);
                audio->setTimeSignature ("4/4");

                if (auto* t = audio->addAudioTrack())
                    if (auto* c = audio->importAudio (makeEighthsLoop(), *t, te::BeatPosition()))
                    {
                        c->setAutoTempo (true);
                        ClipHelpers::setClipBpm (*c, 100.0);
                        ClipHelpers::setWarpMode (*c, ClipHelpers::WarpMode::beats);
                        ClipHelpers::setAudioGroove (*c, "Basic 8th Swing", 100.0);
                        check (ClipHelpers::supportsAudioGroove (*c), "groove en audio: disponible con Beats y warp");
                    }
            }

            if (ec.type.isNotEmpty())
            {
                auto* plugin = audio->addEffect (track->pluginList, ec.type);
                check (plugin != nullptr, "efectos: añadir " + ec.name);

                if (plugin != nullptr)
                    for (auto& [id, v] : ec.params)
                        if (auto* param = findParam (*plugin, id))
                            param->setParameter (v, juce::sendNotificationSync);
            }

            exportDone = false;
            exportError = {};
            exporter = std::make_unique<Exporter> (audio->getEdit());
            ExportSettings es;
            es.range = ExportSettings::Range::song;
            es.sampleRate = 44100.0;
            exporter->start (folder.getChildFile ("efecto" + juce::String ((int) effectIndex) + ".wav"), es, [this] (juce::String err)
            {
                exportError = err;
                exportDone = true;
            });
        }

        void checkEffectResult()
        {
            const auto& ec = effectCases[effectIndex];
            auto file = folder.getChildFile ("efecto" + juce::String ((int) effectIndex) + ".wav");
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (file));

            if (! (exportDone && exportError.isEmpty() && r != nullptr))
            {
                check (false, "efectos: exportar " + ec.name);
                return;
            }

            juce::AudioBuffer<float> b (2, (int) r->lengthInSamples);
            r->read (&b, 0, b.getNumSamples(), 0, true, true);
            const double sr = r->sampleRate;
            const int s0 = (int) (sr * 0.3), s1 = juce::jmin (b.getNumSamples(), (int) (sr * 4.5));
            EffectStats st;
            double sl = 0, sr2 = 0;

            for (int i = s0; i < s1; ++i)
            {
                const float l = b.getSample (0, i), rr = b.getSample (1, i);
                st.finite = st.finite && std::isfinite (l) && std::isfinite (rr);
                sl += (double) l * l;
                sr2 += (double) rr * rr;
                st.peak = juce::jmax (st.peak, (double) std::abs (l), (double) std::abs (rr));
            }

            for (int i = 0; i < b.getNumSamples(); ++i)
                st.peak = juce::jmax (st.peak, (double) std::abs (b.getSample (0, i)), (double) std::abs (b.getSample (1, i)));

            st.rmsL = std::sqrt (sl / juce::jmax (1, s1 - s0));
            st.rmsR = std::sqrt (sr2 / juce::jmax (1, s1 - s0));

            // Modulación del canal izquierdo (bloques de 20 ms)
            {
                const int blk = (int) (sr * 0.02);
                double mn = 1.0e9, mx = 0.0;

                for (int i = s0; i + blk < s1; i += blk)
                {
                    double e = 0;

                    for (int j = 0; j < blk; ++j)
                        e += (double) b.getSample (0, i + j) * b.getSample (0, i + j);

                    e = std::sqrt (e / blk);
                    mn = juce::jmin (mn, e);
                    mx = juce::jmax (mx, e);
                }

                st.modulation = mx / juce::jmax (1.0e-6, mn);
            }

            // Tercer armónico (660 Hz) respecto al fundamental (220 Hz)
            {
                const int order = 14, size = 1 << order;

                if (s0 + size < b.getNumSamples())
                {
                    juce::dsp::FFT fft (order);
                    std::vector<float> data ((size_t) (2 * size), 0.0f);

                    for (int i = 0; i < size; ++i)
                        data[(size_t) i] = b.getSample (0, s0 + i) * (float) (0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * i / size));

                    fft.performFrequencyOnlyForwardTransform (data.data(), true);

                    auto peakNear = [&] (double hz)
                    {
                        const int k = (int) std::round (hz * size / sr);
                        float m = 0.0f;

                        for (int j = k - 3; j <= k + 3; ++j)
                            m = juce::jmax (m, data[(size_t) j]);

                        return (double) m;
                    };

                    st.h3 = 20.0 * std::log10 (juce::jmax (1.0e-12, peakNear (660.0)) / juce::jmax (1.0e-12, peakNear (220.0)));
                }
            }

            if (effectIndex == 0)
                refRms = juce::jmax (1.0e-6, st.rmsL);

            if (ec.name == "groove")
            {
                // Golpes: energía en bloques de 1 ms por encima del 20 % del máximo tras un silencio
                const int blk = (int) (sr * 0.001);
                std::vector<float> env;

                for (int i = 0; i + blk <= b.getNumSamples(); i += blk)
                {
                    double e = 0;

                    for (int j = 0; j < blk; ++j)
                        e += (double) b.getSample (0, i + j) * b.getSample (0, i + j);

                    env.push_back ((float) std::sqrt (e / blk));
                }

                const float pk = env.empty() ? 0.0f : *std::max_element (env.begin(), env.end());
                std::vector<double> hits;
                int quiet = 1000;

                for (size_t i = 0; i < env.size(); ++i)
                {
                    if (env[i] > 0.2f * pk && quiet > 100)  { hits.push_back ((double) i * blk / sr); quiet = 0; }
                    else if (env[i] < 0.05f * pk)          { ++quiet; }
                }

                double worstOn = 0.0, minLate = 1.0, maxLate = 0.0;
                int found = 0;

                for (int k = 0; k < 16; ++k)
                {
                    const double t = k * 0.3;
                    double best = 1.0e9, bestHit = 0.0;

                    for (auto h : hits)
                        if (std::abs (h - t - (k % 2 == 1 ? 0.05 : 0.0)) < best)
                        {
                            best = std::abs (h - t - (k % 2 == 1 ? 0.05 : 0.0));
                            bestHit = h;
                        }

                    if (best > 0.12)
                        continue;

                    ++found;

                    if (k % 2 == 0)   worstOn = juce::jmax (worstOn, std::abs (bestHit - t));
                    else            { minLate = juce::jmin (minLate, bestHit - t); maxLate = juce::jmax (maxLate, bestHit - t); }
                }

                check (found == 16 && worstOn < 0.004 && minLate > 0.02 && maxLate - minLate < 0.004,
                       juce::String::formatted ("groove en audio: tiempos en su sitio (%.1f ms) y contratiempos %.0f ms tarde",
                                                worstOn * 1000.0, minLate * 1000.0));
                return;
            }

            auto problem = st.finite ? ec.verify (st) : juce::String ("valores no válidos");
            check (problem.isEmpty(), "efectos: " + ec.name + (problem.isEmpty() ? juce::String() : "  (" + problem + ")"));
        }

        //==============================================================================
        // Plugins externos: el VST3 de prueba (ganancia con 10 ms de latencia).
        // La compilación lo indica con la variable VALLEY_TEST_VST3.
        bool inPluginTests = false;
        int pluginStep = 0, pluginWait = 0;
        juce::PluginDescription testPluginDesc;
        juce::File pluginProject;
        float pluginPeak[3] {};
        int pluginPeakIndex[3] {};
        float pluginSecondPeak = 0.0f;

        juce::File makeImpulse()
        {
            auto f = folder.getChildFile ("impulso.wav");
            f.deleteFile();
            const double sr = 44100.0;
            juce::AudioBuffer<float> buf (2, (int) (sr * 2.0));
            buf.clear();
            buf.setSample (0, (int) (sr * 0.5), 0.5f);
            buf.setSample (1, (int) (sr * 0.5), 0.5f);

            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0));

            if (w != nullptr)
            {
                os.release();
                w->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples());
            }

            return f;
        }

        te::ExternalPlugin* findTestPlugin (te::AudioTrack& t)
        {
            for (auto* p : AudioEngine::getEffects (t.pluginList))
                if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
                    return ext;

            return nullptr;
        }

        te::AutomatableParameter* testPluginGain (te::Plugin& p)
        {
            for (auto* param : p.getAutomatableParameters())
                if (param->getParameterName() == "Gain")
                    return param;

            return nullptr;
        }

        void startPluginExport (int index)
        {
            exportDone = false;
            exportError = {};
            exporter = std::make_unique<Exporter> (audio->getEdit());
            ExportSettings es;
            es.range = ExportSettings::Range::song;
            es.sampleRate = 44100.0;
            exporter->start (folder.getChildFile ("plugin" + juce::String (index) + ".wav"), es, [this] (juce::String err)
            {
                exportError = err;
                exportDone = true;
            });
        }

        /** Pico de la exportación (y el mayor pico lejos de él, para ver si hay dos golpes). */
        bool readPluginExport (int index, float& peak, int& peakIndex, float& secondPeak)
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (folder.getChildFile ("plugin" + juce::String (index) + ".wav")));

            if (! exportDone || exportError.isNotEmpty() || r == nullptr)
                return false;

            juce::AudioBuffer<float> b (1, (int) r->lengthInSamples);
            r->read (&b, 0, b.getNumSamples(), 0, true, false);
            peak = 0.0f;
            peakIndex = 0;

            for (int i = 0; i < b.getNumSamples(); ++i)
                if (std::abs (b.getSample (0, i)) > peak)
                {
                    peak = std::abs (b.getSample (0, i));
                    peakIndex = i;
                }

            secondPeak = 0.0f;

            for (int i = 0; i < b.getNumSamples(); ++i)
                if (std::abs (i - peakIndex) > 40)
                    secondPeak = juce::jmax (secondPeak, std::abs (b.getSample (0, i)));

            return true;
        }

        void startPluginTests()
        {
            inEffectTests = false;
            auto path = juce::SystemStats::getEnvironmentVariable ("VALLEY_TEST_VST3", {});

            if (path.isEmpty() || ! juce::File (path).exists())
            {
                std::cout << "  --    plugins externos: omitidos (no hay plugin de prueba)" << std::endl;
                startCompTests();
                return;
            }

            // 1. Buscar el plugin (en otro proceso, como hace la ventana de plugins)
            juce::AudioPluginFormat* vst3 = nullptr;

            for (auto* f : audio->getPluginFormats().getFormats())
                if (f->getName() == "VST3")
                    vst3 = f;

            juce::OwnedArray<juce::PluginDescription> found;

            if (vst3 != nullptr)
                audio->getKnownPlugins().scanAndAddFile (path, true, found, *vst3);

            check (found.size() == 1 && found[0]->name == "Valley Test Gain",
                   juce::String::formatted ("plugins externos: buscar el VST3 en otro proceso (%d encontrados)", found.size()));

            bool listed = false;

            for (auto& d : audio->getExternalPlugins (false))
                if (d.name == "Valley Test Gain")
                {
                    listed = true;
                    testPluginDesc = d;
                }

            check (listed, "plugins externos: aparece en la lista de efectos");

            if (! listed)
            {
                startCompTests();
                return;
            }

            // 2. Dos pistas con el mismo golpe; una pasa por el plugin (ganancia 0,5 y 10 ms de latencia)
            audio->newProject();
            audio->setBpm (120.0);
            auto impulse = makeImpulse();

            for (int i = 0; i < 2; ++i)
                if (auto* t = audio->addAudioTrack())
                    if (auto* c = audio->importAudio (impulse, *t, te::BeatPosition()))
                        c->setAutoTempo (false);

            for (auto* t : audio->getTracks())   // el proyecto nuevo trae una pista de sinte: fuera
                if (! AudioEngine::isAudioTrack (*t))
                    audio->deleteTrack (t);

            auto tracks = audio->getTracks();
            check (tracks.size() == 2, "plugins externos: dos pistas de audio de prueba");
            te::Plugin* plugin = tracks.size() >= 2 ? audio->addExternalEffect (tracks[0]->pluginList, testPluginDesc) : nullptr;
            auto* ext = dynamic_cast<te::ExternalPlugin*> (plugin);
            check (ext != nullptr && ! ext->isMissing() && ext->getAudioPluginInstance() != nullptr, "plugins externos: cargar el plugin");

            if (ext == nullptr || ext->getAudioPluginInstance() == nullptr)
            {
                startCompTests();
                return;
            }

            auto* gain = testPluginGain (*ext);
            check (gain != nullptr, "plugins externos: sus parámetros se pueden automatizar");

            if (gain != nullptr)
                gain->setParameter (0.5f, juce::sendNotificationSync);

            // Un mando tocado en la ventana del plugin cuenta como «último tocado»
            if (auto* jp = ext->getAudioPluginInstance()->getParameters()[0])
            {
                jp->beginChangeGesture();
                jp->endChangeGesture();
            }

            check (gain != nullptr && audio->getLastTouchedParameter() == gain, "plugins externos: «último parámetro tocado» desde su ventana");

            inPluginTests = true;
            pluginStep = 0;
            startPluginExport (0);
        }

        void pluginTick()
        {
            auto tracks = audio->getTracks();

            switch (pluginStep++)
            {
                case 0:
                {
                    // Las dos pistas sonando: si la latencia está compensada, un solo golpe de 1,5 veces
                    float second = 0.0f;
                    const bool ok = readPluginExport (0, pluginPeak[0], pluginPeakIndex[0], second);
                    pluginSecondPeak = second;
                    check (ok, "plugins externos: exportar");

                    if (tracks.size() >= 1)
                        tracks[0]->setMute (true);   // solo la pista sin plugin

                    startPluginExport (1);
                    break;
                }

                case 1:
                {
                    // Solo la pista con el plugin
                    float second = 0.0f;
                    readPluginExport (1, pluginPeak[1], pluginPeakIndex[1], second);

                    if (tracks.size() >= 2)
                    {
                        tracks[0]->setMute (false);
                        tracks[1]->setMute (true);
                    }

                    startPluginExport (2);
                    break;
                }

                case 2:
                {
                    float second = 0.0f;
                    readPluginExport (2, pluginPeak[2], pluginPeakIndex[2], second);
                    const float ratio = pluginPeak[0] / juce::jmax (1.0e-6f, pluginPeak[1]);
                    const float gainRatio = pluginPeak[2] / juce::jmax (1.0e-6f, pluginPeak[1]);

                    check (std::abs (gainRatio - 0.5f) < 0.03f,
                           juce::String::formatted ("plugins externos: el plugin procesa el audio (ganancia %.2f, esperada 0,50)", gainRatio));
                    check (std::abs (ratio - 1.5f) < 0.05f && pluginSecondPeak < 0.05f * pluginPeak[0]
                             && std::abs (pluginPeakIndex[0] - pluginPeakIndex[1]) <= 2 && std::abs (pluginPeakIndex[2] - pluginPeakIndex[1]) <= 2,
                           juce::String::formatted ("plugins externos: latencia compensada (golpe %.2f veces, eco %.3f, desfases %d y %d muestras)",
                                                    ratio, pluginSecondPeak / juce::jmax (1.0e-6f, pluginPeak[0]),
                                                    pluginPeakIndex[0] - pluginPeakIndex[1], pluginPeakIndex[2] - pluginPeakIndex[1]));

                    if (tracks.size() >= 2)
                        tracks[1]->setMute (false);

                    // 3. Guardar con otra ganancia y volver a abrir
                    if (tracks.size() >= 1)
                    {
                        tracks[0]->setMute (false);

                        if (auto* ext = findTestPlugin (*tracks[0]))
                            if (auto* g = testPluginGain (*ext))
                                g->setParameter (0.3f, juce::sendNotificationSync);
                    }

                    // El plugin recibe el valor en los siguientes bloques de audio (como al sonar)
                    startPluginExport (4);
                    break;
                }

                case 3:
                {

                    exporter.reset();
                    pluginProject = folder.getChildFile ("plugins.valleys");
                    auto& edit = audio->getEdit();
                    te::EditFileOperations (edit).writeToFile (pluginProject, false);
                    check (audio->openProject (pluginProject), "plugins externos: abrir el proyecto guardado");

                    auto reopened = audio->getTracks();
                    auto* ext = reopened.size() >= 1 ? findTestPlugin (*reopened[0]) : nullptr;
                    check (ext != nullptr && ! ext->isMissing() && ext->getAudioPluginInstance() != nullptr,
                           "plugins externos: el plugin se guarda con el proyecto");

                    // Su ajuste: se comprueba con lo que suena (solo la pista del plugin)
                    if (reopened.size() >= 2)
                        reopened[1]->setMute (true);

                    startPluginExport (3);
                    break;
                }

                case 4:
                {
                    float peak = 0.0f, second = 0.0f;
                    int index = 0;
                    readPluginExport (3, peak, index, second);
                    const float ratio = peak / juce::jmax (1.0e-6f, pluginPeak[1]);
                    check (std::abs (ratio - 0.3f) < 0.03f,
                           juce::String::formatted ("plugins externos: su ajuste se guarda (suena a %.2f, esperado 0,30)", ratio));

                    // 4. Instrumento: volver al sinte de Valley S. en una pista MIDI
                    if (auto* mt = audio->addInstrumentTrack())
                    {
                        auto* before = AudioEngine::getInstrumentOf (*mt);
                        auto* inst = audio->setInstrument (*mt, nullptr);
                        check (inst != nullptr && AudioEngine::getInstrumentOf (*mt) == inst && inst != before
                                 && mt->pluginList.getPlugins().indexOf (te::Plugin::Ptr (inst)) == 0,
                               "plugins externos: cambiar el instrumento de una pista");
                    }

                    // 5. Un plugin que falla al procesar (Windows): Valley S. lo desactiva y sigue
                    auto current = audio->getTracks();
                    auto* ext = current.size() >= 1 ? findTestPlugin (*current[0]) : nullptr;
                    te::AutomatableParameter* crashParam = nullptr;

                    if (ext != nullptr)
                        for (auto* param : ext->getAutomatableParameters())
                            if (param->getParameterName() == "Crash")
                                crashParam = param;

                    if (! nativeCanGuard() || ext == nullptr || crashParam == nullptr)
                    {
                        if (! nativeCanGuard())
                            std::cout << "  --    plugins externos: protección ante fallos (solo en Windows)" << std::endl;
                        else
                            check (false, "plugins externos: parámetro «Crash» del plugin de prueba");

                        inPluginTests = false;
                        startCompTests();
                        break;
                    }

                    crashParam->setParameter (1.0f, juce::sendNotificationSync);
                    startPluginExport (5);
                    break;
                }

                case 5:
                {
                    auto current = audio->getTracks();
                    auto* ext = current.size() >= 1 ? findTestPlugin (*current[0]) : nullptr;
                    check (ext != nullptr && ext->hasCrashed() && ext->getAudioPluginInstance() == nullptr,
                           fmt ("plugins externos: el plugin que falla queda desactivado (código 0x%08X)",
                                                    ext != nullptr ? (unsigned int) ext->getCrashCode() : 0u));
                    check (exportDone && exportError.isEmpty(), "plugins externos: tras el fallo, la exportación termina igual");

                    // Valley S. sigue: se guarda el proyecto y se borra la pista del plugin roto
                    auto f = folder.getChildFile ("plugin_roto.valleys");
                    check (te::EditFileOperations (audio->getEdit()).writeToFile (f, false), "plugins externos: guardar con un plugin roto");

                    if (current.size() >= 1)
                        audio->deleteTrack (current[0]);

                    check (true, "plugins externos: borrar la pista del plugin roto");
                    exporter.reset();
                    inPluginTests = false;
                    startCompTests();
                    break;
                }

                default:
                    break;
            }
        }

        //==============================================================================
        // Comping (Quick Swipe Comping, como en Logic)
        bool inCompTests = false;
        int compStep = 0;
        juce::File compProject;
        juce::Array<juce::File> compTakeFiles;
        static constexpr double compFreqs[3] = { 220.0, 330.0, 495.0 };

        static juce::String describe (const std::vector<comp::Section>& secs)
        {
            juce::String d;

            for (auto& x : secs)
                d << "[" << juce::String (x.start, 2) << "-" << juce::String (x.end, 2) << " T" << x.take << "]";

            return d;
        }

        static bool sameSections (const std::vector<comp::Section>& a, const std::vector<comp::Section>& b)
        {
            if (a.size() != b.size())
                return false;

            for (size_t i = 0; i < a.size(); ++i)
                if (a[i].take != b[i].take || std::abs (a[i].start - b[i].start) > 1.0e-6 || std::abs (a[i].end - b[i].end) > 1.0e-6)
                    return false;

            return true;
        }

        static bool contiguous (const std::vector<comp::Section>& secs, juce::Range<double> range)
        {
            if (secs.empty() || std::abs (secs.front().start - range.getStart()) > 1.0e-9 || std::abs (secs.back().end - range.getEnd()) > 1.0e-9)
                return false;

            for (size_t i = 0; i < secs.size(); ++i)
            {
                if (secs[i].end <= secs[i].start)
                    return false;

                if (i > 0 && (secs[i].start != secs[i - 1].end || secs[i].take == secs[i - 1].take))
                    return false;
            }

            return true;
        }

        /** Tono de cada nota del comp MIDI, una por tiempo (beats 0..7). */
        juce::String midiPattern (te::MidiClip& mc)
        {
            juce::String p;

            for (auto* n : mc.getSequence().getNotes())
                p << (n->getNoteNumber() == 60 ? "a" : n->getNoteNumber() == 62 ? "b" : n->getNoteNumber() == 64 ? "c" : "?");

            return p;
        }

        te::MidiClip* findCompMidiClip()
        {
            for (auto* t : audio->getTracks())
                for (auto* c : t->getClips())
                    if (auto* mc = dynamic_cast<te::MidiClip*> (c))
                        if (mc->getName() == "Comp MIDI")
                            return mc;

            return nullptr;
        }

        te::WaveAudioClip* findCompAudioClip()
        {
            for (auto* t : audio->getTracks())
                for (auto* c : t->getClips())
                    if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                        if (wc->getName() == "Comp audio")
                            return wc;

            return nullptr;
        }

        juce::File makeCompTake (int i)
        {
            auto f = folder.getChildFile ("toma_comp" + juce::String (i + 1) + ".wav");
            f.deleteFile();
            const double sr = 44100.0;
            juce::AudioBuffer<float> buf (2, (int) (sr * 4.0));

            for (int k = 0; k < buf.getNumSamples(); ++k)
            {
                const auto v = (float) (0.4 * std::sin (2.0 * juce::MathConstants<double>::pi * compFreqs[i] * k / sr + 1.3 * i));
                buf.setSample (0, k, v);
                buf.setSample (1, k, v);
            }

            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 2, 32, {}, 0));

            if (w != nullptr)
            {
                os.release();
                w->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples());
            }

            return f;
        }

        /** Mayor salto entre muestras seguidas (un clic se ve como un salto grande). */
        static float maxJump (const juce::AudioBuffer<float>& b, int from, int to)
        {
            float m = 0.0f;

            for (int i = juce::jmax (1, from); i < juce::jmin (to, b.getNumSamples()); ++i)
                m = juce::jmax (m, std::abs (b.getSample (0, i) - b.getSample (0, i - 1)));

            return m;
        }

        /** Nivel mínimo (RMS en ventanas de 5 ms): un hueco o un bajón en un fundido se ve aquí. */
        static float minRms (const juce::AudioBuffer<float>& b, int from, int to, double sr)
        {
            const int w = (int) (sr * 0.005);
            float mn = 1.0e9f;

            for (int i = juce::jmax (0, from); i + w <= juce::jmin (to, b.getNumSamples()); i += w / 2)
                mn = juce::jmin (mn, b.getRMSLevel (0, i, w));

            return mn;
        }

        void startCompTests()
        {
            inEffectTests = inPluginTests = false;
            audio->newProject();
            audio->setBpm (120.0);
            auto& tempo = audio->getEdit().tempoSequence;

            //------------------------------------------------------------------
            // MIDI: 3 tomas con una nota por tiempo (do, re, mi)
            auto* track = audio->addInstrumentTrack();
            te::MidiClip* mc = nullptr;

            if (track != nullptr)
                if (auto clip = track->insertMIDIClip ("Comp MIDI", tempo.toTime (te::BeatRange (te::BeatPosition::fromBeats (4.0),
                                                                                                  te::BeatDuration::fromBeats (8.0))), nullptr))
                    mc = clip.get();

            check (mc != nullptr, "comping MIDI: clip de prueba");

            if (mc == nullptr)
            {
                startRecordTests();
                return;
            }

            for (int take = 0; take < 3; ++take)
            {
                if (take > 0)
                {
                    juce::MidiMessageSequence empty;
                    mc->addTake (empty, te::MidiList::NoteAutomationType::none);
                }

                auto* list = mc->getTakeSequence (take);

                for (int b = 0; b < 8; ++b)
                    list->addNote (60 + 2 * take, te::BeatPosition::fromBeats (b), te::BeatDuration::fromBeats (0.5), 100, 0, nullptr);
            }

            ClipHelpers::setCurrentTake (*mc, 0);
            check (ClipHelpers::getNumTakes (*mc) == 3, "comping MIDI: 3 tomas");

            comp::createComp (*mc);
            comp::swipe (*mc, 1, 2.0, 4.0);
            comp::swipe (*mc, 2, 3.0, 6.0);
            const std::vector<comp::Section> expected { { 0, 0, 2 }, { 1, 2, 3 }, { 2, 3, 6 }, { 0, 6, 8 } };
            check (sameSections (comp::getSections (*mc), expected),
                   "comping MIDI: barrido entre tomas  " + describe (comp::getSections (*mc)));
            check (ClipHelpers::getNumTakes (*mc) == 3, "comping MIDI: el comp no cuenta como toma");
            check (midiPattern (*mc) == "aabcccaa", "comping MIDI: suenan las notas de cada sección  (" + midiPattern (*mc) + ")");

            comp::moveBoundary (*mc, 2, 3.5);
            check (midiPattern (*mc) == "aabbccaa", "comping MIDI: mover el borde entre secciones  (" + midiPattern (*mc) + ")");

            comp::moveSection (*mc, 1, 1.0);   // la sección de la toma 2 (1,5 tiempos) pasa a empezar en 1
            check (midiPattern (*mc) == "abbcccaa" && contiguous (comp::getSections (*mc), comp::getRange (*mc)),
                   "comping MIDI: mover una sección entera sin dejar huecos  (" + midiPattern (*mc) + ")");

            // Varios comps
            const int c1 = comp::duplicateComp (*mc, 0);
            comp::renameComp (*mc, c1, "Estrofa");
            comp::swipe (*mc, 1, 0.0, 8.0);
            check (comp::getNumComps (*mc) == 2 && comp::getCompName (*mc, 1) == "Estrofa" && midiPattern (*mc) == "bbbbbbbb",
                   "comping MIDI: duplicar y renombrar comp  (" + midiPattern (*mc) + ")");
            comp::setActiveComp (*mc, 0);
            check (midiPattern (*mc) == "abbcccaa", "comping MIDI: cambiar de comp");

            // Barridos al azar: siempre secciones seguidas, sin huecos ni solapes
            {
                const int c2 = comp::duplicateComp (*mc, 0);
                juce::Random rnd (1234);
                bool ok = true;
                juce::String bad;

                for (int i = 0; i < 300 && ok; ++i)
                {
                    const double a = rnd.nextDouble() * 9.0 - 0.5, b = rnd.nextDouble() * 9.0 - 0.5;

                    switch (rnd.nextInt (4))
                    {
                        case 0:  comp::moveBoundary (*mc, rnd.nextInt (6), a); break;
                        case 1:  comp::moveSection (*mc, rnd.nextInt (6), a); break;
                        case 2:  comp::setSectionTake (*mc, rnd.nextInt (6), rnd.nextInt (4) - 1); break;
                        default: comp::swipe (*mc, rnd.nextInt (3), a, b); break;
                    }

                    ok = contiguous (comp::getSections (*mc), comp::getRange (*mc));

                    if (! ok)
                        bad = describe (comp::getSections (*mc));
                }

                check (ok, "comping MIDI: 300 ediciones al azar sin huecos  " + bad);
                comp::deleteComp (*mc, c2);
                check (comp::getNumComps (*mc) == 2 && comp::getActiveComp (*mc) == 0 && comp::getCompName (*mc, 1) == "Estrofa",
                       "comping MIDI: borrar comp");
                comp::setActiveComp (*mc, 0);
            }

            //------------------------------------------------------------------
            // Audio: 3 tomas (tonos distintos y desfasados), de 1 s a 5 s
            auto* atrack = audio->addAudioTrack();
            te::WaveAudioClip* wc = nullptr;
            compTakeFiles.clear();

            for (int i = 0; i < 3; ++i)
                compTakeFiles.add (makeCompTake (i));

            if (atrack != nullptr)
                if (auto c = atrack->insertWaveClip ("Comp audio", compTakeFiles[0],
                                                     { { te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (5.0) }, {} }, false))
                    wc = c.get();

            check (wc != nullptr, "comping audio: clip de prueba");

            if (wc == nullptr)
            {
                startRecordTests();
                return;
            }

            wc->setAutoTempo (false);

            for (int i = 0; i < 3; ++i)
                ClipHelpers::addAudioTake (*wc, compTakeFiles[i], { te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (5.0) }, false);

            ClipHelpers::setCurrentTake (*wc, 0);
            comp::createComp (*wc);
            comp::swipe (*wc, 1, 1.0, 2.0);
            comp::swipe (*wc, 2, 2.5, 3.2);
            const std::vector<comp::Section> expectedAudio { { 0, 0, 1 }, { 1, 1, 2 }, { 0, 2, 2.5 }, { 2, 2.5, 3.2 }, { 0, 3.2, 4 } };
            check (sameSections (comp::getSections (*wc), expectedAudio), "comping audio: secciones  " + describe (comp::getSections (*wc)));

            // Sin clics en las uniones (y la prueba sí los detecta sin fundido)
            const double sr = 44100.0;
            const float slope = (float) (2.0 * juce::MathConstants<double>::pi * compFreqs[2] * 0.4 / sr);
            juce::String curveReport;
            bool curvesOk = true;

            for (auto curve : { comp::Curve::equalPower, comp::Curve::linear, comp::Curve::sCurve })
            {
                auto st = comp::getSettings (*wc);
                st.curve = curve;
                juce::AudioBuffer<float> buf;
                double rate = 0.0;
                comp::renderAudio (*wc, comp::getSections (*wc), st, buf, rate);
                const float jump = maxJump (buf, 0, buf.getNumSamples());
                const float dip = minRms (buf, 0, buf.getNumSamples(), rate) / 0.2828f;
                curveReport << juce::String::formatted (" %.3f/%.2f", jump, dip);

                // potencia constante: sin bajón; lineal y en S bajan algo en el centro con tonos distintos
                curvesOk = curvesOk && jump < 1.3f * slope && dip > (curve == comp::Curve::equalPower ? 0.75f : 0.5f);
            }

            check (curvesOk, "comping audio: sin clics ni huecos en los fundidos (salto/nivel:" + curveReport + ")");

            {
                auto st = comp::getSettings (*wc);
                st.xfadeMs = 0.0;
                juce::AudioBuffer<float> buf;
                double rate = 0.0;
                comp::renderAudio (*wc, comp::getSections (*wc), st, buf, rate);
                check (maxJump (buf, 0, buf.getNumSamples()) > 4.0f * slope,
                       juce::String::formatted ("comping audio: sin fundido si hay clic (salto %.3f): la prueba funciona", maxJump (buf, 0, buf.getNumSamples())));
            }

            // Cada sección suena con su toma
            {
                juce::AudioBuffer<float> buf;
                double rate = 0.0;
                comp::renderAudio (*wc, comp::getSections (*wc), comp::getSettings (*wc), buf, rate);
                double worst = 0.0;

                for (auto& x : comp::getSections (*wc))
                {
                    const int a = (int) ((x.start + 0.05) * rate), b = (int) ((x.end - 0.05) * rate);

                    for (int k = a; k < b; ++k)
                    {
                        const double expect = 0.4 * std::sin (2.0 * juce::MathConstants<double>::pi * compFreqs[x.take] * k / rate + 1.3 * x.take);
                        worst = juce::jmax (worst, std::abs (buf.getSample (0, k) - expect));
                    }
                }

                check (worst < 1.0e-4, juce::String::formatted ("comping audio: cada seccion es su toma (error %.6f)", worst));
            }

            check (wc->getSourceFileReference().getFile().getFileName().contains (" comp ")
                     && std::abs (wc->getPosition().getStart().inSeconds() - 1.0) < 1.0e-6
                     && std::abs (wc->getPosition().getLength().inSeconds() - 4.0) < 1.0e-3,
                   "comping audio: el clip suena con el comp");

            auto st = comp::getSettings (*wc);
            st.xfadeMs = 20.0;
            st.curve = comp::Curve::sCurve;
            comp::setSettings (*wc, st);

            // Guardar y abrir
            exporter.reset();
            compProject = folder.getChildFile ("comping.valleys");
            te::EditFileOperations (audio->getEdit()).writeToFile (compProject, false);
            check (audio->openProject (compProject), "comping: abrir el proyecto guardado");

            if (auto* m2 = findCompMidiClip())
                check (comp::getNumComps (*m2) == 2 && comp::getActiveComp (*m2) == 0 && comp::getCompName (*m2, 1) == "Estrofa"
                         && midiPattern (*m2) == "abbcccaa" && ClipHelpers::getNumTakes (*m2) == 3,
                       "comping MIDI: los comps se guardan con el proyecto  (" + midiPattern (*m2) + ")");
            else
                check (false, "comping MIDI: el clip sigue ahí");

            if (auto* w2 = findCompAudioClip())
            {
                auto s2 = comp::getSettings (*w2);
                check (sameSections (comp::getSections (*w2), expectedAudio) && std::abs (s2.xfadeMs - 20.0) < 1.0e-6
                         && s2.curve == comp::Curve::sCurve && ! comp::needsRealise (*w2)
                         && w2->getSourceFileReference().getFile().existsAsFile(),
                       "comping audio: comp y fundidos guardados con el proyecto");
            }
            else
            {
                check (false, "comping audio: el clip sigue ahí");
            }

            // Exportar: lo que suena de verdad (sin clics y sin huecos)
            if (auto* m2 = findCompMidiClip())
                if (auto* t = dynamic_cast<te::AudioTrack*> (m2->getTrack()))
                    t->setMute (true);

            inCompTests = true;
            compStep = 0;
            startPluginExport (10);
        }

        void compTick()
        {
            switch (compStep++)
            {
                case 0:
                {
                    juce::AudioFormatManager fm;
                    fm.registerBasicFormats();
                    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (folder.getChildFile ("plugin10.wav")));
                    check (exportDone && exportError.isEmpty() && r != nullptr, "comping audio: exportar");

                    if (r != nullptr)
                    {
                        juce::AudioBuffer<float> b (2, (int) r->lengthInSamples);
                        r->read (&b, 0, b.getNumSamples(), 0, true, true);
                        const double sr = r->sampleRate;
                        const float slope = (float) (2.0 * juce::MathConstants<double>::pi * compFreqs[2] * 0.4 / sr);
                        const int a = (int) (1.01 * sr), e = (int) (4.99 * sr);
                        float peak = 0.0f;

                        for (int i = a; i < e; ++i)
                            peak = juce::jmax (peak, std::abs (b.getSample (0, i)));

                        const float scale = peak / 0.4f;   // ley de panorama del motor
                        const float jump = maxJump (b, a, e) / juce::jmax (1.0e-6f, scale);
                        const float level = minRms (b, a, e, sr) / juce::jmax (1.0e-6f, 0.2828f * scale);
                        check (scale > 0.3f && jump < 1.3f * slope && level > 0.5f,
                               juce::String::formatted ("comping audio: al reproducir, sin clics ni huecos (salto %.3f, nivel %.2f)", jump, level));
                    }

                    // Aplanar (un clip por sección, con fundidos)
                    if (auto* w2 = findCompAudioClip())
                    {
                        auto* t = dynamic_cast<te::AudioTrack*> (w2->getTrack());
                        audio->flattenTakeFolder (*w2, false);
                        int clips = 0, faded = 0, withTakes = 0;

                        if (t != nullptr)
                            for (auto* c : t->getClips())
                            {
                                ++clips;

                                if (auto* ac = dynamic_cast<te::AudioClipBase*> (c))
                                    if (ac->getFadeIn() > te::TimeDuration() || ac->getFadeOut() > te::TimeDuration())
                                        ++faded;

                                if (ClipHelpers::getNumTakes (*c) > 0)
                                    ++withTakes;
                            }

                        check (clips == 5 && faded == 5 && withTakes == 0, juce::String::formatted ("comping audio: aplanar, un clip por seccion con fundidos (%d clips, %d con fundido)", clips, faded));
                    }

                    startPluginExport (11);
                    break;
                }

                case 1:
                {
                    juce::AudioFormatManager fm;
                    fm.registerBasicFormats();
                    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (folder.getChildFile ("plugin11.wav")));

                    if (r != nullptr)
                    {
                        juce::AudioBuffer<float> b (2, (int) r->lengthInSamples);
                        r->read (&b, 0, b.getNumSamples(), 0, true, true);
                        const double sr = r->sampleRate;
                        const float slope = (float) (2.0 * juce::MathConstants<double>::pi * compFreqs[2] * 0.4 / sr);
                        const int a = (int) (1.01 * sr), e = (int) (4.99 * sr);
                        float peak = 0.0f;

                        for (int i = a; i < e; ++i)
                            peak = juce::jmax (peak, std::abs (b.getSample (0, i)));

                        const float scale = peak / 0.4f;
                        const float jump = maxJump (b, a, e) / juce::jmax (1.0e-6f, scale);
                        const float level = minRms (b, a, e, sr) / juce::jmax (1.0e-6f, 0.2828f * scale);
                        check (scale > 0.3f && jump < 1.3f * slope && level > 0.4f,
                               juce::String::formatted ("comping audio: aplanado suena igual de limpio (salto %.3f, nivel %.2f)", jump, level));
                    }
                    else
                    {
                        check (false, "comping audio: exportar lo aplanado");
                    }

                    // MIDI: exportar el comp a una pista nueva, desempaquetar y aplanar
                    if (auto* m2 = findCompMidiClip())
                    {
                        const int before = audio->getTracks().size();
                        auto* nt = audio->takeToNewTrack (*m2, -1, false);
                        te::MidiClip* copy = nullptr;

                        if (nt != nullptr)
                            for (auto* c : nt->getClips())
                                copy = dynamic_cast<te::MidiClip*> (c);

                        check (nt != nullptr && audio->getTracks().size() == before + 1 && copy != nullptr && midiPattern (*copy) == "abbcccaa"
                                 && AudioEngine::getInstrumentOf (*nt) != nullptr,
                               "comping MIDI: exportar el comp a una pista nueva");

                        audio->takeToNewTrack (*m2, 2, true);
                        check (ClipHelpers::getNumTakes (*m2) == 2 && midiPattern (*m2) == "abbaa",
                               "comping MIDI: mover una toma a una pista nueva  (" + midiPattern (*m2) + ")");
                    }

                    if (auto* m2 = findCompMidiClip())
                    {
                        const int before = audio->getTracks().size();
                        audio->unpackTakeFolder (*m2);
                        auto* m3 = findCompMidiClip();
                        check (audio->getTracks().size() == before + 2 && m3 != nullptr && ClipHelpers::getNumTakes (*m3) == 0
                                 && midiPattern (*m3) == "abbaa",
                               "comping MIDI: desempaquetar (una pista por toma) y aplanar");
                    }

                    inCompTests = false;
                    startRoutingTests();
                    break;
                }

                default:
                    break;
            }
        }

        //==============================================================================
        // Enrutado: envíos, buses Aux, salidas, Track Stacks, grupos, bounce y grabar desde un bus
        bool inRoutingTests = false;
        int routingStep = 0, routingWait = 0;
        double routingRef = 0.0, routingBus = 0.0;
        juce::File routingProject;

        juce::File makeRoutingTone()
        {
            auto f = folder.getChildFile ("tono_enrutado.wav");
            f.deleteFile();
            const double sr = 44100.0;
            juce::AudioBuffer<float> buf (2, (int) (sr * 2.0));

            for (int k = 0; k < buf.getNumSamples(); ++k)
            {
                const auto v = (float) (0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * k / sr));
                buf.setSample (0, k, v);
                buf.setSample (1, k, v);
            }

            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0));

            if (w != nullptr)
            {
                os.release();
                w->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples());
            }

            return f;
        }

        /** Nivel (RMS) de un archivo entre dos tiempos. */
        static double fileRms (const juce::File& f, double from, double to)
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));

            if (r == nullptr)
                return -1.0;

            const auto a = (juce::int64) (from * r->sampleRate), b = juce::jmin (r->lengthInSamples, (juce::int64) (to * r->sampleRate));

            if (b <= a)
                return 0.0;

            juce::AudioBuffer<float> buf (2, (int) (b - a));
            r->read (&buf, 0, buf.getNumSamples(), a, true, true);
            return buf.getRMSLevel (0, 0, buf.getNumSamples());
        }

        double exportRms (int index)
        {
            return exportDone && exportError.isEmpty() ? fileRms (folder.getChildFile ("plugin" + juce::String (index) + ".wav"), 0.4, 1.6) : -1.0;
        }

        te::AudioTrack* routingTrack (const juce::String& name)
        {
            for (auto* t : audio->getTracks())
                if (t->getName() == name)
                    return t;

            return nullptr;
        }

        static void setFaderDb (te::AudioTrack& t, float db)
        {
            if (auto* vp = t.getVolumePlugin())
                vp->setVolumeDb (db);
        }

        te::AudioTrack* addToneTrack (const juce::String& name, const juce::File& tone)
        {
            auto* t = audio->addAudioTrack();

            if (t == nullptr)
                return nullptr;

            t->setName (name);

            if (auto* c = audio->importAudio (tone, *t, te::BeatPosition()))
                c->setAutoTempo (false);

            return t;
        }

        void startRoutingTests()
        {
            inCompTests = false;
            audio->newProject();
            audio->setBpm (120.0);
            auto tone = makeRoutingTone();
            auto* a = addToneTrack ("A", tone);

            for (auto* t : audio->getTracks())
                if (t != a)
                    audio->deleteTrack (t);

            check (a != nullptr && audio->getTracks().size() == 1, "enrutado: pista de prueba");

            if (a == nullptr)
            {
                startRecordTests();
                return;
            }

            inRoutingTests = true;
            routingStep = 0;
            startPluginExport (20);
        }

        void routingTick()
        {
            auto* a = routingTrack ("A");

            if (a == nullptr && routingStep < 8)
            {
                check (false, "enrutado: la pista sigue ahí");
                inRoutingTests = false;
                startRecordTests();
                return;
            }

            auto ratio = [this] (int index) { return exportRms (index) / juce::jmax (1.0e-9, routingRef); };

            switch (routingStep++)
            {
                case 0:
                {
                    routingRef = exportRms (20);
                    check (routingRef > 0.05, juce::String::formatted ("enrutado: referencia (nivel %.3f)", routingRef));

                    // Envío post-fader con el fader de la pista al mínimo: no debe sonar nada
                    setFaderDb (*a, -100.0f);
                    auto* send = audio->addSend (*a, 0);
                    auto* aux = audio->getAuxTrack (0);
                    check (send != nullptr && aux != nullptr && AudioEngine::getTrackKind (*aux) == AudioEngine::TrackKind::aux
                             && AudioEngine::getAuxBus (*aux) == 0 && ! AudioEngine::isSendPreFader (*send),
                           "envíos: crear un envío crea su pista Aux");
                    check (audio->addSend (*aux, 0) == nullptr, "envíos: un Aux no puede mandarse a sí mismo (sin bucles)");
                    startPluginExport (21);
                    break;
                }

                case 1:
                {
                    check (ratio (21) < 0.02, fmt ("envíos: post-fader sigue al fader de la pista (%.3f)", ratio (21)));

                    if (auto sends = AudioEngine::getSends (*a); ! sends.isEmpty())
                        audio->setSendPreFader (*sends[0], true);

                    startPluginExport (22);
                    break;
                }

                case 2:
                {
                    check (std::abs (ratio (22) - 1.0) < 0.05,
                           fmt ("envíos: pre-fader suena aunque el fader esté al mínimo (%.3f, esperado 1)", ratio (22)));

                    // Un efecto en el Aux afecta a lo que llega por el envío
                    if (auto* aux = audio->getAuxTrack (0))
                        if (auto* fx = audio->addEffect (aux->pluginList, "valleyUtility"))
                            if (auto* g = findParam (*fx, "gain"))
                                g->setParameter (-6.0206f, juce::sendNotificationSync);

                    startPluginExport (23);
                    break;
                }

                case 3:
                {
                    check (std::abs (ratio (23) - 0.5) < 0.03, juce::String::formatted ("buses: los efectos del Aux suenan (%.3f, esperado 0,5)", ratio (23)));

                    for (auto* sn : AudioEngine::getSends (*a))
                        audio->removeSend (*sn);

                    setFaderDb (*a, 0.0f);
                    audio->setTrackOutputToBus (*a, 1);
                    check (AudioEngine::getTrackDestination (*a) == audio->getAuxTrack (1) && audio->getAuxTrack (1) != nullptr,
                           "buses: salida de la pista a un bus");
                    startPluginExport (24);
                    break;
                }

                case 4:
                {
                    routingBus = ratio (24);
                    check (routingBus > 0.6, juce::String::formatted ("buses: la pista suena por el bus (%.3f)", routingBus));
                    setFaderDb (*audio->getAuxTrack (1), -6.0206f);
                    startPluginExport (25);
                    break;
                }

                case 5:
                {
                    check (std::abs (ratio (25) / routingBus - 0.5) < 0.03,
                           juce::String::formatted ("buses: el fader del Aux manda (%.3f, esperado 0,5)", ratio (25) / routingBus));

                    // Track Stack de suma con la pista
                    audio->setTrackOutputToBus (*a, -1);
                    auto* stack = audio->createTrackStack ({ a });
                    check (stack != nullptr && audio->getStackOf (*a) == stack && audio->getStackChildren (*stack).size() == 1
                             && audio->getTracks().indexOf (stack) == audio->getTracks().indexOf (a) - 1,
                           "Track Stack: se crea encima de sus pistas");

                    if (stack != nullptr)
                    {
                        setFaderDb (*stack, -6.0206f);
                        audio->setStackFolded (*stack, true);
                        check (audio->isHiddenInFoldedStack (*a), "Track Stack: plegar oculta sus pistas");
                        audio->setStackFolded (*stack, false);
                    }

                    startPluginExport (26);
                    break;
                }

                case 6:
                {
                    check (std::abs (ratio (26) / routingBus - 0.5) < 0.03,
                           juce::String::formatted ("Track Stack: suma sus pistas y su fader manda (%.3f, esperado 0,5)", ratio (26) / routingBus));

                    // Guardar y abrir: envío pre a -3 dB, stack, grupo y entrada de grabación
                    if (auto* sn = audio->addSend (*a, 0))
                    {
                        audio->setSendPreFader (*sn, true);
                        sn->setGainDb (-3.0f);
                    }

                    audio->setMixGroup (*a, 2);
                    auto* r = addToneTrack ("R", folder.getChildFile ("tono_enrutado.wav"));

                    if (r != nullptr)
                        audio->setTrackInputSource (*r, audio->getAuxTrack (1));

                    exporter.reset();
                    routingProject = folder.getChildFile ("enrutado.valleys");
                    te::EditFileOperations (audio->getEdit()).writeToFile (routingProject, false);
                    check (audio->openProject (routingProject), "enrutado: abrir el proyecto guardado");

                    a = routingTrack ("A");
                    auto* stack = a != nullptr ? audio->getStackOf (*a) : nullptr;
                    auto sends = a != nullptr ? AudioEngine::getSends (*a) : juce::Array<te::AuxSendPlugin*>();
                    auto* r2 = routingTrack ("R");
                    check (a != nullptr && stack != nullptr && sends.size() == 1 && sends[0]->getBusNumber() == 0
                             && AudioEngine::isSendPreFader (*sends[0]) && std::abs (sends[0]->getGainDb() + 3.0f) < 0.05f
                             && audio->getAuxTrack (0) != nullptr && audio->getAuxTrack (1) != nullptr
                             && AudioEngine::getMixGroup (*a) == 2
                             && r2 != nullptr && audio->getTrackInputSource (*r2) == audio->getAuxTrack (1),
                           "enrutado: envíos, buses, stack, grupo y entrada se guardan con el proyecto");

                    if (stack != nullptr)
                    {
                        audio->dissolveStack (*stack);
                        a = routingTrack ("A");
                        check (a != nullptr && AudioEngine::getTrackDestination (*a) == nullptr && routingTrack ("Stack 1") == nullptr,
                               "Track Stack: deshacerlo devuelve sus pistas al máster");
                    }

                    // Grupo de mezcla: volumen, mute y solo enlazados
                    if (a != nullptr && r2 != nullptr)
                    {
                        audio->setMixGroup (*r2, 2);
                        setFaderDb (*r2, -2.0f);
                        audio->setTrackVolumeDb (*a, -6.0f);
                        audio->setTrackMute (*a, true);
                        check (std::abs (r2->getVolumePlugin()->getVolumeDb() + 8.0f) < 0.05f && r2->isMuted (false),
                               juce::String::formatted ("grupos: el volumen y el mute se mueven juntos (%.2f dB)", r2->getVolumePlugin()->getVolumeDb()));
                        audio->setTrackMute (*a, false);
                        audio->setMixGroup (*r2, 0);
                        audio->setTrackVolumeDb (*a, -3.0f);
                        check (std::abs (r2->getVolumePlugin()->getVolumeDb() + 8.0f) < 0.05f, "grupos: fuera del grupo ya no se mueve");
                        r2->setMute (true);
                    }

                    // Bounce in situ: efecto (-6 dB) incluido, fader (-3 dB) no
                    if (a != nullptr)
                    {
                        for (auto* sn : AudioEngine::getSends (*a))
                            audio->removeSend (*sn);

                        if (auto* fx = audio->addEffect (a->pluginList, "valleyUtility"))
                            if (auto* g = findParam (*fx, "gain"))
                                g->setParameter (-6.0206f, juce::sendNotificationSync);

                        AudioEngine::BounceOptions o;
                        o.tailSeconds = 0.0;
                        juce::String err;
                        auto* nt = audio->bounceInPlace (*a, {}, o, &err);
                        check (nt != nullptr && a->isMuted (false) && nt->getClips().size() == 1
                                 && AudioEngine::getTrackKind (*nt) == AudioEngine::TrackKind::audio,
                               "bounce in situ: pista nueva y la original silenciada  " + err);
                    }

                    startPluginExport (27);
                    break;
                }

                case 7:
                {
                    check (std::abs (ratio (27) - 0.5) < 0.03,
                           juce::String::formatted ("bounce in situ: suena igual que la pista con su efecto (%.3f, esperado 0,5)", ratio (27)));

                    // Reemplazar una pista de instrumento entera
                    auto* s = audio->addInstrumentTrack();

                    if (s != nullptr)
                    {
                        s->setName ("S");

                        if (auto clip = s->insertMIDIClip ("notas", audio->getEdit().tempoSequence.toTime (
                                                               te::BeatRange (te::BeatPosition(), te::BeatDuration::fromBeats (4.0))), nullptr))
                            for (int b = 0; b < 4; ++b)
                                clip->getSequence().addNote (60, te::BeatPosition::fromBeats (b), te::BeatDuration::fromBeats (0.5), 110, 0, nullptr);

                        const int count = audio->getTracks().size();
                        const int index = audio->getTracks().indexOf (s);
                        AudioEngine::BounceOptions o;
                        o.newTrack = false;
                        o.includeVolumePan = true;
                        juce::String err;
                        auto* nt = audio->bounceInPlace (*s, {}, o, &err);
                        double level = -1.0;

                        if (nt != nullptr && nt->getClips().size() == 1)
                            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (nt->getClips()[0]))
                                level = fileRms (wc->getAudioFile().getFile(), 0.0, 2.0);

                        check (nt != nullptr && audio->getTracks().size() == count && audio->getTracks().indexOf (nt) == index
                                 && routingTrack ("S") == nt && AudioEngine::getTrackKind (*nt) == AudioEngine::TrackKind::audio && level > 0.01,
                               juce::String::formatted ("bounce in situ: reemplazar una pista de sinte por su audio (nivel %.3f)  ", level) + err);
                    }

                    // Aux ocultas en el arreglo, mostrar, duplicar, mover y color
                    {
                        auto* aux = audio->getAuxTrack (0);
                        check (aux != nullptr && AudioEngine::isTrackHidden (*aux) && audio->isHiddenInArrange (*aux),
                               "pistas: las Aux de los envíos no salen en el arreglo (como en Logic)");

                        if (aux != nullptr)
                        {
                            audio->setTrackHidden (*aux, false);
                            check (! audio->isHiddenInArrange (*aux), "pistas: una Aux se puede mostrar en el arreglo");
                        }

                        if (auto* c = addToneTrack ("C", folder.getChildFile ("tono_enrutado.wav")))
                        {
                            const int before = audio->getTracks().size();
                            audio->setTrackColourIndex (*c, 4);
                            auto* d = audio->duplicateTrack (*c, true);
                            auto* e = audio->duplicateTrack (*c, false);
                            check (d != nullptr && e != nullptr && audio->getTracks().size() == before + 2
                                     && d->getClips().size() == c->getClips().size() && e->getClips().isEmpty()
                                     && audio->getTracks().indexOf (e) == audio->getTracks().indexOf (c) + 1
                                     && AudioEngine::getTrackColourIndex (*d) == 4,
                                   "pistas: duplicar con y sin contenido (debajo, con su color)");

                            if (d != nullptr && ! d->getClips().isEmpty())
                                if (auto* ac = dynamic_cast<te::AudioClipBase*> (d->getClips()[0]))
                                {
                                    ac->setUsesProxy (true);   // como un clip copiado, grabado o duplicado
                                    check (! ac->canUseProxy(), "warp en tiempo real también en clips duplicados (sin proxies que dejaban Complex Pro mudo)");
                                }

                            if (d != nullptr)
                            {
                                const int i = audio->getTracks().indexOf (d);
                                audio->moveTrackBy (*d, -1);
                                check (audio->getTracks().indexOf (d) == i - 1, "pistas: subir una pista");
                            }

                            // Bounce in situ de un clip: pista nueva y solo ese clip silenciado
                            if (! c->getClips().isEmpty())
                            {
                                auto* clip = c->getClips()[0];
                                AudioEngine::BounceOptions o;
                                o.tailSeconds = 0.0;
                                juce::String err;
                                auto* nt = audio->bounceInPlace (*c, { clip }, o, &err);
                                double level = -1.0;

                                if (nt != nullptr && nt->getClips().size() == 1)
                                    if (auto* wc = dynamic_cast<te::WaveAudioClip*> (nt->getClips()[0]))
                                        level = fileRms (wc->getAudioFile().getFile(), 0.0, 1.0);

                                check (nt != nullptr && ! c->isMuted (false) && clip->isMuted() && level > 0.01,
                                       juce::String::formatted ("bounce in situ de un clip: silencia el clip, no la pista (nivel %.3f)  ", level) + err);
                            }

                            // Crossfader A/B
                            audio->setCrossfadeSide (*c, 2);
                            check (AudioEngine::getCrossfadeSide (*c) == 2 && audio->getCrossfaderParam (false) != nullptr
                                     && AudioEngine::getEffects (c->pluginList).isEmpty(),
                                   "crossfader: la pista va al lado B y el máster tiene el crossfader (oculto en la lista de efectos)");
                            audio->setCrossfadeSide (*c, 0);
                            check (AudioEngine::getCrossfadeSide (*c) == 0, "crossfader: quitar el lado");
                        }
                    }

                    // Bucle de clip MIDI, desactivar clips (0), unir audio (Ctrl+J) y mover efectos
                    {
                        auto* inst = audio->addInstrumentTrack();
                        te::MidiClip* mc = nullptr;

                        if (inst != nullptr)
                            if (auto clip = inst->insertMIDIClip ("bucle", audio->getEdit().tempoSequence.toTime (
                                                                      te::BeatRange (te::BeatPosition(), te::BeatDuration::fromBeats (4.0))), nullptr))
                            {
                                clip->getSequence().addNote (60, te::BeatPosition(), te::BeatDuration::fromBeats (1.0), 100, 0, nullptr);
                                mc = clip.get();
                            }

                        if (mc != nullptr)
                        {
                            const bool looped = ClipHelpers::makeLoop (*mc);
                            mc->setEnd (audio->getEdit().tempoSequence.toTime (te::BeatPosition::fromBeats (16.0)), true);
                            check (looped && mc->isLooping() && std::abs (mc->getLoopLengthBeats().inBeats() - 4.0) < 1.0e-6
                                     && std::abs (mc->getLengthInBeats().inBeats() - 16.0) < 1.0e-6,
                                   "bucle de clip: un clip MIDI de 1 compás se repite 4 veces al alargarlo desde arriba");

                            mc->setMuted (true);
                            check (mc->isMuted(), "desactivar un clip (tecla 0)");
                        }

                        if (auto* j = addToneTrack ("J", folder.getChildFile ("tono_enrutado.wav")))
                        {
                            audio->importAudio (folder.getChildFile ("tono_enrutado.wav"), *j, te::BeatPosition::fromBeats (8.0));
                            auto clips = j->getClips();
                            AudioEngine::BounceOptions o;
                            o.newTrack = false;
                            o.includeEffects = o.includeVolumePan = false;
                            o.tailSeconds = 0.0;
                            o.joinInPlace = true;
                            juce::String err;
                            auto* r = audio->bounceInPlace (*j, clips, o, &err);
                            check (clips.size() == 2 && r == j && j->getClips().size() == 1,
                                   "unir clips de audio (Ctrl+J): quedan en un solo clip en su pista  " + err);

                            auto* f1 = audio->addEffect (j->pluginList, "valleyUtility");
                            auto* f2 = audio->addEffect (j->pluginList, "valleyOverdrive");
                            auto* f3 = audio->addEffect (j->pluginList, "valleyGate");

                            if (f1 != nullptr && f2 != nullptr && f3 != nullptr)
                            {
                                audio->moveEffectTo (*f3, 0);
                                auto fx = AudioEngine::getEffects (j->pluginList);
                                check (fx.size() == 3 && fx[0] == f3 && fx[1] == f1 && fx[2] == f2, "mover un efecto arrastrando (al principio)");
                                audio->moveEffectTo (*f3, 2);
                                fx = AudioEngine::getEffects (j->pluginList);
                                check (fx.size() == 3 && fx[2] == f3 && fx[0] == f1, "mover un efecto arrastrando (al final)");
                            }
                        }
                    }

                    // Grabar varias pistas y tocar un instrumento mientras una pista de audio graba su salida
                    {
                        auto* inst = audio->addInstrumentTrack();
                        auto* rec1 = audio->addAudioTrack();
                        auto* rec2 = audio->addAudioTrack();

                        if (inst != nullptr && rec1 != nullptr && rec2 != nullptr)
                        {
                            audio->setTrackInputSource (*rec1, inst);
                            audio->selectTrack (rec1);
                            audio->setTrackMonitoring (*inst, true);
                            audio->setTrackArmed (*rec1, true);
                            audio->setTrackArmed (*rec2, true);

                            auto targets = audio->getRecordTargets();
                            bool instGetsMidi = false, instRecordsMidi = false, rec1RecordsInst = false, rec2RecordsInput = false;

                            for (auto* in : audio->getEdit().getAllInputDevices())
                            {
                                auto& dev = in->getInputDevice();

                                if (dev.getDeviceType() == te::InputDevice::physicalMidiDevice || dev.getDeviceType() == te::InputDevice::virtualMidiDevice)
                                {
                                    instGetsMidi = instGetsMidi || in->getTargets().contains (inst->itemID);
                                    instRecordsMidi = instRecordsMidi || (in->getTargets().contains (inst->itemID) && in->isRecordingEnabled (inst->itemID));
                                }

                                if (&dev == &inst->getWaveInputDevice())
                                    rec1RecordsInst = in->getTargets().contains (rec1->itemID) && in->isRecordingEnabled (rec1->itemID);

                                if (dev.getDeviceType() == te::InputDevice::waveDevice && in->getTargets().contains (rec2->itemID))
                                    rec2RecordsInput = in->isRecordingEnabled (rec2->itemID);
                            }

                            check (targets.size() == 2 && targets.contains (rec1) && targets.contains (rec2),
                                   "grabar: se pueden armar varias pistas a la vez");
                            check (instGetsMidi && ! instRecordsMidi,
                                   "grabar: el instrumento con I suena con el teclado sin estar seleccionado (y no graba MIDI)");
                            check (rec1RecordsInst, "grabar: la pista de audio graba la salida del instrumento mientras se toca");

                            if (! audio->getEdit().engine.getDeviceManager().getWaveInputDevices().empty())
                                check (rec2RecordsInput, "grabar: la otra pista armada graba la entrada de audio");

                            if (auto* comp = audio->addEffect (rec2->pluginList, "valleyCompressor"))
                            {
                                audio->setEffectSidechain (*comp, rec1->itemID);
                                check (comp->canSidechain() && comp->getSidechainSourceID() == rec1->itemID && comp->getNumWires() == 4,
                                       "sidechain: un compresor escucha a otra pista");
                            }

                            audio->setTrackSolo (*rec1, true);
                            audio->setTrackSolo (*rec2, true);
                            audio->clearAllSolo();
                            audio->clearAllArmed();
                            check (! rec1->isSolo (false) && ! rec2->isSolo (false) && ! AudioEngine::isTrackArmed (*rec1),
                                   "quitar todos los solos y desarmar todo de golpe");
                            audio->setTrackMonitoring (*inst, false);
                        }
                    }

                    // Pista Máster: tempo de la canción en rampa, volumen y parámetros
                    {
                        audio->setMasterTrackShown (true);
                        audio->setMasterLanes ({ "tempo", "vol", "xfade" });
                        const int i = audio->addTempoPoint (16.0, 140.0);
                        auto pts = audio->getTempoPoints();
                        const double mid = audio->getBpmAtBeat (8.0);
                        check (i == 1 && pts.size() == 2 && pts[0].ramp && std::abs (audio->getBpmAtBeat (20.0) - 140.0) < 0.01
                                 && mid > 125.0 && mid < 135.0,
                               juce::String::formatted ("tempo: rampa de 120 a 140 BPM (a mitad %.2f)", mid));

                        audio->setTempoRamp (0, false);
                        check (std::abs (audio->getBpmAtBeat (8.0) - 120.0) < 0.01, "tempo: salto sin rampa");
                        audio->setTempoPoint (1, 32.0, 90.0);
                        pts = audio->getTempoPoints();
                        check (pts.size() == 2 && std::abs (pts[1].beat - 32.0) < 1.0e-6 && std::abs (pts[1].bpm - 90.0) < 1.0e-6,
                               "tempo: mover un punto y cambiar su BPM");
                        audio->removeTempoPoint (1);
                        check (audio->getTempoPoints().size() == 1, "tempo: borrar un cambio de tempo");

                        auto* vol = audio->getMasterParam ("vol");
                        check (vol != nullptr && audio->getMasterParam ("xfade") != nullptr && audio->getMasterLanes().size() == 3
                                 && audio->getMasterParamChoices().size() >= 4,
                               "pista Máster: carriles de volumen, crossfader y tempo");
                        audio->setMasterTrackShown (false);
                    }

                    startBusRecordTest();
                    break;
                }

                // Grabar desde un bus (en tiempo real)
                case 8:
                {
                    if (routingWait-- > 0) { --routingStep; break; }
                    audio->getTransport().setPosition (te::TimePosition());
                    audio->toggleRecord();
                    routingWait = 25;   // 2,5 s
                    break;
                }

                case 9:
                {
                    if (routingWait-- > 0) { --routingStep; break; }
                    check (audio->isRecording(), "grabar desde un bus: graba");
                    audio->toggleRecord();
                    routingWait = 15;
                    break;
                }

                case 10:
                {
                    if (routingWait-- > 0) { --routingStep; break; }
                    auto* r = routingTrack ("R");
                    double level = -1.0;

                    if (r != nullptr)
                        for (auto* c : r->getClips())
                            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                                level = juce::jmax (level, fileRms (wc->getAudioFile().getFile(), 0.3, 1.5));

                    check (level > 0.1, juce::String::formatted ("grabar desde un bus: se graba lo que suena en el bus (nivel %.3f)", level));
                    inRoutingTests = false;
                    startRecordTests();
                    break;
                }

                default:
                    break;
            }
        }

        void startBusRecordTest()
        {
            auto* dev = audio->getDeviceManager().getCurrentAudioDevice();

            if (dev == nullptr)
            {
                std::cout << "  --    grabar desde un bus: omitido (no hay dispositivo de audio)" << std::endl;
                inRoutingTests = false;
                startRecordTests();
                return;
            }

            // A suena por el bus 5; R graba la salida de ese bus
            audio->newProject();
            audio->setBpm (120.0);
            audio->setCycleOn (false);
            auto settings = audio->getRecordSettings();
            settings.mode = RecordMode::takes;
            settings.countIn = false;
            audio->setRecordSettings (settings);

            auto tone = makeRoutingTone();
            auto* a = addToneTrack ("A", tone);
            auto* r = audio->addAudioTrack();

            for (auto* t : audio->getTracks())
                if (t != a && t != r)
                    audio->deleteTrack (t);

            if (a == nullptr || r == nullptr)
            {
                check (false, "grabar desde un bus: pistas de prueba");
                inRoutingTests = false;
                startRecordTests();
                return;
            }

            r->setName ("R");
            audio->setTrackOutputToBus (*a, 5);
            audio->setTrackInputSource (*r, audio->getAuxTrack (5));
            audio->selectTrack (r);
            routingStep = 8;
            routingWait = 15;
        }

        //==============================================================================
        // Grabación de audio (en tiempo real): solo si el dispositivo tiene entradas
        bool inRecordTests = false;
        int recordStep = 0, recordWait = 0;
        juce::AudioDeviceManager::AudioDeviceSetup setupBeforeRecording;

        void startRecordTests()
        {
            inEffectTests = false;
            inPluginTests = false;
            inCompTests = false;
            inRoutingTests = false;
            auto& adm = audio->getDeviceManager();
            auto* dev = adm.getCurrentAudioDevice();

            if (dev == nullptr || dev->getInputChannelNames().size() < 1)
            {
                std::cout << "  --    grabación de audio: omitida (el dispositivo no tiene entradas)" << std::endl;
                finishAll();
                return;
            }

            adm.getAudioDeviceSetup (setupBeforeRecording);
            auto setup = setupBeforeRecording;
            setup.useDefaultInputChannels = false;
            setup.inputChannels.clear();
            setup.inputChannels.setRange (0, juce::jmin (2, dev->getInputChannelNames().size()), true);
            adm.setAudioDeviceSetup (setup, true);

            audio->newProject();
            audio->setBpm (120.0);
            audio->setCycleOn (false);
            auto settings = audio->getRecordSettings();
            settings.mode = RecordMode::takes;
            settings.countIn = false;
            settings.audioInput = {};
            audio->setRecordSettings (settings);

            if (auto* t = audio->addAudioTrack())
                audio->selectTrack (t);

            inRecordTests = true;
            recordStep = 0;
            recordWait = 20;   // da tiempo a que aparezcan las entradas
        }

        void recordTick()
        {
            if (recordWait-- > 0)
                return;

            auto& transport = audio->getTransport();
            te::AudioTrack* track = nullptr;

            for (auto* t : audio->getTracks())
                if (AudioEngine::isAudioTrack (*t))
                    track = t;

            auto waveClips = [track]
            {
                juce::Array<te::WaveAudioClip*> r;

                if (track != nullptr)
                    for (auto* c : track->getClips())
                        if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                            r.add (wc);

                return r;
            };

            switch (recordStep++)
            {
                case 0:
                    check (audio->getAudioInputNames().size() > 0, "grabación de audio: hay entradas");
                    transport.setPosition (te::TimePosition());
                    audio->toggleRecord();
                    recordWait = 20;   // 2 s
                    break;

                case 1:
                    check (audio->isRecording(), "grabación de audio: graba");
                    audio->toggleRecord();
                    recordWait = 15;
                    break;

                case 2:
                {
                    auto clips = waveClips();
                    const bool ok = clips.size() == 1 && clips[0]->getSourceFileReference().getFile().existsAsFile();
                    check (ok, fmt ("grabación de audio: clip nuevo con su archivo (%d clips)", clips.size()));

                    if (ok)
                        check (std::abs (clips[0]->getPosition().getLength().inSeconds() - 2.0) < 0.5,
                               fmt ("grabación de audio: dura lo grabado (%.2f s)", clips[0]->getPosition().getLength().inSeconds()));

                    transport.setPosition (te::TimePosition());
                    audio->toggleRecord();
                    recordWait = 15;
                    break;
                }

                case 3:
                    audio->toggleRecord();
                    recordWait = 15;
                    break;

                case 4:
                {
                    auto clips = waveClips();
                    const int takes = clips.size() == 1 ? ClipHelpers::getNumTakes (*clips[0]) : -1;
                    check (clips.size() == 1 && takes == 2 && ClipHelpers::getCurrentTake (*clips[0]) == 1,
                           fmt ("grabación de audio: segunda pasada como toma (%d clips, %d tomas)", clips.size(), takes));

                    if (clips.size() == 1 && takes == 2)
                    {
                        ClipHelpers::setCurrentTake (*clips[0], 0);
                        check (ClipHelpers::getCurrentTake (*clips[0]) == 0
                                 && std::abs (clips[0]->getPosition().getLength().inSeconds() - 2.0) < 0.5,
                               "grabación de audio: elegir otra toma");
                    }

                    // Grabación en ciclo (1 compás = 2 s a 120 BPM): cada vuelta, una toma
                    for (auto* c : clips)
                        c->removeFromParent();

                    audio->setCycleRange ({ te::BeatPosition::fromBeats (8.0), te::BeatPosition::fromBeats (12.0) });
                    audio->setCycleOn (true);
                    transport.setPosition (te::TimePosition::fromSeconds (4.0));
                    audio->toggleRecord();
                    recordWait = 47;   // dos vueltas y un poco
                    break;
                }

                case 5:
                    audio->toggleRecord();
                    recordWait = 15;
                    break;

                case 6:
                {
                    auto clips = waveClips();
                    const int takes = clips.size() == 1 ? ClipHelpers::getNumTakes (*clips[0]) : -1;
                    check (clips.size() == 1 && takes >= 2,
                           fmt ("grabación en ciclo: una toma por vuelta (%d clips, %d tomas)", clips.size(), takes));

                    audio->setCycleOn (false);
                    audio->getDeviceManager().setAudioDeviceSetup (setupBeforeRecording, true);
                    inRecordTests = false;
                    finishAll();
                    break;
                }

                default:
                    break;
            }
        }

        //==============================================================================
        // Calidad de audio, medida (no a oído): alineación, conversión de frecuencia y aliasing
        static void writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double sr)
        {
            f.deleteFile();
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, (unsigned int) b.getNumChannels(), 32, {}, 0));

            if (w != nullptr)
            {
                os.release();
                w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            }
        }

        /** Exporta (en float de 32 bits) solo esas pistas y lo devuelve leído. */
        juce::AudioBuffer<float> renderTracks (juce::Array<te::Track*> tracks, double sr, double seconds, const juce::String& name = "calidad_render",
                                               int blockSize = 512)
        {
            auto& edit = audio->getEdit();
            auto file = folder.getChildFile (name + ".wav");
            file.deleteFile();
            juce::WavAudioFormat wav;

            te::Renderer::Parameters p (edit);
            p.destFile = file;
            p.audioFormat = &wav;
            p.bitDepth = 32;
            p.sampleRateForAudio = sr;
            p.blockSizeForAudio = blockSize;
            p.time = { te::TimePosition(), te::TimePosition::fromSeconds (seconds) };
            p.tracksToDo = te::toBitSet (tracks);
            p.usePlugins = true;
            p.useMasterPlugins = false;
            p.canRenderInMono = false;
            p.checkNodesForAudio = false;
            p.ditheringEnabled = false;
            te::Renderer::renderToFile ("calidad", p);

            juce::AudioBuffer<float> b;
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();

            if (std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (file)); r != nullptr)
            {
                b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
                r->read (&b, 0, b.getNumSamples(), 0, true, true);
            }

            return b;
        }

        static int peakIndex (const juce::AudioBuffer<float>& b)
        {
            int idx = -1;
            float peak = 0.0f;

            for (int i = 0; i < b.getNumSamples(); ++i)
                if (std::abs (b.getSample (0, i)) > peak)
                {
                    peak = std::abs (b.getSample (0, i));
                    idx = i;
                }

            return idx;
        }

        /** Espectro (ventana de Blackman-Harris de 4 términos, -92 dB de lóbulos) de 65536 muestras del centro. */
        static std::vector<float> spectrum (const juce::AudioBuffer<float>& b)
        {
            constexpr int order = 16, n = 1 << order;
            std::vector<float> data ((size_t) n * 2, 0.0f);

            if (b.getNumSamples() < n + 1000)
                return {};

            const int start = (b.getNumSamples() - n) / 2;

            for (int i = 0; i < n; ++i)
            {
                const double t = (double) i / (n - 1);
                const double w = 0.35875 - 0.48829 * std::cos (2 * juce::MathConstants<double>::pi * t)
                               + 0.14128 * std::cos (4 * juce::MathConstants<double>::pi * t) - 0.01168 * std::cos (6 * juce::MathConstants<double>::pi * t);
                data[(size_t) i] = (float) (b.getSample (0, start + i) * w);
            }

            juce::dsp::FFT fft (order);
            fft.performFrequencyOnlyForwardTransform (data.data());
            data.resize ((size_t) n / 2);
            return data;
        }

        /** Componente más fuerte que no sea ninguna de las frecuencias esperadas, en dB respecto a la mayor. */
        static double worstSpurDb (const std::vector<float>& mag, double sr, std::vector<double> expected, double guardHz = 120.0)
        {
            if (mag.empty())
                return 0.0;

            const double binHz = sr / (double) (mag.size() * 2);
            float top = 0.0f, spur = 0.0f;

            for (size_t i = 0; i < mag.size(); ++i)
            {
                const double f = (double) i * binHz;
                top = std::max (top, mag[i]);
                bool near = f < 30.0;

                for (double e : expected)
                    near = near || std::abs (f - e) < guardHz;

                if (! near)
                    spur = std::max (spur, mag[i]);
            }

            return 20.0 * std::log10 (std::max (1.0e-12, (double) spur / std::max (1.0e-12, (double) top)));
        }

        void runQualityTests()
        {
            std::cout << "  ..    calidad de audio (medida)" << std::endl;
            audio->newProject();

            for (auto* t : audio->getTracks())
                audio->deleteTrack (t);

            // 1. Compensación del retardo de los efectos: la pista con el efecto sigue alineada
            {
                auto impulse = makeImpulse();   // 44,1 kHz, golpe de 0,5 en 0,5 s

                for (const char* type : { "valleyLimiter", "valleySaturator", "valleyOverdrive" })
                {
                    auto* a = audio->addAudioTrack();
                    auto* b = audio->addAudioTrack();

                    if (a == nullptr || b == nullptr)
                        continue;

                    for (auto* t : { a, b })
                        if (auto* c = audio->importAudio (impulse, *t, te::BeatPosition()))
                            c->setAutoTempo (false);

                    auto* fxPlugin = audio->addEffect (a->pluginList, type);

                    if (auto* od = dynamic_cast<fx::Effect*> (fxPlugin))
                        if (juce::String (type) == "valleyOverdrive")
                            od->getParam (0).setParameter (0.0f, juce::sendNotificationSync);   // sin apenas saturar

                    const auto ra = renderTracks ({ a }, 44100.0, 1.0);
                    const auto rb = renderTracks ({ b }, 44100.0, 1.0);
                    const int ia = peakIndex (ra), ib = peakIndex (rb);
                    const int lat = fxPlugin != nullptr ? juce::roundToInt (fxPlugin->getLatencySeconds() * 44100.0) : -1;

                    check (ia >= 0 && ib >= 0 && std::abs (ia - ib) <= 1,
                           fmt ("calidad: %s alineado con las demás pistas (desfase %d muestras, retardo compensado %d)",
                                                    type, ia - ib, lat));

                    audio->deleteTrack (a);
                    audio->deleteTrack (b);
                }
            }

            // 2. Audio de 44,1 kHz exportado a 48 kHz: conversión limpia (lo que no sea el tono, muy por debajo)
            {
                const double srcRate = 44100.0;
                juce::AudioBuffer<float> tone (2, (int) (srcRate * 4.0));

                for (int i = 0; i < tone.getNumSamples(); ++i)
                {
                    const double t = i / srcRate;
                    const float v = (float) (0.35 * std::sin (2 * juce::MathConstants<double>::pi * 1000.0 * t)
                                           + 0.35 * std::sin (2 * juce::MathConstants<double>::pi * 15000.0 * t));
                    tone.setSample (0, i, v);
                    tone.setSample (1, i, v);
                }

                auto f = folder.getChildFile ("tonos_44k.wav");
                writeWav (f, tone, srcRate);

                if (auto* t = audio->addAudioTrack())
                {
                    if (auto* c = audio->importAudio (f, *t, te::BeatPosition()))
                        c->setAutoTempo (false);

                    const auto r = renderTracks ({ t }, 48000.0, 3.5, "calidad_src");
                    const double spur = worstSpurDb (spectrum (r), 48000.0, { 1000.0, 15000.0 });
                    check (spur < -90.0, fmt ("calidad: 44,1 → 48 kHz al exportar sin artefactos (peor componente %.1f dB)", spur));
                    audio->deleteTrack (t);
                }
            }

            // 3. Volumen (LUFS) y pico real, con los casos de prueba de la EBU (Tech 3341)
            {
                const double sr = 48000.0;
                juce::AudioBuffer<float> sine (2, (int) (sr * 10.0));

                for (int i = 0; i < sine.getNumSamples(); ++i)
                {
                    const float v = (float) (std::pow (10.0, -23.0 / 20.0) * std::sin (2 * juce::MathConstants<double>::pi * 1000.0 * i / sr));
                    sine.setSample (0, i, v);
                    sine.setSample (1, i, v);
                }

                auto f = folder.getChildFile ("ebu_1k_-23.wav");
                writeWav (f, sine, sr);
                const auto li = measureLoudness (f);
                check (li.valid && std::abs (li.integratedLufs + 23.0) < 0.1,
                       juce::String::formatted ("calidad: medida de volumen (EBU: seno de 1 kHz a -23 dBFS = -23 LUFS; medido %.2f)", li.integratedLufs));

                // Pico entre muestras: un seno a fs/4 desfasado 45° tiene las muestras 3 dB por debajo de su pico real
                juce::AudioBuffer<float> isp (2, (int) sr * 2);

                for (int i = 0; i < isp.getNumSamples(); ++i)
                {
                    const float v = (float) (0.5 * std::sin (juce::MathConstants<double>::halfPi * i + juce::MathConstants<double>::pi / 4.0));
                    isp.setSample (0, i, v);
                    isp.setSample (1, i, v);
                }

                auto f2 = folder.getChildFile ("pico_real.wav");
                writeWav (f2, isp, sr);
                const auto tp = measureLoudness (f2);
                check (tp.valid && std::abs (tp.truePeakDb + 6.02) < 0.3 && tp.samplePeakDb < -8.5,
                       juce::String::formatted ("calidad: pico real entre muestras (esperado -6,0 dBTP; medido %.2f, muestras %.2f dB)",
                                                tp.truePeakDb, tp.samplePeakDb));

                // Normalizar a -14 LUFS al guardar (24 bits con dither) y volver a medir
                auto f3 = folder.getChildFile ("normalizado.wav");
                const float gain = (float) juce::Decibels::decibelsToGain (-14.0 - li.integratedLufs);
                const auto err = writeWithGain (f, f3, 24, gain);
                const auto ln = measureLoudness (f3);
                check (err.isEmpty() && ln.valid && std::abs (ln.integratedLufs + 14.0) < 0.1,
                       juce::String::formatted ("calidad: normalizar a -14 LUFS (medido %.2f)", ln.integratedLufs));
            }

            // 5. Automatización por trozos de 32 muestras: un fundido automatizado no deja escalones ("zipper")
            {
                const double sr = 48000.0;
                juce::AudioBuffer<float> tone (2, (int) (sr * 4.5));

                for (int i = 0; i < tone.getNumSamples(); ++i)
                {
                    const float v = (float) (0.25 * std::sin (2 * juce::MathConstants<double>::pi * 1000.0 * i / sr));
                    tone.setSample (0, i, v);
                    tone.setSample (1, i, v);
                }

                auto f = folder.getChildFile ("tono_1k.wav");
                writeWav (f, tone, sr);

                if (auto* t = audio->addAudioTrack())
                {
                    if (auto* c = audio->importAudio (f, *t, te::BeatPosition()))
                        c->setAutoTempo (false);

                    if (auto* sat = dynamic_cast<fx::Effect*> (audio->addEffect (t->pluginList, "valleySaturator")))
                    {
                        sat->getParam (1).setParameter (5.0f, juce::sendNotificationSync);   // curva digital: ganancia limpia
                        auto& curve = sat->getParam (2).getCurve();                         // salida: de 0 a -30 dB en 3 s
                        curve.addPoint (te::TimePosition::fromSeconds (0.5), 0.0f, 0.0f, nullptr);
                        curve.addPoint (te::TimePosition::fromSeconds (3.5), -30.0f, 0.0f, nullptr);
                    }

                    const auto r = renderTracks ({ t }, sr, 4.0, "calidad_fundido");
                    // Con la automatización una vez por bloque (512 muestras) salen bandas a ±94 Hz del tono hacia -54 dB
                    const double spur = worstSpurDb (spectrum (r), sr, { 1000.0 }, 30.0);
                    check (spur < -70.0, fmt ("calidad: fundido automatizado sin escalones (peor componente %.1f dB; por bloques de 512, -54)", spur));
                    audio->deleteTrack (t);
                }
            }

            // 6. Congelar una pista: el archivo congelado suena igual que la pista en directo, y al editarla se descongela
            {
                auto f = folder.getChildFile ("tono_1k.wav");

                if (auto* empty = audio->addAudioTrack())
                {
                    const auto err = audio->setFrozen (*empty, true);
                    check (err.isNotEmpty() && ! AudioEngine::isFrozen (*empty), txt ("congelar: una pista vacía no se congela (y lo explica)"));
                    audio->deleteTrack (empty);
                }

                if (auto* t = audio->addAudioTrack())
                {
                    te::Clip* clip = audio->importAudio (f, *t, te::BeatPosition());

                    if (clip != nullptr)
                        if (auto* ac = dynamic_cast<te::AudioClipBase*> (clip))
                            ac->setAutoTempo (false);

                    // El resultado no depende del tamaño de búfer (ni de la frecuencia de la tarjeta)
                    auto checkBlockSizes = [&] (const juce::String& what, bool exactFromStart)
                    {
                        for (double rate : { 48000.0, 44100.0 })
                        {
                            const auto a = renderTracks ({ t }, rate, 2.0, "calidad_bufer_a", 512);
                            const auto b = renderTracks ({ t }, rate, 2.0, "calidad_bufer_b", 256);
                            const auto c = renderTracks ({ t }, rate, 2.0, "calidad_bufer_c", 441);
                            const int len = std::min ({ a.getNumSamples(), b.getNumSamples(), c.getNumSamples() });
                            float worst = len > 4096 ? 0.0f : 1.0f, worstLate = worst;
                            int lastDiff = -1;

                            for (int i = 0; i < len; ++i)
                            {
                                const float d = std::max (std::abs (a.getSample (0, i) - b.getSample (0, i)), std::abs (a.getSample (0, i) - c.getSample (0, i)));
                                worst = std::max (worst, d);

                                if (d > 1.0e-4f)
                                    lastDiff = i;

                                if (i >= 4096)
                                    worstLate = std::max (worstLate, d);
                            }

                            check (worstLate < 1.0e-4f && (! exactFromStart || worst < 1.0e-4f),
                                   what + fmt (": el sonido no depende del búfer (512/256/441 a %.0f Hz: mayor diferencia %.6f)", rate, exactFromStart ? worst : worstLate));

                            // Conocido (docs/PARA_COLABORAR.md): con un efecto con latencia, el principio de un render sale
                            // en silencio durante parte del primer bloque, y cuánto depende del tamaño de búfer
                            if (! exactFromStart && worst >= 1.0e-4f)
                                std::cout << "  --    " << what << fmt (": al empezar el render (%.0f Hz), hasta la muestra %d depende del búfer (conocido)", rate, lastDiff)
                                          << std::endl;
                        }
                    };

                    checkBlockSizes ("calidad: clip solo", true);

                    auto* sat = dynamic_cast<fx::Effect*> (audio->addEffect (t->pluginList, "valleySaturator"));

                    if (sat != nullptr)
                        sat->getParam (0).setParameter (12.0f, juce::sendNotificationSync);   // +12 dB de drive: que se note

                    checkBlockSizes ("calidad: con Saturator", true);
                    const auto err = audio->setFrozen (*t, true);
                    const auto freezeFile = te::TemporaryFileManager::getFreezeFileForTrack (*t);
                    check (err.isEmpty() && AudioEngine::isFrozen (*t) && freezeFile.existsAsFile(),
                           txt ("congelar: la pista se congela y tiene su archivo ") + err);
                    check (sat != nullptr && sat->isFrozen(), "congelar: el efecto deja de procesar (no gasta CPU)");

                    // El archivo congelado, igual que la pista en directo (exportar siempre la calcula en directo)
                    if (std::unique_ptr<juce::AudioFormatReader> reader (te::AudioFileUtils::createReaderFor (audio->getEngine(), freezeFile)); reader != nullptr)
                    {
                        const auto live = renderTracks ({ t }, reader->sampleRate, 2.0, "calidad_congelar",
                                                        audio->getEngine().getDeviceManager().getBlockSize());
                        juce::AudioBuffer<float> frozen ((int) reader->numChannels, (int) reader->lengthInSamples);
                        reader->read (&frozen, 0, frozen.getNumSamples(), 0, true, true);

                        float worst = 1.0f;
                        const int len = std::min (live.getNumSamples(), frozen.getNumSamples()) - 1;

                        if (len > (int) reader->sampleRate)
                        {
                            worst = 0.0f;

                            for (int i = 0; i < len; ++i)
                                worst = std::max (worst, std::abs (live.getSample (0, i) - frozen.getSample (0, i)));
                        }

                        check (worst < 1.0e-4f, fmt ("congelar: suena igual que en directo (mayor diferencia %.6f, %d muestras)", worst, len));
                    }
                    else
                    {
                        check (false, "congelar: leer el archivo congelado");
                    }

                    // Editar la pista congelada (mover su clip) la descongela, para que nunca suene una versión vieja
                    juce::Thread::sleep (1600);

                    if (clip != nullptr)
                        clip->setStart (te::TimePosition::fromSeconds (0.25), true, false);

                    audio->flushPendingUnfreezes();
                    check (! AudioEngine::isFrozen (*t) && (sat == nullptr || ! sat->isFrozen()),
                           "congelar: al editar la pista se descongela sola");

                    audio->deleteTrack (t);
                }
            }

            // 4. Saturator con mucho drive a un agudo: sin aliasing audible (solo armónicos del tono)
            {
                const double sr = 48000.0;
                const double f0 = 7000.0;
                juce::AudioBuffer<float> tone (2, (int) (sr * 4.0));

                for (int i = 0; i < tone.getNumSamples(); ++i)
                {
                    const float v = (float) (0.5 * std::sin (2 * juce::MathConstants<double>::pi * f0 * i / sr));
                    tone.setSample (0, i, v);
                    tone.setSample (1, i, v);
                }

                auto f = folder.getChildFile ("tono_7k.wav");
                writeWav (f, tone, sr);

                if (auto* t = audio->addAudioTrack())
                {
                    if (auto* c = audio->importAudio (f, *t, te::BeatPosition()))
                        c->setAutoTempo (false);

                    if (auto* sat = dynamic_cast<fx::Effect*> (audio->addEffect (t->pluginList, "valleySaturator")))
                        sat->getParam (0).setParameter (18.0f, juce::sendNotificationSync);   // +18 dB de drive

                    const auto r = renderTracks ({ t }, sr, 3.5);
                    // Armónicos impares legítimos por debajo de Nyquist: 7, 21 kHz (los demás caen fuera)
                    const double spur = worstSpurDb (spectrum (r), sr, { f0, 3 * f0 });
                    check (spur < -75.0, juce::String::formatted ("calidad: Saturator +18 dB a 7 kHz sin aliasing audible (peor componente %.1f dB)", spur));
                    audio->deleteTrack (t);
                }
            }

            // 5. Lo muy flojo (−90 dBFS) sale de un efecto como entró: nada lo recorta al pasar por cero
            {
                const double sr = 48000.0, f0 = 997.0;             // no 1000: a 48 muestras por ciclo, ninguna cae cerca de cero
                juce::AudioBuffer<float> tone (2, (int) (sr * 4.0));

                for (int i = 0; i < tone.getNumSamples(); ++i)
                    for (int c = 0; c < 2; ++c)
                        tone.setSample (c, i, (float) (3.16e-5 * std::sin (2 * juce::MathConstants<double>::pi * f0 * i / sr)));

                auto f = folder.getChildFile ("tono_flojo.wav");
                writeWav (f, tone, sr);

                if (auto* t = audio->addAudioTrack())
                {
                    if (auto* c = audio->importAudio (f, *t, te::BeatPosition()))
                        c->setAutoTempo (false);

                    audio->addEffect (t->pluginList, "valleyUtility");
                    const double spur = worstSpurDb (spectrum (renderTracks ({ t }, sr, 3.5)), sr, { f0 });
                    check (spur < -60.0, juce::String::formatted ("calidad: un tono a -90 dBFS sale limpio de un efecto (peor componente %.1f dB)", spur));
                    audio->deleteTrack (t);
                }
            }
        }

        //==============================================================================
        /** Kickopotamus: cada nota toca el bombo que calcula el motor de Bombo (comprobado aparte contra el original,
            Tests/Kick), en su muestra exacta, con su velocidad, al tempo del proyecto y con cualquier bloque. */
        void runKickTests()
        {
            std::cout << "  ..    Kickopotamus" << std::endl;
            audio->newProject();

            for (auto* t : audio->getTracks())
                audio->deleteTrack (t);

            audio->setBpm (150.0);
            auto* t = audio->addInstrumentTrack();
            auto* k = t != nullptr ? dynamic_cast<kick::Kickopotamus*> (audio->setNativeInstrument (*t, kick::Kickopotamus::xmlTypeName))
                                   : nullptr;
            check (k != nullptr && AudioEngine::getInstrumentOf (*t) == k, "Kickopotamus: es el instrumento de la pista");

            if (k == nullptr)
                return;

            const auto& lib = kick::PresetLibrary::get();
            check (lib.presets.size() == 450 && lib.styles.size() == 9, fmt ("Kickopotamus: %d presets de Bombo en %d estilos",
                                                                             (int) lib.presets.size(), (int) lib.styles.size()));
            k->loadPreset (7);
            check (k->getPresetIndex() == 7 && k->getKickName() == lib.presets[7].name, "Kickopotamus: cargar un preset");

            const double sr = 48000.0;
            auto reference = [&] (double bpm, int tr)
            {
                kick::Kick K;
                kick::parseKick (k->getKickJson().toStdString(), K);
                K.bpm = bpm;
                kick::RenderOptions o;
                o.sr = sr;
                o.tr = tr;
                return kick::renderKick (K, o);
            };

            // Diferencia mayor entre lo exportado y el bombo de referencia (por gain) en un tramo
            auto diff = [] (const juce::AudioBuffer<float>& out, int at, const kick::RenderResult& ref, int from, int len, float gain)
            {
                double worst = 0.0;

                for (int i = 0; i < len; ++i)
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        const int o = at + from + i, r = from + i;
                        const float a = o < out.getNumSamples() ? out.getSample (ch, o) : 0.0f;
                        const float b = r < ref.n ? gain * (ch == 0 ? ref.outL : ref.outR)[(size_t) r] : 0.0f;
                        worst = std::max (worst, (double) std::abs (a - b));
                    }

                return worst;
            };

            auto setNotes = [&] (std::initializer_list<std::tuple<double, int, int>> notes)
            {
                for (auto* c : t->getClips())
                    c->removeFromParent();

                auto& tempo = audio->getEdit().tempoSequence;
                auto clip = t->insertMIDIClip ("bombo", tempo.toTime (te::BeatRange (te::BeatPosition(), te::BeatDuration::fromBeats (8.0))), nullptr);

                if (clip != nullptr)
                    for (auto [beat, note, vel] : notes)
                        clip->getSequence().addNote (note, te::BeatPosition::fromBeats (beat), te::BeatDuration::fromBeats (0.2), vel, 0, nullptr);
            };

            // 1. Golpes en su sitio, con su velocidad; el que llega antes de acabar el anterior lo corta (fundido de 5 ms)
            setNotes ({ { 0.0, 36, 127 }, { 1.0, 36, 64 }, { 2.5, 36, 127 }, { 2.75, 36, 127 } });
            check (k->waitUntilReady (8000), "Kickopotamus: calcula el bombo en segundo plano");

            const auto ref = reference (150.0, 0);
            const int beat = (int) std::lround (sr * 60.0 / 150.0);
            const auto a = renderTracks ({ t }, sr, 2.2, "kick_512", 512);
            const int s25 = (int) std::lround (2.5 * beat), s275 = (int) std::lround (2.75 * beat);
            const int fade = (int) std::lround (5.0 * 0.001 * sr);
            const double peakRef = std::max (kick::peak (ref.outL), kick::peak (ref.outR));

            const double d1 = diff (a, 0, ref, 0, beat, 1.0f);
            const double d2 = diff (a, beat, ref, 0, beat, 64.0f / 127.0f);
            const double d3 = diff (a, s25, ref, 0, s275 - s25, 1.0f);
            const double d4 = diff (a, s275, ref, fade, ref.n - fade, 1.0f);
            check (ref.n == beat && peakRef > 0.5, fmt ("Kickopotamus: el golpe dura un tiempo a 150 BPM (%d muestras, pico %.2f)", ref.n, peakRef));
            check (std::max ({ d1, d2, d3, d4 }) < 1.0e-6,
                   fmt ("Kickopotamus: golpes exactos y en su muestra (diferencias %.1e %.1e %.1e %.1e)", d1, d2, d3, d4));

            // Mientras dura el fundido suenan las dos: la nueva entera y la anterior bajando en línea recta
            double fadeDiff = 0.0;

            for (int j = 0; j < fade && s275 + j < a.getNumSamples(); ++j)
                for (int ch = 0; ch < 2; ++ch)
                {
                    const auto& x = ch == 0 ? ref.outL : ref.outR;
                    const double expected = x[(size_t) j] + x[(size_t) (s275 - s25 + j)] * (double) (fade - j) / fade;
                    fadeDiff = std::max (fadeDiff, std::abs (a.getSample (ch, s275 + j) - expected));
                }

            check (fadeDiff < 1.0e-5, fmt ("Kickopotamus: la nota nueva corta la anterior con un fundido de 5 ms (diferencia %.1e)", fadeDiff));

            // 2. Mismo resultado con cualquier tamaño de bloque
            const auto b = renderTracks ({ t }, sr, 2.2, "kick_256", 256);
            const auto c = renderTracks ({ t }, sr, 2.2, "kick_441", 441);
            double blockDiff = 0.0;

            for (auto* other : { &b, &c })
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < std::min (a.getNumSamples(), other->getNumSamples()); ++i)
                        blockDiff = std::max (blockDiff, (double) std::abs (a.getSample (ch, i) - other->getSample (ch, i)));

            check (blockDiff == 0.0, fmt ("Kickopotamus: igual con bloques de 512, 256 y 441 (diferencia %.1e)", blockDiff));

            // 3. TECLADO: la nota afina el bombo (a la octava más cercana)
            k->setFollowNotes (true);
            const int key = k->getKey();
            setNotes ({ { 0.0, key + 2, 127 }, { 1.0, key + 19, 127 } });
            const auto up = reference (150.0, 2), down = reference (150.0, -5);
            const auto n = renderTracks ({ t }, sr, 1.0, "kick_teclado");
            const double t1 = diff (n, 0, up, 0, beat, 1.0f), t2 = diff (n, beat, down, 0, beat, 1.0f);
            check (std::max (t1, t2) < 1.0e-6, fmt ("Kickopotamus: TECLADO, +2 y -5 semitonos exactos (%.1e %.1e)", t1, t2));
            k->setFollowNotes (false);

            // 4. Sigue el tempo del proyecto
            audio->setBpm (140.0);
            setNotes ({ { 0.0, 36, 127 }, { 1.0, 36, 127 } });
            const auto ref140 = reference (140.0, 0);
            const auto m = renderTracks ({ t }, sr, 1.2, "kick_140");
            const int beat140 = (int) std::lround (sr * 60.0 / 140.0);
            const double e1 = diff (m, 0, ref140, 0, ref140.n, 1.0f), e2 = diff (m, beat140, ref140, 0, ref140.n, 1.0f);
            check (ref140.n == beat140 && std::max (e1, e2) < 1.0e-6,
                   fmt ("Kickopotamus: a 140 BPM el golpe dura %d muestras y suena en su sitio (%.1e %.1e)", ref140.n, e1, e2));

            // 5. Se guarda con el proyecto
            const auto json = k->getKickJson();
            auto file = folder.getChildFile ("kickopotamus" + juce::String (projectExtension));
            check (te::EditFileOperations (audio->getEdit()).writeToFile (file, false), "Kickopotamus: guardar el proyecto");
            check (audio->openProject (file), "Kickopotamus: abrir el proyecto guardado");

            te::AudioTrack* reopened = nullptr;
            kick::Kickopotamus* k2 = nullptr;

            for (auto* tr : audio->getTracks())
                if (auto* found = dynamic_cast<kick::Kickopotamus*> (AudioEngine::getInstrumentOf (*tr)))
                {
                    reopened = tr;
                    k2 = found;
                }

            check (k2 != nullptr && k2->getKickJson() == json && k2->getPresetIndex() == 7, "Kickopotamus: el bombo vuelve igual");

            if (k2 != nullptr)
            {
                const auto again = renderTracks ({ reopened }, sr, 1.2, "kick_reabierto");
                double reopenDiff = 0.0;

                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < std::min (again.getNumSamples(), m.getNumSamples()); ++i)
                        reopenDiff = std::max (reopenDiff, (double) std::abs (again.getSample (ch, i) - m.getSample (ch, i)));

                check (reopenDiff == 0.0 && again.getNumSamples() > 0, fmt ("Kickopotamus: suena igual al reabrir (diferencia %.1e)", reopenDiff));
            }
        }

        void finishAll()
        {
            stopTimer();   // las pruebas con ratón atienden mensajes: el temporizador volvería a entrar aquí
            runKickTests();
            runCajaTests (*audio, folder, checker());
            runPercuTests (*audio, folder, checker());
            runGrilloTests (*audio, folder, checker());
            runSampleTests (*audio, folder, checker());
            runTrackDragTests (*audio, folder, checker());
            runFadeTests (*audio, folder, checker());
            runWarpTests (*audio, folder, checker());
            runCutTests (*audio, folder, checker());
            runTopobajoTests (*audio, folder, checker());
            runGraniteTests (*audio, folder, checker());
            runOrigin2Tests (*audio, folder, checker());
            runInsertTests (*audio, folder, checker());
            runChameleonTests (*audio, folder, checker());
            runQualityTests();
            runDropTests (*audio, folder, checker());
            runUseTests (*audio, folder, checker());
            runFaceTests (*audio, folder, checker());
            std::cout << (failures == 0 ? "== TODO BIEN ==" : "== HAY FALLOS ==") << std::endl;

            exporter.reset();
            audio.reset();
            juce::JUCEApplicationBase::getInstance()->setApplicationReturnValue (failures == 0 ? 0 : 1);
            juce::JUCEApplicationBase::quit();
        }

        int ticks = 0;

        void timerCallback() override
        {
            if (inRecordTests)
            {
                recordTick();
                return;
            }

            if (inRoutingTests)
            {
                if (routingStep < 8 && ! exportDone && ++ticks < 600)
                    return;

                ticks = 0;
                routingTick();
                return;
            }

            if (inCompTests)
            {
                if (! exportDone && ++ticks < 600)
                    return;

                ticks = 0;
                compTick();
                return;
            }

            if (inPluginTests)
            {
                if (! exportDone && ++ticks < 600)
                    return;

                ticks = 0;
                pluginTick();
                return;
            }

            if (inEffectTests)
            {
                if (! exportDone && ++ticks < 600)
                    return;

                ticks = 0;
                checkEffectResult();
                ++effectIndex;
                startNextEffectCase();
                return;
            }

            if (inStretchTests)
            {
                if (! exportDone && ++ticks < 600)
                    return;

                ticks = 0;
                checkStretchResult();
                ++stretchIndex;
                startNextStretchCase();
                return;
            }

            if (! exportDone && ++ticks < 600)
                return;

            ticks = 0;
            auto wav = folder.getChildFile ("autoprueba.wav");
            std::cout << "        export terminado: " << (exportDone ? "si" : "no") << "  tiempo: " << ticks / 10.0 << " s" << std::endl;
            check (exportDone && exportError.isEmpty() && wav.getSize() > 10000, "exportar a WAV  " + exportError);

            if (Exporter::canExportMp3())
            {
                std::atomic<float> progress { 0.0f };
                std::atomic<bool> stop { false };
                auto mp3 = folder.getChildFile ("autoprueba.mp3");
                auto err = encodeToMp3 (wav, mp3, 320, progress, stop);
                check (err.isEmpty() && mp3.getSize() > 1000, "codificar a MP3  " + err);
            }
            else
            {
                std::cout << "  --    MP3 no disponible en esta compilación" << std::endl;
            }

            startStretchTests();
        }
    };

    std::unique_ptr<SelfTest> selfTest;
}

void startSelfTest (const juce::File& folder)
{
    selfTest = std::make_unique<SelfTest> (folder);
}

void stopSelfTest()
{
    selfTest.reset();
}

}
