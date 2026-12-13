#include "AudioClipEditor.h"

namespace valley
{

AudioClipEditor::AudioClipEditor (AudioEngine& a)  : audio (a)
{
    title.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    addAndMakeVisible (title);

    auto noFocus = [] (juce::Component& c)
    {
        c.setWantsKeyboardFocus (false);
        c.setMouseClickGrabsKeyboardFocus (false);
    };

    // --- Warp ---
    warpToggle.setTooltip (txt ("El audio sigue el tempo del proyecto (como el Warp de Ableton)"));
    warpToggle.onClick = [this]
    {
        if (auto* c = getClip())
        {
            beginTransaction (txt ("Warp"));

            if (warpToggle.getToggleState() && ClipHelpers::getClipBpm (*c) <= 0.0)
                c->performTempoDetect();

            c->setAutoTempo (warpToggle.getToggleState());

            if (c->getAutoTempo())
                ClipHelpers::fitClipLengthToAudio (*c);

            refreshControls();
        }
    };
    addAndMakeVisible (warpToggle);

    modeBox.addItem (txt ("Beats (baterías)"), 1);
    modeBox.addItem (txt ("Tones (voces, bajos)"), 2);
    modeBox.addItem (txt ("Complex (mezclas)"), 3);
    modeBox.addItem (txt ("Re-Pitch (como un vinilo)"), 4);
    modeBox.setTooltip (txt ("Algoritmo de stretch del clip"));
    modeBox.onChange = [this]
    {
        if (auto* c = getClip())
        {
            beginTransaction (txt ("Modo de warp"));
            ClipHelpers::setWarpMode (*c, (ClipHelpers::WarpMode) (modeBox.getSelectedId() - 1));
            refreshControls();
        }
    };
    addAndMakeVisible (modeBox);

    bpmLabel.setText (txt ("BPM del audio"), juce::dontSendNotification);
    bpmLabel.setColour (juce::Label::textColourId, Colours::textDim);
    addAndMakeVisible (bpmLabel);

    bpmSlider.setRange (20.0, 300.0, 0.01);
    bpmSlider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 64, 24);
    bpmSlider.onDragStart = [this] { beginTransaction (txt ("BPM del audio")); };
    bpmSlider.onValueChange = [this]
    {
        if (auto* c = getClip())
            ClipHelpers::setClipBpm (*c, bpmSlider.getValue());
    };
    addAndMakeVisible (bpmSlider);

    detectButton.setTooltip (txt ("Detectar el tempo del audio"));
    detectButton.onClick = [this]
    {
        if (auto* c = getClip())
        {
            beginTransaction (txt ("Detectar tempo"));
            c->performTempoDetect();

            if (c->getAutoTempo())
                ClipHelpers::fitClipLengthToAudio (*c);

            refreshControls();
        }
    };

    halfButton.onClick   = [this] { bpmSlider.setValue (bpmSlider.getValue() / 2.0); };
    doubleButton.onClick = [this] { bpmSlider.setValue (bpmSlider.getValue() * 2.0); };

    clearMarkersButton.setTooltip (txt ("Borra los marcadores de warp"));
    clearMarkersButton.onClick = [this]
    {
        if (auto* c = getClip())
        {
            beginTransaction (txt ("Quitar marcadores"));
            c->getWarpTimeManager().removeAllMarkers();
            c->setWarpTime (false);
            repaint();
        }
    };

    for (auto* b : { &detectButton, &halfButton, &doubleButton, &clearMarkersButton })
    {
        noFocus (*b);
        addAndMakeVisible (b);
    }

