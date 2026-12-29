#include "OriginOscillator.h"
#include "../Effects/FastMath.h"

#include <cstring>

namespace valley::origin2
{
namespace fast = valley::fx::fast;

namespace
{
    constexpr double whole = 4294967296.0;          // un ciclo
    constexpr float pi = 3.14159265f, golden = 0.61803399f, tableLevel = 0.3548f;       // tableLevel: el nivel eficaz de las tablas

    float clamp (float x, float a, float b)     { return x < a ? a : (x > b ? b : x); }
    float smooth (float x)                      { return x * x * (3.0f - 2.0f * x); }
    constexpr int up4 (int n)                   { return (n + 3) & ~3; }
    float towards (float x, bool up, float slew)        { return up ? std::min (1.0f, x + slew) : std::max (0.0f, x - slew); }
    uint32_t turnOf (double cycles)             { return (uint32_t) (int64_t) ((cycles - std::floor (cycles)) * (whole - 1)); }

    // ── Lo que pide cada mando
    float depthOfPM (float m, bool self)        { return self ? 0.26f * m : 2.0f * m * m; }     // en ciclos: al 100 %, un índice de 4π. Consigo mismo, de seno a sierra
    float depthOfFM (float m)                   { return 8.0f * m * m; }            // en veces la frecuencia del que se modula
    float syncRatio (float m)                   { return fast::exp2 (4.0f * m); }
    float formantRatio (float w)                { return fast::exp2 (w * (3.0f + w)); }         // de dos octavas abajo a cuatro arriba, sin esquina en el cero
    float formantWindow (float w)               { return smooth (std::min (1.0f, std::abs (w) * 12.0f)); }
    float bendSlope (float w)                   { return fast::exp2 (4.0f * w); }
    /** Un tope sin esquina: hasta top − knee no toca nada, y desde ahí llega a top doblando. Lo que se mueve deprisa y choca con un tope en seco, suena sucio. */
    float upTo (float x, float top, float knee)
    {
        const float over = x - (top - knee);
        return over <= 0 ? x : (over >= 2.0f * knee ? top : x - over * over / (4.0f * knee));
    }
    /** La pendiente de Bend y Asym, sin pasar de most ni de su inversa. */
    float bendWithin (float w, float most)
    {
        const float top = fast::log2 (most), size = upTo (4.0f * std::abs (w), top, std::min (0.35f, top));
        return fast::exp2 (w < 0 ? -size : size);
    }
    float foldDriveOf (float f)                 { return 28.0f * f * std::sqrt (f); }
    constexpr float roundness = 1.6f;           // muestras de cada polo por ciclo de profundidad
    constexpr float foldReach = 60000.0f;       // Fold dobla menos en lo muy agudo: su β por la frecuencia no pasa de aquí
    constexpr uint32_t bendCentre (int warp)    { return warp == asymWarp ? 0x40000000u : 0x80000000u; }

    /** Lo que hay que subir un seno doblado para que suene igual de fuerte: β / √(2 (1 − J₀(β))). */
    struct FoldTrim
    {
        std::array<float, 130> gain;
        FoldTrim()
        {
            for (int i = 0; i < 130; ++i)
            {
                const double b = 0.25 * i;
                double sum = 0;
                for (int k = 0; k < 256; ++k) { const double s = std::sin (0.5 * b * std::sin ((k + 0.5) * 3.14159265358979 / 512.0)); sum += s * s; }
                gain[(size_t) i] = i == 0 ? 1.0f : (float) (b * 0.5 * std::sqrt (0.5) / std::sqrt (sum / 256.0));
            }
        }
        float at (float b) const    { const float x = std::min (b * 4.0f, 128.0f); const int i = (int) x; return gain[(size_t) i] + (x - (float) i) * (gain[(size_t) i + 1] - gain[(size_t) i]); }
    };
    const FoldTrim foldTrim;

    struct Places { std::array<float, maxPartials> of; Places() { for (int h = 1; h <= maxPartials; ++h) { const float g = golden * (float) h; of[(size_t) h - 1] = (2.0f * (g - std::floor (g)) - 1.0f) * (1.0f - 1.0f / (float) h); } } };
    const Places places;
    struct Octaves { std::array<float, maxPartials + 4> of {}; Octaves() { of[0] = 0; for (int h = 1; h <= maxPartials; ++h) of[(size_t) h] = std::log2 ((float) h); } };
    const Octaves octaves;

    /** Dónde empieza cada voz del unison. Buscadas para que, sean las que sean, los primeros armónicos ni se anulen ni se amontonen al empezar la nota. */
    constexpr float firstPhases[maxUnison] = { 0.0000f, 0.1111f, 0.4337f, 0.1776f, 0.9903f, 0.4133f, 0.3263f, 0.4810f, 0.5850f, 0.4373f, 0.1687f, 0.0371f, 0.4689f, 0.6845f, 0.2485f, 0.7998f };

    /** El sitio de cada voz del unison, según cuántas sean. */
    struct Seats
    {
        /** Hacia dónde se desafina: de −1 a 1, simétrico, así que la media no se mueve. */
        float spread[maxUnison + 1][maxUnison] {};
        /** A qué lado va: por parejas opuestas, para que los dos canales pesen y suenen igual de altos. */
        float side[maxUnison + 1][maxUnison] {};
        Seats()
        {
            for (int n = 2; n <= maxUnison; ++n)
                for (int u = 0; u < n; ++u)
                {
                    const float x = 2.0f * (float) u / (float) (n - 1) - 1.0f, away = std::pow (std::abs (x), 1.15f);
                    const int other = n - 1 - u;
                    spread[n][u] = std::copysign (away, x);
                    const float sign = (std::min (u, other) & 1) == 0 ? -1.0f : 1.0f;
                    side[n][u] = u == other ? 0.0f : (u < other ? sign : -sign) * (0.35f + 0.65f * away);
                }
        }
    };
    const Seats seats;

    //==============================================================================
    /** Lee cuatro fases a la vez: entre dos ciclos y entre cuatro puntos de cada uno (reader, en OriginTables.h). */
    struct Reader
    {
        Reader (const Table& t, int level)
        {
            const int bits = Table::bits (level);
            shift = 32 - bits;
            stride = (1 << bits) + Table::guard;
            last = std::max (0, t.frames - 2);
            next = t.frames > 1 ? stride : 0;
            mask = (1u << shift) - 1u;
            scale = 1.0f / (float) (1u << shift);
            data = t.frame (level, 0) - 1;
        }
        f4 at (const uint32_t* phases, f4 place) const
        {
            float where[4];
            place.store (where);
            f4 y[4];
            for (int j = 0; j < 4; ++j)
            {
                const int f = std::min (last, (int) where[j]);
                const float* const a = data + f * stride + (phases[j] >> shift);
                const f4 now = f4::load (a), then = f4::load (a + next);
                y[j] = now + f4 (where[j] - (float) f) * (then - now);
            }
            turn4 (y[0], y[1], y[2], y[3]);
            const f4 x ((float) (phases[0] & mask) * scale, (float) (phases[1] & mask) * scale, (float) (phases[2] & mask) * scale, (float) (phases[3] & mask) * scale);
            using namespace reader;
            const f4 z = x - f4 (0.5f), sum = y[1] + y[2], rise = y[2] - y[1], outer = y[0] + y[3], slope = y[3] - y[0];
            return (((f4 (near4[3]) * rise + f4 (far4[3]) * slope) * z + f4 (near4[2]) * sum + f4 (far4[2]) * outer) * z + f4 (near4[1]) * rise + f4 (far4[1]) * slope) * z
                   + f4 (near4[0]) * sum + f4 (far4[0]) * outer;
        }
        int shift, stride, last, next;
        uint32_t mask;
        float scale;
        const float* data;
    };

    /** El caso corriente: de la tabla a la salida, con sus dos ganancias. */
    void readStraight (const Table& t, int level, const uint32_t* phases, const Ramp& position, const Ramp& left, const Ramp& right, const Ramp* swap, bool leaving, float* L, float* R, int count, int k)
    {
        const Reader read (t, level);
        for (int i = 0; i < count; i += 4)
        {
            const auto at = (float) (k + i);
            f4 y = read.at (phases + i, position.at (at));
            if (swap != nullptr) y *= leaving ? f4 (1.0f) - swap->at (at) : swap->at (at);
            (f4::load (L + i) + y * left.at (at)).store (L + i);
            (f4::load (R + i) + y * right.at (at)).store (R + i);
        }
    }

    /** Las fases de un trozo: cada muestra avanza un poco más que la anterior si la nota se mueve. */
    void run (uint32_t* phases, int count, uint32_t& phase, uint32_t& inc, int32_t turn)
    {
        for (int i = 0; i < count; ++i) { phases[i] = phase; phase += inc; inc += (uint32_t) turn; }
        for (int i = count; i < up4 (count); ++i) phases[i] = phase;
    }

    /** x → el Warp Bend o Asym: tan (πx') = S · tan (πx). Es la curva de fase de un filtro pasatodo: sin esquinas, y su pendiente no pasa de S. */
    f4 bent4 (f4 x, f4 slope)               { return anglePi (slope * sinPi (x), cosPi (x)); }

