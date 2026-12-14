#include "Comping.h"
#include "AudioEngine.h"

namespace valley::comp
{
namespace
{
    const juce::Identifier compsID ("VALLEYCOMPS"), compID ("COMP"), secID ("SEC"), trimID ("TRIM"),
                           takesID ("VALLEYTAKES"), hashID ("valleyCompHash"), compListID ("valleyComp");

    constexpr double eps = 1.0e-6;
    bool editing = false;

    juce::UndoManager* um (te::Clip& c)          { return &c.edit.getUndoManager(); }
    juce::ValueTree comps (te::Clip& c)          { return c.state.getChildWithName (compsID); }

    juce::ValueTree compTree (te::Clip& c, int i)
    {
        int n = 0;

        for (auto child : comps (c))
            if (child.hasType (compID) && n++ == i)
                return child;

        return {};
    }

    int numTakes (te::Clip& c)                   { return ClipHelpers::getNumTakes (c); }

    /** Mínima longitud de una sección (para no dejar trocitos imposibles de coger). */
    double minLength (te::Clip& c)               { return isMidi (c) ? 1.0 / 64.0 : 0.002; }

    juce::ValueTree audioTake (te::Clip& c, int i)   { return c.state.getChildWithName (takesID).getChild (i); }

    double audioOrigin (te::Clip& c)
    {
        auto cs = comps (c);

        if (cs.isValid() && cs.hasProperty ("origin"))
            return (double) cs.getProperty ("origin");

        double o = 1.0e12;

        for (auto t : c.state.getChildWithName (takesID))
            o = juce::jmin (o, (double) t.getProperty ("start", 0.0));

        return o < 1.0e11 ? o : c.getPosition().getStart().inSeconds();
    }

    double fadeIn (Curve curve, double x)
    {
        x = juce::jlimit (0.0, 1.0, x);

        switch (curve)
        {
            case Curve::linear:  return x;
            case Curve::sCurve:  return x * x * (3.0 - 2.0 * x);
            default:             return std::sin (x * juce::MathConstants<double>::halfPi);
        }
    }

    double fadeOut (Curve curve, double x)
    {
        x = juce::jlimit (0.0, 1.0, x);

        switch (curve)
        {
            case Curve::linear:  return 1.0 - x;
            case Curve::sCurve:  return 1.0 - x * x * (3.0 - 2.0 * x);
            default:             return std::cos (x * juce::MathConstants<double>::halfPi);
        }
    }

    juce::ValueTree getOrCreateComps (te::Clip& c)
    {
        auto cs = comps (c);

        if (! cs.isValid())
        {
            cs = juce::ValueTree (compsID);
            cs.setProperty ("active", -1, nullptr);

            if (! isMidi (c))
                cs.setProperty ("origin", audioOrigin (c), nullptr);

            c.state.addChild (cs, -1, um (c));
        }

        return cs;
    }

