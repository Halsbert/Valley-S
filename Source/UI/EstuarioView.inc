// Editor común para la tira y la ventana flotante. Las dos leen el mismo efecto.
struct EstuarioView final : juce::Component, AudioDropTarget, juce::FileDragAndDropTarget, private juce::Timer
{
    AudioEngine& audio;
    fx::Effect& fxp;
    fx::ImpulseEditor& ir;
    bool large, over = false;
    juce::OwnedArray<ParamControl> controls;
    juce::TextButton play { "Probar" }, reverse { "Invertir" }, reset { "Restaurar" },
                     serial { "Serie" }, parallel { "Paralelo" }, freeze { "Freeze" };
    juce::Slider blend;
    juce::ComboBox presets;
    static constexpr float settings[5][12] {
        { 0,54,16,100,3.2f,6400,18,92,15800,105,0,29 },
        { 1,78,42,158,9.4f,4800,31,135,10800,125,0,39 },
        { 0,33,6,56,0.65f,8600,6,160,14700,92,0,21 },
        { 1,68,24,84,2.1f,3600,66,270,9200,137,0,33 },
        { 0,82,86,175,18,2300,42,100,6400,145,0,52 }
    };
    juce::Rectangle<int> screen, wave, tail, strip, bank, meter;
    const juce::Colour copper { 0xffecb084 }, white { 0xfffaf7f2 }, dark { 0xff242221 };
    juce::dsp::FFT fft { 10 };
    juce::dsp::WindowingFunction<float> window { 1024, juce::dsp::WindowingFunction<float>::hann };
    std::array<std::array<float, 80>, 44> history {};
    unsigned last = 0;
    int drag = 0;
    float a = 0, b = 1, seconds = 6, levels[2] {};

    EstuarioView (AudioEngine& engine, fx::Effect& e, bool expanded)
        : audio (engine), fxp (e), ir (dynamic_cast<fx::ImpulseEditor&> (e)), large (expanded)
    {
        setComponentID (expanded ? "estuarioEditor" : "estuarioRack");
        for (int i : { 2,3,4,5,6,7,8,9,11 })
        {
            auto& spec = e.getSpecs()[(size_t) i];
            auto* control = controls.add (new ParamControl (audio, &e.getParam (i), spec.name, &spec));
            control->name.setColour (juce::Label::textColourId, dark);
            control->slider.ink = juce::Colour (0xff7c4a32);
            control->slider.copperDial = true;
            if (large)
            {
                control->name.setFont (juce::Font (Fonts::ui (15, true)));
                control->value.setFont (juce::Font (Fonts::ui (15, true)));
            }
            control->value.setColour (juce::Label::textColourId, dark);
            addAndMakeVisible (control);
        }
        for (auto* button : { &play, &reverse, &reset, &serial, &parallel, &freeze })
        {
            button->setWantsKeyboardFocus (false);
            button->setColour (juce::TextButton::buttonColourId, white);
            button->setColour (juce::TextButton::buttonOnColourId, copper);
            button->setColour (juce::TextButton::textColourOnId, dark);
            button->setColour (juce::TextButton::textColourOffId, dark);
            addAndMakeVisible (button);
        }
        play.setTooltip (txt ("Excitar la reverb con un impulso corto"));
        play.onClick = [this] { ir.audition(); };
        reverse.onClick = [this] { ir.editImpulse (ir.begin, ir.end, ! ir.reversed); };
        reset.setTooltip (txt ("Volver a la cámara de madera"));
        reset.onClick = [this] { ir.resetImpulse(); };
        serial.onClick = [this] { set (0, 1); };
        parallel.onClick = [this] { set (0, 0); };
        freeze.onClick = [this] { set (10, val (10) < 0.5f ? 1.f : 0.f); };
        blend.setSliderStyle (juce::Slider::LinearHorizontal);
        blend.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        blend.setRange (0, 100, 0.1);
        blend.setDoubleClickReturnValue (true, 54);
        blend.setColour (juce::Slider::trackColourId, juce::Colour (0xffab6946));
        blend.setColour (juce::Slider::thumbColourId, white);
        blend.onDragStart = [this] { start (1); };
        blend.onDragEnd = [this] { audio.endParameterGesture (fxp.getParam (1)); };
        blend.onValueChange = [this] { fxp.getParam (1).setParameter ((float) blend.getValue(), juce::sendNotificationSync); };
        addAndMakeVisible (blend);
        if (large)
        {
            presets.addItemList ({ txt ("Cámara de madera"), "Nave de piedra", "Sala corta", "Metal en fuga", "Horizonte lento" }, 1);
            presets.setTextWhenNothingSelected ("Personalizado");
            presets.setWantsKeyboardFocus (false);
            presets.setTooltip (txt ("Cambiar los parámetros sin sustituir el impulso"));
            presets.onChange = [this]
            {
                const int index = presets.getSelectedItemIndex();
                if (index < 0) return;
                fxp.getUndoManager()->beginNewTransaction (txt ("Preset de Estuario"));
                for (int i = 0; i < 12; ++i)
                    fxp.getParam (i).setParameter (settings[index][i], juce::sendNotificationSync);
                sync();
            };
            addAndMakeVisible (presets);
        }
        sync();
        startTimerHz (30);
    }

