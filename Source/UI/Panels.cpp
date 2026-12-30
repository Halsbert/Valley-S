#include "UI/ShellColours.h"
#include "Panels.h"
#include "BinaryData.h"
#include "Engine/Chameleon/Chameleon.h"
#include "Engine/Granite/Granite.h"
#include "Engine/Origin2/Origin2.h"
#include "Engine/Kick/Kickopotamus.h"
#include "Engine/Percu/Percuspin.h"
#include "Engine/Grillo/Grillo.h"
#include "Engine/Effects/Effects.h"
#include <algorithm>

namespace valley
{
//==============================================================================
// Franja de menús
MenuStrip::MenuStrip (AudioEngine& a, juce::MenuBarModel& model)  : audio (a), menuBar (&model)
{
    logo = juce::Drawable::createFromImageData (BinaryData::Horizon_png, BinaryData::Horizon_pngSize);
    addAndMakeVisible (menuBar);
    startTimerHz (4);
}

MenuStrip::~MenuStrip()
{
    stopTimer();
}

void MenuStrip::timerCallback()
{
    const float c = (float) audio.getEngine().getDeviceManager().getCpuUsage();
    const auto p = audio.getProjectName() + (audio.hasUnsavedChanges() ? txt ("  · edited") : juce::String());

    if (std::abs (c - cpu) > 0.005f || p != project)
    {
        cpu = c;
        project = p;
        repaint();
    }
}

void MenuStrip::paint (juce::Graphics& g)
{
    g.fillAll (ShellColours::chrome);
    g.setColour (ShellColours::line);
    g.fillRect (0, getHeight() - 1, getWidth(), 1);

    // El logo comparte el fondo de la barra de menús.
    if (logo != nullptr)
        logo->drawWithin (g, { 4.0f, -4.0f, 36.0f, 36.0f },
                          juce::RectanglePlacement::centred, 1.0f);
    g.setColour (ShellColours::text);
    g.setFont (juce::Font (Fonts::ui (15.0f, true)));
    g.setColour (juce::Colour (0xffefdfbf));
    g.drawText ("Valley S", 41, 0, 63, getHeight() - 1, juce::Justification::centredLeft);

    // Derecha: proyecto y CPU
    auto r = getLocalBounds().reduced (12, 0);
    auto cpuArea = r.removeFromRight (120);
    const int pct = juce::roundToInt (cpu * 100.0f);
    g.setFont (juce::Font (Fonts::ui (10.0f)));
    g.setColour (ShellColours::textFaint);
    g.drawText ("CPU", cpuArea.removeFromLeft (28), juce::Justification::centredLeft);
    auto bar = cpuArea.removeFromLeft (48).withSizeKeepingCentre (44, 4).toFloat();
    g.setColour (ShellColours::outline);
    g.fillRoundedRectangle (bar, 2.0f);
    g.setColour (pct > 80 ? ShellColours::record : pct > 60 ? Colours::solo : ShellColours::play);
    g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, cpu)), 2.0f);
    g.setColour (ShellColours::textDim);
    g.setFont (juce::Font (Fonts::mono (10.0f)));
    g.drawText (juce::String (pct) + " %", cpuArea.withTrimmedLeft (6), juce::Justification::centredLeft);

    r.removeFromRight (16);
    g.setFont (juce::Font (Fonts::ui (11.0f)));
    g.setColour (ShellColours::textDim);
    g.drawText (project, r.removeFromRight (juce::jmax (0, r.getWidth() - menuBar.getRight())), juce::Justification::centredRight, true);
}

void MenuStrip::resized()
{
    int w = 0;

    if (auto* model = menuBar.getModel())
        for (auto& name : model->getMenuBarNames())
            w += getLookAndFeel().getMenuBarItemWidth (menuBar, 0, name);

    menuBar.setBounds (110, 0, w + 4, getHeight() - 1);
}

//==============================================================================
// Barra de estado
StatusBar::StatusBar (AudioEngine& a)  : audio (a)
{
    startTimerHz (2);
}

StatusBar::~StatusBar()
{
    stopTimer();
}

void StatusBar::timerCallback()
{
    juce::String l, r;
    bool on = false;
    int count = -1;

    if (auto* dev = audio.getDeviceManager().getCurrentAudioDevice())
    {
        on = dev->isPlaying();
        count = dev->getXRunCount();
        const double sr = dev->getCurrentSampleRate();
        const int buf = dev->getCurrentBufferSizeSamples();
        const int bits = dev->getCurrentBitDepth();
        l << juce::String (sr / 1000.0, 1).replace (".0", "") << " kHz";

        if (bits > 0)
            l << txt (" · ") << bits << " bit";

        l << txt ("|Buffer ") << buf << txt (" · ") << juce::String (1000.0 * buf / juce::jmax (1.0, sr), 1) << " ms";
        l << "|" << dev->getName();

        const auto input = audio.getChosenAudioInput();

        if (input.isNotEmpty())
            l << "|" << txt ("Input: ") << input;
    }
    else
    {
        l = txt ("No audio device. Open Audio Settings.");
    }

    r = audio.isUntitled() ? txt ("Unsaved Project")
                           : audio.hasUnsavedChanges() ? txt ("Unsaved changes (autosave enabled)") : txt ("Saved");

    if (l != left || r != right || on != running || count != xruns)
    {
        xruns = count;
        left = l;
        right = r;
        running = on;
        repaint();
    }
}

void StatusBar::paint (juce::Graphics& g)
{
    g.fillAll (ShellColours::chrome);
    g.setColour (ShellColours::line);
    g.fillRect (0, 0, getWidth(), 1);

    auto r = getLocalBounds().reduced (12, 0);
    g.setFont (juce::Font (Fonts::ui (10.5f)));

    auto dot = r.removeFromLeft (10).toFloat().withSizeKeepingCentre (6.0f, 6.0f);
    g.setColour (running ? ShellColours::play : ShellColours::record);
    g.fillEllipse (dot);
    g.setColour (ShellColours::textFaint);
    const auto state = running ? txt ("Engine Running") : txt ("Engine Stopped");
    g.drawText (state, r.removeFromLeft (110), juce::Justification::centredLeft);

    const auto saveArea = r.removeFromRight (juce::jmin (240, r.getWidth() / 3));
    if (xruns >= 0)
    {
        g.setColour (xruns > 0 ? ShellColours::record : ShellColours::play);
        g.drawText (txt ("Dropouts ") + juce::String (xruns), r.removeFromLeft (100), juce::Justification::centredLeft);
        g.setColour (ShellColours::textFaint);
    }

    for (auto& part : juce::StringArray::fromTokens (left, "|", ""))
    {
        g.drawText (part, r.removeFromLeft (juce::jmin (r.getWidth(), (int) (part.length() * 6.2f) + 20)), juce::Justification::centredLeft, true);
    }

    g.drawText (right, saveArea, juce::Justification::centredRight, true);
}

//==============================================================================
// Inspector
namespace
{
    constexpr int pad = 10;

    void paintSection (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title)
    {
        g.setColour (ShellColours::textFaint);
        g.setFont (juce::Font (Fonts::ui (9.5f, true)));
        g.drawText (title, r, juce::Justification::bottomLeft);
    }

    /** Menú de buses (los que existen o se usan, y uno nuevo). */
    void busMenu (AudioEngine& audio, juce::Component& target, te::AudioTrack* exclude, bool withMaster, std::function<void (int)> done)
    {
        juce::PopupMenu m;

        if (withMaster)
            m.addItem (1000, txt ("Master"));

        for (int b = 0; b < AudioEngine::maxBuses; ++b)
        {
            bool used = audio.getAuxTrack (b) != nullptr;

            for (auto* t : audio.getTracks())
                for (auto* s : AudioEngine::getSends (*t))
                    used = used || s->getBusNumber() == b;

            if (used && audio.getAuxTrack (b) != exclude)
                m.addItem (b + 1, audio.getBusName (b));
        }

        m.addItem (2000, txt ("New Bus"));
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target), [&audio, done] (int r)
        {
            if (r == 1000)        done (-1);
            else if (r == 2000)   done (audio.getFreeBus());
            else if (r > 0)       done (r - 1);
        });
    }
}