    /** El filtro con el que se redondea el salto de Sync: un seno cardinal de ocho muestras (Kaiser, bajado hasta que acaba en cero), plano hasta 36 kHz y
        53 dB por debajo desde 76, que es lo que volvería a lo audible. */
    struct Rounding
    {
        static constexpr int reach = 4, fine = 256;
        std::array<float, reach * fine + 2> of {};
        Rounding()
        {
            const auto bessel = [] (double x) { double sum = 1, term = 1; for (int k = 1; k < 24; ++k) { term *= (x / (2 * k)) * (x / (2 * k)); sum += term; } return sum; };
            double total = 0;
            for (int i = 0; i <= reach * fine; ++i)
            {
                const double t = (double) i / fine, u = t / reach, x = 3.14159265358979 * 1.125 * t, v = (i == 0 ? 1.0 : std::sin (x) / x) * (bessel (5.6 * std::sqrt (std::max (0.0, 1.0 - u * u))) - 1.0);
                of[(size_t) i] = (float) v;
                total += (i == 0 || i == reach * fine ? 1.0 : 2.0) * v / fine;
            }
            for (auto& v : of) v = (float) (v / total);
        }
        float at (float t) const    { t *= (float) fine; const int i = (int) t; return i < reach * fine ? of[(size_t) i] + (t - (float) i) * (of[(size_t) i + 1] - of[(size_t) i]) : 0.0f; }
    };
    const Rounding rounding;

