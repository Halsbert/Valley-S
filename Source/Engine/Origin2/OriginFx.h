#pragma once

#include "OriginParams.h"
#include "OriginSimd.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <utility>

/*
    Los efectos de ORIGIN, detrás de la suma de las voces y a la frecuencia de la tarjeta. Sin JUCE.

    Dos caminos: el A es el del sonido; el B parte de lo mismo, pasa por lo suyo y se suma (compresión o distorsión en paralelo, un envío a la reverb…).
    Cada efecto está en un sitio de la fila y en uno de los dos caminos.

    Todo tarda siempre lo mismo, `latency` muestras, haya lo que haya encendido: son las que necesita Drive para no ensuciar, y el camino sin Drive las espera.
    Así, encender algo, moverlo o cambiarlo de camino no mueve la nota, y A y B se suman en fase.

    En la cadena caben también efectos de fuera (GuestList). Si alguno retrasa el sonido, se añade lo que suman todos, estén en el camino que estén y encendidos o no: el retardo
    solo cambia al ponerlos y al quitarlos.
*/
namespace valley::origin2
{
    /** Lo que se dibuja de cada efecto: lo escribe el audio y lo lee la ventana. */
    struct FxView
    {
        std::atomic<float> before[numFx] {}, after[numFx] {};       // pico reciente
        std::atomic<float> bands[3] {};                             // Multiband: lo que cambia cada banda, en dB
        std::atomic<float> turn[2] {};                              // por dónde van Chorus y Phaser (0–1)
        std::atomic<float> trim { 0 }, delaySeconds { 0 };          // Drive: lo que baja para no sonar más fuerte, en dB
    };

    /** Memoria que no ocupa hasta que se usa. */
    struct Buffer
    {
        Buffer() = default;
        Buffer (const Buffer&) = delete;
        Buffer& operator= (const Buffer&) = delete;
        ~Buffer()                               { std::free (data); }
        void fit (int n);
        float* data = nullptr;
        int size = 0;                           // potencia de dos
    };
    /** Una línea de retardo. filled: lo escrito desde que se vació; más atrás es silencio, y así no hay que borrarla. */
    struct Line
    {
        Buffer memory;
        int at = 0, filled = 0;
        void empty()                            { at = filled = 0; }
        void push (float x)                     { memory.data[at] = x; at = (at + 1) & (memory.size - 1); if (filled < memory.size) ++filled; }
        float tap (int back) const              { return back <= filled ? memory.data[(at - back) & (memory.size - 1)] : 0.0f; }     // 1: lo último
        float read (float back) const;                                                                                               // cuatro puntos
        /** Mete x y da lo de hace n muestras. */
        float swap (float x, int n)             { const float y = tap (n); push (x); return y; }
    };

    /** Un efecto de fuera metido en la cadena: uno de los de Valley o un VST3. El motor no sabe qué es; lo pone Origin2. Todo, en el hilo de audio. */
    class Guest
    {
    public:
        virtual ~Guest() = default;
        /** Cambia L y R, con el retraso que diga su lista. place: por dónde va, en muestras desde el principio del bloque de la tarjeta. */
        virtual void process (float* L, float* R, int n, int place) = 0;
        /** Se había cortado a medias y vuelve a empezar: que no salga lo que llevara dentro. */
        virtual void restart() = 0;
        /** Cuánto silencio hay que oírle para darlo por callado, en muestras. */
        virtual int rest() const = 0;
    };

    /** Los efectos de fuera que hay puestos, de una pieza: para cambiar algo se hace otra lista y se da entera (Rack::setGuests). */
    class GuestList
    {
    public:
        virtual ~GuestList() = default;
        /** Lo que la matriz le suma al mando t, en su recorrido de 0 a 1; al soltarlo, 0. En el hilo de audio. */
        virtual void move (int /*t*/, float /*offset*/) {}
        /** Después de poner los retrasos: pide la memoria de las esperas. Fuera del hilo de audio. */
        void fit();
        int late() const                        { int n = 0; for (int x : latency) n += x; return n; }

        std::array<Guest*, numInserts> guests {};
        std::array<int, numInserts> latency {};                 // lo que retrasa cada uno, en muestras

    private:
        friend class Rack;
        std::array<std::array<Line, 2>, numInserts> dry;            // lo limpio, mientras espera a lo que sale de cada uno
        std::array<std::array<Line, 2>, 2> lane;                    // y lo que espera cada camino a los efectos del otro
    };

