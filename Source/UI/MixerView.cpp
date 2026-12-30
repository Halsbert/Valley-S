#include "UI/ShellColours.h"
#include "MixerView.h"

namespace valley
{
namespace
{

    constexpr float meterMinDb = -60.0f, meterMaxDb = 6.0f;

    /** Posición vertical (0 abajo, 1 arriba) de un nivel en dB, más fina cerca de 0 dB. */
    float dbToProportion (float db)
    {
        db = juce::jlimit (meterMinDb, meterMaxDb, db);
        const float lin = (db - meterMinDb) / (meterMaxDb - meterMinDb);
        return std::pow (lin, 2.0f);
    }

    //==============================================================================
    /** Vúmetro estéreo con indicador de pico (se queda 1,5 s) y aviso de saturación. */
    struct Meter  : public juce::Component
    {
        void setLevels (float l, float r)
        {
            const auto now = juce::Time::getMillisecondCounter();
            float in[2] = { l, r };

            for (int c = 0; c < 2; ++c)
            {
                level[c] = juce::jmax (in[c], level[c] - 1.5f);

                if (in[c] >= peak[c] || now - peakTime[c] > 1500)
                {
                    peak[c] = in[c];
                    peakTime[c] = now;
                }

                if (in[c] > 0.0f)
                    clipped = true;
            }

            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            auto clipBox = r.removeFromTop (6.0f);
            g.setColour (clipped ? ShellColours::record : ShellColours::background);
            g.fillRoundedRectangle (clipBox.reduced (1.0f, 0.0f), 1.5f);
            r.removeFromTop (2.0f);

            const float w = (r.getWidth() - 2.0f) / 2.0f;

            for (int c = 0; c < 2; ++c)
            {
                auto bar = juce::Rectangle<float> (r.getX() + c * (w + 2.0f), r.getY(), w, r.getHeight());
                g.setColour (ShellColours::background);
                g.fillRect (bar);

                const float h = bar.getHeight() * dbToProportion (level[c]);
                juce::ColourGradient grad (ShellColours::play, bar.getX(), bar.getBottom(), ShellColours::record, bar.getX(), bar.getY(), false);
                grad.addColour (dbToProportion (-12.0f), ShellColours::play);
                grad.addColour (dbToProportion (-3.0f), ShellColours::accent);
                g.setGradientFill (grad);
                g.fillRect (bar.withTop (bar.getBottom() - h));

                const float py = bar.getBottom() - bar.getHeight() * dbToProportion (peak[c]);
                g.setColour (peak[c] > 0.0f ? ShellColours::record : ShellColours::text);
                g.drawHorizontalLine ((int) py, bar.getX(), bar.getRight());
            }

            // Marca de 0 dB
            g.setColour (ShellColours::textDim.withAlpha (0.6f));
            const float zy = r.getBottom() - r.getHeight() * dbToProportion (0.0f);
            g.drawHorizontalLine ((int) zy, r.getX(), r.getRight());
        }

        void mouseDown (const juce::MouseEvent&) override   { clipped = false; peak[0] = peak[1] = -100.0f; repaint(); }

