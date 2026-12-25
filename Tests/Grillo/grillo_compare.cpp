// Compara el motor de Grillo (C++) con el original (JavaScript).
// Uso: grillo_compare <carpeta de make_reference.js> [umbral dB] [solo los casos que contengan este texto]
//      grillo_compare --analisis <carpeta de make_analysis.js>     (cortes, tempo, tonalidad… de un audio nuevo)
#include "../../Source/Engine/Grillo/GrilloProject.h"
#include "../../Source/Engine/Grillo/GrilloSamples.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <thread>

using namespace valley::grillo;

namespace
{
    std::string readText (const std::string& file)
    {
        std::ifstream in (file, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        return ss.str();
    }

    std::vector<float> readFloats (const std::string& file)
    {
        const auto text = readText (file);
        std::vector<float> v (text.size() / 4);
        std::memcpy (v.data(), text.data(), v.size() * 4);
        return v;
    }

    struct Difference
    {
        double worst = 0, peak = 1e-9, energy = 0, reference = 1e-18;
        long long at = -1, firstBad = -1;

        void add (float mine, float original, long long i)
        {
            const double e = std::isnan (mine) ? 1e9 : std::abs ((double) mine - original);
            peak = std::max (peak, (double) std::abs (original));
            energy += e * e; reference += (double) original * original;
            if (e > worst) { worst = e; at = i; }
            if (e > 1e-4 && firstBad < 0) firstBad = i;
        }

        double db() const                               { return 20 * std::log10 (std::max (worst, 1e-20) / peak); }
        double rmsDb() const                            { return 10 * std::log10 (std::max (energy, 1e-30) / reference); }
    };

    struct Result { std::string name, errors; Difference d; double sr = 48000, ms = 0, worstMs = 0, jsMs = 0, seconds = 0; };

    void applyMessage (Engine& e, Compiler& compiler, const Compiler::SampleFinder& find, const json::Value& m)
    {
        const auto type = m.stringOr ("t", "");
        const int i = (int) m.numberOr ("i", 0);

        if (type == "play")          e.play();
        else if (type == "stop")     e.stop();
        else if (type == "sound")    e.setSound (i, compiler.sound (i, *m.get ("s"), find).release());
        else if (type == "master")   e.setSound (-1, compiler.sound (-1, *m.get ("s"), find).release());
        else if (type == "pattern")  e.setPattern (i, Compiler::pattern (*m.get ("p")).release());
        else if (type == "global")   e.setGlobal (Compiler::global (*m.get ("g")), false);
        else if (type == "on")       e.noteOn (i, (int) m.numberOr ("n", 60), m.numberOr ("v", 0.8));
        else if (type == "off")      e.noteOff (i, (int) m.numberOr ("n", 60));
        else if (type == "punch")    e.setPunch ((int) m.numberOr ("id", 0));

        Engine::Garbage g;
        while (e.takeGarbage (g)) g.destroy();
    }

    Result runCase (const json::Value& c, const std::string& dir, const Compiler::SampleFinder& find, const std::string& writeTo)
    {
        Result r;
        r.name = c.stringOr ("name", "?");
        const double sr = c.numberOr ("sr", 48000);
        const int blocks = (int) c.numberOr ("blocks", 0);
        r.jsMs = c.numberOr ("ms", 0); r.sr = sr; r.seconds = blocks * BS / sr;
        for (auto& e : c.get ("errors")->arr) r.errors += e.str + " ";
        const auto ref = readFloats (dir + "/" + r.name + ".f32");
        if (ref.size() != (size_t) blocks * BS * 2) { r.d.worst = 1; return r; }

        Engine e (sr);
        Compiler compiler (sr);
        const auto& P = *c.get ("project");
        for (int i = 0; i < numTracks; ++i) e.setSound (i, compiler.sound (i, P.get ("sounds")->arr[(size_t) i], find).release());
        e.setSound (-1, compiler.sound (-1, *P.get ("master"), find).release());
        for (int i = 0; i < numPatterns; ++i) e.setPattern (i, Compiler::pattern (P.get ("patterns")->arr[(size_t) i]).release());
        e.setGlobal (Compiler::global (P), true);

        const auto& messages = c.get ("messages")->arr;
        size_t q = 0;
        std::vector<float> out ((size_t) blocks * BS * 2);

        for (int b = 0; b < blocks; ++b)
        {
            while (q < messages.size() && messages[q].arr[0].num <= b) applyMessage (e, compiler, find, messages[q++].arr[1]);
            float* const o = out.data() + (size_t) b * BS * 2;
            const auto t0 = std::chrono::steady_clock::now();
            e.process (nullptr, nullptr, o, o + BS, BS);
            const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
            r.ms += ms; r.worstMs = std::max (r.worstMs, ms);
        }

        for (size_t i = 0; i < out.size(); ++i) r.d.add (out[i], ref[i], (long long) (i / (BS * 2) * BS + i % BS));
        if (! writeTo.empty()) { std::ofstream f (writeTo + "/" + r.name + ".mine.f32", std::ios::binary); f.write ((const char*) out.data(), (std::streamsize) (out.size() * 4)); }
        return r;
    }
}

/** El análisis de un audio nuevo (GrilloAnalysis.cpp) contra el de la página (make_analysis.js). */
static int compareAnalysis (const std::string& dir)
{
    json::Value list;
    if (! json::parse (readText (dir + "/analysis.json"), list) || ! list.isArray()) { std::printf ("no se puede leer analysis.json\n"); return 2; }
    int bad = 0;
    double worst = 0, maxMs = 0;
    std::string worstName;

    for (auto& s : list.arr)
    {
        const auto id = s.stringOr ("id", "");
        const auto data = readFloats (dir + "/" + id + ".smp");
        const auto n = (size_t) s.numberOr ("n", 0);
        Sample smp;
        smp.sampleRate = s.numberOr ("sr", 48000);
        smp.left.assign (data.begin(), data.begin() + (long long) n);
        if (s.boolOr ("stereo", false)) smp.right.assign (data.begin() + (long long) n, data.begin() + (long long) (2 * n));

        const auto t0 = std::chrono::steady_clock::now();
        const auto a = analyseForLibrary (smp);
        maxMs = std::max (maxMs, std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count());
        bool ok = true;

        const auto same = [&] (const std::string& what, double mine, double original)
        {
            const double d = std::abs (mine - original) / std::max (1.0, std::abs (original));
            if (d > worst) { worst = d; worstName = id + " " + what; }
            if (! (d < 1e-6)) { ok = false; std::printf ("  %s, %s: C++ %.9g, original %.9g\n", id.c_str(), what.c_str(), mine, original); }
        };

        same ("bpm", a.bpm, s.numberOr ("bpm", 0));
        same ("root", a.root, s.numberOr ("root", 0));
        same ("cents", a.cents, s.numberOr ("cents", 0));
        const auto* key = s.get ("key");
        const bool hasKey = key != nullptr && key->isObject();
        same ("tonalidad", a.keyRoot, hasKey ? key->numberOr ("root", 0) : -1);
        if (hasKey) { same ("menor", a.keyMinor, key->boolOr ("minor", false)); same ("seguridad", a.keyConfidence, key->numberOr ("conf", 0)); }

        const auto compareList = [&] (const std::string& what, const auto& mine)
        {
            const auto& original = s.get (what.c_str())->arr;
            same (what + " (cantidad)", (double) mine.size(), (double) original.size());
            for (size_t i = 0; i < std::min (mine.size(), original.size()); ++i) same (what, mine[i], original[i].num);
        };

        compareList ("slices", a.slices);
        compareList ("mini", a.mini);
        const auto& f = *s.get ("feat");
        for (auto& [what, x] : std::map<std::string, double> { { "dur", a.dur }, { "rms", a.rms }, { "peak", a.peak }, { "centroid", a.centroid }, { "flatness", a.flatness },
                                                               { "zcr", a.zcr }, { "attack", a.attack }, { "mx", a.mx }, { "my", a.my } })
            same (what, x, f.numberOr (what.c_str(), -1));
        if (a.category != f.stringOr ("cat", "")) { ok = false; std::printf ("  %s: categoría %s, original %s\n", id.c_str(), a.category.c_str(), f.stringOr ("cat", "").c_str()); }
        if (! ok) ++bad;
    }

    std::printf ("%d audios analizados · %d distintos · mayor diferencia %.2g (%s) · máximo %.0f ms\n", (int) list.arr.size(), bad, worst, worstName.c_str(), maxMs);
    return bad == 0 ? 0 : 1;
}

int main (int argc, char** argv)
{
    if (argc > 2 && std::string (argv[1]) == "--analisis") return compareAnalysis (argv[2]);
    if (argc < 2) { std::printf ("uso: grillo_compare <carpeta> [umbral dB] [filtro]\n"); return 2; }
    const std::string dir = argv[1], filter = argc > 3 ? argv[3] : "";
    const double limitDb = argc > 2 ? std::atof (argv[2]) : -80.0;
    int bad = 0;

    // Muestras: el análisis (tabla de ondas y armónicos) y la fábrica también se comparan
    std::map<std::string, std::shared_ptr<Sample>> samples;
    json::Value list;
    if (! json::parse (readText (dir + "/samples.json"), list)) { std::printf ("no se puede leer samples.json\n"); return 2; }
    const auto factory = makeFactorySamples();
    double worstWave = -400, worstFactory = -400;

    for (auto& s : list.arr)
    {
        const auto id = s.stringOr ("id", "");
        const auto data = readFloats (dir + "/sample_" + id + ".f32");
        const auto n = (size_t) s.numberOr ("n", 0), frames = (size_t) s.numberOr ("frames", 0);
        const bool stereo = s.boolOr ("stereo", false);
        auto smp = std::make_shared<Sample>();
        smp->id = id; smp->sampleRate = s.numberOr ("sr", 48000);
        smp->left.assign (data.begin(), data.begin() + (long long) n);
        if (stereo) smp->right.assign (data.begin() + (long long) n, data.begin() + (long long) (2 * n));
        analyse (*smp);

        const float* const wave = data.data() + (stereo ? 2 * n : n), *const part = wave + frames * WT_LV * WT_S;
        Difference d;
        if ((size_t) smp->waveFrames != frames) { std::printf ("%s: %d posiciones de onda en vez de %zu\n", id.c_str(), smp->waveFrames, frames); ++bad; }
        else
        {
            for (size_t i = 0; i < smp->wave.size(); ++i) d.add (smp->wave[i], wave[i], (long long) i);
            for (size_t i = 0; i < smp->partials.size(); ++i) d.add (smp->partials[i], part[i], (long long) i);
            worstWave = std::max (worstWave, d.db());
            if (d.db() > limitDb) { ++bad; std::printf ("%-10s tabla de ondas: %.1f dB\n", id.c_str(), d.db()); }
        }

        for (auto& f : factory)
            if (id == f.key)
            {
                Difference df;
                if (f.left.size() != n || f.right.empty() == stereo) { ++bad; std::printf ("%s: largo o canales distintos\n", f.key); continue; }
                for (size_t i = 0; i < n; ++i) df.add (f.left[i], data[i], (long long) i);
                if (stereo) for (size_t i = 0; i < n; ++i) df.add (f.right[i], data[n + i], (long long) i);
                worstFactory = std::max (worstFactory, df.db());
                if (df.db() > limitDb) { ++bad; std::printf ("%-10s muestra de fábrica: %.1f dB\n", f.key, df.db()); }
            }

        samples[id] = smp;
    }

    std::printf ("%zu muestras · tablas de ondas: peor %.1f dB · fábrica: peor %.1f dB\n", samples.size(), worstWave, worstFactory);
    const Compiler::SampleFinder find = [&] (const std::string& id) -> SamplePtr { const auto it = samples.find (id); return it != samples.end() ? it->second : nullptr; };

    json::Value cases;
    if (! json::parse (readText (dir + "/cases.json"), cases) || ! cases.isArray()) { std::printf ("no se puede leer cases.json\n"); return 2; }

    std::vector<Result> results;
    std::mutex lock;
    std::atomic<size_t> next { 0 };
    std::vector<std::thread> threads;

    for (unsigned k = 0; k < std::max (1u, std::min (10u, std::thread::hardware_concurrency() / 2)); ++k)
        threads.emplace_back ([&]
        {
            for (size_t i; (i = next++) < cases.arr.size();)
            {
                if (cases.arr[i].stringOr ("name", "").find (filter) == std::string::npos) continue;
                auto r = runCase (cases.arr[i], dir, find, filter.empty() ? "" : dir);
                const std::lock_guard g (lock);
                results.push_back (std::move (r));
            }
        });

    for (auto& t : threads) t.join();
    std::sort (results.begin(), results.end(), [] (const Result& a, const Result& b) { return a.d.db() > b.d.db(); });

    double ms = 0, js = 0, seconds = 0;
    for (auto& r : results)
    {
        ms += r.ms; js += r.jsMs; seconds += r.seconds;
        if (r.d.db() <= limitDb && filter.empty()) continue;
        if (r.d.db() > limitDb) ++bad;
        std::printf ("%-26s peor %7.1f dB · media %7.1f dB · pico %.3f · primera mala en %.3f s · peor en %.3f s · CPU %.2f %%, bloque más lento %.2f ms de %.2f %s\n", r.name.c_str(), r.d.db(), r.d.rmsDb(), r.d.peak,
                     r.d.firstBad < 0 ? -1.0 : (double) r.d.firstBad / r.sr, (double) r.d.at / r.sr, r.ms / (r.seconds * 10), r.worstMs, BS * 1000 / r.sr, r.errors.c_str());
    }

    std::printf ("\n%zu casos (%.0f s de audio) · %d por encima de %.0f dB · peor %.1f dB · C++ %.2f %% de un núcleo, original %.2f %%\n",
                 results.size(), seconds, bad, limitDb, results.empty() ? 0.0 : results.front().d.db(), ms / (seconds * 10), js / (seconds * 10));
    return bad == 0 ? 0 : 1;
}
