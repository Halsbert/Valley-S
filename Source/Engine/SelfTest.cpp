/*
    Autoprueba de Valley S.  (Valley S.exe --selftest <carpeta>)

    Crea un proyecto con de todo, lo guarda, lo vuelve a abrir y comprueba que no
    se ha perdido nada. Después exporta a WAV (y a MP3 si está disponible).
    Escribe el resultado en la consola y sale con código 0 si todo fue bien.
*/

#include "AudioEngine.h"
#include "Exporter.h"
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

        void run()
        {
            std::cout << "== Autoprueba de Valley S. ==" << std::endl;
            audio = std::make_unique<AudioEngine>();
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
                    check (AudioEngine::getParameterDisplayName (*cutoff).endsWith (txt ("Corte del filtro")), "nombre del parámetro");
                }

                if (auto* vp = track2->getVolumePlugin())
                    check (AudioEngine::getParameterDisplayName (*vp->volParam) == txt ("Pista: volumen"), "nombre del volumen de pista");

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

                    if (envPlugins.size() == 2)
                        audio->normaliseClipEnvelopes (*audioTrack, *envPlugins[0]->getAutomatableParameters()[0]);
                }
            }

            // Autoguardado con copias
            audio->autosaveNow();
            check (! audio->getAutosaveCopies().isEmpty(), "autoguardado");

            // La automatización se mueve con el clip (de la pista 1 a la 2, 6 tiempos más tarde)
            audio->transferAutomation (*track1, clip->getEditBeatRange(), *track2, 6.0, true);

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

        void timerCallback() override
        {
            static int ticks = 0;

            if (! exportDone && ++ticks < 600)
                return;

            stopTimer();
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

            std::cout << (failures == 0 ? "== TODO BIEN ==" : "== HAY FALLOS ==") << std::endl;

            exporter.reset();
            audio.reset();
            juce::JUCEApplicationBase::getInstance()->setApplicationReturnValue (failures == 0 ? 0 : 1);
            juce::JUCEApplicationBase::quit();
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
