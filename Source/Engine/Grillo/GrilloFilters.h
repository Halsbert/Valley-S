#pragma once

#include "GrilloCore.h"

// Los 96 filtros de Grillo. FilterCore = un canal; StereoFilter = dos canales con drive, separación estéreo
// del corte, mezcla y nivel.
namespace valley::grillo
{
    /** Memoria de los peines, pasatodos y la reverb de los filtros. El original la crea al elegir el tipo;
        aquí se reserva de golpe y el sistema solo la hace real cuando se usa (los demás tipos no la tocan). */
    class FilterMemory
    {
    public:
        static constexpr size_t floatsPerCore = 65536;

        explicit FilterMemory (int numCores);
        float* core (int i) const                       { return data.get() + (size_t) i * floatsPerCore; }

    private:
        struct Free { void operator() (float* p) const  { std::free (p); } };
        std::unique_ptr<float[], Free> data;
    };

    //==============================================================================
    class FilterCore
    {
    public:
        void prepare (double sampleRate, float* memory) { sr = sampleRate; mem = memory; }

        void reset();
        void copyFrom (const FilterCore&);
        /** type 0..95 · fc en Hz · res, var y pos (el corte de 0 a 1) · drive 0..1 */
        void set (int type, double fc, double res, double var, double pos, double drive);
        void run (float* x, int i0, int i1);
        bool hasType (int type) const                   { return typeIndex == type; }
        void forgetType()                               { typeIndex = -1; }

    private:
        double sr = 48000;
        const FilterType* T = &filterTypes[0];
        int typeIndex = -1;
        double s[16] {}, c[72] {}, ap[32] {}, phr[16] {}, phv = NAN;
        double q0 = NAN, q1 = NAN, q2 = NAN, q3 = NAN, q4 = NAN;
        double ph = 0, ph2 = 0, hold = 0, fat = 0, resN = 0, varN = 0;

        float* mem = nullptr;                           // floatsPerCore muestras
        int bufLen = 0, bw = 0, rw = 0;
        bool dirty = false;                             // la memoria tiene algo escrito

        void svfK (double fc, double k, int i);
        void needBuffer (int n);
        void clearMemory();
        int memoryInUse() const;
    };

    //==============================================================================
    class StereoFilter
    {
    public:
        static constexpr int coresNeeded = 2;

        void prepare (double sampleRate, float* memL, float* memR)
        {
            L.prepare (sampleRate, memL);
            R.prepare (sampleRate, memR);
        }

        void reset()                                    { L.reset(); R.reset(); }

        void set (int type, double fc, double res, double var, double pos, double drive, double pan)
        {
            aType = type; aFc = fc; aRes = res; aVar = var; aPos = pos; aDrive = drive; aPan = pan;
        }

        /** mono: los dos canales entran iguales y basta con filtrar uno. */
        void run (float* bL, float* bR, int i0, int i1, double drive, double mix, double level, bool mono);

    private:
        FilterCore L, R;
        float dL[BS] {}, dR[BS] {};
        bool wasMono = false;
        int aType = 0;
        double aFc = 1000, aRes = 0, aVar = 0, aPos = 0.5, aDrive = 0, aPan = 0;
    };
}
