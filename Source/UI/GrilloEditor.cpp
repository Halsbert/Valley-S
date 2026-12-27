/*
    Ventana de Grillo: la página del original (Grillo.html, tal cual) dentro de Valley S.

    Al final de la página se añade Resources/Grillo/GrilloBridge.js, que cambia su motor y su base de datos por el
    instrumento de la pista y la coloca en una distribución más compacta, para que quepa entera en la pantalla.

    La página pide lo que necesita por dirección (/valley.json, /parte/3, /muestra/…) y todo lo demás son mensajes
    «grillo» en las dos direcciones, con los mismos nombres que usa el original para hablar con su motor.
*/
#include "Engine/Grillo/Grillo.h"
#include "UI/AudioDrop.h"
#include "UI/WebPage.h"
#include "BinaryData.h"

#include <charconv>

namespace valley::grillo
{
namespace
{
    const juce::Colour background (0xff1b1f22);

    /** Lo que se enseña si falta WebView2. */
    class MissingEditor  : public te::Plugin::EditorComponent
    {
    public:
        MissingEditor()
        {
            message.setText (webpage::missingEngineText ("Grillo", txt ("El instrumento suena igual, y en su dispositivo, abajo, están los sonidos, los patrones y los mandos principales.")),
                             juce::dontSendNotification);
            message.setJustificationType (juce::Justification::centred);
            message.setColour (juce::Label::textColourId, juce::Colour (0xffebe6d6));
            addAndMakeVisible (message);
            setSize (640, 300);
        }

        bool allowWindowResizing() override                                 { return false; }
        juce::ComponentBoundsConstrainer* getBoundsConstrainer() override   { return nullptr; }
        void paint (juce::Graphics& g) override                             { g.fillAll (background); }
        void resized() override                                             { message.setBounds (getLocalBounds().reduced (40)); }

    private:
        juce::Label message;
    };

   #if JUCE_WEB_BROWSER
    const juce::String& pageHtml()
    {
        static const auto html = webpage::withScript (BinaryData::Grillo_html, BinaryData::Grillo_htmlSize, BinaryData::GrilloBridge_js, BinaryData::GrilloBridge_jsSize);
        return html;
    }

    /** Pulsa una tecla en la ventana principal: así reproducir, deshacer, rehacer y guardar hacen lo de siempre.
        Algo después, no dentro del mensaje de la página: al deshacer puede desaparecer Grillo, y con él su ventana. */
    void pressInValley (const juce::KeyPress& key)
    {
        juce::MessageManager::callAsync ([key]
        {
            auto& desktop = juce::Desktop::getInstance();

            for (int i = desktop.getNumComponents(); --i >= 0;)
                if (auto* w = dynamic_cast<juce::DocumentWindow*> (desktop.getComponent (i)); w != nullptr && w->getName().startsWith ("Valley S"))
                    if (auto* content = w->getContentComponent())
                        content->keyPressed (key);
        });
    }

    /** El estado del motor, con los nombres del mensaje «st» del original. */
    juce::String statusText (const Status& s)
    {
        std::string out = "{\"t\":\"st\"";

        const auto number = [&out] (double x, int decimals)
        {
            char text[64];
            const auto r = std::to_chars (text, text + sizeof (text), std::isfinite (x) ? juce::jlimit (-1.0e15, 1.0e15, x) : 0.0, std::chars_format::fixed, decimals);
            out.append (text, r.ptr);
        };

        const auto value = [&] (const char* key, double x, int decimals = 0)
        {
            out.append (",\"").append (key).append ("\":");
            number (x, decimals);
        };

        const auto items = [&] (const auto* x, int n, int decimals)
        {
            out += '[';
            for (int i = 0; i < n; ++i) { if (i > 0) out += ','; number ((double) x[i], decimals); }
            out += ']';
        };

        const auto list = [&] (const char* key, const auto* x, int n, int decimals = 0)
        {
            out.append (",\"").append (key).append ("\":");
            items (x, n, decimals);
        };

        value ("time", s.time);                     value ("pl", s.playing);             value ("pos", s.position, 4);
        value ("cur", s.pattern);                   value ("ci", s.chainIndex);
        list ("stp", s.steps, numTracks);           list ("trg", s.triggers, numTracks); list ("lev", s.levels, numTracks, 4);
        value ("mL", s.masterL, 4);                 value ("mR", s.masterR, 4);          value ("inp", s.input, 4);
        value ("rec", s.recording);                 value ("recLen", s.recordedSeconds, 2);
        value ("nv", s.numVoices);                  value ("punch", s.punch);            value ("sel", s.selected);
        list ("ne", s.params, s.numParams, 4);
        list ("mo", s.modOut, s.numMods, 4);        list ("mi", s.modStep, s.numMods);   list ("mp", s.modPhase, s.numMods, 4);

        out += ",\"fe\":[";
        for (int i = 0; i < s.numFx; ++i) { if (i > 0) out += ','; items (s.fx[i], maxFxParams, 4); }
        out += ']';

        list ("gr", s.gainReduction, s.numFx, 2);   list ("vp", s.heads, s.numHeads, 5); list ("gp", s.grains, s.numGrains, 5);
        return juce::String (out + "}");
    }

