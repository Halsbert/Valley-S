#include "ChameleonSfz.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace valley::chameleon
{
namespace
{
    using Codes = std::map<std::string, std::string>;

    std::string lower (std::string s)       { for (auto& c : s) c = (char) std::tolower ((unsigned char) c); return s; }
    std::string trimmed (const std::string& s)
    {
        const auto a = s.find_first_not_of (" \t\r\n"), b = s.find_last_not_of (" \t\r\n");
        return a == std::string::npos ? std::string() : s.substr (a, b - a + 1);
    }
    bool isName (char c)                    { return std::isalnum ((unsigned char) c) || c == '_' || c == '#' || c == '$'; }

    /** Quita comentarios, pone los #include en su sitio y cambia los #define por su valor. */
    struct Reader
    {
        const std::function<bool (const std::string&, std::string&)>& read;
        std::map<std::string, std::string> defines;
        std::string text, error;
        int files = 0;

        std::string replaced (std::string line) const
        {
            if (line.find ('$') == std::string::npos) return line;
            for (int turn = 0; turn < 8; ++turn)
            {
                bool changed = false;
                for (size_t at = line.find ('$'); at != std::string::npos; at = line.find ('$', at + 1))
                {
                    // El nombre más largo que coincida: $KEY y $KEYUP son dos cosas
                    size_t best = 0;
                    const std::string* value = nullptr;
                    for (auto& [name, v] : defines)
                        if (name.size() > best && line.compare (at, name.size(), name) == 0) { best = name.size(); value = &v; }
                    if (value != nullptr && line.size() + value->size() < 100000) { line.replace (at, best, *value); changed = true; }
                }
                if (! changed) break;
            }
            return line;
        }

        void add (const std::string& path, int depth)
        {
            std::string raw;
            if (depth > 16 || ++files > 2000 || text.size() > 40000000) { error = "The SFZ includes itself."; return; }
            if (! read (path, raw)) { if (error.empty()) error = "Could not read " + path; return; }
            // Los comentarios, según van saliendo: en «//****» no empieza un /* … */
            {
                std::string clean;
                clean.reserve (raw.size());
                for (size_t i = 0; i < raw.size();)
                {
                    const bool slash = raw[i] == '/' && i + 1 < raw.size();
                    if (slash && raw[i + 1] == '/') { while (i < raw.size() && raw[i] != '\n' && raw[i] != '\r') ++i; }
                    else if (slash && raw[i + 1] == '*') { const auto e = raw.find ("*/", i + 2); i = e == std::string::npos ? raw.size() : e + 2; }
                    else clean += raw[i++];
                }
                raw = std::move (clean);
            }
            for (size_t at = 0; at < raw.size();)
            {
                auto end = raw.find_first_of ("\r\n", at);
                if (end == std::string::npos) end = raw.size();
                auto line = raw.substr (at, end - at);
                at = end + 1;
                // Puede haber varios #define en una línea
                for (;;)
                {
                    const auto d = line.find ("#define");
                    if (d == std::string::npos) break;
                    size_t p = line.find_first_not_of (" \t", d + 7);
                    if (p == std::string::npos || line[p] != '$') { line.erase (d); break; }
                    const auto nameEnd = std::min (line.size(), line.find_first_of (" \t", p));
                    const auto valueAt = line.find_first_not_of (" \t", nameEnd);
                    const auto valueEnd = valueAt == std::string::npos ? line.size() : std::min (line.size(), line.find_first_of (" \t", valueAt));
                    defines[line.substr (p, nameEnd - p)] = valueAt == std::string::npos ? std::string() : replaced (line.substr (valueAt, valueEnd - valueAt));
                    line.erase (d, valueEnd - d);
                }
                if (const auto i = line.find ("#include"); i != std::string::npos)
                {
                    const auto a = line.find ('"', i), b = a == std::string::npos ? a : line.find ('"', a + 1);
                    if (b != std::string::npos)
                    {
                        text += replaced (line.substr (0, i)) + "\n";
                        auto inside = replaced (line.substr (a + 1, b - a - 1));
                        std::replace (inside.begin(), inside.end(), '\\', '/');
                        add (inside, depth + 1);
                        text += replaced (line.substr (b + 1)) + "\n";
                    }
                    continue;
                }
                text += replaced (line) + "\n";
            }
        }
    };

    /** «c4», «f#3», «eb2» o un número. C4 es 60. */
    int keyFrom (const std::string& s, int fallback)
    {
        const auto t = lower (trimmed (s));
        if (t.empty()) return fallback;
        static constexpr int steps[] { 9, 11, 0, 2, 4, 5, 7 };
        if (t[0] >= 'a' && t[0] <= 'g')
        {
            int n = steps[t[0] - 'a'];
            size_t i = 1;
            if (i < t.size() && t[i] == '#') { ++n; ++i; }
            else if (i < t.size() && t[i] == 'b') { --n; ++i; }
            if (i >= t.size() || ! (std::isdigit ((unsigned char) t[i]) || t[i] == '-')) return fallback;
            return n + 12 * (std::atoi (t.c_str() + i) + 1);
        }
        return std::isdigit ((unsigned char) t[0]) || t[0] == '-' ? std::atoi (t.c_str()) : fallback;
    }

    struct Opcodes
    {
        const Codes& c;
        std::set<std::string>& used;
        const std::map<int, float>& controls;
        const std::string* find (const std::string& name) const
        {
            const auto it = c.find (name);
            if (it == c.end()) return nullptr;
            used.insert (name);
            return &it->second;
        }
        double real (const std::string& name, double def) const
        {
            const auto* s = find (name);
            if (s == nullptr) return def;
            char* end = nullptr;
            const double v = std::strtod (s->c_str(), &end);
            return end == s->c_str() || ! std::isfinite (v) ? def : v;
        }
        int whole (const std::string& name, int def) const      { return (int) std::clamp (real (name, def), -2.0e9, 2.0e9); }
        int key (const std::string& name, int def) const        { const auto* s = find (name); return s == nullptr ? def : keyFrom (*s, def); }
        /** El valor, más lo que añaden los mandos MIDI donde están de serie. */
        double withControls (const std::string& name, double def, bool& given) const
        {
            given = c.count (name) != 0;
            double v = real (name, def);
            for (auto* link : { "_oncc", "cc", "_cc" })
                for (auto it = c.lower_bound (name + link); it != c.end() && it->first.compare (0, name.size() + std::strlen (link), name + link) == 0; ++it)
                {
                    const auto n = it->first.substr (name.size() + std::strlen (link));
                    if (n.empty() || ! std::all_of (n.begin(), n.end(), [] (char x) { return std::isdigit ((unsigned char) x); })) continue;
                    used.insert (it->first);
                    const auto at = controls.find (std::atoi (n.c_str()));
                    v += std::atof (it->second.c_str()) * (at != controls.end() ? at->second : 0.0f);
                    given = true;
                }
            return v;
        }
    };
}

SfzFile readSfz (const std::string& name, const std::function<bool (const std::string&, std::string&)>& read)
{
    SfzFile out;
    Reader reader { read, {}, {}, {}, 0 };
    reader.add (name, 0);
    if (reader.text.empty() && ! reader.error.empty()) { out.error = reader.error; return out; }
    const auto& t = reader.text;

    // ── En piezas: cabeceras y «nombre=valor». El valor llega hasta el siguiente nombre: «sample=Bass Drum 1.wav key=36»
    struct Piece { bool header; std::string name, value; };
    std::vector<Piece> pieces;
    for (size_t at = 0; at < t.size();)
    {
        const char c = t[at];
        if (c == '<')
        {
            const auto end = t.find ('>', at);
            if (end == std::string::npos) break;
            pieces.push_back ({ true, lower (trimmed (t.substr (at + 1, end - at - 1))), {} });
            at = end + 1;
            continue;
        }
        if (! isName (c)) { ++at; continue; }
        size_t nameEnd = at;
        while (nameEnd < t.size() && isName (t[nameEnd])) ++nameEnd;
        if (nameEnd >= t.size() || t[nameEnd] != '=') { at = nameEnd; continue; }
        const size_t from = nameEnd + 1;
        size_t end = from;
        while (end < t.size() && t[end] != '\n' && t[end] != '<')
        {
            if (t[end] == ' ' || t[end] == '\t')
            {
                size_t k = t.find_first_not_of (" \t", end), m = k;
                while (m < t.size() && isName (t[m])) ++m;
                if (k != std::string::npos && m > k && m < t.size() && t[m] == '=') break;
            }
            ++end;
        }
        // Un «<» dentro de un nombre de archivo no puede ser: ahí empieza la cabecera siguiente
        pieces.push_back ({ false, lower (t.substr (at, nameEnd - at)), trimmed (t.substr (from, end - from)) });
        at = end;
    }

    // ── Por niveles: lo de dentro manda sobre lo de fuera
    Codes control, levels[4];                                       // global, master, group y region
    std::map<int, float> controls;
    std::set<std::string> used, seen;
    std::string folder;
    int noteOffset = 0, octaveOffset = 0;
    std::map<std::string, int> index;
    int level = -1;                                                 // −1: control u otra cosa
    bool inControl = false, open = false;
    std::string regionFolder;

    const auto finish = [&]
    {
        if (! std::exchange (open, false)) return;
        Codes all;
        for (auto& l : levels) for (auto& [k, v] : l) all[k] = v;
        const int shift = noteOffset + 12 * octaveOffset;
        const Opcodes o { all, used, controls };

        auto path = o.find ("sample") != nullptr ? *o.find ("sample") : std::string();
        if (path.empty() || path[0] == '*') { ++out.skipped; return; }

        // Lo que solo suena con un mando MIDI en cierto sitio: vale si de serie está ahí
        for (auto& [k, v] : all)
        {
            const bool low = k.compare (0, 4, "locc") == 0, high = k.compare (0, 4, "hicc") == 0;
            if (k.compare (0, 7, "on_locc") == 0 || k.compare (0, 7, "on_hicc") == 0 || k.compare (0, 9, "start_loc") == 0) { used.insert (k); ++out.skipped; return; }
            if (! low && ! high) continue;
            used.insert (k);
            const auto at = controls.find (std::atoi (k.c_str() + 4));
            const float now = at != controls.end() ? at->second * 127.0f : 0.0f;
            if (low ? now < std::atof (v.c_str()) - 0.5 : now > std::atof (v.c_str()) + 0.5) { ++out.skipped; return; }
        }

        Zone z;
        const bool everyKey = all.count ("key") != 0;
        const int one = o.key ("key", -1);
        const auto place = [shift] (int k) { return k < 0 ? k : k + shift; };
        z.lowKey = place (o.key ("lokey", everyKey ? one : 0));
        z.highKey = place (o.key ("hikey", everyKey ? one : 127));
        z.root = place (o.key ("pitch_keycenter", everyKey ? one : 60));
        if (const auto* s = o.find ("pitch_keycenter"); s != nullptr && lower (*s) == "sample") z.root = 60;
        if (z.highKey < 0 || z.lowKey > 127 || z.lowKey > z.highKey) { ++out.skipped; return; }       // «hikey=-1»: solo por mando MIDI
        if (all.count ("lokey") == 0 && ! everyKey) z.lowKey = 0;
        if (all.count ("hikey") == 0 && ! everyKey) z.highKey = 127;
        z.lowKey = std::clamp (z.lowKey, 0, 127);
        z.highKey = std::clamp (z.highKey, 0, 127);
        z.root = std::clamp (z.root, 0, 127);
        z.lowVel = std::clamp (o.whole ("lovel", 1), 1, 127);
        z.highVel = std::clamp (o.whole ("hivel", 127), 1, 127);
        if (all.count ("xfin_hivel"))  { z.lowVel = std::max (z.lowVel, o.whole ("xfin_lovel", 0)); z.fadeLowVel = std::clamp (o.whole ("xfin_hivel", 0), 0, 127); }
        if (all.count ("xfout_lovel")) { z.highVel = std::min (z.highVel, o.whole ("xfout_hivel", 127)); z.fadeHighVel = std::clamp (o.whole ("xfout_lovel", 0), 0, 127); }
        if (all.count ("xfin_hikey"))  { z.lowKey = std::max (z.lowKey, place (o.key ("xfin_lokey", 0))); z.fadeLowKey = std::clamp (place (o.key ("xfin_hikey", 0)), 0, 127); }
        if (all.count ("xfout_lokey")) { z.highKey = std::min (z.highKey, place (o.key ("xfout_hikey", 127))); z.fadeHighKey = std::clamp (place (o.key ("xfout_lokey", 0)), 0, 127); }

        double tune = o.real ("tune", all.count ("pitch") ? o.real ("pitch", 0) : 0) + 100 * o.real ("transpose", 0);
        for (auto* outer : { "group_tune", "master_tune", "global_tune" }) tune += o.real (outer, 0);
        z.tune = (float) std::clamp (tune, -4800.0, 4800.0);
        z.keyTrack = (float) std::clamp (o.real ("pitch_keytrack", 100), -1200.0, 1200.0);
        double volume = o.real ("volume", o.real ("gain", 0));
        for (auto* outer : { "group_volume", "master_volume", "global_volume" }) volume += o.real (outer, 0);
        if (const double a = o.real ("amplitude", 100); a != 100) volume += 20 * std::log10 (std::max (1.0e-4, a * 0.01));
        z.gain = (float) std::clamp (volume, -96.0, 48.0);
        z.pan = (float) std::clamp (o.real ("pan", 0), -100.0, 100.0);
        z.velTrack = (float) std::clamp (o.real ("amp_veltrack", 100), -100.0, 100.0);
        z.start = std::max (0, o.whole ("offset", 0));
        if (all.count ("end"))
        {
            const int e = o.whole ("end", 0);
            if (e < 0) { ++out.skipped; return; }                                   // «end=-1»: apagada a propósito
            z.end = e > 0 ? e + 1 : 0;
        }

        const auto* mode = o.find ("loop_mode") != nullptr ? o.find ("loop_mode") : o.find ("loopmode");
        const auto wants = mode != nullptr ? lower (*mode) : std::string();
        z.loop = wants == "loop_continuous" ? Loop::forward : wants == "loop_sustain" ? Loop::sustain : Loop::off;
        z.oneShot = wants == "one_shot";
        const int loopAt = o.whole ("loop_start", o.whole ("loopstart", -1)), loopTo = o.whole ("loop_end", o.whole ("loopend", -1));
        if (loopAt >= 0) z.loopStart = loopAt;
        if (loopTo >= 0) z.loopEnd = loopTo + 1;
        if (const auto* s = o.find ("loop_type"); s != nullptr && lower (*s) == "alternate" && z.loop != Loop::off) z.loop = Loop::alternate;
        if (const auto* s = o.find ("direction"); s != nullptr) z.reverse = lower (*s) == "reverse";
        if (const double x = o.real ("loop_crossfade", 0); x > 0) z.crossfade = (int) (x * 48000);          // en segundos; se ajusta al leer el archivo
        // Con bucle y sin decir dónde, o sin decir nada: lo que traiga el archivo
        const bool asks = mode == nullptr || (z.loop != Loop::off && loopTo < 0);

        if (const auto* s = o.find ("trigger"); s != nullptr)
        {
            const auto w = lower (*s);
            z.trigger = w == "release" || w == "release_key" ? Trigger::release : w == "first" ? Trigger::first : w == "legato" ? Trigger::legato : Trigger::attack;
        }
        z.group = std::max (0, o.whole ("group", o.whole ("polyphony_group", 0)));
        z.offBy = std::max (0, o.whole ("off_by", o.whole ("offby", 0)));
        z.seqLength = std::clamp (o.whole ("seq_length", 1), 1, 128);
        z.seqPosition = std::clamp (o.whole ("seq_position", 1), 1, z.seqLength);
        z.lowRandom = (float) std::clamp (o.real ("lorand", 0), 0.0, 1.0);
        z.highRandom = (float) std::clamp (o.real ("hirand", 1), 0.0, 1.0);

        controls[133] = (float) (z.lowKey + z.highKey) / 254.0f;                    // el mando 133 es la propia nota
        if (const double fall = o.real ("rt_decay", 0); fall > 0) z.fall = (float) std::min (fall, 200.0);
        bool given = false;
        double v = o.withControls ("ampeg_attack", 0, given);
        if (given) z.attack = (float) std::max (0.0, v * 1000);
        v = o.withControls ("ampeg_hold", 0, given);
        if (given) z.hold = (float) std::max (0.0, v * 1000);
        v = o.withControls ("ampeg_decay", 0, given);
        if (given) z.decay = (float) std::max (1.0, v * 1000);
        v = o.withControls ("ampeg_sustain", 100, given);
        if (given) z.sustain = (float) std::clamp (v * 0.01, 0.0, 1.0);
        v = o.withControls ("ampeg_release", 0.03, given);
        if (given) z.release = (float) std::max (3.0, v * 1000);

        // Articulaciones por tecla
        if (all.count ("sw_last"))
        {
            z.switchKey = std::clamp (place (o.key ("sw_last", 0)), 0, 127);
            const int a = place (o.key ("sw_lokey", z.switchKey)), b = place (o.key ("sw_hikey", z.switchKey));
            out.switches.low = out.switches.low < 0 ? a : std::min (out.switches.low, a);
            out.switches.high = std::max (out.switches.high, b);
            if (const auto* s = o.find ("sw_label")) out.switchNames[z.switchKey] = *s;
            else out.switchNames.insert ({ z.switchKey, "" });
        }
        if (all.count ("sw_default")) out.switches.start = std::clamp (place (o.key ("sw_default", 0)), 0, 127);

        for (auto& [k, v_] : all) seen.insert (k);
        path = regionFolder + path;
        std::replace (path.begin(), path.end(), '\\', '/');
        const auto [it, fresh] = index.insert ({ path, (int) out.samples.size() });
        if (fresh) out.samples.push_back ({ path });
        z.sample = it->second;
        out.zones.push_back (z);
        out.loopFromFile.push_back (asks && ! z.oneShot);
    };

    for (auto& p : pieces)
    {
        if (p.header)
        {
            finish();
            inControl = p.name == "control";
            level = p.name == "global" ? 0 : p.name == "master" ? 1 : p.name == "group" ? 2 : p.name == "region" ? 3 : -1;
            if (level >= 0) for (int l = level; l < 4; ++l) levels[l].clear();
            if (level == 3) { open = true; regionFolder = folder; }
            continue;
        }
        if (inControl)
        {
            if (p.name == "default_path") folder = p.value;
            else if (p.name == "note_offset") noteOffset = std::atoi (p.value.c_str());
            else if (p.name == "octave_offset") octaveOffset = std::atoi (p.value.c_str());
            else if (p.name.compare (0, 6, "set_cc") == 0) controls[std::atoi (p.name.c_str() + 6)] = (float) std::clamp (std::atof (p.value.c_str()) / 127.0, 0.0, 1.0);
            else if (p.name.compare (0, 8, "set_hdcc") == 0) controls[std::atoi (p.name.c_str() + 8)] = (float) std::clamp (std::atof (p.value.c_str()), 0.0, 1.0);
        }
        else if (level >= 0) levels[level][p.name] = p.value;
    }
    finish();

    // Lo que cambia el sonido y no se hace. Los nombres y los colores no cuentan
    for (auto& k : seen)
        if (used.count (k) == 0)
        {
            bool quiet = false;
            for (auto* harmless : { "label", "region_label", "group_label", "master_label", "global_label", "sw_", "image", "ampeg_dynamic", "off_mode", "off_time", "off_curve", "note_polyphony", "polyphony", "xfin_lo", "xfout_hi", "loop_count" })
                quiet = quiet || k.compare (0, std::strlen (harmless), harmless) == 0;
            if (quiet) continue;
            auto shown = k;
            while (! shown.empty() && std::isdigit ((unsigned char) shown.back())) shown.pop_back();
            out.ignored.insert (shown);
        }
    if (out.zones.empty() && out.error.empty()) out.error = reader.error.empty() ? "There is nothing to play in this SFZ." : reader.error;
    if (out.switches.start < 0 && ! out.switchNames.empty()) out.switches.start = out.switchNames.begin()->first;
    return out;
}
}