    /** Los doce puntos de Gauss del lado de enfrente (de 0 a 4 muestras del salto) y su peso. */
    struct Gauss
    {
        std::array<float, 12> at, weight;
        Gauss()
        {
            constexpr double nodes[] = { 0.1252334085, 0.3678314990, 0.5873179543, 0.7699026742, 0.9041172564, 0.9815606342 },
                             weights[] = { 0.2491470458, 0.2334925365, 0.2031674267, 0.1600783285, 0.1069393260, 0.0471753364 };
            for (int i = 0; i < 12; ++i)
            {
                at[(size_t) i] = (float) (0.5 * Rounding::reach * (1.0 + (i < 6 ? -nodes[i] : nodes[i - 6])));
                weight[(size_t) i] = (float) (0.5 * Rounding::reach * weights[i % 6]);
            }
        }
    };
    const Gauss gauss;
}

//==============================================================================
void Oscillator::start (const OscPlan& plan, uint32_t phase, float random, uint32_t seed, uint32_t grainSeed)
{
    shape = plan.shape;
    adopt (plan);
    table = plan.table;
    old = nullptr;
    swap.jump (1);
    rng.seed (seed);
    on = plan.on ? 1.0f : 0.0f;
    loud = plan.heard ? 1.0f : 0.0f;
    const int voices = active = layout = voicesFor (plan);
    settled = 1;
    centre = phase;
    for (int u = 0; u < maxUnison; ++u)
    {
        auto& w = uni[(size_t) u];
        w = {};
        // Cada una empieza en su sitio, siempre el mismo. Random lo cambia en cada nota
        w.phase = w.phase2 = u == 0 ? phase : phase + turnOf (firstPhases[u] + random * rng.uni());
        w.side = seats.side[voices][u];
        w.spread = seats.spread[voices][u];
        w.size.jump (u < voices ? 1.0f / std::sqrt ((float) voices) : 0.0f);
    }
    rng.seed (grainSeed);
}

void Oscillator::adopt (const OscPlan& plan)
{
    shape = plan.shape;
    integral = lastTurn = swing = swingNow = deepest = deepNow = 0;
    calm[0] = calm[1] = calm[2] = 0;
    knowsTurn = false;
    bendGain = bendWanted = 1;
    bendTable = nullptr;
    bendSlow = 0;
    bendKey.fill (-1.0e9f);
    for (auto& w : uni) w.last[0] = w.last[1] = 0;
    for (auto& g : grains) g.on = false;
    wait = scan = 0;
    partialKey.fill (-1.0e9f);
    drawnKey.fill (-1.0e9f);
    partialsNow = partialsBefore = 0;
    partialsMove = false;
}

//==============================================================================
void Oscillator::aim (const OscPlan& plan, const OscAim& a, float perStep, float slew, bool jump)
{
    const auto go = [jump, perStep] (auto& r, float to) { if (jump) r.jump (to); else r.aim (to, perStep); };
    now = a;
    travel = { 0.0f, perStep, 1.0f };

    // Otro motor, otra modulación u otro Warp: se apaga en 8 ms, se cambia y vuelve
    const bool same = shape == plan.shape;
    const bool fresh = ! same && (jump || on <= 0);
    if (fresh) adopt (plan);
    if (! jump)
    {
        on = towards (on, plan.on && shape == plan.shape, same ? slew : 1.25f * slew);
        loud = towards (loud, plan.heard, slew);
    }
    const auto snap = [&] (auto& r, float to) { if (jump || fresh) r.jump (to); else r.aim (to, perStep); };       // lo que pertenece al motor nuevo entra ya puesto
    closed = jump || fresh ? (plan.circular ? 1.0f : 0.0f) : towards (closed, plan.circular, slew);
    const float round = smooth (closed);
    snap (closing, round);
    const bool bending = shape.engine != granular && (shape.warp == bendWarp || shape.warp == asymWarp);
    if (shape.engine == harmonic) drawPartials (a);
    if (bending)
    {
        // Con el Fold no hace falta: él ya iguala lo que recibe
        {
            const float most = std::max (1.0f, 13000.0f / std::max (1.0f, (float) (a.inc / whole) * a.highRate));
            const std::array<float, 3> key { bendWithin (a.warp, most), shape.engine == harmonic ? (float) drawings : a.place, std::min (1.0f, 2.0f * foldDriveOf (a.fold)) };
            if (key != bendKey || (shape.engine == wavetable && bendTable != plan.table))
            {
                if (bendTable != nullptr && bendTable != plan.table) bendSlow = 40;
                bendKey = key;
                bendTable = plan.table;
                bendWanted = bendTrim (plan, a, key[0]);
                bendWanted += key[2] * (1.0f - bendWanted);
            }
        }
        bendGain = jump || fresh || bendSlow <= 0 ? bendWanted : bendGain + 0.12f * (bendWanted - bendGain);
        bendSlow = std::max (0, bendSlow - 1);
    }
    const float gain = smooth (on) * bendGain, heard = gain * smooth (loud);
    go (left, heard * a.left);
    go (right, heard * a.right);
    go (given, gain);

    // ── Unison. Al cambiar cuántas son, las que sobran se apagan, las nuevas entran ya colocadas y las demás van a su sitio, en 16 ms
    if (settled >= 1) active = layout;
    if (const int voices = voicesFor (plan); voices != layout)
    {
        for (int u = 0; u < maxUnison; ++u)
        {
            auto& w = uni[(size_t) u];
            const bool sounds = u < active && w.size.target > 0;
            w.fromSize = sounds ? w.size.target : 0.0f;
            w.fromSide = sounds ? w.side : seats.side[voices][u];
            w.fromSpread = sounds ? w.spread : seats.spread[voices][u];
        }
        active = std::max (active, voices);
        layout = voices;
        settled = 0;
    }
    settled = jump ? 1.0f : std::min (1.0f, settled + 0.6f * slew);
    const float along = smooth (settled), equal = 1.0f / std::sqrt ((float) layout);
    uint32_t fastest = 0;
    for (int u = 0; u < active; ++u)
    {
        auto& w = uni[(size_t) u];
        const bool in = u < layout, entering = settled < 1 && w.fromSize <= 0 && w.size.target <= 0;
        const float size = in ? equal : 0.0f;
        if (settled < 1)
        {
            if (in) { w.side = w.fromSide + (seats.side[layout][u] - w.fromSide) * along; w.spread = w.fromSpread + (seats.spread[layout][u] - w.fromSpread) * along; }
            go (w.size, w.fromSize + (size - w.fromSize) * along);
        }
        else
        {
            if (in) { w.side = seats.side[layout][u]; w.spread = seats.spread[layout][u]; }
            go (w.size, size);
        }
        const float x = w.spread * a.detune, side = w.side * a.width;
        w.tuned = x == 0 ? 1.0f : fast::exp2 (x / 1200.0f);
        const double inc = a.inc * w.tuned;
        w.inc = w.nextInc;
        w.nextInc = (uint32_t) std::min (0.45 * whole, inc);
        if (jump || entering) w.inc = w.nextInc;
        w.turn = (int32_t) (((int64_t) w.nextInc - (int64_t) w.inc) / std::lround (1.0f / perStep));
        go (w.left, a.left * heard * w.size.target * (side == 0 ? 1.0f : std::sqrt (1.0f - side)));
        go (w.right, a.right * heard * w.size.target * (side == 0 ? 1.0f : std::sqrt (1.0f + side)));
        fastest = std::max (fastest, std::max (w.inc, w.nextInc));
    }
    centreInc = jump ? (uint32_t) std::min (0.45 * whole, a.inc) : centreNext;
    centreNext = (uint32_t) std::min (0.45 * whole, a.inc);
    centreTurn = (int32_t) (((int64_t) centreNext - (int64_t) centreInc) / std::lround (1.0f / perStep));

    // ── La tabla. Una nueva: la vieja se va en 10 ms
    shown = a.place;
    if (table != plan.table && old == nullptr)
    {
        old = table;
        table = plan.table;
        oldPosition = position;
        swap.jump (old != nullptr ? 0.0f : 1.0f);
        if (table != nullptr) position.jump (a.place * (float) (table->frames - 1));
    }
    if (old != nullptr)
    {
        if (swap.target >= 1) old = nullptr;
        else { go (oldPosition, a.place * (float) (old->frames - 1)); go (swap, std::min (1.0f, swap.target + slew)); }
    }
    if (table != nullptr) go (position, a.place * (float) (table->frames - 1));

    // ── Lo que le hacen los demás. Se va apuntando lo deprisa que llega a ir la fase en su peor momento, en ciclos por muestra: turn, por la
    // nota, Sync y Warp; extra, por la modulación. Con eso se elige cuántos armónicos caben y hasta dónde se deja llegar a cada cosa
    const double own = (double) fastest / whole;
    double turn = own, extra = 0;
    const auto speed = [&] { return (float) ((turn + extra) * a.highRate); };
    const float room_ = std::min (1.0f, a.highRate / 96000.0f);         // a 44,1 kHz cabe algo menos que a 48; a 96 suena igual que a 48
    bent = false;
    ratioed = shape.modType == syncMod || shape.warp == formantWarp;
    leak = std::exp (-2.0f * pi * 5.0f / a.highRate);
    if (ratioed)
    {
        float r = shape.modType == syncMod ? syncRatio (a.mod) * (a.leader > 0 ? (float) (a.inc / a.leader) : 1.0f) : 1.0f;
        if (shape.warp == formantWarp) r *= formantRatio (a.warp);
        // El enganchado no pasa de 15 kHz: más arriba no se oiría nada
        const float leading = (float) ((a.leader > 0 ? a.leader : a.inc) / whole) * a.highRate;
        const float top = clamp (15000.0f / std::max (1.0f, leading), 1.0f, 200.0f);
        r = std::max (0.02f, upTo (r, top, std::min (0.15f * top, top - 1.0f)));
        snap (ratio, r);
        snap (window, shape.warp == formantWarp ? formantWindow (a.warp) : 0.0f);
        turn = (a.leader > 0 ? a.leader / whole : own) * std::max (ratio.start, ratio.target) + std::abs (ratio.target - ratio.start) * perStep;      // al moverse, el final del ciclo va más deprisa
        bent = true;
    }
    const auto slope = [&] { const float most = std::max (1.0f, 13000.0f / std::max (1.0f, speed())); return bending ? bendWithin (a.warp, most) : 1.0f; };      // la fase doblada no pasa de 13 kHz
    // Lo que se dobla cuenta por su armónico que más pesa, y la ventana de Formant lo hace más alto
    // El redondeo de los saltos de Sync es plano hasta 36 kHz: ahí hay que quedarse más abajo
    const float swell = shape.warp == formantWarp ? 1.633f : 1.0f, tighter = shape.modType == syncMod ? 1.4f : shape.modType == freqMod ? 1.25f : 1.0f, heavy = shape.engine == harmonic && a.fold > 0 ? brightness (a, (float) (turn * a.highRate)) : 1.0f;
    const auto creases = [&] { const float top = foldReach / std::max (1.0f, speed() * swell * heavy * tighter); return upTo (foldDriveOf (a.fold), top, 0.15f * top); };
    if (shape.modType == phaseMod || shape.modType == freqMod)
    {
        const float d = shape.modType == phaseMod ? depthOfPM (a.mod, false) + round * (depthOfPM (a.mod, true) - depthOfPM (a.mod, false)) : depthOfFM (a.mod) * (float) (a.inc / whole);
        snap (depth, d);
        // Una sierra que modula salta en una muestra lo que un seno en medio ciclo. Se redondea (tres polos iguales) justo lo que hace falta
        // para que el salto no pase de la mitad de la frecuencia de cálculo: con poca profundidad no se nota, y en agudos baja el índice.
        // Si detrás hay un Warp o un Fold, que lo hacen aún más empinado, hace falta más
        const float s = slope(), after = d * std::max (s, 1.0f / s) * (1.0f + 0.3f * (1.0f - round) * creases());
        // FM ya va integrada: el salto solo deja una esquina, y basta con mucho menos
        const float slow = shape.modType == phaseMod ? (ratioed ? 1.25f : 1.0f) * roundness * after + 0.8f * std::min (1.0f, 12.0f * after) + 1.2f * round : 4.0f * d;
        snap (calmer, slow > 0.05f ? 1.0f - std::exp (-1.0f / slow) : 1.0f);
        // Lo más deprisa que la modulación mueve la fase: con eso se elige el brillo. Hay dos topes y vale el más bajo: lo medido por unidad de profundidad,
        // que sigue al mando al momento, y lo medido en total. Al empezar, lo que movería un seno, ya redondeado
        const float deep = std::max (depth.start, depth.target);
        const int patience = (int) (0.14f * a.highRate * perStep);
        if (jump || fresh)
        {
            const float turns = 2.0f * pi * a.modSpeed, left_ = 1.0f / (1.0f + turns * turns * slow * slow);
            perDepth.start (1.15f * (shape.modType == phaseMod ? turns : 1.0f) * left_ * std::sqrt (left_));
            inAll.start (perDepth.top * deep);
            deepest = deep;
        }
        else
        {
            if (deepNow > 1.0e-5f) perDepth.see (swingNow / deepNow, patience, plan.circular);
            if (inAll.see (swingNow, patience, plan.circular)) deepest = deepNow;
            else if (inAll.goal < inAll.top)                   deepest = std::min (deepest, deepNow);
        }
        deepNow = deep;
        swingNow = 0;
        // El total vale para la profundidad a la que se midió: más arriba, en proporción; y si entonces no había ninguna, no vale
        const float byDepth = perDepth.top * deep, total = deepest > 1.0e-4f ? inAll.top * std::max (1.0f, deep / deepest) : byDepth;
        extra = swing = 1.04f * (plan.circular ? inAll.top : std::min (byDepth, total));       // en un círculo, que el brillo se mueva lo menos posible
        bent = true;
    }
    else if (shape.modType == ampMod)   { snap (depth, a.mod); snap (trim, 1.0f / std::sqrt (1.0f + 0.5f * a.mod * a.mod)); bent = true; }
    // Consigo mismo (o en círculo), un Ring al 100 % se queda en nada: no tiene de dónde empezar. Se le deja un hilo de la onda
    else if (shape.modType == ringMod)  { snap (depth, plan.circular ? std::min (a.mod, 0.95f) : a.mod); snap (trim, 1.0f / std::sqrt ((1 - a.mod) * (1 - a.mod) + a.mod * a.mod)); bent = true; }
    if (bending)
    {
        const float s = slope(), before = jump || fresh ? s : bend.target;
        snap (bend, s);
        const float steep = std::max (std::max (s, 1.0f / s), std::max (before, 1.0f / std::max (before, 0.01f)));
        turn *= steep;
        extra *= steep;
        bent = true;
    }
    const float drive = creases();
    go (foldDrive, drive);
    go (foldGain, foldTrim.at (drive));
    go (foldMix, smooth (std::min (1.0f, 2.0f * drive)));
    if (! foldDrive.isZero())
    {
        const double steeper = 1.0 + 0.3 * swell * std::max (foldDrive.start, drive);
        turn *= steeper;
        extra *= steeper;
        bent = true;
    }
    // El producto de dos señales llega al doble de alto
    if (shape.modType == ampMod || shape.modType == ringMod) { turn *= 2; extra *= 2; }
    go (spacing, 1.0f + a.stretch);

    level = Table::levelFor ((float) (own * a.highRate));
    if (bent && shape.engine == wavetable)
    {
        // Dos versiones vecinas: la primera no pasa de 48 kHz y la segunda llega siempre a 24. En Sync, 36 y 18: el redondeo del salto es plano hasta ahí
        const float place = clamp (fast::log2 (speed() * (1024.0f / 24000.0f) / room_ + 1.0e-9f) + (shape.modType == syncMod ? 0.4f : 0.0f), 0.0f, (float) (Table::numLevels - 1));
        const float before = jump || fresh || ! wasBent ? place : (float) detail + detailMix.target;
        detail = std::min (Table::numLevels - 2, (int) std::min (before, place));
        detailMix.jump (std::min (1.0f, before - (float) detail));
        go (detailMix, std::min (1.0f, place - (float) detail));
    }
    wasBent = bent;
    if (shape.engine == harmonic) aimPartials (a, speed() * tighter / room_, jump || fresh);
}

Leader Oscillator::lead (uint32_t* phases, int count)
{
    const Leader l { phases, centreInc, centreTurn };
    run (phases, count, centre, centreInc, centreTurn);
    return l;
}

//==============================================================================
void Oscillator::shapePartials (float* amplitude, int count, float place, float tilt_, float odd, float focus_)
{
    const f4 slope (tilt_ / fast::dbPerLog2), narrow (5.0f * focus_ * focus_), middle (place * 6.0f);             // el pico va del parcial 1 al 64
    alignas (16) float height[maxPartials];                                 // en octavas de amplitud
    f4 top (-1.0e9f);
    for (int h = 0; h < count; h += 4)
    {
        const f4 o = f4::load (octaves.of.data() + h + 1), away = o - middle, x = slope * o - narrow * away * away;
        x.store (height + h);
        top = max (top, x);
    }
    float tops[4];
    top.store (tops);
    const f4 highest (std::max ({ tops[0], tops[1], tops[2], tops[3] })), odds (1.0f + std::min (0.0f, odd)), evens (1.0f - std::max (0.0f, odd));
    const f4 parity = odds * f4 (1.0f, 0.0f, 1.0f, 0.0f) + evens * f4 (0.0f, 1.0f, 0.0f, 1.0f);
    const float first = height[0];
    for (int h = 0; h < count; h += 4)
    {
        float x[4];
        (exp2 (max (f4 (-50.0f), f4::load (height + h) - highest)) * parity).store (x);
        for (int i = 0; i < 4 && h + i < count; ++i) amplitude[h + i] = x[i];
    }
    if (count > 0 && odd < 0) { float x[4]; exp2 (max (f4 (-50.0f), f4 (first) - highest)).store (x); amplitude[0] = x[0]; }      // el primero se queda siempre: es la nota
}

float Oscillator::bendTrim (const OscPlan& plan, const OscAim& a, float slope)
{
    const int centre = shape.warp == bendWarp ? 1 : 0;
    const f4 r ((1.0f - slope) / (1.0f + slope));
    f4 sum (0.0f), plain;
    float along = 0, peak = 1;
    if (shape.engine == wavetable)
    {
        if (plan.table == nullptr) return 1;
        const auto& t = *plan.table;
        const float place = a.place * (float) (t.frames - 1);
        const int i = (int) clamp (place, 0.0f, (float) std::max (0, t.frames - 2));
        along = place - (float) i;
        const float* const terms = t.bendPower (i, centre);
        for (int n = BendPower::terms; --n >= 0;) sum = sum * r + f4::load (terms + 4 * n);
        plain = f4::load (terms);
        peak = t.peaks[(size_t) i] + along * (t.peaks[(size_t) std::min (i + 1, t.frames - 1)] - t.peaks[(size_t) i]);
    }
    else
    {
        // Harmonic: lo mismo con sus 32 primeros parciales, que solo se vuelve a medir si han cambiado
        if (drawnPower[0] < 0 || drawnFor != drawings * 2 + centre)
        {
            constexpr int some = 32, points = 64;
            const int count = std::min (some, (int) std::ceil (a.partials));
            float cosines[some] {}, sines[some] {};
            for (int h = 1; h <= count; ++h)
            {
                // Senos, vistos desde medio ciclo o desde un cuarto
                const float x = drawn[(size_t) h - 1];
                if (centre == 1 || h % 2 == 0) sines[h - 1] = (centre == 1 ? h % 2 == 0 : h % 4 == 0) ? x : -x;
                else                           cosines[h - 1] = h % 4 == 1 ? x : -x;
            }
            BendPower::measure (cosines, sines, count, drawnPower.data(), drawnPower.data() + BendPower::terms);
            f4 top (0.0f);
            for (int i = 0; i < points; i += 4)
            {
                const f4 x (((float) i + 0.5f) / points, ((float) i + 1.5f) / points, ((float) i + 2.5f) / points, ((float) i + 3.5f) / points), p = sinPi (x - f4 (0.5f)), q = cosPi (x - f4 (0.5f)), s1 = f4 (-2.0f) * p * q, c1 = p * p - q * q;
                f4 c = c1, s2 = s1, y (0.0f);
                for (int h = 0; h < count; ++h) { y += s2 * f4 (drawn[(size_t) h]); const f4 n = c * c1 - s2 * s1; s2 = c * s1 + s2 * c1; c = n; }
                top = max (top, abs (y));
            }
            float tops[4];
            top.store (tops);
            drawnPeak = std::max ({ tops[0], tops[1], tops[2], tops[3] });
            drawnFor = drawings * 2 + centre;
        }
        for (int n = BendPower::terms; --n >= 0;) sum = sum * r + f4 (drawnPower[(size_t) n], drawnPower[(size_t) (BendPower::terms + n)], 0.0f, 0.0f);
        plain = f4 (drawnPower[0], 0.0f, 0.0f, 0.0f);
        peak = drawnPeak * tableLevel / std::sqrt (std::max (1.0e-12f, drawnPower[0]));       // los parciales van a la escala de las tablas
    }
    float bent_[4], flat[4];
    sum.store (bent_);
    plain.store (flat);
    const float square = bent_[0] + along * (bent_[2] - bent_[0]), mean = bent_[1] + along * (bent_[3] - bent_[1]), before = flat[0] + along * (flat[2] - flat[0]);
    return clamp (std::min (std::sqrt (std::max (1.0e-12f, before) / std::max (1.0e-12f, square - mean * mean)), 0.95f / std::max (1.0e-6f, peak)), 0.5f, 2.5f);
}

void Oscillator::drawPartials (const OscAim& a)
{
    const std::array<float, 5> key { a.place, a.tilt, a.odd, a.focus, a.partials };
    if (key == drawnKey) return;
    drawnKey = key;
    drawings = (drawings + 1) & 0xffff;
    const int count = std::min (maxPartials, (int) std::ceil (a.partials));
    shapePartials (drawn.data(), count, a.place, a.tilt, a.odd, a.focus);
    drawn[(size_t) count - 1] *= smooth (a.partials - (float) (count - 1));          // el último entra sin esquinas
    partialKey.fill (-1.0e9f);
}

/** El número del parcial que más pesa en lo empinada que es la onda: 1 en un seno. */
float Oscillator::brightness (const OscAim& a, float hz) const
{
    float power = 1.0e-20f, slope = 1.0e-20f;
    const int count = std::min (maxPartials, (int) std::ceil (a.partials));
    for (int h = 1; h <= count; ++h)
    {
        const float times = 1.0f + (float) (h - 1) * (1.0f + a.stretch), x = drawn[(size_t) h - 1];
        if (h > 1 && hz * times > 20000.0f) break;
        power += x * x;
        slope += x * x * times * times;
    }
    return std::sqrt (slope / power);
}

/** fastest: lo más alto que llega el primer parcial, en Hz, con todo lo que le dobla la fase. */
void Oscillator::aimPartials (const OscAim& a, float fastest, bool jump)
{
    // Solo se calcula si algo ha cambiado
    const float hz = (float) ((ratioed && a.leader > 0 ? a.leader : a.inc) / whole) * a.highRate * (ratioed ? std::max (ratio.start, ratio.target) : 1.0f), gap = 1.0f + a.stretch;
    const float top = std::max (hz, bent ? 0.6f * fastest : 0.0f) * (1.0f + (a.partials - 1.0f) * gap);
    const std::array<float, 9> key { a.place, a.tilt, a.odd, a.focus, gap, a.width, a.partials, top > 14000.0f ? hz : 0.0f, top > 14000.0f && bent ? fastest : 0.0f };
    bool changed = jump;
    for (size_t i = 0; i < key.size(); ++i) changed = changed || std::abs (key[i] - partialKey[i]) > 1.0e-4f * (1.0f + std::abs (key[i]));
    if (! changed)
    {
        if (partialsMove) { fromL = toL; fromR = toR; partialsBefore = partialsNow; partialsMove = false; }
        return;
    }
    partialKey = key;
    fromL = toL;
    fromR = toR;
    partialsBefore = partialsNow;

    auto amplitude = drawn;
    const int count = std::min (maxPartials, (int) std::ceil (a.partials));
    float power = 0;
    int used = 0;
    for (int h = 1; h <= count; ++h)
    {
        const float times = 1.0f + (float) (h - 1) * gap, f = hz * times;
        // Lo que no se oye no se calcula, y lo que la modulación llevaría demasiado alto se va antes (menos el primero, que es la nota)
        const float fade = clamp ((22000.0f - f) / 3000.0f, 0.0f, 1.0f) * (bent && h > 1 ? clamp ((34000.0f - fastest * times) / 12000.0f, 0.0f, 1.0f) : 1.0f);
        auto& x = amplitude[(size_t) h - 1];
        x *= fade;
        power += x * x;
        if (x > 0) used = h;
    }
    partialsNow = used;
    wide = a.width > 0.001f;
    float size = power > 1.0e-32f ? tableLevel * 1.41421356f / std::sqrt (power) : 0.0f;
    if (used > 0)
    {
        // Como en las tablas, los ciclos muy picudos salen algo más flojos. El pico de una suma de senos en fase está cerca del cero
        const f4 turn = f4 (0.27f, 0.42f, 0.62f, 1.0f) * f4 (1.0f / (float) used), a = sinPi (turn), b = cosPi (turn), s = (a + a) * b, c = b * b - a * a;
        f4 x = c, y = s, sum (0.0f);
        for (int h = 0; h < used; ++h) { sum += f4 (amplitude[(size_t) h]) * y; const f4 nx = x * c - y * s; y = x * s + y * c; x = nx; }
        float peaks[4];
        abs (sum).store (peaks);
        size = std::min (size, 0.95f / std::max ({ 1.0e-20f, peaks[0], peaks[1], peaks[2], peaks[3] }));
    }
    for (int h = used; h < up4 (used); ++h) amplitude[(size_t) h] = 0;
    for (int h = 0; h < maxPartials; h += 4)
    {
        if (h >= used) { f4 (0.0f).store (toL.data() + h); f4 (0.0f).store (toR.data() + h); continue; }
        // Los graves, al centro; los demás se reparten sin orden, siempre igual
        const f4 side = f4 (wide ? a.width : 0.0f) * f4::load (places.of.data() + h), x = f4 (size) * f4::load (amplitude.data() + h);
        (x * sqrt (f4 (1.0f) - side)).store (toL.data() + h);
        (x * sqrt (f4 (1.0f) + side)).store (toR.data() + h);
    }
    if (jump) { fromL = toL; fromR = toR; partialsBefore = partialsNow; }
    partialsMove = ! jump;
}

//==============================================================================
void Oscillator::readCycle (const uint32_t* phases, float* y, int count, int k) const
{
    const auto one = [&] (const Table& t, const Ramp& from, float* to)
    {
        if (! bent)
        {
            const Reader read (t, level);
            for (int i = 0; i < count; i += 4) read.at (phases + i, from.at ((float) (k + i))).store (to + i);
            return;
        }
        const Reader first (t, detail), second (t, detail + 1);
        for (int i = 0; i < count; i += 4)
        {
            const f4 place = from.at ((float) (k + i)), a = first.at (phases + i, place), b = second.at (phases + i, place);
            (a + detailMix.at ((float) (k + i)) * (b - a)).store (to + i);
        }
    };
    if (table != nullptr) one (*table, position, y); else std::fill (y, y + up4 (count), 0.0f);
    if (old != nullptr)
    {
        alignas (16) float before[room];
        one (*old, oldPosition, before);
        for (int i = 0; i < count; i += 4) { const f4 a = f4::load (before + i); (a + swap.at ((float) (k + i)) * (f4::load (y + i) - a)).store (y + i); }
    }
}

/** Suma de senos sin llamar a ninguno: el parcial siguiente es el anterior girado lo que separa a dos. De ocho en ocho muestras.
    k por debajo de −1000: todas del mismo momento del trozo, el −1000 − k. */
void Oscillator::readPartials (const uint32_t* phases, const uint32_t* gap, float* l, float* r, int count, int k) const
{
    const int num = std::max (partialsNow, partialsMove ? partialsBefore : 0);
    const bool mono = ! wide && ! partialsMove;
    for (int i = 0; i < count; i += 8)
    {
        const bool both = i + 4 < count;
        const auto spin = [] (const uint32_t* p, f4& c, f4& s)
        {
            const f4 x = cyclesFrom (p, 0), a = sinPi (x), b = cosPi (x);
            s = (a + a) * b;
            c = b * b - a * a;
        };
        f4 c0, s0, gc0, gs0, c1 (0.0f), s1 (0.0f), gc1 (0.0f), gs1 (0.0f);
        spin (phases + i, c0, s0);
        spin (gap + i, gc0, gs0);
        if (both) { spin (phases + i + 4, c1, s1); spin (gap + i + 4, gc1, gs1); }
        f4 l0 (0.0f), l1 (0.0f), r0 (0.0f), r1 (0.0f);
        if (! partialsMove)
        {
            for (int h = 0; h < num; ++h)
            {
                const f4 al (toL[(size_t) h]);
                l0 += s0 * al; l1 += s1 * al;
                if (wide) { const f4 ar (toR[(size_t) h]); r0 += s0 * ar; r1 += s1 * ar; }
                const f4 n0 = c0 * gc0 - s0 * gs0, n1 = c1 * gc1 - s1 * gs1;
                s0 = c0 * gs0 + s0 * gc0; s1 = c1 * gs1 + s1 * gc1;
                c0 = n0; c1 = n1;
            }
        }
        else
        {
            // Las ganancias van de unas a otras a lo largo del trozo
            const f4 w0 = k < 0 ? f4 (travel.one ((float) (-1000 - k))) : travel.at ((float) (k + i)), w1 = k < 0 ? w0 : travel.at ((float) (k + i + 4));
            for (int h = 0; h < num; ++h)
            {
                const f4 a (fromL[(size_t) h]), d (toL[(size_t) h] - fromL[(size_t) h]);
                l0 += s0 * (a + w0 * d); l1 += s1 * (a + w1 * d);
                const f4 e (fromR[(size_t) h]), q (toR[(size_t) h] - fromR[(size_t) h]);
                r0 += s0 * (e + w0 * q); r1 += s1 * (e + w1 * q);
                const f4 n0 = c0 * gc0 - s0 * gs0, n1 = c1 * gc1 - s1 * gs1;
                s0 = c0 * gs0 + s0 * gc0; s1 = c1 * gs1 + s1 * gc1;
                c0 = n0; c1 = n1;
            }
        }
        l0.store (l + i); (mono ? l0 : r0).store (r + i);
        if (both) { l1.store (l + i + 4); (mono ? l1 : r1).store (r + i + 4); }
    }
}

//==============================================================================
void Oscillator::startGrain (const OscPlan& plan, int offset)
{
    auto* texture = plan.shape.texture;
    if (texture == nullptr) return;
    const auto& sound = *texture->sound;
    const float where = now.spray * rng.bi(), tuned = now.pitch * rng.bi(), side = now.width * rng.bi();          // siempre tres: el azar no depende de los mandos
    Grain* free = nullptr;
    for (auto& g : grains) if (! g.on) { free = &g; break; }
    if (free == nullptr) return;

    const double speed = now.inc / whole * now.highRate / texture->rootHz * fast::exp2 (tuned / 12.0f);
    const double span = now.size * speed * sound.sampleRate, room_ = std::max (0.0, sound.length - span);
    double from = now.place * room_ + ((plan.freeze ? 0.0 : scan + offset / now.highRate) + where) * sound.sampleRate;
    if (room_ > 1) from -= room_ * std::floor (from / room_); else from = 0;            // al pasarse del final, sigue por el principio

    auto& g = *free;
    g.on = true;
    g.place = (float) (from / sound.length);
    g.step = speed * sound.sampleRate / now.highRate;
    g.at = from;
    for (g.level = 0; g.step > 1.0 && g.level < granite::Sound::numLevels - 1; ++g.level) { g.step *= 0.5; g.at *= 0.5; }
    g.length = std::max (8, (int) (now.size * now.highRate));
    g.age = -offset;
    const float part = 0.04f + 0.46f * now.shape;
    g.fade = 1.0f / std::max (std::min (0.5f * (float) g.length, 0.001f * now.highRate), part * (float) g.length);
    // Los que se pisan no suben el volumen: suman potencia, no amplitud
    const float often = std::min (now.density, 0.9f * (float) maxGrains / now.size), overlap = often * now.size * (1.0f - 1.2572f * part);
    const float size = texture->gain / std::sqrt (std::max (1.0f, overlap));
    g.left = size * std::sqrt (1.0f - side);
    g.right = size * std::sqrt (1.0f + side);
}

void Oscillator::renderGrains (const OscPlan& plan, const float* cycles, float* l, float* r, int count)
{
    std::fill (l, l + up4 (count), 0.0f);
    std::fill (r, r + up4 (count), 0.0f);
    auto* texture = shape.texture;
    if (texture == nullptr) return;

    const float often = std::min (now.density, 0.9f * (float) maxGrains / now.size);
    for (; wait < count; wait += std::max (1.0, (double) (now.highRate / often * (1.0f + 0.95f * now.jitter * rng.bi())))) if (shape == plan.shape) startGrain (plan, (int) wait);
    wait -= count;
    scan += count / (double) now.highRate;

    const auto& sound = *texture->sound;
    for (auto& g : grains)
    {
        if (! g.on) continue;
        const auto& at = sound.levels[(size_t) g.level];
        const float* const data[2] = { at.data[0].data() + granite::Sound::pad, sound.stereo ? at.data[1].data() + granite::Sound::pad : nullptr };
        // Un ciclo de la nota, en muestras de la original: con eso PM y FM también mueven los granos
        const double cycle = cycles != nullptr ? sound.sampleRate / (texture->rootHz * (double) (1 << g.level)) : 0.0;
        for (int i = 0; i < count; i += 4)
        {
            const f4 age ((float) (g.age + i), (float) (g.age + i + 1), (float) (g.age + i + 2), (float) (g.age + i + 3));
            const f4 t = max (f4 (0.0f), min (f4 (1.0f), min (age, f4 ((float) g.length) - age) * f4 (g.fade))), shape_ = t * t * (f4 (3.0f) - f4 (2.0f) * t);
            float part[4];
            int index[4];
            for (int j = 0; j < 4; ++j)
            {
                const double p = g.at + (g.age + i + j) * g.step + (cycles != nullptr && i + j < count ? cycles[i + j] * cycle : 0.0), low = std::floor (p);
                index[j] = (int) std::clamp (low, -2.0, (double) at.length + 1.0);
                part[j] = (float) (p - low);
            }
            const f4 f = f4::load (part);
            const auto read = [&] (const float* x)
            {
                f4 a = f4::load (x + index[0] - 1), b = f4::load (x + index[1] - 1), c = f4::load (x + index[2] - 1), d = f4::load (x + index[3] - 1);
                turn4 (a, b, c, d);
                return (b + f4 (0.5f) * f * (c - a + f * (f4 (2.0f) * a - f4 (5.0f) * b + f4 (4.0f) * c - d + f * (f4 (3.0f) * (b - c) + d - a)))) * shape_;
            };
            const f4 x = read (data[0]), y = data[1] != nullptr ? read (data[1]) : x;
            (f4::load (l + i) + x * f4 (g.left)).store (l + i);
            (f4::load (r + i) + y * f4 (g.right)).store (r + i);
        }
        g.age += count;
        if (g.age >= g.length) g.on = false;
    }
}

bool Oscillator::getGrain (int i, float& place, float& size) const
{
    if (i >= maxGrains) return false;
    const auto& g = grains[(size_t) i];
    const float t = g.on ? clamp (std::min ((float) g.age, (float) (g.length - g.age)) * g.fade, 0.0f, 1.0f) : 0.0f;
    place = g.place + (g.on && shape.texture != nullptr ? (float) (g.age * g.step * (1 << g.level) / shape.texture->sound->length) : 0.0f);
    size = smooth (t);
    return true;
}

//==============================================================================
namespace
{
    /** sen (2πx), para cualquier x. */
    f4 sineOf (f4 turns)                    { const f4 t = turns - nearest (turns), s = sinPi (t); return (s + s) * cosPi (t); }
    /** Fold: sen (βx) entre β, con la media exacta entre dos muestras seguidas: sen (ū) · sen (Δ/2) / (Δ/2). before y now: βx en cada una. */
    f4 fold (f4 x, f4 before, f4 now, f4 drive, f4 gain, f4 mix)
    {
        const f4 d = f4 (0.5f) * (now - before), m = f4 (0.25f / pi) * (before + now);
        const f4 size = abs (d), flat = f4 (1.0f) - d * d * f4 (1.0f / 6.0f), ripple = sineOf (d * f4 (0.5f / pi)) / max (size, f4 (0.05f));
        const f4 y = sineOf (m) * pick (size, f4 (0.1f), flat, signed_ (abs (ripple), ripple * d)) * gain / max (f4 (1.0e-3f), drive);
        return x + mix * (y - x);
    }
    f4 formantGain (f4 s, f4 window)        { return f4 (1.0f) + window * (s * s * f4 (1.633f) - f4 (1.0f)); }
}

/** Una de las dos ondas de un salto de Sync, en los momentos que se pidan (de cuatro en cuatro), tal como sale de la ventana de Formant.
    from: su fase en el salto, en ciclos. away: muestras desde él. step y masterStep: ciclos por muestra, los suyos y los del que manda. */
void Oscillator::edgeWave (double from, const float* away, int count, float step, float masterStep, float k, float (*y)[room]) const
{
    alignas (16) uint32_t phases[16], gap[16];
    const bool additive = shape.engine == harmonic, bending = shape.warp == bendWarp || shape.warp == asymWarp;
    const float q = spacing.one (k);
    const uint32_t first = turnOf (from), gapFirst = turnOf (from * q), middle = bendCentre (shape.warp);
    for (int i = 0; i < count; i += 4)
    {
        const f4 x = f4::load (away + i) * f4 (step);
        setCycles (phases + i, first, x);
        if (additive) setCycles (gap + i, gapFirst, x * f4 (q));
        if (! bending) continue;
        const f4 c = cyclesFrom (phases + i, middle), z = bent4 (c, f4 (bend.one (k)));
        setCycles (phases + i, middle, z);
        if (additive) addCycles (gap + i, (z - c) * f4 (q));
    }

    if (additive) readPartials (phases, gap, y[0], y[1], count, -1000 - (int) k);
    else
    {
        const auto one = [&] (const Table& t, const Ramp& where, int i)
        {
            const f4 place (where.one (k)), a = Reader (t, detail).at (phases + i, place), b = Reader (t, detail + 1).at (phases + i, place);
            return a + f4 (detailMix.one (k)) * (b - a);
        };
        for (int i = 0; i < count; i += 4)
        {
            f4 x = table != nullptr ? one (*table, position, i) : f4 (0.0f);
            if (old != nullptr) { const f4 a = one (*old, oldPosition, i); x = a + f4 (swap.one (k)) * (x - a); }
            x.store (y[0] + i);
        }
    }

    if (shape.warp != formantWarp) return;
    const f4 window_ (window.one (k));
    for (int i = 0; i < count; i += 4)
    {
        const f4 g = formantGain (sinPi (f4::load (away + i) * f4 (masterStep)), window_);
        for (int c = 0; c < (additive ? 2 : 1); ++c) (f4::load (y[c] + i) * g).store (y[c] + i);
    }
}

/** El salto de Sync. A un lado está la onda que se corta, y al otro, la que empieza; las dos se pueden leer también más allá del salto. Lo que falta para que
    sea un escalón sin agudos de más es la diferencia entre las dos, pasada por el filtro, en el lado de enfrente. Aquí se mide esa diferencia en doce puntos
    (de Gauss) de uno de los lados. end: la fase en la que se corta. shift: lo que la mueve la modulación. cutStep y step: lo que avanza cada una por muestra.
    No van igual si la proporción se está moviendo: la que se corta lleva encima todo el ciclo, y la que empieza, nada. */
void Oscillator::measureEdge (bool after, float end, float shift, float cutStep, float step, float masterStep, float k, bool doubled, Edge& edge) const
{
    constexpr int points = Edge::points;
    alignas (16) float at[points], ends[2][room], starts[2][room];
    for (int i = 0; i < points; ++i) at[i] = after ? gauss.at[i] : -gauss.at[i];
    edgeWave ((double) end + shift, at, points, cutStep, masterStep, k, ends);
    edgeWave ((double) shift, at, points, step, masterStep, k, starts);
    const int channels = shape.engine == harmonic ? 2 : 1;
    if (doubled)
    {
        // Pasadas por el Fold con las mismas cuentas que la señal: cada punto con el de una muestra antes
        alignas (16) float endsBefore[2][room], startsBefore[2][room];
        for (auto& x : at) x -= 1.0f;
        edgeWave ((double) end + shift, at, points, cutStep, masterStep, k, endsBefore);
        edgeWave ((double) shift, at, points, step, masterStep, k, startsBefore);
        const f4 drive (foldDrive.one (k)), least = max (f4 (1.0e-3f), drive), size (foldGain.one (k)), mix (foldMix.one (k));
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < points; i += 4)
                for (auto [now_, before] : { std::pair { ends[c] + i, endsBefore[c] + i }, std::pair { starts[c] + i, startsBefore[c] + i } })
                {
                    const f4 x = f4::load (now_);
                    fold (x, f4::load (before) * least, x * least, drive, size, mix).store (now_);
                }
    }
    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < points; ++i) edge.gap[after ? 1 : 0][c][i] = gauss.weight[i] * (ends[c][i] - starts[c][i]);
    edge.ready[after ? 1 : 0] = true;
}