/** Una fila del inspector: se pinta con una función y reacciona al clic. */
struct InspectorPanel::Row  : public juce::Component,
                              public juce::SettableTooltipClient
{
    std::function<void (juce::Graphics&, juce::Rectangle<int>, bool over)> painter;
    std::function<void (const juce::MouseEvent&)> onDown, onDrag, onUp, onDouble;
    int height = 22;

    void paint (juce::Graphics& g) override                       { if (painter) painter (g, getLocalBounds(), isMouseOver()); }
    void mouseEnter (const juce::MouseEvent&) override            { repaint(); }
    void mouseExit (const juce::MouseEvent&) override             { repaint(); }
    void mouseDown (const juce::MouseEvent& e) override           { if (onDown) onDown (e); }
    void mouseDrag (const juce::MouseEvent& e) override           { if (onDrag) onDrag (e); }
    void mouseUp (const juce::MouseEvent& e) override             { if (onUp) onUp (e); }
    void mouseDoubleClick (const juce::MouseEvent& e) override    { if (onDouble) onDouble (e); }
};

/** El canal de la pista: panorama, mute/solo, fader con escala y vúmetro. */
struct InspectorPanel::Channel  : public juce::Component,
                                  public juce::SettableTooltipClient
{
    Channel (AudioEngine& a, te::AudioTrack& t)  : audio (a), track (&t), keepTrack (&t)
    {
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

        for (auto* b : { &mute, &solo })
        {
            b->setClickingTogglesState (true);
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (b);
        }

        mute.setColour (juce::TextButton::buttonOnColourId, ShellColours::textDim);
        solo.setColour (juce::TextButton::buttonOnColourId, Colours::solo);
        mute.onClick = [this] { audio.setTrackMute (*track, mute.getToggleState()); };
        solo.onClick = [this] { audio.setTrackSolo (*track, solo.getToggleState()); };

        fader.onDragStart = [this] { track->edit.getUndoManager().beginNewTransaction (txt ("Volume")); if (auto* v = track->getVolumePlugin()) audio.beginParameterGesture (*v->volParam); };
        fader.onDragEnd   = [this] { if (auto* v = track->getVolumePlugin()) audio.endParameterGesture (*v->volParam); };
        fader.onValueChange = [this] { audio.setTrackVolumeDb (*track, (float) fader.getValue()); repaint(); };
        pan.onDragStart = [this] { track->edit.getUndoManager().beginNewTransaction (txt ("Pan")); if (auto* v = track->getVolumePlugin()) audio.beginParameterGesture (*v->panParam); };
        pan.onDragEnd   = [this] { if (auto* v = track->getVolumePlugin()) audio.endParameterGesture (*v->panParam); };
        pan.onValueChange = [this] { if (auto* v = track->getVolumePlugin()) v->panParam->setParameter ((float) pan.getValue(), juce::sendNotification); };

        if (auto* lm = track->getLevelMeterPlugin())
        {
            meterPlugin = lm;   // lo mantiene vivo mientras esté enganchado (aunque se borre la pista)
            measurer = &lm->measurer;
            measurer->addClient (client);
        }

        sync();
    }

    ~Channel() override
    {
        if (measurer != nullptr)
            measurer->removeClient (client);
    }

    void sync()
    {
        if (auto* v = track->getVolumePlugin())
        {
            if (! fader.isMouseButtonDown() && std::abs (fader.getValue() - v->getVolumeDb()) > 0.05)
                fader.setValue (v->getVolumeDb(), juce::dontSendNotification);

            if (! pan.isMouseButtonDown() && std::abs (pan.getValue() - v->getPan()) > 1.0e-3)
                pan.setValue (v->getPan(), juce::dontSendNotification);
        }

        mute.setToggleState (track->isMuted (false), juce::dontSendNotification);
        solo.setToggleState (track->isSolo (false), juce::dontSendNotification);
    }

    void tickMeter()
    {
        if (measurer == nullptr)
            return;

        for (int c = 0; c < 2; ++c)
            level[c] = juce::jmax (client.getAndClearAudioLevel (juce::jmin (c, juce::jmax (0, client.getNumChannelsUsed() - 1))).dB, level[c] - 1.5f);

        repaint (meterBounds);
    }

    static float prop (float db)   { return std::pow (juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f), 2.0f); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (ShellColours::background);
        g.fillRoundedRectangle (r.withTrimmedBottom (26.0f), 6.0f);
        g.setColour (ShellColours::line);
        g.drawRoundedRectangle (r.withTrimmedBottom (26.0f).reduced (0.5f), 6.0f, 1.0f);

        // dB del fader
        g.setColour (ShellColours::text);
        g.setFont (juce::Font (Fonts::mono (12.0f)));
        const auto v = fader.getValue();
        g.drawText (v <= -59.9 ? juce::String ("-inf") : juce::String (v, 1), dbBounds, juce::Justification::centred);
        g.setColour (ShellColours::textFaint);
        g.setFont (juce::Font (Fonts::ui (9.0f)));

        if (! scaleBounds.isEmpty())
            g.drawText ("dB", dbBounds.translated (0, 14), juce::Justification::centred);

        // Escala
        g.setFont (juce::Font (Fonts::mono (8.5f)));

        for (auto db : { 6, 0, -6, -12, -24, -48 })
            if (! scaleBounds.isEmpty())
        {
            const float y = (float) fader.getY() + (float) fader.getPositionOfValue ((double) db);
            g.drawText ((db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> ((float) scaleBounds.getX(), y - 5.0f, (float) scaleBounds.getWidth(), 10.0f),
                        juce::Justification::centredRight, false);
        }

        // Vúmetro
        auto m = meterBounds.toFloat();
        g.setColour (ShellColours::meterDark);
        g.fillRoundedRectangle (m, 2.0f);
        const float w = (m.getWidth() - 3.0f) / 2.0f;

        for (int c = 0; c < 2; ++c)
        {
            auto bar = juce::Rectangle<float> (m.getX() + 1.0f + c * (w + 1.0f), m.getY() + 1.0f, w, m.getHeight() - 2.0f);
            const float h = bar.getHeight() * prop (level[c]);
            juce::ColourGradient grad (ShellColours::play, 0, bar.getBottom(), ShellColours::record, 0, bar.getY(), false);
            grad.addColour (prop (-12.0f), ShellColours::play);
            grad.addColour (prop (-3.0f), ShellColours::accent);
            g.setGradientFill (grad);
            g.fillRect (bar.withTop (bar.getBottom() - h));
        }

        // Etiqueta con el color y el nombre de la pista (como en las mesas)
        auto tag = getLocalBounds().removeFromBottom (20).toFloat();
        auto tracks = audio.getTracks();
        g.setColour (AudioEngine::getTrackColour (*track, tracks.indexOf (track)));
        g.fillRoundedRectangle (tag, 3.0f);
        g.setColour (ShellColours::background);
        g.setFont (juce::Font (Fonts::ui (11.0f, true)));
        g.drawText (track->getName(), tag.reduced (6.0f, 0.0f), juce::Justification::centred, true);
    }

    void resized() override
    {
        // Estrecha (dos tiras lado a lado): panorama, M/S y dB arriba; fader y vúmetro debajo
        if (getWidth() < 150)
        {
            auto r = getLocalBounds().withTrimmedBottom (26).reduced (6, 8);
            pan.setBounds (r.removeFromTop (32).withSizeKeepingCentre (30, 30));
            r.removeFromTop (4);
            auto b = r.removeFromTop (18).withSizeKeepingCentre (52, 18);
            mute.setBounds (b.removeFromLeft (25));
            b.removeFromLeft (2);
            solo.setBounds (b);
            r.removeFromTop (4);
            dbBounds = r.removeFromTop (14);
            r.removeFromTop (12);
            scaleBounds = {};
            auto col = r.withSizeKeepingCentre (48, r.getHeight());
            fader.setBounds (col.removeFromLeft (30));
            col.removeFromLeft (4);
            meterBounds = col.removeFromLeft (12).reduced (0, 5);
            return;
        }

        auto r = getLocalBounds().withTrimmedBottom (26).reduced (8);
        auto left = r.removeFromLeft (64);
        pan.setBounds (left.removeFromTop (36).withSizeKeepingCentre (34, 34));
        left.removeFromTop (6);
        auto b = left.removeFromTop (18).withSizeKeepingCentre (52, 18);
        mute.setBounds (b.removeFromLeft (25));
        b.removeFromLeft (2);
        solo.setBounds (b);
        left.removeFromTop (8);
        dbBounds = left.removeFromTop (16);

        r.removeFromLeft (4);
        scaleBounds = r.removeFromLeft (22);
        r.removeFromLeft (2);
        fader.setBounds (r.removeFromLeft (30));
        r.removeFromLeft (4);
        meterBounds = r.removeFromLeft (14).reduced (0, 5);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        // Clic en la etiqueta: selecciona esa pista (p. ej. el Aux de al lado)
        if (e.y >= getHeight() - 22 && audio.getSelectedTrack() != track)
        {
            auto id = track->itemID;
            auto& a = audio;
            juce::MessageManager::callAsync ([&a, id]
            {
                for (auto* t : a.getTracks())
                    if (t->itemID == id)
                        a.selectTrack (t);
            });
        }
    }

    AudioEngine& audio;
    te::AudioTrack* track;
    te::Track::Ptr keepTrack;   // la pista sigue viva hasta que se rehaga el inspector (p. ej. tras deshacer)
    ValleySlider pan, fader;
    juce::TextButton mute { "M" }, solo { "S" };
    juce::Rectangle<int> dbBounds, scaleBounds, meterBounds;
    te::Plugin::Ptr meterPlugin;
    te::LevelMeasurer* measurer = nullptr;
    te::LevelMeasurer::Client client;
    float level[2] { -100.0f, -100.0f };
};

