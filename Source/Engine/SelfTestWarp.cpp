// Autopruebas del modo Tones (Grain Size), del panel de warp y de dividir y unir clips.
#include "SelfTestArrange.h"
#include "Stretch/StretchCommon.h"
#include "../UI/AudioClipEditor.h"
#include "../UI/TrackArea.h"
#include "../UI/ValleyLookAndFeel.h"

namespace valley
{
namespace
{
    constexpr double testRate = 44100.0;

    struct TestSource final : stretch::Source
    {
        std::vector<float> data;
        int getNumChannels() const override          { return 1; }
        double getSampleRate() const override        { return testRate; }
        int64_t getLengthInSamples() const override  { return (int64_t) data.size(); }

        bool read (int64_t start, int n, float* const* dest) override
        {
            for (int i = 0; i < n; ++i)
                dest[0][i] = start + i >= 0 && start + i < (int64_t) data.size() ? data[(size_t) (start + i)] : 0.0f;

            return true;
        }
    };

    struct TestMap final : stretch::PositionMap
    {
        double start = 0.0, speed = 1.0;
        double sourcePosition (double o) const override   { return start + o * speed; }
    };

    std::vector<float> runTones (TestSource& src, double grain, double speed, double semitones, double seconds, double from = 0.0)
    {
        stretch::Context ctx;
        ctx.source = &src;
        ctx.outputSampleRate = testRate;
        ctx.params.mode = stretch::modeTones;
        ctx.params.tonesGrainMs = grain;
        auto engine = stretch::createEngine (stretch::modeTones);
        engine->prepare (ctx);
        std::vector<float> out ((size_t) (seconds * testRate), 0.0f);
        TestMap map;
        map.speed = speed;

        for (int done = 0; done < (int) out.size();)
        {
            const int n = juce::jmin (done % 3 == 0 ? 512 : 187, (int) out.size() - done);   // bloques desiguales
            float* chans[] = { out.data() + done };
            map.start = from * testRate + done * speed;
            engine->process (map, std::pow (2.0, semitones / 12.0), chans, 1, n);
            done += n;
        }

        return out;
    }

    /** Frecuencia por cruces por cero, y cuánto varía el nivel (dB) en ventanas de 20 ms. */
    std::pair<double, double> measureTone (const std::vector<float>& x)
    {
        const int from = (int) (0.2 * testRate), to = (int) x.size() - 1000, w = (int) (0.02 * testRate);
        double firstCross = -1.0, lastCross = -1.0, lo = 1.0e9, hi = 0.0;
        int crossings = 0;

        for (int i = from; i < to; ++i)
            if (x[(size_t) i] < 0.0f && x[(size_t) i + 1] >= 0.0f)
            {
                lastCross = i + x[(size_t) i] / (x[(size_t) i] - x[(size_t) i + 1]);

                if (firstCross < 0.0)  firstCross = lastCross;
                else                   ++crossings;
            }

        for (int i = from; i + w < to; i += w)
        {
            double e = 0.0;

            for (int j = 0; j < w; ++j)
                e += (double) x[(size_t) (i + j)] * x[(size_t) (i + j)];

            lo = juce::jmin (lo, std::sqrt (e / w));
            hi = juce::jmax (hi, std::sqrt (e / w));
        }

        return { crossings > 0 ? crossings * testRate / (lastCross - firstCross) : 0.0, 20.0 * std::log10 (hi / juce::jmax (1.0e-9, lo)) };
    }

    juce::File writeTestWav (const juce::File& f, const std::vector<float>& x)
    {
        f.deleteFile();
        juce::AudioBuffer<float> b (1, (int) x.size());
        b.copyFrom (0, 0, x.data(), (int) x.size());
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (f.createOutputStream());

        if (auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (testRate).withNumChannels (1).withBitsPerSample (24)))
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());