    //==============================================================================
    class GrilloEditor  : public te::Plugin::EditorComponent,
                          public AudioDropTarget,
                          private juce::Timer
    {
    public:
        GrilloEditor (Grillo& g, const juce::WebBrowserComponent::Options& options)
            : plugin (g), keep (&g),
              browser (options.withResourceProvider ([this] (const juce::String& path) { return serve (path); })
                              .withEventListener ("grillo", [this] (const juce::var& m) { received (m); }), "Grillo")
        {
            constrainer.setMinimumSize (900, 480);
            setOpaque (true);
            addAndMakeVisible (browser);

            // La distribución compacta entera, al 100 %: cabe en un portátil. En pantallas más pequeñas se encoge
            const auto size = webpage::sizeOnScreen ({ 1422, 760 }, { 900, 480 }, { 20, 45 });
            setSize (size.x, size.y);

            plugin.takeMessages();
            plugin.onStepRecorded = [this] (const Notice& n)
            {
                if (! ready)
                    return false;

                if (n.type == Notice::punchRecorded) send ({ { "t", "recfx" }, { "pi", n.a }, { "k", n.b }, { "id", n.c } });
                else                                 send ({ { "t", "recstep" }, { "pi", n.a }, { "i", n.b }, { "k", n.c }, { "n", n.d }, { "v", n.value } });
                return true;
            };

            browser.goToURL (juce::WebBrowserComponent::getResourceProviderRoot());
            startTimerHz (60);
        }

        ~GrilloEditor() override
        {
            stopTimer();

            // Lo que solo tiene sentido con la ventana abierta
            plugin.onStepRecorded = nullptr;
            plugin.setRecording (false);
            plugin.setPunch (0);
            plugin.audition ({});
            plugin.stopLearning();
            plugin.cancelSampling();
            plugin.finishWindowChange();
            plugin.setMonitoring (false);
            plugin.closeInput();

            for (auto& [sound, note] : held)
                plugin.noteOff (sound, note);
        }

        bool allowWindowResizing() override                                 { return true; }
        bool isEditorResizable() override                                   { return true; }
        juce::ComponentBoundsConstrainer* getBoundsConstrainer() override   { return &constrainer; }
        void paint (juce::Graphics& g) override                             { g.fillAll (background); }
        void resized() override                                             { browser.setBounds (getLocalBounds()); }

        // Un clip del arreglo: los pads los tiene la página, así que ella dice en cuál cae
        void audioOver (juce::Point<int> p, bool over) override
        {
            if (over || showingDrop)
                send ({ { "t", "over" }, { "on", over }, { "x", p.x / (double) juce::jmax (1, getWidth()) }, { "y", p.y / (double) juce::jmax (1, getHeight()) } });

            showingDrop = over;
        }

        bool audioDropped (const AudioPiece& piece, juce::Point<int> p, juce::String& error) override
        {
            if (! ready)
                return plugin.setSampleOf (juce::jmax (0, plugin.getSelected()), piece, error);

            dropped = std::make_unique<AudioPiece> (piece);
            send ({ { "t", "drop" }, { "x", p.x / (double) juce::jmax (1, getWidth()) }, { "y", p.y / (double) juce::jmax (1, getHeight()) } });
            return true;
        }

    private:
        bool showingDrop = false;
        std::unique_ptr<AudioPiece> dropped;                                // espera a que la página diga en qué pad

        void putDropped (int pad)
        {
            const auto piece = std::move (dropped);
            juce::String error;

            if (piece == nullptr)
                return;

            gesture.reset();
            const int sound = pad >= 0 ? juce::jmin (pad, numTracks - 1) : juce::jmax (0, plugin.getSelected());

            if (plugin.setSampleOf (sound, *piece, error)) plugin.setSelected (sound);
            else                                           say (error.toUpperCase());
        }

        Grillo& plugin;
        te::Plugin::Ptr keep;
        juce::ComponentBoundsConstrainer constrainer;
        webpage::Browser browser;
        bool ready = false;

        // Lo que la página ya sabe
        std::array<uint32_t, Grillo::numParts> seen {};
        uint32_t seenRevision = 0, seenLibrary = 0;
        int seenSelected = 0, ticks = 0;
        bool seenLearning = false;
        double seenTime = -1, seenBpm = 0, seenRate = 0;
        bool seenMetronome = false, seenRecording = false;
        juce::StringArray seenInputs;

        std::set<std::pair<int, int>> held;                                 // notas que se están tocando con el ratón o las teclas
        std::unique_ptr<te::Edit::UndoTransactionInhibitor> gesture;        // un cambio a medias: se deshará entero
        bool sampling = false;
        std::vector<float> left, right;
        std::unique_ptr<juce::FileChooser> chooser;

        /** Archivos y muestras que llegan de la página, a trozos. */
        struct Upload { bool isSample = false; juce::String name, info; double sampleRate = 0; bool stereo = false; juce::int64 size = 0; juce::MemoryOutputStream data; };
        std::map<juce::String, std::unique_ptr<Upload>> uploads;

        //==============================================================================
        juce::File samplesFolder() const
        {
            return plugin.edit.editFileRetriever ? Library::projectSamples (plugin.edit.editFileRetriever()) : juce::File();
        }

        double getBpm() const        { return plugin.edit.tempoSequence.getBpmAt (plugin.edit.getTransport().getPosition()); }

        double getSampleRate() const
        {
            const double r = plugin.edit.engine.getDeviceManager().getSampleRate();
            return r > 0 ? r : 48000.0;
        }

        static juce::String asList (const juce::StringArray& items)
        {
            juce::Array<juce::var> a;
            for (auto& i : items) a.add (i);
            return juce::JSON::toString (juce::var (a), true);
        }

        /** Lo que pide la página por dirección. */
        std::optional<webpage::Resource> serve (const juce::String& path)
        {
            const juce::String json ("application/json");

            if (path == "/" || path == "/index.html")
            {
                ready = false;
                return webpage::html (pageHtml());
            }

            if (path == "/valley.json")
            {
                for (int i = 0; i < Grillo::numParts; ++i)
                    seen[(size_t) i] = plugin.getPartRevision (i);

                seenRevision = plugin.getRevision();
                seenSelected = plugin.getSelected();
                seenLibrary = Library::get().getRevision();
                seenBpm = getBpm();
                seenRate = getSampleRate();
                seenInputs = plugin.getInputNames();
                seenMetronome = plugin.edit.clickTrackEnabled;
                seenRecording = plugin.isRecording();
                const auto flag = [] (bool on) { return juce::String (on ? "true" : "false"); };

                return webpage::text ("{\"project\":" + plugin.getProject() + ",\"samples\":" + Library::get().getList (samplesFolder())
                                        + ",\"inputs\":" + asList (seenInputs) + ",\"selected\":" + juce::String (seenSelected)
                                        + ",\"bpm\":" + juce::String (seenBpm, 6) + ",\"sr\":" + juce::String (seenRate, 1)
                                        + ",\"metro\":" + flag (seenMetronome) + ",\"recording\":" + flag (seenRecording) + "}", json);
            }

            if (path == "/muestras.json")
                return webpage::text (Library::get().getList (samplesFolder()), json);

            if (path == "/demo.json")
                return webpage::text (Library::getDemoProject(), json);

            if (path.startsWith ("/parte/"))
                if (const int part = path.fromLastOccurrenceOf ("/", false, false).getIntValue(); part < Grillo::numParts)
                    return webpage::text (plugin.getPart (part), json);

            if (path.startsWith ("/muestra/"))
                return sample (juce::URL::removeEscapeChars (path.fromFirstOccurrenceOf ("/muestra/", false, false)));

            return std::nullopt;
        }

        /** Frecuencia (double), duración y canales (uint32) y el audio en float32, un canal detrás de otro. */
        std::optional<webpage::Resource> sample (const juce::String& id) const
        {
            const auto s = Library::get().load (id, samplesFolder());

            if (s == nullptr)
                return std::nullopt;

            juce::MemoryOutputStream out;
            out.writeDouble (s->sampleRate);
            out.writeInt (s->length());
            out.writeInt (s->isMono() ? 1 : 2);
            out.write (s->L(), sizeof (float) * (size_t) s->length());
            if (! s->isMono()) out.write (s->R(), sizeof (float) * (size_t) s->length());
            return webpage::resource (out.getData(), out.getDataSize(), "application/octet-stream");
        }

        //==============================================================================
        void send (std::initializer_list<std::pair<const char*, juce::var>> values)
        {
            auto* o = new juce::DynamicObject();
            for (auto& [name, value] : values) o->setProperty (name, value);
            browser.emitEventIfBrowserIsVisible ("grillo", juce::var (o));
        }

        void say (const juce::String& message)                              { send ({ { "t", "msg" }, { "msg", message } }); }

        /** Mover un mando, pintar pasos… son muchos cambios seguidos, pero se deshacen de una vez (hasta «commit»). */
        void startGesture (const juce::String& name)
        {
            if (gesture != nullptr)
                return;

            plugin.beginChange (name);
            gesture = std::make_unique<te::Edit::UndoTransactionInhibitor> (plugin.edit);
        }

        /** Lo que manda la página. */
        void received (const juce::var& m)
        {
            const auto type = m["t"].toString();
            const bool on = m["on"];

            if (type == "part")
            {
                const int part = m["i"];
                const bool undoable = m["undo"];

                if (undoable)
                    startGesture ("cambiar " + (part < Grillo::patternPart ? plugin.getSoundName (part)
                                              : part < Grillo::masterPart  ? txt ("el patrón ") + juce::String (part - Grillo::patternPart + 1)
                                              : part == Grillo::masterPart ? txt ("el máster") : juce::String ("Grillo")));

                if (plugin.setPartFromWindow (part, m["json"].toString(), undoable))
                    seen[(size_t) part] = plugin.getPartRevision (part);
            }
            else if (type == "commit")      { plugin.finishWindowChange(); gesture.reset(); }
            else if (type == "automate")
            {
                if (auto* p = plugin.useParameter (Grillo::getHostId ({ (int) m["s"], m["id"].toString() })))
                    ParameterCatalogue::gesture (*p, ParameterCatalogue::Gesture::show);
            }
            else if (type == "on")          { held.insert ({ (int) m["i"], (int) m["n"] }); plugin.noteOn (m["i"], m["n"], (float) (double) m["v"]); }
            else if (type == "off")         { held.erase ({ (int) m["i"], (int) m["n"] }); plugin.noteOff (m["i"], m["n"]); }
            else if (type == "punch")       plugin.setPunch (m["id"]);
            else if (type == "sel")         { plugin.setSelected (m["i"]); seenSelected = plugin.getSelected(); }
            else if (type == "toggle")      pressInValley (juce::KeyPress (juce::KeyPress::spaceKey));
            else if (type == "play")        setPlaying (true);
            else if (type == "stop")        setPlaying (false);
            else if (type == "recarm")      { plugin.setRecording (on); seenRecording = on; }
            else if (type == "undo")        { gesture.reset(); pressInValley ({ 'Z', juce::ModifierKeys::commandModifier, 0 }); }
            else if (type == "redo")        { gesture.reset(); pressInValley ({ 'Z', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0 }); }
            else if (type == "save")        { gesture.reset(); pressInValley ({ 'S', juce::ModifierKeys::commandModifier, 0 }); }
            else if (type == "metro")       { plugin.edit.clickTrackEnabled = on; seenMetronome = on; }
            else if (type == "tempo")       setTempo (m["bpm"]);
            else if (type == "learn")       plugin.learnController ({ (int) m["s"], m["id"].toString() });
            else if (type == "unlearn")     plugin.stopLearning();
            else if (type == "audition")    plugin.audition (m["id"].toString());
            else if (type == "delete")      deleteSample (m["id"].toString());
            else if (type == "monitor")     plugin.setMonitoring (on);
            else if (type == "input")
            {
                plugin.setInput (m["l"], m["r"], (float) (double) m["gain"]);
                if (! on) plugin.closeInput();
                else if (! plugin.openInput()) send ({ { "t", "noinput" } });
            }
            else if (type == "srec")
            {
                if (! on)               plugin.stopSampling();
                else if (! sampling)    { plugin.startSampling ((int) m["src"] == 1, m["thr"]); sampling = true; }
            }
            else if (type == "upload")
            {
                auto u = std::make_unique<Upload>();
                u->isSample = m["what"].toString() == "sample";
                u->name = m["name"].toString();
                u->info = m["info"].toString();
                u->sampleRate = m["sr"];
                u->stereo = m["stereo"];
                u->size = (juce::int64) (double) m["size"];
                uploads[m["id"].toString()] = std::move (u);
            }
            else if (type == "data")
            {
                const auto it = uploads.find (m["id"].toString());

                if (it != uploads.end() && juce::Base64::convertFromBase64 (it->second->data, m["b64"].toString())
                     && (juce::int64) it->second->data.getDataSize() >= it->second->size)
                {
                    const auto done = std::move (it->second);
                    const auto id = it->first;
                    uploads.erase (it);
                    if (done->isSample) addSample (id, *done); else saveFile (*done);
                }
            }
            else if (type == "dropat")      putDropped (m["i"]);
            else if (type == "ready")
            {
                ready = true;
                getProperties().set ("pageReady", true);   // para la autoprueba
                browser.grabKeyboardFocus();
                juce::Logger::writeToLog ("Grillo: ventana lista en " + m["ms"].toString() + " ms");
            }
            else if (type == "error")
                juce::Logger::writeToLog ("Grillo: error en la ventana: " + m["msg"].toString());
        }

        //==============================================================================
        void setPlaying (bool shouldPlay)
        {
            auto& t = plugin.edit.getTransport();

            if (t.isPlaying() == shouldPlay)
                return;

            if (shouldPlay) t.play (false); else t.stop (false, false);
        }

        /** Como la casilla del tempo de Valley: con cambios de tempo, el del tramo donde está el cursor. */
        void setTempo (double bpm)
        {
            if (! (bpm > 0))
                return;

            startGesture ("cambiar el tempo");
            plugin.edit.tempoSequence.getTempoAt (plugin.edit.getTransport().getPosition()).setBpm (juce::jlimit (20.0, 300.0, bpm));
        }

        void addSample (const juce::String& id, const Upload& u)
        {
            const auto total = u.data.getDataSize() / sizeof (float);
            const auto n = u.stereo ? total / 2 : total;
            const auto* x = static_cast<const float*> (u.data.getData());
            std::vector<float> l (x, x + n), r;
            if (u.stereo) r.assign (x + n, x + 2 * n);

            if (! Library::get().add (id, u.info, std::move (l), std::move (r), u.sampleRate))
                say (txt ("LA MUESTRA NO SE HA PODIDO GUARDAR"));

            seenLibrary = Library::get().getRevision();                     // la página ya la tiene
        }

        void deleteSample (const juce::String& id)
        {
            for (auto* p : te::getAllPlugins (plugin.edit, false))
            {
                if (auto* other = dynamic_cast<Grillo*> (p); other != nullptr && other != &plugin && other->getAllSamples().contains (id))
                {
                    say ("EN USO EN OTRO GRILLO: NO SE BORRA");
                    send ({ { "t", "lib" } });
                    return;
                }
            }

            Library::get().remove (id);
            seenLibrary = Library::get().getRevision();
        }

        void saveFile (const Upload& u)
        {
            static juce::File folder = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
            const auto name = juce::File::createLegalFileName (u.name);

            chooser = std::make_unique<juce::FileChooser> ("Guardar", folder.getChildFile (name), "*" + name.fromLastOccurrenceOf (".", true, false));
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                                  [this, data = u.data.getMemoryBlock()] (const juce::FileChooser& fc)
                                  {
                                      const auto file = fc.getResult();

                                      if (file == juce::File())
                                          return;

                                      folder = file.getParentDirectory();
                                      say (file.replaceWithData (data.getData(), data.getSize()) ? "GUARDADO: " + file.getFileName() : juce::String ("NO SE HA PODIDO GUARDAR"));
                                  });
        }

