#include "UI/ShellColours.h"
#include "MainComponent.h"
#include "Engine/VirtualDevice.h"
#include "UI/AudioSettingsWindow.h"
#include "UI/ExportWindow.h"
#include "UI/CpuMonitor.h"
#include "UI/PluginWindow.h"

namespace valley
{

MainComponent::MainComponent (AudioEngine& a)
    : audio (a), transportBar (a), trackArea (a), devicePanel (a), inspector (a), browser (a), statusBar (a)
{
    setLookAndFeel (&shellLook);
    devicePanel.getDeviceRack().setLookAndFeel (&lookAndFeel);
    juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);

    menuStrip = std::make_unique<MenuStrip> (a, *this);
    addAndMakeVisible (*menuStrip);
    addAndMakeVisible (transportBar);
    addAndMakeVisible (trackArea);
    addAndMakeVisible (devicePanel);
    addAndMakeVisible (divider);
    addAndMakeVisible (inspector);
    addAndMakeVisible (browser);
    addAndMakeVisible (statusBar);

    // Paneles: inspector, navegador y panel inferior (se muestran u ocultan)
    transportBar.onToggleInspector = [this] { showInspector = ! inspector.isVisible(); preferBrowser = false; updatePanels(); };
    transportBar.onToggleBrowser   = [this] { showBrowser = ! browser.isVisible(); preferBrowser = true; updatePanels(); };
    transportBar.onToggleEditor    = [this] { showEditor = ! showEditor; updatePanels(); };
    transportBar.onShowMixer       = [this] { showEditor = true; updatePanels(); devicePanel.showMixer(); };
    transportBar.onToggleComputerKeyboard = [this] { devicePanel.setComputerKeyboardOn (! DevicePanel::isComputerKeyboardOn()); };
    inspector.selectionSummary = [this] { return trackArea.selectionSummary(); };
    inspector.onShowDevices        = [this] { showEditor = true; updatePanels(); devicePanel.showDevices (audio.isMasterSelected()); };
    inspector.onAddEffect          = [this] (juce::Component& c) { devicePanel.getDeviceRack().showAddMenuAt (c); };
    inspector.onChangeInstrument   = [this] (juce::Component& c) { devicePanel.getDeviceRack().showInstrumentMenu (c); };
    browser.onOpenProject          = [this] (const juce::File& f)
    {
        confirmDiscardChanges ([this, f] { audio.openProject (f); });
    };
    browser.onImportSample         = [this] (const juce::File& f) { trackArea.importFiles ({ f }); };

    // Tamaños de los paneles: se recuerdan entre sesiones
    {
        auto& st = audio.getSettings();
        bottomHeight   = st.getIntValue ("layoutBottom", bottomHeight);
        inspectorWidth = st.getIntValue ("layoutInspector", inspectorWidth);
        browserWidth   = st.getIntValue ("layoutBrowser", browserWidth);
    }

    addAndMakeVisible (inspectorDivider);
    addAndMakeVisible (browserDivider);

    divider.onDrag = [this] (int dy)
    {
        bottomHeight = juce::jlimit (140, juce::jmax (140, getHeight() - 104 - 120), bottomHeight - dy);
        resized();
    };
    inspectorDivider.onDrag = [this] (int dx)
    {
        inspectorWidth = juce::jlimit (200, 420, inspectorWidth + dx);
        resized();
    };
    browserDivider.onDrag = [this] (int dx)
    {
        browserWidth = juce::jlimit (200, 460, browserWidth - dx);
        resized();
    };

    for (auto* d : { &divider, &inspectorDivider, &browserDivider })
        d->onDragEnd = [this] { saveLayout(); };

    trackArea.onActivated = [this] { activeArea = ActiveArea::tracks; };
    devicePanel.getPianoRoll().onActivated = [this] { activeArea = ActiveArea::pianoRoll; };

    trackArea.onClipDoubleClicked = [this] (te::MidiClip& clip)
    {
        devicePanel.showPianoRoll (&clip);
        trackArea.setEditedClip (clip.itemID);
        activeArea = ActiveArea::pianoRoll;
    };

    trackArea.onAudioClipDoubleClicked = [this] (te::WaveAudioClip& clip)
    {
        devicePanel.showAudioClip (&clip);
        trackArea.setEditedClip (clip.itemID);
        activeArea = ActiveArea::tracks;
    };

    devicePanel.getAudioClipEditor().onActivated = [this] { activeArea = ActiveArea::tracks; };

    trackArea.onClipClicked = [this] (te::Clip& clip)
    {
        if (auto* wc = dynamic_cast<te::WaveAudioClip*> (&clip))
        {
            if (devicePanel.getAudioClipEditor().getClip() != wc)
            {
                devicePanel.getAudioClipEditor().setClip (wc);
                trackArea.setEditedClip (wc->itemID);
            }
        }
        else if (auto* mc = dynamic_cast<te::MidiClip*> (&clip))
        {
            if (devicePanel.getPianoRoll().getClip() != mc)
            {
                devicePanel.getPianoRoll().setClip (mc);
                trackArea.setEditedClip (mc->itemID);
            }
        }
    };

    audio.onAutomationModeChanged = [this] { trackArea.automationModeChanged(); };