InspectorPanel::InspectorPanel (AudioEngine& a)  : audio (a)
{
    startTimerHz (20);
}

InspectorPanel::~InspectorPanel()
{
    stopTimer();
    clear();
}

void InspectorPanel::clear()
{
    effectRows.clear();
    dragEffect = dropEffect = -1;
    rows.clear();
    channel.reset();
    channel2.reset();
    trackID = {};
    focusBus = -1;
    signature.clear();
}

te::AudioTrack* InspectorPanel::getTrack()
{
    return audio.isMasterSelected() ? nullptr : audio.getSelectedTrack();
}

juce::String InspectorPanel::computeSignature()
{
    auto* t = getTrack();

    if (audio.isMasterSelected())
    {
        juce::String s ("master");

        for (auto* p : AudioEngine::getEffects (audio.getMasterPlugins()))
            s << "|f" << p->itemID.toString();

        return s;
    }

    if (t == nullptr)
        return {};

    juce::String s;
    s << t->itemID.toString() << "|" << t->getName() << "|" << (int) AudioEngine::getTrackKind (*t) << "|" << audio.getTracks().indexOf (t)
      << "|c" << AudioEngine::getTrackColourIndex (*t);

    if (t->itemID != trackID)
        focusBus = -1;   // otra pista: vuelve a enseñar su destino

    if (auto* second = getSecondTrack (*t))
        s << "|2" << second->itemID.toString() << second->getName();

    if (auto* src = audio.getTrackInputSource (*t))   s << "|in" << src->itemID.toString();
    if (auto* d = AudioEngine::getTrackDestination (*t))  s << "|out" << d->itemID.toString() << d->getName();
    if (auto* inst = AudioEngine::getInstrumentOf (*t))   s << "|i" << inst->getName();

    for (auto* p : AudioEngine::getEffects (t->pluginList))
        s << "|f" << p->getName();

    for (auto* sn : AudioEngine::getSends (*t))
        s << "|s" << sn->getBusNumber() << (AudioEngine::isSendPreFader (*sn) ? "p" : "");

    return s;
}

void InspectorPanel::timerCallback()
{
    if (! isShowing())
        return;

    if (! rows.isEmpty())
        rows[0]->repaint();

    const auto sig = computeSignature();

    if (sig != signature)
    {
        rebuild();
        return;
    }

    static int frame = 0;

    if (channel != nullptr)
    {
        channel->tickMeter();

        if (channel2 != nullptr)
            channel2->tickMeter();

        if (++frame % 5 == 0)
        {
            channel->sync();

            if (channel2 != nullptr)
                channel2->sync();

            for (auto* r : rows)
                r->repaint();
        }
    }
}

te::AudioTrack* InspectorPanel::getSecondTrack (te::AudioTrack& t)
{
    // El Aux del envío que se ha pulsado o, si no, adonde va la pista (un Aux o un Track Stack)
    if (focusBus >= 0)
        if (auto* aux = audio.getAuxTrack (focusBus))
            if (aux != &t)
                return aux;

    if (auto* d = AudioEngine::getTrackDestination (t))
        return d;

    // Sin destino propio: el Aux del primer envío
    for (auto* sn : AudioEngine::getSends (t))
        if (auto* aux = audio.getAuxTrack (sn->getBusNumber()))
            return aux;

    return nullptr;
}

