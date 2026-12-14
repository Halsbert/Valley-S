/*
    Valley S. · Beats

    Trocea el audio en sus golpes (o en una rejilla de 1/4, 1/8, 1/16…) y dispara
    cada trozo en el momento justo, a su velocidad original: los ataques quedan
    perfectos a cualquier tempo. Si el trozo se acaba antes de que llegue el
    siguiente (tempo más lento), según el modo de bucle se queda en silencio, repite
    su final hacia delante o va y viene. La envolvente apaga cada trozo poco a poco.
    El tono se cambia remuestreando cada trozo (como en Ableton).
*/

#include <JuceHeader.h>
#include "StretchDsp.h"
#include "Engines.h"

namespace valley::stretch
{
namespace
{
    class Beats final : public Engine
    {
    public:
        void prepare (const Context& c) override
        {
            ctx = c;
            src = c.source;
            srcRate = src->getSampleRate();
            outRate = c.outputSampleRate;
            C = std::min (2, std::max (1, src->getNumChannels()));

            // Cada voz lee con dos ventanas propias (la normal y la del cruce del bucle):
            // un trozo que se apaga lejos del que empieza no les obliga a recargar
            for (auto& w : windows)
                w.prepare (*src, 8192, 2048);

            for (size_t i = 0; i < voices.size(); ++i)
            {
                voices[i].win = (int) (2 * i);
                voices[i].xfWin = (int) (2 * i + 1);
            }

            fadeInLen = std::max (8, (int) std::lround (outRate * 0.0007));     // 0,7 ms: ataque nítido sin clic
            fadeOutLen = std::max (16, (int) std::lround (outRate * 0.004));    // 4 ms al cortar un trozo
            markers = c.markers;
            std::sort (markers.begin(), markers.end());
            reset();
        }

        void reset() override
        {
            for (auto& v : voices)
                v.active = false;

            haveSegment = false;
        }

        void process (const PositionMap& map, double pitchRatio,
                      float* const* out, int numOut, int numFrames) override
        {
            const double rateV = std::clamp (pitchRatio, 0.0625, 16.0) * srcRate / outRate;

            for (int ch = 0; ch < numOut; ++ch)
                std::fill (out[ch], out[ch] + numFrames, 0.0f);

            double next = map.sourcePosition (0.0);

            for (int j = 0; j < numFrames; ++j)
            {
                const double P = next;
                next = map.sourcePosition ((double) j + 1.0);

                double s = 0.0, e = 0.0;
                segmentAt (P, s, e);

                if (! haveSegment || s != segStart)
                {
                    const bool natural = haveSegment && s > segStart && std::abs (P - s) <= std::abs (next - P) * 2.0 + 2.0;
                    haveSegment = true;
                    segStart = s;
                    trigger (natural ? s : P, s, e, std::max (1.0e-6, std::abs (next - P)), rateV);
                }

                const double nominal = std::max (1.0e-9, next - P);

                for (auto& v : voices)
                    if (v.active)
                        renderVoice (v, out, numOut, j, rateV, P, nominal);
            }
        }

    private:
        struct Voice
        {
            bool active = false;
            int win = 0, xfWin = 1;   // ventanas del original de esta voz
            double pos = 0.0, dir = 1.0;
            double segStart = 0.0, segEnd = 0.0, loopStart = 0.0;
            double gain = 1.0, decay = 1.0;
            int fadeIn = 0, fadeInTotal = 1, fadeOut = -1;
            bool loops = false;

            // Cruce al volver al inicio del bucle (modo adelante)
            bool xf = false;
            double xfPos = 0.0;
            int xfLeft = 0, xfLen = 1;
        };

        Context ctx;
        Source* src = nullptr;
        double srcRate = 44100.0, outRate = 44100.0;
        int C = 2, fadeInLen = 32, fadeOutLen = 176;
        std::array<Voice, 4> voices;
        std::array<SourceWindow, 8> windows;
        std::vector<double> markers;
        bool haveSegment = false;
        double segStart = 0.0;

        //==============================================================================
        /** Tramo [s, e) que contiene P (posiciones desenrolladas si el clip está en bucle:
            el final y el inicio del bucle también cortan). */
        void segmentAt (double P, double& s, double& e) const
        {
            const auto& loop = ctx.loop;
            const double F = loop.toFile (P);
            fileSegmentAt (F, s, e);

            if (loop.active)
            {
                s = std::max (s, (double) loop.start);
                e = std::min (e, (double) (loop.start + loop.length));
            }

            s += P - F;
            e += P - F;
        }

