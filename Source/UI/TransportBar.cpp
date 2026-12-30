#include "UI/ShellColours.h"
#include "TransportBar.h"
#include "PluginWindow.h"
#include "ComputerKeyboard.h"

namespace valley
{
//==============================================================================
/** Pantalla LCD: posición (compás . tiempo . división . tick), tiempo, BPM y compás. */
struct TransportBar::Lcd  : public juce::Component,
                           public juce::SettableTooltipClient
{
    explicit Lcd (AudioEngine& a)  : audio (a)
    {
        setTooltip (txt ("Drag BPM vertically, Shift for fine control or double-click to type. Click the time signature to change it."));
        bpmEditor.setFont (juce::Font (Fonts::mono (15.0f)));
        bpmEditor.setJustification (juce::Justification::centredLeft);
        bpmEditor.setInputRestrictions (7, "0123456789.,");
        bpmEditor.onReturnKey = [this] { commitBpm(); };
        bpmEditor.onFocusLost = [this] { commitBpm(); };
        bpmEditor.onEscapeKey = [this] { bpmEditor.setVisible (false); };
        addChildComponent (bpmEditor);
    }

    struct Cell { juce::String value, label; int width; juce::Colour colour; float size; };

    std::array<Cell, 4> cells() const
    {
        auto& edit = audio.getEdit();
        const auto pos = audio.getTransport().getPosition();
        const auto bb = edit.tempoSequence.toBarsAndBeats (pos);
        const double beats = bb.beats.inBeats();
        const int beat = (int) beats + 1;
        const double sixteenths = (beats - std::floor (beats)) * 4.0;
        const int div = (int) sixteenths + 1;
        const int tick = (int) ((sixteenths - std::floor (sixteenths)) * 240.0) + 1;

        const double secs = pos.inSeconds();
        const int mins = (int) (secs / 60.0);
        const auto time = juce::String (mins).paddedLeft ('0', 2) + ":" + juce::String (secs - mins * 60.0, 3).paddedLeft ('0', 6);

        return { Cell { juce::String (bb.bars + 1) + " . " + juce::String (beat) + " . " + juce::String (div) + " . "
                          + juce::String (tick).paddedLeft ('0', 3), txt ("BAR · BEAT · DIV · TICK"), 176, ShellColours::accent, 19.0f },
                 Cell { time, txt ("TIME"), 112, ShellColours::text, 15.0f },
                 Cell { juce::String (audio.getCurrentBpm(), 3), "BPM", 86, ShellColours::text, 15.0f },
                 Cell { audio.getTimeSignature(), txt ("BAR"), 62, ShellColours::text, 15.0f } };
    }

    int getIdealWidth() const
    {
        int w = 0;

        for (auto& c : cells())
            w += c.width;

        return w;
    }

    juce::Rectangle<int> cellBounds (int index) const
    {
        int x = 0;
        auto cs = cells();

        for (int i = 0; i < index; ++i)
            x += cs[(size_t) i].width;

        return { x, 0, cs[(size_t) index].width, getHeight() };
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (ShellColours::panelLight);
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (ShellColours::outline);
        g.drawRoundedRectangle (r, 5.0f, 1.0f);

        auto cs = cells();

        for (int i = 0; i < (int) cs.size(); ++i)
        {
            auto b = cellBounds (i).reduced (12, 0);
            auto& c = cs[(size_t) i];

            if (i > 0)
            {
                g.setColour (ShellColours::line);
                g.fillRect (cellBounds (i).getX(), 1, 1, getHeight() - 2);
            }

            if (i == 2 && bpmEditor.isVisible())
                continue;

            g.setColour (c.colour);
            g.setFont (juce::Font (Fonts::mono (c.size)));
            g.drawText (c.value, b.withTrimmedBottom (12), juce::Justification::bottomLeft, false);
            g.setColour (ShellColours::textFaint);
            g.setFont (juce::Font (Fonts::ui (8.5f)));
            g.drawText (c.label, b.removeFromBottom (13).translated (0, -1), juce::Justification::centredLeft, false);
        }
    }

    void resized() override
    {
        bpmEditor.setBounds (cellBounds (2).reduced (6, 6));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragStartBpm = audio.getCurrentBpm();

        if (cellBounds (2).contains (e.getPosition()))
            audio.getEdit().getUndoManager().beginNewTransaction (txt ("Change Tempo"));

        if (cellBounds (3).contains (e.getPosition()))
        {
            juce::PopupMenu m;
            const char* sigs[] = { "2/4", "3/4", "4/4", "5/4", "6/8", "7/8", "9/8", "12/8" };

            for (int i = 0; i < (int) std::size (sigs); ++i)
                m.addItem (i + 1, sigs[i], true, audio.getTimeSignature() == sigs[i]);

            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this, sigs] (int r)
            {
                if (r > 0)
                    audio.setTimeSignature (sigs[r - 1]);
            });
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! cellBounds (2).contains (e.getMouseDownPosition()))
            return;

