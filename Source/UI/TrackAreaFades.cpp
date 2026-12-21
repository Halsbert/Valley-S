// Fundidos y crossfades en el arreglo, con las asas de Ableton Live:
// - Asa cuadrada, arriba: duración del fundido. Si se arrastra por encima del clip de al lado, hace un crossfade.
// - Asa redonda, en la curva: su forma (en horizontal, inclinación; en vertical, pendiente).
// - Con un asa elegida: una línea de puntos marca hasta dónde llega, y Supr devuelve el fundido a su valor inicial.
// El motor está en Engine/Fades.h.
#include "TrackArea.h"

namespace valley
{

using fades::Side;

namespace
{
    constexpr int clipHeaderHeight = 15;
    constexpr float curveGain = 0.5f, crossCurveGain = 0.75f;   // altura del asa de la curva (en un crossfade, separadas)

    Side opposite (Side s)    { return s == Side::in ? Side::out : Side::in; }

    /** Las formas del menú, en orden. */
    te::AudioFadeCurve::Type menuCurve (int i)
    {
        switch (i)
        {
            case 1:  return te::AudioFadeCurve::convex;
            case 2:  return te::AudioFadeCurve::concave;
            case 3:  return te::AudioFadeCurve::sCurve;
            default: return te::AudioFadeCurve::linear;
        }
    }

