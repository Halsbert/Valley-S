#pragma once

#include "OriginParams.h"
#include "OriginSimd.h"
#include "OriginTables.h"
#include "OriginTextures.h"

/*
    Una fuente de una voz: una tabla, una nube de granos o una suma de parciales, con su unison, la modulación que le llega de otra
    fuente, su Warp y su Fold. Todo va al doble (o al cuádruple) de la frecuencia, como el resto de la voz. Sin JUCE.

    Afinación. PM suma una fase, así que la nota no se mueve. FM es lo mismo con la señal integrada, y la integral pierde despacio (5 Hz):
    si el modulador trae continua, en vez de desafinar se queda en un desfase. En Sync la fase sale de la del que manda, sin memoria propia.

    Aliasing. Lo que dobla la fase (PM, FM, Sync, Warp y Fold) sube de frecuencia los armónicos de la tabla: se leen dos versiones
    vecinas y se pasa poco a poco de una a otra, según lo deprisa que va la fase en su peor momento. Los saltos de Sync se redondean con
    la onda de verdad a los dos lados: se sabe cuándo llega cada uno, y por eso no hace falta retardo.
*/
namespace valley::origin2
{
    /** Un valor que va en línea recta de un cálculo al siguiente. */
    struct Ramp
    {
        float start = 0, step = 0, target = 0;
        void aim (float to, float perStep)      { start = target; target = to; step = (to - start) * perStep; }
        void jump (float to)                    { start = target = to; step = 0; }
        f4 at (float k) const                   { return f4 (start) + f4 (step) * f4 (k, k + 1.0f, k + 2.0f, k + 3.0f); }
        float one (float k) const               { return start + step * k; }
        bool still() const                      { return start == target; }
        bool isZero() const                     { return start == 0 && target == 0; }
    };

    /** Como Ramp, pero dobla para pasar también por el cálculo anterior. Es para lo que mueve la fase: en un barrido rápido, con rectas, los agudos tiemblan.
        Nunca se sale de lo que hay entre un valor y el siguiente. */
    struct Curve
    {
        float start = 0, step = 0, bow = 0, target = 0, away = 0;       // start + step·k + bow·k²
        void aim (float to, float perStep)
        {
            const float d = to - target, most = 2.0f * std::abs (d), c = std::clamp (d - away, -most, most);
            start = target; target = to; away = d;
            step = (d - 0.5f * c) * perStep;
            bow = 0.5f * c * perStep * perStep;
        }
        void jump (float to)                    { start = target = to; step = bow = away = 0; }
        f4 at (float k) const                   { const f4 x (k, k + 1.0f, k + 2.0f, k + 3.0f); return f4 (start) + x * (f4 (step) + x * f4 (bow)); }
        float one (float k) const               { return start + k * (step + k * bow); }
        float speed (float k) const             { return step + 2.0f * k * bow; }
        bool isZero() const                     { return start == 0 && target == 0; }
    };

    struct Rng
    {
        uint32_t s = 0x9e3779b9u;
        float uni()                     { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (s >> 8) * (1.0f / 16777216.0f); }
        float bi()                      { return 2.0f * uni() - 1.0f; }
        void seed (uint32_t from)       { s = (0x9e3779b9u ^ (from * 2654435761u)) | 1u; for (int i = 0; i < 4; ++i) uni(); }
    };

    /** Lo de un oscilador que es igual para todas las voces. */
    struct OscPlan
    {
        /** Lo que no se puede cambiar con la nota sonando sin apagarla un momento. */
        struct Structure
        {
            int engine = wavetable, modType = noMod, modFrom = modFromB, warp = noWarp;
            const Texture* texture = nullptr;
            bool operator== (const Structure& s) const  { return engine == s.engine && modType == s.modType && (modFrom == s.modFrom || modType == noMod) && warp == s.warp && (texture == s.texture || engine != granular); }
        } shape;
        int unison = 1, seed = 1;
        bool on = false, heard = true, freeze = true;
        bool feeds = false;                     // otro lo usa para modular: hace falta su señal aunque no se oiga
        bool leads = false;                     // otro va enganchado a su fase (Sync)
        bool circular = false;                  // se modula a sí mismo, o en círculo con otros
        const Table* table = nullptr;
        int route = throughFilter;
    };

    /** Hacia dónde va cada cosa al final del trozo. */
    struct OscAim
    {
        double inc = 0, leader = 0;             // ciclos (de 2³²) por muestra alta: el suyo y, en Sync, el del que manda
        float highRate = 96000;
        float place = 0, left = 0, right = 0;   // Position (0–1) y ganancias (nivel y panorama)
        float detune = 0, width = 0, mod = 0, warp = 0, fold = 0;       // cents; el resto, de 0 a 1 (warp, de −1 a 1)
        float modSpeed = 0;                     // ciclos por muestra del que modula: para el primer trozo
        float size = 0.1f, density = 20, jitter = 0, spray = 0, pitch = 0, shape = 1;       // granos: segundos, por segundo, 0–1, segundos, semitonos, 0–1
        float tilt = -6, odd = 0, focus = 0, stretch = 0;               // dB por octava, −1…1, 0–1, −0,5…1
        float partials = 64;                    // con decimales mientras se mueve: el último entra poco a poco
    };