    // --- Tono, ganancia, fundidos ---
    auto setupSlider = [this] (juce::Slider& s, juce::Label& l, const char* name, double min, double max, double step,
                               const juce::String& suffix, double def)
    {
        l.setText (txt (name), juce::dontSendNotification);
        l.setColour (juce::Label::textColourId, Colours::textDim);
        addAndMakeVisible (l);

        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 20);
        s.setRange (min, max, step);
        s.setTextValueSuffix (suffix);
        s.setDoubleClickReturnValue (true, def);
        s.setMouseClickGrabsKeyboardFocus (false);
        addAndMakeVisible (s);
    };

    setupSlider (transpose, transposeLabel, "Transponer", -24.0, 24.0, 1.0, " st", 0.0);
    setupSlider (cents, centsLabel, "Cents", -50.0, 50.0, 1.0, " ct", 0.0);
    setupSlider (gain, gainLabel, "Ganancia", -48.0, 12.0, 0.1, " dB", 0.0);
    setupSlider (fadeIn, fadeInLabel, "Fundido entrada", 0.0, 4000.0, 1.0, " ms", 0.0);
    setupSlider (fadeOut, fadeOutLabel, "Fundido salida", 0.0, 4000.0, 1.0, " ms", 0.0);
    fadeIn.setSkewFactorFromMidPoint (300.0);
    fadeOut.setSkewFactorFromMidPoint (300.0);

    transpose.onDragStart = cents.onDragStart = [this] { beginTransaction (txt ("Transponer")); };
    transpose.onValueChange = cents.onValueChange = [this] { applyPitch(); };

    gain.onDragStart = [this] { beginTransaction (txt ("Ganancia")); };
    gain.onValueChange = [this] { if (auto* c = getClip()) c->setGainDB ((float) gain.getValue()); };

    fadeIn.onDragStart = fadeOut.onDragStart = [this] { beginTransaction (txt ("Fundidos")); };
    fadeIn.onValueChange = [this] { if (auto* c = getClip()) c->setFadeIn (te::TimeDuration::fromSeconds (fadeIn.getValue() / 1000.0)); };
    fadeOut.onValueChange = [this] { if (auto* c = getClip()) c->setFadeOut (te::TimeDuration::fromSeconds (fadeOut.getValue() / 1000.0)); };

    reverseToggle.onClick = [this]
    {
        if (auto* c = getClip())
        {
            beginTransaction (txt ("Reverse"));
            c->setIsReversed (reverseToggle.getToggleState());
        }
    };

    loopToggle.setTooltip (txt ("Repite el audio al alargar el clip"));
    loopToggle.onClick = [this]
    {
        if (auto* c = getClip())
        {
            beginTransaction (txt ("Loop"));

            if (loopToggle.getToggleState())
            {
                if (c->getAutoTempo())
                    c->setLoopRangeBeats ({ te::BeatPosition(), te::BeatDuration::fromBeats (c->getLoopInfo().getNumBeats() > 0
                                                                                              ? c->getLoopInfo().getNumBeats()
                                                                                              : c->getLengthInBeats().inBeats()) });
                else
                    c->setLoopRange ({ te::TimePosition(), c->getSourceLength() });
            }
            else
            {
                c->disableLooping();
            }
        }
    };

    for (auto* t : { &warpToggle, &reverseToggle, &loopToggle })
    {
        noFocus (*t);
        addAndMakeVisible (t);
    }

    noFocus (modeBox);
    noFocus (bpmSlider);
    startTimerHz (20);
}

AudioClipEditor::~AudioClipEditor()
{
    stopTimer();
}

//==============================================================================
te::WaveAudioClip* AudioClipEditor::getClip() const
{
    if (! clipID.isValid())
        return nullptr;

    for (auto* t : audio.getTracks())
        for (auto* c : t->getClips())
            if (c->itemID == clipID)
                return dynamic_cast<te::WaveAudioClip*> (c);

    return nullptr;
}

void AudioClipEditor::setClip (te::WaveAudioClip* clip)
{
    thumbnail.reset();
    clipID = clip != nullptr ? clip->itemID : te::EditItemID();

    if (clip != nullptr)
    {
        thumbnail = std::make_unique<te::SmartThumbnail> (audio.getEngine(), clip->getAudioFile(), *this, &audio.getEdit());
        fitToView();
    }

    refreshControls();
    repaint();
}

void AudioClipEditor::beginTransaction (const juce::String& name)
{
    audio.getEdit().getUndoManager().beginNewTransaction (name);
}

void AudioClipEditor::refreshControls()
{
    auto* c = getClip();

    for (auto* comp : getChildren())
        comp->setEnabled (c != nullptr);

    if (c == nullptr)
    {
        title.setText ({}, juce::dontSendNotification);
        return;
    }

    title.setText (c->getName(), juce::dontSendNotification);
    warpToggle.setToggleState (c->getAutoTempo(), juce::dontSendNotification);
    modeBox.setSelectedId ((int) ClipHelpers::getWarpMode (*c) + 1, juce::dontSendNotification);
    modeBox.setEnabled (c->getAutoTempo());
    bool repitch = c->getAutoTempo() && ClipHelpers::getWarpMode (*c) == ClipHelpers::WarpMode::repitch;
    transpose.setEnabled (! repitch);
    cents.setEnabled (! repitch);

    auto bpm = ClipHelpers::getClipBpm (*c);
    bpmSlider.setValue (bpm > 0.0 ? bpm : 120.0, juce::dontSendNotification);

    auto pitch = c->getPitchChange();
    auto semis = (int) std::round (pitch);
    transpose.setValue (semis, juce::dontSendNotification);
    cents.setValue (juce::roundToInt ((pitch - semis) * 100.0f), juce::dontSendNotification);

    gain.setValue (c->getGainDB(), juce::dontSendNotification);
    fadeIn.setValue (c->getFadeIn().inSeconds() * 1000.0, juce::dontSendNotification);
    fadeOut.setValue (c->getFadeOut().inSeconds() * 1000.0, juce::dontSendNotification);
    reverseToggle.setToggleState (c->getIsReversed(), juce::dontSendNotification);
    loopToggle.setToggleState (c->isLooping(), juce::dontSendNotification);
}

