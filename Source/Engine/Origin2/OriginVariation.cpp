#include "OriginVariation.h"

namespace valley::origin2
{
namespace
{
    constexpr unsigned never = 0;

    bool onNow (const Sound& s, int index)      { return s.params[(size_t) index] > 0.5f; }
    int optionOf (const Sound& s, int index)    { return (int) std::lround (s.params[(size_t) index]); }
    bool routed (const Sound& s, int r)         { return onNow (s, route (r, routeOn)) && optionOf (s, route (r, routeSource)) != noSource && optionOf (s, route (r, routeDest)) != noDest; }
    bool feeds (const Sound& s, int source)
    {
        for (int r = 0; r < numRoutes; ++r) if (routed (s, r) && (optionOf (s, route (r, routeSource)) == source || optionOf (s, route (r, routeVia)) == source)) return true;
        return false;
    }
    bool movesPitch (int dest)                  { return dest == toPitch || (dest >= toSemi && dest < toLevel) || (dest >= toGrainPitch && dest < toTilt) || (dest >= toStretch && dest < toDrift); }

    /** El azar de un mando: de la semilla y de su nombre. */
    Rng dice (uint32_t seed, const std::string& id)
    {
        uint32_t h = 2166136261u;
        for (char c : id) h = (h ^ (uint8_t) c) * 16777619u;
        Rng r;
        r.seed (h ^ (seed * 0x9e3779b1u));
        return r;
    }

