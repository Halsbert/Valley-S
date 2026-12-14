#include "TransportBar.h"
#include "PluginWindow.h"

namespace valley
{

TransportBar::TransportBar (AudioEngine& a)  : audio (a)
{
    for (auto* b : { &fileButton, &toStartButton, &playButton, &stopButton, &recordButton, &recordOptionsButton,
                     &cycleButton, &metronomeButton, &automationButton, &audioButton })
    {
        b->setWantsKeyboardFocus (false);
        b->setMouseClickGrabsKeyboardFocus (false);
        addAndMakeVisible (b);
    }

    toStartButton.setButtonText (txt ("|◀"));
    playButton.setButtonText (txt ("▶"));
    stopButton.setButtonText (txt ("■"));
    recordButton.setButtonText (txt ("●"));

    toStartButton.setTooltip (txt ("Volver al inicio (Enter)"));
    playButton.setTooltip (txt ("Reproducir (barra espaciadora)"));
    stopButton.setTooltip (txt ("Parar"));
    recordButton.setTooltip (txt ("Grabar en la pista seleccionada (R)"));
    recordOptionsButton.setTooltip (txt ("Modo de grabación, cuenta atrás y cuantización"));
    cycleButton.setTooltip (txt ("Activar o desactivar el ciclo (C). Arrastra en la parte alta de la regla para marcarlo."));
    metronomeButton.setTooltip (txt ("Activar o desactivar el metrónomo (K)"));
    audioButton.setTooltip (txt ("Ajustes de audio"));

    fileButton.onClick          = [this] { showFileMenu(); };
    recordOptionsButton.onClick = [this] { showRecordMenu(); };
    audioButton.onClick         = [this] { if (onAudioSettings) onAudioSettings(); };

    toStartButton.onClick = [this] { audio.getTransport().setPosition (te::TimePosition()); };

    playButton.onClick = [this]
    {
        auto& t = audio.getTransport();

        if (t.isPlaying())  t.stop (false, false);
        else                t.play (false);
    };

    stopButton.onClick = [this]
    {
        auto& t = audio.getTransport();

        // Como en Logic: si ya está parado, vuelve al inicio
        if (t.isPlaying())  t.stop (false, false);
        else                t.setPosition (te::TimePosition());
    };

    recordButton.onClick = [this] { audio.toggleRecord(); };
    cycleButton.onClick  = [this] { audio.setCycleOn (! audio.isCycleOn()); };
    metronomeButton.onClick = [this] { audio.setMetronomeOn (! audio.isMetronomeOn()); };
    automationButton.setTooltip (txt ("Modo automatización (Mayús+A): ver y dibujar la automatización en las pistas. "
                                      "Con el transporte en marcha, mover un mando la graba."));
    automationButton.onClick = [this] { audio.setAutomationMode (! audio.isAutomationMode()); };

    bpmSlider.setRange (20.0, 300.0, 0.1);
    bpmSlider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 60, 26);
    bpmSlider.onValueChange = [this] { audio.setBpm (bpmSlider.getValue()); };
    bpmSlider.onDragStart = [this] { audio.getEdit().getUndoManager().beginNewTransaction (txt ("Cambiar tempo")); };
    addAndMakeVisible (bpmSlider);

    bpmLabel.setColour (juce::Label::textColourId, Colours::textDim);
    addAndMakeVisible (bpmLabel);

    // Compás
    const char* sigs[] = { "2/4", "3/4", "4/4", "5/4", "6/8", "7/8", "9/8", "12/8" };

    for (int i = 0; i < (int) std::size (sigs); ++i)
        timeSigBox.addItem (sigs[i], i + 1);

    timeSigBox.setTooltip (txt ("Compás"));
    timeSigBox.setWantsKeyboardFocus (false);
    timeSigBox.setMouseClickGrabsKeyboardFocus (false);
    timeSigBox.onChange = [this] { audio.setTimeSignature (timeSigBox.getText()); };
    addAndMakeVisible (timeSigBox);

    positionLabel.setJustificationType (juce::Justification::centred);
    positionLabel.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    positionLabel.setColour (juce::Label::textColourId, Colours::accent);
    positionLabel.setColour (juce::Label::backgroundColourId, Colours::background);
    positionLabel.setColour (juce::Label::outlineColourId, Colours::outline);
    addAndMakeVisible (positionLabel);

    projectLabel.setColour (juce::Label::textColourId, Colours::textDim);
    projectLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (projectLabel);