/** Si el que manda está a menos de cuatro muestras de dar la vuelta, o la acaba de dar, redondea el salto. Las muestras de un mismo salto comparten sus medidas,
    que son siempre las del momento del salto: así no depende de cómo venga partido el bloque.
    own: el desafinado del unison. shift y turn: lo que la modulación mueve la fase y lo que eso cambia en una muestra. */
void Oscillator::roundEdge (Edge& edge, uint32_t master, uint32_t inc, float own, float shift, float turn, float k, bool doubled, float* left_, float* right_) const
{
    const auto away = (int32_t) master;                     // negativo: aún no ha llegado
    const uint32_t size = away < 0 ? 0u - master : master;
    if (inc == 0 || (double) size >= (double) Edge::reach * inc) return;
    const bool before = away < 0;
    if (before && edge.passed) edge = {};                   // ya es el siguiente
    edge.passed = ! before;
    const float t = (float) ((double) away / inc);
    if (! edge.ready[before ? 1 : 0])
    {
        const float then = k - t, masterStep = (float) ((double) inc / whole), times = own * ratio.one (then), step = times * masterStep + turn;
        measureEdge (before, times, shift - turn * t, step + own * ratio.speed (then), step, masterStep, then, doubled, edge);
    }
    for (int c = 0; c < (shape.engine == harmonic ? 2 : 1); ++c)
    {
        const float* const gap = edge.gap[before ? 1 : 0][c];
        float sum = 0;
        for (int i = 0; i < Edge::points; ++i) sum += gap[i] * rounding.at (std::abs (t) + gauss.at[i]);
        *(c == 0 ? left_ : right_) += before ? -sum : sum;
    }
}

