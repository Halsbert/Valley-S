// Banco de medida de ORIGIN (Valley S.exe --origin-probe trabajos.json carpeta). No usa la tarjeta: toca el instrumento de verdad,
// bloque a bloque, y guarda el audio en crudo (float32 estéreo) para analizarlo con Tests/Origin/medir_motor.py.
#include "OriginWindowTest.h"
#include "Engine/Effects/Effects.h"
#include "Engine/Exporter.h"
#include "Engine/SelfTestArrange.h"
#include <iostream>

#ifdef VALLEY_RTSAN   // con RealtimeSanitizer de Clang: avisa si, tocando, se pide memoria o se espera un cerrojo
extern "C" void __rtsan_realtime_enter();
extern "C" void __rtsan_realtime_exit();
#endif

namespace valley
{
namespace
{
struct OriginProbe
{
    /** Lo que hace el hilo de audio en cada bloque. */
    static void playBlock (te::Plugin& synth, const te::PluginRenderContext& context, bool automated)
    {
       #ifdef VALLEY_RTSAN
        __rtsan_realtime_enter();
       #endif
        if (automated) synth.applyToBufferWithAutomation (context);
        else           synth.applyToBuffer (context);
       #ifdef VALLEY_RTSAN
        __rtsan_realtime_exit();
       #endif
    }

    AudioEngine& audio;
    juce::File folder;
    std::unique_ptr<juce::FileOutputStream> report;

    fx::Effect* create (const juce::String& type = origin2::Origin2::xmlTypeName)
    {
        auto tracks = audio.getTracks();
        auto* track = tracks.isEmpty() ? audio.addInstrumentTrack() : tracks.getFirst();
        if (track == nullptr) return nullptr;
        // Siempre nuevo: el sonido de un trabajo no puede venir del anterior
        audio.setInstrument (*track, nullptr);
        return dynamic_cast<fx::Effect*> (audio.setNativeInstrument (*track, type.toRawUTF8()));
    }

    static int indexOf (fx::Effect& synth, const juce::String& id)
    {
        const auto& specs = synth.getSpecs();
        for (int i = 0; i < (int) specs.size(); ++i)
            if (specs[(size_t) i].id == id)
                return i;
        return -1;
    }

    bool set (fx::Effect& synth, const juce::String& id, double value)
    {
        if (auto* o = dynamic_cast<origin2::Origin2*> (&synth); o != nullptr && id.startsWith ("table"))
        {
            o->setTableId (id.getLastCharacter() - 'A', origin2::Factory::id ((int) value));
            return true;
        }
        if (auto* o = dynamic_cast<origin2::Origin2*> (&synth); o != nullptr && id.startsWith ("texture"))
        {
            o->setTextureId (id.getLastCharacter() - 'A', origin2::Textures::id ((int) value));
            return true;
        }
        const int i = indexOf (synth, id);
        if (i >= 0) synth.getParam (i).setParameter ((float) value, juce::sendNotificationSync);
        else        std::cout << "  no existe el parámetro " << id << std::endl;
        return i >= 0;
    }

    void write (const juce::var& v)
    {
        report->writeText (juce::JSON::toString (v, true) + "\n", false, false, nullptr);
    }

    /** Los que no suenan: la tabla de los modelos de filtro ("models"), en modelos.jsonl, y la curva que dibuja la ventana para el filtro 1 ("curve"), en curvas.jsonl. */
    bool describe (const juce::var& job)
    {
        using namespace origin2;
        if (job.hasProperty ("models"))
        {
            juce::String all;
            for (int m = 0; m < numFilterModels; ++m) all << juce::String::fromUTF8 (describeModel (m).c_str()) << "\n";
            return folder.getChildFile ("modelos.jsonl").replaceWithText (all);
        }
        const auto* asked = job["curve"].getArray();
        const auto of = [&] (int i) { const auto& s = params()[(size_t) i]; return (float) (double) job["set"].getProperty (juce::Identifier (s.id), s.def); };
        auto drawing = FilterDrawing::initial();
        if (job.hasProperty ("filters")) drawing.read (job["filters"][0].toString().toStdString());
        const Chain::Curve curve (juce::roundToInt (of (filterModel)), pitchToHz (of (filterCutoff)), 0.01f * of (filterRes), 0.01f * of (filterMix), 0.01f * of (filterMorph), &drawing);
        juce::StringArray dB;
        for (auto& hz : *asked) dB.add (juce::String (curve.at ((float) (double) hz), 4));
        return folder.getChildFile ("curvas.jsonl").appendText ("{\"name\": \"" + job["name"].toString() + "\", \"dB\": [" + dB.joinIntoString (", ") + "]}\n");
    }