    midiLed.setText ("MIDI", juce::dontSendNotification);
    midiLed.setJustificationType (juce::Justification::centred);
    midiLed.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    midiLed.setTooltip (txt ("Se enciende cuando llegan notas de un teclado MIDI (los teclados se eligen en Audio)"));
    midiLed.setColour (juce::Label::textColourId, Colours::textDim.withAlpha (0.5f));
    addAndMakeVisible (midiLed);

    refreshFromProject();
    startTimerHz (30);
}

TransportBar::~TransportBar()
{
    stopTimer();
}

void TransportBar::refreshFromProject()
{
    bpmSlider.setValue (audio.getBpm(), juce::dontSendNotification);
    timeSigBox.setText (audio.getTimeSignature(), juce::dontSendNotification);
    timerCallback();
}

void TransportBar::showFileMenu()
{
    juce::PopupMenu m;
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
    m.addSeparator();
    m.addItem (7, txt ("Plugins externos (VST3)…"));

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (fileButton), [this, recent] (int r)
    {
        if (r == 1 && onNew)     onNew();
        if (r == 2 && onOpen)    onOpen();
        if (r == 3 && onSave)    onSave();
        if (r == 4 && onSaveAs)  onSaveAs();
        if (r == 5 && onExport)  onExport();
        if (r == 6 && onImportAudio)  onImportAudio();
        if (r == 7)              PluginScanWindow::show (audio);
        if (r >= 200 && r < 300 && onRecoverAutosave)  onRecoverAutosave (r - 200);

        if (r >= 100 && r - 100 < recent.size() && onOpenRecent)
            onOpenRecent (juce::File (recent[r - 100]));
    });
}

void TransportBar::showRecordMenu()
{
    auto s = audio.getRecordSettings();

    juce::PopupMenu m;
    m.addSectionHeader (txt ("Al grabar encima de un clip"));
    m.addItem (1, txt ("Crear tomas (carpeta de tomas)"), true, s.mode == RecordMode::takes);
    m.addItem (2, txt ("Mezclar con lo que había"),       true, s.mode == RecordMode::merge);
    m.addItem (3, txt ("Sustituir lo que había"),         true, s.mode == RecordMode::replace);

    m.addSeparator();
    m.addItem (10, txt ("Cuenta atrás de un compás"), true, s.countIn);

    m.addSeparator();
    m.addSectionHeader (txt ("Cuantizar al grabar"));

    // Nombres musicales -> tipos de Tracktion (en fracciones de tiempo)
    const std::pair<const char*, const char*> quantise[] = {
        { "Sin cuantizar",          "(none)" },
        { "Negras (1/4)",           "1 beat" },
        { "Corcheas (1/8)",         "1/2 beat" },
        { "Tresillos de corchea",   "1/3 beat" },
        { "Semicorcheas (1/16)",    "1/4 beat" },
        { "Fusas (1/32)",           "1/8 beat" } };

    for (int i = 0; i < (int) std::size (quantise); ++i)
        m.addItem (20 + i, txt (quantise[i].first), true, s.quantise == quantise[i].second);

    // Pistas de audio: qué entrada se graba y si se escucha
    m.addSeparator();
    m.addSectionHeader (txt ("Entrada de audio (pistas de audio)"));
    auto inputs = audio.getAudioInputNames();
    const auto chosen = audio.getChosenAudioInput();

    if (inputs.isEmpty())
        m.addItem (99, txt ("No hay entradas: actívalas en Audio"), false);

    for (int i = 0; i < inputs.size(); ++i)
        m.addItem (100 + i, inputs[i], true, inputs[i] == chosen);

    m.addItem (11, txt ("Escuchar la entrada al grabar"), ! inputs.isEmpty(), s.monitorInput);

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (recordOptionsButton),
                     [this, quantise, inputs] (int r)
    {
        auto settings = audio.getRecordSettings();

        if (r == 1)        settings.mode = RecordMode::takes;
        else if (r == 2)   settings.mode = RecordMode::merge;
        else if (r == 3)   settings.mode = RecordMode::replace;
        else if (r == 10)  settings.countIn = ! settings.countIn;
        else if (r == 11)  settings.monitorInput = ! settings.monitorInput;
        else if (r >= 100 && r < 100 + inputs.size())  settings.audioInput = inputs[r - 100];
        else if (r >= 20 && r < 20 + (int) std::size (quantise))  settings.quantise = quantise[r - 20].second;
        else               return;

        audio.setRecordSettings (settings);
    });
}

