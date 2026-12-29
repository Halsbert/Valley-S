#include "OriginBrowser.h"
#include "Engine/AudioEngine.h"

namespace valley::origin2::ui
{
namespace
{
    constexpr const char* favoritesKey = "origin2Favorites";
    constexpr int starWidth = 30, rowHeight = 25;
    const juce::Rectangle<int> listArea (166, 44, 556, 440), aboutArea (734, 44, 350, 150), varyArea (734, 202, 350, 236);

    juce::String keyOf (const Presets::Item& i)     { return i.file == juce::File() ? "factory/" + i.name : "user/" + i.file.getRelativePathFrom (Presets::folder()).replaceCharacter ('\\', '/'); }
    juce::String plain (const juce::String& t)      { return t.toLowerCase(); }
}

/** Cuánto cambia: una barra que se arrastra. No es un parámetro del sonido. */
struct Browser::Amount final  : public juce::Slider
{
    Amount()  : juce::Slider (juce::Slider::LinearBar, juce::Slider::NoTextBox)
    {
        setTitle ("Variation Amount");
        setTooltip ("How far each variation goes from the original sound");
        setRange (1, 100, 1);
        setDoubleClickReturnValue (true, 30);
        setWantsKeyboardFocus (true);
        setTextValueSuffix (" %");
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (tone::groove);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (tone::amber.withAlpha (isMouseOverOrDragging() ? 0.95f : 0.8f));
        g.fillRoundedRectangle (r.reduced (3.0f).withWidth (juce::jmax (4.0f, (r.getWidth() - 6.0f) * (float) valueToProportionOfLength (getValue()))), 2.5f);
        if (hasKeyboardFocus (false)) focusRing (g, r);
    }
};

Browser::Browser (Shared& s)
    : shared (s), close ("Close Presets", "Back to the page", Icon::shrink), open ("Open...", "Open a preset file"), save ("Save As...", "Save this sound as a preset, with its samples inside"), folder ("Show Folder", "Your presets, in the file browser"),
      make ("New Variation", "A different version of this sound, always starting from the original"), previous ("Previous Seed", "The variation before this one", Icon::left), next ("Next Seed", "The variation after this one", Icon::right),
      seed ("Seed", "The same sound, amount, locks and seed always give the same variation. Click to type one"), back ("Original", "Back to the sound the variations come from"), amount (std::make_unique<Amount>())
{
    setTitle ("Presets");
    recipe = shared.synth.getRecipe();

    field.setTitle ("Search Presets");
    field.setFont (font (13.5f));
    field.setTextToShowWhenEmpty ("Search by name or tag", tone::faint);
    field.setColour (juce::TextEditor::backgroundColourId, tone::groove);
    field.setColour (juce::TextEditor::textColourId, tone::light);
    field.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    field.setColour (juce::TextEditor::focusedOutlineColourId, tone::amber);
    field.setColour (juce::TextEditor::highlightColourId, tone::amber.withAlpha (0.35f));
    field.setColour (juce::TextEditor::highlightedTextColourId, tone::light);
    field.setColour (juce::CaretComponent::caretColourId, tone::amber);
    field.setIndents (8, 4);
    field.setBounds (listArea.getX(), 9, 340, 26);
    field.onTextChange = [this] { filter(); };
    field.onReturnKey = [this] { if (! shown.empty()) list.selectRow (0); focusList(); };
    field.onEscapeKey = [this] { if (field.isEmpty()) { if (onClose) onClose(); } else { field.clear(); filter(); } };
    addAndMakeVisible (field);

    list.setRowHeight (rowHeight);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    list.setBounds (listArea.reduced (4));
    list.setTitle ("Presets");
    list.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, tone::faint.withAlpha (0.55f));
    addAndMakeVisible (list);

    close.flat = true;
    close.setBounds (1060, 9, 24, 24);
    close.onClick = [this] { if (onClose) onClose(); };
    open.setBounds (varyArea.getX(), 452, 82, 28);
    save.setBounds (varyArea.getX() + 88, 452, 98, 28);
    folder.setBounds (varyArea.getX() + 192, 452, 110, 28);
    open.onClick = [this] { if (onOpenFile) onOpenFile(); };
    save.onClick = [this] { if (onSave) onSave(); };
    folder.onClick = [] { Presets::folder().createDirectory(); Presets::folder().revealToUser(); };

