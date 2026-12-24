#include "PercuKit.h"

#include <algorithm>
#include <numeric>

namespace valley::percu
{
bool Kit::isAudible (int pad) const
{
    if (pad < 0 || pad >= (int) pads.size())
        return false;

    const bool anySolo = std::any_of (pads.begin(), pads.end(), [] (const Pad& p) { return p.solo; });
    return anySolo ? pads[(size_t) pad].solo : ! pads[(size_t) pad].mute;
}

bool parseKit (const std::string& text, Kit& kit)
{
    kick::json::Value v;

    if (! kick::json::parse (text, v) || ! v.isObject())
        return false;

    auto* list = v.get ("pads");

    if (list == nullptr || ! list->isArray() || list->arr.empty())
        return false;

    kit = Kit();
    kit.name = v.stringOr ("name", "");
    kit.style = v.stringOr ("style", "");
    kit.bpm = v.numberOr ("bpm", 174);

    // Los límites de los mandos de la página, con margen: un proyecto dañado no debe sonar a todo volumen
    auto whole = [] (const kick::json::Value& o, const char* id, double def, double lo, double hi) { return (int) kick::iround (kick::clamp (o.numberOr (id, def), lo, hi)); };

    for (size_t i = 0; i < (size_t) numPads; ++i)
    {
        Pad p;
        p.note = 36 + (int) i;

        if (i < list->arr.size() && list->arr[i].isObject())
        {
            const auto& o = list->arr[i];
            if (auto* snd = o.get ("snd")) kick::parseKick (*snd, p.snd);
            p.fam = o.stringOr ("fam", "");
            if (auto* snd = o.get ("snd"); snd != nullptr && snd->isObject()) p.fam = snd->stringOr ("fam", p.fam);
            p.pat = o.stringOr ("pat", "");
            p.note = whole (o, "note", p.note, 0, 127);
            p.grp = whole (o, "grp", 0, 0, 4);
            p.tune = whole (o, "tune", 0, -24, 24);
            p.vol = kick::clamp (o.numberOr ("vol", -4), -60, 12);
            p.pan = kick::clamp (o.numberOr ("pan", 0), -1, 1);
            p.mute = o.boolOr ("mute", false);
            p.solo = o.boolOr ("solo", false);
        }

        kit.pads.push_back (std::move (p));
    }

    return true;
}

bool sameSound (const kick::Kick& a, const kick::Kick& b)
{
    auto heard = [] (kick::Kick k)
    {
        k.name.clear();
        k.style.clear();
        k.bpm = 0;
        k.curva = 0;
        k.cut = false;
        return k;
    };

    return heard (a) == heard (b);
}

std::vector<std::vector<Hit>> bars (const Kit& kit)
{
    // Cada ritmo es un compás, o varios separados por |, de cualquier número de pasos
    std::vector<std::vector<std::string>> pats;
    size_t total = 1;

    for (auto& p : kit.pads)
    {
        std::vector<std::string> list (1);

        for (char c : p.pat)
        {
            if (c == '|') list.emplace_back();
            else          list.back() += c;
        }

        if (list.size() > 16) list.resize (16);
        total = std::min ((size_t) 16, std::lcm (total, list.size()));
        pats.push_back (std::move (list));
    }

    std::vector<std::vector<Hit>> out (total);

    for (size_t b = 0; b < total; ++b)
    {
        for (size_t i = 0; i < pats.size(); ++i)
        {
            const auto& s = pats[i][b % pats[i].size()];
            const size_t steps = std::min ((size_t) 96, s.size());

            for (size_t k = 0; k < steps; ++k)
            {
                const char c = s[k];
                const int rolls = c == 'r' ? 2 : c == 't' ? 3 : 1;
                const double force = c == 'X' ? 1 : c == 'x' ? 0.78 : c == 'o' ? 0.55 : 0.8;

                if (c != 'X' && c != 'x' && c != 'o' && rolls == 1)
                    continue;

                for (int q = 0; q < rolls; ++q)
                    out[b].push_back ({ ((double) k + (double) q / rolls) / (double) s.size(), (int) i, (float) (q != 0 ? 0.6 : force) });
            }
        }

        std::stable_sort (out[b].begin(), out[b].end(), [] (const Hit& x, const Hit& y) { return x.at < y.at; });
    }

    return out;
}

Mix mixOf (double volDb, double pan)
{
    const double g = kick::db2g (volDb), z = pan <= 0 ? pan + 1 : pan, a = std::cos (z * kick::PI / 2), b = std::sin (z * kick::PI / 2);

    if (pan <= 0)
        return { (float) g, (float) (g * a), 0.0f, (float) (g * b) };

    return { (float) (g * a), 0.0f, (float) (g * b), (float) g };
}

//==============================================================================
namespace
{
    size_t skipSpace (const std::string& s, size_t i)
    {
        while (i < s.size() && (unsigned char) s[i] <= ' ') ++i;
        return i;
    }

    size_t skipString (const std::string& s, size_t i)
    {
        for (++i; i < s.size() && s[i] != '"'; ++i)
            if (s[i] == '\\') ++i;

        return std::min (s.size(), i + 1);
    }

    /** Dónde acaba el valor que empieza en i. */
    size_t skipValue (const std::string& s, size_t i)
    {
        if (i < s.size() && s[i] == '"')
            return skipString (s, i);

        int depth = 0;

        while (i < s.size())
        {
            const char c = s[i];

            if (c == '"') { i = skipString (s, i); continue; }
            if (c == '{' || c == '[') ++depth;
            else if (c == '}' || c == ']') { if (depth == 0) return i; if (--depth == 0) return i + 1; }
            else if (c == ',' && depth == 0) return i;
            ++i;
        }

        return i;
    }
}

std::pair<size_t, size_t> findMember (const std::string& s, size_t start, const std::string& key)
{
    size_t i = skipSpace (s, start);

    if (i >= s.size() || s[i] != '{')
        return { 0, 0 };

    for (i = skipSpace (s, i + 1); i < s.size() && s[i] == '"'; i = skipSpace (s, i + 1))
    {
        const size_t end = skipString (s, i);
        const bool found = end - i == key.size() + 2 && s.compare (i + 1, key.size(), key) == 0;
        i = skipSpace (s, end);
        if (i >= s.size() || s[i] != ':') break;
        i = skipSpace (s, i + 1);
        const size_t to = skipValue (s, i);
        if (found) return { i, to - i };
        i = skipSpace (s, to);
        if (i >= s.size() || s[i] != ',') break;
    }

    return { 0, 0 };
}

std::pair<size_t, size_t> findSound (const std::string& s, int pad)
{
    const auto list = findMember (s, 0, "pads");

    if (list.second == 0 || s[list.first] != '[')
        return { 0, 0 };

    size_t i = skipSpace (s, list.first + 1);

    for (int k = 0; i < s.size() && s[i] != ']'; ++k)
    {
        if (k == pad)
            return findMember (s, i, "snd");

        i = skipSpace (s, skipValue (s, i));
        if (i >= s.size() || s[i] != ',') break;
        i = skipSpace (s, i + 1);
    }

    return { 0, 0 };
}
}