/** Recién dado un salto, el Fold necesita saber por dónde iba la onda nueva una muestra antes: la de antes es otra. */
void Oscillator::foldFrom (uint32_t master, uint32_t inc, float own, float shift, float turn, float k, float* left_, float* right_) const
{
    alignas (16) float at[4], y[2][room];
    const float masterStep = (float) ((double) inc / whole), times = own * ratio.one (k);
    std::fill (at, at + 4, (float) ((double) master / inc) - 1.0f);
    edgeWave ((double) (shift - turn * (at[0] + 1.0f)), at, 4, times * masterStep + turn, masterStep, k, y);
    const float drive = std::max (1.0e-3f, foldDrive.one (k));
    *left_ = y[0][0] * drive;
    *right_ = (shape.engine == harmonic ? y[1][0] : y[0][0]) * drive;
}

/** Lo que el modulador mueve la fase en esta muestra, en ciclos. */
float Oscillator::shiftPhase (float modulation, float k)
{
    float c = depth.one (k) * modulation;
    if (calmer.start < 1.0f || calmer.target < 1.0f)
    {
        const float some = calmer.one (k);
        calm[0] += some * (c - calm[0]);
        calm[1] += some * (calm[0] - calm[1]);
        c = calm[2] += some * (calm[1] - calm[2]);
    }
    if (shape.modType == freqMod) c = integral = integral * leak + c;
    if (knowsTurn) swingNow = std::max (swingNow, std::abs (c - lastTurn));
    lastTurn = c;
    knowsTurn = true;
    return c;
}

