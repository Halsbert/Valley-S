// El motor de ORIGIN suelto, sin abrir Valley: toca lo que diga un archivo de trabajos y guarda el audio en crudo
// (float32 estéreo), igual que `--origin-probe`. Las cuentas las hace Tests/Origin/medir_motor.py.
//     Origin_motor_test trabajos.json carpeta
#include "../../Source/Engine/Origin2/OriginVariation.h"
#include "choc/audio/choc_AudioFileFormat_FLAC.h"
#include "choc/text/choc_JSON.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>

using namespace valley::origin2;

#ifdef VALLEY_RTSAN
extern "C" void __rtsan_realtime_enter();
extern "C" void __rtsan_realtime_exit();
#else
static void __rtsan_realtime_enter() {}
static void __rtsan_realtime_exit() {}
#endif

template <class V> static double number (const V& v, const char* key, double fallback)
{
    return v.hasObjectMember (key) ? v[key].template getWithDefault<double> (fallback) : fallback;
}

/** Un efecto de fuera de mentira, con las cuentas justas para comprobar la cadena: qué hace, cuánto retrasa y por dónde le dicen que va el bloque. */
struct Toy final : Guest
{
    std::string kind;
    float value = 1, extra = 0;             // extra: lo que le suma la matriz
    int late = 0, at = 0, echo = 0, lost = 0, restarts = 0, quiet = 4800;
    std::vector<float> wait[2], tape[2];
    static inline int from = 0, to = 0;     // el trozo del bloque que se está pidiendo

    void process (float* L, float* R, int n, int here) override
    {
        if (here < from || here + n > to) ++lost;
        from = std::max (from, here);
        float* ch[] = { L, R };
        const float v = value + extra;
        for (int i = 0; i < n; ++i, ++at)
            for (int c = 0; c < 2; ++c)
            {
                float x = ch[c][i], y = x;
                if (kind == "gain")     y = v * x;
                if (kind == "add")      y = x + v;
                if (kind == "clip")     y = std::tanh (v * x);
                if (kind == "broken")   y = (at / 4800) % 2 == 1 ? std::nanf ("") : x;
                if (kind == "echo")     { auto& t = tape[c][(size_t) (at % echo)]; y = x + t; t = v * y; }
                if (late > 0) std::swap (y, wait[c][(size_t) (at % late)]);
                ch[c][i] = y;
            }
    }
    int rest() const override   { return quiet; }
    void restart() override     { ++restarts; for (int c = 0; c < 2; ++c) { std::fill (wait[c].begin(), wait[c].end(), 0.0f); std::fill (tape[c].begin(), tape[c].end(), 0.0f); } }
};
struct Toys final : GuestList
{
    std::array<std::shared_ptr<Toy>, numInserts> own;
    std::array<int, numGuestKnobs> knobs {};
    void move (int t, float offset) override    { if (auto& toy = own[(size_t) knobs[(size_t) t]]) toy->extra = offset; }
};
/** [{"insert": 0, "kind": "gain", "value": 0.5, "latency": 100, "rest": 4800}, …]. Lo que siga igual que en `before` es el mismo efecto, no otro. */
template <class V> static std::unique_ptr<Toys> makeToys (const V& list, const Toys* before)
{
    auto toys = std::make_unique<Toys>();
    for (uint32_t i = 0; i < list.size(); ++i)
    {
        const auto t = list[i];
        const auto place = (size_t) number (t, "insert", i);
        const std::string kind (t["kind"].getString());
        if (before != nullptr && before->own[place] != nullptr && number (t, "same", 0) > 0) toys->own[place] = before->own[place];
        else
        {
            auto toy = std::make_shared<Toy>();
            toy->kind = kind;
            toy->value = (float) number (t, "value", 1);
            toy->late = (int) number (t, "latency", 0);
            toy->echo = (int) number (t, "echo", 4800);
            toy->quiet = (int) number (t, "rest", 4800);
            for (int c = 0; c < 2; ++c) { toy->wait[c].assign ((size_t) toy->late, 0.0f); toy->tape[c].assign ((size_t) toy->echo, 0.0f); }
            toys->own[place] = toy;
        }
        toys->guests[place] = toys->own[place].get();
        toys->latency[place] = toys->own[place]->late;
        for (int k = 0; k < numGuestKnobs; ++k) if ((int) number (t, "knob", -1) == k) toys->knobs[(size_t) k] = (int) place;
    }
    toys->fit();
    return toys;
}

