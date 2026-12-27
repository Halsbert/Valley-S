#include "MidiFunctions.h"
#include <map>

namespace valley::MidiFunctions
{

namespace
{
    constexpr double minLength = 1.0 / 64.0;   // duración mínima de una nota (en tiempos)

    void setPos (te::MidiNote& n, double start, double length, juce::UndoManager* um)
    {
        n.setStartAndLength (te::BeatPosition::fromBeats (juce::jmax (0.0, start)),
                             te::BeatDuration::fromBeats (juce::jmax (minLength, length)), um);
    }
}

void quantise (const juce::Array<te::MidiNote*>& notes, double grid, double strength, bool ends, juce::UndoManager* um)
{
    if (grid <= 0.0)
        return;

    strength = juce::jlimit (0.0, 1.0, strength);

    for (auto* n : notes)
    {
        auto start = n->getStartBeat().inBeats();
        auto end   = n->getEndBeat().inBeats();

        auto newStart = start + (std::round (start / grid) * grid - start) * strength;
        auto newEnd   = end - start + newStart;   // por defecto se conserva la duración

        if (ends)
        {
            auto target = std::round (end / grid) * grid;

            if (target <= newStart)
                target = newStart + grid;

            newEnd = end + (target - end) * strength;
        }

        setPos (*n, newStart, newEnd - newStart, um);
    }
}

void humanise (const juce::Array<te::MidiNote*>& notes, double posTicks, int velRange, double lenTicks,
               juce::UndoManager* um, juce::Random& r)
{
    auto rnd = [&r] (double range) { return (r.nextDouble() * 2.0 - 1.0) * range; };

    for (auto* n : notes)
    {
        auto start  = n->getStartBeat().inBeats() + rnd (posTicks) / ticksPerBeat;
        auto length = n->getLengthBeats().inBeats() + rnd (lenTicks) / ticksPerBeat;
        setPos (*n, start, length, um);

        if (velRange > 0)
            n->setVelocity (juce::jlimit (1, 127, n->getVelocity() + juce::roundToInt (rnd (velRange))), um);
    }
}

void transpose (const juce::Array<te::MidiNote*>& notes, int semitones, juce::UndoManager* um)
{
    for (auto* n : notes)
        n->setNoteNumber (juce::jlimit (0, 127, n->getNoteNumber() + semitones), um);
}

void setVelocity (const juce::Array<te::MidiNote*>& notes, int velocity, juce::UndoManager* um)
{
    for (auto* n : notes)
        n->setVelocity (juce::jlimit (1, 127, velocity), um);
}

void addVelocity (const juce::Array<te::MidiNote*>& notes, int amount, juce::UndoManager* um)
{
    for (auto* n : notes)
        n->setVelocity (juce::jlimit (1, 127, n->getVelocity() + amount), um);
}

void scaleVelocity (const juce::Array<te::MidiNote*>& notes, double percent, juce::UndoManager* um)
{
    for (auto* n : notes)
        n->setVelocity (juce::jlimit (1, 127, juce::roundToInt (n->getVelocity() * percent / 100.0)), um);
}

void legato (const juce::Array<te::MidiNote*>& notes, juce::UndoManager* um)
{
    auto sorted = notes;
    std::sort (sorted.begin(), sorted.end(), [] (auto* a, auto* b) { return a->getStartBeat() < b->getStartBeat(); });

    for (int i = 0; i < sorted.size(); ++i)
    {
        auto start = sorted[i]->getStartBeat().inBeats();

        // Busca la siguiente nota que empiece después (los acordes se tratan juntos)
        for (int j = i + 1; j < sorted.size(); ++j)
        {
            auto next = sorted[j]->getStartBeat().inBeats();

            if (next > start + 1.0e-6)
            {
                setPos (*sorted[i], start, next - start, um);
                break;
            }
        }
    }
}

void reverse (const juce::Array<te::MidiNote*>& notes, juce::UndoManager* um)
{
    if (notes.isEmpty())
        return;

    double first = 1.0e9, last = 0.0;

    for (auto* n : notes)
    {
        first = juce::jmin (first, n->getStartBeat().inBeats());
        last  = juce::jmax (last, n->getEndBeat().inBeats());
    }

    for (auto* n : notes)
    {
        auto length = n->getLengthBeats().inBeats();
        auto newStart = first + (last - n->getEndBeat().inBeats());
        setPos (*n, newStart, length, um);
    }
}

void setLength (const juce::Array<te::MidiNote*>& notes, double lengthBeats, juce::UndoManager* um)
{
    for (auto* n : notes)
        setPos (*n, n->getStartBeat().inBeats(), lengthBeats, um);
}

void repeat (te::MidiList& list, const juce::Array<te::MidiNote*>& notes, int count, double interval, juce::UndoManager* um)
{
    struct N { int pitch, vel; double start, length; };
    std::vector<N> source;

    for (auto* n : notes)
        source.push_back ({ n->getNoteNumber(), n->getVelocity(), n->getStartBeat().inBeats(), n->getLengthBeats().inBeats() });

    for (auto& s : source)
        for (int i = 1; i <= count; ++i)
            list.addNote (s.pitch, te::BeatPosition::fromBeats (s.start + interval * i),
                          te::BeatDuration::fromBeats (juce::jmin (s.length, interval)), s.vel, 0, um);
}

void removeOverlaps (const juce::Array<te::MidiNote*>& notes, juce::UndoManager* um)
{
    auto sorted = notes;
    std::sort (sorted.begin(), sorted.end(), [] (auto* a, auto* b)
    {
        if (a->getNoteNumber() != b->getNoteNumber())
            return a->getNoteNumber() < b->getNoteNumber();

        return a->getStartBeat() < b->getStartBeat();
    });

    for (int i = 0; i + 1 < sorted.size(); ++i)
    {
        auto* a = sorted[i];
        auto* b = sorted[i + 1];

        if (a->getNoteNumber() == b->getNoteNumber() && a->getEndBeat() > b->getStartBeat())
            setPos (*a, a->getStartBeat().inBeats(), b->getStartBeat().inBeats() - a->getStartBeat().inBeats(), um);
    }
}

void removeDuplicates (te::MidiList& list, const juce::Array<te::MidiNote*>& notes, juce::UndoManager* um)
{
    juce::Array<te::MidiNote*> toRemove;

    for (int i = 0; i < notes.size(); ++i)
        for (int j = i + 1; j < notes.size(); ++j)
            if (notes[i]->getNoteNumber() == notes[j]->getNoteNumber()
                 && std::abs (notes[i]->getStartBeat().inBeats() - notes[j]->getStartBeat().inBeats()) < 1.0 / 480.0)
                toRemove.addIfNotAlreadyThere (notes[j]);

    for (auto* n : toRemove)
        list.removeNote (*n, um);
}

void split (te::MidiList& list, te::MidiNote& n, double at, juce::UndoManager* um)
{
    auto start = n.getStartBeat().inBeats();
    auto end = n.getEndBeat().inBeats();

    if (at <= start + minLength || at >= end - minLength)
        return;

    auto pitch = n.getNoteNumber();
    auto vel = n.getVelocity();
    setPos (n, start, at - start, um);
    list.addNote (pitch, te::BeatPosition::fromBeats (at), te::BeatDuration::fromBeats (end - at), vel, 0, um);
}

void glue (te::MidiList& list, const juce::Array<te::MidiNote*>& notes, juce::UndoManager* um)
{
    // Agrupa por tono: cada grupo se convierte en una nota que va del primer inicio al último final
    std::map<int, juce::Array<te::MidiNote*>> byPitch;

    for (auto* n : notes)
        byPitch[n->getNoteNumber()].add (n);

    for (auto& [pitch, group] : byPitch)
    {
        if (group.size() < 2)
            continue;

        std::sort (group.begin(), group.end(), [] (auto* a, auto* b) { return a->getStartBeat() < b->getStartBeat(); });

        double end = 0.0;

        for (auto* n : group)
            end = juce::jmax (end, n->getEndBeat().inBeats());

        auto* first = group.getFirst();
        setPos (*first, first->getStartBeat().inBeats(), end - first->getStartBeat().inBeats(), um);

        for (int i = 1; i < group.size(); ++i)
            list.removeNote (*group[i], um);
    }
}

//==============================================================================
const std::vector<Scale>& getScales()
{
    static const std::vector<Scale> scales = {
        { "Major",              { 0, 2, 4, 5, 7, 9, 11 } },
        { "Natural Minor",      { 0, 2, 3, 5, 7, 8, 10 } },
        { "Harmonic Minor",     { 0, 2, 3, 5, 7, 8, 11 } },
        { "Melodic Minor",     { 0, 2, 3, 5, 7, 9, 11 } },
        { "Dorian",             { 0, 2, 3, 5, 7, 9, 10 } },
        { "Phrygian",             { 0, 1, 3, 5, 7, 8, 10 } },
        { "Lydian",              { 0, 2, 4, 6, 7, 9, 11 } },
        { "Mixolydian",          { 0, 2, 4, 5, 7, 9, 10 } },
        { "Locrian",             { 0, 1, 3, 5, 6, 8, 10 } },
        { "Major Pentatonic",  { 0, 2, 4, 7, 9 } },
        { "Minor Pentatonic",  { 0, 3, 5, 7, 10 } },
        { "Blues",              { 0, 3, 5, 6, 7, 10 } },
    };

    return scales;
}

bool isInScale (int pitch, int root, int scaleIndex)
{
    auto& scales = getScales();

    if (! juce::isPositiveAndBelow (scaleIndex, (int) scales.size()) || root < 0)
        return true;

    auto degree = ((pitch - root) % 12 + 12) % 12;
    auto& steps = scales[(size_t) scaleIndex].steps;
    return std::find (steps.begin(), steps.end(), degree) != steps.end();
}

void quantiseToScale (const juce::Array<te::MidiNote*>& notes, int root, int scaleIndex, juce::UndoManager* um)
{
    for (auto* n : notes)
    {
        auto p = n->getNoteNumber();

        if (isInScale (p, root, scaleIndex))
            continue;

        // Busca el tono de la escala más cercano (en caso de empate, hacia abajo)
        for (int d = 1; d < 12; ++d)
        {
            if (p - d >= 0 && isInScale (p - d, root, scaleIndex))     { n->setNoteNumber (p - d, um); break; }
            if (p + d <= 127 && isInScale (p + d, root, scaleIndex))   { n->setNoteNumber (p + d, um); break; }
        }
    }
}

}
