#include "DeviceRack.h"
#include "PluginWindow.h"
#include "Icons.h"
#include "Engine/Effects/Effects.h"

namespace valley
{
namespace
{
    //==============================================================================
    /** Control de un parámetro: mando giratorio, desplegable o interruptor. */
    struct ParamControl  : public juce::Component
    {
        ParamControl (AudioEngine& a, te::AutomatableParameter::Ptr p, const juce::String& title, const fx::ParamSpec* spec)
            : audio (a), param (p)
        {
            kind = spec == nullptr ? Kind::knob
                 : spec->unit == fx::Unit::choice ? Kind::choice
                 : spec->unit == fx::Unit::toggle ? Kind::toggle : Kind::knob;

            name.setText (title, juce::dontSendNotification);
            name.setJustificationType (juce::Justification::centred);
            name.setFont (juce::FontOptions (12.0f));
            name.setColour (juce::Label::textColourId, Colours::textDim);
            name.setMinimumHorizontalScale (0.7f);
            addAndMakeVisible (name);

            if (kind == Kind::knob)
            {
                slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
                slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
                slider.setRange (0.0, 1.0);
                slider.setMouseClickGrabsKeyboardFocus (false);
                slider.setWantsKeyboardFocus (false);

                if (auto def = param->getDefaultValue())
                    slider.setDoubleClickReturnValue (true, param->valueRange.convertTo0to1 (*def));

                slider.onDragStart = [this]
                {
                    param->getEdit().getUndoManager().beginNewTransaction (param->getParameterName());
                    audio.beginParameterGesture (*param);   // último parámetro tocado + grabación
                };
                slider.onDragEnd = [this] { audio.endParameterGesture (*param); };
                slider.onValueChange = [this]
                {
                    param->setNormalisedParameter ((float) slider.getValue(), juce::sendNotificationSync);
                    updateText();
                };
                slider.onRightClick = [this] (const juce::MouseEvent&)
                {
                    juce::PopupMenu m;
                    m.addItem (1, txt ("Valor por defecto"), param->getDefaultValue().has_value());
                    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (slider), [this] (int r)
                    {
                        if (r == 1)
                            if (auto def = param->getDefaultValue())
                                setValue (*def);
                    });
                };

                addAndMakeVisible (slider);
                value.setJustificationType (juce::Justification::centred);
                value.setFont (juce::FontOptions (12.0f));
                addAndMakeVisible (value);
            }
            else if (kind == Kind::choice)
            {
                for (int i = 0; i < spec->choices.size(); ++i)
                    box.addItem (spec->choices[i], i + 1);

                box.setWantsKeyboardFocus (false);
                box.onChange = [this] { setValue ((float) (box.getSelectedId() - 1)); };
                addAndMakeVisible (box);
            }
            else
            {
                toggle.setButtonText (title);
                toggle.setClickingTogglesState (true);
                toggle.setWantsKeyboardFocus (false);
                toggle.setColour (juce::TextButton::buttonOnColourId, Colours::accent);
                toggle.onClick = [this] { setValue (toggle.getToggleState() ? 1.0f : 0.0f); };
                addAndMakeVisible (toggle);
                name.setVisible (false);
            }

            sync (true);
        }

        int getPreferredWidth() const   { return kind == Kind::choice ? 104 : (kind == Kind::toggle ? 78 : 70); }

        void setValue (float v)
        {
            param->getEdit().getUndoManager().beginNewTransaction (param->getParameterName());
            audio.beginParameterGesture (*param);
            param->setParameter (v, juce::sendNotificationSync);
            audio.endParameterGesture (*param);
            sync (true);
        }

        void updateText()
        {
            value.setText (param->getCurrentValueAsStringWithLabel(), juce::dontSendNotification);
        }

        /** Si el parámetro cambia desde fuera (automatización, otro control), se refleja. */
        void sync (bool force = false)
        {
            if (kind == Kind::knob)
            {
                const auto v = (double) param->getCurrentNormalisedValue();

                if (force || (std::abs (v - slider.getValue()) > 1.0e-4 && ! slider.isMouseButtonDown()))
                {
                    slider.setValue (v, juce::dontSendNotification);
                    updateText();
                }
            }
            else if (kind == Kind::choice)
            {
                const int id = juce::roundToInt (param->getCurrentValue()) + 1;

                if (box.getSelectedId() != id)
                    box.setSelectedId (id, juce::dontSendNotification);
            }
            else
            {
                const bool on = param->getCurrentValue() >= 0.5f;

                if (toggle.getToggleState() != on)
                    toggle.setToggleState (on, juce::dontSendNotification);
            }
        }