    /** Huella de todo lo que cambia el resultado (secciones, ajustes y tomas). */
    juce::String stateHash (te::Clip& c)
    {
        const int active = getActiveComp (c);
        juce::String s;
        s << active << "|" << getRange (c).getStart() << "|" << getRange (c).getEnd() << "|";

        if (auto ct = compTree (c, active); ct.isValid())
            s << ct.toXmlString();

        auto st = getSettings (c);
        s << "|" << st.xfadeMs << "|" << (int) st.curve << "|";

        for (auto t : comps (c))
            if (t.hasType (trimID))
                s << t.toXmlString();

        if (auto* mc = dynamic_cast<te::MidiClip*> (&c))
        {
            for (int i = 0; i < numTakes (c); ++i)
                if (auto* l = ClipHelpers::getMidiTake (*mc, i))
                    s << l->state.toXmlString().hashCode64() << ",";
        }
        else
        {
            s << c.state.getChildWithName (takesID).toXmlString();
        }

        return juce::String::toHexString (s.hashCode64());
    }
}

//==============================================================================
bool isMidi (te::Clip& c)    { return dynamic_cast<te::MidiClip*> (&c) != nullptr; }

juce::Range<double> getRange (te::Clip& c)
{
    if (isMidi (c))
    {
        const double off = (c.getStartBeat() - c.getContentStartBeat()).inBeats();
        return { off, off + (c.getEndBeat() - c.getStartBeat()).inBeats() };
    }

    const double origin = audioOrigin (c);
    double end = origin;

    for (auto t : c.state.getChildWithName (takesID))
        end = juce::jmax (end, (double) t.getProperty ("start", 0.0) + (double) t.getProperty ("length", 0.0));

    if (end <= origin)
        end = origin + c.getPosition().getLength().inSeconds();

    return { 0.0, end - origin };
}

double unitToBeat (te::Clip& c, double u)
{
    if (isMidi (c))
        return c.getContentStartBeat().inBeats() + u;

    return c.edit.tempoSequence.toBeats (te::TimePosition::fromSeconds (audioOrigin (c) + u)).inBeats();
}

double beatToUnit (te::Clip& c, double beat)
{
    if (isMidi (c))
        return beat - c.getContentStartBeat().inBeats();

    return c.edit.tempoSequence.toTime (te::BeatPosition::fromBeats (beat)).inSeconds() - audioOrigin (c);
}

//==============================================================================
int getNumComps (te::Clip& c)
{
    int n = 0;

    for (auto child : comps (c))
        if (child.hasType (compID))
            ++n;

    return n;
}

int getActiveComp (te::Clip& c)
{
    const int a = (int) comps (c).getProperty ("active", -1);

    if (! juce::isPositiveAndBelow (a, getNumComps (c)))
        return -1;

    // MIDI: si se ha elegido otra toma (p. ej. al grabar), ya no suena el comp
    if (auto* mc = dynamic_cast<te::MidiClip*> (&c))
        if (mc->getCurrentTake() != getMidiCompList (*mc))
            return -1;

    return a;
}

juce::String getCompName (te::Clip& c, int i)
{
    return compTree (c, i).getProperty ("name", "Comp " + juce::String (i + 1)).toString();
}

int createComp (te::Clip& c)
{
    auto cs = getOrCreateComps (c);
    const auto range = getRange (c);
    std::vector<Section> secs;

    if (getActiveComp (c) >= 0)
        secs = getSections (c);
    else
        secs.push_back ({ juce::jmax (0, ClipHelpers::getCurrentTake (c)), range.getStart(), range.getEnd() });

    int maxNumber = 0;

    for (auto child : cs)
        if (child.hasType (compID))
            maxNumber = juce::jmax (maxNumber, child.getProperty ("name").toString().fromLastOccurrenceOf (" ", false, false).getIntValue());

    juce::ValueTree ct (compID);
    ct.setProperty ("name", "Comp " + juce::String (maxNumber + 1), nullptr);
    cs.addChild (ct, -1, um (c));
    const int index = getNumComps (c) - 1;
    cs.setProperty ("active", index, um (c));
    setSections (c, secs);
    realise (c);
    return index;
}

int duplicateComp (te::Clip& c, int i)
{
    auto src = compTree (c, i);

    if (! src.isValid())
        return -1;

    auto cs = comps (c);
    auto copy = src.createCopy();
    copy.setProperty ("name", getCompName (c, i) + txt (" (copia)"), nullptr);
    cs.addChild (copy, cs.indexOf (src) + 1, um (c));
    const int index = i + 1;
    cs.setProperty ("active", index, um (c));
    realise (c);
    return index;
}

void renameComp (te::Clip& c, int i, const juce::String& name)
{
    if (auto ct = compTree (c, i); ct.isValid() && name.trim().isNotEmpty())
        ct.setProperty ("name", name.trim(), um (c));
}

void deleteComp (te::Clip& c, int i)
{
    auto ct = compTree (c, i);

    if (! ct.isValid())
        return;

    auto cs = comps (c);
    const int active = (int) cs.getProperty ("active", -1);
    cs.removeChild (ct, um (c));

    if (getNumComps (c) == 0)
    {
        deactivate (c);
        ClipHelpers::setCurrentTake (c, ClipHelpers::getCurrentTake (c));
        return;
    }

    if (active == i)
    {
        cs.setProperty ("active", juce::jmax (0, i - 1), um (c));
        realise (c);
    }
    else if (active > i)
    {
        cs.setProperty ("active", active - 1, um (c));
    }
}

void setActiveComp (te::Clip& c, int i)
{
    if (! juce::isPositiveAndBelow (i, getNumComps (c)))
    {
        deactivate (c);
        ClipHelpers::setCurrentTake (c, ClipHelpers::getCurrentTake (c));
        return;
    }

    comps (c).setProperty ("active", i, um (c));
    realise (c);
}

void deactivate (te::Clip& c)
{
    if (auto cs = comps (c); cs.isValid())
        cs.setProperty ("active", -1, um (c));
}

//==============================================================================
std::vector<Section> getSections (te::Clip& c)
{
    std::vector<Section> secs;
    auto ct = compTree (c, (int) comps (c).getProperty ("active", -1));

    for (auto s : ct)
        if (s.hasType (secID))
            secs.push_back ({ (int) s.getProperty ("take", 0), (double) s.getProperty ("start", 0.0), (double) s.getProperty ("end", 0.0) });

    return secs;
}

std::vector<Section> normalise (std::vector<Section> secs, juce::Range<double> range)
{
    std::sort (secs.begin(), secs.end(), [] (const Section& a, const Section& b) { return a.start < b.start; });
    std::vector<Section> out;

    for (auto s : secs)
    {
        s.start = juce::jlimit (range.getStart(), range.getEnd(), s.start);
        s.end   = juce::jlimit (range.getStart(), range.getEnd(), s.end);

        if (s.end - s.start <= eps)
            continue;

        if (! out.empty())
        {
            s.start = out.back().end;   // sin huecos ni solapes

            if (s.end - s.start <= eps)
                continue;

            if (out.back().take == s.take)
            {
                out.back().end = s.end;
                continue;
            }
        }

        out.push_back (s);
    }

    if (out.empty())
        return { { -1, range.getStart(), range.getEnd() } };

    out.front().start = range.getStart();
    out.back().end = range.getEnd();
    return out;
}

void setSections (te::Clip& c, std::vector<Section> secs)
{
    auto ct = compTree (c, (int) comps (c).getProperty ("active", -1));

    if (! ct.isValid())
        return;

    secs = normalise (std::move (secs), getRange (c));
    auto* u = um (c);

    // Se reutilizan los nodos para que deshacer/arrastrar no cree y borre de más
    while (ct.getNumChildren() > (int) secs.size())
        ct.removeChild (ct.getNumChildren() - 1, u);

    for (size_t i = 0; i < secs.size(); ++i)
    {
        auto node = ct.getChild ((int) i);

        if (! node.isValid())
        {
            node = juce::ValueTree (secID);
            ct.addChild (node, -1, u);
        }

        node.setProperty ("take", secs[i].take, u);
        node.setProperty ("start", secs[i].start, u);
        node.setProperty ("end", secs[i].end, u);
    }
}

int findSection (const std::vector<Section>& secs, double t)
{
    for (size_t i = 0; i < secs.size(); ++i)
        if (t < secs[i].end || i + 1 == secs.size())
            return (int) i;

    return -1;
}

namespace
{
    void ensureComp (te::Clip& c)
    {
        if (getActiveComp (c) < 0)
            createComp (c);
    }