    class Rack
    {
    public:
        /** Los mandos se miran cada `grid` muestras; entre medias, todo va en línea recta. */
        static constexpr int grid = 32, latency = 30;
        static constexpr double longestDelay = 4.0;

        Rack() = default;
        Rack (const Rack&) = delete;
        Rack& operator= (const Rack&) = delete;
        void prepare (double sampleRate);
        void reset();
        /** Al empezar un tramo de la rejilla. p: los mandos de los efectos, con lo que les suma la matriz. */
        void aim (const float* p, double bpm, bool jump);
        /** Tras un silencio: lo próximo que se pida entra ya puesto. */
        void wake()                             { fresh = true; }
        /** at: por dónde va el tramo. place: y por dónde, el bloque de la tarjeta. Cambia L y R. */
        void process (float* L, float* R, int n, int at, int place = 0);

        /** Los efectos de fuera. Entran cuando lo que suena se ha apartado; si alguno retrasa, con un silencio corto. La lista no se puede borrar mientras `uses` diga que sí. */
        void setGuests (GuestList* g)           { wantedGuests = g; }
        bool uses (const GuestList* g) const    { return g != nullptr && (g == guests || g == wantedGuests); }
        /** Sin nada que suene: el cambio entra ya. */
        void settle()                           { if (asleep && wantedGuests != guests) changeGuests(); }
        /** Con el audio parado: se olvida de todos. */
        void dropGuests()                       { wantedGuests = nullptr; changeGuests(); }
        /** Lo que la matriz le suma a cada mando de fuera (0 si no lo toca), antes de `aim`. */
        void moveGuests (const float* offsets)  { for (int t = 0; t < numGuestKnobs; ++t) pushed[(size_t) t] = offsets[t]; }
        /** Ni entra nada ni queda cola. */
        bool isSilent() const                   { return asleep; }
        void publish (FxView&) const;

        /** Los sitios, sin repetidos: si dos piden lo mismo, vale el primero, y lo que falta va detrás. */
        static std::array<int, numFx> orderOf (const float* p);
        /** Respuesta del EQ en dB, para dibujarla. p: los mandos de los efectos. */
        static float eqGain (const float* p, float hz, double rate);
        /** La curva de Drive: lo que sale de x. */
        static float bend (int type, float x, float gain);
        /** Lo que se le quita para que no suene más fuerte. */
        static float matched (int type, float gain, float power);

    private:
        struct Ramp2 { float start = 0, target = 0, step = 0; void aim (float to) { start = target; target = to; step = (to - start) / (float) grid; } void jump (float to) { start = target = to; step = 0; } float at (float k) const { return start + step * k; } bool isZero() const { return start == 0 && target == 0; } };
        struct Pole2 { float band[2] {}, low[2] {}; void clear() { *this = {}; } };
        /** Dos polos (TPT). which: 0, lo grave; 1, lo agudo. */
        static float low2 (Pole2&, int c, float x, float g, float k);
        static float high2 (Pole2&, int c, float x, float g, float k);
        /** Cuatro polos (Butterworth): lo que se queda por encima de Mono Below. */
        struct Pole4 { Pole2 first, second; void clear() { *this = {}; } };
        static float above (Pole4& s, int c, float x, float g)      { return high2 (s.second, c, high2 (s.first, c, x, g, 1.847759f), g, 0.765367f); }
        float corner (float note) const;
        float lag (float seconds) const         { return 1.0f - std::exp (-1.0f / (seconds * (float) rate)); }

        void lane (int which, float* L, float* R, int n, int at);
        void play (int kind, float* L, float* R, int n, int at);
        void drive (float* L, float* R, int n, int at);
        void eq (float* L, float* R, int n, int at);
        void multiband (float* L, float* R, int n, int at);
        void chorus (float* L, float* R, int n, int at);
        void phaser (float* L, float* R, int n, int at);
        void delay (float* L, float* R, int n, int at);
        void reverb (float* L, float* R, int n, int at);
        void insert (int i, float* L, float* R, int n, int at);
        void clear (int kind);
        bool hasTail (int kind) const           { return kind == fxDelay || kind >= fxReverb; }         // los de fuera, por si acaso, también
        Guest* guestOf (int kind) const         { return kind >= fxInsert && guests != nullptr ? guests->guests[(size_t) (kind - fxInsert)] : nullptr; }
        void changeGuests();

