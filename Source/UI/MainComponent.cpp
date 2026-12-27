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
    setLookAndFeel (&lookAndFeel);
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
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, txt ("Un plugin ha fallado"),
            txt ("El plugin «") + pluginName + txt ("»") + (trackName.isNotEmpty() ? txt (" de la pista «") + trackName + txt ("»") : juce::String())
              + txt (" ha fallado y Valley S. lo ha desactivado para seguir sonando.\n\n"
                     "Guarda el proyecto (sus ajustes se guardan como estaban antes del fallo) y, cuando puedas, "
                     "reinicia Valley S. para volver a cargarlo."),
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
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, txt ("Pista descongelada"),
                txt ("«") + trackName + txt ("» estaba congelada y se ha editado: ahora vuelve a sonar en directo con los cambios.\n\n"
                                             "Cuando acabes, puedes volver a congelarla (clic derecho en la pista → Congelar pista)."),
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
                                              .withTitle (txt ("Recuperar proyecto"))
                                              .withMessage (txt ("Valley S. no se cerró correctamente la última vez.\n\n")
                                                            + txt ("¿Quieres recuperar «") + latest.projectName + txt ("», autoguardado el ")
                                                            + latest.time.formatted ("%d/%m a las %H:%M:%S") + "?")
                                              .withButton (txt ("Recuperar"), 1)
                                              .withButton (txt ("Ahora no"), 0),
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
                                              .withTitle (txt ("No se pudo abrir el audio"))
                                              .withMessage (txt ("Valley S. ha probado varias configuraciones y ninguna ha funcionado.\n\n")
                                                            + txt ("Último error: ") + r.lastError
                                                            + txt ("\n\nAbre los ajustes de audio para elegir otra salida."))
                                              .withButton (txt ("Abrir ajustes de audio"), 1)
                                              .withButton (txt ("Cerrar"), 0),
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
    g.fillAll (Colours::background);
}

void MainComponent::resized()
{
    auto r = getLocalBounds();
    menuStrip->setBounds (r.removeFromTop (28));
    transportBar.setBounds (r.removeFromTop (52));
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
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, txt ("Prueba de rendimiento"),
            txt ("Guarda antes el proyecto: la prueba monta sus propios proyectos y luego vuelve a abrir el tuyo."),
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
        self.benchmarkProgress = std::make_unique<juce::AlertWindow> (txt ("Prueba de rendimiento"), txt ("Preparando…"),
                                                                      juce::MessageBoxIconType::NoIcon);
        self.benchmarkProgress->addButton (txt ("Cancelar"), 0);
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

            auto file = safe->audio.getProjectsFolder().getChildFile ("Prueba de rendimiento.txt");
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
                editor->setColour (juce::TextEditor::backgroundColourId, Colours::panelLight);
                editor->setFont (juce::Font (Fonts::mono (13.f)));
                const auto lines = juce::StringArray::fromLines (report);
                int lastStage = -1;
                bool driverCuts = false, inTable = false;
                for (int i = 0; i < lines.size(); ++i)
                {
                    if (lines[i].startsWith ("Pistas |")) { inTable = true; continue; }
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
                    const bool heading = lines[i].startsWith ("Pistas |");
                    if (heading) inTable = true;
                    auto cells = juce::StringArray::fromTokens (lines[i], "|", "");
                    if (cells.size() < 7) inTable = false;
                    if (! inTable) { append (lines[i], Colours::textDim); continue; }
                    const int widths[] = { 6, 11, 11, 6, 13, 14, 10, 18 };
                    if (heading) cells.set (5, txt ("Núcleos"));
                    juce::String row;
                    for (int col = 0; col < cells.size(); ++col)
                        row << cells[col].trim().paddedLeft (' ', col < 8 ? widths[col] : 1) << "  ";
                    const bool cuts = i == lastStage && cells[3].trim().getIntValue() > 0;
                    append (row, cuts ? Colours::record : heading ? Colours::accent : Colours::text);
                    if (i == lastStage && driverCuts)
                        append (txt ("Los cortes vienen del controlador de audio, no del motor"), Colours::monitor);
                }
                append (txt ("Guardado en: ") + file.getFullPathName(), Colours::textDim);
                editor->setCaretPosition (0);
                editor->setReadOnly (true);

                juce::DialogWindow::LaunchOptions o;
                o.content.setOwned (editor);
                o.dialogTitle = txt ("Resultado de la prueba de rendimiento");
                o.dialogBackgroundColour = Colours::panel;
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

    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, txt ("Prueba de rendimiento"),
        txt ("Se reproducirán proyectos de 10 a 150 pistas con efectos y al final se probará qué forma de repartir el trabajo "
             "entre los núcleos va mejor en tu ordenador (unos 4 minutos; para antes si tu equipo no llega). "
             "Puede sonar: baja el volumen. Se puede cancelar en cualquier momento. ¿Empezar?"),
        txt ("Empezar"), txt ("Cancelar"), nullptr,
        juce::ModalCallbackFunction::create ([begin] (int r)
        {
            if (r == 1)
                begin();
        }));
}

