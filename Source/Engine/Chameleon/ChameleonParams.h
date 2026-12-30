#pragma once

/*
    Los parámetros de Chameleon, por su número. Se guardan por su id (ChameleonSpecs.cpp), pero la automatización y las pruebas van por orden:
    lo nuevo, siempre al final de todo.
*/
namespace valley::chameleon
{
    inline constexpr int numLfos = 2, numRoutes = 8;

    enum Param
    {
        volume, pan, transpose, tune, voiceMode, glide, voices, bendRange, velAmount, start,
        filterOn, filterType, cutoff, resonance, filterEnv, filterKey, filterVel,
        ampA, ampH, ampD, ampS, ampR,
        fltA, fltD, fltS, fltR,
        modA, modD, modS, modR,
        lfo0,
        lfoFields = 7,
        route0 = lfo0 + numLfos * lfoFields,
        routeFields = 4,
        legatoTime = route0 + numRoutes * routeFields, legatoAttack,
        numParams
    };
    enum LfoField { lfoShape, lfoRate, lfoSync, lfoNote, lfoTrigger, lfoPhase, lfoFade };
    enum RouteField { routeSource, routeDest, routeAmount, routeVia };
    constexpr int lfo (int which, int field)        { return lfo0 + which * lfoFields + field; }
    constexpr int route (int which, int field)      { return route0 + which * routeFields + field; }

    enum VoiceMode { poly, mono, legato };
    enum FilterType { low12, low24, band12, high12, high24, notch12, numFilterTypes };
    enum LfoShape { sine, triangle, sawUp, sawDown, square, hold, wander, numLfoShapes };

    enum Source { noSource, fromVelocity, fromKey, fromRandom, fromWheel, fromBend, fromPressure, fromSlide, fromExpression, fromFilterEnv, fromModEnv, fromLfo1, fromLfo2, numSources };
    enum Dest { noDest, toPitch, toCutoff, toResonance, toVolume, toPan, toStart, toLfoRate1, toLfoRate2, numDests };

    /** Lo que mueve una ruta al 100 %. */
    inline constexpr float pitchReach = 24.0f, cutoffReach = 60.0f, volumeReach = 24.0f, rateReach = 4.0f;     // semitonos, semitonos, dB y octavas

    /** Las divisiones del LFO, en tiempos. */
    inline constexpr double noteBeats[] = { 32, 16, 8, 4, 3, 2, 1.5, 4.0 / 3, 1, 0.75, 2.0 / 3, 0.5, 0.375, 1.0 / 3, 0.25, 1.0 / 6, 0.125 };
    inline constexpr const char* noteNames[] = { "8 Bars", "4 Bars", "2 Bars", "1/1", "1/2D", "1/2", "1/4D", "1/2T", "1/4", "1/8D", "1/4T", "1/8", "1/16D", "1/8T", "1/16", "1/16T", "1/32" };
}