    /** Un efecto de la biblioteca en su cadena: {"type": "valleyVortex", "set": {"Pitch": 110}, "mod": [["LFO 2", "Pitch", 30]], "lane": 1, "mix": 60}. Los valores, los suyos; los mandos, por su nombre. Con "type": "VST3", el de prueba. */
    void insert (origin2::Origin2& o, const juce::var& wanted)
    {
        using namespace origin2;
        juce::String error;
        const int i = wanted["type"].toString() == "VST3" ? o.addInsert (findTestPlugin (audio), error) : o.addInsert (wanted["type"].toString(), error);
        if (i < 0) { std::cout << "  " << error << std::endl; return; }
        const auto find = [&] (const juce::String& name) -> te::AutomatableParameter*
        {
            for (auto* p : o.getInsert (i)->getAutomatableParameters()) if (p->getParameterName() == name) return p;
            std::cout << "  " << wanted["type"].toString() << " no tiene " << name << std::endl;
            return nullptr;
        };
        if (auto* values = wanted["set"].getDynamicObject())
            for (auto& v : values->getProperties()) if (auto* p = find (v.name.toString())) p->setParameter ((float) (double) v.value, juce::sendNotificationSync);
        o.setMany ({ { fxp (fxLane + fxInsert + i), (float) (int) wanted.getProperty ("lane", 0) }, { fxp (insMix + i), (float) (double) wanted.getProperty ("mix", 100.0) } }, "prueba");
        for (int k = 0; k < wanted["mod"].size(); ++k)
        {
            const auto route_ = wanted["mod"][k];
            const auto& names = sourceNames();
            const int source = (int) (std::find (names.begin(), names.end(), route_[0].toString().toStdString()) - names.begin());
            auto* p = find (route_[1].toString());
            const int dest = p != nullptr ? o.destFor (i, *p, true) : (int) noDest;
            int r = 0;
            while (r < numRoutes && juce::roundToInt (o.getParam (route (r, routeSource)).getCurrentValue()) != noSource) ++r;
            if (source >= numSources || dest == noDest || r >= numRoutes) { std::cout << "  no se puede conectar " << route_[0].toString() << std::endl; continue; }
            o.setMany ({ { route (r, routeOn), 1.0f }, { route (r, routeSource), (float) source }, { route (r, routeDest), (float) dest }, { route (r, routeAmount), (float) (double) route_[2] } }, "prueba");
        }
    }