    void addCurveItems (juce::PopupMenu& m, int base, te::AudioFadeCurve::Type current)
    {
        static const char* names[] = { "Recta", "Igual potencia (rápida al principio)", "Lenta al principio", "En S" };

        for (int i = 0; i < 4; ++i)
            m.addItem (base + i, txt (names[i]), true, current == menuCurve (i));
    }
}

//==============================================================================
te::AudioClipBase* TrackArea::getFadeClip (const FadeHandle& h) const
{
    return h.kind == FadeHandle::none ? nullptr : dynamic_cast<te::AudioClipBase*> (findClip (h.clip));
}

TrackArea::FadeShape TrackArea::getFadeShape (te::AudioClipBase& c, Side side, int trackIndex) const
{
    FadeShape f;
    auto& tempo = c.edit.tempoSequence;
    auto toX = [&] (double seconds) { return beatToX (tempo.toBeats (te::TimePosition::fromSeconds (seconds)).inBeats()); };

    const auto b = getClipBounds (c, trackIndex);
    const double start = c.getPosition().getStart().inSeconds(), end = c.getPosition().getEnd().inSeconds();
    const double length = fades::getFade (c, side);
    const float cut = (float) (side == Side::in ? b.getX() : b.getRight());

    f.crossed = fades::getPartner (c, side) != nullptr;
    f.x1 = side == Side::in ? toX (start) : toX (end - length);
    f.x2 = side == Side::in ? toX (start + length) : toX (end);
    f.top = (float) b.getY() + clipHeaderHeight;
    f.bottom = (float) b.getBottom() - 2.0f;

    // El asa de duración: el final del fundido o, en un crossfade, su borde exterior (nunca encima del corte)
    float hx;

    if (f.crossed)
        hx = side == Side::in ? juce::jmin (f.x1, cut - 5.0f) : juce::jmax (f.x2, cut + 5.0f);
    else
        hx = side == Side::in ? juce::jmax (f.x2, cut + 5.0f) : juce::jmin (f.x1, cut - 5.0f);

    f.lengthHandle = { hx, f.top + 5.0f };
    f.hasCurveHandle = f.x2 - f.x1 >= 18.0f && f.bottom - f.top >= 22.0f;

    if (f.hasCurveHandle)
    {
        const float gain = f.crossed ? crossCurveGain : curveGain;
        const float pos = fades::positionForGain (fades::getShape (fades::getCurve (c, side)), gain);
        f.curveHandle = { side == Side::in ? f.x1 + pos * (f.x2 - f.x1) : f.x2 - pos * (f.x2 - f.x1),
                          f.bottom - gain * (f.bottom - f.top) };
    }

    return f;
}

juce::Point<float> TrackArea::getFadeHandlePosition (te::AudioClipBase& c, Side side, bool curve) const
{
    const auto f = getFadeShape (c, side, audio.getTracks().indexOf (dynamic_cast<te::AudioTrack*> (c.getTrack())));
    return curve ? f.curveHandle : f.lengthHandle;
}

bool TrackArea::canShowFades (te::AudioClipBase& c, int trackIndex) const
{
    return ! audio.isAutomationMode() && getClipBounds (c, trackIndex).getWidth() >= 26 && getMainHeight() >= 46;
}

TrackArea::FadeHandle TrackArea::fadeHandleAt (juce::Point<int> p) const
{
    FadeHandle best;
    const int row = getTrackIndexAt (p.y);
    const auto tracks = audio.getTracks();

    if (p.x < headerWidth || p.y < rulerHeight || ! juce::isPositiveAndBelow (row, tracks.size())
         || p.y >= getRowTop (row) + getMainHeight() || audio.isAutomationMode())
        return best;

    float nearest = 7.0f;

    auto consider = [&] (te::AudioClipBase& c, Side side, FadeHandle::Kind kind, juce::Point<float> at)
    {
        const float d = juce::jmax (std::abs (at.x - (float) p.x), std::abs (at.y - (float) p.y));

        if (d < nearest)
        {
            nearest = d;
            best = { kind, c.itemID, side };
        }
    };

    for (auto* clip : tracks[row]->getClips())
        if (auto* c = dynamic_cast<te::AudioClipBase*> (clip); c != nullptr && canShowFades (*c, row))
            for (auto side : { Side::in, Side::out })
            {
                const auto f = getFadeShape (*c, side, row);

                if (f.hasCurveHandle)
                    consider (*c, side, FadeHandle::curve, f.curveHandle);

                consider (*c, side, FadeHandle::length, f.lengthHandle);
            }

    return best;
}

//==============================================================================
bool TrackArea::handleFadeMouseDown (const juce::MouseEvent& e)
{
    const auto h = fadeHandleAt (e.getPosition());
    selectedFade = {};
    auto* c = getFadeClip (h);

    if (c == nullptr)
        return false;

    if (auto* t = dynamic_cast<te::AudioTrack*> (c->getTrack()))
        audio.selectTrack (t);

    selectedFade = h;

    if (! isSelected (*c))
        selectOnly (c);

    if (e.mods.isPopupMenu())
    {
        showFadeMenu (h);
        return true;
    }

    auto* n = fades::getNeighbour (*c, h.side);
    fadeStart = {};
    fadeStart.length = fades::getFade (*c, h.side);
    fadeStart.crossed = fades::getPartner (*c, h.side) != nullptr;
    fadeStart.shape = fades::getShape (fades::getCurve (*c, h.side));
    fadeStart.mouse = e.getPosition();

    if (n != nullptr)
    {
        fadeStart.neighbour = n->itemID;
        fadeStart.neighbourLength = fades::getFade (*n, opposite (h.side));

        if (fadeStart.crossed)
        {
            fadeStart.head = fades::getHead (h.side == Side::in ? *c : *n);
            fadeStart.tail = fades::getTail (h.side == Side::in ? *n : *c);
        }
    }

    audio.getEdit().getUndoManager().beginNewTransaction (h.kind == FadeHandle::curve ? txt ("Forma del fundido")
                                                          : fadeStart.crossed         ? txt ("Crossfade")
                                                                                      : txt ("Fundido"));
    drag = Drag::fade;
    fades::setEditing (true);
    repaint();
    return true;
}

void TrackArea::handleFadeDrag (const juce::MouseEvent& e)
{
    auto* c = getFadeClip (selectedFade);

    if (c == nullptr || ! dragMoved)
        return;

    const auto side = selectedFade.side;

    if (selectedFade.kind == FadeHandle::curve)
    {
        // El asa sigue al ratón: en horizontal, por dónde pasa la curva; en vertical, más o menos en S
        const auto f = getFadeShape (*c, side, audio.getTracks().indexOf (dynamic_cast<te::AudioTrack*> (c->getTrack())));
        const float width = juce::jmax (1.0f, f.x2 - f.x1);
        const float pos = side == Side::in ? ((float) e.x - f.x1) / width : (f.x2 - (float) e.x) / width;
        const float up = (float) (fadeStart.mouse.y - e.y) / juce::jmax (1.0f, f.bottom - f.top);

        fades::Shape s;
        s.slope = juce::jlimit (-1.0f, 1.0f, fadeStart.shape.slope + up * 2.0f);

        if (std::abs (s.slope) < 0.05f)
            s.slope = 0.0f;

        s.skew = fades::skewForPosition (s.slope, f.crossed ? crossCurveGain : curveGain, pos);

        if (std::abs (s.skew) < 0.04f)
            s.skew = 0.0f;   // que sea fácil volver a la recta

        fades::setCurve (*c, side, fades::makeCurve (s));
        return;
    }

    // Duración. Hacia fuera, por encima del clip pegado: crossfade
    const auto range = fades::getLogicalRange (*c);
    const double cut = (side == Side::in ? range.getStart() : range.getEnd()).inBeats();
    const double mouse = xToBeat ((float) e.x);
    const double outside = juce::jmax (0.0, side == Side::in ? cut - mouse : mouse - cut);
    const double dead = 3.0 / pixelsPerBeat;   // unos píxeles alrededor del corte cuentan como el corte
    auto* n = dynamic_cast<te::AudioClipBase*> (findClip (fadeStart.neighbour));
    auto* left = side == Side::in ? n : c;
    auto* right = side == Side::in ? c : n;

    if (n != nullptr && (outside > dead || fadeStart.crossed) && fades::canCrossfade (c) && fades::canCrossfade (n))
    {
        const double here = outside > dead ? outside : 0.0;
        fades::setCrossfade (*left, *right, side == Side::in ? here : fadeStart.head, side == Side::in ? fadeStart.tail : here);
        return;
    }

    if (n != nullptr && fades::getPartner (*c, side) == n)
    {
        // Ha vuelto dentro del clip: como antes de empezar
        fades::removeCrossfade (*left, *right, false);
        fades::setFade (*n, opposite (side), fadeStart.neighbourLength);
    }

    auto& tempo = audio.getEdit().tempoSequence;
    auto seconds = [&] (double b) { return tempo.toTime (te::BeatPosition::fromBeats (juce::jmax (0.0, b))).inSeconds(); };
    fades::setFade (*c, side, juce::jmax (0.0, side == Side::in ? seconds (mouse) - seconds (cut) : seconds (cut) - seconds (mouse)));
}

void TrackArea::resetFade (const FadeHandle& h)
{
    auto* c = getFadeClip (h);

    if (c == nullptr)
        return;

    audio.getEdit().getUndoManager().beginNewTransaction (txt ("Quitar fundido"));
    juce::Array<te::EditItemID> ids { c->itemID };
    fades::setCurve (*c, h.side, te::AudioFadeCurve::linear);

    if (auto* n = fades::getPartner (*c, h.side))
    {
        ids.add (n->itemID);
        fades::setCurve (*n, opposite (h.side), te::AudioFadeCurve::linear);
        fades::removeCrossfade (h.side == Side::in ? *n : *c, h.side == Side::in ? *c : *n, false);
    }
    else
    {
        fades::setFade (*c, h.side, 0.0);
    }

    fades::addEdgeFades (audio.getEdit(), ids);   // si están activados, los de 4 ms
    selectedFade = {};
    repaint();
}

void TrackArea::showFadeMenu (const FadeHandle& h)
{
    auto* c = getFadeClip (h);

    if (c == nullptr)
        return;

    juce::PopupMenu m;
    m.addSectionHeader (h.side == Side::in ? txt ("Fundido de entrada") : txt ("Fundido de salida"));
    addCurveItems (m, 1, fades::getCurve (*c, h.side));
    m.addSeparator();
    m.addItem (10, fades::getPartner (*c, h.side) != nullptr ? txt ("Quitar el crossfade\tSupr") : txt ("Quitar el fundido\tSupr"));

    juce::Component::SafePointer<TrackArea> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options(), [safe, h] (int r)
    {
        if (safe == nullptr || r == 0)
            return;

        if (r == 10)
            safe->resetFade (h);
        else if (auto* clip = safe->getFadeClip (h))
        {
            safe->audio.getEdit().getUndoManager().beginNewTransaction (txt ("Forma del fundido"));
            fades::setCurve (*clip, h.side, menuCurve (r - 1));
            safe->repaint();
        }
    });
}

