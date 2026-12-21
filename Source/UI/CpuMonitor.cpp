#include "UI/CpuMonitor.h"

namespace valley
{

namespace
{
    constexpr int headerHeight = 92;
    constexpr int rowHeight = 30;
    constexpr int subRowHeight = 24;

    juce::String percent (double v)
    {
        return juce::String (v * 100.0, v < 0.1 ? 1 : 0).replaceCharacter ('.', ',') + " %";
    }
}

//==============================================================================
struct CpuMonitorPanel::List  : public juce::Component
{
    explicit List (CpuMonitorPanel& o)  : owner (o) {}

    int getContentHeight() const
    {
        int h = 0;

        for (auto& r : owner.report.rows)
        {
            h += rowHeight;

            if (owner.expanded.contains (r.name))
                h += subRowHeight * (int) r.plugins.size();
        }

        return std::max (h, 40);
    }

    /** Pista bajo la coordenada y (para desplegarla con un clic). */
    juce::String rowAt (int y) const
    {
        int top = 0;

        for (auto& r : owner.report.rows)
        {
            const int h = rowHeight + (owner.expanded.contains (r.name) ? subRowHeight * (int) r.plugins.size() : 0);

            if (y >= top && y < top + h)
                return r.name;

            top += h;
        }

        return {};
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Colours::panelLight);

        if (owner.report.rows.empty())
        {
            g.setColour (Colours::textFaint);
            g.setFont (juce::Font (Fonts::ui (12.0f)));
            g.drawText (txt ("No hay pistas."), getLocalBounds(), juce::Justification::centred);
            return;
        }

        // Las barras, respecto a la pista que más gasta (así se ven las diferencias aunque todo gaste poco)
        double top = 0.005;
        for (auto& r : owner.report.rows)
            top = std::max (top, r.load);

        const int w = getWidth();
        const int nameW = std::min (220, w / 2 - 20);
        const int valueW = 64;
        const int barX = nameW + 18, barW = std::max (20, w - barX - valueW - 12);
        int y = 0;

        for (auto& r : owner.report.rows)
        {
            const bool open = owner.expanded.contains (r.name);

            g.setColour (Colours::line);
            g.drawHorizontalLine (y + rowHeight - 1, 0.0f, (float) w);

            // Triángulo para desplegar
            if (! r.plugins.empty())
            {
                juce::Path tri;
                const float cx = 10.0f, cy = (float) y + rowHeight * 0.5f;
                if (open) tri.addTriangle (cx - 4, cy - 2, cx + 4, cy - 2, cx, cy + 3);
                else      tri.addTriangle (cx - 2, cy - 4, cx - 2, cy + 4, cx + 3, cy);
                g.setColour (Colours::textFaint);
                g.fillPath (tri);
            }

            g.setColour (Colours::text);
            g.setFont (juce::Font (Fonts::ui (12.5f, true)));
            g.drawText (r.name, 20, y, nameW - 4, rowHeight, juce::Justification::centredLeft, true);

            if (r.frozen)
            {
                g.setColour (Colours::monitor);
                const float x = (float) barX + 9, cy = (float) y + rowHeight / 2;
                for (int i = 0; i < 6; ++i)
                {
                    const float angle = juce::MathConstants<float>::pi * i / 3;
                    const float dx = std::cos (angle), dy = std::sin (angle);
                    g.drawLine (x, cy, x+8*dx, cy+8*dy, 1.5f);
                    for (int side : { -1, 1 })
                        g.drawLine (x+4*dx, cy+4*dy, x+6*dx-side*2*dy, cy+6*dy+side*2*dx, 1.2f);
                }
            }
            else
            {
                const float frac = (float) juce::jlimit (0.0, 1.0, r.load / top);
                g.setColour (Colours::background);
                g.fillRoundedRectangle ((float) barX, (float) y + 11.0f, (float) barW, (float) rowHeight - 22.0f, 3.0f);
                g.setColour (r.load > 0.25 ? Colours::record : r.load > 0.1 ? Colours::solo : Colours::accentAlt);
                g.fillRoundedRectangle ((float) barX, (float) y + 11.0f, std::max (2.0f, frac * (float) barW), (float) rowHeight - 22.0f, 3.0f);
            }

            g.setColour (Colours::textDim);
            g.setFont (juce::Font (Fonts::mono (11.0f)));
            g.drawText (percent (r.load), w - valueW - 8, y, valueW, rowHeight, juce::Justification::centredRight);
            y += rowHeight;

            if (! open)
                continue;

            for (auto& p : r.plugins)
            {
                g.setColour (Colours::textDim);
                g.setFont (juce::Font (Fonts::ui (11.5f)));
                g.drawText (p.name, 34, y, nameW - 18, subRowHeight, juce::Justification::centredLeft, true);

                const float frac = (float) juce::jlimit (0.0, 1.0, p.load / top);
                const juce::Rectangle<float> rail ((float) barX, (float) y + 10, (float) barW, 4.f);
                g.setColour (Colours::line);
                g.fillRoundedRectangle (rail, 2.f);
                g.setColour (Colours::accentAlt);
                if (frac > 0) g.fillRoundedRectangle (rail.withWidth (frac * barW), 2.f);

                g.setColour (Colours::textFaint);
                g.setFont (juce::Font (Fonts::mono (10.5f)));
                g.drawText (percent (p.load), w - valueW - 8, y, valueW, subRowHeight, juce::Justification::centredRight);
                y += subRowHeight;
            }

            g.setColour (Colours::line);
            g.drawHorizontalLine (y - 1, 0.0f, (float) w);
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const auto name = rowAt (e.y);

        if (name.isEmpty())
            return;

        if (owner.expanded.contains (name))
            owner.expanded.removeString (name);
        else
            owner.expanded.add (name);

        owner.resized();
        repaint();
    }

