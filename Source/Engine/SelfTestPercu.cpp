// Autopruebas de Percuspín dentro de Valley: que cada pad suene como el motor suelto (que Tests/Percu compara con la
// página original) con su nivel, su variante, su mezcla y sus cortes; que el bucle de escucha toque los ritmos del kit;
// que al cambiar un pad solo se calcule ese; y que el kit se guarde con el proyecto, también si está dañado.
#include "SelfTestArrange.h"
#include "Percu/Percuspin.h"

#include <set>

namespace valley
{
namespace
{
    using kick::Kickopotamus;
    using percu::Percuspin;
    using Audio = juce::AudioBuffer<float>;

    constexpr double rate = 48000.0, tempoBpm = 150.0;

    Audio render (te::AudioTrack& track, const juce::File& folder, double seconds, const juce::String& name, int block = 512)
    {
        auto file = folder.getChildFile (name + ".wav");
        file.deleteFile();
        juce::WavAudioFormat wav;

        te::Renderer::Parameters p (track.edit);
        p.destFile = file;
        p.audioFormat = &wav;
        p.bitDepth = 32;
        p.sampleRateForAudio = rate;
        p.blockSizeForAudio = block;
        p.time = { te::TimePosition(), te::TimePosition::fromSeconds (seconds) };
        p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { &track });
        p.usePlugins = true;
        p.useMasterPlugins = false;
        p.canRenderInMono = false;
        p.checkNodesForAudio = false;
        p.ditheringEnabled = false;
        te::Renderer::renderToFile ("percuspin", p);

        Audio b;
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();

