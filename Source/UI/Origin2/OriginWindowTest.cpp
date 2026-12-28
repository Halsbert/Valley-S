#include "OriginEditor.h"
#include "OriginWindowTest.h"
#include "UI/ValleyLookAndFeel.h"

/** La ventana de ORIGIN 2 sin nadie delante: capturas con sonido y gestos hechos con un ratón simulado. */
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

    synth.finishLoading();
    Player player (synth);
    Canvas canvas (audio, synth, nullptr);
    canvas.setVisible (true);
    std::vector<juce::MidiMessage> notes;
    for (int n : { 48, 55, 60 }) notes.push_back (juce::MidiMessage::noteOn (1, n, 0.8f));
    player.run (30, notes);
    const auto frames = [&] (int n) { for (int i = 0; i < n; ++i) { player.run (3); canvas.tick(); } };

    for (auto& s : *options.getProperty ("scales", juce::Array<juce::var> { 1.0 }).getArray())
        for (int page = 0; page < 3; ++page)
        {
            const float scale = (float) (double) s;
            canvas.showPage (page);
            frames (4);
            auto image = canvas.createComponentSnapshot (canvas.getLocalBounds(), true, scale);       // el fondo se calcula aquí
            frames (2);
            const double t = juce::Time::getMillisecondCounterHiRes();
            image = canvas.createComponentSnapshot (canvas.getLocalBounds(), true, scale);
            const char* const names[] = { "synth", "matrix", "settings" };
            report (juce::String (names[page]) + "@" + juce::String (scale, 2), juce::Time::getMillisecondCounterHiRes() - t);
            write (image, folder.getChildFile ("origin2_" + juce::String (names[page]) + "_" + juce::String (juce::roundToInt (scale * 100)) + ".png"));
        }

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
}
