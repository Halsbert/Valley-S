#include "AudioClipEditor.h"
#include "AutomationCurves.h"
#include "Engine/Fades.h"
#include "Engine/Stretch/Transients.h"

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

    // Mismo orden que Ableton (el id es el modo + 1)
    modeBox.addItem (txt ("Beats (baterías)"), (int) ClipHelpers::WarpMode::beats + 1);
    modeBox.addItem (txt ("Tones (voces, bajos)"), (int) ClipHelpers::WarpMode::tones + 1);
    modeBox.addItem (txt ("Texture (pads, ruidos)"), (int) ClipHelpers::WarpMode::texture + 1);
    modeBox.addItem (txt ("Re-Pitch (como un vinilo)"), (int) ClipHelpers::WarpMode::repitch + 1);
    modeBox.addItem (txt ("Complex (mezclas)"), (int) ClipHelpers::WarpMode::complex + 1);
    modeBox.addItem (txt ("Complex Pro (mezclas, voces)"), (int) ClipHelpers::WarpMode::complexPro + 1);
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

    // --- Ajustes del modo ---
    preserveBox.addItem (txt ("Preservar: transitorios"), 1);
    preserveBox.addItem (txt ("Preservar: 1 compás"), 2);
    preserveBox.addItem (txt ("Preservar: 1/2"), 3);
    preserveBox.addItem (txt ("Preservar: 1/4"), 4);
    preserveBox.addItem (txt ("Preservar: 1/8"), 5);
    preserveBox.addItem (txt ("Preservar: 1/16"), 6);
    preserveBox.addItem (txt ("Preservar: 1/32"), 7);
    preserveBox.setTooltip (txt ("Dónde se trocea el audio: en cada golpe detectado o en una rejilla fija"));

    loopModeBox.addItem (txt ("Sin bucle"), 1);
    loopModeBox.addItem (txt ("Bucle adelante"), 2);
    loopModeBox.addItem (txt ("Ida y vuelta"), 3);
    loopModeBox.setTooltip (txt ("Qué hace cada trozo si se acaba antes de que llegue el siguiente golpe (tempo más lento)"));

    for (auto* b : { &preserveBox, &loopModeBox })
    {
        b->onChange = [this]
        {
            beginTransaction (txt ("Ajustes del modo de warp"));
            applyModeParams();
        };
        noFocus (*b);
        addChildComponent (b);
    }

    for (auto [label, slider] : { std::pair<juce::Label*, juce::Slider*> { &modeLabelA, &modeSliderA }, { &modeLabelB, &modeSliderB } })
    {
        label->setColour (juce::Label::textColourId, Colours::textDim);
        addChildComponent (label);
        slider->setSliderStyle (juce::Slider::LinearHorizontal);
        slider->setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 20);
        slider->setMouseClickGrabsKeyboardFocus (false);
        slider->onDragStart = [this] { beginTransaction (txt ("Ajustes del modo de warp")); };
        slider->onValueChange = [this] { applyModeParams(); };
        addChildComponent (slider);
    }

    // El análisis de golpes llega en segundo plano: se redibuja al terminar
    valley::stretch::TransientCache::getInstance().onAnalysisFinished = [this] (const juce::File&) { repaint(); };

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
    fadeIn.onValueChange = [this] { if (auto* c = getClip()) fades::setFade (*c, fades::Side::in, fadeIn.getValue() / 1000.0); };
    fadeOut.onValueChange = [this] { if (auto* c = getClip()) fades::setFade (*c, fades::Side::out, fadeOut.getValue() / 1000.0); };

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

    // Desplazar el contenido (Nudge)
    nudgeLabel.setText (txt ("Desplazar"), juce::dontSendNotification);
    nudgeLabel.setColour (juce::Label::textColourId, Colours::textDim);
    addAndMakeVisible (nudgeLabel);
    nudgeLeft.setTooltip (txt ("Desplaza el contenido del clip una semicorchea a la izquierda (Ctrl: un poco)"));
    nudgeRight.setTooltip (txt ("Desplaza el contenido del clip una semicorchea a la derecha (Ctrl: un poco)"));

    auto nudge = [this] (double sign)
    {
        if (auto* c = getClip())
        {
            auto step = getSnapSeconds() > 0.0 ? getSnapSeconds() : 0.05;

            if (juce::ModifierKeys::currentModifiers.isCtrlDown())
                step = 0.005;

            beginTransaction (txt ("Desplazar contenido"));
            // Desplazar el contenido a la derecha = empezar a leer antes
            ClipHelpers::nudgeContent (*c, -sign * step);
            repaint();
        }
    };

    nudgeLeft.onClick = [nudge] { nudge (-1.0); };
    nudgeRight.onClick = [nudge] { nudge (1.0); };

    for (auto* b : { &nudgeLeft, &nudgeRight })
    {
        noFocus (*b);
        addAndMakeVisible (b);
    }

    // Envolventes
    envelopesButton.setClickingTogglesState (true);
    envelopesButton.setColour (juce::TextButton::buttonOnColourId, Colours::accent);
    envelopesButton.setTooltip (txt ("Envolventes del clip: ganancia, panorama, transposición y parámetros de la pista"));
    envelopesButton.onClick = [this]
    {
        if (showEnvelopes())
            if (auto* c = getClip())
                if (auto* track = dynamic_cast<te::AudioTrack*> (c->getTrack()))
                    audio.ensureClipEnvelopePlugins (*track);

        refreshEnvelopeParams();
        envParamBox.setEnabled (showEnvelopes());
        envLoopBox.setEnabled (showEnvelopes());
        repaint();
    };
    noFocus (envelopesButton);
    addAndMakeVisible (envelopesButton);

    // Envolventes desligadas: un patrón corto que se repite (como en Ableton)
    envLoopBox.addItem (txt ("Ligada al clip"), 1);
    envLoopBox.addItem (txt ("Desligada: 1 tiempo"), 2);
    envLoopBox.addItem (txt ("Desligada: 2 tiempos"), 3);
    envLoopBox.addItem (txt ("Desligada: 1 compás"), 4);
    envLoopBox.addItem (txt ("Desligada: 2 compases"), 5);
    envLoopBox.addItem (txt ("Desligada: 4 compases"), 6);
    envLoopBox.addItem (txt ("Desligada: 8 compases"), 7);
    envLoopBox.setSelectedId (1, juce::dontSendNotification);
    envLoopBox.setTooltip (txt ("Desligada: lo que dibujes al principio del clip se repite con esa duración hasta el final"));
    envLoopBox.onChange = [this]
    {
        if (auto* c = getClip())
        {
            const double bar = audio.getEdit().tempoSequence.getTimeSigAt (c->getPosition().getStart()).numerator.get();
            static const double barsOrBeats[] = { 0.0, 1.0, 2.0, -1.0, -2.0, -4.0, -8.0 };   // negativo = compases
            const double v = barsOrBeats[juce::jlimit (0, 6, envLoopBox.getSelectedId() - 1)];
            beginTransaction (txt ("Envolvente ligada o desligada"));
            ClipHelpers::setEnvelopeLoopBeats (*c, v < 0.0 ? -v * bar : v);
            applyEnvelopeLoops();
            repaint();
        }
    };
    envLoopBox.setEnabled (false);
    noFocus (envLoopBox);
    addAndMakeVisible (envLoopBox);

    // Groove del clip de audio
    grooveBox.setTooltip (txt ("Groove: mueve el audio hacia el swing de la plantilla (con Beats, Texture o Complex Pro)"));
    grooveBox.onChange = [this] { applyGroove(); };
    noFocus (grooveBox);
    addAndMakeVisible (grooveBox);

    grooveAmount.setSliderStyle (juce::Slider::LinearHorizontal);
    grooveAmount.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 20);
    grooveAmount.setRange (0.0, 100.0, 1.0);
    grooveAmount.setTextValueSuffix (" %");
    grooveAmount.setDoubleClickReturnValue (true, 100.0);
    grooveAmount.setTooltip (txt ("Cuánto groove se aplica"));
    grooveAmount.onDragStart = [this] { beginTransaction (txt ("Groove")); };
    grooveAmount.onValueChange = [this] { applyGroove(); };
    noFocus (grooveAmount);
    addAndMakeVisible (grooveAmount);

    envParamBox.setTooltip (txt ("Qué se automatiza dentro del clip"));
    envParamBox.onChange = [this] { repaint(); };
    envParamBox.setEnabled (false);
    noFocus (envParamBox);
    addAndMakeVisible (envParamBox);

    noFocus (modeBox);
    noFocus (bpmSlider);
    startTimerHz (20);
}