        void resized() override
        {
            auto r = getLocalBounds();

            if (kind == Kind::knob)
            {
                name.setBounds (r.removeFromTop (16));
                value.setBounds (r.removeFromBottom (16));
                slider.setBounds (r);
            }
            else if (kind == Kind::choice)
            {
                name.setBounds (r.removeFromTop (16));
                box.setBounds (r.removeFromTop (26).reduced (2, 0));
            }
            else
            {
                toggle.setBounds (r.withSizeKeepingCentre (r.getWidth() - 6, 26));
            }
        }

        enum class Kind { knob, choice, toggle };
        Kind kind = Kind::knob;
        AudioEngine& audio;
        te::AutomatableParameter::Ptr param;
        ValleySlider slider;
        juce::ComboBox box;
        juce::TextButton toggle;
        juce::Label name, value;
    };

    //==============================================================================
    /** Pantalla del afinador: nota, desviación en cents y aguja. */
    struct TunerDisplay  : public juce::Component
    {
        explicit TunerDisplay (te::Plugin& p)  : plugin (&p) {}

        void refresh()
        {
            if (plugin == nullptr)
                return;

            auto r = fx::readTuner (*plugin);

            if (r.valid)
            {
                reading = r;
                shownCents += (r.cents - shownCents) * 0.5;
                lastValid = juce::Time::getMillisecondCounter();
            }
            else if (juce::Time::getMillisecondCounter() - lastValid > 1500)
            {
                reading.valid = false;
            }

            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (4.0f);
            g.setColour (Colours::background);
            g.fillRoundedRectangle (r, 5.0f);

            const bool inTune = reading.valid && std::abs (shownCents) < 3.0;
            auto top = r.removeFromTop (r.getHeight() * 0.55f);
            g.setColour (reading.valid ? (inTune ? Colours::play : Colours::text) : Colours::textDim);
            g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
            g.drawText (reading.valid ? fx::noteName (reading.midiNote) : juce::String ("--"), top, juce::Justification::centred);

            // Escala de -50 a +50 cents
            auto scale = r.reduced (10.0f, 4.0f);
            const float cy = scale.getCentreY();
            g.setColour (Colours::outline);
            g.drawHorizontalLine ((int) cy, scale.getX(), scale.getRight());

            for (int c = -50; c <= 50; c += 10)
            {
                const float x = scale.getX() + scale.getWidth() * (float) (c + 50) / 100.0f;
                g.drawVerticalLine ((int) x, cy - (c == 0 ? 8.0f : 4.0f), cy + (c == 0 ? 8.0f : 4.0f));
            }

            if (reading.valid)
            {
                const float x = scale.getX() + scale.getWidth() * (float) (juce::jlimit (-50.0, 50.0, shownCents) + 50.0) / 100.0f;
                g.setColour (inTune ? Colours::play : Colours::accent);
                g.fillRoundedRectangle (x - 2.0f, cy - 10.0f, 4.0f, 20.0f, 2.0f);
                g.setFont (juce::FontOptions (11.0f));
                g.setColour (Colours::textDim);
                g.drawText (juce::String (shownCents >= 0.0 ? "+" : "") + juce::String (shownCents, 1) + " cents  ·  "
                                + juce::String (reading.frequency, 1) + " Hz",
                            scale.withY (cy + 10.0f).withHeight (14.0f), juce::Justification::centred);
            }
        }

        te::Plugin* plugin;
        fx::TunerReading reading;
        double shownCents = 0.0;
        juce::uint32 lastValid = 0;
    };

    /** Parámetros del instrumento que se muestran como mandos. */
    const std::pair<const char*, const char*> instrumentParams[] = {
        { "filterFreq",      "Corte" },
        { "filterResonance", "Resonancia" },
        { "ampAttack",       "Ataque" },
        { "ampDecay",        "Caída" },
        { "ampSustain",      "Sostén" },
        { "ampRelease",      "Liberación" },
        { "reverbMix",       "Reverb" },
        { "masterLevel",     "Volumen" }
    };
}

