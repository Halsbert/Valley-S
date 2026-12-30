#include "ChameleonSf2.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

namespace valley::chameleon
{
namespace
{
    // Los números de los generadores, de la norma SoundFont 2.04
    enum Gen { startFine = 0, endFine = 1, loopStartFine = 2, loopEndFine = 3, startCoarse = 4, endCoarse = 12, panGen = 17, attackGen = 34, holdGen = 35, decayGen = 36, sustainGen = 37, releaseGen = 38,
               instrumentGen = 41, keyRange = 43, velRange = 44, loopStartCoarse = 45, attenuation = 48, loopEndCoarse = 50, coarseTune = 51, fineTune = 52, sampleGen = 53, modes = 54, scaleTuning = 56, exclusive = 57, rootKey = 58 };

    struct Bytes
    {
        const uint8_t* p = nullptr;
        size_t n = 0;
        int u8 (size_t i) const         { return i < n ? p[i] : 0; }
        int u16 (size_t i) const        { return u8 (i) | (u8 (i + 1) << 8); }
        uint32_t u32 (size_t i) const   { return (uint32_t) u16 (i) | ((uint32_t) u16 (i + 2) << 16); }
        std::string text (size_t i, size_t most) const
        {
            std::string s;
            for (size_t k = 0; k < most && u8 (i + k) != 0; ++k) s += (char) u8 (i + k);
            return s;
        }
    };
    using Gens = std::map<int, int>;                            // como vienen: 16 bits sin signo
    int sgn (int x)                                             { return x > 32767 ? x - 65536 : x; }

    /** Un nombre que sirva de archivo en cualquier sistema y dentro de un SFZ. */
    std::string clean (const std::string& s, const char* other)
    {
        std::string o;
        for (char c : s) o += (unsigned char) c < 128 && (std::isalnum ((unsigned char) c) || std::strchr (" -_#()+.,'", c) != nullptr) ? c : '_';
        while (! o.empty() && (o.back() == ' ' || o.back() == '.')) o.pop_back();
        while (! o.empty() && (o.front() == ' ' || o.front() == '.')) o.erase (o.begin());
        return o.empty() ? other : o;
    }
    std::string unique (std::string s, std::set<std::string>& taken)
    {
        const auto low = [] (std::string x) { for (auto& c : x) c = (char) std::tolower ((unsigned char) c); return x; };
        const auto base = s;
        for (int i = 2; ! taken.insert (low (s)).second; ++i) s = base + " " + std::to_string (i);
        return s;
    }