        const double step = e.mods.isShiftDown() ? 0.02 : 0.25;
        audio.setBpm (juce::jlimit (20.0, 300.0, std::round ((dragStartBpm - e.getDistanceFromDragStartY() * step) * 100.0) / 100.0));
        repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (cellBounds (2).contains (e.getPosition()))
        {
            bpmEditor.setText (juce::String (audio.getCurrentBpm(), 2), false);
            bpmEditor.setVisible (true);
            bpmEditor.grabKeyboardFocus();
            bpmEditor.selectAll();
            repaint();
        }
    }

    void commitBpm()
    {
        if (! bpmEditor.isVisible())
            return;

        const double v = bpmEditor.getText().replaceCharacter (',', '.').getDoubleValue();
        bpmEditor.setVisible (false);

        if (v >= 20.0 && v <= 300.0)
        {
            audio.getEdit().getUndoManager().beginNewTransaction (txt ("Change Tempo"));
            audio.setBpm (v);
        }

        repaint();
    }

    void tick()
    {
        juce::String sig;

        for (auto& c : cells())
            sig << c.value << "|";

        if (sig != lastSignature)
        {
            lastSignature = sig;
            repaint();
        }
    }

    AudioEngine& audio;
    juce::TextEditor bpmEditor;
    juce::String lastSignature;
    double dragStartBpm = 120.0;
};

//==============================================================================
/** Vúmetro del máster (horizontal, estéreo) con escala en dB. */
struct TransportBar::MasterMeter  : public juce::Component
{
    // El motor engancha el cliente al medidor que haya en cada momento (exportar o rebotar lo rehace)
    explicit MasterMeter (AudioEngine& a)  : audio (a)  { audio.addMasterLevelClient (client); }
    ~MasterMeter() override                             { audio.removeMasterLevelClient (client); }

    void tick()
    {
        for (int c = 0; c < 2; ++c)
        {
            const float db = client.getAndClearAudioLevel (c).dB;
            level[c] = juce::jmax (db, level[c] - 1.2f);
        }

        repaint();
    }

    static float prop (float db)   { return std::pow (juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f), 1.6f); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        auto bars = r.removeFromTop (11.0f);

        for (int c = 0; c < 2; ++c)
        {
            auto b = bars.removeFromTop (4.0f);
            bars.removeFromTop (3.0f);
            g.setColour (ShellColours::outline);
            g.fillRoundedRectangle (b, 2.0f);
            auto lit = b.withWidth (b.getWidth() * prop (level[c]));
            juce::ColourGradient grad (juce::Colour (0xff73ae79), b.getX(), 0, ShellColours::record, b.getRight(), 0, false);
            grad.addColour (prop (-12.0f), juce::Colour (0xff99c58d));
            grad.addColour (prop (-3.0f), Colours::solo);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (lit, 2.0f);
        }

        g.setColour (ShellColours::textFaint);
        g.setFont (juce::Font (Fonts::mono (8.5f)));

        for (auto [db, text] : { std::pair<float, const char*> { -48.0f, "-48" }, { -12.0f, "-12" }, { -6.0f, "-6" }, { 0.0f, "0" } })
        {
            const float x = r.getX() + r.getWidth() * prop (db);
            g.drawText (text, juce::Rectangle<float> (x - 14.0f, r.getY() + 1.0f, 28.0f, 10.0f),
                        db < -40.0f ? juce::Justification::centredLeft : juce::Justification::centred, false);
        }
    }

    AudioEngine& audio;
    te::LevelMeasurer::Client client;
    float level[2] { -100.0f, -100.0f };
};