//==============================================================================
/** Caja de un dispositivo: barra de título y sus controles. */
struct DeviceRack::Box  : public juce::Component
{
    Box (DeviceRack& o, te::Plugin& p, bool isEffect)  : owner (o), plugin (&p), effect (isEffect)
    {
        external = dynamic_cast<te::ExternalPlugin*> (&p);
        title.setText (effect ? p.getName() : txt ("Instrumento · ") + p.getName(), juce::dontSendNotification);
        title.setFont (juce::Font (Fonts::ui (12.0f, true)));
        title.setColour (juce::Label::textColourId, Colours::text);
        title.setMinimumHorizontalScale (0.6f);
        title.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (title);

        if (external != nullptr)
        {
            open.setTooltip (txt ("Abrir la ventana del plugin"));
            open.onClick = [this] { plugin->showWindowExplicitly(); };
            open.setWantsKeyboardFocus (false);
            addAndMakeVisible (open);

            const bool missing = external->isMissing() || external->getAudioPluginInstance() == nullptr;
            open.setEnabled (! missing);
            auto err = external->getLoadError();
            info.setText (missing ? txt ("No encontrado en este ordenador.") + (err.isNotEmpty() ? "\n" + err : juce::String())
                                    + txt ("\nSus ajustes se conservan: si vuelves a instalarlo, sonará igual.")
                                  : juce::String (p.getAutomatableParameters().size()) + txt (" parámetros. Ábrelo y mueve un mando: ")
                                    + txt ("quedará como «último tocado» para automatizarlo.")
                                    + (external->getLatencySeconds() > 0.0
                                         ? juce::String::formatted ("\nLatencia %.1f ms (compensada)", external->getLatencySeconds() * 1000.0)
                                         : juce::String()),
                          juce::dontSendNotification);
            info.setFont (juce::FontOptions (12.0f));
            info.setColour (juce::Label::textColourId, missing ? juce::Colour (0xffe06c5a) : Colours::textDim);
            info.setJustificationType (juce::Justification::topLeft);
            addAndMakeVisible (info);
        }

        if (! effect)
        {
            change.setTooltip (txt ("Cambiar el instrumento (el de Valley S. o un plugin)"));
            change.setWantsKeyboardFocus (false);
            change.onClick = [this] { owner.showInstrumentMenu (change); };
            addAndMakeVisible (change);
        }

        if (effect)
        {
            power.setClickingTogglesState (true);
            power.setToggleState (p.isEnabled(), juce::dontSendNotification);
            power.setTooltip (txt ("Encender o apagar el efecto"));
            power.onClick = [this]
            {
                plugin->getUndoManager()->beginNewTransaction (txt ("Encender o apagar efecto"));
                plugin->setEnabled (power.getToggleState());
                repaint();
            };

            left.setTooltip (txt ("Mover a la izquierda"));
            right.setTooltip (txt ("Mover a la derecha"));
            remove.setTooltip (txt ("Quitar el efecto"));
            left.onClick   = [this] { auto& a = owner.audio; te::Plugin::Ptr p (plugin); juce::MessageManager::callAsync ([&a, p] { a.moveEffect (*p, -1); }); };
            right.onClick  = [this] { auto& a = owner.audio; te::Plugin::Ptr p (plugin); juce::MessageManager::callAsync ([&a, p] { a.moveEffect (*p, 1); }); };
            remove.onClick = [this] { auto& a = owner.audio; te::Plugin::Ptr p (plugin); juce::MessageManager::callAsync ([&a, p] { a.removeEffect (*p); }); };

            for (auto* b : { &power, &left, &right, &remove })
            {
                b->setWantsKeyboardFocus (false);
                addAndMakeVisible (b);
            }

            if (auto* e = dynamic_cast<fx::Effect*> (&p))
            {
                if (fx::isTuner (p))
                {
                    tuner = std::make_unique<TunerDisplay> (p);
                    addAndMakeVisible (*tuner);
                }

                for (int i = 0; i < e->getNumParams(); ++i)
                    addAndMakeVisible (controls.add (new ParamControl (owner.audio, &e->getParam (i), e->getSpecs()[(size_t) i].name,
                                                                       &e->getSpecs()[(size_t) i])));
            }
        }
        else
        {
            auto params = p.getAutomatableParameters();

            for (auto& [id, name] : instrumentParams)
                for (auto* param : params)
                    if (param->paramID == id)
                        addAndMakeVisible (controls.add (new ParamControl (owner.audio, param, txt (name), nullptr)));
        }
    }

    // Plegado (como en Ableton): doble clic en la cabecera deja la caja en una franja estrecha
    bool isFolded() const   { return (bool) plugin->state.getProperty ("valleyFolded", false); }

    void setFolded (bool f)
    {
        plugin->state.setProperty ("valleyFolded", f, nullptr);
        resized();
        repaint();
        owner.layoutBoxes();
    }

