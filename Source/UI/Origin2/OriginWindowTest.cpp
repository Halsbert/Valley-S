#include "OriginEditor.h"
#include "OriginWindowTest.h"
#include "UI/ValleyLookAndFeel.h"

#include <set>

/** La ventana de ORIGIN sin nadie delante: capturas con sonido y gestos hechos con un ratón simulado. */
namespace valley::origin2::ui
{
namespace
{
    /** Toca el instrumento fuera de la tarjeta, bloque a bloque. */
    struct Player
    {
        explicit Player (Origin2& s)  : synth (s)   { synth.baseClassInitialise ({ te::TimePosition(), 48000.0, block }); }
        ~Player()                                   { synth.baseClassDeinitialise(); }

        void run (int blocks, std::vector<juce::MidiMessage> messages = {})
        {
            for (int k = 0; k < blocks; ++k, position += block)
            {
                te::MidiMessageArray midi;
                if (k == 0) for (auto& m : messages) midi.addMidiMessage (m, 0.0, te::MPESourceID());
                buffer.clear();
                const auto t = te::TimePosition::fromSeconds ((double) position / 48000.0);
                synth.applyToBuffer (te::PluginRenderContext (&buffer, juce::AudioChannelSet::stereo(), 0, block, &midi, 0.0, { t, t + te::TimeDuration::fromSeconds (block / 48000.0) }, false, false, false, false));
            }
        }

        static constexpr int block = 512;
        Origin2& synth;
        juce::AudioBuffer<float> buffer { 2, block };
        juce::int64 position = 0;
    };

    /** La letra y los menús de Valley, que sin la ventana principal no están puestos. */
    struct Dressed
    {
        Dressed()       { juce::LookAndFeel::setDefaultLookAndFeel (&look); }
        ~Dressed()      { juce::LookAndFeel::setDefaultLookAndFeel (nullptr); }
        ValleyLookAndFeel look;
    };

    void write (const juce::Image& image, const juce::File& file)
    {
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (image, out);
    }
}

void captureWindow (AudioEngine& audio, Origin2& synth, const juce::var& options, const juce::File& folder, std::function<void (const juce::String& name, double ms)> report)
{
    const Dressed dressed;
    te::Plugin::Ptr keep (&synth);
    juce::String note;
    if (const int preset = options.getProperty ("preset", 0); preset > 0) synth.loadPreset (Presets::factory()[(size_t) (preset - 1)].patch, note);
    if (auto* settings = options.getProperty ("set", {}).getDynamicObject())
        for (auto& v : settings->getProperties())
            for (int i = 0; i < numParams; ++i)
                if (synth.getSpecs()[(size_t) i].id == v.name.toString()) synth.getParam (i).setParameter ((float) (double) v.value, juce::sendNotificationSync);

    if (LfoCurve shape; shape.read (options.getProperty ("shape", {}).toString().toStdString())) { synth.setShape (0, shape); synth.setMany ({ { lfo (0, lfoShape), (float) drawn } }, "prueba"); }
    synth.finishLoading();
    Player player (synth);
    Canvas canvas (audio, synth, nullptr);
    canvas.setVisible (true);
    canvas.getSynthPage().getFilters().show (options.getProperty ("tab", 0));                      // 0 y 1, los filtros; 2, la saturación
    canvas.getShared().focus = options.getProperty ("focus", 0);
    canvas.getFxPage().show (options.getProperty ("fx", 0));                                        // el efecto, 0–6
    canvas.getEnvelopes().pick (options.getProperty ("env", 0));                                    // 4: el Follower
    canvas.getLfos().pick (options.getProperty ("lfo", 0));                                         // 8: el secuenciador
    std::vector<juce::MidiMessage> notes;
    for (int n : { 48, 55, 60 }) notes.push_back (juce::MidiMessage::noteOn (1, n, 0.8f));
    player.run (30, notes);
    const auto frames = [&] (int n) { for (int i = 0; i < n; ++i) { player.run (3); canvas.tick(); } };

    // Los modelos de filtro, elegidos uno a uno desde su panel: doce por hoja
    if (auto* models = options.getProperty ("models", {}).getArray())
    {
        auto& panel = canvas.getSynthPage().getFilters();
        constexpr int across = 2, down = 6;
        const int w = panel.getWidth(), h = panel.getHeight();
        juce::Image sheet;
        for (int i = 0; i < models->size(); ++i)
        {
            const int cell = i % (across * down);
            if (cell == 0) sheet = juce::Image (juce::Image::RGB, w * across, h * down, true);
            panel.pickModel ((*models)[i]);
            frames (8);
            juce::Graphics g (sheet);
            g.drawImageAt (canvas.createComponentSnapshot (canvas.getLocalArea (&panel, panel.getLocalBounds())), (cell % across) * w, (cell / across) * h);
            if (cell == across * down - 1 || i == models->size() - 1) write (sheet, folder.getChildFile ("origin2_models_" + juce::String (i / (across * down) + 1) + ".png"));
        }
        return;
    }

    for (auto& s : *options.getProperty ("scales", juce::Array<juce::var> { 1.0 }).getArray())
        for (int page = 0; page < 4; ++page)
        {
            const float scale = (float) (double) s;
            canvas.showPage (page);
            frames (4);
            auto image = canvas.createComponentSnapshot (canvas.getLocalBounds(), true, scale);
            juce::Thread::sleep (160);                                                              // el fondo se rehace cuando el tamaño lleva un momento quieto
            image = canvas.createComponentSnapshot (canvas.getLocalBounds(), true, scale);
            frames (2);
            const double t = juce::Time::getMillisecondCounterHiRes();
            image = canvas.createComponentSnapshot (canvas.getLocalBounds(), true, scale);
            const char* const names[] = { "synth", "matrix", "settings", "effects" };
            report (juce::String (names[page]) + "@" + juce::String (scale, 2), juce::Time::getMillisecondCounterHiRes() - t);
            write (image, folder.getChildFile ("origin2_" + juce::String (names[page]) + "_" + juce::String (juce::roundToInt (scale * 100)) + ".png"));
        }

    // Cada oscilador en grande
    canvas.showPage (0);
    for (int o = 0; o < numOscs; ++o)
    {
        canvas.getSynthPage().expand (o);
        frames (6);
        const float scale = (float) (double) options.getProperty ("editorScale", 1.0);
        auto image = canvas.createComponentSnapshot (canvas.getLocalBounds(), true, scale);
        frames (2);
        const double t = juce::Time::getMillisecondCounterHiRes();
        image = canvas.createComponentSnapshot (canvas.getLocalBounds(), true, scale);
        report ("editor " + letterOf (o), juce::Time::getMillisecondCounterHiRes() - t);
        write (image, folder.getChildFile ("origin2_editor" + letterOf (o) + "_" + juce::String (juce::roundToInt (scale * 100)) + ".png"));
    }
    canvas.getSynthPage().expand (-1);

    // El LFO en grande
    if (juce::roundToInt (canvas.getShared().value (lfo (juce::jmin (numLfos - 1, canvas.getLfos().getShown()), lfoShape))) >= 0 && canvas.getLfos().getShown() < numLfos)
    {
        canvas.openLfoEditor (true);
        frames (6);
        const float scale = (float) (double) options.getProperty ("editorScale", 1.0);
        canvas.createComponentSnapshot (canvas.getLocalBounds(), true, scale);
        juce::Thread::sleep (160);
        write (canvas.createComponentSnapshot (canvas.getLocalBounds(), true, scale), folder.getChildFile ("origin2_lfo_" + juce::String (juce::roundToInt (scale * 100)) + ".png"));
        canvas.openLfoEditor (false);
    }

    // El buscador, con una variación hecha
    canvas.openBrowser (true);
    if (options.getProperty ("vary", true)) synth.vary ({ 4711, 30, lockSub | lockTuning | lockLevel });
    frames (8);
    for (float scale : { 1.0f, (float) (double) options.getProperty ("editorScale", 1.0) })
    {
        canvas.createComponentSnapshot (canvas.getLocalBounds(), true, scale);
        juce::Thread::sleep (160);
        write (canvas.createComponentSnapshot (canvas.getLocalBounds(), true, scale), folder.getChildFile ("origin2_presets_" + juce::String (juce::roundToInt (scale * 100)) + ".png"));
    }
    canvas.openBrowser (false);
    synth.backToOriginal();

    // Mientras se arrastra el LFO 1 hacia Cutoff
    canvas.showPage (0);
    frames (2);
    auto& shared = canvas.getShared();
    shared.onCarry (fromLfo, { 740, 500 }, false);
    canvas.tick();
    write (canvas.createComponentSnapshot (canvas.getLocalBounds(), true, 1.0f), folder.getChildFile ("origin2_arrastrar_100.png"));
    shared.onCarry (fromLfo, { 0, 0 }, true);

    auto rack = createRackView (audio, synth);
    rack->setSize (700, 190);
    write (rack->createComponentSnapshot (rack->getLocalBounds(), true, 1.0f), folder.getChildFile ("origin2_fila_100.png"));
}

//==============================================================================
namespace
{
    template <typename Type>
    void collect (juce::Component& c, std::vector<Type*>& into)
    {
        for (auto* child : c.getChildren())
        {
            if (auto* t = dynamic_cast<Type*> (child)) into.push_back (t);
            collect (*child, into);
        }
    }
    template <typename Type>
    Type* find (juce::Component& c, const juce::String& title)
    {
        std::vector<Type*> all;
        collect (c, all);
        for (auto* t : all) if (t->getTitle() == title) return t;
        return nullptr;
    }