    /** Un trabajo: ajustes, notas y movimientos de mandos a sus horas. Mide también lo que tarda cada bloque. */
    bool render (const juce::var& job)
    {
        if (job.hasProperty ("models") || job.hasProperty ("curve")) return describe (job);
        const double rate = job.getProperty ("rate", 48000.0);
        const int block = job.getProperty ("block", 128);
        const double seconds = job.getProperty ("seconds", 1.0);
        audio.setBpm (job.getProperty ("bpm", 120.0));
        auto* synth = create (job.getProperty ("type", origin2::Origin2::xmlTypeName).toString());
        if (synth == nullptr) return false;
        te::Plugin::Ptr keep (synth);

        if (auto* o = dynamic_cast<origin2::Origin2*> (synth))
        {
            juce::String note;
            if (const int preset = job.getProperty ("preset", 0); preset > 0) o->loadPreset (origin2::Presets::factory()[(size_t) preset - 1].patch, note);
            o->setQuality ((int) job.getProperty ("over", 2) >= 4 ? 1 : 0);
        }
        if (const auto path = job.getProperty ("file", {}).toString(); path.isNotEmpty())
            if (! synth->importSource (juce::File (path)))
                std::cout << "  no se puede leer " << path << std::endl;

        if (auto* settings = job.getProperty ("set", {}).getDynamicObject())
            for (auto& p : settings->getProperties())
                set (*synth, p.name.toString(), p.value);

        // Los LFO dibujados: { "1": [32 puntos de −1 a 1] }
        if (auto* o = dynamic_cast<origin2::Origin2*> (synth); o != nullptr && job.hasProperty ("draw"))
            for (auto& d : job["draw"].getDynamicObject()->getProperties())
            {
                juce::String text = d.value.toString();
                if (d.value.isArray())
                {
                    text = {};
                    for (auto& v : *d.value.getArray()) text << juce::roundToInt ((double) v * 1000.0) << " ";
                }
                if (origin2::LfoCurve shape; shape.read (text.toStdString())) o->setShape (d.name.toString().getIntValue() - 1, shape);
                else std::cout << "  no existe la forma " << text << std::endl;
            }

        // Los filtros dibujados: ["2 1500 2000 …", "…"]
        if (auto* o = dynamic_cast<origin2::Origin2*> (synth); o != nullptr && job.hasProperty ("filters"))
            for (int f = 0; f < job["filters"].size(); ++f)
                if (origin2::FilterDrawing d; d.read (job["filters"][f].toString().toStdString())) o->setFilterDrawing (f, d);
                else std::cout << "  no existe ese filtro dibujado" << std::endl;

        if (auto* o = dynamic_cast<origin2::Origin2*> (synth); o != nullptr && job.hasProperty ("inserts"))
            for (int k = 0; k < job["inserts"].size(); ++k) insert (*o, job["inserts"][k]);

        if (auto* o = dynamic_cast<origin2::Origin2*> (synth); o != nullptr && job.hasProperty ("variation"))
        {
            const auto wanted = job["variation"];
            o->vary ({ (uint32_t) (int) wanted.getProperty ("seed", 1), (float) (double) wanted.getProperty ("amount", 30.0), (unsigned) (int) wanted.getProperty ("locks", (int) (origin2::lockSub | origin2::lockTuning | origin2::lockLevel)) });
        }

        if (auto* curves = job.getProperty ("curves", {}).getDynamicObject())
            for (auto& c : curves->getProperties())
                if (const int i = indexOf (*synth, c.name.toString()); i >= 0)
                    for (auto& point : *c.value.getArray())
                        synth->getParam (i).getCurve().addPoint (te::TimePosition::fromSeconds ((double) point[0]), (float) (double) point[1], 0.0f, nullptr);

        const bool playing = job.hasProperty ("curves") || (bool) job.getProperty ("playing", false);
        synth->baseClassInitialise ({ te::TimePosition(), rate, block });
        const auto midiEvents = job.getProperty ("midi", {}), moves = job.getProperty ("moves", {});
        int nextMidi = 0, nextMove = 0;
        const int total = (int) std::round (seconds * rate);
        juce::AudioBuffer<float> buffer (2, block);
        std::vector<float> samples;
        samples.reserve ((size_t) total * 2);
        std::vector<double> times;
        times.reserve ((size_t) (total / block + 1));

        // La canción: [[segundos, negra, bpm], …], para saltos, bucles y cambios de tempo. Los bloques se cortan en cada salto, como hace el reproductor
        const auto song = job.getProperty ("song", {});
        int part = 0;
        const auto startOf = [&] (int i) { return juce::roundToInt ((double) song[i][0] * rate); };
        if (song.size() > 0) audio.setBpm (song[0][2]);

        for (int pos = 0, n = 0; pos < total; pos += n)
        {
            n = std::min (block - pos % block, total - pos);
            if (part + 1 < song.size() && startOf (part + 1) <= pos) audio.setBpm (song[++part][2]);
            if (part + 1 < song.size()) n = std::min (n, startOf (part + 1) - pos);

            for (; nextMove < moves.size() && (double) moves[nextMove][0] * rate <= pos; ++nextMove)
            {
                const auto id = moves[nextMove][1].toString();
                if (id == "@file")          synth->importSource (juce::File (moves[nextMove][2].toString()));
                else                        set (*synth, id, moves[nextMove][2]);
            }

            te::MidiMessageArray midi;
            for (; nextMidi < midiEvents.size(); ++nextMidi)
            {
                const auto& e = midiEvents[nextMidi];
                const int at = juce::roundToInt ((double) e[0] * rate);
                if (at >= pos + n) break;
                midi.addMidiMessage (juce::MidiMessage ((int) e[1], (int) e[2], (int) e[3]), (at - pos) / rate, te::MPESourceID());
            }

            buffer.clear();
            const double from = song.size() == 0 ? pos / rate : (double) song[part][1] * 60.0 / (double) song[part][2] + (pos - startOf (part)) / rate;
            const te::TimeRange time (te::TimePosition::fromSeconds (from), te::TimePosition::fromSeconds (from + n / rate));
            te::PluginRenderContext rc (&buffer, juce::AudioChannelSet::stereo(), 0, n, &midi, 0.0, time, playing, false, false, false);
            const auto before = juce::Time::getHighResolutionTicks();
            playBlock (*synth, rc, playing);
            times.push_back (juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - before));
            for (int i = 0; i < n; ++i)
            {
                samples.push_back (buffer.getSample (0, i));
                samples.push_back (buffer.getSample (1, i));
            }
        }