    int getPreferredWidth() const
    {
        if (isFolded())
            return 30;

        if (external != nullptr)
            return 300;

        int w = 16 + (tuner != nullptr ? 220 : 0);

        for (auto* c : controls)
            w += c->getPreferredWidth();

        return juce::jmax (effect ? 200 : 160, w);
    }

    void paint (juce::Graphics& g) override
    {
        // Caja como en la maqueta: cuerpo S2, cabecera S3 de 30 px, borde fino y radio 4
        auto r = getLocalBounds().toFloat();
        g.setColour (Colours::panelLight);
        g.fillRoundedRectangle (r, 4.0f);

        {
            juce::Graphics::ScopedSaveState ss (g);
            juce::Path shape;
            shape.addRoundedRectangle (r, 4.0f);
            g.reduceClipRegion (shape);
            g.setColour (Colours::panelHi);
            g.fillRect (r.withHeight (30.0f));
            g.setColour (Colours::line);
            g.fillRect (r.getX(), 30.0f, r.getWidth(), 1.0f);
        }

        const bool on = ! effect || plugin->isEnabled();
        g.setColour (on ? Colours::outline : Colours::line);
        g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);

        if (! effect)
        {
            g.setColour (Colours::accentAlt);
            g.fillRect (1.0f, 9.0f, 2.0f, 12.0f);
        }

        if (! on)
        {
            g.setColour (Colours::background.withAlpha (0.45f));
            g.fillRoundedRectangle (r.withTrimmedTop (31.0f), 4.0f);
        }

        // Plegada: el nombre en vertical
        if (isFolded())
        {
            juce::Graphics::ScopedSaveState ss (g);
            const float cx = r.getCentreX(), top = 38.0f;
            g.addTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::halfPi, cx, top));
            g.setColour (on ? Colours::text : Colours::textDim);
            g.setFont (juce::Font (Fonts::ui (11.5f, true)));
            g.drawText (title.getText(), juce::Rectangle<float> (cx, top - 8.0f, r.getHeight() - 46.0f, 16.0f),
                        juce::Justification::centredLeft, true);
        }
    }

    void resized() override
    {
        const bool folded = isFolded();

        for (juce::Component* c : { (juce::Component*) &title, (juce::Component*) &left, (juce::Component*) &right,
                                    (juce::Component*) &remove, (juce::Component*) &info })
            c->setVisible (! folded && (c != &left && c != &right && c != &remove ? true : effect)
                            && (c != &info || external != nullptr));

        open.setVisible (! folded && external != nullptr);
        change.setVisible (! folded && ! effect);

        for (auto* c : controls)
            c->setVisible (! folded);

        if (tuner != nullptr)
            tuner->setVisible (! folded);

        if (folded)
        {
            if (effect)
                power.setBounds (6, 6, 18, 18);

            return;
        }

        auto r = getLocalBounds().reduced (8, 0);
        auto bar = r.removeFromTop (30).reduced (0, 6);

        if (effect)
        {
            power.setBounds (bar.removeFromLeft (18));
            bar.removeFromLeft (6);
            remove.setBounds (bar.removeFromRight (18));
            bar.removeFromRight (2);
            right.setBounds (bar.removeFromRight (18));
            bar.removeFromRight (2);
            left.setBounds (bar.removeFromRight (18));
            bar.removeFromRight (4);
        }
        else
        {
            bar.removeFromLeft (4);
            change.setBounds (bar.removeFromRight (62));
            bar.removeFromRight (4);
        }

        if (external != nullptr)
        {
            open.setBounds (bar.removeFromRight (48));
            bar.removeFromRight (4);
        }

        title.setBounds (bar);
        r.removeFromTop (8);
        auto row = r.withHeight (juce::jmin (r.getHeight(), 96));

        if (tuner != nullptr)
            tuner->setBounds (row.removeFromLeft (220));

        if (external != nullptr)
            info.setBounds (r);

        for (auto* c : controls)
            c->setBounds (row.removeFromLeft (c->getPreferredWidth()));
    }

    void sync()
    {
        for (auto* c : controls)
            c->sync();

        if (effect && power.getToggleState() != plugin->isEnabled())
        {
            power.setToggleState (plugin->isEnabled(), juce::dontSendNotification);
            repaint();
        }

        if (tuner != nullptr)
            tuner->refresh();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        // En la cabecera (o plegada): plegar / desplegar. En el cuerpo de un plugin: abrir su ventana
        if (e.y < 30 || isFolded())
            return setFolded (! isFolded());

        if (open.isEnabled() && external != nullptr)
            plugin->showWindowExplicitly();
    }

    DeviceRack& owner;
    te::Plugin::Ptr plugin;
    bool effect;
    te::ExternalPlugin* external = nullptr;
    juce::Label title, info;
    Icons::IconButton power { "power", {}, Colours::accent }, left { "left", {} }, right { "right", {} }, remove { "close", {} };
    juce::TextButton open { "Abrir" }, change { "Cambiar" };
    juce::OwnedArray<ParamControl> controls;
    std::unique_ptr<TunerDisplay> tuner;
};

