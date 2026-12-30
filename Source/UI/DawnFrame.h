#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace valley::dawn
{
    constexpr int width = 630, height = 480;
    using Pixels = std::vector<std::uint32_t>;

    inline double bell (double u) { return std::exp (-u * u); }

    // 0x00RRGGBB, top down. One left-to-right pass per five seconds.
    inline void render (const Pixels& base, Pixels& frame, double seconds)
    {
        constexpr double pi = 3.141592653589793;
        const double t = std::fmod (seconds, 5.0) * pi / 5.0;
        const double envelope = std::sin (t), p = envelope * envelope;
        const double centre = -220.0 * std::cos (t);
        frame.resize (base.size());
        for (int i = 0; i < width; ++i)
        {
            const double x = i - 321, d = x - centre;
            const double shine = envelope * (0.86 * bell (d/33) + 0.22 * bell ((d+22)/62));
            const double letters = 0.43 + 0.11*p + 0.88*shine + 0.28*std::min (1.0, shine*1.6);
            const double core = 310*bell (d/18), rim = 185*bell (d/44), haze = 95*bell (d/95);
            const double sky = 110*bell (x/148), ambient = 23*bell (x/185);
            const double arc = 0.33 + 0.50*p + 0.55*p*bell (d/73);
            for (int j = 0; j < height; ++j)
            {
                const auto k = static_cast<std::size_t> (j*width + i);
                const auto pixel = base[k];
                const double y = j - 319, h = y - 0.00047*x*x;
                double light = y > 40 ? letters : 0.46 + 0.48*p + 0.55*bell ((y+238-273*p)/42);
                if (std::abs (h) < 28) light = arc;
                const double glow = envelope * (sky*bell (y/24) + rim*bell (h/10)
                                    + haze*bell (h/22) + core*bell (h/3) + ambient*bell (y/75));
                const auto channel = [=] (int shift, double floorLevel, double warmth)
                {
                    const double v = static_cast<double> ((pixel >> shift) & 255u);
                    return static_cast<std::uint32_t> (std::clamp ((v-floorLevel)*light + glow*warmth, 0.0, 255.0)) << shift;
                };
                frame[k] = channel (16, 6, 1) | channel (8, 2, 0.77) | channel (0, 2, 0.54);
            }
        }
    }
}
