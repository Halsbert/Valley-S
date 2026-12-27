#include "PianoRoll.h"
#include "Widgets.h"
#include "AutomationCurves.h"
#include "Engine/MidiFunctions.h"

namespace valley
{

namespace
{
    bool isBlackKey (int pitch)
    {
        auto n = pitch % 12;
        return n == 1 || n == 3 || n == 6 || n == 8 || n == 10;
    }

    juce::String noteName (int pitch)
    {
        // Do central (60) = C4
        return juce::MidiMessage::getMidiNoteName (pitch, true, true, 4);
    }

    // Nombres en español para los parámetros más usados
    juce::String spanishParamName (const juce::String& id, const juce::String& fallback)
    {
        static const std::pair<const char*, const char*> names[] = {
            { "filterFreq", "Corte del filtro" }, { "filterResonance", "Resonancia" },
            { "ampAttack", "Ataque" }, { "ampDecay", "Caída" }, { "ampSustain", "Sostén" }, { "ampRelease", "Liberación" },
            { "reverbMix", "Reverb" }, { "delayMix", "Delay" }, { "chorusMix", "Chorus" }, { "distortion", "Distorsión" },
            { "masterLevel", "Nivel del sinte" }, { "volume", "Volumen de pista" }, { "pan", "Panorama" } };

        for (auto& [k, v] : names)
            if (id == k)
                return txt (v);

        return fallback;
    }

    // Últimos valores usados en cada función (para que la próxima vez salgan igual)
    struct LastValues
    {
        double quantiseStrength = 100.0;
        bool quantiseEnds = false;
        double humanPos = 10.0, humanVel = 10.0, humanLen = 10.0;
        double transpose = 12.0;
        double velSet = 100.0, velAdd = 10.0, velScale = 80.0;
        double length = 1.0;
        double repeatCount = 3.0, repeatSteps = 1.0;
    };

    LastValues& lastValues()   { static LastValues v; return v; }

    //==============================================================================
    /** Panel flotante con mandos para una función MIDI (se abre en un globo). */
    class FunctionPanel  : public juce::Component
    {
    public:
        struct Param { juce::String name; double min, max, value, step; juce::String suffix; };

        FunctionPanel (const juce::String& title, std::vector<Param> params,
                       const juce::String& toggleName, bool toggleValue,
                       std::function<void (std::vector<double>, bool)> applyFn)
            : onApply (std::move (applyFn))
        {
            titleLabel.setText (title, juce::dontSendNotification);
            titleLabel.setFont (juce::FontOptions (15.0f, juce::Font::bold));
            addAndMakeVisible (titleLabel);

            for (auto& p : params)
            {
                auto* l = labels.add (new juce::Label ({}, p.name));
                addAndMakeVisible (l);

                auto* s = sliders.add (new valley::ValleySlider (juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight));
                s->setRange (p.min, p.max, p.step);
                s->setValue (p.value, juce::dontSendNotification);
                s->setTextValueSuffix (p.suffix);
                s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 22);
                addAndMakeVisible (s);
            }

            if (toggleName.isNotEmpty())
            {
                toggle.setButtonText (toggleName);
                toggle.setToggleState (toggleValue, juce::dontSendNotification);
                addAndMakeVisible (toggle);
            }

            applyButton.setButtonText (txt ("Aplicar"));
            applyButton.setColour (juce::TextButton::buttonColourId, Colours::accent);
            applyButton.setColour (juce::TextButton::textColourOffId, Colours::background);
            applyButton.onClick = [this]
            {
                std::vector<double> values;

                for (auto* s : sliders)
                    values.push_back (s->getValue());

                onApply (values, toggle.getToggleState());

                if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
                    box->dismiss();
            };
            addAndMakeVisible (applyButton);

            setSize (340, 40 + (int) params.size() * 30 + (toggleName.isNotEmpty() ? 28 : 0) + 44);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10);
            titleLabel.setBounds (r.removeFromTop (26));
            r.removeFromTop (4);

            for (int i = 0; i < sliders.size(); ++i)
            {
                auto row = r.removeFromTop (30);
                labels[i]->setBounds (row.removeFromLeft (110));
                sliders[i]->setBounds (row.reduced (0, 3));
            }

            if (toggle.getButtonText().isNotEmpty())
                toggle.setBounds (r.removeFromTop (28));

            r.removeFromTop (8);
            applyButton.setBounds (r.removeFromTop (30).removeFromRight (110));
        }

    private:
        juce::Label titleLabel;
        juce::OwnedArray<juce::Label> labels;
        juce::OwnedArray<valley::ValleySlider> sliders;
        juce::ToggleButton toggle;
        juce::TextButton applyButton;
        std::function<void (std::vector<double>, bool)> onApply;
    };
}

//==============================================================================
PianoRoll::PianoRoll (AudioEngine& a)  : audio (a)
{
    titleLabel.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    addAndMakeVisible (titleLabel);

    gridBox.addItem (txt ("Rejilla 1/4"), 1);
    gridBox.addItem (txt ("Rejilla 1/8"), 2);
    gridBox.addItem (txt ("Rejilla 1/16"), 3);
    gridBox.addItem (txt ("Rejilla 1/32"), 4);
    gridBox.addItem (txt ("Rejilla 1/8 tresillo"), 5);
    gridBox.addItem (txt ("Rejilla 1/16 tresillo"), 6);
    gridBox.setSelectedId (3, juce::dontSendNotification);
    gridBox.setTooltip (txt ("Rejilla para crear, mover y cuantizar notas"));
    gridBox.onChange = [this] { repaint(); };
    addAndMakeVisible (gridBox);

    toolButton.setTooltip (txt ("Herramienta (Esc o clic derecho en las notas abre el menú, como en Logic)"));
    toolButton.onClick = [this] { showToolMenu (false); };
    addAndMakeVisible (toolButton);
    setTool (Tool::pointer);

    clipButton.setTooltip (txt ("Cuantización y swing del clip (sin cambiar las notas), escala y ajustes de edición"));
    clipButton.onClick = [this] { showClipPanel(); };
    addAndMakeVisible (clipButton);

    functionsButton.setTooltip (txt ("Cuantizar, humanizar, transponer, velocidad... (sobre las notas seleccionadas, o todas)"));
    functionsButton.onClick = [this] { showFunctionsMenu(); };
    addAndMakeVisible (functionsButton);

    automationButton.setClickingTogglesState (true);
    automationButton.setTooltip (txt ("Muestra el carril de automatización debajo de las notas"));
    automationButton.setColour (juce::TextButton::buttonOnColourId, Colours::accent);
    automationButton.onClick = [this] { paramBox.setEnabled (showAutomation()); resized(); repaint(); };
    addAndMakeVisible (automationButton);

    paramBox.setTooltip (txt ("Parámetro que se automatiza"));
    paramBox.getGroups = [this] { return getParameterGroups(); };
    paramBox.onChosen = [this] (te::AutomatableParameter& p) { setAutomationParam (&p); };
    paramBox.setEnabled (false);
    addAndMakeVisible (paramBox);

    for (auto* c : std::initializer_list<juce::Component*> { &gridBox, &toolButton, &functionsButton, &clipButton, &automationButton, &paramBox })
    {
        c->setWantsKeyboardFocus (false);
        c->setMouseClickGrabsKeyboardFocus (false);
    }

    startTimerHz (30);
}

PianoRoll::~PianoRoll()
{
    stopTimer();
    stopPreview();
}

//==============================================================================
te::MidiClip* PianoRoll::getClip() const
{
    if (! clipID.isValid())
        return nullptr;

    for (auto* t : audio.getTracks())
        for (auto* c : t->getClips())
            if (c->itemID == clipID)
                return dynamic_cast<te::MidiClip*> (c);

    return nullptr;
}

void PianoRoll::setClip (te::MidiClip* clip)
{
    selected.clear();
    clipID = clip != nullptr ? clip->itemID : te::EditItemID();

    if (clip != nullptr)
    {
        // Encuadra el clip y centra la vista en sus notas
        scrollBeats = juce::jmax (0.0, clip->getStartBeat().inBeats() - 0.5);

        auto& notes = clip->getSequence().getNotes();

        if (! notes.isEmpty())
        {
            int lo = 127, hi = 0;

            for (auto* n : notes)
            {
                lo = juce::jmin (lo, n->getNoteNumber());
                hi = juce::jmax (hi, n->getNoteNumber());
            }

            centreOn ((lo + hi) / 2.0);
        }
        else
        {
            centreOn (60.0);
        }

        // Las notas de prueba y el teclado suenan en la pista del clip
        if (auto* track = dynamic_cast<te::AudioTrack*> (clip->getTrack()))
            audio.selectTrack (track);
    }

    refreshParameterList();
    repaint();
}

void PianoRoll::centreOn (double note)
{
    auto h = getNotesArea().getHeight();

    if (h <= 0)
    {
        centreNote = note;   // todavía sin tamaño: se centra en resized()
        return;
    }

    topNote = juce::jlimit (12.0, 127.0, note + h / rowHeight / 2.0);
    centreNote = -1.0;
}

te::MidiList* PianoRoll::getList() const
{
    if (auto* c = getClip())
        return &c->getSequence();

    return nullptr;
}

juce::UndoManager* PianoRoll::um() const
{
    return &audio.getEdit().getUndoManager();
}

void PianoRoll::beginTransaction (const juce::String& name)
{
    audio.getEdit().getUndoManager().beginNewTransaction (name);
}

te::MidiNote* PianoRoll::noteForState (const juce::ValueTree& v) const
{
    if (auto* list = getList())
        for (auto* n : list->getNotes())
            if (n->state == v)
                return n;

    return nullptr;
}

juce::Array<te::MidiNote*> PianoRoll::getSelectedNotes() const
{
    juce::Array<te::MidiNote*> result;

    if (auto* list = getList())
        for (auto* n : list->getNotes())
            if (selected.contains (n->state))
                result.add (n);

    return result;
}

juce::Array<te::MidiNote*> PianoRoll::getTargetNotes() const
{
    auto s = getSelectedNotes();

    if (s.isEmpty())
        if (auto* list = getList())
            return list->getNotes();

    return s;
}

//==============================================================================
juce::Rectangle<int> PianoRoll::getRulerArea() const
{
    return { keysWidth, toolbarHeight, juce::jmax (0, getWidth() - keysWidth), rulerHeight };
}

