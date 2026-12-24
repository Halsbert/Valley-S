#include "KickView.h"
#include "AudioDrop.h"
#include "Engine/Kick/KickSamples.h"
#include "Engine/Kick/Kickopotamus.h"
#include "UI/Hippo.h"

namespace valley
{
namespace
{
    // Los colores de la placa y la pantalla de Bombo
    const juce::Colour board { 0xff1b1f22 }, bezel { 0xff0d0f10 }, lcd1 { 0xffc3ccb6 }, lcd2 { 0xffaab59d },
                       ink { 0xff1a211b }, silk { 0xffebe6d6 }, key1 { 0xfff2eee2 }, key2 { 0xffd6d0bf },
                       accent { 0xffff5a1f };

    // La suricata de Suricaja (su ICON.suricata, viewBox 84 × 60): trazos, ojo y nariz
    const char* meerkat[] = { "M35 13c0-5 4-8 9-8 5 0 9 3 15 8-4 2-9 4-13 4-5 0-11-1-11-4z", "M39 8c-1-2-3-2-4 0",
                              "M45 17c2 6 6 14 6 24 0 7-2 12-5 16M36 15c-3 8-6 18-6 27 0 7 2 11 4 15", "M46 25c3 1 6 3 7 6l-2 2",
                              "M34 57h13M32 50c-4 3-8 5-12 8" };

    const char* noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

    juce::String noteName (int midi)
    {
        // Como Bombo con el Do central en C4 (su ajuste por defecto)
        return juce::String (noteNames[((midi % 12) + 12) % 12]) + juce::String (midi / 12 - 1);
    }

    /** Botón con el aspecto de las teclas de Bombo. */
    struct Key  : public juce::Button
    {
        explicit Key (const juce::String& text)  : juce::Button (text) { setWantsKeyboardFocus (false); }

        bool lit = false;

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f, 1.0f);
            const bool on = lit || getToggleState();
            juce::ColourGradient grad (on ? juce::Colour (0xffffb18f) : key1, 0, r.getY(),
                                       on ? accent : key2, 0, r.getBottom(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (r.translated (0, down ? 1.0f : 0.0f), 4.0f);
            g.setColour (on ? juce::Colour (0xffa8380f) : juce::Colour (0xffb9b3a1));
            g.fillRect (r.getX() + 3, r.getBottom() - 1.0f, r.getWidth() - 6, 1.0f);

            if (over && ! down)
            {
                g.setColour (juce::Colours::white.withAlpha (0.18f));
                g.fillRoundedRectangle (r, 4.0f);
            }

            g.setColour (on ? juce::Colour (0xff1a0d06) : juce::Colour (0xff1d2124));
            g.setFont (juce::Font (Fonts::mono (10.5f)).withExtraKerningFactor (0.08f));
            g.drawFittedText (getButtonText(), getLocalBounds().reduced (6, 0).translated (0, down ? 1 : 0),
                              juce::Justification::centred, 1, 0.7f);
        }
    };

