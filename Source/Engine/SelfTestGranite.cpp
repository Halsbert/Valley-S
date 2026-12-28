// Autopruebas de Granite: los parámetros de Granulator III, que cada uno haga lo suyo (medido, no de oído), que no haya
// clics ni valores raros, que suene igual con cualquier bloque, y la muestra: guardar, deshacer y capturar.
#include "SelfTestArrange.h"
#include "Granite/Granite.h"
#include "Kick/KickSamples.h"
#include "VirtualDevice.h"

#include <complex>
#include <set>

namespace valley
{
namespace
{
    using namespace granite;
    constexpr double rate = 48000.0, c3 = 261.6255653, twoPi = juce::MathConstants<double>::twoPi;
    using Audio = juce::AudioBuffer<float>;
    using Values = std::array<float, numParams>;

    Values defaults()
    {
        Values v {};
        const auto specs = makeSpecs();
        for (int i = 0; i < numParams; ++i) v[(size_t) i] = specs[(size_t) i].def;
        return v;
    }
    /** Sin nada que coloree: volumen a 0 dB, sin filtro y sin que Vel cuente. */
    Values plain()
    {
        auto v = defaults();
        v[volume] = 0; v[fltOn] = 0; v[modIndex (volume, vel)] = 0; v[env1A] = 0.1f; v[lfoAmt] = 0;
        return v;
    }

    std::unique_ptr<Sound> tone (double hz, double seconds, bool stereo = false)
    {
        std::vector<float> l ((size_t) (seconds * rate)), r;
        for (size_t i = 0; i < l.size(); ++i) l[i] = (float) std::sin (twoPi * hz * (double) i / rate);
        if (stereo) r = l;
        return Sound::make (l, r, rate);
    }
    /** Algo que no se repite: así se nota si un grano empieza donde no debe. */
    std::unique_ptr<Sound> noise (double seconds)
    {
        juce::Random rng (11);
        std::vector<float> l ((size_t) (seconds * rate)), r (l.size());
        float a = 0, b = 0;
        for (size_t i = 0; i < l.size(); ++i) { a += 0.25f * (rng.nextFloat() - 0.5f - a); b += 0.25f * (rng.nextFloat() - 0.5f - b); l[i] = a; r[i] = b; }
        return Sound::make (l, r, rate);
    }

    struct Event { double at; Midi midi; };
    Event on (double at, int note, float velocity = 1.0f, int channel = 1)     { return { at, { Midi::noteOn, 0, channel, note, velocity } }; }
    Event off (double at, int note, int channel = 1)                            { return { at, { Midi::noteOff, 0, channel, note, 0 } }; }

    Audio run (Engine& e, const Values& v, const std::vector<Event>& events, double seconds, int block = 512, double bpm = 120.0, std::function<void (int)> each = {})
    {
        Audio b (2, (int) (seconds * rate));
        b.clear();
        size_t next = 0;
        for (int pos = 0; pos < b.getNumSamples();)
        {
            while (next < events.size() && (int) (events[next].at * rate) <= pos) e.handle (events[next++].midi, v.data());
            int until = std::min (b.getNumSamples(), (pos / block + 1) * block);
            if (next < events.size()) until = std::min (until, (int) (events[next].at * rate));
            e.render (b.getWritePointer (0, pos), b.getWritePointer (1, pos), until - pos, v.data(), bpm);
            pos = until;
            if (each) each (pos);
        }
        return b;
    }
    Audio play (const Sound& s, const Values& v, const std::vector<Event>& events, double seconds, int block = 512, double bpm = 120.0)
    {
        auto e = std::make_unique<Engine>();
        e->prepare (rate);
        e->setSound (&s);
        return run (*e, v, events, seconds, block, bpm);
    }

    double level (const Audio& b, double from, double to, int c = 0)            { return b.getRMSLevel (c, (int) (from * rate), (int) ((to - from) * rate)); }
    double dB (double x)                                                        { return 20.0 * std::log10 (std::max (1.0e-9, x)); }
    double difference (const Audio& a, const Audio& b)
    {
        double m = 0;
        for (int c = 0; c < 2; ++c) for (int i = 0; i < std::min (a.getNumSamples(), b.getNumSamples()); ++i) m = std::max (m, (double) std::abs (a.getSample (c, i) - b.getSample (c, i)));
        return m;
    }
    double jump (const Audio& b, int from = 0)
    {
        double m = 0;
        for (int c = 0; c < 2; ++c) for (int i = std::max (1, from); i < b.getNumSamples(); ++i) m = std::max (m, (double) std::abs (b.getSample (c, i) - b.getSample (c, i - 1)));
        return m;
    }
    /** La frecuencia de un tono, por los cruces por cero. */
    double frequency (const Audio& b, double from, double to, int c = 0)
    {
        double first = -1, last = -1;
        int count = 0;
        for (int i = (int) (from * rate) + 1; i < (int) (to * rate); ++i)
        {
            const float x = b.getSample (c, i - 1), y = b.getSample (c, i);
            if (x < 0 && y >= 0) { last = i - 1 + x / (x - y); if (first < 0) first = last; else ++count; }
        }
        return count > 0 ? count * rate / (last - first) : 0;
    }
    /** La pista, exportada. */
    Audio render (te::AudioTrack& track, const juce::File& folder, double seconds)
    {
        const auto file = folder.getChildFile ("granite.wav");
        file.deleteFile();
        juce::WavAudioFormat wav;
        te::Renderer::Parameters p (track.edit);
        p.destFile = file;
        p.audioFormat = &wav;
        p.bitDepth = 32;
        p.sampleRateForAudio = rate;
        p.blockSizeForAudio = 512;
        p.time = { te::TimePosition(), te::TimePosition::fromSeconds (seconds) };
        p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { &track });
        p.usePlugins = true;
        p.useMasterPlugins = false;
        p.canRenderInMono = false;
        p.checkNodesForAudio = false;
        p.ditheringEnabled = false;
        te::Renderer::renderToFile ("granite", p);
        AudioPiece piece;
        clipaudio::readFile (file, piece);
        Audio b (2, piece.length());
        if (piece.length() > 0) { b.copyFrom (0, 0, piece.left.data(), piece.length()); b.copyFrom (1, 0, (piece.right.empty() ? piece.left : piece.right).data(), piece.length()); }
        return b;
    }

