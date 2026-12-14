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
                             { ClipHelpers::WarpMode::complexPro, 0.0f, "Complex Pro" },
                             { ClipHelpers::WarpMode::complexPro, 12.0f, "Complex Pro +12" },
                             { ClipHelpers::WarpMode::beats, 0.0f, "Beats en bucle", true, false, 24 },
                             { ClipHelpers::WarpMode::texture, 0.0f, "Texture en bucle", true, false, 24 },
                             { ClipHelpers::WarpMode::complexPro, 0.0f, "Complex Pro en bucle", true, false, 24 },
                             { ClipHelpers::WarpMode::complexPro, 0.0f, "Complex Pro: costura del bucle", true, true, 0 },
                             { ClipHelpers::WarpMode::texture, 0.0f, "Texture: costura del bucle", true, true, 0 } };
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
                finishAll();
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
                    check (worst > -2.0, sc.name + juce::String::formatted (": sin bajón al dar la vuelta (peor %.1f dB)", worst));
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

            const double tolerance = sc.mode == ClipHelpers::WarpMode::texture ? 0.030 : 0.012;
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

            check (good == expected, sc.name + juce::String::formatted (": golpes a tiempo a 75 BPM (peor desvío %.1f ms)", worst * 1000.0));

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

        void finishAll()
        {
            stopTimer();
            std::cout << (failures == 0 ? "== TODO BIEN ==" : "== HAY FALLOS ==") << std::endl;

            exporter.reset();
            audio.reset();
            juce::JUCEApplicationBase::getInstance()->setApplicationReturnValue (failures == 0 ? 0 : 1);
            juce::JUCEApplicationBase::quit();
        }

        int ticks = 0;

        void timerCallback() override
        {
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