    /** La fase del que manda en Sync. */
    struct Leader { const uint32_t* phase = nullptr; uint32_t inc = 0; int32_t turn = 0; };

    class Oscillator
    {
    public:
        static constexpr int room = 16 * 4 + 8;         // lo que cabe en un trozo, a 4x

        /** Una nota nueva. phase: donde empieza; random: cuánto de cada voz del unison sale al azar (0–1); grains: la semilla de los granos. */
        void start (const OscPlan&, uint32_t phase, float random, uint32_t seed, uint32_t grains);
        /** Una vez cada 16 muestras. slew: lo que avanza en 10 ms un encendido (0–1). */
        void aim (const OscPlan&, const OscAim&, float perStep, float slew, bool jump);
        /** Suma count muestras a L y R y deja en tap la señal para modular a otros (el pico de un seno, 1). mod: la del que modula a este. */
        void render (const OscPlan&, const float* mod, const Leader&, float* L, float* R, float* tap, int count, int k);

        /** Lo mismo con una sola muestra, para los que se modulan en círculo. Va de cuatro en cuatro voces del unison en vez de cuatro muestras de cada una. */
        void renderOne (const OscPlan&, const float* mod, const Leader&, float& L, float& R, float* tap, int k);

        /** La fase central, para los que van enganchados a este. */
        Leader lead (uint32_t* phases, int count);

        /** Apagado del todo. */
        bool isOff() const                      { return on <= 0 && given.isZero() && left.isZero() && right.isZero(); }
        /** De quién necesita la señal ahora mismo (−1: de nadie). En un cambio, todavía la del de antes. */
        int listensTo() const                   { return shape.modType != noMod && shape.modType != syncMod ? shape.modFrom : -1; }
        int follows() const                     { return shape.modType == syncMod ? shape.modFrom : -1; }
        float getPlace() const                  { return shown; }
        int getEngine() const                   { return shape.engine; }
        bool reads (const Texture* t) const     { return shape.texture == t; }
        /** Un grano que suena, para dibujarlo. false si no hay más. */
        bool getGrain (int index, float& position, float& level) const;
        static int voicesFor (const OscPlan& p)     { return p.shape.engine == granular ? 1 : p.unison; }

        /** Los parciales de Harmonic (amplitudes, sin normalizar): el motor y el dibujo usan los mismos. */
        static void shapePartials (float* amplitudes, int count, float place, float tilt, float odd, float focus);
        /** El Warp sobre una fase de 0 a 1 y el Fold sobre una muestra, para dibujar el ciclo que suena. */
        static float warped (int type, float amount, float phase, float& gain);
        static float folded (float amount, float x);

    private:
        struct Uni
        {
            uint32_t phase = 0, inc = 0, nextInc = 0, phase2 = 0;       // un ciclo son 2^32: la fase no pierde precisión nunca. phase2: la separación entre parciales
            int32_t turn = 0;                                           // lo que cambia inc en cada muestra alta
            float tuned = 1, last[2] {};                                // tuned: su desafinado, en veces; last: la muestra anterior, para Fold
            float side = 0, spread = 0;                                 // su sitio entre las demás: a qué lado y hacia dónde se desafina (−1 a 1)
            float fromSize = 0, fromSide = 0, fromSpread = 0;
            Ramp size, left, right;                                     // size: lo que pesa en la suma
        };
        struct Grain
        {
            bool on = false;
            int level = 0, age = 0, length = 0;
            float fade = 1, left = 0, right = 0, place = 0;             // fade: 1 entre lo que dura cada fundido
            double at = 0, step = 1;
        };

        /** Un salto de Sync: lo que separa a la onda que se corta de la que empieza, antes y después de él. */
        struct Edge
        {
            static constexpr int points = 12, reach = 4;
            float gap[2][2][points];
            bool ready[2] {}, passed = false;
        };