    double semitones (double hz, double from)     { return 12.0 * std::log2 (std::max (1.0e-6, hz) / from); }
}

void runGraniteTests (AudioEngine& audio, const juce::File& folder, const SelfTestCheck& check)
{
    std::cout << "  ..    Granite" << std::endl;
    const auto say = [&] (bool ok, const juce::String& what)    { check (ok, "Granite: " + what); };

    //--- Los parámetros
    {
        const auto specs = makeSpecs();
        juce::StringArray ids, names;
        for (auto& s : specs) { ids.addIfNotAlreadyThere (s.id); names.addIfNotAlreadyThere (s.name); }
        say ((int) specs.size() == numParams && ids.size() == numParams && names.size() == numParams,
             fmt ("%d parámetros: 11 mandos, %d moduladores y el resto, todos con su nombre", (int) numParams, countMods()));
    }

    const auto sine = tone (c3, 4.0), hiss = noise (4.0);

    //--- A velocidad normal y sin transponer, los granos tienen que recomponer la muestra
    for (int mode : { classic, loop })
    {
        auto v = plain();
        v[grainMode] = (float) mode;
        v[shape] = mode == loop ? 30.0f : 50.0f;
        const auto b = play (*hiss, v, { on (0.0, 60) }, 1.5);
        double worst = 0;
        for (int c = 0; c < 2; ++c)
            for (int i = (int) (0.2 * rate); i < b.getNumSamples(); ++i)
                worst = std::max (worst, (double) std::abs (b.getSample (c, i) - hiss->levels[0].data[c][(size_t) (i + Sound::pad)]));
        say (worst < 0.004, juce::String (mode == loop ? "Loop" : "Classic") + fmt (" a 1x recompone la muestra (error %.1f dB)", dB (worst)));
    }

    //--- Tono
    {
        auto v = plain();
        v[grainMode] = loop; v[grainSize] = 2000; v[shape] = 0; v[modIndex (transpose, notePB)] = 48;
        const auto pitch = [&] (const Values& x, std::vector<Event> e, int c = 0) { return semitones (frequency (play (*sine, x, e, 1.0), 0.2, 0.9, c), c3); };
        double worst = 0;
        for (int n : { 36, 48, 55, 60, 67, 72, 84 }) worst = std::max (worst, std::abs (pitch (v, { on (0, n) }) - (n - 60)));
        say (worst < 0.01, fmt ("las notas salen afinadas (lo peor, %.2f cents)", worst * 100));

        auto x = v; x[modIndex (transpose, key)] = 0;
        const double fixed = pitch (x, { on (0, 72) });
        x[transpose] = 7; x[tune] = 0.5f;
        const double tuned = pitch (x, { on (0, 72) });
        const double bent = pitch (v, { { 0.0, { Midi::bend, 0, 1, 0, 0.25f } }, on (0, 60) });
        x = v; x[spread] = 2;
        const double left = pitch (x, { on (0, 60) }), right = pitch (x, { on (0, 60) }, 1);
        say (std::abs (fixed) < 0.01 && std::abs (tuned - 7.5) < 0.01, "Transpose, Tune y Key 0 (todas las notas al mismo tono)");
        say (std::abs (bent - 12) < 0.02, "Note PB a 48 st: un cuarto de rueda, una octava");
        say (std::abs (left + 1) < 0.01 && std::abs (right - 1) < 0.01, fmt ("Spread 2 st: izquierda %.2f, derecha %.2f", left, right));

        // Dos octavas arriba, 8 kHz serían 32: no puede volver como otra nota
        const auto high = tone (8000.0, 4.0);
        const double alias = dB (level (play (*high, v, { on (0, 84) }, 1.0), 0.2, 0.9) * std::sqrt (2.0));
        say (alias < -60.0, fmt ("al subir dos octavas no aparecen notas falsas (%.0f dB)", alias));
    }

    //--- Grain Size con Key: con el tono fijo, el tamaño manda (el ejemplo de Henke: 3,822 ms)
    {
        auto v = plain();
        v[scan] = 0; v[position] = 20; v[grainSize] = 3.822f; v[modIndex (transpose, key)] = 0; v[modIndex (grainSize, key)] = 100;
        const auto period = [&] (int n)
        {
            const auto b = play (*hiss, v, { on (0, n) }, 0.6);
            const float* d = b.getReadPointer (0) + 9600;
            double best = -1; int at = 0;
            for (int lag = 20; lag < 260; ++lag) { double s = 0; for (int i = 0; i < 9600; ++i) s += d[i] * d[i + lag]; if (s > best * 1.0005) { best = s; at = lag; } }
            return rate / at;
        };
        const double low = period (60), up = period (72);
        say (std::abs (semitones (low, 2 * c3)) < 0.4 && std::abs (semitones (up, 4 * c3)) < 0.6, fmt ("Grain Size 3,822 ms con Key a 100: el tamaño hace la nota (%.0f y %.0f Hz)", low, up));
    }

    //--- Scan: se para en Distance, o vuelve; y Reverse
    {
        // Una muestra que sube de volumen: el nivel dice por dónde va
        std::vector<float> ramp ((size_t) (4 * rate));
        for (size_t i = 0; i < ramp.size(); ++i) ramp[i] = (float) (std::sin (twoPi * 1000.0 * (double) i / rate) * (double) i / (double) ramp.size());
        const auto s = Sound::make (ramp, {}, rate);
        const auto place = [&] (const Audio& b, double at) { return level (b, at - 0.05, at + 0.05) * std::sqrt (2.0); };
        auto v = plain();
        v[grainSize] = 20; v[grainMode] = loop; v[shape] = 30; v[position] = 20; v[scan] = 2; v[scanDistance] = 25; v[scanLoop] = 0;
        const auto stop = play (*s, v, { on (0, 60) }, 1.2);
        v[scanLoop] = 1;
        const auto back = play (*s, v, { on (0, 60) }, 1.2);
        say (std::abs (place (stop, 0.25) - 0.325) < 0.01 && std::abs (place (stop, 1.0) - 0.45) < 0.01, "Scan a 2x avanza y se para en Distance");
        say (std::abs (place (back, 0.75) - 0.325) < 0.01, "con Loop, al llegar vuelve a Position");
        v[modIndex (scan, key)] = 1; v[scanDistance] = 100; v[modIndex (transpose, key)] = 0; v[scan] = 0.5f;
        say (std::abs (place (play (*s, v, { on (0, 84) }, 0.6), 0.5) - 0.45) < 0.01, "Scan con Key: dos octavas arriba, cuatro veces más deprisa");

        v = plain();
        v[grainMode] = loop; v[grainSize] = 500; v[shape] = 0; v[scan] = 0; v[position] = 25; v[reverse] = 100;
        const auto b = play (*hiss, v, { on (0, 60) }, 0.5);
        double worst = 0;
        for (int i = 2400; i < 21600; ++i) worst = std::max (worst, (double) std::abs (b.getSample (0, i) - hiss->levels[0].data[0][(size_t) (Sound::pad + 48000 + 24024 - i)]));
        say (worst < 0.05, fmt ("Reverse al 100 %%: los granos van hacia atrás (error %.3f)", worst));
    }

    //--- Variation, Density y las formas
    {
        auto v = plain();
        v[grainMode] = cloud; v[density] = 20; v[scan] = 0; v[position] = 30; v[grainSize] = 100;
        auto e = std::make_unique<Engine>();
        auto view = std::make_unique<Display>();
        e->prepare (rate); e->setSound (hiss.get());
        double total = 0; int times = 0;
        const auto dense = run (*e, v, { on (0, 60) }, 2.0, 512, 120.0, [&] (int pos) { if (pos > 24000) { e->publish (*view); total += view->numGrains.load(); ++times; } });
        say (std::abs (total / times - 40.0) < 4.0 && dense.getMagnitude (0, dense.getNumSamples()) < 3.0f, fmt ("Cloud con Density 20: %.1f granos a la vez por lado", total / times / 2));

        v[variation] = 100; v[posVariation] = 500;
        float low = 1, high = 0;
        run (*e, v, { on (0, 60) }, 2.0, 512, 120.0, [&] (int pos) { if (pos > 24000) { e->publish (*view); for (int i = 0; i < view->numGrains.load(); ++i) { low = std::min (low, view->grains[(size_t) i].start.load()); high = std::max (high, view->grains[(size_t) i].start.load()); } } });
        say (low >= 0.2999f && high <= 0.4251f && high > 0.41f, fmt ("Variation de Position: siempre hacia delante, hasta 0,5 s (de %.3f a %.3f)", low, high));

        double sum = 0, shapes = 0;
        for (int i = 1; i < 500; ++i) sum = std::max (sum, std::abs (1.0 - Engine::window (classic, 0.5f, (float) i / 1000.0f, 4800) - Engine::window (classic, 0.5f, (float) i / 1000.0f + 0.5f, 4800)));
        for (int i = 1; i < 1000; ++i) shapes = std::max (shapes, (double) std::abs (Engine::window (classic, 0.1f, (float) i / 1000.0f, 4800) - Engine::window (classic, 0.9f, 1.0f - (float) i / 1000.0f, 4800)));
        say (sum < 1.0e-4 && shapes < 1.0e-4 && Engine::window (classic, 0.0f, 0.02f, 4800) > 0.85f && Engine::window (classic, 1.0f, 0.98f, 4800) > 0.85f,
             "Shape: de golpe seco a subida con corte, pasando por una redonda que suma 1");
    }

    //--- Envolventes
    {
        auto v = plain();
        v[grainMode] = loop; v[shape] = 30; v[env1A] = 200; v[env1D] = 300; v[env1S] = -12; v[env1R] = 400;
        const auto b = play (*sine, v, { on (0, 60), off (1.0, 60) }, 1.6);
        const auto at = [&] (double t) { return dB (level (b, t - 0.01, t + 0.01) * std::sqrt (2.0)); };
        say (std::abs (at (0.1) + 6.0) < 0.5 && std::abs (at (0.8) + 12.0) < 0.2 && at (1.2) < -18.0 && at (1.45) < -150.0,
             fmt ("Env 1: a mitad del ataque %.1f dB, sostiene a %.1f, y al soltar se apaga en su tiempo", at (0.1), at (0.8)));
        v[env1Key] = 100;
        const auto fast = play (*sine, v, { on (0, 72), off (1.0, 72) }, 1.6);
        say (level (fast, 1.21, 1.3) < 1.0e-6 && level (b, 1.21, 1.3) > 1.0e-3, "Key de la envolvente: una octava arriba, el doble de rápida");
    }

    //--- Filtro: cada tipo, contra su fórmula
    {
        const auto db = [&] (int type, double cutoff, double hz, double q, double width)
        {
            const auto one = [&] (int kind, double f, double k)
            {
                // El bilineal lleva cada frecuencia a tan(πf/sr)
                const double w = std::tan (juce::MathConstants<double>::pi * hz / rate) / std::tan (juce::MathConstants<double>::pi * f / rate);
                const std::complex<double> s (0, w), d = s * s + k * s + 1.0;
                return std::abs ((kind == 0 ? 1.0 : kind == 1 ? s * s : s * s + 1.0) / d);
            };
            static const int kinds[][2] = { { 0, -1 }, { 0, 0 }, { 0, 1 }, { 0, 2 }, { 2, -1 }, { 2, 2 }, { 1, 2 }, { 1, -1 }, { 1, 1 } };
            const bool fixed = type == lpHp || type == lpNotch;
            return dB (one (kinds[type][0], cutoff, 1.0 / q) * (kinds[type][1] < 0 ? 1.0 : one (kinds[type][1], cutoff * std::exp2 (width / 12.0), fixed ? 1.0 : 1.0 / q)));
        };
        double worst = 0;
        auto v = plain();
        v[grainMode] = loop; v[grainSize] = 2000; v[shape] = 0; v[fltOn] = 1; v[fltRes] = 3; v[fltWidth] = -13; v[modIndex (fltFreq, key)] = 0;
        for (int type = 0; type < numFilterTypes; ++type)
            for (float cut : { 90.0f, 200.0f, 330.0f, 800.0f })
            {
                v[fltType] = (float) type; v[fltFreq] = cut;
                const double heard = dB (level (play (*sine, v, { on (0, 60) }, 0.8), 0.4, 0.75) * std::sqrt (2.0)), wanted = db (type, cut, c3, 3, -13);
                worst = std::max (worst, std::abs (heard - wanted));
            }
        say (worst < 0.1, fmt ("los nueve filtros, como su fórmula (lo peor, %.3f dB)", worst));

        v[fltType] = lp24; v[fltFreq] = 1000; v[modIndex (fltFreq, key)] = 100;
        auto e = std::make_unique<Engine>(); auto view = std::make_unique<Display>();
        e->prepare (rate); e->setSound (sine.get());
        run (*e, v, { on (0, 72) }, 0.1); e->publish (*view);
        say (std::abs (view->cutoff.load() - 2000.0f) < 1.0f, "el filtro sigue al teclado con Key a 100");
    }

    //--- LFO: velocidad en Hz, en notas y en Ratio, estéreo y Quant
    {
        auto v = plain();
        v[lfoAmt] = 100; v[lfoPhaseMode] = 1; v[lfoFreq] = 2;
        auto e = std::make_unique<Engine>(); auto view = std::make_unique<Display>();
        const auto wave = [&] (const Values& x, double seconds, int note = 60)
        {
            std::vector<std::pair<float, float>> out;
            e->prepare (rate); e->setSound (sine.get());
            run (*e, x, { on (0, note) }, seconds, 48, 120.0, [&] (int) { e->publish (*view); out.push_back ({ view->lfoLeft.load(), view->lfoRight.load() }); });
            return out;                                         // un valor cada milisegundo
        };
        const auto turns = [] (const auto& w) { int n = 0; for (size_t i = 1; i < w.size(); ++i) n += w[i - 1].first < 0 && w[i].first >= 0 ? 1 : 0; return n; };
        const auto hz = wave (v, 2.05);
        v[lfoStereo] = 180;
        const auto opposite = wave (v, 1.0);
        v[lfoStereo] = 0; v[lfoMode] = note; v[lfoNote] = 0;
        const auto synced = wave (v, 1.01);
        v[lfoMode] = hertz; v[lfoQuant] = 50;
        std::set<float> steps, ramp;
        for (auto& p : wave (v, 1.0)) steps.insert (p.first + 0.0f);
        v[lfoShape] = up;
        for (auto& p : wave (v, 1.0)) ramp.insert (p.first + 0.0f);
        double apart = 0;
        for (auto& p : opposite) apart = std::max (apart, (double) std::abs (p.first + p.second));
        say (turns (hz) == 4 && turns (synced) == 8, fmt ("LFO: a 2 Hz, %d vueltas en 2 s; a 1/16 y 120 BPM, %d por segundo", turns (hz), turns (synced)));
        say (apart < 0.01, "Stereo a 180°: un lado, al revés que el otro");
        say (steps.size() == 5 && ramp.size() == 3, fmt ("Quant a 50: %d escalones en la seno y %d en la rampa, como en Granulator", (int) steps.size(), (int) ramp.size()));

        // En Ratio, el LFO va a la frecuencia de la nota: bandas a los lados del tono
        v = plain();
        v[grainMode] = loop; v[grainSize] = 2000; v[shape] = 0; v[lfoMode] = ratio; v[lfoRatio] = 1.5f; v[lfoAmt] = 100; v[modIndex (volume, lfo)] = 6;
        const auto fm = play (*sine, v, { on (0, 60) }, 1.2);
        const auto bin = [&] (double f) { double re = 0, im = 0; const int n = 38400; for (int i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos (twoPi * i / n), x = fm.getSample (0, 9600 + i) * w; re += x * std::cos (twoPi * f * i / rate); im += x * std::sin (twoPi * f * i / rate); } return dB (4.0 * std::hypot (re, im) / n); };
        say (bin (c3 * 2.5) > -16.0 && bin (c3 * 2.2) < -55.0, fmt ("LFO en Ratio 1,5: modula a la frecuencia de la nota (banda a %.1f dB)", bin (c3 * 2.5)));
    }

    //--- Voces, Mono y Glide, Hold
    {
        auto v = plain();
        v[grainMode] = loop; v[grainSize] = 2000; v[shape] = 0; v[env1R] = 50;
        auto e = std::make_unique<Engine>(); auto view = std::make_unique<Display>();
        const auto voicesAfter = [&] (const Values& x, const std::vector<Event>& ev, double seconds) { e->prepare (rate); e->setSound (sine.get()); auto b = run (*e, x, ev, seconds); e->publish (*view); return std::pair { view->numVoices.load(), b }; };
        std::vector<Event> many;
        for (int i = 0; i < 12; ++i) many.push_back (on (0.05 * i, 40 + 3 * i));
        const auto [count, crowd] = voicesAfter (v, many, 0.8);
        say (count == 8 && jump (crowd) < 0.7, fmt ("ocho voces: con doce notas quedan ocho y no hay clics (salto %.2f)", jump (crowd)));

        v[mono] = 1; v[glide] = 400;
        const auto [one, slide] = voicesAfter (v, { on (0, 60), on (0.3, 72) }, 1.6);
        const double before = semitones (frequency (slide, 0.1, 0.28), c3), middle = semitones (frequency (slide, 0.35, 0.40), c3), after = semitones (frequency (slide, 1.2, 1.5), c3);
        say (one == 1 && std::abs (before) < 0.05 && middle > 3 && middle < 11 && std::abs (after - 12) < 0.05, fmt ("Mono con Glide: una voz que va de 0 a 12 st (a mitad, %.1f)", middle));
        const auto back = voicesAfter (v, { on (0, 60), on (0.2, 72), off (0.4, 72) }, 1.8).second;
        say (std::abs (semitones (frequency (back, 1.4, 1.7), c3)) < 0.05, "Mono: al soltar vuelve a la tecla que sigue pulsada");

        v[mono] = 0; v[hold] = 1;
        const int held = voicesAfter (v, { on (0, 60), on (0.01, 64), off (0.1, 60), off (0.1, 64) }, 1.0).first;
        const int swapped = voicesAfter (v, { on (0, 60), on (0.01, 64), off (0.1, 60), off (0.1, 64), on (0.5, 67) }, 1.0).first;
        v[hold] = 0;
        const int let = voicesAfter (v, { on (0, 60), off (0.1, 60) }, 1.0).first;
        say (held == 2 && swapped == 1 && let == 0, "Hold: las notas siguen al soltar, y una nueva las cambia");

        // MPE: cada canal, lo suyo
        v[modIndex (transpose, notePB)] = 48;
        const auto mpe = voicesAfter (v, { on (0, 60, 1, 2), on (0, 60, 1, 3), { 0.01, { Midi::bend, 0, 3, 0, 0.5f } } }, 0.8).second;
        const auto alone = voicesAfter (v, { on (0, 60, 1, 2) }, 0.8).second;
        Audio rest (mpe); for (int c = 0; c < 2; ++c) rest.addFrom (c, 0, alone, c, 0, rest.getNumSamples(), -1.0f);
        say (std::abs (semitones (frequency (rest, 0.3, 0.7), c3) - 24) < 0.05, "MPE: la rueda de un canal solo mueve su nota");
    }

    //--- Todos los parámetros hacen algo, y cada modulador en su sitio
    {
        juce::StringArray dead;
        const auto specs = makeSpecs();
        const std::vector<Event> hand { { 0.0, { Midi::wheel, 0, 1, 0, 0.6f } }, { 0.0, { Midi::bend, 0, 1, 0, 0.4f } }, { 0.0, { Midi::slide, 0, 1, 0, 0.5f } }, { 0.0, { Midi::press, 0, 1, 0, 0.5f } },
                                        on (0.0, 67, 0.6f), on (0.12, 71, 0.8f), off (0.25, 71), off (0.3, 67) };
        for (int i = 0; i < numParams; ++i)
        {
            auto v = defaults();
            v[env2S] = -6; v[env1S] = -3; v[env1D] = 60; v[env1R] = 60; v[env2A] = 60; v[env2D] = 100; v[env2R] = 50; v[grainSize] = 40; v[variation] = 40; v[lfoFreq] = 6; v[fltFreq] = 2500; v[lfoPhaseMode] = 1; v[lfoAmt] = 60;
            v[modIndex (volume, lfo)] = 6; v[modIndex (transpose, env2)] = 3; v[modIndex (position, lfo)] = 10; v[position] = 20; v[scan] = 0.8f; v[scanDistance] = 6; v[fltWidth] = -9;
            if (i == density || i == pitchVariation) v[grainMode] = cloud;
            if (i == reverse) v[grainMode] = loop;
            if (i == lfoNote) v[lfoMode] = note;
            if (i == lfoRatio) v[lfoMode] = ratio;
            if (i == glide) v[mono] = 1;
            if (i == env1R || i == env1Key) v[env1R] = 200;
            const auto a = play (*hiss, v, hand, 0.5);
            const auto& s = specs[(size_t) i];
            v[(size_t) i] = s.unit == fx::Unit::choice || s.unit == fx::Unit::toggle ? (v[(size_t) i] < 0.5f ? 1.0f : 0.0f) : s.max - (s.max - v[(size_t) i]) * 0.55f;
            if (i == env1S || i == env2S) v[(size_t) i] = -20;
            if (i == lfoAmt || i == shape) v[(size_t) i] = 15;
            if (difference (a, play (*hiss, v, hand, 0.5)) < 1.0e-4) dead.add (s.name);
        }
        say (dead.isEmpty(), fmt ("los %d parámetros cambian el sonido", (int) numParams) + (dead.isEmpty() ? juce::String() : ": no lo hacen " + dead.joinIntoString (", ")));
    }

    //--- Igual con cualquier bloque, e igual dos veces
    {
        auto v = defaults();
        v[variation] = 60; v[modIndex (position, lfo)] = 30; v[modIndex (transpose, rnd)] = 2; v[spread] = 0.3f; v[lfoShape] = randomWalk; v[fltFreq] = 3000; v[grainMode] = cloud;
        const std::vector<Event> tune { on (0, 60, 0.7f), on (0.2031, 67, 0.5f), off (0.5007, 60), on (0.6, 55), off (0.9, 67) };
        const auto a = play (*hiss, v, tune, 1.2, 512), same = play (*hiss, v, tune, 1.2, 512), b = play (*hiss, v, tune, 1.2, 441), c = play (*hiss, v, tune, 1.2, 64);
        const double worst = std::max (difference (a, b), difference (a, c));
        say (difference (a, same) == 0 && worst < 1.0e-3, fmt ("dos veces, idéntico; con otro búfer, igual (%.0f dB)", dB (worst)));
    }

    //--- Al azar: nunca un valor raro
    {
        juce::Random rng (99);
        const auto specs = makeSpecs();
        bool fine = true;
        float loudest = 0;
        for (int round = 0; round < 60; ++round)
        {
            Values v {};
            for (int i = 0; i < numParams; ++i) { const auto& s = specs[(size_t) i]; const float x = rng.nextFloat(); v[(size_t) i] = s.min + (s.max - s.min) * (rng.nextInt (4) == 0 ? std::round (x) : x); if (s.unit == fx::Unit::choice || s.unit == fx::Unit::toggle || s.unit == fx::Unit::count) v[(size_t) i] = std::round (v[(size_t) i]); }
            v[volume] = -6; v[fltRes] = std::min (v[fltRes], 3.0f); v[grainSize] = std::exp (rng.nextFloat() * 6.9f) * 2;
            std::vector<Event> ev;
            for (int i = 0; i < 24; ++i) ev.push_back ({ i * 0.012, { (Midi::Type) rng.nextInt (10), 0, 1 + rng.nextInt (3), 24 + rng.nextInt (80), rng.nextFloat() * 2 - 1 } });
            for (auto& e : ev) if (e.midi.type != Midi::bend) e.midi.value = std::abs (e.midi.value);
            const auto b = play (round % 2 ? *hiss : *sine, v, ev, 0.3);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) fine = fine && std::isfinite (b.getSample (c, i));
            loudest = std::max (loudest, b.getMagnitude (0, b.getNumSamples()));
        }
        say (fine, fmt ("60 ajustes al azar con notas al azar: ningún valor raro (el más fuerte, %.0f dB)", dB (loudest)));
    }

    //--- Lo que cuesta: ocho voces con 20 granos por lado
    {
        auto v = defaults();
        v[grainMode] = cloud; v[density] = 20; v[grainSize] = 200; v[modIndex (fltFreq, lfo)] = 20; v[fltFreq] = 3000;
        std::vector<Event> chord;
        for (int i = 0; i < 8; ++i) chord.push_back (on (0, 48 + 4 * i));
        const auto full = juce::Time::getMillisecondCounterHiRes();
        play (*hiss, v, chord, 4.0);
        const double heavy = (juce::Time::getMillisecondCounterHiRes() - full) / 40.0;
        v[grainMode] = classic;
        const auto t = juce::Time::getMillisecondCounterHiRes();
        play (*hiss, v, chord, 4.0);
        const double light = (juce::Time::getMillisecondCounterHiRes() - t) / 40.0;
        say (heavy < 60.0, fmt ("ocho notas: Classic gasta el %.1f %% de un hilo; Cloud con 20 granos por lado, el %.1f %%", light, heavy));
    }

    //==============================================================================
    // Dentro de Valley
    audio.newProject();
    for (auto* t : audio.getTracks()) audio.deleteTrack (t);
    audio.setBpm (120.0);
    auto* t = audio.addInstrumentTrack();
    auto* g = t != nullptr ? dynamic_cast<Granite*> (audio.setNativeInstrument (*t, Granite::xmlTypeName)) : nullptr;
    say (g != nullptr && AudioEngine::getInstrumentOf (*t) == g, "es el instrumento de la pista");
    if (g == nullptr) return;

    const auto live = [] (Granite& p, int blocks, int noteAt = 0)
    {
        Audio out (2, blocks * 512), b (4, 512);
        for (int k = 0; k < blocks; ++k)
        {
            te::MidiMessageArray midi;
            if (k == noteAt) midi.addMidiMessage (juce::MidiMessage::noteOn (1, 60, 0.8f), 0, te::MPESourceID());
            b.clear();
            const auto start = te::TimePosition::fromSeconds (k * 512 / rate);
            p.applyToBuffer (te::PluginRenderContext (&b, juce::AudioChannelSet::stereo(), 0, 512, &midi, 0.0, { start, start + te::TimeDuration::fromSeconds (512 / rate) }, false, false, false, false));
            for (int c = 0; c < 2; ++c) out.copyFrom (c, k * 512, b, c, 0, 512);
        }
        return out;
    };

    {
        // Una nota de un clip, exportada
        auto& tempo = t->edit.tempoSequence;
        if (auto clip = t->insertMIDIClip ("granite", tempo.toTime (te::BeatRange (te::BeatPosition(), te::BeatDuration::fromBeats (4.0))), nullptr))
            clip->getSequence().addNote (60, te::BeatPosition::fromBeats (1.0), te::BeatDuration::fromBeats (2.0), 100, 0, nullptr);
        AudioPiece sound;
        sound.name = "tono"; sound.sampleRate = rate;
        for (int i = 0; i < 96000; ++i) sound.left.push_back (0.25f * (float) std::sin (twoPi * c3 * i / rate));
        juce::String error;
        const bool put = g->setSample (sound, error);
        say (put && g->getSampleName() == "tono" && g->getSampleIds().size() == 1 && std::abs (g->getSound()->levels[0].data[0][(size_t) Sound::pad + 46] - (float) std::sin (twoPi * c3 * 46 / rate)) < 0.001f,
             "darle un audio: es su muestra, normalizada a 0 dB");

        const auto b = render (*t, folder, 2.0);
        say (b.getNumSamples() > 90000 && level (b, 0.1, 0.48) < 1.0e-6 && level (b, 0.8, 1.2) > 0.01 && std::abs (semitones (frequency (b, 0.7, 1.4), c3)) < 0.1, "la nota de un clip suena al exportar, en su sitio y afinada");
    }

    //--- Guardar, copiar y deshacer
    {
        g->getParam (modIndex (scan, lfo)).setParameter (-139.0f, juce::dontSendNotification);
        g->getParam (grainMode).setParameter (2.0f, juce::dontSendNotification);
        g->flushPluginStateToValueTree();
        auto copy = dynamic_cast<Granite*> (g->edit.getPluginCache().createNewPlugin (g->state.createCopy()).get());
        te::Plugin::Ptr keep (copy);
        say (copy != nullptr && copy->getParam (modIndex (scan, lfo)).getCurrentValue() == -139.0f && copy->getSampleName() == "tono" && copy->getSound()->length == g->getSound()->length,
             "al guardar y volver a abrir están su muestra y sus parámetros");

        AudioPiece other;
        other.name = "otra"; other.sampleRate = rate; other.left.assign (24000, 0.0f); other.left[100] = 1.0f;
        juce::String error;
        g->setSample (other, error);
        const bool changed = g->getSampleName() == "otra";
        t->edit.getUndoManager().undo();
        say (changed && g->getSampleName() == "tono", "cambiar de muestra se deshace");
        AudioPiece silent = other;
        silent.left.assign (24000, 0.0f);
        say (! g->setSample (silent, error) && error.isNotEmpty() && g->getSampleName() == "tono", "un audio en silencio se rechaza y lo explica");
    }

    //--- Cambiar de muestra con una nota sonando: sin clic (con una copia suelta: la de la pista la está tocando la tarjeta)
    {
        te::Plugin::Ptr loose = audio.getEdit().getPluginCache().createNewPlugin (Granite::xmlTypeName, {});
        auto* g = dynamic_cast<Granite*> (loose.get());
        juce::String error;
        AudioPiece sound;
        sound.name = "tono"; sound.sampleRate = rate;
        for (int i = 0; i < 96000; ++i) sound.left.push_back (0.25f * (float) std::sin (twoPi * c3 * i / rate));
        g->setSample (sound, error);
        g->getParam (grainMode).setParameter (1.0f, juce::dontSendNotification);
        g->baseClassInitialise ({ te::TimePosition(), rate, 512 });
        const auto before = live (*g, 40);
        g->clearSample();
        const auto after = live (*g, 40, -1);
        say (level (before, 0.2, 0.4) > 0.01 && level (after, 0.1, 0.4) > 0.001 && jump (after) < 0.15, fmt ("cambiar de muestra mientras suena no hace clic (salto %.3f)", jump (after)));

        // Capturarse a sí mismo
        g->setOwnOutput (true);
        g->setCaptureSeconds (1);
        const auto heard = live (*g, 200, 0);
        const auto revision = g->getRevision();
        const bool took = g->capture (error);
        const auto s = g->getSound();
        double worst = 0;
        const float loud = heard.getMagnitude (heard.getNumSamples() - 48000, 48000);
        if (took) for (int i = 0; i < 48000; ++i) worst = std::max (worst, (double) std::abs (s->levels[0].data[0][(size_t) (Sound::pad + i)] * loud - heard.getSample (0, heard.getNumSamples() - 48000 + i)));
        say (took && s->length == 48000 && worst < 1.0e-4 && g->getRevision() != revision && g->getSampleIds().isEmpty(), fmt ("Capturar: el último segundo de lo que suena pasa a ser la muestra, sin guardarse aún (error %.5f)", worst));
        g->cancelCapture();
        say (g->getCaptureState() == Granite::Capture::idle && g->getSound()->length != 48000, "Cancelar vuelve a la que había");
        g->capture (error);
        say (g->saveCapture (error) && g->getSampleIds().size() == 1 && g->getSampleName().startsWith ("Capture ") && g->getCaptureState() == Granite::Capture::idle, "Guardar la deja en el proyecto");
        g->setOwnOutput (false);
        g->baseClassDeinitialise();
    }

    //--- Capturar de otra pista, tocando de verdad (con la tarjeta virtual)
    {
        VirtualAudioDriver driver (audio);
        audio.newProject();
        for (auto* each : audio.getTracks()) audio.deleteTrack (each);
        audio.setBpm (120.0);
        auto* to = audio.addInstrumentTrack();
        auto* from = audio.addInstrumentTrack();
        auto* taker = dynamic_cast<Granite*> (audio.setNativeInstrument (*to, Granite::xmlTypeName));
        audio.setNativeInstrument (*from, Granite::xmlTypeName);
        auto& tempo = from->edit.tempoSequence;
        if (auto clip = from->insertMIDIClip ("fuente", tempo.toTime (te::BeatRange (te::BeatPosition(), te::BeatDuration::fromBeats (8.0))), nullptr))
            clip->getSequence().addNote (60, te::BeatPosition::fromBeats (0.0), te::BeatDuration::fromBeats (8.0), 127, 0, nullptr);
        audio.setEffectSidechain (*taker, from->itemID);
        say (taker->isListening() && taker->getNumWires() == 4, "la fuente de Capturar puede ser otra pista");
        taker->setCaptureSeconds (1);
        driver.start (true);
        audio.getTransport().looping = false;
        audio.getTransport().setPosition (te::TimePosition());
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        // El primer play se pierde si el motor aún se está preparando: se insiste, y luego se deja sonar algo más de un segundo
        for (int i = 0; i < 40 && audio.getTransport().getPosition().inSeconds() < 1.2; ++i)
        {
            if (! audio.getTransport().isPlaying()) audio.getTransport().play (false);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        }
        juce::String error;
        const float input = taker->getInputLevel();
        const bool took = taker->capture (error);
        audio.getTransport().stop (false, false);
        say (took && input > 0.01f && taker->getSound()->seconds() > 0.9, "y se captura mientras suena " + (took ? fmt ("(%.2f s)", taker->getSound()->seconds()) : error));
        taker->cancelCapture();
        driver.stop();
        audio.newProject();
    }
}
}