    const auto v = varyArea.reduced (14, 0);
    amount->setBounds (v.getX() + 66, v.getY() + 36, v.getWidth() - 112, 18);
    amount->setValue (recipe.amount, juce::dontSendNotification);
    amount->onValueChange = [this] { recipe.amount = (float) amount->getValue(); repaint (varyArea); if (! amount->isMouseButtonDown()) remake(); };
    amount->onDragEnd = [this] { remake(); };
    addAndMakeVisible (*amount);
    // Lo que no se toca: las cuatro partes del sonido, y debajo lo que suele querer guardarse
    static constexpr const char* tips[] = { "Oscillators and sub", "Both filters and the saturation", "Envelopes, LFOs, sequencer, Drift and route amounts", "Every effect", "The sub's level, octave and phase", "Semitones, fine tuning and anything routed to pitch", "Oscillator and sub levels, and Output. Unlocked, Output is adjusted so the variation is as loud as the original" };
    static constexpr int widths[] = { 74, 62, 92, 70, 48, 62, 54 };
    int x = v.getX(), y = v.getY() + 86;
    for (int i = 0; i < numLocks; ++i)
    {
        auto* b = locks.add (new Push (lockNames[i], tips[i]));
        b->setTitle ("Lock " + juce::String (lockNames[i]));
        b->textSize = 12.5f;
        b->setClickingTogglesState (true);
        b->setToggleState ((recipe.locks >> i) & 1u, juce::dontSendNotification);
        b->onClick = [this, i, b]
        {
            recipe.locks = (recipe.locks & ~(1u << i)) | (b->getToggleState() ? 1u << i : 0u);
            remake();
        };
        if (i == 4) { x = v.getX(); y += 30; }
        b->setBounds (x, y, widths[i], 25);
        x += widths[i] + 6;
        addAndMakeVisible (b);
    }
    y += 42;
    previous.setBounds (v.getX(), y, 26, 26);
    seed.setBounds (v.getX() + 28, y, 108, 26);
    next.setBounds (v.getX() + 138, y, 26, 26);
    previous.flat = next.flat = true;
    make.setBounds (v.getX(), y + 34, 164, 30);
    back.setBounds (v.getX() + 172, y + 34, 92, 30);
    make.onClick = [this] { vary (1 + juce::Random::getSystemRandom().nextInt (999999)); };
    previous.onClick = [this] { vary (recipe.seed > 1 ? (int) recipe.seed - 1 : 999999); };
    next.onClick = [this] { vary (recipe.seed < 999999 ? (int) recipe.seed + 1 : 1); };
    back.onClick = [this] { shared.synth.backToOriginal(); shared.refresh(); slowly = 0; tick(); };
    seed.onClick = [this]
    {
        typeOver (shared, seed, seed.getLocalBounds(), juce::String (recipe.seed), [safe = juce::Component::SafePointer<Browser> (this)] (const juce::String& t)
        {
            const int n = t.retainCharacters ("0123456789").substring (0, 6).getIntValue();
            if (safe != nullptr && n > 0 && (n != (int) safe->recipe.seed || ! safe->shared.synth.isVaried())) safe->vary (n);
        });
    };
    for (auto* b : { &close, &open, &save, &folder, &make, &previous, &next, &seed, &back }) addAndMakeVisible (b);
    setSize (1092, 492);
}

Browser::~Browser() = default;

void Browser::remake()
{
    if (shared.synth.isVaried()) vary ((int) recipe.seed); else shared.synth.setRecipe (recipe);
}

void Browser::vary (int n)
{
    auto& synth = shared.synth;
    if (synth.isComparing()) { shared.say ("Turn Compare off first"); return; }
    recipe.seed = (uint32_t) n;
    synth.vary (recipe);
    shared.refresh();
    slowly = 0;
    tick();
}

//==============================================================================
const std::vector<Presets::Item>& Browser::getShown()
{
    if (! loaded) refresh();
    return shown;
}