    // El último parámetro tocado pasa a ser el que se ve en su pista (como Ableton)
    audio.onParameterTouched = [this] (te::AutomatableParameter& p)
    {
        if (auto* t = AudioEngine::getTrackOf (p))
            trackArea.setShownParam (*t, &p);
    };

    audio.onProjectAboutToChange = [this]
    {
        trackArea.clearAutomationState();
        trackArea.clearThumbnails();
        trackArea.clearTracks();   // las cabeceras sujetan sus pistas: se sueltan antes de cerrar el proyecto
        devicePanel.getAudioClipEditor().setClip (nullptr);
        devicePanel.getPianoRoll().setClip (nullptr);
        devicePanel.getDeviceRack().clear();
        devicePanel.getMixer().clear();
        inspector.clear();
    };

    devicePanel.onTabChanged = [this]
    {
        // Los editores necesitan más altura que los mandos del instrumento
        if (devicePanel.isEditorVisible())
            bottomHeight = juce::jmax (bottomHeight, (int) (getHeight() * 0.55));
        else
            bottomHeight = juce::jmax (bottomHeight, juce::jmin (478, getHeight() / 2));

        resized();
    };

    transportBar.onAudioSettings = [this] { AudioSettingsPanel::show (audio); };

    audio.onProjectChanged = [this] { onProjectChanged(); };
    audio.onTracksChanged  = [this] { trackArea.rebuild(); devicePanel.rebuild(); inspector.rebuild(); };
    audio.onEffectsChanged = [this] { devicePanel.getDeviceRack().rebuild(); };

    // Un plugin externo ha fallado: Valley S. lo ha desactivado y sigue sonando
    audio.onPluginCrashed = [this] (const juce::String& pluginName, const juce::String& trackName)
    {
        // Con función de vuelta: la ventana no es modal (sin ella, en Windows se queda en un bucle modal)
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, txt ("Plug-in Error"),
            txt ("Plug-in “") + pluginName + txt ("»") + (trackName.isNotEmpty() ? txt (" from track “") + trackName + txt ("»") : juce::String())
              + txt (" failed and was bypassed to keep audio running.\n\n"
                     "Save the project to preserve settings from before the error, then "
                     "restart Valley S to reload it."),
            {}, nullptr, juce::ModalCallbackFunction::create ([] (int) {}));
    };

    // Una pista congelada se ha editado: Valley S. la ha descongelado para que no suene la versión vieja
    audio.onTrackAutoUnfrozen = [this] (const juce::String& trackName)
    {
        juce::Component::SafePointer<MainComponent> safe (this);

        // Después, y sin ventana modal: no se debe parar el programa (ni volver a entrar en el motor) desde aquí
        juce::MessageManager::callAsync ([safe, trackName]
        {
            if (safe == nullptr)
                return;

            safe->trackArea.rebuild();

            if (safe->unfrozenNoticeOpen)
                return;   // un aviso cada vez, aunque se descongelen varias pistas seguidas

            safe->unfrozenNoticeOpen = true;
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, txt ("Unfrozen Track"),
                txt ("“") + trackName + txt ("” was unfrozen after editing. Your changes are now playing live.\n\n"
                                             "Right-click the track and select Freeze Track when done."),
                {}, nullptr, juce::ModalCallbackFunction::create ([safe] (int) { if (safe != nullptr) safe->unfrozenNoticeOpen = false; }));
        });
    };

    setWantsKeyboardFocus (true);
    updatePanels();
    setSize (1440, 900);

    // Si la última vez Valley S. se cerró mal, se ofrece recuperar el último autoguardado
    if (audio.lastSessionCrashed())
    {
        juce::MessageManager::callAsync ([this]
        {
            auto copies = audio.getAutosaveCopies();

            if (copies.isEmpty())
                return;

            auto latest = copies.getFirst();
            juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                              .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                              .withTitle (txt ("Recover Project"))
                                              .withMessage (txt ("Valley S. did not shut down correctly last time.\n\n")
                                                            + txt ("Recover “") + latest.projectName + txt ("”, autosaved on ")
                                                            + latest.time.formatted ("%d/%m at %H:%M:%S") + "?")
                                              .withButton (txt ("Recover"), 1)
                                              .withButton (txt ("Not Now"), 0),
                                          [this, latest] (int result)
                                          {
                                              if (result == 1)
                                                  audio.recoverAutosave (latest);
                                          });
        });
    }

    // Si al arrancar no se pudo abrir ninguna salida de audio, lo decimos claramente
    if (! audio.getAudioReport().ok)
    {
        juce::MessageManager::callAsync ([this]
        {
            auto& r = audio.getAudioReport();
            juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                              .withIconType (juce::MessageBoxIconType::WarningIcon)
                                              .withTitle (txt ("Could not open audio device"))
                                              .withMessage (txt ("Valley S. could not start audio with any of the available configurations.\n\n")
                                                            + txt ("Last error: ") + r.lastError
                                                            + txt ("\n\nOpen Audio Settings to choose a different output."))
                                              .withButton (txt ("Open Audio Settings"), 1)
                                              .withButton (txt ("Close"), 0),
                                          [this] (int result)
                                          {
                                              if (result == 1)
                                                  AudioSettingsPanel::show (audio);
                                          });
        });
    }

    addMouseListener (this, true);
    juce::Desktop::getInstance().addFocusChangeListener (this);
    startTimer (300);
}

