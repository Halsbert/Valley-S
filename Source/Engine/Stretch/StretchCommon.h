/*
    Valley S. · modos de warp propios (Beats, Texture y Complex Pro)

    Todo el estiramiento se hace en un solo paso «dirigido por posición»: para cada
    instante de salida se sabe qué punto del audio original debe sonar (warp, tempo
    y bucles ya resueltos), y cada modo fabrica el sonido a partir de ahí. Así no se
    encadenan dos estiradores (como haría Tracktion con warp + tempo) y se puede
    leer el audio original hacia delante y hacia atrás cuando haga falta.

    Este archivo solo usa la biblioteca estándar: se incluye también dentro del
    motor de Tracktion (ver TracktionStretchHook.h).
*/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include <atomic>
#include <chrono>

namespace valley::stretch
{
    //==============================================================================
    /** Identificadores de los modos propios (se guardan como modo de time-stretch del clip). */
    enum ModeId
    {
        modeBeats      = 100,
        modeTexture    = 101,
        modeComplexPro = 102,
        modeTones      = 103
    };

    inline bool isCustomMode (int mode)     { return mode >= modeBeats && mode <= modeTones; }

    //==============================================================================
    /** Ajustes de cada modo. Se guardan en el clip como texto («m=cp;fo=100;en=128»). */
    struct Params
    {
        int mode = modeComplexPro;

        // Beats
        double preserveBeats = 0.0;    // 0 = transitorios; si no, rejilla en tiempos (0.25 = 1/16)
        int loopMode = 1;              // 0 = no, 1 = adelante, 2 = ida y vuelta
        double envelope = 100.0;       // 0..100 (100 = sin fundido)

        // Texture
        double grainMs = 65.0;         // tamaño de grano (2..263)
        double flux = 25.0;            // 0..100 aleatoriedad

        // Tones
        double tonesGrainMs = 30.0;    // tamaño de grano (12..100)

        // Complex Pro
        double formants = 100.0;       // 0..100 % de conservación de formantes
        double envelopeOrder = 128.0;  // 8..256 detalle de la envolvente espectral

        // Groove (como en Ableton): plantilla de Tracktion y cuánto se aplica
        std::string groove;            // vacío = sin groove
        double grooveAmount = 100.0;   // 0..100 %

        std::string toString() const;
        static Params fromString (const std::string&);

        bool operator== (const Params&) const = default;
    };

    //==============================================================================
    /** Acceso libre (hacia delante y hacia atrás) al audio original. */
    struct Source
    {
        virtual ~Source() = default;
        virtual int getNumChannels() const = 0;
        virtual double getSampleRate() const = 0;
        virtual int64_t getLengthInSamples() const = 0;

        /** Lee numFrames desde 'start' (puede ser negativo o pasar del final: ceros; con
            bucle, 'start' es una posición desenrollada y la fuente da la vuelta sola).
            Devuelve false si algo no estaba disponible todavía (se volverá a pedir). */
        virtual bool read (int64_t start, int numFrames, float* const* dest) = 0;
    };

    /** Para cada muestra de salida del bloque actual, la posición (en muestras del original). */
    struct PositionMap
    {
        virtual ~PositionMap() = default;

        /** offset en muestras de salida desde el inicio del bloque; puede ser negativo
            o pasar del final del bloque (se extrapola con la velocidad actual). */
        virtual double sourcePosition (double outputOffset) const = 0;
    };

    /** Rejilla de tiempos del audio original (para «Preservar 1/16», etc.). */
    struct GridProvider
    {
        virtual ~GridProvider() = default;

        /** Tramo de rejilla [start, end) que contiene la posición dada (muestras del original). */
        virtual bool gridSegmentAt (double sourcePos, double gridBeats, double& start, double& end) const = 0;
    };

    //==============================================================================
    struct Transient
    {
        int64_t position = 0;     // muestras del original
        float strength = 0.0f;    // 0..1 aprox. (1 = de los más fuertes del archivo)
        float percussive = 0.0f;  // 0..1: cuánto del golpe es ruido de ataque (agudos) y no una nota
    };