    //==============================================================================
    class KickView  : public juce::Component,
                      public AudioDropTarget,
                      public juce::FileDragAndDropTarget,
                      private juce::Timer
    {
    public:
        explicit KickView (kick::Kickopotamus& k)  : plugin (k), keep (&k), caja (k.isCaja())
        {
            for (int i = 0; i < 5; ++i)
            {
                idle[i] = juce::Drawable::parseSVGPath (caja ? meerkat[i] : hippo::idle[i]);
                hit[i] = caja ? idle[i] : juce::Drawable::parseSVGPath (hippo::hit[i]);
            }

            lines = juce::Drawable::parseSVGPath (hippo::lines);
            const juce::String what = caja ? txt ("la caja") : txt ("el bombo");

            prev.setTooltip (txt ("Preset anterior del estilo"));
            next.setTooltip (txt ("Preset siguiente del estilo"));
            name.setTooltip (caja ? txt ("Elegir un preset de Suricaja (por estilos)") : txt ("Elegir un preset de Bombo (por estilos)"));
            keys.setTooltip (txt ("TECLADO: la nota MIDI afina ") + what + txt (". Apagado, todas las notas tocan ") + what + txt (" tal cual"));
            open.setTooltip (caja ? txt ("Abrir Suricaja: la interfaz completa") : txt ("Abrir Kickopotamus: la interfaz completa de Bombo"));
            cut.setTooltip (txt ("CORTAR: cada nota corta la anterior con un fundido corto. Apagado, las colas se solapan (redobles)"));
            keys.setClickingTogglesState (false);
            cut.setClickingTogglesState (false);
            if (caja) open.setButtonText (txt ("ABRIR SURICAJA"));

            prev.onClick = [this] { step (-1); };
            next.onClick = [this] { step (1); };
            name.onClick = [this] { showPresetMenu(); };
            keys.onClick = [this]
            {
                if (auto* um = plugin.getUndoManager())
                    um->beginNewTransaction (txt ("TECLADO de ") + plugin.getName());

                plugin.setFollowNotes (! plugin.followsNotes());
            };
            cut.onClick = [this]
            {
                if (auto* um = plugin.getUndoManager())
                    um->beginNewTransaction (txt ("CORTAR de Suricaja"));

                plugin.setCutNotes (! plugin.cutsNotes());
            };
            open.onClick = [this] { plugin.showWindowExplicitly(); };

            for (auto* b : { &prev, &name, &next, &keys, &open })
                addAndMakeVisible (b);

            if (caja)
                addAndMakeVisible (cut);

            refresh();
            startTimerHz (30);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (6);
            auto row = r.removeFromBottom (26);
            r.removeFromBottom (6);
            lcdArea = r;

            prev.setBounds (row.removeFromLeft (26));
            row.removeFromLeft (4);
            open.setBounds (row.removeFromRight (104));
            row.removeFromRight (6);
            keys.setBounds (row.removeFromRight (82));
            row.removeFromRight (6);

            if (caja)
            {
                cut.setBounds (row.removeFromRight (78));
                row.removeFromRight (6);
            }

            next.setBounds (row.removeFromRight (26));
            row.removeFromRight (4);
            name.setBounds (row);
            overviewDirty = true;
        }

        void paint (juce::Graphics& g) override
        {
            g.setColour (board);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);

            auto wrap = lcdArea.toFloat();
            g.setColour (bezel);
            g.fillRoundedRectangle (wrap, 7.0f);

            auto screen = wrap.reduced (5.0f);
            g.setGradientFill (juce::ColourGradient (lcd1, screen.getX(), screen.getY(), lcd2,
                                                     screen.getX() + screen.getWidth() * 0.18f, screen.getBottom(), false));
            g.fillRoundedRectangle (screen, 3.0f);

            // Rayas finas, como el LCD de Bombo
            g.setColour (juce::Colours::black.withAlpha (0.035f));

            for (float y = screen.getY() + 1.0f; y < screen.getBottom(); y += 3.0f)
                g.fillRect (screen.getX(), y, screen.getWidth(), 1.0f);

            const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
            const bool kicking = hitTime > 0 && now - hitTime < 0.16;

            if (caja)
            {
                // La suricata se asoma de su madriguera con cada golpe, más cuanto más fuerte (como en la página)
                const double x = now - hitTime;
                const float pop = hitTime > 0 && x >= 0 && x < 0.5 ? hitVel * (float) (x < 0.03 ? x / 0.03 : std::pow (1.0 - (x - 0.03) / 0.47, 2.0)) : 0.0f;
                auto box = screen.removeFromLeft (juce::jmin (128.0f, screen.getHeight() * 1.15f)).reduced (6.0f, 8.0f);
                const float sc = juce::jmin (box.getWidth() / 84.0f, box.getHeight() / 62.0f);
                const float ox = box.getX() + (box.getWidth() - 84.0f * sc) * 0.5f;
                const float burrow = box.getY() + 60.0f * sc;
                const float oy = box.getY() + 30.0f * sc * (1.0f - pop);

                juce::Graphics::ScopedSaveState save (g);
                g.reduceClipRegion (box.withBottom (burrow).toNearestInt());

                for (int pass = 0; pass < 2; ++pass)
                {
                    const auto t = juce::AffineTransform::scale (sc).translated (ox + (pass == 0 ? 1.6f : 0.0f), oy + (pass == 0 ? 2.0f : 0.0f));
                    const juce::PathStrokeType stroke (4.4f * sc * 0.42f + 1.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
                    g.setColour (ink.withAlpha (pass == 0 ? 0.15f : 0.92f));

                    for (int i = 0; i < 5; ++i)
                    {
                        auto p = idle[i];
                        p.applyTransform (t);
                        g.strokePath (p, stroke);
                    }

                    g.fillEllipse (juce::Rectangle<float> (4.4f * sc, 3.6f * sc).withCentre (juce::Point<float> (47.5f, 9.5f).transformedBy (t)));
                    g.fillEllipse (juce::Rectangle<float> (3.4f * sc, 3.4f * sc).withCentre (juce::Point<float> (59.0f, 13.0f).transformedBy (t)));
                }
            }
            else
            {
            // El hipopótamo (la tinta proyecta una sombra tenue, como en Bombo)
            auto hippoBox = screen.removeFromLeft (juce::jmin (128.0f, screen.getHeight() * 1.15f)).reduced (6.0f, 8.0f);
            const float s = juce::jmin (hippoBox.getWidth() / 84.0f, hippoBox.getHeight() / 62.0f);
            const float ox = hippoBox.getX() + (hippoBox.getWidth() - 84.0f * s) * 0.5f;
            const float oy = hippoBox.getY() + (hippoBox.getHeight() - 60.0f * s) * 0.5f + (kicking ? 0.0f : 2.0f * s);

            for (int pass = 0; pass < 2; ++pass)
            {
                const auto t = juce::AffineTransform::scale (s).translated (ox + (pass == 0 ? 1.6f : 0.0f), oy + (pass == 0 ? 2.0f : 0.0f));
                const juce::PathStrokeType stroke (4.4f * s * 0.42f + 1.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
                g.setColour (ink.withAlpha (pass == 0 ? 0.15f : 0.92f));

                for (int i = 0; i < 5; ++i)
                {
                    auto p = kicking ? hit[i] : idle[i];
                    p.applyTransform (t);
                    g.strokePath (p, stroke);
                }

                g.fillEllipse (juce::Rectangle<float> (4.0f * s, 4.0f * s).withCentre (juce::Point<float> (61.0f, 30.0f).transformedBy (t)));

                if (kicking)
                {
                    auto l = lines;
                    l.applyTransform (t);
                    g.strokePath (l, stroke);
                }
            }
            }

            // Cabecera: estilo y nombre; debajo, nota, tempo y largo
            auto info = screen.reduced (8.0f, 5.0f);
            g.setColour (ink.withAlpha (0.92f));
            g.setFont (juce::Font (Fonts::mono (12.5f)));
            g.drawText (header, info.removeFromTop (16.0f), juce::Justification::centredLeft, true);
            g.setColour (ink.withAlpha (0.62f));
            g.setFont (juce::Font (Fonts::mono (9.5f)));
            g.drawText (subline, info.removeFromTop (13.0f), juce::Justification::centredLeft, true);

            if (plugin.isCalculating())
                g.drawText (txt ("CALCULANDO…"), info.withHeight (13.0f).translated (0, -13.0f), juce::Justification::centredRight, true);

            // El bombo que suena (pico de cada trozo) y el cursor mientras suena
            info.removeFromTop (5.0f);
            waveArea = info;

            if (overviewDirty || (int) overview.size() != (int) info.getWidth())
            {
                overview = plugin.getOverview ((int) info.getWidth());
                overviewDirty = false;
            }

            const float mid = info.getCentreY(), half = info.getHeight() * 0.5f;
            float top = 0.0f;

            for (auto v : overview)
                top = std::max (top, v);

            g.setColour (ink.withAlpha (0.25f));
            g.fillRect (info.getX(), mid, info.getWidth(), 1.0f);
            g.setColour (ink.withAlpha (0.82f));

            for (size_t i = 0; i < overview.size(); ++i)
            {
                const float h = top > 0 ? overview[i] / top * half : 0.0f;
                g.fillRect (info.getX() + (float) i, mid - h, 1.0f, juce::jmax (1.0f, 2.0f * h));
            }

            if (hitTime > 0 && hitSeconds > 0 && now - hitTime < hitSeconds)
            {
                const float x = info.getX() + (float) ((now - hitTime) / hitSeconds) * info.getWidth();
                g.setColour (ink.withAlpha (0.85f));
                g.fillRect (x, info.getY(), 1.2f, info.getHeight());
            }
        }

        void mouseDoubleClick (const juce::MouseEvent&) override   { plugin.showWindowExplicitly(); }

        // Un clip del arreglo o un archivo de Windows encima: al soltarlo, una capa MUESTRA más
        double getMaxSeconds() const override                       { return kick::SampleStore::maxSeconds; }
        void audioOver (juce::Point<int>, bool on) override         { if (std::exchange (dropping, on) != on) repaint(); }
        bool audioDropped (const AudioPiece& piece, juce::Point<int>, juce::String& error) override  { return plugin.addSampleLayer (piece, error); }

        bool isInterestedInFileDrag (const juce::StringArray& files) override    { return audiodrop::hasAudioFiles (files); }
        void fileDragEnter (const juce::StringArray&, int, int) override         { audioOver ({}, true); }
        void fileDragExit (const juce::StringArray&) override                    { audioOver ({}, false); }
        void filesDropped (const juce::StringArray& files, int, int) override
        {
            audioOver ({}, false);
            audiodrop::dropFiles (*this, files, [] (int) { return juce::Point<int>(); });
        }

        void paintOverChildren (juce::Graphics& g) override
        {
            if (! dropping)
                return;

            const auto r = lcdArea.toFloat().reduced (2.0f);
            g.setColour (juce::Colours::black.withAlpha (0.65f));
            g.fillRoundedRectangle (r, 5.0f);
            g.setColour (juce::Colours::white);
            g.drawRoundedRectangle (r, 5.0f, 2.0f);
            g.setFont (juce::Font (Fonts::ui (13.0f, true)));
            g.drawText (txt ("Soltar: una capa más con este audio"), r, juce::Justification::centred, false);
        }

    private:
        kick::Kickopotamus& plugin;
        te::Plugin::Ptr keep;
        const bool caja;
        juce::Path idle[5], hit[5], lines;
        Key prev { txt ("◄") }, next { txt ("►") }, name { {} }, keys { "TECLADO" }, cut { "CORTAR" }, open { "ABRIR BOMBO" };
        float hitVel = 1.0f;
        juce::Rectangle<int> lcdArea;
        juce::Rectangle<float> waveArea;
        juce::String header, subline;
        std::vector<float> overview;
        bool overviewDirty = true, wasCalculating = false, dropping = false;
        uint32_t revision = 0, hitCount = 0;
        double hitTime = 0, hitSeconds = 0;

        void refresh()
        {
            const auto& lib = plugin.presets();
            const int preset = plugin.getPresetIndex();
            header = lib.styleName (plugin.getStyleId()) + txt (" · ") + plugin.getKickName() + (preset < 0 ? " *" : "");
            const double len = plugin.getLengthBeats();
            subline = "NOTA " + noteName (plugin.getKey())
                    + fmt (" · %.0f BPM · ", plugin.getBpm())
                    + (len == 0 ? txt ("COLA") : len == 2 ? txt ("2 TIEMPOS") : txt ("1 TIEMPO"))
                    + (plugin.followsNotes() ? txt (" · TECLADO") : juce::String())
                    + (plugin.cutsNotes() ? txt (" · CORTAR") : juce::String());
            name.setButtonText (plugin.getKickName() + txt ("  ▾"));
            keys.setToggleState (plugin.followsNotes(), juce::dontSendNotification);
            cut.setToggleState (plugin.cutsNotes(), juce::dontSendNotification);
            overviewDirty = true;
            repaint();
        }

        void timerCallback() override
        {
            bool needsRepaint = false;

            if (const auto rev = plugin.getRevision(); rev != revision)
            {
                revision = rev;
                refresh();
            }

            // Al terminar de calcular cambia la forma de onda
            const bool calculating = plugin.isCalculating();

            if (calculating != wasCalculating)
            {
                wasCalculating = calculating;
                overviewDirty = true;
                needsRepaint = true;
            }

            const auto h = plugin.getLastHit();

            if (h.count != hitCount)
            {
                hitCount = h.count;
                hitTime = juce::Time::getMillisecondCounterHiRes() * 0.001;
                hitSeconds = h.seconds;
                hitVel = juce::jlimit (0.15f, 1.0f, h.velocity);
            }

            const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;

            if (hitTime > 0 && now - hitTime < juce::jmax (caja ? 0.55 : 0.2, hitSeconds + 0.05))
                needsRepaint = true;

            if (needsRepaint)
                repaint();
        }

        void step (int delta)
        {
            const auto& lib = plugin.presets();
            const auto style = plugin.getStyleId();
            std::vector<int> list;

            for (size_t i = 0; i < lib.presets.size(); ++i)
                if (lib.presets[i].style == style)
                    list.push_back ((int) i);

            if (list.empty())
                for (size_t i = 0; i < lib.presets.size(); ++i)
                    list.push_back ((int) i);

            if (list.empty())
                return;

            const auto it = std::find (list.begin(), list.end(), plugin.getPresetIndex());
            int k = it == list.end() ? (delta > 0 ? 0 : (int) list.size() - 1)
                                     : (int) ((it - list.begin()) + delta + (int) list.size()) % (int) list.size();
            choose (list[(size_t) k]);
        }

        void choose (int index)
        {
            if (auto* um = plugin.getUndoManager())
                um->beginNewTransaction (txt ("Preset de ") + plugin.getName());

            plugin.loadPreset (index);
        }

        void showPresetMenu()
        {
            const auto& lib = plugin.presets();
            const int current = plugin.getPresetIndex();
            juce::PopupMenu m;

            for (auto& st : lib.styles)
            {
                juce::PopupMenu sub;
                bool has = false;

                for (size_t i = 0; i < lib.presets.size(); ++i)
                    if (lib.presets[i].style == st.id)
                    {
                        sub.addItem ((int) i + 1, lib.presets[i].name, true, (int) i == current);
                        has = has || (int) i == current;
                    }

                m.addSubMenu (st.name, sub, true, nullptr, has);
            }

            m.addSeparator();
            m.addItem (-1, caja ? txt ("Más (aleatorio, capas, efectos, TOQUE...): abrir Suricaja") : txt ("Más (aleatorio, capas, efectos...): abrir Bombo"));

            juce::Component::SafePointer<KickView> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&name), [safe] (int r)
            {
                if (safe == nullptr || r == 0)
                    return;

                if (r < 0)
                    safe->plugin.showWindowExplicitly();
                else
                    safe->choose (r - 1);
            });
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KickView)
    };
}

std::unique_ptr<juce::Component> createKickView (AudioEngine&, kick::Kickopotamus& k)
{
    return std::make_unique<KickView> (k);
}
}
