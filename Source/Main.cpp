#include "Engine/AudioEngine.h"
#include "Engine/Benchmark.h"
#include "Engine/StressTest.h"
#include "Engine/VirtualDevice.h"
#include "Engine/Kick/Kickopotamus.h"
#include "Engine/Origin2/Origin2.h"
#include "Engine/Percu/Percuspin.h"
#include "Engine/Grillo/Grillo.h"
#include "UI/MainComponent.h"

namespace valley::stretch { void runBench(); }

namespace valley
{
    void startSelfTest (const juce::File&);
    void stopSelfTest();
    std::shared_ptr<void> validateOrigin(AudioEngine&,VirtualAudioDriver&,std::function<void(bool)>);
    int runOriginProbe (AudioEngine&, const juce::File& jobs, const juce::File& folder);
    bool openOriginEditor (juce::Component&, int preset);

    class MainWindow  : public juce::DocumentWindow
    {
    public:
        MainWindow (AudioEngine& a)
            : DocumentWindow ("Valley S", Colours::background, DocumentWindow::allButtons), audio (a)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (content = new MainComponent (audio), true);
            setResizable (true, true);
            setResizeLimits (960, 600, 10000, 10000);
            const bool maximised = placeOnScreen();
            setVisible (true);

            if (maximised)
                setFullScreen (true);
        }

        ~MainWindow() override
        {
            // En pantalla completa (F11) no hay barra: se queda como estuviera guardada
            if (content != nullptr && ! content->isFullScreen())
                audio.getSettings().setValue ("mainWindow", getWindowStateAsString());
        }

