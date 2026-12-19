#include "Engine/AudioEngine.h"
#include "Engine/Benchmark.h"
#include "UI/MainComponent.h"

namespace valley::stretch { void runBench(); }

namespace valley
{
    void startSelfTest (const juce::File&);
    void stopSelfTest();

    class MainWindow  : public juce::DocumentWindow
    {
    public:
        MainWindow (AudioEngine& audio)
            : DocumentWindow ("Valley S.", Colours::background, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (content = new MainComponent (audio), true);
            setResizable (true, true);
            setResizeLimits (960, 600, 10000, 10000);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }

        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }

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
            return getCommandLineParameters().contains ("PluginScan");
        }

        /** Si Valley S. se cierra de golpe, deja en el escritorio qué pasó (pila de llamadas y último paso de la prueba). */
        static void writeCrashReport (void*)
        {
            juce::String s;
            s << "Valley S. se ha cerrado por un fallo\n"
              << juce::Time::getCurrentTime().toString (true, true, true, true) << "\n"
              << juce::SystemStats::getOperatingSystemName() << " · " << juce::SystemStats::getCpuModel() << "\n\n"
              << "Pila de llamadas:\n" << juce::SystemStats::getStackBacktrace() << "\n";

            auto logFile = Benchmark::getLogFile();
            if (logFile.existsAsFile())
                s << "Prueba de rendimiento (últimos pasos):\n" << logFile.loadFileAsString().getLastCharacters (3000) << "\n";

            juce::File::getSpecialLocation (juce::File::userDesktopDirectory)
                .getChildFile ("Valley S - fallo.txt").replaceWithText (s);
        }

        void initialise (const juce::String& commandLine) override
        {
            // Proceso hijo que examina un plugin: si se cuelga, solo cae este proceso
            if (te::PluginManager::startChildProcessPluginScan (commandLine))
                return;

            juce::SystemStats::setApplicationCrashHandler (writeCrashReport);

            // Prueba de rendimiento: Valley S.exe --benchmark [informe.txt] [segundos por etapa]
            if (commandLine.contains ("--benchmark"))
            {
                auto args = juce::StringArray::fromTokens (commandLine.fromFirstOccurrenceOf ("--benchmark", false, false), true);
                args.removeEmptyStrings();
                audio = std::make_unique<AudioEngine>();
                benchmark = std::make_unique<Benchmark> (*audio);
                const juce::File out = args.size() > 0 ? juce::File::getCurrentWorkingDirectory().getChildFile (args[0].unquoted()) : juce::File();
                benchmark->onProgress = [] (const juce::String& l) { std::cout << l << std::endl; };
                benchmark->onFinished = [this, out] (const juce::String& report)
                {
                    std::cout << report << std::endl;

                    if (out != juce::File())
                        out.replaceWithText (report);

                    quit();
                };
                benchmark->start ({ 10, 20, 40, 60, 100, 150 }, args.size() > 1 ? args[1].getDoubleValue() : 6.0);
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

                        std::cout << "clip " << c->getName() << " bpm " << ClipHelpers::getClipBpm (*c) << " modo " << args[1] << std::endl;
                    }

                juce::Timer::callAfterDelay (1500, [this]
                {
                    valley::stretch::debugCounters().resets = 0;
                    audio->getTransport().play (false);

                    juce::Timer::callAfterDelay (5000, [this]
                    {
                        auto& d = valley::stretch::debugCounters();
                        std::cout << "bloques " << d.blocks.load() << " reinicios " << d.resets.load() << " lecturas fallidas " << d.failedReads.load()
                                  << " pico " << d.peak.load() << " peor bloque " << d.worstMs.load() << " ms" << std::endl;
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
            stopSelfTest();
            window.reset();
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
        std::unique_ptr<Benchmark> benchmark;
        std::unique_ptr<MainWindow> window;
    };
}

START_JUCE_APPLICATION (valley::ValleyApplication)
