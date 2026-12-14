/*
    Valley S. · Complex Pro

    Vocoder de fase de alta calidad para mezclas completas, voces y todo lo tonal:

    - Fase reconstruida con integración por montículo del gradiente de fase (PGHI):
      se integran a la vez la frecuencia instantánea (en el tiempo) y el retardo de
      grupo (en frecuencia), empezando por los picos más fuertes. Da mucha menos
      «fasiness» que el vocoder clásico y conserva mejor los ataques.
    - Estéreo enlazado: la fase se calcula una vez (canal medio o lateral, el que
      tenga más energía en cada banda) y los dos canales conservan exactamente su
      diferencia de fase original, así la imagen estéreo no se deshace.
    - Golpes secos intactos: alrededor de cada golpe percusivo claro (bombo, caja…)
      la ventana avanza a velocidad 1 y se reproduce el original tal cual; antes y
      después unas rampas suaves reparten el estiramiento. Las notas (ataques
      tonales) no se tocan, para que lo melódico se estire de forma uniforme.
    - Tono por remuestreo de alta calidad (seno cardinal con Kaiser) y formantes
      conservados con la «envolvente verdadera» (true envelope) del espectro.
*/

#include <JuceHeader.h>
#include "StretchDsp.h"
#include "Engines.h"

namespace valley::stretch
{
namespace
{
    using Cpx = std::complex<float>;

    struct HeapItem
    {
        float mag;
        int bin;
        bool prev;
    };

    class ComplexPro final : public Engine
    {
    public:
        void prepare (const Context& c) override
        {
            ctx = c;
            src = c.source;
            srcRate = src->getSampleRate();
            outRate = c.outputSampleRate;
            C = std::min (2, std::max (1, src->getNumChannels()));

            N = complexProFftSize (srcRate);
            order = (int) std::lround (std::log2 ((double) N));
            half = N / 2;
            numBins = half + 1;
            Hs = N / 8;
            fft = std::make_unique<juce::dsp::FFT> (order);

            win.resize ((size_t) N);
            dwin.resize ((size_t) N);
            twin.resize ((size_t) N);

            for (int n = 0; n < N; ++n)
            {
                const double t = n - half;
                const double a = 2.0 * pi * t / N;
                win[(size_t) n]  = (float) (0.5 + 0.5 * std::cos (a));
                dwin[(size_t) n] = (float) (-(pi / N) * std::sin (a));
                twin[(size_t) n] = (float) (t * (0.5 + 0.5 * std::cos (a)));
            }

            // Normalización de la suma solapada (ventana de análisis × síntesis)
            double sum = 0.0;

            for (int n = 0; n < N; ++n)
                sum += (double) win[(size_t) n] * win[(size_t) n];

            olaGain = (float) ((double) Hs / sum);

            // El inverso de juce::dsp::FFT ya divide entre N
            for (auto* b : { &bufW, &bufD, &bufT, &specW, &specD, &specT, &bufZ, &outZ })
                b->assign ((size_t) N, Cpx());

            for (auto* v : { &mag, &omega, &tau, &anaPhase, &phase, &prevPhase, &prevOmega, &prevMag })
                v->assign ((size_t) numBins, 0.0f);

            gain.assign ((size_t) numBins, 1.0f);
            gainIsUnity = true;
            allocateEnvelope();   // la memoria se reserva aquí, nunca en el hilo de audio

            X0.assign ((size_t) numBins, Cpx());
            X1.assign ((size_t) numBins, Cpx());
            done.assign ((size_t) numBins, 0);
            heap.assign ((size_t) (2 * numBins + 16), HeapItem());

            window.prepare (*src, std::max (32768, 4 * N), std::max (4096, N));

            int ringSize = 1;
            while (ringSize < 6 * N + 16384)
                ringSize <<= 1;

            for (auto& r : ring)
                r.setSize (ringSize);

            reset();
        }

        void reset() override
        {
            needsPrime = true;
            havePrev = false;

            for (auto& c : lockCache)
                c.valid = false;

            for (auto& r : ring)
                r.clear();
        }

