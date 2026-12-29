// Banco de medida de ORIGIN (Valley S.exe --origin-probe trabajos.json carpeta). Se incluye en DeviceRack.cpp para
// cargar los presets y dibujar las páginas por el mismo camino que la ventana. No usa la tarjeta: toca el instrumento
// de verdad, bloque a bloque, y guarda el audio en crudo (float32 estéreo) para analizarlo con Tests/Origin/medir.py.
#ifdef VALLEY_RTSAN   // con RealtimeSanitizer de Clang: avisa si, tocando, se pide memoria o se espera un cerrojo
}
extern "C" void __rtsan_realtime_enter();
extern "C" void __rtsan_realtime_exit();
namespace valley {
#endif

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

    /** type: «valleyOrigin» (el de siempre) o «valleyOrigin2». Los trabajos son los mismos para los dos. */
    fx::Effect* create (const juce::String& type = "valleyOrigin")
    {
        auto tracks = audio.getTracks();
        auto* track = tracks.isEmpty() ? audio.addInstrumentTrack() : tracks.getFirst();
        if (track == nullptr) return nullptr;
        // Siempre nuevo: el sonido de un trabajo no puede venir del anterior
        if (type != "valleyOrigin") audio.setInstrument (*track, nullptr);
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

    double loadPreset (fx::Effect& synth, int id)
    {
        DeviceRack rack (audio);
        DeviceRack::Box box (rack, synth, false);
        const double t = juce::Time::getMillisecondCounterHiRes();
        box.presets.setSelectedId (id, juce::sendNotificationSync);
        return juce::Time::getMillisecondCounterHiRes() - t;
    }

    void write (const juce::var& v)
    {
        report->writeText (juce::JSON::toString (v, true) + "\n", false, false, nullptr);
    }

    /** Un trabajo: ajustes, notas y movimientos de mandos a sus horas. Mide también lo que tarda cada bloque. */
    bool render (const juce::var& job)
    {
        const double rate = job.getProperty ("rate", 48000.0);
        const int block = job.getProperty ("block", 128);
        const double seconds = job.getProperty ("seconds", 1.0);
        audio.setBpm (job.getProperty ("bpm", 120.0));
        auto* synth = create (job.getProperty ("type", "valleyOrigin").toString());
        if (synth == nullptr) return false;
        te::Plugin::Ptr keep (synth);

        if (auto* o = dynamic_cast<origin2::Origin2*> (synth))
        {
            juce::String note;
            if (const int preset = job.getProperty ("preset", 0); preset > 0) o->loadPreset (origin2::Presets::factory()[(size_t) preset - 1].patch, note);
            o->setQuality ((int) job.getProperty ("over", 2) >= 4 ? 1 : 0);
        }
        else if (const int preset = job.getProperty ("preset", 0); preset > 0)
            loadPreset (*synth, preset);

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
                else if (id == "@preset")   loadPreset (*synth, moves[nextMove][2]);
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

    /** Lo que tarda en cargarse cada preset y la memoria que gasta cada instancia. */
    void inventory()
    {
        auto* o = new juce::DynamicObject();
        juce::var result (o);
        o->setProperty ("name", "@inventory");
        auto* synth = create();
        if (synth == nullptr) return;
        te::Plugin::Ptr keep (synth);
        juce::Array<juce::var> params, names, loads;
        for (auto& s : synth->getSpecs())
            params.add (juce::Array<juce::var> { s.id, s.name, s.min, s.max, s.def, (int) s.unit, s.centre, s.choices.joinIntoString ("|") });
        {
            DeviceRack rack (audio);
            DeviceRack::Box box (rack, *synth, false);
            for (int i = 0; i < box.presets.getNumItems(); ++i)
                names.add (box.presets.getItemText (i));
        }
        for (int i = 1; i <= names.size(); ++i)
            loads.add (loadPreset (*synth, i));
        o->setProperty ("params", params);
        o->setProperty ("presets", names);
        o->setProperty ("loadMs", loads);

        std::vector<te::Plugin::Ptr> many;
        const double before = nativeProcessMemoryMB();
        for (int i = 0; i < 16; ++i)
        {
            many.push_back (audio.getEdit().getPluginCache().createNewPlugin ("valleyOrigin", {}));
            many.back()->baseClassInitialise ({ te::TimePosition(), 48000.0, 128 });
        }
        o->setProperty ("memoryPerInstanceMB", (nativeProcessMemoryMB() - before) / 16.0);
        for (auto& p : many) p->baseClassDeinitialise();
        write (result);
    }

    /** ¿Se deshace de un paso lo que se hace en la ventana? Se hace por el mismo camino que el ratón, y se mira lo que
        suena (el parámetro) y lo que se guardaría en el proyecto (el estado): los dos tienen que volver a donde estaban. */
    void undoCheck()
    {
        auto* synth = create();
        if (synth == nullptr) return;
        te::Plugin::Ptr keep (synth);
        DeviceRack rack (audio);
        DeviceRack::Box box (rack, *synth, false);
        OriginPage panel (audio, *synth, box.presets);
        auto& undo = audio.getEdit().getUndoManager();
        const auto sounding = [synth]
        {
            std::vector<float> v;
            for (int i = 0; i < synth->getNumParams(); ++i) v.push_back (synth->getParam (i).getCurrentValue());
            return v;
        };
        const auto saved = [synth]
        {
            std::vector<float> v;
            for (auto& s : synth->getSpecs()) v.push_back ((float) synth->state.getProperty (s.id, s.def));
            return v;
        };
        const auto check = [&] (const char* title, const std::function<void()>& gesture)
        {
            const auto settle = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil (60); };
            settle();
            undo.clearUndoHistory();
            const auto before = sounding();
            gesture();
            settle();
            const auto after = sounding();
            undo.undo();
            settle();
            const bool sound = sounding() == before, project = saved() == before;
            undo.redo();
            settle();
            int moved = 0;
            for (size_t i = 0; i < before.size(); ++i) moved += before[i] != after[i] ? 1 : 0;
            auto* o = new juce::DynamicObject();
            juce::var result (o);
            o->setProperty ("name", "@undo");
            o->setProperty ("gesture", txt (title));
            o->setProperty ("moved", moved);
            o->setProperty ("sound", sound);
            o->setProperty ("project", project);
            o->setProperty ("redo", sounding() == after && saved() == after);
            write (result);
        };
        const auto first = [&panel] (int page, ParamControl::Kind kind) -> ParamControl&
        {
            panel.page = page;
            panel.refresh();
            for (auto* c : panel.controls) if (c->kind == kind) return *c;
            jassertfalse;
            return *panel.controls.getFirst();
        };
        check ("mando", [&]
        {
            auto& c = first (0, ParamControl::Kind::knob);
            c.slider.onDragStart();
            for (double v : { 0.2, 0.5, 0.9 }) c.slider.setValue (v, juce::sendNotificationSync);
            c.slider.onDragEnd();
        });
        check ("opción", [&] { first (1, ParamControl::Kind::choice).box.setSelectedId (4, juce::sendNotificationSync); });
        check ("preset", [&] { box.presets.setSelectedId (9, juce::sendNotificationSync); });
        check ("cambiar a B", [&] { panel.switchSound (true); });
        check ("preset en B", [&] { box.presets.setSelectedId (3, juce::sendNotificationSync); });
        check ("volver a A", [&] { panel.switchSound (false); });
        check ("al azar", [&] { panel.vary(); });
        check ("dibujar un LFO", [&]
        {
            undo.beginNewTransaction ("ORIGIN LFO");
            for (int i = 0; i < 16; ++i) panel.write (panel.point (i), (float) (i * 5));
        });
    }

    /** Un proyecto como los que ya hay guardados: una pista con su clip, sus curvas, su muestra y sus dos sonidos A y B.
        Con los de Tests/Origin/proyectos se comprueba que los proyectos antiguos se abren y suenan igual. */
    void saveProject (const juce::var& job)
    {
        audio.newProject();
        for (auto* t : audio.getTracks()) audio.deleteTrack (t);
        audio.setBpm (job.getProperty ("bpm", 120.0));
        auto* track = audio.addInstrumentTrack();
        auto* synth = track == nullptr ? nullptr : dynamic_cast<fx::Effect*> (audio.setNativeInstrument (*track, job.getProperty ("type", "valleyOrigin").toString()));
        if (synth == nullptr) return;
        {
            DeviceRack rack (audio);
            DeviceRack::Box box (rack, *synth, false);
            OriginPage panel (audio, *synth, box.presets);
            if (const int a = job.getProperty ("preset", 0); a > 0) box.presets.setSelectedId (a, juce::sendNotificationSync);
            if (const int b = job.getProperty ("presetB", 0); b > 0)
            {
                panel.switchSound (true);
                box.presets.setSelectedId (b, juce::sendNotificationSync);
            }
        }
        if (const auto path = job.getProperty ("file", {}).toString(); path.isNotEmpty())
            synth->importSource (juce::File (path));
        if (auto* settings = job.getProperty ("set", {}).getDynamicObject())
            for (auto& v : settings->getProperties())
                set (*synth, v.name.toString(), v.value);
        auto& tempo = audio.getEdit().tempoSequence;
        if (auto* curves = job.getProperty ("curves", {}).getDynamicObject())
            for (auto& c : curves->getProperties())
                if (const int i = indexOf (*synth, c.name.toString()); i >= 0)
                    for (auto& point : *c.value.getArray())
                        synth->getParam (i).getCurve().addPoint (tempo.toTime (te::BeatPosition::fromBeats ((double) point[0])), (float) (double) point[1], 0.0f, nullptr);
        const auto notes = job.getProperty ("notes", {});
        if (auto clip = track->insertMIDIClip ("origin", tempo.toTime (te::BeatRange (te::BeatPosition(), te::BeatDuration::fromBeats (job.getProperty ("beats", 8.0)))), nullptr))
            for (int i = 0; i < notes.size(); ++i)
                clip->getSequence().addNote (notes[i][2], te::BeatPosition::fromBeats ((double) notes[i][0]), te::BeatDuration::fromBeats ((double) notes[i][1]), notes[i][3], 0, nullptr);
        te::EditFileOperations (audio.getEdit()).writeToFile (juce::File (job["save"].toString()), false);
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
                for (auto* key : { "originSoundName", "originSideB" }) o->setProperty (key, synth->state.getProperty (key));
                o->setProperty ("alternate", synth->state.getProperty ("originAlternate").toString().hashCode());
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

    /** Las páginas del editor a varios tamaños, con una nota sonando para que los dibujos tengan señal. */
    void capture (const juce::var& options)
    {
        auto* synth = create();
        if (synth == nullptr) return;
        te::Plugin::Ptr keep (synth);
        DeviceRack rack (audio);
        DeviceRack::Box box (rack, *synth, false);
        box.presets.setSelectedId (options.getProperty ("preset", 1), juce::sendNotificationSync);
        OriginPage panel (audio, *synth, box.presets);
        const int block = 512;
        juce::AudioBuffer<float> buffer (2, block);
        synth->baseClassInitialise ({ te::TimePosition(), 48000.0, block });
        int position = 0;
        const auto play = [&] (int blocks, bool start)
        {
            for (int k = 0; k < blocks; ++k, position += block)
            {
                te::MidiMessageArray midi;
                if (start && k == 0) midi.addMidiMessage (juce::MidiMessage::noteOn (1, 48, 0.8f), 0.0, te::MPESourceID());
                buffer.clear();
                const auto t = te::TimePosition::fromSeconds (position / 48000.0);
                synth->applyToBuffer (te::PluginRenderContext (&buffer, juce::AudioChannelSet::stereo(), 0, block, &midi, 0.0,
                                                               { t, t + te::TimeDuration::fromSeconds (block / 48000.0) }, false, false, false, false));
            }
        };
        play (60, true);
        juce::Array<juce::var> paints;
        for (auto& size : *options.getProperty ("sizes", {}).getArray())
        {
            panel.setSize (size[0], size[1]);
            const float scale = size.size() > 2 ? (float) (double) size[2] : 1.0f;
            for (int page = 0; page <= OriginPage::browserPage; ++page)
            {
                panel.page = page;
                panel.refresh();
                panel.syncLive();
                for (auto* c : panel.controls) c->sync (true);
                play (4, false);
                const auto t = juce::Time::getMillisecondCounterHiRes();
                auto image = panel.createComponentSnapshot (panel.getLocalBounds(), true, scale);
                const double ms = juce::Time::getMillisecondCounterHiRes() - t;
                const auto name = page == OriginPage::browserPage ? juce::String ("Browser") : panel.tabs[page]->getButtonText();
                paints.add (juce::Array<juce::var> { name, panel.getWidth(), panel.getHeight(), scale, ms, panel.controls.size() });
                auto file = folder.getChildFile (juce::String (panel.getWidth()) + "x" + juce::String (panel.getHeight()) + "@" + juce::String (scale, 2)
                                                    + "_" + juce::String (page).paddedLeft ('0', 2) + "_" + name + ".png");
                file.deleteFile();
                juce::FileOutputStream out (file);
                juce::PNGImageFormat().writeImageToStream (image, out);
            }
        }
        // El rack compacto, con la misma instancia
        box.setSize (juce::jmax (620, box.getWidth()), 300);
        box.resized();
        for (int page = 1; page <= 9; ++page)
        {
            box.pages.setSelectedId (page, juce::sendNotificationSync);
            box.setSize (980, 300);
            box.resized();
            box.sync();
            auto image = box.createComponentSnapshot (box.getLocalBounds(), true, 1.0f);
            auto file = folder.getChildFile ("rack_" + juce::String (page) + "_" + juce::File::createLegalFileName (box.pages.getItemText (page - 1)) + ".png");
            file.deleteFile();
            juce::FileOutputStream out (file);
            juce::PNGImageFormat().writeImageToStream (image, out);
        }
        synth->baseClassDeinitialise();
        auto* o = new juce::DynamicObject();
        juce::var result (o);
        o->setProperty ("name", "@capture");
        o->setProperty ("paints", paints);
        write (result);
    }
};

/** Para --demo-origin: elige un preset en el dispositivo de ORIGIN que haya a la vista y abre su ventana, como el botón Open. */
bool openOriginEditor (juce::Component& c, int preset)
{
    if (auto* box = dynamic_cast<DeviceRack::Box*> (&c); box != nullptr && box->pages.getNumItems() > 0)
    {
        if (preset > 0) box->presets.setSelectedId (preset, juce::sendNotificationSync);
        box->expandOrigin.onClick();
        return true;
    }

    for (auto* child : c.getChildren())
        if (openOriginEditor (*child, preset))
            return true;

    return false;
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
    probe.report = reportFile.createOutputStream();
    audio.newProject();
    for (auto* t : audio.getTracks()) audio.deleteTrack (t);
    if (root.getProperty ("inventory", false)) probe.inventory();
    if (root.getProperty ("undo", false)) probe.undoCheck();
    int done = 0;
    if (auto* list = root.getProperty ("jobs", {}).getArray())
        for (auto& job : *list)
            if (probe.render (job)) ++done;
    if (auto* list = root.getProperty ("projects", {}).getArray())
        for (auto& job : *list)
            if (job.hasProperty ("save")) probe.saveProject (job); else probe.openProject (job);
    if (root.hasProperty ("captures")) probe.capture (root["captures"]);
    if (root.hasProperty ("captures2"))
        if (auto* synth = dynamic_cast<origin2::Origin2*> (probe.create (origin2::Origin2::xmlTypeName)))
            origin2::ui::captureWindow (audio, *synth, root["captures2"], folder, [] (const juce::String& name, double ms) { std::cout << "  " << name << ": " << ms << " ms" << std::endl; });
    probe.report.reset();
    std::cout << "ORIGIN_PROBE " << done << " trabajos en " << folder.getFullPathName() << std::endl;
    return 0;
}