        return f;
    }

    void savePicture (juce::Component& c, const juce::File& f)
    {
        f.deleteFile();

        if (auto os = f.createOutputStream())
            juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds()), *os);
    }

    juce::StringArray visibleTexts (juce::Component& c)
    {
        juce::StringArray r;

        for (auto* child : c.getChildren())
            if (auto* l = dynamic_cast<juce::Label*> (child); l != nullptr && l->isVisible() && ! l->getBounds().isEmpty())
                r.add (l->getText());

        return r;
    }

    juce::MouseEvent mouseEvent (juce::Component& c, juce::Point<float> p, juce::Point<float> down, int mods, bool moved)
    {
        const auto now = juce::Time::getCurrentTime();
        return { juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys (mods), juce::MouseInputSource::defaultPressure,
                 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, down, now, 1, moved };
    }
}

//==============================================================================
void runWarpTests (AudioEngine& audio, const juce::File& folder, const SelfTestCheck& check)
{
    std::cout << "  ..    Warp: Tones y sus mandos" << std::endl;
    auto say = [&] (bool ok, const juce::String& what, const juce::String& detail = {}) { check (ok, "warp: " + what + "  " + detail); };

    // Una «voz»: nota con armónicos y vibrato
    TestSource voice, tone;

    for (int i = 0; i < (int) (6.0 * testRate); ++i)
    {
        const double t = i / testRate, ph = juce::MathConstants<double>::twoPi * (180.0 * t + 0.35 * std::sin (juce::MathConstants<double>::twoPi * 5.0 * t));
        voice.data.push_back ((float) (0.3 * std::sin (ph) + 0.15 * std::sin (2.0 * ph + 0.4) + 0.08 * std::sin (3.0 * ph + 1.1)));
        tone.data.push_back ((float) (0.4 * std::sin (juce::MathConstants<double>::twoPi * 110.0 * t)));
    }

    for (double grain : { 12.0, 30.0, 100.0 })
    {
        auto same = runTones (voice, grain, 1.0, 0.0, 2.0);
        float diff = 0.0f;

        for (size_t i = 0; i < same.size(); ++i)
            diff = juce::jmax (diff, std::abs (same[i] - voice.data[i]));

        say (diff < 1.0e-4f, "Tones, Grain Size " + juce::String (grain, 0) + ": sin estirar suena igual que el original", "diferencia " + juce::String (diff, 6));

        for (auto [speed, semis] : { std::pair<double, double> { 0.6, 0.0 }, { 1.5, 0.0 }, { 1.0, 7.0 }, { 0.75, -12.0 }, { 1.0, 48.0 } })
        {
            const auto [freq, wobble] = measureTone (runTones (tone, grain, speed, semis, 2.5, 1.0));
            const double expected = 110.0 * std::pow (2.0, semis / 12.0);
            // Aquí se mide el nivel; el tono medio puede correrse un poco porque se conservan ciclos enteros
            const double centsOff = 1200.0 * std::log2 (juce::jmax (1.0, freq) / expected);
            say (std::abs (centsOff) < 15.0 && wobble < 3.0,
                 "Tones, Grain Size " + juce::String (grain, 0) + ", velocidad " + juce::String (speed, 2) + ", " + juce::String (semis, 0) + " st",
                 juce::String (centsOff, 1) + " cents, nivel " + juce::String (wobble, 2) + " dB");
        }
    }

    {
        const auto a = runTones (voice, 12.0, 0.7, 0.0, 2.0), b = runTones (voice, 100.0, 0.7, 0.0, 2.0), c = runTones (voice, 12.0, 0.7, 0.0, 2.0);
        double diff = 0.0;

        for (size_t i = 0; i < a.size(); ++i)
            diff += std::abs (a[i] - b[i]);

        say (diff / (double) a.size() > 1.0e-3, "Tones: Grain Size cambia el sonido");
        say (a == c, "Tones: siempre da el mismo resultado");
    }

    // Los ajustes van y vuelven del proyecto
    {
        stretch::Params p;
        p.mode = stretch::modeTones;
        p.tonesGrainMs = 47.0;
        say (stretch::Params::fromString (p.toString()) == p, "Tones: sus ajustes se guardan");
    }

    // Un clip de verdad: el panel de cada modo, como en Live
    audio.newProject();
    auto* track = audio.addAudioTrack();
    auto* clip = track != nullptr ? audio.importAudio (writeTestWav (folder.getChildFile ("warp_voz.wav"), voice.data), *track, te::BeatPosition()) : nullptr;
    say (clip != nullptr, "clip de prueba");

    if (clip == nullptr)
        return;

    ClipHelpers::setClipBpm (*clip, 120.0);
    clip->setAutoTempo (true);

    // Proyecto de antes: Tones con el algoritmo de Tracktion
    clip->state.setProperty ("valleyWarpMode", (int) ClipHelpers::WarpMode::tones, nullptr);
    clip->setTimeStretchMode (te::TimeStretcher::soundtouchBetter);
    ClipHelpers::prepareAudioClip (*clip);
    say ((int) clip->getTimeStretchMode() == stretch::modeTones, "un proyecto antiguo con Tones pasa al nuevo");

    {
        ValleyLookAndFeel look;   // el tema de la app, para que las capturas salgan como se ven
        AudioClipEditor editor (audio);
        editor.setLookAndFeel (&look);
        editor.setSize (900, 460);
        editor.setClip (clip);
        using M = ClipHelpers::WarpMode;
        const std::pair<M, juce::StringArray> modes[] = { { M::beats, { "Preserve", "Transient Loop Mode", "Transient Envelope" } }, { M::tones, { "Grain Size" } },
                                                          { M::texture, { "Grain Size", "Flux" } }, { M::repitch, {} }, { M::complex, {} },
                                                          { M::complexPro, { "Formants", "Envelope" } } };
        const juce::StringArray all { "Preserve", "Transient Loop Mode", "Transient Envelope", "Grain Size", "Flux", "Formants", "Envelope" };

        for (auto& [mode, expected] : modes)
        {
            ClipHelpers::setWarpMode (*clip, mode);
            editor.setClip (clip);
            juce::StringArray found;

            for (auto& t : visibleTexts (editor))
                if (all.contains (t))
                    found.add (t);

            const auto name = ClipHelpers::getWarpModeName (mode);
            say (found.size() == expected.size() && [&] { for (auto& e : expected) if (! found.contains (e)) return false; return true; }(),
                 "panel de " + name + ": los mandos de Live", found.joinIntoString (", "));
            say (! visibleTexts (editor).joinIntoString (" ").contains ("Fundido"), "panel de " + name + ": sin mandos de fundido");
            savePicture (editor, folder.getChildFile ("panel_" + name.replaceCharacter (' ', '_') + ".png"));
        }

        editor.setLookAndFeel (nullptr);
    }

    audio.newProject();
}

