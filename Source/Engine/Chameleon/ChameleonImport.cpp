#include "ChameleonImport.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>

namespace valley::chameleon
{
double Pitch::note() const                  { return hz > 0 ? 69.0 + 12.0 * std::log2 (hz / 440.0) : -1.0; }

Pitch findPitch (const std::vector<float>& left, const std::vector<float>& right, double rate)
{
    const int n = (int) left.size();
    if (n < 256 || ! (rate > 0)) return {};
    const auto mono = [&] (int i) { return right.empty() ? left[(size_t) i] : 0.5f * (left[(size_t) i] + right[(size_t) i]); };

    // Desde el punto más fuerte
    float peak = 0;
    int top = 0;
    for (int i = 0; i < n; ++i) if (const float a = std::abs (mono (i)); a > peak) { peak = a; top = i; }
    if (peak < 1.0e-5f) return {};

    // A unos 22 kHz basta para notas de hasta 4 kHz; por encima se afina con la original
    const int skip = std::max (1, (int) std::floor (rate / 22050.0));
    const double sr = rate / skip;
    const int longest = (int) (sr / 25.0), window = std::max (2048, 2 * longest);
    std::vector<std::pair<double, double>> found;                                    // nota y claridad

    for (double after : { 0.06, 0.16, 0.35, 0.8, 1.5 })
    {
        int from = top + (int) (after * rate), size = std::min (window, (n - from) / skip);
        if (size < 512)
        {
            if (! found.empty()) break;
            from = std::max (0, std::min (top, n - window * skip));
            size = std::min (window, (n - from) / skip);
        }
        if (size < 128) break;
        std::vector<double> x ((size_t) size);
        double mean = 0;
        for (int i = 0; i < size; ++i)
        {
            double s = 0;
            for (int j = 0; j < skip; ++j) s += mono (std::min (n - 1, from + i * skip + j));
            mean += x[(size_t) i] = s / skip;
        }
        mean /= size;
        double energy = 0;
        for (auto& v : x) { v -= mean; energy += v * v; }
        if (energy / size < 1.0e-10) continue;

        // McLeod: 2·Σab / Σ(a² + b²)
        const int lags = std::min (longest + 2, size / 2);
        std::vector<double> d ((size_t) lags, 0.0);
        double both = 2 * energy;
        for (int lag = 0; lag < lags; ++lag)
        {
            double s = 0;
            for (int i = 0; i + lag < size; ++i) s += x[(size_t) i] * x[(size_t) (i + lag)];
            d[(size_t) lag] = both > 1.0e-12 ? 2 * s / both : 0;
            both -= x[(size_t) lag] * x[(size_t) lag] + x[(size_t) (size - 1 - lag)] * x[(size_t) (size - 1 - lag)];
        }
        int lag = 1;
        while (lag < lags - 1 && d[(size_t) lag] > 0) ++lag;                          // sale del pico de cero
        std::vector<std::pair<int, double>> peaks;
        double best = 0;
        while (lag < lags - 1)
        {
            while (lag < lags - 1 && d[(size_t) lag] <= 0) ++lag;
            int at = lag;
            while (lag < lags - 1 && d[(size_t) lag] > 0) { if (d[(size_t) lag] > d[(size_t) at]) at = lag; ++lag; }
            if (at > 0 && at < lags - 1 && d[(size_t) at] >= d[(size_t) at - 1] && d[(size_t) at] >= d[(size_t) at + 1]) { peaks.push_back ({ at, d[(size_t) at] }); best = std::max (best, d[(size_t) at]); }
        }
        for (auto [at, height] : peaks)
            if (height >= 0.9 * best)
            {
                const double a = d[(size_t) at - 1], b = d[(size_t) at], c = d[(size_t) at + 1], bow = a - 2 * b + c;
                double exact = at + (std::abs (bow) > 1.0e-12 ? 0.5 * (a - c) / bow : 0.0);
                // Contando varias vueltas, el redondeo pesa menos
                for (int turns = 2; turns <= 16; turns *= 2)
                {
                    const int near = (int) std::lround (exact * turns);
                    if (near + 2 >= lags) break;
                    int m = near;
                    for (int j = std::max (1, near - 2); j <= near + 2; ++j) if (d[(size_t) j] > d[(size_t) m]) m = j;
                    if (d[(size_t) m] < 0.7 * b || m < 1 || m + 1 >= lags) break;
                    const double a2 = d[(size_t) m - 1], b2 = d[(size_t) m], c2 = d[(size_t) m + 1], bow2 = a2 - 2 * b2 + c2;
                    exact = (m + (std::abs (bow2) > 1.0e-12 ? 0.5 * (a2 - c2) / bow2 : 0.0)) / turns;
                }
                const double hz = sr / exact;
                if (hz >= 25 && hz <= 4300) found.push_back ({ 69 + 12 * std::log2 (hz / 440), b });
                break;
            }
    }
    if (found.empty()) return {};
    // La nota en la que coinciden más sitios
    std::pair<double, double> chosen {};
    int most = 0;
    for (auto& f : found)
    {
        int alike = 0;
        double sum = 0, clear = 0;
        for (auto& g : found) if (std::abs (g.first - f.first) < 0.5) { ++alike; sum += g.first * g.second; clear += g.second; }
        if (alike > most || (alike == most && clear / alike > chosen.second)) { most = alike; chosen = { sum / std::max (1.0e-9, clear), clear / alike }; }
    }
    const double agreement = (double) most / (double) found.size();
    if (chosen.second < 0.6 || agreement < 0.5) return { 0, chosen.second * agreement };
    return { 440.0 * std::exp2 ((chosen.first - 69) / 12), chosen.second };
}

//==============================================================================
namespace
{
    std::string lower (std::string s)       { for (auto& c : s) c = (char) std::tolower ((unsigned char) c); return s; }

