#include "GrilloProject.h"

#include <algorithm>
#include <charconv>

namespace valley::grillo
{
namespace
{
    void writeString (std::string& out, const std::string& s)
    {
        out += '"';

        for (const char c : s)
        {
            if (c == '"' || c == '\\')          { out += '\\'; out += c; }
            else if (c == '\n')                 out += "\\n";
            else if ((unsigned char) c < 0x20)  { static const char hex[] = "0123456789abcdef"; out += "\\u00"; out += hex[c >> 4]; out += hex[c & 15]; }
            else                                out += c;
        }

        out += '"';
    }

    void write (std::string& out, const json::Value& v)
    {
        using Type = json::Value::Type;

        switch (v.type)
        {
            case Type::null:     out += "null"; break;
            case Type::boolean:  out += v.b ? "true" : "false"; break;
            case Type::string:   writeString (out, v.str); break;

            case Type::number:
            {
                char text[40];
                const bool whole = std::abs (v.num) < 1e15 && v.num == std::trunc (v.num);
                const auto r = whole ? std::to_chars (text, text + sizeof (text), (long long) v.num) : std::to_chars (text, text + sizeof (text), v.num);
                if (std::isfinite (v.num)) out.append (text, r.ptr); else out += "null";
                break;
            }

            case Type::array:
                out += '[';
                for (size_t i = 0; i < v.arr.size(); ++i) { if (i > 0) out += ','; write (out, v.arr[i]); }
                out += ']';
                break;

            case Type::object:
                out += '{';
                for (size_t i = 0; i < v.obj.size(); ++i) { if (i > 0) out += ','; writeString (out, v.obj[i].first); out += ':'; write (out, v.obj[i].second); }
                out += '}';
                break;
        }
    }
}

std::string toText (const json::Value& v)
{
    std::string out;
    write (out, v);
    return out;
}

namespace
{
    using json::Value;

    // Un archivo dañado puede traer infinitos o cosas como 1e300, y con eso el motor no acabaría nunca de repartir los
    // pasos. Todos los topes de aquí quedan por encima de lo que deja poner la página
    double num (const Value* v, double def)             { return v != nullptr && v->isNumber() && std::isfinite (v->num) ? clamp (v->num, -1e6, 1e6) : def; }
    double num (const Value& o, const char* key, double def)  { return num (o.get (key), def); }

    /** «x || def» de JavaScript: el 0 también cuenta como que no está. */
    double numOr (const Value& o, const char* key, double def)  { const double x = num (o, key, 0); return x != 0 ? x : def; }

    bool truthy (const Value* v)
    {
        return v != nullptr && ((v->isBool() && v->b) || (v->isNumber() && v->num != 0) || (v->isString() && ! v->str.empty()) || v->isArray() || v->isObject());
    }

    const std::vector<Value>& items (const Value* v)
    {
        static const std::vector<Value> none;
        return v != nullptr && v->isArray() ? v->arr : none;
    }

    void readParams (const ParamList& list, const Value* p, float* base)
    {
        for (int i = 0; i < list.n; ++i)
            base[i] = (float) pNorm (list[i], p != nullptr ? num (p->get (list[i].id), NAN) : NAN);
    }

    std::vector<Point> readPoints (const Value* v)
    {
        std::vector<Point> pts;

        for (auto& p : items (v))
            if (p.isArray() && p.arr.size() >= 2)
                pts.push_back ({ num (&p.arr[0], 0), clamp (num (&p.arr[1], 0), -1, 1), p.arr.size() > 2 ? num (&p.arr[2], 0) : 0 });

        return pts;
    }

    std::vector<double> readNumbers (const Value* v)
    {
        std::vector<double> out;
        for (auto& x : items (v)) out.push_back (num (&x, 0));
        return out;
    }

    int typeOf (const Value& v, const char* const* ids, int n)
    {
        const auto type = v.stringOr ("type", "");
        for (int i = 0; i < n; ++i) if (type == ids[i]) return i;
        return -1;
    }

    template <typename Types, int n>
    int typeOf (const Value& v, const Types (&types)[n])
    {
        const char* ids[n];
        for (int i = 0; i < n; ++i) ids[i] = types[i].id;
        return typeOf (v, ids, n);
    }

    constexpr double maxLength = 4096;                  // semicorcheas

