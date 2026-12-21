// Autopruebas del arreglo: arrastrar pistas.
// La parte de interfaz usa un TrackArea sin ventana y le manda los mismos avisos de ratón que recibiría de verdad.
#include "SelfTestArrange.h"
#include "../UI/TrackArea.h"

namespace valley
{
namespace
{
    juce::String trackOrder (AudioEngine& audio)
    {
        juce::String s;

        for (auto* t : audio.getTracks())
        {
            if (audio.getStackOf (*t) != nullptr)
                s << "(" << t->getName() << ")";
            else
                s << t->getName();
        }

        return s;
    }

    te::AudioTrack* named (AudioEngine& audio, const juce::String& name)
    {
        for (auto* t : audio.getTracks())
            if (t->getName() == name)
                return t;

        return nullptr;
    }

    void resetTracks (AudioEngine& audio, const juce::StringArray& names)
    {
        audio.newProject();
        auto old = audio.getTracks();

        for (auto& n : names)
            if (auto* t = audio.addAudioTrack())
                t->setName (n);

        for (auto* t : old)
            audio.deleteTrack (t);
    }

    /** Ratón simulado sobre un componente (sin ventana: no toca la pantalla del usuario). */
    struct Mouse
    {
        juce::Component& root;
        juce::Component* target = nullptr;
        juce::Point<float> downAt;

        juce::MouseEvent event (juce::Point<float> p, juce::ModifierKeys mods, bool moved) const
        {
            auto local = target->getLocalPoint (&root, p), localDown = target->getLocalPoint (&root, downAt);
            const auto now = juce::Time::getCurrentTime();
            return { juce::Desktop::getInstance().getMainMouseSource(), local, mods, juce::MouseInputSource::defaultPressure,
                     0.0f, 0.0f, 0.0f, 0.0f, target, target, now, localDown, now, 1, moved };
        }

        void down (juce::Point<float> p, int mods = 0)
        {
            downAt = p;
            target = root.getComponentAt (p);
            target = target != nullptr ? target : &root;
            target->mouseDown (event (p, juce::ModifierKeys (mods | juce::ModifierKeys::leftButtonModifier), false));
        }

        void drag (juce::Point<float> p, int mods = 0)   { target->mouseDrag (event (p, juce::ModifierKeys (mods | juce::ModifierKeys::leftButtonModifier), true)); }
        void up (juce::Point<float> p, int mods = 0)     { target->mouseUp (event (p, juce::ModifierKeys (mods), true)); }
    };

    void savePicture (juce::Component& c, const juce::File& f)
    {
        f.deleteFile();

        if (auto os = f.createOutputStream())
            juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds()), *os);
    }

    void pump()   { juce::MessageManager::getInstance()->runDispatchLoopUntil (60); }
}