    /** Lo que recibiría un componente con el ratón de verdad: pulsar, arrastrar y soltar. */
    struct Mouse
    {
        juce::MouseEvent event (juce::Component& c, juce::Point<float> at, juce::Point<float> from, bool shift, int clicks) const
        {
            const auto now = juce::Time::getCurrentTime();
            const auto mods = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | (shift ? juce::ModifierKeys::shiftModifier : 0));
            return { juce::Desktop::getInstance().getMainMouseSource(), at, mods, juce::MouseInputSource::defaultPressure, 0, 0, 0, 0, &c, &c, now, from, now, clicks, at != from };
        }
        void drag (juce::Component& c, juce::Point<float> from, juce::Point<float> to, bool shift = false) const
        {
            c.mouseDown (event (c, from, from, shift, 1));
            for (int i = 1; i <= 4; ++i) c.mouseDrag (event (c, from + (to - from) * ((float) i * 0.25f), from, shift, 1));
            c.mouseUp (event (c, to, from, shift, 1));
        }
        void doubleClick (juce::Component& c, juce::Point<float> at) const      { c.mouseDoubleClick (event (c, at, at, false, 2)); }
    };

    void wait (int ms)          { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

    double contrast (juce::Colour a, juce::Colour b)
    {
        const auto light = [] (juce::Colour c)
        {
            const auto line = [] (float v) { return v <= 0.04045f ? v / 12.92 : std::pow ((v + 0.055) / 1.055, 2.4); };
            return 0.2126 * line (c.getFloatRed()) + 0.7152 * line (c.getFloatGreen()) + 0.0722 * line (c.getFloatBlue()) + 0.05;
        };
        const double x = light (a), y = light (b);
        return x > y ? x / y : y / x;
    }
}

void checkWindow (AudioEngine& audio, te::AudioTrack& track, const juce::File& folder, const std::function<void (bool, const juce::String&)>& say)
{
    auto* synth = dynamic_cast<Origin2*> (audio.setNativeInstrument (track, Origin2::xmlTypeName));
    if (synth == nullptr) { say (false, "ventana: no hay instrumento"); return; }
    te::Plugin::Ptr keep (synth);
    juce::String note;
    synth->loadPreset (Presets::factory()[0].patch, note);
    synth->finishLoading();
    auto& undo = audio.getEdit().getUndoManager();
    const auto value = [synth] (int i) { return synth->getParam (i).getCurrentValue(); };
    const auto position = [synth] (int i) { return synth->getParam (i).getCurrentNormalisedValue(); };
    const Mouse mouse;

    {
        Canvas canvas (audio, *synth, nullptr);
        canvas.addToDesktop (0);
        canvas.setVisible (true);
        wait (120);
        auto* tab = find<Tab> (canvas, "LFO 1");
        auto* cutoff = find<Knob> (canvas, "Filter 1 Cutoff");
        auto* fine = find<Knob> (canvas, "OSC A Fine");
        say (tab != nullptr && cutoff != nullptr && fine != nullptr, txt ("ventana: están la pestaña del LFO 1 y los mandos"));
        if (tab == nullptr || cutoff == nullptr || fine == nullptr) return;
        const auto middle = [] (juce::Component& c) { return juce::Point<float> ((float) c.getWidth() * 0.5f, 15.0f + ((float) c.getHeight() - 31.0f) * 0.5f); };

        // ── Arrastrar el LFO 1 hasta Cutoff
        synth->setMany ({ { filterCutoff, hzToPitch (600) } }, "prueba");
        undo.beginNewTransaction();
        const juce::Point<float> start (30.0f, 12.0f), there = tab->getLocalPoint (cutoff, middle (*cutoff));
        tab->mouseDown (mouse.event (*tab, start, start, false, 1));
        tab->mouseDrag (mouse.event (*tab, there, start, false, 1));
        const bool lit = canvas.getShared().carried == fromLfo && canvas.getShared().carriedOver == toCutoff;
        tab->mouseUp (mouse.event (*tab, there, start, false, 1));
        const auto wired = [&] { return juce::roundToInt (value (route (0, routeSource))) == fromLfo && juce::roundToInt (value (route (0, routeDest))) == toCutoff; };
        say (lit && wired() && std::abs (value (route (0, routeAmount)) - 25.0f) < 0.1f && canvas.getShared().carried == noSource, "ventana: arrastrar LFO 1 hasta Cutoff lo ilumina y al soltar lo conecta al 25 %");
        undo.undo();
        const bool gone = ! wired() && value (route (0, routeAmount)) == 0.0f;
        undo.redo();
        say (gone && wired(), "ventana: conectar es un solo paso de deshacer");
        canvas.tick();

        // ── El aro mueve la cantidad, no el mando
        const float cut = value (filterCutoff);
        const auto ring = middle (*cutoff).translated (0.0f, -(58.0f * 0.5f + 9.5f));
        mouse.drag (*cutoff, ring, ring.translated (0.0f, -19.0f));
        const float amount = value (route (0, routeAmount));
        say (amount > 35.0f && value (filterCutoff) == cut, fmt ("ventana: tirar del aro cambia la modulación (25 → %.0f %%) y no el corte", amount));
        undo.undo();
        say (std::abs (value (route (0, routeAmount)) - 25.0f) < 0.1f, "ventana: y se deshace de una vez");

        // ── Arrastrar, fino, doble clic y valor escrito
        const auto c = middle (*fine);
        const float before = position (osc (0, oscFine));
        mouse.drag (*fine, c, c.translated (0.0f, -38.0f));
        const float coarse = position (osc (0, oscFine)) - before;
        undo.undo();
        const bool back = std::abs (position (osc (0, oscFine)) - before) < 1.0e-5f;
        mouse.drag (*fine, c, c.translated (0.0f, -38.0f), true);
        const float slow = position (osc (0, oscFine)) - before;
        say (std::abs (coarse - 0.2f) < 0.01f && back && std::abs (slow - 0.02f) < 0.002f, fmt ("ventana: arrastrar mueve el mando, con Shift diez veces menos (%.3f y %.3f), y un gesto se deshace de una vez", coarse, slow));
        mouse.doubleClick (*fine, c);
        say (value (osc (0, oscFine)) == 0.0f, "ventana: doble clic, al valor de serie");

        const auto type = [&] (Control& on, const juce::String& text)
        {
            on.typeValue();
            // El campo que se abre encima del mando; el del buscador está siempre
            const auto open = [&]
            {
                std::vector<juce::TextEditor*> all;
                collect (canvas, all);
                for (auto* f : all) if (f->getParentComponent() == &canvas) return f;
                return (juce::TextEditor*) nullptr;
            };
            auto* field = open();
            if (field == nullptr) return false;
            field->setText (text, false);
            field->onReturnKey();
            wait (60);
            return open() == nullptr;
        };
        const bool typed = type (*cutoff, "880 hz") && std::abs (value (filterCutoff) - 81.0f) < 0.01f;
        const bool kept = type (*cutoff, "no es un valor") && std::abs (value (filterCutoff) - 81.0f) < 0.01f;
        undo.undo();
        say (typed && kept, "ventana: el valor se escribe con su unidad, y lo que no se entiende no cambia nada");

        // ── Rueda y flechas: un gesto acaba cuando se para
        const float rest = position (osc (0, oscFine));
        juce::MouseWheelDetails turn { 0.0f, 0.12f, false, false, false };
        for (int i = 0; i < 5; ++i) fine->mouseWheelMove (mouse.event (*fine, c, c, false, 0).withNewPosition (c), turn);
        const bool rolled = position (osc (0, oscFine)) > rest + 0.03f;
        wait (700);
        undo.undo();
        const bool unrolled = std::abs (position (osc (0, oscFine)) - rest) < 1.0e-5f;
        for (int i = 0; i < 3; ++i) fine->keyPressed (juce::KeyPress (juce::KeyPress::upKey));
        const float up = position (osc (0, oscFine)) - rest;
        wait (700);
        undo.undo();
        say (rolled && unrolled && std::abs (up - 0.03f) < 0.002f && std::abs (position (osc (0, oscFine)) - rest) < 1.0e-5f, "ventana: la rueda y las flechas van por pasos, y cada tanda se deshace entera");
        // Y lo que se guardaría en el proyecto es lo que suena
        const auto stored = [synth] (int i) { return std::abs ((float) synth->state.getProperty (juce::Identifier (synth->getSpecs()[(size_t) i].id), synth->getSpecs()[(size_t) i].def) - synth->getParam (i).getCurrentExplicitValue()) < 1.0e-4f; };
        bool kept_ = true;
        for (int i = 0; i < numParams; ++i) kept_ = kept_ && stored (i);
        say (kept_, "ventana: tras deshacer, lo que se guarda es lo que suena");
        say (canvas.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)) && ! canvas.keyPressed (juce::KeyPress ('a')) && ! fine->keyPressed (juce::KeyPress ('a')), "ventana: el espacio va a Valley y las letras quedan libres para tocar");