MainComponent::~MainComponent()
{
    stopTimer();
    juce::Desktop::getInstance().removeFocusChangeListener (this);
    removeMouseListener (this);


    // Ningún aviso del motor debe llegar a una ventana que ya no existe
    if (benchmark != nullptr)
    {
        benchmark->onProgress = nullptr;
        benchmark->onFinished = nullptr;
        benchmark.reset();
    }

    benchmarkProgress.reset();
    audio.onProjectChanged = nullptr;
    audio.onTracksChanged = nullptr;
    audio.onEffectsChanged = nullptr;
    audio.onAutomationModeChanged = nullptr;
    audio.onParameterTouched = nullptr;
    audio.onProjectAboutToChange = nullptr;
    audio.onPluginCrashed = nullptr;
    audio.onTrackAutoUnfrozen = nullptr;
    menuStrip.reset();
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (ShellColours::background);
}

void MainComponent::resized()
{
    auto r = getLocalBounds();
    menuStrip->setBounds (r.removeFromTop (28));
    transportBar.setBounds (r.removeFromTop (46));
    statusBar.setBounds (r.removeFromBottom (24));

    if (showEditor)
    {
        auto bottom = juce::jlimit (140, juce::jmax (140, r.getHeight() - 160), bottomHeight);
        devicePanel.setBounds (r.removeFromBottom (bottom));
        divider.setBounds (r.removeFromBottom (5));
    }

    // Con la ventana estrecha, los paneles laterales se apartan para dejar sitio a las pistas
    // Conserva las anchuras preferidas al reducir y volver a ampliar la ventana.
    const int budget = juce::jmax (0, r.getWidth() - 600);
    const bool both = budget >= 410;
    inspector.setVisible (showInspector && (! showBrowser || both || ! preferBrowser));
    browser.setVisible (showBrowser && (! showInspector || both || preferBrowser));
    transportBar.setPanelStates (inspector.isVisible(), browser.isVisible(), showEditor);
    const int first = juce::jmin (inspectorWidth, juce::jmax (200, budget - (browser.isVisible() ? 210 : 5)));
    const int last = juce::jmin (browserWidth, juce::jmax (200, budget - (inspector.isVisible() ? first + 10 : 5)));
    inspectorDivider.setVisible (inspector.isVisible());
    browserDivider.setVisible (browser.isVisible());

    if (inspector.isVisible())
    {
        inspector.setBounds (r.removeFromLeft (first));
        inspectorDivider.setBounds (r.removeFromLeft (5));
    }

    if (browser.isVisible())
    {
        browser.setBounds (r.removeFromRight (last));
        browserDivider.setBounds (r.removeFromRight (5));
    }

    trackArea.setBounds (r);
}