    ~EstuarioView() override
    {
        stopTimer();
        if (drag == 3) audio.endParameterGesture (fxp.getParam (4));
    }

    float val (int i) const { return fxp.getParam (i).getCurrentValue(); }
    void start (int i)
    {
        auto& param = fxp.getParam (i);
        param.getEdit().getUndoManager().beginNewTransaction (param.getParameterName());
        audio.beginParameterGesture (param);
    }
    void set (int i, float x)
    {
        start (i);
        fxp.getParam (i).setParameter (x, juce::sendNotificationSync);
        audio.endParameterGesture (fxp.getParam (i));
        sync();
    }
    void sync()
    {
        for (auto* c : controls) c->sync();
        if (large)
        {
            int selected = 0;
            for (int j = 0; j < 5; ++j)
            {
                bool same = true;
                for (int i = 0; i < 12; ++i) same &= std::abs (settings[j][i]-val (i)) < 0.001f;
                if (same) selected = j+1;
            }
            presets.setSelectedId (selected, juce::dontSendNotification);
        }
        if (drag == 0) { a = ir.begin; b = ir.end; seconds = std::max (6.f, std::ceil (val (4) * 1.15f)); }
        if (! blend.isMouseButtonDown()) blend.setValue (val (1), juce::dontSendNotification);
        reverse.setToggleState (ir.reversed, juce::dontSendNotification);
        serial.setToggleState (val (0) >= 0.5f, juce::dontSendNotification);
        parallel.setToggleState (! serial.getToggleState(), juce::dontSendNotification);
        freeze.setToggleState (val (10) >= 0.5f, juce::dontSendNotification);
    }

    void timerCallback() override
    {
        if (! isShowing()) return;
        sync();
        const auto pos = ir.cursor.load (std::memory_order_acquire);
        for (int c = 0; c < 2; ++c)
            levels[c] = std::max (levels[c] * 0.87f, pos == last ? 0.f : ir.meter[c].load());
        std::array<float, 2048> data {};
        if (pos != last)
        {
            for (unsigned i = 0; i < 1024; ++i) data[i] = ir.trace[(pos-1024+i) & 2047u].load();
            window.multiplyWithWindowingTable (data.data(), 1024);
            fft.performFrequencyOnlyForwardTransform (data.data(), true);
        }
        last = pos;
        std::rotate (history.begin(), history.begin()+1, history.end());
        auto& frame = history.back();
        for (size_t j = 0; j < frame.size(); ++j)
        {
            const float hz = 50.f * std::pow (400.f, (float) j / (float) (frame.size()-1));
            const int bin = juce::jlimit (1, 511, juce::roundToInt (hz * 1024 / ir.traceRate.load()));
            frame[j] = juce::jlimit (0.f, 1.f, 1.f + juce::Decibels::gainToDecibels (data[bin] / 512.f, -84.f) / 84.f);
        }
        repaint();
    }

