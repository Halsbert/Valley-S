#include "OriginWindowTest.h"
#include "OriginWindowTools.h"
#include "UI/AudioDrop.h"

#include <set>

/** Los efectos de la biblioteca metidos en la cadena de ORIGIN, desde su ventana: ponerlos, moverlos, modularlos sobre su propia cara y quitarlos. */
namespace valley::origin2::ui
{
using namespace testing;

namespace
{
    /** Lo que se puede elegir de un menú, con sus submenús. */
    struct Entry { juce::String text, inside; std::function<void()> action; bool enabled; };
    void entries (const juce::PopupMenu& m, std::vector<Entry>& into, const juce::String& inside = {})
    {
        for (juce::PopupMenu::MenuItemIterator it (m); it.next();)
        {
            const auto& i = it.getItem();
            if (i.subMenu != nullptr) entries (*i.subMenu, into, i.text);
            else if (! i.isSeparator && ! i.isSectionHeader) into.push_back ({ i.text, inside, i.action, i.isEnabled });
        }
    }
    std::vector<Entry> entriesOf (const juce::PopupMenu& m)        { std::vector<Entry> all; entries (m, all); return all; }
    Entry* pick (std::vector<Entry>& all, const juce::String& text, const juce::String& inside = {})
    {
        for (auto& e : all) if (e.text == text && (inside.isEmpty() || e.inside == inside)) return &e;
        return nullptr;
    }
    juce::Point<float> middle (juce::Component& c)                  { return c.getLocalBounds().getCentre().toFloat(); }
}

void checkInserts (AudioEngine& audio, const juce::PluginDescription& tester, const juce::File& folder, const std::function<void (bool, const juce::String&)>& say)
{
    // Suelto, fuera de una pista: si hay tarjeta de sonido, no lo toca ella a la vez que la prueba
    te::Plugin::Ptr keep (audio.getEdit().getPluginCache().createNewPlugin (Origin2::xmlTypeName, {}));
    auto* synth = dynamic_cast<Origin2*> (keep.get());
    if (synth == nullptr) { say (false, "ventana: no hay instrumento"); return; }
    juce::String note;
    synth->loadPreset (Presets::factory()[0].patch, note);
    synth->finishLoading();
    const Dressed dressed;
    auto& undo = audio.getEdit().getUndoManager();
    const auto value = [synth] (int i) { return synth->getParam (i).getCurrentValue(); };
    const auto wire = [&] (int r) { return std::array<int, 2> { juce::roundToInt (value (route (r, routeSource))), juce::roundToInt (value (route (r, routeDest))) }; };
    const Mouse mouse;
    Player player (*synth);
    Canvas canvas (audio, *synth, nullptr);
    canvas.addToDesktop (0);
    canvas.setVisible (true);
    canvas.showPage (3);
    wait (120);
    auto& page = canvas.getFxPage();
    auto& panel = page.getInserts();
    auto& shared = canvas.getShared();
    const auto frames = [&] (int n) { for (int i = 0; i < n; ++i) { player.run (3); canvas.tick(); } };
    const auto shot = [&] (const juce::String& name, float scale = 1.0f)
    {
        frames (6);
        canvas.createComponentSnapshot (canvas.getLocalBounds(), true, scale);
        wait (180);
        frames (2);
        write (canvas.createComponentSnapshot (canvas.getLocalBounds(), true, scale), folder.getChildFile ("origin_" + name + ".png"));
    };
    const auto orderNow = [&]
    {
        std::array<float, numFxParams> p {};
        for (int i = 0; i < numFx; ++i) p[(size_t) (fxSlot + i)] = value (fxp (fxSlot + i));
        std::vector<int> list;
        for (int k : Rack::orderOf (p.data())) if (page.getModule (k).isPresent()) list.push_back (k);
        return list;
    };
    const auto dial = [&] (const juce::String& name) -> faces::Dial*
    {
        std::vector<faces::Dial*> all;
        collect (panel, all);
        for (auto* d : all) if (d->link.spec().name == name) return d;
        return nullptr;
    };
    /** Un modulador, de su pestaña a un punto de otro componente. */
    const auto drop = [&] (const juce::String& tabName, juce::Component& onto, juce::Point<float> at, bool letGo = true)
    {
        auto* tab = find<Tab> (canvas, tabName);
        const juce::Point<float> start (30.0f, 12.0f), there = tab->getLocalPoint (&onto, at);
        tab->mouseDown (mouse.event (*tab, start, start, false, 1));
        tab->mouseDrag (mouse.event (*tab, there, start, false, 1));
        const auto over = shared.carriedOver;
        if (letGo) tab->mouseUp (mouse.event (*tab, there, start, false, 1));
        return over;
    };
    player.run (4, { juce::MidiMessage::noteOn (1, 45, 0.8f), juce::MidiMessage::noteOn (1, 52, 0.8f) });

    // ── Meter uno: sale el último, elegido y con su cara
    say (! page.getModule (fxInsert).isVisible() && page.add.isEnabled() && page.cell (6, 0).getWidth() == 108, "ventana: sin efectos de fuera, la fila es la de siempre");
    page.addEffect ("valleyAutoFilter");
    frames (3);
    say (page.getShown() == fxInsert && page.getModule (fxInsert).isVisible() && page.getModule (fxInsert).getTitle() == "Auto Filter" && panel.getFace() != nullptr && page.getModule (fxInsert).getBounds() == page.cell (7, 0),
         txt ("ventana: Add Effect lo pone el último, elegido y con su propia cara"));

    // ── Un LFO, encima de un mando de la cara
    auto* frequency = dial ("Frequency");
    if (frequency == nullptr) { say (false, "ventana: la cara de Auto Filter tiene su Frequency"); return; }
    {
        undo.beginNewTransaction();
        const float rest = frequency->link.value();
        const int target = drop ("LFO 1", *frequency, middle (*frequency), false);
        const bool lit = target >= numDests && shared.nameOf (target) == "Auto Filter Frequency";
        shot ("dentro_arrastrar");
        drop ("LFO 1", *frequency, middle (*frequency));
        canvas.tick();
        const auto now = wire (0);
        auto* dest = find<Push> (canvas, "LFO 1 Destination");
        say (lit && now[0] == fromLfo && now[1] == toGuest && std::abs (value (route (0, routeAmount)) - 25.0f) < 0.1f && synth->getDestName (toGuest) == "Auto Filter Frequency" && (dest == nullptr || dest->getButtonText().startsWith ("Auto Filter Frequency")),
             "ventana: un LFO arrastrado hasta Frequency, en la cara del filtro, lo ilumina y lo conecta al 25 %");
        frames (8);
        float low = 1.0e9f, high = -1.0e9f;
        auto& effect = *frequency->link.effect;
        for (int i = 0; i < 60; ++i) { frames (1); const float v = effect.getMovedNormalised (frequency->link.index); low = std::min (low, v); high = std::max (high, v); }
        say (high - low > 0.2f && frequency->link.value() == rest, fmt ("ventana: la cara enseña por dónde va (de %.2f a %.2f) y el valor puesto no cambia", low, high));
        shot ("dentro_modulado");
        undo.undo();
        canvas.tick();
        const bool gone = wire (0)[0] == noSource && synth->getGuestKnob (0).insert < 0 && panel.getRoutes().empty();
        undo.redo();
        canvas.tick();
        say (gone && wire (0)[0] == fromLfo && synth->getGuestKnob (0).insert == 0 && panel.getRoutes().size() == 1, "ventana: conectarlo es un solo paso de deshacer");
    }

    // ── La fila de la modulación, al lado de la cara
    if (panel.getRoutes().size() == 1)
    {
        auto& row = panel.getRoutes().front();
        const bool named = row.amount->getTitle() == "LFO 1" + txt ("  →  ") + "Frequency Amount" && row.amount->getIndex() == route (0, routeAmount);
        mouse.drag (*row.amount, middle (*row.amount), middle (*row.amount).translated (0, -20.0f));
        const float more = value (route (0, routeAmount));
        undo.undo();
        row.cut->onClick();
        canvas.tick();
        const bool cut = wire (0)[0] == noSource && panel.getRoutes().empty();
        undo.undo();
        canvas.tick();
        say (named && more > 30.0f && cut && wire (0)[0] == fromLfo, fmt ("ventana: su fila cambia cuánto (25 → %.0f %%) y lo quita", more));
    }
    else say (false, "ventana: la ruta tiene su fila");

    // ── La cara mueve su efecto, y al deshacer vuelve lo que suena y lo que se guarda
    if (auto* resonance = dial ("Resonance"))
    {
        const float was = resonance->link.value();
        const auto id = resonance->link.spec().id;
        const auto stored = [&] { return (float) synth->getInsert (0)->state.getProperty (id, -1.0f); };
        undo.beginNewTransaction();
        resonance->mouseDown (mouse.event (*resonance, middle (*resonance), middle (*resonance), false, 1));
        resonance->mouseDrag (mouse.event (*resonance, middle (*resonance).translated (0, -40.0f), middle (*resonance), false, 1));
        resonance->mouseUp (mouse.event (*resonance, middle (*resonance).translated (0, -40.0f), middle (*resonance), false, 1));
        const float now = resonance->link.value();
        wait (30);
        undo.undo();
        wait (30);
        say (now > was + 1.0f && std::abs (resonance->link.value() - was) < 1.0e-3f && (stored() < 0 || std::abs (stored() - was) < 1.0e-3f) && synth->getInsert (0) != nullptr, fmt ("ventana: su cara mueve el efecto (Resonance, %.0f → %.0f) y se deshace de una vez", was, now));
    }
    else say (false, "ventana: la cara de Auto Filter tiene su Resonance");

    // ── Cuatro: caben en la fila, y no más
    for (auto* type : { "valleyRedux", "valleyEstuario", "valleyGlue" }) page.addEffect (type);
    frames (3);
    {
        bool fits = true;
        juce::Rectangle<int> before;
        for (int k : orderNow())
        {
            const auto r = page.getModule (k).getBounds();
            fits = fits && page.getModule (k).isVisible() && (before.isEmpty() || r.getX() >= before.getRight() + 5) && r.getRight() < 1040;
            before = r;
        }
        say (fits && orderNow().size() == (size_t) numFx && ! page.add.isEnabled(), txt ("ventana: con cuatro, los once caben en la fila y ya no se puede añadir"));
        shot ("dentro_cuatro");
    }

    // ── Moverlos: con el ratón, con las teclas y desde su menú
    {
        auto& filter = page.getModule (fxInsert);
        const auto was = orderNow();
        mouse.drag (filter, middle (filter), middle (filter) + (page.cell (0, 1).getCentre() - filter.getBounds().getCentre()).toFloat());
        canvas.tick();
        const auto then = orderNow();
        const bool moved = then.front() == fxInsert && then[1] == fxDrive && juce::roundToInt (value (fxp (fxLane + fxInsert))) == 1 && filter.getBounds() == page.cell (0, 1);
        undo.undo();
        canvas.tick();
        const bool back = orderNow() == was && juce::roundToInt (value (fxp (fxLane + fxInsert))) == 0;
        filter.keyPressed (juce::KeyPress (juce::KeyPress::leftKey));
        const auto keyed = orderNow();
        undo.undo();
        auto menu = entriesOf (page.moduleMenu (fxInsert));
        auto* lane = pick (menu, "Move to Lane B");
        if (lane != nullptr) lane->action();
        const bool below = juce::roundToInt (value (fxp (fxLane + fxInsert))) == 1 && orderNow() == was;
        undo.undo();
        canvas.tick();
        say (moved && back && keyed[6] == fxInsert && keyed[7] == fxReverb && below, txt ("ventana: se arrastra al principio y al carril B, los demás se corren, y con las flechas y su menú igual; cada vez, un paso"));
        const auto own = entriesOf (page.moduleMenu (fxDrive));
        say (menu.size() == 4 && pick (menu, "Turn Off") != nullptr && pick (menu, "Replace...") != nullptr && pick (menu, "Remove") != nullptr && own.size() == 2, txt ("ventana: el menú de la caja: encenderlo, el otro carril, cambiarlo y quitarlo; los propios, solo lo primero"));
    }

    // ── Los destinos, con los mandos de cada uno
    {
        int chosen = noDest;
        auto all = entriesOf (destinationMenu (shared, toGuest, [&] (int d) { chosen = d; }));
        juce::StringArray wrong;
        for (int i = 0; i < numInserts; ++i)
        {
            const auto name = synth->getFxName (fxInsert + i);
            for (auto* p : synth->getInsert (i)->getAutomatableParameters())
                if (Origin2::canModulate (*p) && pick (all, p->getParameterName(), name) == nullptr) wrong.add (name + " " + p->getParameterName());
            if (auto* e = pick (all, "Mix", name); e == nullptr) wrong.add (name + " Mix");
        }
        if (auto* e = pick (all, "Bits", "Redux")) e->action();
        const int bits = chosen;
        const bool named = shared.nameOf (bits) == "Redux Bits";
        undo.beginNewTransaction();
        const int r = shared.connect (fromMacro + 2, bits);
        const bool wired = r >= 0 && wire (r)[1] == toGuest + 1 && synth->getDestName (toGuest + 1) == "Redux Bits";
        undo.undo();
        canvas.tick();
        say (wrong.isEmpty() && named && wired && synth->getGuestKnob (1).insert < 0, txt ("ventana: el menú de destinos lleva los mandos de cada efecto de fuera, y elegir uno lo conecta  ") + wrong.joinIntoString (" / "));
    }

    // ── Cambiarlo, quitarlo con Supr y deshacer
    {
        page.show (fxInsert + 1);
        page.addEffect ("valleySaturator", 1);
        canvas.tick();
        const bool swapped = page.getShown() == fxInsert + 1 && page.getModule (fxInsert + 1).getTitle() == "Saturator" && panel.getFace() != nullptr && orderNow()[8] == fxInsert + 1;
        undo.undo();
        canvas.tick();
        const bool back = page.getModule (fxInsert + 1).getTitle() == "Redux" && panel.getShown() == 1;
        page.getModule (fxInsert + 1).keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
        canvas.tick();
        const bool gone = ! page.getModule (fxInsert + 1).isVisible() && page.getShown() == fxDrive && page.add.isEnabled() && orderNow().size() == (size_t) numFx - 1 && ! panel.isVisible();
        undo.undo();
        canvas.tick();
        say (swapped && back && gone && page.getModule (fxInsert + 1).isVisible() && ! page.add.isEnabled(), txt ("ventana: cambiarlo lo deja en su sitio, Supr lo quita y la página pasa a otro, y todo se deshace"));
        page.getModule (fxDrive).keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
        say (page.getModule (fxDrive).isVisible(), "ventana: los siete propios no se quitan");
    }

    // ── Estuario: el audio que se suelta encima es suyo, no de los osciladores
    {
        page.show (fxInsert + 2);
        canvas.tick();
        auto* c = canvas.getComponentAt (canvas.getLocalPoint (&panel, juce::Point<int> (200, 120)));
        while (c != nullptr && dynamic_cast<AudioDropTarget*> (c) == nullptr) c = c->getParentComponent();
        say (c != nullptr && c != &canvas && panel.isParentOf (c), "ventana: un audio soltado en Estuario va a Estuario");
        shot ("dentro_estuario");
    }

    // ── Los de Valley, uno a uno: su cara cabe entera, y lo que cuesta dibujarla
    {
        juce::StringArray wrong;
        juce::String slowest;
        double worst = 0;
        const auto& types = fx::getEffectTypes();
        constexpr int across = 3;
        const int w = panel.getWidth(), h = panel.getHeight(), down = ((int) types.size() + across - 1) / across;
        juce::Image sheet (juce::Image::RGB, w * across / 2, h * down / 2, true), one (juce::Image::ARGB, canvas.getWidth(), canvas.getHeight(), true);
        page.show (fxInsert + 3);
        for (int i = 0; i < (int) types.size(); ++i)
        {
            page.addEffect (types[(size_t) i].xmlType, 3);
            frames (4);
            const auto name = juce::String (types[(size_t) i].name);
            if (panel.getShown() != 3 || page.getModule (fxInsert + 3).getTitle() != synth->getFxName (fxInsert + 3)) { wrong.add (name + txt (": no se enseña")); continue; }
            juce::Component* body = panel.getFace();
            if (body != nullptr)
            {
                auto* frame = body->getParentComponent();
                for (auto* child : body->getChildren())
                {
                    if (! child->isVisible() || child->getBottom() <= faces::Face::headerHeight) continue;             // lo de la cabecera no se ve, y no hace falta
                    if (! frame->getLocalBounds().contains (frame->getLocalArea (body, child->getBounds()))) wrong.addIfNotAlreadyThere (name + ": se corta " + child->getTitle());
                }
                int dials = 0;
                for (auto* p : synth->getInsert (3)->getAutomatableParameters())
                    if (Origin2::canModulate (*p)) dials += ! panel.areaOf (*p).isEmpty();
                if (dials == 0) wrong.add (name + txt (": ningún mando donde soltar"));
            }
            else if (juce::String (types[(size_t) i].xmlType) != "valleyEstuario") wrong.add (name + ": sin cara");
            const auto paint = [&] { juce::Graphics g (one); juce::Graphics::ScopedSaveState state (g); g.reduceClipRegion (canvas.getLocalArea (&panel, panel.getLocalBounds())); canvas.paintEntireComponent (g, false); };
            paint();
            double sum = 0;
            for (int k = 0; k < 6; ++k) { player.run (3); const double t = juce::Time::getMillisecondCounterHiRes(); canvas.tick(); paint(); sum += juce::Time::getMillisecondCounterHiRes() - t; }
            if (sum / 6 > worst) { worst = sum / 6; slowest = name; }
            juce::Graphics g (sheet);
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            const auto from = canvas.getLocalArea (&panel, panel.getLocalBounds());
            g.drawImage (one, (i % across) * w / 2, (i / across) * h / 2, w / 2, h / 2, from.getX(), from.getY(), w, h);
        }
        write (sheet, folder.getChildFile ("origin_dentro_todos.png"));
        say (wrong.isEmpty(), fmt ("ventana: las caras de los %d efectos de Valley caben enteras, con mandos donde soltar  ", (int) types.size()) + wrong.joinIntoString (" / "));
        say (worst < 60.0, txt ("ventana: dibujar la página entera del que más cuesta, ") + slowest + fmt (", %.1f ms, sin tarjeta gráfica", worst));
    }

    // ── Un VST3: sus mandos, en una lista
    if (tester.name.isNotEmpty())
    {
        juce::String error;
        const int i = synth->addInsert (tester, error, 1);
        shared.refresh();
        page.show (fxInsert + 1);
        frames (3);
        auto* list = panel.getList();
        te::AutomatableParameter* gain = nullptr;
        if (auto* p = synth->getInsert (1)) for (auto* a : p->getAutomatableParameters()) if (a->getParameterName() == "Gain") gain = a;
        if (i != 1 || list == nullptr || gain == nullptr) { say (false, txt ("ventana: un VST3 enseña sus mandos  ") + error); return; }
        const auto place = [&] { return list->areaOf (*gain).getCentre().toFloat(); };
        const int over = drop ("ENV 3", *list, place(), false);
        const bool lit = shared.nameOf (over) == "Valley Test Gain Gain";
        undo.beginNewTransaction();
        drop ("ENV 3", *list, place());
        frames (3);
        int routed = -1;
        for (int r = 0; r < numRoutes; ++r) if (wire (r)[0] == fromEnv + 2) routed = r;
        const bool wired = routed >= 0 && synth->getDestName (wire (routed)[1]) == "Valley Test Gain Gain" && ! shared.routesTo (shared.targetOf (1, *gain)).empty();
        shot ("dentro_vst3");
        const float was = gain->getCurrentValue();
        undo.beginNewTransaction();
        mouse.drag (*list, place(), place().translated (52.0f, 0));
        const float now = gain->getCurrentValue();
        undo.undo();
        const float back = gain->getCurrentValue();
        list->field.setText ("byp", true);          // avisa al volver al bucle de mensajes
        wait (30);
        const int found = list->getNumShown();
        list->field.setText ("", true);
        wait (30);
        const int all = list->getNumShown();
        // Con el teclado: bajar y subir por la lista, y a los lados mueve; una tanda es un paso
        list->grabKeyboardFocus();
        const auto press = [&] (int code) { list->keyPressed (juce::KeyPress (code)); };
        for (int k = 0; k < 4; ++k) press (juce::KeyPress::upKey);
        for (auto* a : synth->getInsert (1)->getAutomatableParameters()) { if (a == gain) break; if (Origin2::canModulate (*a)) press (juce::KeyPress::downKey); }
        undo.beginNewTransaction();
        for (int k = 0; k < 5; ++k) press (juce::KeyPress::rightKey);
        const float keyed = gain->getCurrentValue();
        wait (700);
        canvas.tick();
        undo.undo();
        say (std::abs (keyed - was - 0.05f) < 0.002f && std::abs (gain->getCurrentValue() - was) < 1.0e-4f, fmt ("ventana: con las flechas también (%.2f → %.2f), y la tanda se deshace entera", was, keyed));
        say (lit && wired, "ventana: una envolvente se suelta en un mando de un VST3");
        say (std::abs (now - was - 0.2f) < 0.01f && std::abs (back - was) < 1.0e-4f && found == 1 && all == 3, fmt ("ventana: su lista mueve el mando (%.2f → %.2f), se deshace, y se busca por el nombre", was, now));
        const auto menu = entriesOf (page.moduleMenu (fxInsert + 1));
        say (menu.size() == 5 && menu[2].text == "Open Window", "ventana: y su caja abre la ventana del plugin");
        shot ("dentro_vst3_200", 2.0f);
        synth->removeInsert (1);
        frames (2);
    }

    // ── Otro preset se los lleva, y la página vuelve a los siete de siempre
    page.show (fxInsert);
    synth->loadPreset (Presets::factory()[0].patch, note);
    canvas.tick();
    say (page.getShown() == fxDrive && page.cell (6, 0).getWidth() == 108 && orderNow().size() == (size_t) numOwnFx && ! panel.isVisible(), "ventana: al cargar otro preset, la fila vuelve a los siete de siempre");

    // ── Los medidores de las caras no tiemblan con un grave, aunque ahí dentro el sonido vaya en trozos de 32 muestras
    {
        page.addEffect ("valleyGate");
        auto* gate = dynamic_cast<fx::Effect*> (synth->getInsert (0));
        player.run (120, { juce::MidiMessage::noteOff (1, 45), juce::MidiMessage::noteOff (1, 52) });
        const float before = gate->displayState().input.load();
        player.run (60, { juce::MidiMessage::noteOn (1, 31, 0.8f) });
        float low = 1.0e9f, high = 0;
        for (int i = 0; i < 80; ++i) { player.run (3); const float v = gate->displayState().input.load(); low = std::min (low, v); high = std::max (high, v); }
        const float swing = juce::Decibels::gainToDecibels (high) - juce::Decibels::gainToDecibels (low);
        say (before < 1.0e-3f && high > 0.01f && swing < 6.0f, fmt ("ventana: con una nota de 49 Hz, el medidor de una cara se mueve %.1f dB (en silencio, %.5f)", swing, before));
        player.run (1, { juce::MidiMessage::noteOff (1, 31) });
    }
}
}
