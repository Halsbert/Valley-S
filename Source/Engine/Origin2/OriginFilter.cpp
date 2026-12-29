#include "OriginFilter.h"
#include "../Effects/FastMath.h"

#include <complex>
#include <utility>

namespace valley::origin2
{
namespace fast = valley::fx::fast;

namespace
{
    constexpr float headroom = 0.6f;            // a qué nivel entra la señal en lo que satura
    constexpr float knee = 2.0f / 3.0f;         // la curva de todo lo que satura: x / √(1 + ⅔x²)

    float smooth (float x)                      { return x * x * (3.0f - 2.0f * x); }
    f4 root (f4 x)                              { return sqrt (f4 (1.0f) + f4 (knee) * x * x); }

    /** Cuánto de la entrada y de cada etapa del ladder sale. */
    const float* ladderTaps (int model)
    {
        static constexpr float low24[] = { 0, 0, 0, 0, 1 }, low12[] = { 0, 0, 1, 0, 0 }, band12[] = { 0, 2, -2, 0, 0 }, high24[] = { 1, -4, 6, -4, 1 },
                               low6[] = { 0, 1, 0, 0, 0 }, low18[] = { 0, 0, 0, 1, 0 }, band24[] = { 0, 0, 4, -8, 4 }, high12[] = { 1, -2, 1, 0, 0 }, notch[] = { 1, -2, 2, 0, 0 };
        switch (model)
        {
            case ladderLow12:  return low12;
            case ladderBand12: return band12;
            case ladderHigh24: return high24;
            case ladderLow6:   return low6;
            case ladderLow18:  return low18;
            case ladderBand24: return band24;
            case ladderHigh12: return high12;
            case ladderNotch:  return notch;
            default:           return low24;
        }
    }

    /** sen (z) / z, sin problemas en el cero. */
    f4 sinOver (f4 z)
    {
        const f4 turns = z * f4 (0.318309886f), whole = nearest (turns), f = turns - whole, u = f * f;
        const f4 series = f4 (3.14159265f) + u * (f4 (-5.16771278f) + u * (f4 (2.55016404f) + u * (f4 (-0.59926453f) + u * (f4 (0.08214589f) - u * f4 (0.00737043f)))));
        const f4 half = whole * f4 (0.5f), sign = f4 (1.0f) - f4 (4.0f) * abs (half - nearest (half)), size = abs (whole);
        return pick (size, f4 (0.5f), series * f4 (0.318309886f), sign * f * series / pick (size, f4 (0.5f), f4 (1.0f), z));
    }