        /** Tramo [s, e) del archivo que contiene P. */
        void fileSegmentAt (double P, double& s, double& e) const
        {
            const double grid = ctx.params.preserveBeats;

            if (grid > 0.0 && ctx.grid != nullptr && ctx.grid->gridSegmentAt (P, grid, s, e))
                return;

            const TransientAnalysis* a = ctx.transients != nullptr && ctx.transients->ready.load (std::memory_order_acquire)
                                             ? ctx.transients.get() : nullptr;

            if (a == nullptr || a->transients.empty())
            {
                // Sin análisis todavía: rejilla de 1/16 o trozos de 100 ms
                if (ctx.grid != nullptr && ctx.grid->gridSegmentAt (P, 0.25, s, e))
                    return;

                const double len = srcRate * 0.1;
                s = std::floor (P / len) * len;
                e = s + len;
                return;
            }

            s = -1.0e18;
            e = 1.0e18;

            // Golpes detectados
            const auto& t = a->transients;
            auto it = std::upper_bound (t.begin(), t.end(), P, [] (double p, const Transient& tr) { return p < (double) tr.position; });

            if (it != t.end())              e = std::min (e, (double) it->position);
            if (it != t.begin())            s = std::max (s, (double) std::prev (it)->position);

            // Marcadores de warp (también son puntos de corte)
            auto mt = std::upper_bound (markers.begin(), markers.end(), P);

            if (mt != markers.end())        e = std::min (e, *mt);
            if (mt != markers.begin())      s = std::max (s, *std::prev (mt));

            if (s < -1.0e17)  s = std::min (0.0, P);
            if (e > 1.0e17)   e = s + srcRate * 4.0;
        }

        /** Punto de bucle: mitad del trozo, ajustado a un cruce por cero cercano. */
        double findLoopStart (SourceWindow& window, double s, double e)
        {
            double mid = s + 0.5 * (e - s);
            const auto range = (int) std::min ({ srcRate * 0.002, 0.2 * (e - s), (window.getMaxRequest() - 2) * 0.5 });
            const auto base = (int64_t) mid;
            window.ensure (base - range - 1, 2 * range + 2);
            const float* l = window.channel (0, base - range - 1);
            int best = -1;

            for (int i = 1; i < 2 * range + 1; ++i)
                if ((l[i] <= 0.0f && l[i + 1] > 0.0f) && (best < 0 || std::abs (i - range) < std::abs (best - range)))
                    best = i;

            if (best >= 0)
                mid = (double) (base - range - 1 + best);

            return mid;
        }

        void trigger (double startPos, double s, double e, double nominalRate, double rateV)
        {
            // Si el trozo anterior ya está justo ahí (sin estirar), sigue sonando: sin costuras
            if (ctx.params.envelope >= 99.5)
            {
                for (auto& v : voices)
                {
                    if (v.active && v.fadeOut < 0 && ! v.xf && v.dir > 0.0 && std::abs (v.pos - startPos) < 0.5)
                    {
                        v.segStart = s;
                        v.segEnd = e;
                        v.loops = ctx.params.loopMode > 0 && (e - s) > srcRate * 0.010;
                        v.loopStart = v.loops ? findLoopStart (windows[(size_t) v.xfWin], s, e) : e;
                        return;
                    }
                }
            }

            // Los trozos que suenan se apagan rápido
            for (auto& v : voices)
                if (v.active && v.fadeOut < 0)
                    v.fadeOut = fadeOutLen;

            Voice* free = nullptr;

            for (auto& v : voices)
                if (! v.active)
                {
                    free = &v;
                    break;
                }

            if (free == nullptr)
            {
                // Se reutiliza la que más avanzada esté en su fundido
                free = &voices[0];

                for (auto& v : voices)
                    if (v.fadeOut >= 0 && v.fadeOut < free->fadeOut)
                        free = &v;
            }

            auto& v = *free;
            const int keepWin = v.win, keepXfWin = v.xfWin;
            v = Voice();
            v.win = keepWin;
            v.xfWin = keepXfWin;
            v.active = true;
            v.pos = startPos;
            v.segStart = s;
            v.segEnd = e;
            v.fadeIn = v.fadeInTotal = std::abs (startPos - s) < 1.0 ? fadeInLen : fadeOutLen;   // a mitad de trozo, más suave

            const double len = e - s;
            v.loops = ctx.params.loopMode > 0 && len > srcRate * 0.010;
            v.loopStart = v.loops ? findLoopStart (windows[(size_t) v.xfWin], s, e) : e;

            // Envolvente: caída exponencial relativa a lo que dura el trozo
            const double env = ctx.params.envelope;

            if (env >= 99.5)
            {
                v.decay = 1.0;
            }
            else
            {
                const double durOut = len / nominalRate;
                const double tau = std::max (1.0, durOut * std::pow (10.0, env / 100.0 * 2.5 - 1.5));
                v.decay = std::exp (-1.0 / tau);
            }

            (void) rateV;
        }