juce::Rectangle<int> PianoRoll::getVelocityArea() const
{
    auto bottom = getHeight() - (showAutomation() ? automationHeight : 0);
    return { keysWidth, bottom - velocityHeight, juce::jmax (0, getWidth() - keysWidth), velocityHeight };
}

juce::Rectangle<int> PianoRoll::getAutomationArea() const
{
    if (! showAutomation())
        return {};

    return { keysWidth, getHeight() - automationHeight, juce::jmax (0, getWidth() - keysWidth), automationHeight };
}

juce::Rectangle<int> PianoRoll::getNotesArea() const
{
    auto top = toolbarHeight + rulerHeight;
    return { keysWidth, top, juce::jmax (0, getWidth() - keysWidth), juce::jmax (0, getVelocityArea().getY() - top) };
}

juce::Rectangle<int> PianoRoll::getKeysArea() const
{
    auto n = getNotesArea();
    return { 0, n.getY(), keysWidth, n.getHeight() };
}

float PianoRoll::beatToX (double beat) const     { return (float) (keysWidth + (beat - scrollBeats) * pixelsPerBeat); }
double PianoRoll::xToBeat (float x) const        { return juce::jmax (0.0, scrollBeats + (x - keysWidth) / pixelsPerBeat); }

float PianoRoll::pitchToY (int pitch) const
{
    return (float) (getNotesArea().getY() + (topNote - pitch) * rowHeight);
}

int PianoRoll::yToPitch (float y) const
{
    return juce::jlimit (0, 127, (int) std::ceil (topNote - (y - getNotesArea().getY()) / rowHeight));
}

double PianoRoll::getGrid() const
{
    switch (gridBox.getSelectedId())
    {
        case 1:  return 1.0;
        case 2:  return 0.5;
        case 4:  return 0.125;
        case 5:  return 1.0 / 3.0;
        case 6:  return 1.0 / 6.0;
        case 3:
        default: return 0.25;
    }
}

double PianoRoll::snap (double beat, bool allow) const
{
    if (! allow)
        return beat;

    auto g = getGrid();
    return std::round (beat / g) * g;
}

double PianoRoll::getContentStart() const
{
    if (auto* c = getClip())
        return c->getContentStartBeat().inBeats();

    return 0.0;
}

juce::Rectangle<float> PianoRoll::getNoteBounds (te::MidiNote& n) const
{
    auto cs = getContentStart();
    auto start = n.getStartBeat().inBeats();
    auto end = n.getEndBeat().inBeats();

    // Con la cuantización del clip activada, las notas se ven donde suenan (como en Logic)
    if (auto* clip = getClip(); clip != nullptr && clip->getQuantisation().isEnabled() && drag == Drag::none)
    {
        start = n.getQuantisedStartBeat (*clip).inBeats();
        end = n.getQuantisedEndBeat (*clip).inBeats();
    }

    auto x1 = beatToX (cs + start);
    auto x2 = beatToX (cs + end);
    return { x1, pitchToY (n.getNoteNumber()), juce::jmax (3.0f, x2 - x1), rowHeight };
}

te::MidiNote* PianoRoll::noteAt (juce::Point<int> p) const
{
    if (auto* list = getList())
    {
        auto& notes = list->getNotes();

        for (int i = notes.size(); --i >= 0;)
            if (getNoteBounds (*notes[i]).contains (p.toFloat()))
                return notes[i];
    }

    return nullptr;
}

//==============================================================================
void PianoRoll::previewNote (int pitch, int velocity)
{
    if (pitch == lastPreviewPitch)
        return;

    stopPreview();
    audio.getKeyboardState().noteOn (1, pitch, velocity / 127.0f);
    lastPreviewPitch = pitch;
}

void PianoRoll::stopPreview()
{
    if (lastPreviewPitch >= 0)
        audio.getKeyboardState().noteOff (1, lastPreviewPitch, 0.0f);

    lastPreviewPitch = -1;
}

//==============================================================================
void PianoRoll::resized()
{
    // Al cambiar de tamaño se mantiene centrada la misma nota
    auto h = getNotesArea().getHeight();

    if (centreNote >= 0.0)
        centreOn (centreNote);
    else if (lastNotesHeight > 0 && h > 0 && h != lastNotesHeight)
        topNote = juce::jlimit (12.0, 127.0, topNote - lastNotesHeight / rowHeight / 2.0 + h / rowHeight / 2.0);

    lastNotesHeight = h;

    auto r = getLocalBounds().removeFromTop (toolbarHeight).reduced (6, 4);
    titleLabel.setBounds (r.removeFromLeft (juce::jmin (170, r.getWidth() / 6)));
    toolButton.setBounds (r.removeFromLeft (130));
    r.removeFromLeft (6);
    gridBox.setBounds (r.removeFromLeft (160));
    r.removeFromLeft (6);
    functionsButton.setBounds (r.removeFromLeft (136));
    r.removeFromLeft (6);
    clipButton.setBounds (r.removeFromLeft (70));
    r.removeFromLeft (14);
    automationButton.setBounds (r.removeFromLeft (116));
    r.removeFromLeft (6);
    paramBox.setBounds (r.removeFromLeft (juce::jmin (220, r.getWidth())));
}

//==============================================================================
void PianoRoll::paint (juce::Graphics& g)
{
    g.fillAll (Colours::background);

    // Barra de herramientas
    g.setColour (Colours::panel);
    g.fillRect (getLocalBounds().removeFromTop (toolbarHeight));

    if (getClip() == nullptr)
    {
        g.setColour (Colours::textDim);
        g.setFont (juce::FontOptions (14.0f));
        g.drawText (txt ("Haz doble clic en un clip MIDI para editar sus notas aquí."),
                    getLocalBounds().withTrimmedTop (toolbarHeight), juce::Justification::centred);
        return;
    }

    paintGrid (g);
    paintNotes (g);
    paintKeys (g);
    paintRuler (g);
    paintVelocity (g);

    if (showAutomation())
        paintAutomation (g);

    // Cursor de reproducción
    auto beat = audio.getEdit().tempoSequence.toBeats (audio.getTransport().getPosition()).inBeats();
    lastPlayheadX = beatToX (beat);

    if (lastPlayheadX >= keysWidth)
    {
        g.setColour (Colours::accent);
        g.drawLine (lastPlayheadX, (float) toolbarHeight, lastPlayheadX, (float) getHeight(), 1.5f);
    }

    // Etiqueta de ayuda (nota, posición, duración, velocidad)
    if (helpText.isNotEmpty())
    {
        auto font = juce::FontOptions (12.0f);
        auto lines = juce::StringArray::fromLines (helpText);
        int w = 0;

        for (auto& l : lines)
            w = juce::jmax (w, juce::GlyphArrangement::getStringWidthInt (juce::Font (font), l));

        auto box = juce::Rectangle<int> (helpPos.x + 14, helpPos.y + 14, w + 14, lines.size() * 15 + 8);

        if (box.getRight() > getWidth())    box.setX (helpPos.x - box.getWidth() - 8);
        if (box.getBottom() > getHeight())  box.setY (helpPos.y - box.getHeight() - 8);

        g.setColour (Colours::panel.withAlpha (0.95f));
        g.fillRoundedRectangle (box.toFloat(), 4.0f);
        g.setColour (Colours::accent);
        g.drawRoundedRectangle (box.toFloat(), 4.0f, 1.0f);
        g.setColour (Colours::text);
        g.setFont (font);

        for (int i = 0; i < lines.size(); ++i)
            g.drawText (lines[i], box.getX() + 7, box.getY() + 4 + i * 15, w + 4, 15, juce::Justification::centredLeft);
    }

    // Recuadro de selección
    if (drag == Drag::rubberBand)
    {
        g.setColour (Colours::accent.withAlpha (0.15f));
        g.fillRect (rubberBand);
        g.setColour (Colours::accent);
        g.drawRect (rubberBand, 1);
    }
}

void PianoRoll::paintGrid (juce::Graphics& g)
{
    auto area = getNotesArea();
    auto* clip = getClip();
    juce::Graphics::ScopedSaveState s (g);
    g.reduceClipRegion (area);

    // Filas de notas (las de teclas negras, más oscuras)
    for (int p = 0; p < 128; ++p)
    {
        auto y = pitchToY (p);

        if (y > area.getBottom() || y + rowHeight < area.getY())
            continue;

        auto rowColour = isBlackKey (p) ? Colours::background.darker (0.25f) : Colours::background.brighter (0.03f);

        // Con escala elegida: las notas de la escala más claras y la tónica marcada
        if (getScaleRoot() >= 0)
        {
            if (! MidiFunctions::isInScale (p, getScaleRoot(), getScaleIndex()))
                rowColour = Colours::background.darker (0.45f);
            else if ((p - getScaleRoot()) % 12 == 0)
                rowColour = Colours::background.brighter (0.07f).interpolatedWith (Colours::accent, 0.14f);
            else
                rowColour = Colours::background.brighter (0.07f);
        }

        g.setColour (rowColour);
        g.fillRect ((float) area.getX(), y, (float) area.getWidth(), rowHeight);

        if (p % 12 == 0)
        {
            g.setColour (Colours::gridBar);
            g.drawHorizontalLine ((int) (y + rowHeight), (float) area.getX(), (float) area.getRight());
        }
    }

    // Fuera del clip, más oscuro
    auto cx1 = beatToX (clip->getStartBeat().inBeats()), cx2 = beatToX (clip->getEndBeat().inBeats());
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRect (juce::Rectangle<float> ((float) area.getX(), (float) area.getY(), cx1 - area.getX(), (float) area.getHeight()));
    g.fillRect (juce::Rectangle<float> (cx2, (float) area.getY(), area.getRight() - cx2, (float) area.getHeight()));

    // Líneas verticales de la rejilla
    auto grid = getGrid();
    int bpb = 4;

    if (auto* ts = audio.getEdit().tempoSequence.getTimeSig (0))
        bpb = juce::jmax (1, ts->numerator.get());

    auto first = std::floor (scrollBeats / grid) * grid;
    auto last = xToBeat ((float) area.getRight());
    bool drawGrid = grid * pixelsPerBeat >= 6.0;

    for (double b = first; b <= last; b += grid)
    {
        auto isBar = std::abs (b / bpb - std::round (b / bpb)) < 1.0e-6;
        auto isBeat = std::abs (b - std::round (b)) < 1.0e-6;

        if (! (isBar || isBeat || drawGrid))
            continue;

        g.setColour (isBar ? Colours::gridBar.brighter (0.2f) : isBeat ? Colours::gridBar : Colours::gridBeat);
        g.drawVerticalLine ((int) beatToX (b), (float) area.getY(), (float) area.getBottom());
    }
}