        float level[2] { -100.0f, -100.0f }, peak[2] { -100.0f, -100.0f };
        juce::uint32 peakTime[2] {};
        bool clipped = false;
    };
}

//==============================================================================
namespace
{
    /** Menú de buses (los que se usan y uno nuevo). Devuelve el bus o -1. */
    void showBusMenu (AudioEngine& audio, juce::Component& target, te::AudioTrack* exclude, std::function<void (int)> done)
    {
        juce::PopupMenu m;

        for (int b = 0; b < AudioEngine::maxBuses; ++b)
        {
            bool used = audio.getAuxTrack (b) != nullptr;

            for (auto* t : audio.getTracks())
                for (auto* s : AudioEngine::getSends (*t))
                    used = used || s->getBusNumber() == b;

            if (used && audio.getAuxTrack (b) != exclude)
                m.addItem (b + 1, audio.getBusName (b));
        }

        m.addItem (1000, txt ("New Bus"));
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target), [&audio, done] (int r)
        {
            if (r == 1000)   done (audio.getFreeBus());
            else if (r > 0)  done (r - 1);
        });
    }

    /** Un envío: nombre del bus y su nivel. Arrastrar: nivel; clic: menú; doble clic: 0 dB. */
    struct SendSlot  : public juce::Component,
                       public juce::SettableTooltipClient
    {
        SendSlot (AudioEngine& a, te::AudioTrack& t, te::AuxSendPlugin* s)  : audio (a), track (t), keepTrack (&t), send (s), keepAlive (s)
        {
            setTooltip (s != nullptr ? txt ("Send level. Drag to adjust, click for options or double-click for unity.")
                                     : txt ("Add a send to an aux bus"));
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.0f, 1.0f);
            g.setColour (ShellColours::background);
            g.fillRoundedRectangle (r, 3.0f);

            if (send == nullptr)
            {
                g.setColour (ShellColours::textDim);
                g.setFont (juce::FontOptions (10.5f));
                g.drawText (txt ("+ Send"), r, juce::Justification::centred);
                return;
            }

            const float db = send->getGainDb();
            const float prop = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f);
            const bool pre = AudioEngine::isSendPreFader (*send);
            g.setColour ((pre ? ShellColours::accent : ShellColours::accentAlt).withAlpha (0.45f));
            g.fillRoundedRectangle (r.withWidth (r.getWidth() * prop), 3.0f);
            g.setColour (ShellColours::text);
            g.setFont (juce::FontOptions (10.5f));
            g.drawText ((pre ? "pre " : "") + audio.getBusName (send->getBusNumber()), r.reduced (3.0f, 0.0f), juce::Justification::centredLeft, true);
            g.drawText (db <= -59.9f ? juce::String ("-inf") : juce::String (db, 1), r.reduced (3.0f, 0.0f), juce::Justification::centredRight, false);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            startDb = send != nullptr ? send->getGainDb() : 0.0f;
            dragged = false;

            if (send != nullptr && ! e.mods.isPopupMenu())
            {
                send->edit.getUndoManager().beginNewTransaction (txt ("Send Level"));
                audio.beginParameterGesture (*send->gain);
            }
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (send == nullptr || e.mods.isPopupMenu() || e.getDistanceFromDragStart() < 3)
                return;

            dragged = true;
            send->setGainDb (juce::jlimit (-60.0f, 6.0f, startDb + e.getDistanceFromDragStartX() * 0.25f));
            repaint();
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (send != nullptr && ! e.mods.isPopupMenu())
                audio.endParameterGesture (*send->gain);

            if (dragged)
                return;

            if (send == nullptr)
            {
                showBusMenu (audio, *this, &track, [this] (int bus)
                {
                    track.edit.getUndoManager().beginNewTransaction (txt ("Add Send"));
                    audio.addSend (track, bus);
                });
                return;
            }

            juce::PopupMenu m, buses;

            for (int b = 0; b < AudioEngine::maxBuses; ++b)
                if (audio.getAuxTrack (b) != nullptr && audio.getAuxTrack (b) != &track)
                    buses.addItem (100 + b, audio.getBusName (b), true, b == send->getBusNumber());

            m.addSubMenu (txt ("Bus"), buses);
            m.addItem (1, txt ("Pre-Fader"), true, AudioEngine::isSendPreFader (*send));
            m.addItem (2, txt ("Unity Gain"));
            m.addSeparator();
            m.addItem (3, txt ("Remove Send"));
            te::Plugin::Ptr keep (send);

            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (*this), [this, keep] (int r)
            {
                auto* s = dynamic_cast<te::AuxSendPlugin*> (keep.get());
                auto& um = keep->edit.getUndoManager();

                if (r >= 100)    { um.beginNewTransaction (txt ("Send Bus")); audio.setSendBus (*s, r - 100); }
                if (r == 1)      { um.beginNewTransaction (txt ("Pre/Post-Fader Send")); audio.setSendPreFader (*s, ! AudioEngine::isSendPreFader (*s)); }
                if (r == 2)      { um.beginNewTransaction (txt ("Send Level")); s->setGainDb (0.0f); }
                if (r == 3)      { um.beginNewTransaction (txt ("Remove Send")); audio.removeSend (*s); }
            });
        }

        void mouseDoubleClick (const juce::MouseEvent&) override
        {
            if (send != nullptr)
            {
                send->edit.getUndoManager().beginNewTransaction (txt ("Send Level"));
                send->setGainDb (0.0f);
                repaint();
            }
        }

        AudioEngine& audio;
        te::AudioTrack& track;
        te::Track::Ptr keepTrack;
        te::AuxSendPlugin* send;
        te::Plugin::Ptr keepAlive;   // por si se quita antes de que se rehaga el mezclador
        float startDb = 0.0f;
        bool dragged = false;
    };
}

