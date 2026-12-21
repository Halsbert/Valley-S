// Fundidos y crossfades como en Ableton Live. Cómo se guardan: Fades.h.
#include "Fades.h"
#include "AudioEngine.h"
#include "Comping.h"

namespace valley::fades
{
namespace
{
    const juce::Identifier crossInID ("valleyXIn"), crossOutID ("valleyXOut");
    bool editing = false;

    const juce::Identifier& idFor (Side s)    { return s == Side::in ? crossInID : crossOutID; }
    Side opposite (Side s)                    { return s == Side::in ? Side::out : Side::in; }

    te::BeatPosition beat (double b)          { return te::BeatPosition::fromBeats (b); }
    te::TimeDuration secs (double s)          { return te::TimeDuration::fromSeconds (s); }

    double toTime (te::Clip& c, double beats)     { return c.edit.tempoSequence.toTime (beat (beats)).inSeconds(); }
    double toBeats (te::Clip& c, double seconds)  { return c.edit.tempoSequence.toBeats (te::TimePosition::fromSeconds (seconds)).inBeats(); }

    double physicalStart (te::Clip& c)    { return c.getPosition().getStart().inSeconds(); }
    double physicalEnd (te::Clip& c)      { return c.getPosition().getEnd().inSeconds(); }

    bool hasCross (te::Clip& c, Side s)       { return c.state.hasProperty (idFor (s)); }
    double getCross (te::Clip& c, Side s)     { return hasCross (c, s) ? juce::jmax (0.0, (double) c.state.getProperty (idFor (s))) : 0.0; }

    double logicalStart (te::Clip& c)     { return c.getStartBeat().inBeats() + getCross (c, Side::in); }
    double logicalEnd (te::Clip& c)       { return c.getEndBeat().inBeats() - getCross (c, Side::out); }

    void setRawFade (te::AudioClipBase& c, Side s, double seconds)
    {
        seconds = juce::jmax (0.0, seconds);

        if (std::abs ((s == Side::in ? c.getFadeIn() : c.getFadeOut()).inSeconds() - seconds) < 1.0e-7)
            return;

        if (s == Side::in)  c.setFadeIn (secs (seconds));
        else                c.setFadeOut (secs (seconds));
    }

    void movePhysicalStart (te::Clip& c, double newBeat)
    {
        if (std::abs (c.getStartBeat().inBeats() - newBeat) > 1.0e-9)
            c.setStart (c.edit.tempoSequence.toTime (beat (newBeat)), true, false);
    }

    void movePhysicalEnd (te::Clip& c, double newBeat)
    {
        if (std::abs (c.getEndBeat().inBeats() - newBeat) > 1.0e-9)
            c.setEnd (c.edit.tempoSequence.toTime (beat (newBeat)), true);
    }

    /** Un clip vuelve a su corte por ese lado. */
    void restoreSide (te::AudioClipBase& c, Side s, bool keepInner)
    {
        if (! hasCross (c, s))
            return;

        const double cut = s == Side::in ? logicalStart (c) : logicalEnd (c);
        const double inner = juce::jmax (0.0, s == Side::in ? physicalStart (c) + c.getFadeIn().inSeconds() - toTime (c, cut)
                                                            : toTime (c, cut) - (physicalEnd (c) - c.getFadeOut().inSeconds()));

        setRawFade (c, s, 0.0);
        c.state.removeProperty (idFor (s), c.getUndoManager());

        if (s == Side::in)  movePhysicalStart (c, cut);
        else                movePhysicalEnd (c, cut);

        setRawFade (c, s, keepInner ? inner : 0.0);
    }

    te::Clip* findClip (te::Edit& edit, te::EditItemID id)
    {
        for (auto* t : te::getAudioTracks (edit))
            for (auto* c : t->getClips())
                if (c->itemID == id)
                    return c;

        return nullptr;
    }

    te::AudioClipBase* findAudio (te::Edit& edit, te::EditItemID id)   { return dynamic_cast<te::AudioClipBase*> (findClip (edit, id)); }

