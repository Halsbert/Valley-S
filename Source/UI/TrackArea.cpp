#include "TrackArea.h"

namespace valley
{

//==============================================================================
struct TrackArea::TrackHeader  : public juce::Component
{
    TrackHeader (te::AudioTrack& t)  : track (t)
    {
        name.setText (track.getName(), juce::dontSendNotification);
        name.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        name.setEditable (false, true);   // doble clic para renombrar
        name.onTextChange = [this] { track.setName (name.getText()); };
        addAndMakeVisible (name);

        volume.setSliderStyle (juce::Slider::LinearHorizontal);
        volume.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 20);
        volume.setRange (-60.0, 6.0, 0.1);
        volume.setTextValueSuffix (" dB");
        volume.setDoubleClickReturnValue (true, 0.0);
        volume.setTooltip (txt ("Volumen de la pista (doble clic: 0 dB)"));

        if (auto* vp = track.getVolumePlugin())
            volume.setValue (vp->getVolumeDb(), juce::dontSendNotification);

        volume.onValueChange = [this]
        {
            if (auto* vp = track.getVolumePlugin())
                vp->setVolumeDb ((float) volume.getValue());
        };

        addAndMakeVisible (volume);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Colours::panel);
        g.setColour (Colours::accentAlt);
        g.fillRect (0, 0, 4, getHeight());
        g.setColour (Colours::outline);
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
        g.drawVerticalLine (getWidth() - 1, 0.0f, (float) getHeight());
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10, 8);
        r.removeFromLeft (2);
        name.setBounds (r.removeFromTop (24));
        r.removeFromTop (6);
        volume.setBounds (r.removeFromTop (22));
    }

    te::AudioTrack& track;
    juce::Label name;
    juce::Slider volume;
};

//==============================================================================
TrackArea::TrackArea (AudioEngine& a)  : audio (a)
{
    rebuild();
    startTimerHz (30);
}

TrackArea::~TrackArea()
{
    stopTimer();
}

void TrackArea::rebuild()
{
    headers.clear();

    for (auto* t : te::getAudioTracks (audio.getEdit()))
        addAndMakeVisible (headers.add (new TrackHeader (*t)));

    resized();
    repaint();
}

juce::Rectangle<int> TrackArea::getTimelineBounds() const
{
    return getLocalBounds().withTrimmedLeft (headerWidth);
}

float TrackArea::beatToX (double beat) const
{
    return (float) (getTimelineBounds().getX() + beat * pixelsPerBeat);
}

double TrackArea::xToBeat (float x) const
{
    return juce::jmax (0.0, (x - getTimelineBounds().getX()) / pixelsPerBeat);
}

void TrackArea::resized()
{
    auto r = getLocalBounds().withTrimmedTop (rulerHeight);

    for (auto* h : headers)
        h->setBounds (r.removeFromTop (trackHeight).withWidth (headerWidth));
}

void TrackArea::paint (juce::Graphics& g)
{
    auto& edit = audio.getEdit();
    auto timeline = getTimelineBounds();
    const int beatsPerBar = edit.tempoSequence.getTimeSig (0) != nullptr
                                ? juce::jmax (1, edit.tempoSequence.getTimeSig (0)->numerator.get()) : 4;

    g.fillAll (Colours::background);

    // Esquina superior izquierda
    g.setColour (Colours::panel);
    g.fillRect (0, 0, headerWidth, rulerHeight);

    // Regla
    g.setColour (Colours::panelLight);
    g.fillRect (timeline.withHeight (rulerHeight));

    // Fondo de las pistas
    int y = rulerHeight;

    for (int i = 0; i < headers.size(); ++i, y += trackHeight)
    {
        g.setColour (i % 2 == 0 ? Colours::background : Colours::background.brighter (0.03f));
        g.fillRect (timeline.getX(), y, timeline.getWidth(), trackHeight);
    }

    // Rejilla y números de compás
    g.setFont (juce::FontOptions (12.0f));
    const int numBeats = (int) std::ceil (timeline.getWidth() / pixelsPerBeat) + 1;

    for (int beat = 0; beat < numBeats; ++beat)
    {
        auto x = beatToX (beat);
        bool isBar = (beat % beatsPerBar) == 0;

        g.setColour (isBar ? Colours::gridBar : Colours::gridBeat);
        g.drawVerticalLine ((int) x, (float) rulerHeight, (float) getHeight());

        g.setColour (isBar ? Colours::textDim : Colours::outline);
        g.drawVerticalLine ((int) x, isBar ? 6.0f : 16.0f, (float) rulerHeight);

        if (isBar)
        {
            g.setColour (Colours::text);
            g.drawText (juce::String (beat / beatsPerBar + 1), (int) x + 4, 2, 40, rulerHeight - 4,
                        juce::Justification::centredLeft);
        }
    }

    g.setColour (Colours::outline);
    g.drawHorizontalLine (rulerHeight - 1, 0.0f, (float) getWidth());

    // Pista sin clips todavía
    if (! headers.isEmpty())
    {
        g.setColour (Colours::textDim.withAlpha (0.6f));
        g.setFont (juce::FontOptions (13.0f));
        g.drawText (txt ("Toca con el teclado de abajo. Los clips MIDI llegan en la fase 1."),
                    timeline.getX() + 16, rulerHeight, timeline.getWidth() - 32, trackHeight,
                    juce::Justification::centredLeft);
    }

    // Cursor de reproducción
    auto beat = edit.tempoSequence.toBeats (audio.getTransport().getPosition()).inBeats();
    lastPlayheadX = beatToX (beat);

    g.setColour (Colours::accent);
    g.drawLine (lastPlayheadX, 0.0f, lastPlayheadX, (float) getHeight(), 1.5f);

    juce::Path tri;
    tri.addTriangle (lastPlayheadX - 6.0f, 0.0f, lastPlayheadX + 6.0f, 0.0f, lastPlayheadX, 9.0f);
    g.fillPath (tri);
}

void TrackArea::setPositionFromMouse (const juce::MouseEvent& e)
{
    if (e.y > rulerHeight || e.x < headerWidth)
        return;

    auto& edit = audio.getEdit();
    auto beat = xToBeat ((float) e.x);

    if (! e.mods.isAltDown())
        beat = std::round (beat);   // ajusta al tiempo más cercano (Alt para movimiento libre)

    audio.getTransport().setPosition (edit.tempoSequence.toTime (te::BeatPosition::fromBeats (beat)));
    repaint();
}

void TrackArea::mouseDown (const juce::MouseEvent& e)  { setPositionFromMouse (e); }
void TrackArea::mouseDrag (const juce::MouseEvent& e)  { setPositionFromMouse (e); }

void TrackArea::timerCallback()
{
    auto& edit = audio.getEdit();
    auto x = beatToX (edit.tempoSequence.toBeats (audio.getTransport().getPosition()).inBeats());

    if (std::abs (x - lastPlayheadX) > 0.5f)
        repaint();
}

}