//==============================================================================
struct MixerView::Strip  : public juce::Component
{
    Strip (MixerView& o, te::AudioTrack* t, int index)  : owner (o), audio (o.audio), track (t), keepTrack (t)
    {
        colour = track != nullptr ? AudioEngine::getTrackColour (*track, index) : ShellColours::accent;

        name.setText (track != nullptr ? track->getName() : txt ("Master"), juce::dontSendNotification);
        name.setFont (juce::Font (Fonts::ui (11.5f, true)));
        name.setJustificationType (juce::Justification::centred);
        name.setMinimumHorizontalScale (0.6f);
        name.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (name);

        effectsButton.setWantsKeyboardFocus (false);
        effectsButton.setTooltip (track != nullptr ? txt ("Track effects. Click to view or add effects.")
                                                   : txt ("Master effects. Click to view or add effects."));
        effectsButton.onClick = [this] { if (owner.onShowDevices) owner.onShowDevices (track); };
        addAndMakeVisible (effectsButton);

        pan.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        pan.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        pan.setRange (-1.0, 1.0);
        pan.setDoubleClickReturnValue (true, 0.0);
        pan.setTooltip (txt ("Pan (Double-click to Center)"));
        pan.setWantsKeyboardFocus (false);
        addAndMakeVisible (pan);

        fader.setSliderStyle (juce::Slider::LinearVertical);
        fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        fader.setRange (-60.0, 6.0, 0.1);
        fader.setSkewFactorFromMidPoint (-12.0);
        fader.setDoubleClickReturnValue (true, 0.0);
        fader.setTooltip (txt ("Volume (Double-click for Unity)"));
        fader.setWantsKeyboardFocus (false);
        addAndMakeVisible (fader);

        dbLabel.setJustificationType (juce::Justification::centred);
        dbLabel.setFont (juce::Font (Fonts::mono (10.5f)));
        dbLabel.setColour (juce::Label::textColourId, ShellColours::textDim);
        addAndMakeVisible (dbLabel);

        addAndMakeVisible (meter);

        if (auto* vp = getVolume())
        {
            fader.onDragStart = [this] { auto* p = getVolume(); p->edit.getUndoManager().beginNewTransaction (txt ("Volume")); audio.beginParameterGesture (*p->volParam); };
            fader.onDragEnd   = [this] { audio.endParameterGesture (*getVolume()->volParam); };
            fader.onValueChange = [this]
            {
                if (track != nullptr)
                    audio.setTrackVolumeDb (*track, (float) fader.getValue());   // y las de su grupo de mezcla
                else
                    getVolume()->volParam->setParameter (te::decibelsToVolumeFaderPosition ((float) fader.getValue()), juce::sendNotification);

                updateDbLabel();
            };

            pan.onDragStart = [this] { auto* p = getVolume(); p->edit.getUndoManager().beginNewTransaction (txt ("Pan")); audio.beginParameterGesture (*p->panParam); };
            pan.onDragEnd   = [this] { audio.endParameterGesture (*getVolume()->panParam); };
            pan.onValueChange = [this] { getVolume()->panParam->setParameter ((float) pan.getValue(), juce::sendNotification); };
            juce::ignoreUnused (vp);
        }

        auto resetMenu = [this] (ValleySlider& s, double def, const juce::String& text)
        {
            s.onRightClick = [this, &s, def, text] (const juce::MouseEvent&)
            {
                juce::PopupMenu m;
                m.addItem (1, text);
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (s), [&s, def] (int r)
                {
                    if (r == 1)
                        s.setValue (def, juce::sendNotificationSync);
                });
            };
        };

        resetMenu (fader, 0.0, txt ("Reset to 0 dB"));
        resetMenu (pan, 0.0, txt ("Center"));