        synth->baseClassDeinitialise();
        const auto name = job.getProperty ("name", "sin nombre").toString();
        if (! (bool) job.getProperty ("timing", false))
            folder.getChildFile (name + ".f32").replaceWithData (samples.data(), samples.size() * sizeof (float));

        // Los primeros bloques calientan la caché: no cuentan
        const auto skip = std::min (times.size() / 2, (size_t) ((double) job.getProperty ("warm", 0.1) * rate / block));
        times.erase (times.begin(), times.begin() + (int) skip);
        double sum = 0.0;
        for (auto t : times) sum += t;
        std::sort (times.begin(), times.end());
        const auto at = [&times] (double q) { return times[(size_t) std::min ((double) times.size() - 1.0, q * (double) times.size())]; };
        auto* o = new juce::DynamicObject();
        juce::var result (o);
        o->setProperty ("name", name);
        o->setProperty ("rate", rate);
        o->setProperty ("block", block);
        o->setProperty ("blocks", (int) times.size());
        o->setProperty ("mean", sum / (double) times.size());
        o->setProperty ("median", at (0.5));
        o->setProperty ("p99", at (0.99));
        o->setProperty ("max", times.back());
        write (result);
        return true;
    }

    /** Abre un proyecto guardado, apunta los parámetros con los que ha quedado el instrumento y lo exporta a WAV. */
    void openProject (const juce::var& job)
    {
        const auto name = job["name"].toString();
        auto* o = new juce::DynamicObject();
        juce::var result (o);
        o->setProperty ("name", name);
        o->setProperty ("opened", audio.openProject (juce::File (job["open"].toString())));
        for (auto* t : audio.getTracks())
            if (auto* synth = dynamic_cast<fx::Effect*> (AudioEngine::getInstrumentOf (*t)))
            {
                auto* values = new juce::DynamicObject();
                auto* curves = new juce::DynamicObject();
                o->setProperty ("type", synth->getPluginType());
                o->setProperty ("values", juce::var (values));
                o->setProperty ("curves", juce::var (curves));
                for (int i = 0; i < synth->getNumParams(); ++i)
                {
                    const auto& spec = synth->getSpecs()[(size_t) i];
                    auto& param = synth->getParam (i);
                    if (std::abs (param.getCurrentExplicitValue() - spec.def) > 1.0e-6f) values->setProperty (spec.id, param.getCurrentExplicitValue());
                    if (const int points = param.getCurve().getNumPoints(); points > 0) curves->setProperty (spec.id, points);
                }
                break;
            }
        Exporter exporter (audio.getEdit());
        ExportSettings settings;
        juce::String error ("no ha terminado");
        bool finished = false;
        exporter.start (folder.getChildFile (name + ".wav"), settings, [&] (juce::String e) { error = e; finished = true; });
        for (int i = 0; i < 3000 && ! finished; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        o->setProperty ("error", error);
        write (result);
    }

};

}

int runOriginProbe (AudioEngine& audio, const juce::File& jobs, const juce::File& folder)
{
    const auto root = juce::JSON::parse (jobs);
    if (! root.isObject() || folder.createDirectory().failed())
    {
        std::cout << "ORIGIN_PROBE no puedo leer " << jobs.getFullPathName() << std::endl;
        return 1;
    }

    OriginProbe probe { audio, folder, nullptr };
    const auto reportFile = folder.getChildFile ("resultado.jsonl");
    reportFile.deleteFile();
    folder.getChildFile ("curvas.jsonl").deleteFile();
    probe.report = reportFile.createOutputStream();
    audio.newProject();
    for (auto* t : audio.getTracks()) audio.deleteTrack (t);
    int done = 0;
    if (auto* list = root.getProperty ("jobs", {}).getArray())
        for (auto& job : *list)
            if (probe.render (job)) ++done;
    if (auto* list = root.getProperty ("projects", {}).getArray())
        for (auto& job : *list)
            probe.openProject (job);
    if (root.hasProperty ("captures2"))
        if (auto* synth = dynamic_cast<origin2::Origin2*> (probe.create()))
            origin2::ui::captureWindow (audio, *synth, root["captures2"], folder, [] (const juce::String& name, double ms) { std::cout << "  " << name << ": " << ms << " ms" << std::endl; });
    probe.report.reset();
    std::cout << "ORIGIN_PROBE " << done << " trabajos en " << folder.getFullPathName() << std::endl;
    return 0;
}
}
