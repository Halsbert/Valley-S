#include "PercuView.h"
#include "AudioDrop.h"
#include "Engine/Kick/KickSamples.h"
#include "Engine/Percu/Percuspin.h"
#include "UI/Placa.h"

namespace valley
{
namespace
{
    using namespace placa;
    using percu::Percuspin;

    constexpr int numPads = percu::numPads;

    /** El color de cada familia, el de la página (FAMCOL). */
    juce::String familyLabel (const std::string& f)
    {
        if (f == "CERRADO") return "CLOSED";
        if (f == "ABIERTO") return "OPEN";
        if (f == "PANDERETA") return "TAMBOURINE";
        if (f == "PARCHES") return "DRUMS";
        if (f == "CAMPANA") return "BELL";
        if (f == "MADERA") return "WOOD";
        return juce::String::fromUTF8 (f.data(), (int) f.size());
    }

    juce::Colour familyColour (const std::string& f)
    {
        if (f == "CERRADO" || f == "ABIERTO" || f == "RIDE" || f == "CRASH")  return juce::Colour (0xfff5d547);
        if (f == "SHAKER" || f == "PANDERETA")                               return juce::Colour (0xff5aa9ff);
        if (f == "PARCHES")   return juce::Colour (0xffff5d4d);
        if (f == "CAMPANA")   return juce::Colour (0xff7be0c3);
        if (f == "MADERA")    return juce::Colour (0xffc8915a);
        if (f == "PERC")      return juce::Colour (0xffffa23a);
        return juce::Colour (0xffe9e4d4);
    }

    /** El puercoespín de la página (PUA), en un marco de 84 × 60. pop (0..1) eriza las púas. */
    juce::Path hedgehog (float pop)
    {
        juce::Path p;
        p.addEllipse (37.0f - 23.0f, 41.0f - 12.0f, 46.0f, 24.0f);
        p.addEllipse (63.0f - 9.0f, 44.0f - 7.0f, 18.0f, 14.0f);
        constexpr int count = 15;

        for (int k = 0; k < count; ++k)
        {
            const float ph = 0.3f + (juce::MathConstants<float>::pi - 0.45f) * (float) k / (count - 1);
            const float ux = std::cos (ph), uy = std::sin (ph), x = 37.0f + 23.0f * 0.86f * ux, y = 41.0f - 12.0f * 0.86f * uy;
            float nx = ux / 23.0f, ny = -uy / 12.0f;
            const float nl = std::hypot (nx, ny);
            // En reposo van tumbadas hacia atrás; con el golpe se levantan y se alargan
            float dx = nx / nl - (1.05f - 0.75f * pop), dy = ny / nl;
            const float dl = std::hypot (dx, dy), length = 8.0f + (float) (k % 2) * 2.0f + 12.0f * pop * (0.7f + 0.3f * std::sin ((float) k * 1.7f));
            p.startNewSubPath (x, y);
            p.lineTo (x + dx / dl * length, y + dy / dl * length);
        }

        for (auto [x0, y0, x1, y1] : { std::array<float, 4> { 24, 52, 23, 57 }, { 32, 53, 32, 57 }, { 44, 53, 45, 57 }, { 54, 50, 56, 56 } })
        {
            p.startNewSubPath (x0, y0);
            p.lineTo (x1, y1);
        }

        return p;
    }

