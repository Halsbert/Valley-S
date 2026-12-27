#include "PluginWindow.h"
#include "UI/ComputerKeyboard.h"

namespace valley
{
bool getNativeChildExtent (void* parentHandle, int& width, int& height);
bool setNativeOwner (void* child, void* owner);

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
    startTimer (250);
}

PluginWindow::~PluginWindow()
{
    stopTimer();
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

    // Si el plugin sabe cambiar de tamaño (Serum 2, FabFilter...), la ventana se puede estirar desde el borde
    const bool pluginResizes = editor != nullptr && (editor->allowWindowResizing() || editor->isEditorResizable());
    setResizable (pluginResizes, false);

    if (pluginResizes)
        if (auto* c = editor->getBoundsConstrainer())
            setConstrainer (c);

    fitChecks = 0;
    fitAttempts = 0;
}

void PluginWindow::timerCallback()
{
    // Siempre por delante de la ventana de Valley S. (como en Ableton): se hace «hija» suya
    // (se repite si cambia alguna de las dos ventanas nativas, p. ej. al entrar en pantalla completa)
    if (auto* peer = getPeer())
    {
        void* mainHandle = nullptr;

        for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i)
        {
            auto* c = juce::Desktop::getInstance().getComponent (i);

            if (dynamic_cast<PluginWindow*> (c) == nullptr && dynamic_cast<juce::DocumentWindow*> (c) != nullptr
                 && c->isVisible() && c->getName().startsWith ("Valley S"))
                if (auto* mainPeer = c->getPeer())
                    mainHandle = mainPeer->getNativeHandle();
        }

        if (mainHandle != nullptr && (peer->getNativeHandle() != ownedPeerHandle || mainHandle != ownerHandle))
            if (setNativeOwner (peer->getNativeHandle(), mainHandle))
            {
                ownedPeerHandle = peer->getNativeHandle();
                ownerHandle = mainHandle;
            }
    }

    // Al abrir, muchos plugins cambian de tamaño durante el primer segundo: se vigila más a menudo
    if (++fitChecks == 24)
        startTimer (1000);

    fitToNativeEditor();
}

void PluginWindow::fitToNativeEditor()
{
    if (editor == nullptr || isMinimised() || ! isShowing())
        return;

    auto* peer = getPeer();

    if (peer == nullptr)
        return;

    int w = 0, h = 0;

    if (! getNativeChildExtent (peer->getNativeHandle(), w, h))
        return;

    // De píxeles físicos a los de la interfaz
    const double scale = juce::jmax (0.5, peer->getPlatformScaleFactor());
    const auto content = editor->getBounds();
    const int needW = (int) std::ceil (w / scale) - content.getX();
    const int needH = (int) std::ceil (h / scale) - content.getY();

    const int tolerance = 2;

    // Pocos intentos por ventana: si el plugin vuelve a su tamaño, no se insiste (evita parpadeos)
    if ((needW > content.getWidth() + tolerance || needH > content.getHeight() + tolerance) && fitAttempts < 3)
    {
        ++fitAttempts;
        auto area = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds())->userArea;
        const int newW = juce::jmin (juce::jmax (content.getWidth(), needW), area.getWidth());
        const int newH = juce::jmin (juce::jmax (content.getHeight(), needH), area.getHeight() - getTitleBarHeight());
        editor->setSize (newW, newH);
        setContentComponentSize (newW, newH);
    }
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

bool PluginWindow::keyPressed (const juce::KeyPress& key)
{
    return ComputerKeyboard::get().keyPressed (key) || DocumentWindow::keyPressed (key);
}

bool PluginWindow::keyStateChanged (bool isKeyDown)
{
    return ComputerKeyboard::get().keyStateChanged (isKeyDown) || DocumentWindow::keyStateChanged (isKeyDown);
}

void PluginWindow::activeWindowStatusChanged()
{
    DocumentWindow::activeWindowStatusChanged();

    if (! isActiveWindow())
        ComputerKeyboard::get().release();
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