        // ── La tabla de Mod Matrix enseña la misma ruta
        canvas.showPage (1);
        auto* from = find<Push> (canvas, "Slot 1 Source");
        auto* to = find<Push> (canvas, "Slot 1 Destination");
        auto* remove = find<Push> (canvas, "Remove Slot 1");
        say (from != nullptr && to != nullptr && from->getButtonText() == "LFO 1" && to->getButtonText() == "Filter 1 Cutoff", txt ("ventana: Mod Matrix enseña lo mismo que el aro"));
        if (remove != nullptr) remove->onClick();
        say (! wired(), txt ("ventana: y desde ahí se quita"));

        // ── Todo lo que se puede ver: las tres páginas, cada motor en los tres osciladores y cada oscilador en grande
        const auto everyView = [&] (const std::function<void (const juce::String&)>& look)
        {
            for (int e = 0; e < numOscEngines; ++e)
            {
                canvas.showPage (0);
                synth->setMany ({ { osc (0, oscEngine), (float) e }, { osc (1, oscEngine), (float) e }, { osc (2, oscEngine), (float) e } }, "prueba");
                for (int o = -1; o < numOscs; ++o)
                {
                    canvas.getSynthPage().expand (o);
                    canvas.tick();
                    look ("motor " + juce::String (e) + (o < 0 ? juce::String() : ", " + letterOf (o) + " en grande"));
                }
                canvas.getSynthPage().expand (-1);
            }
            // Los dos filtros, con un modelo de cada clase, y la saturación
            for (int f = 0; f < numFilters; ++f)
                for (int m : { (int) ladderLow24, (int) formant, (int) combPlus })
                {
                    synth->setMany ({ { flt (f, fltModel), (float) m } }, "prueba");
                    canvas.getSynthPage().getFilters().show (f);
                    canvas.tick();
                    look ("filtro " + juce::String (f + 1) + ", modelo " + juce::String (m));
                }
            canvas.getSynthPage().getFilters().show (PathNode::saturation);
            canvas.tick();
            look (txt ("saturación"));
            canvas.getSynthPage().getFilters().show (0);
            synth->setMany ({ { filterModel, (float) ladderLow24 }, { flt (1, fltModel), (float) ladderLow24 } }, "prueba");
            for (int page = 1; page < 3; ++page) { canvas.showPage (page); canvas.tick(); look (page == 1 ? "Mod Matrix" : "Settings"); }
            // Los siete efectos, el Follower y el secuenciador
            canvas.showPage (3);
            for (int k = 0; k < numFx; ++k) { canvas.getFxPage().show (k); canvas.tick(); look ("efecto " + juce::String (fxName (k))); }
            canvas.getFxPage().show (0);
            canvas.getEnvelopes().pick (numEnvs);
            canvas.getLfos().pick (numLfos);
            canvas.tick();
            look ("Follower y secuenciador");
            canvas.getEnvelopes().pick (0);
            canvas.getLfos().pick (0);
            for (int l = 0; l < numLfos; ++l) { canvas.getLfos().pick (l); canvas.openLfoEditor (true); canvas.tick(); look ("editor del LFO " + juce::String (l + 1)); canvas.openLfoEditor (false); }
            canvas.getLfos().pick (0);
            synth->setMany ({ { osc (0, oscEngine), 0.0f }, { osc (1, oscEngine), 0.0f }, { osc (2, oscEngine), 0.0f } }, "prueba");
            canvas.showPage (0);
            canvas.tick();
        };
        {
            std::set<int> reached;
            everyView ([&] (const juce::String&)
            {
                for (int k = 0; k < numLfos; ++k)
                {
                    for (auto* name : { "ENV ", "LFO " })
                        if (auto* t = find<Tab> (canvas, name + juce::String (k + 1))) { t->mouseDown (mouse.event (*t, start, start, false, 1)); t->mouseUp (mouse.event (*t, start, start, false, 1)); }
                    std::vector<Control*> all;
                    collect (canvas, all);
                    for (auto* x : all) if (x->isShowing() || dynamic_cast<LfoPanel*> (x->getParentComponent()) != nullptr) reached.insert (x->getIndex());
                }
                // Los que no son un mando: los pasos se dibujan, los efectos se arrastran a su sitio, y Via es un menú
                canvas.getLfos().pick (numLfos);
                canvas.getEnvelopes().pick (numEnvs);
                std::vector<Control*> all;
                collect (canvas, all);
                for (auto* x : all) if (x->isShowing()) reached.insert (x->getIndex());
                if (auto* steps = find<SeqScreen> (canvas, "Sequencer Steps"); steps != nullptr && steps->isShowing()) for (int i = 0; i < numSteps; ++i) reached.insert (seqStep0 + i);
                for (int k = 0; k < numFx; ++k) if (canvas.getFxPage().getModule (k).isShowing()) { reached.insert (fxp (fxSlot + k)); reached.insert (fxp (fxLane + k)); }
                for (int r = 0; r < numRoutes; ++r) if (auto* v = find<Push> (canvas, "Slot " + juce::String (r + 1) + " Via"); v != nullptr && v->isShowing()) reached.insert (valley::origin2::route (r, routeVia));
                canvas.getLfos().pick (0);
                canvas.getEnvelopes().pick (0);
            });
            juce::StringArray missing;
            for (int i = 0; i < numParams; ++i)
            {
                const auto id = synth->getSpecs()[(size_t) i].id;
                // Las curvas se arrastran en el dibujo; el origen y el destino, en sus menús
                const bool elsewhere = (id.startsWith ("env") && id.contains ("Curve")) || (id.startsWith ("mod") && (id.endsWith ("Source") || id.endsWith ("Dest")));
                if (reached.count (i) == 0 && ! elsewhere) missing.add (id);
            }
            say (missing.isEmpty(), txt ("ventana: todos los parámetros tienen su mando a la vista  ") + missing.joinIntoString (" "));
        }

        // ── Nada se sale ni se pisa, y todo tiene nombre
        {
            juce::StringArray wrong;
            int seen = 0;
            everyView ([&] (const juce::String& where)
            {
                const std::function<void (juce::Component&)> look = [&] (juce::Component& parent)
                {
                    const auto isControl = [] (juce::Component* x) { return dynamic_cast<Control*> (x) != nullptr || dynamic_cast<Push*> (x) != nullptr || dynamic_cast<Tab*> (x) != nullptr; };
                    for (auto* a : parent.getChildren())
                    {
                        if (! a->isVisible() || dynamic_cast<juce::TooltipWindow*> (a) != nullptr) continue;
                        seen += isControl (a) ? 1 : 0;
                        if (! parent.getLocalBounds().contains (a->getBounds())) wrong.addIfNotAlreadyThere (where + ", fuera: " + a->getTitle());
                        if (isControl (a) && a->getTitle().isEmpty()) wrong.addIfNotAlreadyThere (where + ", sin nombre en " + parent.getTitle());
                        for (auto* b : parent.getChildren())
                            if (a != b && b->isVisible() && isControl (a) && isControl (b) && a->getBounds().reduced (1).intersects (b->getBounds().reduced (1))) wrong.addIfNotAlreadyThere (where + ", " + a->getTitle() + " pisa " + b->getTitle());
                        look (*a);
                    }
                };
                look (canvas);
            });
            say (wrong.isEmpty() && seen > 1000, fmt ("ventana: cada mando cabe, no pisa a otro y tiene su nombre (%d mirados)  ", seen) + wrong.joinIntoString (" / "));
        }