    void commit (te::Clip& c, std::vector<Section> secs)
    {
        setSections (c, std::move (secs));

        if (! editing)
            realise (c);
    }
}

void swipe (te::Clip& c, int take, double a, double b)
{
    ensureComp (c);
    const auto range = getRange (c);

    if (a > b)
        std::swap (a, b);

    a = juce::jlimit (range.getStart(), range.getEnd(), a);
    b = juce::jlimit (range.getStart(), range.getEnd(), b);

    if (b - a < minLength (c))
        return;

    std::vector<Section> out;

    for (auto& s : getSections (c))
    {
        if (s.start < a)  out.push_back ({ s.take, s.start, juce::jmin (s.end, a) });
        if (s.end > b)    out.push_back ({ s.take, juce::jmax (s.start, b), s.end });
    }

    out.push_back ({ take, a, b });
    commit (c, out);
}

void selectSectionAt (te::Clip& c, int take, double t)
{
    ensureComp (c);
    auto secs = getSections (c);
    const int i = findSection (secs, t);

    if (i >= 0)
    {
        secs[(size_t) i].take = take;
        commit (c, secs);
    }
}

void setSectionTake (te::Clip& c, int section, int take)
{
    auto secs = getSections (c);

    if (juce::isPositiveAndBelow (section, (int) secs.size()))
    {
        secs[(size_t) section].take = take;
        commit (c, secs);
    }
}

void moveBoundary (te::Clip& c, int boundary, double t)
{
    auto secs = getSections (c);

    if (boundary <= 0 || boundary >= (int) secs.size())
        return;

    auto& l = secs[(size_t) boundary - 1];
    auto& r = secs[(size_t) boundary];
    t = juce::jlimit (l.start + minLength (c), r.end - minLength (c), t);
    l.end = r.start = t;
    commit (c, secs);
}

void moveSection (te::Clip& c, int section, double newStart)
{
    auto secs = getSections (c);

    if (section <= 0 || section >= (int) secs.size() - 1)
        return;

    auto& s = secs[(size_t) section];
    auto& prev = secs[(size_t) section - 1];
    auto& next = secs[(size_t) section + 1];
    const double len = s.end - s.start;
    newStart = juce::jlimit (prev.start + minLength (c), next.end - minLength (c) - len, newStart);
    s.start = prev.end = newStart;
    s.end = next.start = newStart + len;
    commit (c, secs);
}

//==============================================================================
Settings getSettings (te::Clip& c)
{
    auto cs = comps (c);
    Settings s;
    s.xfadeMs = juce::jlimit (0.0, 500.0, (double) cs.getProperty ("xfade", 10.0));
    s.curve = (Curve) juce::jlimit (0, 2, (int) cs.getProperty ("curve", 0));
    s.quickSwipe = (bool) cs.getProperty ("qs", true);
    return s;
}

void setSettings (te::Clip& c, const Settings& s)
{
    auto cs = getOrCreateComps (c);
    cs.setProperty ("xfade", s.xfadeMs, um (c));
    cs.setProperty ("curve", (int) s.curve, um (c));
    cs.setProperty ("qs", s.quickSwipe, um (c));

    if (! editing)
        realise (c);
}

juce::Range<double> getTakeExtent (te::Clip& c, int take)
{
    if (isMidi (c))
        return getRange (c);

    auto t = audioTake (c, take);

    if (! t.isValid())
        return {};

    const double s = (double) t.getProperty ("start", 0.0) - audioOrigin (c);
    return { s, s + (double) t.getProperty ("length", 0.0) };
}

juce::Range<double> getTakeTrim (te::Clip& c, int take)
{
    auto extent = getTakeExtent (c, take);

    for (auto t : comps (c))
        if (t.hasType (trimID) && (int) t.getProperty ("take", -1) == take)
            return extent.getIntersectionWith ({ (double) t.getProperty ("lo", extent.getStart()),
                                                 (double) t.getProperty ("hi", extent.getEnd()) });

    return extent;
}

void setTakeTrim (te::Clip& c, int take, juce::Range<double> r)
{
    auto cs = getOrCreateComps (c);
    juce::ValueTree node;

    for (auto t : cs)
        if (t.hasType (trimID) && (int) t.getProperty ("take", -1) == take)
            node = t;

    if (! node.isValid())
    {
        node = juce::ValueTree (trimID);
        node.setProperty ("take", take, nullptr);
        cs.addChild (node, -1, um (c));
    }

    r = r.getIntersectionWith (getTakeExtent (c, take));

    if (r.getLength() < minLength (c))
        return;

    node.setProperty ("lo", r.getStart(), um (c));
    node.setProperty ("hi", r.getEnd(), um (c));

    if (! editing)
        realise (c);
}

juce::File getTakeFile (te::Clip& c, int take)
{
    return juce::File (audioTake (c, take).getProperty ("file").toString());
}

//==============================================================================
void setEditing (bool e)   { editing = e; }
bool isEditing()           { return editing; }

int getMidiCompList (te::MidiClip& mc)
{
    for (int i = 0; i < mc.getNumTakes (true); ++i)
        if (auto* l = mc.getTakeSequence (i))
            if ((bool) l->state.getProperty (compListID, false))
                return i;

    return -1;
}

bool renderAudio (te::Clip& c, const std::vector<Section>& secs, const Settings& st,
                  juce::AudioBuffer<float>& out, double& sampleRate)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    const int n = numTakes (c);
    std::vector<std::unique_ptr<juce::AudioFormatReader>> readers ((size_t) n);
    sampleRate = 0.0;