AudioClipEditor::~AudioClipEditor()
{
    stopTimer();
    valley::stretch::TransientCache::getInstance().onAnalysisFinished = nullptr;
}

//==============================================================================
namespace
{
    const double preserveValues[] = { 0.0, 4.0, 2.0, 1.0, 0.5, 0.25, 0.125 };
}

void AudioClipEditor::refreshModeControls (te::WaveAudioClip& c)
{
    const auto mode = ClipHelpers::getWarpMode (c);
    const auto p = ClipHelpers::getStretchParams (c);
    const bool warp = c.getAutoTempo();

    const bool beats = mode == ClipHelpers::WarpMode::beats;
    const bool texture = mode == ClipHelpers::WarpMode::texture;
    const bool cpro = mode == ClipHelpers::WarpMode::complexPro;

    preserveBox.setVisible (beats);
    loopModeBox.setVisible (beats);
    modeLabelA.setVisible (beats || texture || cpro);
    modeSliderA.setVisible (beats || texture || cpro);
    modeLabelB.setVisible (texture || cpro);
    modeSliderB.setVisible (texture || cpro);

    for (auto* comp : std::initializer_list<juce::Component*> { &preserveBox, &loopModeBox, &modeSliderA, &modeSliderB })
        comp->setEnabled (warp);

    int preserveId = 1;

    for (int i = 0; i < 7; ++i)
        if (std::abs (preserveValues[i] - p.preserveBeats) < 1.0e-6)
            preserveId = i + 1;

    preserveBox.setSelectedId (preserveId, juce::dontSendNotification);
    loopModeBox.setSelectedId (p.loopMode + 1, juce::dontSendNotification);

    auto setup = [] (juce::Label& l, juce::Slider& s, const char* name, double min, double max, double step,
                     const char* suffix, double def, double value, const char* tip, double skewMid = -1.0)
    {
        l.setText (txt (name), juce::dontSendNotification);
        s.setRange (min, max, step);
        s.setTextValueSuffix (txt (suffix));
        s.setDoubleClickReturnValue (true, def);
        s.setSkewFactor (1.0);

        if (skewMid > 0.0)
            s.setSkewFactorFromMidPoint (skewMid);

        s.setValue (value, juce::dontSendNotification);
        s.setTooltip (txt (tip));
    };

    if (beats)
    {
        setup (modeLabelA, modeSliderA, "Envolvente", 0.0, 100.0, 1.0, "", 100.0, p.envelope,
               "Fundido de cada trozo: a 100 suenan enteros; más bajo, cada golpe se apaga antes");
    }
    else if (texture)
    {
        setup (modeLabelA, modeSliderA, "Grano", 10.0, 400.0, 1.0, " ms", 70.0, p.grainMs,
               "Tamaño de los granos: pequeños para sonidos rápidos, grandes para pads", 80.0);
        setup (modeLabelB, modeSliderB, "Flux", 0.0, 100.0, 1.0, " %", 20.0, p.flux,
               "Aleatoriedad de los granos: quita el sonido metálico al estirar mucho");
    }
    else if (cpro)
    {
        setup (modeLabelA, modeSliderA, "Formantes", 0.0, 100.0, 1.0, " %", 100.0, p.formants,
               "Al transponer, cuánto se conserva el timbre (voces sin efecto ardilla). Sin transponer no hace nada");
        setup (modeLabelB, modeSliderB, "Envolvente", 8.0, 256.0, 1.0, "", 128.0, p.envelopeOrder,
               "Detalle del timbre que se conserva: más bajo para sonidos agudos, más alto para graves");
    }
}