    /** Dos polos (TPT) sobre una señal: lo grave que queda. x sale con lo que se le quita. */
    struct TwoPoles
    {
        f4 band, low;
        f4 lowpass (f4 x, f4 g)
        {
            const f4 k (1.41421356f), a = f4 (1.0f) / (f4 (1.0f) + g * (g + k)), v = x - low, b = a * (band + g * v), l = low + g * b;
            band = b + b - band;
            low = l + l - low;
            return l;
        }
        f4 highpass (f4 x, f4 g)
        {
            const f4 k (1.41421356f), a = f4 (1.0f) / (f4 (1.0f) + g * (g + k)), v = x - low, b = a * (band + g * v), l = low + g * b;
            band = b + b - band;
            low = l + l - low;
            return x - k * b - l;
        }
    };
}

//==============================================================================
ChainMoves ChainMoves::quiet()
{
    ChainMoves m;
    for (auto& f : m.filters) { f.g.jump (1); f.damping.jump (1); f.drive.jump (1); f.dry.jump (1); }
    m.sat.trim.jump (1);
    m.sat.output.jump (1);
    m.sat.protect.jump (0.01f);
    m.sat.tone.jump (0.1f);
    return m;
}

ChainMoves ChainMoves::beside (const ChainMoves& other)
{
    ChainMoves m = quiet();
    for (int f = 0; f < numFilters; ++f) for (int b = 0; b < 2; ++b) m.filters[f].model[b].still (other.filters[f].model[b]);
    return m;
}

float Chain::svfDamping (float res)             { return 1.41421356f * fast::exp2 (-5.14f * res); }

/** A 4 autooscila; la mitad del mando queda para lo que pasa cerca. */
float Chain::ladderFeedback (float res)         { const float a = 1.0f - res; return 4.15f * (1.0f - a * std::sqrt (a)); }

/** Autooscilando, la saturación baja el tono (un 0,88 % en graves, casi nada a 20 kHz): se le devuelve, y con Key Track al 100 % se puede tocar. */
float Chain::ladderTuning (float feedback, float turn)
{
    return feedback > 4.0f ? 1.0f + (feedback - 4.0f) * (0.0588f - turn * (0.1947f - 0.158f * turn)) : 1.0f;
}

//==============================================================================
namespace
{
    /** Lo que hay que mover de una voz a la cadena y al revés: lo de todos y, de los modelos, lo que usan los que suenan. */
    template <class Move> void eachState (const ChainPlan& plan, Move&& move)
    {
        using Memory = ChainMemory<f4>;
        move ((size_t) 0, Memory::common());
        for (int f = 0; f < numFilters; ++f)
        {
            const auto& c = plan.filters[f];
            const size_t at = Memory::common() + (size_t) (2 * f * Memory::numPoles);
            move (at, (size_t) statesOf (c.now));
            if (c.fade < 1) move (at + Memory::numPoles, (size_t) statesOf (c.before));
        }
    }
}

void Chain::load (const ChainPlan& plan, const ChainMemory<Stereo>& a, const ChainMemory<Stereo>& b, const Input& inA, const Input& inB, int n)
{
    static_assert (sizeof (ChainMemory<f4>) / sizeof (f4) == sizeof (ChainMemory<Stereo>) / sizeof (Stereo));
    eachState (plan, [&] (size_t from, size_t count) { for (size_t i = from; i < from + count; ++i) { const auto& p = a.data()[i]; const auto& q = b.data()[i]; m.data()[i] = f4 (p[0], p[1], q[0], q[1]); } });

    static constexpr float none[mostIn] {};
    const auto braid = [n] (f4* to, const float* al, const float* ar, const float* bl, const float* br)
    {
        for (int i = 0; i < n; i += 4)
        {
            to[i] = f4::load ((al != nullptr ? al : none) + i);
            to[i + 1] = f4::load ((ar != nullptr ? ar : none) + i);
            to[i + 2] = f4::load ((bl != nullptr ? bl : none) + i);
            to[i + 3] = f4::load ((br != nullptr ? br : none) + i);
            turn4 (to[i], to[i + 1], to[i + 2], to[i + 3]);
        }
    };
    // De los osciladores aquí: 19 coeficientes de fase lineal, planos hasta 20 kHz y a −73 dB desde 59 (con la tarjeta a 48). Lo que va de 28 a 48 no se oye, pero su
    // reflejo cae justo encima: si llega al Drive, vuelve como un silbido
    const auto raise = [n] (const f4* x, f4* y)
    {
        const f4 c0 (0.8181117624f), c1 (0.5950131605f), c2 (0.1552111289f), c3 (-0.1087338050f), c4 (-0.0940415482f), c5 (0.0081332517f), c6 (0.0375320314f), c7 (0.0099280039f), c8 (-0.0074650825f), c9 (-0.0042822182f);
        for (int i = 0; i < n; ++i)
        {
            const f4* const p = x + i;
            y[2 * i] = c1 * (p[-4] + p[-5]) + c3 * (p[-3] + p[-6]) + c5 * (p[-2] + p[-7]) + c7 * (p[-1] + p[-8]) + c9 * (p[0] + p[-9]);
            y[2 * i + 1] = c0 * p[-4] + c2 * (p[-3] + p[-5]) + c4 * (p[-2] + p[-6]) + c6 * (p[-1] + p[-7]) + c8 * (p[0] + p[-8]);
        }
    };

    braid (one_ + front, inA.oneL, inA.oneR, inB.oneL, inB.oneR);
    std::copy_n (m.early[0], 9, one_ + front - 9);
    raise (one_ + front, first_ + front);
    std::copy_n (one_ + front + n - 9, 9, m.early[0]);
    std::copy_n (m.first, 3, first_ + front - 3);

    secondUsed = inA.twoL != nullptr || inB.twoL != nullptr;
    if (secondUsed)
    {
        braid (two_ + front, inA.twoL, inA.twoR, inB.twoL, inB.twoR);
        std::copy_n (m.early[1], 9, two_ + front - 9);
        raise (two_ + front, second_ + front);
        std::copy_n (two_ + front + n - 9, 9, m.early[1]);
    }
    std::copy_n (m.second, 2, second_ + front - 2);
    std::copy_n (m.into, 3, into_ + front - 3);
    std::copy_n (m.aside, 2, aside_ + front - 2);
    std::copy_n (m.last, 3, last_ + front - 3);
}

void Chain::store (const ChainPlan& plan, ChainMemory<Stereo>& a, ChainMemory<Stereo>& b, int n)
{
    const int end = front + 2 * n;
    std::copy_n (first_ + end - 3, 3, m.first);
    if (secondUsed) std::copy_n (second_ + end - 2, 2, m.second);
    std::copy_n (into_ + end - 3, 3, m.into);
    std::copy_n (aside_ + end - 2, 2, m.aside);
    std::copy_n (last_ + end - 3, 3, m.last);
    eachState (plan, [&] (size_t from, size_t count)
    {
        for (size_t i = from; i < from + count; ++i)
        {
            float v[4];
            m.data()[i].store (v);
            a.data()[i] = { v[0], v[1] };
            b.data()[i] = { v[2], v[3] };
        }
    });
}

void Chain::run (const ChainPlan& plan, const ChainMoves& a, float ka, const ChainMoves& b, float kb, int from, int to, f4* bus, f4& heat)
{
    f4 *const first = first_ + front, *const second = second_ + front, *const into = into_ + front, *const aside = aside_ + front, *const last = last_ + front;
    const f4 begin (ka, ka, kb, kb), one (1.0f), half (0.5f);

    plan_ = &plan;
    lineLength = plan.lineLength;
    easing = plan.fadeStep;
    const bool saturates = ! (a.sat.amount.isZero() && b.sat.amount.isZero()) || a.sat.output.target != 1 || b.sat.output.target != 1 || a.sat.output.start != 1 || b.sat.output.start != 1;
    filter (0, plan, a.filters[0], b.filters[0], begin, first, work_, from, to);
    if (! sounds (a.filters[1], b.filters[1]) && ! secondUsed)
    {
        // Lo normal con un solo filtro: lo que da va derecho a la saturación, con el retraso del segundo
        for (int i = from; i < to; ++i) { into[i] = work_[i]; aside[i] = f4 (0.0f); last[i] = into[i - 2] + aside[i - 2]; }
        rest (1, into, to);
    }
    else
    {
        // Al segundo entra lo suyo, retrasado como lo que ha pasado por el primero, y lo que dé el primero si van en serie. Lo demás lo espera fuera
        const Line link = line (a.serial, b.serial);
        f4 k = begin;
        for (int i = from; i < to; ++i, k = k + half) { const f4 s = link.at (k); into[i] = s * work_[i]; aside[i] = (one - s) * work_[i]; }
        if (secondUsed) for (int i = from; i < to; ++i) into[i] += second[i - 2];
        filter (1, plan, a.filters[1], b.filters[1], begin, into, work_, from, to);
        for (int i = from; i < to; ++i) last[i] = work_[i] + aside[i - 2];
    }

    const Line amp = line (a.amp, b.amp);
    const f4* out = last - 2;
    if (saturates) { saturate (plan, a.sat, b.sat, begin, last, out_, from, to, heat); out = out_; }
    else
    {
        for (auto& bent : m.bent) for (auto& x : bent) x = f4 (0.0f);
        for (auto* s : { m.low, m.high }) s[0] = s[1] = f4 (0.0f);
    }
    f4 k = begin;
    for (int i = from; i < to; ++i, k = k + half) bus[i] += amp.at (k) * out[i];
}

/** Un filtro apagado: vacío para cuando se encienda, y su Drive, por donde va la señal. x: lo que le entra; to: por dónde va ya. */
void Chain::rest (int f, const f4* x, int to)
{
    const auto& c = plan_->filters[f];
    for (int bank = 0; bank < (c.fade < 1 ? 2 : 1); ++bank) std::fill_n (m.poles[f][bank], statesOf (bank == 0 ? c.now : c.before), f4 (0.0f));
    for (auto& p : m.soft[f]) p = f4 (0.0f);
    for (int i = 0; i < 3; ++i) m.pushed[f][i] = x[to - 3 + i] * f4 (headroom);
    m.half[f][0] = m.half[f][1] = m.pushed[f][1];
    for (auto* l : lines_) if (l != nullptr) l[f].empty();
}

//==============================================================================
/** El Drive y el filtro. El Drive satura con x / √(1 + ⅔x²), que tiene la media exacta entre dos puntos sin dividir entre cero: (x₁+x₀) / (√(1+⅔x₁²) + √(1+⅔x₀²)).
    Se toma en medios pasos y se suman con pesos 1-3-3-1, que apagan lo que se doblaría hacia abajo. A 0 dB no toca nada; desde 6 dB, todo pasa por él. */
void Chain::filter (int f, const ChainPlan& plan, const Moves& p, const Moves& q, f4 begin, const f4* x, f4* out, int from, int to)
{
    const auto& choice = plan.filters[f];
    const int n = to - from;
    const bool fading = choice.fade + plan.fadeStep * (float) from < 1.0f;
    auto& old = m.pushed[f];
    const f4 head (headroom), one (1.0f), step (0.5f);
    if (! sounds (p, q))
    {
        for (int i = from; i < to; ++i) out[i] = x[i - 2];
        rest (f, x, to);
        return;
    }

    const bool nowHot = foldsHighs (choice.now), beforeHot = foldsHighs (choice.before), ladders = nowHot || (fading && beforeHot), others = ! nowHot || (fading && ! beforeHot);
    f4 plain[most], soft[most], result[most];
    if (std::max (std::max (p.drive.start, p.drive.target), std::max (q.drive.start, q.drive.target)) <= 1.0001f)
    {
        for (int i = 0; i < n; ++i) plain[i] = x[from + i - 2] * head;
        if (ladders) std::copy_n (plain, n, soft);
        for (int i = 0; i < 3; ++i) old[i] = x[to - 3 + i] * head;
        m.half[f][0] = m.half[f][1] = old[1];
    }
    else
    {
        f4 a = old[0], b = old[1], c = old[2], before = root (b), h1 = m.half[f][0], h2 = m.half[f][1], k = begin;
        TwoPoles low { m.soft[f][0], m.soft[f][1] };
        const Line drive = line (p.drive, q.drive);
        const f4 cut (plan.softness), nine (9.0f), three (3.0f), sixteenth (0.0625f), eighth (0.125f);
        for (int i = 0; i < n; ++i, k = k + step)
        {
            const f4 d = drive.at (k), in = x[from + i] * d * head, middle = (nine * (b + c) - a - in) * sixteenth, rm = root (middle), rc = root (c);
            const f4 u = (b + middle) / (before + rm), v = (middle + c) / (rm + rc);
            const f4 pushed = (h1 + three * (h2 + u) + v) * eighth, mix = min (one, d - one);
            // El ladder y los demás que saturan por dentro lo hacen otra vez: lo que les llegue por encima de lo que se oye vuelve doblado. Se les quita antes
            if (ladders) soft[i] = b + mix * (low.lowpass (pushed, cut) - b);
            if (others)  plain[i] = b + mix * (pushed - b);
            a = b; b = c; c = in; before = rc; h1 = u; h2 = v;
        }
        old[0] = a; old[1] = b; old[2] = c;
        m.half[f][0] = h1; m.half[f][1] = h2;
        m.soft[f][0] = low.band; m.soft[f][1] = low.low;
    }

    const f4 *const now = nowHot ? soft : plain, *const before = beforeHot ? soft : plain;
    if (! fading) core (f, 0, choice.now, now, result, n, begin, p, q);
    else if (choice.byTurns)
    {
        // Hasta la mitad, el que se va; desde ahí, el que llega. De dos en dos, que es como van las salas
        const auto place = [&] (int i) { return choice.fade + plan.fadeStep * (float) (from + i); };
        int turn = 0;
        while (turn < n && place (turn) < 0.5f) turn += 2;
        if (turn > 0) core (f, 1, choice.before, before, result, turn, begin, p, q);
        if (turn < n) core (f, 0, choice.now, now + turn, result + turn, n - turn, begin + f4 (0.5f * (float) turn), p, q);
        for (int i = 0; i < n; ++i) result[i] = result[i] * f4 (smooth (std::min (1.0f, std::abs (2.0f * place (i) - 1.0f))));
    }
    else
    {
        f4 leaving[most], share[most], entering[most];
        for (int i = 0; i < n; ++i) share[i] = f4 (smooth (std::min (1.0f, choice.fade + plan.fadeStep * (float) (from + i))));
        // A un cuerpo que resuena mucho, un golpe seco al enchufarlo se le queda dentro: entra poco a poco
        const bool gently = modelInfo (choice.now).kernel == Kernel::modal;
        for (int i = 0; gently && i < n; ++i) entering[i] = share[i] * now[i];
        core (f, 0, choice.now, gently ? entering : now, result, n, begin, p, q);
        core (f, 1, choice.before, before, leaving, n, begin, p, q);
        for (int i = 0; i < n; ++i) result[i] = leaving[i] + share[i] * (result[i] - leaving[i]);
    }

    f4 k = begin;
    const f4 back (1.0f / headroom);
    const Line wet = line (p.wet, q.wet), dry = line (p.dry, q.dry);
    for (int i = 0; i < n; ++i, k = k + step) out[from + i] = wet.at (k) * back * result[i] + dry.at (k) * x[from + i - 2];
}

/** Ladder de cuatro etapas, cada una con su saturación, y la realimentación sin retardo: por eso autooscila afinado.

    Cada etapa suma la media exacta de su curva entre las dos muestras: con eso queda un sistema lineal, que se resuelve de una vez, si se sabe cuánto va a saturar
    cada una al final del paso. Se toma lo que saturaban al empezar, menos en la entrada, que es la que da saltos: ahí se cuenta ya con la muestra nueva. Con eso
    solo hace falta una pasada; dos dan lo mismo. */
void Chain::ladder (int model, f4* memory, const f4* in, f4* out, int n, f4 k, const Moves& p, const Moves& q)
{
    const f4 one (1.0f), step (0.5f), half (0.5f);
    const Line cut = line (p.g, q.g), feedback = line (p.feedback, q.feedback);
    const float* const taps = ladderTaps (model);
    const f4 t0 (taps[0]), t1 (taps[1]), t2 (taps[2]), t3 (taps[3]), t4 (taps[4]);
    f4 y0 = memory[0], y1 = memory[1], y2 = memory[2], y3 = memory[3], y4 = memory[4];
    f4 r0 = root (y0), r1 = root (y1), r2 = root (y2), r3 = root (y3), r4 = root (y4);
    const auto advance = [&] (f4 u, f4 g, f4 back)
    {
        const f4 G = g + g, R0 = root (u - back * y4) + r0, R4 = r4 + r4;
        const f4 p1 = one / (r1 + r1 + G), p2 = one / (r2 + r2 + G), p3 = one / (r3 + r3 + G), p4 = one / (R4 + G);
        // Cada etapa sale de la anterior; escrito desde la entrada, para no esperarlas una a una
        const f4 h1 = G * p1, h2 = G * p2, h3 = G * p3, h4 = G * p4, b1 = p1 * (y1 + y1), b3 = p3 * (y3 + y3);
        const f4 h12 = h1 * h2, h34 = h3 * h4, w2 = p2 * (y2 + y2) + h2 * b1, w4 = p4 * (y4 + y4) + h4 * b3;
        const f4 rest = w4 + h34 * w2, gain = h12 * h34, kr = back * R4;
        const f4 z0 = (u + y0 + back * y4 - kr * rest) / (R0 + kr * gain);
        const f4 z1 = b1 + h1 * z0, z2 = w2 + h12 * z0, z3 = (b3 + h3 * w2) + (h3 * h12) * z0, z4 = rest + gain * z0;
        y1 += G * (z0 - z1);
        y2 += G * (z1 - z2);
        y3 += G * (z2 - z3);
        y4 += G * (z3 - z4);
        y0 = u - back * y4;
        r0 = root (y0); r1 = root (y1); r2 = root (y2); r3 = root (y3); r4 = root (y4);
        return t0 * y0 + t1 * y1 + t2 * y2 + t3 * y3 + t4 * y4;
    };
    if (p.fat.isZero() && q.fat.isZero())
        for (int i = 0; i < n; ++i, k = k + step)
        {
            const f4 back = feedback.at (k);
            out[i] = advance (in[i] * (one + half * back), cut.at (k), back);       // al subir la resonancia un ladder pierde graves: se le devuelve la mitad
        }
    else if (model == ladderDirty)
    {
        // Lo que sale mueve el corte: en cada cresta se abre y en cada valle se cierra. Cerca del final, con resonancia, se oye a sí mismo una octava más abajo
        const Line grit = line (p.fat, q.fat);
        const f4 swing (1.6f), least (0.12f);
        for (int i = 0; i < n; ++i, k = k + step)
        {
            const f4 back = feedback.at (k);
            out[i] = advance (in[i] * (one + half * back), cut.at (k) * max (least, one + grit.at (k) * swing * y4 / r4), back);
        }
    }
    else
    {
        // Fat: la vuelta también satura, así que la resonancia no crece sin fin, y los graves vuelven enteros
        const Line fat = line (p.fat, q.fat);
        const f4 hold (6.0f * knee);
        for (int i = 0; i < n; ++i, k = k + step)
        {
            const f4 back = feedback.at (k), f = fat.at (k);
            out[i] = advance (in[i] * (one + half * (one + f) * back), cut.at (k), back / sqrt (one + hold * f * f * y4 * y4));
        }
    }
    memory[0] = y0; memory[1] = y1; memory[2] = y2; memory[3] = y3; memory[4] = y4;
}

void Chain::core (int which, int bank, int model, const f4* in, f4* out, int n, f4 k, const Moves& p, const Moves& q)
{
    f4* const memory = m.poles[which][bank];
    if (isLadder (model)) { ladder (model, memory, in, out, n, k, p, q); return; }
    if (isComb (model)) { comb (which, memory, in, out, n, k, p, q); return; }
    const bool fat = wasPlain (model) && ! (p.fat.isZero() && q.fat.isZero());
    if (fat || modelInfo (model).kernel != Kernel::early)
    {
        // Los de siempre guardan su segunda sección delante
        const bool turned = model == svfLow24 || model == svfHigh24;
        if (turned) { std::swap (memory[0], memory[2]); std::swap (memory[1], memory[3]); }
        ModelCall c;
        c.model = model; c.n = n; c.memory = memory; c.in = in; c.out = out; c.k = k;
        c.p = &p.model[bank]; c.q = &q.model[bank];
        c.lines[0] = lines_[0] + which; c.lines[1] = lines_[1] + which;
        c.lineLength = lineLength; c.tankLength = plan_->tankLength; c.easing = easing; c.network = &plan_->network;
        runModel (c);
        if (turned) { std::swap (memory[0], memory[2]); std::swap (memory[1], memory[3]); }
        return;
    }
    const f4 one (1.0f), two (2.0f), step (0.5f);
    const Line cut = line (p.g, q.g);

    // Filtros de variables de estado, limpios: solo satura su Drive
    const Line damping = line (p.damping, q.damping);
    const auto section = [&] (f4 x, f4 g, f4 damp, f4& m1, f4& m2)
    {
        const f4 a1 = one / (one + g * (g + damp)), a2 = g * a1, a3 = g * a2, v3 = x - m2;
        const f4 band = a1 * m1 + a2 * v3, bottom = m2 + a2 * m1 + a3 * v3;
        m1 = two * band - m1;
        m2 = two * bottom - m2;
        return std::pair<f4, f4> { band, bottom };
    };
    if (isFormant (model))
    {
        // Tres resonancias en paralelo, donde las pone la vocal
        const Line second = line (p.formants[0], q.formants[0]), third = line (p.formants[1], q.formants[1]);
        const Line size1 = line (p.levels[0], q.levels[0]), size2 = line (p.levels[1], q.levels[1]), size3 = line (p.levels[2], q.levels[2]);
        const f4 wide (formantDamping (0));             // más estrechos, no más flojos
        f4 s[6];
        static_assert (std::size (s) <= ChainMemory<f4>::numPoles);
        std::copy_n (memory, 6, s);
        for (int i = 0; i < n; ++i, k = k + step)
        {
            const f4 damp = damping.at (k);
            const f4 a = section (in[i], cut.at (k), damp, s[0], s[1]).first, b = section (in[i], second.at (k), damp, s[2], s[3]).first, c = section (in[i], third.at (k), damp, s[4], s[5]).first;
            out[i] = sqrt (damp * wide) * (size1.at (k) * a + size2.at (k) * b + size3.at (k) * c);
        }
        std::copy_n (s, 6, memory);
        return;
    }
    f4 s1 = memory[0], s2 = memory[1], s3 = memory[2], s4 = memory[3];
    const bool twice = model == svfLow24 || model == svfHigh24, low = model == svfLow12 || model == svfLow24, high = model == svfHigh12 || model == svfHigh24;
    if (twice)
        for (int i = 0; i < n; ++i, k = k + step)
        {
            // Dos secciones: con la resonancia a cero, un Butterworth de cuarto orden
            const f4 g = cut.at (k);
            const auto [b1, l1] = section (in[i], g, f4 (1.84776f), s3, s4);
            const f4 v = low ? l1 : in[i] - f4 (1.84776f) * b1 - l1, k2 = max (f4 (0.04f), damping.at (k) * f4 (0.5412f));
            const auto [b2, l2] = section (v, g, k2, s1, s2);
            out[i] = low ? l2 : v - k2 * b2 - l2;
        }
    else if (model == svfMorph)
    {
        const Line w1 = line (p.weight[0], q.weight[0]), w2 = line (p.weight[1], q.weight[1]), w3 = line (p.weight[2], q.weight[2]);
        for (int i = 0; i < n; ++i, k = k + step)
        {
            const f4 damp = damping.at (k);
            const auto [band, bottom] = section (in[i], cut.at (k), damp, s1, s2);
            out[i] = w1.at (k) * bottom + w2.at (k) * band * sqrt (f4 (1.41421356f) * damp) + w3.at (k) * (in[i] - damp * band - bottom);
        }
    }
    else
        for (int i = 0; i < n; ++i, k = k + step)
        {
            const f4 damp = damping.at (k);
            const auto [band, bottom] = section (in[i], cut.at (k), damp, s1, s2);
            out[i] = low ? bottom : high ? in[i] - damp * band - bottom : model == svfNotch ? in[i] - damp * band : band * sqrt (f4 (1.41421356f) * damp);
        }
    memory[0] = s1; memory[1] = s2; memory[2] = s3; memory[3] = s4;
}

/** Una línea de retardo que se oye a sí misma: resuena en la nota de Cutoff y en todos sus armónicos (o, con el signo cambiado, en los impares). Con Key Track al 100 %
    se toca. En la vuelta hay un paso bajo de un polo: cada pasada pierde agudos, como una cuerda. */
void Chain::comb (int which, f4* memory, const f4* in, f4* out, int n, f4 k, const Moves& p, const Moves& q)
{
    const Line length = line (p.length, q.length), loop = line (p.loop, q.loop), tone = line (p.tone, q.tone);
    CombLine* const lines[2] = { lines_[0] + which, lines_[1] + which };
    for (auto* l : lines) l->take (combPlus);
    f4 low = memory[0];
    const f4 half (0.5f), one (1.0f), step (0.5f);
    for (int i = 0; i < n; ++i, k = k + step)
    {
        // Cuatro puntos de cada voz, alrededor de donde toca leer
        float where[4], points[4][4];
        length.at (k).store (where);
        float part[2];
        for (int v = 0; v < 2; ++v)
        {
            const auto& l = *lines[v];
            const float back = std::clamp (where[v * 2], 3.0f, (float) (lineLength - 4));
            const int whole = (int) back;
            part[v] = back - (float) whole;
            for (int t = 0; t < 4; ++t)
            {
                const int away = whole - 1 + t;         // de más nueva a más vieja
                int from = l.at - away;
                if (from < 0) from += lineLength;
                const bool there = away <= l.filled && l.data != nullptr;
                points[t][v * 2] = there ? l.data[from * 2] : 0.0f;
                points[t][v * 2 + 1] = there ? l.data[from * 2 + 1] : 0.0f;
            }
        }
        const f4 a = f4::load (points[0]), b = f4::load (points[1]), c = f4::load (points[2]), d = f4::load (points[3]), t (part[0], part[0], part[1], part[1]);
        const f4 late = b + half * t * ((c - a) + t * ((f4 (2.0f) * a - f4 (5.0f) * b + f4 (4.0f) * c - d) + t * (f4 (3.0f) * (b - c) + d - a)));
        low += tone.at (k) * (late - low);
        const auto ease = [this] (const CombLine& l) { return l.eased >= CombLine::always ? 1.0f : smooth (std::min (1.0f, easing * (float) l.eased)); };
        const float ea = ease (*lines[0]), eb = ease (*lines[1]);
        const f4 f = loop.at (k), y = in[i] * f4 (ea, ea, eb, eb) + f * low;
        float v4[4];
        y.store (v4);
        for (int v = 0; v < 2; ++v)
        {
            auto& l = *lines[v];
            if (l.data == nullptr) continue;
            l.data[l.at * 2] = v4[v * 2];
            l.data[l.at * 2 + 1] = v4[v * 2 + 1];
            if (++l.at >= lineLength) l.at = 0;
            l.filled = std::min (l.filled + 1, lineLength);
            if (l.eased < CombLine::always) l.eased = std::min (l.eased + 1, CombLine::always - 1);
        }
        // Cuanto más resuena, más sube lo que cae en la nota y más baja lo que no: se queda a medio camino
        const f4 s = sqrt (one - abs (f));
        out[i] = y * s * (f4 (0.25f) + f4 (0.75f) * s);
    }
    memory[0] = low;
}

//==============================================================================
/** La saturación. Lo que sale es lo limpio más lo que la curva le añade, y a eso se le quita lo de debajo de Protect y lo de encima de Tone: el grave y los agudos
    de la fuente pasan como estaban, sin cruces de fase que cuidar, y lo que crea el Bias en continua se queda fuera. Con Mix a cero o sin Drive, sale lo mismo que entra.

    La curva va sin escalar (a poco nivel, lo que sale es igual a lo que entra): G es lo que se multiplica antes de doblarla, y trim, lo que hay que subirla después. */
void Chain::saturate (const ChainPlan& plan, const ChainMoves::Saturation& p, const ChainMoves::Saturation& q, f4 begin, const f4* x, f4* out, int from, int to, f4& heat)
{
    const int n = to - from;
    const f4 one (1.0f), half (0.5f);
    const Line output = line (p.output, q.output), gain = line (p.gain, q.gain), bias = line (p.bias, q.bias), still = line (p.still, q.still);
    const auto& choice = plan.curve;
    const bool fading = choice.fade + plan.fadeStep * (float) from < 1.0f;
    f4 bent[most];
    const f4 nine (9.0f), three (3.0f), sixteenth (0.0625f), eighth (0.125f);
    // Lo que da la curva en cada muestra, sin lo que da con solo el Bias: su media exacta en medios pasos, como en el Drive
    const auto shape = [&] (int type, f4* y, f4* memory)
    {
        f4 k = begin, e1 = memory[0], e2 = memory[1];
        if (type == foldSat)
            // La media de un seno entre dos puntos: sen (ū) · sen (Δ/2) / (Δ/2)
            for (int i = 0; i < n; ++i, k = k + half)
            {
                const f4 G = gain.at (k), B = bias.at (k), quiet = still.at (k), *const at = x + from + i;
                const f4 u = at[-2], w = at[-1], middle = (nine * (u + w) - at[-3] - at[0]) * sixteenth;
                const auto mean = [&] (f4 v, f4 z) { const f4 c = half * (v + z) + B; return c * sinOver (G * c) * sinOver (G * half * (z - v)) - quiet; };
                const f4 c = mean (u, middle), d = mean (middle, w);
                y[i] = (e1 + three * (e2 + c) + d) * eighth;
                e1 = c; e2 = d;
            }
        else
        {
            f4 before = one + memory[2];                // √(1 + G²u²) en el último punto; se guarda sin el uno, que es como empieza una voz
            for (int i = 0; i < n; ++i, k = k + half)
            {
                const f4 G = gain.at (k), B = bias.at (k), quiet = still.at (k), *const at = x + from + i;
                const f4 u = at[-2] + B, w = at[-1] + B, middle = (nine * (at[-2] + at[-1]) - at[-3] - at[0]) * sixteenth + B, gm = G * middle, gw = G * w;
                const f4 rm = sqrt (one + gm * gm), rw = sqrt (one + gw * gw);
                const f4 c = (u + middle) / (before + rm) - quiet, d = (middle + w) / (rm + rw) - quiet;
                y[i] = (e1 + three * (e2 + c) + d) * eighth;
                e1 = c; e2 = d; before = rw;
            }
            memory[2] = before - one;
        }
        memory[0] = e1; memory[1] = e2;
    };
    shape (choice.now, bent, m.bent[0]);
    if (fading && (choice.now == foldSat) != (choice.before == foldSat))
    {
        f4 leaving[most];
        shape (choice.before, leaving, m.bent[1]);
        for (int i = 0; i < n; ++i) bent[i] = leaving[i] + f4 (smooth (std::min (1.0f, choice.fade + plan.fadeStep * (float) (from + i)))) * (bent[i] - leaving[i]);
    }

    const Line trim = line (p.trim, q.trim), amount = line (p.amount, q.amount), protect = line (p.protect, q.protect), tone = line (p.tone, q.tone);
    TwoPoles lows { m.low[0], m.low[1] }, highs { m.high[0], m.high[1] };
    f4 k = begin, sum = heat;
    for (int i = 0; i < n; ++i, k = k + half)
    {
        const f4 clean = x[from + i - 2], added = highs.lowpass (lows.highpass (trim.at (k) * bent[i] - clean, protect.at (k)), tone.at (k));
        out[from + i] = output.at (k) * (clean + amount.at (k) * added);
        sum += clean * clean;
    }
    heat = sum;
    m.low[0] = lows.band; m.low[1] = lows.low;
    m.high[0] = highs.band; m.high[1] = highs.low;
}

//==============================================================================
f4 Chain::lower (const f4* x)
{
    static constexpr float c[5] = { 0.3069210845f, -0.0760295151f, 0.0243961098f, -0.0061452495f, 0.0008638699f };
    f4 sum = f4 (0.5f) * x[-9];
    for (int i = 0; i < 5; ++i) sum += f4 (c[i]) * (x[-9 + 2 * i + 1] + x[-9 - 2 * i - 1]);
    return sum;
}

/** Los tres primeros formantes de A, E, I, O y U: medias de voces de hombre, de mujer y de niño (Peterson y Barney, 1952). Los niveles, con menos distancia que en una voz,
    para que el segundo y el tercero se oigan con cualquier fuente. Talk los pone en el orden en que se mueve una boca, de cerrada a abierta y a sonriente, entre hombre y mujer. */
Chain::Vowel Chain::vowel (int model, float morph)
{
    static constexpr float man[5][3] = { { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 270, 2290, 3010 }, { 570, 840, 2410 }, { 300, 870, 2240 } },
                           woman[5][3] = { { 850, 1220, 2810 }, { 610, 2330, 2990 }, { 310, 2790, 3310 }, { 590, 920, 2710 }, { 370, 950, 2670 } },
                           child[5][3] = { { 1030, 1370, 3170 }, { 690, 2610, 3570 }, { 370, 3200, 3730 }, { 680, 1060, 3180 }, { 430, 1170, 3260 } };
    static constexpr float dB[5][3] = { { 0, -2, -10 }, { 0, -6, -9 }, { 0, -8, -10 }, { 0, -3, -13 }, { 0, -7, -16 } };
    static constexpr int mouth[5] = { 4, 3, 0, 1, 2 };
    const auto& hz = model == formantFemale ? woman : model == formantChild ? child : man;
    const float x = 4.0f * std::clamp (morph, 0.0f, 1.0f), t = x - (float) std::min (3, (int) x);
    int i = std::min (3, (int) x), next = i + 1;
    if (model == formantTalk) { i = mouth[i]; next = mouth[next]; }
    Vowel v;
    for (int f = 0; f < 3; ++f)
    {
        v.hz[f] = hz[i][f] * std::pow (hz[next][f] / hz[i][f], t);
        v.level[f] = 2.0f * std::pow (10.0f, 0.05f * (dB[i][f] + t * (dB[next][f] - dB[i][f])));
        if (model == formantTalk) v.hz[f] *= 1.08f;
    }
    return v;
}

void Chain::morphed (float morph, float (&w)[3])
{
    const float t = 2.0f * std::clamp (morph, 0.0f, 1.0f);
    w[0] = std::max (0.0f, 1.0f - t);
    w[1] = 1.0f - std::abs (t - 1.0f);
    w[2] = std::max (0.0f, t - 1.0f);
}

Chain::Curve::Curve (int m, float cutoffHz, float resonance, float mix_, float morph_, const FilterDrawing* drawing)
    : model (m), cutoff (std::max (1.0f, cutoffHz)), res (resonance), mix (mix_), morph (morph_), later (m, { cutoffHz, resonance, morph_ }, drawing)
{
    if (! isFormant (model)) return;
    const auto v = vowel (model, morph);
    for (int i = 0; i < 3; ++i) { mouth.hz[i] = v.hz[i]; mouth.level[i] = v.level[i]; }
}

float Chain::Curve::at (float hz) const
{
    const auto h = (modelInfo (model).kernel == Kernel::early ? early (hz) : later.at (hz)) * mix + (1.0f - mix);
    return 20.0f * std::log10 (std::abs (h) + 1.0e-6f);
}

/** Los de siempre, de sus fórmulas analógicas. */
std::complex<float> Chain::Curve::early (float hz) const
{
    using C = std::complex<float>;
    const C s (0.0f, hz / cutoff);
    C h;
    if (isLadder (model))
    {
        const float k = ladderFeedback (res);
        const float* taps = ladderTaps (model);
        const C p = 1.0f / (1.0f + s);
        const float full = model == ladderDirty ? 0.0f : morph;         // Fat devuelve los graves que faltan
        const C u = (1.0f + 0.5f * (1.0f + full) * k) / (1.0f + k * p * p * p * p);
        h = u * (taps[0] + p * (taps[1] + p * (taps[2] + p * (taps[3] + p * taps[4]))));
    }
    else if (isComb (model))
    {
        // Como a 192 kHz: la línea más el polo de la vuelta miden un periodo (o medio, con el signo cambiado)
        const float rate = 192000.0f, c = combTone (morph, rate), sign = model == combPlus ? 1.0f : -1.0f, f = sign * combFeedback (res);
        const float w = 2.0f * 3.14159265f * hz / rate, length = combLength (cutoff, rate, c, sign > 0 ? 0.0f : 1.0f);
        const C back = f * c / (1.0f - (1.0f - c) * std::polar (1.0f, -w)) * std::polar (1.0f, -w * std::max (3.0f, length));
        const float size = std::sqrt (1.0f - std::abs (f));
        h = size * (0.25f + 0.75f * size) / (1.0f - back);
    }
    else if (isFormant (model))
    {
        const auto& v = mouth;
        const float k = formantDamping (res), size = std::sqrt (k * formantDamping (0));
        for (int i = 0; i < 3; ++i)
        {
            const C x (0.0f, hz / std::max (1.0f, v.hz[i] * cutoff / vowelCentre));
            h += v.level[i] * size * x / (x * x + k * x + 1.0f);
        }
    }
    else
    {
        const float k = svfDamping (res);
        const auto top = [&s] (float damping) { return 1.0f / (s * s + damping * s + 1.0f); };
        const float k2 = std::max (0.04f, k * 0.5412f), level = std::sqrt (1.41421356f * k);
        float w[3];
        morphed (morph, w);
        switch (model)
        {
            case svfLow24:  h = top (1.84776f) * top (k2); break;
            case svfBand12: h = s * top (k) * level; break;
            case svfHigh12: h = s * s * top (k); break;
            case svfHigh24: h = s * s * top (1.84776f) * s * s * top (k2); break;
            case svfNotch:  h = (s * s + 1.0f) * top (k); break;
            case svfMorph:  h = (w[0] + w[1] * level * s + w[2] * s * s) * top (k); break;
            default:        h = top (k); break;
        }
    }
    return h;
}

float Chain::bend (int type, float x, float gain, float bias)
{
    const auto at = [&] (float u) { return type == foldSat ? (gain > 1.0e-3f ? std::sin (gain * u) / gain : u) : u / std::sqrt (1.0f + gain * gain * u * u); };
    return at (x + bias) - at (bias);
}
}