void Browser::refresh()
{
    loaded = true;
    favorites = juce::StringArray::fromLines (shared.audio.getSettings().getValue (favoritesKey));
    favorites.removeEmptyStrings();
    all.clear();
    const auto add = [this] (const Presets::Item& i, const juce::var& patch)
    {
        Entry e { i, keyOf (i), i.category.isEmpty() ? juce::String ("Basic") : i.category, {}, {} };
        const auto tags = Presets::tagsOf (patch);
        e.tags = patch.isObject() ? tags.joinIntoString ("  ") : juce::String();
        e.text = plain (i.name + " " + e.group + " " + i.about + " " + e.tags);
        all.push_back (std::move (e));
    };
    for (auto& i : Presets::factory()) add (i, i.patch);
    // Los que llevan muestras dentro pesan: esos se buscan solo por su nombre
    for (auto& i : Presets::user()) add (i, i.file.getSize() < 512 * 1024 ? juce::JSON::parse (i.file) : juce::var());

    juce::StringArray names { "All", "Favorites" };
    for (auto& e : all) names.addIfNotAlreadyThere (e.group);
    names.addIfNotAlreadyThere ("User");
    if (! names.contains (group)) group = "All";
    if (names.size() != groups.size())
    {
        groups.clear();
        for (int i = 0; i < names.size(); ++i)
        {
            auto* b = groups.add (new Push (names[i], {}));
            b->flat = b->toLeft = true;
            b->onClick = [this, n = names[i]] { showGroup (n); };
            b->setBounds (8, 44 + 28 * i, 150, 26);
            addAndMakeVisible (b);
        }
    }
    filter();
}

void Browser::filter()
{
    const auto words = juce::StringArray::fromTokens (plain (field.getText()), " ,", {});
    shown.clear();
    places.clear();
    for (int i = 0; i < (int) all.size(); ++i)
    {
        const auto& e = all[(size_t) i];
        if (group == "Favorites" ? ! favorites.contains (e.key) : group != "All" && group != e.group) continue;
        if (std::any_of (words.begin(), words.end(), [&e] (auto& w) { return w.isNotEmpty() && ! e.text.contains (w); })) continue;
        shown.push_back (e.item);
        places.push_back (i);
    }
    for (auto* b : groups) b->setToggleState (b->getName() == group, juce::dontSendNotification);
    quiet = true;
    list.deselectAllRows();
    list.updateContent();
    for (int i = 0; i < (int) shown.size(); ++i) if (shown[(size_t) i].name == shared.synth.getPresetName()) { list.selectRow (i); break; }
    quiet = false;
    list.repaint();
    repaint();
}

void Browser::search (const juce::String& t)        { field.setText (t, false); filter(); }
void Browser::showGroup (const juce::String& name)  { group = name; filter(); }
void Browser::focusList()                           { if (isShowing()) list.grabKeyboardFocus(); }
bool Browser::isFavorite (const Presets::Item& i) const     { return favorites.contains (keyOf (i)); }

void Browser::setFavorite (const Presets::Item& i, bool on)
{
    if (on) favorites.addIfNotAlreadyThere (keyOf (i)); else favorites.removeString (keyOf (i));
    shared.audio.getSettings().setValue (favoritesKey, favorites.joinIntoString ("\n"));
    if (group == "Favorites") filter(); else list.repaint();
}

//==============================================================================
void Browser::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (row < 0 || row >= (int) shown.size()) return;
    const auto& e = all[(size_t) places[(size_t) row]];
    const auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h);
    if (selected) { g.setColour (tone::grid); g.fillRoundedRectangle (r.reduced (1.0f), 3.5f); }
    const bool mine = favorites.contains (e.key), playing = e.item.name == current;
    icon (g, mine ? Icon::starred : Icon::star, juce::Rectangle<float> (14, 14).withCentre ({ starWidth * 0.5f, r.getCentreY() }), mine ? tone::amber : tone::faint, 1.2f);
    g.setColour (playing ? tone::amber : tone::trace);
    g.setFont (font (g, 13.5f));
    g.drawText (e.item.name, r.withTrimmedLeft (starWidth).withWidth (170), juce::Justification::centredLeft, true);
    g.setColour (tone::faint);
    g.setFont (font (g, 12.0f));
    g.drawText (e.group, r.withTrimmedLeft (starWidth + 176).withWidth (64), juce::Justification::centredLeft, true);
    g.drawText (e.tags, r.withTrimmedLeft (starWidth + 244).withTrimmedRight (6), juce::Justification::centredLeft, true);
}

void Browser::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (row < 0 || row >= (int) shown.size()) return;
    const auto item = shown[(size_t) row];
    if (e.x < starWidth) { setFavorite (item, ! isFavorite (item)); return; }
    // Uno que ya estaba elegido: vuelve a como se guardó
    if (item.name == current && shared.synth.isEdited() && onPick) onPick (item);
}