    /** Audio disponible más allá del borde actual (físico), en segundos del proyecto. */
    double physicalRoom (te::AudioClipBase& c, Side s)
    {
        const auto pos = c.getPosition();
        const double speed = c.getAutoTempo() ? 1.0 : juce::jmax (0.01, c.getSpeedRatio());

        if (c.isLooping())
        {
            // Hasta el borde del bucle: ni antes de su principio ni después de su final
            double offset, length, loop;

            if (c.getAutoTempo())
            {
                offset = c.getOffsetInBeats().inBeats();
                length = c.getLengthInBeats().inBeats();
                loop = c.getLoopLengthBeats().inBeats();
            }
            else
            {
                offset = pos.getOffset().inSeconds();
                length = pos.getLength().inSeconds() * speed;
                loop = c.getLoopLength().inSeconds();
            }

            if (loop <= 1.0e-6)
                return 0.0;

            double phase = std::fmod (s == Side::in ? offset : offset + length, loop);

            if (phase < 1.0e-6 || loop - phase < 1.0e-6)
                return 0.0;   // justo en el borde

            const double room = s == Side::in ? phase : loop - phase;

            if (! c.getAutoTempo())
                return room / speed;

            return s == Side::in ? physicalStart (c) - toTime (c, juce::jmax (0.0, c.getStartBeat().inBeats() - room))
                                 : toTime (c, c.getEndBeat().inBeats() + room) - physicalEnd (c);
        }

        if (s == Side::in)
            return juce::jmin (physicalStart (c), pos.getOffset().inSeconds() / speed);

        double sourceEnd = c.getSourceLength().inSeconds();

        if (c.getWarpTime())
            sourceEnd = c.getWarpTimeManager().sourceTimeToWarpTime (te::TimePosition::fromSeconds (sourceEnd)).inSeconds();

        return ClipHelpers::warpSecondsToEditTime (c, sourceEnd).inSeconds() - physicalEnd (c);
    }

    template <typename Fn>
    void forEachAudio (const juce::Array<te::Clip*>& clips, Fn&& fn)
    {
        for (auto* c : clips)
            if (auto* a = dynamic_cast<te::AudioClipBase*> (c))
                fn (*a);
    }

    void addPair (std::vector<Pair>& pairs, te::AudioClipBase& left, te::AudioClipBase& right)
    {
        for (auto& p : pairs)
            if (p.left == left.itemID && p.right == right.itemID)
                return;

        pairs.push_back ({ left.itemID, right.itemID, getCross (right, Side::in), getCross (left, Side::out) });
    }

    /** El clip de audio cuyo borde contrario coincide con este. */
    te::AudioClipBase* findTouching (te::AudioClipBase& c, Side s, bool crossedOnly)
    {
        auto* track = c.getClipTrack();

        if (track == nullptr)
            return nullptr;

        const double edge = s == Side::in ? logicalStart (c) : logicalEnd (c);

        for (auto* o : track->getClips())
            if (o != &c && (! crossedOnly || hasCross (*o, opposite (s))))
                if (auto* a = dynamic_cast<te::AudioClipBase*> (o))
                    if (std::abs ((s == Side::in ? logicalEnd (*a) : logicalStart (*a)) - edge) < tolerance)
                        return a;

        return nullptr;
    }