void Oscillator::render (const OscPlan& plan, const float* mod, const Leader& leader, float* L, float* R, float* tap, int count, int k)
{
    alignas (16) uint32_t phases[room];
    if (shape.engine == wavetable && ! bent && tap == nullptr)
    {
        for (int u = 0; u < active; ++u)
        {
            auto& w = uni[(size_t) u];
            run (phases, count, w.phase, w.inc, w.turn);
            if (w.left.isZero() && w.right.isZero()) continue;
            if (table != nullptr) readStraight (*table, level, phases, position, w.left, w.right, old != nullptr ? &swap : nullptr, false, L, R, count, k);
            if (old != nullptr)   readStraight (*old, level, phases, oldPosition, w.left, w.right, &swap, true, L, R, count, k);
        }
        return;
    }

    const int four = up4 (count);
    alignas (16) uint32_t gap[room], led[room];
    alignas (16) float cycles[room] {}, y[2][room], sum[room], before[2][room], pushed[2][room];
    if (tap != nullptr) std::fill (sum, sum + four, 0.0f);

    // ── Lo que otro oscilador mueve la fase, en ciclos
    const bool shifted = mod != nullptr && (shape.modType == phaseMod || shape.modType == freqMod);
    if (shifted)
    {
        for (int i = 0; i < count; ++i) cycles[i] = shiftPhase (mod[i], (float) (k + i));
        for (int i = count; i < four; ++i) cycles[i] = cycles[count - 1];
    }

    const bool additive = shape.engine == harmonic, grainy = shape.engine == granular, bending = ! grainy && (shape.warp == bendWarp || shape.warp == asymWarp);
    const bool stretched = additive && ! (spacing.still() && spacing.target == 1), folding = ! foldDrive.isZero();
    const bool level_ = shape.modType == ampMod || shape.modType == ringMod, windowed = shape.warp == formantWarp;
    const bool edges = ratioed && ! grainy && ! (windowed && window.start >= 1 && window.target >= 1);         // con la ventana entera, el salto cae en cero
    const int channels = additive || grainy ? 2 : 1;

    // AM y Ring van al final, sobre la suma del unison
    alignas (16) float swell[room];
    if (level_)
        for (int i = 0; i < four; ++i)
        {
            // Los granos que se multiplican a sí mismos también pasan por aquí, de una en una: la que vuelve no pasa de 1,22 (en un círculo; si no, tal cual)
            const float back = mod != nullptr && i < count ? mod[i] : 0.0f, round = closing.one ((float) (k + i)), m = round > 0 ? back / std::sqrt (1.0f + 0.6666667f * round * back * back) : back;
            const float d = depth.one ((float) (k + i)), size = trim.one ((float) (k + i));
            swell[i] = size * (shape.modType == ampMod ? 1.0f + d * m : 1.0f - d + d * 1.41421356f * m);
        }

    for (int u = 0; u < (grainy ? 1 : active); ++u)
    {
        auto& w = uni[(size_t) u];
        const uint32_t firstInc = w.inc;
        run (phases, count, w.phase, w.inc, w.turn);
        if (grainy) renderGrains (plan, shifted ? cycles : nullptr, y[0], y[1], count);
        else
        {
            const bool heard = ! (w.left.isZero() && w.right.isZero()) || (tap != nullptr && ! given.isZero());
            if (stretched && ! ratioed)
            {
                uint32_t inc = firstInc;
                for (int i = 0; i < count; ++i) { gap[i] = w.phase2; w.phase2 += (uint32_t) ((double) inc * spacing.one ((float) (k + i))); inc += (uint32_t) w.turn; }
                for (int i = count; i < four; ++i) gap[i] = w.phase2;
            }
            else if (additive && ! ratioed)
            {
                // Sin Stretch la separación es la propia nota, pero cada una sigue por donde iba
                const uint32_t away = w.phase2 - phases[0];
                for (int i = 0; i < four; ++i) gap[i] = phases[i] + away;
                w.phase2 = w.phase + away;
            }
            if (! heard) continue;

            const uint32_t* master = leader.phase != nullptr ? leader.phase : led;
            const float own = leader.phase != nullptr ? w.tuned : 1.0f;          // enganchadas a otro, el desafinado del unison solo puede ir en la proporción
            if (ratioed)
            {
                std::copy_n (phases, four, led);
                for (int i = 0; i < four; ++i)
                {
                    const auto times = (uint64_t) (own * ratio.one ((float) (k + i)) * 16777216.0f);
                    phases[i] = (uint32_t) ((master[std::min (i, count - 1)] * times) >> 24);
                    if (stretched)     gap[i] = (uint32_t) ((master[std::min (i, count - 1)] * (uint64_t) ((double) times * spacing.one ((float) (k + i)))) >> 24);
                    else if (additive) gap[i] = phases[i];
                }
            }
            if (shifted)
                for (int i = 0; i < count; i += 4)
                {
                    const f4 c = f4::load (cycles + i);
                    addCycles (phases + i, c);
                    if (additive) addCycles (gap + i, stretched ? c * spacing.at ((float) (k + i)) : c);
                }
            if (bending)
            {
                const uint32_t middle = bendCentre (shape.warp);
                for (int i = 0; i < count; i += 4)
                {
                    const f4 x = cyclesFrom (phases + i, middle), z = bent4 (x, bend.at ((float) (k + i)));
                    setCycles (phases + i, middle, z);
                    if (additive) addCycles (gap + i, stretched ? (z - x) * spacing.at ((float) (k + i)) : z - x);
                }
            }

            if (additive) readPartials (phases, gap, y[0], y[1], count, k);
            else          readCycle (phases, y[0], count, k);

            if (ratioed && windowed)
                for (int i = 0; i < count; i += 4)
                {
                    const f4 g = formantGain (sinPi (cyclesFrom (master + i, 0)), window.at ((float) (k + i)));
                    for (int c = 0; c < channels; ++c) (f4::load (y[c] + i) * g).store (y[c] + i);
                }
        }

        const uint32_t* const master = leader.phase != nullptr ? leader.phase : led;
        const auto eachEdge = [&] (auto&& what)         // muestra, avance del que manda, desafinado, modulación y lo que cambia
        {
            uint32_t inc = leader.phase != nullptr ? leader.inc : firstInc;
            const auto turn = (uint32_t) (leader.phase != nullptr ? leader.turn : w.turn);
            const float own = leader.phase != nullptr ? w.tuned : 1.0f;
            for (int i = 0; i < count; ++i, inc += turn)
                what (i, inc, own, cycles[i], shifted && count > 1 ? cycles[std::max (1, i)] - cycles[std::max (1, i) - 1] : 0.0f);
        };
        if (folding)
        {
            for (int c = 0; c < channels; ++c)
            {
                for (int i = 0; i < four; ++i) pushed[c][i] = i < count ? y[c][i] * std::max (1.0e-3f, foldDrive.one ((float) (k + i))) : pushed[c][count - 1];
                before[c][0] = w.last[c];
                std::copy_n (pushed[c], four - 1, before[c] + 1);
                w.last[c] = pushed[c][count - 1];
            }
            if (edges) eachEdge ([&] (int i, uint32_t inc, float own, float shift, float turn) { if (master[i] < inc) foldFrom (master[i], inc, own, shift, turn, (float) (k + i), &before[0][i], &before[1][i]); });
            for (int c = 0; c < channels; ++c)
                for (int i = 0; i < count; i += 4)
                {
                    const auto at = (float) (k + i);
                    fold (f4::load (y[c] + i), f4::load (before[c] + i), f4::load (pushed[c] + i), foldDrive.at (at), foldGain.at (at), foldMix.at (at)).store (y[c] + i);
                }
        }
        if (Edge edge; edges) eachEdge ([&] (int i, uint32_t inc, float own, float shift, float turn) { roundEdge (edge, master[i], inc, own, shift, turn, (float) (k + i), folding, &y[0][i], &y[1][i]); });

        const float* const right_ = y[channels - 1];
        if (level_)
            for (int c = 0; c < channels; ++c) for (int i = 0; i < count; i += 4) (f4::load (y[c] + i) * f4::load (swell + i)).store (y[c] + i);
        for (int i = 0; i < count; i += 4)
        {
            const auto at = (float) (k + i);
            const f4 a = f4::load (y[0] + i), b = f4::load (right_ + i);
            (f4::load (L + i) + a * w.left.at (at)).store (L + i);
            (f4::load (R + i) + b * w.right.at (at)).store (R + i);
            if (tap != nullptr) (f4::load (sum + i) + (a + b) * w.size.at (at)).store (sum + i);
        }
    }

    // El pico de un seno, a 1: las tablas van a la mitad
    if (tap != nullptr)
        for (int i = 0; i < count; ++i) tap[i] = sum[i] * given.one ((float) (k + i));
}