    CpuMonitorPanel& owner;
};

//==============================================================================
CpuMonitorPanel::CpuMonitorPanel (AudioEngine& a)  : audio (a)
{
    list = std::make_unique<List> (*this);
    viewport.setViewedComponent (list.get(), false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);

    report = audio.getCpuReport();
    setSize (560, 480);
    startTimerHz (4);
}

CpuMonitorPanel::~CpuMonitorPanel()
{
    stopTimer();
}

void CpuMonitorPanel::timerCallback()
{
    report = audio.getCpuReport();
    resized();
    repaint();
    list->repaint();
}

void CpuMonitorPanel::paint (juce::Graphics& g)
{
    g.fillAll (Colours::panel);
    auto r = getLocalBounds().reduced (18, 14).removeFromTop (headerHeight - 14);

    // Tarjeta de audio: parte de cada búfer que tarda el audio (100 % = corte)
    auto line1 = r.removeFromTop (22);
    g.setColour (Colours::text);
    g.setFont (juce::Font (Fonts::ui (15.0f, true)));
    g.drawText (txt ("Audio"), line1.removeFromLeft (70), juce::Justification::centredLeft);

    auto value = line1.removeFromRight (70);
    g.setFont (juce::Font (Fonts::mono (12.0f)));
    g.drawText (percent (report.deviceLoad), value, juce::Justification::centredRight);

    auto bar = line1.reduced (6, 6).toFloat();
    g.setColour (Colours::background);
    g.fillRoundedRectangle (bar, 3.0f);
    const auto load = report.deviceLoad;
    g.setColour (load > 0.85 ? Colours::record : load > 0.6 ? Colours::solo : Colours::accentAlt);
    g.fillRoundedRectangle (bar.withWidth (std::max (2.0f, bar.getWidth() * (float) juce::jlimit (0.0, 1.0, load))), 3.0f);

    r.removeFromTop (4);
    g.setColour (Colours::textDim);
    g.setFont (juce::Font (Fonts::ui (11.5f)));
    g.drawText (txt ("Instrumentos y efectos: ") + juce::String (report.total, 2).replaceCharacter ('.', ',')
                  + txt (" núcleos en total (100 % = un núcleo entero, en tiempo real)"),
                r.removeFromTop (16), juce::Justification::centredLeft, true);
    g.setColour (Colours::textFaint);
    g.drawText (txt ("Clic para desplegar efectos. El copo indica una pista congelada."),
                r.removeFromTop (16), juce::Justification::centredLeft, true);
}

void CpuMonitorPanel::resized()
{
    auto r = getLocalBounds();
    r.removeFromTop (headerHeight);
    viewport.setBounds (r.reduced (16, 0).withTrimmedBottom (10));
    list->setSize (viewport.getMaximumVisibleWidth(), list->getContentHeight());
}

void CpuMonitorPanel::mouseUp (const juce::MouseEvent&) {}

void CpuMonitorPanel::show (AudioEngine& audio)
{
    static juce::Component::SafePointer<juce::DialogWindow> current;

    if (current != nullptr)
    {
        current->toFront (true);
        return;
    }

    juce::DialogWindow::LaunchOptions o;
    o.dialogTitle = txt ("Monitor de CPU");
    o.dialogBackgroundColour = Colours::panel;
    o.content.setOwned (new CpuMonitorPanel (audio));
    o.useNativeTitleBar = true;
    o.resizable = true;
    o.escapeKeyTriggersCloseButton = true;
    current = o.launchAsync();
}

}