void MainComponent::runBenchmark (bool askFirst, std::function<void (const juce::String&)> onDone)
{
    if (benchmark != nullptr)
        return;

    if (askFirst && audio.hasUnsavedChanges())
    {
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, txt ("Performance Test"),
            txt ("Save first. The benchmark creates temporary projects and then reopens yours."),
                {}, nullptr, juce::ModalCallbackFunction::create ([] (int) {}));
        return;
    }

    juce::Component::SafePointer<MainComponent> safe (this);

    auto begin = [safe, onDone]
    {
        if (safe == nullptr)
            return;

        auto& self = *safe;
        self.benchmarkReturnFile = self.audio.isUntitled() ? juce::File() : self.audio.getEdit().editFileRetriever();
        self.benchmark = std::make_unique<Benchmark> (self.audio, VirtualAudioDriver::getCurrent());

        // Ventana de progreso con «Cancelar» (la prueba se puede parar cuando se quiera)
        self.benchmarkProgress = std::make_unique<juce::AlertWindow> (txt ("Performance Test"), txt ("Preparing…"),
                                                                      juce::MessageBoxIconType::NoIcon);
        self.benchmarkProgress->addButton (txt ("Cancel"), 0);
        self.benchmarkProgress->enterModalState (true, juce::ModalCallbackFunction::create ([safe] (int)
        {
            if (safe != nullptr && safe->benchmark != nullptr)
                safe->benchmark->cancel();
        }), false);

        self.benchmark->onProgress = [safe] (const juce::String& line)
        {
            if (safe != nullptr && safe->benchmarkProgress != nullptr)
                safe->benchmarkProgress->setMessage (line);
        };

        self.benchmark->onFinished = [safe, onDone] (const juce::String& report)
        {
            if (safe == nullptr)
                return;

            // La ventana de progreso es nuestra: se cierra y se borra una sola vez
            if (auto* w = safe->benchmarkProgress.get())
                if (w->isCurrentlyModal())
                    w->exitModalState (1);

            auto file = safe->audio.getProjectsFolder().getChildFile ("Performance Test.txt");
            file.replaceWithText (report);

            // Después de avisar: no se borra la prueba desde dentro de su propio aviso
            juce::MessageManager::callAsync ([safe, report, file, onDone]
            {
                if (safe == nullptr)
                    return;

                safe->benchmark.reset();
                safe->benchmarkProgress.reset();

                // Vuelve al proyecto de antes
                if (safe->benchmarkReturnFile.existsAsFile())
                    safe->audio.openProject (safe->benchmarkReturnFile);
                else
                    safe->audio.newProject();

                if (onDone != nullptr)
                {
                    onDone (report);
                    return;
                }

                auto* editor = new juce::TextEditor();
                editor->setMultiLine (true);
                editor->setSize (980, 490);
                editor->setIndents (16, 14);
                editor->setColour (juce::TextEditor::backgroundColourId, ShellColours::panelLight);
                editor->setFont (juce::Font (Fonts::mono (13.f)));
                const auto lines = juce::StringArray::fromLines (report);
                int lastStage = -1;
                bool driverCuts = false, inTable = false;
                for (int i = 0; i < lines.size(); ++i)
                {
                    if (lines[i].startsWith ("Tracks |")) { inTable = true; continue; }
                    if (! inTable) continue;
                    auto cells = juce::StringArray::fromTokens (lines[i], "|", "");
                    if (cells.size() < 7) { inTable = false; continue; }
                    lastStage = i;
                    if (cells[3].trim().getIntValue() > 0 && cells[2].trim().replaceCharacter (',', '.').getDoubleValue() < 98.0)
                        driverCuts = true;
                }
                auto append = [editor] (const juce::String& line, juce::Colour ink)
                {
                    editor->setColour (juce::TextEditor::textColourId, ink);
                    editor->insertTextAtCaret (line + "\n");
                };
                for (int i = 0; i < lines.size(); ++i)
                {
                    const bool heading = lines[i].startsWith ("Tracks |");
                    if (heading) inTable = true;
                    auto cells = juce::StringArray::fromTokens (lines[i], "|", "");
                    if (cells.size() < 7) inTable = false;
                    if (! inTable) { append (lines[i], ShellColours::textDim); continue; }
                    const int widths[] = { 6, 11, 11, 6, 13, 14, 10, 18 };
                    if (heading) cells.set (5, txt ("Cores"));
                    juce::String row;
                    for (int col = 0; col < cells.size(); ++col)
                        row << cells[col].trim().paddedLeft (' ', col < 8 ? widths[col] : 1) << "  ";
                    const bool cuts = i == lastStage && cells[3].trim().getIntValue() > 0;
                    append (row, cuts ? ShellColours::record : heading ? ShellColours::accent : ShellColours::text);
                    if (i == lastStage && driverCuts)
                        append (txt ("Dropouts originate in the audio driver"), Colours::monitor);
                }
                append (txt ("Saved to: ") + file.getFullPathName(), ShellColours::textDim);
                editor->setCaretPosition (0);
                editor->setReadOnly (true);

                juce::DialogWindow::LaunchOptions o;
                o.content.setOwned (editor);
                o.dialogTitle = txt ("Performance Test Results");
                o.dialogBackgroundColour = ShellColours::panel;
                o.escapeKeyTriggersCloseButton = true;
                o.useNativeTitleBar = true;
                o.resizable = true;
                o.launchAsync();
            });
        };

        self.benchmark->start();
    };

    if (! askFirst)
    {
        begin();
        return;
    }

    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, txt ("Performance Test"),
        txt ("The test plays projects with 10 to 150 tracks and effects, then compares processing strategies "
             "across CPU cores on this computer (up to 4 minutes). "
             "Audio may play. Lower the volume first. You can cancel at any time. Start?"),
        txt ("Start"), txt ("Cancel"), nullptr,
        juce::ModalCallbackFunction::create ([begin] (int r)
        {
            if (r == 1)
                begin();
        }));
}

void MainComponent::showShortcuts()
{
    static const char* text =
        "TRANSPORT\n"
        "  Space                Play / Stop\n"
        "  Enter                Return to Start\n"
        "  R                    Record\n"
        "  C                    Loop\n"
        "  K                    Metronome\n"
        "\n"
        "VIEW\n"
        "  Z                    Zoom to selection or song / restore zoom\n"
        "  Ctrl + Left / Right  Horizontal zoom\n"
        "  Ctrl + Up / Down     Track height\n"
        "  Ctrl + Wheel         Horizontal zoom\n"
        "  Alt + Wheel          Track height\n"
        "  Shift + Wheel        Scroll horizontally\n"
        "  Shift + A            Automation Mode\n"
        "  F11                  Full Screen (Esc to exit)\n"
        "\n"
        "CLIPS\n"
        "  Ctrl + C / V         Copy / Paste\n"
        "  Ctrl + D             Duplicate\n"
        "  Click / drag empty space to set a point or range. Hold Shift over clips.\n"
        "  Ctrl + E             Split at point or range boundaries\n"
        "  Ctrl + T             Split at playhead\n"
        "  Ctrl + J             Consolidate range or selected clips\n"
        "  Ctrl + Alt + F       Create fades or crossfade adjacent clips\n"
        "  0                    Enable / Disable clips\n"
        "  Alt + Left / Right   Nudge by one grid step\n"
        "  Delete               Delete selection\n"
        "  Ctrl + A             Select all\n"
        "  Ctrl / Shift + Click Add to selection, or drag a selection box\n"
        "  Right-click > Rename Rename clip\n"
        "  Right edge           Loop at top, resize at bottom\n"
        "  Lower left edge      Trim start\n"
        "  Square fade handle   Fade length or crossfade over adjacent clip\n"
        "  Round fade handle    Fade curve\n"
        "\n"
        "TRACKS\n"
        "  Ctrl + Shift + D     Duplicate track\n"
        "  Drag track name      Reorder or move into / out of a Track Stack\n"
        "\n"
        "COMPUTER MIDI KEYBOARD\n"
        "  M                    Toggle computer MIDI keyboard\n"
        "  A W S E D F T G Y H U J K   Play notes\n"
        "  Shift + Z / X        Octave down / up\n"
        "\n"
        "PIANO ROLL\n"
        "  Up / Down            Transpose notes (Shift for octaves)\n"
        "  Left / Right         Nudge notes by one grid step\n"
        "  Q                    Quantize\n"
        "\n"
        "FILE & EDIT\n"
        "  Ctrl + N / O / S     New / Open / Save\n"
        "  Ctrl + Shift + R     Export\n"
        "  Ctrl + I             Import audio\n"
        "  Ctrl + Z             Undo (Ctrl + Shift + Z to redo)\n";

    auto* editor = new juce::TextEditor();
    editor->setMultiLine (true);
    editor->setReadOnly (true);
    editor->setCaretVisible (false);
    editor->setFont (juce::Font (Fonts::mono (12.5f)));
    editor->setText (txt (text), false);
    editor->setSize (620, 640);

    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (editor);
    o.dialogTitle = txt ("Keyboard Shortcuts");
    o.dialogBackgroundColour = ShellColours::panel;
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = true;
    o.launchAsync();
}

