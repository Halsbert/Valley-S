// Autopruebas de las caras propias de los efectos: que se puedan mover todos sus parámetros, que cada gesto se deshaga
// de una vez y que se vean bien a varios tamaños (deja capturas en la carpeta).
#include "SelfTestArrange.h"
#include "ClipAudio.h"
#include "VirtualDevice.h"
#include "Effects/Effects.h"
#include "Granite/Granite.h"
#include "../UI/AudioDrop.h"
#include "../UI/DeviceRack.h"
#include "../UI/Faces/Face.h"

namespace valley
{
namespace
{
    void pump (int ms = 60)   { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

    juce::MouseEvent mouse (juce::Component& c, juce::Point<float> p, juce::Point<float> from, bool dragged)
    {
        const auto now = juce::Time::getCurrentTime();
        return { juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier),
                 juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, from, now, 1, dragged };
    }

    void drag (juce::Component& c, juce::Point<float> from, juce::Point<float> to)
    {
        c.mouseDown (mouse (c, from, from, false));
        for (int i = 1; i <= 8; ++i) c.mouseDrag (mouse (c, from + (to - from) * ((float) i / 8.0f), from, true));
        c.mouseUp (mouse (c, to, from, true));
    }

    void save (juce::Component& c, const juce::File& file, float scale = 1.25f)
    {
        file.deleteFile();
        if (auto os = file.createOutputStream())
            juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds(), true, scale), *os);
    }

    /** Pasa el sonido por el efecto, desde el principio. Da su latencia. */
    int through (fx::Effect& e, juce::AudioBuffer<float>& b)
    {
        e.baseClassInitialise ({ te::TimePosition(), 48000.0, 480 });
        for (int pos = 0; pos < b.getNumSamples(); pos += 480)
            e.applyToBuffer ({ &b, pos, 480, nullptr, 0.0, { te::TimePosition::fromSeconds (pos / 48000.0), te::TimePosition::fromSeconds ((pos + 480) / 48000.0) }, false, false, false, false });
        e.baseClassDeinitialise();
        return e.latencyInSamples();
    }

    /** Dos compases de bombo, caja y platos. */
    juce::File drums (const juce::File& folder)
    {
        std::vector<float> l (192000, 0.0f);
        juce::Random random (3);
        const auto hit = [&] (double beat, int kind)
        {
            const int at = (int) (beat * 24000.0), len = kind == 2 ? 2400 : 12000;
            for (int i = 0; i < len && at + i < (int) l.size(); ++i)
            {
                const double t = i / 48000.0;
                const float noise = 2.0f * random.nextFloat() - 1.0f;
                l[(size_t) (at + i)] += kind == 0 ? (float) (0.85 * std::exp (-t * 14.0) * std::sin (juce::MathConstants<double>::twoPi * (48.0 * t + 5.0 * (1.0 - std::exp (-t * 38.0)))))
                                      : kind == 1 ? (float) std::exp (-t * 19.0) * (0.35f * noise + 0.3f * (float) std::sin (1200.0 * t))
                                                  : 0.12f * (float) std::exp (-t * 90.0) * noise;
            }
        };
        for (double b : { 0.0, 1.75, 2.5, 4.0, 5.5, 6.75 }) hit (b, 0);
        for (double b : { 1.0, 3.0, 5.0, 7.0 }) hit (b, 1);
        for (int i = 0; i < 16; ++i) hit (i * 0.5, 2);
        const auto wav = folder.getChildFile ("bateria.wav");
        clipaudio::writeWav (wav, l, l, 48000.0);
        return wav;
    }

    struct Host final  : juce::DocumentWindow
    {
        Host() : DocumentWindow ("Valley S. (autoprueba)", juce::Colours::black, 0) {}
    };

    /** La cara de Granite: las tres vistas, sus 112 parámetros, soltar audio y cómo se ve tocando. */
    void granitePanel (AudioEngine& audio, const juce::File& folder, const std::function<void (bool, const juce::String&)>& say, VirtualAudioDriver* driver)
    {
        using namespace granite;
        audio.newProject();
        audio.setBpm (100.0);
        auto& undo = audio.getEdit().getUndoManager();
        auto* track = audio.addInstrumentTrack();
        auto* g = dynamic_cast<Granite*> (audio.setNativeInstrument (*track, Granite::xmlTypeName));
        auto face = g != nullptr ? faces::create (audio, *g) : nullptr;
        say (face != nullptr && (int) face->covered().size() == numParams, txt ("Granite: la cara lleva sus 112 parámetros"));
        if (face == nullptr) return;

        const auto child = [&] (const juce::String& name) -> juce::Component*
        {
            for (auto* c : face->getChildren()) if (c->getName() == name && c->isVisible()) return c;
            return nullptr;
        };
        const auto click = [&] (const juce::String& name) { if (auto* c = child (name)) { c->mouseDown (mouse (*c, { 4, 4 }, { 4, 4 }, false)); return true; } return false; };
        const auto indexOf = [] (juce::Component* c)
        {
            if (auto* d = dynamic_cast<faces::Dial*> (c)) return d->link.index;
            if (auto* p = dynamic_cast<faces::Picker*> (c)) return p->link.index;
            return -1;
        };

        // Cada vista, a cada tamaño: todo dentro y nada encima de nada
        bool inside = true, apart = true;
        face->setVisible (true);
        for (int h : { 222, 262, 300, 450 })
            for (bool compact : { false, true })
                for (const char* view : { "Muestra", "Moduladores", "Matriz" })
                {
                    face->setSize (face->idealWidth (compact), h);
                    click (view);
                    juce::Array<juce::Component*> shown;
                    for (auto* c : face->getChildren())
                    {
                        if (! c->isVisible()) continue;
                        if (! face->getLocalBounds().contains (c->getBounds()) || c->getWidth() < 20 || c->getHeight() < 7) { inside = false; std::cout << "        fuera: " << c->getName() << " " << c->getBounds().toString() << " (" << view << ", " << h << ")" << std::endl; }
                        for (auto* o : shown)
                            if (const auto both = o->getBounds().getIntersection (c->getBounds()); both.getWidth() > 2 && both.getHeight() > 2)
                            { apart = false; std::cout << "        encima: " << c->getName() << " y " << o->getName() << " (" << view << ", " << h << (compact ? ", compacto)" : ")") << std::endl; }
                        shown.add (c);
                    }
                }
        say (inside && apart, txt ("Granite: en las tres vistas todo cabe y nada se tapa, también en compacto"));

        // Todo se puede mover y deshacer, desde donde sale
        face->setSize (face->idealWidth (false), 300);
        face->tick (true);
        std::set<int> reached;
        bool moves = true, undone = true;
        const auto tryAll = [&]
        {
            for (int k = 0; k < face->getNumChildComponents(); ++k)
            {
                auto* c = face->getChildComponent (k);
                const int i = indexOf (c);
                if (i < 0 || ! c->isVisible() || reached.count (i) != 0) continue;
                auto& param = g->getParam (i);
                const float before = param.getCurrentNormalisedValue();
                undo.beginNewTransaction();
                if (auto* d = dynamic_cast<faces::Dial*> (c))
                {
                    d->sync();
                    const auto at = c->getLocalBounds().toFloat().getCentre();
                    drag (*c, at, at.translated (0.0f, before > 0.5f ? 40.0f : -40.0f));
                }
                else
                {
                    auto* p = dynamic_cast<faces::Picker*> (c);
                    if (i == lfoShape || i == fltType) { reached.insert (i); continue; }        // abren un menú
                    const int other = (p->link.choice() + 1) % p->numChoices();
                    const auto at = p->cell (other).getCentre();
                    p->mouseDown (mouse (*p, at, at, false));
                }
                const bool moved = std::abs (param.getCurrentNormalisedValue() - before) > 0.02f;
                pump (4);
                undo.undo();
                pump (4);
                const bool back = std::abs (param.getCurrentNormalisedValue() - before) < 1.0e-4f;
                if (! moved || ! back) std::cout << "        " << c->getTitle() << ": mueve " << moved << ", deshace " << back << std::endl;
                moves = moves && moved;
                undone = undone && back;
                reached.insert (i);
            }
        };
        click ("Auto");     // que la vista no salte
        click ("Matriz");
        tryAll();
        click ("Moduladores");
        tryAll();
        for (float mode : { 1.0f, 2.0f, 0.0f })
        {
            g->getParam (lfoMode).setParameter (mode, juce::sendNotificationSync);
            face->tick (true);
            tryAll();
        }
        say (moves && undone && (int) reached.size() == numParams, fmt ("Granite: se llega a los %d parámetros, y cada gesto se deshace de una vez", (int) reached.size()));

        // Auto: al coger un mando, su vista
        click ("Auto");
        if (auto* c = child ("Flt Freq")) drag (*c, { 30, 30 }, { 30, 20 });
        const bool right = child ("Pantalla") == nullptr;
        if (auto* c = child ("Position")) drag (*c, { 30, 30 }, { 30, 20 });
        say (right && child ("Pantalla") != nullptr, "Granite: con Auto, cada mando trae su vista");

        // Pulsar en la onda
        if (auto* w = child ("Pantalla"))
        {
            const float x = (float) w->getWidth() * 0.4f, before = g->getParam (position).getCurrentValue();
            undo.beginNewTransaction();
            w->mouseDown (mouse (*w, { x, 20 }, { x, 20 }, false));
            w->mouseUp (mouse (*w, { x, 20 }, { x, 20 }, false));
            const float after = g->getParam (position).getCurrentValue();
            pump (10);
            undo.undo();
            pump (10);
            say (std::abs (after - 40.0f) < 0.3f && std::abs (g->getParam (position).getCurrentValue() - before) < 0.01f, fmt ("Granite: pulsar en la onda pone Position (%.1f %%)", after));
        }

        // Soltar audio encima, y desde la cabecera de la pista
        AudioPiece piece;
        piece.name = "campana";
        piece.sampleRate = 48000.0;
        for (int i = 0; i < 480000; ++i) { const double t = i / 48000.0; piece.left.push_back (0.5f * (float) (std::exp (-std::fmod (t, 2.5) * 2.0) * std::sin (2600.0 * t))); }
        juce::String error;
        auto* target = dynamic_cast<AudioDropTarget*> (face.get());
        const bool dropped = target != nullptr && target->audioDropped (piece, { 200, 100 }, error);
        say (dropped && g->getSampleName() == "campana" && std::abs (g->getSound()->seconds() - 10.0) < 0.01, txt ("Granite: soltar un clip de 10 s en su panel lo pone de muestra"));
        g->clearSample();
        say (audiodrop::canTakeAudio (g) && audiodrop::getMaxSeconds (*g) == 60.0 && audiodrop::give (*g, piece, error) && g->getSampleName() == "campana", txt ("Granite: también desde la cabecera de su pista, hasta 60 s"));
        g->clearSample();

        const auto alive = face->createComponentSnapshot (face->getLocalBounds());
        for (const char* view : { "Muestra", "Moduladores", "Matriz" })
        {
            click (view);
            const auto start = juce::Time::getMillisecondCounterHiRes();
            for (int i = 0; i < 10; ++i)
            {
                g->getParam (position).setNormalisedParameter (0.3f + 0.02f * (float) i, juce::sendNotificationSync);
                face->tick (true);
                face->createComponentSnapshot (face->getLocalBounds());
            }
            const auto ms = (juce::Time::getMillisecondCounterHiRes() - start) / 10.0;
            std::cout << "  ..    Granite, " << view << ": " << ms << " ms por dibujo completo" << std::endl;
            say (ms < 25.0, juce::String ("Granite, ") + view + ": se dibuja sin frenar la ventana");
        }
        face.reset();

        // Tocando, en la fila de dispositivos
        const auto put = [g] (std::initializer_list<std::pair<int, float>> values) { for (auto [i, x] : values) g->getParam (i).setParameter (x, juce::sendNotificationSync); };
        auto& tempo = audio.getEdit().tempoSequence;
        if (auto clip = track->insertMIDIClip ("acorde", tempo.toTime (te::BeatRange (te::BeatPosition(), te::BeatPosition::fromBeats (32.0))), nullptr))
            for (int n : { 60, 64, 67 }) clip->getSequence().addNote (n, te::BeatPosition(), te::BeatDuration::fromBeats (30.0), 100, 0, nullptr);
        audio.selectTrack (track);
        put ({ { (int) grainMode, 2.0f }, { position, 24.0f }, { scan, 0.25f }, { grainSize, 186.0f }, { variation, 42.0f }, { density, 14.0f }, { spread, 0.08f }, { modIndex (grainSize, slide), 35.0f }, { modIndex (grainSize, env2), -20.0f }, { modIndex (grainSize, lfo), 12.0f },
               { fltFreq, 1480.0f }, { fltType, 3.0f }, { fltWidth, -13.0f }, { env1D, 1200.0f }, { env1S, -5.2f }, { env2A, 2500.0f }, { env2S, -1.9f }, { env2R, 4500.0f }, { lfoStereo, 90.0f }, { modIndex (position, lfo), 8.0f } });
        Host window;
        auto* rack = new DeviceRack (audio);
        rack->setSize (1110, 342);
        window.setContentOwned (rack, true);
        window.setTopLeftPosition (40, 40);
        window.setVisible (true);
        pump (300);
        if (driver != nullptr) { audio.getTransport().play (false); pump (3500); say (g->getView().numVoices.load() == 3, "Granite: tocando, tres voces"); }

        const std::function<juce::Component* (juce::Component&, const juce::String&)> dig = [&] (juce::Component& in, const juce::String& name) -> juce::Component*
        {
            for (auto* c : in.getChildren())
            {
                if (c->getName() == name && c->isShowing()) return c;
                if (auto* found = dig (*c, name)) return found;
            }
            return nullptr;
        };
        const auto shoot = [&] (const juce::String& name) { pump (180); save (*rack, folder.getChildFile ("cara_Granite" + name + ".png")); };
        for (const juce::String view : { "Muestra", "Moduladores", "Matriz" })
        {
            if (auto* c = dig (*rack, view)) c->mouseDown (mouse (*c, { 4, 4 }, { 4, 4 }, false));
            shoot (view == "Muestra" ? "" : view == "Matriz" ? "_3" : "_2");
        }

        if (driver != nullptr)
        {
            // Capturarse a sí mismo con los botones del panel, y dejarlo
            const auto press = [&] (const juce::String& name) { if (auto* c = dig (*rack, name)) c->mouseDown (mouse (*c, { 4, 4 }, { 4, 4 }, false)); };
            press ("Muestra");
            g->setCaptureSeconds (1);
            g->setOwnOutput (true);
            pump (1400);
            press ("Capturar");
            const bool taken = g->getCaptureState() == Granite::Capture::taken;
            shoot ("_captura");
            press ("Cancelar");
            say (taken && g->getCaptureState() == Granite::Capture::idle, "Granite: Capturar y Cancelar, desde el panel");
            g->setOwnOutput (false);
        }
        for (auto* c : rack->getChildren())
            if (auto* b = dynamic_cast<juce::TextButton*> (c); b != nullptr && b->getButtonText() == "Compacto") b->setToggleState (true, juce::sendNotificationSync);
        rack->setSize (960, 266);
        for (const juce::String view : { "Muestra", "Moduladores", "Matriz" })
        {
            if (auto* c = dig (*rack, view)) c->mouseDown (mouse (*c, { 4, 4 }, { 4, 4 }, false));
            shoot (view == "Muestra" ? "_compacto" : view == "Matriz" ? "_compacto3" : "_compacto2");
        }
        audio.getTransport().stop (false, false);
        window.clearContentComponent();
        audio.newProject();
    }
}