        if (track != nullptr)
        {
            for (auto* b : { &mute, &solo })
            {
                b->setClickingTogglesState (true);
                b->setWantsKeyboardFocus (false);
                addAndMakeVisible (b);
            }

            mute.setColour (juce::TextButton::buttonOnColourId, ShellColours::accentAlt);
            solo.setColour (juce::TextButton::buttonOnColourId, ShellColours::accent);
            mute.setTooltip (txt ("Mute Track"));
            solo.setTooltip (txt ("Solo"));
            mute.onClick = [this] { audio.setTrackMute (*track, mute.getToggleState()); };
            solo.onClick = [this] { audio.setTrackSolo (*track, solo.getToggleState()); };

            // Entrada (pistas de audio) y salida
            for (auto* b : { &inButton, &outButton })
            {
                b->setWantsKeyboardFocus (false);
                addAndMakeVisible (b);
            }

            inButton.setVisible (AudioEngine::getTrackKind (*track) == AudioEngine::TrackKind::audio);
            inButton.setTooltip (txt ("Record from the audio device, a bus or another track"));
            outButton.setTooltip (txt ("Output to master or aux bus"));
            inButton.onClick = [this] { showInputMenu(); };
            outButton.onClick = [this]
            {
                juce::PopupMenu m;
                m.addItem (1, txt ("Master"), true, AudioEngine::getTrackDestination (*track) == nullptr);
                m.addItem (2, txt ("Bus…"));
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (outButton), [this] (int r)
                {
                    if (r == 1)
                    {
                        track->edit.getUndoManager().beginNewTransaction (txt ("Track Output"));
                        audio.removeFromStack (*track);
                        audio.setTrackOutputToBus (*track, -1);
                    }

                    if (r == 2)
                        showBusMenu (audio, outButton, track, [this] (int bus)
                        {
                            track->edit.getUndoManager().beginNewTransaction (txt ("Track Output"));
                            audio.setTrackOutputToBus (*track, bus);
                        });
                });
            };

            // Envíos (hasta 4 a la vista)
            for (auto* s : AudioEngine::getSends (*track))
                if (sends.size() < 4)
                    addAndMakeVisible (sends.add (new SendSlot (audio, *track, s)));

            if (sends.size() < 4)
                addAndMakeVisible (sends.add (new SendSlot (audio, *track, nullptr)));

