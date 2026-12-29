#pragma once

#include "OriginOscillator.h"

#include <atomic>
#include <cstdint>

/*
    El motor de ORIGIN 2. No depende de JUCE ni de Tracktion: las pruebas lo llaman tal cual (Tests/Origin/motor_test.cpp).

    Cada voz va entera al doble de la frecuencia (o al cuádruple): osciladores, filtro y saturación. Se suman las voces y se baja
    una sola vez con un filtro de media banda. Los moduladores se calculan cada 16 muestras de cada voz y todo lo que mueven va
    en línea recta hasta el siguiente cálculo, así que el sonido no depende del tamaño de bloque. En el hilo de audio no se pide memoria.

    Un oscilador se puede modular con otro, con el sub o consigo mismo. Se calculan por orden: primero el que modula. Si se modulan en
    círculo no hay un primero, así que esos van muestra a muestra: el que va antes en el abecedario oye al otro con una muestra de retardo
    (10 µs a 48 kHz) y el que se modula a sí mismo, la media de sus dos últimas, que es lo que evita que se dispare.
*/
namespace valley::origin2
{
    struct Midi
    {
        enum Type { noteOn, noteOff, bend, slide, press, notePress, wheel, sustain, allNotesOff, allSoundOff };
        Type type = noteOn;
        int position = 0, channel = 1, note = 0;
        float value = 0;

        /** De los bytes de un mensaje MIDI. false si no es de los que se usan. */
        static bool read (const uint8_t* data, int size, int position, Midi&);
    };

    /** Tempo y sitio de la canción, para los LFO que van con ella. */
    struct Clock { double bpm = 120.0, beat = 0.0; bool playing = false; };

    /** Lo que se dibuja: lo escribe el audio y lo lee la ventana, sin esperarse. Es la voz tocada más tarde. */
    struct Display
    {
        std::atomic<float> lfoPhase[numLfos] {}, lfoValue[numLfos] {}, envLevel[numEnvs] {}, envTime[numEnvs] {}, position[numOscs] {}, cutoff { 0 };
        std::atomic<float> offset[numDests] {};                 // cuánto mueve la matriz cada destino, en recorrido de mando
        std::atomic<int> envStage[numEnvs] {}, voices { 0 }, limit { 16 };      // limit: las voces que caben con este unison
        struct Grain { std::atomic<float> place { 0 }, size { 0 }; } grains[numOscs][maxGrains];
        std::atomic<uint32_t> keys[4] {};                       // las notas que suenan, un bit cada una
        std::atomic<float> bend { 0 }, wheel { 0 };
        std::atomic<unsigned> frame { 0 }, notes { 0 };         // notes: cuántas han llegado (la luz de MIDI)
    };

    /** Una envolvente con memoria: vuelva a empezar cuando vuelva, sale del nivel que tenga. */
    struct Envelope
    {
        enum Stage { off = -1, attack, decay, sustain, release };
        int stage = off;
        float level = 0, from = 0, time = 0;                    // time: lo andado de la parte (0–1)

        void start (float attackCurve)      { stage = attack; time = unbend (level, attackCurve); }
        void stop()                         { if (stage != off && stage != release) { stage = release; from = level; time = 0; } }
        float advance (float seconds, const float* p);          // p: los siete parámetros, seguidos
        /** De 0 a 1 con la curva pedida (−100 a 100): positiva, deprisa al principio. */
        static float bend (float t, float curve);
        static float unbend (float y, float curve);
    };

    /** Baja de 2x a 1x en estéreo: −119 dB desde 25,7 kHz y plano hasta 20 (a 48 kHz). */
    struct HalfBand
    {
        f4 memory[6] {};
        /** older y newer: { izquierda, derecha } de las dos muestras altas. */
        void run (const float* older, const float* newer, float* out);
        void reset()                        { for (auto& m : memory) m = f4 (0.0f); }
    };
    /** De 4x a 2x: más corto, que lo que quede lo quita el siguiente. */
    struct ShortHalfBand
    {
        f4 memory[3] {};
        void run (const float* older, const float* newer, float* out);
        void reset()                        { for (auto& m : memory) m = f4 (0.0f); }
    };

    class Engine
    {
    public:
        static constexpr int numVoices = 16, numDying = 4, period = 16, segment = 32, maxOver = 4;