    /** «f#3», «Bb-1», «c4». El nombre entero de la pieza o, si va pegado a la fuerza («C4v8»), su principio. */
    bool noteAt (const std::string& t, size_t& used, int& note)
    {
        static constexpr int steps[] { 9, 11, 0, 2, 4, 5, 7 };                     // de la A a la G
        if (t.empty()) return false;
        const char letter = (char) std::toupper ((unsigned char) t[0]);
        if (letter < 'A' || letter > 'G') return false;
        size_t i = 1;
        int n = steps[letter - 'A'];
        if (i < t.size() && t[i] == '#') { ++n; ++i; }
        else if (i + 1 < t.size() && (t[i] == 'b' || t[i] == 's') && (std::isdigit ((unsigned char) t[i + 1]) || t[i + 1] == '-')) { n += t[i] == 'b' ? -1 : 1; ++i; }
        bool minus = false;
        if (i < t.size() && t[i] == '-') { minus = true; ++i; }
        if (i >= t.size() || ! std::isdigit ((unsigned char) t[i])) return false;
        const int octave = t[i] - '0';
        if (++i < t.size() && std::isdigit ((unsigned char) t[i])) return false;    // «A12» no es una nota
        used = i;
        note = n + 12 * ((minus ? -octave : octave) + 1);
        return note >= -12 && note <= 139;
    }