//==============================================================================
// Menú del clip y atajos
void TrackArea::addFadeMenuItems (juce::PopupMenu& m, te::Clip& clip)
{
    auto* c = dynamic_cast<te::AudioClipBase*> (&clip);

    if (c == nullptr)
        return;

    juce::PopupMenu sub, in, out;
    addCurveItems (in, 60, fades::getCurve (*c, Side::in));
    addCurveItems (out, 65, fades::getCurve (*c, Side::out));
    sub.addItem (50, txt ("Crear fundidos o crossfade\tCtrl+Alt+F"));
    sub.addItem (51, txt ("Quitar fundidos y crossfades"));
    sub.addSeparator();
    sub.addSubMenu (txt ("Forma de la entrada"), in);
    sub.addSubMenu (txt ("Forma de la salida"), out);
    sub.addSeparator();
    sub.addItem (52, txt ("Fundidos de 4 ms en los cortes"), true, fades::areEdgeFadesOn (audio.getEngine()));
    m.addSubMenu (txt ("Fundidos"), sub);
}

bool TrackArea::handleFadeMenu (int r)
{
    if (r < 50 || r > 68)
        return false;

    if (r == 52)
    {
        fades::setEdgeFadesOn (audio.getEngine(), ! fades::areEdgeFadesOn (audio.getEngine()));
        return true;
    }

    if (r == 50)
    {
        createFadesForSelection();
        return true;
    }

    audio.getEdit().getUndoManager().beginNewTransaction (r == 51 ? txt ("Quitar fundidos") : txt ("Forma del fundido"));

    if (r == 51)
        fades::removeFromSelection (getSelectedClips());
    else
        for (auto* sc : getSelectedClips())
            if (auto* a = dynamic_cast<te::AudioClipBase*> (sc))
                fades::setCurve (*a, r >= 65 ? Side::out : Side::in, menuCurve ((r - 60) % 5));

    repaint();
    return true;
}

