// Autopruebas del arreglo: arrastrar pistas, y fundidos y crossfades.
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

//==============================================================================
// Fundidos y crossfades
namespace
{
    constexpr double fadeRate = 44100.0;

    juce::File writeFadeFile (const juce::File& folder, const juce::String& name, const std::function<float (int)>& fn, double seconds)
    {
        auto f = folder.getChildFile (name);
        f.deleteFile();
        juce::AudioBuffer<float> b (1, (int) (seconds * fadeRate));

        for (int i = 0; i < b.getNumSamples(); ++i)
            b.setSample (0, i, fn (i));

        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
        auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (fadeRate).withNumChannels (1).withBitsPerSample (32));

        if (w != nullptr)
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());

        return f;
    }

    juce::AudioBuffer<float> renderAll (AudioEngine& audio, const juce::File& folder, double seconds)
    {
        auto& edit = audio.getEdit();
        auto file = folder.getChildFile ("fundidos_render.wav");
        file.deleteFile();
        juce::WavAudioFormat wav;
        juce::Array<te::Track*> tracks;

        for (auto* t : audio.getTracks())
            tracks.add (t);

        te::Renderer::Parameters p (edit);
        p.destFile = file;
        p.audioFormat = &wav;
        p.bitDepth = 32;
        p.sampleRateForAudio = fadeRate;
        p.blockSizeForAudio = 512;
        p.time = { te::TimePosition(), te::TimePosition::fromSeconds (seconds) };
        p.tracksToDo = te::toBitSet (tracks);
        p.usePlugins = true;
        p.useMasterPlugins = false;
        p.canRenderInMono = false;
        p.checkNodesForAudio = false;
        p.ditheringEnabled = false;
        te::Renderer::renderToFile ("fundidos", p);

        juce::AudioBuffer<float> b;
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();

        if (std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (file)); r != nullptr)
        {
            b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, b.getNumSamples(), 0, true, true);
        }

        return b;
    }

    float maxDifference (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, double from, double to)
    {
        float d = a.getNumSamples() > 0 && b.getNumSamples() > 0 ? 0.0f : 99.0f;

        for (int i = (int) (from * fadeRate); i < juce::jmin (a.getNumSamples(), b.getNumSamples(), (int) (to * fadeRate)); ++i)
            d = juce::jmax (d, std::abs (a.getSample (0, i) - b.getSample (0, i)));

        return d;
    }

    /** Los clips de una pista por orden: «[2-6x6-10]», con «x» donde hay crossfade y los bordes lógicos en tiempos. */
    juce::String clipLayout (te::AudioTrack& t)
    {
        juce::Array<te::Clip*> clips;
        clips.addArray (t.getClips());
        std::sort (clips.begin(), clips.end(), [] (te::Clip* a, te::Clip* b)
                   { return fades::getLogicalRange (*a).getStart() < fades::getLogicalRange (*b).getStart(); });
        juce::String s;

        for (auto* c : clips)
        {
            const auto r = fades::getLogicalRange (*c);
            auto* a = dynamic_cast<te::AudioClipBase*> (c);

            if (s.isNotEmpty())
                s << (a != nullptr && fades::getPartner (*a, fades::Side::in) != nullptr ? "x" : " ");

            s << juce::String (r.getStart().inBeats(), 2) << "-" << juce::String (r.getEnd().inBeats(), 2);
        }

        return s;
    }
}