//==============================================================================
DeviceRack::DeviceRack (AudioEngine& a)  : audio (a)
{
    header.setFont (juce::Font (Fonts::ui (11.0f, true)));
    header.setColour (juce::Label::textColourId, Colours::textDim);
    addAndMakeVisible (header);

    addButton.setTooltip (txt ("Añadir un efecto (va antes del fader)"));
    addButton.setWantsKeyboardFocus (false);
    addButton.onClick = [this] { showAddMenu(); };
    addAndMakeVisible (addButton);

    backButton.setButtonText (txt ("Ver la pista"));
    backButton.setTooltip (txt ("Volver a los dispositivos de la pista seleccionada"));
    backButton.setWantsKeyboardFocus (false);
    backButton.onClick = [this] { showMaster (false); };
    addChildComponent (backButton);

    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (false, true);
    addAndMakeVisible (viewport);

    rebuild();
    startTimerHz (15);
}

DeviceRack::~DeviceRack()
{
    stopTimer();
}

void DeviceRack::clear()
{
    boxes.clear();
}

void DeviceRack::showMaster (bool m)
{
    master = m;
    rebuild();
}

te::PluginList* DeviceRack::getTargetList()
{
    if (master)
        return &audio.getMasterPlugins();

    if (auto* t = audio.getSelectedTrack())
        return &t->pluginList;

    return nullptr;
}

void DeviceRack::rebuild()
{
    boxes.clear();
    backButton.setVisible (master);

    auto* list = getTargetList();
    auto* track = audio.getSelectedTrack();

    if (master)
        header.setText (txt ("Máster · efectos de la salida general"), juce::dontSendNotification);
    else if (track != nullptr)
    {
        const auto kind = AudioEngine::getTrackKind (*track);
        header.setText (track->getName() + (kind == AudioEngine::TrackKind::audio ? txt ("  ·  pista de audio")
                                            : kind == AudioEngine::TrackKind::aux ? txt ("  ·  Aux (") + audio.getBusName (AudioEngine::getAuxBus (*track)) + ")"
                                            : kind == AudioEngine::TrackKind::stack ? txt ("  ·  Track Stack")
                                                                                    : juce::String()),
                        juce::dontSendNotification);
    }
    else
        header.setText ({}, juce::dontSendNotification);

    if (list != nullptr)
    {
        if (! master && track != nullptr)
            if (auto* inst = AudioEngine::getInstrumentOf (*track))
                content.addAndMakeVisible (boxes.add (new Box (*this, *inst, false)));

        for (auto* e : AudioEngine::getEffects (*list))
            content.addAndMakeVisible (boxes.add (new Box (*this, *e, true)));
    }

    addButton.setEnabled (list != nullptr);
    resized();
}

namespace
{
    constexpr int externalBase = 1000, scanItem = 999, valleySynthItem = 998;

    /** Plugins agrupados por fabricante (ids externalBase + índice). */
    juce::PopupMenu externalMenu (const juce::Array<juce::PluginDescription>& list)
    {
        juce::PopupMenu m;

        if (list.isEmpty())
        {
            m.addItem (-1, txt ("(ninguno todavía: busca tus plugins)"), false);
            return m;
        }

        juce::PopupMenu sub;
        juce::String maker;

        for (int i = 0; i < list.size(); ++i)
        {
            const auto& d = list.getReference (i);
            auto name = d.manufacturerName.isNotEmpty() ? d.manufacturerName : txt ("Sin fabricante");

            if (name != maker && maker.isNotEmpty())
            {
                m.addSubMenu (maker, sub);
                sub = {};
            }

            maker = name;
            sub.addItem (externalBase + i, d.name);
        }

        m.addSubMenu (maker, sub);
        return m;
    }
}

void DeviceRack::showAddMenu()
{
    showAddMenuAt (addButton);
}