        // ── El camino de la señal: a dónde va cada fuente, y los mandos de lo que se elige
        {
            juce::String ignored;
            synth->loadPreset (Presets::factory()[0].patch, ignored);
            synth->setMany ({ { osc (0, oscRoute), 0.0f }, { osc (1, oscRoute), 0.0f }, { osc (2, oscRoute), 0.0f }, { subRoute, (float) direct }, { filterCutoff, highestCutoff }, { filterRes, 0.0f } }, "prueba");
            auto& panel = canvas.getSynthPage().getFilters();
            canvas.tick();
            std::vector<PathNode*> nodes;
            collect (panel, nodes);
            const auto route = [&] (int o) { return juce::roundToInt (value (osc (o, oscRoute))); };
            const auto touch = [&] (juce::Component& on, juce::Point<float> at) { on.mouseDown (mouse.event (on, at, at, false, 1)); on.mouseUp (mouse.event (on, at, at, false, 1)); canvas.tick(); };
            const auto carry = [&] (int source, int from, int to)
            {
                const auto start = nodes[(size_t) from]->chip (source).getCentre(), end = nodes[(size_t) from]->getLocalPoint (nodes[(size_t) to], nodes[(size_t) to]->getLocalBounds().toFloat().getCentre());
                undo.beginNewTransaction();
                mouse.drag (*nodes[(size_t) from], start, end);
                canvas.tick();
            };
            const bool there = nodes.size() == 4 && nodes[0]->enters() == 7u && nodes[1]->enters() == 0u && nodes[3]->enters() == 8u;
            say (there, txt ("ventana: cada sitio enseña las fuentes que le llegan (A, B y C al filtro 1; el sub, directo)"));
            if (! there) return;

            carry (1, PathNode::firstFilter, PathNode::secondFilter);
            const bool moved = route (1) == throughSecond && nodes[0]->enters() == 5u && nodes[1]->enters() == 2u && canvas.getShared().focus == 1 && nodes[1]->isOn();
            carry (2, PathNode::firstFilter, PathNode::straight);
            const bool out = route (2) == direct && nodes[3]->enters() == 12u;
            undo.undo();
            const bool oneBack = route (2) == throughFilter && route (1) == throughSecond;
            undo.undo();
            canvas.tick();
            say (moved && out && oneBack && route (1) == throughFilter && nodes[0]->enters() == 7u && ! nodes[1]->isOn(), txt ("ventana: arrastrar una letra cambia por dónde va esa fuente (y enciende el filtro 2 si estaba apagado), y se deshace de una vez"));

            // Los dos a la vez solo tiene sentido en paralelo
            synth->setMany ({ { filterLink, (float) parallel }, { osc (0, oscRoute), (float) throughBoth } }, "prueba");
            canvas.tick();
            say (nodes[0]->enters() == 7u && nodes[1]->enters() == 1u, "ventana: en paralelo, una fuente puede ir a los dos filtros");
            undo.undo();

            // Lo que se elige: los mismos mandos, para el otro filtro
            touch (*nodes[1], { 60.0f, 12.0f });
            auto* other = find<Knob> (canvas, "Filter 2 Cutoff");
            const float first = value (filterCutoff), second = position (flt (1, fltCutoff));
            if (other != nullptr) mouse.drag (*other, middle (*other), middle (*other).translated (0.0f, 38.0f));
            const float down = second - position (flt (1, fltCutoff));
            undo.undo();
            say (panel.getShown() == 1 && other != nullptr && std::abs (down - 0.2f) < 0.01f && value (filterCutoff) == first && std::abs (position (flt (1, fltCutoff)) - second) < 1.0e-5f, "ventana: al elegir el filtro 2, los mandos mueven el filtro 2 y no el 1");

            // Una vocal con el corte abierto del todo no se oiría
            auto* models = find<Choice> (canvas, "Filter 2 Model");
            synth->setMany ({ { flt (1, fltCutoff), highestCutoff }, { flt (1, fltRes), 0.0f } }, "prueba");
            const int modelBefore = juce::roundToInt (value (flt (1, fltModel)));
            undo.beginNewTransaction();
            if (models != nullptr) models->onPick (formant);
            const bool voiced = juce::roundToInt (value (flt (1, fltModel))) == formant && std::abs (pitchToHz (value (flt (1, fltCutoff))) - 1000.0f) < 2.0f && value (flt (1, fltRes)) > 20.0f;
            undo.undo();
            say (voiced && juce::roundToInt (value (flt (1, fltModel))) == modelBefore && value (flt (1, fltCutoff)) == highestCutoff && value (flt (1, fltRes)) == 0.0f, "ventana: elegir una vocal lleva el corte a su centro, y se deshace todo de una vez");
            // Un paso alto con todo abierto tampoco. Al ir probando, cada modelo parte de donde estaban los mandos antes de empezar
            if (models != nullptr)
            {
                models->onPick (svfHigh24);
                const bool heard = std::abs (pitchToHz (value (flt (1, fltCutoff))) - 250.0f) < 1.0f;
                models->onPick (lowHigh);
                const bool offset_ = std::abs (value (flt (1, fltMorph)) - modelInfo (lowHigh).start) < 0.01f;
                models->onPick (svfLow24);
                say (heard && offset_ && value (flt (1, fltCutoff)) == highestCutoff && value (flt (1, fltMorph)) == 0.0f, "ventana: un paso alto baja el corte para que se oiga, y al pasar a otro vuelve a donde estaba");

                // Las flechas pasan por los ciento y pico, en el orden del menú, y a todos les cabe el nombre
                std::set<int> visited { juce::roundToInt (value (flt (1, fltModel))) };
                for (int way : { -1, 1 })
                    for (int last = -1; last != juce::roundToInt (value (flt (1, fltModel)));)
                    {
                        last = juce::roundToInt (value (flt (1, fltModel)));
                        panel.stepModel (way);
                        canvas.tick();
                        visited.insert (juce::roundToInt (value (flt (1, fltModel))));
                    }
                juce::Image paper (juce::Image::ARGB, 8, 8, true);
                juce::Graphics g (paper);
                juce::StringArray cut;
                for (int m = 0; m < numFilterModels; ++m)
                {
                    if (widthOf (font (g, 12.5f), modelInfo (m).name) > 150.0f) cut.add (modelInfo (m).name);
                    for (float v = 0; v <= 100; v += 1.0f) if (widthOf (font (g, 12.5f), juce::String (morphText (m, v))) > 110.0f) cut.addIfNotAlreadyThere (juce::String (morphText (m, v)));
                    if (widthOf (font (g, 12.5f), modelInfo (m).morph) > 50.0f) cut.addIfNotAlreadyThere (modelInfo (m).morph);
                }
                say ((int) visited.size() == numFilterModels && cut.isEmpty(), fmt ("ventana: con las flechas se pasa por los %d modelos, y los textos caben  ", (int) visited.size()) + cut.joinIntoString (" / "));
            }
            // El que se dibuja: un punto se arrastra, se deshace de una vez, y con dos clics se pone y se quita
            if (auto* drawn_ = &panel.getScreen(); models != nullptr)
            {
                models->onPick (drawnFilter);
                canvas.tick();
                const auto was = synth->getFilterDrawing (1);
                const auto at = drawn_->nodeAt (1);
                mouse.drag (*drawn_, at, at.translated (40.0f, 20.0f));
                const auto moved = synth->getFilterDrawing (1);
                canvas.tick();
                const auto now_ = drawn_->nodeAt (1);
                undo.undo();
                canvas.tick();
                const bool back_ = synth->getFilterDrawing (1) == was;
                mouse.doubleClick (*drawn_, drawn_->nodeAt (1));
                const bool removed = synth->getFilterDrawing (1).nodes[1].kind == FilterDrawing::none;
                canvas.tick();
                mouse.doubleClick (*drawn_, { 120.0f, 60.0f });
                canvas.tick();
                const bool added = synth->getFilterDrawing (1).nodes[1].kind == FilterDrawing::bell && drawn_->nodeAt (1).getDistanceFrom ({ 120.0f, 60.0f }) < 2.0f;
                mouse.drag (*drawn_, drawn_->sideButton (1).getCentre(), drawn_->sideButton (1).getCentre());
                const bool onB = value (flt (1, fltMorph)) == 100.0f && drawn_->edited() == 1;
                const auto place = synth->getFilterDrawing (1);
                mouse.drag (*drawn_, drawn_->nodeAt (1), drawn_->nodeAt (1).translated (-30.0f, 0.0f));
                const auto last_ = synth->getFilterDrawing (1);
                const bool onlyB = last_.nodes[1].at[0] == place.nodes[1].at[0] && last_.nodes[1].at[1].octaves < place.nodes[1].at[1].octaves - 0.5f;
                say (now_.getDistanceFrom (at.translated (40.0f, 20.0f)) < 1.5f && moved.nodes[1].at[1] == was.nodes[1].at[1] && back_ && removed && added && onB && onlyB,
                     fmt ("ventana: en Drawn, los puntos se arrastran, se ponen y se quitan, y A y B se tocan por separado  (%.1f %d%d%d%d%d)", now_.getDistanceFrom (at.translated (40.0f, 20.0f)), (int) back_, (int) removed, (int) added, (int) onB, (int) onlyB));
                synth->setFilterDrawing (1, was);
                synth->setMany ({ { flt (1, fltCutoff), highestCutoff }, { flt (1, fltRes), 0.0f }, { flt (1, fltMorph), 0.0f } }, "prueba");
            }
            if (models != nullptr) models->onPick (svfLow24);
            say (juce::roundToInt (value (flt (1, fltModel))) == svfLow24 && value (flt (1, fltCutoff)) == highestCutoff, txt ("ventana: y los demás modelos no tocan el corte"));

            // Las dos curvas en la misma pantalla: el número de la otra la elige
            synth->setMany ({ { flt (1, fltOn), 1.0f }, { filterCutoff, hzToPitch (300) }, { flt (1, fltCutoff), hzToPitch (3000) } }, "prueba");
            canvas.tick();
            auto* screen = find<FilterScreen> (panel, "Filter Curve");
            if (screen != nullptr) touch (*screen, screen->handle (0));
            say (screen != nullptr && panel.getShown() == 0 && std::abs (value (filterCutoff) - hzToPitch (300)) < 0.01f, "ventana: tocar el tirador del otro filtro lo elige, sin moverlo");

            // La saturación: la curva y su banda
            touch (*nodes[2], { 60.0f, 12.0f });
            auto* bend = find<SaturationScreen> (panel, "Saturation Curve");
            synth->setMany ({ { satOn, 1.0f }, { satDrive, 12.0f }, { satBias, 0.0f }, { satTone, hzToPitch (2500) }, { satProtect, hzToPitch (100) } }, "prueba");
            canvas.tick();
            if (bend != nullptr)
            {
                mouse.drag (*bend, { 90.0f, 80.0f }, { 116.0f, 50.0f });
                const float drive = value (satDrive), bias = value (satBias);
                undo.undo();
                const bool whole = value (satDrive) == 12.0f && value (satBias) == 0.0f;
                mouse.drag (*bend, bend->lineAt (true), bend->lineAt (true).translated (30.0f, 0.0f));
                const float tone = pitchToHz (value (satTone));
                undo.undo();
                mouse.drag (*bend, bend->lineAt (false), bend->lineAt (false).translated (30.0f, 0.0f));
                const float low = pitchToHz (value (satProtect));
                undo.undo();
                say (std::abs (drive - 19.2f) < 0.2f && std::abs (bias - 20.0f) < 0.5f && whole, fmt ("ventana: en la curva de la saturación, arriba es Drive (12 → %.1f dB) y de lado es Bias (%.0f %%), de una vez", drive, bias));
                say (tone > 4500.0f && tone < 5800.0f && low > 180.0f && low < 235.0f && std::abs (pitchToHz (value (satTone)) - 2500.0f) < 3.0f && std::abs (pitchToHz (value (satProtect)) - 100.0f) < 0.3f, fmt ("ventana: y las dos líneas mueven Tone (2500 → %.0f Hz) y Protect (100 → %.0f Hz)", tone, low));
            }
            else say (false, txt ("ventana: está la pantalla de la saturación"));

            // Un LFO, hasta un sitio que no se ve: soltado encima va a lo principal, y parado un momento lo abre para llegar a sus mandos
            panel.show (0);
            canvas.tick();
            const auto placeOf = [&] (juce::Component& c) { return canvas.getLocalPoint (&c, c.getLocalBounds().getCentre()); };
            const auto wiredTo = [&] (int dest) { bool any = false; for (int r = 0; r < numRoutes; ++r) any = any || (juce::roundToInt (value (valley::origin2::route (r, routeSource))) == fromLfo + 1 && juce::roundToInt (value (valley::origin2::route (r, routeDest))) == dest); return any; };
            undo.beginNewTransaction();
            canvas.getShared().onCarry (fromLfo + 1, placeOf (*nodes[2]), false);
            const bool aimed = canvas.getShared().carriedOver == toSatDrive && panel.getShown() == 0;
            canvas.getShared().onCarry (fromLfo + 1, placeOf (*nodes[2]), true);
            const bool onNode = wiredTo (toSatDrive);
            undo.undo();
            canvas.getShared().onCarry (fromLfo + 1, placeOf (*nodes[2]), false);
            canvas.tick();
            wait (420);
            canvas.tick();
            const bool opened = panel.getShown() == PathNode::saturation;
            if (auto* biasKnob = find<Knob> (panel, "Saturation Bias")) canvas.getShared().onCarry (fromLfo + 1, placeOf (*biasKnob), true);
            const bool onBias = wiredTo (toSatBias);
            undo.undo();
            say (aimed && onNode && opened && onBias && ! wiredTo (toSatBias), txt ("ventana: un LFO se suelta en Saturation, o la abre si espera encima, y llega a sus mandos"));

            // Tocar una fuente enseña su camino
            const auto pressAt = [&] (juce::Point<int> p) { const auto at = p.toFloat(); canvas.mouseDown (mouse.event (canvas, at, at, false, 1)); };
            pressAt (canvas.getSynthPage().getPosition() + juce::Point<int> (900, 8));
            const int third = canvas.getShared().focus;
            pressAt (canvas.getSynthPage().getPosition() + juce::Point<int> (60, 330));
            const int low = canvas.getShared().focus;
            pressAt (canvas.getSynthPage().getPosition() + juce::Point<int> (60, 8));
            say (third == 2 && low == subSource && canvas.getShared().focus == 0, "ventana: tocar OSC C, el sub u OSC A elige esa fuente");
            panel.show (0);
            synth->loadPreset (Presets::factory()[0].patch, ignored);
            canvas.tick();
        }