void AudioClipEditor::applyPitch()
{
    if (auto* c = getClip())
        c->setPitchChange ((float) (transpose.getValue() + cents.getValue() / 100.0));
}

//==============================================================================
juce::Rectangle<int> AudioClipEditor::getWaveArea() const
{
    return getLocalBounds().withTrimmedLeft (panelWidth).reduced (0, 4);
}

float AudioClipEditor::timeToX (double t) const
{
    return (float) (getWaveArea().getX() + (t - scrollSeconds) * pixelsPerSecond);
}

double AudioClipEditor::xToTime (float x) const
{
    return scrollSeconds + (x - getWaveArea().getX()) / pixelsPerSecond;
}

double AudioClipEditor::getSnapSeconds() const
{
    // Los marcadores se ajustan a semicorcheas del audio
    if (auto* c = getClip())
        if (auto bpm = ClipHelpers::getClipBpm (*c); bpm > 0.0)
            return 60.0 / bpm / 4.0;

    return 0.0;
}

void AudioClipEditor::fitToView()
{
    if (auto* c = getClip())
    {
        auto len = juce::jmax (0.1, c->getSourceLength().inSeconds());
        pixelsPerSecond = juce::jmax (5.0, (getWaveArea().getWidth() - 20) / len);
        scrollSeconds = 0.0;
    }
}

int AudioClipEditor::markerAt (juce::Point<int> p) const
{
    if (auto* c = getClip())
    {
        auto& markers = c->getWarpTimeManager().getMarkers();

        for (int i = markers.size(); --i >= 0;)
            if (std::abs (timeToX (markers[i]->warpTime.inSeconds()) - (float) p.x) < 5.0f)
                return i;
    }

    return -1;
}

//==============================================================================
void AudioClipEditor::resized()
{
    auto r = getLocalBounds().withWidth (panelWidth).reduced (10, 6);

    title.setBounds (r.removeFromTop (22));
    r.removeFromTop (2);

    auto row = r.removeFromTop (26);
    warpToggle.setBounds (row.removeFromLeft (70));
    modeBox.setBounds (row);
    r.removeFromTop (4);

    row = r.removeFromTop (26);
    bpmLabel.setBounds (row.removeFromLeft (92));
    doubleButton.setBounds (row.removeFromRight (30));
    halfButton.setBounds (row.removeFromRight (30));
    bpmSlider.setBounds (row);
    r.removeFromTop (4);

    row = r.removeFromTop (24);
    detectButton.setBounds (row.removeFromLeft (90));
    row.removeFromLeft (6);
    clearMarkersButton.setBounds (row);
    r.removeFromTop (6);

    for (auto [label, slider] : { std::pair<juce::Label*, juce::Slider*> { &transposeLabel, &transpose }, { &centsLabel, &cents },
                                  { &gainLabel, &gain }, { &fadeInLabel, &fadeIn }, { &fadeOutLabel, &fadeOut } })
    {
        if (r.getHeight() < 22)
        {
            label->setBounds ({});
            slider->setBounds ({});
            continue;
        }

        row = r.removeFromTop (22);
        label->setBounds (row.removeFromLeft (100));
        slider->setBounds (row);
        r.removeFromTop (2);
    }

    row = r.removeFromTop (24);
    reverseToggle.setBounds (row.removeFromLeft (100));
    loopToggle.setBounds (row.removeFromLeft (80));
}