        void process (const PositionMap& map, double pitchRatio,
                      float* const* out, int numOut, int numFrames) override
        {
            curMap = &map;
            beta = std::clamp (pitchRatio, 0.0625, 16.0);
            rho = beta * srcRate / outRate;
            const bool direct = std::abs (rho - 1.0) < 1.0e-9;

            if (! direct)
                resampler.setRatio (rho);

            const double support = direct ? 1.0 : resampler.getWidth() + 2.0;

            if (needsPrime)
            {
                internalPos = 0.0;
                nextCentre = (int64_t) std::floor ((-support - half) / Hs) * Hs;
                writtenEnd = nextCentre - half;
                needsPrime = false;
                havePrev = false;
            }

            blockStartInternal = internalPos;

            for (int done = 0; done < numFrames;)
            {
                const int n = std::min (256, numFrames - done);
                const double lastX = internalPos + (n - 1) * rho;
                const auto needUpTo = (int64_t) std::ceil (lastX + support);

                while (nextCentre <= needUpTo + half)
                {
                    synthFrame (nextCentre);
                    nextCentre += Hs;
                }

                for (int ch = 0; ch < numOut; ++ch)
                {
                    const auto& r = ring[(size_t) std::min (ch, C - 1)];
                    float* dest = out[ch] + done;

                    if (direct)
                    {
                        const auto base = (int64_t) std::llround (internalPos);

                        for (int j = 0; j < n; ++j)
                            dest[j] = r.at (base + j);
                    }
                    else
                    {
                        for (int j = 0; j < n; ++j)
                            dest[j] = resampler.interpolate (r, internalPos + j * rho);
                    }
                }

                internalPos += n * rho;
                done += n;
            }
        }

    private:
        //==============================================================================
        Context ctx;
        Source* src = nullptr;
        double srcRate = 44100.0, outRate = 44100.0, beta = 1.0, rho = 1.0;
        int C = 2, N = 4096, order = 12, half = 2048, numBins = 2049, Hs = 512;
        std::unique_ptr<juce::dsp::FFT> fft;
        std::vector<float> win, dwin, twin;
        float olaGain = 1.0f;

        std::vector<Cpx> bufW, bufD, bufT, specW, specD, specT, bufZ, outZ, envIn, envOut;
        std::vector<Cpx> X0, X1;
        std::vector<float> mag, omega, tau, anaPhase, phase, prevPhase, prevOmega, prevMag;
        std::vector<float> gain, logA, teA, env;
        std::unique_ptr<juce::dsp::FFT> envFft;
        int envSize = 64, envOrder = 128;
        unsigned formantFrame = 0;
        bool gainIsUnity = true;
        double gainBeta = 1.0;
        std::vector<char> done;
        std::vector<HeapItem> heap;
        int heapSize = 0;
        float maxMag = 0.0f, prevMaxMag = 0.0f;
        bool havePrev = false;

        std::array<Ring, 2> ring;
        SincResampler resampler;

        const PositionMap* curMap = nullptr;
        bool needsPrime = true;
        double internalPos = 0.0, blockStartInternal = 0.0;
        int64_t nextCentre = 0, writtenEnd = 0;

        struct LockEntry { bool valid = false; double T = 0.0, uT = 0.0; };
        std::array<LockEntry, 8> lockCache;
        int lockCacheNext = 0;

        SourceWindow window;

        //==============================================================================
        double posAt (double u) const
        {
            return curMap->sourcePosition ((u - blockStartInternal) / rho);
        }

        const std::vector<int64_t>* lockPoints() const
        {
            if (ctx.transients != nullptr && ctx.transients->ready.load (std::memory_order_acquire))
                return &ctx.transients->strongSpaced;

            return nullptr;
        }

        /** Instante interno en que debe sonar el golpe T (se recuerda para que todos los
            marcos que lo rodean usen exactamente el mismo). */
        double transientTime (double T, double u, double Pstar, double slope)
        {
            const double estimate = u + (T - Pstar) / slope;

            // Lo recordado vale si es este mismo paso por el golpe (no uno de hace rato)
            for (auto& c : lockCache)
                if (c.valid && c.T == T && std::abs (c.uT - estimate) < 2.0 * N)
                    return c.uT;

            auto& slot = lockCache[(size_t) (lockCacheNext++ % (int) lockCache.size())];
            slot.valid = true;
            slot.T = T;
            slot.uT = estimate;
            return slot.uT;
        }