        // ── Los efectos: se arrastran a otro sitio y a otro carril, la curva del EQ se mueve con el ratón, y un LFO llega a cualquiera
        {
            canvas.showPage (3);
            auto& effects = canvas.getFxPage();
            const auto orderNow = [&] { std::array<float, numFxParams> p {}; for (int i = 0; i < numFx; ++i) p[(size_t) (fxSlot + i)] = value (fxp (fxSlot + i)); return Rack::orderOf (p.data()); };
            const auto was = orderNow();
            auto& driveBox = effects.getModule (fxDrive);
            const auto middleOf = [] (juce::Component& c) { return c.getLocalBounds().getCentre().toFloat(); };
            mouse.drag (driveBox, middleOf (driveBox), middleOf (driveBox) + (effects.cell (2, 1).getCentre() - effects.cell (0, 0).getCentre()).toFloat());
            canvas.tick();
            const auto then = orderNow();
            const bool moved = then[0] == fxEq && then[1] == fxMultiband && then[2] == fxDrive && then[3] == fxChorus && juce::roundToInt (value (fxp (fxLane + fxDrive))) == 1 && driveBox.getBounds() == effects.cell (2, 1);
            undo.undo();
            canvas.tick();
            say (moved && orderNow() == was && value (fxp (fxLane + fxDrive)) == 0.0f && driveBox.getBounds() == effects.cell (0, 0), txt ("ventana: arrastrar Drive lo pone el tercero y en el carril B, los demás se corren, y se deshace de una vez"));
            effects.getModule (fxReverb).keyPressed (juce::KeyPress (juce::KeyPress::leftKey));
            effects.getModule (fxReverb).keyPressed (juce::KeyPress (juce::KeyPress::downKey));
            const auto keyed = orderNow();
            say (keyed[5] == fxReverb && keyed[6] == fxDelay && value (fxp (fxLane + fxReverb)) == 1.0f, "ventana: y con las flechas, igual");
            undo.undo();
            undo.undo();

            effects.show (fxEq);
            synth->setMany ({ { fxp (eqOn), 1.0f }, { fxp (eqOneHz), hzToPitch (400) }, { fxp (eqOneGain), 0.0f } }, "prueba");
            canvas.tick();
            if (auto* eq = find<FxScreen> (canvas, "EQ Display"))
            {
                const auto h = eq->handles()[2];
                const float octave = (float) (eq->getWidth() - 30) / std::log2 (1000.0f);
                mouse.drag (*eq, h.at, h.at.translated (octave, -6.0f / h.perPoint));
                const float hz = pitchToHz (value (fxp (eqOneHz))), db = value (fxp (eqOneGain));
                undo.undo();
                say (std::abs (hz - 800.0f) < 8.0f && std::abs (db - 6.0f) < 0.1f && std::abs (pitchToHz (value (fxp (eqOneHz))) - 400.0f) < 0.5f && value (fxp (eqOneGain)) == 0.0f, fmt ("ventana: un punto del EQ, una octava a la derecha y 6 dB arriba (%.0f Hz, %.1f dB), y se deshace de una vez", hz, db));
            }
            else say (false, txt ("ventana: está la pantalla del EQ"));

            // Un LFO, encima de la caja de la reverb: va a su Mix; parado, la abre y llega a sus mandos
            const auto placeOf = [&] (juce::Component& c) { return canvas.getLocalPoint (&c, c.getLocalBounds().getCentre()); };
            const auto wiredTo = [&] (int source, int dest) { bool any = false; for (int r = 0; r < numRoutes; ++r) any = any || (juce::roundToInt (value (valley::origin2::route (r, routeSource))) == source && juce::roundToInt (value (valley::origin2::route (r, routeDest))) == dest); return any; };
            undo.beginNewTransaction();
            canvas.getShared().onCarry (fromSeq, placeOf (effects.getModule (fxReverb)), true);
            const bool onBox = wiredTo (fromSeq, toReverbMix);
            undo.undo();
            canvas.getShared().onCarry (fromLfo + 1, placeOf (effects.getModule (fxReverb)), false);
            canvas.tick();
            wait (420);
            canvas.tick();
            const bool opened = effects.getShown() == fxReverb;
            if (auto* decay = find<Knob> (effects, "Reverb Decay")) canvas.getShared().onCarry (fromLfo + 1, placeOf (*decay), true);
            say (onBox && opened && wiredTo (fromLfo + 1, toReverbDecay), "ventana: el SEQ se suelta en la caja de la reverb, y un LFO la abre si espera encima y llega a Decay");
            undo.undo();
            canvas.showPage (0);
        }

