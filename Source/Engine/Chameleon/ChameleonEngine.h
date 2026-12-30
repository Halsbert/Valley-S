#pragma once

#include "ChameleonMap.h"
#include "ChameleonParams.h"

#include <array>
#include <atomic>
#include <cstdint>

/*
    El motor de Chameleon: hasta 64 voces que leen muestras, cada una con sus tres envolventes, sus dos LFO, su filtro y la matriz. Sin JUCE.

    Las muestras se leen con un seno cardinal de 32 puntos, y al subirlas de tono se quita antes lo que no cabría. Una nota en su tecla, con la tarjeta a la misma
    frecuencia, sale igual que la muestra, bit a bit antes de la ganancia.
    Lo que se mueve (envolventes de filtro, LFO, matriz) se calcula cada 32 muestras de un reloj común: el resultado no depende del tamaño del bloque.
*/
namespace valley::chameleon
{
    struct Midi
    {
        enum Type { noteOn, noteOff, bend, slide, press, notePress, wheel, expression, sustain, allNotesOff, allSoundOff, tryZone, stopTrying };      // tryZone: note es el número de la zona
        Type type = noteOn;
        int position = 0, channel = 1, note = 0;
        float value = 0;
    };

    struct Transport
    {
        double bpm = 120, beat = 0;                 // beat: dónde empieza el bloque
        bool playing = false;
    };

    /** Lo que se dibuja: lo escribe el audio y lo lee la pantalla. */
    struct Display
    {
        static constexpr int maxHeads = 24;
        struct Head { std::atomic<int> zone { -1 }; std::atomic<float> position { 0 }, level { 0 }; };      // position, en muestras de la original
        std::array<Head, maxHeads> heads;
        std::atomic<int> numVoices { 0 }, lastNote { -1 }, switchNow { -1 }, lastZone { -1 };                // lastZone: la que ha sonado con la última nota
        std::atomic<float> lastVelocity { 0 }, lfo[numLfos] {}, cutoff { 0 }, peak { 0 }, wheel { 0 };      // wheel: la rueda, en el canal en que más subida está
        std::atomic<uint64_t> keys[2] {};                                                                   // las teclas pulsadas
        std::atomic<unsigned> strikes { 0 };                                                                // cuántas notas han empezado
    };

    class Engine
    {
    public:
        static constexpr int maxVoices = 64, spare = 16, chunk = 32, maxLayers = 16, numTaps = 32;

        Engine();
        void prepare (double sampleRate);
        void reset();
        /** Hilo de audio. Lo que suena sigue con lo suyo; si la zona sigue ahí con la misma muestra, coge lo nuevo: afinación, bucle, final, ganancia… */
        void setMap (const Map*);
        const Map* getMap() const               { return map; }

        void handle (const Midi&, const float* params);
        /** L y R llegan en silencio. */
        void render (float* L, float* R, int n, const float* params, const Transport&);
        void publish (Display&);
        int getNumVoices() const;
        bool isSilent() const;

        // ── Para dibujar y para las pruebas
        static float lfoWave (int shape, double phase);
        /** Lo que deja pasar el filtro en esa frecuencia, en dB. */
        static float filterGain (int type, float hz, float cutoffHz, float resonance);
        /** Lee una muestra en un punto cualquiera, subida step veces. */
        static float read (const Sample&, int channel, double position, double step);