void InspectorPanel::rebuild()
{
    effectRows.clear();
    dragEffect = dropEffect = -1;
    rows.clear();
    channel.reset();
    channel2.reset();
    signature = computeSignature();
    auto* t = getTrack();
    const bool master = audio.isMasterSelected();   // del máster se ven sus efectos: el volumen está en su cabecera y en el mezclador

    if (t == nullptr && ! master)
    {
        repaint();
        return;
    }

    trackID = master ? te::EditItemID() : t->itemID;
    const auto kind = master ? AudioEngine::TrackKind::stack : AudioEngine::getTrackKind (*t);
    const int index = master ? -1 : audio.getTracks().indexOf (t);
    const auto colour = master ? ShellColours::accent : AudioEngine::getTrackColour (*t, index);

    auto add = [this] (int h) -> Row&
    {
        auto* r = new Row();
        r->height = h;
        rows.add (r);
        addAndMakeVisible (r);
        return *r;
    };

    auto section = [&] (const juce::String& title)
    {
        add (16).painter = [title] (juce::Graphics& g, juce::Rectangle<int> r, bool) { paintSection (g, r, title); };
    };

    // Cabecera
    add (36).painter = [this, colour, index, master] (juce::Graphics& g, juce::Rectangle<int> r, bool)
    {
        auto* tr = getTrack();

        if (tr == nullptr && ! master)
            return;

        auto context = r.removeFromBottom (18).withTrimmedLeft (18);
        const auto summary = selectionSummary ? selectionSummary() : juce::String();
        g.setColour (summary.isEmpty() ? ShellColours::textDim : ShellColours::accentAlt);
        g.setFont (juce::Font (Fonts::ui (11.0f)));
        g.drawText (summary.isEmpty() ? (master ? txt ("Main Output") : txt ("Track Channel")) : summary, context, juce::Justification::centredLeft, true);

        g.setColour (colour);
        g.fillRoundedRectangle (r.removeFromLeft (10).withSizeKeepingCentre (10, 10).toFloat(), 2.0f);
        r.removeFromLeft (8);
        g.setColour (ShellColours::textFaint);
        g.setFont (juce::Font (Fonts::ui (10.0f)));

        if (! master)
            g.drawText (txt ("Track ") + juce::String (index + 1), r.removeFromRight (50), juce::Justification::centredRight);

        g.setColour (ShellColours::text);
        g.setFont (juce::Font (Fonts::ui (13.0f, true)));
        g.drawText (tr != nullptr ? tr->getName() : txt ("Master"), r, juce::Justification::centredLeft, true);
    };

    // Entrada y salida
    auto field = [&] (const juce::String& label, std::function<juce::String()> value, std::function<void (juce::Component&)> click)
    {
        auto& row = add (22);
        row.painter = [label, value, click] (juce::Graphics& g, juce::Rectangle<int> r, bool over)
        {
            g.setColour (ShellColours::textFaint);
            g.setFont (juce::Font (Fonts::ui (10.5f)));
            g.drawText (label, r.removeFromLeft (52), juce::Justification::centredLeft);
            auto box = r.toFloat().reduced (0.5f);
            g.setColour (over && click ? ShellColours::panelHi : ShellColours::panelLight);
            g.fillRoundedRectangle (box, 4.0f);
            g.setColour (ShellColours::line);
            g.drawRoundedRectangle (box, 4.0f, 1.0f);
            g.setColour (ShellColours::text);
            g.setFont (juce::Font (Fonts::ui (11.0f)));
            g.drawText (value(), r.reduced (6, 0).withTrimmedRight (14), juce::Justification::centredLeft, true);

            if (click)
                Icons::draw (g, "chev", box.removeFromRight (18.0f).withSizeKeepingCentre (11.0f, 11.0f), ShellColours::textFaint);
        };

        if (click)
            row.onDown = [&row, click] (const juce::MouseEvent&) { click (row); };
    };

    auto busName = [this] (te::AudioTrack* d) -> juce::String
    {
        if (d == nullptr)
            return txt ("Master");

        if (AudioEngine::getTrackKind (*d) == AudioEngine::TrackKind::aux)
            return audio.getBusName (AudioEngine::getAuxBus (*d)) + txt (" · ") + d->getName();

        return d->getName();
    };

    if (kind == AudioEngine::TrackKind::audio)
    {
        field (txt ("Input"), [this, busName]
        {
            auto* tr = getTrack();
            auto* src = tr != nullptr ? audio.getTrackInputSource (*tr) : nullptr;

            if (src == nullptr)
            {
                auto in = audio.getChosenAudioInput();
                return in.isNotEmpty() ? txt ("Device · ") + in : txt ("Audio Device");
            }

            return AudioEngine::getTrackKind (*src) == AudioEngine::TrackKind::aux ? busName (src) : txt ("Output of ") + src->getName();
        },
        [this] (juce::Component& target)
        {
            auto* tr = getTrack();

            if (tr == nullptr)
                return;

            juce::PopupMenu m;
            auto* src = audio.getTrackInputSource (*tr);
            m.addItem (1, txt ("Audio Device"), true, src == nullptr);
            auto tracks = audio.getTracks();

            for (int i = 0; i < tracks.size(); ++i)
                if (tracks[i] != tr)
                    m.addItem (100 + i, AudioEngine::getTrackKind (*tracks[i]) == AudioEngine::TrackKind::aux
                                          ? audio.getBusName (AudioEngine::getAuxBus (*tracks[i])) + " (" + tracks[i]->getName() + ")"
                                          : txt ("Output of “") + tracks[i]->getName() + txt ("»"),
                               true, src == tracks[i]);

            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target), [this, tracks] (int r)
            {
                if (auto* trk = getTrack())
                {
                    if (r == 1)  audio.setTrackInputSource (*trk, nullptr);
                    else if (r >= 100 && juce::isPositiveAndBelow (r - 100, tracks.size()))  audio.setTrackInputSource (*trk, tracks[r - 100]);
                }
            });
        });
    }
    else if (kind == AudioEngine::TrackKind::instrument)
    {
        field (txt ("Input"), [] { return txt ("MIDI Keyboard · All"); }, nullptr);
    }

    if (! master)
        field (txt ("Output"), [this, busName]
    {
        auto* tr = getTrack();
        return tr != nullptr ? busName (AudioEngine::getTrackDestination (*tr)) : juce::String();
    },
    [this] (juce::Component& target)
    {
        auto* tr = getTrack();

        if (tr == nullptr)
            return;

        busMenu (audio, target, tr, true, [this] (int bus)
        {
            if (auto* trk = getTrack())
            {
                trk->edit.getUndoManager().beginNewTransaction (txt ("Track Output"));

                if (bus < 0)
                    audio.removeFromStack (*trk);

                audio.setTrackOutputToBus (*trk, bus);
            }
        });
    });

    // Instrumento
    auto slot = [&] (te::Plugin* p, const juce::String& iconName, bool big)
    {
        auto& row = add (big ? 30 : 22);
        te::Plugin::Ptr plug (p);
        row.setTooltip (big ? txt ("Click for controls · Right-click to change instrument") : txt ("Click for controls · Power switch on the left"));
        row.painter = [plug, iconName, big, colour] (juce::Graphics& g, juce::Rectangle<int> r, bool over)
        {
            auto box = r.toFloat().reduced (0.5f);
            const bool on = plug->isEnabled();
            g.setColour (big ? colour.withAlpha (over ? 0.2f : 0.14f) : (over ? ShellColours::panelHi : ShellColours::panelLight));
            g.fillRoundedRectangle (box, 4.0f);
            g.setColour (big ? colour.withAlpha (0.5f) : ShellColours::line);
            g.drawRoundedRectangle (box, 4.0f, 1.0f);
            auto inner = r.reduced (6, 0);
            Icons::draw (g, iconName, inner.removeFromLeft (14).toFloat().withSizeKeepingCentre (12.0f, 12.0f),
                         big ? colour : (on ? ShellColours::play : ShellColours::textFaint));
            inner.removeFromLeft (6);
            Icons::draw (g, "chevr", inner.removeFromRight (12).toFloat().withSizeKeepingCentre (11.0f, 11.0f), ShellColours::textFaint);
            g.setColour (on ? ShellColours::text : ShellColours::textFaint);
            g.setFont (juce::Font (Fonts::ui (big ? 11.5f : 11.0f, big)));
            g.drawText (plug->getName(), inner, juce::Justification::centredLeft, true);
        };

        row.onDown = [this, plug, big, &row] (const juce::MouseEvent& e)
        {
            if (big && e.mods.isPopupMenu())
            {
                if (onChangeInstrument)
                    onChangeInstrument (row);

                return;
            }

            if (! big && e.x < 22)
            {
                plug->edit.getUndoManager().beginNewTransaction (txt ("Toggle Effect"));
                plug->setEnabled (! plug->isEnabled());
                row.repaint();
                return;
            }

            if (big && onShowDevices)
                onShowDevices();
        };

        if (big)
            return;

        // Efectos: arrastrar para cambiarlos de orden (una línea ámbar marca dónde caerá)
        effectRows.add (&row);
        const int myIndex = effectRows.size() - 1;

        row.setMouseCursor (juce::MouseCursor::NormalCursor);
        row.onDrag = [this, myIndex, &row] (const juce::MouseEvent& e)
        {
            if (e.mouseDownPosition.x < 22 || e.getDistanceFromDragStart() < 5)
                return;

            row.setMouseCursor (juce::MouseCursor::DraggingHandCursor);
            dragEffect = myIndex;
            const int y = e.getEventRelativeTo (this).y;
            int drop = effectRows.size();

            for (int i = 0; i < effectRows.size(); ++i)
                if (y < effectRows[i]->getBounds().getCentreY())
                {
                    drop = i;
                    break;
                }

            dropEffect = drop;
            repaint();
        };
        row.onUp = [this, plug, myIndex, &row] (const juce::MouseEvent& e)
        {
            row.setMouseCursor (juce::MouseCursor::NormalCursor);

            if (e.mods.isPopupMenu() || e.mouseDownPosition.x < 22)
                return;

            if (dragEffect >= 0)
            {
                // Posición final entre los efectos (quitando el propio)
                int target = dropEffect > myIndex ? dropEffect - 1 : dropEffect;
                dragEffect = dropEffect = -1;
                repaint();

                if (target != myIndex)
                {
                    te::Plugin::Ptr p (plug);
                    auto& a = audio;
                    juce::MessageManager::callAsync ([&a, p, target] { a.moveEffectTo (*p, target); });
                }

                return;
            }

            if (onShowDevices)
                onShowDevices();
        };
    };

    if (auto* inst = master ? nullptr : AudioEngine::getInstrumentOf (*t))
    {
        section (txt ("INSTRUMENT"));
        slot (inst, "keys", true);
    }

    // Efectos
    section (txt ("EFFECTS"));

    for (auto* p : AudioEngine::getEffects (master ? audio.getMasterPlugins() : t->pluginList))
        slot (p, "power", false);

    {
        auto& row = add (22);
        row.painter = [] (juce::Graphics& g, juce::Rectangle<int> r, bool over)
        {
            juce::Path dashed, outline;
            outline.addRoundedRectangle (r.toFloat().reduced (0.5f), 4.0f);
            const float dashes[] = { 3.0f, 3.0f };
            juce::PathStrokeType (1.0f).createDashedStroke (dashed, outline, dashes, 2);
            g.setColour (over ? ShellColours::textFaint : ShellColours::outline);
            g.fillPath (dashed);
            auto c = r.withSizeKeepingCentre (64, r.getHeight());
            Icons::draw (g, "plus", c.removeFromLeft (12).toFloat().withSizeKeepingCentre (11.0f, 11.0f), ShellColours::textFaint);
            g.setColour (ShellColours::textFaint);
            g.setFont (juce::Font (Fonts::ui (10.5f)));
            g.drawText (txt (" Effect"), c, juce::Justification::centredLeft);
        };
        row.onDown = [this, &row] (const juce::MouseEvent&) { if (onAddEffect) onAddEffect (row); };
    }

    if (master)
    {
        resized();
        repaint();
        return;
    }

    // Envíos
    section (txt ("SENDS"));

    for (auto* sn : AudioEngine::getSends (*t))
    {
        auto& row = add (22);
        te::Plugin::Ptr keepSend (sn);
        auto* send = sn;
        row.setTooltip (txt ("Drag for level · Double-click for unity · Right-click for options"));
        row.painter = [this, keepSend, send] (juce::Graphics& g, juce::Rectangle<int> r, bool)
        {
            juce::ignoreUnused (keepSend);
            const float db = send->getGainDb();
            const bool pre = AudioEngine::isSendPreFader (*send);
            g.setColour (ShellColours::text);
            g.setFont (juce::Font (Fonts::ui (11.0f)));
            auto name = (pre ? txt ("pre · ") : juce::String()) + audio.getBusName (send->getBusNumber());

            if (auto* aux = audio.getAuxTrack (send->getBusNumber()))
                name << txt (" · ") << aux->getName();

            auto value = r.removeFromRight (38);
            auto bar = r.removeFromRight (70).toFloat().withSizeKeepingCentre (70.0f, 3.0f);
            g.drawText (name, r.withTrimmedRight (6), juce::Justification::centredLeft, true);
            g.setColour (ShellColours::outline);
            g.fillRoundedRectangle (bar, 1.5f);
            g.setColour (ShellColours::play);
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 66.0f)), 1.5f);
            g.setColour (ShellColours::textDim);
            g.setFont (juce::Font (Fonts::mono (10.0f)));
            g.drawText (db <= -59.9f ? juce::String ("-inf") : juce::String (db, 1), value, juce::Justification::centredRight);
        };

        auto startDb = std::make_shared<float> (0.0f);
        row.onDown = [this, send, startDb, &row] (const juce::MouseEvent& e)
        {
            *startDb = send->getGainDb();

            if (e.mods.isPopupMenu())
            {
                juce::PopupMenu m;
                m.addItem (1, txt ("Pre-Fader"), true, AudioEngine::isSendPreFader (*send));
                m.addItem (2, txt ("Unity Gain"));
                m.addItem (4, txt ("Show Aux Channel"));
                m.addItem (5, txt ("Show Aux in Arrangement"), audio.getAuxTrack (send->getBusNumber()) != nullptr);
                m.addSeparator();
                m.addItem (3, txt ("Remove Send"));
                te::Plugin::Ptr k (send);
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (row), [this, k] (int r)
                {
                    auto* s = dynamic_cast<te::AuxSendPlugin*> (k.get());
                    auto& um = k->edit.getUndoManager();

                    if (r == 1) { um.beginNewTransaction (txt ("Pre/Post-Fader Send")); audio.setSendPreFader (*s, ! AudioEngine::isSendPreFader (*s)); }
                    if (r == 2) { um.beginNewTransaction (txt ("Send Level")); s->setGainDb (0.0f); }
                    if (r == 3) { um.beginNewTransaction (txt ("Remove Send")); audio.removeSend (*s); }
                    if (r == 4) { focusBus = s->getBusNumber(); rebuild(); }

                    if (r == 5)
                        if (auto* aux = audio.getAuxTrack (s->getBusNumber()))
                        {
                            um.beginNewTransaction (txt ("Show Aux"));
                            audio.setTrackHidden (*aux, false);
                        }
                });
                return;
            }

            send->edit.getUndoManager().beginNewTransaction (txt ("Send Level"));
            audio.beginParameterGesture (*send->gain);
        };
        row.onDrag = [send, startDb, &row] (const juce::MouseEvent& e)
        {
            if (e.mods.isPopupMenu())
                return;

            send->setGainDb (juce::jlimit (-60.0f, 6.0f, *startDb + e.getDistanceFromDragStartX() * 0.25f));
            row.repaint();
        };
        row.onUp = [this, send] (const juce::MouseEvent& e)
        {
            if (e.mods.isPopupMenu())
                return;

            audio.endParameterGesture (*send->gain);

            // Un clic sin arrastrar: su Aux aparece al lado del canal (como en Logic)
            if (e.getDistanceFromDragStart() < 3)
            {
                const int bus = send->getBusNumber();
                juce::Component::SafePointer<InspectorPanel> safe (this);
                juce::MessageManager::callAsync ([safe, bus]
                {
                    if (safe != nullptr)
                    {
                        safe->focusBus = bus;
                        safe->rebuild();
                    }
                });
            }
        };
        row.onDouble = [send, &row] (const juce::MouseEvent&)
        {
            send->edit.getUndoManager().beginNewTransaction (txt ("Send Level"));
            send->setGainDb (0.0f);
            row.repaint();
        };
    }

    {
        auto& row = add (20);
        row.painter = [] (juce::Graphics& g, juce::Rectangle<int> r, bool over)
        {
            Icons::draw (g, "plus", r.removeFromLeft (12).toFloat().withSizeKeepingCentre (11.0f, 11.0f), over ? ShellColours::text : ShellColours::textFaint);
            g.setColour (over ? ShellColours::text : ShellColours::textFaint);
            g.setFont (juce::Font (Fonts::ui (10.5f)));
            g.drawText (txt (" Send to Bus"), r, juce::Justification::centredLeft);
        };
        row.onDown = [this, &row] (const juce::MouseEvent&)
        {
            auto* tr = getTrack();

            if (tr == nullptr)
                return;

            busMenu (audio, row, tr, false, [this] (int bus)
            {
                if (auto* trk = getTrack())
                {
                    trk->edit.getUndoManager().beginNewTransaction (txt ("Add Send"));
                    audio.addSend (*trk, bus);
                }
            });
        };
    }

    section (txt ("CHANNEL"));
    channel = std::make_unique<Channel> (audio, *t);
    addAndMakeVisible (*channel);

    if (auto* second = getSecondTrack (*t))
    {
        channel2 = std::make_unique<Channel> (audio, *second);
        channel2->setTooltip (txt ("Channel for “") + second->getName() + txt ("”. Click a send to view its aux here."));
        addAndMakeVisible (*channel2);
    }
    resized();
    repaint();
}