        // ── El editor de LFO, en pequeño y en grande: puntos, curvas, saltos, varios a la vez, pinceles, copiar y punto de bucle
        {
            canvas.getLfos().pick (1);
            synth->setMany ({ { lfo (1, lfoShape), (float) triangle } }, "prueba");
            canvas.tick();
            auto* small = find<LfoScreen> (canvas, "LFO 2 Shape");
            const auto now = [&] { return synth->getShape (1); };
            const auto isDrawn = [&] { return juce::roundToInt (value (lfo (1, lfoShape))) == drawn; };
            const auto near = [] (float a, float b) { return std::abs (a - b) < 0.012f; };
            const auto twiceOn = [&] (LfoScreen& s, juce::Point<float> at) { s.mouseDown (mouse.event (s, at, at, false, 2)); s.mouseUp (mouse.event (s, at, at, false, 2)); canvas.tick(); };
            bool moved = false, whole = false, loose = false;
            auto* snap = find<Push> (canvas, "Snap to Grid");
            const auto turnSnap = [&] (bool on) { if (snap != nullptr && snap->lit != on) { snap->onClick(); canvas.tick(); } };
            if (small != nullptr)
            {
                // Sin Snap, el punto se queda donde se suelta
                turnSnap (false);
                const auto from_ = small->pointAt (1);
                mouse.drag (*small, from_, from_.translated (0.15f * (small->pointAt (2).x - small->pointAt (1).x), 0));
                canvas.tick();
                loose = isDrawn() && std::abs (now().points[1].x - 0.325f) < 0.01f;
                undo.undo();
                canvas.tick();
                turnSnap (true);

                // Un triángulo: el pico, a la rejilla de al lado
                const auto at = small->pointAt (1);
                mouse.drag (*small, at, at.translated (small->pointAt (2).x - small->pointAt (1).x, 0).withX (at.x + 0.25f * (small->pointAt (2).x - at.x)));
                canvas.tick();
                moved = isDrawn() && now().size == 4 && near (now().points[1].x, 0.375f) && near (now().points[1].y, 1.0f);
                undo.undo();
                canvas.tick();
                whole = ! isDrawn();
            }
            say (snap != nullptr && loose, "ventana: sin Snap, un punto se queda donde se suelta");
            say (moved && whole, txt ("ventana: mover el pico de un triángulo lo convierte en dibujado y cae en la rejilla; se deshace de una vez"));

            canvas.openLfoEditor (true);
            canvas.tick();
            auto& big = canvas.getLfoEditor().getScreen();
            synth->setMany ({ { lfo (1, lfoShape), (float) sawUp } }, "prueba");
            canvas.tick();
            const auto a0 = big.pointAt (0), a1 = big.pointAt (1);
            const auto spot = [&] (float x, float y) { return juce::Point<float> (a0.x + x * (a1.x - a0.x), a0.y + (y + 1.0f) * 0.5f * (a1.y - a0.y)); };
            twiceOn (big, spot (0.51f, 0.45f));
            const bool added = isDrawn() && now().size == 3 && near (now().points[1].x, 0.5f) && near (now().points[1].y, 0.5f);
            mouse.drag (big, big.handleAt (0), big.handleAt (0).translated (0, -33.0f));
            canvas.tick();
            const bool curved = near (now().points[0].bend, 0.3f) && now().points[1].bend == 0.0f;
            twiceOn (big, big.pointAt (1));
            const bool gone = now().size == 2;
            undo.undo(); undo.undo(); undo.undo();
            canvas.tick();
            say (added && curved && gone && ! isDrawn(), "ventana: doble clic pone un punto (en la rejilla) y lo quita, el tirador curva solo su tramo, y cada cosa se deshace");

            // Elegir varios de un barrido y moverlos juntos; duplicar, copiar a otro LFO y dar la vuelta
            LfoCurve c;
            c.read ("# -1 0 -1000 0 24000 0 0 48000 500 0 72000 0 0 96000 -1000 0");
            synth->setMany ({ { lfo (1, lfoShape), (float) drawn } }, "prueba");
            synth->setShape (1, c);
            canvas.tick();
            mouse.drag (big, spot (0.2f, 0.8f), spot (0.8f, -0.3f));
            mouse.drag (big, big.pointAt (2), big.pointAt (2).translated (0, 0.25f * (a1.y - a0.y)));
            canvas.tick();
            const auto lifted = now();
            const bool together = near (lifted.points[1].y, 0.5f) && near (lifted.points[2].y, 1.0f) && near (lifted.points[3].y, 0.5f) && near (lifted.points[0].y, -1.0f) && near (lifted.points[1].x, 0.25f);
            big.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
            big.keyPressed (juce::KeyPress ('C', juce::ModifierKeys::commandModifier, 0));
            big.keyPressed (juce::KeyPress ('D', juce::ModifierKeys::commandModifier, 0));
            const bool doubled = now().size == 9 && near (now().at (0.25f), 1.0f) && near (now().at (0.75f), 1.0f);
            canvas.getLfos().pick (2);
            canvas.tick();
            big.keyPressed (juce::KeyPress ('V', juce::ModifierKeys::commandModifier, 0));
            const bool pasted = juce::roundToInt (value (lfo (2, lfoShape))) == drawn && synth->getShape (2) == lifted;
            say (together && doubled && pasted, "ventana: varios puntos se eligen de un barrido y se mueven juntos; Ctrl+D dobla la forma y Ctrl+C y Ctrl+V la llevan a otro LFO");

            // Un pincel: tres rampas de una pasada, y lo de al lado no cambia
            canvas.getLfos().pick (1);
            synth->setShape (1, c);
            canvas.tick();
            if (auto* brush = find<Push> (canvas, "Ramp Down")) brush->onClick();
            mouse.drag (big, spot (0.30f, 0.98f), spot (0.55f, 0.98f));
            canvas.tick();
            const auto painted = now();
            const bool ramps = near (painted.at (0.25f), 1.0f) && near (painted.before (0.375f), -1.0f) && near (painted.at (0.375f), 1.0f) && near (painted.at (0.5f), 1.0f) && near (painted.at (0.7f), c.at (0.7f)) && near (painted.at (0.1f), c.at (0.1f));
            undo.undo();
            canvas.tick();
            const bool clean = now() == c;
            if (auto* pointer = find<Push> (canvas, "Points")) pointer->onClick();
            say (ramps && clean, "ventana: el pincel pinta una rampa por columna sin tocar lo de al lado, y se deshace de una vez");
            canvas.openLfoEditor (false);
            synth->setMany ({ { lfo (1, lfoShape), (float) triangle } }, "prueba");
            canvas.tick();

            canvas.getLfos().pick (numLfos);
            canvas.tick();
            auto* steps = find<SeqScreen> (canvas, "Sequencer Steps");
            bool drew = false, undone = false;
            if (steps != nullptr)
            {
                const auto w = (float) steps->getWidth() - 30.0f, h = (float) steps->getHeight();
                mouse.drag (*steps, { 30.0f + w * 0.5f / 16.0f, 11.0f }, { 30.0f + w * 8.5f / 16.0f, h - 11.0f });
                drew = value (seqStep0) > 95.0f && value (seqStep0 + 8) < -95.0f && std::abs (value (seqStep0 + 4)) < 8.0f && value (seqStep0 + 9) == 0.0f;
                undo.undo();
                undone = value (seqStep0) == 0.0f && value (seqStep0 + 8) == 0.0f;
            }
            say (drew && undone, "ventana: arrastrar por los pasos los dibuja todos, y se deshace de una vez");
            canvas.getLfos().pick (0);
        }