        /** Dónde se analiza el original para un marco de salida y si se copia tal cual.
            Alrededor de cada golpe fuerte la ventana avanza a velocidad 1 (se reproduce
            tal cual); antes y después, rampas suaves para llegar a tiempo. */
        void decideAnalysis (double u, double& P, bool& identity)
        {
            const double Pstar = posAt (u);
            const double slope = (posAt (u + Hs) - posAt (u - Hs)) / (2.0 * Hs);
            P = Pstar;
            identity = std::abs (slope - 1.0) < 1.0e-4;   // sin estirar: reconstrucción exacta

            auto* points = lockPoints();

            if (identity || points == nullptr || points->empty() || slope < 1.0e-3)
                return;

            const double R = 0.375 * N;                                                         // radio del golpe intacto
            const double Dt = std::max (0.25 * N, 3.0 * R * std::abs (1.0 - slope) / slope);   // rampas
            const double reach = (R + Dt) * std::max (1.0, slope) + N;

            double prevT = 0.0, prevU = -1.0e30, nextT = 0.0, nextU = 1.0e30;

            // Con bucle, cada vuelta tiene sus propios golpes (posiciones desenrolladas)
            ctx.loop.forEachPiece (Pstar - reach, Pstar + reach + 1.0, [&] (double f0, double f1, double shift)
            {
                auto first = std::lower_bound (points->begin(), points->end(), (int64_t) std::ceil (f0));

                for (auto it = first; it != points->end() && (double) *it < f1; ++it)
                {
                    const double T = (double) *it + shift;
                    const double uT = transientTime (T, u, Pstar, slope);

                    if (uT <= u)  { if (uT > prevU) { prevU = uT; prevT = T; } }
                    else          { if (uT < nextU) { nextU = uT; nextT = T; } }
                }
            });

            const bool hasPrev = prevU > -1.0e29, hasNext = nextU < 1.0e29;

            if (hasPrev && u - prevU < R)  { P = prevT + (u - prevU); identity = true; return; }
            if (hasNext && nextU - u < R)  { P = nextT + (u - nextU); identity = true; return; }

            if (hasPrev && u - prevU < R + Dt)
            {
                const double edge = (prevT + R) - (Pstar + (prevU + R - u) * slope);
                P += edge * (1.0 - (u - (prevU + R)) / Dt);
            }

            if (hasNext && nextU - u < R + Dt)
            {
                const double edge = (nextT - R) - (Pstar + (nextU - R - u) * slope);
                P += edge * (1.0 - ((nextU - R) - u) / Dt);
            }

            if (hasPrev)  P = std::max (P, prevT + R);
            if (hasNext)  P = std::min (P, nextT - R);
        }

        //==============================================================================
        void analyse (double P)
        {
            const auto centre = (int64_t) std::llround (P);
            const auto start = centre - half;
            window.ensure (start, N);

            const float* s0 = window.channel (0, start);
            const float* s1 = window.channel (C > 1 ? 1 : 0, start);
            const int mask = N - 1;

            for (int n = 0; n < N; ++n)
            {
                const int idx = (n + half) & mask;
                const float a = s0[n];
                const float b = C > 1 ? s1[n] : 0.0f;
                bufW[(size_t) idx] = { a * win[(size_t) n],  b * win[(size_t) n] };
                bufD[(size_t) idx] = { a * dwin[(size_t) n], b * dwin[(size_t) n] };
                bufT[(size_t) idx] = { a * twin[(size_t) n], b * twin[(size_t) n] };
            }

            fft->perform (bufW.data(), specW.data(), false);
            fft->perform (bufD.data(), specD.data(), false);
            fft->perform (bufT.data(), specT.data(), false);

            maxMag = 0.0f;
            const float binToOmega = (float) (2.0 * pi / N);

            for (int k = 0; k <= half; ++k)
            {
                const int nk = (N - k) & mask;

                auto split = [&] (const std::vector<Cpx>& s, Cpx& a, Cpx& b)
                {
                    const Cpx zk = s[(size_t) k];
                    const Cpx zn = std::conj (s[(size_t) nk]);
                    a = (zk + zn) * 0.5f;
                    b = (zk - zn) * Cpx (0.0f, -0.5f);
                };

                Cpx w0, w1, d0, d1, t0, t1;
                split (specW, w0, w1);
                split (specD, d0, d1);
                split (specT, t0, t1);

                X0[(size_t) k] = w0;
                X1[(size_t) k] = w1;

                Cpx r, rd, rt;

                if (C == 1)
                {
                    r = w0; rd = d0; rt = t0;
                }
                else
                {
                    const Cpx m = w0 + w1, s = w0 - w1;

                    if (std::norm (m) >= std::norm (s))  { r = m; rd = d0 + d1; rt = t0 + t1; }
                    else                                  { r = s; rd = d0 - d1; rt = t0 - t1; }
                }

                const float p = std::norm (r);
                const float mg = std::sqrt (p);
                mag[(size_t) k] = mg;
                maxMag = std::max (maxMag, mg);
                anaPhase[(size_t) k] = std::arg (r);

                if (p > 1.0e-24f)
                {
                    const Cpx cr = std::conj (r) / p;
                    omega[(size_t) k] = binToOmega * (float) k - (rd * cr).imag();
                    tau[(size_t) k] = (rt * cr).real();
                }
                else
                {
                    omega[(size_t) k] = binToOmega * (float) k;
                    tau[(size_t) k] = 0.0f;
                }
            }
        }