void TrackArea::createFadesForSelection()
{
    audio.getEdit().getUndoManager().beginNewTransaction (txt ("Crear fundidos"));
    fades::createForSelection (getSelectedClips());
    repaint();
}

void TrackArea::splitAtPlayhead()
{
    auto& edit = audio.getEdit();
    const auto beat = edit.tempoSequence.toBeats (audio.getTransport().getPosition());
    auto clips = getSelectedClips();

    // Sin nada elegido: lo que haya bajo el cursor en la pista elegida
    if (clips.isEmpty())
        if (auto* t = audio.getSelectedTrack())
            for (auto* c : t->getClips())
                clips.add (c);

    juce::Array<te::EditItemID> parts;
    bool started = false;

    for (auto* c : clips)
    {
        const auto r = fades::getLogicalRange (*c);

        if (beat <= r.getStart() || beat >= r.getEnd())
            continue;

        if (! std::exchange (started, true))
            edit.getUndoManager().beginNewTransaction (txt ("Dividir clips"));

        if (auto* right = fades::split (*c, beat))
        {
            parts.add (c->itemID);
            parts.add (right->itemID);
        }
    }

    fades::addEdgeFades (edit, parts);
    repaint();
}

//==============================================================================
// Mover, recortar y copiar clips: sus crossfades se separan al empezar y se rehacen al acabar
void TrackArea::beginClipEdit()
{
    if (clipEditActive)
        return;

    clipEditActive = true;
    fades::setEditing (true);
    editPairs = fades::detach (getSelectedClips());
}