//==============================================================================
TransportBar::TransportBar (AudioEngine& a)  : audio (a)
{
    lcd = std::make_unique<Lcd> (a);
    meter = std::make_unique<MasterMeter> (a);
    addAndMakeVisible (*lcd);
    addAndMakeVisible (*meter);

    for (auto* b : { &inspectorButton, &browserButton, &editorButton, &toStartButton, &rewindButton, &forwardButton, &stopButton,
                     &playButton, &recordButton, &recordOptions, &cycleButton, &metronomeButton, &automationButton, &mixerButton, &keyboardButton, &midiLed })
        addAndMakeVisible (b);

    for (auto* b : { &inspectorButton, &browserButton, &editorButton, &cycleButton,
                     &metronomeButton, &mixerButton, &keyboardButton })
        b->setOnColour (ShellColours::accent);

    for (auto* b : { &countInButton, &audioButton })
    {
        b->setWantsKeyboardFocus (false);
        b->setMouseClickGrabsKeyboardFocus (false);
        addAndMakeVisible (b);
    }

    countInButton.setTooltip (txt ("One-bar count-in before recording"));
    countInButton.setColour (juce::TextButton::buttonOnColourId, ShellColours::accent);
    audioButton.setTooltip (txt ("Audio Settings"));

    for (auto* b : { &inspectorButton, &browserButton, &editorButton })
        b->setSubtle (true);

    inspectorButton.onClick = [this] { if (onToggleInspector) onToggleInspector(); };
    browserButton.onClick   = [this] { if (onToggleBrowser) onToggleBrowser(); };
    editorButton.onClick    = [this] { if (onToggleEditor) onToggleEditor(); };
    audioButton.onClick     = [this] { if (onAudioSettings) onAudioSettings(); };
    mixerButton.onClick     = [this] { if (onShowMixer) onShowMixer(); };
    keyboardButton.onClick  = [this] { if (onToggleComputerKeyboard) onToggleComputerKeyboard(); };
    midiLed.onClick         = [this] { if (onAudioSettings) onAudioSettings(); };

    toStartButton.onClick = [this] { audio.getTransport().setPosition (te::TimePosition()); };
    rewindButton.onClick  = [this] { moveBars (-1); };
    forwardButton.onClick = [this] { moveBars (+1); };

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

    recordButton.onClick    = [this] { audio.toggleRecord(); };
    recordOptions.onClick   = [this]
    {
        getRecordMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (recordOptions),
                                       [this] (int r) { handleRecordMenu (r); });
    };
    cycleButton.onClick     = [this] { audio.setCycleOn (! audio.isCycleOn()); };
    metronomeButton.onClick = [this]
    {
        // Clic derecho: volumen y opciones del metrónomo
        if (juce::ModifierKeys::getCurrentModifiers().isPopupMenu())
        {
            getMetronomeMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (metronomeButton),
                                              [this] (int r) { handleRecordMenu (r); });
            return;
        }

        audio.setMetronomeOn (! audio.isMetronomeOn());
    };
    metronomeButton.setTooltip (txt ("Metronome (K). Right-click for volume and settings."));
    automationButton.onClick = [this] { audio.setAutomationMode (! audio.isAutomationMode()); };
    countInButton.onClick   = [this]
    {
        auto s = audio.getRecordSettings();
        s.countIn = ! s.countIn;
        audio.setRecordSettings (s);
    };

    refreshFromProject();
    startTimerHz (30);
}

TransportBar::~TransportBar()
{
    stopTimer();
}

void TransportBar::refreshFromProject()
{
    // El medidor del máster lo vuelve a enganchar el motor (AudioEngine::addMasterLevelClient)
    timerCallback();
}

void TransportBar::setPanelStates (bool inspector, bool browser, bool editor)
{
    inspectorButton.setToggleState (inspector, juce::dontSendNotification);
    browserButton.setToggleState (browser, juce::dontSendNotification);
    editorButton.setToggleState (editor, juce::dontSendNotification);
}