        //==============================================================================
        void heapPush (HeapItem item)
        {
            int i = heapSize++;
            heap[(size_t) i] = item;

            while (i > 0)
            {
                const int parent = (i - 1) / 2;

                if (heap[(size_t) parent].mag >= heap[(size_t) i].mag)
                    break;

                std::swap (heap[(size_t) parent], heap[(size_t) i]);
                i = parent;
            }
        }

        HeapItem heapPop()
        {
            const HeapItem top = heap[0];
            heap[0] = heap[(size_t) --heapSize];
            int i = 0;

            for (;;)
            {
                const int l = 2 * i + 1, r = l + 1;
                int largest = i;

                if (l < heapSize && heap[(size_t) l].mag > heap[(size_t) largest].mag)  largest = l;
                if (r < heapSize && heap[(size_t) r].mag > heap[(size_t) largest].mag)  largest = r;

                if (largest == i)
                    break;

                std::swap (heap[(size_t) i], heap[(size_t) largest]);
                i = largest;
            }

            return top;
        }

        /** Integración de fase por montículo (RTPGHI). */
        void integratePhases()
        {
            const float tol = maxMag * 1.0e-5f;
            const float prevTol = prevMaxMag * 1.0e-5f;
            const float freqStep = (float) (2.0 * pi / N);
            const double hop = (double) Hs;
            int remaining = 0;

            for (int k = 0; k <= half; ++k)
            {
                const bool small = mag[(size_t) k] <= tol;
                done[(size_t) k] = small ? 1 : 0;

                if (small)
                    phase[(size_t) k] = anaPhase[(size_t) k];
                else
                    ++remaining;
            }

            heapSize = 0;

            for (int k = 0; k <= half; ++k)
                if (prevMag[(size_t) k] > prevTol)
                    heapPush ({ prevMag[(size_t) k], k, true });

            while (remaining > 0)
            {
                if (heapSize == 0)
                {
                    // Nueva «isla» de energía: se empieza por su pico con la fase original
                    int best = -1;
                    float bestMag = -1.0f;

                    for (int k = 0; k <= half; ++k)
                        if (! done[(size_t) k] && mag[(size_t) k] > bestMag)
                        {
                            bestMag = mag[(size_t) k];
                            best = k;
                        }

                    phase[(size_t) best] = anaPhase[(size_t) best];
                    done[(size_t) best] = 1;
                    --remaining;
                    heapPush ({ mag[(size_t) best], best, false });
                    continue;
                }

                const auto item = heapPop();
                const int k = item.bin;

                if (item.prev)
                {
                    if (! done[(size_t) k])
                    {
                        phase[(size_t) k] = (float) (prevPhase[(size_t) k]
                                                     + hop * 0.5 * ((double) prevOmega[(size_t) k] + omega[(size_t) k]));
                        done[(size_t) k] = 1;
                        --remaining;
                        heapPush ({ mag[(size_t) k], k, false });
                    }
                }
                else
                {
                    if (k + 1 <= half && ! done[(size_t) k + 1])
                    {
                        phase[(size_t) k + 1] = phase[(size_t) k] - freqStep * 0.5f * (tau[(size_t) k] + tau[(size_t) k + 1]);
                        done[(size_t) k + 1] = 1;
                        --remaining;
                        heapPush ({ mag[(size_t) k + 1], k + 1, false });
                    }

                    if (k - 1 >= 0 && ! done[(size_t) k - 1])
                    {
                        phase[(size_t) k - 1] = phase[(size_t) k] + freqStep * 0.5f * (tau[(size_t) k] + tau[(size_t) k - 1]);
                        done[(size_t) k - 1] = 1;
                        --remaining;
                        heapPush ({ mag[(size_t) k - 1], k - 1, false });
                    }
                }
            }
        }