void TrackArea::clipsCopied (const std::map<te::EditItemID, te::EditItemID>& copies)
{
    // Los originales se quedan como estaban; entre las copias, los crossfades que tenían entre ellas
    std::vector<fades::Pair> pairs;

    for (auto p : editPairs)
    {
        auto l = copies.find (p.left), r = copies.find (p.right);

        if (l != copies.end() && r != copies.end())
            pairs.push_back ({ l->second, r->second, p.head, p.tail });
    }

    fades::reattach (audio.getEdit(), editPairs);
    editPairs = pairs;
}

void TrackArea::endClipEdit (bool edgesChanged)
{
    if (! clipEditActive)
        return;

    clipEditActive = false;
    auto& edit = audio.getEdit();
    juce::Array<te::EditItemID> cut;
    std::map<te::ClipTrack*, juce::Array<te::Clip*>> byTrack;

    for (auto* c : getSelectedClips())
    {
        if (auto* t = c->getClipTrack())
            byTrack[t].add (c);

        if (edgesChanged)
            cut.add (c->itemID);
    }

    // Como en Ableton: lo que se coloca encima recorta lo que tapa
    for (auto& [track, clips] : byTrack)
        cut.addArray (fades::trimOverlapped (*track, clips));

    fades::reattach (edit, editPairs);
    fades::addEdgeFades (edit, cut);
    editPairs.clear();
    fades::setEditing (false);
}

void TrackArea::cancelClipEdit()
{
    if (clipEditActive || drag == Drag::fade)
    {
        fades::setEditing (false);
        drag = Drag::none;
        dragOriginals.clear();
    }

    clipEditActive = false;
    editPairs.clear();
    hoverFade = selectedFade = {};
    hoverClip = {};
}