void MainComponent::saveLayout()
{
    auto& st = audio.getSettings();
    st.setValue ("layoutBottom", bottomHeight);
    st.setValue ("layoutInspector", inspectorWidth);
    st.setValue ("layoutBrowser", browserWidth);
    st.saveIfNeeded();
}

bool MainComponent::isFullScreen() const
{
    return fullScreen;
}

void MainComponent::toggleFullScreen()
{
    // Pantalla completa «sin bordes»: la ventana pierde la barra de título y ocupa todo el monitor.
    // (El modo quiosco de JUCE dejaba la ventana en blanco en algunos Windows.)
    auto* window = dynamic_cast<juce::DocumentWindow*> (getTopLevelComponent());

    if (window == nullptr)
        return;

    if (! fullScreen)
    {
        windowedBounds = window->getBounds();
        wasMaximised = window->isFullScreen();
        auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect (window->getScreenBounds());

        if (display == nullptr)
            return;

        fullScreen = true;
        window->setFullScreen (false);
        window->setUsingNativeTitleBar (false);
        window->setTitleBarHeight (0);
        window->setResizable (false, false);
        window->setBounds (display->totalArea);
    }
    else
    {
        fullScreen = false;
        window->setUsingNativeTitleBar (true);
        window->setResizable (true, true);
        window->setBounds (windowedBounds);

        if (wasMaximised)
            window->setFullScreen (true);
    }

    window->toFront (true);
    juce::Component::SafePointer<MainComponent> safe (this);
    juce::MessageManager::callAsync ([safe]
    {
        if (safe != nullptr)
        {
            // En pantalla completa se dibuja con el procesador: con la tarjeta (Direct2D), Windows y
            // el driver de NVIDIA tratan la ventana como un juego y a veces la dejan en blanco
            if (auto* peer = safe->getPeer())
            {
                auto engines = peer->getAvailableRenderingEngines();
                int wanted = -1;

                for (int i = 0; i < engines.size(); ++i)
                    if (engines[i].containsIgnoreCase ("Software") == safe->fullScreen)
                        wanted = i;

                if (wanted >= 0 && wanted != peer->getCurrentRenderingEngine())
                    peer->setCurrentRenderingEngine (wanted);
            }

            safe->resized();
            safe->repaint();
            safe->grabKeyboardFocus();
        }
    });
}

void MainComponent::applyWorkspace (bool mixing)
{
    showEditor = true;
    showInspector = ! mixing;
    showBrowser = ! mixing;
    preferBrowser = false;
    if (mixing)
        devicePanel.showMixer();
    else
        devicePanel.showDevices (false);

    bottomHeight = mixing ? juce::jmax (300, getHeight() / 2) : juce::jmin (478, getHeight() / 2);
    updatePanels();
}

void MainComponent::updatePanels()
{
    if (showEditor && ! devicePanel.isVisible())
        bottomHeight = juce::jmax (bottomHeight, juce::jmin (458, getHeight() / 2));
    devicePanel.setVisible (showEditor);
    divider.setVisible (showEditor);
    resized();
}

//==============================================================================
juce::StringArray MainComponent::getMenuBarNames()
{
    return { txt ("File"), txt ("Edit"), txt ("Track"), txt ("Navigate"), txt ("Record"),
             txt ("Mix"), txt ("View"), txt ("Window"), txt ("Help") };
}