        //==============================================================================
        /** Suavizado cepstral de un espectro logarítmico de envSize/2+1 puntos (orden q). */
        void cepstralSmooth (const std::vector<float>& in, std::vector<float>& outEnv, int q)
        {
            const int M = envSize, h = M / 2;

            for (int k = 0; k <= h; ++k)
                envIn[(size_t) k] = { in[(size_t) k], 0.0f };

            for (int k = 1; k < h; ++k)
                envIn[(size_t) (M - k)] = { in[(size_t) k], 0.0f };

            envFft->perform (envIn.data(), envOut.data(), true);   // cepstro

            const int taper = std::max (2, q / 4);

            for (int i = 0; i < M; ++i)
            {
                const int qi = std::min (i, M - i);
                float w = 0.0f;

                if (qi <= q)
                    w = 1.0f;
                else if (qi < q + taper)
                    w = 0.5f * (1.0f + std::cos ((float) pi * (float) (qi - q) / (float) taper));

                envIn[(size_t) i] = { envOut[(size_t) i].real() * w, 0.0f };
            }

            envFft->perform (envIn.data(), envOut.data(), false);

            for (int k = 0; k <= h; ++k)
                outEnv[(size_t) k] = envOut[(size_t) k].real();
        }

        void allocateEnvelope()
        {
            envOrder = std::clamp ((int) std::lround (ctx.params.envelopeOrder * srcRate / 44100.0), 4, N / 4);
            int M = 64;

            while (M < 4 * envOrder && M < N)
                M <<= 1;

            envSize = M;
            envFft = std::make_unique<juce::dsp::FFT> ((int) std::lround (std::log2 ((double) M)));
            envIn.assign ((size_t) M, Cpx());
            envOut.assign ((size_t) M, Cpx());
            logA.assign ((size_t) (M / 2 + 1), 0.0f);
            teA.assign ((size_t) (M / 2 + 1), 0.0f);
            env.assign ((size_t) (M / 2 + 1), 0.0f);
        }