        double rate = 48000;
        bool asleep = true, fresh = true;
        int quiet = 0;                          // muestras seguidas sin nada dentro
        std::array<float, numFxParams> now {};  // los mandos, suavizados
        std::array<int, numFx> order {}, lanes {};
        std::array<int, numFx> wantedOrder {}, wantedLanes {};
        float swap = 1;                         // al cambiar de sitio, todo se aparta un momento
        std::array<float, numFx> onState {};
        std::array<Ramp2, numFx> on, feed, heard;           // on: encendido y en su sitio; feed: lo que entra en sus líneas; heard: lo que sale de ellas, con Tails también apagado
        std::array<bool, numFx> sleeping {}, woke {};
        Ramp2 laneB, enterB, tails;             // el carril B: lo que sale y lo que entra
        float laneBState = 0, enterBState = 0, tailsState = 1, cutState = 0;
        float peakIn[numFx] {}, peakOut[numFx] {};

        // Espera del camino sin Drive
        float waiting[2][latency] {};
        int waitingAt = 0;

        // ── Drive
        static constexpr int upTaps = 121, downTaps = 117, phases = 4, perPhase = 32;
        struct Taps { alignas (16) float up[phases][perPhase], down[128]; Taps(); };
        static const Taps& taps();
        struct { float in[2][64] {}, high[2][256] {}, clean[2][latency] {}, past[2][3] {}, means[2][2] {}, oldMeans[2][2] {}; Pole2 low, tone; float power = 0, slope = 0, before1[2] {}, trimDb = 0; int at = 0, highAt = 0, cleanAt = 0; int type = 0, before = 0; float fade = 1; } drv;
        Ramp2 drvGain, drvTrim, drvLowG, drvToneG, drvMixR, drvOut;
        static void shape (int type, const float* x, float* y, float gain, float gainStep, float* means);

        // ── EQ
        struct Band { Ramp2 g, k, m0, m1, m2; float ic1[2] {}, ic2[2] {}; };
        std::array<Band, 5> bands;
        // ── Multiband
        struct { Pole2 lowA, lowB, restA, restB, midA, midB, highA, highB, around; float level[3] {}, gain[3] {}, now[3] { 1, 1, 1 }, step[3] {}; } mb;
        Ramp2 mbLowG, mbHighG, mbDownR, mbUpR, mbMixR, mbOut[3];
        float mbAttack[3] {}, mbRelease[3] {};
        // ── Chorus y Phaser
        struct { Line line[2]; double phase = 0; float back[2] {}; Pole4 keep; } cho;
        Ramp2 choTime[2][3], choBack, choMixR, keepG;
        struct { float stage[2][12] {}, back[2] {}; double phase = 0; Pole4 keep; int stages = 6, before = 6; float fade = 1; } pha;
        Ramp2 phaA[2], phaBack, phaMixR;
        // ── Delay
        struct { Line line[2]; Pole2 low, high; Pole4 mono; double time = -1, speed = 0; float loud = 0; int still = 1 << 30; float ping = 0; } dly;
        Ramp2 dlyTimeR, dlyBack, dlyLowG, dlyHighG, dlyDry, dlyWet, dlyPing;
        // ── Reverb
        static constexpr int numLines = 8;
        struct { Line line[numLines], wait[2], diffuse[2][4]; float damp[numLines] {}; Pole2 low; Pole4 mono; double phase = 0; float size = -1; int still = 1 << 30; } rev;
        Ramp2 revLength[numLines], revGain[numLines], revDampR, revLowG, revWidthR, revDry, revWet, revPreR, revDiffuse[2][4];
        int longestReverb = 0;
        // ── Los de fuera
        GuestList *guests = nullptr, *wantedGuests = nullptr;
        int placeNow = 0;
        std::array<float, numGuestKnobs> pushed {}, given {};       // lo que les suma la matriz, y lo último que se les dijo
        struct Insert { int still = 1 << 30; bool cut = false; };   // still: muestras seguidas sin nada que entre ni salga. cut: se apagó con algo dentro
        std::array<Insert, numInserts> ins;
        std::array<Ramp2, numInserts> insMixR;
        // Si retrasan, un cambio de sitio va con todo callado: lo que espera en unas líneas no vale para las otras
        Ramp2 hush;
        float hushState = 1;
        int refill = 0;
        bool hushed = false;
    };
}