void TransportBar::moveBars (int bars)
{
    auto& t = audio.getTransport();
    auto& ts = audio.getEdit().tempoSequence;
    auto bb = ts.toBarsAndBeats (t.getPosition());
    const int target = juce::jmax (0, bb.bars + (bars < 0 && bb.beats.inBeats() > 0.05 ? 0 : bars));
    t.setPosition (ts.toTime (te::tempo::BarsAndBeats { target, {} }));
}

juce::PopupMenu TransportBar::getRecordMenu()
{
    auto s = audio.getRecordSettings();

    juce::PopupMenu m;
    m.addSectionHeader (txt ("When recording over a clip"));
    m.addItem (1, txt ("Create Takes (Take Folder)"), true, s.mode == RecordMode::takes);
    m.addItem (2, txt ("Overdub"),       true, s.mode == RecordMode::merge);
    m.addItem (3, txt ("Overwrite"),         true, s.mode == RecordMode::replace);

    m.addSeparator();
    m.addItem (10, txt ("One-Bar Count-In"), true, s.countIn);

    m.addSeparator();
    m.addSectionHeader (txt ("Record Quantization"));

    static const std::pair<const char*, const char*> quantise[] = {
        { "Quantize Off",          "(none)" },
        { "Quarter Notes (1/4)",           "1 beat" },
        { "Eighth Notes (1/8)",         "1/2 beat" },
        { "8th Triplets",   "1/3 beat" },
        { "16th Notes (1/16)",    "1/4 beat" },
        { "32nd Notes (1/32)",           "1/8 beat" } };

    for (int i = 0; i < (int) std::size (quantise); ++i)
        m.addItem (20 + i, txt (quantise[i].first), true, s.quantise == quantise[i].second);

    m.addSeparator();
    m.addSectionHeader (txt ("Audio Input (Audio Tracks)"));
    auto inputs = audio.getAudioInputNames();
    const auto chosen = audio.getChosenAudioInput();

    if (inputs.isEmpty())
        m.addItem (99, txt ("No inputs. Enable them in Audio Settings."), false);

    for (int i = 0; i < inputs.size(); ++i)
        m.addItem (100 + i, inputs[i], true, inputs[i] == chosen);

    m.addItem (11, txt ("Monitor Input While Recording"), ! inputs.isEmpty(), s.monitorInput);

    m.addSeparator();
    m.addSubMenu (txt ("Metronome"), getMetronomeMenu());
    return m;
}

juce::PopupMenu TransportBar::getMetronomeMenu()
{
    auto& edit = audio.getEdit();
    juce::PopupMenu m;
    m.addSectionHeader (txt ("Metronome Volume"));
    const float gain = edit.getClickTrackVolume();

    for (int i = 0; i < 5; ++i)
    {
        const float v = 0.2f + 0.2f * (float) i;
        m.addItem (300 + i, juce::String (juce::roundToInt (v * 100.0f)) + " %", true, std::abs (gain - v) < 0.1f);
    }

    m.addSeparator();
    m.addItem (310, txt ("Accent the first beat of each bar"), true, edit.clickTrackEmphasiseBars.get());
    m.addItem (311, txt ("While Recording"), true, edit.clickTrackRecordingOnly.get());
    return m;
}

void TransportBar::handleRecordMenu (int r)
{
    static const char* quantiseIds[] = { "(none)", "1 beat", "1/2 beat", "1/3 beat", "1/4 beat", "1/8 beat" };
    auto settings = audio.getRecordSettings();
    auto inputs = audio.getAudioInputNames();

    auto& edit = audio.getEdit();

    if (r >= 300 && r <= 304)  { edit.clickTrackGain = 0.2f + 0.2f * (float) (r - 300); return; }
    if (r == 310)              { edit.clickTrackEmphasiseBars = ! edit.clickTrackEmphasiseBars.get(); return; }
    if (r == 311)              { edit.clickTrackRecordingOnly = ! edit.clickTrackRecordingOnly.get(); return; }

    if (r == 1)        settings.mode = RecordMode::takes;
    else if (r == 2)   settings.mode = RecordMode::merge;
    else if (r == 3)   settings.mode = RecordMode::replace;
    else if (r == 10)  settings.countIn = ! settings.countIn;
    else if (r == 11)  settings.monitorInput = ! settings.monitorInput;
    else if (r >= 100 && r < 100 + inputs.size())  settings.audioInput = inputs[r - 100];
    else if (r >= 20 && r < 20 + (int) std::size (quantiseIds))  settings.quantise = quantiseIds[r - 20];
    else               return;

    audio.setRecordSettings (settings);
}

