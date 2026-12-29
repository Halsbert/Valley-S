#include "OriginParams.h"

namespace valley::origin2
{
    static std::vector<Param> makeParams()
    {
        std::vector<Param> list ((size_t) numParams);
        const auto put = [&list] (int i, std::string id, std::string name, float min, float max, float def, Shown shown, float centre = 0.0f, std::vector<std::string> choices = {})
        {
            list[(size_t) i] = { std::move (id), std::move (name), min, max, def, shown, centre, std::move (choices) };
        };
        const auto pick = [&put] (int i, std::string id, std::string name, std::vector<std::string> choices, int def)
        {
            const auto last = (float) choices.size() - 1.0f;
            put (i, std::move (id), std::move (name), 0, last, (float) def, Shown::choice, 0, std::move (choices));
        };

        put (volume, "volume", "Volume", -60, 12, -6, Shown::dB, -12);
        put (velocity, "velocity", "Velocity", 0, 100, 60, Shown::percent);
        pick (mode, "voiceMode", "Voice Mode", { "Poly", "Mono", "Legato" }, poly);
        put (polyphony, "polyphony", "Voices", 1, 16, 16, Shown::count);
        put (glide, "glide", "Glide", 0, 5000, 0, Shown::ms, 200);
        put (bendRange, "bendRange", "Bend Range", 0, 48, 2, Shown::steps);
        put (transpose, "transpose", "Transpose", -48, 48, 0, Shown::steps);
        put (masterTune, "masterTune", "Master Tune", -100, 100, 0, Shown::cents);

        for (int m = 0; m < numMacros; ++m)
            put (macro0 + m, "macro" + std::to_string (m + 1), "Macro " + std::to_string (m + 1), 0, 100, 0, Shown::percent);

        for (int o = 0; o < numOscs; ++o)
        {
            const std::string letter (1, (char) ('A' + o)), id = "osc" + letter, name = letter + " ";
            put (osc (o, oscOn), id + "On", name + "On", 0, 1, o == 0 ? 1.0f : 0.0f, Shown::toggle);
            pick (osc (o, oscEngine), id + "Engine", name + "Engine", { "Wavetable", "Granular", "Harmonic" }, 0);
            put (osc (o, oscPosition), id + "Pos", name + "Position", 0, 100, 50, Shown::percent);        // en Basic Shapes, la sierra
            put (osc (o, oscSemi), id + "Semi", name + "Tune", -48, 48, 0, Shown::steps);
            put (osc (o, oscFine), id + "Fine", name + "Fine", -100, 100, 0, Shown::cents);
            put (osc (o, oscLevel), id + "Level", name + "Level", -60, 6, 0, Shown::dB, -12);
            put (osc (o, oscPan), id + "Pan", name + "Pan", -100, 100, 0, Shown::pan);
            put (osc (o, oscPhase), id + "Phase", name + "Phase", 0, 360, 0, Shown::degrees);
            put (osc (o, oscRandom), id + "Rand", name + "Phase Random", 0, 100, 0, Shown::percent);
            pick (osc (o, oscRoute), id + "Route", name + "Route", { "Filter 1", "Direct", "Filter 2", "Filters 1+2" }, throughFilter);

            put (osc (o, oscSolo), id + "Solo", name + "Solo", 0, 1, 0, Shown::toggle);
            put (osc (o, oscUnison), id + "Unison", name + "Unison", 1, maxUnison, 1, Shown::count);
            put (osc (o, oscDetune), id + "Detune", name + "Detune", 0, 100, 14, Shown::cents, 20);
            put (osc (o, oscWidth), id + "Width", name + "Width", 0, 100, 60, Shown::percent);
            pick (osc (o, oscModType), id + "ModType", name + "Mod Type", { "Off", "PM", "FM", "AM", "Ring", "Sync" }, noMod);
            pick (osc (o, oscModSource), id + "ModFrom", name + "Mod Source", { "OSC A", "OSC B", "OSC C", "Sub" }, o == 0 ? modFromB : o == 1 ? modFromC : modFromSub);
            put (osc (o, oscModAmount), id + "ModAmt", name + "Mod Amount", 0, 100, 30, Shown::percent);
            pick (osc (o, oscWarp), id + "Warp", name + "Warp", { "Off", "Bend", "Asym", "Formant" }, noWarp);
            put (osc (o, oscWarpAmount), id + "WarpAmt", name + "Warp Amount", -100, 100, 30, Shown::bipolar);
            put (osc (o, oscFold), id + "Fold", name + "Fold", 0, 100, 0, Shown::percent);

            put (osc (o, grainSize), id + "GrainSize", name + "Grain Size", 5, 1000, 120, Shown::ms, 100);
            put (osc (o, grainDensity), id + "Density", name + "Grain Density", 0.5f, 200, 25, Shown::rate, 20);
            put (osc (o, grainJitter), id + "Jitter", name + "Grain Jitter", 0, 100, 40, Shown::percent);
            put (osc (o, grainSpray), id + "Spray", name + "Grain Spray", 0, 2000, 40, Shown::ms, 100);
            put (osc (o, grainPitch), id + "GrainPitch", name + "Grain Pitch", 0, 24, 0, Shown::semitones, 3);
            put (osc (o, grainShape), id + "GrainShape", name + "Grain Shape", 0, 100, 100, Shown::percent);
            put (osc (o, grainFreeze), id + "Freeze", name + "Freeze", 0, 1, 1, Shown::toggle);
            put (osc (o, grainSeed), id + "Seed", name + "Grain Seed", 0, 999, 1, Shown::count);

            put (osc (o, partials), id + "Partials", name + "Partials", 1, maxPartials, 64, Shown::count);
            put (osc (o, tilt), id + "Tilt", name + "Tilt", -24, 6, -6, Shown::slope);
            put (osc (o, oddEven), id + "OddEven", name + "Odd/Even", -100, 100, 0, Shown::oddEven);
            put (osc (o, focus), id + "Focus", name + "Focus", 0, 100, 30, Shown::percent);
            put (osc (o, stretch), id + "Stretch", name + "Stretch", -50, 100, 0, Shown::bipolar);
        }

        put (subOn, "subOn", "Sub On", 0, 1, 0, Shown::toggle);
        put (subLevel, "subLevel", "Sub Level", -60, 6, -6, Shown::dB, -12);
        pick (subOctave, "subOctave", "Sub Octave", { "-2 Oct", "-1 Oct", "0 Oct" }, 1);
        pick (subRoute, "subRoute", "Sub Route", { "Filter 1", "Direct", "Filter 2", "Filters 1+2" }, direct);
        put (subPhase, "subPhase", "Sub Phase", 0, 360, 0, Shown::degrees);
        put (subSolo, "subSolo", "Sub Solo", 0, 1, 0, Shown::toggle);
        put (drift, "drift", "Drift", 0, 100, 0, Shown::percent);
        put (variance, "variance", "Variance", 0, 100, 0, Shown::percent);

        for (int f = 0; f < numFilters; ++f)
        {
            const std::string id = f == 0 ? "filter" : "filter2", name = "Filter " + std::to_string (f + 1) + " ";
            put (flt (f, fltOn), id + "On", name + "On", 0, 1, f == 0 ? 1.0f : 0.0f, Shown::toggle);
            pick (flt (f, fltModel), id + "Model", name + "Model", { "Ladder Lowpass 24", "Ladder Lowpass 12", "Ladder Bandpass 12", "Ladder Highpass 24",
                                                                     "SVF Lowpass 12", "SVF Lowpass 24", "SVF Bandpass 12", "SVF Highpass 12", "SVF Highpass 24", "SVF Notch 12",
                                                                     "SVF Morph 12", "Formant", "Comb +", "Comb -" }, f == 0 ? ladderLow24 : svfLow12);
            put (flt (f, fltCutoff), id + "Cutoff", name + "Cutoff", lowestCutoff, highestCutoff, highestCutoff, Shown::pitch);
            put (flt (f, fltRes), id + "Res", name + "Resonance", 0, 100, 0, Shown::percent);
            put (flt (f, fltDrive), id + "Drive", name + "Drive", 0, 36, 0, Shown::dB);
            put (flt (f, fltKey), id + "Key", name + "Key Track", -100, 100, 0, Shown::bipolar);
            put (flt (f, fltEnv), id + "Env", name + "Env Amount", -96, 96, 0, Shown::semitones);
            put (flt (f, fltMix), id + "Mix", name + "Mix", 0, 100, 100, Shown::percent);
            put (flt (f, fltMorph), id + "Morph", name + "Morph", 0, 100, 0, Shown::percent);
        }
        pick (filterLink, "filterLink", "Filter Routing", { "Serial", "Parallel" }, serial);

        put (satOn, "satOn", "Saturation On", 0, 1, 0, Shown::toggle);
        pick (satType, "satType", "Saturation Type", { "Warm", "Soft Clip", "Fold" }, warmSat);
        put (satDrive, "satDrive", "Saturation Drive", 0, 36, 12, Shown::dB);
        put (satBias, "satBias", "Saturation Bias", -100, 100, 0, Shown::bipolar);
        put (satTone, "satTone", "Saturation Tone", hzToPitch (300), highestCutoff, hzToPitch (2500), Shown::pitch);
        put (satDynamics, "satDyn", "Saturation Dynamics", 0, 100, 50, Shown::percent);
        put (satMix, "satMix", "Saturation Mix", 0, 100, 100, Shown::percent);
        put (satOutput, "satOut", "Saturation Output", -24, 24, 0, Shown::dB);
        put (satProtect, "satProtect", "Saturation Protect", lowestCutoff, hzToPitch (500), hzToPitch (100), Shown::pitch);
        put (satAuto, "satAuto", "Saturation Auto Trim", 0, 1, 1, Shown::toggle);

        for (int e = 0; e < numEnvs; ++e)
        {
            const auto n = std::to_string (e + 1), id = "env" + n, name = "ENV " + n + " ";
            put (env (e, envAttack), id + "Attack", name + "Attack", 0, 20000, e == 0 ? 1.0f : 0.0f, Shown::ms, 250);
            put (env (e, envDecay), id + "Decay", name + "Decay", 1, 20000, e == 0 ? 400.0f : 300.0f, Shown::ms, 400);
            put (env (e, envSustain), id + "Sustain", name + "Sustain", 0, 100, e == 0 ? 100.0f : 0.0f, Shown::percent);
            put (env (e, envRelease), id + "Release", name + "Release", 1, 20000, e == 0 ? 60.0f : 200.0f, Shown::ms, 400);
            put (env (e, envAttackCurve), id + "CurveA", name + "Attack Curve", -100, 100, 0, Shown::bipolar);
            put (env (e, envDecayCurve), id + "CurveD", name + "Decay Curve", -100, 100, 50, Shown::bipolar);
            put (env (e, envReleaseCurve), id + "CurveR", name + "Release Curve", -100, 100, 50, Shown::bipolar);
        }

        std::vector<std::string> beats (beatNames, beatNames + numBeats);
        for (int l = 0; l < numLfos; ++l)
        {
            const auto n = std::to_string (l + 1), id = "lfo" + n, name = "LFO " + n + " ";
            pick (lfo (l, lfoShape), id + "Shape", name + "Shape", { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "S&H", "Random" }, sine);
            put (lfo (l, lfoSync), id + "Sync", name + "Sync", 0, 1, 1, Shown::toggle);
            put (lfo (l, lfoHz), id + "Hz", name + "Rate", 0.01f, 40, 1, Shown::hz, 2);
            pick (lfo (l, lfoBeats), id + "Beats", name + "Division", beats, 9);
            put (lfo (l, lfoPhase), id + "Phase", name + "Phase", 0, 360, 0, Shown::degrees);
            pick (lfo (l, lfoTrigger), id + "Trigger", name + "Trigger", { "Note", "Free" }, perNote);
            pick (lfo (l, lfoPolarity), id + "Polarity", name + "Polarity", { "Bipolar", "Unipolar" }, 0);
        }

        for (int r = 0; r < numRoutes; ++r)
        {
            const auto n = std::to_string (r + 1), id = "mod" + n, name = "Mod " + n + " ";
            put (route (r, routeOn), id + "On", name + "On", 0, 1, 1, Shown::toggle);
            pick (route (r, routeSource), id + "Source", name + "Source", sourceNames(), noSource);
            pick (route (r, routeDest), id + "Dest", name + "Destination", destNames(), noDest);
            put (route (r, routeAmount), id + "Amount", name + "Amount", -100, 100, 0, Shown::bipolar);
        }
        return list;
    }