void AudioClipEditor::applyModeParams()
{
    auto* c = getClip();

    if (c == nullptr)
        return;

    auto p = ClipHelpers::getStretchParams (*c);
    const auto mode = ClipHelpers::getWarpMode (*c);

    if (mode == ClipHelpers::WarpMode::beats)
    {
        p.preserveBeats = preserveValues[juce::jlimit (0, 6, preserveBox.getSelectedId() - 1)];
        p.loopMode = juce::jlimit (0, 2, loopModeBox.getSelectedId() - 1);
        p.envelope = modeSliderA.getValue();
    }
    else if (mode == ClipHelpers::WarpMode::texture)
    {
        p.grainMs = modeSliderA.getValue();
        p.flux = modeSliderB.getValue();
    }
    else if (mode == ClipHelpers::WarpMode::complexPro)
    {
        p.formants = modeSliderA.getValue();
        p.envelopeOrder = modeSliderB.getValue();
    }

    ClipHelpers::setStretchParams (*c, p);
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
    refreshEnvelopeParams();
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

        if (! noClip)
        {
            noClip = true;
            repaint();
        }

        return;
    }

    if (noClip)
    {
        noClip = false;
        repaint();
    }

    title.setText (c->getName(), juce::dontSendNotification);
    warpToggle.setToggleState (c->getAutoTempo(), juce::dontSendNotification);
    modeBox.setSelectedId ((int) ClipHelpers::getWarpMode (*c) + 1, juce::dontSendNotification);
    modeBox.setEnabled (c->getAutoTempo());
    refreshModeControls (*c);
    refreshGroove (*c);
    resized();

    // Duración de la envolvente desligada
    {
        const double loopBeats = ClipHelpers::getEnvelopeLoopBeats (*c);
        const double bar = audio.getEdit().tempoSequence.getTimeSigAt (c->getPosition().getStart()).numerator.get();
        int id = 1;

        if (loopBeats > 0.0)
        {
            const double options[] = { 1.0, 2.0, bar, 2.0 * bar, 4.0 * bar, 8.0 * bar };

            for (int i = 0; i < 6; ++i)
                if (std::abs (options[i] - loopBeats) < 1.0e-6)
                    id = i + 2;
        }

        envLoopBox.setSelectedId (id, juce::dontSendNotification);
        envLoopBox.setEnabled (showEnvelopes());
    }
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

    // Un crossfade se cambia en las pistas: depende de los dos clips
    for (auto* s : { &fadeIn, &fadeOut })
    {
        const bool crossed = fades::getPartner (*c, s == &fadeIn ? fades::Side::in : fades::Side::out) != nullptr;
        s->setEnabled (! crossed);
        s->setTooltip (crossed ? txt ("Es un crossfade: se cambia en las pistas, con sus asas") : juce::String());
    }

    reverseToggle.setToggleState (c->getIsReversed(), juce::dontSendNotification);
    loopToggle.setToggleState (c->isLooping(), juce::dontSendNotification);
}

void AudioClipEditor::refreshGroove (te::WaveAudioClip& c)
{
    auto names = audio.getEngine().getGrooveTemplateManager().getTemplateNames();
    const auto current = ClipHelpers::getAudioGroove (c);

    if (grooveBox.getNumItems() != names.size() + 1)
    {
        grooveBox.clear (juce::dontSendNotification);
        grooveBox.addItem (txt ("Sin groove"), 1);

        for (int i = 0; i < names.size(); ++i)
            grooveBox.addItem (names[i], i + 2);
    }

    const int idx = names.indexOf (current);
    grooveBox.setSelectedId (idx >= 0 ? idx + 2 : 1, juce::dontSendNotification);

    if (! grooveAmount.isMouseButtonDown())
        grooveAmount.setValue (ClipHelpers::getAudioGrooveAmount (c), juce::dontSendNotification);

    const bool ok = ClipHelpers::supportsAudioGroove (c);
    grooveBox.setEnabled (ok);
    grooveAmount.setEnabled (ok && idx >= 0);
}

void AudioClipEditor::applyGroove()
{
    auto* c = getClip();

    if (c == nullptr)
        return;

    const auto id = grooveBox.getSelectedId();
    const auto name = id >= 2 ? grooveBox.getItemText (id - 1) : juce::String();

    if (! grooveAmount.isMouseButtonDown())
        beginTransaction (txt ("Groove"));

    ClipHelpers::setAudioGroove (*c, name, grooveAmount.getValue());
    grooveAmount.setEnabled (name.isNotEmpty());
}