        /** Corrección de formantes: el remuestreo final los movería con el tono.
            La envolvente se calcula con la «envolvente verdadera» (no baja de los picos)
            sobre el espectro reducido, y se renueva cada dos marcos (cambia despacio). */
        void computeFormantGain()
        {
            const double amount = ctx.params.formants / 100.0;

            if (amount <= 0.001 || std::abs (beta - 1.0) < 1.0e-4)
            {
                if (! gainIsUnity)
                    std::fill (gain.begin(), gain.end(), 1.0f);

                gainIsUnity = true;
                return;
            }

            if (! gainIsUnity && (formantFrame++ & 1) != 0 && std::abs (beta - gainBeta) < 1.0e-9)
                return;

            gainIsUnity = false;
            gainBeta = beta;

            const int q = envOrder;
            const int M = envSize;

            // Espectro logarítmico reducido (máximo de cada grupo: conserva los picos)
            const int D = N / M, h = M / 2;

            for (int j = 0; j <= h; ++j)
            {
                float best = 0.0f;

                for (int k = std::max (0, j * D - D / 2); k <= std::min (half, j * D + D / 2); ++k)
                    best = std::max (best, std::norm (X0[(size_t) k]) + std::norm (X1[(size_t) k]));

                logA[(size_t) j] = 0.5f * std::log (best + 1.0e-20f);
            }

            // Sonidos agudos y claros (voz, viento): la envolvente no debe seguir los
            // armónicos uno a uno. Se busca el pico del cepstro (periodo de la nota) y el
            // orden se limita a la mitad (regla de la envolvente verdadera: fs / 2 f0).
            int qEff = q;
            {
                for (int k = 0; k <= h; ++k)
                    envIn[(size_t) k] = { logA[(size_t) k], 0.0f };

                for (int k = 1; k < h; ++k)
                    envIn[(size_t) (M - k)] = { logA[(size_t) k], 0.0f };

                envFft->perform (envIn.data(), envOut.data(), true);

                const int pMin = std::max (8, (int) (srcRate / 1500.0));
                const int pMax = std::min (h - 2, (int) (srcRate / 70.0));
                int best = -1;
                float bestValue = 0.0f;
                double rms = 0.0;

                for (int i = pMin; i <= pMax; ++i)
                {
                    const float v = envOut[(size_t) i].real();
                    rms += (double) v * v;

                    if (v > bestValue)
                    {
                        bestValue = v;
                        best = i;
                    }
                }

                rms = std::sqrt (rms / std::max (1, pMax - pMin + 1));

                if (best > 0 && bestValue > 0.06f && bestValue > 3.0 * rms)
                    qEff = std::clamp (best / 2, 6, q);
            }

            teA = logA;

            for (int it = 0; it < 6; ++it)
            {
                cepstralSmooth (teA, env, qEff);
                float worst = 0.0f;

                for (int j = 0; j <= h; ++j)
                {
                    const float diff = logA[(size_t) j] - env[(size_t) j];

                    if (diff > 0.0f)
                    {
                        teA[(size_t) j] = logA[(size_t) j];
                        worst = std::max (worst, diff);
                    }
                    else
                    {
                        teA[(size_t) j] = env[(size_t) j];
                    }
                }

                if (worst < 0.23f)   // ~2 dB
                    break;
            }

            const double shift = std::pow (beta, amount);
            const float lo = std::log (std::pow (10.0f, -40.0f / 20.0f));
            const float hi = std::log (std::pow (10.0f, 24.0f / 20.0f));

            auto envAt = [&] (double bin)
            {
                const double x = std::clamp (bin / D, 0.0, (double) h);
                const auto i0 = (int) x;
                const auto i1 = std::min (h, i0 + 1);
                const auto f = (float) (x - i0);
                return env[(size_t) i0] + f * (env[(size_t) i1] - env[(size_t) i0]);
            };

            for (int k = 0; k <= half; ++k)
                gain[(size_t) k] = std::exp (std::clamp (envAt (k * shift) - envAt (k), lo, hi));
        }

        //==============================================================================
        void synthFrame (int64_t centre)
        {
            double P = 0.0;
            bool identity = false;
            decideAnalysis ((double) centre, P, identity);
            analyse (P);

            if (identity || ! havePrev)
                phase = anaPhase;
            else
                integratePhases();

            computeFormantGain();

            // Espectros de salida: misma diferencia de fase entre canales que el original
            for (int k = 0; k <= half; ++k)
            {
                Cpx rot (1.0f, 0.0f);

                if (k > 0 && k < half && mag[(size_t) k] > 0.0f)
                    rot = std::polar (1.0f, phase[(size_t) k] - anaPhase[(size_t) k]);

                rot *= gain[(size_t) k];
                const Cpx y0 = X0[(size_t) k] * rot;
                const Cpx y1 = X1[(size_t) k] * rot;

                bufZ[(size_t) k] = { y0.real() - y1.imag(), y0.imag() + y1.real() };

                if (k > 0 && k < half)
                    bufZ[(size_t) (N - k)] = { y0.real() + y1.imag(), -y0.imag() + y1.real() };
            }

            fft->perform (bufZ.data(), outZ.data(), true);

            // Suma solapada en el búfer interno
            const int64_t begin = centre - half;
            const int64_t end = centre + half;

            for (int64_t i = std::max (writtenEnd, begin); i < end; ++i)
                for (int c = 0; c < C; ++c)
                    ring[(size_t) c].at (i) = 0.0f;

            writtenEnd = std::max (writtenEnd, end);
            const int mask = N - 1;

            for (int n = 0; n < N; ++n)
            {
                const auto& z = outZ[(size_t) ((n + half) & mask)];
                const float w = win[(size_t) n] * olaGain;
                ring[0].at (begin + n) += z.real() * w;

                if (C > 1)
                    ring[1].at (begin + n) += z.imag() * w;
            }

            // Estado para el siguiente marco
            for (int k = 0; k <= half; ++k)
                prevPhase[(size_t) k] = std::remainder (phase[(size_t) k], (float) (2.0 * pi));

            prevOmega = omega;
            prevMag = mag;
            prevMaxMag = maxMag;
            havePrev = true;
        }
    };
}

std::unique_ptr<Engine> makeComplexProEngine()
{
    return std::make_unique<ComplexPro>();
}
}