void Oscillator::renderOne (const OscPlan& plan, const float* mod, const Leader& leader, float& L, float& R, float* tap, int k)
{
    if (shape.engine == granular)
    {
        alignas (16) float m[4] {}, l[4] {}, r[4] {}, own[4] {};
        if (mod != nullptr) m[0] = *mod;
        render (plan, mod != nullptr ? m : nullptr, leader, l, r, tap != nullptr ? own : nullptr, 1, k);
        L += l[0];
        R += r[0];
        if (tap != nullptr) *tap = own[0];
        return;
    }

    const auto t = (float) k;
    const int lanes = up4 (active);
    alignas (16) uint32_t phases[maxUnison], gap[maxUnison], master[maxUnison], incs[maxUnison];
    alignas (16) float y[2][maxUnison], before[2][maxUnison];
    const bool additive = shape.engine == harmonic, stretched = additive && ! (spacing.still() && spacing.target == 1), folding = ! foldDrive.isZero(), windowed = shape.warp == formantWarp;
    const bool edges = ratioed && ! (windowed && window.start >= 1 && window.target >= 1);
    float shift = 0, turn = 0;
    const float apart = spacing.one (k);
    for (int u = 0; u < active; ++u)
    {
        auto& w = uni[(size_t) u];
        phases[u] = w.phase;
        incs[u] = w.inc;
        if (additive)
        {
            gap[u] = w.phase2;
            w.phase2 += stretched ? (uint32_t) ((double) w.inc * apart) : w.inc;
        }
        w.phase += w.inc;
        w.inc += (uint32_t) w.turn;
    }
    if (ratioed)
        for (int u = 0; u < active; ++u)
        {
            const auto times = (uint64_t) ((leader.phase != nullptr ? uni[(size_t) u].tuned : 1.0f) * ratio.one (t) * 16777216.0f);
            master[u] = leader.phase != nullptr ? *leader.phase : phases[u];
            phases[u] = (uint32_t) ((master[u] * times) >> 24);
            if (additive) gap[u] = stretched ? (uint32_t) ((master[u] * (uint64_t) ((double) times * apart)) >> 24) : phases[u];
        }
    for (int u = active; u < lanes; ++u) { phases[u] = phases[0]; if (additive) gap[u] = gap[0]; if (ratioed) master[u] = master[0]; }

    if (mod != nullptr && (shape.modType == phaseMod || shape.modType == freqMod))
    {
        const float last = lastTurn;
        const bool known = knowsTurn;
        shift = shiftPhase (*mod, t);
        turn = known ? shift - last : 0.0f;
        const auto all = turnOf (shift), between = turnOf ((double) shift * apart);
        for (int u = 0; u < lanes; ++u) { phases[u] += all; if (additive) gap[u] += stretched ? between : all; }
    }
    if (shape.warp == bendWarp || shape.warp == asymWarp)
        for (int u = 0; u < lanes; u += 4)
        {
            const uint32_t middle = bendCentre (shape.warp);
            const f4 x = cyclesFrom (phases + u, middle), z = bent4 (x, f4 (bend.one (t)));
            setCycles (phases + u, middle, z);
            if (additive) addCycles (gap + u, stretched ? (z - x) * f4 (apart) : z - x);
        }

    const int channels = additive ? 2 : 1;
    if (additive) readPartials (phases, gap, y[0], y[1], active, -1000 - k);
    else
    {
        const auto one = [&] (const Table& from, const Ramp& where, int u)
        {
            const f4 place (where.one (t));
            if (! bent) return Reader (from, level).at (phases + u, place);
            const f4 a = Reader (from, detail).at (phases + u, place), b = Reader (from, detail + 1).at (phases + u, place);
            return a + f4 (detailMix.one (t)) * (b - a);
        };
        for (int u = 0; u < lanes; u += 4)
        {
            f4 x = table != nullptr ? one (*table, position, u) : f4 (0.0f);
            if (old != nullptr) { const f4 a = one (*old, oldPosition, u); x = a + f4 (swap.one (t)) * (x - a); }
            x.store (y[0] + u);
        }
    }
    if (ratioed && windowed)
        for (int u = 0; u < lanes; u += 4)
        {
            const f4 g = formantGain (sinPi (cyclesFrom (master + u, 0)), f4 (window.one (t)));
            for (int c = 0; c < channels; ++c) (f4::load (y[c] + u) * g).store (y[c] + u);
        }

    // Lo que vuelve al círculo se toma antes del Fold: con sus dobleces dentro de la realimentación, cualquier nota acaba en ruido.
    // Mientras se cierra o se abre, un poco de cada
    const float round = closing.one (t);
    const auto taken = [&] { float x = 0; for (int u = 0; u < active; ++u) x += (y[0][u] + y[channels - 1][u]) * uni[(size_t) u].size.one (t); return x; };
    float sum = tap != nullptr && round > 0 ? taken() : 0.0f;

    const auto eachEdge = [&] (auto&& what)
    {
        for (int u = 0; u < active; ++u)
            what (u, leader.phase != nullptr ? leader.inc : incs[u], leader.phase != nullptr ? uni[(size_t) u].tuned : 1.0f);
    };
    if (folding)
    {
        for (int c = 0; c < channels; ++c) for (int u = 0; u < lanes; ++u) before[c][u] = uni[(size_t) u].last[c];
        if (edges) eachEdge ([&] (int u, uint32_t inc, float own) { if (master[u] < inc) foldFrom (master[u], inc, own, shift, turn, t, &before[0][u], &before[1][u]); });
        const f4 drive (std::max (1.0e-3f, foldDrive.one (t)));
        for (int c = 0; c < channels; ++c)
        {
            for (int u = 0; u < lanes; u += 4)
            {
                const f4 x = f4::load (y[c] + u), now_ = x * drive;
                fold (x, f4::load (before[c] + u), now_, f4 (foldDrive.one (t)), f4 (foldGain.one (t)), f4 (foldMix.one (t))).store (y[c] + u);
                now_.store (before[c] + u);
            }
            for (int u = 0; u < active; ++u) uni[(size_t) u].last[c] = before[c][u];
        }
    }
    if (edges) eachEdge ([&] (int u, uint32_t inc, float own) { Edge edge; roundEdge (edge, master[u], inc, own, shift, turn, t, folding, &y[0][u], &y[1][u]); });

    if (tap != nullptr && round < 1) sum = round * sum + (1.0f - round) * taken();
    float l = 0, r = 0;
    for (int u = 0; u < active; ++u)
    {
        l += y[0][u] * uni[(size_t) u].left.one (t);
        r += y[channels - 1][u] * uni[(size_t) u].right.one (t);
    }
    if (shape.modType == ampMod || shape.modType == ringMod)
    {
        // Una amplitud que se multiplica a sí misma puede crecer sin fin: la que vuelve no pasa de 1,22
        const float back = mod != nullptr ? *mod : 0.0f, m = back / std::sqrt (1.0f + 0.6666667f * round * back * back), d = depth.one (t), size = trim.one (t) * (shape.modType == ampMod ? 1.0f + d * m : 1.0f - d + d * 1.41421356f * m);
        l *= size; r *= size; sum *= size;
    }
    L += l;
    R += r;
    if (tap != nullptr) *tap = sum * given.one (t);
}

//==============================================================================
float Oscillator::warped (int type, float amount, float phase, float& gain)
{
    gain = 1;
    phase -= std::floor (phase);
    if (type == bendWarp || type == asymWarp)
    {
        const float middle = type == asymWarp ? 0.25f : 0.5f;
        float x = phase - middle;
        x -= std::floor (x + 0.5f);
        x = middle + std::atan2 (bendSlope (amount) * std::sin (pi * x), std::cos (pi * x)) / pi;
        return x - std::floor (x);
    }
    if (type == formantWarp)
    {
        const float b = formantWindow (amount), s = std::sin (pi * phase), x = phase * formantRatio (amount);
        gain = 1.0f + b * (1.633f * s * s - 1.0f);
        return x - std::floor (x);
    }
    return phase;
}

float Oscillator::folded (float amount, float x)
{
    const float b = foldDriveOf (amount);
    if (b < 1.0e-3f) return x;
    return x + std::min (1.0f, 2.0f * b) * (std::sin (b * x) / b * foldTrim.at (b) - x);
}
}