void AudioClipEditor::paint (juce::Graphics& g)
{
    g.fillAll (Colours::background);

    auto panel = getLocalBounds().withWidth (panelWidth);
    g.setColour (Colours::panel);
    g.fillRect (panel);
    g.setColour (Colours::outline);
    g.drawVerticalLine (panelWidth - 1, 0.0f, (float) getHeight());

    auto* c = getClip();
    auto area = getWaveArea();

    if (c == nullptr)
    {
        g.setColour (Colours::textDim);
        g.setFont (juce::FontOptions (14.0f));
        g.drawText (txt ("Haz doble clic en un clip de audio para editarlo aquí. Arrastra audio desde el explorador al timeline."),
                    area.reduced (10), juce::Justification::centred, true);
        return;
    }

    auto& wtm = c->getWarpTimeManager();
    auto sourceLen = c->getSourceLength().inSeconds();
    auto ruler = area.removeFromTop (rulerHeight);

    // Regla en tiempos del audio (según su BPM)
    g.setColour (Colours::panelLight);
    g.fillRect (ruler);
    auto bpm = ClipHelpers::getClipBpm (*c);

    if (bpm > 0.0)
    {
        auto beatSecs = 60.0 / bpm;
        auto firstBeat = (int) std::floor (scrollSeconds / beatSecs);
        auto lastBeat = (int) std::ceil (xToTime ((float) area.getRight()) / beatSecs);
        bool showBeats = beatSecs * pixelsPerSecond > 6.0;

        g.setFont (juce::FontOptions (11.0f));

        for (int b = juce::jmax (0, firstBeat); b <= lastBeat; ++b)
        {
            auto x = timeToX (b * beatSecs);
            bool bar = b % 4 == 0;

            if (! bar && ! showBeats)
                continue;

            g.setColour (bar ? Colours::gridBar.brighter (0.2f) : Colours::gridBeat);
            g.drawVerticalLine ((int) x, (float) area.getY(), (float) area.getBottom());

            if (bar)
            {
                g.setColour (Colours::text);
                g.drawText (juce::String (b / 4 + 1), (int) x + 3, ruler.getY(), 40, ruler.getHeight(), juce::Justification::centredLeft);
            }
        }
    }

    // Forma de onda (por columnas: tiempo «warpeado» -> tiempo del archivo)
    if (thumbnail != nullptr && thumbnail->getTotalLength() > 0.0)
    {
        auto numCh = juce::jmax (1, juce::jmin (2, thumbnail->getNumChannels()));
        auto chH = area.getHeight() / (float) numCh;
        auto gainLin = juce::Decibels::decibelsToGain (c->getGainDB());
        g.setColour (Colours::accentAlt.withAlpha (0.9f));

        for (int x = area.getX(); x < area.getRight(); ++x)
        {
            auto w0 = xToTime ((float) x), w1 = xToTime ((float) x + 1.0f);
            auto warpEnd = c->getWarpTime() ? wtm.getWarpEndMarkerTime().inSeconds() : sourceLen;

            if (w1 < 0.0 || w0 > warpEnd)
                continue;

            auto s0 = c->getWarpTime() ? wtm.warpTimeToSourceTime (te::TimePosition::fromSeconds (w0)).inSeconds() : w0;
            auto s1 = c->getWarpTime() ? wtm.warpTimeToSourceTime (te::TimePosition::fromSeconds (w1)).inSeconds() : w1;

            if (s0 > sourceLen || s1 < 0.0)
                continue;

            if (c->getIsReversed())
            {
                s0 = sourceLen - s0;
                s1 = sourceLen - s1;
            }

            for (int ch = 0; ch < numCh; ++ch)
            {
                float mn = 0.0f, mx = 0.0f;
                thumbnail->getApproximateMinMax (juce::jmin (s0, s1), juce::jmax (s0, s1) + 1.0e-4, ch, mn, mx);
                auto mid = area.getY() + chH * (ch + 0.5f);
                g.drawVerticalLine (x, mid - juce::jlimit (-1.0f, 1.0f, mx * gainLin) * chH * 0.45f,
                                       mid - juce::jlimit (-1.0f, 1.0f, mn * gainLin) * chH * 0.45f + 1.0f);
            }
        }
    }

    // Transitorios detectados (rayitas grises abajo)
    auto transients = wtm.getTransientTimes();

    if (transients.first)
    {
        g.setColour (Colours::textDim.withAlpha (0.6f));

        for (auto t : transients.second)
        {
            auto x = timeToX (c->getWarpTime() ? wtm.sourceTimeToWarpTime (t).inSeconds() : t.inSeconds());
            g.drawVerticalLine ((int) x, (float) area.getBottom() - 8.0f, (float) area.getBottom());
        }
    }

    // Marcadores de warp
    if (c->getWarpTime())
    {
        auto& markers = wtm.getMarkers();

        for (int i = 0; i < markers.size(); ++i)
        {
            auto x = timeToX (markers[i]->warpTime.inSeconds());
            g.setColour (i == dragMarker ? Colours::text : Colours::accent);
            g.drawVerticalLine ((int) x, (float) ruler.getY(), (float) area.getBottom());

            juce::Path tri;
            tri.addTriangle (x - 6.0f, (float) ruler.getY(), x + 6.0f, (float) ruler.getY(), x, (float) ruler.getY() + 10.0f);
            g.fillPath (tri);
        }
    }

    // Cursor de reproducción (si suena este clip)
    auto src = ClipHelpers::editTimeToSourceTime (*c, audio.getTransport().getPosition());

    if (src >= 0.0)
    {
        auto w = c->getWarpTime() ? wtm.sourceTimeToWarpTime (te::TimePosition::fromSeconds (c->getIsReversed() ? sourceLen - src : src)).inSeconds()
                                  : (c->getIsReversed() ? sourceLen - src : src);
        auto x = timeToX (w);
        g.setColour (Colours::accent);
        g.drawLine (x, (float) area.getY(), x, (float) area.getBottom(), 1.5f);
    }

    g.setColour (Colours::textDim);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText (txt ("Doble clic: marcador de warp · Arrastrar: encajar al tempo · Doble clic en un marcador: borrarlo · Ctrl + rueda: zoom"),
                getWaveArea().removeFromBottom (16).reduced (6, 0), juce::Justification::centredRight);
}

