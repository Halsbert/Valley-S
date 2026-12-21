#include "ExportWindow.h"

namespace valley
{

ExportPanel::ExportPanel (AudioEngine& a)  : audio (a), exporter (a.getEdit())
{
    title.setText (txt ("Exportar canción"), juce::dontSendNotification);
    title.setFont (juce::FontOptions (17.0f, juce::Font::bold));
    addAndMakeVisible (title);

    auto setupLabel = [this] (juce::Label& l, const char* text)
    {
        l.setText (txt (text), juce::dontSendNotification);
        l.setColour (juce::Label::textColourId, Colours::textDim);
        addAndMakeVisible (l);
    };

    setupLabel (formatLabel, "Formato");
    setupLabel (qualityLabel, "Calidad");
    setupLabel (rateLabel, "Frecuencia");
    setupLabel (rangeLabel, "Qué exportar");
    setupLabel (loudnessLabel, "Volumen");

    formatBox.addItem ("WAV", 1);
    formatBox.addItem ("MP3", 2);
    formatBox.setItemEnabled (2, Exporter::canExportMp3());
    formatBox.setSelectedId (1, juce::dontSendNotification);
    formatBox.onChange = [this] { updateQualityOptions(); updateInfo(); };
    addAndMakeVisible (formatBox);

    rateBox.addItem ("44.100 Hz", 1);
    rateBox.addItem ("48.000 Hz", 2);
    rateBox.setSelectedId (2, juce::dontSendNotification);
    addAndMakeVisible (rateBox);

    rangeBox.addItem (txt ("Toda la canción"), 1);
    rangeBox.addItem (txt ("Solo el ciclo"), 2);
    rangeBox.setSelectedId (audio.isCycleOn() ? 2 : 1, juce::dontSendNotification);
    rangeBox.onChange = [this] { updateInfo(); };
    addAndMakeVisible (rangeBox);

    addAndMakeVisible (qualityBox);
    updateQualityOptions();

    // Volumen final: tal cual o normalizado a LUFS (sin que el pico real pase de -1 dBTP)
    loudnessBox.addItem (txt ("Tal cual"), 1);
    loudnessBox.addItem (txt ("-14 LUFS (streaming: Spotify, YouTube…)"), 2);
    loudnessBox.addItem (txt ("-9 LUFS (muy fuerte, club)"), 3);
    loudnessBox.setSelectedId (1, juce::dontSendNotification);
    loudnessBox.setTooltip (txt ("Normaliza el volumen percibido (LUFS) sin limitar: si el pico real llegaría a -1 dBTP, "
                                 "se queda un poco más bajo. Al terminar se muestran los LUFS y el pico real del archivo."));
    addAndMakeVisible (loudnessBox);

    info.setColour (juce::Label::textColourId, Colours::textDim);
    info.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (info);

    status.setFont (juce::Font (Fonts::ui (13.f, true)));
    addAndMakeVisible (status);

    progressBar.setColour (juce::ProgressBar::foregroundColourId, Colours::accent);
    progressBar.setColour (juce::ProgressBar::backgroundColourId, Colours::background);
    addAndMakeVisible (progressBar);

    exportButton.setColour (juce::TextButton::buttonColourId, Colours::accent);
    exportButton.setColour (juce::TextButton::textColourOffId, Colours::background);
    exportButton.onClick = [this] { startExport(); };
    addAndMakeVisible (exportButton);

    cancelButton.onClick = [this] { exporter.cancel(); };
    cancelButton.setEnabled (false);
    addAndMakeVisible (cancelButton);

    showButton.onClick = [this] { if (lastExport.existsAsFile()) lastExport.revealToUser(); };
    addChildComponent (showButton);   // aparece al terminar

    updateInfo();
    setSize (544, 448);
}

ExportPanel::~ExportPanel()
{
    stopTimer();
}

void ExportPanel::updateQualityOptions()
{
    qualityBox.clear (juce::dontSendNotification);

    if (formatBox.getSelectedId() == 2)
    {
        qualityBox.addItem ("128 kbps", 128);
        qualityBox.addItem ("192 kbps", 192);
        qualityBox.addItem (txt ("320 kbps (máxima)"), 320);
        qualityBox.setSelectedId (320, juce::dontSendNotification);
    }
    else
    {
        qualityBox.addItem ("16 bits (CD)", 16);
        qualityBox.addItem (txt ("24 bits (estudio)"), 24);
        qualityBox.addItem (txt ("32 bits coma flotante (sin recortes)"), 32);
        qualityBox.setSelectedId (24, juce::dontSendNotification);
    }
}

ExportSettings ExportPanel::getSettings() const
{
    ExportSettings s;
    s.format = formatBox.getSelectedId() == 2 ? ExportSettings::Format::mp3 : ExportSettings::Format::wav;
    s.range = rangeBox.getSelectedId() == 2 ? ExportSettings::Range::cycle : ExportSettings::Range::song;
    s.sampleRate = rateBox.getSelectedId() == 1 ? 44100.0 : 48000.0;

    if (s.format == ExportSettings::Format::mp3)  s.mp3Kbps = qualityBox.getSelectedId();
    else                                          s.bitDepth = qualityBox.getSelectedId();

    s.normaliseLufs = loudnessBox.getSelectedId() == 2 ? -14.0 : loudnessBox.getSelectedId() == 3 ? -9.0 : 0.0;
    s.ceilingDbtp = -1.0;

    return s;
}

void ExportPanel::updateInfo()
{
    auto r = exporter.getRange (getSettings());
    auto secs = r.getLength().inSeconds();
    auto text = txt ("Duración: ") + juce::String ((int) secs / 60) + ":" + juce::String ((int) secs % 60).paddedLeft ('0', 2);

    if (! Exporter::canExportMp3())
        text << txt ("   ·   MP3 no disponible en esta versión");

    info.setText (text, juce::dontSendNotification);
}

void ExportPanel::startExport()
{
    auto s = getSettings();
    auto ext = s.format == ExportSettings::Format::mp3 ? juce::String (".mp3") : juce::String (".wav");
    auto folder = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Valley S");
    folder.createDirectory();

    auto name = audio.isUntitled() ? txt ("Mi canción") : audio.getProjectName();
    chooser = std::make_unique<juce::FileChooser> (txt ("Exportar como"), folder.getChildFile (name + ext), "*" + ext);

    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this, s, ext] (const juce::FileChooser& fc)
    {
        auto f = fc.getResult();

        if (f == juce::File())
            return;

        f = f.withFileExtension (ext);

        // Para el render el transporte tiene que estar parado
        audio.getTransport().stop (false, true);

        exportButton.setEnabled (false);
        cancelButton.setEnabled (true);
        showButton.setVisible (false);
        repaint();
        status.setColour (juce::Label::textColourId, Colours::text);
        status.setText (txt ("Exportando…"), juce::dontSendNotification);
        startTimerHz (15);

        exporter.start (f, s, [this, f] (juce::String error)
        {
            stopTimer();
            exportButton.setEnabled (true);
            cancelButton.setEnabled (false);

            if (error.isEmpty() && f.existsAsFile())
            {
                progressValue = 1.0;
                lastExport = f;
                showButton.setVisible (true);
                status.setColour (juce::Label::textColourId, Colours::play);
                status.setText (txt ("Exportado: ") + f.getFileName(), juce::dontSendNotification);
                repaint();
            }
            else
            {
                progressValue = 0.0;
                status.setColour (juce::Label::textColourId, Colours::record);
                status.setText (error.isNotEmpty() ? error : txt ("No se pudo exportar."), juce::dontSendNotification);
            }

            // Se vuelve a preparar el audio para seguir tocando
            audio.getEdit().getTransport().ensureContextAllocated();
            audio.getEdit().restartPlayback();
            repaint();
        });
    });
}

