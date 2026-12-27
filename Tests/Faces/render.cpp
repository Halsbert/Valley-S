// Calcula las piezas realistas de las caras de los efectos (Resources/Faces) trazando la luz sobre formas matemáticas.
// No forma parte de Valley: solo se usa para rehacer las imágenes (README.md, en esta carpeta).
//   render <pieza> <ancho> <alto> <muestras> <salida.raw>      (RGBA de 8 bits, lo pasa a PNG topng.py)
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

using F = float;
struct V { F x = 0, y = 0, z = 0; };
static V operator+ (V a, V b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
static V operator- (V a, V b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
static V operator* (V a, F s) { return { a.x * s, a.y * s, a.z * s }; }
static V operator* (V a, V b) { return { a.x * b.x, a.y * b.y, a.z * b.z }; }
static F dot (V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V cross (V a, V b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
static F len (V a) { return std::sqrt (dot (a, a)); }
static V norm (V a) { return a * (1.0f / std::max (1e-9f, len (a))); }
static F clamp (F x, F a = 0, F b = 1) { return std::min (b, std::max (a, x)); }
static F mix (F a, F b, F t) { return a + (b - a) * t; }
static V mix (V a, V b, F t) { return a + (b - a) * t; }
static F smooth (F a, F b, F x) { x = clamp ((x - a) / (b - a)); return x * x * (3 - 2 * x); }
static F smin (F a, F b, F k) { F h = std::max (k - std::abs (a - b), 0.0f) / k; return std::min (a, b) - h * h * k * 0.25f; }

struct Rng { uint32_t s; F next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (F) (s >> 8) / 16777216.0f; } };

static F hash (int x, int y, int z)
{
    uint32_t h = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u + (uint32_t) z * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (F) ((h ^ (h >> 16)) & 0xffffff) / 16777216.0f;
}
static F noise (V p)
{
    const int x = (int) std::floor (p.x), y = (int) std::floor (p.y), z = (int) std::floor (p.z);
    F a = p.x - x, b = p.y - y, c = p.z - z;
    a = a * a * (3 - 2 * a); b = b * b * (3 - 2 * b); c = c * c * (3 - 2 * c);
    const auto l = [&] (int k) { return mix (mix (hash (x, y, z + k), hash (x + 1, y, z + k), a), mix (hash (x, y + 1, z + k), hash (x + 1, y + 1, z + k), a), b); };
    return mix (l (0), l (1), c);
}
static F fbm (V p, int n) { F v = 0, a = 0.5f; for (int i = 0; i < n; ++i) { v += a * noise (p); p = V { p.x * 1.62f - p.y * 1.22f + 7.1f, p.x * 1.22f + p.y * 1.62f + 3.3f, p.z * 2.03f + 5.7f }; a *= 0.5f; } return v; }

struct Mat { V albedo { 0.5f, 0.5f, 0.5f }; F rough = 0.5f, f0 = 0.04f, metal = 0, sheen = 0; };

static F ellipsoid (V p, V r) { const F a = len ({ p.x / r.x, p.y / r.y, p.z / r.z }), b = len ({ p.x / (r.x * r.x), p.y / (r.y * r.y), p.z / (r.z * r.z) }); return a * (a - 1) / std::max (1e-6f, b); }
static F capsule (V p, V a, V b, F ra, F rb) { const V pa = p - a, ba = b - a; const F h = clamp (dot (pa, ba) / dot (ba, ba)); return len (pa - ba * h) - mix (ra, rb, h); }
static F roundCyl (V p, F r, F h, F e) { const F dx = std::sqrt (p.x * p.x + p.y * p.y) - r + e, dz = std::abs (p.z) - h + e; return std::min (std::max (dx, dz), 0.0f) + std::sqrt (std::max (dx, 0.0f) * std::max (dx, 0.0f) + std::max (dz, 0.0f) * std::max (dz, 0.0f)) - e; }

static std::string piece;
static F paw = 0;

// La cámara mira hacia -z; x a la derecha, y arriba. Sale la distancia y, si se pide, el material.
static F map (V p, Mat* m = nullptr)
{
    if (piece == "tierra")
    {
        // Un corte de tierra: grumos, piedras y raicillas
        const F layer = p.y + 0.10f * std::sin (p.x * 0.9f + 1.0f) + 0.05f * std::sin (p.x * 2.3f);
        const V warp { p.x + 0.16f * noise (V { p.x * 4.1f + p.y * 2, p.y * 4.7f, 3 }), p.y + 0.16f * noise (V { p.x * 4.3f, p.y * 4.1f - p.x * 2, 9 }), 0 };
        const F lump = fbm (V { warp.x * 5.2f + warp.y * 2.1f, warp.y * 6.0f - warp.x * 2.0f, 2.0f }, 5), patch = noise (V { p.x * 1.6f, p.y * 2.4f, 6 });
        F h = 0.16f * fbm (V { p.x * 1.8f, p.y * 2.2f, 0.5f }, 3) + (0.10f + 0.16f * patch) * lump + 0.045f * fbm (V { p.x * 27.0f, p.y * 27.0f, 1.0f }, 3);
        F stone = -1.0f, tone = 0.5f;
        for (int k = 0; k < 2; ++k)
        {
            const F scale = k == 0 ? 1.15f : 3.6f;
            const V q { p.x * scale + 3.7f * (F) k, p.y * scale, 0 };
            const int cx = (int) std::floor (q.x), cy = (int) std::floor (q.y);
            for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i)
            {
                const F a = hash (cx + i, cy + j, 11 + k), b = hash (cx + i, cy + j, 23 + k), c = hash (cx + i, cy + j, 37 + k);
                if (c > (k == 0 ? 0.13f : 0.20f)) continue;
                const V o { q.x - (F) (cx + i) - 0.25f - 0.5f * a, q.y - (F) (cy + j) - 0.25f - 0.5f * b, 0 };
                const F turn = a * 3.0f, u = o.x * std::cos (turn) + o.y * std::sin (turn), w = o.y * std::cos (turn) - o.x * std::sin (turn);
                const F r = 0.13f + 0.9f * c;
                const F d = 1.0f - std::sqrt (u * u / (r * r * 1.7f) + w * w / (r * r)) + 0.35f * (noise (V { q.x * 5, q.y * 5, 3 }) - 0.5f);
                if (d > 0) { const F top = std::sqrt (d) * r * 0.55f / scale + 0.07f; if (top > stone) { stone = top; tone = b; } }
            }
        }
        const bool isStone = stone > h - 0.015f;
        if (isStone) h = std::max (h, stone + 0.006f * noise (V { p.x * 40, p.y * 40, 5 }));
        if (m != nullptr)
        {
            const F deep = smooth (1.6f, -1.5f, layer), damp = fbm (V { p.x * 1.7f, p.y * 3.0f, 9 }, 3);
            const V light { 0.150f, 0.102f, 0.070f }, dark { 0.040f, 0.030f, 0.025f };
            m->albedo = mix (light, dark, clamp (deep * 0.85f + (damp - 0.45f) * 0.9f)) * (0.65f + 0.8f * noise (V { p.x * 32, p.y * 32, 4 }));
            m->rough = 0.95f; m->f0 = 0.0f;
            if (isStone) { m->albedo = mix (V { 0.11f, 0.10f, 0.09f }, V { 0.21f, 0.185f, 0.155f }, tone) * (0.55f + 0.7f * noise (V { p.x * 18, p.y * 18, 8 })) * (1.0f - 0.45f * deep); m->rough = 0.7f; }
        }
        return (p.z - h) * 0.55f;
    }

    if (piece == "topo")
    {
        // Cuerpo, hombros, cabeza y hocico; el pelo es un relieve finísimo peinado hacia atrás
        F body = ellipsoid (p - V { -0.50f, 0.03f, 0 }, { 0.80f, 0.53f, 0.48f });
        body = smin (body, ellipsoid (p - V { 0.10f, -0.01f, 0.0f }, { 0.60f, 0.45f, 0.45f }), 0.25f);
        body = smin (body, capsule (p, { 0.42f, -0.06f, 0.02f }, { 1.03f, -0.13f, 0.02f }, 0.31f, 0.070f), 0.24f);
        const F fade = smooth (1.03f, 0.80f, p.x);
        const F strand = noise (V { p.x * 9 + p.y * 5, p.y * 34 - p.x * 7, p.z * 34 }) * 0.6f + noise (V { p.x * 20, p.y * 80 - p.x * 14, p.z * 80 }) * 0.4f;
        const F fur = body - fade * (0.007f * strand + 0.030f * fbm (p * 4.0f, 2));
        const F nose = smin (capsule (p, { 1.00f, -0.128f, 0.02f }, { 1.19f, -0.150f, 0.02f }, 0.070f, 0.055f), len (p - V { 1.20f, -0.150f, 0.02f }) - 0.066f, 0.04f);
        const F nostril = len (p - V { 1.245f, -0.135f, 0.062f }) - 0.017f;
        const F snout = std::max (nose, -nostril) - 0.003f * noise (p * 60.0f);

        // La pala: ancha, con cinco uñas; gira para cavar
        const F c = std::cos (paw), s = std::sin (paw);
        F hand = 9, claws = 9;
        for (int side = 0; side < 2; ++side)
        {
            const V o = (p - (side == 0 ? V { 0.52f, -0.30f, 0.36f } : V { 0.80f, -0.27f, -0.24f })) * (1 / 1.32f);
            const F t = side == 0 ? 0.0f : 0.25f, cc = c * std::cos (t) - s * std::sin (t), ss = s * std::cos (t) + c * std::sin (t);
            const V q { o.x * cc - o.y * ss, o.x * ss + o.y * cc, o.z };
            F h = smin (ellipsoid (q - V { 0.04f, -0.08f, 0.0f }, { 0.150f, 0.105f, 0.050f }), capsule (q, { -0.14f, 0.14f, -0.12f }, { 0, -0.03f, -0.02f }, 0.085f, 0.070f), 0.06f), k = 9;
            for (int i = 0; i < 5; ++i)
            {
                const F a = -0.62f + 0.31f * (F) i;
                const V root { 0.04f + 0.120f * std::sin (a), -0.085f - 0.085f * std::cos (a), 0.015f };
                h = smin (h, len (q - root) - 0.030f, 0.04f);
                k = std::min (k, capsule (q, root, root + V { std::sin (a) * 0.15f, -std::cos (a) * 0.21f, 0.03f }, 0.027f, 0.007f));
            }
            hand = std::min (hand, (h - 0.004f * noise (q * 40.0f)) * 1.32f);
            claws = std::min (claws, k * 1.32f);
        }
        const F tail = capsule (p, { -1.22f, -0.06f, 0 }, { -1.60f, 0.02f, 0 }, 0.05f, 0.022f) - 0.006f * noise (p * 45.0f);

        const F d = std::min (std::min (std::min (fur, snout), std::min (hand, claws)), tail);
        if (m != nullptr)
        {
            if (d == fur) { m->albedo = V { 0.034f, 0.031f, 0.033f } * (0.75f + 0.5f * strand); m->rough = 0.55f; m->f0 = 0.035f; m->sheen = 0.20f; }
            else if (d == claws) { m->albedo = { 0.42f, 0.35f, 0.27f }; m->rough = 0.36f; }
            else { m->albedo = V { 0.27f, 0.150f, 0.125f } * (0.82f + 0.3f * noise (p * 30.0f)); m->rough = 0.48f; m->sheen = 0.05f; }
        }
        return d * 0.7f;
    }

    // Mandos: todos apoyados en el plano z = 0
    const F r = std::sqrt (p.x * p.x + p.y * p.y), a = std::atan2 (p.y, p.x);
    F d = 9;
    if (piece == "mando_baquelita")
    {
        // Baquelita negra con estrías y la tapa un poco hundida
        const F flute = 0.018f * smooth (0.2f, 0.9f, 0.5f + 0.5f * std::cos (a * 36.0f)) * smooth (0.60f, 0.70f, r) * smooth (0.48f, 0.36f, p.z);
        const F side = roundCyl (V { p.x, p.y, p.z - 0.26f }, 0.80f - 0.10f * p.z - flute, 0.26f, 0.07f);
        const F dish = len (p - V { 0, 0, 3.05f }) - 2.575f;
        const F skirt = roundCyl (V { p.x, p.y, p.z - 0.04f }, 0.88f, 0.05f, 0.03f);
        d = std::min (std::max (side, -dish), skirt);
        if (m != nullptr) { m->albedo = V { 0.030f, 0.021f, 0.018f } * (0.8f + 0.5f * fbm (p * 5.0f, 3)); m->rough = 0.24f; m->f0 = 0.05f; }
    }
    else if (piece == "mando_piedra")
    {
        // Canto de basalto pulido
        d = roundCyl (V { p.x, p.y, p.z - 0.20f }, 0.80f - 0.12f * p.z, 0.20f, 0.13f) - 0.004f * noise (p * 26.0f);
        if (m != nullptr) { const F grain = noise (p * 38.0f); m->albedo = V { 0.075f, 0.066f, 0.062f } * (0.55f + 0.9f * grain); m->rough = 0.42f + 0.2f * grain; m->f0 = 0.045f; }
    }
    else if (piece == "mando_acero")
    {
        // Metal torneado: los surcos del torno, en círculos, reparten el brillo en abanico
        d = std::min (roundCyl (V { p.x, p.y, p.z - 0.20f }, 0.78f, 0.20f, 0.045f), roundCyl (V { p.x, p.y, p.z - 0.03f }, 0.84f, 0.035f, 0.02f));
        if (m != nullptr) { m->albedo = { 0.56f, 0.57f, 0.59f }; m->rough = 0.22f; m->f0 = 0.9f; m->metal = 1; }
    }
    else if (piece == "mando_marfil")
    {
        // Baquelita marfil, con faldón
        const F flute = 0.022f * (0.5f + 0.5f * std::cos (a * 24.0f)) * smooth (0.50f, 0.60f, r) * smooth (0.50f, 0.40f, p.z);
        d = std::min (roundCyl (V { p.x, p.y, p.z - 0.27f }, 0.66f - 0.08f * p.z - flute, 0.27f, 0.08f), roundCyl (V { p.x, p.y, p.z - 0.05f }, 0.84f - 0.5f * p.z, 0.06f, 0.03f));
        if (m != nullptr) { m->albedo = V { 0.60f, 0.50f, 0.36f } * (0.93f + 0.14f * fbm (p * 4.0f, 3)); m->rough = 0.30f; m->f0 = 0.045f; }
    }
    else if (piece == "mando_mate")
    {
        // Negro mate, liso, con el canto biselado
        d = roundCyl (V { p.x, p.y, p.z - 0.30f }, 0.80f - 0.10f * p.z, 0.30f, 0.05f);
        if (m != nullptr) { m->albedo = { 0.026f, 0.026f, 0.027f }; m->rough = 0.40f; m->f0 = 0.035f; }
    }
    else if (piece == "mando_grafito")
    {
        // Aluminio anodizado casi negro: el canto fresado y la tapa torneada
        const F mill = 0.014f * (0.5f + 0.5f * std::cos (a * 96.0f)) * smooth (0.76f, 0.79f, r) * smooth (0.40f, 0.36f, p.z);
        d = roundCyl (V { p.x, p.y, p.z - 0.24f }, 0.81f - mill, 0.24f, 0.035f);
        if (m != nullptr) { m->albedo = { 0.115f, 0.125f, 0.145f }; m->rough = 0.24f; m->f0 = 0.9f; m->metal = 1; }
    }
    else if (piece == "mando_blanco")
    {
        // Plástico blanco satinado, liso
        d = roundCyl (V { p.x, p.y, p.z - 0.28f }, 0.79f - 0.06f * p.z, 0.28f, 0.05f);
        if (m != nullptr) { m->albedo = { 0.72f, 0.72f, 0.70f }; m->rough = 0.42f; m->f0 = 0.04f; }
    }
    else if (piece == "mando_azul" || piece == "mando_bronce")
    {
        // Como el de grafito, anodizado en azul o en bronce
        const F mill = 0.014f * (0.5f + 0.5f * std::cos (a * 96.0f)) * smooth (0.76f, 0.79f, r) * smooth (0.40f, 0.36f, p.z);
        d = roundCyl (V { p.x, p.y, p.z - 0.24f }, 0.81f - mill, 0.24f, 0.035f);
        if (m != nullptr) { m->albedo = piece == "mando_azul" ? V { 0.10f, 0.20f, 0.36f } : V { 0.36f, 0.22f, 0.13f }; m->rough = 0.24f; m->f0 = 0.9f; m->metal = 1; }
    }
    else if (piece == "mando_negro")
    {
        // Goma negra satinada, sobre un aro de aluminio
        const F cap = roundCyl (V { p.x, p.y, p.z - 0.26f }, 0.74f, 0.26f, 0.06f), ring = roundCyl (V { p.x, p.y, p.z - 0.04f }, 0.82f, 0.04f, 0.015f);
        d = std::min (cap, ring);
        if (m != nullptr) { if (d == cap) { m->albedo = { 0.020f, 0.020f, 0.021f }; m->rough = 0.46f; } else { m->albedo = { 0.75f, 0.75f, 0.76f }; m->rough = 0.3f; m->f0 = 0.9f; m->metal = 1; } }
    }
    return d * 0.75f;
}

// Un estudio: ventanas de luz rectangulares y un relleno suave
struct Box { V dir, right, up, power; F u, v; };
static std::vector<Box> boxes;
static void addBox (V dir, F u, F v, V power) { dir = norm (dir); const V right = norm (cross (V { 0, 1, 0 }, dir)); boxes.push_back ({ dir, right, cross (dir, right), power, u, v }); }
static void studio()
{
    if (piece == "tierra")    { addBox ({ -0.75f, 1.0f, 0.50f }, 0.30f, 0.25f, V { 17.0f, 15.8f, 14.2f }); return; }
    if (piece == "topo")      { addBox ({ -0.25f, 1.0f, 0.45f }, 0.6f, 0.4f, V { 9.5f, 9.0f, 8.3f }); addBox ({ 1.0f, 0.5f, -0.25f }, 0.35f, 0.6f, V { 6.0f, 6.2f, 6.8f }); return; }
    addBox ({ -0.55f, 0.95f, 0.75f }, 0.55f, 0.34f, V { 7.0f, 6.9f, 6.7f });
    addBox ({ 0.9f, -0.2f, 0.8f }, 0.20f, 0.6f, V { 1.1f, 1.15f, 1.25f });
}
static V fill (V d) { return mix (V { 0.10f, 0.095f, 0.09f }, V { 0.30f, 0.31f, 0.33f }, clamp (0.5f + 0.5f * d.y)); }
static V sky (V d)
{
    V c = fill (d);
    for (auto& b : boxes)
        if (const F w = dot (d, b.dir); w > 0.05f)
            c = c + b.power * (smooth (1.12f, 0.88f, std::abs (dot (d, b.right) / w) / b.u) * smooth (1.12f, 0.88f, std::abs (dot (d, b.up) / w) / b.v));
    return c;
}

static V normalAt (V p, F e)
{
    return norm ({ map (p + V { e, 0, 0 }) - map (p - V { e, 0, 0 }), map (p + V { 0, e, 0 }) - map (p - V { 0, e, 0 }), map (p + V { 0, 0, e }) - map (p - V { 0, 0, e }) });
}

static bool march (V o, V d, F most, V& hit)
{
    F t = 0.002f;
    for (int i = 0; i < 160 && t < most; ++i)
    {
        const V p = o + d * t;
        const F s = map (p);
        if (s < 0.0007f) { hit = p; return true; }
        t += s;
    }
    return false;
}

/** Luz que llega de las ventanas a un punto mate (entre pi). lit: qué parte no tapa nada. */
static V direct (V p, V n, Rng& r, F* open = nullptr, F* all = nullptr)
{
    V sum;
    for (auto& b : boxes)
    {
        const F s = (2 * r.next() - 1) * b.u, t = (2 * r.next() - 1) * b.v, q = 1 + s * s + t * t;
        const V d = norm (b.dir + b.right * s + b.up * t);
        const F c = dot (n, d);
        if (c <= 0) continue;
        const V got = b.power * (c * 4 * b.u * b.v / (q * std::sqrt (q)) / 3.14159265f);
        if (all != nullptr) *all += got.x;
        V hit;
        if (! march (p + n * 0.004f, d, 7.0f, hit)) { sum = sum + got; if (open != nullptr) *open += got.x; }
    }
    return sum;
}

static V hemisphere (V n, Rng& r)
{
    const F u = r.next() * 6.2831853f, v = 2 * r.next() - 1, s = std::sqrt (std::max (0.0f, 1 - v * v));
    return norm (n + V { s * std::cos (u), s * std::sin (u), v } * 0.999f);
}

static V trace (V o, V d, Rng& rng, V firstHit)
{
    V light, weight { 1, 1, 1 }, p = firstHit;
    bool matte = false;
    for (int bounce = 0; bounce < 4; ++bounce)
    {
        if (bounce > 0 && ! march (o, d, 9.0f, p)) { const V l = matte ? fill (d) : sky (d); const F k = bounce > 1 ? 1.0f : 12.0f; return light + weight * V { std::min (l.x, k), std::min (l.y, k), std::min (l.z, k) }; }
        Mat m;
        map (p, &m);
        V n = normalAt (p, 0.0016f);
        if (dot (n, d) > 0) n = n * -1.0f;
        if (m.metal > 0 && n.z > 0.8f)
        {
            // Torneado: el surco reparte el reflejo hacia dentro y hacia fuera, no a los lados
            const F r = std::sqrt (p.x * p.x + p.y * p.y) + 1e-5f, t = (rng.next() + rng.next() + rng.next() - 1.5f) * 0.42f + 0.05f * (noise (V { r * 90.0f, 1, 1 }) - 0.5f);
            n = norm (n + V { p.x / r, p.y / r, 0 } * t);
        }
        const F facing = clamp (-dot (n, d)), fres = m.f0 + (1 - m.f0) * std::pow (1 - facing, 5.0f) * (1 - 0.75f * m.rough);
        const F spec = mix (fres, 1.0f, m.metal);

        const F chance = m.rough > 0.68f ? 0.0f : clamp (spec, 0.08f, 0.95f);
        if (rng.next() < chance)
        {
            const F a = m.rough * m.rough, u = rng.next(), ph = rng.next() * 6.2831853f;
            const F ct = std::sqrt ((1 - u) / (1 + (a * a - 1) * u)), st = std::sqrt (std::max (0.0f, 1 - ct * ct));
            const V t = norm (std::abs (n.z) < 0.9f ? cross (n, V { 0, 0, 1 }) : cross (n, V { 1, 0, 0 })), b = cross (n, t);
            const V h = norm (t * (st * std::cos (ph)) + b * (st * std::sin (ph)) + n * ct);
            d = d - h * (2 * dot (d, h));
            if (dot (d, n) <= 0) return light;
            matte = false;
            weight = weight * (m.metal > 0 ? mix (V { 1, 1, 1 }, m.albedo, m.metal) : V { 1, 1, 1 }) * (spec / chance);
        }
        else
        {
            const F edge = m.sheen * std::pow (1 - facing, 2.5f);
            weight = weight * (m.albedo + V { edge, edge, edge * 1.05f }) * ((1 - spec) / (1 - chance));
            light = light + weight * direct (p, n, rng);
            d = hemisphere (n, rng);
            matte = true;
        }
        o = p + n * 0.003f;
    }
    return light;
}

int main (int argc, char** argv)
{
    if (argc < 6) return 1;
    piece = argv[1];
    if (piece.rfind ("topo", 0) == 0 && piece.size() > 4) { paw = -0.55f + 0.16f * (F) std::atoi (piece.c_str() + 4); piece = "topo"; }
    studio();
    const int w = std::atoi (argv[2]), h = std::atoi (argv[3]), samples = std::atoi (argv[4]);
    const bool knob = piece.rfind ("mando", 0) == 0;
    const F half = piece == "tierra" ? 1.5f : piece == "topo" ? 0.80f : 1.2f;   // media altura de lo que se ve
    std::vector<uint8_t> out ((size_t) w * h * 4);
    std::atomic<int> row { 0 };
    const auto work = [&]
    {
        for (int y; (y = row++) < h;)
            for (int x = 0; x < w; ++x)
            {
                Rng rng { (uint32_t) (y * 7919 + x * 104729 + 12345) | 1u };
                for (int k = 0; k < 4; ++k) rng.next();
                V sum; F cover = 0, shadow = 0;
                for (int s = 0; s < samples; ++s)
                {
                    const F u = ((F) x + rng.next() - 0.5f * (F) w) * 2 * half / (F) h, v = -((F) y + rng.next() - 0.5f * (F) h) * 2 * half / (F) h;
                    // Los mandos se miran desde un poco abajo, como un aparato en la mesa
                    const V d = knob ? norm ({ 0, 0.16f, -1 }) : piece == "topo" ? norm ({ 0, -0.10f, -1 }) : V { 0, 0, -1 };
                    const V o = V { u, v + (piece == "topo" ? -0.02f : 0), 0 } - d * 3.0f;
                    V p;
                    if (march (o, d, 9.0f, p) && (! knob || p.z > 0)) { sum = sum + trace (o, d, rng, p); cover += 1; }
                    else if (knob)
                    {
                        // Sombra sobre el panel, que es de otro color: solo se guarda cuánta luz quita
                        const V g = o + d * (-o.z / d.z);
                        const V up { 0, 0, 1 };
                        F open = 0, all = 0;
                        direct (g, up, rng, &open, &all);
                        V q;
                        const bool shut = march (g + V { 0, 0, 0.003f }, hemisphere (up, rng), 5.0f, q);
                        shadow += 0.80f * (1 - open / std::max (1e-6f, all)) + (shut ? 0.45f : 0.0f);
                    }
                }
                const F alpha = cover / (F) samples, dark = clamp (shadow / (F) samples, 0, 0.85f);
                const F all = alpha + dark * (1 - alpha);
                const auto tone = [&] (F c)
                {
                    c = cover > 0 ? c / cover : 0;
                    c *= piece == "tierra" ? 1.15f : 1.0f;
                    c = c * (2.51f * c + 0.03f) / (c * (2.43f * c + 0.59f) + 0.14f);      // curva de película
                    c = std::pow (clamp (c), 1 / 2.2f);
                    return (uint8_t) std::lround (255 * clamp (all > 0 ? c * alpha / all : 0));
                };
                auto* q = &out[((size_t) y * w + x) * 4];
                q[0] = tone (sum.x); q[1] = tone (sum.y); q[2] = tone (sum.z);
                q[3] = (uint8_t) std::lround (255 * clamp (all));
            }
    };
    std::vector<std::thread> pool;
    for (int i = 0; i < 10; ++i) pool.emplace_back (work);
    for (auto& t : pool) t.join();
    if (auto* f = std::fopen (argv[5], "wb")) { std::fwrite (out.data(), 1, out.size(), f); std::fclose (f); return 0; }
    return 1;
}