void InspectorPanel::paintOverChildren (juce::Graphics& g)
{
    if (dragEffect < 0 || dropEffect < 0 || effectRows.isEmpty())
        return;

    // Dónde caerá el efecto que se arrastra
    auto r = dropEffect < effectRows.size() ? effectRows[dropEffect]->getBounds() : effectRows.getLast()->getBounds();
    const int y = dropEffect < effectRows.size() ? r.getY() - 2 : r.getBottom() + 1;
    g.setColour (ShellColours::accent);
    g.fillRoundedRectangle ((float) r.getX(), (float) y - 1.0f, (float) r.getWidth(), 2.5f, 1.0f);
    g.fillEllipse ((float) r.getX() - 3.0f, (float) y - 3.0f, 6.0f, 6.0f);
}

void InspectorPanel::paint (juce::Graphics& g)
{
    g.fillAll (ShellColours::panel);
    g.setColour (ShellColours::line);
    g.fillRect (getWidth() - 1, 0, 1, getHeight());
}

void InspectorPanel::resized()
{
    auto r = getLocalBounds().reduced (pad).withTrimmedRight (1);

    for (auto* row : rows)
    {
        auto* rr = dynamic_cast<Row*> (row);
        row->setBounds (r.removeFromTop (rr != nullptr ? rr->height : 22));
        r.removeFromTop (6);
    }

    if (channel != nullptr)
    {
        auto area = r.withHeight (juce::jlimit (150, 320, r.getHeight()));

        if (channel2 != nullptr)
        {
            auto left = area.removeFromLeft ((area.getWidth() - 6) / 2);
            area.removeFromLeft (6);
            channel->setBounds (left);
            channel2->setBounds (area);
        }
        else
        {
            channel->setBounds (area);
        }
    }
}