void PianoRoll::paintNotes (juce::Graphics& g)
{
    auto* list = getList();
    auto area = getNotesArea();
    juce::Graphics::ScopedSaveState s (g);
    g.reduceClipRegion (area);

    for (auto* n : list->getNotes())
    {
        auto b = getNoteBounds (*n).reduced (0.0f, 0.5f);

        if (b.getRight() < area.getX() || b.getX() > area.getRight())
            continue;

        bool sel = isSelected (*n);
        auto vel = n->getVelocity() / 127.0f;
        auto c = sel ? Colours::accent : Colours::accentAlt.withMultipliedBrightness (0.55f + 0.55f * vel);

        if (n->isMute())
            c = Colours::textDim.withAlpha (sel ? 0.8f : 0.4f);   // nota silenciada

        g.setColour (c);
        g.fillRoundedRectangle (b, 2.0f);
        g.setColour (sel ? Colours::text : Colours::background.withAlpha (0.6f));
        g.drawRoundedRectangle (b, 2.0f, 1.0f);

        if (b.getWidth() > 34.0f && rowHeight >= 11.0f)
        {
            g.setColour (Colours::background);
            g.setFont (juce::FontOptions (rowHeight - 3.0f));
            g.drawText (noteName (n->getNoteNumber()), b.reduced (3.0f, 0.0f), juce::Justification::centredLeft, false);
        }
    }
}

void PianoRoll::paintKeys (juce::Graphics& g)
{
    auto area = getKeysArea();
    juce::Graphics::ScopedSaveState s (g);
    g.reduceClipRegion (area);
    g.fillAll (Colours::panel);

    for (int p = 0; p < 128; ++p)
    {
        auto y = pitchToY (p);

        if (y > area.getBottom() || y + rowHeight < area.getY())
            continue;

        bool black = isBlackKey (p);
        auto key = juce::Rectangle<float> (0.0f, y, black ? keysWidth * 0.62f : (float) keysWidth, rowHeight);

        g.setColour (p == lastPreviewPitch ? Colours::accent : black ? juce::Colour (0xff111214) : juce::Colour (0xffd9dbe0));
        g.fillRect (key.reduced (0.0f, 0.5f));

        if (p % 12 == 0)
        {
            g.setColour (juce::Colour (0xff3a3d44));
            g.setFont (juce::FontOptions (juce::jmin (11.0f, rowHeight)));
            g.drawText (noteName (p), key.withTrimmedLeft (keysWidth * 0.45f), juce::Justification::centredLeft, false);
        }
    }

    g.setColour (Colours::outline);
    g.drawVerticalLine (keysWidth - 1, (float) area.getY(), (float) area.getBottom());
}

void PianoRoll::paintRuler (juce::Graphics& g)
{
    auto area = getRulerArea();
    auto* clip = getClip();
    juce::Graphics::ScopedSaveState s (g);

    g.setColour (Colours::panel);
    g.fillRect (0, area.getY(), keysWidth, area.getHeight());

    g.reduceClipRegion (area);
    g.setColour (Colours::panelLight);
    g.fillRect (area);

    // Zona del clip
    auto cx1 = beatToX (clip->getStartBeat().inBeats()), cx2 = beatToX (clip->getEndBeat().inBeats());
    g.setColour (Colours::accentAlt.withAlpha (0.35f));
    g.fillRect (juce::Rectangle<float> (cx1, (float) area.getY() + 2.0f, cx2 - cx1, 5.0f));

    int bpb = 4;

    if (auto* ts = audio.getEdit().tempoSequence.getTimeSig (0))
        bpb = juce::jmax (1, ts->numerator.get());

    g.setFont (juce::FontOptions (11.0f));

    for (int beat = (int) std::floor (scrollBeats); beat <= (int) std::ceil (xToBeat ((float) area.getRight())); ++beat)
    {
        auto x = beatToX (beat);

        if (beat % bpb == 0)
        {
            g.setColour (Colours::textDim);
            g.drawVerticalLine ((int) x, (float) area.getY() + 6.0f, (float) area.getBottom());
            g.setColour (Colours::text);
            g.drawText (juce::String (beat / bpb + 1), (int) x + 3, area.getY() + 5, 40, area.getHeight() - 5,
                        juce::Justification::centredLeft);
        }
        else if (pixelsPerBeat > 20.0)
        {
            auto sub = juce::String (beat / bpb + 1) + "." + juce::String (beat % bpb + 1);
            g.setColour (Colours::outline);
            g.drawVerticalLine ((int) x, (float) area.getBottom() - 6.0f, (float) area.getBottom());

            if (pixelsPerBeat > 60.0)
            {
                g.setColour (Colours::textDim);
                g.drawText (sub, (int) x + 3, area.getY() + 5, 40, area.getHeight() - 5, juce::Justification::centredLeft);
            }
        }
    }
}

void PianoRoll::paintVelocity (juce::Graphics& g)
{
    auto area = getVelocityArea();
    juce::Graphics::ScopedSaveState s (g);

    g.setColour (Colours::panel);
    g.fillRect (0, area.getY(), keysWidth, area.getHeight());
    g.setColour (Colours::textDim);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText (txt ("Velocidad"), 4, area.getY() + 2, keysWidth - 6, 14, juce::Justification::centredLeft);

    g.reduceClipRegion (area);
    g.setColour (Colours::background.darker (0.2f));
    g.fillRect (area);
    g.setColour (Colours::outline);
    g.drawHorizontalLine (area.getY(), (float) area.getX(), (float) area.getRight());

    auto inner = area.reduced (0, 6);

    for (auto* n : getList()->getNotes())
    {
        auto x = getNoteBounds (*n).getX();

        if (x < area.getX() - 4 || x > area.getRight())
            continue;

        auto h = inner.getHeight() * n->getVelocity() / 127.0f;
        auto top = inner.getBottom() - h;
        bool sel = isSelected (*n);

        g.setColour (sel ? Colours::accent : Colours::accentAlt.withAlpha (0.8f));
        g.fillRect (juce::Rectangle<float> (x, top, 2.0f, h));
        g.fillEllipse (x - 3.0f, top - 3.0f, 7.0f, 7.0f);
    }
}

//==============================================================================
std::vector<ParameterBox::Group> PianoRoll::getParameterGroups()
{
    std::vector<ParameterBox::Group> groups;
    auto* clip = getClip();
    auto* track = clip != nullptr ? dynamic_cast<te::AudioTrack*> (clip->getTrack()) : nullptr;

    if (track == nullptr)
        return groups;

    const auto add = [&groups] (te::Plugin& plugin, const juce::String& prefix)
    {
        groups.push_back ({ &plugin, plugin.getAutomatableParameters(), [prefix] (te::AutomatableParameter& p)
        {
            // Los de Grillo y compañía ya dicen de qué sonido son
            if (dynamic_cast<ParameterCatalogue*> (p.getPlugin()) != nullptr)
                return AudioEngine::getParameterDisplayName (p);

            return prefix + spanishParamName (p.paramID, p.getParameterName());
        } });
    };

    if (auto* instrument = AudioEngine::getInstrumentOf (*track))
        add (*instrument, instrument->getName() + ": ");

    if (auto* vp = track->getVolumePlugin())
        add (*vp, txt ("Pista: "));

    return groups;
}

void PianoRoll::refreshParameterList()
{
    const auto previous = automationParam;
    te::AutomatableParameter* chosen = nullptr;
    const auto groups = getParameterGroups();

    // El que había (o el mismo, si ahora es otro clip); si no, el corte del filtro, que es el más usado
    for (int pass = 0; pass < 4 && chosen == nullptr; ++pass)
        for (auto& g : groups)
            for (auto* p : g.params)
                if (chosen == nullptr && (pass == 0 ? p == previous.get()
                                        : pass == 1 ? p->paramID == automationParamID && g.plugin->getPluginType() == automationPluginType
                                        : pass == 2 ? p->paramID == "filterFreq" : true))
                    chosen = p;

    setAutomationParam (chosen);
}

void PianoRoll::setAutomationParam (te::AutomatableParameter* p)
{
    automationParam = p;
    juce::String name;

    if (p != nullptr)
        for (auto& g : getParameterGroups())
            if (g.plugin.get() == p->getPlugin())
            {
                name = g.name (*p);
                automationParamID = p->paramID;
                automationPluginType = g.plugin->getPluginType();
            }

    paramBox.show (p, name);
    repaint();
}

te::AutomatableParameter* PianoRoll::getAutomationParam() const
{
    return automationParam.get();
}

float PianoRoll::automationValueToY (te::AutomatableParameter& p, float value) const
{
    auto area = getAutomationArea().reduced (0, 8);
    auto r = p.getValueRange();
    auto norm = r.getLength() > 0.0f ? (value - r.getStart()) / r.getLength() : 0.0f;
    return area.getBottom() - juce::jlimit (0.0f, 1.0f, norm) * area.getHeight();
}

float PianoRoll::yToAutomationValue (te::AutomatableParameter& p, float y) const
{
    auto area = getAutomationArea().reduced (0, 8);
    auto norm = juce::jlimit (0.0f, 1.0f, (area.getBottom() - y) / (float) juce::jmax (1, area.getHeight()));
    auto r = p.getValueRange();
    return p.snapToState (r.getStart() + norm * r.getLength());
}

int PianoRoll::automationPointAt (juce::Point<int> pos) const
{
    auto* p = getAutomationParam();

    if (p == nullptr)
        return -1;

    auto& curve = p->getCurve();
    auto& tempo = audio.getEdit().tempoSequence;

    for (int i = curve.getNumPoints(); --i >= 0;)
    {
        auto x = beatToX (tempo.toBeats (curve.getPointTime (i)).inBeats());
        auto y = automationValueToY (*p, curve.getPointValue (i));

        if (juce::Point<float> (x, y).getDistanceFrom (pos.toFloat()) < 7.0f)
            return i;
    }

    return -1;
}