        if (std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (file)); r != nullptr)
        {
            b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, b.getNumSamples(), 0, true, true);
        }

        return b;
    }

    /** Un golpe de un pad con el motor suelto, entero: primero el de referencia y, si es otro, con sus ganancias. */
    kick::RenderResult golpe (const percu::Pad& pad, int g)
    {
        auto K = pad.snd;
        K.bpm = tempoBpm;
        kick::RenderOptions o;
        o.sr = rate;
        o.tr = pad.tune;
        auto ref = kick::renderKick (K, o);

        if (g == Percuspin::refG)
            return ref;

        o.lvl = Kickopotamus::levels[g / Percuspin::numVariants];
        o.vari = g % Percuspin::numVariants;
        o.hasRef = true; o.refGIn = ref.refGIn; o.refAg = ref.refAg; o.refL = ref.refL;
        return kick::renderKick (K, o);
    }

    /** Un golpe que tiene que sonar: cuándo (en muestras), en qué pad, con qué fuerza (0..1) y con qué variante. */
    struct Stroke { int at = 0, pad = 0; float vel = 1; int vari = 0; };

    /** Lo que tiene que salir del kit, calculado aparte: nivel, variante, volumen, panorama, silencios y cortes. */
    Audio expected (const percu::Kit& kit, std::vector<Stroke> strokes, int length)
    {
        Audio out (2, length);
        out.clear();
        const int fade = (int) std::lround (0.005 * rate);
        std::stable_sort (strokes.begin(), strokes.end(), [] (auto& a, auto& b) { return a.at != b.at ? a.at < b.at : a.pad < b.pad; });
        std::map<std::pair<int, int>, kick::RenderResult> done;

        for (size_t i = 0; i < strokes.size(); ++i)
        {
            const auto& s = strokes[i];
            const auto& p = kit.pads[(size_t) s.pad];

            if (! kit.isAudible (s.pad) || s.at >= length)
                continue;

            int end = length;

            for (size_t j = i + 1; j < strokes.size(); ++j)
                if (strokes[j].pad == s.pad ? p.snd.cut : p.grp != 0 && kit.pads[(size_t) strokes[j].pad].grp == p.grp)
                {
                    end = strokes[j].at;
                    break;
                }

            const int g = Percuspin::golpeFor (s.vel, p.snd.curva, s.vari);
            auto it = done.find ({ s.pad, g });
            if (it == done.end()) it = done.emplace (std::pair<int, int> { s.pad, g }, golpe (p, g)).first;
            const auto& r = it->second;

            // El panorama de WebAudio, escrito como en la página
            const double gain = Percuspin::gainFor (s.vel, p.snd.curva, p.snd.rango, g) * std::pow (10.0, p.vol / 20.0);
            const double x = p.pan <= 0 ? p.pan + 1 : p.pan, gl = std::cos (x * juce::MathConstants<double>::halfPi), gr = std::sin (x * juce::MathConstants<double>::halfPi);

            for (int k = 0; k < r.n && s.at + k < length; ++k)
            {
                double e = gain;

                if (s.at + k >= end)
                {
                    const int f = s.at + k - end;
                    if (f >= fade) break;
                    e *= (double) (fade - f) / fade;
                }

                const double l = e * r.outL[(size_t) k], q = e * r.outR[(size_t) k];
                out.addSample (0, s.at + k, (float) (p.pan <= 0 ? l + q * gl : l * gl));
                out.addSample (1, s.at + k, (float) (p.pan <= 0 ? q * gr : q + l * gr));
            }
        }

        return out;
    }

    double difference (const Audio& a, const Audio& b)
    {
        if (a.getNumSamples() == 0 || a.getNumChannels() < 2)
            return 1.0;

        double d = 0.0;

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < std::min (a.getNumSamples(), b.getNumSamples()); ++i)
                d = std::max (d, (double) std::abs (a.getSample (ch, i) - b.getSample (ch, i)));

        return d;
    }

    double peak (const Audio& a)    { return a.getNumSamples() > 0 ? a.getMagnitude (0, a.getNumSamples()) : 0.0; }

    struct Note { double beat; int note, vel; };

    std::vector<Stroke> strokesOf (const percu::Kit& kit, const std::vector<Note>& notes)
    {
        std::vector<Stroke> out;

        for (auto& n : notes)
            for (int p = 0; p < percu::numPads; ++p)
                if (kit.pads[(size_t) p].note == n.note)
                    out.push_back ({ (int) std::lround (n.beat * rate * 60.0 / tempoBpm), p, (float) n.vel / 127.0f, Kickopotamus::variantAt (n.beat) });

        return out;
    }

    void setNotes (te::AudioTrack& t, const std::vector<Note>& notes)
    {
        for (auto* c : t.getClips())
            c->removeFromParent();

        auto& tempo = t.edit.tempoSequence;

        if (auto clip = t.insertMIDIClip ("percu", tempo.toTime (te::BeatRange (te::BeatPosition(), te::BeatDuration::fromBeats (8.0))), nullptr))
            for (auto& n : notes)
                clip->getSequence().addNote (n.note, te::BeatPosition::fromBeats (n.beat), te::BeatDuration::fromBeats (0.1), n.vel, 0, nullptr);
    }

    /** Cambia valores del kit en su texto, como haría la página: pad, si es de su sonido o de la mezcla, mando y valor. */
    juce::String edited (const juce::String& json, int pad, bool sound, const char* key, const juce::String& value)
    {
        auto text = json.toStdString();
        const auto snd = percu::findSound (text, pad);
        const auto at = text.find ("\"" + std::string (key) + "\":", sound ? snd.first : snd.first + snd.second);

        if (snd.second == 0 || at == std::string::npos)
            return {};

        const auto from = at + std::strlen (key) + 3, end = text.find_first_of (",}", from);
        return juce::String::fromUTF8 ((text.substr (0, from) + value.toStdString() + text.substr (end)).c_str());
    }

    /** Toca el instrumento como la tarjeta (en directo, sin exportar) y sin notas: lo que se oye es la escucha. */
    Audio playLive (Percuspin& k, int length)
    {
        Audio out (2, length), block (2, 512);
        te::MidiMessageArray midi;

        for (int at = 0; at < length; at += 512)
        {
            block.clear();
            const auto t = te::TimePosition();
            k.applyToBuffer (te::PluginRenderContext (&block, juce::AudioChannelSet::stereo(), 0, 512, &midi, 0.0,
                                                      { t, t + te::TimeDuration::fromSeconds (512 / rate) }, false, false, false, false));

            for (int ch = 0; ch < 2; ++ch)
                out.copyFrom (ch, at, block, ch, 0, juce::jmin (512, length - at));
        }

        return out;
    }
}