        void prepare (double sampleRate);
        /** Todo en silencio, como recién puesto (también el azar: dos exportaciones suenan igual). */
        void reset();
        /** 2 o 4 veces la frecuencia de muestreo, con el audio parado. */
        void setOversampling (int);
        /** Lo mismo, tocando (hilo de audio): apaga lo que suena en 5 ms y cambia. */
        void requestOversampling (int factor)                   { wantedOver = factor >= 4 ? 4 : 2; }
        int getOversampling() const                             { return over; }
        /** La tabla de un oscilador (hilo de audio). Lo que suena pasa de una a otra en 10 ms: la anterior tiene que seguir viva. */
        void setTable (int oscillator, const Table*);
        const Table* getTable (int oscillator) const            { return tables[(size_t) oscillator]; }
        /** El audio de los granos de un oscilador. Lo que suena se apaga en 5 ms y sigue con la nueva; usesTexture dice si alguna voz lee aún de esa. */
        void setTexture (int oscillator, const Texture* t)      { textures[(size_t) oscillator] = t; }
        const Texture* getTexture (int oscillator) const        { return textures[(size_t) oscillator]; }
        bool usesTexture (const Texture*) const;

        void handle (const Midi&, const float* params);
        /** Suma n muestras a L y R. */
        void render (float* L, float* R, int n, const float* params, const Clock&);
        bool isSilent() const                                   { return active == 0 && tail <= 0; }
        void publish (Display&) const;

        /** Un LFO en esa fase (−1 a 1). Los dos al azar no salen de aquí. */
        static float lfoWave (int shape, double phase);
        /** Respuesta del filtro en dB, para la curva de la ventana: la calculada, sin la saturación. */
        static float filterGain (int model, float hz, float cutoffHz, float resonance, float mix);

    private:
        /** Ciclos andados, sin quitar los enteros: el azar de cada uno sale de su número, así que se repite igual. */
        struct LfoState { double phase = 0; uint32_t seed = 1; float value = 0; };

        /** Un paseo lento que siempre vuelve: cada tramo deshace el anterior, así que su media es cero. */
        struct Wander
        {
            float from = 0, to = 0, before = 0, at = 1, length = 0.5f;
            Rng rng;
            float advance (float seconds);
        };

        struct Voice
        {
            bool on = false, held = false, sustained = false, dying = false, ending = false, fresh = true;
            int note = 60, channel = 1, clock = 0;              // clock: muestras desde el último cálculo
            uint64_t order = 0;
            float velocity = 1, press = 0, random = 0, kill = 1, level = 0;    // level: la envolvente 1, sin esquinas
            double pitch = 60, glideFrom = 60;                  // en semitonos
            float glideTime = 1;                                // lo andado (0–1)
            std::array<Envelope, numEnvs> envs;
            std::array<LfoState, numLfos> lfos;
            std::array<Oscillator, numOscs> oscs;
            std::array<std::array<float, 2>, numModSources> heard {};           // las dos últimas muestras de cada señal que modula
            uint32_t subPhase = 0, subInc = 0, subNextInc = 0;
            int32_t subTurn = 0;
            float subOn = 0, subLoud = 1, filterOn = 0;
            Ramp subGiven;
            std::array<Wander, numOscs + 1> wander;     // Drift: uno por oscilador y otro para el corte
            std::array<float, 4> vary {};               // Variance: nivel, ataque, brillo y fase de esta nota
            Ramp sub, amp, g, feedback, damping, drive, wet, dry;       // feedback: del ladder; damping: del SVF
            struct Filter { float s[4][2] {}, y[5][2] {}, x[2] {}; } filters[2];     // el de ahora y el que se está yendo
            std::array<float, numDests> offset {};
            Rng rng;
        };

        /** Las señales de una voz en un trozo, ya al doble de frecuencia: lo que va al filtro, lo que no y lo que se mueve. */
        struct Lane
        {
            static constexpr int size = segment * maxOver + 8;
            alignas (16) float L[size], R[size], directL[size], directR[size], g[size], feedback[size], damping[size], drive[size], wet[size], dry[size], amp[size], outL[size], outR[size];
        };

        struct Channel { float bend = 0, slide = 0, press = 0, wheel = 0; bool pedal = false; };
        struct Key { int note = 0, channel = 1; float velocity = 0; };
        struct Slot { int source = 0, dest = 0; float amount = 0; };
        /** Lo que sale de los mandos sin la matriz: se calcula una vez por llamada, no por voz. */
        struct Base
        {
            struct Osc { float ratio = 1, position = 0, left = 0, right = 0; };
            std::array<Osc, numOscs> oscs {};
            float sub = 0;
            std::array<float, numDests> knob {};                // valor de cada destino tocado, en recorrido de mando
        };