//==============================================================================
// Navegador
namespace
{
    struct CategoryButton  : public juce::Button
    {
        CategoryButton (const juce::String& n, const juce::String& i)  : juce::Button (n), icon (i) {}

        void paintButton (juce::Graphics& g, bool over, bool) override
        {
            auto r = getLocalBounds();
            const bool on = getToggleState();

            if (on || over)
            {
                g.setColour (on ? ShellColours::panelHi : ShellColours::panelHi.withAlpha (0.5f));
                g.fillRoundedRectangle (r.toFloat(), 4.0f);
            }

            auto inner = r.reduced (8, 0);
            Icons::draw (g, icon, inner.removeFromLeft (14).toFloat().withSizeKeepingCentre (13.0f, 13.0f), on ? ShellColours::accent : ShellColours::textFaint);
            inner.removeFromLeft (8);
            g.setColour (ShellColours::textFaint);
            g.setFont (juce::Font (Fonts::mono (10.0f)));
            g.drawText (count, inner.removeFromRight (44), juce::Justification::centredRight);
            g.setColour (on ? ShellColours::text : ShellColours::textDim);
            g.setFont (juce::Font (Fonts::ui (11.5f)));
            g.drawText (getName(), inner, juce::Justification::centredLeft);
        }

        juce::String icon, count;
    };

    bool isAudioFile (const juce::File& f)
    {
        return f.hasFileExtension ("wav;aif;aiff;flac;ogg;mp3");
    }
}

BrowserPanel::BrowserPanel (AudioEngine& a)  : audio (a)
{
    search.setTextToShowWhenEmpty (txt ("Search"), ShellColours::textFaint);
    search.setFont (juce::Font (Fonts::ui (11.5f)));
    search.setIndents (26, 5);
    search.onTextChange = [this]
    {
        rebuildItems();

        if (search.getText().isNotEmpty())   // lo encontrado, a la vista aunque haya poco sitio
            viewport.setViewPosition (0, listSection.getY());
    };
    search.onEscapeKey = [this] { search.clear(); rebuildItems(); };
    addAndMakeVisible (search);

    const std::pair<const char*, const char*> cats[] = { { "Instruments", "keys" }, { "Audio Effects", "fx" }, { "VST3 Plug-ins", "plug" },
                                                         { "Samples", "folder" }, { "Projects", "clock" } };

    for (int i = 0; i < (int) std::size (cats); ++i)
    {
        auto* b = categoryButtons.add (new CategoryButton (txt (cats[i].first), cats[i].second));
        b->setWantsKeyboardFocus (false);
        b->onClick = [this, i] { setCategory ((Category) i); };
        content.addAndMakeVisible (b);
    }

    favourites = juce::StringArray::fromLines (audio.getSettings().getValue ("browserFavourites"));
    favourites.removeEmptyStrings();
    list.setModel (this);
    list.setRowHeight (22);
    list.setColour (juce::ListBox::backgroundColourId, ShellColours::panel);
    list.setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
    // Todo se desliza junto. La lista solo ocupa lo que se ve (con miles de samples no se crean todas las filas), y la mueve
    // la vista de fuera: por eso no tiene barra propia ni atiende a la rueda
    list.getViewport()->setScrollBarsShown (false, false, false, false);
    content.addAndMakeVisible (list);
    content.onPaint = [this] (juce::Graphics& g) { paintContent (g); };
    viewport.onMoved = [this] { placeList(); };
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (9);
    addAndMakeVisible (viewport);
    setCategory (Category::effects);
}

BrowserPanel::~BrowserPanel()
{
    list.setModel (nullptr);
}

void BrowserPanel::refresh()
{
    samplesScanned = false;
    rebuildItems();
}

int BrowserPanel::countFor (Category c)
{
    switch (c)
    {
        case Category::instruments:  return 8 + audio.getExternalPlugins (true).size();   // los de Valley S.: el sinte, ORIGIN, Chameleon, Granite, Kickopotamus, Suricaja, Percuspín y Grillo
        case Category::effects:      return (int) fx::getEffectTypes().size();
        case Category::plugins:      return audio.getExternalPlugins (false).size() + audio.getExternalPlugins (true).size();
        case Category::samples:      return samplesScanned ? sampleCache.size() : -1;
        case Category::projects:     return audio.getRecentProjects().size();
    }

    return 0;
}

void BrowserPanel::setCategory (Category c)
{
    category = c;

    for (int i = 0; i < categoryButtons.size(); ++i)
        categoryButtons[i]->setToggleState (i == (int) c, juce::dontSendNotification);

    rebuildItems();
}