    //==============================================================================
    class PercuView  : public juce::Component,
                       public AudioDropTarget,
                       public juce::FileDragAndDropTarget,
                       public juce::SettableTooltipClient,
                       private juce::Timer
    {
    public:
        explicit PercuView (Percuspin& p)  : plugin (p), keep (&p)
        {
            prev.setTooltip (txt ("Previous Kit"));
            next.setTooltip (txt ("Next Kit"));
            name.setTooltip (txt ("Choose a Percuspín kit by style"));
            open.setTooltip (txt ("Open Percuspín editor"));
            prev.onClick = [this] { step (-1); };
            next.onClick = [this] { step (1); };
            name.onClick = [this] { showKitMenu(); };
            open.onClick = [this] { plugin.showWindowExplicitly(); };

            for (auto* b : { &prev, &name, &next, &open })
                addAndMakeVisible (b);

            for (int i = 0; i < numPads; ++i)
                hitCount[(size_t) i] = plugin.getLastHit (i).count;

            refresh();
            startTimerHz (30);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (6);
            auto row = r.removeFromBottom (26);
            r.removeFromBottom (6);
            auto cells = r.removeFromBottom (juce::jmin (56, r.getHeight() / 2));
            r.removeFromBottom (6);
            lcdArea = r;

            for (int i = 0; i < numPads; ++i)
            {
                const int x0 = cells.getX() + (cells.getWidth() + 5) * i / numPads, x1 = cells.getX() + (cells.getWidth() + 5) * (i + 1) / numPads - 5;
                padAreas[(size_t) i] = { x0, cells.getY(), x1 - x0, cells.getHeight() };
            }

            prev.setBounds (row.removeFromLeft (26));
            row.removeFromLeft (4);
            open.setBounds (row.removeFromRight (130));
            row.removeFromRight (6);
            next.setBounds (row.removeFromRight (26));
            row.removeFromRight (4);
            name.setBounds (row);
            overviewDirty = true;
        }

        void paint (juce::Graphics& g) override
        {
            g.setColour (board);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
            const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
            paintScreen (g, now);

            for (int i = 0; i < numPads; ++i)
                paintPad (g, i, now);
        }

        juce::String getTooltip() override
        {
            const int i = padAt (getMouseXYRelative());
            return i < 0 ? juce::String() : txt ("Pad ") + juce::String (i + 1) + ": " + padName (i) + txt (". Click to select and play. Drop a clip or file to add a layer.");
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (const int i = padAt (e.getPosition()); i >= 0)
            {
                plugin.selectPad (i);
                plugin.auditionHit (i);
            }
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (padAt (e.getPosition()) < 0)
                plugin.showWindowExplicitly();
        }

        // Un clip del arreglo o un archivo de Windows: una capa MUESTRA en el pad donde cae (fuera de los pads, en el elegido)
        double getMaxSeconds() const override    { return kick::SampleStore::maxSeconds; }

        void audioOver (juce::Point<int> p, bool on) override
        {
            if (const int now = on ? dropPadAt (p) : -1; std::exchange (dropPad, now) != now)
                repaint();
        }

        bool audioDropped (const AudioPiece& piece, juce::Point<int> p, juce::String& error) override   { return plugin.addSampleLayer (dropPadAt (p), piece, error); }

        bool isInterestedInFileDrag (const juce::StringArray& files) override    { return audiodrop::hasAudioFiles (files); }
        void fileDragEnter (const juce::StringArray&, int x, int y) override     { audioOver ({ x, y }, true); }
        void fileDragMove (const juce::StringArray&, int x, int y) override      { audioOver ({ x, y }, true); }
        void fileDragExit (const juce::StringArray&) override                    { audioOver ({}, false); }

        void filesDropped (const juce::StringArray& files, int x, int y) override
        {
            // Varios archivos: uno por pad, desde el de debajo del ratón
            const int from = dropPadAt ({ x, y });
            audioOver ({}, false);
            audiodrop::dropFiles (*this, files, [this, from] (int n) { return padAreas[(size_t) ((from + n) % numPads)].getCentre(); });
        }

        /** Dónde está un pad (también para las pruebas). */
        juce::Rectangle<int> getPadArea (int i) const    { return padAreas[(size_t) i]; }

    private:
        Percuspin& plugin;
        te::Plugin::Ptr keep;
        percu::Kit kit;
        Key prev { txt ("◄") }, next { txt ("►") }, name { {} }, open { txt ("OPEN PERCUSPÍN") };
        juce::Rectangle<int> lcdArea;
        std::array<juce::Rectangle<int>, numPads> padAreas;
        juce::String header, subline;
        std::vector<float> overview;
        bool overviewDirty = true, wasCalculating = false;
        int dropPad = -1, selected = 0;
        uint32_t revision = 0;
        std::array<uint32_t, numPads> hitCount {};
        std::array<double, numPads> hitTime {}, hitSeconds {};
        std::array<float, numPads> hitVel {};
        double lastHit = 0;

        static juce::String utf8 (const std::string& s)       { return juce::String::fromUTF8 (s.data(), (int) s.size()); }
        juce::String padName (int i) const                    { return juce::isPositiveAndBelow (i, (int) kit.pads.size()) ? utf8 (kit.pads[(size_t) i].snd.name) : juce::String(); }
        int dropPadAt (juce::Point<int> p) const              { const int i = padAt (p); return i >= 0 ? i : plugin.getSelectedPad(); }

        int padAt (juce::Point<int> p) const
        {
            for (int i = 0; i < numPads; ++i)
                if (padAreas[(size_t) i].contains (p))
                    return i;

            return -1;
        }

        void paintScreen (juce::Graphics& g, double now)
        {
            auto wrap = lcdArea.toFloat();
            g.setColour (bezel);
            g.fillRoundedRectangle (wrap, 7.0f);

            auto screen = wrap.reduced (5.0f);
            g.setGradientFill (juce::ColourGradient (lcd1, screen.getX(), screen.getY(), lcd2, screen.getX() + screen.getWidth() * 0.18f, screen.getBottom(), false));
            g.fillRoundedRectangle (screen, 3.0f);
            g.setColour (juce::Colours::black.withAlpha (0.035f));

            for (float y = screen.getY() + 1.0f; y < screen.getBottom(); y += 3.0f)
                g.fillRect (screen.getX(), y, screen.getWidth(), 1.0f);

            // El puercoespín se eriza con cada golpe, más cuanto más fuerte: sube en 30 ms y se calma en medio segundo
            float pop = 0.0f;

            for (int i = 0; i < numPads; ++i)
                if (const double x = now - hitTime[(size_t) i]; hitTime[(size_t) i] > 0 && x >= 0 && x < 0.5)
                    pop = std::max (pop, hitVel[(size_t) i] * (float) (x < 0.03 ? x / 0.03 : std::pow (1.0 - (x - 0.03) / 0.47, 2.0)));

            const auto box = screen.removeFromLeft (juce::jmin (118.0f, screen.getHeight() * 1.45f)).reduced (6.0f, 4.0f);
            const float s = juce::jmin (box.getWidth() / 84.0f, box.getHeight() / 60.0f);

            for (int pass = 0; pass < 2; ++pass)
            {
                const auto t = juce::AffineTransform::scale (s).translated (box.getX() + (box.getWidth() - 84.0f * s) * 0.5f + (pass == 0 ? 1.4f : 0.0f),
                                                                           box.getY() + (box.getHeight() - 60.0f * s) * 0.5f + (pass == 0 ? 1.6f : 0.0f));
                g.setColour (ink.withAlpha (pass == 0 ? 0.15f : 0.92f));
                g.strokePath (hedgehog (pop), juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), t);
                g.fillEllipse (juce::Rectangle<float> (3.6f * s, 3.6f * s).withCentre (juce::Point<float> (73.5f, 45.0f).transformedBy (t)));
                g.fillEllipse (juce::Rectangle<float> (2.6f * s, 2.6f * s).withCentre (juce::Point<float> (65.0f, 41.5f).transformedBy (t)));
            }

            auto info = screen.reduced (8.0f, 4.0f);
            auto top = info.removeFromTop (15.0f);

            if (plugin.isCalculating())
            {
                g.setColour (ink.withAlpha (0.62f));
                g.setFont (juce::Font (Fonts::mono (9.5f)));
                g.drawText (txt ("CALCULATING…"), top.removeFromRight (90.0f), juce::Justification::centredRight, true);
            }

            g.setColour (ink.withAlpha (0.92f));
            g.setFont (juce::Font (Fonts::mono (12.5f)));
            g.drawText (header, top, juce::Justification::centredLeft, true);
            g.setColour (ink.withAlpha (0.62f));
            g.setFont (juce::Font (Fonts::mono (9.5f)));
            g.drawText (subline, info.removeFromTop (13.0f), juce::Justification::centredLeft, true);
            info.removeFromTop (3.0f);

            // El golpe fuerte del pad elegido y el cursor mientras suena
            if (overviewDirty || (int) overview.size() != (int) info.getWidth())
            {
                overview = plugin.getOverview (selected, (int) info.getWidth());
                overviewDirty = false;
            }

            const float mid = info.getCentreY(), half = info.getHeight() * 0.5f, most = overview.empty() ? 0.0f : *std::max_element (overview.begin(), overview.end());
            g.setColour (ink.withAlpha (0.25f));
            g.fillRect (info.getX(), mid, info.getWidth(), 1.0f);
            g.setColour (ink.withAlpha (0.82f));

            for (size_t i = 0; i < overview.size() && most > 0; ++i)
                g.fillRect (info.getX() + (float) i, mid - overview[i] / most * half, 1.0f, juce::jmax (1.0f, 2.0f * overview[i] / most * half));

            const auto sel = (size_t) selected;

            if (hitTime[sel] > 0 && hitSeconds[sel] > 0 && now - hitTime[sel] < hitSeconds[sel])
                g.fillRect (info.getX() + (float) ((now - hitTime[sel]) / hitSeconds[sel]) * info.getWidth(), info.getY(), 1.2f, info.getHeight());
        }