        //==============================================================================
        void timerCallback() override
        {
            if (! ready)
                return;

            if (const auto& s = plugin.getStatus(); s.time != seenTime)
            {
                seenTime = s.time;
                browser.emitEventIfBrowserIsVisible ("grillo:st", statusText (s));
            }

            // Partes que han cambiado fuera de la ventana: deshacer, un mando de Valley, un control MIDI…
            if (plugin.getRevision() != seenRevision)
            {
                seenRevision = plugin.getRevision();
                juce::Array<juce::var> changed;

                for (int i = 0; i < Grillo::numParts; ++i)
                    if (const auto r = plugin.getPartRevision (i); std::exchange (seen[(size_t) i], r) != r)
                        changed.add (i);

                if (! changed.isEmpty())
                    send ({ { "t", "parts" }, { "list", changed } });

                if (plugin.getSelected() != seenSelected)
                    send ({ { "t", "sel" }, { "i", seenSelected = plugin.getSelected() } });
            }

            if (const double bpm = getBpm(); std::abs (bpm - seenBpm) > 1.0e-6)
                send ({ { "t", "bpm" }, { "bpm", seenBpm = bpm } });

            if (const bool now = plugin.edit.clickTrackEnabled; now != seenMetronome)
                send ({ { "t", "metro" }, { "on", seenMetronome = now } });

            if (const bool now = plugin.isRecording(); now != seenRecording)
                send ({ { "t", "recarm" }, { "on", seenRecording = now } });

            if (const auto r = Library::get().getRevision(); r != seenLibrary)
            {
                seenLibrary = r;
                send ({ { "t", "lib" } });
            }

            for (auto& message : plugin.takeMessages())
                say (message);

            if (std::exchange (seenLearning, plugin.isLearning()) && ! seenLearning)
                send ({ { "t", "learned" } });

            if (sampling)
            {
                const bool more = plugin.readSampled (left, right);

                if (! left.empty())
                    send ({ { "t", "recdata" }, { "l", juce::Base64::toBase64 (left.data(), left.size() * sizeof (float)) },
                            { "r", juce::Base64::toBase64 (right.data(), right.size() * sizeof (float)) } });

                if (! more)
                {
                    sampling = false;
                    send ({ { "t", "recend" } });
                }
            }

            // Lo que casi nunca cambia, una vez por segundo: la tarjeta y sus entradas
            if (++ticks % 60 == 0)
            {
                if (const double r = getSampleRate(); r != seenRate)
                    send ({ { "t", "sr" }, { "sr", seenRate = r } });

                if (const auto now = plugin.getInputNames(); now != seenInputs)
                {
                    seenInputs = now;
                    juce::Array<juce::var> names;
                    for (auto& n : now) names.add (n);
                    send ({ { "t", "inputs" }, { "list", names } });
                }
            }
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GrilloEditor)
    };
   #endif
}

std::unique_ptr<te::Plugin::EditorComponent> Grillo::createEditor()
{
   #if JUCE_WEB_BROWSER
    // Ahí se quedan los ajustes de la página: el tema, la distribución, cómo se graban las muestras…
    if (const auto options = webpage::options ("Grillo", background); juce::WebBrowserComponent::areOptionsSupported (options))
        return std::make_unique<GrilloEditor> (*this, options);
   #endif

    return std::make_unique<MissingEditor>();
}
}