void PianoRoll::paintAutomation (juce::Graphics& g)
{
    auto area = getAutomationArea();
    juce::Graphics::ScopedSaveState s (g);

    g.setColour (Colours::panel);
    g.fillRect (0, area.getY(), keysWidth, area.getHeight());
    g.setColour (Colours::textDim);
    g.setFont (juce::FontOptions (11.0f));
    g.drawFittedText (txt ("Autom."), 4, area.getY() + 2, keysWidth - 6, 14, juce::Justification::centredLeft, 1);

    g.reduceClipRegion (area);
    g.setColour (Colours::background.darker (0.35f));
    g.fillRect (area);
    g.setColour (Colours::outline);
    g.drawHorizontalLine (area.getY(), (float) area.getX(), (float) area.getRight());

    auto* p = getAutomationParam();

    if (p == nullptr)
        return;

    auto& curve = p->getCurve();
    auto& tempo = audio.getEdit().tempoSequence;

    // Valor actual (línea discontinua) si no hay automatización
    if (curve.getNumPoints() == 0)
    {
        auto y = automationValueToY (*p, p->getCurrentValue());
        float dashes[] = { 4.0f, 4.0f };
        g.setColour (Colours::accent.withAlpha (0.5f));
        g.drawDashedLine ({ (float) area.getX(), y, (float) area.getRight(), y }, dashes, 2, 1.0f);
        g.setColour (Colours::textDim);
        g.drawText (txt ("Clic para añadir puntos de automatización · ") + p->getCurrentValueAsStringWithLabel(),
                    area.reduced (8, 4), juce::Justification::topLeft);
        return;
    }

    // Curva: se muestrea a lo ancho
    juce::Path path;
    bool started = false;

    for (int x = area.getX(); x <= area.getRight(); x += 2)
    {
        auto t = tempo.toTime (te::BeatPosition::fromBeats (xToBeat ((float) x)));
        auto y = automationValueToY (*p, curve.getValueAt (t, p->getCurrentValue()));

        if (! started)  { path.startNewSubPath ((float) x, y); started = true; }
        else            path.lineTo ((float) x, y);
    }

    g.setColour (Colours::accent);
    g.strokePath (path, juce::PathStrokeType (1.6f));

    for (int i = 0; i < curve.getNumPoints(); ++i)
    {
        auto x = beatToX (tempo.toBeats (curve.getPointTime (i)).inBeats());
        auto y = automationValueToY (*p, curve.getPointValue (i));
        g.setColour (i == autoPointIndex && drag == Drag::autoPoint ? Colours::text : Colours::accent);
        g.fillEllipse (x - 4.0f, y - 4.0f, 8.0f, 8.0f);
    }

    if (drag == Drag::autoPoint && autoPointIndex >= 0)
    {
        g.setColour (Colours::text);
        g.drawText (p->valueToString (curve.getPointValue (autoPointIndex)) + " " + p->getLabel(),
                    area.reduced (8, 4), juce::Justification::topRight);
    }
}

//==============================================================================
void PianoRoll::mouseDown (const juce::MouseEvent& e)
{
    if (onActivated)
        onActivated();

    auto* list = getList();

    if (list == nullptr)
        return;

    drag = Drag::none;
    dragCopied = false;
    helpText = {};
    auto pos = e.getPosition();
    auto beat = xToBeat ((float) e.x);
    auto& tempo = audio.getEdit().tempoSequence;
    bool allowSnap = ! e.mods.isCtrlDown();

    if (e.mods.isPopupMenu() && getNotesArea().contains (pos))
    {
        showToolMenu (true);
        return;
    }

    auto startMoveOrResize = [&] (te::MidiNote& n, bool allowResize)
    {
        auto b = getNoteBounds (n);
        drag = (allowResize && e.x >= b.getRight() - 5.0f && b.getWidth() > 10.0f) ? Drag::resizeNotes : Drag::moveNotes;
        dragStartBeat = beat;
        dragStartPitch = n.getNoteNumber();
        originals.clear();

        for (auto* sn : getSelectedNotes())
            originals.push_back ({ sn->state, sn->getNoteNumber(), sn->getStartBeat().inBeats(), sn->getLengthBeats().inBeats(), sn->getVelocity() });

        beginTransaction (drag == Drag::resizeNotes ? txt ("Cambiar duración de notas") : txt ("Mover notas"));
        previewNote (n.getNoteNumber(), n.getVelocity());
        setHelpForNote (n, pos);
    };

    auto selectClicked = [&] (te::MidiNote& n)
    {
        if (e.mods.isShiftDown())
        {
            if (isSelected (n))  selected.removeFirstMatchingValue (n.state);
            else                 selected.add (n.state);
        }
        else if (! isSelected (n))
        {
            selected.clear();
            selected.add (n.state);
        }

        rememberNote (n);
    };

    if (getKeysArea().contains (pos))
    {
        // Clic en el teclado lateral: suena y selecciona todas las notas de ese tono
        drag = Drag::keys;
        auto pitch = yToPitch ((float) e.y);
        previewNote (pitch);

        if (! e.mods.isShiftDown())
            selected.clear();

        for (auto* n : list->getNotes())
            if (n->getNoteNumber() == pitch)
                selected.addIfNotAlreadyThere (n->state);
    }
    else if (getRulerArea().contains (pos))
    {
        drag = Drag::ruler;
        audio.getTransport().setPosition (tempo.toTime (te::BeatPosition::fromBeats (snap (beat))));
    }
    else if (getNotesArea().contains (pos))
    {
        auto* n = noteAt (pos);

        switch (tool)
        {
            case Tool::pointer:
            case Tool::pencil:
            {
                if (n != nullptr)
                {
                    selectClicked (*n);
                    startMoveOrResize (*n, true);
                }
                else if (tool == Tool::pencil)
                {
                    // Lápiz: crea la nota y, sin soltar, se arrastra para darle duración
                    auto start = std::floor (beat / getGrid()) * getGrid() - getContentStart();

                    if (! allowSnap)
                        start = beat - getContentStart();

                    if (start >= 0.0)
                    {
                        beginTransaction (txt ("Crear nota"));
                        auto pitch = yToPitch ((float) e.y);

                        if (auto* created = list->addNote (pitch, te::BeatPosition::fromBeats (start),
                                                           te::BeatDuration::fromBeats (lastLength), lastVelocity, 0, um()))
                        {
                            selected.clear();
                            selected.add (created->state);
                            originals.clear();
                            originals.push_back ({ created->state, pitch, start, lastLength, lastVelocity });
                            drag = Drag::createNote;
                            dragStartBeat = start + getContentStart();
                            previewNote (pitch, lastVelocity);
                            setHelpForNote (*created, pos);
                        }
                    }
                }
                else
                {
                    selectionBeforeRubberBand = e.mods.isShiftDown() ? selected : juce::Array<juce::ValueTree>();

                    if (! e.mods.isShiftDown())
                        selected.clear();

                    drag = Drag::rubberBand;
                    rubberBand = { pos, pos };
                }
                break;
            }

            case Tool::eraser:
                beginTransaction (txt ("Borrar notas"));
                drag = Drag::erase;
                mouseDrag (e);
                break;

            case Tool::scissors:
                if (n != nullptr)
                {
                    // Tijeras: corta en el punto de la rejilla más cercano (Ctrl: libre).
                    // Si la nota está seleccionada, corta todas las seleccionadas en ese punto.
                    auto at = snap (beat, allowSnap) - getContentStart();
                    auto targets = isSelected (*n) ? getSelectedNotes() : juce::Array<te::MidiNote*> { n };
                    beginTransaction (txt ("Cortar notas"));

                    for (auto* t : targets)
                        MidiFunctions::split (*list, *t, at, um());
                }
                break;

            case Tool::glue:
                if (n != nullptr)
                {
                    // Pegamento: une las seleccionadas del mismo tono; si no hay selección,
                    // une la nota con la siguiente del mismo tono
                    juce::Array<te::MidiNote*> targets;

                    if (isSelected (*n) && getSelectedNotes().size() > 1)
                    {
                        targets = getSelectedNotes();
                    }
                    else
                    {
                        targets.add (n);
                        te::MidiNote* next = nullptr;

                        for (auto* o : list->getNotes())
                            if (o != n && o->getNoteNumber() == n->getNoteNumber() && o->getStartBeat() >= n->getStartBeat()
                                 && (next == nullptr || o->getStartBeat() < next->getStartBeat()))
                                next = o;

                        if (next != nullptr)
                            targets.add (next);
                    }

                    beginTransaction (txt ("Unir notas"));
                    MidiFunctions::glue (*list, targets, um());
                    selected.clear();
                }
                break;

            case Tool::velocity:
                if (n != nullptr)
                {
                    selectClicked (*n);
                    originals.clear();

                    for (auto* sn : getSelectedNotes())
                        originals.push_back ({ sn->state, sn->getNoteNumber(), sn->getStartBeat().inBeats(), sn->getLengthBeats().inBeats(), sn->getVelocity() });

                    beginTransaction (txt ("Cambiar velocidad"));
                    drag = Drag::velocityTool;
                    previewNote (n->getNoteNumber(), n->getVelocity());
                    setHelpForNote (*n, pos);
                }
                break;

            case Tool::mute:
                if (n != nullptr)
                {
                    auto targets = isSelected (*n) ? getSelectedNotes() : juce::Array<te::MidiNote*> { n };
                    bool mute = ! n->isMute();
                    beginTransaction (mute ? txt ("Silenciar notas") : txt ("Activar notas"));

                    for (auto* t : targets)
                        t->setMute (mute, um());
                }
                break;

            case Tool::brush:
                beginTransaction (txt ("Pintar notas"));
                brushLastBeat = -1.0;
                drag = Drag::brush;
                mouseDrag (e);
                break;
        }
    }
    else if (getVelocityArea().contains (pos))
    {
        drag = Drag::velocity;
        beginTransaction (txt ("Cambiar velocidad"));
        mouseDrag (e);
    }
    else if (showAutomation() && getAutomationArea().contains (pos))
    {
        if (auto* p = getAutomationParam())
        {
            // Alt + arrastrar un tramo: curvarlo (como Ableton)
            if (e.mods.isAltDown() && automationPointAt (pos) < 0)
            {
                auto& curve = p->getCurve();
                curveIndex = AutomationCurves::segmentAt (curve, tempo.toTime (te::BeatPosition::fromBeats (beat)));

                if (AutomationCurves::canBend (curve, curveIndex))
                {
                    beginTransaction (txt ("Curvar automatización"));
                    curveStart = curve.getPointCurve (curveIndex);
                    curveStartY = e.y;
                    drag = Drag::autoCurve;
                }

                repaint();
                return;
            }

            beginTransaction (txt ("Automatización"));
            autoPointIndex = automationPointAt (pos);

            if (autoPointIndex < 0)
            {
                auto t = tempo.toTime (te::BeatPosition::fromBeats (snap (beat, allowSnap)));
                autoPointIndex = p->getCurve().addPoint (t, yToAutomationValue (*p, (float) e.y), AutomationCurves::startingCurve (*p), um());
            }

            drag = Drag::autoPoint;
        }
    }

    repaint();
}