        void paintPad (juce::Graphics& g, int i, double now)
        {
            if (i >= (int) kit.pads.size())
                return;

            const auto& pad = kit.pads[(size_t) i];
            const auto colour = familyColour (pad.fam);
            const auto r = padAreas[(size_t) i].toFloat();
            const bool audible = kit.isAudible (i), sounding = hitTime[(size_t) i] > 0 && now - hitTime[(size_t) i] < 0.09;
            g.setColour (juce::Colour (i == selected ? 0xff22272b : 0xff2b3136));
            g.fillRoundedRectangle (r, 5.0f);
            g.setColour (i == selected ? colour : juce::Colour (0xff3a4248));
            g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, i == selected ? 1.4f : 1.0f);
            g.setColour (colour.withAlpha (audible ? 1.0f : 0.4f));
            g.fillRect (r.getX() + 4.0f, r.getY(), r.getWidth() - 8.0f, 2.0f);

            auto text = r.reduced (6.0f, 5.0f);
            auto line = text.removeFromTop (14.0f);
            g.setFont (juce::Font (Fonts::mono (12.0f)));
            g.drawText (juce::String (i + 1), line.removeFromLeft (12.0f), juce::Justification::centredLeft, false);
            const auto led = line.removeFromRight (8.0f).withSizeKeepingCentre (7.0f, 7.0f);
            g.setFont (juce::Font (Fonts::mono (8.5f)));
            g.drawText (familyLabel (pad.fam), line, juce::Justification::centredLeft, true);
            g.setColour (sounding ? colour.brighter (0.5f) : juce::Colours::black.withAlpha (0.4f));
            g.fillEllipse (led);
            g.setColour (silk.withAlpha (audible ? 0.95f : 0.4f));
            g.setFont (juce::Font (Fonts::mono (9.5f)));
            g.drawText (padName (i), text.removeFromTop (14.0f), juce::Justification::centredLeft, true);
            g.setColour (silk.withAlpha (audible ? 0.5f : 0.25f));
            g.setFont (juce::Font (Fonts::mono (8.5f)));
            g.drawText (noteName (pad.note) + (pad.grp > 0 ? txt (" · GR ") + juce::String::charToString ((juce::juce_wchar) ('A' + pad.grp - 1)) : juce::String()),
                        text, juce::Justification::centredLeft, true);