void BrowserPanel::rebuildItems()
{
    items.clear();
    const auto q = search.getText().trim().toLowerCase();
    auto matches = [&q] (const juce::String& s) { return q.isEmpty() || s.toLowerCase().contains (q); };

    if (category == Category::samples && ! samplesScanned)
    {
        // Música del usuario y las grabaciones de Valley S. (como mucho 3000 archivos)
        sampleCache.clear();
        samplesScanned = true;

        for (auto folder : { juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                             juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Valley S") })
        {
            if (! folder.isDirectory())
                continue;

            for (const auto& entry : juce::RangedDirectoryIterator (folder, true, "*", juce::File::findFiles))
            {
                if (isAudioFile (entry.getFile()))
                    sampleCache.add (entry.getFile());

                if (sampleCache.size() >= 3000)
                    break;
            }
        }
    }

    switch (category)
    {
        case Category::instruments:
        {
            Item synth;
            synth.name = txt ("4OSC · Valley S Synth");
            synth.detail = "Valley S.";
            synth.isValleySynth = true;
            synth.key = "synth:valley4osc";

            if (matches (synth.name))
                items.add (synth);

            struct Native { const char* type; const char* name; const char* detail; };
            for (auto [type, name, detail] : { Native { origin2::Origin2::xmlTypeName, origin2::Origin2::getPluginName(), "Valley S · Wavetable, granular and harmonic synthesizer" },
                                               Native { chameleon::Chameleon::xmlTypeName, "Chameleon", "Valley S · Sampler: one sample or whole instruments" },
                                               Native { granite::Granite::xmlTypeName, "Granite", "Valley S · Granular synthesizer for your samples" } })
            {
                Item instrument;
                instrument.xmlType = type;
                instrument.name = name;
                instrument.detail = txt (detail);
                instrument.isValleySynth = true;
                instrument.key = juce::String ("synth:") + type;
                if (matches (instrument.name)) items.add (instrument);
            }

            Item kick;
            kick.name = txt ("Kickopotamus · Kicks");
            kick.detail = txt ("Valley S · Kick Drum Designer");
            kick.isValleySynth = true;
            kick.xmlType = kick::Kickopotamus::xmlTypeName;
            kick.key = "synth:kickopotamus";

            if (matches (kick.name + " kick bass drum hard techno"))
                items.add (kick);

            Item caja;
            caja.name = txt ("Suricaja · Snares");
            caja.detail = txt ("Valley S · Snare Designer");
            caja.isValleySynth = true;
            caja.xmlType = kick::Suricaja::xmlTypeName;
            caja.key = "synth:suricaja";

            if (matches (caja.name + txt (" snare clap rim drums")))
                items.add (caja);

            Item percuItem;
            percuItem.name = txt ("Percuspín · Percussion");
            percuItem.detail = txt ("Valley S · Hi-hats, cymbals, shakers and percussion kits");
            percuItem.isValleySynth = true;
            percuItem.xmlType = percu::Percuspin::xmlTypeName;
            percuItem.key = "synth:percuspin";

            if (matches (percuItem.name + txt (" percussion percuspin hi-hat shaker conga cowbell drums")))
                items.add (percuItem);

            Item grilloItem;
            grilloItem.name = txt ("Grillo · Drum Machine & Sampler");
            grilloItem.detail = txt ("Valley S · Grillo Sequencer, Sounds and Effects");
            grilloItem.isValleySynth = true;
            grilloItem.xmlType = grillo::Grillo::xmlTypeName;
            grilloItem.key = "synth:grillo";

            if (matches (grilloItem.name + txt (" groovebox sequencer drums")))
                items.add (grilloItem);

            for (auto& d : audio.getExternalPlugins (true))
            {
                Item it;
                it.name = d.name;
                it.detail = d.manufacturerName;
                it.plugin = d;
                it.isPlugin = true;
                it.key = "plug:" + d.createIdentifierString();

                if (matches (d.name + " " + d.manufacturerName))
                    items.add (it);
            }
            break;
        }

        case Category::effects:
        {
            // Search names, families and tags using the same accent folding.
            const auto fold = [] (const juce::String& value)
            {
                return value.toLowerCase().replaceCharacters (txt ("áéíóúüñ"), "aeiouun");
            };
            auto words = juce::StringArray::fromTokens (fold (q), " \t", {});
            words.removeEmptyStrings();
            const auto addHeading = [this] (const juce::String& name, int group, bool expanded)
            {
                Item header;
                header.name = name;
                header.isHeader = true;
                header.effectGroup = group;
                header.expanded = expanded;
                items.add (header);
            };

            juce::Array<Item> starred;
            for (int group = 0; group < (int) fx::EffectFamily::count; ++group)
            {
                const auto family = (fx::EffectFamily) group;
                const auto familyName = fx::effectFamilyName (family);
                bool hasHeading = false;
                const bool expanded = !words.isEmpty() || expandedEffectGroups[group];

                for (const auto& t : fx::getEffectTypes())
                {
                    if (t.family != family)
                        continue;

                    const auto collection = t.ergoMods ? juce::String (fx::ergoModsName) : juce::String();
                    const auto searchable = fold (t.name + " " + familyName + " " + collection + " " + t.keywords + " " + t.description);
                    if (std::any_of (words.begin(), words.end(), [&] (const auto& word) { return ! searchable.contains (word); }))
                        continue;

                    Item it;
                    it.name = t.name;
                    it.detail = collection.isNotEmpty() ? collection + txt (" · ") + t.description : t.description;
                    it.xmlType = t.xmlType;
                    it.key = juce::String ("fx:") + t.xmlType;
                    it.favourite = favourites.contains (it.key);

                    if (it.favourite)
                    {
                        starred.add (it);
                        continue;
                    }

                    if (!hasHeading)
                    {
                        addHeading (familyName, group, expanded);
                        hasHeading = true;
                    }
                    if (expanded)
                        items.add (it);
                }
            }

            if (!starred.isEmpty())
            {
                Item header;
                header.name = txt ("FAVORITES");
                header.isHeader = true;
                items.insert (0, header);
                for (int i = 0; i < starred.size(); ++i)
                    items.insert (i + 1, starred[i]);
            }
            break;
        }

        case Category::plugins:
            for (bool inst : { false, true })
                for (auto& d : audio.getExternalPlugins (inst))
                {
                    Item it;
                    it.name = d.name;
                    it.detail = d.manufacturerName + (inst ? txt (" · instrument") : juce::String());
                    it.plugin = d;
                    it.isPlugin = true;
                    it.key = "plug:" + d.createIdentifierString();

                    if (matches (d.name + " " + d.manufacturerName))
                        items.add (it);
                }
            break;

        case Category::samples:
            for (auto& f : sampleCache)
                if (matches (f.getFileName()))
                {
                    Item it;
                    it.name = f.getFileNameWithoutExtension();
                    it.detail = f.getFileExtension().substring (1).toUpperCase() + txt (" · ") + f.getParentDirectory().getFileName();
                    it.file = f;
                    items.add (it);
                }
            break;

        case Category::projects:
            for (auto& path : audio.getRecentProjects())
            {
                juce::File f (path);
                Item it;
                it.name = f.getFileNameWithoutExtension();
                it.detail = f.getParentDirectory().getFileName();
                it.file = f;

                if (matches (it.name))
                    items.add (it);
            }
            break;
    }

    if (category != Category::effects)
        sortFavouritesFirst();

    for (int i = 0; i < categoryButtons.size(); ++i)
        if (auto* cb = dynamic_cast<CategoryButton*> (categoryButtons[i]))
        {
            const int n = countFor ((Category) i);
            cb->count = n >= 0 ? juce::String (n) : juce::String();
            cb->repaint();
        }

    list.updateContent();
    list.deselectAllRows();
    resized();
    repaint();
}

void BrowserPanel::sortFavouritesFirst()
{
    // Instrumentos, efectos y plugins: primero «Favoritos» y luego «Todos»
    juce::Array<Item> favs, rest;

    for (auto& it : items)
    {
        auto copy = it;
        copy.favourite = it.key.isNotEmpty() && favourites.contains (it.key);
        (copy.favourite ? favs : rest).add (copy);
    }

    if (favs.isEmpty())
    {
        for (auto& it : items)
            it.favourite = false;

        return;
    }

    Item h1, h2;
    h1.isHeader = h2.isHeader = true;
    h1.name = txt ("FAVORITES");
    h2.name = txt ("ALL");

    items.clear();
    items.add (h1);
    items.addArray (favs);

    if (! rest.isEmpty())
    {
        items.add (h2);
        items.addArray (rest);
    }
}

void BrowserPanel::toggleFavourite (const juce::String& key)
{
    if (key.isEmpty())
        return;

    if (favourites.contains (key))
        favourites.removeString (key);
    else
        favourites.add (key);

    audio.getSettings().setValue ("browserFavourites", favourites.joinIntoString ("\n"));
    audio.getSettings().saveIfNeeded();

    rebuildItems();
}

bool BrowserPanel::toggleEffectGroup (int row)
{
    if (!juce::isPositiveAndBelow (row, items.size()))
        return false;

    const int group = items[row].effectGroup;
    if (group < 0 || search.getText().trim().isNotEmpty())
        return false;

    expandedEffectGroups.setBit (group, !expandedEffectGroups[group]);
    rebuildItems();
    list.selectRow (row, true);
    return true;
}

void BrowserPanel::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (! juce::isPositiveAndBelow (row, items.size()))
        return;

    auto it = items[row];
    if (it.isHeader)
    {
        if (!e.mods.isPopupMenu() && e.getNumberOfClicks() == 1)
            toggleEffectGroup (row);
        return;
    }

    // La estrella de la derecha marca o quita el favorito
    if (it.key.isNotEmpty() && e.x >= list.getVisibleRowWidth() - 26 && ! e.mods.isPopupMenu())
        return toggleFavourite (it.key);

    if (e.mods.isPopupMenu() && it.key.isNotEmpty())
    {
        juce::PopupMenu m;
        m.addItem (1, it.favourite ? txt ("Remove from Favorites") : txt ("Add to Favorites"));
        m.addItem (2, txt ("Use on Selected Track"));
        m.showMenuAsync (juce::PopupMenu::Options(), [this, key = it.key, row] (int r)
        {
            if (r == 1)  toggleFavourite (key);
            if (r == 2)  activate (row);
        });
    }
}

int BrowserPanel::getNumRows()
{
    return items.size();
}

void BrowserPanel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (! juce::isPositiveAndBelow (row, items.size()))
        return;

    auto& it = items.getReference (row);
    auto r = juce::Rectangle<int> (0, 0, w, h).reduced (2, 1);

    if (it.isHeader)
    {
        if (it.effectGroup >= 0)
        {
            g.setColour (ShellColours::accent.withAlpha (selected ? 0.20f : 0.08f));
            g.fillRoundedRectangle (r.toFloat(), 3.0f);
            auto icon = r.removeFromLeft (21).toFloat().getCentre();
            juce::Path chevron;
            if (it.expanded)
            {
                chevron.startNewSubPath (icon.x - 3.5f, icon.y - 2.0f);
                chevron.lineTo (icon.x, icon.y + 1.5f);
                chevron.lineTo (icon.x + 3.5f, icon.y - 2.0f);
            }
            else
            {
                chevron.startNewSubPath (icon.x - 2.0f, icon.y - 3.5f);
                chevron.lineTo (icon.x + 1.5f, icon.y);
                chevron.lineTo (icon.x - 2.0f, icon.y + 3.5f);
            }
            g.setColour (ShellColours::text);
            g.strokePath (chevron, juce::PathStrokeType (1.3f));
            g.setFont (juce::Font (Fonts::ui (11.0f, true)));
            g.drawText (it.name, r.withTrimmedRight (5), juce::Justification::centredLeft, true);
            return;
        }

        g.setColour (ShellColours::textFaint);
        g.setFont (juce::Font (Fonts::ui (9.5f, true)));
        g.drawText (it.name, r.withTrimmedLeft (8).withTrimmedTop (4), juce::Justification::centredLeft, true);
        return;
    }

    // Estrella de favorito (llena si lo es; tenue si no, para poder marcarlo)
    if (it.key.isNotEmpty())
    {
        auto star = r.removeFromRight (24).toFloat().withSizeKeepingCentre (11.0f, 11.0f);
        juce::Path p;
        p.addStar (star.getCentre(), 5, 2.4f, 5.6f, -juce::MathConstants<float>::halfPi * 0.0f);

        if (it.favourite)
        {
            g.setColour (ShellColours::accent);
            g.fillPath (p);
        }
        else
        {
            g.setColour (selected ? ShellColours::textDim : ShellColours::textFaint.withAlpha (0.55f));
            g.strokePath (p, juce::PathStrokeType (1.0f));
        }
    }

    if (selected)
    {
        g.setColour (ShellColours::accent.withAlpha (0.16f));
        g.fillRoundedRectangle (r.toFloat(), 3.0f);
    }

    r.reduce (8, 0);
    if (category == Category::effects && !it.favourite)
        r.removeFromLeft (13);
    g.setColour (selected ? ShellColours::text : ShellColours::textDim);
    g.setFont (juce::Font (Fonts::ui (11.5f)));
    g.drawText (it.name, r, juce::Justification::centredLeft, true);
}