void DeviceRack::showAddMenuAt (juce::Component& target)
{
    juce::PopupMenu m;
    const auto& types = fx::getEffectTypes();

    for (size_t i = 0; i < types.size(); ++i)
    {
        juce::PopupMenu::Item item (types[i].name);
        item.itemID = (int) i + 1;
        m.addItem (item);
    }

    auto externals = audio.getExternalPlugins (false);
    m.addSeparator();
    m.addSubMenu (txt ("Plugins externos (VST3)"), externalMenu (externals));
    m.addItem (scanItem, txt ("Buscar plugins..."));

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target), [this, externals] (int r)
    {
        if (r <= 0)
            return;

        if (r == scanItem)
        {
            PluginScanWindow::show (audio);
            return;
        }

        if (auto* list = getTargetList())
        {
            if (r >= externalBase && r - externalBase < externals.size())
            {
                if (auto* p = audio.addExternalEffect (*list, externals.getReference (r - externalBase)))
                    p->showWindowExplicitly();
            }
            else if (r <= (int) fx::getEffectTypes().size())
            {
                audio.addEffect (*list, fx::getEffectTypes()[(size_t) r - 1].xmlType);
            }
        }

        rebuild();
        viewport.setViewPositionProportionately (1.0, 0.0);
    });
}

void DeviceRack::showInstrumentMenu (juce::Component& target)
{
    auto* track = audio.getSelectedTrack();

    if (track == nullptr)
        return;

    juce::PopupMenu m;
    auto instruments = audio.getExternalPlugins (true);
    m.addItem (valleySynthItem, txt ("Sinte de Valley S."));
    m.addSeparator();
    m.addSubMenu (txt ("Instrumentos externos (VST3)"), externalMenu (instruments));
    m.addItem (scanItem, txt ("Buscar plugins..."));

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target),
                     [this, instruments, id = track->itemID] (int r)
    {
        if (r <= 0)
            return;

        if (r == scanItem)
        {
            PluginScanWindow::show (audio);
            return;
        }

        te::AudioTrack* t = nullptr;

        for (auto* tr : audio.getTracks())
            if (tr->itemID == id)
                t = tr;

        if (t == nullptr)
            return;

        te::Plugin* p = nullptr;

        if (r == valleySynthItem)
            p = audio.setInstrument (*t, nullptr);
        else if (r >= externalBase && r - externalBase < instruments.size())
            p = audio.setInstrument (*t, &instruments.getReference (r - externalBase));

        rebuild();

        if (p != nullptr && AudioEngine::isExternal (*p))
            p->showWindowExplicitly();
    });
}

void DeviceRack::paint (juce::Graphics& g)
{
    g.fillAll (Colours::panel);
    g.setColour (Colours::line);
    g.fillRect (0, 27, getWidth(), 1);
}

void DeviceRack::layoutBoxes()
{
    const int h = viewport.getMaximumVisibleHeight();
    int x = 0;

    for (auto* b : boxes)
    {
        const int w = b->getPreferredWidth();
        b->setBounds (x, 0, w, h);
        x += w + 8;
    }

    content.setSize (juce::jmax (x, viewport.getWidth()), h);
}

void DeviceRack::resized()
{
    auto r = getLocalBounds().reduced (10, 0);
    auto top = r.removeFromTop (28).reduced (0, 3);
    addButton.setBounds (top.removeFromRight (90));

    if (master)
    {
        top.removeFromRight (6);
        backButton.setBounds (top.removeFromRight (100));
    }

    header.setBounds (top);
    r.removeFromTop (8);
    r.removeFromBottom (8);
    viewport.setBounds (r);
    layoutBoxes();
}

void DeviceRack::timerCallback()
{
    if (! isShowing())
        return;

    // Cambios que no pasan por aquí (deshacer, abrir otro proyecto): se rehace la fila
    if (auto* list = getTargetList())
    {
        auto effects = AudioEngine::getEffects (*list);
        int n = 0;

        for (auto* b : boxes)
            if (b->effect)
                if (n >= effects.size() || effects[n++] != b->plugin.get())
                    n = -1000;

        te::Plugin* inst = nullptr;

        if (! master)
            if (auto* t = audio.getSelectedTrack())
                inst = AudioEngine::getInstrumentOf (*t);

        te::Plugin* shown = nullptr;

        for (auto* b : boxes)
            if (! b->effect)
                shown = b->plugin.get();

        if (n != effects.size() || inst != shown)
        {
            rebuild();
            return;
        }
    }

    for (auto* b : boxes)
        b->sync();
}
}