    /** Un corte a mitad del audio: al menos 4 ms de fundido. */
    void edgeFade (te::AudioClipBase& c, Side s)
    {
        if (! hasCross (c, s) && getFade (c, s) < edgeFadeSeconds && getRoom (c, s) > tolerance)
            setFade (c, s, juce::jmin (edgeFadeSeconds, c.getPosition().getLength().inSeconds() * 0.25));
    }
}

//==============================================================================
te::AudioFadeCurve::Type makeCurve (Shape s)
{
    const int skew  = juce::roundToInt (juce::jlimit (-1.0f, 1.0f, s.skew) * 100.0f);
    const int slope = juce::roundToInt (juce::jlimit (-1.0f, 1.0f, s.slope) * 100.0f);

    if (skew == 0 && slope == 0)
        return te::AudioFadeCurve::linear;

    return (te::AudioFadeCurve::Type) ((int) te::AudioFadeCurve::valleyCustomFirst | ((skew + 128) << 8) | (slope + 128));
}

Shape getShape (te::AudioFadeCurve::Type t)
{
    if (te::AudioFadeCurve::isValleyCustom (t))
        return { (float) ((((int) t >> 8) & 0xff) - 128) / 100.0f, (float) (((int) t & 0xff) - 128) / 100.0f };

    // Las formas de Tracktion, por su parecido más cercano (para empezar a arrastrar desde ellas)
    if (t == te::AudioFadeCurve::convex)   return { 0.5f, 0.12f };
    if (t == te::AudioFadeCurve::concave)  return { -0.5f, 0.12f };
    if (t == te::AudioFadeCurve::sCurve)   return { 0.0f, 0.4f };
    return {};
}

te::AudioFadeCurve::Type getCurve (te::AudioClipBase& c, Side s)     { return s == Side::in ? c.getFadeInType() : c.getFadeOutType(); }

void setCurve (te::AudioClipBase& c, Side s, te::AudioFadeCurve::Type t)
{
    if (getCurve (c, s) == t)
        return;

    if (s == Side::in)  c.setFadeInType (t);
    else                c.setFadeOutType (t);
}

float positionForGain (Shape s, float gain)
{
    const auto type = makeCurve (s);

    if (type == te::AudioFadeCurve::linear)
        return gain;

    const te::AudioFadeCurve::ValleyShape v (type);
    const float a = std::pow (gain, 1.0f / v.n), b = std::pow (1.0f - gain, 1.0f / v.n);
    return std::pow (a / (a + b), 1.0f / v.p);
}

float skewForPosition (float slope, float gain, float position)
{
    // La curva pasa por (position, gain) si position^p es la posición que tendría sin inclinar
    const float s = positionForGain ({ 0.0f, slope }, gain);
    const float p = std::log (s) / std::log (juce::jlimit (0.001f, 0.999f, position));
    return juce::jlimit (-1.0f, 1.0f, -std::log (juce::jmax (1.0e-4f, p)) / std::log (3.0f));
}

//==============================================================================
te::BeatRange getLogicalRange (te::Clip& c)
{
    return { beat (logicalStart (c)), beat (juce::jmax (logicalStart (c), logicalEnd (c))) };
}

bool canCrossfade (te::Clip* c)
{
    return dynamic_cast<te::WaveAudioClip*> (c) != nullptr && ClipHelpers::getNumTakes (*c) == 0 && comp::getNumComps (*c) == 0
             && c->getClipTrack() != nullptr;
}

te::AudioClipBase* getNeighbour (te::AudioClipBase& c, Side s)    { return findTouching (c, s, false); }
te::AudioClipBase* getPartner (te::AudioClipBase& c, Side s)      { return hasCross (c, s) ? findTouching (c, s, true) : nullptr; }

double getRoom (te::AudioClipBase& c, Side s)
{
    // Lo que queda desde el borde físico, más lo que ya se ha alargado
    const double room = juce::jmax (0.0, physicalRoom (c, s));

    if (s == Side::in)
        return logicalStart (c) - toBeats (c, juce::jmax (0.0, physicalStart (c) - room));

    return toBeats (c, physicalEnd (c) + room) - logicalEnd (c);
}

double getInnerFade (te::AudioClipBase& c, Side s)
{
    const double v = s == Side::in ? toBeats (c, physicalStart (c) + c.getFadeIn().inSeconds()) - logicalStart (c)
                                   : logicalEnd (c) - toBeats (c, physicalEnd (c) - c.getFadeOut().inSeconds());
    return juce::jmax (0.0, v);
}

//==============================================================================
double getFade (te::AudioClipBase& c, Side s)      { return (s == Side::in ? c.getFadeIn() : c.getFadeOut()).inSeconds(); }

double getMaxFade (te::AudioClipBase& c, Side s)
{
    const double start = logicalStart (c), end = logicalEnd (c);
    const double room = end - start - getInnerFade (c, opposite (s));

    return juce::jmax (0.0, s == Side::in ? toTime (c, start + room) - toTime (c, start)
                                          : toTime (c, end) - toTime (c, end - room));
}

void setFade (te::AudioClipBase& c, Side s, double seconds)
{
    if (! hasCross (c, s))
        setRawFade (c, s, juce::jlimit (0.0, getMaxFade (c, s), seconds));
}

//==============================================================================
double getHead (te::AudioClipBase& right)    { return getCross (right, Side::in); }
double getTail (te::AudioClipBase& left)     { return getCross (left, Side::out); }

double getMaxHead (te::AudioClipBase& left, te::AudioClipBase& right)
{
    return juce::jmax (0.0, juce::jmin (getRoom (right, Side::in),
                                        logicalEnd (left) - logicalStart (left) - getInnerFade (left, Side::in)));
}

double getMaxTail (te::AudioClipBase& left, te::AudioClipBase& right)
{
    return juce::jmax (0.0, juce::jmin (getRoom (left, Side::out),
                                        logicalEnd (right) - logicalStart (right) - getInnerFade (right, Side::out)));
}

bool setCrossfade (te::AudioClipBase& left, te::AudioClipBase& right, double head, double tail)
{
    const double cut = logicalStart (right);

    if (! canCrossfade (&left) || ! canCrossfade (&right) || left.getClipTrack() != right.getClipTrack()
         || std::abs (logicalEnd (left) - cut) >= tolerance)
        return false;

    // Fuera los fundidos de este lado: van en los límites (Tracktion encoge los dos si no caben) y en los bordes
    setRawFade (left, Side::out, 0.0);
    setRawFade (right, Side::in, 0.0);

    head = juce::jlimit (0.0, getMaxHead (left, right), head);
    tail = juce::jlimit (0.0, getMaxTail (left, right), tail);

    if (head + tail < tolerance)
    {
        removeCrossfade (left, right, false);
        return false;
    }

    auto* um = left.getUndoManager();

    // Primero los bordes y después los fundidos, que se limitan a la duración del clip
    movePhysicalEnd (left, cut + tail);
    movePhysicalStart (right, cut - head);
    left.state.setProperty (crossOutID, tail, um);
    right.state.setProperty (crossInID, head, um);

    const double length = physicalEnd (left) - physicalStart (right);
    setRawFade (left, Side::out, length);
    setRawFade (right, Side::in, length);
    return true;
}

void removeCrossfade (te::AudioClipBase& left, te::AudioClipBase& right, bool keepInnerFades)
{
    restoreSide (left, Side::out, keepInnerFades);
    restoreSide (right, Side::in, keepInnerFades);
}

//==============================================================================
std::vector<Pair> findPairs (const juce::Array<te::Clip*>& clips, bool bothSelected)
{
    std::vector<Pair> pairs;

    forEachAudio (clips, [&] (te::AudioClipBase& c)
    {
        if (auto* p = getPartner (c, Side::in); p != nullptr && (! bothSelected || clips.contains (p)))    addPair (pairs, *p, c);
        if (auto* n = getPartner (c, Side::out); n != nullptr && (! bothSelected || clips.contains (n)))   addPair (pairs, c, *n);
    });

    return pairs;
}

std::vector<Pair> detach (const juce::Array<te::Clip*>& clips)
{
    auto pairs = findPairs (clips, false);

    for (auto& p : pairs)
    {
        auto* l = findAudio (clips.getFirst()->edit, p.left);
        auto* r = findAudio (clips.getFirst()->edit, p.right);

        if (l != nullptr && r != nullptr)
            removeCrossfade (*l, *r, true);
    }

    for (auto* c : clips)
        detachCopy (*c);   // los que hayan quedado sin pareja

    return pairs;
}

void reattach (te::Edit& edit, const std::vector<Pair>& pairs, const std::map<te::EditItemID, te::EditItemID>& renamed)
{
    auto now = [&] (te::EditItemID id)
    {
        auto it = renamed.find (id);
        return findAudio (edit, it != renamed.end() ? it->second : id);
    };

    for (auto& p : pairs)
    {
        auto* l = now (p.left);
        auto* r = now (p.right);

        if (l != nullptr && r != nullptr && setCrossfade (*l, *r, p.head, p.tail))
            continue;

        // Ya no se tocan: les queda un fundido normal (y como mínimo, el de los cortes)
        if (areEdgeFadesOn (edit.engine))
        {
            if (l != nullptr)  edgeFade (*l, Side::out);
            if (r != nullptr)  edgeFade (*r, Side::in);
        }
    }
}

bool adopt (te::AudioClipBase& left, te::AudioClipBase& right, te::BeatPosition cut)
{
    const double head = cut.inBeats() - right.getStartBeat().inBeats(), tail = left.getEndBeat().inBeats() - cut.inBeats();

    if (! canCrossfade (&left) || ! canCrossfade (&right) || head < 0.0 || tail < 0.0 || head + tail < tolerance
         || getFade (left, Side::out) <= 0.0 || getFade (right, Side::in) <= 0.0)
        return false;

    left.state.setProperty (crossOutID, tail, left.getUndoManager());
    right.state.setProperty (crossInID, head, right.getUndoManager());
    return true;
}

void detachCopy (te::Clip& c)
{
    if (auto* a = dynamic_cast<te::AudioClipBase*> (&c))
    {
        restoreSide (*a, Side::in, true);
        restoreSide (*a, Side::out, true);
    }
}

//==============================================================================
juce::Array<te::EditItemID> trimOverlapped (te::ClipTrack& track, const juce::Array<te::Clip*>& placed)
{
    juce::Array<te::EditItemID> trimmed, others;
    std::vector<Pair> pairs;

    for (auto* c : track.getClips())
        if (! placed.contains (c) && canCrossfade (c))
            others.add (c->itemID);

    for (auto* p : placed)
    {
        if (dynamic_cast<te::WaveAudioClip*> (p) == nullptr || p->getClipTrack() != &track)
            continue;

        const double a = logicalStart (*p), b = logicalEnd (*p);

        for (int i = 0; i < others.size(); ++i)   // la lista crece al partir un clip
        {
            te::Clip::Ptr keep (findClip (track.edit, others[i]));
            auto* o = dynamic_cast<te::AudioClipBase*> (keep.get());

            if (o == nullptr || logicalEnd (*o) <= a + tolerance || logicalStart (*o) >= b - tolerance)
                continue;

            for (auto& pair : detach ({ o }))
                pairs.push_back (pair);

            const bool before = logicalStart (*o) < a - tolerance, after = logicalEnd (*o) > b + tolerance;

            if (! before && ! after)
            {
                o->removeFromParent();   // tapado del todo
                continue;
            }

            if (before && after)
            {
                // Cae en medio: quedan un trozo delante y otro detrás
                if (auto* right = te::split (*o, o->edit.tempoSequence.toTime (beat (a))))
                {
                    trimStart (*right, beat (b));
                    trimmed.addIfNotAlreadyThere (right->itemID);
                    others.add (right->itemID);

                    for (auto& pair : pairs)
                        if (pair.left == o->itemID)
                            pair.left = right->itemID;
                }
            }
            else if (before)
            {
                movePhysicalEnd (*o, a);
            }
            else
            {
                trimStart (*o, beat (b));
            }

            trimmed.addIfNotAlreadyThere (o->itemID);
        }
    }

    reattach (track.edit, pairs);
    return trimmed;
}

te::Clip* split (te::Clip& c, te::BeatPosition where)
{
    if (where.inBeats() <= logicalStart (c) + tolerance || where.inBeats() >= logicalEnd (c) - tolerance
         || ClipHelpers::getNumTakes (c) > 0)
        return nullptr;

    auto pairs = detach ({ &c });
    auto* right = te::split (c, c.edit.tempoSequence.toTime (where));

    if (right != nullptr)
        for (auto& p : pairs)
            if (p.left == c.itemID)   // el crossfade del final es ahora de la mitad derecha
                p.left = right->itemID;

    reattach (c.edit, pairs);
    return right;
}

void trimStart (te::Clip& c, te::BeatPosition where)
{
    const double start = c.getStartBeat().inBeats(), offset = start - c.getContentStartBeat().inBeats();
    double b = juce::jmax (0.0, juce::jmin (where.inBeats(), c.getEndBeat().inBeats() - 0.01));

    if (start - b > offset + 1.0e-9)
    {
        const double loop = c.isLooping() ? c.getLoopLengthBeats().inBeats() : 0.0;

        if (loop > 1.0e-6)
        {
            // Antes del principio del bucle hay otra vuelta (el desfase no puede ser negativo)
            double o = std::fmod (offset + (b - start), loop);

            if (o < 0.0)
                o += loop;

            c.setStart (c.edit.tempoSequence.toTime (beat (b)), false, false);
            c.setOffset (secs (toTime (c, b + o) - toTime (c, b)));
            return;
        }

        b = start - offset;   // antes del principio del contenido no hay nada
    }

    movePhysicalStart (c, b);
}

//==============================================================================
bool areEdgeFadesOn (te::Engine& e)               { return e.getPropertyStorage().getPropertiesFile().getBoolValue ("valleyEdgeFades", true); }
void setEdgeFadesOn (te::Engine& e, bool on)      { e.getPropertyStorage().getPropertiesFile().setValue ("valleyEdgeFades", on); }

void addEdgeFades (te::Edit& edit, const juce::Array<te::EditItemID>& ids)
{
    if (! areEdgeFadesOn (edit.engine))
        return;

    for (auto id : ids)
        for (auto s : { Side::in, Side::out })
        {
            auto* c = findAudio (edit, id);

            if (c == nullptr || hasCross (*c, s) || getFade (*c, s) >= edgeFadeSeconds)
                continue;

            auto* n = getNeighbour (*c, s);
            const auto other = opposite (s);

            if (n != nullptr && canCrossfade (c) && canCrossfade (n) && getRoom (*c, s) > tolerance && getRoom (*n, other) > tolerance
                 && ! hasCross (*n, other) && getFade (*n, other) <= edgeFadeSeconds * 1.01)
            {
                auto& l = s == Side::in ? *n : *c;
                auto& r = s == Side::in ? *c : *n;
                const double cut = logicalStart (r), t = toTime (r, cut), half = edgeFadeSeconds * 0.5;
                setCrossfade (l, r, cut - toBeats (r, juce::jmax (0.0, t - half)), toBeats (r, t + half) - cut);
            }
            else
            {
                edgeFade (*c, s);
            }
        }
}

void createForSelection (const juce::Array<te::Clip*>& clips)
{
    constexpr double size = 0.125;   // tiempos a cada lado del corte (una fusa)

    forEachAudio (clips, [&] (te::AudioClipBase& c)
    {
        for (auto s : { Side::in, Side::out })
        {
            auto* n = getNeighbour (c, s);

            if (n != nullptr && clips.contains (n) && canCrossfade (&c) && canCrossfade (n))
            {
                // Pegados: crossfade (si ya hay uno más largo que el automático de los cortes, se respeta)
                const double now = s == Side::out ? getTail (c) + getHead (*n) : getHead (c) + getTail (*n);

                if (now >= size || (s == Side::out ? setCrossfade (c, *n, size, size) : setCrossfade (*n, c, size, size)))
                    continue;
            }

            if (! hasCross (c, s) && getFade (c, s) <= edgeFadeSeconds * 1.01)
            {
                const double start = logicalStart (c), end = logicalEnd (c), len = juce::jmin (size, (end - start) * 0.25);
                setFade (c, s, s == Side::in ? toTime (c, start + len) - toTime (c, start) : toTime (c, end) - toTime (c, end - len));
            }
        }
    });
}

void removeFromSelection (const juce::Array<te::Clip*>& clips)
{
    forEachAudio (clips, [&] (te::AudioClipBase& c)
    {
        if (auto* p = getPartner (c, Side::in))   removeCrossfade (*p, c, false);
        if (auto* n = getPartner (c, Side::out))  removeCrossfade (c, *n, false);

        for (auto s : { Side::in, Side::out })
        {
            restoreSide (c, s, false);
            setFade (c, s, 0.0);
            setCurve (c, s, te::AudioFadeCurve::linear);
        }
    });
}

//==============================================================================
void setEditing (bool b)    { editing = b; }
bool isEditing()            { return editing; }

bool validate (te::Edit& edit)
{
    if (editing)
        return false;

    bool changed = false;

    for (auto* t : te::getAudioTracks (edit))
    {
        juce::Array<te::Clip*> crossed;

        for (auto* c : t->getClips())
            if (hasCross (*c, Side::in) || hasCross (*c, Side::out))
                crossed.add (c);

        forEachAudio (crossed, [&] (te::AudioClipBase& c)
        {
            for (auto s : { Side::in, Side::out })
            {
                if (! hasCross (c, s))
                    continue;

                auto* p = getPartner (c, s);

                if (p == nullptr || ! canCrossfade (&c) || ! canCrossfade (p))
                {
                    restoreSide (c, s, true);
                    changed = true;
                    continue;
                }

                if (s == Side::in)
                    continue;   // cada pareja se mira una vez, desde el clip de la izquierda

                // Los fundidos duran siempre lo que el solape (cambia con el tempo, o si alguien los ha tocado)
                const double length = physicalEnd (c) - physicalStart (*p);
                auto matches = [&] { return std::abs (getFade (c, Side::out) - length) < 1.0e-4 && std::abs (getFade (*p, Side::in) - length) < 1.0e-4; };

                if (matches())
                    continue;

                changed = true;
                setRawFade (c, Side::out, length);
                setRawFade (*p, Side::in, length);

                if (length <= 0.0 || ! matches())
                    removeCrossfade (c, *p, true);   // no caben (lo impide el otro fundido de uno de ellos)
            }
        });
    }

    return changed;
}

}
