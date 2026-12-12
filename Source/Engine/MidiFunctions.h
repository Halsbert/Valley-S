#pragma once

#include "Common.h"

namespace valley
{
    /**
        Funciones MIDI al estilo del menú «Funciones» del piano roll de Logic.

        Todas trabajan sobre una lista de notas de un clip (posiciones en tiempos
        relativos al clip) y aceptan un UndoManager para poder deshacerlas.
    */
    namespace MidiFunctions
    {
        constexpr double ticksPerBeat = 960.0;   // resolución de Logic

        /** Ajusta el inicio (y opcionalmente el final) a la rejilla.
            @param strength  0..1 (1 = ajuste total, como «Q-Strength» de Logic) */
        void quantise (const juce::Array<te::MidiNote*>&, double gridBeats, double strength, bool quantiseEnds, juce::UndoManager*);

        /** Desordena un poco posición, velocidad y duración, como «Humanizar» de Logic. */
        void humanise (const juce::Array<te::MidiNote*>&, double positionTicks, int velocityRange, double lengthTicks,
                       juce::UndoManager*, juce::Random&);

        void transpose (const juce::Array<te::MidiNote*>&, int semitones, juce::UndoManager*);

        void setVelocity (const juce::Array<te::MidiNote*>&, int velocity, juce::UndoManager*);
        void addVelocity (const juce::Array<te::MidiNote*>&, int amount, juce::UndoManager*);
        void scaleVelocity (const juce::Array<te::MidiNote*>&, double percent, juce::UndoManager*);

        /** Alarga cada nota hasta el inicio de la siguiente. */
        void legato (const juce::Array<te::MidiNote*>&, juce::UndoManager*);

        /** Da la vuelta a las notas en el tiempo (la última pasa a ser la primera). */
        void reverse (const juce::Array<te::MidiNote*>&, juce::UndoManager*);

        /** Cambia la duración de todas las notas a un valor fijo (en tiempos). */
        void setLength (const juce::Array<te::MidiNote*>&, double lengthBeats, juce::UndoManager*);

        /** Repite cada nota @p count veces, separadas @p intervalBeats (Note Repeat de Logic). */
        void repeat (te::MidiList&, const juce::Array<te::MidiNote*>&, int count, double intervalBeats, juce::UndoManager*);

        /** Recorta las notas del mismo tono que se pisan. */
        void removeOverlaps (const juce::Array<te::MidiNote*>&, juce::UndoManager*);

        /** Borra las notas repetidas (mismo tono y misma posición). */
        void removeDuplicates (te::MidiList&, const juce::Array<te::MidiNote*>&, juce::UndoManager*);

        /** Parte una nota en dos en la posición dada (tiempos relativos al clip). */
        void split (te::MidiList&, te::MidiNote&, double atBeat, juce::UndoManager*);

        /** Une las notas del mismo tono en una sola (herramienta pegamento). */
        void glue (te::MidiList&, const juce::Array<te::MidiNote*>&, juce::UndoManager*);

        //==============================================================================
        // Escalas
        struct Scale { const char* name; std::vector<int> steps; };
        const std::vector<Scale>& getScales();

        /** true si el tono pertenece a la escala (raíz 0..11). */
        bool isInScale (int pitch, int root, int scaleIndex);

        /** Lleva cada nota al tono más cercano de la escala (Scale Quantize de Logic). */
        void quantiseToScale (const juce::Array<te::MidiNote*>&, int root, int scaleIndex, juce::UndoManager*);
    }
}
