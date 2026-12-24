// Compara el motor de Kickopotamus y Suricaja (C++) con los originales de BOMBO y SURICAJA (JavaScript).
// Uso: kick_compare <carpeta con cases.json y los .f32 de make_reference.js> [umbral dB]
// Los casos de Suricaja llevan nivel y variante: como en la página, primero se calcula el golpe de referencia
// (el más fuerte, variante 0) y de él salen las ganancias del golpe que se compara.
#include "../../Source/Engine/Kick/KickCore.h"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>

using namespace valley::kick;

int main (int argc, char** argv)
{
    if (argc < 2) { std::printf ("uso: kick_compare <carpeta> [umbral dB]\n"); return 2; }
    const std::string dir = argv[1];
    const double limitDb = argc > 2 ? std::atof (argv[2]) : -80.0;

    std::ifstream in (dir + "/cases.json");
    std::stringstream ss; ss << in.rdbuf();
    json::Value cases;
    if (! json::parse (ss.str(), cases) || ! cases.isArray()) { std::printf ("no se puede leer cases.json\n"); return 2; }

    int bad = 0, total = 0;

    // Audios de las capas MUESTRA (sample_cases.js): su tono y su pico también tienen que salir como en la página
    SampleMap samples;
    std::ifstream sampleFile (dir + "/samples.json");

    if (sampleFile)
    {
        std::stringstream text; text << sampleFile.rdbuf();
        json::Value list;
        if (! json::parse (text.str(), list) || ! list.isArray()) { std::printf ("no se puede leer samples.json\n"); return 2; }

        for (auto& v : list.arr)
        {
            auto s = std::make_shared<Sample>();
            const auto id = v.stringOr ("id", "");
            const auto n = (size_t) v.numberOr ("n", 0);
            s->sr = v.numberOr ("sr", 48000);
            s->L.resize (n);
            std::ifstream f (dir + "/" + id + ".smp", std::ios::binary);
            f.read ((char*) s->L.data(), (std::streamsize) (n * 4));
            if (v.boolOr ("stereo", false)) { s->R.resize (n); f.read ((char*) s->R.data(), (std::streamsize) (n * 4)); }
            measure (*s);
            const double f0 = v.numberOr ("f0", 0), peak = v.numberOr ("peak", 0);
            const bool same = f.good() && std::abs (s->f0 - f0) < 1e-6 && std::abs (s->peak - peak) < 1e-9;
            std::printf ("audio %-10s tono %.6f (original %.6f), pico %.6f (original %.6f)%s\n", id.c_str(), s->f0, f0, s->peak, peak, same ? "" : "  DISTINTO");
            if (! same) ++bad;
            samples[id] = std::move (s);
        }
    }

    double worst = -400, sumMs = 0, maxMs = 0;
    std::string worstName;

    for (auto& c : cases.arr)
    {
        const std::string name = c.stringOr ("name", "?");
        Kick K;
        if (! parseKick (*c.get ("K"), K)) { std::printf ("%s: no se puede leer el bombo\n", name.c_str()); ++bad; continue; }

        RenderOptions opt;
        opt.sr = c.numberOr ("sr", 48000);
        opt.tr = (int) c.numberOr ("tr", 0);
        opt.samples = &samples;

        const double lvl = c.numberOr ("lvl", 1);
        const int vari = (int) c.numberOr ("vari", 0);

        const auto t0 = std::chrono::steady_clock::now();
        auto r = renderKick (K, opt);

        if (lvl < 1 || vari != 0)
        {
            opt.lvl = lvl; opt.vari = vari;
            opt.hasRef = true; opt.refGIn = r.refGIn; opt.refAg = r.refAg; opt.refL = r.refL;
            r = renderKick (K, opt);
        }

        const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
        sumMs += ms; maxMs = std::max (maxMs, ms);

        const int n = (int) c.numberOr ("n", 0);
        std::ifstream f (dir + "/" + name + ".f32", std::ios::binary);
        std::vector<float> ref ((size_t) n * 2);
        f.read ((char*) ref.data(), (std::streamsize) (ref.size() * 4));

        ++total;
        if (r.n != n) { std::printf ("%-10s largo distinto: C++ %d, original %d\n", name.c_str(), r.n, n); ++bad; continue; }

        double pk = 1e-9, d = 0;
        int at = -1;
        for (int i = 0; i < n; ++i)
        {
            pk = std::max ({ pk, (double) std::abs (ref[(size_t) i]), (double) std::abs (ref[(size_t) (n + i)]) });
            const double e = std::max (std::abs ((double) r.outL[(size_t) i] - ref[(size_t) i]), std::abs ((double) r.outR[(size_t) i] - ref[(size_t) (n + i)]));
            if (e > d) { d = e; at = i; }
        }

        const double db = 20 * std::log10 (std::max (d, 1e-20) / pk);
        if (db > worst) { worst = db; worstName = name; }
        if (db > limitDb) { ++bad; std::printf ("%-10s %-14s diferencia %7.1f dB (muestra %d de %d) · %s\n", name.c_str(), K.style.c_str(), db, at, n, K.name.c_str()); }
    }

    std::printf ("\n%d casos · %d por encima de %.0f dB · peor %.1f dB (%s) · render medio %.1f ms, máximo %.1f ms\n",
                 total, bad, limitDb, worst, worstName.c_str(), sumMs / std::max (1, total), maxMs);
    return bad == 0 ? 0 : 1;
}