    const std::map<std::string, int>& dynamics()
    {
        static const std::map<std::string, int> d { { "pppp", 1 }, { "ppp", 2 }, { "pp", 3 }, { "p", 4 }, { "mp", 5 }, { "mf", 6 }, { "f", 7 }, { "ff", 8 }, { "fff", 9 }, { "ffff", 10 },
                                                    { "piano", 4 }, { "forte", 7 }, { "fortissimo", 8 }, { "pianissimo", 3 }, { "mezzoforte", 6 }, { "mezzopiano", 5 },
                                                    { "soft", 4 }, { "med", 6 }, { "medium", 6 }, { "loud", 8 }, { "hard", 8 } };
        return d;
    }
    bool allDigits (const std::string& s)   { return ! s.empty() && std::all_of (s.begin(), s.end(), [] (char c) { return std::isdigit ((unsigned char) c); }); }
}

NameParts readName (const std::string& fileName)
{
    NameParts r;
    auto name = fileName;
    std::string folder;
    if (const auto slash = name.find_last_of ("/\\"); slash != std::string::npos) { folder = name.substr (0, slash); name = name.substr (slash + 1); }
    if (const auto dot = name.find_last_of ('.'); dot != std::string::npos && dot > 0) name = name.substr (0, dot);

    std::vector<std::string> words;
    std::string word;
    for (size_t i = 0; i < name.size(); ++i)
    {
        const char c = name[i];
        // Un guion delante de un número y detrás de una letra de nota es la octava −1
        const bool octave = c == '-' && ! word.empty() && word.size() <= 2 && std::strchr ("ABCDEFGabcdefg", word[0]) != nullptr && (word.size() == 1 || word[1] == '#' || word[1] == 'b')
                              && i + 1 < name.size() && std::isdigit ((unsigned char) name[i + 1]) && (i + 2 >= name.size() || ! std::isalnum ((unsigned char) name[i + 2]));
        if (std::isalnum ((unsigned char) c) || c == '#' || octave || (unsigned char) c >= 128) word += c;
        else if (! word.empty()) { words.push_back (word); word.clear(); }
    }
    if (! word.empty()) words.push_back (word);

    std::vector<bool> spent (words.size(), false);
    // La nota: la última que lo parezca, que delante suele ir el nombre. Con mayúscula antes que con minúscula: en «KSHarp_A2_f1», f1 es «fuerte, toma 1»
    for (const bool capital : { true, false })
        for (size_t i = words.size(); i-- > 0 && r.note < 0;)
        {
            size_t used = 0;
            int note = 0;
            if ((std::isupper ((unsigned char) words[i][0]) != 0) != capital || ! noteAt (words[i], used, note)) continue;
            const auto rest = words[i].substr (used);
            if (! rest.empty() && ! (std::tolower ((unsigned char) rest[0]) == 'v' && rest.size() > 1)) continue;      // «D3v2» sí, «E3x» no
            r.note = note;
            spent[i] = true;
            if (! rest.empty()) { words.push_back (rest); spent.push_back (false); }
        }
    const auto numbered = [&] (const std::string& w, std::initializer_list<const char*> heads) -> int
    {
        const auto l = lower (w);
        for (auto* h : heads)
        {
            const std::string head (h);
            if (l.size() > head.size() && l.compare (0, head.size(), head) == 0 && allDigits (l.substr (head.size()))) return std::atoi (l.c_str() + head.size());
        }
        return -1;
    };
    for (size_t i = 0; i < words.size(); ++i)
    {
        if (spent[i]) continue;
        const auto l = lower (words[i]);
        const bool nextIsNumber = i + 1 < words.size() && ! spent[i + 1] && allDigits (words[i + 1]);
        if (r.take < 0)
        {
            if (const int n = numbered (words[i], { "rr", "take", "tk", "var", "alt" }); n >= 0) { r.take = n; spent[i] = true; continue; }
            if ((l == "rr" || l == "take" || l == "var") && nextIsNumber) { r.take = std::atoi (words[i + 1].c_str()); spent[i] = spent[i + 1] = true; continue; }
        }
        if (r.layer < 0)
        {
            if (const int n = numbered (words[i], { "v", "vl", "vel", "velocity", "layer", "dyn" }); n >= 0) { r.layer = n; spent[i] = true; continue; }
            if ((l == "vel" || l == "velocity" || l == "layer") && nextIsNumber) { r.layer = std::atoi (words[i + 1].c_str()); spent[i] = spent[i + 1] = true; continue; }
        }
    }
    // La fuerza con palabras, solo si no va con números: en «Vibes_soft_G3_v2», soft son las baquetas
    for (size_t i = 0; i < words.size() && r.layer < 0; ++i)
    {
        if (spent[i]) continue;
        const auto l = lower (words[i]);
        {
            if (const auto it = dynamics().find (l); it != dynamics().end()) { r.layer = it->second; spent[i] = true; continue; }
            // «mf1»: la fuerza y la toma juntas
            size_t end = l.size();
            while (end > 0 && std::isdigit ((unsigned char) l[end - 1])) --end;
            if (end > 0 && end < l.size())
                if (const auto it = dynamics().find (l.substr (0, end)); it != dynamics().end() && l.size() - end < 3)
                {
                    r.layer = it->second;
                    if (r.take < 0) r.take = std::atoi (l.c_str() + end);
                    spent[i] = true;
                }
        }
    }
    // Un número al final: la toma, si ya se sabe la nota; si no, quizá sea la nota
    for (size_t i = words.size(); i-- > 0;)
        if (! spent[i] && allDigits (words[i]) && words[i].size() <= 3)
        {
            if (r.note >= 0) { if (r.take < 0) { r.take = std::atoi (words[i].c_str()); spent[i] = true; } }
            else { r.number = std::atoi (words[i].c_str()); spent[i] = true; }
            break;
        }
    if (! folder.empty()) r.stem = folder + "/";
    bool first = true;
    for (size_t i = 0; i < words.size(); ++i)
        if (! spent[i]) { r.stem += (first ? "" : " ") + words[i]; first = false; }
    return r;
}

//==============================================================================
namespace
{
    /** Lo que suena al soltar una tecla, los ruidos del pedal… */
    bool aside (const std::string& stem)
    {
        const auto l = lower (stem);
        for (auto* w : { "release", "noise", "pedal", "blower", "decay" }) if (l.find (w) != std::string::npos) return true;
        std::string word;
        for (char c : l + " ") { if (std::isalpha ((unsigned char) c)) word += c; else { if (word == "rel" || word == "off" || word == "pedoff") return true; word.clear(); } }
        return false;
    }