    for (int i = 0; i < n; ++i)
    {
        readers[(size_t) i].reset (fm.createReaderFor (getTakeFile (c, i)));

        if (readers[(size_t) i] != nullptr && sampleRate <= 0.0)
            sampleRate = readers[(size_t) i]->sampleRate;
    }

    if (sampleRate <= 0.0)
        return false;

    const auto range = getRange (c);
    const int total = juce::jmax (1, (int) std::ceil (range.getLength() * sampleRate));
    out.setSize (2, total);
    out.clear();
    const double X = st.xfadeMs / 1000.0;
    const double ramp = 0.002;
    juce::AudioBuffer<float> tmp;

    for (size_t i = 0; i < secs.size(); ++i)
    {
        const auto& s = secs[i];

        if (! juce::isPositiveAndBelow (s.take, n) || readers[(size_t) s.take] == nullptr)
            continue;

        auto& reader = *readers[(size_t) s.take];
        const double lenHere = s.end - s.start;
        const double xl = i > 0 ? juce::jmin (X, lenHere, secs[i - 1].end - secs[i - 1].start) : 0.0;
        const double xr = i + 1 < secs.size() ? juce::jmin (X, lenHere, secs[i + 1].end - secs[i + 1].start) : 0.0;
        const double from = juce::jmax (range.getStart(), s.start - xl * 0.5);
        const double to   = juce::jmin (range.getEnd(),   s.end + xr * 0.5);
        const auto extent = getTakeExtent (c, s.take);
        const auto trim = getTakeTrim (c, s.take);

        const int n0 = juce::jmax (0, (int) std::floor ((from - range.getStart()) * sampleRate));
        const int n1 = juce::jmin (total, (int) std::ceil ((to - range.getStart()) * sampleRate));

        if (n1 <= n0)
            continue;

        // Lectura del trozo de la toma (con silencio fuera de su archivo)
        tmp.setSize (2, n1 - n0, false, false, true);
        tmp.clear();
        const juce::int64 fileStart = (juce::int64) std::llround ((range.getStart() + n0 / sampleRate - extent.getStart()) * reader.sampleRate);
        const juce::int64 readFrom = juce::jmax ((juce::int64) 0, fileStart);
        const int skip = (int) (readFrom - fileStart);

        if (skip < tmp.getNumSamples() && readFrom < reader.lengthInSamples)
        {
            const int num = (int) juce::jmin ((juce::int64) (tmp.getNumSamples() - skip), reader.lengthInSamples - readFrom);
            juce::AudioBuffer<float> part (2, num);
            reader.read (&part, 0, num, readFrom, true, true);

            if (reader.numChannels == 1)
                part.copyFrom (1, 0, part, 0, 0, num);

            for (int ch = 0; ch < 2; ++ch)
                tmp.copyFrom (ch, skip, part, ch, 0, num);
        }

        for (int k = n0; k < n1; ++k)
        {
            const double t = range.getStart() + k / sampleRate;
            double g = 1.0;

            if (xl > 0.0 && t < s.start + xl * 0.5)  g *= fadeIn (st.curve, (t - (s.start - xl * 0.5)) / xl);
            if (xr > 0.0 && t > s.end - xr * 0.5)    g *= fadeOut (st.curve, (t - (s.end - xr * 0.5)) / xr);

            // Fuera de la toma o de su recorte: silencio (con una rampa corta para que no haga clic)
            const double lo = trim.getStart(), hi = trim.getEnd();

            if (t < lo || t > hi)
                g = 0.0;
            else
            {
                if (lo > range.getStart() + eps)  g *= juce::jmin (1.0, (t - lo) / ramp);
                if (hi < range.getEnd() - eps)    g *= juce::jmin (1.0, (hi - t) / ramp);
            }

            if (g != 0.0)
                for (int ch = 0; ch < 2; ++ch)
                    out.addSample (ch, k, (float) (g * tmp.getSample (ch, k - n0)));
        }
    }