void runFadeTests (AudioEngine& audio, const juce::File& folder, const SelfTestCheck& check)
{
    using fades::Side;
    std::cout << "  ..    Fundidos y crossfades" << std::endl;
    auto say = [&] (bool ok, const char* what, const juce::String& detail = {}) { check (ok, txt ("fundidos: ") + txt (what) + "  " + detail); };
    auto near = [] (double a, double b, double tol = 1.0e-3) { return std::abs (a - b) < tol; };
    auto num = [] (double v) { return juce::String (v, 4); };

    // Un sonido que no se repite (barrido) y uno constante, para medir la forma
    auto sweep = writeFadeFile (folder, "fundidos_barrido.wav", [] (int i)
    {
        const double s = i / fadeRate;
        return (float) (0.4 * std::sin (juce::MathConstants<double>::twoPi * (150.0 * s + 40.0 * s * s)));
    }, 4.0);
    auto constant = writeFadeFile (folder, "fundidos_continua.wav", [] (int) { return 0.5f; }, 4.0);

    auto& engine = audio.getEngine();
    const bool edgeFadesBefore = fades::areEdgeFadesOn (engine);
    fades::setEdgeFadesOn (engine, true);

    auto track = [&] { return named (audio, "F"); };
    auto toTime = [&] (double b) { return audio.getEdit().tempoSequence.toTime (te::BeatPosition::fromBeats (b)); };

    auto clipFrom = [&] (double b) -> te::AudioClipBase*   // el que empieza ahí (borde lógico)
    {
        for (auto* c : track()->getClips())
            if (std::abs (fades::getLogicalRange (*c).getStart().inBeats() - b) < 0.01)
                return dynamic_cast<te::AudioClipBase*> (c);

        return nullptr;
    };

    auto add = [&] (const juce::File& f, double b, double beats, double offset = 0.0) -> te::Clip*
    {
        const auto start = toTime (b);
        return track()->insertWaveClip ("c", f, { { start, toTime (b + beats) }, te::TimeDuration::fromSeconds (offset) }, false).get();
    };

    // A 120, 4 s son 8 tiempos: del 2 al 10, cortado en el 6
    auto fresh = [&] (const juce::File& f)
    {
        resetTracks (audio, { "F" });
        audio.setBpm (120.0);
        add (f, 2.0, 8.0);
        audio.getEdit().getUndoManager().beginNewTransaction();
    };

    auto cut = [&] (double at)
    {
        for (auto* c : track()->getClips())
        {
            const auto r = fades::getLogicalRange (*c);

            if (r.getStart().inBeats() < at && r.getEnd().inBeats() > at)
                return fades::split (*c, te::BeatPosition::fromBeats (at)) != nullptr;
        }

        return false;
    };

    auto layout = [&] (const juce::String& expected, const char* what)
    {
        const auto now = clipLayout (*track());
        say (now == expected, what, now + (now == expected ? juce::String() : "  esperado " + expected));
    };

    //--- Crossfade: transparente, con sus límites, y se deshace
    fresh (sweep);
    const auto original = renderAll (audio, folder, 5.5);
    say (original.getMagnitude (0, original.getNumSamples()) > 0.1f, "el sonido de prueba suena");
    say (cut (6.0), "dividir");
    layout ("2.00-6.00 6.00-10.00", "dos mitades");
    auto* l = clipFrom (2.0);
    auto* r = clipFrom (6.0);

    if (l == nullptr || r == nullptr)
        return;

    say (near (fades::getRoom (*l, Side::out), 4.0) && near (fades::getRoom (*r, Side::in), 4.0) && near (fades::getRoom (*l, Side::in), 0.0)
          && near (fades::getRoom (*r, Side::out), 0.0), "audio disponible más allá de cada borde",
         num (fades::getRoom (*l, Side::out)) + " " + num (fades::getRoom (*r, Side::in)));

    audio.getEdit().getUndoManager().beginNewTransaction();
    say (fades::setCrossfade (*l, *r, 1.0, 0.5) && near (fades::getHead (*r), 1.0) && near (fades::getTail (*l), 0.5), "crossfade no simétrico");
    layout ("2.00-6.00x6.00-10.00", "los bordes del corte no se mueven");
    say (near (fades::getFade (*l, Side::out), 0.75) && near (fades::getFade (*r, Side::in), 0.75), "dura lo que el solape",
         num (fades::getFade (*l, Side::out)));

    float diff = maxDifference (original, renderAll (audio, folder, 5.5), 0.0, 5.5);
    say (diff < 2.0e-3f, "crossfade recto entre dos mitades: suena igual que sin cortar", "diferencia " + juce::String (diff, 6));

    // Al deshacer y rehacer
    audio.getEdit().getUndoManager().undo();
    layout ("2.00-6.00 6.00-10.00", "deshacer el crossfade");
    say (near (l->getEndBeat().inBeats(), 6.0) && near (r->getStartBeat().inBeats(), 6.0), "deshacer devuelve el audio a su sitio");
    audio.getEdit().getUndoManager().redo();
    layout ("2.00-6.00x6.00-10.00", "rehacer el crossfade");

    fades::setCrossfade (*l, *r, 100.0, 100.0);
    say (near (fades::getHead (*r), 4.0) && near (fades::getTail (*l), 4.0), "no pasa del principio ni del final del archivo",
         num (fades::getHead (*r)) + " " + num (fades::getTail (*l)));
    fades::setCrossfade (*l, *r, 0.5, 0.5);
    fades::setFade (*l, Side::in, 0.5);   // un tiempo
    fades::setCrossfade (*l, *r, 100.0, 0.5);
    say (near (fades::getHead (*r), 3.0), "no pisa el fundido de entrada del otro clip", num (fades::getHead (*r)));
    fades::setCrossfade (*l, *r, 1.0, 0.5);
    fades::setFade (*l, Side::in, 100.0);
    say (near (fades::getFade (*l, Side::in), 1.5), "el fundido no pisa el crossfade", num (fades::getFade (*l, Side::in)));
    fades::setFade (*l, Side::out, 0.1);
    say (near (fades::getFade (*l, Side::out), 0.75), "un lado con crossfade no admite un fundido suelto");

    // Guardar y abrir
    {
        auto file = folder.getChildFile ("fundidos.valleys");
        file.deleteFile();
        fades::setCurve (*l, Side::out, fades::makeCurve ({ 0.4f, -0.3f }));
        bool done = false;
        audio.saveProjectAs (file, [&] (bool) { done = true; });

        for (int i = 0; i < 100 && ! done; ++i)
            pump();

        say (done && audio.openProject (file) && track() != nullptr, "guardar y abrir");

        if (track() == nullptr)
            return;

        layout ("2.00-6.00x6.00-10.00", "el crossfade se guarda");
        l = clipFrom (2.0);
        const auto s = l != nullptr ? fades::getShape (fades::getCurve (*l, Side::out)) : fades::Shape();
        say (near (s.skew, 0.4) && near (s.slope, -0.3), "la forma se guarda", num (s.skew) + " " + num (s.slope));
        say (! fades::validate (audio.getEdit()), "al abrir está todo en orden");
    }

    //--- Forma: lo que suena es la curva que se dibuja
    for (auto shape : { fades::Shape { 0.0f, 0.0f }, fades::Shape { 0.7f, 0.0f }, fades::Shape { -0.6f, 0.5f }, fades::Shape { 0.2f, -0.8f } })
    {
        fresh (constant);
        auto* c = clipFrom (2.0);
        const auto flat = renderAll (audio, folder, 5.5);
        const auto type = fades::makeCurve (shape);
        fades::setFade (*c, Side::in, 1.0);
        fades::setFade (*c, Side::out, 1.0);
        fades::setCurve (*c, Side::in, type);
        fades::setCurve (*c, Side::out, type);
        const auto b = renderAll (audio, folder, 5.5);
        float worst = 0.0f;

        for (double a = 0.05; a < 1.0; a += 0.05)
        {
            const float expected = te::AudioFadeCurve::alphaToGainForType (type, (float) a);
            auto gain = [&] (double seconds) { const int i = (int) (seconds * fadeRate); return b.getSample (0, i) / flat.getSample (0, i); };
            worst = juce::jmax (worst, std::abs (gain (1.0 + a) - expected), std::abs (gain (5.0 - a) - expected));
        }

        say (worst < 0.01f, "la forma que suena es la que se dibuja",
             juce::String (shape.skew, 1) + " / " + juce::String (shape.slope, 1) + ": error " + juce::String (worst, 4));
        const float at = fades::positionForGain (shape, 0.5f);
        say (near (te::AudioFadeCurve::alphaToGainForType (type, at), 0.5, 0.01) && near (fades::skewForPosition (shape.slope, 0.5f, at), shape.skew, 0.02),
             "el asa de la curva cae sobre la curva", num (at));
    }

    //--- Colocar encima recorta lo de debajo
    fresh (sweep);
    auto place = [&] (double b, double beats)
    {
        auto* p = add (sweep, b, beats, 1.0);
        fades::trimOverlapped (*track(), { p });
    };

    place (4.0, 2.0);   layout ("2.00-4.00 4.00-6.00 6.00-10.00", "un clip en medio de otro lo parte en dos");
    say (clipFrom (6.0) != nullptr && near (clipFrom (6.0)->getPosition().getOffset().inSeconds(), 2.0), "el trozo de detrás sigue en su sitio");
    place (1.0, 2.0);   layout ("1.00-3.00 3.00-4.00 4.00-6.00 6.00-10.00", "encima del principio");
    place (2.5, 4.0);   layout ("1.00-2.50 2.50-6.50 6.50-10.00", "tapa unos y recorta otros");

    //--- Dividir un clip con crossfades: se quedan donde estaban
    fresh (sweep);
    cut (6.0);
    fades::setCrossfade (*clipFrom (2.0), *clipFrom (6.0), 0.5, 0.5);
    say (cut (4.0) && cut (8.0), "dividir dos clips con crossfade");
    layout ("2.00-4.00 4.00-6.00x6.00-8.00 8.00-10.00", "el crossfade sigue en su corte");
    say (! fades::validate (audio.getEdit()), "y no queda nada a medias");

    //--- Fundidos de 4 ms en los cortes
    fades::addEdgeFades (audio.getEdit(), { clipFrom (2.0)->itemID, clipFrom (4.0)->itemID });
    layout ("2.00-4.00x4.00-6.00x6.00-8.00 8.00-10.00", "entre dos trozos, un crossfade de 4 ms");
    say (near (fades::getFade (*clipFrom (4.0), Side::in), 0.004, 1.0e-5), "de 4 ms", num (fades::getFade (*clipFrom (4.0), Side::in)));
    say (fades::getFade (*clipFrom (2.0), Side::in) == 0.0, "el ataque del sonido no se toca");
    diff = maxDifference (original, renderAll (audio, folder, 5.5), 0.0, 3.9);
    say (diff < 2.0e-3f, "los cortes con crossfade no se oyen", "diferencia " + juce::String (diff, 6));

    //--- Un cambio por otra vía: el crossfade se deshace sin dejar solapes
    clipFrom (6.0)->setStart (toTime (6.7), false, true);
    say (fades::validate (audio.getEdit()) && ! fades::validate (audio.getEdit()), "si un clip se mueve por otra vía, su crossfade se quita");
    say (fades::getPartner (*clipFrom (4.0), Side::out) == nullptr && near (clipFrom (4.0)->getEndBeat().inBeats(), 6.0), "y el otro vuelve a su corte");

    // Cambio de tempo
    fresh (sweep);
    cut (6.0);
    fades::setCrossfade (*clipFrom (2.0), *clipFrom (6.0), 0.5, 0.5);
    audio.setBpm (90.0);
    fades::validate (audio.getEdit());
    say (! fades::validate (audio.getEdit()), "un cambio de tempo no lo deja a medias", clipLayout (*track()));

    fresh (sweep);

    if (auto* c = clipFrom (2.0))
    {
        // Un clip que sigue el tempo (lo normal en Valley): el crossfade se mantiene
        if (auto* w = dynamic_cast<te::WaveAudioClip*> (c))
            w->getLoopInfo().setBpm (120.0, w->getAudioFile().getInfo());

        c->setAutoTempo (true);
        cut (6.0);
        fades::setCrossfade (*clipFrom (2.0), *clipFrom (6.0), 0.5, 0.5);
        audio.setBpm (90.0);
        fades::validate (audio.getEdit());
        layout ("2.00-6.00x6.00-10.00", "si los clips siguen el tempo, al cambiarlo se conserva el crossfade");
        say (near (fades::getFade (*clipFrom (2.0), Side::out), 60.0 / 90.0) && ! fades::validate (audio.getEdit()), "y dura lo que el solape nuevo",
             num (fades::getFade (*clipFrom (2.0), Side::out)));
        fades::setCrossfade (*clipFrom (2.0), *clipFrom (6.0), 100.0, 100.0);
        say (near (fades::getHead (*clipFrom (6.0)), 4.0, 0.01) && near (fades::getTail (*clipFrom (2.0)), 4.0, 0.01), "con los mismos límites",
             num (fades::getHead (*clipFrom (6.0))) + " " + num (fades::getTail (*clipFrom (2.0))));
        audio.setBpm (120.0);
    }

    //--- Interfaz: asas, mover, recortar y teclas (el proyecto nuevo, antes de crearla)
    fresh (sweep);
    cut (6.0);
    auto oldCallback = audio.onTracksChanged;
    {
        TrackArea area (audio);
        area.setSize (900, 520);
        area.setVisible (true);
        audio.onTracksChanged = [&] { area.rebuild(); };
        Mouse m { area };

        auto handle = [&] (double clipStart, Side s, bool curve) { auto* c = clipFrom (clipStart); return c != nullptr ? area.getFadeHandlePosition (*c, s, curve) : juce::Point<float>(); };
        auto xOf = [&] (double b) { return area.getXForBeat (b); };

        auto gesture = [&] (juce::Point<float> from, juce::Point<float> to, int mods = 0, const juce::String& picture = {})
        {
            m.down (from);
            m.drag (from + (to - from) * 0.5f, mods);
            m.drag (to, mods);

            if (picture.isNotEmpty())
                savePicture (area, folder.getChildFile (picture));

            m.up (to, mods);
            pump();
        };

        const float bodyY = 80.0f;   // dentro del clip, por debajo de las asas

        // Fundido de entrada, por su asa
        auto from = handle (2.0, Side::in, false);
        gesture (from, { xOf (3.0), from.y }, 0, "fundido_entrada.png");
        say (near (fades::getFade (*clipFrom (2.0), Side::in), 0.5, 0.02), "con el ratón, fundido de entrada", num (fades::getFade (*clipFrom (2.0), Side::in)));
        say (clipFrom (2.0) != nullptr && fades::getPartner (*clipFrom (2.0), Side::out) == nullptr, "y nada más");

        // La salida, por encima del clip de al lado: crossfade
        from = handle (2.0, Side::out, false);
        gesture (from, { xOf (7.0), from.y }, 0, "crossfade_final.png");
        layout ("2.00-6.00x6.00-10.00", "con el ratón, arrastrar el fundido sobre el clip pegado hace un crossfade");
        say (near (fades::getTail (*clipFrom (2.0)), 1.0, 0.05), "hasta donde está el ratón", num (fades::getTail (*clipFrom (2.0))));
        from = handle (6.0, Side::in, false);
        gesture (from, { xOf (4.5), from.y });
        say (near (fades::getHead (*clipFrom (6.0)), 1.5, 0.05) && near (fades::getTail (*clipFrom (2.0)), 1.0, 0.05), "y el otro borde, por separado",
             num (fades::getHead (*clipFrom (6.0))) + " " + num (fades::getTail (*clipFrom (2.0))));

        // La forma, por el asa redonda
        from = handle (2.0, Side::out, true);
        gesture (from, from + juce::Point<float> (14.0f, -6.0f), 0, "crossfade_curva.png");
        const auto shape = fades::getShape (fades::getCurve (*clipFrom (2.0), Side::out));
        say (shape.skew > 0.05f && shape.slope > 0.05f, "con el ratón, cambiar la forma", num (shape.skew) + " " + num (shape.slope));
        say (fades::getCurve (*clipFrom (6.0), Side::in) == te::AudioFadeCurve::linear, "la del otro clip no cambia");

        // Mover los dos: siguen unidos. Mover uno: se separan
        const auto shapeBefore = fades::getCurve (*clipFrom (2.0), Side::out);
        m.down ({ xOf (3.7), bodyY }); m.up ({ xOf (3.7), bodyY });
        m.down ({ xOf (8.5), bodyY }, juce::ModifierKeys::ctrlModifier); m.up ({ xOf (8.5), bodyY }, juce::ModifierKeys::ctrlModifier);
        gesture ({ xOf (8.5), bodyY }, { xOf (9.5), bodyY });
        layout ("3.00-7.00x7.00-11.00", "con el ratón, mover los dos clips conserva el crossfade");
        say (clipFrom (3.0) != nullptr && fades::getCurve (*clipFrom (3.0), Side::out) == shapeBefore && near (fades::getHead (*clipFrom (7.0)), 1.5, 0.05),
             "con su forma y su duración");
        savePicture (area, folder.getChildFile ("crossfade_movido.png"));
        area.handleKey (juce::KeyPress (juce::KeyPress::escapeKey));
        gesture ({ xOf (9.5), bodyY }, { xOf (12.5), bodyY });
        layout ("3.00-7.00 10.00-14.00", "con el ratón, mover uno los separa");
        say (near (clipFrom (3.0)->getEndBeat().inBeats(), 7.0), "y el otro vuelve a su corte");
        audio.getEdit().getUndoManager().undo();
        layout ("3.00-7.00x7.00-11.00", "deshacer el movimiento devuelve el crossfade");

        // Soltarlo encima del otro lo recorta
        area.handleKey (juce::KeyPress (juce::KeyPress::escapeKey));
        gesture ({ xOf (9.5), bodyY }, { xOf (7.5), bodyY });
        layout ("3.00-5.00x5.00-9.00", "con el ratón, soltar encima recorta el de debajo");
        audio.getEdit().getUndoManager().undo();

        // Recortar el principio, por abajo a la izquierda, y dividir con Ctrl+T
        for (te::Clip::Ptr c; ! track()->getClips().isEmpty();)
        {
            c = track()->getClips().getFirst();
            c->removeFromParent();
        }

        add (sweep, 2.0, 8.0);
        area.rebuild();
        gesture ({ xOf (2.0) + 2.0f, 58.0f + 52.0f }, { xOf (3.0) + 2.0f, 58.0f + 52.0f });
        layout ("3.00-10.00", "con el ratón, recortar el principio");
        say (clipFrom (3.0) != nullptr && near (clipFrom (3.0)->getPosition().getOffset().inSeconds(), 0.5), "el contenido no se mueve");
        gesture ({ xOf (3.0) + 2.0f, 58.0f + 52.0f }, { xOf (0.5), 58.0f + 52.0f });
        layout ("2.00-10.00", "y hacia atrás, hasta donde hay audio");
        audio.getTransport().setPosition (toTime (6.0));
        area.handleKey (juce::KeyPress ('T', juce::ModifierKeys::commandModifier, 0));
        layout ("2.00-6.00x6.00-10.00", "Ctrl+T divide en el cursor");

        // Ctrl+Alt+F y Supr sobre un asa
        area.handleKey (juce::KeyPress ('A', juce::ModifierKeys::commandModifier, 0));
        area.handleKey (juce::KeyPress ('F', juce::ModifierKeys::commandModifier | juce::ModifierKeys::altModifier, 0));
        say (clipFrom (6.0) != nullptr && near (fades::getHead (*clipFrom (6.0)), 0.125) && fades::getFade (*clipFrom (2.0), Side::in) > 0.01, "Ctrl+Alt+F: crossfade en el medio y fundidos en los extremos",
             num (fades::getHead (*clipFrom (6.0))) + " " + num (fades::getFade (*clipFrom (2.0), Side::in)));
        from = handle (2.0, Side::in, false);
        m.down (from); m.up (from); pump();
        area.handleKey (juce::KeyPress (juce::KeyPress::deleteKey));
        say (track()->getClips().size() == 2 && fades::getFade (*clipFrom (2.0), Side::in) == 0.0, "Supr con un asa elegida quita el fundido y no el clip");

        // Copiar y pegar los dos: el crossfade va con ellos
        area.handleKey (juce::KeyPress ('A', juce::ModifierKeys::commandModifier, 0));
        area.handleKey (juce::KeyPress ('D', juce::ModifierKeys::commandModifier, 0));
        layout ("2.00-6.00x6.00-10.00 10.00-14.00x14.00-18.00", "duplicar copia también el crossfade");

        // Alt+arrastrar (copiar) uno: el original se queda como estaba
        area.handleKey (juce::KeyPress (juce::KeyPress::escapeKey));
        gesture ({ xOf (16.5), bodyY }, { xOf (20.5), bodyY }, juce::ModifierKeys::altModifier);
        layout ("2.00-6.00x6.00-10.00 10.00-14.00x14.00-18.00 18.00-22.00", "copiar arrastrando no toca el original");
        say (! fades::validate (audio.getEdit()), "al final está todo en orden");
        savePicture (area, folder.getChildFile ("crossfade_copias.png"));
        audio.onTracksChanged = nullptr;
    }

    audio.onTracksChanged = oldCallback;
    fades::setEdgeFadesOn (engine, edgeFadesBefore);
}

}
