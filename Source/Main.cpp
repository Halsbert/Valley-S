#include "Engine/AudioEngine.h"
#include "UI/MainComponent.h"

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

        void initialise (const juce::String& commandLine) override
        {
            // Proceso hijo que examina un plugin: si se cuelga, solo cae este proceso
            if (te::PluginManager::startChildProcessPluginScan (commandLine))
                return;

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
        std::unique_ptr<MainWindow> window;
    };
}

START_JUCE_APPLICATION (valley::ValleyApplication)
