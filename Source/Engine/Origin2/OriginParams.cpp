#include "OriginModels.h"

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
            pick (flt (f, fltModel), id + "Model", name + "Model", modelNames(), f == 0 ? ladderLow24 : svfLow12);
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
            pick (lfo (l, lfoShape), id + "Shape", name + "Shape", { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "S&H", "Random", "Drawn" }, sine);
            put (lfo (l, lfoSync), id + "Sync", name + "Sync", 0, 1, 1, Shown::toggle);
            put (lfo (l, lfoHz), id + "Hz", name + "Rate", 0.01f, 40, 1, Shown::hz, 2);
            pick (lfo (l, lfoBeats), id + "Beats", name + "Division", beats, 9);
            put (lfo (l, lfoPhase), id + "Phase", name + "Phase", 0, 360, 0, Shown::degrees);
            pick (lfo (l, lfoTrigger), id + "Trigger", name + "Trigger", { "Note", "Free", "One Shot" }, perNote);
            pick (lfo (l, lfoPolarity), id + "Polarity", name + "Polarity", { "Bipolar", "Unipolar" }, 0);
            put (lfo (l, lfoSmooth), id + "Smooth", name + "Smooth", 0, 100, 0, Shown::percent);
            put (lfo (l, lfoDelay), id + "Delay", name + "Delay", 0, 10000, 0, Shown::ms, 800);
            put (lfo (l, lfoRise), id + "Rise", name + "Rise", 0, 10000, 0, Shown::ms, 800);
        }

        for (int r = 0; r < numRoutes; ++r)
        {
            const auto n = std::to_string (r + 1), id = "mod" + n, name = "Mod " + n + " ";
            put (route (r, routeOn), id + "On", name + "On", 0, 1, 1, Shown::toggle);
            pick (route (r, routeSource), id + "Source", name + "Source", sourceNames(), noSource);
            pick (route (r, routeDest), id + "Dest", name + "Destination", destNames(), noDest);
            put (route (r, routeAmount), id + "Amount", name + "Amount", -100, 100, 0, Shown::bipolar);
            put (route (r, routeCurve), id + "Curve", name + "Curve", -100, 100, 0, Shown::bipolar);
            pick (route (r, routeVia), id + "Via", name + "Via", sourceNames(), noSource);
        }

        for (int s = 0; s < numSteps; ++s)
        {
            const auto n = std::to_string (s + 1);
            put (seqStep0 + s, "seqStep" + n, "Seq Step " + n, -100, 100, 0, Shown::bipolar);
        }
        put (seqLength, "seqLength", "Seq Length", 1, numSteps, numSteps, Shown::count);
        pick (seqBeats, "seqBeats", "Seq Rate", beats, 15);
        put (seqGlide, "seqGlide", "Seq Glide", 0, 100, 0, Shown::percent);
        put (seqSwing, "seqSwing", "Seq Swing", 0, 100, 0, Shown::percent);
        pick (seqTrigger, "seqTrigger", "Seq Trigger", { "Note", "Song" }, 1);
        put (followGain, "followGain", "Follower Gain", -24, 24, 0, Shown::dB);
        put (followAttack, "followAttack", "Follower Attack", 0.5f, 200, 5, Shown::ms, 15);
        put (followRelease, "followRelease", "Follower Release", 5, 2000, 150, Shown::ms, 150);

        // ── Efectos
        const auto fx = [&put] (int i, std::string id, std::string name, float min, float max, float def, Shown shown, float centre = 0.0f) { put (fxp (i), "fx" + id, std::move (name), min, max, def, shown, centre); };
        const auto option = [&pick] (int i, std::string id, std::string name, std::vector<std::string> choices, int def) { pick (fxp (i), "fx" + id, std::move (name), std::move (choices), def); };
        const auto note = [] (float hz) { return hzToPitch (hz); };
        fx (drvOn, "DriveOn", "FX Drive On", 0, 1, 0, Shown::toggle);
        option (drvType, "DriveType", "FX Drive Type", { "Tube", "Soft", "Hard", "Fold" }, tubeDrive);
        fx (drvAmount, "DriveAmount", "FX Drive Amount", 0, 36, 12, Shown::dB);
        fx (drvLow, "DriveLow", "FX Drive Protect", lowestCutoff, note (1000), note (90), Shown::pitch);
        fx (drvTone, "DriveTone", "FX Drive Tone", note (500), highestCutoff, note (8000), Shown::pitch);
        fx (drvMix, "DriveMix", "FX Drive Mix", 0, 100, 100, Shown::percent);
        fx (drvOutput, "DriveOut", "FX Drive Output", -24, 12, 0, Shown::dB);

        fx (eqOn, "EqOn", "EQ On", 0, 1, 0, Shown::toggle);
        fx (eqCut, "EqCut", "EQ Low Cut", lowestCutoff, note (1000), lowestCutoff, Shown::pitch);
        fx (eqLowHz, "EqLowHz", "EQ Low Freq", note (30), note (1000), note (110), Shown::pitch);
        fx (eqLowGain, "EqLowGain", "EQ Low Gain", -18, 18, 0, Shown::dB);
        fx (eqOneHz, "EqMid1Hz", "EQ Mid 1 Freq", note (40), note (16000), note (400), Shown::pitch);
        fx (eqOneGain, "EqMid1Gain", "EQ Mid 1 Gain", -18, 18, 0, Shown::dB);
        fx (eqOneQ, "EqMid1Q", "EQ Mid 1 Q", 0.3f, 12, 1, Shown::plain, 1.5f);
        fx (eqTwoHz, "EqMid2Hz", "EQ Mid 2 Freq", note (40), note (16000), note (2500), Shown::pitch);
        fx (eqTwoGain, "EqMid2Gain", "EQ Mid 2 Gain", -18, 18, 0, Shown::dB);
        fx (eqTwoQ, "EqMid2Q", "EQ Mid 2 Q", 0.3f, 12, 1, Shown::plain, 1.5f);
        fx (eqHighHz, "EqHighHz", "EQ High Freq", note (1000), note (18000), note (8000), Shown::pitch);
        fx (eqHighGain, "EqHighGain", "EQ High Gain", -18, 18, 0, Shown::dB);

        fx (mbOn, "MultiOn", "Multiband On", 0, 1, 0, Shown::toggle);
        fx (mbLowHz, "MultiLowHz", "Multiband Low Split", note (40), note (800), note (150), Shown::pitch);
        fx (mbHighHz, "MultiHighHz", "Multiband High Split", note (1000), note (12000), note (2500), Shown::pitch);
        fx (mbDown, "MultiDown", "Multiband Down", 0, 100, 60, Shown::percent);
        fx (mbUp, "MultiUp", "Multiband Up", 0, 100, 30, Shown::percent);
        fx (mbTime, "MultiTime", "Multiband Time", 10, 1000, 100, Shown::percent, 100);
        fx (mbLowGain, "MultiLowGain", "Multiband Low Gain", -18, 18, 0, Shown::dB);
        fx (mbMidGain, "MultiMidGain", "Multiband Mid Gain", -18, 18, 0, Shown::dB);
        fx (mbHighGain, "MultiHighGain", "Multiband High Gain", -18, 18, 0, Shown::dB);
        fx (mbMix, "MultiMix", "Multiband Mix", 0, 100, 100, Shown::percent);

        fx (choOn, "ChorusOn", "Chorus On", 0, 1, 0, Shown::toggle);
        fx (choRate, "ChorusRate", "Chorus Rate", 0.01f, 10, 0.5f, Shown::hz, 0.8f);
        fx (choDepth, "ChorusDepth", "Chorus Depth", 0, 100, 40, Shown::percent);
        fx (choDelay, "ChorusDelay", "Chorus Delay", 0.5f, 30, 8, Shown::ms, 6);
        fx (choFeedback, "ChorusFeedback", "Chorus Feedback", -95, 95, 0, Shown::bipolar);
        fx (choWidth, "ChorusWidth", "Chorus Width", 0, 100, 100, Shown::percent);
        fx (choMix, "ChorusMix", "Chorus Mix", 0, 100, 50, Shown::percent);

        fx (phaOn, "PhaserOn", "Phaser On", 0, 1, 0, Shown::toggle);
        option (phaStages, "PhaserStages", "Phaser Stages", { "4", "6", "8", "12" }, 1);
        fx (phaRate, "PhaserRate", "Phaser Rate", 0.01f, 10, 0.3f, Shown::hz, 0.8f);
        fx (phaDepth, "PhaserDepth", "Phaser Depth", 0, 100, 50, Shown::percent);
        fx (phaCentre, "PhaserCenter", "Phaser Center", note (100), note (10000), note (900), Shown::pitch);
        fx (phaFeedback, "PhaserFeedback", "Phaser Feedback", -95, 95, 30, Shown::bipolar);
        fx (phaWidth, "PhaserWidth", "Phaser Width", 0, 100, 50, Shown::percent);
        fx (phaMix, "PhaserMix", "Phaser Mix", 0, 100, 50, Shown::percent);

        fx (dlyOn, "DelayOn", "Delay On", 0, 1, 0, Shown::toggle);
        option (dlyMode, "DelayMode", "Delay Mode", { "Stereo", "Ping-Pong" }, 0);
        fx (dlySync, "DelaySync", "Delay Sync", 0, 1, 1, Shown::toggle);
        option (dlyBeats, "DelayBeats", "Delay Division", beats, 11);
        fx (dlyTime, "DelayTime", "Delay Time", 1, 2000, 375, Shown::ms, 300);
        fx (dlyFeedback, "DelayFeedback", "Delay Feedback", 0, 100, 40, Shown::percent);
        fx (dlyLow, "DelayLow", "Delay Low Cut", lowestCutoff, note (2000), note (180), Shown::pitch);
        fx (dlyHigh, "DelayHigh", "Delay High Cut", note (500), highestCutoff, note (6500), Shown::pitch);
        fx (dlyMix, "DelayMix", "Delay Mix", 0, 100, 25, Shown::percent);

        fx (revOn, "ReverbOn", "Reverb On", 0, 1, 0, Shown::toggle);
        fx (revSize, "ReverbSize", "Reverb Size", 0, 100, 50, Shown::percent);
        fx (revDecay, "ReverbDecay", "Reverb Decay", 100, 30000, 2200, Shown::ms, 2500);
        fx (revPre, "ReverbPre", "Reverb Pre-Delay", 0, 250, 12, Shown::ms, 40);
        fx (revLow, "ReverbLow", "Reverb Low Cut", lowestCutoff, note (1000), note (180), Shown::pitch);
        fx (revDamp, "ReverbDamp", "Reverb Damping", note (500), highestCutoff, note (5500), Shown::pitch);
        fx (revWidth, "ReverbWidth", "Reverb Width", 0, 100, 100, Shown::percent);
        fx (revMix, "ReverbMix", "Reverb Mix", 0, 100, 22, Shown::percent);

        std::vector<std::string> kinds;
        for (int k = 0; k < numFx; ++k) kinds.push_back (fxName (k));
        for (int k = 0; k < numFx; ++k)
        {
            option (fxSlot + k, "Slot" + std::to_string (k + 1), "FX Slot " + std::to_string (k + 1), kinds, k);
            option (fxLane + k, std::string ("Lane") + std::to_string (k + 1), std::string ("FX ") + fxName (k) + " Lane", { "A", "B" }, 0);
        }
        fx (fxParallel, "Parallel", "FX Lane B Level", -60, 6, 0, Shown::dB, -12);
        fx (fxMono, "Mono", "FX Mono Below", lowestCutoff, note (400), note (120), Shown::pitch);
        fx (fxTails, "Tails", "FX Tails", 0, 1, 1, Shown::toggle);
        for (int i = 0; i < numInserts; ++i)
        {
            const auto n = std::to_string (i + 1);
            fx (insOn + i, "Insert" + n + "On", "Insert " + n + " On", 0, 1, 1, Shown::toggle);
            fx (insMix + i, "Insert" + n + "Mix", "Insert " + n + " Mix", 0, 100, 100, Shown::percent);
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
            for (auto* t : { "Velocity", "Note", "Mod Wheel", "Pressure", "Slide", "Pitch Bend", "Random", "Sequencer", "Follower" }) n.push_back (t);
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
            for (auto* t : { "Filter 1 Morph", "Filter 2 Morph", "FX Drive Amount", "FX Drive Tone", "FX Drive Mix", "EQ Mid 1 Freq", "EQ Mid 1 Gain", "EQ Mid 2 Freq", "EQ Mid 2 Gain", "Multiband Mix",
                             "Chorus Rate", "Chorus Depth", "Chorus Mix", "Phaser Center", "Phaser Depth", "Phaser Mix", "Delay Time", "Delay Feedback", "Delay Mix",
                             "Reverb Size", "Reverb Decay", "Reverb Mix", "FX Lane B Level" }) n.push_back (t);
            for (int i = 1; i <= numInserts; ++i)    n.push_back ("Insert " + std::to_string (i) + " Mix");
            for (int i = 1; i <= numGuestKnobs; ++i) n.push_back ("Insert Control " + std::to_string (i));
            return n;
        }();
        return list;
    }

    const char* fxName (int kind)
    {
        static constexpr const char* names[] = { "Drive", "EQ", "Multiband", "Chorus", "Phaser", "Delay", "Reverb", "Insert 1", "Insert 2", "Insert 3", "Insert 4" };
        static_assert (std::size (names) == numFx);
        return names[kind];
    }

    int indexOf (const std::string& id)
    {
        const auto& list = params();
        for (size_t i = 0; i < list.size(); ++i)
            if (list[i].id == id) return (int) i;
        return -1;
    }
}