    struct Read
    {
        std::vector<NameParts> parts;
        std::vector<std::string> stems;
        std::vector<int> count;
        bool named = false;                 // los nombres dicen la nota
        bool numbers = false;               // la dicen con números MIDI
    };

    Read readAll (const std::vector<ImportFile>& files)
    {
        Read r;
        int notes = 0, numbers = 0;
        std::set<int> different, differentNotes;
        for (auto& f : files)
        {
            r.parts.push_back (readName (f.name));
            const auto& p = r.parts.back();
            if (p.note >= 0) { ++notes; differentNotes.insert (p.note); }
            else if (p.number >= 21 && p.number <= 108) { ++numbers; different.insert (p.number); }
        }
        const int n = (int) files.size();
        r.named = notes * 10 >= n * 7 && (n == 1 || differentNotes.size() > 1 || n < 3);
        r.numbers = ! r.named && n > 3 && numbers * 10 >= n * 9 && (int) different.size() * 3 >= n && *different.rbegin() - *different.begin() >= 12;

        // «glass1_D#4», «glass2_F#4»: el número va con la nota, y es el mismo instrumento. Se junta si no quedan dos archivos en el mismo sitio
        if (r.named)
        {
            std::map<std::string, std::set<std::string>> groups;
            const auto loose = [] (const std::string& stem)
            {
                std::string out;
                for (size_t i = 0; i < stem.size(); ++i)
                    if (! std::isdigit ((unsigned char) stem[i])) out += (char) std::tolower ((unsigned char) stem[i]);
                return out;
            };
            for (auto& p : r.parts) groups[loose (p.stem)].insert (p.stem);
            for (auto& [name, members] : groups)
            {
                if (members.size() < 2) continue;
                std::set<std::array<int, 3>> places;
                bool clash = false;
                for (auto& p : r.parts) if (members.count (p.stem) != 0) clash = clash || ! places.insert ({ p.note, p.layer, p.take }).second;
                if (clash) continue;
                const auto first = *members.begin();
                std::string shown;
                for (size_t i = 0; i < first.size(); ++i) if (! std::isdigit ((unsigned char) first[i])) shown += first[i];
                for (auto& p : r.parts) if (members.count (p.stem) != 0) p.stem = shown;
            }
        }

        std::map<std::string, int> all;
        for (auto& p : r.parts) ++all[p.stem];
        std::vector<std::pair<std::string, int>> sorted (all.begin(), all.end());
        // Lo que suena al soltar y los ruidos del pedal, al final, aunque sean más
        std::stable_sort (sorted.begin(), sorted.end(), [&] (auto& a, auto& b) { const bool x = aside (a.first), y = aside (b.first); return x != y ? y : a.second > b.second; });
        for (auto& s : sorted) { r.stems.push_back (s.first); r.count.push_back (s.second); }
        return r;
    }

