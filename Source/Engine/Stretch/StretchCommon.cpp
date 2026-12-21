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

        // Los nombres de groove pueden llevar caracteres que separan campos
        std::string escape (const std::string& t)
        {
            std::string out;

            for (unsigned char ch : t)
            {
                if (ch == ';' || ch == '=' || ch == '/' || ch == '%')
                {
                    char buf[4];
                    std::snprintf (buf, sizeof (buf), "%%%02X", ch);
                    out += buf;
                }
                else
                {
                    out += (char) ch;
                }
            }

            return out;
        }

        std::string unescape (const std::string& t)
        {
            std::string out;

            for (size_t i = 0; i < t.size(); ++i)
            {
                if (t[i] == '%' && i + 2 < t.size())
                {
                    out += (char) std::strtol (t.substr (i + 1, 2).c_str(), nullptr, 16);
                    i += 2;
                }
                else
                {
                    out += t[i];
                }
            }

            return out;
        }

        const char* modeCode (int m)
        {
            switch (m)
            {
                case modeBeats:    return "be";
                case modeTexture:  return "tx";
                case modeTones:    return "to";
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
        s += ";tg=" + number (tonesGrainMs);
        s += ";fo=" + number (formants);
        s += ";en=" + number (envelopeOrder);
        s += ";ga=" + number (grooveAmount);
        s += ";gv=" + escape (groove);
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
                    p.mode = value == "be" ? modeBeats : value == "tx" ? modeTexture
                           : value == "to" ? modeTones : modeComplexPro;
                else if (key == "pr")  p.preserveBeats = std::clamp (v, 0.0, 16.0);
                else if (key == "lp")  p.loopMode = std::clamp ((int) v, 0, 2);
                else if (key == "ev")  p.envelope = std::clamp (v, 0.0, 100.0);
                else if (key == "gs")  p.grainMs = std::clamp (v, 2.0, 500.0);
                else if (key == "tg")  p.tonesGrainMs = std::clamp (v, 12.0, 100.0);
                else if (key == "fx")  p.flux = std::clamp (v, 0.0, 100.0);
                else if (key == "fo")  p.formants = std::clamp (v, 0.0, 100.0);
                else if (key == "en")  p.envelopeOrder = std::clamp (v, 8.0, 256.0);
                else if (key == "ga")  p.grooveAmount = std::clamp (v, 0.0, 100.0);
                else if (key == "gv")  p.groove = unescape (value);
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
            case modeTones:    return makeTonesEngine();
            default:           return makeComplexProEngine();
        }
    }

    int complexProFftSize (double sampleRate)
    {
        const int order = std::clamp ((int) std::lround (std::log2 (std::max (8000.0, sampleRate) * 0.0464)), 9, 14);
        return 1 << order;
    }
}
