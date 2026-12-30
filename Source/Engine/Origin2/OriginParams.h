#pragma once

#include <array>
#include <cmath>
#include <iterator>
#include <string>
#include <vector>

/*
    Los parámetros de ORIGIN. Lo que se guarda en los proyectos es el id de cada uno, así que:
      - un id no cambia nunca y no se reutiliza;
      - las opciones (modelos, orígenes, destinos…) se guardan por su número: solo se añade al final.
    El orden de los índices sí puede cambiar: por eso en el código no hay números, solo nombres.
*/
namespace valley::origin2
{
    inline constexpr int numOscs = 3, numFilters = 2, numEnvs = 4, numLfos = 8, numMacros = 8, numRoutes = 16, numSteps = 16;       // pasos del secuenciador; y puntos de un LFO dibujado

    /** Cómo se escribe un valor. */
    enum class Shown { percent, bipolar, dB, steps, semitones, cents, pan, degrees, ms, hz, pitch, choice, toggle, count, rate, slope, oddEven, plain };

    struct Param
    {
        std::string id, name;
        float min = 0, max = 1, def = 0;
        Shown shown = Shown::percent;
        float centre = 0;                   // si no es 0, lo que queda a mitad del mando
        std::vector<std::string> choices;
    };

    enum { oscOn, oscEngine, oscPosition, oscSemi, oscFine, oscLevel, oscPan, oscPhase, oscRandom, oscRoute,
           oscSolo, oscUnison, oscDetune, oscWidth, oscModType, oscModSource, oscModAmount, oscWarp, oscWarpAmount, oscFold,
           grainSize, grainDensity, grainJitter, grainSpray, grainPitch, grainShape, grainFreeze, grainSeed,     // Granular
           partials, tilt, oddEven, focus, stretch,                                                             // Harmonic
           oscParams };
    enum { fltOn, fltModel, fltCutoff, fltRes, fltDrive, fltKey, fltEnv, fltMix, fltMorph, fltParams };
    enum { envAttack, envDecay, envSustain, envRelease, envAttackCurve, envDecayCurve, envReleaseCurve, envParams };
    enum { lfoShape, lfoSync, lfoHz, lfoBeats, lfoPhase, lfoTrigger, lfoPolarity, lfoSmooth, lfoDelay, lfoRise, lfoParams };
    enum { routeOn, routeSource, routeDest, routeAmount, routeCurve, routeVia, routeParams };

    /** Cuántos efectos de fuera caben en la cadena (de los de Valley o VST3), y cuántos mandos de esos efectos puede mover la matriz. */
    inline constexpr int numInserts = 4, numGuestKnobs = 8;
    /** Los efectos, en el orden en el que salen de serie. Cada uno, con sus mandos seguidos; y detrás de los siete propios, los sitios para los de fuera. */
    enum FxKind { fxDrive, fxEq, fxMultiband, fxChorus, fxPhaser, fxDelay, fxReverb, fxInsert, numFx = fxInsert + numInserts };
    inline constexpr int numOwnFx = fxInsert;
    enum FxIndex
    {
        drvOn, drvType, drvAmount, drvLow, drvTone, drvMix, drvOutput,
        eqOn, eqCut, eqLowHz, eqLowGain, eqOneHz, eqOneGain, eqOneQ, eqTwoHz, eqTwoGain, eqTwoQ, eqHighHz, eqHighGain,
        mbOn, mbLowHz, mbHighHz, mbDown, mbUp, mbTime, mbLowGain, mbMidGain, mbHighGain, mbMix,
        choOn, choRate, choDepth, choDelay, choFeedback, choWidth, choMix,
        phaOn, phaStages, phaRate, phaDepth, phaCentre, phaFeedback, phaWidth, phaMix,
        dlyOn, dlyMode, dlySync, dlyBeats, dlyTime, dlyFeedback, dlyLow, dlyHigh, dlyMix,
        revOn, revSize, revDecay, revPre, revLow, revDamp, revWidth, revMix,
        fxSlot,                                                 // qué efecto hay en cada sitio
        fxLane = fxSlot + numFx,                                // por qué camino va cada efecto
        fxParallel = fxLane + numFx, fxMono, fxTails,
        insOn, insMix = insOn + numInserts,                     // los de fuera: encendido y mezcla. Lo demás es suyo
        numFxParams = insMix + numInserts
    };
    inline constexpr int fxOnParam[] = { drvOn, eqOn, mbOn, choOn, phaOn, dlyOn, revOn, insOn, insOn + 1, insOn + 2, insOn + 3 };
    static_assert (std::size (fxOnParam) == numFx);