void TransportBar::updateStates()
{
    auto& t = audio.getTransport();
    bool playing = t.isPlaying();
    bool recording = audio.isRecording();

    auto setOn = [] (juce::TextButton& b, bool on, juce::Colour c)
    {
        b.setColour (juce::TextButton::buttonColourId, on ? c : Colours::panelLight);
        b.setColour (juce::TextButton::textColourOffId, on ? Colours::background : Colours::text);
    };

    setOn (playButton, playing && ! recording, Colours::play);
    setOn (recordButton, recording, Colours::record);
    setOn (cycleButton, audio.isCycleOn(), Colours::accent);
    setOn (metronomeButton, audio.isMetronomeOn(), Colours::accent);
    setOn (automationButton, audio.isAutomationMode(), Colours::accentAlt);

    if (! recording)
        recordButton.setColour (juce::TextButton::textColourOffId, Colours::record);
}

void TransportBar::timerCallback()
{
    // Piloto MIDI: se enciende al llegar notas de un teclado
    {
        const bool active = audio.getMsSinceMidiActivity() < 200;
        const auto colour = active ? Colours::play : Colours::textDim.withAlpha (0.5f);

        if (midiLed.findColour (juce::Label::textColourId) != colour)
            midiLed.setColour (juce::Label::textColourId, colour);
    }

    auto& edit = audio.getEdit();
    auto pos = audio.getTransport().getPosition();
    auto bb = edit.tempoSequence.toBarsAndBeats (pos);

    // Formato Logic: compás . tiempo . semicorchea
    auto beats = bb.beats.inBeats();
    int beat = (int) beats + 1;
    int sixteenth = (int) ((beats - std::floor (beats)) * 4.0) + 1;

    positionLabel.setText (juce::String (bb.bars + 1) + " . " + juce::String (beat) + " . " + juce::String (sixteenth),
                           juce::dontSendNotification);

    projectLabel.setText (audio.getProjectName() + (audio.hasUnsavedChanges() ? " *" : ""), juce::dontSendNotification);

    if (! bpmSlider.isMouseButtonDown() && std::abs (bpmSlider.getValue() - audio.getBpm()) > 0.01)
        bpmSlider.setValue (audio.getBpm(), juce::dontSendNotification);

    if (! timeSigBox.isPopupActive() && timeSigBox.getText() != audio.getTimeSignature())
        timeSigBox.setText (audio.getTimeSignature(), juce::dontSendNotification);

    updateStates();
}

void TransportBar::paint (juce::Graphics& g)
{
    g.fillAll (Colours::panel);
    g.setColour (Colours::outline);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());

    g.setColour (Colours::accent);
    g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
    g.drawText ("Valley S.", 12, 0, 100, getHeight(), juce::Justification::centredLeft);
}

void TransportBar::resized()
{
    auto r = getLocalBounds().reduced (8, 10);
    r.removeFromLeft (100);   // logotipo
    fileButton.setBounds (r.removeFromLeft (96));

    audioButton.setBounds (r.removeFromRight (70));
    r.removeFromRight (4);
    midiLed.setBounds (r.removeFromRight (44));
    r.removeFromRight (4);
    projectLabel.setBounds (r.removeFromRight (juce::jmin (170, juce::jmax (0, r.getWidth() - 900))));

    // Centro: transporte + posición + grabación + tempo
    const int centreWidth = 42 * 4 + 10 + 140 + 10 + 104 + 8 + 60 + 10 + 36 + 104 + 6 + 66 + 8 + 96 + 6 + 124;
    auto c = r.withSizeKeepingCentre (juce::jmin (centreWidth, r.getWidth()), r.getHeight());

    toStartButton.setBounds (c.removeFromLeft (42));
    playButton.setBounds (c.removeFromLeft (42).reduced (2, 0));
    stopButton.setBounds (c.removeFromLeft (42));
    recordButton.setBounds (c.removeFromLeft (42).withTrimmedLeft (2));
    c.removeFromLeft (10);
    positionLabel.setBounds (c.removeFromLeft (140));
    c.removeFromLeft (10);
    recordOptionsButton.setBounds (c.removeFromLeft (104));
    c.removeFromLeft (8);
    cycleButton.setBounds (c.removeFromLeft (60));
    c.removeFromLeft (10);
    bpmLabel.setBounds (c.removeFromLeft (36));
    bpmSlider.setBounds (c.removeFromLeft (104));
    c.removeFromLeft (6);
    timeSigBox.setBounds (c.removeFromLeft (66));
    c.removeFromLeft (8);
    metronomeButton.setBounds (c.removeFromLeft (96));
    c.removeFromLeft (6);
    automationButton.setBounds (c.removeFromLeft (124));
}

}