    return true;
}

bool needsRealise (te::Clip& c)
{
    if (getActiveComp (c) < 0)
        return false;

    const auto h = stateHash (c);

    if (auto* mc = dynamic_cast<te::MidiClip*> (&c))
    {
        const int li = getMidiCompList (*mc);
        return li < 0 || mc->getTakeSequence (li)->state.getProperty (hashID).toString() != h;
    }

    return c.state.getProperty (hashID).toString() != h;
}

void realise (te::Clip& c)
{
    const int active = getActiveComp (c) >= 0 ? getActiveComp (c) : (int) comps (c).getProperty ("active", -1);

    if (! juce::isPositiveAndBelow (active, getNumComps (c)))
        return;

    const auto secs = getSections (c);
    const auto st = getSettings (c);
    auto* u = um (c);

    if (auto* mc = dynamic_cast<te::MidiClip*> (&c))
    {
        int li = getMidiCompList (*mc);

        if (li < 0)
        {
            juce::MidiMessageSequence empty;
            const int keep = mc->getCurrentTake();
            mc->addTake (empty, te::MidiList::NoteAutomationType::none);
            li = mc->getNumTakes (true) - 1;

            if (auto* l = mc->getTakeSequence (li))
                l->state.setProperty (compListID, true, u);

            mc->setCurrentTake (keep);
        }

        auto* dest = mc->getTakeSequence (li);

        if (dest == nullptr)
            return;

        const auto h = stateHash (c);

        if (dest->state.getProperty (hashID).toString() != h || mc->getCurrentTake() != li)
        {
            dest->clear (u);
            const auto range = getRange (c);

            for (auto& s : secs)
            {
                auto* src = ClipHelpers::getMidiTake (*mc, s.take);

                if (src == nullptr)
                    continue;

                const auto trim = getTakeTrim (c, s.take);
                const double a = juce::jmax (s.start, trim.getStart()), b = juce::jmin (s.end, trim.getEnd());

                // Notas que empiezan dentro de la sección (se respetan enteras, sin cortarlas)
                for (auto* note : src->getNotes())
                {
                    const double ns = note->getStartBeat().inBeats();

                    if (ns < a - eps || ns >= b - eps)
                        continue;

                    te::MidiNote copy (note->state.createCopy());
                    const double len = juce::jmin (note->getLengthBeats().inBeats(), range.getEnd() - ns);
                    copy.setStartAndLength (te::BeatPosition::fromBeats (ns), te::BeatDuration::fromBeats (juce::jmax (1.0 / 256.0, len)), nullptr);
                    dest->addNote (copy, u);
                }

                for (auto* e : src->getControllerEvents())
                {
                    const double eb = e->getBeatPosition().inBeats();

                    if (eb >= a - eps && eb < b - eps)
                        dest->addControllerEvent (e->getBeatPosition(), e->getType(), e->getControllerValue(), e->getMetadata(), u);
                }
            }

            dest->state.setProperty (hashID, h, u);
        }

        mc->setCurrentTake (li);
        return;
    }

    auto* wc = dynamic_cast<te::WaveAudioClip*> (&c);

    if (wc == nullptr || numTakes (c) == 0)
        return;

    const auto h = stateHash (c);
    auto first = getTakeFile (c, 0);
    auto file = first.getParentDirectory().getChildFile (first.getFileNameWithoutExtension() + " comp " + h + ".wav");

    if (! file.existsAsFile())
    {
        juce::AudioBuffer<float> buf;
        double sr = 0.0;

        if (! renderAudio (c, secs, st, buf, sr))
            return;

        file.getParentDirectory().createDirectory();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (file.createOutputStream());
        std::unique_ptr<juce::AudioFormatWriter> w (os != nullptr ? wav.createWriterFor (os.get(), sr, 2, 32, {}, 0) : nullptr);

        if (w == nullptr)
            return;

        os.release();
        w->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples());
        w.reset();
    }

    const double origin = audioOrigin (c);
    const auto range = getRange (c);

    if (wc->getSourceFileReference().getFile() != file)
        wc->getSourceFileReference().setToFile (file, te::SourceFileReference::PathStyle::alwaysAbsolute, false);

    const te::TimeRange pos { te::TimePosition::fromSeconds (origin), te::TimePosition::fromSeconds (origin + range.getLength()) };

    if (c.getPosition().time != pos || c.getPosition().offset != te::TimeDuration())
        c.setPosition ({ pos, te::TimeDuration() });

    c.state.setProperty (hashID, h, u);
}