    const std::vector<Param>& params()
    {
        static const auto list = makeParams();
        return list;
    }

    const std::vector<std::string>& sourceNames()
    {
        static const auto list = []
        {
            std::vector<std::string> n { "Off" };
            for (int i = 1; i <= numLfos; ++i)   n.push_back ("LFO " + std::to_string (i));
            for (int i = 1; i <= numEnvs; ++i)   n.push_back ("ENV " + std::to_string (i));
            for (int i = 1; i <= numMacros; ++i) n.push_back ("Macro " + std::to_string (i));
            for (auto* t : { "Velocity", "Note", "Mod Wheel", "Pressure", "Slide", "Pitch Bend", "Random" }) n.push_back (t);
            return n;
        }();
        return list;
    }

    const std::vector<std::string>& destNames()
    {
        static const auto list = []
        {
            std::vector<std::string> n { "Off", "Pitch" };
            for (auto* what : { "Position", "Tune", "Fine", "Level", "Pan" })
                for (int o = 0; o < numOscs; ++o) n.push_back (std::string (1, (char) ('A' + o)) + " " + what);
            n.push_back ("Sub Level");
            for (auto* t : { "Cutoff", "Resonance", "Drive", "Env", "Mix" }) n.push_back (std::string ("Filter 1 ") + t);
            for (int e = 1; e <= numEnvs; ++e)
                for (auto* t : { "Attack", "Decay", "Sustain", "Release" }) n.push_back ("ENV " + std::to_string (e) + " " + t);
            for (int l = 1; l <= numLfos; ++l) n.push_back ("LFO " + std::to_string (l) + " Rate");
            n.push_back ("Volume");
            for (auto* what : { "Mod Amount", "Warp", "Fold", "Detune", "Width", "Grain Size", "Density", "Spray", "Grain Pitch", "Tilt", "Odd/Even", "Focus", "Stretch" })
                for (int o = 0; o < numOscs; ++o) n.push_back (std::string (1, (char) ('A' + o)) + " " + what);
            n.push_back ("Drift");
            for (auto* t : { "Cutoff", "Resonance", "Drive", "Env", "Mix" }) n.push_back (std::string ("Filter 2 ") + t);
            for (auto* t : { "Drive", "Bias", "Tone", "Dynamics", "Mix", "Output" }) n.push_back (std::string ("Sat ") + t);
            for (auto* t : { "Filter 1 Morph", "Filter 2 Morph" }) n.push_back (t);
            return n;
        }();
        return list;
    }

    int indexOf (const std::string& id)
    {
        const auto& list = params();
        for (size_t i = 0; i < list.size(); ++i)
            if (list[i].id == id) return (int) i;
        return -1;
    }
}