int main (int argc, char** argv)
{
    if (argc < 3) return std::cerr << "Origin_motor_test trabajos.json carpeta\n", 2;
    std::ifstream in (argv[1]);
    std::stringstream text;
    text << in.rdbuf();
    const auto root = choc::json::parse (text.str());
    const std::string folder = std::string (argv[2]) + "/";
    std::ofstream report (folder + "resultado.jsonl");

    // Las grabaciones de fábrica, de su carpeta
    Textures::setRecordings ([] (const std::string& id, std::vector<float>& l, std::vector<float>& r, double& rate)
    {
        const auto file = std::filesystem::path (__FILE__).parent_path() / ".." / ".." / "Resources" / "Origin" / "Samples" / (id + ".flac");
        choc::audio::FLACAudioFileFormat<false> flac;
        auto reader = std::filesystem::exists (file) ? flac.createReader (file) : nullptr;
        if (reader == nullptr) { std::cerr << "No se lee " << file << "\n"; return false; }
        const auto& about = reader->getProperties();
        choc::buffer::ChannelArrayBuffer<float> audio (about.numChannels, (choc::buffer::FrameCount) about.numFrames);
        if (! reader->readFrames (0, audio.getView())) return false;
        rate = about.sampleRate;
        l.resize ((size_t) about.numFrames); r.resize (l.size());
        for (size_t i = 0; i < l.size(); ++i) { l[i] = audio.getSample (0, (choc::buffer::FrameCount) i); r[i] = audio.getSample (about.numChannels > 1 ? 1 : 0, (choc::buffer::FrameCount) i); }
        return true;
    });

    Factory factory;
    auto engine = std::make_unique<Engine>();
    std::vector<float> start;
    for (auto& p : params()) start.push_back (p.def);

    const auto jobs = root["jobs"];
    for (uint32_t j = 0; j < jobs.size(); ++j)
    {
        const auto job = jobs[j];
        const std::string name (job["name"].getString());
        const double rate = number (job, "rate", 48000), bpm = number (job, "bpm", 120), seconds = number (job, "seconds", 1);
        const int block = (int) number (job, "block", 128), total = (int) std::lround (seconds * rate);
        const bool playing = number (job, "playing", 0) > 0;

        engine->setOversampling ((int) number (job, "over", 2));
        engine->dropGuests();
        engine->prepare (rate);
        // Los efectos de fuera: "guests": [makeToys], y "guestMoves": [[segundos, [makeToys]], …] para cambiarlos sonando
        std::vector<std::unique_ptr<Toys>> lists;
        struct Relay { int at; Toys* list; };
        std::vector<Relay> relays;
        if (job.hasObjectMember ("guests")) { lists.push_back (makeToys (job["guests"], nullptr)); engine->setGuests (lists.back().get()); }
        if (job.hasObjectMember ("guestMoves"))
            for (uint32_t i = 0; i < job["guestMoves"].size(); ++i)
            {
                lists.push_back (makeToys (job["guestMoves"][i][1], lists.empty() ? nullptr : lists.back().get()));
                relays.push_back ({ (int) std::lround (job["guestMoves"][i][0].getWithDefault<double> (0) * rate), lists.back().get() });
            }
        size_t nextRelay = 0;
        for (int o = 0; o < numOscs; ++o) { engine->setTable (o, factory.get (0).get()); engine->setTexture (o, Textures::get (0).get()); }
        Sound sound;
        sound.textures.fill (Textures::get (0).get());

        auto now = start, target = start;
        std::vector<int> left (now.size(), 0);
        std::vector<float> step (now.size(), 0.0f);
        std::array<int, numFilters> switched;                   // cuándo ha cambiado de modelo cada filtro: su Morph va en seco, como en Origin2::process
        switched.fill (-1000000);
        int playhead = 0;
        const auto set = [&] (const std::string& id, double value, bool sudden)
        {
            if (id.rfind ("table", 0) == 0)   { engine->setTable (id.back() - 'A', factory.get ((int) value).get()); sound.tables[(size_t) (id.back() - 'A')] = (int) value; return; }
            if (id.rfind ("texture", 0) == 0) { engine->setTexture (id.back() - 'A', Textures::get ((int) value).get()); sound.textures[(size_t) (id.back() - 'A')] = Textures::get ((int) value).get(); return; }
            const int i = indexOf (id);
            if (i < 0) { std::cout << "  no existe el parámetro " << id << std::endl; return; }
            target[(size_t) i] = (float) value;
            const auto shown = params()[(size_t) i].shown;
            for (int f = 0; f < numFilters; ++f)
            {
                if (i == flt (f, fltModel)) switched[(size_t) f] = playhead;
                if (i == flt (f, fltMorph) && playhead - switched[(size_t) f] < (int) (0.04 * rate)) sudden = true;
            }
            const bool jumps = sudden || shown == Shown::choice || shown == Shown::toggle || shown == Shown::count || shown == Shown::steps;       // los que van de uno en uno, en seco
            left[(size_t) i] = jumps ? 0 : std::max (1, (int) (0.03 * rate) / 32);       // como fx::Effect: 30 ms, cada 32 muestras
            step[(size_t) i] = jumps ? 0 : ((float) value - now[(size_t) i]) / (float) left[(size_t) i];
            if (jumps) now[(size_t) i] = (float) value;
        };
        if (job.hasObjectMember ("set"))
        {
            const auto values = job["set"];
            for (uint32_t i = 0; i < values.size(); ++i)
            {
                const auto member = values.getObjectMemberAt (i);
                set (member.name, member.value.getWithDefault<double> (0), true);
            }
        }

        // Sin tocar nada: la tabla de los modelos de filtro ("models"), en modelos.jsonl, y la curva que dibuja la ventana para el filtro 1 en esas frecuencias ("curve"), en curvas.jsonl
        if (job.hasObjectMember ("models"))
        {
            std::ofstream list (folder + "modelos.jsonl");
            for (int m = 0; m < numFilterModels; ++m) list << describeModel (m) << "\n";
            continue;
        }
        if (job.hasObjectMember ("curve"))
        {
            std::ofstream list (folder + "curvas.jsonl", j == 0 ? std::ios::trunc : std::ios::app);
            auto d = FilterDrawing::initial();
            if (job.hasObjectMember ("filters")) d.read (std::string (job["filters"][0].getString()));
            const Chain::Curve curve ((int) now[filterModel], pitchToHz (now[filterCutoff]), 0.01f * now[filterRes], 0.01f * now[filterMix], 0.01f * now[filterMorph], &d);
            list << "{\"name\": \"" << name << "\", \"dB\": [";
            for (uint32_t i = 0; i < job["curve"].size(); ++i)
                list << (i == 0 ? "" : ", ") << curve.at (job["curve"][i].getWithDefault<float> (0));
            list << "]}\n";
            continue;
        }

        // Los LFO dibujados: "draw": { "1": [32 puntos de −1 a 1] }, o su texto («# −1 0 1000 0 …»)
        for (int l = 0; l < numLfos; ++l)
        {
            const auto key = std::to_string (l + 1);
            LfoCurve c;
            std::string text = "0";
            for (int i = 1; i < 32; ++i) text += " 0";
            if (job.hasObjectMember ("draw") && job["draw"].hasObjectMember (key))
            {
                const auto given = job["draw"][key];
                if (given.isString()) text = std::string (given.getString());
                else
                {
                    text.clear();
                    for (uint32_t i = 0; i < 32; ++i) text += " " + std::to_string (std::lround (given[i].getWithDefault<double> (0) * 1000.0));
                }
            }
            if (! c.read (text)) std::printf ("no existe la forma %s\n", text.c_str());
            engine->setCurve (l, c);
            sound.curves[(size_t) l] = c;
        }

        // Los filtros dibujados: "filters": ["2 1500 2000 3500 -3000 1 …", "…"] (FilterDrawing::text)
        for (int f = 0; f < numFilters; ++f)
        {
            auto d = FilterDrawing::initial();
            if (job.hasObjectMember ("filters") && f < (int) job["filters"].size() && ! d.read (std::string (job["filters"][(uint32_t) f].getString()))) std::printf ("no existe ese filtro dibujado\n");
            engine->setDrawing (f, d);
            sound.drawings[(size_t) f] = d;
        }

        // Una variación del sonido puesto: "variation": { "seed": 7, "amount": 30, "locks": 112 }. Lo que ha cambiado, en variaciones.jsonl
        if (job.hasObjectMember ("variation"))
        {
            const auto wanted = job["variation"];
            std::copy (now.begin(), now.end(), sound.params.begin());
            const auto t = std::chrono::steady_clock::now();
            const auto varied = variation (sound, { (uint32_t) number (wanted, "seed", 1), (float) number (wanted, "amount", 30), (unsigned) number (wanted, "locks", lockSub | lockTuning | lockLevel) });
            const double took = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t).count();
            std::ofstream list (folder + "variaciones.jsonl", j == 0 ? std::ios::trunc : std::ios::app);
            list << "{\"name\": \"" << name << "\", \"ms\": " << took << ", \"changed\": {";
            bool first = true;
            for (size_t i = 0; i < now.size(); ++i)
                if (varied.params[i] != now[i])
                {
                    list << (first ? "" : ", ") << "\"" << params()[i].id << "\": " << varied.params[i];
                    first = false;
                    set (params()[i].id, varied.params[i], true);
                }
            for (int o = 0; o < numOscs; ++o)
                if (varied.tables[(size_t) o] != sound.tables[(size_t) o])
                {
                    list << (first ? "" : ", ") << "\"table" << (char) ('A' + o) << "\": " << varied.tables[(size_t) o];
                    first = false;
                    engine->setTable (o, factory.get (varied.tables[(size_t) o]).get());
                }
            list << "}}\n";
        }
        // La canción: "song": [[segundos, negra, bpm], …], para saltos, bucles y cambios de tempo
        struct Jump { int at; double beat, bpm; };
        std::vector<Jump> song { { 0, 0.0, bpm } };
        if (job.hasObjectMember ("song"))
        {
            song.clear();
            for (uint32_t i = 0; i < job["song"].size(); ++i)
                song.push_back ({ (int) std::lround (job["song"][i][0].getWithDefault<double> (0) * rate), job["song"][i][1].getWithDefault<double> (0), job["song"][i][2].getWithDefault<double> (0) });
        }

        struct Move { int at; std::string id; double value; };
        std::vector<Move> moves;
        if (job.hasObjectMember ("moves"))
            for (uint32_t i = 0; i < job["moves"].size(); ++i)
            {
                const auto m = job["moves"][i];
                moves.push_back ({ (int) std::lround (m[0].getWithDefault<double> (0) * rate), std::string (m[1].getString()), m[2].getWithDefault<double> (0) });
            }
        std::vector<Midi> midi;
        if (job.hasObjectMember ("midi"))
            for (uint32_t i = 0; i < job["midi"].size(); ++i)
            {
                const auto e = job["midi"][i];
                const uint8_t bytes[] = { (uint8_t) e[1].getWithDefault<int> (0), (uint8_t) e[2].getWithDefault<int> (0), (uint8_t) e[3].getWithDefault<int> (0) };
                if (Midi m; Midi::read (bytes, 3, (int) std::lround (e[0].getWithDefault<double> (0) * rate), m)) midi.push_back (m);
            }

        std::vector<float> L ((size_t) total + 1, 0.0f), R = L;
        std::vector<double> times;
        times.reserve ((size_t) (total / block) + 1);
        size_t nextMidi = 0, nextMove = 0;
        for (int pos = 0; pos < total; pos += block)
        {
            const int n = std::min (block, total - pos);
            playhead = pos;
            for (; nextMove < moves.size() && moves[nextMove].at <= pos; ++nextMove) set (moves[nextMove].id, moves[nextMove].value, false);
            const auto before = std::chrono::steady_clock::now();
            __rtsan_realtime_enter();
            for (; nextRelay < relays.size() && relays[nextRelay].at <= pos; ++nextRelay) engine->setGuests (relays[nextRelay].list);
            engine->setPlace (0);
            for (int done = 0; done < n;)
            {
                const bool moving = std::any_of (left.begin(), left.end(), [] (int c) { return c > 0; });
                const int chunk = moving ? std::min (32, n - done) : n - done;
                for (size_t i = 0; moving && i < now.size(); ++i)
                    if (left[i] > 0) now[i] = --left[i] == 0 ? target[i] : now[i] + step[i];
                for (int from = 0; from < chunk;)
                {
                    const int here = pos + done + from;
                    for (; nextMidi < midi.size() && midi[nextMidi].position <= here; ++nextMidi) engine->handle (midi[nextMidi], now.data());
                    int m = nextMidi < midi.size() ? std::min (chunk - from, midi[nextMidi].position - here) : chunk - from;
                    const Jump* part = &song.front();
                    for (auto& s : song)
                        if (s.at <= here) part = &s;
                        else { m = std::min (m, s.at - here); break; }
                    Toy::from = done + from;
                    Toy::to = Toy::from + m;
                    engine->render (L.data() + here, R.data() + here, m, now.data(), { part->bpm, part->beat + (here - part->at) / rate * part->bpm / 60.0, playing });
                    from += m;
                }
                done += chunk;
            }
            __rtsan_realtime_exit();
            times.push_back (std::chrono::duration<double> (std::chrono::steady_clock::now() - before).count());
        }

        if (number (job, "timing", 0) == 0)
        {
            std::vector<float> both ((size_t) total * 2);
            for (size_t i = 0; i < (size_t) total; ++i) { both[i * 2] = L[i]; both[i * 2 + 1] = R[i]; }
            std::ofstream (folder + name + ".f32", std::ios::binary).write ((const char*) both.data(), (std::streamsize) (both.size() * sizeof (float)));
        }
        const auto skip = std::min (times.size() / 2, (size_t) (number (job, "warm", 0.1) * rate / block));
        times.erase (times.begin(), times.begin() + (std::ptrdiff_t) skip);
        double sum = 0;
        for (auto t : times) sum += t;
        const double mean = sum / (double) times.size();
        std::sort (times.begin(), times.end());
        const auto at = [&times] (double q) { return times[(size_t) std::min ((double) times.size() - 1.0, q * (double) times.size())]; };
        report << "{\"name\": \"" << name << "\", \"mean\": " << mean << ", \"median\": " << at (0.5) << ", \"p99\": " << at (0.99) << ", \"max\": " << times.back();
        if (! lists.empty())
        {
            // Las listas que ya no usa (se podrían borrar), y si alguno de los de fuera ha perdido el hilo de por dónde va el bloque
            int freed = 0, lost = 0, restarts = 0;
            for (auto& l : lists) { freed += engine->usesGuests (l.get()) ? 0 : 1; for (auto& t : l->own) if (t != nullptr) { lost += t->lost; restarts += t->restarts; } }
            report << ", \"lists\": " << lists.size() << ", \"freed\": " << freed << ", \"lost\": " << lost << ", \"restarts\": " << restarts;
            engine->dropGuests();
        }
        report << "}\n";
    }
    std::cout << "ORIGIN_PROBE" << std::endl;
}
