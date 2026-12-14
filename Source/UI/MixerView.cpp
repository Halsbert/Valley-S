#include "MixerView.h"

namespace valley
{
namespace
{
    const juce::Colour stripColours[] = { juce::Colour (0xff4fb3c9), juce::Colour (0xff9b7fe0), juce::Colour (0xff5cc46a),
                                          juce::Colour (0xffe0884a), juce::Colour (0xffd9658f), juce::Colour (0xffc9c24f) };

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
            g.setColour (clipped ? Colours::record : Colours::background);
            g.fillRoundedRectangle (clipBox.reduced (1.0f, 0.0f), 1.5f);
            r.removeFromTop (2.0f);

            const float w = (r.getWidth() - 2.0f) / 2.0f;

            for (int c = 0; c < 2; ++c)
            {
                auto bar = juce::Rectangle<float> (r.getX() + c * (w + 2.0f), r.getY(), w, r.getHeight());
                g.setColour (Colours::background);
                g.fillRect (bar);

                const float h = bar.getHeight() * dbToProportion (level[c]);
                juce::ColourGradient grad (Colours::play, bar.getX(), bar.getBottom(), Colours::record, bar.getX(), bar.getY(), false);
                grad.addColour (dbToProportion (-12.0f), Colours::play);
                grad.addColour (dbToProportion (-3.0f), Colours::accent);
                g.setGradientFill (grad);
                g.fillRect (bar.withTop (bar.getBottom() - h));

                const float py = bar.getBottom() - bar.getHeight() * dbToProportion (peak[c]);
                g.setColour (peak[c] > 0.0f ? Colours::record : Colours::text);
                g.drawHorizontalLine ((int) py, bar.getX(), bar.getRight());
            }

            // Marca de 0 dB
            g.setColour (Colours::textDim.withAlpha (0.6f));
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
struct MixerView::Strip  : public juce::Component
{
    Strip (MixerView& o, te::AudioTrack* t, int index)  : owner (o), audio (o.audio), track (t)
    {
        colour = track != nullptr ? stripColours[index % 6] : Colours::accent;

        name.setText (track != nullptr ? track->getName() : txt ("Máster"), juce::dontSendNotification);
        name.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        name.setJustificationType (juce::Justification::centred);
        name.setMinimumHorizontalScale (0.6f);
        name.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (name);

        effectsButton.setWantsKeyboardFocus (false);
        effectsButton.setTooltip (track != nullptr ? txt ("Efectos de la pista (clic para verlos y añadir)")
                                                   : txt ("Efectos del máster (clic para verlos y añadir)"));
        effectsButton.onClick = [this] { if (owner.onShowDevices) owner.onShowDevices (track); };
        addAndMakeVisible (effectsButton);

        pan.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        pan.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        pan.setRange (-1.0, 1.0);
        pan.setDoubleClickReturnValue (true, 0.0);
        pan.setTooltip (txt ("Panorama (doble clic: centro)"));
        pan.setWantsKeyboardFocus (false);
        addAndMakeVisible (pan);

        fader.setSliderStyle (juce::Slider::LinearVertical);
        fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        fader.setRange (-60.0, 6.0, 0.1);
        fader.setSkewFactorFromMidPoint (-12.0);
        fader.setDoubleClickReturnValue (true, 0.0);
        fader.setTooltip (txt ("Volumen (doble clic: 0 dB)"));
        fader.setWantsKeyboardFocus (false);
        addAndMakeVisible (fader);

        dbLabel.setJustificationType (juce::Justification::centred);
        dbLabel.setFont (juce::FontOptions (12.0f));
        addAndMakeVisible (dbLabel);

        addAndMakeVisible (meter);

        if (auto* vp = getVolume())
        {
            fader.onDragStart = [this] { auto* p = getVolume(); p->edit.getUndoManager().beginNewTransaction (txt ("Volumen")); audio.beginParameterGesture (*p->volParam); };
            fader.onDragEnd   = [this] { audio.endParameterGesture (*getVolume()->volParam); };
            fader.onValueChange = [this]
            {
                getVolume()->volParam->setParameter (te::decibelsToVolumeFaderPosition ((float) fader.getValue()), juce::sendNotification);
                updateDbLabel();
            };

            pan.onDragStart = [this] { auto* p = getVolume(); p->edit.getUndoManager().beginNewTransaction (txt ("Panorama")); audio.beginParameterGesture (*p->panParam); };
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

        resetMenu (fader, 0.0, txt ("Volver a 0 dB"));
        resetMenu (pan, 0.0, txt ("Centrar"));

        if (track != nullptr)
        {
            for (auto* b : { &mute, &solo })
            {
                b->setClickingTogglesState (true);
                b->setWantsKeyboardFocus (false);
                addAndMakeVisible (b);
            }

            mute.setColour (juce::TextButton::buttonOnColourId, Colours::accentAlt);
            solo.setColour (juce::TextButton::buttonOnColourId, Colours::accent);
            mute.setTooltip (txt ("Silenciar pista"));
            solo.setTooltip (txt ("Solo"));
            mute.onClick = [this] { track->setMute (mute.getToggleState()); };
            solo.onClick = [this] { track->setSolo (solo.getToggleState()); };

            if (auto* lm = track->getLevelMeterPlugin())
            {
                measurer = &lm->measurer;
                measurer->addClient (client);
            }
        }

        sync();
    }

    ~Strip() override
    {
        if (measurer != nullptr)
            measurer->removeClient (client);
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
        }

        // Efectos de la columna: el primero y cuántos más hay
        auto& list = track != nullptr ? track->pluginList : audio.getMasterPlugins();
        auto fx = AudioEngine::getEffects (list);
        juce::String text = fx.isEmpty() ? txt ("+ Efectos") : fx.getFirst()->getName();

        if (fx.size() > 1)
            text << " +" << (fx.size() - 1);

        if (effectsButton.getButtonText() != text)
            effectsButton.setButtonText (text);
    }

    void updateMeter()
    {
        if (track == nullptr && measurer == nullptr)
        {
            // El medidor del máster existe en cuanto hay reproducción preparada
            if (auto* m = audio.getMasterLevels())
            {
                measurer = m;
                measurer->addClient (client);
            }
        }

        if (measurer == nullptr)
            return;

        const float l = client.getAndClearAudioLevel (0).dB;
        const float r = client.getNumChannelsUsed() > 1 ? client.getAndClearAudioLevel (1).dB : l;
        meter.setLevels (l, r);
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (2.0f, 0.0f);
        const bool selected = track != nullptr && audio.getSelectedTrack() == track;
        g.setColour (selected ? Colours::panelLight.brighter (0.06f) : Colours::panelLight);
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (colour);
        g.fillRoundedRectangle (r.removeFromTop (4.0f), 2.0f);
    }

    void mouseDown (const juce::MouseEvent&) override
    {
        if (track != nullptr)
            audio.selectTrack (track);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (6, 6);
        r.removeFromTop (2);
        name.setBounds (r.removeFromTop (20));
        effectsButton.setBounds (r.removeFromTop (22));
        r.removeFromTop (4);
        pan.setBounds (r.removeFromTop (36).withSizeKeepingCentre (36, 36));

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
    juce::Colour colour;
    juce::Label name, dbLabel;
    juce::TextButton effectsButton, mute { "M" }, solo { "S" };
    ValleySlider pan, fader;
    Meter meter;
    te::LevelMeasurer* measurer = nullptr;
    te::LevelMeasurer::Client client;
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

void MixerView::paint (juce::Graphics&)
{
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
