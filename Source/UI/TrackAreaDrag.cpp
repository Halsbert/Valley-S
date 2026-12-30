#include "UI/ShellColours.h"
// Arrastrar pistas por su cabecera: cambiarlas de orden y meterlas o sacarlas de un Track Stack.
// - Entre dos pistas: una línea marca dónde quedan (sangrada si es dentro de un stack).
// - Encima de un Track Stack: se resalta entero y las pistas pasan a ser suyas.
// - Debajo de todas: al final y fuera de cualquier stack.
#include "TrackArea.h"

namespace valley
{

bool TrackArea::isBeingDragged (te::AudioTrack& t) const
{
    if (! trackDrag.has_value())
        return false;

    if (trackDrag->tracks.contains (t.itemID))
        return true;

    // Un stack se lleva sus pistas
    for (auto* s = audio.getStackOf (t); s != nullptr; s = audio.getStackOf (*s))
        if (trackDrag->tracks.contains (s->itemID))
            return true;

    return false;
}

TrackArea::TrackDrop TrackArea::getTrackDropAt (int y) const
{
    TrackDrop d;

    if (! trackDrag.has_value() || trackDrag->tracks.isEmpty())
        return d;

    const auto tracks = audio.getTracks();
    bool canEnterStacks = false;   // las Aux y los stacks no entran en un stack

    for (auto id : trackDrag->tracks)
        if (auto* t = findTrack (id))
            canEnterStacks = canEnterStacks || ! AudioEngine::isBusTrack (*t);

    auto lastOf = [&] (te::AudioTrack& stack) -> te::AudioTrack*
    {
        auto inside = audio.getStackDescendants (stack);
        return ! inside.isEmpty() && tracks.indexOf (inside.getLast()) > tracks.indexOf (&stack) ? inside.getLast() : &stack;
    };

    d.valid = true;
    int row = getTrackIndexAt (juce::jmax (y, getRowTop (0)));

    if (row < 0)
    {
        d.after = tracks.getLast();   // debajo de todas
        d.lineY = getRowTop (tracks.size());
        return d;
    }

    auto& over = *tracks[row];
    const int top = getRowTop (row), height = getRowHeight (over);
    const double where = (y - top) / (double) juce::jmax (1, height);
    const bool isStack = AudioEngine::getTrackKind (over) == AudioEngine::TrackKind::stack;

    if (isStack && ! isBeingDragged (over))
    {
        if (canEnterStacks && where > 0.25 && where < 0.75)
        {
            d.after = lastOf (over);
            d.stack = &over;
            d.into = { 0, top, headerWidth, height };
            d.lineY = top + height;
            return d;
        }

        if (where >= 0.5)
        {
            const bool open = ! AudioEngine::isStackFolded (over);
            d.after = open && canEnterStacks ? &over : lastOf (over);
            d.stack = open && canEnterStacks ? &over : audio.getStackOf (over);
            d.lineY = getRowTop (tracks.indexOf (d.after)) + getRowHeight (*d.after);

            if (! open)
                d.lineY = top + height;

            return d;
        }
    }

    d.stack = canEnterStacks ? audio.getStackOf (over) : nullptr;

    // Aux y stacks sobre una pista de un stack: al final de ese stack
    if (auto* s = audio.getStackOf (over); s != nullptr && ! canEnterStacks)
    {
        d.after = lastOf (*s);
        d.lineY = getRowTop (tracks.indexOf (d.after)) + getRowHeight (*d.after);
        return d;
    }

    if (where < 0.5)
    {
        d.after = row > 0 ? tracks[row - 1] : nullptr;
        d.lineY = top;
    }
    else
    {
        d.after = &over;
        d.lineY = top + height;
    }

    return d;
}

void TrackArea::headerDragged (juce::Point<int> p)
{
    if (! trackDrag.has_value())
        return;

    trackDrag->mouse = p;

    if (! trackDrag->active)
    {
        if (p.getDistanceFrom (trackDrag->start) < 5)
            return;

        // Las elegidas con Ctrl o Mayús se mueven juntas; si no, la pulsada
        trackDrag->active = true;
        trackDrag->tracks = selectedTrackIDs;

        if (trackDrag->tracks.isEmpty())
            if (auto* t = audio.getSelectedTrack())
                trackDrag->tracks.add (t->itemID);
    }

    repaint();
}

void TrackArea::autoScrollTrackDrag()
{
    // Cerca del borde de arriba o de abajo, la lista se desplaza
    if (! trackDrag.has_value() || ! trackDrag->active)
        return;

    const auto tl = getTimelineBounds();
    const int y = trackDrag->mouse.y, margin = 24;
    const int step = y < tl.getY() + margin ? -10 : y > tl.getBottom() - margin ? 10 : 0;
    const int target = juce::jlimit (0, juce::jmax (0, getTotalRowsHeight() - tl.getHeight()), scrollY + step);

    if (step != 0 && target != scrollY)
    {
        scrollY = target;
        resized();
        repaint();
    }
}

void TrackArea::paintOverChildren (juce::Graphics& g)
{
    paintClipDrop (g);

    if (trackDrag.has_value() && trackDrag->active)
        paintTrackDrag (g);
}

void TrackArea::paintTrackDrag (juce::Graphics& g)
{
    const auto tl = getTimelineBounds();
    const auto tracks = audio.getTracks();
    const auto drop = getTrackDropAt (trackDrag->mouse.y);

    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (0, tl.getY(), tl.getRight(), tl.getHeight());

        // Las que se mueven, apagadas
        g.setColour (ShellColours::background.withAlpha (0.6f));

        for (int i = 0; i < tracks.size(); ++i)
            if (isBeingDragged (*tracks[i]))
                g.fillRect (0, getRowTop (i), tl.getRight(), getRowHeight (*tracks[i]));

        if (drop.valid && ! drop.into.isEmpty())
        {
            g.setColour (Colours::turquoise.withAlpha (0.22f));
            g.fillRect (drop.into);
            g.setColour (ShellColours::accentAlt);
            g.drawRect (drop.into, 2);
        }
        else if (drop.valid)
        {
            const float x = drop.stack != nullptr ? 14.0f : 0.0f;
            const float y = (float) juce::jlimit (tl.getY() + 1, tl.getBottom() - 2, drop.lineY);
            g.setColour (ShellColours::accentAlt);
            g.fillRect (x, y - 1.0f, (float) tl.getRight() - x, 2.0f);
            g.fillEllipse (x, y - 3.5f, 7.0f, 7.0f);
        }
    }

    // Etiqueta junto al ratón: qué se mueve y a dónde
    juce::String text;

    if (trackDrag->tracks.size() > 1)
        text = juce::String (trackDrag->tracks.size()) + txt (" tracks");
    else if (auto* t = findTrack (trackDrag->tracks.getFirst()))
        text = t->getName();

    if (drop.stack != nullptr)
        text << txt ("  →  ") << drop.stack->getName();

    const auto font = juce::Font (Fonts::ui (11.5f, true));
    const int width = juce::jmin (260, juce::GlyphArrangement::getStringWidthInt (font, text) + 18);
    const auto label = juce::Rectangle<int> (trackDrag->mouse.x + 14, trackDrag->mouse.y + 8, width, 22)
                           .constrainedWithin (getLocalBounds());
    g.setColour (ShellColours::accent.withAlpha (0.94f));
    g.fillRoundedRectangle (label.toFloat(), 5.0f);
    g.setColour (ShellColours::panelLight);
    g.setFont (font);
    g.drawText (text, label.reduced (9, 0), juce::Justification::centredLeft, true);
}

}