        void adopt (const OscPlan&);
        /** Bend y Asym cambian el volumen de la onda: lo que hay que subirla o bajarla para que no se note, sin que ningún pico pase de lo que cabe. */
        float bendTrim (const OscPlan&, const OscAim&, float slope);
        void drawPartials (const OscAim&);
        float brightness (const OscAim&, float hz) const;
        void aimPartials (const OscAim&, float fastest, bool jump);
        void readCycle (const uint32_t* phases, float* y, int count, int k) const;
        void readPartials (const uint32_t* phases, const uint32_t* spacing, float* l, float* r, int count, int k) const;
        void renderGrains (const OscPlan&, const float* cycles, float* l, float* r, int count);
        void startGrain (const OscPlan&, int offset);
        float shiftPhase (float modulation, float k);
        void edgeWave (double from, const float* away, int count, float step, float masterStep, float k, float (*y)[room]) const;
        void measureEdge (bool after, float end, float shift, float cutStep, float step, float masterStep, float k, bool doubled, Edge&) const;
        void roundEdge (Edge&, uint32_t master, uint32_t inc, float own, float shift, float turn, float k, bool doubled, float* left, float* right) const;
        void foldFrom (uint32_t master, uint32_t inc, float own, float shift, float turn, float k, float* left, float* right) const;

        // La tabla
        int level = 0;
        Ramp position, oldPosition, swap;                       // swap: cuánto suena ya la tabla nueva
        const Table* table = nullptr;
        const Table* old = nullptr;                             // la que se está yendo
        int detail = 0;                                         // con la fase doblada: la primera de las dos versiones, y cuánto de la segunda
        Ramp detailMix;
        bool bent = false, ratioed = false, wasBent = false;

        // Lo común
        OscPlan::Structure shape;
        std::array<Uni, maxUnison> uni;
        int active = 1, layout = 1;                             // las voces de unison que suenan y las pedidas
        float settled = 1;                                      // al cambiar cuántas son, cada una va a su sitio en 10 ms
        uint32_t centre = 0, centreInc = 0, centreNext = 0;
        int32_t centreTurn = 0;
        float on = 0, loud = 1, shown = 0;
        Ramp left, right, given;                                // given: lo que se entrega a los que modula
        Rng rng;

        // Lo que le hacen los demás
        Curve depth, ratio, bend, foldDrive;
        Ramp trim, window, foldGain, foldMix, spacing;
        float swing = 0, swingNow = 0, lastTurn = 0, integral = 0, leak = 1;       // swing: lo más deprisa que la modulación ha movido la fase
        /** Un máximo que no tiembla: se queda mientras se vuelva a llegar casi igual de alto en un rato (140 ms: más de un ciclo de cualquier nota). Si no, baja hasta
            lo más alto de ese rato. En un círculo, sin prisa: el brillo cambia lo que se mide, y más deprisa no se estaría quieto nunca. */
        struct Hold
        {
            float top = 0, goal = 0, recent = 0;
            int age = 0;
            void start (float x)                { top = goal = x; recent = 0; age = 0; }
            /** true si es el más alto. */
            bool see (float x, int patience, bool slowly)
            {
                recent = std::max (recent, x);
                if (x > 0.88f * top)       { goal = std::max (top, x); recent = 0; age = 0; }
                else if (++age > patience) { goal = recent; recent = 0; age = 0; }
                if (goal > top) { top = goal; return true; }
                if (goal < top) top = std::max (goal, top * (slowly ? 0.999f : 0.97f));
                return false;
            }
        };
        Hold perDepth, inAll;                                   // por unidad de profundidad, y en total
        float deepest = 0, deepNow = 0;                         // la profundidad que había en ese total, y la de ahora
        float calm[3] {};                                       // la señal que modula la fase, redondeada para que ningún salto la mueva más de lo que cabe
        Ramp calmer;
        float closed = 0;                                       // cuánto está ya en un círculo (0–1): lo que cambia por estar en él entra poco a poco
        Ramp closing;
        bool knowsTurn = false;
        float bendGain = 1, bendWanted = 1;                     // lo de bendTrim. Se mide solo si algo cambia
        std::array<float, 3> bendKey {};
        const Table* bendTable = nullptr;
        int bendSlow = 0;                                       // con otra tabla, se llega poco a poco

        // Granular
        std::array<Grain, maxGrains> grains;
        OscAim now;                                             // lo último pedido: con eso nace cada grano
        double wait = 0, scan = 0;
        float baseHz = 130.8f;

        // Harmonic: las ganancias de cada parcial, al empezar y al acabar el trozo
        std::array<float, maxPartials> fromL {}, fromR {}, toL {}, toR {};
        std::array<float, 9> partialKey {};
        std::array<float, 5> drawnKey {};
        std::array<float, maxPartials + 4> drawn {};            // las amplitudes que piden los mandos, antes de quitar lo que no cabe
        int drawings = 0;                                       // cuántas veces se han calculado
        std::array<float, 2 * BendPower::terms> drawnPower {};  // para bendTrim: lo de esas amplitudes
        int drawnFor = -1;
        float drawnPeak = 1;
        int partialsNow = 0, partialsBefore = 0;
        bool partialsMove = false, wide = false;
        Ramp travel;                                            // de 0 a 1 en cada trozo
    };
}
