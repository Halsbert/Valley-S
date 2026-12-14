#include "MainComponent.h"
#include "UI/AudioSettingsWindow.h"
#include "UI/ExportWindow.h"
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
    transportBar.onToggleInspector = [this] { showInspector = ! showInspector; updatePanels(); };
    transportBar.onToggleBrowser   = [this] { showBrowser = ! showBrowser; updatePanels(); };
    transportBar.onToggleEditor    = [this] { showEditor = ! showEditor; updatePanels(); };
    transportBar.onShowMixer       = [this] { showEditor = true; updatePanels(); devicePanel.showMixer(); };
    inspector.onShowDevices        = [this] { showEditor = true; updatePanels(); devicePanel.showDevices (false); };
    inspector.onAddEffect          = [this] (juce::Component& c) { devicePanel.getDeviceRack().showAddMenuAt (c); };
    inspector.onChangeInstrument   = [this] (juce::Component& c) { devicePanel.getDeviceRack().showInstrumentMenu (c); };
    browser.onOpenProject          = [this] (const juce::File& f)
    {
        confirmDiscardChanges ([this, f] { audio.openProject (f); });
    };
    browser.onImportSample         = [this] (const juce::File& f) { trackArea.importFiles ({ f }); };

    divider.onDrag = [this] (int dy)
    {
        bottomHeight = juce::jlimit (200, juce::jmax (200, getHeight() - 56 - 120), bottomHeight - dy);
        resized();
    };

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
            bottomHeight = 300;

        resized();
    };

    transportBar.onAudioSettings = [this] { AudioSettingsPanel::show (audio); };

    audio.onProjectChanged = [this] { onProjectChanged(); };
    audio.onTracksChanged  = [this] { trackArea.rebuild(); devicePanel.rebuild(); inspector.rebuild(); };
    audio.onEffectsChanged = [this] { devicePanel.getDeviceRack().rebuild(); };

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

    startTimer (300);
}

MainComponent::~MainComponent()
{
    stopTimer();
    audio.onProjectChanged = nullptr;
    audio.onTracksChanged = nullptr;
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
        auto bottom = juce::jlimit (200, juce::jmax (200, r.getHeight() - 160), bottomHeight);
        devicePanel.setBounds (r.removeFromBottom (bottom));
        divider.setBounds (r.removeFromBottom (3));
    }

    // Con la ventana estrecha, los paneles laterales se apartan para dejar sitio a las pistas
    const bool roomForBoth = r.getWidth() >= 1180;
    inspector.setVisible (showInspector);
    browser.setVisible (showBrowser && (roomForBoth || ! showInspector));

    if (inspector.isVisible())  inspector.setBounds (r.removeFromLeft (236));
    if (browser.isVisible())    browser.setBounds (r.removeFromRight (252));

    trackArea.setBounds (r);
}

void MainComponent::updatePanels()
{
    devicePanel.setVisible (showEditor);
    divider.setVisible (showEditor);
    transportBar.setPanelStates (showInspector, showBrowser, showEditor);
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
            m.addItem (5, txt ("Exportar (WAV / MP3)…\tCtrl+E"));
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
            break;

        case 2:
            m.addItem (1, txt ("Nueva pista de instrumento"));
            m.addItem (2, txt ("Nueva pista de audio"));
            m.addItem (3, txt ("Nuevo Aux (bus)"));
            m.addSeparator();
            m.addItem (4, txt ("Eliminar la pista seleccionada"), audio.getTracks().size() > 1);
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
            m.addItem (1, txt ("Inspector"), true, showInspector);
            m.addItem (2, txt ("Navegador"), true, showBrowser);
            m.addItem (3, txt ("Panel inferior (dispositivos y editores)"), true, showEditor);
            break;

        case 7:
            m.addItem (1, txt ("Ajustes de audio y MIDI…"));
            m.addItem (2, txt ("Plugins externos (VST3)…"));
            break;

        case 8:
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
            trackArea.rebuild();
            break;

        case 2:
            if (id == 1)  audio.addInstrumentTrack();
            if (id == 2)  audio.addAudioTrack();

            if (id == 3)
            {
                audio.getEdit().getUndoManager().beginNewTransaction (txt ("Añadir Aux"));

                if (auto* aux = audio.getOrCreateAuxTrack (audio.getFreeBus()))
                    audio.selectTrack (aux);
            }

            if (id == 4)  audio.deleteTrack (audio.getSelectedTrack());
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
            if (id == 1)  showInspector = ! showInspector;
            if (id == 2)  showBrowser = ! showBrowser;
            if (id == 3)  showEditor = ! showEditor;
            updatePanels();
            break;

        case 7:
            if (id == 1)  AudioSettingsPanel::show (audio);
            if (id == 2)  PluginScanWindow::show (audio);
            break;

        case 8:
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

    if (! cmd)
    {
        // Atajos de Logic
        if (code == 'Z' || code == 'z')   { devicePanel.shiftOctave (-1); return true; }
        if (code == 'X' || code == 'x')   { devicePanel.shiftOctave (+1); return true; }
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
    if (code == 'E')  { ExportPanel::show (audio); return true; }
    if (code == 'I')  { importAudio(); return true; }
    if (code == 'N')  { newProject();  return true; }

    return false;
}

void MainComponent::timerCallback()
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