    enum Index
    {
        volume, velocity, mode, polyphony, glide, bendRange, transpose, masterTune,
        macro0,
        osc0 = macro0 + numMacros,
        subOn = osc0 + numOscs * oscParams, subLevel, subOctave, subRoute, subPhase, subSolo,
        drift, variance,
        filterOn, filterModel, filterCutoff, filterRes, filterDrive, filterKey, filterEnv, filterMix, filterMorph,       // el filtro 1
        filterLink = filterOn + numFilters * fltParams,                                                      // y seguido, el 2
        satOn, satType, satDrive, satBias, satTone, satDynamics, satMix, satOutput, satProtect, satAuto,
        env0,
        lfo0 = env0 + numEnvs * envParams,
        route0 = lfo0 + numLfos * lfoParams,
        seqStep0 = route0 + numRoutes * routeParams, seqLength = seqStep0 + numSteps, seqBeats, seqGlide, seqSwing, seqTrigger,
        followGain, followAttack, followRelease,
        fx0,
        numParams = fx0 + numFxParams
    };
    constexpr int osc (int o, int p)        { return osc0 + o * oscParams + p; }
    constexpr int flt (int f, int p)        { return filterOn + f * fltParams + p; }
    constexpr int env (int e, int p)        { return env0 + e * envParams + p; }
    constexpr int lfo (int l, int p)        { return lfo0 + l * lfoParams + p; }
    constexpr int route (int r, int p)      { return route0 + r * routeParams + p; }
    constexpr int fxp (int p)               { return fx0 + p; }

    enum Mode { poly, mono, legato };
    /** Por dónde va cada fuente. En serie, el primer filtro da al segundo: ahí, ir por los dos es lo mismo que entrar por el primero. */
    enum Route { throughFilter, direct, throughSecond, throughBoth, numPaths };
    enum FilterOrder { serial, parallel };
    enum SatType { warmSat, softSat, foldSat, numSatTypes };
    enum OscEngine { wavetable, granular, harmonic, numOscEngines };
    /** PM mueve la fase: el índice es el mismo en todo el teclado. FM mueve la frecuencia: con el mismo Amount, cuanto más grave el que modula, más índice. */
    enum ModType { noMod, phaseMod, freqMod, ampMod, ringMod, syncMod, numModTypes };
    /** Quién modula. Si es el propio oscilador, es realimentación (y en Sync, su nota). */
    enum ModSource { modFromA, modFromB, modFromC, modFromSub, numModSources };
    enum WarpType { noWarp, bendWarp, asymWarp, formantWarp, numWarps };
    inline constexpr int maxUnison = 16, maxPartials = 128, maxGrains = 32;
    /** Los catorce primeros llegaron antes que los demás. Cómo se llama cada uno, a qué familia pertenece y qué mueve en él Morph está en OriginModels.h. */
    enum FilterModel { ladderLow24, ladderLow12, ladderBand12, ladderHigh24, svfLow12, svfLow24, svfBand12, svfHigh12, svfHigh24, svfNotch, svfMorph, formant, combPlus, combMinus,
                       ladderLow6, ladderLow18, ladderBand24, ladderHigh12, ladderNotch, ladderDirty,
                       diodeLow24, acidLow18, otaLow12, otaLow24, otaBand12, otaHigh24, semMorph, semBand, sallenLow, sallenHigh, cmosMorph, screamLow, screamBand,
                       svfLow6, svfLow18, svfLow36, svfLow48, svfHigh6, svfHigh18, svfHigh36, svfHigh48, svfBand24, svfPeak12, svfPeak24, svfNotch24, svfReject,
                       morph24, morphPeak, morphNotch, morphBand, djFilter,
                       lowHigh, lowBand, lowPeak, lowNotch, highBand, highPeak, highNotch, bandPeak, bandNotch, peakPeak, peakNotch, notchNotch, lowLow, highHigh, bandBand,
                       lowShelf6, lowShelf12, bellFilter, highShelf6, highShelf12, tiltFilter, lowBoost,
                       formantFemale, formantChild, formantTalk,
                       combHighPlus, combHighMinus, combBandPlus, combBandMinus, twinPlus, twinMinus, dirtyLowPlus, dirtyLowMinus, dirtyBandPlus, dirtyBandMinus,
                       flangeLowPlus, flangeLowMinus, flangeHighPlus, flangeHighMinus, flangeBandPlus, flangeBandMinus,
                       phaseLowPlus, phaseLowMinus, phaseHighPlus, phaseHighMinus, phaseBandPlus, phaseBandMinus, phaseStages,
                       diffusor, chamber, allpassLoop, smallReverb, chordStrings, modalBody,
                       ringFilter, ringWide, shiftFilter, barberPole, holdFilter, holdDifference, lowpassGate, drawnFilter, numFilterModels };
    constexpr bool isComb (int model)       { return model == combPlus || model == combMinus; }
    constexpr bool isFormant (int model)    { return model == formant || (model >= formantFemale && model <= formantTalk); }
    enum LfoShape { sine, triangle, sawUp, sawDown, square, sampleHold, smoothRandom, drawn, numLfoShapes };
    /** Con cada nota, por su cuenta (o con la canción) o una sola vuelta por nota. */
    enum LfoTrigger { perNote, freeRunning, oneShot };
    enum DriveType { tubeDrive, softDrive, hardDrive, foldDrive, numDriveTypes };