juce::PopupMenu MainComponent::getMenuForIndex (int index, const juce::String&)
{
    juce::PopupMenu m;

    switch (index)
    {
        case 0:
        {
            m.addItem (1, txt ("New\tCtrl+N"));
            m.addItem (2, txt ("Open…\tCtrl+O"));
            auto recent = audio.getRecentProjects();
            juce::PopupMenu recentMenu;

            for (int i = 0; i < recent.size(); ++i)
                recentMenu.addItem (100 + i, juce::File (recent[i]).getFileNameWithoutExtension());

            m.addSubMenu (txt ("Open Recent"), recentMenu, ! recent.isEmpty());
            m.addSeparator();
            m.addItem (3, txt ("Save\tCtrl+S"));
            m.addItem (4, txt ("Save As…\tCtrl+Shift+S"));
            m.addSeparator();
            m.addItem (6, txt ("Import Audio…\tCtrl+I"));
            m.addItem (5, txt ("Export (WAV / MP3)…\tCtrl+Shift+R"));
            m.addSeparator();
            auto copies = audio.getAutosaveCopies();
            juce::PopupMenu recover;

            for (int i = 0; i < copies.size(); ++i)
                recover.addItem (200 + i, copies[i].projectName + "  -  " + copies[i].time.formatted ("%d/%m %H:%M:%S"));

            m.addSubMenu (txt ("Recover Autosave"), recover, ! copies.isEmpty());
            break;
        }

        case 1:
            m.addItem (1, txt ("Undo\tCtrl+Z"), audio.getEdit().getUndoManager().canUndo());
            m.addItem (2, txt ("Redo\tCtrl+Shift+Z"), audio.getEdit().getUndoManager().canRedo());
            m.addSeparator();
            m.addItem (3, txt ("Split\tCtrl+E"));
            m.addItem (4, txt ("Join Clips\tCtrl+J"), trackArea.canJoin());
            break;

        case 2:
            m.addItem (1, txt ("New Instrument Track"));
            m.addItem (2, txt ("New Audio Track"));
            m.addItem (3, txt ("New Aux Track (Bus)"));
            m.addItem (6, txt ("Master Track in Arrangement"), true, audio.isMasterTrackShown());
            m.addSeparator();
            m.addItem (5, txt ("Duplicate Selected Track\tCtrl+Shift+D"), audio.getSelectedTrack() != nullptr && ! audio.isMasterSelected());
            m.addItem (4, txt ("Delete Selected Track"), audio.getTracks().size() > 1 && ! audio.isMasterSelected());
            m.addSeparator();
            {
                auto* sel = audio.isMasterSelected() ? nullptr : audio.getSelectedTrack();
                m.addItem (7, txt ("Freeze Selected Track (Save CPU)"),
                           sel != nullptr && AudioEngine::canFreeze (*sel), sel != nullptr && AudioEngine::isFrozen (*sel));
            }
            break;

        case 3:
            m.addItem (1, txt ("Go to Start\tEnter"));
            m.addItem (2, txt ("Play / Stop\tSpace"));
            m.addSeparator();
            m.addItem (3, txt ("Loop\tC"), true, audio.isCycleOn());
            m.addItem (4, txt ("Metronome\tK"), true, audio.isMetronomeOn());
            break;

        case 4:
            m.addItem (1000, txt ("Record\tR"));
            m.addSeparator();
            m.addSubMenu (txt ("Recording Options"), transportBar.getRecordMenu());
            break;

        case 5:
            m.addItem (1, txt ("Mixer"));
            m.addItem (2, txt ("Automation Mode\tShift+A"), true, audio.isAutomationMode());
            break;

        case 6:
            m.addItem (6, txt ("Create · Tracks and Devices"));
            m.addItem (7, txt ("Mix · Expanded Console"));
            m.addSeparator();
            m.addItem (1, txt ("Inspector"), true, inspector.isVisible());
            m.addItem (2, txt ("Browser"), true, browser.isVisible());
            m.addItem (3, txt ("Lower Panel (Devices and Editors)"), true, showEditor);
            m.addSeparator();
            m.addItem (4, txt ("Full Screen\tF11"), true, isFullScreen());
            m.addItem (5, txt ("Reset Panel Sizes"));
            break;

        case 7:
            m.addItem (1, txt ("Audio & MIDI Settings…"));
            m.addItem (2, txt ("External Plug-ins (VST3)…"));
            m.addSeparator();
            m.addItem (3, txt ("CPU Monitor…"));
            break;

        case 8:
            m.addItem (2, txt ("Keyboard Shortcuts"));
            m.addItem (3, txt ("Performance Test…"));
            m.addSeparator();
            m.addItem (1, txt ("About Valley S"));
            break;

        default:
            break;
    }

    return m;
}