void MainComponent::showShortcuts()
{
    static const char* text =
        "TRANSPORTE\n"
        "  Espacio            Reproducir / parar\n"
        "  Intro              Al principio\n"
        "  R                  Grabar\n"
        "  C                  Ciclo\n"
        "  K                  Metrónomo\n"
        "\n"
        "VISTA\n"
        "  Z                  Zoom a la selección o a toda la canción (otra Z: vuelve)\n"
        "  Ctrl + ← / →       Zoom horizontal\n"
        "  Ctrl + ↑ / ↓       Alto de las pistas\n"
        "  Ctrl + rueda       Zoom horizontal\n"
        "  Alt + rueda        Alto de las pistas\n"
        "  Mayús + rueda      Desplazar a los lados\n"
        "  Mayús + A          Modo automatización\n"
        "  F11                Pantalla completa (Esc para salir)\n"
        "\n"
        "CLIPS\n"
        "  Ctrl + C / V       Copiar / pegar\n"
        "  Ctrl + D           Duplicar\n"
        "  Clic / arrastrar en vacío   Marcar un punto o un tramo (sobre los clips: Mayús + arrastrar)\n"
        "  Ctrl + E           Dividir en el punto o en los bordes del tramo\n"
        "  Ctrl + T           Dividir en el cursor de reproducción\n"
        "  Ctrl + J           Unir el tramo o los clips seleccionados en uno\n"
        "  Ctrl + Alt + F     Crear fundidos, o un crossfade entre clips pegados\n"
        "  0                  Activar / desactivar clips\n"
        "  Alt + ← / →        Mover los clips un paso de la rejilla\n"
        "  Supr               Borrar\n"
        "  Ctrl + A           Seleccionar todo\n"
        "  Ctrl / Mayús + clic  Añadir a la selección (o arrastrar un recuadro)\n"
        "  Clic derecho → Renombrar   Cambiar el nombre del clip\n"
        "  Borde derecho: arriba bucle, abajo duración · Borde izquierdo, abajo: recortar el principio\n"
        "  Fundidos: asa cuadrada, duración (sobre el clip de al lado, crossfade); asa redonda, forma\n"
        "\n"
        "PISTAS\n"
        "  Ctrl + Mayús + D   Duplicar la pista\n"
        "  Arrastrar el nombre  Cambiar el orden, o meterla y sacarla de un Track Stack\n"
        "\n"
        "TECLADO (para tocar)\n"
        "  M                  Encender o apagar el teclado del ordenador\n"
        "  A W S E D F T G Y H U J K   Notas\n"
        "  Mayús + Z / X      Bajar / subir una octava\n"
        "\n"
        "PIANO ROLL\n"
        "  ↑ / ↓              Subir / bajar notas (Mayús: una octava)\n"
        "  ← / →              Mover notas un paso de la rejilla\n"
        "  Q                  Cuantizar\n"
        "\n"
        "ARCHIVO Y EDICIÓN\n"
        "  Ctrl + N / O / S   Nuevo / abrir / guardar\n"
        "  Ctrl + Mayús + R   Exportar\n"
        "  Ctrl + I           Importar audio\n"
        "  Ctrl + Z           Deshacer (Ctrl + Mayús + Z: rehacer)\n";

    auto* editor = new juce::TextEditor();
    editor->setMultiLine (true);
    editor->setReadOnly (true);
    editor->setCaretVisible (false);
    editor->setFont (juce::Font (Fonts::mono (12.5f)));
    editor->setText (txt (text), false);
    editor->setSize (620, 640);

    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (editor);
    o.dialogTitle = txt ("Atajos de teclado");
    o.dialogBackgroundColour = Colours::panel;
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
    return { txt ("Archivo"), txt ("Edición"), txt ("Pista"), txt ("Navegar"), txt ("Grabar"),
             txt ("Mezcla"), txt ("Ver"), txt ("Ventana"), txt ("Ayuda") };
}

