#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

/*
    Los parámetros de Granite: los mismos que los de Granulator III (Robert Henke y Ableton), con sus nombres.
    Hay once mandos principales; cada uno tiene sus moduladores, y no todos los mismos, como en el original.
*/
namespace valley::granite
{
    enum Main { position, scan, grainSize, shape, variation, transpose, spread, lfoFreq, lfoAmt, fltFreq, volume, numMains };
    enum Source { key, vel, notePB, slide, press, env1, env2, lfo, rnd, numSources };

    /** Qué fuentes mueven cada mando principal. */
    inline constexpr bool hasMod[numMains][numSources] = {
        //  Key Vel PB Slide Press Env1 Env2 LFO Rand
        {   1,  1,  1,  1,    1,    0,   1,   1,  1 },     // Position
        {   1,  1,  0,  1,    0,    0,   1,   1,  0 },     // Scan (Key es un botón: la velocidad sigue al tono)
        {   1,  1,  0,  1,    1,    0,   1,   1,  0 },     // Grain Size
        {   0,  0,  0,  1,    1,    0,   1,   1,  0 },     // Shape
        {   1,  1,  0,  1,    1,    0,   1,   1,  0 },     // Variation
        {   1,  0,  1,  0,    1,    0,   1,   1,  1 },     // Transpose (Key en %, el resto en semitonos)
        {   0,  1,  0,  1,    1,    0,   1,   1,  0 },     // Spread
        {   1,  1,  1,  1,    1,    0,   1,   0,  1 },     // LFO Freq
        {   1,  1,  0,  1,    1,    0,   1,   0,  0 },     // LFO Amt
        {   1,  1,  1,  1,    1,    1,   1,   1,  0 },     // Flt Freq
        {   1,  1,  0,  1,    1,    0,   0,   1,  0 },     // Volume (Vel y LFO en dB)
    };

    /** Dónde está el modulador de cada mando (−1 si no lo tiene): van seguidos, detrás de los once. */
    struct ModTable
    {
        int index[numMains * numSources] {}, count = 0;
        constexpr ModTable()
        {
            for (int i = 0; i < numMains * numSources; ++i)
                index[i] = hasMod[i / numSources][i % numSources] ? numMains + count++ : -1;
        }
    };
    inline constexpr ModTable modTable {};
    constexpr int countMods()                           { return modTable.count; }
    constexpr int modIndex (int main, int source)       { return modTable.index[main * numSources + source]; }

    enum Rest
    {
        posVariation = numMains + countMods(), scanDistance, scanLoop, density, reverse, sizeVariation, tune, pitchVariation, volumeVariation,
        lfoQuant, lfoModWheel,
        env1Key, env1A, env1D, env1S, env1R, env2Key, env2A, env2D, env2S, env2R,
        lfoMode, lfoNote, lfoRatio, lfoShape, lfoPhaseMode, lfoPhase, lfoStereo,
        fltOn, fltType, fltRes, fltWidth,
        grainMode, mono, glide, hold,
        numParams
    };

    enum GrainMode { classic, loop, cloud };
    enum LfoMode { hertz, note, ratio };
    enum LfoShape { sine, triangle, up, down, rect, sampleHold, randomWalk, moving, numLfoShapes };
    enum FilterType { lp12, lp24, lpHp, lpNotch, notch1, notchNotch, hpNotch, hp12, hp24, numFilterTypes };

    /** Negras de cada valor del LFO sincronizado: de la semicorchea a dos compases. */
    inline constexpr double noteBeats[] = { 0.25, 1.0 / 3.0, 0.5, 2.0 / 3.0, 0.75, 1.0, 4.0 / 3.0, 1.5, 2.0, 3.0, 4.0, 8.0 };
    inline constexpr const char* noteNames[] = { "1/16", "1/8T", "1/8", "1/4T", "1/8D", "1/4", "1/2T", "1/4D", "1/2", "1/2D", "1 Bar", "2 Bars" };
    inline constexpr int numNotes = 12;
}