        // ── El buscador: se busca por etiqueta, se elige, se marca, y las flechas pasan por lo encontrado
        {
            juce::String ignored;
            synth->loadPreset (Presets::factory()[0].patch, ignored);
            canvas.openBrowser (true);
            auto& browser = canvas.getBrowser();
            canvas.tick();
            const int all = (int) browser.getShown().size();
            browser.search ("granular reverb");
            const auto some = browser.getShown();
            bool right = ! some.empty() && (int) some.size() < all;
            for (auto& i : some) { const auto tags = Presets::tagsOf (i.patch); right = right && (i.file != juce::File() || (tags.contains ("Granular") && tags.contains ("Reverb"))); }
            browser.search ("zzz");
            const bool none = browser.getShown().empty();
            browser.search ("granular reverb");
            say (right && none && all >= 48 && canvas.isVisible() && ! canvas.getSynthPage().isVisible(), fmt ("ventana: el buscador encuentra por etiquetas (%d de %d con «granular reverb»)", (int) some.size(), all));

            browser.getList().selectRow (0);
            canvas.tick();
            const bool picked = synth->getPresetName() == some[0].name && ! synth->isEdited();
            canvas.getPresets().step (1);
            const bool next = some.size() < 2 || synth->getPresetName() == some[1].name;
            canvas.getPresets().step (-2);
            const bool wraps = synth->getPresetName() == some[(some.size() * 2 - 1) % some.size()].name;
            undo.undo();
            say (picked && next && wraps, "ventana: elegir uno lo carga, y las flechas pasan por lo encontrado");

            const auto favorite = Presets::factory()[3];
            const bool was = browser.isFavorite (favorite);
            browser.search ({});
            browser.setFavorite (favorite, true);
            browser.showGroup ("Favorites");
            const auto kept = browser.getShown();
            browser.setFavorite (favorite, false);
            const bool gone = std::none_of (browser.getShown().begin(), browser.getShown().end(), [&] (auto& i) { return i.name == favorite.name; });
            if (was) browser.setFavorite (favorite, true);
            browser.showGroup ("All");
            say (std::any_of (kept.begin(), kept.end(), [&] (auto& i) { return i.name == favorite.name; }) && gone, "ventana: los favoritos se guardan y se quitan");

            const auto start_ = synth->makePatch();
            auto* make = find<Push> (canvas, "New Variation");
            auto* back = find<Push> (canvas, "Original");
            if (back == nullptr) for (std::vector<Push*> pushes; back == nullptr && pushes.empty();) { collect (canvas, pushes); for (auto* p : pushes) if (p->getName() == "Original") back = p; }
            if (make != nullptr) make->onClick();
            canvas.tick();
            const bool varied = synth->isVaried();
            if (back != nullptr) back->onClick();
            canvas.tick();
            say (make != nullptr && back != nullptr && varied && ! synth->isVaried() && ! synth->isEdited() && juce::JSON::toString (synth->makePatch()["params"]) == juce::JSON::toString (start_["params"]), "ventana: New Variation cambia el sonido y Original lo devuelve");
            write (canvas.createComponentSnapshot (canvas.getLocalBounds(), true, 1.0f), folder.getChildFile ("origin2_presets_100.png"));
            canvas.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
            say (! browser.isVisible() && canvas.getSynthPage().isVisible(), "ventana: Escape cierra el buscador");
            synth->loadPreset (Presets::factory()[0].patch, ignored);
            canvas.tick();
        }

        // ── Soltar un audio en OSC B: se ilumina, pasa a Granular y se deshace de una vez
        {
            AudioPiece piece;
            piece.name = "Suelto";
            piece.sampleRate = 48000.0;
            for (int i = 0; i < 24000; ++i) piece.left.push_back (0.5f * std::sin (0.0288f * (float) i));
            auto& page = canvas.getSynthPage();
            const juce::Point<int> overB (550, 200);
            canvas.audioOver (overB, true);
            const bool aimed = page.oscillatorAt (overB - page.getPosition()) == 1;
            juce::String error;
            const bool dropped = canvas.audioDropped (piece, overB, error);
            canvas.tick();
            const bool in = juce::roundToInt (value (osc (1, oscEngine))) == granular && value (osc (1, oscOn)) > 0.5f && Origin2::textureName (synth->getTextureId (1)) == "Suelto" && ! Origin2::isSample (synth->getTextureId (0));
            undo.undo();
            canvas.tick();
            say (aimed && dropped && in && juce::roundToInt (value (osc (1, oscEngine))) == wavetable && ! Origin2::isSample (synth->getTextureId (1)), "ventana: un audio soltado en OSC B entra en sus granos, y se deshace de una vez");
        }

        // ── Cambiar dos osciladores de sitio no cambia el sonido, ni aunque se modulen entre ellos o los mueva un LFO
        {
            juce::String ignored;
            synth->loadPreset (Presets::factory()[0].patch, ignored);
            synth->setMany ({ { osc (0, oscEngine), (float) harmonic }, { osc (0, oscModType), (float) phaseMod }, { osc (0, oscModSource), (float) modFromB }, { osc (0, oscUnison), 3.0f }, { osc (1, oscOn), 1.0f }, { osc (1, oscSemi), 7.0f }, { osc (1, oscPan), -40.0f },
                              { osc (2, oscOn), 1.0f }, { osc (2, oscModType), (float) ringMod }, { osc (2, oscModSource), (float) modFromA }, { osc (2, oscSemi), 12.0f },
                              { route (0, routeSource), (float) fromLfo }, { route (0, routeDest), (float) (toModAmount + 0) }, { route (0, routeAmount), 40.0f }, { route (1, routeSource), (float) fromLfo }, { route (1, routeDest), (float) (toPosition + 1) }, { route (1, routeAmount), 30.0f } }, "prueba");
            synth->finishLoading();
            const auto hear = [&]
            {
                synth->flushPluginStateToValueTree();
                auto p = audio.getEdit().getPluginCache().createNewPlugin (synth->state.createCopy());
                auto& o = *dynamic_cast<Origin2*> (p.get());
                o.finishLoading();
                Player player (o);
                std::vector<float> heard;
                player.run (1, { juce::MidiMessage::noteOn (1, 48, 0.8f), juce::MidiMessage::noteOn (1, 55, 0.8f) });
                for (int k = 0; k < 60; ++k) { player.run (1); for (int c = 0; c < 2; ++c) heard.insert (heard.end(), player.buffer.getReadPointer (c), player.buffer.getReadPointer (c) + Player::block); }
                return heard;
            };
            const auto apart = [] (const std::vector<float>& x, const std::vector<float>& y) { float worst = 0; for (size_t i = 0; i < std::min (x.size(), y.size()); ++i) worst = std::max (worst, std::abs (x[i] - y[i])); return worst; };
            const auto one = hear();
            copyOscillator (canvas.getShared(), 0, 1, true);
            const bool moved = juce::roundToInt (value (osc (1, oscEngine))) == harmonic && juce::roundToInt (value (osc (1, oscModSource))) == modFromA && juce::roundToInt (value (osc (2, oscModSource))) == modFromB && juce::roundToInt (value (route (0, routeDest))) == toModAmount + 1;
            const auto two = hear();
            float loudest = 0;
            for (float x : one) loudest = std::max (loudest, std::abs (x));
            say (moved && loudest > 0.02f && apart (one, two) < 1.0e-4f, fmt ("ventana: cambiar A y B de sitio suena igual (diferencia %.6f)", apart (one, two)));
            undo.undo();
            synth->loadPreset (Presets::factory()[0].patch, ignored);
        }