void runFaceTests (AudioEngine& audio, const juce::File& folder, const SelfTestCheck& check)
{
    std::cout << "  ..    Caras propias de los efectos" << std::endl;
    const auto say = [&] (bool ok, const juce::String& what)    { check (ok, "caras: " + what); };
    // La señal en vivo, solo con perfil aparte: la tarjeta virtual sustituye a la de quien usa Valley
    const bool canPlay = juce::SystemStats::getEnvironmentVariable ("VALLEY_PERFIL", {}).isNotEmpty();
    std::unique_ptr<VirtualAudioDriver> driver;
    if (canPlay) driver = std::make_unique<VirtualAudioDriver> (audio);

    audio.newProject();
    audio.setBpm (120.0);
    auto& undo = audio.getEdit().getUndoManager();
    auto* track = audio.addAudioTrack();
    audio.importAudio (drums (folder), *track, te::BeatPosition());
    audio.selectTrack (track);
    juce::StringArray names { "Topobajo", "Saturator", "Horizon", "Compressor", "Glue Compressor", "Gate", "Limiter", "Transient",
                              "Auto Filter", "Auto Pan", "Chorus-Ensemble", "Phaser-Flanger", "Flux", "Overdrive", "Redux", "Mutation", "Strata", "Delay", "Rift", "Abyss", "Vortex", "Spectra", "Morph", "EQ Eight", "Tuner", "Utility" };
    // Para trabajar en unas pocas: VALLEY_CARAS=Redux,Strata
    if (const auto only = juce::SystemStats::getEnvironmentVariable ("VALLEY_CARAS", {}); only.isNotEmpty()) names = juce::StringArray::fromTokens (only, ",", {}); else names.add ("Granite");
    const bool withGranite = names.contains ("Granite");
    names.removeString ("Granite");

    for (const juce::String name : names)
    {
        const auto* type = [&]() -> const fx::EffectType*
        {
            for (auto& t : fx::getEffectTypes()) if (juce::String (t.name) == name) return &t;
            return nullptr;
        }();
        auto* e = type != nullptr ? dynamic_cast<fx::Effect*> (audio.addEffect (track->pluginList, type->xmlType)) : nullptr;
        say (e != nullptr, name);
        if (e == nullptr) return;
        auto face = faces::create (audio, *e);
        say (face != nullptr && (int) face->covered().size() == e->getNumParams(), name + txt (": se pueden mover todos sus parámetros"));
        if (face == nullptr) return;

        const int width = face->idealWidth (false);
        face->setSize (width, 270);
        face->setVisible (true);
        face->tick (true);
        bool inside = true, moves = true, undone = true;

        for (int h : { 222, 270, 450 })
            for (bool compact : { false, true })
            {
                face->setSize (face->idealWidth (compact), h);
                for (auto* c : face->getChildren())
                    inside = inside && face->getLocalBounds().contains (c->getBounds()) && c->getWidth() >= 30 && c->getHeight() >= 16;
            }

        say (inside, name + txt (": todo cabe, también en compacto"));
        face->setSize (width, 270);

        for (auto* c : face->getChildren())
        {
            if (auto* d = dynamic_cast<faces::Dial*> (c))
            {
                undo.beginNewTransaction();
                const float before = d->link.normalised();
                const auto from = d->getLocalBounds().toFloat().getCentre();
                drag (*d, from, from.translated (0.0f, before > 0.5f ? 30.0f : -30.0f));
                moves = moves && std::abs (d->link.normalised() - before) > 0.03f;
                pump (20);
                undo.undo();
                pump (20);
                undone = undone && std::abs (d->link.normalised() - before) < 1.0e-4f;
                d->sync();
            }
            else if (auto* p = dynamic_cast<faces::Picker*> (c))
            {
                const int before = p->link.choice(), other = (before + 1) % p->numChoices();
                auto at = p->cell (other).getCentre();
                if (p->cell (other).isEmpty()) at = p->getLocalBounds().toFloat().getCentre();
                p->mouseDown (mouse (*p, at, at, false));
                moves = moves && p->link.choice() == other;
                pump (20);
                undo.undo();
                pump (20);
                undone = undone && p->link.choice() == before;
            }
        }

        if (! (moves && undone)) std::cout << "        mueve " << moves << ", deshace " << undone << std::endl;
        say (moves && undone, name + ": cada mando mueve el suyo y se deshace de una vez");

        if (name == "Saturator")
        {
            // Curva dura con mucho drive: la onda se recorta, no se da la vuelta (se la daba a partir de +5 dB)
            for (auto [i, v] : { std::pair<int, float> { 0, 24.0f }, { 1, 3.0f } }) e->getParam (i).setParameter (v, juce::sendNotificationSync);
            juce::AudioBuffer<float> b (2, 9600);
            for (int i = 0; i < b.getNumSamples(); ++i)
                for (int c = 0; c < 2; ++c) b.setSample (c, i, 0.9f * (float) std::sin (juce::MathConstants<double>::twoPi * 100.0 * i / 48000.0));
            const int late = through (*e, b);
            float high = 1.0f, low = -1.0f;
            for (int k = 10; k < 19; ++k)       // de un cuarto a tres cuartos de cada semiciclo tiene que estar arriba (o abajo)
                for (int i = 60; i < 180; ++i)
                {
                    high = std::min (high, b.getSample (0, k * 480 + i + late));
                    low = std::max (low, b.getSample (0, k * 480 + 240 + i + late));
                }
            say (high > 0.15f && low < -0.15f, fmt ("Saturator: la curva dura recorta sin dar la vuelta a la onda (%.2f, %.2f)", high, low));
            for (int i : { 0, 1 }) e->getParam (i).setParameter (i == 0 ? 6.0f : 0.0f, juce::sendNotificationSync);
        }

        if (name == "Rift")
        {
            // Un ciclo de 24.000 muestras en cuatro pasos, con un pitido entre la 500 y la 1.000 del primero
            const auto where = [&] (float reversed)
            {
                for (auto [i, v] : { std::pair<int, float> { 0, 1.0f }, { 1, 4.0f }, { 2, 0.0f }, { 3, reversed }, { 4, 100.0f } }) e->getParam (i).setParameter (v, juce::sendNotificationSync);
                juce::AudioBuffer<float> b (2, 12000);
                b.clear();
                for (int i = 500; i < 1000; ++i)
                    for (int c = 0; c < 2; ++c) b.setSample (c, i, 0.5f * (float) std::sin (0.4 * i));
                through (*e, b);
                double at = 0.0, all = 1.0e-9;
                for (int i = 6000; i < 12000; ++i) { const double s = b.getSample (0, i) * b.getSample (0, i); at += s * i; all += s; }
                return all > 1.0 ? at / all : 0.0;
            };
            const double forward = where (0.0f), backward = where (100.0f);
            say (std::abs (forward - 6750.0) < 60.0 && std::abs (backward - 11250.0) < 60.0, fmt ("Rift: con Reversa, el paso suena al revés de verdad (el pitido, de la muestra %.0f a la %.0f)", forward, backward));
        }

        // El dibujo también se arrastra
        juce::Component* scene = nullptr;
        for (auto* c : face->getChildren())
            if (dynamic_cast<faces::Dial*> (c) == nullptr && dynamic_cast<faces::Picker*> (c) == nullptr && c->isVisible())
                if (dynamic_cast<faces::DragArea*> (scene) == nullptr && (scene == nullptr || scene->getName() != "Pantalla")) scene = c;
        std::vector<float> before, during, after;
        const auto all = [&] (std::vector<float>& to) { for (int i = 0; i < e->getNumParams(); ++i) to.push_back (e->getParam (i).getCurrentValue()); };
        all (before);
        juce::Point<float> from { 100.0f, 60.0f };
        if (scene != nullptr && name == "EQ Eight") from = { 34.0f + (float) (std::log (12.5) / std::log (1000.0)) * (float) (scene->getWidth() - 46), (float) scene->getHeight() * 0.5f - 8.0f };    // la banda 3
        if (scene != nullptr) drag (*scene, from, from.translated (50.0f, -30.0f));
        all (during);
        pump (20);
        undo.undo();
        pump (20);
        all (after);
        say (scene != nullptr && during != before && after == before, name + txt (": arrastrar el dibujo cambia el sonido, y se deshace de una vez"));

        // Con una imagen viva, como en la ventana: sin ninguna, JUCE rehace la tarjeta gráfica en cada captura (200 ms)
        const auto alive = face->createComponentSnapshot (face->getLocalBounds());
        const auto start = juce::Time::getMillisecondCounterHiRes();
        // Como en directo: cada lectura cambia algo y hay que rehacer el dibujo
        auto& moved = e->getParam (0);
        for (int i = 0; i < 20; ++i)
        {
            moved.setNormalisedParameter (0.3f + 0.02f * (float) i, juce::sendNotificationSync);
            face->tick (true);
            face->createComponentSnapshot (face->getLocalBounds());
        }
        const auto ms = (juce::Time::getMillisecondCounterHiRes() - start) / 20.0;
        std::cout << "  ..    " << name << ": " << ms << " ms por dibujo completo" << std::endl;
        say (ms < 25.0, name + ": se dibuja sin frenar la ventana");
        audio.removeEffect (*e);
        pump (20);
    }

    // Capturas en la fila de dispositivos, con la batería sonando
    audio.setCycleRange ({ te::BeatPosition(), te::BeatPosition::fromBeats (8.0) });
    audio.setCycleOn (true);
    if (driver != nullptr) driver->start (true);

    for (const juce::String name : names)
    {
        for (auto& t : fx::getEffectTypes())
            if (juce::String (t.name) == name) audio.addEffect (track->pluginList, t.xmlType);
        auto* e = dynamic_cast<fx::Effect*> (AudioEngine::getEffects (track->pluginList).getLast());
        if (e == nullptr) return;

        if (juce::String (name) == "Saturator")
        {
            e->getParam (0).setParameter (13.0f, juce::sendNotificationSync);
            e->getParam (3).setParameter (35.0f, juce::sendNotificationSync);
        }
        const auto put = [e] (std::initializer_list<std::pair<int, float>> values) { for (auto [i, v] : values) e->getParam (i).setParameter (v, juce::sendNotificationSync); };
        if (name == "Compressor") put ({ { 0, -24.0f }, { 4, 10.0f }, { 3, 220.0f } });
        if (name == "Glue Compressor") put ({ { 0, -20.0f }, { 7, 1.0f } });
        if (name == "Gate") put ({ { 0, -26.0f }, { 1, 10.0f }, { 3, 20.0f }, { 4, 35.0f } });
        if (name == "Limiter") put ({ { 0, 9.0f }, { 1, -3.0f }, { 2, 300.0f } });
        if (name == "Transient") put ({ { 0, 38.0f }, { 1, -40.0f } });

        if (name == "Auto Filter") put ({ { 1, 900.0f }, { 2, 55.0f }, { 3, 45.0f }, { 8, 90.0f }, { 9, 30.0f } });
        if (name == "Auto Pan") put ({ { 0, 80.0f } });
        if (name == "Chorus-Ensemble") put ({ { 0, 1.0f }, { 2, 70.0f } });
        if (name == "Phaser-Flanger") put ({ { 2, 60.0f }, { 3, 40.0f } });
        if (name == "Overdrive") put ({ { 0, 62.0f } });
        if (name == "Redux") put ({ { 0, 3.0f }, { 1, 7.0f } });
        if (name == "Delay") put ({ { 1, 3.0f }, { 2, 3.0f }, { 5, 72.0f }, { 6, 1.0f }, { 11, 45.0f } });
        if (name == "Rift") put ({ { 1, 8.0f }, { 2, 62.0f }, { 3, 38.0f } });
        if (name == "Vortex") put ({ { 1, 88.0f }, { 3, 30.0f } });
        if (name == "EQ Eight") put ({ { 0, 1.0f }, { 2, 34.0f }, { 8, 3.5f }, { 12, 260.0f }, { 13, -5.2f }, { 14, 1.6f }, { 23, 2.4f }, { 28, -3.0f }, { 29, 3.2f }, { 33, 4.2f } });

        Host window;
        auto* rack = new DeviceRack (audio);
        const int wide = juce::jmax (720, faces::create (audio, *e)->idealWidth (false) + 24);
        rack->setSize (wide, 342);
        window.setContentOwned (rack, true);
        window.setTopLeftPosition (40, 40);
        window.setVisible (true);
        pump (200);
        for (unsigned seen = 0, i = 0; i < 30 && std::exchange (seen, e->displayState().frame.load()) != e->displayState().frame.load(); ++i) pump (100);
        pump (260);
        save (*rack, folder.getChildFile (juce::String ("cara_") + name + "_quieto.png"));

        if (driver != nullptr)
        {
            audio.getTransport().play (false);
            pump (3150);
            say (e->displayState().frame.load() > 0, juce::String (name) + ": recibe la señal");

            if (name == "Compressor" || name == "Glue Compressor" || name == "Gate" || name == "Limiter" || name == "Transient")
            {
                // Lo que mueve el dibujo tiene que variar con la batería, no quedarse fijo
                float low = 1.0e6f, high = -1.0e6f;
                for (int i = 0; i < 50; ++i)
                {
                    pump (20);
                    const float now = e->hasReductionMeter() ? e->getReductionDb() : e->displayState().motion.load();
                    low = std::min (low, now);
                    high = std::max (high, now);
                }
                say (high - low > 0.1f, juce::String (name) + fmt (": la lectura en vivo sigue a la batería (de %.2f a %.2f)", low, high));
            }
            save (*rack, folder.getChildFile (juce::String ("cara_") + name + ".png"));
            pump (330);
            for (int i = 0; e->hasReductionMeter() && i < 60 && e->getReductionDb() > -8.0f; ++i) pump (15);      // los compresores, en un golpe
            const auto loud = [e]
            {
                const auto* t = e->getTraces();
                if (t == nullptr) return e->displayState().input.load() > 0.35f;
                float peak = 0.0f;
                for (unsigned i = 1; i < 1200; ++i) peak = std::max (peak, std::abs (t->in[(t->write.load() - i) & (fx::Effect::Traces::size - 1)].load()));
                return peak > 0.45f;
            };
            for (int i = 0; ! e->hasReductionMeter() && i < 150 && ! loud(); ++i) pump (10);
            pump (e->hasReductionMeter() ? 90 : 45);
            save (*rack, folder.getChildFile (juce::String ("cara_") + name + "_2.png"));
            audio.getTransport().stop (false, false);
        }

        // Compacto y con otras opciones
        if (name == "Topobajo") for (auto [i, v] : { std::pair<int, float> { 2, 6.0f }, { 9, 1.0f }, { 10, 41.7f } }) e->getParam (i).setParameter (v, juce::sendNotificationSync);
        if (name == "Saturator") for (auto [i, v] : { std::pair<int, float> { 1, 4.0f }, { 0, 20.0f }, { 4, 1.0f } }) e->getParam (i).setParameter (v, juce::sendNotificationSync);
        if (name == "Horizon") for (auto [i, v] : { std::pair<int, float> { 0, 400.0f }, { 3, 95.0f }, { 2, 90.0f } }) e->getParam (i).setParameter (v, juce::sendNotificationSync);
        if (name == "Compressor") put ({ { 0, -48.0f }, { 1, 20.0f }, { 4, 0.0f }, { 6, 1.0f } });
        if (name == "Glue Compressor") put ({ { 1, 2.0f }, { 2, 0.0f }, { 3, 1.0f }, { 7, 0.0f } });
        if (name == "Gate") put ({ { 1, 2.0f }, { 6, 1.0f } });
        if (name == "Limiter") put ({ { 0, 0.0f }, { 1, -0.3f }, { 3, 2.0f } });
        if (name == "Transient") put ({ { 0, -70.0f }, { 1, 80.0f }, { 3, -6.0f } });
        if (name == "Auto Filter") put ({ { 0, 2.0f }, { 5, 0.0f }, { 7, 1.0f } });
        if (name == "Auto Pan") put ({ { 2, 0.0f }, { 4, 3.0f }, { 5, 90.0f } });
        if (name == "Chorus-Ensemble") put ({ { 0, 2.0f } });
        if (name == "Phaser-Flanger") put ({ { 0, 2.0f } });
        if (name == "Flux") put ({ { 0, 2.0f }, { 3, 90.0f } });
        if (name == "Overdrive") put ({ { 0, 10.0f } });
        if (name == "Redux") put ({ { 0, 16.0f }, { 1, 30.0f } });
        if (name == "Mutation") put ({ { 0, 5.0f } });
        if (name == "EQ Eight") put ({ { 11, 4.0f }, { 35, 1.0f }, { 39, 2.0f } });
        if (name == "Utility") put ({ { 1, -45.0f }, { 2, 180.0f } });
        if (name == "Delay") put ({ { 0, 0.0f }, { 3, 380.0f }, { 4, 510.0f }, { 6, 0.0f } });
        if (name == "Rift") put ({ { 1, 16.0f }, { 3, 100.0f } });
        if (name == "Abyss") put ({ { 1, 1500.0f }, { 2, 30.0f } });
        if (name == "Vortex") put ({ { 0, 400.0f }, { 2, 70.0f } });
        if (name == "Spectra") put ({ { 2, 1.0f }, { 3, 60.0f } });
        if (name == "Morph") put ({ { 1, -5.0f }, { 3, 50.0f } });
        if (name == "Strata") put ({ { 0, 500.0f }, { 3, 1500.0f }, { 1, 95.0f } });
        for (auto* c : rack->getChildren())
            if (auto* b = dynamic_cast<juce::TextButton*> (c); b != nullptr && b->getButtonText() == "Compacto") b->setToggleState (true, juce::sendNotificationSync);
        rack->setSize (wide, 266);
        pump (150);
        save (*rack, folder.getChildFile (juce::String ("cara_") + name + "_compacto.png"));

        rack->setSize (wide, 460);
        pump (120);
        save (*rack, folder.getChildFile (juce::String ("cara_") + name + "_alto.png"));
        window.clearContentComponent();
        audio.removeEffect (*e);
        pump (50);
    }

    if (withGranite) granitePanel (audio, folder, say, driver.get());
    audio.newProject();
    driver.reset();
}
}
