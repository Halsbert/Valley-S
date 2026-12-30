#pragma once

#include "OriginEditor.h"
#include "UI/ValleyLookAndFeel.h"

/** Lo que comparten las pruebas de la ventana de ORIGIN: tocar el instrumento, un ratón simulado y capturas. */
namespace valley::origin2::ui::testing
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

    inline void write (const juce::Image& image, const juce::File& file)
    {
        file.deleteFile();
        juce::FileOutputStream out (file);
        juce::PNGImageFormat().writeImageToStream (image, out);
    }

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

    inline void wait (int ms)          { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
}