void Browser::selectedRowsChanged (int row)
{
    if (quiet || row < 0 || row >= (int) shown.size() || ! onPick) return;
    // Un clic en la estrella no cambia el sonido
    if (juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown() && list.getMouseXYRelative().x < starWidth) return;
    onPick (shown[(size_t) row]);
    tick();
}

void Browser::returnKeyPressed (int row)            { if (row >= 0 && row < (int) shown.size() && onPick) onPick (shown[(size_t) row]); }
juce::String Browser::getNameForRow (int row)
{
    if (row < 0 || row >= (int) shown.size()) return {};
    const auto& e = all[(size_t) places[(size_t) row]];
    return e.item.name + ", " + e.group + (favorites.contains (e.key) ? ", favorite" : "");
}

//==============================================================================
void Browser::tick()
{
    auto& synth = shared.synth;
    if (const auto name = synth.getPresetName(); name != current) { current = name; filter(); }
    if (slowly++ % 6 != 0 || amount->isMouseButtonDown()) return;
    // Deshacer también devuelve la receta
    const bool now = synth.isVaried();
    recipe = synth.getRecipe();
    if (juce::roundToInt (amount->getValue()) != juce::roundToInt (recipe.amount)) { amount->setValue (recipe.amount, juce::dontSendNotification); repaint (varyArea); }
    for (int i = 0; i < numLocks; ++i) locks[i]->setToggleState ((recipe.locks >> i) & 1u, juce::dontSendNotification);
    const auto text = "Seed " + juce::String (recipe.seed);
    if (now != varied || seed.getButtonText() != text)
    {
        varied = now;
        seed.setButtonText (text);
        seed.lit = varied;
        back.setEnabled (varied);
        repaint (varyArea);
        seed.repaint();
    }
}

void Browser::paint (juce::Graphics& g)
{
    still.paint (g, *this, [this] (juce::Image& image, float scale)
    {
        metal (image, scale, getLocalBounds().toFloat());
        panel (image, scale, aboutArea.toFloat());
        panel (image, scale, varyArea.toFloat());
        screen (image, scale, listArea.toFloat());
    });
    const auto write = [&g] (const juce::String& t, juce::Rectangle<int> r, float size, juce::Colour c, bool bold = false, juce::Justification j = juce::Justification::centredLeft) { g.setColour (c); g.setFont (font (g, size, bold)); g.drawText (t, r, j, true); };
    write ("Presets", { 16, 9, 140, 26 }, 15.0f, tone::text);
    write (juce::String (shown.size()) + (shown.size() == 1 ? " preset" : " presets"), { listArea.getX() + 352, 9, 120, 26 }, 12.5f, tone::soft);

    // El que suena
    const auto a = aboutArea.reduced (14, 10);
    write (current, a.withHeight (22), 15.0f, tone::text);
    for (auto& e : all)
        if (e.item.name == current)
        {
            g.setFont (font (g, 12.5f));
            g.setColour (tone::soft);
            g.drawFittedText (e.item.about.isNotEmpty() ? e.item.about : e.item.file != juce::File() ? juce::String ("Your preset") : e.group, a.withTrimmedTop (28).withHeight (52), juce::Justification::topLeft, 3, 1.0f);
            g.drawFittedText (e.tags, a.withTrimmedTop (88).withHeight (40), juce::Justification::topLeft, 2, 1.0f);
            break;
        }
    if (shown.empty()) write (group == "Favorites" && field.isEmpty() ? "Click a star to keep a preset here" : "Nothing found", listArea.withHeight (80), 13.0f, tone::faint, false, juce::Justification::centred);

    const auto v = varyArea.reduced (14, 0);
    write ("Variation", { v.getX(), v.getY() + 8, 160, 20 }, 14.0f, tone::text);
    write ("Amount", { v.getX(), v.getY() + 35, 62, 20 }, 12.5f, tone::text);
    write (juce::String (juce::roundToInt (recipe.amount)) + " %", { v.getRight() - 42, v.getY() + 35, 42, 20 }, 12.5f, tone::text, false, juce::Justification::centredRight);
    write ("Lock", { v.getX(), v.getY() + 63, 200, 20 }, 12.5f, tone::text);
}
}