void runTrackDragTests (AudioEngine& audio, const juce::File& folder, const SelfTestCheck& check)
{
    std::cout << "  ..    Arrastrar pistas" << std::endl;
    //--- Motor: orden, varias a la vez, stacks y deshacer
    resetTracks (audio, { "A", "B", "C", "D", "E", "F" });
    auto t = [&] (const char* n) { return named (audio, n); };
    auto undo = [&] { audio.getEdit().getUndoManager().undo(); };

    auto expect = [&] (const juce::String& order, const char* what)
    {
        const auto now = trackOrder (audio);
        check (now == order, txt ("arrastrar pistas: ") + txt (what) + "  " + now + (now == order ? juce::String() : "  esperado " + order));
    };

    expect ("ABCDEF", "seis pistas");
    audio.moveTracks ({ t ("A") }, t ("C"), nullptr);                expect ("BCADEF", "bajar una");
    audio.moveTracks ({ t ("F") }, nullptr, nullptr);                expect ("FBCADE", "subir a la primera");
    audio.moveTracks ({ t ("E"), t ("B") }, t ("C"), nullptr);       expect ("FCBEAD", "dos a la vez conservan su orden");
    check (! audio.moveTracks ({ t ("C") }, t ("F"), nullptr) && ! audio.moveTracks ({ t ("C") }, t ("C"), nullptr),
           txt ("arrastrar pistas: soltar en el mismo sitio no cambia nada"));
    undo(); undo(); undo();                                          expect ("ABCDEF", "deshacer, un paso por arrastre");

    auto* stack = audio.createTrackStack ({ t ("B"), t ("C") });

    if (stack == nullptr)
    {
        check (false, "arrastrar pistas: crear el stack");
        return;
    }

    stack->setName ("S");                                            expect ("AS(B)(C)DEF", "un Track Stack");
    audio.moveTracks ({ t ("E") }, t ("B"), stack);                  expect ("AS(B)(E)(C)DF", "meter una entre las del stack");
    check (AudioEngine::getTrackDestination (*t ("E")) == stack, "arrastrar pistas: la que entra suena por el stack");
    audio.moveTracks ({ t ("A"), t ("F") }, stack, stack);           expect ("S(A)(F)(B)(E)(C)D", "meter dos al principio");
    audio.moveTracks ({ t ("F"), t ("C") }, t ("D"), nullptr);       expect ("S(A)(B)(E)DFC", "sacar dos");
    check (AudioEngine::getTrackDestination (*t ("F")) == nullptr, txt ("arrastrar pistas: la que sale vuelve al máster"));
    undo();                                                          expect ("S(A)(F)(B)(E)(C)D", "deshacer una salida (orden y salida a la vez)");
    audio.moveTracks ({ stack }, t ("D"), nullptr);                  expect ("DS(A)(F)(B)(E)(C)", "el stack se lleva sus pistas");
    audio.moveTracks ({ t ("A"), stack }, nullptr, nullptr);         expect ("S(A)(F)(B)(E)(C)D", "stack y una pista suya: no la suelta");
    check (! audio.moveTracks ({ stack }, t ("A"), stack) , txt ("arrastrar pistas: un stack no se mete en sí mismo"));
    audio.moveTracks ({ t ("B") }, t ("C"), stack);                  expect ("S(A)(F)(E)(C)(B)D", "ordenar dentro del stack");

    // Una Aux no entra en un stack: se queda detrás
    if (auto* aux = audio.getOrCreateAuxTrack (0))
    {
        aux->setName ("X");
        audio.moveTracks ({ aux }, t ("A"), stack);                  expect ("S(A)(F)(E)(C)(B)XD", "una Aux no entra en el stack");
    }

    // La salida de un stack que va a un bus: sus pistas, al salir, van a ese bus
    audio.setTrackOutputToBus (*stack, 0);
    audio.moveTracks ({ t ("A") }, t ("D"), nullptr);
    check (AudioEngine::getTrackDestination (*t ("A")) == audio.getAuxTrack (0), txt ("arrastrar pistas: al salir va a donde iba el stack"));

    //--- Interfaz: el gesto completo con el ratón sobre las cabeceras
    resetTracks (audio, { "A", "B", "C", "D" });
    auto oldCallback = audio.onTracksChanged;

    {
        TrackArea area (audio);
        area.setSize (900, 520);
        area.setVisible (true);   // sin ventana, pero visible para buscar qué hay bajo el ratón
        audio.onTracksChanged = [&] { area.rebuild(); };
        Mouse m { area };
        const float top = 58.0f, row = 58.0f;   // regla y alto de pista
        auto at = [&] (int r, float where) { return juce::Point<float> (12.0f, top + row * ((float) r + where)); };

        auto dragTrack = [&] (int from, juce::Point<float> to, int mods = 0)
        {
            m.down (at (from, 0.8f), mods);
            m.drag (at (from, 0.8f).translated (0.0f, to.y > at (from, 0.8f).y ? 8.0f : -8.0f), mods);
            m.drag (to, mods);
        };

        auto finish = [&] (juce::Point<float> to) { m.up (to); pump(); };

        audio.selectTrack (t ("A"));
        dragTrack (2, at (0, 0.2f));      // C, que no estaba elegida: las cabeceras se rehacen a mitad del gesto
        savePicture (area, folder.getChildFile ("arrastre_orden.png"));
        finish (at (0, 0.2f));                                       expect ("CABD", "con el ratón, subir una");
        check (audio.getSelectedTrack() == t ("C"), txt ("arrastrar pistas: con el ratón, la arrastrada queda elegida"));

        m.down (at (1, 0.8f)); m.drag (at (1, 0.8f).translated (0.0f, 2.0f)); m.up (at (1, 0.8f)); pump();
        expect ("CABD", "con el ratón, un clic no mueve nada");

        auto* s2 = audio.createTrackStack ({ t ("A") });
        s2->setName ("S");                                           expect ("CS(A)BD", "con el ratón, un stack");
        dragTrack (4, at (1, 0.5f));      // D encima de la cabecera del stack
        savePicture (area, folder.getChildFile ("arrastre_stack.png"));
        finish (at (1, 0.5f));                                       expect ("CS(A)(D)B", "con el ratón, soltar encima del stack la mete");
        dragTrack (2, at (4, 0.8f));
        finish (at (4, 0.8f));                                       expect ("CS(D)BA", "con el ratón, sacarla arrastrándola fuera");
        dragTrack (0, { 12.0f, top + row * 5.0f + 40.0f });
        finish ({ 12.0f, top + row * 5.0f + 40.0f });                expect ("S(D)BAC", "con el ratón, debajo de todas");

        // Varias elegidas con Ctrl se arrastran juntas
        m.down (at (2, 0.8f)); m.up (at (2, 0.8f)); pump();
        m.down (at (4, 0.8f), juce::ModifierKeys::ctrlModifier); m.up (at (4, 0.8f), juce::ModifierKeys::ctrlModifier); pump();
        dragTrack (4, at (1, 0.2f));
        savePicture (area, folder.getChildFile ("arrastre_varias.png"));
        finish (at (1, 0.2f));                                       expect ("S(B)(C)(D)A", "con el ratón, varias a la vez dentro del stack");

        // Con el stack plegado también se puede soltar encima
        audio.setStackFolded (*named (audio, "S"), true);
        dragTrack (1, at (0, 0.5f));      // A es la segunda fila visible
        finish (at (0, 0.5f));                                       expect ("S(B)(C)(D)(A)", "con el ratón, en un stack plegado");
        audio.onTracksChanged = nullptr;
    }

    audio.onTracksChanged = oldCallback;
}

}