    /** Lo que se mueve un mando a la mitad de su recorrido o menos: los que estropean el sonido con facilidad. */
    float weightOf (int p)
    {
        for (int e = 0; e < numEnvs; ++e) { if (p == env (e, envAttack)) return 0.45f; if (p == env (e, envSustain)) return 0.6f; }
        for (int f = 0; f < numFilters; ++f) { if (p == flt (f, fltRes)) return 0.6f; if (p == flt (f, fltMix) || p == flt (f, fltDrive)) return 0.5f; }
        for (int o = 0; o < numOscs; ++o)
        {
            if (p == osc (o, oscLevel) || p == osc (o, oscFine) || p == osc (o, stretch) || p == osc (o, grainPitch)) return 0.35f;
            if (p == osc (o, oscPan) || p == osc (o, oscUnison)) return 0.5f;
        }
        if (p == satMix || p == satBias || p == subLevel) return 0.4f;
        if (p == satOutput || p == fxp (drvOutput) || p == fxp (mbLowGain) || p == fxp (mbMidGain) || p == fxp (mbHighGain) || p == fxp (eqLowGain) || p == fxp (eqHighGain) || p == fxp (eqOneGain) || p == fxp (eqTwoGain)) return 0.3f;
        if (p == fxp (dlyFeedback) || p == fxp (choFeedback) || p == fxp (phaFeedback)) return 0.5f;
        return 1.0f;
    }
}

unsigned locksOf (int i, const Sound& s)
{
    if (i >= osc0 && i < subOn)
    {
        const int o = (i - osc0) / oscParams, p = (i - osc0) % oscParams, engine = optionOf (s, osc (o, oscEngine));
        // Uno apagado puede estar modulando a otro: si está a cero o apagado no se toca, y ya está
        if (! onNow (s, osc (o, oscOn))) return never;
        if (p >= grainSize && p <= grainSeed && engine != granular) return never;
        if (p >= partials && p <= stretch && engine != harmonic) return never;
        switch (p)
        {
            case oscOn: case oscEngine: case oscRoute: case oscSolo: case oscModType: case oscModSource: case grainFreeze: return never;
            case oscSemi: case oscFine: case grainPitch: case stretch: return lockSources | lockTuning;
            case oscLevel: return lockSources | lockLevel;
            case oscModAmount: return optionOf (s, osc (o, oscModType)) == noMod ? never : lockSources;
            case oscWarpAmount: return optionOf (s, osc (o, oscWarp)) == noWarp ? never : lockSources;
            case oscDetune: case oscWidth: return s.params[(size_t) osc (o, oscUnison)] < 1.5f ? never : lockSources;
            default: return lockSources;
        }
    }
    if (i >= subOn && i <= subSolo)
    {
        if (! onNow (s, subOn)) return never;
        if (i == subLevel) return lockSources | lockSub | lockLevel;
        if (i == subOctave) return lockSources | lockSub | lockTuning;
        return i == subPhase ? lockSources | lockSub : never;
    }
    if (i >= filterOn && i < filterLink + 1 && i != filterLink)
    {
        const int f = (i - filterOn) / fltParams, p = (i - filterOn) % fltParams;
        if (! onNow (s, flt (f, fltOn)) || p == fltOn || p == fltKey) return never;
        return p == fltMorph && ! hasMorph (optionOf (s, flt (f, fltModel))) ? never : lockFilters;
    }
    if (i > satOn && i <= satAuto)
    {
        if (! onNow (s, satOn) || i == satProtect || i == satAuto) return never;
        return i == satOutput ? lockFilters | lockLevel : lockFilters;
    }
    if (i == drift || i == variance) return lockModulation;
    if (i >= env0 && i < lfo0) return (i - env0) / envParams == 0 || feeds (s, fromEnv + (i - env0) / envParams) || ((i - env0) / envParams == 1 && (s.params[filterEnv] != 0 || s.params[(size_t) flt (1, fltEnv)] != 0)) ? lockModulation : never;
    if (i >= lfo0 && i < route0)
    {
        const int l = (i - lfo0) / lfoParams, p = (i - lfo0) % lfoParams;
        if (! feeds (s, fromLfo + l) || p == lfoSync || p == lfoTrigger || p == lfoPolarity) return never;
        if (p == lfoShape && optionOf (s, i) == drawn) return never;
        return p == (onNow (s, lfo (l, lfoSync)) ? lfoHz : lfoBeats) ? never : lockModulation;
    }
    if (i >= route0 && i < seqStep0)
    {
        const int r = (i - route0) / routeParams, p = (i - route0) % routeParams;
        if (! routed (s, r) || (p != routeAmount && p != routeCurve)) return never;
        // Las macros y la rueda se quedan como las dejó quien hizo el sonido
        if (const int from = optionOf (s, route (r, routeSource)); (from >= fromMacro && from < fromVelocity) || from == fromWheel || from == fromBend) return never;
        const int to = optionOf (s, route (r, routeDest));
        return movesPitch (to) ? lockModulation | lockTuning : (to >= toLevel && to < toPan) || to == toSub || to == toVolume ? lockModulation | lockLevel : lockModulation;
    }
    if (i >= seqStep0 && i <= seqSwing) return feeds (s, fromSeq) && i != seqLength ? lockModulation : never;
    if (i >= followGain && i <= followRelease) return feeds (s, fromFollower) ? lockModulation : never;
    if (i >= fx0)
    {
        const int p = i - fx0;
        if (p >= fxSlot) return never;
        int kind = 0;
        while (kind + 1 < numFx && p >= fxOnParam[kind + 1]) ++kind;
        if (! onNow (s, fxp (fxOnParam[kind])) || p == fxOnParam[kind] || p == dlySync || p == eqCut) return never;
        if (p == (onNow (s, fxp (dlySync)) ? dlyTime : dlyBeats)) return never;
        return p == drvOutput || p == mbLowGain || p == mbMidGain || p == mbHighGain ? lockEffects | lockLevel : lockEffects;
    }
    return never;                                               // volumen, voces, macros…
}

Sound shuffle (const Sound& base, const Recipe& recipe, float strength)
{
    const auto& specs = params();
    const float force = std::clamp (recipe.amount * 0.01f, 0.0f, 1.0f) * strength;
    auto s = base;
    if (force <= 0) return s;
    const auto open = [&] (unsigned locks) { return locks != never && (locks & recipe.locks) == 0; };

    for (int i = 0; i < numParams; ++i)
    {
        const auto& spec = specs[(size_t) i];
        if (! open (locksOf (i, base))) continue;
        auto roll = dice (recipe.seed, spec.id);
        // Las dos tiradas salen siempre, se usen o no: lo que le toca a un mando no depende de la cantidad
        const float chance = roll.uni(), away = (roll.bi() + roll.bi() + roll.bi()) * 0.6f, pick = roll.uni();
        float& v = s.params[(size_t) i];
        const auto range = Range::of (spec);
        const int o = i >= osc0 && i < subOn ? (i - osc0) % oscParams : -1;

        if (o == grainSeed) { v = std::round (spec.min + pick * (spec.max - spec.min)); continue; }
        if (o == oscSemi)
        {
            // Saltos que siguen sonando a la misma nota: octavas y quintas
            static constexpr float jumps[] = { -12, 12, 7, -5, 12, -12 };
            if (chance < 0.5f * force) v = std::clamp (v + jumps[(size_t) std::min (5, (int) (pick * 6))], spec.min, spec.max);
            continue;
        }
        if (spec.shown == Shown::toggle) continue;
        if (spec.shown == Shown::choice)
        {
            if (chance >= 0.55f * force) continue;
            const int n = (int) spec.choices.size(), was = (int) std::lround (v);
            int next = was;
            if (spec.id.find ("Model") != std::string::npos)
            {
                // Dentro de su familia: un paso bajo no se convierte en un peine
                for (auto family : { std::pair { (int) ladderLow24, (int) ladderLow12 }, { (int) svfLow12, (int) svfLow24 }, { (int) svfHigh12, (int) svfHigh24 }, { (int) combPlus, (int) combMinus } })
                    if (was == family.first || was == family.second) next = family.first + family.second - was;
            }
            else if (std::string_view (spec.id).find ("eats") != std::string_view::npos)    next = std::clamp (was + (pick < 0.5f ? -1 : 1) * (1 + (int) (4 * std::abs (pick - 0.5f))), 0, n - 1);
            else if (i >= lfo0 && i < route0)                                               next = (int) (pick * (float) drawn);
            else                                                                            next = std::min (n - 1, (int) (pick * (float) n));
            v = (float) next;
            continue;
        }
        // Lo que está en su sitio de serie casi siempre está ahí por algo: se mueve menos veces
        if (v == spec.def && chance > 0.25f + 0.6f * force) continue;
        const float place = range.to (v);
        float next = place + away * force * weightOf (i) * 0.62f;
        // Al llegar a un tope, rebota: si no, todo acabaría en los extremos
        if (next < 0) next = -next;
        if (next > 1) next = 2 - next;
        v = std::clamp (range.from (std::clamp (next, 0.0f, 1.0f)), spec.min, spec.max);
        if (spec.shown == Shown::count || spec.shown == Shown::steps || spec.shown == Shown::semitones) v = std::round (v);
    }

    if (! (recipe.locks & lockSources))
        for (int o = 0; o < numOscs; ++o)
            if (onNow (base, osc (o, oscOn)) && optionOf (base, osc (o, oscEngine)) == wavetable)
                if (auto roll = dice (recipe.seed, "table" + std::to_string (o)); roll.uni() < 0.7f * force)
                    s.tables[(size_t) o] = std::min (Factory::count() - 1, (int) (roll.uni() * (float) Factory::count()));
    return s;
}

float loudnessOf (const Sound& s)
{
    constexpr double rate = 48000;
    constexpr int block = 480, hold = 110, blocks = 170;       // una nota de 1,1 s, y 0,6 más: lo que tarda lento también se ve subir
    auto engine = std::make_unique<Engine>();
    engine->prepare (rate);
    std::vector<std::shared_ptr<const Table>> keep;
    for (int o = 0; o < numOscs; ++o)
    {
        keep.push_back (Factory::get (s.tables[(size_t) o]));
        engine->setTable (o, keep.back().get());
        engine->setTexture (o, s.textures[(size_t) o]);
    }
    for (int l = 0; l < numLfos; ++l) engine->setCurve (l, s.curves[(size_t) l]);

    // El filtro K de la norma BS.1770, a 48 kHz, y la ventana de 400 ms más fuerte
    struct Biquad { double b0, b1, b2, a1, a2, x1 = 0, x2 = 0, y1 = 0, y2 = 0; double run (double x) { const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; return y; } };
    Biquad shelf[2], high[2];
    for (int c = 0; c < 2; ++c)
    {
        shelf[c] = { 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585 };
        high[c] = { 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 };
    }
    std::array<double, 40> ring {};
    double sum = 0, best = 0;
    Midi note { Midi::noteOn, 0, 1, 48, 100.0f / 127.0f };
    engine->handle (note, s.params.data());
    std::array<float, block> l, r;
    for (int k = 0; k < blocks; ++k)
    {
        if (k == hold) { note.type = Midi::noteOff; note.value = 0; engine->handle (note, s.params.data()); }
        l.fill (0); r.fill (0);
        engine->render (l.data(), r.data(), block, s.params.data(), { 120.0, k * block * 2.0 / rate, true });
        double power = 0;
        for (int i = 0; i < block; ++i)
            for (int c = 0; c < 2; ++c) { const double y = high[c].run (shelf[c].run ((c == 0 ? l : r)[(size_t) i])); power += y * y; }
        auto& slot = ring[(size_t) (k % (int) ring.size())];
        sum += power - slot;
        slot = power;
        best = std::max (best, sum);
    }
    return (float) (-0.691 + 10.0 * std::log10 (std::max (best, 0.0) / (block * (double) ring.size()) + 1.0e-12));
}

Sound variation (const Sound& base, const Recipe& recipe)
{
    constexpr float allowed = 5.0f, most = 14.0f;
    const auto& level = params()[volume];
    const bool fixed = (recipe.locks & lockLevel) != 0;
    const float wanted = loudnessOf (base);
    float strength = 1;
    for (int go = 0; go < 6; ++go, strength *= 0.6f)
    {
        auto s = shuffle (base, recipe, strength);
        const float apart = loudnessOf (s) - wanted;
        // Un original mudo no dice nada: se da por buena
        if (wanted < -70.0f || std::abs (apart) <= (fixed ? allowed : 0.5f)) return s;
        if (fixed || std::abs (apart) > most) continue;
        s.params[volume] = std::clamp (base.params[volume] - apart, level.min, level.max);
        if (std::abs (base.params[volume] - apart - s.params[volume]) <= allowed) return s;
    }
    return base;
}
}