void PianoRoll::mouseDrag (const juce::MouseEvent& e)
{
    auto* list = getList();

    if (list == nullptr)
        return;

    auto beat = xToBeat ((float) e.x);
    bool allowSnap = ! e.mods.isCtrlDown();
    auto& tempo = audio.getEdit().tempoSequence;
    auto pos = e.getPosition();

    switch (drag)
    {
        case Drag::keys:
            previewNote (yToPitch ((float) e.y));
            break;

        case Drag::ruler:
            audio.getTransport().setPosition (tempo.toTime (te::BeatPosition::fromBeats (snap (beat, allowSnap))));
            break;

        case Drag::moveNotes:
        {
            if (e.getDistanceFromDragStart() < 3)
                break;

            // Alt + arrastrar = copiar: las originales se quedan y se mueven las copias
            if (e.mods.isAltDown() && ! dragCopied)
            {
                dragCopied = true;
                selected.clear();

                for (auto& o : originals)
                {
                    if (auto* copy = list->addNote (o.pitch, te::BeatPosition::fromBeats (o.start),
                                                    te::BeatDuration::fromBeats (o.length), o.velocity, 0, um()))
                    {
                        o.state = copy->state;
                        selected.add (copy->state);
                    }
                }
            }

            // La posición se ajusta a la rejilla (Ctrl: libre)
            auto delta = snap (beat - dragStartBeat, allowSnap);
            auto dp = yToPitch ((float) e.y) - dragStartPitch;

            for (auto& o : originals)
            {
                delta = juce::jmax (delta, -o.start);
                dp = juce::jlimit (-o.pitch, 127 - o.pitch, dp);
            }

            for (auto& o : originals)
            {
                if (auto* n = noteForState (o.state))
                {
                    n->setStartAndLength (te::BeatPosition::fromBeats (o.start + delta), te::BeatDuration::fromBeats (o.length), um());
                    n->setNoteNumber (o.pitch + dp, um());
                }
            }

            previewNote (dragStartPitch + dp);

            if (! originals.empty())
                if (auto* n = noteForState (originals.front().state))
                    setHelpForNote (*n, pos);
            break;
        }

        case Drag::resizeNotes:
        {
            // La duración es libre (como pediste); opcionalmente se ajusta a la rejilla
            bool snapIt = snapLengthToGrid() != e.mods.isCtrlDown();
            auto raw = beat - dragStartBeat;
            auto delta = snapIt ? snap (raw) : raw;
            auto minLen = snapIt ? getGrid() : 1.0 / 64.0;

            for (auto& o : originals)
                if (auto* n = noteForState (o.state))
                    n->setStartAndLength (n->getStartBeat(), te::BeatDuration::fromBeats (juce::jmax (minLen, o.length + delta)), um());

            if (! originals.empty())
            {
                if (auto* n = noteForState (originals.front().state))
                {
                    lastLength = n->getLengthBeats().inBeats();
                    setHelpForNote (*n, pos);
                }
            }
            break;
        }

        case Drag::createNote:
        {
            if (e.getDistanceFromDragStart() < 3 || originals.empty())
                break;

            bool snapIt = snapLengthToGrid() != e.mods.isCtrlDown();
            auto length = beat - dragStartBeat;

            if (snapIt)
                length = std::ceil (length / getGrid() - 1.0e-6) * getGrid();

            length = juce::jmax (snapIt ? getGrid() : 1.0 / 64.0, length);

            if (auto* n = noteForState (originals.front().state))
            {
                n->setStartAndLength (n->getStartBeat(), te::BeatDuration::fromBeats (length), um());
                lastLength = length;
                setHelpForNote (*n, pos);
            }
            break;
        }

        case Drag::erase:
            if (auto* n = noteAt (pos))
            {
                selected.removeFirstMatchingValue (n->state);
                list->removeNote (*n, um());
            }
            break;

        case Drag::brush:
        {
            // Pincel: pinta una nota en cada paso de rejilla por el que pasa el ratón
            auto grid = getGrid();
            auto stepBeat = std::floor (beat / grid) * grid;

            if (std::abs (stepBeat - brushLastBeat) < 1.0e-6)
                break;

            brushLastBeat = stepBeat;
            auto start = stepBeat - getContentStart();
            auto pitch = yToPitch ((float) e.y);

            if (start < 0.0)
                break;

            bool exists = false;

            for (auto* n : list->getNotes())
                if (n->getNoteNumber() == pitch && std::abs (n->getStartBeat().inBeats() - start) < 1.0e-6)
                    exists = true;

            if (! exists)
                if (auto* n = list->addNote (pitch, te::BeatPosition::fromBeats (start),
                                             te::BeatDuration::fromBeats (juce::jmin (lastLength, grid)), lastVelocity, 0, um()))
                    selected.add (n->state);

            previewNote (pitch, lastVelocity);
            break;
        }

        case Drag::velocityTool:
        {
            // Herramienta velocidad: arrastrar arriba/abajo sobre la nota
            auto delta = juce::roundToInt ((e.getMouseDownY() - e.y) / 2.0f);

            for (auto& o : originals)
                if (auto* n = noteForState (o.state))
                    n->setVelocity (juce::jlimit (1, 127, o.velocity + delta), um());

            if (! originals.empty())
            {
                if (auto* n = noteForState (originals.front().state))
                {
                    lastVelocity = n->getVelocity();
                    setHelpForNote (*n, pos);
                }
            }
            break;
        }

        case Drag::rubberBand:
        {
            rubberBand = juce::Rectangle<int> (e.getMouseDownPosition(), e.getPosition());
            selected = selectionBeforeRubberBand;

            for (auto* n : list->getNotes())
                if (getNoteBounds (*n).intersects (rubberBand.toFloat()))
                    selected.addIfNotAlreadyThere (n->state);
            break;
        }

        case Drag::velocity:
        {
            // Carril de velocidad: cambia la de las notas por las que pasa el ratón
            // (si hay selección, solo de las seleccionadas)
            auto inner = getVelocityArea().reduced (0, 6);
            auto vel = juce::jlimit (1, 127, juce::roundToInt ((inner.getBottom() - e.y) * 127.0f / (float) juce::jmax (1, inner.getHeight())));
            auto x0 = (float) juce::jmin (e.x, e.getMouseDownX()) - 4.0f;
            auto x1 = (float) e.x + 4.0f;
            auto sel = getSelectedNotes();

            for (auto* n : list->getNotes())
            {
                auto x = getNoteBounds (*n).getX();
                bool inRange = std::abs (x - (float) e.x) <= 4.0f || (e.mods.isShiftDown() && x >= x0 && x <= x1);

                if (inRange && (sel.isEmpty() || sel.contains (n)))
                {
                    n->setVelocity (vel, um());
                    lastVelocity = vel;
                    helpText = txt ("Velocidad: ") + juce::String (vel);
                    helpPos = pos;
                }
            }
            break;
        }

        case Drag::autoCurve:
        {
            if (auto* p = getAutomationParam(); p != nullptr && AutomationCurves::canBend (p->getCurve(), curveIndex))
            {
                const auto dyUp = (float) (curveStartY - e.y) / (float) juce::jmax (1, getAutomationArea().getHeight());
                p->getCurve().setCurveValue (curveIndex, AutomationCurves::bend (p->getCurve(), curveIndex, curveStart, dyUp), um());
            }
            break;
        }

        case Drag::autoPoint:
        {
            if (auto* p = getAutomationParam(); p != nullptr && autoPointIndex >= 0)
            {
                auto t = tempo.toTime (te::BeatPosition::fromBeats (snap (beat, allowSnap)));
                autoPointIndex = p->getCurve().movePoint (autoPointIndex, t, yToAutomationValue (*p, (float) e.y),
                                                          p->getValueRange(), false, um());
            }
            break;
        }

        case Drag::none:
        default:
            break;
    }

    repaint();
}

void PianoRoll::mouseUp (const juce::MouseEvent&)
{
    // La última nota editada marca la duración y la velocidad de las siguientes
    if ((drag == Drag::createNote || drag == Drag::resizeNotes) && ! originals.empty())
        if (auto* n = noteForState (originals.front().state))
            rememberNote (*n);

    if (drag == Drag::createNote || drag == Drag::resizeNotes || drag == Drag::moveNotes || drag == Drag::brush)
        extendClipToNotes();

    stopPreview();
    drag = Drag::none;
    helpText = {};
    originals.clear();
    repaint();
}

void PianoRoll::mouseMove (const juce::MouseEvent& e)
{
    auto pos = e.getPosition();

    if (getNotesArea().contains (pos))
    {
        auto* n = noteAt (pos);

        switch (tool)
        {
            case Tool::pencil:    setMouseCursor (n != nullptr ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::CrosshairCursor); return;
            case Tool::eraser:    setMouseCursor (juce::MouseCursor::CrosshairCursor); return;
            case Tool::scissors:  setMouseCursor (juce::MouseCursor::IBeamCursor); return;
            case Tool::glue:
            case Tool::mute:      setMouseCursor (juce::MouseCursor::PointingHandCursor); return;
            case Tool::velocity:  setMouseCursor (juce::MouseCursor::UpDownResizeCursor); return;
            case Tool::brush:     setMouseCursor (juce::MouseCursor::CrosshairCursor); return;
            case Tool::pointer:
            default: break;
        }

        if (n != nullptr)
        {
            auto b = getNoteBounds (*n);
            setMouseCursor (e.x >= b.getRight() - 5.0f && b.getWidth() > 10.0f ? juce::MouseCursor::LeftRightResizeCursor
                                                                               : juce::MouseCursor::DraggingHandCursor);
            return;
        }
    }
    else if (showAutomation() && getAutomationArea().contains (pos) && automationPointAt (pos) >= 0)
    {
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        return;
    }

    setMouseCursor (juce::MouseCursor::NormalCursor);
}