void ExportPanel::timerCallback()
{
    progressValue = exporter.getProgress();
    status.setText (exporter.getStage(), juce::dontSendNotification);
}

void ExportPanel::paint (juce::Graphics& g)
{
    g.fillAll (Colours::panel);
    if (! showButton.isVisible()) return;
    const auto loud = exporter.getLoudness();
    if (! loud.valid) return;
    auto cards = getLocalBounds().reduced (16).withTrimmedTop (status.getBottom() - 12).withTrimmedBottom (38);
    auto drawValue = [&] (juce::Rectangle<int> box, juce::String label, double value, const char* unit)
    {
        g.setColour (Colours::panelLight);
        g.fillRoundedRectangle (box.toFloat(), 6.f);
        g.setColour (Colours::textDim);
        g.setFont (juce::Font (Fonts::ui (12.f)));
        g.drawText (label, box.removeFromTop (22), juce::Justification::centred);
        g.setColour (Colours::text);
        g.setFont (juce::Font (Fonts::mono (19.f)));
        g.drawText (juce::String (value, 1).replaceCharacter ('.', ',') + unit, box, juce::Justification::centred);
    };
    drawValue (cards.removeFromLeft (cards.getWidth()/2).withTrimmedRight (4), "Volumen integrado", loud.integratedLufs, " LUFS");
    drawValue (cards.withTrimmedLeft (4), "Pico real", loud.truePeakDb, " dBTP");
}

void ExportPanel::resized()
{
    auto r = getLocalBounds().reduced (16);
    title.setBounds (r.removeFromTop (28));
    r.removeFromTop (8);

    auto row = [&r] (juce::Label& l, juce::Component& c)
    {
        auto line = r.removeFromTop (32);
        l.setBounds (line.removeFromLeft (116));
        c.setBounds (line);
        r.removeFromTop (6);
    };

    row (formatLabel, formatBox);
    row (qualityLabel, qualityBox);
    row (rateLabel, rateBox);
    row (rangeLabel, rangeBox);
    row (loudnessLabel, loudnessBox);

    info.setBounds (r.removeFromTop (20));
    r.removeFromTop (6);
    progressBar.setBounds (r.removeFromTop (18));
    r.removeFromTop (4);
    status.setBounds (r.removeFromTop (22));

    auto buttons = r.removeFromBottom (30);
    exportButton.setBounds (buttons.removeFromRight (120));
    buttons.removeFromRight (8);
    cancelButton.setBounds (buttons.removeFromRight (100));
    showButton.setBounds (buttons.removeFromLeft (130));
}

void ExportPanel::show (AudioEngine& audio)
{
    juce::DialogWindow::LaunchOptions o;
    o.dialogTitle = txt ("Exportar");
    o.dialogBackgroundColour = Colours::panel;
    o.content.setOwned (new ExportPanel (audio));
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.launchAsync();
}

}