void MainComponent::menuItemSelected (int id, int menu)
{
    switch (menu)
    {
        case 0:
            if (id == 1)  newProject();
            if (id == 2)  openProject();
            if (id == 3)  saveProject();
            if (id == 4)  saveProjectAs();
            if (id == 5)  ExportPanel::show (audio);
            if (id == 6)  importAudio();

            if (id >= 100 && id < 200)
            {
                auto recent = audio.getRecentProjects();

                if (juce::isPositiveAndBelow (id - 100, recent.size()))
                {
                    juce::File f (recent[id - 100]);
                    confirmDiscardChanges ([this, f]
                    {
                        if (! audio.openProject (f))
                            juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                                              .withIconType (juce::MessageBoxIconType::WarningIcon)
                                                              .withTitle (txt ("Could not open"))
                                                              .withMessage (f.getFullPathName())
                                                              .withButton ("OK", 0), nullptr);
                    });
                }
            }

            if (id >= 200)
            {
                auto copies = audio.getAutosaveCopies();

                if (juce::isPositiveAndBelow (id - 200, copies.size()))
                {
                    auto copy = copies[id - 200];
                    confirmDiscardChanges ([this, copy] { audio.recoverAutosave (copy); });
                }
            }
            break;

        case 1:
            if (id == 1)  audio.getEdit().undo();
            if (id == 2)  audio.getEdit().redo();
            if (id == 3)  trackArea.splitAtSelection();
            if (id == 4)  trackArea.joinSelectedClips();
            trackArea.rebuild();
            break;

        case 2:
            if (id >= 1 && id <= 3)  trackArea.addNewTrack (id, {});
            if (id == 6)  audio.setMasterTrackShown (! audio.isMasterTrackShown());

            if (id == 5)
                if (auto* t = audio.getSelectedTrack())
                    audio.duplicateTrack (*t, true);

            if (id == 4)  audio.deleteTrack (audio.getSelectedTrack());

            if (id == 7)
                if (auto* t = audio.getSelectedTrack())
                    TrackArea::toggleFreeze (audio, *t);
            break;

        case 3:
        {
            auto& t = audio.getTransport();
            if (id == 1)  t.setPosition (te::TimePosition());
            if (id == 2)  { if (t.isPlaying()) t.stop (false, false); else t.play (false); }
            if (id == 3)  audio.setCycleOn (! audio.isCycleOn());
            if (id == 4)  audio.setMetronomeOn (! audio.isMetronomeOn());
            trackArea.repaint();
            break;
        }

        case 4:
            if (id == 1000)  audio.toggleRecord();
            else             transportBar.handleRecordMenu (id);
            break;

        case 5:
            if (id == 1)  { showEditor = true; updatePanels(); devicePanel.showMixer(); }
            if (id == 2)  audio.setAutomationMode (! audio.isAutomationMode());
            break;

        case 6:
            if (id == 6 || id == 7) { applyWorkspace (id == 7); break; }
            if (id == 1)  { showInspector = ! inspector.isVisible(); preferBrowser = false; }
            if (id == 2)  { showBrowser = ! browser.isVisible(); preferBrowser = true; }
            if (id == 3)  showEditor = ! showEditor;
            if (id == 4)  { toggleFullScreen(); break; }
            if (id == 5)  { bottomHeight = 300; inspectorWidth = 236; browserWidth = 252; saveLayout(); }
            updatePanels();
            break;

        case 7:
            if (id == 1)  AudioSettingsPanel::show (audio);
            if (id == 2)  PluginScanWindow::show (audio);
            if (id == 3)  CpuMonitorPanel::show (audio);
            break;

        case 8:
            if (id == 2)
            {
                showShortcuts();
                break;
            }

            if (id == 3)
            {
                runBenchmark (true, nullptr);
                break;
            }

            juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                              .withIconType (juce::MessageBoxIconType::NoIcon)
                                              .withTitle ("Valley S")
                                              .withMessage (txt ("A digital audio workstation for music production and sound design.\n\n")
                                                            + txt ("Engine: Tracktion Engine and JUCE.\nFonts: Inter and JetBrains Mono (OFL license)."))
                                              .withButton ("OK", 0), nullptr);
            break;

        default:
            break;
    }
}

//==============================================================================
bool MainComponent::keyPressed (const juce::KeyPress& key)
{
    auto& t = audio.getTransport();
    auto cmd = key.getModifiers().isCommandDown();
    auto code = (int) juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) key.getKeyCode());

    // Pantalla completa: F11 entra o sale; Esc también sale
    if (key.getKeyCode() == juce::KeyPress::F11Key || (key == juce::KeyPress::escapeKey && isFullScreen()))
    {
        toggleFullScreen();
        return true;
    }

    // Primero, los atajos de la zona activa (piano roll o pistas)
    if (activeArea == ActiveArea::pianoRoll && devicePanel.isPianoRollVisible())
    {
        if (devicePanel.getPianoRoll().handleKey (key))
            return true;
    }
    else if (trackArea.handleKey (key))
    {
        return true;
    }

    if (key == juce::KeyPress::spaceKey)
    {
        if (t.isPlaying())  t.stop (false, false);
        else                t.play (false);
        return true;
    }

    if (key == juce::KeyPress::returnKey)   { t.setPosition (te::TimePosition()); return true; }

    // Mayús+A: modo automatización (la A sola toca un Do en el teclado)
    if (! cmd && key.getModifiers().isShiftDown() && code == 'A')
    {
        audio.setAutomationMode (! audio.isAutomationMode());
        return true;
    }

    if (! cmd && code == 'M' && ! key.getModifiers().isAnyModifierKeyDown())   // como en Ableton
    {
        devicePanel.setComputerKeyboardOn (! DevicePanel::isComputerKeyboardOn());
        return true;
    }

    if (! cmd)
    {
        // Atajos de Logic
        // Z: zoom como en Logic. Las octavas del teclado pasan a Mayús+Z / Mayús+X (X sola también sube)
        if (code == 'Z' && key.getModifiers().isShiftDown())   { devicePanel.shiftOctave (-1); return true; }
        if (code == 'X')                                        { devicePanel.shiftOctave (+1); return true; }
        if (code == 'Z')                                        { trackArea.zoomToFit(); return true; }
        if (code == 'R' || code == 'r')   { audio.toggleRecord(); return true; }
        if (code == 'C' || code == 'c')   { audio.setCycleOn (! audio.isCycleOn()); trackArea.repaint(); return true; }
        if (code == 'K' || code == 'k')   { audio.setMetronomeOn (! audio.isMetronomeOn()); return true; }
        return false;
    }

    if (code == 'Z')
    {
        if (key.getModifiers().isShiftDown())  audio.getEdit().redo();
        else                                   audio.getEdit().undo();

        trackArea.rebuild();
        devicePanel.getPianoRoll().repaint();
        return true;
    }

    if (code == 'S')
    {
        if (key.getModifiers().isShiftDown())  saveProjectAs();
        else                                   saveProject();
        return true;
    }

    if (code == 'O')  { openProject(); return true; }
    if (code == 'R' && key.getModifiers().isShiftDown())  { ExportPanel::show (audio); return true; }
    if (code == 'I')  { importAudio(); return true; }
    if (code == 'N')  { newProject();  return true; }

    return false;
}

