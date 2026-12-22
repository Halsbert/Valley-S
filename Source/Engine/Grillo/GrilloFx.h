#pragma once

#include "GrilloFilters.h"

// Los 22 efectos de Grillo. Cada efecto recibe los valores reales de sus mandos (v, en el orden de fxTypes)
// y trabaja en el sitio, como mucho BS muestras cada vez.
namespace valley::grillo
{
    /** Lo que los efectos necesitan saber del motor en cada bloque. */
    struct FxContext
    {
        double bpm = 120, spStep = 6000;                // muestras por semicorchea
        double t = 0, runT = 0;                         // reloj del motor y comienzo del patrón, en muestras
        bool playing = false;
        const double* trackLevels = nullptr;            // nivel de las 16 pistas (para la llave de la puerta)
        uint32_t* seed = nullptr;                       // el azar de los efectos, uno para todos

        double steps() const                            { return (t - runT) / spStep; }
        double random()                                 { *seed = *seed * 1664525u + 1013904223u; return (double) *seed / 4294967296.0; }
    };

    class Effect
    {
    public:
        virtual ~Effect() = default;

        virtual void process (float* L, float* R, int n, const double* v, FxContext&) = 0;
        /** Lo deja como recién creado (sin reservar memoria). */
        virtual void clear() = 0;
        /** Reducción de volumen del compresor en dB, para la pantalla. */
        virtual double gainReduction() const            { return 0; }
        /** Tempo del RETARDO (los demás lo toman del contexto). */
        virtual void setTempo (double)                  {}
    };

    std::unique_ptr<Effect> createEffect (int kind, double sampleRate);

    //==============================================================================
    // Piezas que también usan los punch-in

    struct SimpleSvf
    {
        double a = 0, b = 0, c = 0, d = 0, lf = -1, lr = -1, a1 = 0, a2 = 0, a3 = 0, k = 2;

        void set (double fc, double res, double sr);
        /** type: 0 paso bajo, 1 paso alto, 2 banda, 3 notch */
        void run (float* L, float* R, int n, int type, double mix);
    };

    /** Cambio de tono con dos cabezas de lectura. */
    class PitchShift
    {
    public:
        explicit PitchShift (int size = 1 << 15)        : b ((size_t) size), M (size - 1) {}

        double run (double x, double ratio, double W);
        void clear()                                    { std::fill (b.begin(), b.end(), 0.0f); w = 0; d = 0; }

    private:
        std::vector<float> b;
        int M;
        double w = 0, d = 0;
    };

    class FreezeFx  : public Effect
    {
    public:
        explicit FreezeFx (double sampleRate);
        void process (float*, float*, int, const double*, FxContext&) override;
        void clear() override;

        static constexpr int N = 1 << 16, M = N - 1;
        std::vector<float> fl, fr;                      // lo congelado
        int flen = 0, gc = 0;
        double next = 0, g = 0;
        bool on = false;

    private:
        double sr;
        std::vector<float> hl, hr;
        int64_t w = 0;
        double gp[24] {};
        int ga[24] {}, gn[24] {};

        void capture (double size);
    };

    class VinylFx  : public Effect
    {
    public:
        explicit VinylFx (double sampleRate);
        void process (float*, float*, int, const double*, FxContext&) override;
        void clear() override;
        /** Solo vacía el retardo (al entrar un punch-in). */
        void clearDelay();

    private:
        static constexpr int N = 4096;
        double sr;
        std::vector<float> bl, br;
        int w = 0;
        double ck[2] {}, cs[4] {}, nz[2] {}, lp[2] {}, hp[2] {}, lp2[2] {}, ph = 0, ph2 = 0, cc[4] {};
    };

    class MultibandFx  : public Effect
    {
    public:
        explicit MultibandFx (double sampleRate);
        void process (float*, float*, int, const double*, FxContext&) override;
        void clear() override;
        /** Seguidores a media altura, para que el punch-in no arranque de golpe. */
        void prime()                                    { for (int i = 0; i < 3; ++i) { env[i] = 0.15; g[i] = 1; } }

    private:
        double sr, s[8] {}, env[3] {}, g[3] { 1, 1, 1 }, gt[3] { 1, 1, 1 }, c[8] {};
    };
}