juce::PopupMenu MainComponent::getMenuForIndex (int index, const juce::String&)
{
    juce::PopupMenu m;

    switch (index)
    {
        case 0:
        {
            m.addItem (1, txt ("Nuevo\tCtrl+N"));
            m.addItem (2, txt ("Abrir…\tCtrl+O"));
            auto recent = audio.getRecentProjects();
            juce::PopupMenu recentMenu;

            for (int i = 0; i < recent.size(); ++i)
                recentMenu.addItem (100 + i, juce::File (recent[i]).getFileNameWithoutExtension());

            m.addSubMenu (txt ("Abrir reciente"), recentMenu, ! recent.isEmpty());
            m.addSeparator();
            m.addItem (3, txt ("Guardar\tCtrl+S"));
            m.addItem (4, txt ("Guardar como…\tCtrl+Mayús+S"));
            m.addSeparator();
            m.addItem (6, txt ("Importar audio…\tCtrl+I"));
            m.addItem (5, txt ("Exportar (WAV / MP3)…\tCtrl+Mayús+R"));
            m.addSeparator();
            auto copies = audio.getAutosaveCopies();
            juce::PopupMenu recover;

            for (int i = 0; i < copies.size(); ++i)
                recover.addItem (200 + i, copies[i].projectName + "  -  " + copies[i].time.formatted ("%d/%m %H:%M:%S"));

            m.addSubMenu (txt ("Recuperar autoguardado"), recover, ! copies.isEmpty());
            break;
        }

        case 1:
            m.addItem (1, txt ("Deshacer\tCtrl+Z"), audio.getEdit().getUndoManager().canUndo());
            m.addItem (2, txt ("Rehacer\tCtrl+Mayús+Z"), audio.getEdit().getUndoManager().canRedo());
            m.addSeparator();
            m.addItem (3, txt ("Dividir\tCtrl+E"));
            m.addItem (4, txt ("Unir en un clip\tCtrl+J"), trackArea.canJoin());
            break;

        case 2:
            m.addItem (1, txt ("Nueva pista de instrumento"));
            m.addItem (2, txt ("Nueva pista de audio"));
            m.addItem (3, txt ("Nueva pista Aux (bus)"));
            m.addItem (6, txt ("Pista Máster en el arreglo"), true, audio.isMasterTrackShown());
            m.addSeparator();
            m.addItem (5, txt ("Duplicar la pista seleccionada\tCtrl+Mayús+D"), audio.getSelectedTrack() != nullptr && ! audio.isMasterSelected());
            m.addItem (4, txt ("Eliminar la pista seleccionada"), audio.getTracks().size() > 1 && ! audio.isMasterSelected());
            m.addSeparator();
            {
                auto* sel = audio.isMasterSelected() ? nullptr : audio.getSelectedTrack();
                m.addItem (7, txt ("Congelar la pista seleccionada (ahorra CPU)"),
                           sel != nullptr && AudioEngine::canFreeze (*sel), sel != nullptr && AudioEngine::isFrozen (*sel));
            }
            break;

        case 3:
            m.addItem (1, txt ("Ir al inicio\tEnter"));
            m.addItem (2, txt ("Reproducir / parar\tEspacio"));
            m.addSeparator();
            m.addItem (3, txt ("Ciclo\tC"), true, audio.isCycleOn());
            m.addItem (4, txt ("Metrónomo\tK"), true, audio.isMetronomeOn());
            break;

        case 4:
            m.addItem (1000, txt ("Grabar\tR"));
            m.addSeparator();
            m.addSubMenu (txt ("Opciones de grabación"), transportBar.getRecordMenu());
            break;

        case 5:
            m.addItem (1, txt ("Mezclador"));
            m.addItem (2, txt ("Modo automatización\tMayús+A"), true, audio.isAutomationMode());
            break;

        case 6:
            m.addItem (6, txt ("Crear · pistas y dispositivos"));
            m.addItem (7, txt ("Mezclar · consola ampliada"));
            m.addSeparator();
            m.addItem (1, txt ("Inspector"), true, inspector.isVisible());
            m.addItem (2, txt ("Navegador"), true, browser.isVisible());
            m.addItem (3, txt ("Panel inferior (dispositivos y editores)"), true, showEditor);
            m.addSeparator();
            m.addItem (4, txt ("Pantalla completa\tF11"), true, isFullScreen());
            m.addItem (5, txt ("Restablecer el tamaño de los paneles"));
            break;

        case 7:
            m.addItem (1, txt ("Ajustes de audio y MIDI…"));
            m.addItem (2, txt ("Plugins externos (VST3)…"));
            m.addSeparator();
            m.addItem (3, txt ("Monitor de CPU…"));
            break;

        case 8:
            m.addItem (2, txt ("Atajos de teclado"));
            m.addItem (3, txt ("Prueba de rendimiento…"));
            m.addSeparator();
            m.addItem (1, txt ("Acerca de Valley S."));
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
                                                              .withTitle (txt ("No se pudo abrir"))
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
                                              .withTitle ("Valley S.")
                                              .withMessage (txt ("Un DAW para producir, con lo mejor de Logic Pro y Ableton Live.\n\n")
                                                            + txt ("Motor: Tracktion Engine y JUCE.\nFuentes: Inter y JetBrains Mono (licencia OFL)."))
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
                                      .withTitle (txt ("Cambios sin guardar"))
                                      .withMessage (txt ("El proyecto tiene cambios sin guardar. ¿Quieres descartarlos?"))
                                      .withButton (txt ("Descartar"), 1)
                                      .withButton (txt ("Cancelar"), 0),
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
        chooser = std::make_unique<juce::FileChooser> (txt ("Abrir proyecto"), audio.getProjectsFolder(),
                                                       juce::String ("*") + projectExtension);

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  auto f = fc.getResult();

                                  if (f.existsAsFile() && ! audio.openProject (f))
                                      juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                                                        .withIconType (juce::MessageBoxIconType::WarningIcon)
                                                                        .withTitle (txt ("No se pudo abrir"))
                                                                        .withMessage (f.getFullPathName())
                                                                        .withButton ("OK", 0), nullptr);
                              });
    });
}

void MainComponent::importAudio()
{
    chooser = std::make_unique<juce::FileChooser> (txt ("Importar audio"),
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
    chooser = std::make_unique<juce::FileChooser> (txt ("Guardar proyecto"),
                                                   audio.getProjectsFolder().getChildFile (audio.isUntitled() ? txt ("Mi canción")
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
                                          .withTitle (txt ("No se pudo guardar"))
                                          .withMessage (txt ("Revisa que la carpeta exista y que tengas permiso para escribir en ella."))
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
}

}