        /** Donde estaba la última vez, siempre entera dentro de la pantalla y con su barra (minimizar, ampliar, cerrar) a la
            vista. La primera vez, en el centro; si no cabe a su tamaño, ampliada. Devuelve si va ampliada. */
        bool placeOnScreen()
        {
            const auto saved = juce::StringArray::fromTokens (audio.getSettings().getValue ("mainWindow"), " ", {});
            const int first = saved[0] == "fs" ? 1 : 0;
            const bool known = saved.size() >= first + 4;
            const juce::Rectangle<int> last (saved[first].getIntValue(), saved[first + 1].getIntValue(),
                                             saved[first + 2].getIntValue(), saved[first + 3].getIntValue());

            auto& displays = juce::Desktop::getInstance().getDisplays();
            auto* display = known ? displays.getDisplayForRect (last) : displays.getPrimaryDisplay();

            if (display == nullptr)
                return false;

            // El tamaño de la ventana no cuenta el marco que le pone el sistema
            juce::BorderSize<int> frame (32, 8, 8, 8);

            if (auto* peer = getPeer())
                if (const auto f = peer->getFrameSizeIfPresent(); f && f->getTop() > 0)
                    frame = *f;

            const auto room = frame.subtractedFrom (display->userArea);
            const juce::Rectangle<int> ideal (getWidth(), getHeight());
            const auto wanted = known ? last.withSize (juce::jmax (960, last.getWidth()), juce::jmax (600, last.getHeight()))
                                      : ideal.withCentre (room.getCentre());
            setBounds (wanted.constrainedWithin (room));
            return known ? first == 1 : (ideal.getWidth() > room.getWidth() || ideal.getHeight() > room.getHeight());
        }

        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }

        AudioEngine& audio;
        MainComponent* content = nullptr;
    };

    class ValleyApplication  : public juce::JUCEApplication
    {
    public:
        const juce::String getApplicationName() override       { return "Valley S"; }
        const juce::String getApplicationVersion() override    { return JUCE_APPLICATION_VERSION_STRING; }
        bool moreThanOneInstanceAllowed() override
        {
            // El buscador de plugins es otra copia de Valley S. que se abre aparte
            // (y con VALLEY_PERFIL las pruebas tienen sus propios datos: pueden ir a la vez que una sesión abierta)
            return getCommandLineParameters().contains ("PluginScan") || appFolderName() != "Valley S";
        }

        /** Si Valley S. se cierra de golpe, deja en el escritorio qué pasó: el fallo, dónde ocurrió
            (Valley S. o un plugin), la pila de llamadas y el último paso de la prueba de rendimiento. */
        static void writeCrashReport (void* exceptionInfo)
        {
            juce::String s;
            s << txt ("Valley S. crashed\n")
              << juce::Time::getCurrentTime().toString (true, true, true, true) << "\n"
              << juce::SystemStats::getOperatingSystemName() << txt (" · ") << juce::SystemStats::getCpuModel()
              << txt (" · version ") << JUCE_APPLICATION_VERSION_STRING << "\n\n";

            const auto native = nativeDescribeCrash (exceptionInfo);

            if (! native.empty())
                s << juce::String::fromUTF8 (native.c_str());
            else
                s << "Call stack:\n" << juce::SystemStats::getStackBacktrace() << "\n";

            auto logFile = Benchmark::getLogFile();

            if (logFile.existsAsFile() && logFile.getLastModificationTime() > juce::Time::getCurrentTime() - juce::RelativeTime::hours (1))
                s << txt ("\nBenchmark (last steps):\n") << logFile.loadFileAsString().getLastCharacters (3000) << "\n";

            juce::File::getSpecialLocation (juce::File::userDesktopDirectory)
                .getChildFile ("Valley S - crash.txt").replaceWithText (s);

            // También en la salida: en las pruebas automáticas (GitHub) queda en el registro
            std::cerr << s.toRawUTF8() << std::endl;
        }

        /** Palabras de la línea de órdenes que van detrás de una opción (hasta la siguiente opción). */
        static juce::StringArray argsAfter (const juce::String& commandLine, const juce::String& option)
        {
            juce::StringArray result;

            if (! commandLine.contains (option))
                return result;

            auto tokens = juce::StringArray::fromTokens (commandLine.fromFirstOccurrenceOf (option, false, false), true);
            tokens.removeEmptyStrings();

            for (auto& t : tokens)
            {
                if (t.startsWith ("--"))
                    break;

                result.add (t.unquoted());
            }

            return result;
        }

        /** Con --virtual: tarjeta de sonido virtual (pruebas sin tarjeta, p. ej. en GitHub). */
        void createAudio (const juce::String& commandLine)
        {
            audio = std::make_unique<AudioEngine>();

            if (commandLine.contains ("--virtual"))
            {
                const auto block = argsAfter (commandLine, "--virtual");
                driver = std::make_unique<VirtualAudioDriver> (*audio, 48000.0, block.size() > 0 ? block[0].getIntValue() : 256);
                audio->newProject();   // el proyecto se prepara para la tarjeta virtual
                driver->start (true);
            }
        }

        void initialise (const juce::String& commandLine) override
        {
            // Proceso hijo que examina un plugin: si se cuelga, solo cae este proceso
            if (te::PluginManager::startChildProcessPluginScan (commandLine))
                return;

            nativeMarkMainThread();
            juce::SystemStats::setApplicationCrashHandler (writeCrashReport);

            // Prueba de rendimiento sin ventana:
            //   Valley S.exe --benchmark [informe.txt] [segundos por etapa] [--virtual [búfer]] [--sin-autoajuste]
            // Con ventana, por el mismo camino que Ayuda → Prueba de rendimiento:
            //   Valley S.exe --benchmark-gui [informe.txt] [--virtual [búfer]]
            if (commandLine.contains ("--benchmark"))
            {
                const bool withWindow = commandLine.contains ("--benchmark-gui");
                auto args = argsAfter (commandLine, withWindow ? "--benchmark-gui" : "--benchmark");
                const juce::File out = args.size() > 0 ? juce::File::getCurrentWorkingDirectory().getChildFile (args[0]) : juce::File();
                createAudio (commandLine);

                auto onReport = [this, out] (const juce::String& report)
                {
                    std::cout << report << std::endl;

                    if (out != juce::File())
                        out.replaceWithText (report);

                    quit();
                };

                if (withWindow)
                {
                    window = std::make_unique<MainWindow> (*audio);
                    juce::Timer::callAfterDelay (1500, [this, onReport]
                    {
                        if (window != nullptr && window->content != nullptr)
                            window->content->runBenchmark (false, onReport);
                    });
                    return;
                }

                Benchmark::Options o;
                o.secondsPerStage = args.size() > 1 ? args[1].getDoubleValue() : 6.0;
                o.offlineRender = driver == nullptr;
                o.autoTune = ! commandLine.contains ("--sin-autoajuste");
                o.saveTuning = false;
                benchmark = std::make_unique<Benchmark> (*audio, driver.get());
                benchmark->onProgress = [] (const juce::String& l) { std::cout << l << std::endl; };
                benchmark->onFinished = onReport;
                benchmark->start (o);
                return;
            }

            // Perfilado: monta el proyecto de prueba y lo exporta sin tarjeta.
            //   Valley S.exe --profile-render <pistas> <segundos>
            if (commandLine.contains ("--profile-render"))
            {
                auto args = argsAfter (commandLine, "--profile-render");
                audio = std::make_unique<AudioEngine>();
                Benchmark b (*audio);
                const int tracks = args.size() > 0 ? args[0].getIntValue() : 20;
                const double seconds = args.size() > 1 ? args[1].getDoubleValue() : 8.0;
                b.buildTestProject (tracks);
                const double t0 = juce::Time::getMillisecondCounterHiRes();
                const double factor = b.measureOfflineRender (seconds);
                std::cout << "Render of " << tracks << " tracks, " << seconds << " s: " << factor << "x real time ("
                          << (juce::Time::getMillisecondCounterHiRes() - t0) << " ms)" << std::endl;
                quit();
                return;
            }

            // Medir ORIGIN sin tarjeta (Tests/Origin/README.md): Valley S.exe --origin-probe <trabajos.json> <carpeta>
            if (commandLine.contains ("--origin-probe"))
            {
                const auto args = argsAfter (commandLine, "--origin-probe");
                const auto here = juce::File::getCurrentWorkingDirectory();
                audio = std::make_unique<AudioEngine>();
                setApplicationReturnValue (args.size() < 2 ? 1 : runOriginProbe (*audio, here.getChildFile (args[0]), here.getChildFile (args[1])));
                quit();
                return;
            }

            if (commandLine.contains ("--origin-test"))
            {
                createAudio (commandLine);
                if (!driver)
                {
                    setApplicationReturnValue (1);
                    quit();
                    return;
                }
                originTest = validateOrigin (*audio, *driver, [this] (bool ok)
                {
                    setApplicationReturnValue (ok ? 0 : 1);
                    quit();
                });
                return;
            }

            // Prueba de estrés: Valley S.exe --stress [segundos] [--seed N] [--virtual [búfer]] [--sin-ventana]
            if (commandLine.contains ("--stress"))
            {
                auto args = argsAfter (commandLine, "--stress");
                auto seedArgs = argsAfter (commandLine, "--seed");
                createAudio (commandLine);

                if (! commandLine.contains ("--sin-ventana"))
                    window = std::make_unique<MainWindow> (*audio);

                StressTest::Options o;
                o.seconds = args.size() > 0 ? args[0].getDoubleValue() : 60.0;
                o.seed = seedArgs.size() > 0 ? seedArgs[0].getLargeIntValue() : 0;
                stress = std::make_unique<StressTest> (*audio, driver.get());
                stress->onFinished = [this] (bool ok, const juce::String& report)
                {
                    std::cout << report << std::endl;
                    setApplicationReturnValue (ok ? 0 : 1);
                    quit();
                };

                juce::Timer::callAfterDelay (1000, [this, o]
                {
                    if (stress != nullptr)
                        stress->start (o);
                });
                return;
            }

            // Para ver Kickopotamus funcionando (y hacer capturas): Valley S.exe --demo-kick [--virtual]
            // Pista con Kickopotamus, un golpe por tiempo en bucle, su dispositivo a la vista y su ventana abierta
            if (commandLine.contains ("--demo-kick"))
            {
                createAudio (commandLine);
                window = std::make_unique<MainWindow> (*audio);

                juce::Timer::callAfterDelay (1500, [this]
                {
                    audio->setBpm (150.0);
                    auto* t = audio->addInstrumentTrack();
                    auto* k = t != nullptr ? audio->setNativeInstrument (*t, kick::Kickopotamus::xmlTypeName) : nullptr;

                    if (k == nullptr)
                        return;

                    auto& tempo = audio->getEdit().tempoSequence;

                    if (auto clip = t->insertMIDIClip ("bombo", tempo.toTime (te::BeatRange (te::BeatPosition(), te::BeatDuration::fromBeats (4.0))), nullptr))
                        for (int b = 0; b < 4; ++b)
                            clip->getSequence().addNote (36, te::BeatPosition::fromBeats (b), te::BeatDuration::fromBeats (0.25), 120, 0, nullptr);

                    audio->selectTrack (t);
                    audio->setCycleRange ({ te::BeatPosition(), te::BeatPosition::fromBeats (4.0) });
                    audio->setCycleOn (true);
                    audio->getTransport().play (false);

                    te::Plugin::Ptr keep (k);
                    juce::Timer::callAfterDelay (1500, [keep] { keep->showWindowExplicitly(); });
                });
                return;
            }

            // Para ver Suricaja funcionando (y hacer capturas): Valley S.exe --demo-caja [--virtual]
            // Pista con Suricaja, un ritmo de drum and bass con notas fantasma en bucle, su dispositivo a la vista y su
            // ventana abierta. Escribe en la consola cuánto tarda en tener calculados los 20 golpes de la nota
            if (commandLine.contains ("--demo-caja"))
            {
                createAudio (commandLine);
                window = std::make_unique<MainWindow> (*audio);

                juce::Timer::callAfterDelay (1500, [this]
                {
                    audio->setBpm (174.0);
                    auto* t = audio->addInstrumentTrack();
                    auto* k = t != nullptr ? dynamic_cast<kick::Kickopotamus*> (audio->setNativeInstrument (*t, kick::Suricaja::xmlTypeName)) : nullptr;

                    if (k == nullptr)
                        return;

                    auto& tempo = audio->getEdit().tempoSequence;

                    if (auto clip = t->insertMIDIClip ("caja", tempo.toTime (te::BeatRange (te::BeatPosition(), te::BeatDuration::fromBeats (8.0))), nullptr))
                        for (auto [beat, vel] : std::initializer_list<std::pair<double, int>> { { 1.0, 120 }, { 2.75, 40 }, { 3.0, 124 }, { 3.5, 55 },
                                                                                                 { 5.0, 118 }, { 6.25, 45 }, { 7.0, 127 }, { 7.5, 70 }, { 7.75, 90 } })
                            clip->getSequence().addNote (60, te::BeatPosition::fromBeats (beat), te::BeatDuration::fromBeats (0.2), vel, 0, nullptr);

                    audio->selectTrack (t);
                    audio->setCycleRange ({ te::BeatPosition(), te::BeatPosition::fromBeats (8.0) });
                    audio->setCycleOn (true);
                    audio->getTransport().play (false);

                    te::Plugin::Ptr keep (k);
                    juce::Timer::callAfterDelay (1500, [keep] { keep->showWindowExplicitly(); });

                    // Cuánto tarda en tener todos los golpes (se mide desde que se crea el instrumento)
                    struct Watch  : juce::Timer
                    {
                        te::Plugin::Ptr p;
                        double t0 = juce::Time::getMillisecondCounterHiRes();
                        bool started = false;

                        void timerCallback() override
                        {
                            auto* k = dynamic_cast<kick::Kickopotamus*> (p.get());
                            const bool calc = k != nullptr && k->isCalculating();
                            started = started || calc;

                            if (k != nullptr && started && ! calc)
                            {
                                const auto line = "Suricaja: 20 hits ready in " + juce::String (juce::roundToInt (juce::Time::getMillisecondCounterHiRes() - t0))
                                                + " ms, " + juce::String (k->getMemoryUsage() / 1048576.0, 1) + " MB";
                                std::cout << line << std::endl;
                                juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("suricaja-demo.txt").replaceWithText (line);
                                stopTimer();
                                delete this;
                            }
                        }
                    };

                    auto* w = new Watch();
                    w->p = keep;
                    w->startTimer (5);
                });
                return;
            }

            // Para ver Percuspín funcionando (y hacer capturas): Valley S.exe --demo-percu [--virtual]
            // Pista con Percuspín, un ritmo de drum and bass con charles abierto y cerrado en bucle, su dispositivo a la vista
            // y su ventana abierta. Escribe en la consola cuánto tarda en tener el kit entero (los 160 golpes)
            if (commandLine.contains ("--demo-percu"))
            {
                createAudio (commandLine);
                window = std::make_unique<MainWindow> (*audio);

                juce::Timer::callAfterDelay (1500, [this]
                {
                    audio->setBpm (174.0);
                    auto* t = audio->addInstrumentTrack();
                    auto* k = t != nullptr ? dynamic_cast<percu::Percuspin*> (audio->setNativeInstrument (*t, percu::Percuspin::xmlTypeName)) : nullptr;

                    if (k == nullptr)
                        return;

                    auto& tempo = audio->getEdit().tempoSequence;

                    if (auto clip = t->insertMIDIClip ("percu", tempo.toTime (te::BeatRange (te::BeatPosition(), te::BeatDuration::fromBeats (8.0))), nullptr))
                        for (int s = 0; s < 32; ++s)
                            for (int p = 0; p < percu::numPads; ++p)
                                if (p == 0 ? s % 2 == 0 : p == 1 ? s % 8 == 6 : (s * 5 + p * 3) % 16 == 0)
                                    clip->getSequence().addNote (36 + p, te::BeatPosition::fromBeats (s * 0.25), te::BeatDuration::fromBeats (0.2), s % 4 == 0 ? 120 : 80, 0, nullptr);

                    audio->selectTrack (t);
                    audio->setCycleRange ({ te::BeatPosition(), te::BeatPosition::fromBeats (8.0) });
                    audio->setCycleOn (true);
                    audio->getTransport().play (false);

                    te::Plugin::Ptr keep (k);
                    juce::Timer::callAfterDelay (1500, [keep] { keep->showWindowExplicitly(); });

                    // Cuánto tarda en tener todos los golpes (se mide desde que se crea el instrumento)
                    struct Watch  : juce::Timer
                    {
                        te::Plugin::Ptr p;
                        double t0 = juce::Time::getMillisecondCounterHiRes();
                        bool started = false;

                        void timerCallback() override
                        {
                            auto* k = dynamic_cast<percu::Percuspin*> (p.get());
                            const bool calc = k != nullptr && k->isCalculating();
                            started = started || calc;

                            if (k != nullptr && started && ! calc)
                            {
                                const auto line = "Percuspin: 160 hits ready in " + juce::String (juce::roundToInt (juce::Time::getMillisecondCounterHiRes() - t0))
                                                + " ms, " + juce::String (k->getMemoryUsage() / 1048576.0, 1) + " MB";
                                std::cout << line << std::endl;
                                juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("percuspin-demo.txt").replaceWithText (line);
                                stopTimer();
                                delete this;
                            }
                        }
                    };

                    auto* w = new Watch();
                    w->p = keep;
                    w->startTimer (5);
                });
                return;
            }

            // Para ver ORIGIN funcionando (y hacer capturas): Valley S.exe --demo-origin [número de preset] [--sin-ventana] [--virtual]
            // Pista con ORIGIN, una frase con notas ligadas, cortas y saltos de octava en bucle, y su ventana abierta. Con --demo-origin2, lo mismo con ORIGIN 2
            if (commandLine.contains ("--demo-origin"))
            {
                createAudio (commandLine);
                window = std::make_unique<MainWindow> (*audio);
                const bool second = commandLine.contains ("--demo-origin2");
                const auto args = argsAfter (commandLine, second ? "--demo-origin2" : "--demo-origin");
                const int preset = args.size() > 0 ? args[0].getIntValue() : 1;
                const bool open = ! commandLine.contains ("--sin-ventana");

                juce::Timer::callAfterDelay (1500, [this, preset, open, second]
                {
                    audio->setBpm (140.0);
                    auto* t = audio->addInstrumentTrack();
                    te::Plugin::Ptr synth (t == nullptr ? nullptr : audio->setNativeInstrument (*t, second ? origin2::Origin2::xmlTypeName : "valleyOrigin"));
                    if (synth == nullptr)
                        return;

                    auto& tempo = audio->getEdit().tempoSequence;

                    if (auto clip = t->insertMIDIClip ("origin", tempo.toTime (te::BeatRange (te::BeatPosition(), te::BeatDuration::fromBeats (8.0))), nullptr))
                        for (auto [beat, length, note] : std::initializer_list<std::tuple<double, double, int>> { { 0.0, 1.6, 48 }, { 1.5, 0.5, 51 }, { 2.0, 0.2, 48 }, { 2.5, 0.2, 60 },
                                                                                                                  { 3.0, 0.9, 46 }, { 4.0, 2.1, 43 }, { 6.0, 0.2, 55 }, { 6.5, 0.2, 43 }, { 7.0, 0.8, 50 } })
                            clip->getSequence().addNote (note, te::BeatPosition::fromBeats (beat), te::BeatDuration::fromBeats (length), 100, 0, nullptr);

                    audio->selectTrack (t);
                    audio->setCycleRange ({ te::BeatPosition(), te::BeatPosition::fromBeats (8.0) });
                    audio->setCycleOn (true);
                    audio->getTransport().play (false);
                    if (auto* o = dynamic_cast<origin2::Origin2*> (synth.get()))
                    {
                        juce::String note;
                        const auto& all = origin2::Presets::factory();
                        o->loadPreset (all[(size_t) juce::jlimit (1, (int) all.size(), preset) - 1].patch, note);
                        if (open) juce::Timer::callAfterDelay (1500, [synth] { synth->showWindowExplicitly(); });
                        return;
                    }
                    juce::Timer::callAfterDelay (1500, [this, preset, open]
                    {
                        if (open && window != nullptr && ! openOriginEditor (*window, preset))
                            std::cout << "No encuentro ORIGIN en la fila de dispositivos" << std::endl;
                    });
                });
                return;
            }

            // Para ver Grillo funcionando (y hacer capturas): Valley S.exe --demo-grillo [--parado] [--sin-ventana] [--virtual]
            // Pista con Grillo y su proyecto de demostración, sonando en bucle, con su dispositivo a la vista y su ventana abierta
            if (commandLine.contains ("--demo-grillo"))
            {
                createAudio (commandLine);
                window = std::make_unique<MainWindow> (*audio);

                juce::Timer::callAfterDelay (1500, [this, play = ! commandLine.contains ("--parado"), showWindow = ! commandLine.contains ("--sin-ventana")]
                {
                    auto* t = audio->addInstrumentTrack();
                    auto* g = t != nullptr ? audio->setNativeInstrument (*t, grillo::Grillo::xmlTypeName) : nullptr;

                    if (g == nullptr)
                        return;

                    audio->selectTrack (t);
                    audio->setCycleRange ({ te::BeatPosition(), te::BeatPosition::fromBeats (16.0) });
                    audio->setCycleOn (true);
                    if (play) audio->getTransport().play (false);

                    if (showWindow)
                        juce::Timer::callAfterDelay (1500, [keep = te::Plugin::Ptr (g)] { keep->showWindowExplicitly(); });
                });
                return;
            }

            // Rendimiento de los modos de warp: Valley S.exe --bench-stretch
            if (commandLine.contains ("--bench-stretch"))
            {
                valley::stretch::runBench();
                quit();
                return;
            }

            // Reproducción en tiempo real de un clip con un modo de warp: --rt-stretch <wav> <modo 0-6> <bpm>
            if (commandLine.contains ("--rt-stretch"))
            {
                auto args = juce::StringArray::fromTokens (commandLine.fromFirstOccurrenceOf ("--rt-stretch", false, false), true);
                args.removeEmptyStrings();
                valley::stretch::debugCounters().enabled = true;
                audio = std::make_unique<AudioEngine>();
                audio->newProject();
                audio->setBpm (args[2].getDoubleValue() > 0 ? args[2].getDoubleValue() : 90.0);

                for (auto* t : audio->getTracks())
                    audio->deleteTrack (t);

                if (auto* track = audio->addAudioTrack())
                    if (auto* c = audio->importAudio (juce::File (args[0].unquoted()), *track, te::BeatPosition()))
                    {
                        c->setAutoTempo (true);
                        if (args[3].getDoubleValue() > 0) ClipHelpers::setClipBpm (*c, args[3].getDoubleValue());
                        ClipHelpers::setWarpMode (*c, (ClipHelpers::WarpMode) args[1].getIntValue());

                        if (args.contains ("proxy"))
                            c->setUsesProxy (true);   // como un clip copiado o grabado

                        std::cout << "clip " << c->getName() << " bpm " << ClipHelpers::getClipBpm (*c) << " mode " << args[1] << std::endl;
                    }

                juce::Timer::callAfterDelay (1500, [this]
                {
                    valley::stretch::debugCounters().resets = 0;
                    audio->getTransport().play (false);

                    juce::Timer::callAfterDelay (5000, [this]
                    {
                        auto& d = valley::stretch::debugCounters();
                        std::cout << "blocks " << d.blocks.load() << " resets " << d.resets.load() << " failed reads " << d.failedReads.load()
                                  << " peak " << d.peak.load() << " worst block " << d.worstMs.load() << " ms" << std::endl;
                        audio->getTransport().stop (false, false);
                        quit();
                    });
                });
                return;
            }

            // Autoprueba: Valley S.exe --selftest <carpeta>
            if (commandLine.contains ("--selftest"))
            {
                auto folder = commandLine.fromFirstOccurrenceOf ("--selftest", false, false).trim().unquoted();
                startSelfTest (folder.isNotEmpty() ? juce::File::getCurrentWorkingDirectory().getChildFile (folder)
                                                   : juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ValleySSelfTest"));
                return;
            }

            audio = std::make_unique<AudioEngine>();
            window = std::make_unique<MainWindow> (*audio);

            // Abrir un proyecto pasado al arrancar (p. ej. doble clic en un .valleys)
            auto file = juce::File::getCurrentWorkingDirectory().getChildFile (commandLine.trim().unquoted());

            if (commandLine.isNotEmpty() && file.existsAsFile() && file.hasFileExtension (projectExtension))
                audio->openProject (file);
        }

        void shutdown() override
        {
            originTest.reset();
            stopSelfTest();
            stress.reset();
            benchmark.reset();

            if (driver != nullptr)
                driver->stop();   // la tarjeta virtual deja de pedir audio antes de cerrar el motor

            window.reset();
            driver.reset();
            audio.reset();
        }

        void systemRequestedQuit() override
        {
            if (window != nullptr && window->content != nullptr)
                window->content->confirmDiscardChanges ([] { juce::JUCEApplication::quit(); });
            else
                quit();
        }

    private:
        std::unique_ptr<AudioEngine> audio;
        std::shared_ptr<void> originTest;
        std::unique_ptr<VirtualAudioDriver> driver;
        std::unique_ptr<Benchmark> benchmark;
        std::unique_ptr<StressTest> stress;
        std::unique_ptr<MainWindow> window;
    };
}

START_JUCE_APPLICATION (valley::ValleyApplication)
