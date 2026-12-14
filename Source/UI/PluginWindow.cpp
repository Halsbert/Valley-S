#include "PluginWindow.h"

namespace valley
{
#if JUCE_LINUX
 constexpr bool addPluginWindowToDesktop = false;
#else
 constexpr bool addPluginWindowToDesktop = true;
#endif

PluginWindow::PluginWindow (te::Plugin& p)
    : juce::DocumentWindow (p.getName(), juce::Colours::black, juce::DocumentWindow::closeButton, addPluginWindowToDesktop),
      plugin (p)
{
    getConstrainer()->setMinimumOnscreenAmounts (0x10000, 50, 30, 50);
    setResizeLimits (100, 50, 4000, 4000);
    setUsingNativeTitleBar (true);
    recreateEditor();
    setBoundsConstrained (getLocalBounds() + plugin.windowState->choosePositionForPluginWindow());

   #if JUCE_LINUX
    setAlwaysOnTop (true);
    addToDesktop();
   #endif

    updateStoredBounds = true;
}

PluginWindow::~PluginWindow()
{
    updateStoredBounds = false;
    plugin.edit.flushPluginStateIfNeeded (plugin);
    setEditor (nullptr);
}

std::unique_ptr<juce::Component> PluginWindow::create (te::Plugin& plugin)
{
    if (auto* ext = dynamic_cast<te::ExternalPlugin*> (&plugin))
        if (ext->getAudioPluginInstance() == nullptr)
            return {};

    auto w = std::make_unique<PluginWindow> (plugin);

    if (w->editor == nullptr)
        return {};

    w->setVisible (true);
    w->toFront (true);
    return w;
}

void PluginWindow::setEditor (std::unique_ptr<te::Plugin::EditorComponent> newEditor)
{
    setConstrainer (nullptr);
    clearContentComponent();
    editor = std::move (newEditor);

    if (editor != nullptr)
        setContentNonOwned (editor.get(), true);

    setResizable (editor == nullptr || editor->allowWindowResizing(), false);

    if (editor != nullptr && editor->allowWindowResizing())
        setConstrainer (editor->getBoundsConstrainer());
}

void PluginWindow::recreateEditor()
{
    setEditor (nullptr);
    setEditor (plugin.createEditor());
}

void PluginWindow::recreateEditorAsync()
{
    setEditor (nullptr);

    juce::Timer::callAfterDelay (50, [sp = juce::Component::SafePointer<PluginWindow> (this)]
    {
        if (sp != nullptr)
            sp->recreateEditor();
    });
}

void PluginWindow::moved()
{
    if (updateStoredBounds)
    {
        plugin.windowState->lastWindowBounds = getBounds();
        plugin.edit.pluginChanged (plugin);
    }
}

//==============================================================================
namespace
{
    /** Lista de plugins de JUCE con su búsqueda (en otro proceso) y la carpeta de VST3 de Windows. */
    struct ScanPanel  : public juce::Component
    {
        explicit ScanPanel (AudioEngine& a)
            : list (a.getPluginFormats(), a.getKnownPlugins(), a.getPluginScanCrashFile(), nullptr, true)
        {
            info.setText (txt ("Pulsa «Options...» y luego «Scan for new or updated VST3 plug-ins». ")
                        + txt ("La búsqueda se hace en otro proceso: si un plugin se cuelga, se aparta y Valley S. sigue."),
                          juce::dontSendNotification);
            info.setFont (juce::FontOptions (13.0f));
            info.setColour (juce::Label::textColourId, Colours::textDim);
            addAndMakeVisible (info);
            list.setNumberOfThreadsForScanning (1);
            addAndMakeVisible (list);
            setSize (720, 560);
        }

        void paint (juce::Graphics& g) override   { g.fillAll (Colours::panel); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10);
            info.setBounds (r.removeFromTop (40));
            r.removeFromTop (6);
            list.setBounds (r);
        }

        juce::Label info;
        juce::PluginListComponent list;
    };
}

void PluginScanWindow::show (AudioEngine& audio)
{
    juce::DialogWindow::LaunchOptions o;
    o.dialogTitle = txt ("Plugins externos (VST3)");
    o.dialogBackgroundColour = Colours::panel;
    o.content.setOwned (new ScanPanel (audio));
    o.useNativeTitleBar = true;
    o.resizable = true;
    o.launchAsync();
}
}

//==============================================================================
// Ventanas de plugins para Tracktion
std::unique_ptr<juce::Component> valley::AudioEngine::ValleyUIBehaviour::createPluginWindow (te::PluginWindowState& pws)
{
    if (auto* ws = dynamic_cast<te::Plugin::WindowState*> (&pws))
        return PluginWindow::create (ws->plugin);

    return {};
}

void valley::AudioEngine::ValleyUIBehaviour::recreatePluginWindowContentAsync (te::Plugin& p)
{
    if (auto* w = dynamic_cast<PluginWindow*> (p.windowState->pluginWindow.get()))
        return w->recreateEditorAsync();

    te::UIBehaviour::recreatePluginWindowContentAsync (p);
}