//==============================================================================
void runCutTests (AudioEngine& audio, const juce::File& folder, const SelfTestCheck& check)
{
    std::cout << "  ..    Dividir y unir clips" << std::endl;
    auto say = [&] (bool ok, const char* what, const juce::String& detail = {}) { check (ok, "dividir y unir: " + txt (what) + "  " + detail); };

    std::vector<float> sweep;

    for (int i = 0; i < (int) (4.0 * testRate); ++i)
    {
        const double s = i / testRate;
        sweep.push_back ((float) (0.4 * std::sin (juce::MathConstants<double>::twoPi * (150.0 * s + 40.0 * s * s))));
    }

    const auto file = writeTestWav (folder.getChildFile ("cortar_barrido.wav"), sweep);
    audio.newProject();
    audio.setBpm (120.0);
    auto old = audio.getTracks();
    auto* a = audio.addAudioTrack();
    auto* b = audio.addAudioTrack();
    auto* m = audio.addInstrumentTrack();

    for (auto* t : old)
        audio.deleteTrack (t);

    if (a == nullptr || b == nullptr || m == nullptr)
        return say (false, "pistas");

    auto toTime = [&] (double beat) { return audio.getEdit().tempoSequence.toTime (te::BeatPosition::fromBeats (beat)); };

    for (auto* t : { a, b })
        t->insertWaveClip ("voz", file, { { toTime (2.0), toTime (10.0) }, {} }, false);

    if (auto mc = m->insertMIDIClip ("notas", { toTime (2.0), toTime (10.0) }, nullptr))
        for (int i = 0; i < 8; ++i)
            mc->getSequence().addNote (60 + i, te::BeatPosition::fromBeats (i), te::BeatDuration::fromBeats (1.0), 100, 0, nullptr);

    auto layout = [] (te::AudioTrack& t)
    {
        juce::Array<te::Clip*> clips;
        clips.addArray (t.getClips());
        std::sort (clips.begin(), clips.end(), [] (te::Clip* x, te::Clip* y) { return x->getStartBeat() < y->getStartBeat(); });
        juce::StringArray s;

        for (auto* c : clips)
            s.add (juce::String (fades::getLogicalRange (*c).getStart().inBeats(), 2) + "-" + juce::String (fades::getLogicalRange (*c).getEnd().inBeats(), 2));

        return s.joinIntoString (" ");
    };

    auto expect = [&] (te::AudioTrack* t, const juce::String& want, const char* what)
    {
        const auto now = layout (*t);
        say (now == want, what, now + (now == want ? juce::String() : "  esperado " + want));
    };

    auto oldCallback = audio.onTracksChanged;
    {
        TrackArea area (audio);
        area.setSize (900, 520);
        area.setVisible (true);
        audio.onTracksChanged = [&] { area.rebuild(); };
        area.rebuild();
        const int left = juce::ModifierKeys::leftButtonModifier, shift = juce::ModifierKeys::shiftModifier;

        // Filas: se busca la altura de cada pista con el propio componente
        auto rowY = [&] (te::AudioTrack* t) { return area.getRowCentre (*t); };

        auto click = [&] (te::AudioTrack* t, double beat)
        {
            const juce::Point<float> p { area.getXForBeat (beat), rowY (t) };
            area.mouseDown (mouseEvent (area, p, p, left, false));
            area.mouseUp (mouseEvent (area, p, p, 0, false));
        };

        auto drag = [&] (te::AudioTrack* t1, double b1, te::AudioTrack* t2, double b2, int mods, const char* picture = nullptr)
        {
            const juce::Point<float> p { area.getXForBeat (b1), rowY (t1) }, q { area.getXForBeat (b2), rowY (t2) };
            area.mouseDown (mouseEvent (area, p, p, left | mods, false));
            area.mouseDrag (mouseEvent (area, p + (q - p) * 0.5f, p, left | mods, true));
            area.mouseDrag (mouseEvent (area, q, p, left | mods, true));

            if (picture != nullptr)
                savePicture (area, folder.getChildFile (picture));

            area.mouseUp (mouseEvent (area, q, p, mods, true));
        };

        auto key = [&] (int c) { return area.handleKey (juce::KeyPress (c, juce::ModifierKeys::commandModifier, 0)); };
        auto undo = [&] { audio.getEdit().getUndoManager().undo(); area.rebuild(); };
        auto escape = [&] { area.handleKey (juce::KeyPress (juce::KeyPress::escapeKey)); };

        // Ctrl+E en el punto donde se hizo clic
        click (a, 5.0);
        key ('E');
        expect (a, "2.00-5.00 5.00-10.00", "Ctrl+E divide donde se ha hecho clic");
        expect (b, "2.00-10.00", "solo en esa pista");
        undo();
        expect (a, "2.00-10.00", "deshacer, de un paso");

        // Tramo: arrastrando con Mayús sobre los clips, en dos pistas
        escape();
        drag (a, 4.0, b, 7.0, shift, "dividir_tramo.png");
        expect (a, "2.00-10.00", "marcar un tramo no mueve los clips");
        key ('E');
        expect (a, "2.00-4.00 4.00-7.00 7.00-10.00", "Ctrl+E divide en los dos bordes del tramo");
        expect (b, "2.00-4.00 4.00-7.00 7.00-10.00", "en todas las pistas marcadas");
        expect (m, "2.00-10.00", "y no en las demás");
        undo();

        // Unir lo que se ha dividido: suena igual
        key ('E');
        escape();
        key ('A');
        say (area.canJoin(), "con clips elegidos se puede unir");
        key ('J');
        expect (a, "2.00-10.00", "Ctrl+J une los clips de una pista en uno");
        expect (b, "2.00-10.00", "y los de cada pista por separado");
        expect (m, "2.00-10.00", "y el clip MIDI se queda igual");

        if (auto* c = dynamic_cast<te::AudioClipBase*> (a->getClips().getFirst()))
        {
            say (c->getName() == "voz", "el clip unido conserva el nombre", c->getName());
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (c->getAudioFile().getFile()));
            float worst = r != nullptr ? 0.0f : 99.0f;

            if (r != nullptr)
            {
                juce::AudioBuffer<float> x ((int) r->numChannels, (int) r->lengthInSamples);
                r->read (&x, 0, x.getNumSamples(), 0, true, true);

                // El original es una fórmula: se compara en la frecuencia de la tarjeta, sea cual sea
                const int n = juce::jmin (x.getNumSamples(), (int) (4.0 * r->sampleRate));

                for (int i = 1000; i < n - 1000; ++i)
                {
                    const double s = i / r->sampleRate;
                    const float d = std::abs (x.getSample (0, i) - (float) (0.4 * std::sin (juce::MathConstants<double>::twoPi * (150.0 * s + 40.0 * s * s))));
                    worst = juce::jmax (worst, d);
                }

                // Si la tarjeta no va a la frecuencia del archivo, cada trozo empieza su conversión por su cuenta
                // y puede quedar a menos de media muestra: con este barrido (hasta 470 Hz), 0,0124
                say (n > 100000 && worst < 0.0124f, "dividir y volver a unir suena como el original (a menos de media muestra)", "diferencia " + juce::String (worst, 5));
            }
            else
            {
                say (r != nullptr, "el archivo unido se puede leer");
            }
        }

        undo();
        expect (a, "2.00-4.00 4.00-7.00 7.00-10.00", "deshacer la unión, de un paso");
        undo();
        expect (a, "2.00-10.00", "y después la división");

        // Un tramo con hueco: el resultado lo ocupa entero
        escape();
        drag (a, 12.0, a, 8.0, shift);
        savePicture (area, folder.getChildFile ("unir_tramo.png"));
        key ('J');
        expect (a, "2.00-8.00 8.00-12.00", "unir un tramo recorta los bordes e incluye el silencio");
        undo();
        expect (a, "2.00-10.00", "deshacer, de un paso (dividir y unir a la vez)");

        // MIDI
        escape();
        click (m, 6.0);
        key ('E');
        expect (m, "2.00-6.00 6.00-10.00", "Ctrl+E divide un clip MIDI");
        escape();
        drag (m, 1.0, m, 11.0, 0);
        key ('J');
        expect (m, "1.00-11.00", "Ctrl+J une un tramo MIDI con sus huecos");

        if (auto* mc = dynamic_cast<te::MidiClip*> (m->getClips().getFirst()))
        {
            bool right = mc->getSequence().getNumNotes() == 8;

            for (auto* n : mc->getSequence().getNotes())
                right = right && std::abs (n->getStartBeat().inBeats() - (n->getNoteNumber() - 60 + 1.0)) < 1.0e-3;

            say (right, "con las ocho notas en su sitio", juce::String (mc->getSequence().getNumNotes()));
        }

        // Clips que siguen el tempo: el resultado también
        if (auto* c = dynamic_cast<te::WaveAudioClip*> (b->getClips().getFirst()))
        {
            ClipHelpers::setClipBpm (*c, 120.0);
            c->setAutoTempo (true);
            ClipHelpers::setWarpMode (*c, ClipHelpers::WarpMode::tones);
            escape();
            click (b, 6.0);
            key ('E');
            escape();
            drag (b, 1.5, b, 10.5, 0);
            key ('J');
            auto* j = dynamic_cast<te::AudioClipBase*> (b->getClips().getFirst());
            say (b->getClips().size() == 1 && j != nullptr && j->getAutoTempo() && ClipHelpers::getWarpMode (*j) == ClipHelpers::WarpMode::tones,
                 "unir clips con warp deja un clip con warp y su mismo modo");
            const auto before = layout (*b);
            audio.setBpm (90.0);
            say (layout (*b) == before, "que sigue el tempo al cambiarlo", before + " / " + layout (*b));
            audio.setBpm (120.0);
        }

        audio.onTracksChanged = nullptr;
    }

    audio.onTracksChanged = oldCallback;
    audio.newProject();
}
}
