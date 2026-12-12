#include "MidiFunctions.h"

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

}