void AudioClipEditor::applyEnvelopeLoops (int editedPoint)
{
    auto* c = getClip();

    if (c == nullptr || ClipHelpers::getEnvelopeLoopBeats (*c) <= 0.0)
        return;

    auto* shown = getEnvParam();

    for (auto& p : envParams)
        if (p != nullptr)
            ClipHelpers::applyEnvelopeLoop (*c, *p, p.get() == shown ? editedPoint : -1);
}

void AudioClipEditor::applyPitch()
{
    if (auto* c = getClip())
        c->setPitchChange ((float) (transpose.getValue() + cents.getValue() / 100.0));
}

//==============================================================================
juce::Rectangle<int> AudioClipEditor::getRulerArea() const
{
    return getLocalBounds().withTrimmedLeft (panelWidth).withTrimmedTop (toolbarHeight).withHeight (rulerHeight);
}

juce::Rectangle<int> AudioClipEditor::getWaveArea() const
{
    return getLocalBounds().withTrimmedLeft (panelWidth).withTrimmedTop (toolbarHeight + rulerHeight)
                           .withTrimmedBottom (showEnvelopes() ? envelopeHeight : 0).reduced (0, 2);
}

juce::Rectangle<int> AudioClipEditor::getEnvelopeArea() const
{
    if (! showEnvelopes())
        return {};

    return getLocalBounds().withTrimmedLeft (panelWidth).removeFromBottom (envelopeHeight);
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
void AudioClipEditor::paintOverChildren (juce::Graphics& g)
{
    // Sin clip: no se dejan a la vista los valores de otro clip
    if (! noClip)
        return;

    g.setColour (Colours::panel);
    g.fillRect (getLocalBounds().withWidth (panelWidth));
    g.setColour (Colours::textDim);
    g.setFont (juce::Font (Fonts::ui (12.0f)));
    g.drawFittedText (txt ("Haz clic en un clip de audio para ver aquí su warp, su modo y sus ajustes."),
                      getLocalBounds().withWidth (panelWidth).reduced (20), juce::Justification::centred, 4);
}

void AudioClipEditor::resized()
{
    auto r = getLocalBounds().withWidth (panelWidth).reduced (10, 6);

    title.setBounds (r.removeFromTop (22));
    r.removeFromTop (2);

    auto row = r.removeFromTop (26);
    warpToggle.setBounds (row.removeFromLeft (70));
    modeBox.setBounds (row);
    r.removeFromTop (4);

    // Ajustes del modo
    if (preserveBox.isVisible())
    {
        row = r.removeFromTop (24);
        preserveBox.setBounds (row.removeFromLeft (row.getWidth() / 2 + 20));
        row.removeFromLeft (4);
        loopModeBox.setBounds (row);
        r.removeFromTop (3);
    }

    for (auto [label, slider] : { std::pair<juce::Label*, juce::Slider*> { &modeLabelA, &modeSliderA }, { &modeLabelB, &modeSliderB } })
    {
        if (! slider->isVisible())
            continue;

        row = r.removeFromTop (22);
        label->setBounds (row.removeFromLeft (100));
        slider->setBounds (row);
        r.removeFromTop (2);
    }

    r.removeFromTop (2);

    row = r.removeFromTop (24);
    grooveBox.setBounds (row.removeFromLeft (row.getWidth() / 2 + 10));
    row.removeFromLeft (4);
    grooveAmount.setBounds (row);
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
    reverseToggle.setBounds (row.removeFromLeft (90));
    loopToggle.setBounds (row.removeFromLeft (70));

    // Barra de la zona de la onda
    auto tb = getLocalBounds().withTrimmedLeft (panelWidth).withHeight (toolbarHeight).reduced (6, 3);
    envelopesButton.setBounds (tb.removeFromLeft (110));
    tb.removeFromLeft (6);
    envParamBox.setBounds (tb.removeFromLeft (230));
    tb.removeFromLeft (6);
    envLoopBox.setBounds (tb.removeFromLeft (190));
    tb.removeFromLeft (16);
    nudgeLabel.setBounds (tb.removeFromLeft (70));
    nudgeLeft.setBounds (tb.removeFromLeft (30));
    tb.removeFromLeft (4);
    nudgeRight.setBounds (tb.removeFromLeft (30));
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
    auto ruler = getRulerArea();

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

    // Golpes detectados (rayitas abajo, como los transitorios grises de Ableton)
    if (auto analysis = valley::stretch::TransientCache::getInstance().get (c->getAudioFile().getFile());
        analysis != nullptr && analysis->ready.load())
    {
        for (auto& t : analysis->transients)
        {
            const double secs = (double) t.position / analysis->sampleRate;
            const double shown = c->getIsReversed() ? sourceLen - secs : secs;
            auto x = timeToX (c->getWarpTime() ? wtm.sourceTimeToWarpTime (te::TimePosition::fromSeconds (shown)).inSeconds() : shown);

            if (x < area.getX() || x > area.getRight())
                continue;

            g.setColour (Colours::textDim.withAlpha (0.35f + 0.5f * t.strength));
            const float h = 4.0f + 8.0f * t.strength;
            g.drawVerticalLine ((int) x, (float) area.getBottom() - h, (float) area.getBottom());
        }
    }

    // Marcadores de warp
    if (c->getWarpTime())
    {
        auto& markers = wtm.getMarkers();

        for (int i = 0; i < markers.size(); ++i)
        {
            auto x = timeToX (markers[i]->warpTime.inSeconds());
            g.setColour (i == dragMarker && drag == Drag::warpMarker ? Colours::text : Colours::accent);
            g.drawVerticalLine ((int) x, (float) ruler.getY(), (float) area.getBottom());

            juce::Path tri;
            tri.addTriangle (x - 6.0f, (float) ruler.getY(), x + 6.0f, (float) ruler.getY(), x, (float) ruler.getY() + 10.0f);
            g.fillPath (tri);
        }
    }

    // Inicio y fin del sample (y loop), sobre la regla, como en Ableton
    {
        auto sx = timeToX (ClipHelpers::getStartWarpSeconds (*c));
        g.setColour (Colours::play);
        g.fillRect (juce::Rectangle<float> (sx, (float) ruler.getY(), 2.0f, (float) area.getBottom() - ruler.getY()));
        juce::Path flag;
        flag.addTriangle (sx, (float) ruler.getY(), sx + 10.0f, (float) ruler.getY() + 6.0f, sx, (float) ruler.getY() + 12.0f);
        g.fillPath (flag);

        if (c->isLooping())
        {
            auto [ls, le] = ClipHelpers::getLoopWarpRange (*c);
            auto x1 = timeToX (ls), x2 = timeToX (le);
            g.setColour (Colours::accent.withAlpha (0.35f));
            g.fillRect (juce::Rectangle<float> (x1, (float) ruler.getBottom() - 7.0f, x2 - x1, 7.0f));
            g.setColour (Colours::accent);
            g.fillRect (juce::Rectangle<float> (x1, (float) ruler.getBottom() - 7.0f, 3.0f, 7.0f));
            g.fillRect (juce::Rectangle<float> (x2 - 3.0f, (float) ruler.getBottom() - 7.0f, 3.0f, 7.0f));
        }
        else
        {
            auto ex = timeToX (ClipHelpers::getEndWarpSeconds (*c));
            g.setColour (Colours::record);
            g.fillRect (juce::Rectangle<float> (ex - 2.0f, (float) ruler.getY(), 2.0f, (float) area.getBottom() - ruler.getY()));
            juce::Path endFlag;
            endFlag.addTriangle (ex, (float) ruler.getY(), ex - 10.0f, (float) ruler.getY() + 6.0f, ex, (float) ruler.getY() + 12.0f);
            g.fillPath (endFlag);
        }

        // Lo que queda fuera del clip, más oscuro
        g.setColour (juce::Colours::black.withAlpha (0.35f));

        if (sx > area.getX())
            g.fillRect (juce::Rectangle<float> ((float) area.getX(), (float) area.getY(), sx - area.getX(), (float) area.getHeight()));

        if (! c->isLooping())
        {
            auto ex = timeToX (ClipHelpers::getEndWarpSeconds (*c));

            if (ex < area.getRight())
                g.fillRect (juce::Rectangle<float> (ex, (float) area.getY(), area.getRight() - ex, (float) area.getHeight()));
        }
    }

    if (showEnvelopes())
        paintEnvelope (g);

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
    g.drawText (txt ("Doble clic: marcador de warp · Arrastrar: encajar al tempo · Clic derecho: más opciones · Ctrl + rueda: zoom"),
                getWaveArea().removeFromBottom (16).reduced (6, 0), juce::Justification::centredRight);

    // Barra de herramientas de la zona de la onda
    g.setColour (Colours::panel);
    g.fillRect (getLocalBounds().withTrimmedLeft (panelWidth).withHeight (toolbarHeight));
}

//==============================================================================
AudioClipEditor::Drag AudioClipEditor::hitRuler (juce::Point<int> p) const
{
    auto* c = getClip();

    if (c == nullptr || ! getRulerArea().contains (p))
        return Drag::none;

    auto near = [p, this] (double t) { return std::abs (timeToX (t) - (float) p.x) < 7.0f; };

    if (c->isLooping())
    {
        auto [ls, le] = ClipHelpers::getLoopWarpRange (*c);

        if (p.y >= getRulerArea().getBottom() - 9)
        {
            if (near (ls))  return Drag::loopStart;
            if (near (le))  return Drag::loopEnd;

            if (p.x > timeToX (ls) && p.x < timeToX (le))
                return Drag::loopMove;
        }
    }

    if (near (ClipHelpers::getStartWarpSeconds (*c)))
        return Drag::start;

    if (! c->isLooping() && near (ClipHelpers::getEndWarpSeconds (*c)))
        return Drag::end;

    return Drag::none;
}

void AudioClipEditor::mouseDown (const juce::MouseEvent& e)
{
    if (onActivated)
        onActivated();

    drag = Drag::none;
    dragMarker = -1;
    dragEnvPoint = -1;
    auto* c = getClip();
    auto pos = e.getPosition();

    if (c == nullptr)
        return;

    // Regla: inicio, fin y loop
    auto rulerHit = hitRuler (pos);

    if (rulerHit != Drag::none)
    {
        drag = rulerHit;
        beginTransaction (txt ("Inicio, fin o loop del clip"));

        if (drag == Drag::loopMove)
            dragOffset = xToTime ((float) e.x) - ClipHelpers::getLoopWarpRange (*c).first;

        return;
    }

    // Envolventes
    if (showEnvelopes() && getEnvelopeArea().contains (pos))
    {
        if (auto* p = getEnvParam())
        {
            // Alt + arrastrar un tramo: curvarlo
            if (e.mods.isAltDown() && envPointAt (pos) < 0)
            {
                auto& curve = p->getCurve();
                curveIndex = AutomationCurves::segmentAt (curve, ClipHelpers::warpSecondsToEditTime (*c, juce::jmax (0.0, xToTime ((float) e.x))));

                if (AutomationCurves::canBend (curve, curveIndex))
                {
                    beginTransaction (txt ("Curvar envolvente"));
                    curveStart = curve.getPointCurve (curveIndex);
                    curveStartY = e.y;
                    drag = Drag::envCurve;
                }

                repaint();
                return;
            }

            beginTransaction (txt ("Envolvente del clip"));
            dragEnvPoint = envPointAt (pos);

            if (dragEnvPoint < 0)
            {
                auto t = ClipHelpers::warpSecondsToEditTime (*c, juce::jmax (0.0, xToTime ((float) e.x)));
                dragEnvPoint = p->getCurve().addPoint (t, yToEnvValue (*p, (float) e.y), 0.0f, &audio.getEdit().getUndoManager());
            }

            drag = Drag::envPoint;
            repaint();
        }

        return;
    }

    if (! getWaveArea().contains (pos))
        return;

    if (e.mods.isPopupMenu())
    {
        showContextMenu (juce::jmax (0.0, xToTime ((float) e.x)));
        return;
    }

    if (c->getWarpTime())
    {
        dragMarker = markerAt (pos);

        if (dragMarker >= 0)
        {
            drag = Drag::warpMarker;
            beginTransaction (txt ("Mover marcador de warp"));
        }
    }
}

void AudioClipEditor::mouseDrag (const juce::MouseEvent& e)
{
    auto* c = getClip();

    if (c == nullptr || drag == Drag::none)
        return;

    auto t = juce::jmax (0.0, xToTime ((float) e.x));
    auto snap = getSnapSeconds();
    auto snapped = [snap, &e] (double v) { return snap > 0.0 && ! e.mods.isCtrlDown() ? std::round (v / snap) * snap : v; };

    switch (drag)
    {
        case Drag::warpMarker:
            c->getWarpTimeManager().moveMarker (dragMarker, te::TimePosition::fromSeconds (snapped (t)));
            break;

        case Drag::start:
            ClipHelpers::setStartWarpSeconds (*c, snapped (t));
            break;

        case Drag::end:
            ClipHelpers::setEndWarpSeconds (*c, snapped (t));
            break;

        case Drag::loopStart:
        {
            auto [ls, le] = ClipHelpers::getLoopWarpRange (*c);
            juce::ignoreUnused (ls);
            ClipHelpers::setLoopWarpRange (*c, snapped (t), le);
            break;
        }

        case Drag::loopEnd:
        {
            auto [ls, le] = ClipHelpers::getLoopWarpRange (*c);
            juce::ignoreUnused (le);
            ClipHelpers::setLoopWarpRange (*c, ls, snapped (t));
            break;
        }

        case Drag::loopMove:
        {
            auto [ls, le] = ClipHelpers::getLoopWarpRange (*c);
            auto len = le - ls;
            auto newStart = juce::jmax (0.0, snapped (t - dragOffset));
            ClipHelpers::setLoopWarpRange (*c, newStart, newStart + len);
            break;
        }

        case Drag::envCurve:
            if (auto* p = getEnvParam(); p != nullptr && AutomationCurves::canBend (p->getCurve(), curveIndex))
            {
                const auto dyUp = (float) (curveStartY - e.y) / (float) juce::jmax (1, getEnvelopeArea().getHeight());
                p->getCurve().setCurveValue (curveIndex, AutomationCurves::bend (p->getCurve(), curveIndex, curveStart, dyUp),
                                             &audio.getEdit().getUndoManager());
            }
            break;

        case Drag::envPoint:
            if (auto* p = getEnvParam(); p != nullptr && dragEnvPoint >= 0)
            {
                auto time = ClipHelpers::warpSecondsToEditTime (*c, snapped (t));
                dragEnvPoint = p->getCurve().movePoint (dragEnvPoint, time, yToEnvValue (*p, (float) e.y),
                                                        p->getValueRange(), false, &audio.getEdit().getUndoManager());
            }
            break;

        case Drag::none:
        default:
            break;
    }

    repaint();
}

void AudioClipEditor::mouseUp (const juce::MouseEvent&)
{
    if (drag == Drag::envPoint || drag == Drag::envCurve)
    {
        // Desligada: lo editado pasa al patrón y se vuelve a repetir
        applyEnvelopeLoops (drag == Drag::envPoint ? dragEnvPoint : -1);

        if (auto* c = getClip())
            if (auto* track = dynamic_cast<te::AudioTrack*> (c->getTrack()))
                if (auto* p = getEnvParam())
                    audio.normaliseClipEnvelopes (*track, *p);
    }

    drag = Drag::none;
    dragMarker = -1;
    dragEnvPoint = -1;
    repaint();
}

void AudioClipEditor::mouseMove (const juce::MouseEvent& e)
{
    auto* c = getClip();
    auto pos = e.getPosition();

    if (c == nullptr)
    {
        setMouseCursor (juce::MouseCursor::NormalCursor);
        return;
    }

    auto r = hitRuler (pos);

    if (r == Drag::loopMove)
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    else if (r != Drag::none)
        setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    else if (showEnvelopes() && getEnvelopeArea().contains (pos) && envPointAt (pos) >= 0)
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    else if (c->getWarpTime() && getWaveArea().contains (pos) && markerAt (pos) >= 0)
        setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    else
        setMouseCursor (juce::MouseCursor::NormalCursor);
}

void AudioClipEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    auto* c = getClip();
    auto pos = e.getPosition();

    if (c == nullptr)
        return;

    if (showEnvelopes() && getEnvelopeArea().contains (pos))
    {
        if (auto* p = getEnvParam())
        {
            auto i = envPointAt (pos);

            if (i >= 0)
            {
                beginTransaction (txt ("Borrar punto"));
                p->getCurve().removePoint (i, &audio.getEdit().getUndoManager());
                applyEnvelopeLoops();
            }
            else if (e.mods.isAltDown())
            {
                // Alt + doble clic en un tramo: recto otra vez
                auto seg = AutomationCurves::segmentAt (p->getCurve(), ClipHelpers::warpSecondsToEditTime (*c, juce::jmax (0.0, xToTime ((float) e.x))));

                if (seg >= 0)
                {
                    beginTransaction (txt ("Enderezar envolvente"));
                    p->getCurve().setCurveValue (seg, 0.0f, &audio.getEdit().getUndoManager());
                }
            }
        }

        repaint();
        return;
    }

    if (! getWaveArea().contains (pos))
        return;

    auto& wtm = c->getWarpTimeManager();
    auto existing = c->getWarpTime() ? markerAt (pos) : -1;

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

void AudioClipEditor::showContextMenu (double warpSeconds)
{
    juce::PopupMenu m;
    m.addItem (1, txt ("Warp desde aquí (recto)"));
    m.addItem (2, txt ("Poner marcador de warp aquí"));

    juce::PopupMenu bars;

    for (int b : { 1, 2, 4, 8, 16 })
        bars.addItem (100 + b, juce::String (b) + (b == 1 ? txt (" compás") : txt (" compases")));

    m.addSubMenu (txt ("Warp como loop de…"), bars);
    m.addSeparator();
    m.addItem (3, txt ("Cuantizar marcadores de warp (1/16)"));
    m.addItem (4, txt ("Quitar marcadores de warp"));
    m.addSeparator();
    m.addItem (5, txt ("Poner el inicio del sample aquí"));
    m.addItem (6, txt ("Poner el final del clip aquí"));

    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [this, warpSeconds] (int r)
    {
        auto* c = getClip();

        if (c == nullptr || r == 0)
            return;

        beginTransaction (txt ("Warp"));

        switch (r)
        {
            case 1: c->setAutoTempo (true); ClipHelpers::warpStraightFrom (*c, warpSeconds); break;
            case 2:
            {
                c->setAutoTempo (true);
                c->setWarpTime (true);
                auto& wtm = c->getWarpTimeManager();
                wtm.insertMarker (te::WarpMarker (wtm.warpTimeToSourceTime (te::TimePosition::fromSeconds (warpSeconds)),
                                                  te::TimePosition::fromSeconds (warpSeconds)));
                break;
            }
            case 3: ClipHelpers::quantiseWarpMarkers (*c); break;
            case 4: c->getWarpTimeManager().removeAllMarkers(); c->setWarpTime (false); break;
            case 5: ClipHelpers::setStartWarpSeconds (*c, warpSeconds); break;
            case 6: ClipHelpers::setEndWarpSeconds (*c, warpSeconds); break;
            default:
                if (r > 100)
                    ClipHelpers::warpAsBarLoop (*c, r - 100);
                break;
        }

        refreshControls();
        repaint();
    });
}