    /** Las zonas de un instrumento o de un preset, con lo de la zona global ya puesto. last: el generador que cierra una zona de verdad. */
    std::vector<Gens> zonesOf (const Bytes& bags, const Bytes& gens, int from, int to, int last)
    {
        std::vector<Gens> all;
        Gens global;
        for (int b = from; b < to; ++b)
        {
            Gens g;
            const int a = bags.u16 ((size_t) b * 4), z = bags.u16 ((size_t) b * 4 + 4);
            for (int i = a; i < z && (size_t) i * 4 + 4 <= gens.n; ++i) g[gens.u16 ((size_t) i * 4)] = gens.u16 ((size_t) i * 4 + 2);
            if (g.count (last) == 0) { if (b == from) global = g; continue; }
            for (auto& [k, v] : global) g.emplace (k, v);
            all.push_back (std::move (g));
        }
        return all;
    }
    std::string number (const char* key, double x)
    {
        char t[64];
        std::snprintf (t, sizeof t, " %s=%.4g", key, x);
        for (char* c = t; *c != 0; ++c) if (*c == ',') *c = '.';
        return t;
    }
    std::string whole (const char* key, long x)                 { return " " + std::string (key) + "=" + std::to_string (x); }
}

Sf2File readSf2 (const void* data, size_t size, const std::string& folder)
{
    Sf2File out;
    const Bytes all { static_cast<const uint8_t*> (data), size };
    const auto is = [&] (size_t at, const char* id) { return at + 4 <= size && std::memcmp (all.p + at, id, 4) == 0; };
    if (! is (0, "RIFF") || ! is (8, "sfbk")) { out.error = "This is not a SoundFont."; return out; }

    std::map<std::string, Bytes> chunks;
    for (size_t at = 12; at + 8 <= size;)
    {
        if (is (at, "LIST")) { at += 12; continue; }
        const size_t n = std::min ((size_t) all.u32 (at + 4), size - at - 8);
        chunks.emplace (std::string (reinterpret_cast<const char*> (all.p + at), 4), Bytes { all.p + at + 8, n });
        at += 8 + n + (n & 1);
    }
    const auto phdr = chunks["phdr"], pbag = chunks["pbag"], pgen = chunks["pgen"], inst = chunks["inst"], ibag = chunks["ibag"], igen = chunks["igen"], shdr = chunks["shdr"], smpl = chunks["smpl"];
    out.pcm = smpl.p;
    out.pcmLength = smpl.n / 2;
    if (phdr.n < 38 || inst.n < 44 || shdr.n < 92 || smpl.n < 2) { out.error = "This SoundFont is damaged, or its samples are compressed."; return out; }
    const int presets = (int) (phdr.n / 38) - 1, instruments = (int) (inst.n / 22) - 1, samples = (int) (shdr.n / 46) - 1;

    std::set<std::string> takenSamples, takenPresets;
    std::map<std::pair<int, int>, int> made;                    // las dos mitades (la segunda, -1 si es mono) → su sitio en samples
    const auto sampleFor = [&] (int l, int r)
    {
        if (const auto f = made.find ({ l, r }); f != made.end()) return f->second;
        const size_t a = (size_t) l * 46;
        Sf2File::Sample s;
        s.left = shdr.u32 (a + 20);
        const size_t end = std::min ((size_t) shdr.u32 (a + 24), out.pcmLength);
        s.length = end > s.left ? end - s.left : 0;
        s.rate = (int) std::clamp (shdr.u32 (a + 36), 4000u, 384000u);
        auto name = shdr.text (a, 20);
        if (r >= 0)
        {
            const size_t b = (size_t) r * 46;
            s.right = shdr.u32 (b + 20);
            s.length = std::min (s.length, (size_t) std::max<int64_t> (0, (int64_t) std::min ((size_t) shdr.u32 (b + 24), out.pcmLength) - (int64_t) s.right));
            s.stereo = true;
            while (! name.empty() && name.back() == ' ') name.pop_back();
            if (name.size() > 1 && name.back() == 'L') name.pop_back();
        }
        s.name = unique (clean (name, "Sample"), takenSamples) + ".wav";
        out.samples.push_back (s);
        return made[{ l, r }] = (int) out.samples.size() - 1;
    };

    // Los hay a medio hacer, con instrumentos y sin ningún preset que los use: entonces, un preset por instrumento
    for (int p = 0; p < (presets > 0 ? presets : instruments); ++p)
    {
        const size_t at = (size_t) p * 38;
        Sf2File::Preset preset;
        preset.program = presets > 0 ? phdr.u16 (at + 20) : p;
        preset.bank = presets > 0 ? phdr.u16 (at + 22) : 0;
        std::string body;
        for (auto& pz : presets > 0 ? zonesOf (pbag, pgen, phdr.u16 (at + 24), phdr.u16 (at + 62), instrumentGen) : std::vector<Gens> { { { instrumentGen, p } } })
        {
            const int k = pz.at (instrumentGen);
            if (k >= instruments) continue;
            const auto zones = zonesOf (ibag, igen, inst.u16 ((size_t) k * 22 + 20), inst.u16 ((size_t) k * 22 + 42), sampleGen);
            const auto of = [] (const Gens& g, int id, int other) { const auto f = g.find (id); return f != g.end() ? f->second : other; };
            const auto typeOf = [&] (const Gens& z) { const int s = z.at (sampleGen); return s < samples ? shdr.u16 ((size_t) s * 46 + 44) & 0x7fff : 0; };
            std::vector<bool> used (zones.size(), false);
            for (size_t i = 0; i < zones.size(); ++i)
            {
                auto z = zones[i];
                if (used[i] || z.at (sampleGen) >= samples) continue;
                // Su otra mitad: la misma zona, al otro lado y de la misma duración
                int left = z.at (sampleGen), right = -1;
                const auto lengthOf = [&] (int s) { return (int64_t) shdr.u32 ((size_t) s * 46 + 24) - (int64_t) shdr.u32 ((size_t) s * 46 + 20); };
                const int pan = sgn (of (z, panGen, 0));
                if (std::abs (pan) >= 400 && (typeOf (z) == 2 || typeOf (z) == 4))
                    for (size_t j = i + 1; j < zones.size(); ++j)
                    {
                        const auto& w = zones[j];
                        if (used[j] || w.at (sampleGen) >= samples || typeOf (w) + typeOf (z) != 6 || sgn (of (w, panGen, 0)) != -pan) continue;
                        auto a = z, b = w;
                        for (auto* g : { &a, &b }) { g->erase (panGen); g->erase (sampleGen); }
                        if (a != b || std::abs (lengthOf (left) - lengthOf (w.at (sampleGen))) > 64) continue;
                        right = w.at (sampleGen);
                        if (pan > 0) std::swap (left, right);
                        used[j] = true;
                        z.erase (panGen);
                        break;
                    }
                const auto shift = [&] (int fine, int coarse) { return (long) sgn (of (z, fine, 0)) + 32768L * sgn (of (z, coarse, 0)); };
                // Lo del preset recorta los márgenes y se suma a lo demás
                const auto range = [&] (int id, int& lo, int& hi)
                {
                    const int a = of (z, id, 0x7f00), b = of (pz, id, 0x7f00);
                    lo = std::max (a & 255, b & 255);
                    hi = std::min (a >> 8, b >> 8);
                };
                int lowKey, highKey, lowVel, highVel;
                range (keyRange, lowKey, highKey);
                range (velRange, lowVel, highVel);
                if (lowKey > highKey || lowVel > highVel) continue;
                const auto sum = [&] (int id, int other) { return sgn (of (z, id, other)) + sgn (of (pz, id, 0)); };
                const size_t head = (size_t) left * 46;
                int root = of (z, rootKey, 255);
                if (root > 127) root = shdr.u8 (head + 40);
                if (root > 127) root = 60;
                const int cents = (int) (int8_t) shdr.u8 (head + 41) + sum (fineTune, 0) + 100 * sum (coarseTune, 0);
                const int which = sampleFor (left, right);
                const auto& s = out.samples[(size_t) which];
                if (s.length < 16) continue;
                std::string line = "<region> sample=" + folder + "/" + s.name + "\n ";
                line += whole ("lokey", lowKey) + whole ("hikey", highKey) + whole ("pitch_keycenter", root);
                if (lowVel > 0 || highVel < 127) line += whole ("lovel", lowVel) + whole ("hivel", highVel);
                if (cents != 0) line += whole ("tune", cents);
                if (const int scale = sum (scaleTuning, 100); scale != 100) line += whole ("pitch_keytrack", scale);
                // La atenuación, a 0,4 de lo que dice: es lo que hacen de verdad los aparatos para los que se escribieron
                if (const int a = std::max (0, sum (attenuation, 0)); a > 0) line += number ("volume", -a * 0.04);
                if (const int x = std::clamp (sum (panGen, 0), -500, 500); right < 0 && x != 0) line += number ("pan", x / 5.0);
                if (const long o = shift (startFine, startCoarse); o > 0 && o < (long) s.length) line += whole ("offset", o);
                if (const long e = (long) s.length + shift (endFine, endCoarse); e > 16 && e < (long) s.length) line += whole ("end", e - 1);
                const int mode = of (z, modes, 0) & 3;
                const long a = (long) ((int64_t) shdr.u32 (head + 28) - (int64_t) s.left) + shift (loopStartFine, loopStartCoarse),
                           b = std::min ((long) s.length, (long) ((int64_t) shdr.u32 (head + 32) - (int64_t) s.left) + shift (loopEndFine, loopEndCoarse));
                if ((mode & 1) != 0 && a >= 0 && b > a + 8) line += std::string (mode == 3 ? " loop_mode=loop_sustain" : " loop_mode=loop_continuous") + whole ("loop_start", a) + whole ("loop_end", b - 1);
                else line += " loop_mode=no_loop";
                const auto time = [&] (int id) { return z.count (id) + pz.count (id) > 0 ? std::exp2 (std::clamp (sum (id, -12000), -12000, 8000) / 1200.0) : -1.0; };
                if (const double t = time (attackGen); t > 0.002) line += number ("ampeg_attack", t);
                if (const double t = time (holdGen); t > 0.002) line += number ("ampeg_hold", t);
                if (const double t = time (decayGen); t > 0.002) line += number ("ampeg_decay", t);
                if (const int x = std::clamp (sum (sustainGen, 0), 0, 1000); x > 0) line += number ("ampeg_sustain", x >= 1000 ? 0.0 : 100.0 * std::pow (10.0, -x / 200.0));
                if (const double t = time (releaseGen); t > 0.002) line += number ("ampeg_release", t);
                if (const int x = of (z, exclusive, 0); x > 0) line += whole ("group", x) + whole ("off_by", x);
                for (int g : { 5, 6, 7, 8, 9, 10, 11, 13 }) if (z.count (g) + pz.count (g) > 0) out.ignored = true;
                body += line + "\n";
            }
        }
        if (body.empty()) continue;
        preset.name = unique (clean (presets > 0 ? phdr.text (at, 20) : inst.text ((size_t) p * 22, 20), "Preset"), takenPresets);
        preset.sfz = "// " + preset.name + "\n" + body;
        out.presets.push_back (std::move (preset));
    }
    if (out.presets.empty()) out.error = "This SoundFont has no instruments.";
    std::stable_sort (out.presets.begin(), out.presets.end(), [] (auto& a, auto& b) { return std::pair (a.bank, a.program) < std::pair (b.bank, b.program); });
    return out;
}
}