void followClipMove (te::Clip& c)
{
    if (isMidi (c) || getActiveComp (c) < 0)
        return;

    auto cs = comps (c);
    const double origin = audioOrigin (c);
    const double start = c.getPosition().getStart().inSeconds();
    const double delta = start - origin;

    if (std::abs (delta) < 1.0e-4 || std::abs (c.getPosition().getLength().inSeconds() - getRange (c).getLength()) > 1.0e-3)
        return;

    auto* u = um (c);

    for (auto t : c.state.getChildWithName (takesID))
        t.setProperty ("start", (double) t.getProperty ("start", 0.0) + delta, u);

    cs.setProperty ("origin", start, u);
    c.state.setProperty (hashID, stateHash (c), u);   // el audio es el mismo: no hace falta recalcularlo
}

void removeAll (te::Clip& c)
{
    if (auto cs = comps (c); cs.isValid())
        c.state.removeChild (cs, um (c));

    c.state.removeProperty (hashID, um (c));

    if (auto* mc = dynamic_cast<te::MidiClip*> (&c))
        for (int i = 0; i < mc->getNumTakes (true); ++i)
            if (auto* l = mc->getTakeSequence (i))
                l->state.removeProperty (compListID, um (c));
}

void takeRemoved (te::Clip& c, int take)
{
    auto* u = um (c);

    for (auto child : comps (c))
    {
        if (child.hasType (trimID))
        {
            const int t = (int) child.getProperty ("take", -1);

            if (t == take)       child.setProperty ("take", -100, u);
            else if (t > take)   child.setProperty ("take", t - 1, u);
        }

        for (auto s : child)
            if (s.hasType (secID))
            {
                const int t = (int) s.getProperty ("take", -1);

                if (t == take)       s.setProperty ("take", -1, u);
                else if (t > take)   s.setProperty ("take", t - 1, u);
            }
    }
}
}