    std::vector<Lane> readLanes (const Value* v, bool master)
    {
        std::vector<Lane> lanes;
        if (v == nullptr || ! v->isObject()) return lanes;

        for (auto& [id, lane] : v->obj)
        {
            Lane l;
            l.id = parseParamId (id, master);
            l.length = jmin (num (lane, "len", 16), maxLength);
            l.points = readPoints (lane.get ("pts"));
            if (l.id.kind != ParamId::none && l.length >= 1 && ! l.points.empty()) lanes.push_back (std::move (l));
        }

        return lanes;
    }

    int clampInt (double x, int lo, int hi)             { return (int) clamp (std::trunc (x), lo, hi); }
}

//==============================================================================
std::unique_ptr<Sound> Compiler::sound (int track, const Value& s, const SampleFinder& find, std::string* scriptError)
{
    auto cs = std::make_unique<Sound> (track < 0);
    readParams (cs->params, s.get ("p"), cs->base);
    cs->chop = s.stringOr ("mode", "") == "chop";
    cs->mute = truthy (s.get ("mute")); cs->solo = truthy (s.get ("solo"));
    cs->muted = cs->mute; cs->soloed = cs->solo;

    // El motor lee también las muestras de al lado: con menos de cuatro no hay nada que tocar
    const auto playable = [&find] (const std::string& id) -> SamplePtr
    {
        auto smp = find != nullptr ? find (id) : nullptr;
        return smp != nullptr && smp->length() >= 4 ? smp : nullptr;
    };

    for (auto& z : items (s.get ("zones")))
        cs->zones.push_back ({ playable (z.stringOr ("sid", "")), clamp (num (z, "root", 60), 0, 127), clamp (num (z, "cents", 0), -1200, 1200),
                               clampInt (num (z, "lo", 0), -999, 999), clampInt (num (z, "hi", 127), -999, 999), clampInt (num (z, "vlo", 0), -999, 999), clampInt (num (z, "vhi", 127), -999, 999) });

    if (auto slices = readNumbers (s.get ("slices")); ! slices.empty())
    {
        for (auto& x : slices) x = clamp (x, 0, 1);
        std::sort (slices.begin(), slices.end());
        cs->slices = std::move (slices);
    }

    // Moduladores
    int voiceIndex = 0;
    std::vector<const Value*> sources;

    for (auto& md : items (s.get ("mods")))
    {
        Modulator m;
        m.type = typeOf (md, modTypes);
        if (m.type < 0) continue;

        m.id = clampInt (num (md, "id", 0), 0, 1 << 30);
        if (auto* on = md.get ("on")) m.on = ! (on->isBool() && ! on->b);
        m.active = m.on;
        const auto* p = md.get ("p");
        readParams (m.params(), p, m.base);
        m.points = readNumbers (md.get ("pts"));
        m.values = readNumbers (md.get ("vals"));

        if (m.type == modLfo)
        {
            const auto shape = readPoints (md.get ("shp"));
            std::vector<Point> def;
            if (shape.size() < 2) for (int i = 0; i < numDefaultLfoPoints; ++i) def.push_back ({ defaultLfoPoints[i][0], defaultLfoPoints[i][1], defaultLfoPoints[i][2] });
            const auto& pts = shape.size() < 2 ? def : shape;
            m.table.resize (SHP_N + 1);
            shapeTable (pts.data(), (int) pts.size(), m.table.data());
        }

        m.perVoice = modTypes[m.type].voice || (m.type == modLfo && p != nullptr && num (*p, "trig", 0) > 0.5);
        m.voiceIndex = m.perVoice && voiceIndex < NMV ? voiceIndex++ : -1;
        if (const double h = num (md, "host", 0); m.type == modMacro && h >= 1 && h <= maxHostMacros) m.hostMacro = (int) h - 1;

        if (m.type == modScript)
        {
            std::string error;
            if (! m.script.compile (md.stringOr ("expr", ""), error) && scriptError != nullptr) *scriptError = error;
        }

        cs->mods.push_back (std::move (m));
        sources.push_back (&md);
    }

    // Efectos
    auto& known = present[(size_t) (track < 0 ? numTracks : track)];
    std::vector<Present> now;

    for (auto& fd : items (s.get ("fx")))
    {
        FxSlot f;
        f.type = typeOf (fd, fxTypes);
        if (f.type < 0) continue;

        f.id = clampInt (num (fd, "id", 0), 0, 1 << 30);
        if (auto* on = fd.get ("on")) f.on = ! (on->isBool() && ! on->b);
        f.active = f.on;
        readParams (f.params(), fd.get ("p"), f.base);
        if (std::none_of (known.begin(), known.end(), [&f] (const Present& k) { return k.id == f.id && k.type == f.type; })) f.fx = createEffect (f.type, sr);
        now.push_back ({ f.id, f.type });
        cs->fx.push_back (std::move (f));
    }

    known = std::move (now);

    // Rutas: cuando ya están todos los moduladores y efectos a los que pueden apuntar
    for (size_t i = 0; i < cs->mods.size(); ++i)
        for (auto& rt : items (sources[i]->get ("routes")))
        {
            Route r;
            if (! cs->resolve (parseParamId (rt.stringOr ("to", ""), track < 0), r)) continue;
            r.depth = clamp (num (rt, "d", 0), -4, 4);
            const auto& list = r.kind == ParamId::sound ? cs->params : r.kind == ParamId::fx ? cs->fx[(size_t) r.index].params() : cs->mods[(size_t) r.index].params();
            if (list[r.param].modable()) cs->mods[i].routes.push_back (r);
        }

    cs->primeValues();
    return cs;
}

//==============================================================================
std::unique_ptr<Pattern> Compiler::pattern (const Value& v)
{
    auto pat = std::make_unique<Pattern>();
    const auto& tracks = items (v.get ("tracks"));

    for (size_t i = 0; i < tracks.size() && i < (size_t) numTracks; ++i)
    {
        const auto& t = tracks[i];
        auto& tr = pat->tracks[i];
        tr.length = clampInt (num (t, "len", 16), 1, stepsPerTrack);
        tr.speed = clampInt (num (t, "speed", 3), 0, (int) std::size (SPEEDS) - 1);
        tr.lanes = readLanes (t.get ("lanes"), false);
        const auto& steps = items (t.get ("steps"));

        for (size_t k = 0; k < steps.size() && k < (size_t) stepsPerTrack; ++k)
        {
            const auto& s = steps[k];
            if (! s.isObject()) continue;
            auto& st = tr.steps[k];

            for (auto& n : items (s.get ("n")))
                if (st.numNotes < maxStepNotes) st.notes[st.numNotes++] = (int16_t) clampInt (num (&n, 60), -1000, 1000);

            st.velocity = clamp (num (s, "v", 0.8), 0, 1);
            st.length = clamp (numOr (s, "l", 1), 0, maxLength);
            st.probability = num (s, "p", 1);
            st.repeats = clampInt (num (s, "r", 1), 1, 64);
            st.shift = clamp (num (s, "u", 0), -1, 1);
            st.condition = clampInt (num (s, "c", 0), 0, 11);
            st.firstLock = (int) pat->locks.size();

            if (auto* locks = s.get ("k"); locks != nullptr && locks->isObject())
                for (auto& [id, value] : locks->obj)
                    if (const auto pid = parseParamId (id, false); pid.kind != ParamId::none && value.isNumber()) pat->locks.push_back ({ pid, (float) clamp (num (&value, 0), 0, 1) });

            st.numLocks = (int) pat->locks.size() - st.firstLock;
        }
    }

    if (auto* master = v.get ("master"))
    {
        pat->masterLanes = readLanes (master->get ("lanes"), true);
        const auto& fx = items (master->get ("fx"));
        for (size_t k = 0; k < fx.size() && k < (size_t) stepsPerTrack; ++k) pat->punch[k] = clampInt (num (&fx[k], 0), 0, numPunch);
    }

    // Largo: el suyo, o el de la pista más larga
    pat->length = num (v, "len", 0);

    if (! (pat->length > 0))
    {
        double longest = 0;
        for (auto& tr : pat->tracks) longest = jmax (longest, tr.length / SPEEDS[tr.speed]);
        pat->length = jsRound (longest * 1000) / 1000;
    }

    pat->length = clamp (pat->length, 1, maxLength);
    return pat;
}

Engine::Global Compiler::global (const Value& p)
{
    Engine::Global g;
    g.bpm = clamp (numOr (p, "bpm", 120), 10, 1000);
    g.swing = clamp (num (p, "swing", 0), 0, 1);
    g.chainMode = truthy (p.get ("chainMode"));
    g.current = clampInt (num (p, "cur", 0), 0, numPatterns - 1);
    const auto chain = readNumbers (p.get ("chain"));
    g.numChain = imax (1, imin ((int) chain.size(), (int) std::size (g.chain)));
    for (size_t i = 0; i < chain.size() && i < std::size (g.chain); ++i) g.chain[i] = clampInt (chain[i], 0, numPatterns - 1);
    return g;
}
}
