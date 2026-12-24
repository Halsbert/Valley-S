#pragma once

#include "Common.h"

/*
    Audio que se arrastra a un instrumento (Kickopotamus, Suricaja o Grillo): el trozo de un clip del arreglo tal
    como suena (recortado, con su warp, su ganancia y sus fundidos) o un archivo de Windows.

    El trozo de un clip se calcula en un proyecto temporal con una copia de ese clip: el proyecto no cambia, no se
    para la reproducción y da igual que la pista esté silenciada o lleve efectos (los efectos no van en el trozo).
*/
namespace valley
{
    struct AudioPiece
    {
        juce::String name;
        std::vector<float> left, right;                  // right vacío: mono
        double sampleRate = 0;

        int length() const              { return (int) left.size(); }
        bool isEmpty() const            { return left.empty(); }
        double seconds() const          { return sampleRate > 0 ? length() / sampleRate : 0.0; }
        /** Identificador que sale del propio audio: el mismo trozo no se guarda dos veces. */
        juce::String makeId() const;
    };

    namespace clipaudio
    {
        /** Solo los clips de audio; de un clip MIDI no hay nada que sacar. */
        bool canRead (te::Clip*);
        /** Lo que se ve del clip, como mucho maxSeconds (0: entero). */
        bool readClip (te::Clip&, AudioPiece&, double maxSeconds = 0);
        bool readFile (const juce::File&, AudioPiece&, double maxSeconds = 0);

        /** Guarda en WAV de 32 bits en coma flotante: exactamente lo que suena. */
        bool writeWav (const juce::File&, const std::vector<float>& left, const std::vector<float>& right, double sampleRate);
        /** Lee un WAV nuestro sin los valores no válidos que pueda traer si está dañado. */
        bool readWav (const juce::File&, std::vector<float>& left, std::vector<float>& right, double& sampleRate);
    }
}