    /** El corte se guarda en semitonos (nota MIDI) y se escribe en Hz: así un barrido suena parejo de punta a punta. */
    inline constexpr float lowestCutoff = 15.486820f, highestCutoff = 135.076233f;      // 20 Hz y 20 kHz
    inline float pitchToHz (float note)     { return 440.0f * std::exp2 ((note - 69.0f) / 12.0f); }
    inline float hzToPitch (float hz)       { return 69.0f + 12.0f * std::log2 (hz / 440.0f); }

    /** Negras de cada valor del LFO sincronizado. */
    inline constexpr double beatLengths[] = { 32, 16, 8, 4, 6, 3, 2, 8.0 / 3.0, 1.5, 1, 4.0 / 3.0, 0.75, 0.5, 2.0 / 3.0, 0.375, 0.25, 1.0 / 3.0, 0.125, 1.0 / 6.0, 0.0625 };
    inline constexpr const char* beatNames[] = { "8 Bars", "4 Bars", "2 Bars", "1 Bar", "1 Bar D", "1/2 D", "1/2", "1/1 T", "1/4 D", "1/4", "1/2 T", "1/8 D", "1/8", "1/4 T", "1/16 D", "1/16", "1/8 T", "1/32", "1/16 T", "1/64" };
    inline constexpr int numBeats = 20;

    // ── Matriz ────────────────────────────────────────────────────────────────────────────────────────────────────
    enum Source
    {
        noSource, fromLfo, fromEnv = fromLfo + numLfos, fromMacro = fromEnv + numEnvs, fromVelocity = fromMacro + numMacros,
        fromNote, fromWheel, fromPressure, fromSlide, fromBend, fromRandom, fromSeq, fromFollower, numSources
    };
    /** Los que van de −1 a 1 (los LFO, según su polaridad). */
    constexpr bool goesBothWays (int s)     { return s == fromNote || s == fromBend || s == fromRandom || s == fromSeq; }

    enum Dest
    {
        noDest, toPitch, toPosition, toSemi = toPosition + numOscs, toFine = toSemi + numOscs, toLevel = toFine + numOscs, toPan = toLevel + numOscs,
        toSub = toPan + numOscs, toCutoff, toRes, toDrive, toFilterEnv, toFilterMix,
        toEnv,                                                  // Attack, Decay, Sustain y Release de cada una
        toLfoRate = toEnv + numEnvs * 4, toVolume = toLfoRate + numLfos,
        toModAmount, toWarp = toModAmount + numOscs, toFold = toWarp + numOscs, toDetune = toFold + numOscs, toWidth = toDetune + numOscs,
        toGrainSize = toWidth + numOscs, toDensity = toGrainSize + numOscs, toSpray = toDensity + numOscs, toGrainPitch = toSpray + numOscs,
        toTilt = toGrainPitch + numOscs, toOddEven = toTilt + numOscs, toFocus = toOddEven + numOscs, toStretch = toFocus + numOscs,
        toDrift = toStretch + numOscs,
        toSecondCutoff, toSecondRes, toSecondDrive, toSecondEnv, toSecondMix,                   // el filtro 2, en el orden del 1
        toSatDrive, toSatBias, toSatTone, toSatDynamics, toSatMix, toSatOutput,
        toFirstMorph, toSecondMorph,
        toFx,                                                   // los de los efectos, en el orden de fxDestParams
        toDriveAmount = toFx, toDriveTone, toDriveMix, toEqOneHz, toEqOneGain, toEqTwoHz, toEqTwoGain, toMultibandMix, toChorusRate, toChorusDepth, toChorusMix,
        toPhaserCentre, toPhaserDepth, toPhaserMix, toDelayTime, toDelayFeedback, toDelayMix, toReverbSize, toReverbDecay, toReverbMix, toParallel,
        toInsertMix, toGuest = toInsertMix + numInserts,        // toGuest: mandos de los efectos de fuera. Cuál es cada uno lo lleva Origin2
        numDests = toGuest + numGuestKnobs
    };
    inline constexpr int fxDestParams[] = { drvAmount, drvTone, drvMix, eqOneHz, eqOneGain, eqTwoHz, eqTwoGain, mbMix, choRate, choDepth, choMix,
                                            phaCentre, phaDepth, phaMix, dlyTime, dlyFeedback, dlyMix, revSize, revDecay, revMix, fxParallel, insMix, insMix + 1, insMix + 2, insMix + 3 };
    static_assert (std::size (fxDestParams) == toGuest - toFx);
    /** Los efectos son de todas las notas: los mueve lo que es de todas y, de lo demás, la última. */
    constexpr bool isFxDest (int d)         { return d >= toFx; }
    /** Los destinos de cada oscilador que llegaron en la fase 2, en el mismo orden. */
    inline constexpr int laterOscParams[] = { oscModAmount, oscWarpAmount, oscFold, oscDetune, oscWidth, grainSize, grainDensity, grainSpray, grainPitch, tilt, oddEven, focus, stretch };