void PianoRoll::mouseDoubleClick (const juce::MouseEvent& e)
{
    auto* list = getList();
    auto pos = e.getPosition();

    if (list == nullptr)
        return;

    if (getNotesArea().contains (pos) && tool == Tool::pointer)
    {
        if (auto* n = noteAt (pos))
        {
            // Doble clic sobre una nota: borrarla (como en Ableton)
            beginTransaction (txt ("Borrar nota"));
            selected.removeFirstMatchingValue (n->state);
            list->removeNote (*n, um());
        }
        else
        {
            // Doble clic en vacío: nota nueva con la duración y velocidad de la última
            auto grid = getGrid();
            auto start = std::floor (xToBeat ((float) e.x) / grid) * grid - getContentStart();

            if (start >= 0.0)
            {
                beginTransaction (txt ("Crear nota"));
                auto pitch = yToPitch ((float) e.y);

                if (auto* n = list->addNote (pitch, te::BeatPosition::fromBeats (start), te::BeatDuration::fromBeats (lastLength),
                                             lastVelocity, 0, um()))
                {
                    selected.clear();
                    selected.add (n->state);
                    previewNote (pitch, lastVelocity);
                    juce::Timer::callAfterDelay (250, [this] { stopPreview(); });
                }
            }
        }
    }
    else if (showAutomation() && getAutomationArea().contains (pos))
    {
        if (auto* p = getAutomationParam())
        {
            auto i = automationPointAt (pos);

            if (i >= 0)
            {
                beginTransaction (txt ("Borrar punto"));
                p->getCurve().removePoint (i, um());
            }
            else if (e.mods.isAltDown())
            {
                // Alt + doble clic en un tramo: recto otra vez
                auto& tempo = audio.getEdit().tempoSequence;
                auto seg = AutomationCurves::segmentAt (p->getCurve(), tempo.toTime (te::BeatPosition::fromBeats (xToBeat ((float) e.x))));

                if (seg >= 0)
                {
                    beginTransaction (txt ("Enderezar automatización"));
                    p->getCurve().setCurveValue (seg, 0.0f, um());
                }
            }
        }
    }

    repaint();
}

void PianoRoll::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.mods.isCommandDown() || e.mods.isCtrlDown())
    {
        // Zoom horizontal alrededor del ratón
        auto beatAtMouse = xToBeat ((float) e.x);
        pixelsPerBeat = juce::jlimit (8.0, 600.0, pixelsPerBeat * (w.deltaY > 0 ? 1.15 : 1.0 / 1.15));
        scrollBeats = juce::jmax (0.0, beatAtMouse - (e.x - keysWidth) / pixelsPerBeat);
    }
    else if (e.mods.isAltDown())
    {
        // Zoom vertical
        rowHeight = juce::jlimit (6.0f, 28.0f, rowHeight * (w.deltaY > 0 ? 1.12f : 1.0f / 1.12f));
    }
    else if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
    {
        auto d = std::abs (w.deltaX) > 0.0f ? w.deltaX : w.deltaY;
        scrollBeats = juce::jmax (0.0, scrollBeats - d * 240.0 / pixelsPerBeat);
    }
    else
    {
        topNote = juce::jlimit (12.0, 127.0, topNote + w.deltaY * 12.0);
    }

    repaint();
}

//==============================================================================
void PianoRoll::deleteSelected()
{
    auto notes = getSelectedNotes();

    if (notes.isEmpty())
        return;

    beginTransaction (txt ("Borrar notas"));

    for (auto* n : notes)
        getList()->removeNote (*n, um());

    selected.clear();
    repaint();
}

void PianoRoll::copySelected()
{
    auto notes = getSelectedNotes();

    if (notes.isEmpty())
        return;

    double first = 1.0e9;

    for (auto* n : notes)
        first = juce::jmin (first, n->getStartBeat().inBeats());

    clipboard.clear();

    for (auto* n : notes)
        clipboard.push_back ({ n->getNoteNumber(), n->getStartBeat().inBeats() - first, n->getLengthBeats().inBeats(), n->getVelocity() });
}

void PianoRoll::paste()
{
    auto* list = getList();

    if (list == nullptr || clipboard.empty())
        return;

    // Se pega en el cursor de reproducción
    auto at = snap (audio.getEdit().tempoSequence.toBeats (audio.getTransport().getPosition()).inBeats()) - getContentStart();
    at = juce::jmax (0.0, at);

    beginTransaction (txt ("Pegar notas"));
    selected.clear();

    for (auto& d : clipboard)
        if (auto* n = list->addNote (d.pitch, te::BeatPosition::fromBeats (at + d.start), te::BeatDuration::fromBeats (d.length), d.velocity, 0, um()))
            selected.add (n->state);

    repaint();
}

void PianoRoll::duplicateSelected()
{
    auto notes = getSelectedNotes();
    auto* list = getList();

    if (notes.isEmpty() || list == nullptr)
        return;

    double first = 1.0e9, last = 0.0;

    for (auto* n : notes)
    {
        first = juce::jmin (first, n->getStartBeat().inBeats());
        last  = juce::jmax (last, n->getEndBeat().inBeats());
    }

    auto grid = getGrid();
    auto offset = std::ceil ((last - first) / grid - 1.0e-6) * grid;

    struct Copy { int pitch; double start, length; int vel; };
    std::vector<Copy> copies;

    for (auto* n : notes)
        copies.push_back ({ n->getNoteNumber(), n->getStartBeat().inBeats() + offset, n->getLengthBeats().inBeats(), n->getVelocity() });

    beginTransaction (txt ("Duplicar notas"));
    selected.clear();

    for (auto& c : copies)
        if (auto* n = list->addNote (c.pitch, te::BeatPosition::fromBeats (c.start), te::BeatDuration::fromBeats (c.length), c.vel, 0, um()))
            selected.add (n->state);

    repaint();
}

void PianoRoll::moveSelected (double beats, int semitones)
{
    auto notes = getSelectedNotes();

    if (notes.isEmpty())
        return;

    beginTransaction (semitones != 0 ? txt ("Transponer") : txt ("Mover notas"));

    for (auto* n : notes)
    {
        auto start = juce::jmax (0.0, n->getStartBeat().inBeats() + beats);
        n->setStartAndLength (te::BeatPosition::fromBeats (start), n->getLengthBeats(), um());
        n->setNoteNumber (juce::jlimit (0, 127, n->getNoteNumber() + semitones), um());
    }

    if (notes.size() == 1 && semitones != 0)
    {
        previewNote (notes.getFirst()->getNoteNumber());
        juce::Timer::callAfterDelay (200, [this] { stopPreview(); });
    }

    repaint();
}

bool PianoRoll::handleKey (const juce::KeyPress& key)
{
    if (getList() == nullptr)
        return false;

    auto cmd = key.getModifiers().isCommandDown();
    auto shift = key.getModifiers().isShiftDown();
    auto code = (int) juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) key.getKeyCode());

    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)   { deleteSelected(); return true; }
    if (key == juce::KeyPress::escapeKey)   { showToolMenu (true); return true; }

    if (key.isKeyCode (juce::KeyPress::upKey))     { moveSelected (0.0, shift ? 12 : 1); return true; }
    if (key.isKeyCode (juce::KeyPress::downKey))   { moveSelected (0.0, shift ? -12 : -1); return true; }
    if (key.isKeyCode (juce::KeyPress::leftKey))   { moveSelected (-getGrid(), 0); return true; }
    if (key.isKeyCode (juce::KeyPress::rightKey))  { moveSelected (getGrid(), 0); return true; }

    if (cmd && code == 'A')
    {
        selected.clear();

        for (auto* n : getList()->getNotes())
            selected.add (n->state);

        repaint();
        return true;
    }

    if (cmd && code == 'C')   { copySelected(); return true; }
    if (cmd && code == 'V')   { paste(); return true; }
    if (cmd && code == 'D')   { duplicateSelected(); return true; }

    // Q = cuantizar con la rejilla actual (como en Logic)
    if (! cmd && code == 'Q')
    {
        auto strength = lastValues().quantiseStrength / 100.0;
        auto ends = lastValues().quantiseEnds;
        auto grid = getGrid();
        applyFunction (txt ("Cuantizar"), [this, grid, strength, ends] (auto& notes)
                       { MidiFunctions::quantise (notes, grid, strength, ends, um()); });
        return true;
    }

    return false;
}

//==============================================================================
void PianoRoll::applyFunction (const juce::String& undoName, std::function<void (const juce::Array<te::MidiNote*>&)> fn)
{
    auto notes = getTargetNotes();

    if (notes.isEmpty())
        return;

    beginTransaction (undoName);
    fn (notes);
    repaint();
}

