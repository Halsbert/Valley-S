#pragma once

#include "GraniteParams.h"

#include <atomic>
#include <memory>
#include <vector>

/*
    El motor de Granite: ocho voces de granos, cada una con sus dos envolventes, su LFO estéreo y su filtro doble.
    No depende de JUCE ni de Tracktion, así que las pruebas pueden llamarlo tal cual. En el hilo de audio no pide memoria.
*/
namespace valley::granite
{
    /** Una muestra lista para los granos: versiones a mitad, cuarta… de frecuencia, para subir octavas sin aliasing. */
    struct Sound
    {
        static constexpr int numLevels = 5, pad = 4;
        struct Level { std::vector<float> data[2]; int length = 0; };
        std::array<Level, numLevels> levels;
        bool stereo = false;
        int length = 0;
        double sampleRate = 48000.0;

        double seconds() const          { return length / sampleRate; }
        /** Normaliza a 0 dB (como Granulator) y calcula las versiones. right vacío: mono. */
        static std::unique_ptr<Sound> make (const std::vector<float>& left, const std::vector<float>& right, double sampleRate);
    };

    struct Midi
    {
        enum Type { noteOn, noteOff, bend, slide, press, notePress, wheel, sustain, allNotesOff, allSoundOff };
        Type type = noteOn;
        int position = 0, channel = 1, note = 0;
        float value = 0;
    };

    /** Lo que se dibuja. Lo escribe el audio y lo lee la pantalla. */
    struct Display
    {
        static constexpr int maxGrains = 64;
        struct Grain { std::atomic<float> start { 0 }, end { 0 }, phase { 0 }, level { 0 }; std::atomic<int> channel { 0 }; };
        std::array<Grain, maxGrains> grains;
        std::atomic<int> numGrains { 0 }, numVoices { 0 };
        std::atomic<float> position { 0 }, env1 { 0 }, env2 { 0 }, lfoPhase { 0 }, lfoLeft { 0 }, lfoRight { 0 }, cutoff { 0 };
        std::atomic<int> stage1 { -1 }, stage2 { -1 };          // −1 nada, 0 A, 1 D, 2 S, 3 R
        std::atomic<float> time1 { 0 }, time2 { 0 };            // lo andado de esa parte (0–1)
        std::atomic<unsigned> frame { 0 };
    };

    class Engine
    {
    public:
        static constexpr int numVoices = 8;

        void prepare (double sampleRate);
        /** Todo en silencio, como recién puesto (también el azar: dos exportaciones suenan igual). */
        void reset();
        void setSound (const Sound*);       // hilo de audio: los granos que sonaban se cortan
        const Sound* getSound() const       { return sound; }

        void handle (const Midi&, const float* params);
        /** Suma n muestras a L y R. */
        void render (float* L, float* R, int n, const float* params, double bpm);
        bool isSilent() const               { return active == 0; }
        void publish (Display&) const;

        /** La forma de un grano (0–1 en los dos ejes): la usa también el dibujo. */
        static float window (int mode, float shape, float t, float lengthSamples);
        static float lfoWave (int shape, double phase);         // sin las tres formas al azar

    private:
        struct Rng
        {
            uint32_t s = 0x9e3779b9u;
            float uni()                     { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (s >> 8) * (1.0f / 16777216.0f); }
            float bi()                      { return 2.0f * uni() - 1.0f; }
        };

        struct Grain
        {
            bool on = false, backwards = false;
            int channel = 0, level = 0, age = 0, length = 1, fadeIn = 1, fadeOut = 1;
            double position = 0, detune = 1;            // en muestras de la original
            float gain = 1, shape = 0.5f, size = 0, from = 0;
        };

        struct Envelope
        {
            int stage = -1;
            float value = 0, from = 0;
            double time = 0;
            void start()                    { stage = 0; time = 0; from = value; }
            void release()                  { if (stage >= 0 && stage < 3) { stage = 3; time = 0; from = value; } }
            float advance (double seconds, double a, double d, float s, double r);
        };

        struct Svf { float a = 0, b = 0; };
        struct Coefficients { float g = 0, k = 1, a1 = 1, a2 = 0, a3 = 0; };

        struct Voice
        {
            bool on = false, held = false, sustained = false, latched = false, dying = false;
            int note = 60, channel = 1;
            uint64_t order = 0;
            float kill = 1;
            std::array<float, numSources> source {}, target {};     // las que no cambian solas: con Glide van hacia target
            double pitchNote = 60;
            Envelope amp, second;
            double lfoPhase = 0, scan = 0, scanSpeed = 0;      // scan, en segundos desde Position
            int left = 0;                                           // lo que queda del trozo en curso
            float held1[2] {}, held2[2] {}, walk[2] {}, walkSpeed[2] {}, lfoOut[2] {};
            double wait[2] {};                                      // muestras hasta el siguiente grano de cada canal
            std::array<Grain, 56> grains;
            int numGrains = 0;
            Svf filters[2][2];
            Coefficients coefficients[2][2];
            float gain[2] {}, step[2] {};                           // la ganancia de cada canal, en línea recta en cada trozo
            double speed[2] { 1, 1 };
            Rng rng;
            float cutoff = 0, place = 0;
        };

        struct Channel { float bend = 0, slide = 0, press = 0, wheel = 0; bool pedal = false; };
        struct Key { int note = 0, channel = 1; float velocity = 0; };

        template <typename Fn> void each (int channel, Fn&&);
        void start (const Key&, const float* params, bool legato);
        void release (Voice&);
        void noteOff (int note, int channel, const float* params);
        void controlVoice (Voice&, int n, const float* params, double bpm);
        void startGrain (Voice&, int channel, const float* params, const std::array<double, numMains>& now, int lateness);
        void renderVoice (Voice&, float* L, float* R, int n, const float* params);

        const Sound* sound = nullptr;
        double rate = 48000;
        std::array<Voice, numVoices + 4> voices;                    // cuatro de más, para las que se apagan al robarlas
        std::array<Channel, 17> channels;
        std::array<Key, 64> keys;                                   // las teclas pulsadas, para Mono y Hold
        int numKeys = 0, active = 0;
        uint64_t counter = 0, clock = 0;
        uint32_t seeds = 1;
        std::array<float, 1025> hann {};
    };
}