//==============================================================================
void AudioClipEditor::refreshEnvelopeParams()
{
    auto previous = envParamBox.getText();
    envParamBox.clear (juce::dontSendNotification);
    envParams.clear();

    auto* c = getClip();
    auto* track = c != nullptr ? dynamic_cast<te::AudioTrack*> (c->getTrack()) : nullptr;

    if (track == nullptr)
        return;

    auto names = [] (te::Plugin& p, te::AutomatableParameter& param) -> juce::String
    {
        auto role = p.state.getProperty ("valleyRole").toString();

        if (role == "clipGain")
            return param.paramID == "pan" ? txt ("Clip: panorama") : txt ("Clip: ganancia");

        if (role == "clipPitch")
            return txt ("Clip: transposición");

        if (dynamic_cast<te::VolumeAndPanPlugin*> (&p) != nullptr)
            return param.paramID == "pan" ? txt ("Pista: panorama") : txt ("Pista: volumen");

        return p.getName() + ": " + param.getParameterName();
    };

    for (auto* p : track->pluginList.getPlugins())
    {
        for (auto* param : p->getAutomatableParameters())
        {
            // Del PitchShift solo interesan los semitonos
            if (p->state.getProperty ("valleyRole").toString() == "clipPitch" && param->paramID != "semitones up")
                continue;

            envParams.add (param);
            envParamBox.addItem (names (*p, *param), envParams.size());
        }
    }

    int selectedId = 1;

    for (int i = 0; i < envParams.size(); ++i)
        if (envParamBox.getItemText (i) == previous)
            selectedId = i + 1;

    envParamBox.setSelectedId (selectedId, juce::dontSendNotification);
}