void PianoRoll::showFunctionsMenu()
{
    if (getClip() == nullptr)
        return;

    bool hasSelection = ! getSelectedNotes().isEmpty();

    juce::PopupMenu m;
    m.addSectionHeader (hasSelection ? txt ("Sobre las notas seleccionadas") : txt ("Sobre todas las notas del clip"));
    m.addItem (1, txt ("Cuantizar…\tQ"));
    m.addItem (2, txt ("Humanizar…"));
    m.addItem (3, txt ("Transponer…"));
    m.addSeparator();

    juce::PopupMenu vel;
    vel.addItem (4, txt ("Fijar velocidad…"));
    vel.addItem (5, txt ("Sumar / restar velocidad…"));
    vel.addItem (6, txt ("Escalar velocidad (%)…"));
    m.addSubMenu (txt ("Velocidad"), vel);

    juce::PopupMenu len;
    len.addItem (7, txt ("Legato (hasta la siguiente nota)"));
    len.addItem (8, txt ("Fijar duración…"));
    m.addSubMenu (txt ("Duración"), len);

    m.addItem (9, txt ("Invertir en el tiempo"));
    m.addSeparator();

    juce::PopupMenu notesMenu;
    notesMenu.addItem (11, txt ("Repetir notas (Note Repeat)…"));
    notesMenu.addItem (12, txt ("Quitar solapamientos"));
    notesMenu.addItem (13, txt ("Borrar notas duplicadas"));
    m.addSubMenu (txt ("Notas"), notesMenu);

    m.addItem (14, txt ("Cuantizar a la escala del clip"), getScaleRoot() >= 0);
    m.addSeparator();
    m.addItem (10, txt ("Seleccionar todo\tCtrl+A"));

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (functionsButton), [this] (int r)
    {
        if (r == 7)
            applyFunction (txt ("Legato"), [this] (auto& notes) { MidiFunctions::legato (notes, um()); });
        else if (r == 9)
            applyFunction (txt ("Invertir"), [this] (auto& notes) { MidiFunctions::reverse (notes, um()); });
        else if (r == 10)
            handleKey (juce::KeyPress ('A', juce::ModifierKeys::commandModifier, 0));
        else if (r == 12)
            applyFunction (txt ("Quitar solapamientos"), [this] (auto& notes) { MidiFunctions::removeOverlaps (notes, um()); });
        else if (r == 13)
            applyFunction (txt ("Borrar duplicadas"), [this] (auto& notes) { MidiFunctions::removeDuplicates (*getList(), notes, um()); });
        else if (r == 14)
        {
            auto root = getScaleRoot(), scale = getScaleIndex();
            applyFunction (txt ("Cuantizar a escala"), [this, root, scale] (auto& notes)
                           { MidiFunctions::quantiseToScale (notes, root, scale, um()); });
        }
        else if (r > 0)
            showFunctionPanel (r);
    });
}

void PianoRoll::showFunctionPanel (int id)
{
    auto& lv = lastValues();
    std::unique_ptr<FunctionPanel> panel;
    using P = FunctionPanel::Param;

    switch (id)
    {
        case 1:
        {
            auto grid = getGrid();
            panel = std::make_unique<FunctionPanel> (txt ("Cuantizar a ") + gridBox.getText().fromFirstOccurrenceOf (" ", false, false),
                std::vector<P> { { txt ("Fuerza"), 0.0, 100.0, lv.quantiseStrength, 1.0, " %" } },
                txt ("Cuantizar también el final de las notas"), lv.quantiseEnds,
                [this, grid] (std::vector<double> v, bool ends)
                {
                    lastValues().quantiseStrength = v[0];
                    lastValues().quantiseEnds = ends;
                    applyFunction (txt ("Cuantizar"), [this, grid, v, ends] (auto& notes)
                                   { MidiFunctions::quantise (notes, grid, v[0] / 100.0, ends, um()); });
                });
            break;
        }

        case 2:
            panel = std::make_unique<FunctionPanel> (txt ("Humanizar"),
                std::vector<P> { { txt ("Posición ±"), 0.0, 240.0, lv.humanPos, 1.0, " ticks" },
                                 { txt ("Velocidad ±"), 0.0, 64.0, lv.humanVel, 1.0, "" },
                                 { txt ("Duración ±"), 0.0, 240.0, lv.humanLen, 1.0, " ticks" } },
                juce::String(), false,
                [this] (std::vector<double> v, bool)
                {
                    lastValues().humanPos = v[0];
                    lastValues().humanVel = v[1];
                    lastValues().humanLen = v[2];
                    applyFunction (txt ("Humanizar"), [this, v] (auto& notes)
                    {
                        juce::Random r;
                        MidiFunctions::humanise (notes, v[0], (int) v[1], v[2], um(), r);
                    });
                });
            break;

        case 3:
            panel = std::make_unique<FunctionPanel> (txt ("Transponer"),
                std::vector<P> { { txt ("Semitonos"), -48.0, 48.0, lv.transpose, 1.0, "" } }, juce::String(), false,
                [this] (std::vector<double> v, bool)
                {
                    lastValues().transpose = v[0];
                    applyFunction (txt ("Transponer"), [this, v] (auto& notes) { MidiFunctions::transpose (notes, (int) v[0], um()); });
                });
            break;

        case 4:
            panel = std::make_unique<FunctionPanel> (txt ("Fijar velocidad"),
                std::vector<P> { { txt ("Velocidad"), 1.0, 127.0, lv.velSet, 1.0, "" } }, juce::String(), false,
                [this] (std::vector<double> v, bool)
                {
                    lastValues().velSet = v[0];
                    applyFunction (txt ("Fijar velocidad"), [this, v] (auto& notes) { MidiFunctions::setVelocity (notes, (int) v[0], um()); });
                });
            break;

        case 5:
            panel = std::make_unique<FunctionPanel> (txt ("Sumar / restar velocidad"),
                std::vector<P> { { txt ("Cantidad"), -127.0, 127.0, lv.velAdd, 1.0, "" } }, juce::String(), false,
                [this] (std::vector<double> v, bool)
                {
                    lastValues().velAdd = v[0];
                    applyFunction (txt ("Sumar velocidad"), [this, v] (auto& notes) { MidiFunctions::addVelocity (notes, (int) v[0], um()); });
                });
            break;

        case 6:
            panel = std::make_unique<FunctionPanel> (txt ("Escalar velocidad"),
                std::vector<P> { { txt ("Escala"), 10.0, 300.0, lv.velScale, 1.0, " %" } }, juce::String(), false,
                [this] (std::vector<double> v, bool)
                {
                    lastValues().velScale = v[0];
                    applyFunction (txt ("Escalar velocidad"), [this, v] (auto& notes) { MidiFunctions::scaleVelocity (notes, v[0], um()); });
                });
            break;

        case 11:
        {
            auto grid = getGrid();
            panel = std::make_unique<FunctionPanel> (txt ("Repetir notas"),
                std::vector<P> { { txt ("Repeticiones"), 1.0, 32.0, lv.repeatCount, 1.0, "" },
                                 { txt ("Cada (pasos)"), 1.0, 32.0, lv.repeatSteps, 1.0, txt (" de rejilla") } },
                juce::String(), false,
                [this, grid] (std::vector<double> v, bool)
                {
                    lastValues().repeatCount = v[0];
                    lastValues().repeatSteps = v[1];
                    applyFunction (txt ("Repetir notas"), [this, v, grid] (auto& notes)
                                   { MidiFunctions::repeat (*getList(), notes, (int) v[0], v[1] * grid, um()); });
                    extendClipToNotes();
                });
            break;
        }

        case 8:
            panel = std::make_unique<FunctionPanel> (txt ("Fijar duración"),
                std::vector<P> { { txt ("Duración"), 0.0625, 8.0, lv.length, 0.0625, txt (" tiempos") } }, juce::String(), false,
                [this] (std::vector<double> v, bool)
                {
                    lastValues().length = v[0];
                    applyFunction (txt ("Fijar duración"), [this, v] (auto& notes) { MidiFunctions::setLength (notes, v[0], um()); });
                });
            break;

        default:
            return;
    }

    juce::CallOutBox::launchAsynchronously (std::move (panel), functionsButton.getScreenBounds(), nullptr);
}

//==============================================================================
juce::String PianoRoll::getToolName (Tool t)
{
    switch (t)
    {
        case Tool::pointer:  return txt ("Puntero");
        case Tool::pencil:   return txt ("Lápiz");
        case Tool::eraser:   return txt ("Goma");
        case Tool::scissors: return txt ("Tijeras");
        case Tool::glue:     return txt ("Pegamento");
        case Tool::velocity: return txt ("Velocidad");
        case Tool::mute:     return txt ("Silenciar");
        case Tool::brush:    return txt ("Pincel");
    }

    return {};
}

void PianoRoll::setTool (Tool t)
{
    tool = t;
    toolButton.setButtonText (getToolName (t) + txt (" ▾"));
    repaint();
}

void PianoRoll::showToolMenu (bool atMouse)
{
    const Tool tools[] = { Tool::pointer, Tool::pencil, Tool::eraser, Tool::scissors,
                           Tool::glue, Tool::velocity, Tool::mute, Tool::brush };
    const char* hints[] = { "seleccionar, mover, alargar", "clic crea, arrastra para la duración", "borrar notas",
                            "cortar notas en dos", "unir notas del mismo tono", "arrastrar arriba/abajo",
                            "silenciar notas sin borrarlas", "pintar notas en la rejilla" };

    juce::PopupMenu m;
    m.addSectionHeader (txt ("Herramienta"));

    for (int i = 0; i < 8; ++i)
        m.addItem (i + 1, getToolName (tools[i]) + "   (" + txt (hints[i]) + ")", true, tool == tools[i]);

    auto options = juce::PopupMenu::Options();
    options = atMouse ? options.withMousePosition() : options.withTargetComponent (toolButton);

    m.showMenuAsync (options, [this, tools] (int r)
    {
        if (r > 0)
            setTool (tools[r - 1]);
    });
}

void PianoRoll::rememberNote (te::MidiNote& n)
{
    lastLength = n.getLengthBeats().inBeats();
    lastVelocity = n.getVelocity();
}

void PianoRoll::extendClipToNotes()
{
    auto* clip = getClip();

    if (clip == nullptr)
        return;

    double end = 0.0;

    for (auto* n : clip->getSequence().getNotes())
        end = juce::jmax (end, getContentStart() + n->getEndBeat().inBeats());

    // Si alguna nota sale del clip, el clip se alarga hasta el siguiente compás
    if (end > clip->getEndBeat().inBeats() + 1.0e-6)
    {
        int bpb = 4;

        if (auto* ts = audio.getEdit().tempoSequence.getTimeSig (0))
            bpb = juce::jmax (1, ts->numerator.get());

        auto newEnd = std::ceil (end / bpb) * bpb;
        clip->setEnd (audio.getEdit().tempoSequence.toTime (te::BeatPosition::fromBeats (newEnd)), true);
    }
}

int PianoRoll::getScaleRoot() const
{
    if (auto* clip = getClip())
        return (int) clip->state.getProperty ("valleyScaleRoot", -1);

    return -1;
}

int PianoRoll::getScaleIndex() const
{
    if (auto* clip = getClip())
        return (int) clip->state.getProperty ("valleyScaleIndex", 0);

    return 0;
}