    /** El parámetro que mueve cada destino (−1: Pitch, que no es un mando, o uno de un efecto de fuera). El reparto se hace en el recorrido del mando. */
    inline int destParam (int d)
    {
        if (d >= toPosition && d < toSemi)      return osc (d - toPosition, oscPosition);
        if (d >= toSemi && d < toFine)          return osc (d - toSemi, oscSemi);
        if (d >= toFine && d < toLevel)         return osc (d - toFine, oscFine);
        if (d >= toLevel && d < toPan)          return osc (d - toLevel, oscLevel);
        if (d >= toPan && d < toSub)            return osc (d - toPan, oscPan);
        if (d >= toEnv && d < toLfoRate)        return env ((d - toEnv) / 4, (d - toEnv) % 4);
        if (d >= toLfoRate && d < toVolume)     return lfo (d - toLfoRate, lfoHz);
        if (d >= toModAmount && d < toDrift)    return osc ((d - toModAmount) % numOscs, laterOscParams[(d - toModAmount) / numOscs]);
        if (d >= toGuest)                       return -1;
        if (isFxDest (d))                       return fx0 + fxDestParams[d - toFx];
        switch (d)
        {
            case toSub: return subLevel;
            case toCutoff: return filterCutoff;
            case toRes: return filterRes;
            case toDrive: return filterDrive;
            case toFilterEnv: return filterEnv;
            case toFilterMix: return filterMix;
            case toVolume: return volume;
            case toDrift: return drift;
            case toSecondCutoff: return flt (1, fltCutoff);
            case toSecondRes: return flt (1, fltRes);
            case toSecondDrive: return flt (1, fltDrive);
            case toSecondEnv: return flt (1, fltEnv);
            case toSecondMix: return flt (1, fltMix);
            case toSatDrive: return satDrive;
            case toSatBias: return satBias;
            case toSatTone: return satTone;
            case toSatDynamics: return satDynamics;
            case toSatMix: return satMix;
            case toSatOutput: return satOutput;
            case toFirstMorph: return flt (0, fltMorph);
            case toSecondMorph: return flt (1, fltMorph);
            default: return -1;
        }
    }
    /** El destino que mueve ese mando del filtro (Cutoff, Resonance, Drive, Env, Mix o Morph), dicho por el del filtro 1. */
    constexpr int filterDest (int f, int first)     { return f == 0 ? first : first == toFirstMorph ? toSecondMorph : first - toCutoff + toSecondCutoff; }
    inline constexpr float pitchSpan = 96.0f;                   // Pitch al 100 %: de −48 a 48 semitonos

    /** El recorrido de un mando: de su valor a 0–1 y vuelta, como los de Valley (juce::NormalisableRange con su centro). */
    struct Range
    {
        float low = 0, high = 1, skew = 1;
        static Range of (const Param& p)
        {
            Range r { p.min, p.max, 1.0f };
            if (p.centre > p.min && p.centre < p.max) r.skew = std::log (0.5f) / std::log ((p.centre - p.min) / (p.max - p.min));
            return r;
        }
        float to (float v) const            { const float t = (v - low) / (high - low); return skew == 1.0f ? t : std::pow (t < 0 ? 0 : t, skew); }
        float from (float t) const          { t = t < 0 ? 0 : (t > 1 ? 1 : t); return low + (high - low) * (skew == 1.0f ? t : std::exp (std::log (t + 1.0e-30f) / skew)); }
    };

    const std::vector<Param>& params();
    const std::vector<std::string>& sourceNames();
    const std::vector<std::string>& destNames();
    const char* fxName (int kind);
    /** −1 si no existe. */
    int indexOf (const std::string& id);
}
