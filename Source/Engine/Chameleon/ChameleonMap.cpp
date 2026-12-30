#include "ChameleonMap.h"

#include <algorithm>
#include <cmath>

namespace valley::chameleon
{
size_t Sample::bytes() const
{
    size_t n = 0;
    for (auto& l : levels)
        for (int c = 0; c < 2; ++c) n += l.narrow[c].size() * 2 + l.wide[c].size() * 4;
    return n;
}

float Sample::at (int channel, int i) const
{
    if (i < 0 || i >= length || levels.empty()) return 0;
    const auto& l = levels[0];
    const int c = stereo ? channel : 0;
    return narrow ? (float) l.narrow[c][(size_t) (i + pad)] * (1.0f / 32768.0f) : l.wide[c][(size_t) (i + pad)];
}

int Sample::levelsFor (double semitones, double rate)
{
    // El primer nivel llega solo a una octava; la frecuencia de la tarjeta puede ser menor que la de la muestra
    const double octaves = semitones / 12.0 + std::log2 (std::max (1.0, rate / 44100.0));
    return std::clamp ((int) std::ceil (octaves), 1, maxLevels);
}

namespace
{
    /** Media banda de 63 coeficientes (Kaiser, −90 dB): plana hasta 0,2 de la frecuencia. */
    const std::vector<double>& half()
    {
        static const std::vector<double> taps = []
        {
            constexpr int side = 47;
            const auto bessel = [] (double x) { double s = 1, t = 1; for (int k = 1; k < 40; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
            std::vector<double> h ((size_t) (side + 1));
            double sum = 0;
            for (int i = 0; i <= side; ++i)
            {
                const double x = i * 0.5, u = (double) i / (side + 1);
                h[(size_t) i] = 0.5 * (i == 0 ? 1.0 : std::sin (3.14159265358979 * x) / (3.14159265358979 * x)) * bessel (8.6 * std::sqrt (1 - u * u)) / bessel (8.6);
                sum += h[(size_t) i] * (i == 0 ? 1 : 2);
            }
            for (auto& v : h) v /= sum;
            return h;
        }();
        return taps;
    }

    std::vector<float> halved (const std::vector<float>& x)
    {
        const auto& h = half();
        const int n = (int) x.size(), side = (int) h.size() - 1;
        std::vector<float> y ((size_t) ((n + 1) / 2));
        for (int i = 0; i < (int) y.size(); ++i)
        {
            const int at = 2 * i;
            double s = h[0] * x[(size_t) at];
            for (int k = 1; k <= side; k += 2)              // los pares son cero
            {
                if (at - k >= 0) s += h[(size_t) k] * x[(size_t) (at - k)];
                if (at + k < n)  s += h[(size_t) k] * x[(size_t) (at + k)];
            }
            y[(size_t) i] = (float) s;
        }
        return y;
    }
}

namespace
{
    /** Donde el sonido llega a las cuatro quintas partes de lo más fuerte del primer segundo y medio, y 30 ms más, para dejar atrás el golpe. */
    int attackEnd (const std::vector<float>& left, const std::vector<float>& right, double rate)
    {
        const int hop = std::max (1, (int) (rate * 0.005)), hops = std::min ((int) left.size() / hop, 300);
        if (hops < 8) return 0;
        std::vector<double> power ((size_t) hops), smooth ((size_t) hops);
        for (int h = 0; h < hops; ++h)
            for (int i = h * hop; i < (h + 1) * hop; ++i) power[(size_t) h] += (double) left[(size_t) i] * left[(size_t) i] + (right.empty() ? 0.0 : (double) right[(size_t) i] * right[(size_t) i]);
        double most = 0;
        for (int h = 0; h < hops; ++h)
        {
            for (int k = std::max (0, h - 2); k <= std::min (hops - 1, h + 2); ++k) smooth[(size_t) h] += power[(size_t) k];
            most = std::max (most, smooth[(size_t) h]);
        }
        int at = 0;
        while (at < hops && smooth[(size_t) at] < 0.64 * most) ++at;
        return std::min ((int) left.size() / 2, (at + 6) * hop);
    }
}

std::shared_ptr<Sample> Sample::make (const std::vector<float>& left, const std::vector<float>& right, double rate, bool sixteen, int levels)
{
    if (left.empty() || ! (rate > 0) || (! right.empty() && right.size() != left.size())) return {};
    auto s = std::make_shared<Sample>();
    s->stereo = ! right.empty();
    s->narrow = sixteen;
    s->length = (int) left.size();
    s->rate = rate;

    std::vector<float> now[2] { left, right };
    for (auto& c : now)
        for (auto& v : c)
        {
            if (! std::isfinite (v)) v = 0;
            s->peak = std::max (s->peak, std::abs (v));
        }
    s->settled = attackEnd (now[0], now[1], rate);

    for (int l = 0; l < std::clamp (levels, 1, maxLevels); ++l)
    {
        if (l > 0)
        {
            if (now[0].size() < 8) break;
            for (int c = 0; c < (s->stereo ? 2 : 1); ++c) now[c] = halved (now[c]);
        }
        Level level;
        level.length = (int) now[0].size();
        for (int c = 0; c < (s->stereo ? 2 : 1); ++c)
        {
            const size_t size = now[c].size() + 2 * pad;
            if (sixteen)
            {
                level.narrow[c].assign (size, 0);
                for (size_t i = 0; i < now[c].size(); ++i) level.narrow[c][i + pad] = (int16_t) std::clamp (std::lround (now[c][i] * 32768.0f), -32768L, 32767L);
            }
            else
            {
                level.wide[c].assign (size, 0.0f);
                std::copy (now[c].begin(), now[c].end(), level.wide[c].begin() + pad);
            }
        }
        s->levels.push_back (std::move (level));
    }
    return s;
}

//==============================================================================
Made Made::take (std::vector<Zone>& zones, const Made& plain)
{
    const auto middle = [&zones] (float Zone::* what, float usual)
    {
        if (std::none_of (zones.begin(), zones.end(), [what] (const Zone& z) { return z.trigger != Trigger::release && z.*what >= 0; })) return -1.0f;
        std::vector<float> all;
        for (auto& z : zones)
        {
            if (z.trigger == Trigger::release) continue;
            if (z.*what < 0) z.*what = usual;
            all.push_back (z.*what);
        }
        std::nth_element (all.begin(), all.begin() + (std::ptrdiff_t) (all.size() / 2), all.end());
        return all[all.size() / 2];
    };
    return { middle (&Zone::attack, plain.attack), middle (&Zone::hold, plain.hold), middle (&Zone::decay, plain.decay), middle (&Zone::sustain, plain.sustain), middle (&Zone::release, plain.release) };
}

std::shared_ptr<const Map> Map::make (std::vector<std::shared_ptr<const Sample>> samples, std::vector<Zone> zones, Switches switches, Made made, const Map* before)
{
    auto m = std::make_shared<Map>();
    m->switches = switches;
    m->made = made;
    m->samples = std::move (samples);

    for (auto z : zones)
    {
        // Lo que venga de un proyecto o de un archivo ajeno puede traer cualquier cosa
        z.lowKey = std::clamp (z.lowKey, 0, 127);
        z.highKey = std::clamp (z.highKey, 0, 127);
        z.lowVel = std::clamp (z.lowVel, 0, 127);
        z.highVel = std::clamp (z.highVel, 0, 127);
        z.root = std::clamp (z.root, 0, 127);
        z.seqLength = std::clamp (z.seqLength, 1, 128);
        z.seqPosition = std::clamp (z.seqPosition, 1, z.seqLength);
        const Sample* s = z.sample >= 0 && z.sample < (int) m->samples.size() ? m->samples[(size_t) z.sample].get() : nullptr;
        if (s == nullptr) z.sample = -1;
        float alike = 0;
        if (s != nullptr)
        {
            z.end = z.end > 0 ? std::min (z.end, s->length) : s->length;
            z.start = std::clamp (z.start, 0, std::max (0, z.end - 1));
            if (z.loop != Loop::off)
            {
                z.loopEnd = z.loopEnd > 0 ? std::min (z.loopEnd, z.end) : z.end;
                z.loopStart = std::clamp (z.loopStart, 0, z.loopEnd);
                if (z.loopEnd - z.loopStart < 2) z.loop = Loop::off;
                // Del revés solo tiene sentido ir y volver
                if (z.reverse && z.loop == Loop::sustain) z.loop = Loop::forward;
            }
            const int size = z.loopEnd - z.loopStart;
            const int room = z.reverse ? s->length - z.loopEnd : z.loopStart;
            z.crossfade = z.loop == Loop::forward || z.loop == Loop::sustain ? std::clamp (z.crossfade, 0, std::min (room, size)) : 0;
            const size_t here = m->zones.size();
            const auto same = [&]
            {
                if (before == nullptr || here >= before->zones.size() || before->zones[here].sample < 0) return false;
                const auto& o = before->zones[here];
                return o.loopStart == z.loopStart && o.loopEnd == z.loopEnd && o.crossfade == z.crossfade && o.reverse == z.reverse && before->samples[(size_t) o.sample].get() == s;
            };
            if (z.crossfade > 0 && same()) alike = before->blend[here];
            else if (z.crossfade > 0)
            {
                // Dos trozos iguales se suman derechos; dos que no se parecen, con la potencia. Aquí se mide cuál de las dos cosas son
                double ab = 0, aa = 0, bb = 0;
                const int step = std::max (1, z.crossfade / 20000);
                for (int i = 0; i < z.crossfade; i += step)
                    for (int c = 0; c < (s->stereo ? 2 : 1); ++c)
                    {
                        const int at = z.reverse ? z.loopStart + z.crossfade - 1 - i : z.loopEnd - z.crossfade + i;
                        const double a = s->at (c, at), b = s->at (c, z.reverse ? at + size : at - size);
                        ab += a * b; aa += a * a; bb += b * b;
                    }
                alike = aa > 0 && bb > 0 ? (float) std::clamp (ab / std::sqrt (aa * bb), -0.5, 1.0) : 0.0f;
            }
        }
        m->zones.push_back (z);
        m->blend.push_back (alike);
    }

    m->turns.assign (m->zones.size(), 0u);
    m->firstOf.assign (129, 0);
    for (int k = 0; k < 128; ++k)
    {
        m->firstOf[(size_t) k] = (int) m->byKey.size();
        for (int i = 0; i < (int) m->zones.size(); ++i)
            if (const auto& z = m->zones[(size_t) i]; z.sample >= 0 && k >= z.lowKey && k <= z.highKey) m->byKey.push_back (i);
    }
    m->firstOf[128] = (int) m->byKey.size();
    return m;
}
}