//==============================================================================
void AudioClipEditor::mouseDown (const juce::MouseEvent& e)
{
    if (onActivated)
        onActivated();

    dragMarker = -1;
    auto* c = getClip();

    if (c == nullptr || ! getWaveArea().contains (e.getPosition()))
        return;

    if (c->getWarpTime())
    {
        dragMarker = markerAt (e.getPosition());

        if (dragMarker >= 0)
            beginTransaction (txt ("Mover marcador de warp"));
    }
}

void AudioClipEditor::mouseDrag (const juce::MouseEvent& e)
{
    auto* c = getClip();

    if (c == nullptr || dragMarker < 0)
        return;

    auto t = juce::jmax (0.0, xToTime ((float) e.x));
    auto snap = getSnapSeconds();

    if (snap > 0.0 && ! e.mods.isCtrlDown())
        t = std::round (t / snap) * snap;

    c->getWarpTimeManager().moveMarker (dragMarker, te::TimePosition::fromSeconds (t));
    repaint();
}

void AudioClipEditor::mouseUp (const juce::MouseEvent&)
{
    dragMarker = -1;
    repaint();
}

void AudioClipEditor::mouseMove (const juce::MouseEvent& e)
{
    auto* c = getClip();
    setMouseCursor (c != nullptr && c->getWarpTime() && markerAt (e.getPosition()) >= 0
                        ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void AudioClipEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    auto* c = getClip();

    if (c == nullptr || ! getWaveArea().contains (e.getPosition()))
        return;

    auto& wtm = c->getWarpTimeManager();
    auto existing = c->getWarpTime() ? markerAt (e.getPosition()) : -1;

    if (existing >= 0)
    {
        beginTransaction (txt ("Borrar marcador de warp"));
        wtm.removeMarker (existing);
    }
    else
    {
        // Marcador nuevo donde suena ese punto ahora mismo
        beginTransaction (txt ("Añadir marcador de warp"));

        if (! c->getAutoTempo())
        {
            c->setAutoTempo (true);
            refreshControls();
        }

        c->setWarpTime (true);
        auto w = juce::jmax (0.0, xToTime ((float) e.x));
        auto source = wtm.warpTimeToSourceTime (te::TimePosition::fromSeconds (w));
        wtm.insertMarker (te::WarpMarker (source, te::TimePosition::fromSeconds (w)));
    }

    repaint();
}

void AudioClipEditor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.mods.isCommandDown() || e.mods.isCtrlDown())
    {
        auto t = xToTime ((float) e.x);
        pixelsPerSecond = juce::jlimit (2.0, 4000.0, pixelsPerSecond * (w.deltaY > 0 ? 1.15 : 1.0 / 1.15));
        scrollSeconds = juce::jmax (0.0, t - (e.x - getWaveArea().getX()) / pixelsPerSecond);
    }
    else
    {
        auto d = std::abs (w.deltaX) > 0.0f ? w.deltaX : w.deltaY;
        scrollSeconds = juce::jmax (0.0, scrollSeconds - d * 200.0 / pixelsPerSecond);
    }

    repaint();
}

void AudioClipEditor::timerCallback()
{
    if (! isShowing())
        return;

    if (clipID.isValid() && getClip() == nullptr)
    {
        setClip (nullptr);
        return;
    }

    if (auto* c = getClip())
    {
        // Mantiene los controles al día (deshacer, cambios desde otro sitio)
        if (! isMouseButtonDownAnywhere())
            refreshControls();

        if (audio.getTransport().isPlaying() || dragMarker >= 0)
            repaint();
    }
}

}