void BrowserPanel::selectedRowsChanged (int row)
{
    // Con las flechas: la fila elegida, a la vista
    if (juce::isPositiveAndBelow (row, items.size()) && ! list.isMouseButtonDown (true))
    {
        const int y = listTop + row * list.getRowHeight(), h = list.getRowHeight();
        const auto view = viewport.getViewArea();

        if (y < view.getY())                  viewport.setViewPosition (0, y);
        else if (y + h > view.getBottom())    viewport.setViewPosition (0, y + h - view.getHeight());
    }

    placeList();
}

juce::String BrowserPanel::getTooltipForRow (int row)
{
    return juce::isPositiveAndBelow (row, items.size()) ? items[row].detail : juce::String();
}

void BrowserPanel::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    activate (row);
}

void BrowserPanel::returnKeyPressed (int row)
{
    if (!toggleEffectGroup (row))
        activate (row);
}

void BrowserPanel::activate (int row)
{
    if (! juce::isPositiveAndBelow (row, items.size()))
        return;

    auto it = items[row];
    auto* t = audio.getSelectedTrack();
    const bool master = audio.isMasterSelected();

    if (it.isHeader)
        return;

    if (category == Category::projects)
    {
        if (onOpenProject)
            onOpenProject (it.file);

        return;
    }

    if (category == Category::samples)
    {
        if (onImportSample)
            onImportSample (it.file);

        return;
    }

    if (t == nullptr)
        return;

    auto& um = audio.getEdit().getUndoManager();

    if (it.isValleySynth || (it.isPlugin && it.plugin.isInstrument))
    {
        if (master || AudioEngine::getTrackKind (*t) != AudioEngine::TrackKind::instrument)
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, txt ("Instrument"),
                                                    txt ("Select an instrument track first."),
                {}, nullptr, juce::ModalCallbackFunction::create ([] (int) {}));
            return;
        }

        te::Plugin* p = nullptr;

        if (it.isValleySynth)
            p = audio.setNativeInstrument (*t, it.xmlType.isNotEmpty() ? it.xmlType : juce::String (te::FourOscPlugin::xmlTypeName));
        else
            p = audio.setInstrument (*t, &it.plugin);

        if (p != nullptr && AudioEngine::isExternal (*p))
            p->showWindowExplicitly();

        return;
    }

    um.beginNewTransaction (txt ("Add Effect"));
    auto& target = master ? audio.getMasterPlugins() : t->pluginList;

    if (it.isPlugin)
    {
        if (auto* p = audio.addExternalEffect (target, it.plugin))
            p->showWindowExplicitly();
    }
    else if (it.xmlType.isNotEmpty())
    {
        audio.addEffect (target, it.xmlType);
    }
}

void BrowserPanel::paint (juce::Graphics& g)
{
    g.fillAll (ShellColours::panel);
    g.setColour (ShellColours::line);
    g.fillRect (0, 0, 1, getHeight());

    // Icono de la búsqueda
    Icons::draw (g, "search", search.getBounds().removeFromLeft (26).toFloat().withSizeKeepingCentre (13.0f, 13.0f), ShellColours::textFaint);
}

void BrowserPanel::paintContent (juce::Graphics& g)
{
    auto sec = [&] (juce::Rectangle<int> r, const juce::String& t) { paintSection (g, r, t); };
    sec (librarySection, txt ("LIBRARY"));

    const char* names[] = { "INSTRUMENTS", "AUDIO EFFECTS", "PLUGINS VST3", "SAMPLES", "RECENT PROJECTS" };
    int shown = 0;

    for (auto& it : items)
        if (! it.isHeader)
            ++shown;

    if (category == Category::effects && search.getText().trim().isEmpty())   // también los de las familias cerradas
        shown = countFor (category);

    sec (listSection, txt (names[(int) category]) + txt (" · ") + juce::String (shown));
}

void BrowserPanel::resized()
{
    auto r = getLocalBounds().reduced (10).withTrimmedLeft (1);
    search.setBounds (r.removeFromTop (26));
    r.removeFromTop (6);
    viewport.setBounds (r.withTrimmedRight (-8));   // la barra, en el margen

    auto c = juce::Rectangle<int> (r.getWidth() - 3, 100000);
    librarySection = c.removeFromTop (16);
    c.removeFromTop (4);

    for (auto* b : categoryButtons)
    {
        b->setBounds (c.removeFromTop (24));
        c.removeFromTop (1);
    }

    c.removeFromTop (8);
    listSection = c.removeFromTop (16);
    c.removeFromTop (4);
    listTop = c.getY();
    content.setSize (c.getWidth(), juce::jmax (viewport.getHeight(), listTop + items.size() * list.getRowHeight()));
    placeList();
}

void BrowserPanel::placeList()
{
    const auto view = viewport.getViewArea();
    const int top = juce::jmax (listTop, view.getY());
    list.setBounds (0, top, content.getWidth(), juce::jmax (0, view.getBottom() - top));
    list.getViewport()->setViewPosition (0, top - listTop);
}
}
