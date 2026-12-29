#pragma once

#include "OriginModels.h"

/*
    Lo que hay detrás de los osciladores de una voz: dos filtros con su Drive, en serie o en paralelo, y la saturación. Sin JUCE.

    Va al doble de la frecuencia de los osciladores (192 kHz con la tarjeta a 48) y nada de lo que satura mira la curva en un punto: toma su
    media exacta entre una muestra y la siguiente. Hacen falta las dos cosas. Con una sola, una nota aguda con el Drive a fondo trae silbidos
    que no son suyos, y con resonancia se oyen más que ella.

    Para eso, cada etapa necesita saber cómo sigue la señal: retrasa dos muestras (10 µs), esté encendida o no. Así, encender un filtro no
    mueve nada de sitio y lo limpio, lo filtrado y lo que va en paralelo llegan a la vez. Lo que va directo se retrasa lo mismo (Engine).

    Se calculan dos voces a la vez: { izquierda y derecha de una, izquierda y derecha de la otra }.
*/
namespace valley::origin2
{
    /** Los mandos de una voz en un tramo: cada uno, en línea recta hasta donde estará al final. */
    struct ChainMoves
    {
        struct Filter
        {
            Ramp g, feedback, damping, drive, wet, dry;             // g: el corte; feedback: del ladder; damping: del SVF
            Ramp weight[3];                                         // SVF Morph: cuánto sale de cada lado
            Ramp formants[2], levels[3];                            // Formant: el corte del segundo y el tercero, y cuánto pesa cada uno
            Ramp length, loop, tone;                                // Comb: lo que mide su línea, cuánto vuelve (con signo) y lo que pasa de los agudos
            Ramp fat;                                               // cuánto se empuja la resonancia de un ladder o un SVF
            ModelMoves model[2];                                    // los de los demás: los del modelo de ahora y los del que se está yendo
        } filters[numFilters];
        struct Saturation { Ramp gain, bias, still, trim, amount, output, protect, tone; } sat;    // still: lo que da la curva con solo el Bias
        Ramp serial, amp;                       // serial: cuánto del primer filtro entra en el segundo
        /** Todo en su sitio y en silencio. */
        static ChainMoves quiet();
        /** En silencio, pero con los mandos de los modelos donde los tiene otra voz: para la que se calcula a su lado. */
        static ChainMoves beside (const ChainMoves&);
    };

    /** Lo que recuerda la cadena entre un trozo y el siguiente. T: { izquierda, derecha } en cada voz; las dos juntas mientras se calculan. */
    template <class T> struct ChainMemory
    {
        T early[2][9], first[3], second[2], into[3], aside[2], last[3];         // lo último que ha pasado por cada sitio
        T pushed[numFilters][3], half[numFilters][2], soft[numFilters][2];      // del Drive
        T bent[2][3], low[2], high[2];                                          // de la saturación (la curva de ahora y la que se está yendo)
        static constexpr int numPoles = 16;                                     // el que más tiene, Modal: ocho resonancias de dos polos
        T poles[numFilters][2][numPoles];                                       // de cada filtro, el modelo de ahora y el que se está yendo. Solo se mueven los que usan
        /** Cuánto hay antes de los polos, que van al final. */
        static constexpr size_t common()        { return sizeof (ChainMemory) / sizeof (T) - 2 * numFilters * numPoles; }
        T* data()                               { return reinterpret_cast<T*> (this); }
        const T* data() const                   { return reinterpret_cast<const T*> (this); }
    };

    /** Lo que es igual para todas las voces. Al cambiar de modelo o de curva suenan los dos 10 ms. */
    struct ChainPlan
    {
        struct Choice
        {
            int now = 0, before = 0;
            float fade = 1;                     // cuánto suena ya el de ahora
            bool byTurns = false;               // los dos llevan una línea, y solo hay una: primero se apaga uno y después entra el otro
        };
        Choice filters[numFilters], curve;
        float fadeStep = 0, softness = 1;       // por muestra; y el corte del paso bajo que va entre el Drive y el ladder
        int lineLength = 0, tankLength = 0;     // de la línea de un comb y de todo lo que hay para cada filtro, en muestras de aquí
        PhaseNetwork network;
    };

    class Chain
    {
    public:
        static constexpr int mostIn = 32 * 4, most = mostIn * 2, front = 12;     // muestras de los osciladores y de aquí, como mucho; y sitio para las de antes
        /** Muestras de aquí dentro que tarda en salir lo que entra, con la subida de frecuencia: 9 de ella y 2 de cada etapa. */
        static constexpr int delay = 9 + 2 * (numFilters + 1);
        using Stereo = std::array<float, 2>;

        /** Lo que dan los osciladores para cada filtro (null: nada). */
        struct Input { const float *oneL, *oneR, *twoL, *twoR; };

        /** Las dos voces y lo que les entra, para n muestras de los osciladores. */
        void load (const ChainPlan&, const ChainMemory<Stereo>& a, const ChainMemory<Stereo>& b, const Input& inA, const Input& inB, int n);
        /** Las líneas de cada voz, una por filtro. */
        void setLines (CombLine* a, CombLine* b)                { lines_[0] = a; lines_[1] = b; }
        /** De from a to (en muestras de aquí). ka y kb: por dónde va cada voz en su tramo. Suma a bus. heat: lo que lleva sumado la potencia que entra en la saturación. */
        void run (const ChainPlan&, const ChainMoves& a, float ka, const ChainMoves& b, float kb, int from, int to, f4* bus, f4& heat);
        void store (const ChainPlan&, ChainMemory<Stereo>& a, ChainMemory<Stereo>& b, int n);