    double getMaxSeconds() const override { return 8; }
    void audioOver (juce::Point<int>, bool on) override { over = on; repaint(); }
    bool audioDropped (const AudioPiece& piece, juce::Point<int>, juce::String& error) override
    {
        over = false;
        const bool ok = ir.setImpulse (piece, error);
        sync();
        repaint();
        return ok;
    }
    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        return files.size() == 1 && audiodrop::hasAudioFiles (files);
    }
    void fileDragEnter (const juce::StringArray&, int, int) override { audioOver ({}, true); }
    void fileDragExit (const juce::StringArray&) override { audioOver ({}, false); }
    void filesDropped (const juce::StringArray& files, int, int) override
    {
        audioOver ({}, false);
        if (isInterestedInFileDrag (files))
            audiodrop::dropFiles (*this, files, [] (int) { return juce::Point<int>(); });
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (large ? 12 : 2, large ? 8 : 1);
        if (large) presets.setBounds (r.removeFromTop (38).removeFromRight (212).reduced (3, 5));
        bank = r.removeFromBottom (large ? juce::jlimit (134, 212, getHeight()/3) : juce::jlimit (72, 95, getHeight()/3));
        strip = r.removeFromBottom (large ? 52 : 28);
        auto bar = strip.reduced (large ? 16 : 4, large ? 10 : 2);
        serial.setBounds (bar.removeFromLeft (78));
        parallel.setBounds (bar.removeFromLeft (88));
        freeze.setBounds (bar.removeFromRight (90));
        blend.setBounds (bar.reduced (100, 0));
        auto row = bank.withTrimmedTop (large ? 29 : 0);
        for (int i = 0; i < controls.size(); ++i)
            controls[i]->setBounds (row.removeFromLeft (row.getWidth() / (controls.size()-i)).reduced (3, 0));
        screen = r;
        auto inner = screen.reduced (10, 4);
        meter = inner.removeFromRight (large ? 48 : 25);
        auto left = inner.removeFromLeft (inner.getWidth()/2).reduced (6, 0);
        auto buttons = left.removeFromTop (large ? 32 : 22);
        reset.setBounds (buttons.removeFromRight (82).reduced (2,1));
        reverse.setBounds (buttons.removeFromRight (74).reduced (2,1));
        play.setBounds (buttons.removeFromRight (62).reduced (2,1));
        wave = left.withTrimmedBottom (large ? 24 : 14).reduced (3, 2);
        tail = inner.reduced (18, 0).withTrimmedTop (large ? 36 : 22).withTrimmedBottom (large ? 24 : 14);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (wave.expanded (5).contains (e.getPosition()) && ! ir.missing)
        {
            const float x = (e.position.x - wave.getX()) / std::max (1, wave.getWidth());
            drag = std::abs (x-a) < std::abs (x-b) ? 1 : 2;
        }
        else if (tail.contains (e.getPosition()))
        {
            drag = 3;
            start (4);
        }
        mouseDrag (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const float x = (e.position.x - wave.getX()) / std::max (1, wave.getWidth());
        if (drag == 1) a = juce::jlimit (0.f, b-0.001f, x);
        if (drag == 2) b = juce::jlimit (a+0.001f, 1.f, x);
        if (drag == 3)
        {
            const float t = (e.position.x - tail.getX()) / std::max (1, tail.getWidth());
            fxp.getParam (4).setParameter (juce::jlimit (0.15f, 24.f, t * seconds), juce::sendNotificationSync);
        }
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (drag == 1 || drag == 2) ir.editImpulse (a, b, ir.reversed);
        if (drag == 3) audio.endParameterGesture (fxp.getParam (4));
        drag = 0;
    }

    void paint (juce::Graphics& g) override
    {
        g.setGradientFill (juce::ColourGradient (white, 0, 0, juce::Colour (0xffddd5cc), 0, (float) getHeight(), false));
        g.fillAll();
        auto text = [&] (const juce::String& s, juce::Rectangle<int> r, float size, juce::Colour colour,
                         int align = juce::Justification::centredLeft)
        {
            g.setColour (colour);
            g.setFont (juce::Font (Fonts::ui (size, size >= 13)));
            g.drawText (s, r, align, true);
        };
        if (large)
        {
            text ("Valley S     /     Estuario", { 22, 3, 340, 39 }, 21, dark);
            text (txt ("REVERB HÍBRIDA"), { 292, 4, 190, 38 }, 13, graphite);
            if (getWidth() >= 1030)
                text (txt ("Arrastra un clip o archivo   ·   primeros 8 s"), { getWidth()-560, 4, 318, 38 }, 13, graphite, juce::Justification::centredRight);
            for (int i : { 0,5,7 })
            {
                auto x = controls[i]->getX();
                g.setColour (dark.withAlpha (0.20f));
                if (i) g.drawVerticalLine (x-3, (float) bank.getY()+5, (float) bank.getBottom()-5);
                text (i == 0 ? "ESPACIO" : i == 5 ? "FILTROS" : "SALIDA", { x+10, bank.getY(), 130, 26 }, 13, dark);
            }
        }
        if (large)
        {
            for (int i : { 0,5,7 })
            {
                const auto lastIndex = i == 0 ? 4 : i == 5 ? 6 : 8;
                const auto left = controls[i]->getX();
                const auto right = controls[lastIndex]->getRight();
                g.setColour (white.withAlpha (0.48f));
                g.drawRoundedRectangle ((float) left, (float) bank.getY()+3, (float) (right-left),
                                        (float) bank.getHeight()-4, 8, 1.3f);
            }
        }
        g.setColour (dark.withAlpha (0.18f));
        g.drawHorizontalLine (strip.getBottom()-1, (float) strip.getX(), (float) strip.getRight());
        text ("IR", { blend.getX()-28, strip.getY(), 28, strip.getHeight() }, 13, dark);
        text ("Cola  " + juce::String (juce::roundToInt (val (1))) + "%", { blend.getRight()+6, strip.getY(), 88, strip.getHeight() }, 13, dark);
        if (screen.getHeight() < 36) return;
        g.setColour (dark);
        g.fillRoundedRectangle (screen.toFloat(), 8);
        g.setColour (white.withAlpha (0.18f));
        g.drawVerticalLine (tail.getX()-18, (float) screen.getY()+8, (float) screen.getBottom()-8);
        text ((large ? juce::String ("IMPULSO    /    ") : juce::String()) + ir.label,
              { wave.getX(), play.getY(), play.getX()-wave.getX()-5, play.getHeight() }, large ? 14.f : 12.f, white);
        text (large ? txt ("COLA ALGORÍTMICA") : txt ("Cola"), { tail.getX(), play.getY(), 210, play.getHeight() }, 14, white);
        text (freeze.getToggleState() ? "FREEZE" : juce::String (val (4), 2) + " s",
              { tail.getRight()-86, play.getY(), 86, play.getHeight() }, 14, copper, juce::Justification::centredRight);
        if (wave.getHeight() < 5 || tail.getHeight() < 5) return;
        const int x0 = wave.getX() + juce::roundToInt (wave.getWidth()*a);
        const int x1 = wave.getX() + juce::roundToInt (wave.getWidth()*b);
        for (int i = 0; i < wave.getWidth(); ++i)
        {
            const int x = wave.getX()+i;
            const bool inside = x >= x0 && x <= x1;
            const int u = inside && ir.reversed ? x0+x1-x : x;
            const auto idx = (size_t) juce::jlimit (0, 767, (u-wave.getX())*768/wave.getWidth());
            g.setColour (white.withAlpha (inside ? 0.94f : 0.24f));
            for (int c = 0; c < 2; ++c)
            {
                const float y = wave.getY() + wave.getHeight() * (c ? 0.74f : 0.26f);
                const float h = std::max (0.5f, (c ? ir.peaksR : ir.peaks)[idx] * wave.getHeight() * 0.23f);
                g.drawVerticalLine (x, y-h, y+h);
            }
        }
        for (int x : { x0, x1 })
        {
            g.setColour (copper);
            g.fillRect (x-1, wave.getY(), 2, wave.getHeight());
            g.fillRoundedRectangle ((float) x-5, (float) wave.getY(), 10, 10, 2);
        }
        if (over || ir.missing)
        {
            g.setColour (dark.withAlpha (0.88f));
            g.fillRect (wave);
            g.setColour (copper);
            g.drawRect (wave, 2);
            text (over ? txt ("Soltar como impulso  ·  máx. 8 s") : txt ("Falta la muestra. Arrastra otro clip"),
                  wave, 15, copper, juce::Justification::centred);
        }
        const float tx = (float) tail.getX(), ty = (float) tail.getY(), tw = (float) tail.getWidth(), th = (float) tail.getHeight();
        for (int j = 0; j <= 4; ++j)
        {
            const float t = j / 4.f;
            g.setColour (white.withAlpha (0.12f));
            g.drawVerticalLine ((int) (tx+tw*t), ty, ty+th);
            g.drawHorizontalLine ((int) (ty+th*t), tx, tx+tw);
            for (auto r : { wave, tail })
            {
                const int x = r.getX() + (r.getWidth()-54)*j/4;
                text (juce::String ((r == wave ? ir.duration : seconds)*t, 2) + " s",
                      { x, r.getBottom(), 54, large ? 22 : 15 }, 11, white.withAlpha (0.8f),
                      j == 4 ? juce::Justification::centredRight : juce::Justification::centredLeft);
            }
        }
        // El historial espectral lleva su propia escala de frecuencia, de graves a agudos.
        for (size_t j = 0; j < history.size(); j += large ? 1 : 3)
        {
            auto& frame = history[j];
            if (*std::max_element (frame.begin(), frame.end()) < 0.001f) continue;
            const float depth = (float) j / (history.size()-1);
            juce::Path path;
            for (size_t i = 0; i < frame.size(); ++i)
            {
                const float x = tx + tw * (float) i / (frame.size()-1);
                const float y = ty + th * (0.66f + 0.34f*depth - frame[i]*0.64f);
                if (i == 0) path.startNewSubPath (x,y); else path.lineTo (x,y);
            }
            g.setColour (copper.withAlpha (0.06f+0.57f*depth));
            g.strokePath (path, juce::PathStrokeType (0.95f));
        }
        const float rt = val (4);
        const auto curveY = [&] (float time) { return ty+th*(0.05f+0.88f*(1.f-std::exp (-1.35f*time/rt))); };
        juce::Path curve;
        curve.startNewSubPath (tx, curveY (0));
        for (int i = 1; i <= 160; ++i) curve.lineTo (tx+tw*i/160.f, curveY (seconds*i/160.f));
        g.setColour (white);
        g.strokePath (curve, juce::PathStrokeType (1.8f));
        g.fillEllipse (tx+tw*rt/seconds-5, curveY (rt)-5, 10, 10);
        if (large)
            text (txt ("Espectro  50 Hz — 20 kHz"), { tail.getX()+6, tail.getBottom()-23, 205, 20 }, 11, white);
        for (int c = 0; c < 2; ++c)
        {
            auto r = meter.withWidth (meter.getWidth()/2).translated (c*meter.getWidth()/2, 0).reduced (3, 0);
            text (c ? "R" : "L", r.removeFromTop (18), 11, white, juce::Justification::centred);
            const float db = juce::Decibels::gainToDecibels (levels[c], -60.f);
            for (int j = 0; j < 30; ++j)
            {
                g.setColour (db > j*2-60 ? (j >= 27 ? copper : white) : white.withAlpha (0.12f));
                g.fillRect (r.getX(), r.getBottom()-(j+1)*r.getHeight()/30, r.getWidth(), std::max (1,r.getHeight()/30-1));
            }
        }
    }
};

struct EstuarioWindow final : juce::DocumentWindow
{
    te::Plugin::Ptr keep;
    EstuarioWindow (AudioEngine& audio, fx::Effect& e)
        : DocumentWindow ("Estuario  /  Valley S", pearl, closeButton | maximiseButton), keep (&e)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new EstuarioView (audio, e, true), false);
        setResizable (true, true);
        setResizeLimits (840, 500, 3000, 1800);
        auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
        const auto bounds = display ? display->userArea : juce::Rectangle<int> (1280,800);
        centreWithSize (juce::jlimit (840, 1160, bounds.getWidth()-52), juce::jlimit (500, 680, bounds.getHeight()-70));
    }
    ~EstuarioWindow() override { clearContentComponent(); }
    void closeButtonPressed() override { setVisible (false); }
};
