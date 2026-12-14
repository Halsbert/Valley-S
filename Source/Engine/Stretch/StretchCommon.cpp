#include "StretchCommon.h"
#include "Engines.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace valley::stretch
{
    namespace
    {
        std::string number (double v)
        {
            char buf[32];
            std::snprintf (buf, sizeof (buf), "%.6g", v);
            return buf;
        }

        const char* modeCode (int m)
        {
            switch (m)
            {
                case modeBeats:    return "be";
                case modeTexture:  return "tx";
                default:           return "cp";
            }
        }
    }

    std::string Params::toString() const
    {
        // Se guardan todos: al volver a un modo se recuperan sus ajustes (como en Ableton)
        std::string s = "m=";
        s += modeCode (mode);
        s += ";pr=" + number (preserveBeats);
        s += ";lp=" + std::to_string (loopMode);
        s += ";ev=" + number (envelope);
        s += ";gs=" + number (grainMs);
        s += ";fx=" + number (flux);
        s += ";fo=" + number (formants);
        s += ";en=" + number (envelopeOrder);
        return s;
    }

    Params Params::fromString (const std::string& text)
    {
        Params p;
        size_t pos = 0;

        while (pos < text.size())
        {
            auto end = text.find (';', pos);

            if (end == std::string::npos)
                end = text.size();

            auto item = text.substr (pos, end - pos);
            auto eq = item.find ('=');

            if (eq != std::string::npos)
            {
                auto key = item.substr (0, eq);
                auto value = item.substr (eq + 1);
                const double v = std::atof (value.c_str());

                if (key == "m")
                    p.mode = value == "be" ? modeBeats : value == "tx" ? modeTexture : modeComplexPro;
                else if (key == "pr")  p.preserveBeats = std::clamp (v, 0.0, 16.0);
                else if (key == "lp")  p.loopMode = std::clamp ((int) v, 0, 2);
                else if (key == "ev")  p.envelope = std::clamp (v, 0.0, 100.0);
                else if (key == "gs")  p.grainMs = std::clamp (v, 5.0, 500.0);
                else if (key == "fx")  p.flux = std::clamp (v, 0.0, 100.0);
                else if (key == "fo")  p.formants = std::clamp (v, 0.0, 100.0);
                else if (key == "en")  p.envelopeOrder = std::clamp (v, 8.0, 256.0);
            }

            pos = end + 1;
        }

        return p;
    }

    std::unique_ptr<Engine> createEngine (int mode)
    {
        switch (mode)
        {
            case modeBeats:    return makeBeatsEngine();
            case modeTexture:  return makeTextureEngine();
            default:           return makeComplexProEngine();
        }
    }

    int complexProFftSize (double sampleRate)
    {
        const int order = std::clamp ((int) std::lround (std::log2 (std::max (8000.0, sampleRate) * 0.0464)), 9, 14);
        return 1 << order;
    }
}