void MainComponent::timerCallback()
{
    focusKeyboard();
}

void MainComponent::globalFocusChanged (juce::Component* focused)
{
    // Un clic en una lista, un menú... se queda con las teclas: vuelven enseguida al teclado
    if (focused != nullptr && isParentOf (focused))
    {
        juce::Component::SafePointer<MainComponent> safe (this);
        juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->focusKeyboard(); });
    }
}

void MainComponent::mouseDown (const juce::MouseEvent& e)
{
    // Un clic fuera del campo de texto en el que se escribía: se acaba de escribir (los botones no lo quitan solos)
    auto* editor = dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent());

    if (editor != nullptr && isParentOf (editor) && e.eventComponent != editor && ! editor->isParentOf (e.eventComponent))
        devicePanel.getKeyboard().grabKeyboardFocus();
}

void MainComponent::focusKeyboard()
{
    // El teclado del ordenador toca notas siempre que no se esté escribiendo en un campo de texto
    auto* focused = juce::Component::getCurrentlyFocusedComponent();
    auto& keyboard = devicePanel.getKeyboard();
    bool typing = dynamic_cast<juce::TextEditor*> (focused) != nullptr;
    auto* peer = getPeer();

    if (! typing && focused != &keyboard && isShowing() && peer != nullptr && peer->isFocused())
            devicePanel.getKeyboard().grabKeyboardFocus();
}

//==============================================================================
void MainComponent::confirmDiscardChanges (std::function<void()> action)
{
    if (! audio.hasUnsavedChanges())
    {
        action();
        return;
    }

    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                      .withTitle (txt ("Unsaved Changes"))
                                      .withMessage (txt ("Discard unsaved project changes?"))
                                      .withButton (txt ("Discard"), 1)
                                      .withButton (txt ("Cancel"), 0),
                                  [action] (int result)
                                  {
                                      if (result == 1)
                                          action();
                                  });
}

void MainComponent::newProject()
{
    confirmDiscardChanges ([this] { audio.newProject(); });
}

void MainComponent::openProject()
{
    confirmDiscardChanges ([this]
    {
        chooser = std::make_unique<juce::FileChooser> (txt ("Open Project"), audio.getProjectsFolder(),
                                                       juce::String ("*") + projectExtension);

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  auto f = fc.getResult();

                                  if (f.existsAsFile() && ! audio.openProject (f))
                                      juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                                                        .withIconType (juce::MessageBoxIconType::WarningIcon)
                                                                        .withTitle (txt ("Could not open"))
                                                                        .withMessage (f.getFullPathName())
                                                                        .withButton ("OK", 0), nullptr);
                              });
    });
}

void MainComponent::importAudio()
{
    chooser = std::make_unique<juce::FileChooser> (txt ("Import Audio"),
                                                   juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                   "*.wav;*.aif;*.aiff;*.mp3;*.flac;*.ogg");

    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                            | juce::FileBrowserComponent::canSelectMultipleItems,
                          [this] (const juce::FileChooser& fc)
                          {
                              trackArea.importFiles (fc.getResults());
                          });
}

void MainComponent::saveProject()
{
    if (! audio.saveProject ([this] (bool ok) { showSaveResult (ok); }))
        saveProjectAs();
}

void MainComponent::saveProjectAs()
{
    chooser = std::make_unique<juce::FileChooser> (txt ("Save Project"),
                                                   audio.getProjectsFolder().getChildFile (audio.isUntitled() ? txt ("My Song")
                                                                                                             : audio.getProjectName()),
                                                   juce::String ("*") + projectExtension);

    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto f = fc.getResult();

                              if (f != juce::File())
                                  audio.saveProjectAs (f, [this] (bool ok) { showSaveResult (ok); });
                          });
}

void MainComponent::showSaveResult (bool ok)
{
    if (! ok)
        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::WarningIcon)
                                          .withTitle (txt ("Could not save"))
                                          .withMessage (txt ("Make sure the folder exists and you have write access."))
                                          .withButton ("OK", 0), nullptr);
}

void MainComponent::onProjectChanged()
{
    devicePanel.getPianoRoll().setClip (nullptr);
    trackArea.setEditedClip ({});
    devicePanel.showInstrument();
    trackArea.rebuild();
    devicePanel.rebuild();
    inspector.rebuild();
    browser.refresh();
    transportBar.refreshFromProject();
    menuItemsChanged();

    if (const auto lost = audio.getTracksWithRemovedInstrument(); ! lost.isEmpty())
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Instrument No Longer Available",
            "This project uses the first version of ORIGIN, which has been removed from Valley S. These tracks keep their notes but have lost that instrument:\n\n"
                + lost.joinIntoString ("\n") + "\n\nChoose another instrument for them, such as the current ORIGIN.",
            {}, nullptr, juce::ModalCallbackFunction::create ([] (int) {}));
}

}