te::AutomatableParameter* AudioClipEditor::getEnvParam() const
{
    auto id = envParamBox.getSelectedId();
    return juce::isPositiveAndBelow (id - 1, envParams.size()) ? envParams[id - 1].get() : nullptr;
}

float AudioClipEditor::envValueToY (te::AutomatableParameter& p, float value) const
{
    auto area = getEnvelopeArea().reduced (0, 10);
    auto r = p.getValueRange();
    auto norm = r.getLength() > 0.0f ? (value - r.getStart()) / r.getLength() : 0.0f;
    return area.getBottom() - juce::jlimit (0.0f, 1.0f, norm) * area.getHeight();
}

float AudioClipEditor::yToEnvValue (te::AutomatableParameter& p, float y) const
{
    auto area = getEnvelopeArea().reduced (0, 10);
    auto norm = juce::jlimit (0.0f, 1.0f, (area.getBottom() - y) / (float) juce::jmax (1, area.getHeight()));
    auto r = p.getValueRange();
    return r.getStart() + norm * r.getLength();
}

int AudioClipEditor::envPointAt (juce::Point<int> pos) const
{
    auto* p = getEnvParam();
    auto* c = getClip();

    if (p == nullptr || c == nullptr)
        return -1;

    auto& curve = p->getCurve();

    for (int i = curve.getNumPoints(); --i >= 0;)
    {
        auto x = timeToX (ClipHelpers::editTimeToWarpSeconds (*c, curve.getPointTime (i)));
        auto y = envValueToY (*p, curve.getPointValue (i));

        if (juce::Point<float> (x, y).getDistanceFrom (pos.toFloat()) < 7.0f)
            return i;
    }

    return -1;
}