//==============================================================================
void TrackArea::paintFades (juce::Graphics& g, te::AudioTrack& track, int trackIndex)
{
    const auto tl = getTimelineBounds();

    auto same = [] (const FadeHandle& a, const FadeHandle& b) { return a.kind == b.kind && a.clip == b.clip && a.side == b.side; };

    for (auto* clip : track.getClips())
    {
        auto* c = dynamic_cast<te::AudioClipBase*> (clip);

        if (c == nullptr)
            continue;

        const bool handles = canShowFades (*c, trackIndex);

        for (auto side : { Side::in, Side::out })
        {
            const auto f = getFadeShape (*c, side, trackIndex);

            if (f.x2 < (float) tl.getX() - 20.0f || f.x1 > (float) tl.getRight() + 20.0f)
                continue;

            const auto type = fades::getCurve (*c, side);
            const float width = f.x2 - f.x1, height = f.bottom - f.top;

            if (width >= 2.0f)
            {
                // Lo que el fundido quita, tapado; y la curva
                auto yAt = [&] (float x)
                {
                    const float a = juce::jlimit (0.0f, 1.0f, (side == Side::in ? x - f.x1 : f.x2 - x) / width);
                    return f.bottom - height * te::AudioFadeCurve::alphaToGainForType (type, a);
                };

                juce::Path curve;
                const float from = juce::jmax (f.x1, (float) tl.getX() - 4.0f), to = juce::jmin (f.x2, (float) tl.getRight() + 4.0f);
                curve.startNewSubPath (from, yAt (from));

                for (float x = from + 1.5f; x < to; x += 1.5f)
                    curve.lineTo (x, yAt (x));

                curve.lineTo (to, yAt (to));

                auto shade = curve;
                shade.lineTo (to, f.top);
                shade.lineTo (from, f.top);
                shade.closeSubPath();
                g.setColour (Colours::background.withAlpha (f.crossed ? 0.35f : 0.6f));
                g.fillPath (shade);
                g.setColour (Colours::accent);
                g.strokePath (curve, juce::PathStrokeType (1.4f));

                if (f.crossed && side == Side::out)   // los bordes del crossfade (una vez, desde el clip de la izquierda)
                {
                    g.setColour (Colours::accentAlt.withAlpha (0.55f));
                    g.drawRect (juce::Rectangle<float> (f.x1, f.top, width, height), 1.0f);
                }
            }

            // Asas: al pasar por encima del clip, o si está elegido
            const FadeHandle length { FadeHandle::length, c->itemID, side }, bend { FadeHandle::curve, c->itemID, side };
            const bool chosen = same (selectedFade, length) || same (selectedFade, bend);

            if (! handles || ! (chosen || isSelected (*c) || hoverClip == c->itemID
                                 || (f.crossed && fades::getPartner (*c, side)->itemID == hoverClip)))
                continue;

            auto drawHandle = [&] (juce::Point<float> at, bool round, bool on, bool over)
            {
                const auto r = juce::Rectangle<float> (over ? 9.0f : 7.5f, over ? 9.0f : 7.5f).withCentre (at);
                g.setColour (on ? Colours::turquoise : Colours::panelLight);
                round ? g.fillEllipse (r) : g.fillRect (r);
                g.setColour (Colours::accent);
                round ? g.drawEllipse (r, 1.2f) : g.drawRect (r, 1.2f);
            };

            // Hasta dónde llega el asa elegida
            if (same (selectedFade, length))
            {
                const auto range = fades::getLogicalRange (*c);
                const double cut = (side == Side::in ? range.getStart() : range.getEnd()).inBeats();
                auto* n = fades::getNeighbour (*c, side);
                const float dash[] = { 3.0f, 3.0f };
                g.setColour (Colours::accent.withAlpha (0.75f));

                auto dotted = [&] (double b)
                {
                    const float x = beatToX (b);
                    g.drawDashedLine ({ x, f.top, x, f.bottom }, dash, 2, 1.2f);
                };

                if (n != nullptr && fades::canCrossfade (c) && fades::canCrossfade (n))
                    dotted (side == Side::in ? cut - fades::getMaxHead (*n, *c) : cut + fades::getMaxTail (*c, *n));

                if (! f.crossed)
                {
                    const double inside = range.getLength().inBeats() - fades::getInnerFade (*c, opposite (side));
                    dotted (side == Side::in ? cut + inside : cut - inside);
                }
            }

            drawHandle (f.lengthHandle, false, same (selectedFade, length), same (hoverFade, length));

            if (f.hasCurveHandle)
                drawHandle (f.curveHandle, true, same (selectedFade, bend), same (hoverFade, bend));
        }
    }
}

void TrackArea::updateFadeHover (juce::Point<int> p)
{
    const auto h = fadeHandleAt (p);
    const auto hit = hitTest (p);
    const auto over = hit.clip != nullptr && dynamic_cast<te::AudioClipBase*> (hit.clip) != nullptr ? hit.clip->itemID
                                                                                                      : h.kind != FadeHandle::none ? h.clip : te::EditItemID();

    if (h.kind != hoverFade.kind || h.clip != hoverFade.clip || h.side != hoverFade.side || over != hoverClip)
    {
        hoverFade = h;
        hoverClip = over;
        repaint();
    }
}

void TrackArea::mouseExit (const juce::MouseEvent&)
{
    if (hoverClip.isValid() || hoverFade.kind != FadeHandle::none)
    {
        hoverFade = {};
        hoverClip = {};
        repaint();
    }
}

}