    /** Análisis de transitorios de un archivo (se calcula en segundo plano). */
    struct TransientAnalysis
    {
        std::atomic<bool> ready { false };
        double sampleRate = 44100.0;
        std::vector<Transient> transients;   // ordenados; no se tocan tras ready = true

        /** Los golpes más claros, separados al menos una ventana de Complex Pro:
            son los que Complex Pro reproduce tal cual para que no se emborronen. */
        std::vector<int64_t> strongSpaced;
    };

    //==============================================================================
    /** Bucle del clip visto desde el motor. Si lo hay, las posiciones que recibe el
        motor siguen de largo («desenrolladas»: tras el final del bucle vuelve a venir el
        principio, una vuelta más allá) y aquí se traducen al archivo. Así el motor nunca
        ve un salto y cada vuelta empalma con la anterior sin costura. */
    struct LoopView
    {
        bool active = false;
        int64_t start = 0, length = 0;   // muestras del original

        /** Posición desenrollada → posición en el archivo. */
        double toFile (double x) const
        {
            if (! active)
                return x;

            double m = std::fmod (x - (double) start, (double) length);

            if (m < 0.0)
                m += (double) length;

            return (double) start + m;
        }

        /** Trozos de [x0, x1) dentro de una misma vuelta: fn (inicio, fin, desplazamiento),
            con inicio y fin en el archivo (desenrollada = archivo + desplazamiento). */
        template <typename Fn>
        void forEachPiece (double x0, double x1, Fn&& fn) const
        {
            if (! active)
            {
                fn (x0, x1, 0.0);
                return;
            }

            const double L = (double) length;
            double k = std::floor ((x0 - (double) start) / L);

            while (x0 < x1)
            {
                const double shift = k * L;
                const double pieceEnd = std::min (x1, (double) start + L + shift);
                fn (x0 - shift, pieceEnd - shift, shift);
                x0 = pieceEnd;
                k += 1.0;
            }
        }
    };

    //==============================================================================
    struct Context
    {
        Source* source = nullptr;
        double outputSampleRate = 44100.0;
        int maxBlockSize = 1024;
        Params params;
        std::shared_ptr<TransientAnalysis> transients;   // puede no estar listo todavía
        const GridProvider* grid = nullptr;               // puede no haber
        std::vector<double> markers;                      // marcadores de warp (muestras del original)
        LoopView loop;                                    // las posiciones y lecturas van desenrolladas
        bool offline = false;
    };

    class Engine
    {
    public:
        virtual ~Engine() = default;

        virtual void prepare (const Context&) = 0;

        /** Olvida el estado: el siguiente bloque arranca desde cero (sin colas viejas). */
        virtual void reset() = 0;

        /** Genera numFrames muestras de salida.
            pitchRatio: multiplicador de frecuencia (2^(semitonos/12)). */
        virtual void process (const PositionMap&, double pitchRatio,
                              float* const* out, int numChannels, int numFrames) = 0;
    };

    std::unique_ptr<Engine> createEngine (int mode);

    /** Contadores para diagnosticar la reproducción en tiempo real (--rt-stretch). */
    struct DebugCounters
    {
        bool enabled = false;   // solo con --rt-stretch
        std::atomic<int> resets { 0 }, blocks { 0 }, failedReads { 0 };
        std::atomic<float> peak { 0.0f }, worstMs { 0.0f };
    };

    inline DebugCounters& debugCounters()   { static DebugCounters d; return d; }

    /** Análisis de transitorios de un archivo (Transients.cpp); si no está, se empieza en segundo plano. */
    std::shared_ptr<TransientAnalysis> requestTransientAnalysis (const std::string& pathUtf8);
    bool waitForTransientAnalysis (const std::shared_ptr<TransientAnalysis>&, int timeoutMs);
}