void AudioClipEditor::paintEnvelope (juce::Graphics& g)
{
    auto area = getEnvelopeArea();
    auto* c = getClip();
    auto* p = getEnvParam();

    juce::Graphics::ScopedSaveState s (g);
    g.reduceClipRegion (area);
    g.setColour (Colours::background.darker (0.35f));
    g.fillRect (area);
    g.setColour (Colours::outline);
    g.drawHorizontalLine (area.getY(), (float) area.getX(), (float) area.getRight());

    if (c == nullptr || p == nullptr)
        return;

    // Desligada: dónde empieza cada repetición del patrón
    if (const double L = ClipHelpers::getEnvelopeLoopBeats (*c); L > 0.0)
    {
        auto& ts = audio.getEdit().tempoSequence;
        const double bs = ts.toBeats (c->getPosition().getStart()).inBeats();
        const double be = ts.toBeats (c->getPosition().getEnd()).inBeats();

        for (int k = 0; bs + k * L < be; ++k)
        {
            const auto x = timeToX (ClipHelpers::editTimeToWarpSeconds (*c, ts.toTime (te::BeatPosition::fromBeats (bs + k * L))));
            g.setColour (k == 0 ? Colours::accent.withAlpha (0.12f) : Colours::outline);

            if (k == 0)
            {
                const auto x2 = timeToX (ClipHelpers::editTimeToWarpSeconds (*c, ts.toTime (te::BeatPosition::fromBeats (bs + L))));
                g.fillRect (juce::Rectangle<float> (x, (float) area.getY(), x2 - x, (float) area.getHeight()));
            }
            else
            {
                g.drawVerticalLine ((int) x, (float) area.getY(), (float) area.getBottom());
            }
        }
    }

    auto& curve = p->getCurve();
    auto clipStart = ClipHelpers::getStartWarpSeconds (*c);
    auto clipEnd = c->isLooping() ? ClipHelpers::getLoopWarpRange (*c).second : ClipHelpers::getEndWarpSeconds (*c);

    if (curve.getNumPoints() == 0)
    {
        auto y = envValueToY (*p, p->getCurrentValue());
        float dashes[] = { 4.0f, 4.0f };
        g.setColour (Colours::accent.withAlpha (0.5f));
        g.drawDashedLine ({ timeToX (clipStart), y, timeToX (clipEnd), y }, dashes, 2, 1.0f);
        g.setColour (Colours::textDim);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (txt ("Clic para dibujar la envolvente · ") + p->getCurrentValueAsStringWithLabel(),
                    area.reduced (8, 4), juce::Justification::topLeft);
        return;
    }

    // Curva dentro del clip
    juce::Path path;
    bool started = false;
    auto x0 = juce::jmax ((float) area.getX(), timeToX (clipStart));
    auto x1 = juce::jmin ((float) area.getRight(), timeToX (clipEnd));

    for (float x = x0; x <= x1; x += 2.0f)
    {
        auto t = ClipHelpers::warpSecondsToEditTime (*c, xToTime (x));
        auto y = envValueToY (*p, curve.getValueAt (t, p->getCurrentValue()));

        if (! started)  { path.startNewSubPath (x, y); started = true; }
        else            path.lineTo (x, y);
    }

    g.setColour (Colours::accent);
    g.strokePath (path, juce::PathStrokeType (1.6f));

    for (int i = 0; i < curve.getNumPoints(); ++i)
    {
        auto x = timeToX (ClipHelpers::editTimeToWarpSeconds (*c, curve.getPointTime (i)));
        auto y = envValueToY (*p, curve.getPointValue (i));

        if (x < area.getX() - 5 || x > area.getRight() + 5)
            continue;

        g.setColour (i == dragEnvPoint ? Colours::text : Colours::accent);
        g.fillEllipse (x - 4.0f, y - 4.0f, 8.0f, 8.0f);
    }

    if (drag == Drag::envPoint && dragEnvPoint >= 0)
    {
        g.setColour (Colours::text);
        g.setFont (juce::FontOptions (12.0f));
        g.drawText (p->valueToString (curve.getPointValue (dragEnvPoint)) + " " + p->getLabel(),
                    area.reduced (8, 4), juce::Justification::topRight);
    }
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
        {
            refreshControls();

            // Si el clip cambia de largo, las repeticiones de la envolvente desligada llegan hasta el final
            const double len = c->getLengthInBeats().inBeats();

            if (std::abs (len - lastClipLengthBeats) > 1.0e-6)
            {
                if (lastClipLengthBeats > 0.0)
                    applyEnvelopeLoops();

                lastClipLengthBeats = len;
            }
        }

        if (audio.getTransport().isPlaying() || drag != Drag::none)
            repaint();
    }
}

}
