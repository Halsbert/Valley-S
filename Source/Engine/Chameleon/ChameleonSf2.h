#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

/*
    Leer SoundFonts (.sf2): un solo archivo con las muestras y los instrumentos. Sin JUCE.

    No hay un segundo camino para tocarlos: cada preset se convierte en un SFZ y sus muestras en WAV, y desde ahí es un instrumento como los demás.
    Se toma lo que decide qué suena y cómo: teclas, fuerza, afinación, bucles, volumen, panorama, envolvente de volumen y grupos que se callan. Las dos
    mitades de una muestra estéreo se juntan. El filtro, los LFO y la envolvente de modulación no: quedan apuntados en ignored.
*/
namespace valley::chameleon
{
    struct Sf2File
    {
        struct Sample { std::string name; size_t left = 0, right = 0; size_t length = 0; int rate = 44100; bool stereo = false; };     // left, right: en muestras, dentro de pcm
        struct Preset { std::string name, sfz; int bank = 0, program = 0; };
        std::vector<Sample> samples;
        std::vector<Preset> presets;
        const uint8_t* pcm = nullptr;                           // 16 bits, primero el byte bajo; apunta a los datos que se dieron
        size_t pcmLength = 0;
        bool ignored = false;
        std::string error;
        int at (size_t i) const                                 { return i < pcmLength ? (int) (int16_t) (uint16_t) (pcm[2 * i] | (pcm[2 * i + 1] << 8)) : 0; }
    };
    /** folder: la carpeta de las muestras, como se escribirá en los SFZ. */
    Sf2File readSf2 (const void* data, size_t size, const std::string& folder);
}