    /** Las capas y las tomas de lo que cae en la misma tecla. */
    void stack (std::vector<Zone>& zones, const std::vector<std::pair<int, const NameParts*>>& here, int low, int high, int root, const std::vector<float>& tunes, Imported& result)
    {
        std::map<int, std::vector<int>> layers;                                     // de más floja a más fuerte
        for (size_t i = 0; i < here.size(); ++i) layers[here[i].second->layer].push_back ((int) i);
        const int count = (int) layers.size();
        int which = 0;
        for (auto& [label, members] : layers)
        {
            std::stable_sort (members.begin(), members.end(), [&] (int a, int b) { return here[(size_t) a].second->take < here[(size_t) b].second->take; });
            const int takes = (int) members.size();
            result.takes = std::max (result.takes, takes);
            for (int t = 0; t < takes; ++t)
            {
                Zone z;
                z.sample = here[(size_t) members[(size_t) t]].first;
                z.lowKey = low; z.highKey = high; z.root = root;
                z.lowVel = 1 + which * 127 / count;
                z.highVel = (which + 1) * 127 / count;
                z.seqPosition = t + 1;
                z.seqLength = takes;
                z.tune = tunes[(size_t) members[(size_t) t]];
                if (count > 1) z.velTrack = 50;                                       // las capas ya traen su propia diferencia de volumen
                zones.push_back (z);
            }
            ++which;
        }
        result.layers = std::max (result.layers, count);
    }
}

std::vector<int> toListen (const std::vector<ImportFile>& files, int chosen)
{
    const auto r = readAll (files);
    std::vector<int> mine;
    for (int i = 0; i < (int) files.size(); ++i)
        if (! r.named || (chosen < (int) r.stems.size() && r.parts[(size_t) i].stem == r.stems[(size_t) chosen] && r.parts[(size_t) i].note >= 0)) mine.push_back (i);
    if (r.numbers) return {};
    if (! r.named) return mine;
    // De las del medio: ni los graves ni los agudos del todo se oyen claros
    std::stable_sort (mine.begin(), mine.end(), [&] (int a, int b) { return r.parts[(size_t) a].note < r.parts[(size_t) b].note; });
    std::vector<int> some;
    const int n = (int) mine.size(), most = std::min (9, n);
    for (int i = 0; i < most; ++i) some.push_back (mine[(size_t) ((n * (i + 1)) / (most + 1))]);
    some.erase (std::unique (some.begin(), some.end()), some.end());
    return some;
}

Imported arrange (const std::vector<ImportFile>& files, int chosen)
{
    Imported result;
    if (files.empty()) return result;
    const auto r = readAll (files);

    // Con qué octava escribe C4 quien puso los nombres
    int shift = 0;
    if (r.named)
    {
        std::map<int, int> votes;
        int heard = 0;
        for (size_t i = 0; i < files.size(); ++i)
            if (files[i].heard > 0 && r.parts[i].note >= 0)
            {
                ++heard;
                const double off = files[i].heard - r.parts[i].note, octaves = std::round (off / 12.0);
                if (std::abs (off - 12.0 * octaves) < 0.8) ++votes[(int) octaves * 12];
            }
        for (auto& [s, n] : votes) if (n * 2 > heard && std::abs (s) <= 24) shift = s;
    }

    // Sin nota en el nombre: la que suena, si casi todas tienen una clara y no son todas la misma
    bool byEar = false;
    if (! r.named && ! r.numbers)
    {
        int clear = 0;
        std::set<int> different;
        for (auto& f : files) if (f.heard > 0) { ++clear; different.insert ((int) std::lround (f.heard)); }
        byEar = files.size() == 1 ? clear == 1 : clear * 10 >= (int) files.size() * 9 && (int) different.size() * 3 >= (int) files.size() * 2 && files.size() >= 3;
    }
    result.pitched = r.named || r.numbers || byEar;

    if (result.pitched)
    {
        const bool grouped = r.named;                                               // las articulaciones solo se separan si el nombre dice la nota
        if (grouped) { result.stems = r.stems; result.files = r.count; result.whole = (int) std::count_if (r.stems.begin(), r.stems.end(), [] (auto& x) { return ! aside (x); }); }
        chosen = std::clamp (chosen, 0, std::max (0, (int) r.stems.size() - 1));

        std::map<int, std::vector<std::pair<int, const NameParts*>>> keys;
        std::map<int, std::vector<float>> tunes;
        for (int i = 0; i < (int) files.size(); ++i)
        {
            const auto& p = r.parts[(size_t) i];
            const auto heard = files[(size_t) i].heard;
            if (grouped && (p.stem != r.stems[(size_t) chosen] || p.note < 0)) continue;
            if (! grouped && ! r.numbers && ! (heard > 0)) continue;
            const int key = grouped ? p.note + shift : r.numbers ? p.number : (int) std::lround (heard);
            if (key < 0 || key > 127) continue;
            keys[key].push_back ({ i, &p });
            // De oído, también la afinación fina; si el nombre dice la nota, se respeta como la afinó quien la grabó
            tunes[key].push_back (byEar ? (float) std::clamp (100.0 * (key - heard), -50.0, 50.0) : 0.0f);
        }
        for (auto it = keys.begin(); it != keys.end(); ++it)
        {
            const auto after = std::next (it);
            const int low = it == keys.begin() ? 0 : (std::prev (it)->first + it->first) / 2 + 1, high = after == keys.end() ? 127 : (it->first + after->first) / 2;
            stack (result.zones, it->second, low, high, it->first, tunes[it->first], result);
        }
        return result;
    }

    // Percusión: cada sonido en su tecla, con sus capas y sus tomas
    std::map<std::string, std::vector<std::pair<int, const NameParts*>>> sounds;
    std::vector<std::string> order;
    std::vector<NameParts> own = r.parts;
    for (int i = 0; i < (int) files.size(); ++i)
    {
        auto& p = own[(size_t) i];
        auto stem = p.stem;
        if (p.layer < 0 && p.take < 0 && p.number >= 0) stem += " " + std::to_string (p.number);        // «Kick 01», «Kick 02»: dos bombos distintos
        else if (p.take < 0) p.take = p.number;
        if (p.note >= 0) stem += " " + std::to_string (p.note);
        if (sounds.find (stem) == sounds.end()) order.push_back (stem);
        sounds[stem].push_back ({ i, &p });
    }
    const int first = order.size() <= 92 ? 36 : std::max (0, 128 - (int) order.size());
    for (int k = 0; k < (int) order.size() && first + k < 128; ++k)
    {
        const auto& here = sounds[order[(size_t) k]];
        stack (result.zones, here, first + k, first + k, first + k, std::vector<float> (here.size(), 0.0f), result);
    }
    return result;
}

namespace
{
    int playable (const std::vector<ImportFile>& files)
    {
        const auto r = readAll (files);
        return ! r.named ? 0 : std::min (12, (int) std::count_if (r.stems.begin(), r.stems.end(), [] (auto& x) { return ! aside (x); }));
    }
}

std::vector<int> toListenAll (const std::vector<ImportFile>& files)
{
    std::vector<int> all;
    for (int k = 0; k < playable (files); ++k) for (int i : toListen (files, k)) all.push_back (i);
    return all;
}

Imported arrangeAll (const std::vector<ImportFile>& files)
{
    const int n = playable (files);
    auto result = arrange (files, 0);
    if (n < 2) return result;
    std::vector<Imported> parts;
    int low = 127, high = 0;
    for (int k = 0; k < n; ++k)
    {
        parts.push_back (arrange (files, k));
        for (auto& z : parts.back().zones) { low = std::min (low, z.root); high = std::max (high, z.root); }
    }
    // Desde un Do, dos semitonos o más por debajo de lo más grave; si no cabe, por encima de lo más agudo
    int first = (low - 2 - n) / 12 * 12;
    if (low - 2 - n < 0) first = std::min (128 - n, (high + 3 + 11) / 12 * 12);
    result.zones.clear();
    result.switches = { first, first + n - 1, first };
    for (int k = 0; k < n; ++k)
    {
        result.switchNames[first + k] = parts[(size_t) k].stems[(size_t) k];
        result.layers = std::max (result.layers, parts[(size_t) k].layers);
        result.takes = std::max (result.takes, parts[(size_t) k].takes);
        for (auto z : parts[(size_t) k].zones)
        {
            z.switchKey = first + k;
            if (first < low) z.lowKey = std::max (z.lowKey, first + n);
            else z.highKey = std::min (z.highKey, first - 1);
            if (z.lowKey <= z.highKey) result.zones.push_back (z);
        }
    }
    return result;
}

//==============================================================================
std::vector<int> findHits (const std::vector<float>& left, const std::vector<float>& right, double rate, double sensitivity)
{
    const int n = (int) left.size();
    std::vector<int> hits { 0 };
    if (n < 1024 || ! (rate > 0)) return hits;

    // La energía de cuatro bandas cada 3 ms: un golpe es que alguna suba de repente
    const int hop = std::max (32, (int) (0.003 * rate)), frames = n / hop;
    constexpr int bands = 4;
    std::vector<std::array<double, bands>> energy ((size_t) frames);
    const double corner[] = { 180.0, 900.0, 4000.0 };
    double a[3], state[3] {};
    for (int b = 0; b < 3; ++b) a[b] = 1 - std::exp (-2 * 3.14159265358979 * corner[b] / rate);
    double total = 0;
    for (int f = 0; f < frames; ++f)
    {
        auto& e = energy[(size_t) f];
        e.fill (0.0);
        for (int i = f * hop; i < (f + 1) * hop; ++i)
        {
            const double x = right.empty() ? left[(size_t) i] : 0.5 * (left[(size_t) i] + right[(size_t) i]);
            for (int b = 0; b < 3; ++b) state[b] += a[b] * (x - state[b]);
            const double part[] = { state[0], state[1] - state[0], state[2] - state[1], x - state[2] };
            for (int b = 0; b < bands; ++b) e[(size_t) b] += part[b] * part[b];
        }
        for (auto& v : e) { v /= hop; total = std::max (total, v); }
    }
    if (total <= 0) return hits;
    const double ground = total * 1.0e-5;                                             // −50 dB del más fuerte
    std::vector<double> rise ((size_t) frames, 0.0);
    for (int f = 1; f < frames; ++f)
        for (size_t b = 0; b < bands; ++b)
        {
            double before = 0;
            for (int k = std::max (0, f - 9); k < f; ++k) before = std::max (before, energy[(size_t) k][b]);
            rise[(size_t) f] += std::max (0.0, std::log10 ((energy[(size_t) f][b] + ground) / (before + ground)));
        }

    const double limit = 1.7 * std::pow (0.12, std::clamp (sensitivity, 0.0, 1.0));     // de 1,7 a 0,2 décadas sumadas
    const int apart = std::max (2, (int) (0.045 * rate / hop));
    for (int f = 1; f < frames; ++f)
    {
        if (rise[(size_t) f] < limit) continue;
        bool top = true;
        for (int k = std::max (1, f - apart); k <= std::min (frames - 1, f + apart) && top; ++k) top = rise[(size_t) k] < rise[(size_t) f] || (k >= f && rise[(size_t) k] <= rise[(size_t) f]);
        if (! top) continue;
        // El principio exacto: donde más crece, de 3 ms antes a 3 ms después, lo que cambia la onda de una muestra a otra
        const int from = std::max (hits.back() + 1, (f - 5) * hop), to = std::min (n - 1, (f + 1) * hop), wide = std::max (16, (int) (0.003 * rate));
        const auto change = [&] (int i) { if (i < 1 || i >= n) return 0.0; const double l = left[(size_t) i] - left[(size_t) i - 1], r = right.empty() ? l : right[(size_t) i] - right[(size_t) i - 1]; return l * l + r * r; };
        double before = 0, after = 0, best = -1;
        for (int i = from - wide; i < from; ++i) before += change (i);
        for (int i = from; i < from + wide; ++i) after += change (i);
        int at = from;
        for (int i = from; i < to; ++i)
        {
            if (const double r = after / (before + ground * 1.0e-2); r > best) { best = r; at = i; }
            before += change (i) - change (i - wide);
            after += change (i + wide) - change (i);
        }
        while (at > from && (left[(size_t) at] >= 0) == (left[(size_t) at - 1] >= 0) && at > to - 6 * hop - wide) { if (std::abs (left[(size_t) at]) < 1.0e-4f) break; --at; }     // y a un cruce por cero
        if (at - hits.back() >= apart * hop / 2) hits.push_back (at);
        else if (hits.size() == 1 && at < apart * hop) hits[0] = 0;
    }
    return hits;
}

int nearestZero (const Sample& s, int at, int reach)
{
    for (int d = 0; d <= reach; ++d)
        for (int i : { at - d, at + d })
            if (i > 0 && i < s.length)
            {
                const float a = s.at (0, i - 1) + s.at (1, i - 1), b = s.at (0, i) + s.at (1, i);
                if (b == 0 || (a < 0) != (b < 0)) return i;
            }
    return std::clamp (at, 0, s.length);
}

double fitLoop (const Sample& s, int start, int& end, int reach)
{
    const int wide = std::clamp (start, 64, 1024);
    double best = -2;
    int where = end;
    const int low = std::max (start + 64, end - reach), high = std::min (s.length - 1, end + reach);
    const auto alike = [&] (int e, int step)
    {
        double ab = 0, aa = 0, bb = 0;
        for (int i = -wide; i < wide; i += step)
        {
            const int p = start + i, q = e + i;
            if (p < 0 || q < 0 || q >= s.length || p >= s.length) continue;
            const double a = s.at (0, p) + s.at (1, p), b = s.at (0, q) + s.at (1, q);
            ab += a * b; aa += a * a; bb += b * b;
        }
        return aa > 0 && bb > 0 ? 2 * ab / (aa + bb) : -1.0;                        // también que tengan el mismo nivel
    };
    for (int e = low; e <= high; e += 4) if (const double c = alike (e, 5); c > best) { best = c; where = e; }
    const int around = where;
    best = -2;
    for (int e = std::max (low, around - 6); e <= std::min (high, around + 6); ++e) if (const double c = alike (e, 1); c > best) { best = c; where = e; }
    end = where;
    return best;
}
}