            if (auto* lm = track->getLevelMeterPlugin())
            {
                meterPlugin = lm;   // lo mantiene vivo mientras esté enganchado (aunque se borre la pista)
                measurer = &lm->measurer;
                measurer->addClient (client);
            }
        }

        sync();
    }

    ~Strip() override
    {
        if (track == nullptr)
            audio.removeMasterLevelClient (client);
        else if (measurer != nullptr)
            measurer->removeClient (client);
    }

    void showInputMenu()
    {
        juce::PopupMenu m;
        auto* src = audio.getTrackInputSource (*track);
        m.addItem (1, txt ("Audio Device"), true, src == nullptr);
        auto tracks = audio.getTracks();

        for (int i = 0; i < tracks.size(); ++i)
            if (tracks[i] != track)
                m.addItem (100 + i, AudioEngine::getTrackKind (*tracks[i]) == AudioEngine::TrackKind::aux
                                      ? audio.getBusName (AudioEngine::getAuxBus (*tracks[i])) + " (" + tracks[i]->getName() + ")"
                                      : txt ("Output of “") + tracks[i]->getName() + txt ("»"),
                           true, src == tracks[i]);

        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (inButton), [this, tracks] (int r)
        {
            if (r == 1)
                audio.setTrackInputSource (*track, nullptr);
            else if (r >= 100 && juce::isPositiveAndBelow (r - 100, tracks.size()))
                audio.setTrackInputSource (*track, tracks[r - 100]);
        });
    }

    te::VolumeAndPanPlugin* getVolume()
    {
        return track != nullptr ? track->getVolumePlugin() : audio.getMasterVolume();
    }

    void updateDbLabel()
    {
        const auto v = fader.getValue();
        dbLabel.setText (v <= -59.9 ? juce::String ("-inf") : juce::String (v, 1) + " dB", juce::dontSendNotification);
    }

    /** Valores que pueden cambiar desde otro sitio (cabecera de pista, automatización). */
    void sync()
    {
        if (auto* vp = getVolume())
        {
            const auto db = (double) vp->getVolumeDb();

            if (! fader.isMouseButtonDown() && std::abs (db - fader.getValue()) > 0.05)
                fader.setValue (db, juce::dontSendNotification);

            const auto p = (double) vp->getPan();

            if (! pan.isMouseButtonDown() && std::abs (p - pan.getValue()) > 1.0e-3)
                pan.setValue (p, juce::dontSendNotification);
        }

        updateDbLabel();

        if (track != nullptr)
        {
            mute.setToggleState (track->isMuted (false), juce::dontSendNotification);
            solo.setToggleState (track->isSolo (false), juce::dontSendNotification);

            if (name.getText() != track->getName())
                name.setText (track->getName(), juce::dontSendNotification);

            auto* src = audio.getTrackInputSource (*track);
            auto inText = src == nullptr ? txt ("In: Device")
                        : AudioEngine::getTrackKind (*src) == AudioEngine::TrackKind::aux ? "In: " + audio.getBusName (AudioEngine::getAuxBus (*src))
                                                                                       : "In: " + src->getName();
            auto* dest = AudioEngine::getTrackDestination (*track);
            auto outText = dest == nullptr ? txt ("Out: Master")
                         : AudioEngine::getTrackKind (*dest) == AudioEngine::TrackKind::aux ? "Out: " + audio.getBusName (AudioEngine::getAuxBus (*dest))
                                                                                         : "Out: " + dest->getName();

            if (inButton.getButtonText() != inText)    inButton.setButtonText (inText);
            if (outButton.getButtonText() != outText)  outButton.setButtonText (outText);

            for (auto* sl : sends)
                sl->repaint();
        }

        // Efectos de la columna: el primero y cuántos más hay
        auto& list = track != nullptr ? track->pluginList : audio.getMasterPlugins();
        auto fx = AudioEngine::getEffects (list);
        juce::String text = fx.isEmpty() ? txt ("+ Effects") : fx.getFirst()->getName();

        if (fx.size() > 1)
            text << " +" << (fx.size() - 1);

        if (effectsButton.getButtonText() != text)
            effectsButton.setButtonText (text);
    }

    void updateMeter()
    {
        if (track == nullptr && ! masterClientAdded)
        {
            // Máster: el motor engancha el cliente al medidor que haya en cada momento
            audio.addMasterLevelClient (client);
            masterClientAdded = true;
        }

        if (track != nullptr && measurer == nullptr)
            return;

        const float l = client.getAndClearAudioLevel (0).dB;
        const float r = client.getNumChannelsUsed() > 1 ? client.getAndClearAudioLevel (1).dB : l;
        meter.setLevels (l, r);
    }

    void paint (juce::Graphics& g) override
    {
        // Tira plana: fondo S1 (S3 si está seleccionada), línea de 1 px y franja del color de la pista
        auto r = getLocalBounds().toFloat();
        const bool selected = track != nullptr ? audio.isSelected (*track) : audio.isMasterSelected();
        g.setColour (selected ? ShellColours::panelHi : ShellColours::panel);
        g.fillRect (r);
        g.setColour (ShellColours::line);
        g.fillRect (r.getRight() - 1.0f, 0.0f, 1.0f, r.getHeight());
        g.setColour (colour);
        g.fillRect (r.withHeight (2.0f));

        if (selected)
        {
            g.setColour (ShellColours::accent.withAlpha (0.7f));
            g.fillRect (r.withTrimmedTop (r.getHeight() - 2.0f));
        }

        // Grupo de mezcla y tipo (Aux / Track Stack)
        if (track != nullptr)
        {
            juce::String tag;

            if (AudioEngine::getTrackKind (*track) == AudioEngine::TrackKind::aux)    tag = "AUX";
            if (AudioEngine::getTrackKind (*track) == AudioEngine::TrackKind::stack)  tag = "STACK";
            if (const int grp = AudioEngine::getMixGroup (*track); grp > 0)           tag << (tag.isEmpty() ? "" : " ") << "G" << grp;

            if (tag.isNotEmpty())
            {
                g.setColour (ShellColours::accent);
                g.setFont (juce::Font (Fonts::mono (9.0f)));
                g.drawText (tag, getLocalBounds().reduced (6, 0).withY (6).withHeight (10), juce::Justification::centredRight);
            }
        }
    }

    void mouseDown (const juce::MouseEvent&) override
    {
        if (track != nullptr)  audio.selectTrack (track);
        else                   audio.selectMaster();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (6, 6);
        r.removeFromTop (6);
        name.setBounds (r.removeFromTop (18));

        if (track != nullptr)
        {
            inButton.setBounds (inButton.isVisible() ? r.removeFromTop (17) : juce::Rectangle<int>());
            outButton.setBounds (r.removeFromTop (17));
            r.removeFromTop (2);

            for (auto* sl : sends)
                sl->setBounds (r.removeFromTop (16));

            r.removeFromTop (2);
        }

        effectsButton.setBounds (r.removeFromTop (20));
        r.removeFromTop (2);
        pan.setBounds (r.removeFromTop (30).withSizeKeepingCentre (30, 30));

        if (track != nullptr)
        {
            auto buttons = r.removeFromBottom (22);
            mute.setBounds (buttons.removeFromLeft (buttons.getWidth() / 2).reduced (1, 0));
            solo.setBounds (buttons.reduced (1, 0));
            r.removeFromBottom (4);
        }

        dbLabel.setBounds (r.removeFromBottom (18));
        auto body = r.reduced (0, 4);
        meter.setBounds (body.removeFromRight (16));
        body.removeFromRight (4);
        fader.setBounds (body);
    }

    MixerView& owner;
    AudioEngine& audio;
    te::AudioTrack* track;
    te::Track::Ptr keepTrack;   // la pista sigue viva hasta que se rehaga el mezclador (p. ej. tras deshacer)
    juce::Colour colour;
    juce::Label name, dbLabel;
    juce::TextButton effectsButton, mute { "M" }, solo { "S" }, inButton, outButton;
    juce::OwnedArray<SendSlot> sends;
    ValleySlider pan, fader;
    Meter meter;
    te::Plugin::Ptr meterPlugin;
    te::LevelMeasurer* measurer = nullptr;
    te::LevelMeasurer::Client client;
    bool masterClientAdded = false;
};