juce::String PianoRoll::formatPosition (double beat) const
{
    // Como Logic: compás tiempo semicorchea tick (240 ticks por semicorchea)
    int bpb = 4;

    if (auto* ts = audio.getEdit().tempoSequence.getTimeSig (0))
        bpb = juce::jmax (1, ts->numerator.get());

    auto totalTicks = juce::roundToInt (beat * MidiFunctions::ticksPerBeat);
    auto bar = totalTicks / (bpb * 960);
    auto rest = totalTicks % (bpb * 960);
    return juce::String (bar + 1) + " " + juce::String (rest / 960 + 1) + " " + juce::String ((rest % 960) / 240 + 1)
           + " " + juce::String (rest % 240 + 1);
}

juce::String PianoRoll::formatLength (double beats) const
{
    int bpb = 4;

    if (auto* ts = audio.getEdit().tempoSequence.getTimeSig (0))
        bpb = juce::jmax (1, ts->numerator.get());

    auto totalTicks = juce::roundToInt (beats * MidiFunctions::ticksPerBeat);
    auto bars = totalTicks / (bpb * 960);
    auto rest = totalTicks % (bpb * 960);
    return juce::String (bars) + " " + juce::String (rest / 960) + " " + juce::String ((rest % 960) / 240) + " " + juce::String (rest % 240);
}

void PianoRoll::setHelpForNote (te::MidiNote& n, juce::Point<int> pos)
{
    helpText = txt ("Nota: ") + juce::MidiMessage::getMidiNoteName (n.getNoteNumber(), true, true, 4)
             + txt ("\nPosición: ") + formatPosition (getContentStart() + n.getStartBeat().inBeats())
             + txt ("\nDuración: ") + formatLength (n.getLengthBeats().inBeats())
             + txt ("\nVelocidad: ") + juce::String (n.getVelocity());
    helpPos = pos;
}

//==============================================================================
namespace
{
    /** Panel «Clip ▾»: cuantización no destructiva, swing, escala y ajustes de edición. */
    class ClipPanel  : public juce::Component
    {
    public:
        ClipPanel (te::MidiClip& c, te::Engine& engine, bool snapLengthNow, std::function<void (bool)> onSnapLength, std::function<void()> onChange)
            : clip (&c), changed (std::move (onChange)), snapChanged (std::move (onSnapLength))
        {
            auto addLabel = [this] (juce::Label& l, const char* text)
            {
                l.setText (txt (text), juce::dontSendNotification);
                l.setColour (juce::Label::textColourId, Colours::textDim);
                addAndMakeVisible (l);
            };

            title.setText (txt ("Ajustes del clip"), juce::dontSendNotification);
            title.setFont (juce::FontOptions (15.0f, juce::Font::bold));
            addAndMakeVisible (title);

            // Cuantización no destructiva (como en el inspector de región de Logic)
            addLabel (quantLabel, "Cuantizar (sin cambiar las notas)");
            const char* qNames[] = { "Desactivada", "Negras (1/4)", "Corcheas (1/8)", "Tresillos de corchea", "Semicorcheas (1/16)", "Fusas (1/32)" };
            const char* qTypes[] = { "(none)", "1 beat", "1/2 beat", "1/3 beat", "1/4 beat", "1/8 beat" };

            for (int i = 0; i < 6; ++i)
            {
                quantBox.addItem (txt (qNames[i]), i + 1);
                types.add (qTypes[i]);
            }

            auto current = clip->getQuantisation().getType (false);
            quantBox.setSelectedId (juce::jmax (1, types.indexOf (current) + 1), juce::dontSendNotification);
            quantBox.onChange = [this] { apply(); };
            addAndMakeVisible (quantBox);

            addLabel (strengthLabel, "Fuerza");
            strength.setRange (0.0, 100.0, 1.0);
            strength.setTextValueSuffix (" %");
            strength.setValue (clip->getQuantisation().getProportion() * 100.0, juce::dontSendNotification);
            strength.onValueChange = [this] { apply(); };
            addAndMakeVisible (strength);

            // Swing (plantillas de groove de Tracktion)
            addLabel (swingLabel, "Swing");
            swingBox.addItem (txt ("Sin swing"), 1);
            auto grooves = engine.getGrooveTemplateManager().getTemplateNames();

            for (auto& name : { juce::String ("Basic 8th Swing"), juce::String ("Basic 16th Swing") })
                if (grooves.contains (name))
                    grooveNames.add (name);

            for (int i = 0; i < grooveNames.size(); ++i)
                swingBox.addItem (grooveNames[i].contains ("8th") ? txt ("Swing de corcheas") : txt ("Swing de semicorcheas"), i + 2);

            swingBox.setSelectedId (juce::jmax (1, grooveNames.indexOf (clip->getGrooveTemplate()) + 2), juce::dontSendNotification);
            swingBox.onChange = [this] { apply(); };
            addAndMakeVisible (swingBox);

            swingAmount.setRange (0.0, 100.0, 1.0);
            swingAmount.setTextValueSuffix (" %");
            swingAmount.setValue (clip->getGrooveStrength() * 100.0, juce::dontSendNotification);
            swingAmount.onValueChange = [this] { apply(); };
            addAndMakeVisible (swingAmount);

            // Escala
            addLabel (scaleLabel, "Escala");
            rootBox.addItem (txt ("Ninguna"), 1);
            const char* roots[] = { "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" };

            for (int i = 0; i < 12; ++i)
                rootBox.addItem (txt (roots[i]), i + 2);

            rootBox.setSelectedId ((int) clip->state.getProperty ("valleyScaleRoot", -1) + 2, juce::dontSendNotification);
            rootBox.onChange = [this] { apply(); };
            addAndMakeVisible (rootBox);

            auto& scales = MidiFunctions::getScales();

            for (int i = 0; i < (int) scales.size(); ++i)
                scaleBox.addItem (txt (scales[(size_t) i].name), i + 1);

            scaleBox.setSelectedId ((int) clip->state.getProperty ("valleyScaleIndex", 0) + 1, juce::dontSendNotification);
            scaleBox.onChange = [this] { apply(); };
            addAndMakeVisible (scaleBox);

            // Edición
            snapLength.setButtonText (txt ("Ajustar la duración de las notas a la rejilla"));
            snapLength.setToggleState (snapLengthNow, juce::dontSendNotification);
            snapLength.onClick = [this] { if (snapChanged) snapChanged (snapLength.getToggleState()); };
            addAndMakeVisible (snapLength);

            setSize (380, 252);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (12);
            title.setBounds (r.removeFromTop (24));
            r.removeFromTop (6);
            quantLabel.setBounds (r.removeFromTop (20));
            quantBox.setBounds (r.removeFromTop (26));
            r.removeFromTop (4);
            auto row = r.removeFromTop (24);
            strengthLabel.setBounds (row.removeFromLeft (70));
            strength.setBounds (row);
            r.removeFromTop (10);
            row = r.removeFromTop (26);
            swingLabel.setBounds (row.removeFromLeft (70));
            swingBox.setBounds (row.removeFromLeft (180));
            row.removeFromLeft (6);
            swingAmount.setBounds (row);
            r.removeFromTop (10);
            row = r.removeFromTop (26);
            scaleLabel.setBounds (row.removeFromLeft (70));
            rootBox.setBounds (row.removeFromLeft (90));
            row.removeFromLeft (6);
            scaleBox.setBounds (row);
            r.removeFromTop (12);
            snapLength.setBounds (r.removeFromTop (24));
        }

    private:
        te::MidiClip::Ptr clip;
        std::function<void()> changed;
        std::function<void (bool)> snapChanged;
        juce::StringArray types, grooveNames;
        juce::Label title, quantLabel, strengthLabel, swingLabel, scaleLabel;
        juce::ComboBox quantBox, swingBox, rootBox, scaleBox;
        juce::Slider strength { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight },
                     swingAmount { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
        juce::ToggleButton snapLength;

        void apply()
        {
            auto* um = &clip->edit.getUndoManager();
            um->beginNewTransaction (txt ("Ajustes del clip"));

            auto q = clip->getQuantisation();
            q.setType (types[quantBox.getSelectedId() - 1]);
            q.setProportion ((float) (strength.getValue() / 100.0));
            clip->setQuantisation (q);

            auto swing = swingBox.getSelectedId() - 2;
            clip->setGrooveTemplate (juce::isPositiveAndBelow (swing, grooveNames.size()) ? grooveNames[swing] : juce::String());
            clip->setGrooveStrength ((float) (swingAmount.getValue() / 100.0));

            clip->state.setProperty ("valleyScaleRoot", rootBox.getSelectedId() - 2, um);
            clip->state.setProperty ("valleyScaleIndex", scaleBox.getSelectedId() - 1, um);

            if (changed)
                changed();
        }
    };
}

void PianoRoll::showClipPanel()
{
    auto* clip = getClip();

    if (clip == nullptr)
        return;

    auto panel = std::make_unique<ClipPanel> (*clip, audio.getEngine(), snapLength,
                                              [this] (bool b) { snapLength = b; },
                                              [this] { repaint(); });

    juce::CallOutBox::launchAsynchronously (std::move (panel), clipButton.getScreenBounds(), nullptr);
}

//==============================================================================
void PianoRoll::timerCallback()
{
    if (! isShowing())
        return;

    // Si el clip se ha borrado (o se ha deshecho su creación), cerramos
    if (clipID.isValid() && getClip() == nullptr)
    {
        clipID = {};
        selected.clear();
        repaint();
        return;
    }

    if (getClip() == nullptr)
        return;

    titleLabel.setText (getClip()->getName(), juce::dontSendNotification);

    auto beat = audio.getEdit().tempoSequence.toBeats (audio.getTransport().getPosition()).inBeats();
    auto x = beatToX (beat);

    // Sigue al cursor al reproducir
    if (audio.getTransport().isPlaying() && drag == Drag::none)
    {
        auto visible = (getWidth() - keysWidth) / pixelsPerBeat;

        if (beat > scrollBeats + visible * 0.95 || beat < scrollBeats)
        {
            scrollBeats = juce::jmax (0.0, beat - visible * 0.05);
            repaint();
            return;
        }
    }

    if (std::abs (x - lastPlayheadX) > 0.5f || audio.getTransport().isPlaying())
        repaint();
}

}
