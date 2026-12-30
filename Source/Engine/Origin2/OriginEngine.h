#pragma once

#include "OriginFilter.h"
#include "OriginFx.h"
#include "OriginLfo.h"

#include <atomic>
#include <cstdint>
#include <cstdlib>

/*
    El motor de ORIGIN. No depende de JUCE ni de Tracktion: las pruebas lo llaman tal cual (Tests/Origin/motor_test.cpp).

    Cada voz va entera al doble de la frecuencia (o al cuádruple), y sus filtros y su saturación, al doble de eso (OriginFilter.h). Se
    suman las voces y se baja una sola vez con filtros de media banda. Los moduladores se calculan cada 16 muestras de cada voz y todo lo que mueven va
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
        std::atomic<float> lfoPhase[numLfos] {}, lfoValue[numLfos] {}, envLevel[numEnvs] {}, envTime[numEnvs] {}, position[numOscs] {}, cutoff[numFilters] {};
        std::atomic<float> satTrim { 0 }, satLevel { 0 };       // en dB, lo que el Auto le quita a la saturación, y el nivel eficaz con el que se llega a su curva
        std::atomic<float> offset[numDests] {};                 // cuánto mueve la matriz cada destino, en recorrido de mando
        std::atomic<int> envStage[numEnvs] {}, voices { 0 }, limit { 16 };      // limit: las voces que caben con este unison
        struct Grain { std::atomic<float> place { 0 }, size { 0 }; } grains[numOscs][maxGrains];
        std::atomic<uint32_t> keys[4] {};                       // las notas que suenan, un bit cada una
        std::atomic<float> bend { 0 }, wheel { 0 };
        std::atomic<float> seqPlace { 0 }, seqValue { 0 }, follower { 0 };     // seqPlace: pasos andados desde el primero
        FxView fx;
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
        /** Muestras que tarda en salir una nota, a cualquier calidad y con cualquier cosa encendida: 6 de los filtros, 3,25 de la última bajada y las de los efectos. */
        static constexpr int latency = 9 + Rack::latency;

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
        bool isSilent() const                                   { return active == 0 && tail <= 0 && rack.isSilent(); }
        /** La forma dibujada de un LFO. Desde el hilo de la ventana. */
        void setCurve (int l, const LfoCurve& c)                { curveBoxes[(size_t) l].write (c); }
        /** Lo dibujado para un filtro (el modelo Drawn). */
        void setDrawing (int f, const FilterDrawing& d)         { drawingBoxes[(size_t) f].write (d); }
        void publish (Display&, const float* params) const;

        /** Los efectos de fuera, metidos en la cadena (Rack::setGuests). Hilo de audio. */
        void setGuests (GuestList* g)                           { rack.setGuests (g); }
        bool usesGuests (const GuestList* g) const              { return rack.uses (g); }
        /** Con el audio parado: se olvida de todos. */
        void dropGuests()                                       { rack.dropGuests(); }
        /** Por dónde va el bloque de la tarjeta: para que sepan la hora de la canción. */
        void setPlace (int samples)                             { place = samples; }

        /** Un LFO en esa fase (−1 a 1). Los dos al azar no salen de aquí. */
        static float lfoWave (int shape, double phase);
        /** El secuenciador en ese sitio (en pasos), con su Swing y su Glide. */
        static float stepValue (double place, const float* params)  { return seqValue (place, params); }

    private:
        enum Way { toFirst, toSecond, straightOut, numWays };
        /** Ciclos andados, sin quitar los enteros: el azar de cada uno sale de su número, así que se repite igual. */
        struct LfoState { double phase = 0; uint32_t seed = 1; float value = 0, age = 0; };        // age: segundos desde que empezó la nota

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
            float subOn = 0, subLoud = 1;
            Ramp subGiven;
            std::array<Wander, numOscs + 1> wander;     // Drift: uno por oscilador y otro para el corte
            std::array<float, 4> vary {};               // Variance: nivel, ataque, brillo y fase de esta nota
            Ramp sub;
            // Por dónde va cada fuente (0–1 a cada filtro y directo): al cambiarla se cruza en 10 ms
            std::array<std::array<float, numWays>, numModSources> sent {};
            std::array<std::array<Ramp, numWays>, numModSources> send;
            // Los filtros y la saturación
            std::array<float, numFilters> filterOn {};
            float serial = 1, satOn = 0, autoTrim = 1, warm = 1, folding = 0;
            ChainMoves moves = ChainMoves::quiet();
            ChainMemory<Chain::Stereo> chain {};
            std::array<Tuning, numFilters> tuned {};    // lo último que se le pidió a cada filtro
            std::array<float, numFilters> leaving {};   // el Morph del modelo que se está yendo: el mando ya dice otra cosa
            std::array<CombLine, numFilters> lines;     // de quién es cada una no cambia al empezar una nota: la voz robada y la nueva se las cambian
            std::array<float, numFilters> hollow {};    // Comb: cuánto tiene del de signo cambiado
            int idleSecond = 1000;                      // muestras desde lo último que entró directamente en el filtro 2
            float expected = 0, power = 0;              // la potencia que se espera en la saturación, según los mandos, y la medida
            float trimmed = 0, reach = 0;               // para dibujarla: lo que ajusta el Auto, en dB, y el nivel eficaz con el que llega a la curva
            std::array<Chain::Stereo, 4> heat {};       // la suma de cada uno de los últimos tramos, para medirla
            int ticks = 0, hot = 0;                     // los tramos desde el principio, y los que lleva encendida la saturación
            std::array<float, numDests> offset {};
            std::array<float, numSources> src {};       // lo que vale cada origen ahora mismo
            double seqPlace = 0;
            Rng rng;
        };

        /** Las señales de una voz en un trozo, a la frecuencia de los osciladores: lo que va a cada filtro y lo que no pasa por ellos. Y sus mandos, por tramos. */
        struct Lane
        {
            static constexpr int size = segment * maxOver + 8;
            alignas (16) float way[numWays][2][size];
            struct Part { int from = 0, to = 0, tick = 0; float k = 0; ChainMoves moves; };
            std::array<Part, 5> parts;                  // un trozo pisa tres tramos como mucho; y el resto, si la voz se acaba
            int numParts = 0;
            bool used[numWays] {};
        };

        struct Channel { float bend = 0, slide = 0, press = 0, wheel = 0; bool pedal = false; };
        struct Key { int note = 0, channel = 1; float velocity = 0; };
        struct Slot { int source = 0, dest = 0, via = 0; float amount = 0, curve = 0; bool halfVia = false; };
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
        /** Lo que aporta una ruta: el origen con su curva, por lo que deja pasar Via y por su cantidad. of: lo que vale cada origen. */
        template <class Of> static float push (const Slot& s, Of&& of)
        {
            float x = of (s.source);
            if (s.curve != 0) x = x < 0 ? -Envelope::bend (-x, s.curve) : Envelope::bend (x, s.curve);
            if (s.via != noSource) { const float gate = of (s.via); x *= std::min (1.0f, std::max (0.0f, s.halfVia ? 0.5f + 0.5f * gate : gate)); }
            return x * s.amount;
        }
        double seqRate (const float* params) const;                             // pasos por muestra
        static float seqValue (double place, const float* params);
        void aimVolume (bool jump);
        /** Al llegar a la rejilla: a dónde van los mandos de los efectos. */
        void aimFx (const float* params, bool waking = false);
        /** Los mandos que suben y bajan el nivel van con 4 ms de más: un movimiento no deja esquinas que suenen a clic. */
        void glideParams (float* now, float seconds, float* middle = nullptr) const;
        void renderSegment (float* L, float* R, int n, const float* params);
        void emptyBus();
        void fill (Voice&, Lane&, int n, const float* params);
        void oscillators (Voice&, Lane&, int at, int count, int k, float (*signals)[Oscillator::room + 2], const Leader& sub);
        void planOscillators (const float* params);
        bool idle (const Voice&, int oscillator) const;
        void control (Voice&, const float* params, int offset);
        void aim (Voice&, const float* params, int offset, float seconds, bool jump);
        void aimSaturation (Voice&, const float* params, const Base&, float volume, float hz, float seconds, bool jump);
        /** A qué filtros va una fuente (0 o 1 a cada sitio). */
        static bool goes (int route, int way, bool inSeries)
        {
            return way == toFirst ? route == throughFilter || route == throughBoth : way == toSecond ? route == throughSecond || (route == throughBoth && ! inSeries) : route == direct;
        }
        /** El único sitio al que va una fuente que no está cambiando de camino, o −1. */
        static int onlyWay (const Voice&, int source);
        float valueOf (int dest, float param, const Voice& v, const Base& b) const
        {
            return touched[(size_t) dest] ? ranges[(size_t) dest].from (b.knob[(size_t) dest] + v.offset[(size_t) dest]) : param;
        }
        static void pan (float amount, float gain, float& left, float& right);
        float lfoValue (int index, const LfoState&, const float* params) const;
        /** Por dónde va de la forma dibujada, de 0 a 1, con su punto de bucle. */
        float curvePlace (int index, double turns, int trigger) const;
        double lfoRate (int index, const float* params, float offset) const;    // ciclos por muestra

        /** Lo que cuesta una nota, en lecturas de tabla, y lo que cuestan todas las que suenan. */
        float costOf (int note) const                           { return costFixed + costPerHz * pitchToHz ((float) note); }
        float load() const;
        /** A quién se le quita la voz: a la más floja de las que ya se han soltado o, si no hay, a la más antigua. */
        Voice* weakest();
        Voice* newest();
        Voice& allocate (int note, const float* params);
        /** Vacía, con sus líneas de retardo. */
        static void renew (Voice& v)                            { const auto lines = v.lines; v = {}; for (int f = 0; f < numFilters; ++f) v.lines[(size_t) f].data = lines[(size_t) f].data; }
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
        /** Las líneas de todas las voces, para el corte más grave a la calidad más alta, y cuatro por filtro: los acordes y las salas llevan varias. 16 MB a 48 kHz.
            Se le piden al sistema, que no las pone hasta que se escribe en ellas: quien no usa un comb no las gasta, y el que usa uno gasta solo el suyo. Un trozo nuevo cada
            2,7 ms y línea: no se nota en el hilo de audio. Con calloc no valía: en Linux, después de la primera salen del montón, y ahí se ponen todas y no se devuelven. */
        struct Lines
        {
            Lines() = default;
            Lines (const Lines&) = delete;
            Lines& operator= (const Lines&) = delete;
            ~Lines()                    { fit (0); }
            void fit (size_t n);
            float* data = nullptr;
            size_t size = 0;
        } combs;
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
        // Los LFO dibujados: lo que llega de la ventana y con lo que se está tocando
        std::array<LfoCurveBox, numLfos> curveBoxes;
        std::array<FilterDrawingBox, numFilters> drawingBoxes;  // y los filtros dibujados
        std::array<FilterDrawing, numFilters> drawings { FilterDrawing::initial(), FilterDrawing::initial() };
        std::array<unsigned, numFilters> drawingsSeen {};
        std::array<LfoCurve, numLfos> curves;
        std::array<unsigned, numLfos> curvesSeen {};
        double freeSeq = 0;
        // Follower: lo que suena antes de los efectos. Las notas lo leen con 32 muestras de retraso, para que dé igual cómo se corten los bloques
        static constexpr int followLag = 32;
        std::array<float, 128> followed {};
        float follow = 0;
        uint64_t clock = 0;                                     // muestras desde el principio
        int place = 0;                                          // y desde el principio del bloque de la tarjeta
        Rack rack;
        std::array<float, numFxParams> fxNow {};
        std::array<float, numSources> lastSrc {};               // lo de la última nota, para los efectos
        std::array<float, numDests - toFx> fxOffset {};
        bool fxPending = true;                                  // tras un silencio, los efectos empiezan donde estén los mandos
        float outStep = 0, preStep = 0, firstMove = 0;          // firstMove: lo que la matriz mueve el volumen en la primera muestra tras un silencio
        float preGain = 1;                                      // lo que la matriz mueve el volumen: antes de los efectos, para que las colas sigan
        std::array<LfoState, numLfos> freeLfos;                 // los que van por su cuenta o con la canción
        std::array<float, numLfos> freeOffset {};               // lo que la matriz mueve su Rate
        struct { float velocity = 1, note = 0, random = 0; int channel = 1; } latest;       // la última nota tocada
        ChainPlan chainPlan;

        std::array<Lane, 2> lanes;
        Voice nobody;                                           // para emparejar la última voz cuando son impares
        Chain chain;
        // La suma de las voces: lo filtrado, lo directo y lo que baja a la tarjeta, cada uno con sus últimas muestras delante
        static constexpr int evenly = 9;                        // a 4x todo tarda menos en salir: se espera lo que falta, y así cambiar de calidad no mueve nada
        std::array<f4, Chain::lowerFront + 2 * segment * maxOver> high;
        std::array<f4, Chain::lowerDelay + segment * maxOver> straight;
        alignas (16) std::array<float, evenly + segment * maxOver + 8> busL {}, busR {};
        HalfBand down;
        ShortHalfBand first;
        float dcL = 0, dcR = 0, outGain = 1, peak = 0;
        int peakHold = 0;
    };
}
