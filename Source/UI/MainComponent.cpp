#include "MainComponent.h"
#include "UI/AudioSettingsWindow.h"
#include "UI/ExportWindow.h"

namespace valley
{

MainComponent::MainComponent (AudioEngine& a)
    : audio (a), transportBar (a), trackArea (a), devicePanel (a)
{
    setLookAndFeel (&lookAndFeel);
    juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);

    addAndMakeVisible (transportBar);
    addAndMakeVisible (trackArea);
    addAndMakeVisible (devicePanel);
    addAndMakeVisible (divider);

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

    transportBar.onNew           = [this] { newProject(); };
    transportBar.onOpen          = [this] { openProject(); };
    transportBar.onSave          = [this] { saveProject(); };
    transportBar.onSaveAs        = [this] { saveProjectAs(); };
    transportBar.onAudioSettings = [this] { AudioSettingsPanel::show (audio); };
    transportBar.onExport        = [this] { ExportPanel::show (audio); };
    transportBar.onImportAudio   = [this] { importAudio(); };
    transportBar.onRecoverAutosave = [this] (int index)
    {
        auto copies = audio.getAutosaveCopies();

        if (juce::isPositiveAndBelow (index, copies.size()))
        {
            auto copy = copies[index];
            confirmDiscardChanges ([this, copy] { audio.recoverAutosave (copy); });
        }
    };
    transportBar.onOpenRecent    = [this] (const juce::File& f)
    {
        confirmDiscardChanges ([this, f]
        {
            if (! audio.openProject (f))
                juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                                  .withIconType (juce::MessageBoxIconType::WarningIcon)
                                                  .withTitle (txt ("No se pudo abrir"))
                                                  .withMessage (f.getFullPathName())
                                                  .withButton ("OK", 0), nullptr);
        });
    };

    audio.onProjectChanged = [this] { onProjectChanged(); };
    audio.onTracksChanged  = [this] { trackArea.rebuild(); devicePanel.rebuild(); };
    audio.onEffectsChanged = [this] { devicePanel.getDeviceRack().rebuild(); };

    setWantsKeyboardFocus (true);
    setSize (1280, 800);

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
    transportBar.setBounds (r.removeFromTop (56));
    auto bottom = juce::jlimit (200, juce::jmax (200, r.getHeight() - 120), bottomHeight);
    devicePanel.setBounds (r.removeFromBottom (bottom));
    divider.setBounds (r.removeFromBottom (4));
    trackArea.setBounds (r);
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
    transportBar.refreshFromProject();
}

}