//==============================================================================
MixerView::MixerView (AudioEngine& a)  : audio (a)
{
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (false, true);
    addAndMakeVisible (viewport);
    rebuild();
    startTimerHz (30);
}

MixerView::~MixerView()
{
    stopTimer();
    strips.clear();
    masterStrip.reset();
}

void MixerView::clear()
{
    strips.clear();
    masterStrip.reset();
}

void MixerView::rebuild()
{
    strips.clear();
    int i = 0;

    for (auto* t : audio.getTracks())
        content.addAndMakeVisible (strips.add (new Strip (*this, t, i++)));

    masterStrip = std::make_unique<Strip> (*this, nullptr, 0);
    addAndMakeVisible (*masterStrip);
    resized();
}

void MixerView::paint (juce::Graphics& g)
{
    g.fillAll (ShellColours::background);
}

void MixerView::resized()
{
    auto r = getLocalBounds();
    const int w = 92;

    if (masterStrip != nullptr)
    {
        masterStrip->setBounds (r.removeFromRight (w + 6).withTrimmedLeft (6));
        r.removeFromRight (6);
    }

    viewport.setBounds (r);
    const int h = viewport.getMaximumVisibleHeight();

    for (int i = 0; i < strips.size(); ++i)
        strips[i]->setBounds (i * w, 0, w, h);

    content.setSize (juce::jmax (strips.size() * w, viewport.getWidth()), h);
}

void MixerView::timerCallback()
{
    if (! isShowing())
        return;

    static int frame = 0;
    const bool syncNow = (++frame % 4) == 0;

    // Si cambian las pistas o sus envíos, se rehace el mezclador
    if (syncNow)
    {
        juce::String sig;

        for (auto* t : audio.getTracks())
        {
            sig << t->itemID.toString() << ":" << AudioEngine::getSends (*t).size() << ";";

            for (auto* sn : AudioEngine::getSends (*t))
                sig << juce::String::toHexString ((juce::pointer_sized_int) sn) << ",";
        }

        if (sig != routingSignature)
        {
            routingSignature = sig;
            rebuild();
            return;
        }
    }

    for (auto* s : strips)
    {
        s->updateMeter();

        if (syncNow)
            s->sync();
    }

    if (masterStrip != nullptr)
    {
        masterStrip->updateMeter();

        if (syncNow)
            masterStrip->sync();
    }
}
}