void runPercuTests (AudioEngine& audio, const juce::File& folder, const SelfTestCheck& check)
{
    std::cout << txt ("  ..    Percuspín").toStdString() << std::endl;
    const auto say = [&] (bool ok, const juce::String& what)    { check (ok, txt ("Percuspín: ") + what); };
    audio.newProject();

    for (auto* t : audio.getTracks())
        audio.deleteTrack (t);

    audio.setBpm (tempoBpm);
    auto* t = audio.addInstrumentTrack();
    auto* k = t != nullptr ? dynamic_cast<Percuspin*> (audio.setNativeInstrument (*t, Percuspin::xmlTypeName)) : nullptr;
    say (k != nullptr && AudioEngine::getInstrumentOf (*t) == k, "es el instrumento de la pista");

    if (k == nullptr)
        return;

    //--- Los kits de fábrica
    const auto& lib = percu::kits();
    say (lib.presets.size() == 50 && lib.styles.size() == 10, fmt ("%d kits en %d estilos", (int) lib.presets.size(), (int) lib.styles.size()));
    int whole = 0, looping = 0;

    for (auto& p : lib.presets)
    {
        percu::Kit kit;
        const bool ok = percu::parseKit (p.json.toStdString(), kit);
        whole += ok && kit.pads.size() == 8 && std::all_of (kit.pads.begin(), kit.pads.end(), [] (auto& pad) { return ! pad.snd.parts.empty() && pad.snd.cola > 0; });
        const auto bars = percu::bars (kit);
        looping += std::any_of (bars.begin(), bars.end(), [] (auto& b) { return b.size() >= 8; });
    }

    say (whole == 50 && looping == 50, txt ("los 50 con sus 8 sonidos y sus ritmos"));
    const int preset = lib.defaultIndex();
    k->loadPreset (preset);
    say (k->getPresetIndex() == preset && juce::String::fromUTF8 (k->getKit().name.c_str()) == lib.presets[(size_t) preset].name, "cargar un kit (" + lib.presets[(size_t) preset].name + ")");

    //--- 1. Cada nota toca su pad: nivel, variante, volumen, panorama y cortes del grupo (el charles cerrado corta al abierto)
    auto kit = k->getKit();
    const std::vector<Note> notes { { 0.0, 36, 127 }, { 0.0, 40, 90 }, { 0.5, 37, 120 }, { 1.0, 36, 60 }, { 1.0, 39, 127 }, { 1.25, 41, 100 }, { 1.5, 38, 45 }, { 1.75, 37, 100 },
                                    { 2.0, 42, 110 }, { 2.0, 36, 100 }, { 2.25, 43, 30 }, { 2.5, 41, 127 }, { 3.0, 60, 127 } };
    say (kit.pads[0].grp != 0 && kit.pads[0].grp == kit.pads[1].grp, txt ("los charles abierto y cerrado van en el mismo grupo de corte"));
    setNotes (*t, notes);
    const auto strokes = strokesOf (kit, notes);
    std::set<int> golpes;
    for (auto& s : strokes) golpes.insert (Percuspin::golpeFor (s.vel, kit.pads[(size_t) s.pad].snd.curva, s.vari));
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    const auto a = render (*t, folder, 3.0, "percu_512");
    const double renderMs = juce::Time::getMillisecondCounterHiRes() - t0;
    const auto e = expected (kit, strokes, a.getNumSamples());
    const double d = difference (a, e);
    say (d < 1.0e-5 && peak (a) > 0.1 && strokes.size() == notes.size() - 1,
         fmt ("cada nota toca su pad con su nivel, su variante, su mezcla y sus cortes (diferencia %.1e, %d golpes distintos, %.0f ms)", d, (int) golpes.size(), renderMs));

    // El corte se nota: sin grupos no sale lo mismo
    auto loose = kit;
    for (auto& p : loose.pads) p.grp = 0;
    say (difference (a, expected (loose, strokes, a.getNumSamples())) > 0.001, txt ("sin grupos sonaría distinto"));

    // Mismo resultado con cualquier bloque
    const double blocks = std::max (difference (render (*t, folder, 3.0, "percu_256", 256), a), difference (render (*t, folder, 3.0, "percu_441", 441), a));
    say (blocks == 0.0, fmt ("igual con bloques de 512, 256 y 441 (diferencia %.1e)", blocks));

    //--- 2. Mezcla: volumen, panorama, afinación, silencio, solo, nota y CORTAR
    const auto original = k->getKitJson();
    auto json = original;
    json = edited (json, 0, false, "pan", "-0.6");
    json = edited (json, 2, false, "pan", "0.45");
    json = edited (json, 4, false, "vol", "-11.5");
    json = edited (json, 5, false, "tune", "3");
    json = edited (json, 5, true, "cut", "true");
    json = edited (json, 6, false, "mute", "true");
    json = edited (json, 7, false, "note", "36");
    say (json.isNotEmpty() && k->setKitJson (json, -1, false), txt ("mover la mezcla de los pads"));
    kit = k->getKit();
    say (kit.pads[0].pan == -0.6 && kit.pads[4].vol == -11.5 && kit.pads[5].tune == 3 && kit.pads[5].snd.cut && kit.pads[6].mute && kit.pads[7].note == 36, txt ("los valores llegan"));
    const std::vector<Note> more { { 0.0, 36, 127 }, { 0.25, 41, 127 }, { 0.5, 41, 100 }, { 0.75, 41, 70 }, { 1.0, 42, 127 }, { 1.25, 38, 100 }, { 1.5, 40, 120 }, { 2.0, 37, 110 } };
    setNotes (*t, more);
    const auto b = render (*t, folder, 3.0, "percu_mezcla");
    const double dm = difference (b, expected (kit, strokesOf (kit, more), b.getNumSamples()));
    say (dm < 1.0e-5, fmt ("volumen, panorama, afinar, silencio, dos pads en una nota y CORTAR (diferencia %.1e)", dm));

    k->setKitJson (edited (json, 2, false, "solo", "true"), -1, false);
    const auto c = render (*t, folder, 3.0, "percu_solo");
    const double ds = difference (c, expected (k->getKit(), { { (int) std::lround (1.25 * rate * 60.0 / tempoBpm), 2, 100.0f / 127.0f, Kickopotamus::variantAt (1.25) } }, c.getNumSamples()));
    say (ds < 1.0e-5 && peak (c) > 0.01, fmt ("con S solo suena ese pad (diferencia %.1e)", ds));

    //--- 3. En directo: todo en segundo plano, y solo lo que cambia
    k->setKitJson (original, preset, false);
    audio.getEdit().getTransport().freePlaybackContext();   // que no lo toque a la vez la tarjeta: aquí los bloques los pide la prueba
    k->baseClassInitialise ({ te::TimePosition(), rate, 512 });
    const double t1 = juce::Time::getMillisecondCounterHiRes();
    const bool ready = k->waitUntilReady (180000);
    const double allMs = juce::Time::getMillisecondCounterHiRes() - t1;
    say (ready, fmt ("el kit entero (160 golpes) listo en %.0f ms, %.1f MB", allMs, k->getMemoryUsage() / 1048576.0));

    k->setKitJson (edited (edited (edited (original, 1, false, "vol", "-9"), 1, false, "mute", "true"), 3, false, "grp", "2"), -1, false);
    const bool mixFree = ! k->isCalculating();
    k->setKitJson (edited (original, 3, true, "vol", "-7.5"), -1, false);
    const bool soundStarts = k->isCalculating();
    const double t2 = juce::Time::getMillisecondCounterHiRes();
    k->waitUntilReady (180000);
    const double oneMs = juce::Time::getMillisecondCounterHiRes() - t2;
    say (mixFree && soundStarts && oneMs < allMs * 0.75, fmt ("la mezcla no calcula nada, y al cambiar un sonido solo se calcula ese (%.0f ms)", oneMs));
    k->setKitJson (original, preset, false);
    k->waitUntilReady (180000);
    kit = k->getKit();
    playLive (*k, 4096);   // las voces de antes, fuera

    // El bucle de escucha: los ritmos del kit, cada golpe con la variante siguiente
    const double bar = rate * 240.0 / tempoBpm;
    const int length = (int) (2.5 * bar);
    const auto bars = percu::bars (kit);
    std::vector<Stroke> loop;
    std::array<int, percu::numPads> times {};

    for (int n = 0; n < 3; ++n)
        for (auto& h : bars[(size_t) n % bars.size()])
            loop.push_back ({ (int) ((n + h.at) * bar), h.pad, h.force * 0.9f, ++times[(size_t) h.pad] });

    k->setPreviewLoop (true, 0, 0, false, false, 0.9f);
    const auto live = playLive (*k, length);
    // La posición de cada golpe sale de ir sumando bloques: puede caer una muestra antes o después
    const auto wanted = expected (kit, loop, length);
    double energy = 0, wrong = 0;

    for (int ch = 0; ch < 2; ++ch)
        for (int w = 0; w + 256 <= length; w += 256)
        {
            energy += std::pow (wanted.getRMSLevel (ch, w, 256), 2.0);
            wrong += std::pow (wanted.getRMSLevel (ch, w, 256) - live.getRMSLevel (ch, w, 256), 2.0);
        }

    say (energy > 0 && wrong / energy < 1.0e-4 && peak (live) > 0.05, fmt ("el BUCLE toca los ritmos del kit (%d golpes en 2,5 compases, error %.1e)", (int) loop.size(), wrong / std::max (1e-12, energy)));
    k->setPreviewLoop (false, 0, 0, false, false, 0.9f);

    // Un golpe, una nota del teclado de la página y el REDOBLE
    k->reset();
    playLive (*k, 4096);
    k->auditionHit (5, 1.0f);
    const auto one = playLive (*k, 24000);
    const double dh = difference (one, expected (kit, { { 0, 5, 1.0f, 0 } }, 24000));
    k->reset();
    playLive (*k, 4096);
    k->auditionNote (5, 4, 1.0f);
    const bool noteReady = k->waitUntilReady (60000);
    const auto high = playLive (*k, 24000);
    auto up = kit;
    up.pads[5].tune += 4;
    const double dn = difference (high, expected (up, { { 0, 5, 1.0f, 0 } }, 24000));
    say (dh < 1.0e-5 && noteReady && dn < 1.0e-5 && peak (high) > 0.01, fmt ("GOLPE y TECLADO, exactos (diferencias %.1e y %.1e)", dh, dn));
    k->reset();
    playLive (*k, 4096);
    const auto before = k->getLastHit (2).count;
    k->auditionRoll (2);
    playLive (*k, (int) (rate * 60.0 / tempoBpm * 2.2));
    say (k->getLastHit (2).count == before + 8 && k->getLastHit (2).velocity == 1.0f, "REDOBLE: ocho golpes, de flojo a fuerte");
    k->reset();
    say (peak (render (*t, folder, 0.2, "percu_calla")) < 2.0, txt ("exportar justo después de la escucha"));
    k->baseClassDeinitialise();

    //--- 4. Kits dañados: ni se cae ni suena a todo volumen
    int refused = 0;

    for (const char* bad : { "", "{}", "[]", "{\"pads\":[]}", "{\"pads\":3}", "{\"pads\":[{\"snd\":" })
        refused += k->setKitJson (bad, -1, false) ? 0 : 1;

    say (refused == 6 && k->getKitJson() == original, txt ("un kit que no se entiende no entra, y se queda el que había"));
    auto odd = original;
    for (auto [key, value] : std::initializer_list<std::pair<const char*, const char*>> { { "vol", "1e9" }, { "pan", "-77" }, { "note", "9999" }, { "grp", "-5" }, { "tune", "1e300" }, { "pat", "7" } })
        odd = edited (odd, 0, false, key, value);
    odd = edited (odd, 1, true, "cola", "1e12");
    const bool taken = k->setKitJson (odd, -1, false) && k->setKitJson ("{\"pads\":[{\"snd\":null,\"note\":36},7,null]}", -1, false) && k->setKitJson (odd, -1, false);
    setNotes (*t, { { 0.0, 127, 127 }, { 0.5, 37, 127 } });
    const double loud = peak (render (*t, folder, 1.0, "percu_raro"));
    say (taken && std::isfinite (loud) && loud < 8.0, fmt ("valores imposibles, dentro de sus límites (pico %.2f)", loud));

    //--- 5. Deshacer, guardar y volver a abrir
    k->setKitJson (original, preset, false);
    setNotes (*t, notes);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (700);
    auto& um = audio.getEdit().getUndoManager();
    um.clearUndoHistory();
    um.beginNewTransaction();
    k->loadPreset (preset + 1);
    const auto second = k->getKitJson();
    um.undo();
    const bool undone = k->getKitJson() == original && k->getPresetIndex() == preset && k->getKit().name == kit.name;
    um.redo();
    say (undone && k->getKitJson() == second && k->getPresetIndex() == preset + 1, "deshacer y rehacer el cambio de kit");
    k->setKitJson (original, preset, false);

    auto file = folder.getChildFile ("percuspin" + juce::String (projectExtension));
    const bool saved = te::EditFileOperations (audio.getEdit()).writeToFile (file, false);   // aparte: abrir otro borra este proyecto
    say (saved && audio.openProject (file), "guardar el proyecto y abrirlo");
    Percuspin* again = nullptr;
    te::AudioTrack* track = nullptr;

    for (auto* tr : audio.getTracks())
        if (auto* found = dynamic_cast<Percuspin*> (AudioEngine::getInstrumentOf (*tr)))
        {
            again = found;
            track = tr;
        }

    say (again != nullptr && again->getKitJson() == original && again->getPresetIndex() == preset, "el kit vuelve igual");

    if (again != nullptr)
    {
        const double dr = difference (render (*track, folder, 3.0, "percu_reabierto"), a);
        say (dr == 0.0, fmt ("suena igual al reabrir (diferencia %.1e)", dr));
    }
}
}
