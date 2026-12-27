// Autopruebas de las caras propias de los efectos: que se puedan mover todos sus parámetros, que cada gesto se deshaga
// de una vez y que se vean bien a varios tamaños (deja capturas en la carpeta).
#include "SelfTestArrange.h"
#include "ClipAudio.h"
#include "VirtualDevice.h"
#include "Effects/Effects.h"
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
    const char* const names[] = { "Topobajo", "Saturator", "Horizon", "Compressor", "Glue Compressor", "Gate", "Limiter", "Transient" };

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
            e->baseClassInitialise ({ te::TimePosition(), 48000.0, 480 });
            const int late = e->latencyInSamples();
            for (int pos = 0; pos < b.getNumSamples(); pos += 480)
                e->applyToBuffer ({ &b, pos, 480, nullptr, 0.0, { te::TimePosition::fromSeconds (pos / 48000.0), te::TimePosition::fromSeconds ((pos + 480) / 48000.0) }, false, false, false, false });
            e->baseClassDeinitialise();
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

        // El dibujo también se arrastra
        juce::Component* scene = nullptr;
        for (auto* c : face->getChildren())
            if (dynamic_cast<faces::Dial*> (c) == nullptr && dynamic_cast<faces::Picker*> (c) == nullptr) scene = c;
        std::vector<float> before, during, after;
        const auto all = [&] (std::vector<float>& to) { for (int i = 0; i < e->getNumParams(); ++i) to.push_back (e->getParam (i).getCurrentValue()); };
        all (before);
        if (scene != nullptr) drag (*scene, { 100.0f, 60.0f }, { 150.0f, 30.0f });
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

    struct Host final  : juce::DocumentWindow
    {
        Host() : DocumentWindow ("Valley S. (autoprueba)", juce::Colours::black, 0) {}
    };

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

        Host window;
        auto* rack = new DeviceRack (audio);
        rack->setSize (720, 342);
        window.setContentOwned (rack, true);
        window.setTopLeftPosition (40, 40);
        window.setVisible (true);
        pump (200);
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
            if (e->hasReductionMeter()) pump (90);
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
        for (auto* c : rack->getChildren())
            if (auto* b = dynamic_cast<juce::TextButton*> (c); b != nullptr && b->getButtonText() == "Compacto") b->setToggleState (true, juce::sendNotificationSync);
        rack->setSize (720, 266);
        pump (150);
        save (*rack, folder.getChildFile (juce::String ("cara_") + name + "_compacto.png"));

        rack->setSize (720, 460);
        pump (120);
        save (*rack, folder.getChildFile (juce::String ("cara_") + name + "_alto.png"));
        window.clearContentComponent();
        audio.removeEffect (*e);
        pump (50);
    }

    audio.newProject();
    driver.reset();
}
}