            if (i == dropPad)
            {
                g.setColour (juce::Colours::black.withAlpha (0.65f));
                g.fillRoundedRectangle (r, 5.0f);
                g.setColour (juce::Colours::white);
                g.drawRoundedRectangle (r.reduced (1.0f), 5.0f, 2.0f);
                g.setFont (juce::Font (Fonts::ui (12.0f, true)));
                g.drawText (txt ("New Layer"), r, juce::Justification::centred, false);
            }
        }

        void refresh()
        {
            const auto& lib = percu::kits();
            const int preset = plugin.getPresetIndex();
            kit = plugin.getKit();
            selected = plugin.getSelectedPad();
            header = lib.styleName (utf8 (kit.style)) + txt (" · ") + utf8 (kit.name) + (preset < 0 ? " *" : "");
            subline = "PAD " + juce::String (selected + 1) + txt (" · ") + padName (selected) + fmt (" · %.0f BPM", plugin.getBpm());
            name.setButtonText (utf8 (kit.name) + txt ("  ▾"));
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

            if (const bool calculating = plugin.isCalculating(); calculating != std::exchange (wasCalculating, calculating))
                overviewDirty = needsRepaint = true;
            else if (calculating)
                overviewDirty = needsRepaint = true;   // la onda del pad puede estar lista antes que el resto

            const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;

            for (size_t i = 0; i < (size_t) numPads; ++i)
            {
                const auto h = plugin.getLastHit ((int) i);

                if (h.count != hitCount[i])
                {
                    hitCount[i] = h.count;
                    hitTime[i] = lastHit = now;
                    hitSeconds[i] = h.seconds;
                    hitVel[i] = juce::jlimit (0.15f, 1.0f, h.velocity);
                }
            }

            const auto sel = (size_t) selected;

            if (needsRepaint || (lastHit > 0 && now - lastHit < 0.55) || (hitTime[sel] > 0 && now - hitTime[sel] < hitSeconds[sel] + 0.05))
                repaint();
        }

        void step (int delta)
        {
            if (const int n = (int) percu::kits().presets.size(); n > 0)
            {
                const int now = plugin.getPresetIndex();
                choose (now < 0 ? (delta > 0 ? 0 : n - 1) : (now + delta + n) % n);
            }
        }

        void choose (int index)
        {
            if (auto* um = plugin.getUndoManager())
                um->beginNewTransaction (txt ("Percuspín Kit"));

            plugin.loadPreset (index);
        }

        void showKitMenu()
        {
            const auto& lib = percu::kits();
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
            m.addItem (-1, txt ("Open Percuspín for sounds, randomization, layers, effects and rhythms."));

            juce::Component::SafePointer<PercuView> safe (this);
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

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PercuView)
    };
}

std::unique_ptr<juce::Component> createPercuView (AudioEngine&, percu::Percuspin& p)
{
    return std::make_unique<PercuView> (p);
}
}