    private:
        static constexpr int trying = 0;                            // el canal de lo que se escucha desde la ventana: ninguno de verdad
        struct Envelope
        {
            enum Stage { off, attack, hold, decay, release };
            Stage stage = off;
            float level = 0, goal = 0, rise = 0, fall = 0, drop = 0;
            int held = 0;
        };
        struct Voice
        {
            bool on = false, released = false, looped = false, pedal = false, natural = false;
            const Sample* sample = nullptr;
            Zone zone;
            int index = -1;                                         // su sitio en el mapa (−1: ya no está)
            float alike = 0;
            double position = 0, step = 1, stepMove = 0;
            int direction = 1;
            int note = 60, channel = 1;
            uint64_t age = 0;
            float velocity = 1, random = 0, gain = 1;               // gain: la de la zona, la fuerza y los cruces
            float pitch = 60, pitchGoal = 60;                       // la nota, con el Glide
            Envelope amp, filter, mod;
            float fade = 1, fadeStep = 0;                           // al robarla o callarla
            int entering = 0;
            double lfoPhase[numLfos] {}, lfoTime = 0;
            float lfoValue[numLfos] {};
            uint32_t rng = 1;
            // Lo que va en línea recta hasta el final del tramo: el corte, la k de cada etapa, la mezcla de cada una y el nivel de cada lado
            static constexpr int numSmooth = 11;
            float smooth[numSmooth] {}, goal[numSmooth] {}, move[numSmooth] {};
            double stepGoal = 1;
            float state[2][2][2] {};                                // [etapa][canal][memoria]
            bool stage[2] {}, passed = false, over = false;         // passed: ya ha salido del bucle
            int ended = -1;                                         // en qué muestra del trozo se ha acabado
            int level = 0, cut = 0, kind = -1, turn = 0;            // kind y turn: el tipo de filtro, y lo que queda para acabar de cambiarlo
            // Al ligar dos muestras: lo que queda de cruce, lo que dura, cuánto se parecen, y si es la que se va
            int crossLeft = 0, crossLength = 0;
            float alikeNext = 0;
            bool leaving = false;
            /** Suena de verdad: ni se está callando ni se está yendo. */
            bool stays() const                                      { return on && fadeStep <= 0 && ! leaving; }
        };
        /** De qué voz viene una nota ligada, y cómo. */
        struct Tie { const Voice* from = nullptr; int length = 0; float attack = 0; bool slides = false; float alike = 0; };
        struct Held { int note = 0, channel = 1; float velocity = 0; };

        void noteOn (int note, int channel, float velocity, const float* p);
        void noteOff (int note, int channel, const float* p);
        void releaseVoices (int note, int channel, const float* p);
        int startLayers (int note, int channel, float velocity, Trigger, float glideFrom, const float* p, Tie* tie = nullptr);
        void begin (int index, int note, int channel, float velocity, Trigger, float glideFrom, const float* p, float random, uint32_t seed, Tie*);
        void tryZone (int index, float velocity, const float* p);
        void join (Voice&, Tie&);
        Voice& split (Voice&, int length);
        void shape (Voice&, const float* p) const;
        bool lasts (const Voice&, int note) const;
        float crossing (const Voice&) const;
        Voice* freeVoice();
        void stop (Voice&);
        void silence (Voice&, float seconds);
        void control (Voice&, const float* p, int left, bool first);
        void renderVoice (Voice&, float* L, float* R, int n);
        void fetch (Voice&, float* L, float* R, int n);
        void setEnvelope (Envelope&, float a, float h, float d, float s, float r, double rate) const;
        static float next (Envelope&);
        void leave (Envelope&) const;
        void tick (const float* p);

        const Map* map = nullptr;
        double rate = 48000;
        std::array<Voice, maxVoices + spare> voices;
        std::array<Held, 128> stack;                                // las notas pulsadas, para Mono y Legato
        int numHeld = 0;
        std::array<bool, 128 * 16> down {}, sounding {};            // pulsadas de verdad, y las que aguanta el pedal
        std::array<float, 128 * 16> struck {};                      // con qué fuerza
        std::array<int64_t, 128 * 16> struckAt {};                  // y cuándo
        int64_t elapsed = 0;
        std::array<bool, 16> pedal {};
        std::array<float, 17> bend {}, wheel {}, press {}, slide {}, expression {};
        std::array<float, 128> notePress {};
        uint64_t clock = 0;
        int inChunk = 0;                                            // por dónde va el tramo de 32
        double freePhase[numLfos] {};
        float freeTo[numLfos] {};
        uint32_t rng = 0x2545f491;
        Transport transport;
        double beatNow = 0;
        int lastNote = -1, switchNow = -1, lastZone = -1;
        float lastVelocity = 0, peak = 0, seenCutoff = 0;
        unsigned strikes = 0;
        float out = 1, outGoal = -1, outMove = 0;                   // Volume
        std::array<float, 13> seenShape {};                         // las envolventes con las que suena lo que suena
    };
}
