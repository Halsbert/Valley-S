#include "GrilloEngine.h"

#include <algorithm>
#include <initializer_list>

// Los 32 efectos punch-in del máster.
namespace valley::grillo
{
namespace
{
    constexpr int gatePattern[] = { 1, 0, 1, 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1 };

    struct Setting { const char* id; double value; };

    /** Los valores de un efecto con algunos mandos cambiados. */
    void setValues (double* v, int type, std::initializer_list<Setting> changes)
    {
        const auto& p = fxTypes[type].params;
        for (int i = 0; i < p.n; ++i) v[i] = p[i].def;
        for (auto& c : changes) v[p.indexOf (c.id)] = c.value;
    }

    enum Id
    {
        none, loop4, loop8, loop16, loop32, unison, octaveUp, octaveDown, stutter, stutter3, scratch, brake, reverse,
        lowPass, highPass, bits, echo, lowUnison, fastScratch, sixEight, restart, freeze, repeatDown, tremolo, gate,
        vinyl, radio, shimmer, grains, shift, robot, crush, tape
    };

    static_assert (tape == numPunch);
}

Punch::Punch (double sampleRate)
    : sr (sampleRate), hl (N), hr (N), eN ((int) std::ceil (sampleRate * 3)), el ((size_t) eN), er ((size_t) eN),
      fz (sampleRate), vy (sampleRate), vr (sampleRate), tp (sampleRate), ot (sampleRate),
      pn (createEffect (fxPan, sampleRate)), sf (createEffect (fxShift, sampleRate)), rm (createEffect (fxShift, sampleRate))
{
    setValues (vFreeze, fxFreeze, { { "on", 1 }, { "size", 150 }, { "spray", 0.25 }, { "width", 0.7 }, { "mix", 1 } });
    setValues (vPan, fxPan, { { "sync", 8 }, { "shape", 0 }, { "amt", 1 }, { "phase", 0 } });
    setValues (vVinyl, fxVinyl, { { "crackle", 0.75 }, { "noise", 0.35 }, { "wow", 0.7 }, { "wear", 0.65 }, { "radio", 0 }, { "mix", 1 } });
    setValues (vRadio, fxVinyl, { { "crackle", 0.25 }, { "noise", 0.3 }, { "wow", 0.15 }, { "wear", 0.5 }, { "radio", 1 }, { "mix", 1 } });
    setValues (vShift, fxShift, { { "mode", 1 }, { "freq", -40 }, { "fb", 0.55 }, { "mix", 1 } });
    setValues (vRing, fxShift, { { "mode", 2 }, { "freq", 140 }, { "mix", 1 } });
    setValues (vCrush, fxOtt, { { "amt", 1 }, { "up", 1 }, { "down", 1 }, { "time", 0.5 }, { "lo", 3 }, { "mid", 0 }, { "hi", 3 }, { "out", 0 } });
    setValues (vTape, fxVinyl, { { "crackle", 0 }, { "noise", 0.04 }, { "wow", 1 }, { "wear", 0.25 }, { "radio", 0 }, { "mix", 1 } });

    sends[0].id = shimmer; sends[0].fx = createEffect (fxShimmer, sr);
    setValues (sends[0].v, fxShimmer, { { "size", 0.88 }, { "shim", 0.75 }, { "pitch", 0 }, { "damp", 0.3 }, { "pre", 10 }, { "mix", 1 } });
    sends[1].id = grains; sends[1].fx = createEffect (fxGrain, sr);
    setValues (sends[1].v, fxGrain, { { "sync", 5 }, { "pitch", 12 }, { "spray", 90 }, { "rate", 25 }, { "fb", 0.55 }, { "mix", 1 } });
}

void Punch::clear()
{
    for (auto* b : { &hl, &hr, &el, &er })
        std::fill (b->begin(), b->end(), 0.0f);

    w = 0; id = 0; k = 0;
    mix = seg = rp = d = env = tt = ch = cl = cr = pg = 0; len = 1; rate = 1;
    f1 = {};
    ew = 0; eg = elp = erp = eHold = 0;
    ugL.clear(); ugR.clear();
    fz.clear(); vy.clear(); vr.clear(); tp.clear(); ot.clear(); pn->clear(); sf->clear(); rm->clear();
    for (auto& s : sends) { s.fx->clear(); s.g = 0; s.hold = 0; s.on = false; }
}

void Punch::begin (int newId, const FxContext& e)
{
    const double sp = e.spStep, pos = e.playing ? e.steps() : 0, now = (double) w;
    tt = 0; env = 0;

    switch (newId)
    {
        case loop4: case loop8: case loop16: case loop32:
        {
            constexpr double divisions[] = { 4, 2, 1, 0.5 };
            const double div = divisions[newId - 1];
            len = jmax (64, jsRound (div * sp));
            seg = e.playing ? now - jsRound (std::fmod (pos, div) * sp) : now;
            break;
        }

        case octaveUp: case octaveDown:                     d = 0; break;
        case scratch: case brake: case fastScratch:         rp = now - 1; rate = 1; break;
        case reverse:                                       seg = now; len = jmax (64, jsRound (4 * sp)); break;
        case lowPass: case highPass:                        f1 = {}; break;

        case freeze:
        {
            const int L = imin (FreezeFx::N - 1, iround ((vFreeze[1] / 1000) * sr * 2.5));
            fz.flen = L;

            for (int i = 0; i < L; ++i)
            {
                const auto j = (size_t) ((w - L + i) & M);
                fz.fl[(size_t) i] = hl[j]; fz.fr[(size_t) i] = hr[j];
            }

            fz.gc = 0; fz.next = 0; fz.on = true; fz.g = 1;
            break;
        }

        case repeatDown:                                    len = jmax (64, jsRound (sp)); seg = now - len; rp = 0; rate = 1; k = 0; break;
        case vinyl:                                         vy.clearDelay(); break;
        case radio:                                         vr.clearDelay(); break;
        case tape:                                          tp.clearDelay(); break;
        case crush:                                         ot.prime(); break;
        default:                                            break;
    }
}

void Punch::process (float* L, float* R, int n, int newId, FxContext& e)
{
    if (newId != id)
    {
        if (newId > 0) begin (newId, e);
        id = newId;
    }

    const double sp = e.spStep, mStep = 1 / (0.004 * sr);
    const double target = id > 0 && id != echo && id != shimmer && id != grains ? 1 : 0;
    const int eTime = imin (eN - 2, iround (3 * sp));
    const double eTarget = id == echo ? 1 : 0;

    if (id == lowPass || id == highPass)
    {
        env = jmin (1, env + n / (4 * sp));
        f1.set (id == lowPass ? 20000 * std::pow (250.0 / 20000, env) : 20 * std::pow (2500.0 / 20, env), 0.55, sr);
    }

    if (id == echo) eHold = sr * 10; else if (eHold > 0) eHold -= n;

    bool anySend = false;
    for (auto& s : sends) { s.on = s.id == id || s.g > 0.0001 || s.hold > 0; anySend = anySend || s.on; }

    if (id == none && mix <= 0 && eg <= 0 && eHold <= 0 && ! anySend)
    {
        for (int i = 0; i < n; ++i) { hl[(size_t) (w & M)] = L[i]; hr[(size_t) (w & M)] = R[i]; ++w; }
        return;
    }

    // Envíos con cola: se alimentan con la entrada y se suman al final
    for (auto& s : sends)
    {
        if (! s.on) continue;
        const double tg = s.id == id ? 1 : 0;
        for (int i = 0; i < n; ++i) { s.g += (tg - s.g) * 0.004; s.bl[i] = (float) (L[i] * s.g); s.br[i] = (float) (R[i] * s.g); }
        s.fx->process (s.bl, s.br, n, s.v, e);
        s.hold = tg > 0 ? sr * 8 : jmax (0, s.hold - n);
    }

    const auto copyInput = [&] { std::copy_n (L, n, tmpL); std::copy_n (R, n, tmpR); };
    if (id == lowPass || id == highPass) { copyInput(); f1.run (tmpL, tmpR, n, id == lowPass ? 0 : 1, 1); }

    // Los que son efectos completos trabajan en una copia
    Effect* block = nullptr;
    const double* values = nullptr;

    switch (id)
    {
        case freeze:   block = &fz; values = vFreeze; break;
        case tremolo:  block = pn.get(); values = vPan; break;
        case vinyl:    block = &vy; values = vVinyl; break;
        case radio:    block = &vr; values = vRadio; break;
        case shift:    block = sf.get(); values = vShift; env = jmin (1, env + n / (8 * sp)); vShift[3] = -30 - 520 * env; break;
        case robot:    block = rm.get(); values = vRing; break;
        case crush:    block = &ot; values = vCrush; break;
        case tape:     block = &tp; values = vTape; break;
        default:       break;
    }

    if (block != nullptr) { copyInput(); block->process (tmpL, tmpR, n, values, e); }

    const double pos0 = e.playing ? e.steps() : tt / sp;

    for (int i = 0; i < n; ++i)
    {
        const double xl = L[i], xr = R[i];
        hl[(size_t) (w & M)] = L[i]; hr[(size_t) (w & M)] = R[i];
        double yl = xl, yr = xr;
        const auto wp = (double) w;                     // sin recortar: el original vuelve a 0 cada 10,9 s y las repeticiones pierden el sitio

        switch (id)
        {
            case loop4: case loop8: case loop16: case loop32:
            {
                const double back = wp - seg;

                if (back >= len)
                {
                    const double ph = std::fmod (back, len);
                    const auto a = (size_t) ((int64_t) (seg + ph) & M);
                    yl = hl[a]; yr = hr[a];

                    if (ph < 256)
                    {
                        const auto b = (size_t) ((int64_t) (seg + len + ph) & M);
                        const double f = ph / 256, ql = hl[b], qr = hr[b];
                        yl = ql + (yl - ql) * f; yr = qr + (yr - qr) * f;
                    }
                }

                break;
            }

            case unison: case lowUnison:
            {
                const double t = tt / sr, d1 = 0.009 * sr + 0.003 * sr * fsin (t * 0.31), d2 = 0.011 * sr + 0.003 * sr * fsin (t * 0.37 + 0.5);

                if (id == unison) { yl = 0.6 * xl + 0.6 * read (hl, wp - d1); yr = 0.6 * xr + 0.6 * read (hr, wp - d2); }
                else
                {
                    const double W = 0.07 * sr;
                    yl = 0.5 * xl + 0.3 * read (hl, wp - d1) + 0.65 * ugL.run (xl, 0.5, W);
                    yr = 0.5 * xr + 0.3 * read (hr, wp - d2) + 0.65 * ugR.run (xr, 0.5, W);
                }

                break;
            }

            case octaveUp: case octaveDown:
            {
                const double ratio = id == octaveUp ? 2 : 0.5, W = jsRound (0.07 * sr);
                d += 1 - ratio; if (d < 0) d += W; if (d >= W) d -= W;
                const double d1 = d, d2 = std::fmod (d + W / 2, W), s1 = std::sin ((PI * d1) / W), s2 = std::sin ((PI * d2) / W), g1 = s1 * s1, g2 = s2 * s2;
                yl = read (hl, wp - d1 - 1) * g1 + read (hl, wp - d2 - 1) * g2;
                yr = read (hr, wp - d1 - 1) * g1 + read (hr, wp - d2 - 1) * g2;
                break;
            }

            case stutter: case stutter3:
            {
                const double per = id == stutter ? sp / 2 : (sp * 2) / 3, ph = std::fmod (tt, per) / per;
                const double g = ph < 0.45 ? jmin (1, (ph * per) / (0.002 * sr)) : ph < 0.5 ? jmax (0, 1 - ((ph - 0.45) * per) / (0.002 * sr)) : 0;
                yl = xl * g; yr = xr * g;
                break;
            }

            case scratch: case fastScratch:
            {
                const double t = tt / sr;
                rate = id == scratch ? 1.15 * fsin (t * 2.3 + 0.25) : 1.7 * fsin (t * 6.2 + 0.25);
                rp = jmin (wp - 1, jmax (wp - N + 8, rp + rate));
                yl = read (hl, rp); yr = read (hr, rp);
                break;
            }

            case brake:
            {
                rate *= std::exp (-1 / (sp * 4 * 0.3)); rp += rate;
                const double g = jmin (1, rate * 4);
                yl = read (hl, rp) * g; yr = read (hr, rp) * g;
                break;
            }

            case reverse:
            {
                const double ph = std::fmod (wp - seg, len), g = jmin (1, jmin (ph / 96, (len - ph) / 96));
                const auto a = (size_t) ((int64_t) (seg - ph) & M);
                yl = hl[a] * g; yr = hr[a] * g;
                break;
            }

            case bits:
                ch += 4000 / sr;
                if (ch >= 1) { ch -= 1; cl = jsRound (xl * 8) / 8; cr = jsRound (xr * 8) / 8; }
                yl = cl; yr = cr;
                break;

            case sixEight:
            {
                // Cada pulso se reparte en tres huecos; el segundo y el tercero llegan con retraso
                const double tb = std::fmod (std::fmod (pos0 + i / sp, 4) + 4, 4), q = (tb * 3) / 4, slot = jmin (2, std::floor (q)), u = ((q - slot) * (sp * 4)) / 3;
                const double dC = (slot * sp) / 3, dP = (std::fmod (slot + 2, 3) * sp) / 3;

                if (u < 96)
                {
                    const double f = u / 96;
                    yl = read (hl, wp - dP) * (1 - f) + read (hl, wp - dC) * f;
                    yr = read (hr, wp - dP) * (1 - f) + read (hr, wp - dC) * f;
                }
                else { yl = read (hl, wp - dC); yr = read (hr, wp - dC); }

                break;
            }

            case repeatDown:
            {
                // Repite la última semicorchea y cada vuelta baja un semitono
                const double win = jmin (1, jmin (rp / 48, (len - rp) / 48));
                yl = read (hl, seg + rp) * win; yr = read (hr, seg + rp) * win;
                rp += rate;
                if (rp >= len) { rp = 0; ++k; rate = std::pow (2.0, -k / 12.0); }
                break;
            }

            case gate:
            {
                const double ps = pos0 + i / sp, fl = std::floor (ps);
                const double tg = gatePattern[(int64_t) fl & 15] && ps - fl < 0.8 ? 1 : 0;
                pg += (tg - pg) * (tg > pg ? 0.02 : 0.006);
                yl = xl * pg; yr = xr * pg;
                break;
            }

            default:
                if (block != nullptr || id == lowPass || id == highPass) { yl = tmpL[i]; yr = tmpR[i]; }
                break;
        }

        // Fundido entre la señal y el efecto
        if (target > mix) mix = jmin (1, mix + mStep); else if (target < mix) mix = jmax (0, mix - mStep);
        double ol = xl + (yl - xl) * mix, orr = xr + (yr - xr) * mix;

        // Eco
        if (eTarget > eg) eg = jmin (1, eg + mStep); else if (eTarget < eg) eg = jmax (0, eg - mStep);
        int r = ew - eTime; if (r < 0) r += eN;
        const double l1 = el[(size_t) r], r1 = er[(size_t) r];
        elp += 0.35 * (l1 - elp); erp += 0.35 * (r1 - erp);
        el[(size_t) ew] = (float) (xr * eg * 0.8 + erp * 0.62); er[(size_t) ew] = (float) (xl * eg * 0.8 + elp * 0.62);
        if (++ew >= eN) ew = 0;
        ol += l1; orr += r1;
        L[i] = (float) ol; R[i] = (float) orr;
        ++w; tt += 1;
    }

    for (auto& s : sends)
        if (s.on)
            for (int i = 0; i < n; ++i) { L[i] += s.bl[i]; R[i] += s.br[i]; }

    if (id != freeze) fz.on = false;
}
}