        struct Pair { juce::String what; juce::Colour text, back; };
        juce::StringArray pale;
        for (auto p : { Pair { "texto sobre metal", tone::text, tone::metal }, { "texto secundario sobre metal", tone::soft, juce::Colour (0xffc6bdb5) }, { "texto sobre pantalla", tone::trace, tone::screen }, { "ejes sobre pantalla", tone::faint, tone::screen },
                        { txt ("texto sobre ámbar"), tone::text, tone::amber }, { txt ("ámbar sobre hueco"), tone::amber, tone::groove }, { "texto sobre casilla", tone::text, juce::Colour (0xffc6bdb5) } })
            if (contrast (p.text, p.back) < 4.5) pale.add (p.what + fmt (" %.1f", contrast (p.text, p.back)));
        say (pale.isEmpty(), txt ("ventana: todos los textos, con contraste de 4,5 o más  ") + pale.joinIntoString (" / "));
        canvas.showPage (0);
    }

    // ── La ventana de verdad: se abre, guarda su forma, y desaparece con el instrumento sin protestar
    {
        synth->showWindowExplicitly();
        wait (400);
        auto* window = dynamic_cast<juce::Component*> (synth->windowState->pluginWindow.get());
        say (window != nullptr && window->isShowing(), "ventana: se abre desde la pista");
        if (window != nullptr)
        {
            window->setSize (window->getWidth() * 4 / 5, window->getHeight() * 4 / 5);
            wait (250);
            std::vector<Canvas*> canvases;
            collect (*window, canvases);
            const auto area = canvases.empty() ? juce::Rectangle<int>() : window->getLocalArea (canvases[0], canvases[0]->getLocalBounds());
            // Ni cortada ni con franjas: el dibujo ocupa la ventana entera
            say (! canvases.empty() && std::abs (area.getWidth() - window->getWidth()) <= 2 && std::abs (area.getHeight() - window->getHeight()) <= 2,
                 txt ("ventana: al cambiar de tamaño ocupa la ventana, entera  ") + area.toString() + " en " + window->getLocalBounds().toString());
            // Con otra forma a la fuerza (Windows no deja; en Linux, sí), se ve entera y centrada
            window->setSize (1000, 900);
            wait (250);
            const auto forced = canvases.empty() ? juce::Rectangle<int>() : window->getLocalArea (canvases[0], canvases[0]->getLocalBounds());
            say (! forced.isEmpty() && window->getLocalBounds().expanded (1).contains (forced) && std::abs (forced.getCentreX() - window->getWidth() / 2) <= 2 && std::abs (forced.getCentreY() - window->getHeight() / 2) <= 2,
                 txt ("ventana: y con otra forma a la fuerza no se corta  ") + forced.toString() + " en " + window->getLocalBounds().toString());
        }
        {
            // Windows pregunta por la ventana con su marco: la forma tiene que ser la de lo de dentro. Aquí, con un marco de mentira
            juce::Component content;
            WindowLimits limits (content, 0.72f, 3.0f);
            const juce::BorderSize<int> frame (31, 8, 8, 8);
            limits.pretend = frame;
            juce::StringArray wrong;
            const auto old = frame.addedTo (juce::Rectangle<int> (100, 100, 1320, 880));
            for (auto wanted : { juce::Rectangle<int> (100, 100, 1056, 704), { 100, 100, 700, 300 }, { 100, 100, 1500, 880 }, { 100, 100, 1320, 1000 }, { 100, 100, 9000, 9000 } })
                for (int edge = 0; edge < 4; ++edge)        // moverla sin más, y tirar del borde derecho, del de abajo y de la esquina
                {
                    auto outer = frame.addedTo (wanted);
                    limits.checkBounds (outer, old, { 0, 0, 20000, 20000 }, false, false, edge >= 2, edge == 1 || edge == 3);
                    const auto inside = frame.subtractedFrom (outer);
                    if (std::abs (inside.getWidth() - inside.getHeight() * 1.5) > 1.5 || inside.getWidth() < 950 || inside.getWidth() > 3960) wrong.add (inside.toString());
                }
            say (wrong.isEmpty(), txt ("ventana: con la barra de título de Windows conserva su forma  ") + wrong.joinIntoString (" / "));
        }
        {
            // Lo que cuesta un fotograma: todo lo que se mueve con tres notas sonando y las tres posiciones moduladas (sin tarjeta gráfica)
            te::Plugin::Ptr loose = audio.getEdit().getPluginCache().createNewPlugin (Origin2::xmlTypeName, {});
            auto& other = *dynamic_cast<Origin2*> (loose.get());
            other.setMany ({ { osc (1, oscOn), 1.0f }, { osc (2, oscOn), 1.0f }, { route (0, routeSource), 1.0f }, { route (0, routeDest), (float) toPosition }, { route (0, routeAmount), 30.0f }, { route (1, routeSource), 1.0f }, { route (1, routeDest), (float) toPosition + 1 },
                             { route (1, routeAmount), 30.0f }, { route (2, routeSource), 1.0f }, { route (2, routeDest), (float) toCutoff }, { route (2, routeAmount), -30.0f } }, "prueba");
            other.finishLoading();
            Canvas canvas (audio, other, nullptr);
            canvas.setVisible (true);
            Player p (other);
            p.run (4, { juce::MidiMessage::noteOn (1, 48, 0.8f), juce::MidiMessage::noteOn (1, 55, 0.8f), juce::MidiMessage::noteOn (1, 60, 0.8f) });
            juce::Image image (juce::Image::ARGB, Canvas::width, Canvas::height, true);
            std::vector<juce::Component*> live;
            for (auto* name : { "Filter Curve", "ENV 1 Curve", "LFO 1 Shape", "Output Level", "Filter 1 Cutoff" }) if (auto* c = find<juce::Component> (canvas, name)) live.push_back (c);
            std::vector<TableScreen*> tables;
            collect (canvas, tables);
            double sum = 0;
            constexpr int frames = 40;
            for (int i = 0; i < frames; ++i)
            {
                p.run (3);
                const double t = juce::Time::getMillisecondCounterHiRes();
                canvas.tick();
                juce::Graphics g (image);
                const auto paint = [&] (juce::Component& c, juce::Rectangle<int> r) { juce::Graphics::ScopedSaveState state (g); g.reduceClipRegion (canvas.getLocalArea (&c, r)); canvas.paintEntireComponent (g, false); };
                for (auto* c : live) paint (*c, c->getLocalBounds());
                for (auto* c : tables) paint (*c, c->getLocalBounds().withTrimmedRight (128));
                if (i > 0) sum += juce::Time::getMillisecondCounterHiRes() - t;
            }
            say (live.size() == 5 && tables.size() == 3 && sum / (frames - 1) < 60.0, fmt ("ventana: dibujar todo lo que se mueve cuesta %.1f ms por fotograma, sin tarjeta gráfica", sum / (frames - 1)));
        }
        keep = nullptr;
        juce::Component::SafePointer<juce::Component> safe (window);
        audio.setInstrument (track, nullptr);
        wait (300);
        say (safe == nullptr || ! safe->isVisible(), "ventana: al quitar el instrumento se cierra sola");
    }
    juce::ignoreUnused (folder);
}
}