        void renderVoice (Voice& v, float* const* out, int numOut, int j, double rateV, double P, double nominal)
        {
            float g = (float) v.gain;

            if (v.fadeIn > 0)
            {
                g *= 1.0f - (float) v.fadeIn / (float) v.fadeInTotal;
                --v.fadeIn;
            }

            if (v.fadeOut >= 0)
            {
                g *= (float) v.fadeOut / (float) fadeOutLen;

                if (--v.fadeOut < 0)
                {
                    v.active = false;
                    return;
                }
            }

            float values[2] = { 0.0f, 0.0f };

            if (v.xf)
            {
                const float t = 1.0f - (float) v.xfLeft / (float) v.xfLen;
                const float a = std::cos (t * (float) pi * 0.5f), b = std::sin (t * (float) pi * 0.5f);
                float va[2], vb[2];
                windows[(size_t) v.win].cubicFrame (v.pos, va);
                windows[(size_t) v.xfWin].cubicFrame (v.xfPos, vb);

                for (int ch = 0; ch < 2; ++ch)
                    values[ch] = a * va[ch] + b * vb[ch];

                v.xfPos += rateV;

                if (--v.xfLeft <= 0)
                {
                    // La ventana del cruce pasa a ser la normal (ya tiene ese trozo en memoria)
                    v.xf = false;
                    v.pos = v.xfPos;
                    std::swap (v.win, v.xfWin);
                }
                else
                {
                    v.pos += rateV;
                }
            }
            else
            {
                windows[(size_t) v.win].cubicFrame (v.pos, values);
                v.pos += v.dir * rateV;
            }

            for (int ch = 0; ch < numOut; ++ch)
                out[ch][j] += values[std::min (ch, C - 1)] * g;

            v.gain *= v.decay;

            // Final del trozo: solo si el siguiente golpe no llega antes que el final
            const int mode = ctx.params.loopMode;
            const bool isCurrent = v.segStart == segStart;
            const double outToNext = isCurrent ? (v.segEnd - P) / nominal : 0.0;
            const double outToEnd = (v.segEnd - v.pos) / rateV;
            const bool endComesFirst = ! isCurrent || outToEnd + 1.0 < outToNext;

            if (! v.loops)
            {
                if (v.fadeOut < 0 && endComesFirst && v.pos >= v.segEnd - fadeOutLen * rateV)
                    v.fadeOut = std::max (0, (int) outToEnd);
                return;
            }

            if (mode == 2)
            {
                if (v.dir > 0.0 && v.pos >= v.segEnd && endComesFirst)
                {
                    v.pos = 2.0 * v.segEnd - v.pos;
                    v.dir = -1.0;
                }
                else if (v.dir < 0.0 && v.pos <= v.loopStart)
                {
                    v.pos = 2.0 * v.loopStart - v.pos;
                    v.dir = 1.0;
                }
            }
            else if (! v.xf)
            {
                const double x = std::min (srcRate * 0.005, (v.segEnd - v.loopStart) / 3.0);

                if (v.pos >= v.segEnd - x && endComesFirst)
                {
                    v.xf = true;
                    v.xfPos = v.loopStart - (v.segEnd - v.pos);
                    v.xfLen = v.xfLeft = std::max (1, (int) std::ceil ((v.segEnd - v.pos) / rateV));
                }
            }
        }
    };
}

std::unique_ptr<Engine> makeBeatsEngine()
{
    return std::make_unique<Beats>();
}
}