void TransportBar::updateStates()
{
    auto& t = audio.getTransport();
    const bool recording = audio.isRecording();

    playButton.setToggleState (t.isPlaying() && ! recording, juce::dontSendNotification);
    recordButton.setToggleState (recording, juce::dontSendNotification);
    cycleButton.setToggleState (audio.isCycleOn(), juce::dontSendNotification);
    metronomeButton.setToggleState (audio.isMetronomeOn(), juce::dontSendNotification);
    automationButton.setToggleState (audio.isAutomationMode(), juce::dontSendNotification);
    countInButton.setToggleState (audio.getRecordSettings().countIn, juce::dontSendNotification);
    keyboardButton.setToggleState (ComputerKeyboard::get().on, juce::dontSendNotification);
    midiLed.setToggleState (audio.getMsSinceMidiActivity() < 200, juce::dontSendNotification);

    juce::String rate = "Audio";

    if (auto* dev = audio.getDeviceManager().getCurrentAudioDevice())
        rate = juce::String (dev->getCurrentSampleRate() / 1000.0, 1).replace (".0", "") + " kHz";

    if (audioButton.getButtonText() != rate)
        audioButton.setButtonText (rate);
}

void TransportBar::timerCallback()
{
    updateStates();

    if (lcd != nullptr)    lcd->tick();
    if (meter != nullptr)  meter->tick();
}

void TransportBar::paint (juce::Graphics& g)
{
    g.fillAll (ShellColours::panel);
    g.setColour (ShellColours::line);
    g.fillRect (0, getHeight() - 1, getWidth(), 1);

    // Separadores entre grupos
    g.fillRect (separatorX, 12, 1, getHeight() - 24);
}

void TransportBar::resized()
{
    auto r = getLocalBounds().reduced (12, 0);
    const int bh = 26, y = (getHeight() - bh) / 2;
    auto place = [&] (juce::Component& c, int w) { c.setBounds (r.removeFromLeft (w).withY (y).withHeight (bh)); r.removeFromLeft (4); };
    auto placeR = [&] (juce::Component& c, int w) { c.setBounds (r.removeFromRight (w).withY (y).withHeight (bh)); r.removeFromRight (4); };

    // Izquierda: paneles
    place (inspectorButton, 28);
    place (browserButton, 28);
    place (editorButton, 28);
    r.removeFromLeft (8);
    separatorX = r.getX();
    r.removeFromLeft (10);
    place (automationButton, 28);

    // Derecha: audio, mezclador, MIDI, vúmetro
    placeR (audioButton, 64);
    placeR (mixerButton, 28);
    placeR (midiLed, 28);
    placeR (keyboardButton, 28);
    r.removeFromRight (8);
    meter->setBounds (r.removeFromRight (124).withY (getHeight() / 2 - 11).withHeight (24));
    r.removeFromRight (12);

    // Centro: transporte + LCD + metrónomo
    const int lcdW = lcd->getIdealWidth();
    const int centreW = 6 * 32 + 34 + 18 + 12 + lcdW + 12 + 28 + 4 + 64;
    auto c = r.withSizeKeepingCentre (juce::jmin (centreW, r.getWidth()), r.getHeight());
    auto placeC = [&] (juce::Component& comp, int w, int gap = 4) { comp.setBounds (c.removeFromLeft (w).withY (y).withHeight (bh)); c.removeFromLeft (gap); };

    placeC (toStartButton, 28);
    placeC (rewindButton, 28);
    placeC (forwardButton, 28);
    placeC (stopButton, 28);
    placeC (playButton, 34);
    placeC (recordButton, 28, 0);
    placeC (recordOptions, 16);
    placeC (cycleButton, 28, 12);
    lcd->setBounds (c.removeFromLeft (lcdW).withY (getHeight() / 2 - 19).withHeight (38));
    c.removeFromLeft (12);
    placeC (metronomeButton, 28);
    placeC (countInButton, 64);
}
}