        void begin (const float* params, const Clock&);
        void measure (const float* params, Base&) const;
        /** Un origen que es igual para todas las notas; 0 si es de cada una. */
        float common (int source, const float* params) const;
        /** Los mandos que suben y bajan el nivel van con 4 ms de más: un movimiento no deja esquinas que suenen a clic. */
        void glideParams (float* now, float seconds, float* middle = nullptr) const;
        void renderSegment (float* L, float* R, int n, const float* params);
        void fill (Voice&, Lane&, int n, const float* params);
        void oscillators (Voice&, Lane&, int at, int count, int k, float (*signals)[Oscillator::room + 2], const Leader& sub);
        void planOscillators (const float* params);
        bool idle (const Voice&, int oscillator) const;
        void control (Voice&, const float* params, int offset);
        void aim (Voice&, const float* params, int offset, float seconds, bool jump);
        static void ladder (Voice::Filter&, Voice::Filter&, Lane&, Lane&, const float* taps, int count);
        static void svf (Voice::Filter&, Voice::Filter&, Lane&, Lane&, int model, int count);
        void runFilter (int model, int which, Voice&, Voice&, Lane&, Lane&, int count);
        void silence (Lane&, int from, int to) const;
        float valueOf (int dest, float param, const Voice& v, const Base& b) const
        {
            return touched[(size_t) dest] ? ranges[(size_t) dest].from (b.knob[(size_t) dest] + v.offset[(size_t) dest]) : param;
        }
        static void pan (float amount, float gain, float& left, float& right);
        float lfoValue (int index, const LfoState&, const float* params) const;
        double lfoRate (int index, const float* params, float offset) const;    // ciclos por muestra

        /** Lo que cuesta una nota, en lecturas de tabla, y lo que cuestan todas las que suenan. */
        float costOf (int note) const                           { return costFixed + costPerHz * pitchToHz ((float) note); }
        float load() const;
        /** A quién se le quita la voz: a la más floja de las que ya se han soltado o, si no hay, a la más antigua. */
        Voice* weakest();
        Voice* newest();
        Voice& allocate (int note, const float* params);
        void steal (Voice&);
        static void fadeOut (Voice&);
        void start (const Key&, const float* params, bool fromHeld);
        void release (Voice&);
        void releaseKey (int note, int channel, const float* params);
        void dropKey (int note, int channel);

        double rate = 48000, bpm = 120;
        int over = 2, wantedOver = 2, active = 0, tail = 0;
        std::array<const Table*, numOscs> tables {};
        std::array<const Texture*, numOscs> textures {};

        // Quién modula a quién (se mira una vez por llamada)
        std::array<OscPlan, numOscs> plans;
        std::array<OscPlan::Structure, numOscs> was {};         // lo de antes de un cambio, mientras se apaga
        std::array<int, numOscs> settling {};
        int upstream[numOscs] {}, circle[numOscs] {}, downstream[numOscs] {}, numUpstream = 0, numCircle = 0, numDownstream = 0;
        bool subFeeds = false, subHeard = true, plansPending = true;
        int limit = numVoices;
        float costFixed = 6, costPerHz = 0;
        std::array<Voice, numVoices + numDying> voices;         // las de más son para apagar las robadas
        std::array<Channel, 17> channels;
        std::array<Key, 64> keys;
        int numKeys = 0;
        double lastPitch = 60;
        uint64_t counter = 0;
        uint32_t seeds = 1;
        unsigned notes = 0;

        std::array<Slot, numRoutes> slots;
        int numSlots = 0;
        std::array<bool, numDests> touched {};
        std::array<bool, numSources> used {};
        std::array<Range, numDests> ranges {};
        Base base;
        std::array<float, numParams> lately {}, ahead {};       // por dónde van los mandos que se mueven despacio, y el paso de en medio
        bool gliding = false, fresh = true;
        std::array<LfoState, numLfos> freeLfos;                 // los que van por su cuenta o con la canción
        std::array<float, numLfos> freeOffset {};               // lo que la matriz mueve su Rate
        struct { float velocity = 1, note = 0, random = 0; int channel = 1; } latest;       // la última nota tocada
        int model = 0, oldModel = 0;
        float modelFade = 1;                                    // al cambiar de filtro suenan los dos 10 ms

        std::array<Lane, 2> lanes;
        Voice nobody;                                           // para emparejar la última voz cuando son impares
        alignas (16) std::array<float, segment * maxOver + 8> busL {}, busR {};
        HalfBand down;
        ShortHalfBand first;
        float dcL = 0, dcR = 0, outGain = 1, peak = 0;
        int peakHold = 0;
    };
}