        /** Baja a la mitad: −98 dB desde 156 kHz (a 44,1) y plano hasta 20 kHz. y: la suma de las voces, con 18 delante; da { izquierda, derecha }. */
        static constexpr int lowerFront = 18, lowerDelay = (delay + 9) / 2;     // lowerDelay: lo que tarda todo, en muestras de los osciladores
        static f4 lower (const f4* newest);

        // ── Para dibujar y para ajustar
        static float svfDamping (float res);                                    // Q de 0,707 a 25
        static float ladderFeedback (float res);                                // a 4 autooscila
        static float formantDamping (float res)         { return svfDamping (0.3f + 0.6f * res); }         // Q de 2 a 17
        /** Lo que hay que subir el corte para que autooscile afinado. turn: π · corte entre frecuencia. */
        static float ladderTuning (float feedback, float turn);
        /** Respuesta de un filtro en dB: la calculada, sin la saturación. Se prepara una vez y se pregunta por cada punto. */
        class Curve
        {
        public:
            Curve (int model, float cutoffHz, float resonance, float mix, float morph, const FilterDrawing* = nullptr);
            float at (float hz) const;

        private:
            std::complex<float> early (float hz) const;
            int model;
            float cutoff, res, mix, morph;
            struct { float hz[3] {}, level[3] {}; } mouth;
            ModelCurve later;
        };
        static float gain (int model, float hz, float cutoffHz, float resonance, float mix, float morph)       { return Curve (model, cutoffHz, resonance, mix, morph).at (hz); }
        /** Lo de cada vocal: dónde caen sus tres primeros formantes con Cutoff en 1 kHz y cuánto pesa cada uno. morph: de 0 a 1, por A, E, I, O y U (Talk, por U, O, A, E, I). */
        struct Vowel { float hz[3], level[3]; };
        static Vowel vowel (int model, float morph);
        static constexpr float vowelCentre = 1000.0f;
        /** Cuánto pesan el paso bajo, el paso banda y el paso alto. */
        static void morphed (float morph, float (&weights)[3]);
        static float combFeedback (float res)           { const float a = 1.0f - res; return 0.992f * (1.0f - a * a); }
        static float combTone (float morph, float rate) { return 1.0f - std::exp (-2.0f * 3.14159265f * 40000.0f * std::exp2 (-4.5f * morph) / rate); }     // un polo, de 40 a 1,8 kHz
        /** Lo que mide la línea para que resuene en esa nota: un periodo (o medio, con el signo cambiado: half va de 0 a 1), menos lo que tarda en ella el polo de la vuelta. */
        static float combLength (float hz, float rate, float tone, float half)
        {
            const float period = rate / std::max (lowestComb, hz), w = 2.0f * 3.14159265f / period, a = 1.0f - tone;
            return period * (1.0f - 0.5f * half) - std::atan2 (a * std::sin (w), 1.0f - a * std::cos (w)) / w;
        }
        /** Lo que hay que subir lo saturado para que suene tan fuerte como lo limpio, si llega con esa potencia: cada curva, con lo medido en nueve fuentes (docs/ORIGIN_2.md, §11). */
        static float matched (float folding, float gain, float power)       { return std::sqrt (1.0f + (1.2f - 0.6f * folding) * gain * gain * power); }
        static constexpr float satScale = 0.6f * 0.81649658f;               // por cuánto se multiplica la señal con el Drive a 0 dB antes de doblarla
        static constexpr float warmBias = 0.15f, biasReach = 0.4f;          // el Bias que Warm trae de suyo y el del mando a fondo, con un oscilador a 0 dB
        static constexpr float usualPower = 0.126f;                         // la potencia de un oscilador a 0 dB
        /** La curva de la saturación: lo que sale de x sin arreglar el nivel. gain: por cuánto se multiplica antes de doblarla. */
        static float bend (int type, float x, float gain, float bias);

    private:
        /** Un mando de las dos voces. k: por dónde va cada una en su tramo, contado desde su principio: así da lo mismo cómo se corten los bloques. */
        struct Line { f4 start, step; f4 at (f4 k) const { return start + step * k; } };
        static Line line (const Ramp& a, const Ramp& b)     { return { f4 (a.start, a.start, b.start, b.start), f4 (a.step, a.step, b.step, b.step) }; }
        using Moves = ChainMoves::Filter;
        static bool sounds (const Moves& a, const Moves& b)     { return ! (a.wet.isZero() && b.wet.isZero()); }
        void filter (int which, const ChainPlan&, const Moves& a, const Moves& b, f4 k, const f4* x, f4* out, int from, int to);
        void rest (int which, const f4* x, int to);
        void saturate (const ChainPlan&, const ChainMoves::Saturation& a, const ChainMoves::Saturation& b, f4 k, const f4* x, f4* out, int from, int to, f4& heat);
        /** bank: 0, el modelo de ahora; 1, el que se está yendo. */
        void core (int which, int bank, int model, const f4* in, f4* out, int n, f4 k, const Moves& a, const Moves& b);
        void ladder (int model, f4* memory, const f4* in, f4* out, int n, f4 k, const Moves& a, const Moves& b);
        void comb (int which, f4* memory, const f4* in, f4* out, int n, f4 k, const Moves& a, const Moves& b);

        ChainMemory<f4> m;
        f4 one_[front + mostIn], two_[front + mostIn], first_[front + most], second_[front + most], into_[front + most], aside_[front + most], last_[front + most], work_[most], out_[most];
        bool secondUsed = false;
        CombLine* lines_[2] {};
        const ChainPlan* plan_ = nullptr;
        int lineLength = 0;
        float easing = 0;
    };
}
