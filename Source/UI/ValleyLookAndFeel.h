#pragma once
#include "UI/ShellColours.h"

#include "Common.h"
#include "BinaryData.h"

namespace valley
{
    /**
        Aspecto visual de Valley S: superficies de carbón, acentos según el contexto,
        Inter para la interfaz y JetBrains Mono para los valores numéricos.
    */
    class ValleyLookAndFeel  : public juce::LookAndFeel_V4
    {
        struct Ink
        {
            bool shell;
            juce::Colour accent = shell ? ShellColours::accent : Colours::accent;
            juce::Colour background = shell ? ShellColours::background : Colours::background;
            juce::Colour chrome = shell ? ShellColours::chrome : Colours::chrome;
            juce::Colour line = shell ? ShellColours::line : Colours::line;
            juce::Colour meterDark = shell ? ShellColours::meterDark : Colours::meterDark;
            juce::Colour outline = shell ? ShellColours::outline : Colours::outline;
            juce::Colour panel = shell ? ShellColours::panel : Colours::panel;
            juce::Colour panelHi = shell ? ShellColours::panelHi : Colours::panelHi;
            juce::Colour panelLight = shell ? ShellColours::panelLight : Colours::panelLight;
            juce::Colour text = shell ? ShellColours::text : Colours::text;
            juce::Colour textDim = shell ? ShellColours::textDim : Colours::textDim;
            juce::Colour textFaint = shell ? ShellColours::textFaint : Colours::textFaint;
        };
        const Ink ink;
    public:
        explicit ValleyLookAndFeel (bool shell = false) : ink { shell }
        {
            using namespace juce;

            regular  = Typeface::createSystemTypefaceFor (BinaryData::InterRegular_ttf, BinaryData::InterRegular_ttfSize);
            semibold = Typeface::createSystemTypefaceFor (BinaryData::InterSemiBold_ttf, BinaryData::InterSemiBold_ttfSize);
            mono     = Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoRegular_ttf, BinaryData::JetBrainsMonoRegular_ttfSize);

            setColourScheme ({ ink.background, ink.panel, ink.panelLight,
                               ink.outline, ink.text, ink.accent,
                               ink.background, ink.accent, ink.text });

            setColour (ResizableWindow::backgroundColourId,     ink.background);
            setColour (DocumentWindow::textColourId,            ink.text);
            setColour (TextButton::buttonColourId,              ink.panelLight);
            setColour (TextButton::buttonOnColourId,            ink.accent);
            setColour (TextButton::textColourOffId,             ink.textDim);
            setColour (TextButton::textColourOnId,              ink.background);
            setColour (Label::textColourId,                     ink.text);
            setColour (Slider::thumbColourId,                   ink.text);
            setColour (Slider::trackColourId,                   ink.textFaint);
            setColour (Slider::backgroundColourId,              ink.outline);
            setColour (Slider::rotarySliderFillColourId,        ink.accent);
            setColour (Slider::rotarySliderOutlineColourId,     ink.outline);
            setColour (Slider::textBoxTextColourId,             ink.text);
            setColour (Slider::textBoxOutlineColourId,          ink.line);
            setColour (Slider::textBoxBackgroundColourId,       ink.background);
            setColour (Slider::textBoxHighlightColourId,        ink.accent.withAlpha (0.35f));
            setColour (ComboBox::backgroundColourId,            ink.panelLight);
            setColour (ComboBox::outlineColourId,               ink.line);
            setColour (ComboBox::textColourId,                  ink.text);
            setColour (ComboBox::arrowColourId,                 ink.textFaint);
            setColour (PopupMenu::backgroundColourId,           ink.panelLight);
            setColour (PopupMenu::textColourId,                 ink.text);
            setColour (PopupMenu::headerTextColourId,           ink.textFaint);
            setColour (PopupMenu::highlightedBackgroundColourId, ink.accent.withAlpha (0.18f));
            setColour (PopupMenu::highlightedTextColourId,      ink.text);
            setColour (TextEditor::backgroundColourId,          ink.background);
            setColour (TextEditor::outlineColourId,             ink.outline);
            setColour (TextEditor::focusedOutlineColourId,      ink.accent.withAlpha (0.7f));
            setColour (TextEditor::textColourId,                ink.text);
            setColour (TextEditor::highlightColourId,           ink.accent.withAlpha (0.35f));
            setColour (CaretComponent::caretColourId,           ink.accent);
            setColour (ToggleButton::textColourId,              ink.text);
            setColour (ToggleButton::tickColourId,              ink.accent);
            setColour (ToggleButton::tickDisabledColourId,      ink.outline);
            setColour (ScrollBar::thumbColourId,                ink.outline);
            setColour (ScrollBar::backgroundColourId,           ink.panel);
            setColour (ListBox::backgroundColourId,             ink.panel);
            setColour (ListBox::outlineColourId,                ink.line);
            setColour (TooltipWindow::backgroundColourId,       ink.panelHi);
            setColour (TooltipWindow::textColourId,             ink.text);
            setColour (TooltipWindow::outlineColourId,          ink.outline);
            setColour (AlertWindow::backgroundColourId,         ink.panel);
            setColour (AlertWindow::textColourId,               ink.text);
            setColour (AlertWindow::outlineColourId,            ink.outline);
            setColour (TableHeaderComponent::backgroundColourId, ink.panelLight);
            setColour (TableHeaderComponent::textColourId,      ink.textDim);
            setColour (TableHeaderComponent::outlineColourId,   ink.line);
            setColour (MidiKeyboardComponent::whiteNoteColourId,       Colour (0xffd9dde2));
            setColour (MidiKeyboardComponent::blackNoteColourId,       Colour (0xff15181c));
            setColour (MidiKeyboardComponent::keySeparatorLineColourId, Colour (0xff6b7480));
            setColour (MidiKeyboardComponent::keyDownOverlayColourId,  ink.accent.withAlpha (0.8f));
            setColour (MidiKeyboardComponent::mouseOverKeyOverlayColourId, ink.accent.withAlpha (0.25f));
            setColour (MidiKeyboardComponent::shadowColourId,          ink.background.withAlpha (0.3f));
            setColour (MidiKeyboardComponent::upDownButtonBackgroundColourId, ink.panelLight);
            setColour (MidiKeyboardComponent::upDownButtonArrowColourId, ink.textDim);
        }

        //==============================================================================
        juce::Typeface::Ptr getTypefaceForFont (const juce::Font& f) override
        {
            const auto name = f.getTypefaceName();

            if (name == "JetBrains Mono" || name == juce::Font::getDefaultMonospacedFontName())
                return mono;

            if (name == juce::Font::getDefaultSansSerifFontName() || name == "Inter" || name == "<Sans-Serif>")
                return f.isBold() ? semibold : regular;

            return juce::LookAndFeel_V4::getTypefaceForFont (f);
        }

        //==============================================================================
        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base,
                                   bool highlighted, bool down) override
        {
            auto r = b.getLocalBounds().toFloat().reduced (0.5f);
            const bool on = b.getToggleState();

            // Pestañas: sin caja, solo un subrayado ámbar en la activa
            if (b.getProperties()["valleyTab"])
            {
                if (highlighted && ! on)
                {
                    g.setColour (ink.panelHi.withAlpha (0.6f));
                    g.fillRoundedRectangle (r.withTrimmedBottom (2.0f), 3.0f);
                }

                if (on)
                {
                    g.setColour (ink.accent);
                    g.fillRect (r.getX() + 4.0f, r.getBottom() - 2.0f, r.getWidth() - 8.0f, 2.0f);
                }

                return;
            }

            auto fill = on ? b.findColour (juce::TextButton::buttonOnColourId) : base;

            if (! on && base == ink.panelLight)
                fill = ink.panelLight.withAlpha (0.0f);   // botones planos: solo el borde

            if (down)               fill = (on ? fill.brighter (0.1f) : ink.panelHi);
            else if (highlighted)   fill = (on ? fill.brighter (0.05f) : ink.panelHi.withAlpha (0.8f));

            g.setColour (fill);
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (on ? fill : ink.outline);
            g.drawRoundedRectangle (r, 4.0f, 1.0f);
        }

        juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override
        {
            return juce::Font (Fonts::ui (juce::jmin (12.0f, buttonHeight * 0.55f)));
        }

        void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
        {
            const bool on = b.getToggleState();
            auto c = b.findColour (on ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId);

            if (b.getProperties()["valleyTab"])
                c = on ? ink.text : ink.textDim;

            if (! b.isEnabled())
                c = c.withMultipliedAlpha (0.45f);

            g.setColour (c);
            g.setFont (getTextButtonFont (b, b.getHeight()));
            g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (6, 0), juce::Justification::centred, 1, 0.8f);
        }

        //==============================================================================
        void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
        {
            auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
            g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (box.hasKeyboardFocus (true) ? ink.outline.brighter (0.2f) : box.findColour (juce::ComboBox::outlineColourId));
            g.drawRoundedRectangle (r, 4.0f, 1.0f);

            juce::Path p;
            const float cx = (float) w - 11.0f, cy = h * 0.5f;
            p.startNewSubPath (cx - 3.5f, cy - 1.5f);
            p.lineTo (cx, cy + 2.0f);
            p.lineTo (cx + 3.5f, cy - 1.5f);
            g.setColour (box.findColour (juce::ComboBox::arrowColourId));
            g.strokePath (p, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        juce::Font getComboBoxFont (juce::ComboBox&) override        { return juce::Font (Fonts::ui (12.0f)); }
        juce::Font getPopupMenuFont() override                        { return juce::Font (Fonts::ui (12.5f)); }
        juce::Font getLabelFont (juce::Label& l) override             { return l.getFont(); }

        void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
        {
            label.setBounds (2, 1, box.getWidth() - 22, box.getHeight() - 2);
            label.setFont (getComboBoxFont (box));
        }

        void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
        {
            g.fillAll (ink.panelLight);
            g.setColour (ink.outline);
            g.drawRect (0, 0, w, h, 1);
        }

        void drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                                bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& fullText,
                                const juce::String& shortcut, const juce::Drawable* icon, const juce::Colour* textColour) override
        {
            using namespace juce;
            // «Texto\tAtajo»: el atajo va a la derecha
            const auto text = fullText.upToFirstOccurrenceOf ("\t", false, false);
            const auto shortcutKeyText = shortcut.isNotEmpty() ? shortcut : fullText.fromFirstOccurrenceOf ("\t", false, false);

            if (isSeparator)
            {
                g.setColour (ink.line);
                g.fillRect (area.reduced (8, 0).withHeight (1).withY (area.getCentreY()));
                return;
            }

            auto r = area.reduced (3, 1);

            if (isHighlighted && isActive)
            {
                g.setColour (ink.accent.withAlpha (0.16f));
                g.fillRoundedRectangle (r.toFloat(), 3.0f);
            }

            auto c = textColour != nullptr ? *textColour : ink.text;
            g.setColour (isActive ? c : ink.textFaint);
            g.setFont (getPopupMenuFont());

            auto textArea = r.reduced (8, 0);
            auto tickArea = textArea.removeFromLeft (16);

            if (isTicked)
            {
                Path t;
                auto tb = tickArea.toFloat().withSizeKeepingCentre (9.0f, 9.0f);
                t.startNewSubPath (tb.getX(), tb.getCentreY());
                t.lineTo (tb.getX() + 3.5f, tb.getBottom() - 1.0f);
                t.lineTo (tb.getRight(), tb.getY() + 1.0f);
                g.setColour (ink.accent);
                g.strokePath (t, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
                g.setColour (isActive ? c : ink.textFaint);
            }

            if (icon != nullptr)
                icon->drawWithin (g, tickArea.toFloat().withSizeKeepingCentre (12.0f, 12.0f).translated (-2.0f, 0.0f), RectanglePlacement::centred, 1.0f);

            if (hasSubMenu)
            {
                Path a;
                const float x = (float) textArea.getRight() - 4.0f, y = (float) textArea.getCentreY();
                a.startNewSubPath (x - 3.0f, y - 4.0f);
                a.lineTo (x + 1.0f, y);
                a.lineTo (x - 3.0f, y + 4.0f);
                g.strokePath (a, PathStrokeType (1.4f, PathStrokeType::curved, PathStrokeType::rounded));
                textArea.removeFromRight (12);
            }

            if (shortcutKeyText.isNotEmpty())
            {
                g.setColour (ink.textFaint);
                g.setFont (Font (Fonts::ui (11.0f)));
                g.drawText (shortcutKeyText, textArea, Justification::centredRight, true);
                g.setColour (isActive ? c : ink.textFaint);
                g.setFont (getPopupMenuFont());
            }

            g.drawFittedText (text, textArea, Justification::centredLeft, 1);
        }

        void drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& name) override
        {
            g.setFont (juce::Font (Fonts::ui (10.0f, true)));
            g.setColour (ink.textFaint);
            g.drawFittedText (name.toUpperCase(), area.reduced (12, 0), juce::Justification::bottomLeft, 1);
        }

        void getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int standardMenuItemHeight, int& w, int& h) override
        {
            if (isSeparator)
            {
                w = 50; h = 9;
                return;
            }

            juce::GlyphArrangement ga;
            ga.addLineOfText (getPopupMenuFont(), text.replace ("\t", "      "), 0.0f, 0.0f);
            w = (int) ga.getBoundingBox (0, -1, true).getWidth() + 56;
            h = standardMenuItemHeight > 0 ? standardMenuItemHeight : 24;
        }

        //==============================================================================
        // Menú principal (barra de menús)
        void drawMenuBarBackground (juce::Graphics& g, int w, int h, bool, juce::MenuBarComponent&) override
        {
            g.fillAll (ink.chrome);
            g.setColour (ink.line);
            g.fillRect (0, h - 1, w, 1);
        }

        juce::Font getMenuBarFont (juce::MenuBarComponent&, int, const juce::String&) override   { return juce::Font (Fonts::ui (12.0f)); }
        int getMenuBarItemWidth (juce::MenuBarComponent& m, int index, const juce::String& text) override
        {
            juce::GlyphArrangement ga;
            ga.addLineOfText (getMenuBarFont (m, index, text), text, 0.0f, 0.0f);
            return (int) ga.getBoundingBox (0, -1, true).getWidth() + 18;
        }

        void drawMenuBarItem (juce::Graphics& g, int w, int h, int, const juce::String& text, bool isMouseOver, bool isMenuOpen,
                              bool, juce::MenuBarComponent& m) override
        {
            if (isMenuOpen || isMouseOver)
            {
                g.setColour (ink.panelHi);
                g.fillRoundedRectangle (juce::Rectangle<float> (1.0f, 3.0f, w - 2.0f, h - 6.0f), 3.0f);
            }

            g.setColour (isMenuOpen ? ink.text : ink.textDim);
            g.setFont (getMenuBarFont (m, 0, text));
            g.drawFittedText (text, 0, 0, w, h, juce::Justification::centred, 1);
        }

        //==============================================================================
        /** Mando rotatorio: arco de 270°, valor en color, centro y aguja (bipolar si el rango es simétrico). */
        void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                               float startAngle, float endAngle, juce::Slider& s) override
        {
            using namespace juce;
            auto bounds = Rectangle<int> (x, y, w, h).toFloat().reduced (2.0f);
            auto radius = jmin (bounds.getWidth(), bounds.getHeight()) / 2.0f;
            auto centre = bounds.getCentre();
            auto angle  = startAngle + pos * (endAngle - startAngle);
            const float lineW = jlimit (2.0f, 3.0f, radius * 0.14f);
            const float arcR = radius - lineW * 0.5f;
            const bool bipolar = s.getMinimum() < 0.0 && std::abs (s.getMinimum() + s.getMaximum()) < 1.0e-6;
            const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;

            Path bg;
            bg.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
            g.setColour (ink.outline);
            g.strokePath (bg, PathStrokeType (lineW, PathStrokeType::curved, PathStrokeType::rounded));

            if (std::abs (angle - from) > 0.01f)
            {
                Path fg;
                fg.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, jmin (from, angle), jmax (from, angle), true);
                g.setColour (s.isEnabled() ? s.findColour (Slider::rotarySliderFillColourId) : ink.textFaint);
                g.strokePath (fg, PathStrokeType (lineW, PathStrokeType::curved, PathStrokeType::rounded));
            }

            const float inner = arcR - lineW - 1.5f;
            g.setColour (ink.panelHi);
            g.fillEllipse (centre.x - inner, centre.y - inner, inner * 2.0f, inner * 2.0f);

            g.setColour (ink.text);
            auto tip = centre.getPointOnCircumference (inner * 0.92f, angle);
            auto base = centre.getPointOnCircumference (inner * 0.25f, angle);
            g.drawLine ({ base, tip }, 1.6f);
        }

        /** Deslizadores: horizontal fino con asa rectangular; vertical tipo fader de mesa. */
        void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos, float, float,
                               juce::Slider::SliderStyle style, juce::Slider& s) override
        {
            using namespace juce;

            if (style == Slider::LinearVertical)
            {
                const float cx = x + w * 0.5f;
                g.setColour (ink.meterDark);
                g.fillRoundedRectangle (cx - 3.0f, (float) y, 6.0f, (float) h, 3.0f);

                // Marca de 0 dB si el rango la contiene
                if (s.getMinimum() < 0.0 && s.getMaximum() > 0.0)
                {
                    const float zy = (float) s.getPositionOfValue (0.0);
                    g.setColour (ink.outline);
                    g.fillRect (cx - 9.0f, zy, 18.0f, 1.0f);
                }

                auto cap = Rectangle<float> (cx - 12.0f, sliderPos - 5.0f, 24.0f, 10.0f);
                g.setColour (s.isEnabled() ? ink.text : ink.textFaint);
                g.fillRoundedRectangle (cap, 2.0f);
                g.setColour (ink.background);
                g.fillRect (cap.getX() + 3.0f, sliderPos - 0.5f, cap.getWidth() - 6.0f, 1.0f);
                return;
            }

            if (style == Slider::LinearHorizontal || style == Slider::LinearBar)
            {
                const float cy = y + h * 0.5f;
                g.setColour (ink.outline);
                g.fillRoundedRectangle ((float) x, cy - 1.5f, (float) w, 3.0f, 1.5f);
                g.setColour (s.findColour (Slider::trackColourId));
                g.fillRoundedRectangle ((float) x, cy - 1.5f, jmax (0.0f, sliderPos - x), 3.0f, 1.5f);
                g.setColour (s.isEnabled() ? s.findColour (Slider::thumbColourId) : ink.textFaint);
                g.fillRoundedRectangle (sliderPos - 4.0f, cy - 5.0f, 8.0f, 10.0f, 2.0f);
                return;
            }

            LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sliderPos, 0, 0, style, s);
        }

        juce::Label* createSliderTextBox (juce::Slider& s) override
        {
            auto* l = LookAndFeel_V4::createSliderTextBox (s);
            l->setFont (juce::Font (Fonts::mono (11.0f)));
            l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
            l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
            return l;
        }

        juce::Slider::SliderLayout getSliderLayout (juce::Slider& s) override
        {
            return LookAndFeel_V4::getSliderLayout (s);
        }

        //==============================================================================
        void drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                            int thumbPos, int thumbSize, bool over, bool down) override
        {
            g.setColour (ink.panel);
            g.fillRect (x, y, w, h);

            auto thumb = vertical ? juce::Rectangle<int> (x, thumbPos, w, thumbSize) : juce::Rectangle<int> (thumbPos, y, thumbSize, h);
            g.setColour (down ? ink.textFaint : over ? ink.outline.brighter (0.25f) : ink.outline);
            g.fillRoundedRectangle (thumb.toFloat().reduced (2.0f), 2.5f);
        }

        int getDefaultScrollbarWidth() override   { return 10; }

        void drawTickBox (juce::Graphics& g, juce::Component& c, float x, float y, float w, float h, bool ticked,
                          bool isEnabled, bool, bool) override
        {
            auto r = juce::Rectangle<float> (x, y, w, h).reduced (1.0f);
            g.setColour (ticked ? ink.accent : ink.panelLight);
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (ticked ? ink.accent : ink.outline);
            g.drawRoundedRectangle (r, 3.0f, 1.0f);

            if (ticked)
            {
                juce::Path t;
                t.startNewSubPath (r.getX() + r.getWidth() * 0.25f, r.getCentreY());
                t.lineTo (r.getX() + r.getWidth() * 0.43f, r.getBottom() - r.getHeight() * 0.27f);
                t.lineTo (r.getRight() - r.getWidth() * 0.22f, r.getY() + r.getHeight() * 0.28f);
                g.setColour (ink.background);
                g.strokePath (t, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }

            juce::ignoreUnused (c, isEnabled);
        }

        void drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h) override
        {
            g.fillAll (ink.panelHi);
            g.setColour (ink.outline);
            g.drawRect (0, 0, w, h, 1);
            g.setColour (ink.text);
            g.setFont (juce::Font (Fonts::ui (11.5f)));
            g.drawFittedText (text, juce::Rectangle<int> (w, h).reduced (8, 4), juce::Justification::centredLeft, 6);
        }

        juce::Rectangle<int> getTooltipBounds (const juce::String& text, juce::Point<int> pos, juce::Rectangle<int> parent) override
        {
            juce::GlyphArrangement ga;
            ga.addLineOfText (juce::Font (Fonts::ui (11.5f)), text, 0.0f, 0.0f);
            const int w = juce::jmin (380, (int) ga.getBoundingBox (0, -1, true).getWidth() + 18);
            const int lines = juce::jmax (1, (int) std::ceil ((ga.getBoundingBox (0, -1, true).getWidth() + 18) / 380.0f));
            const int h = 10 + lines * 15;
            return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 12,
                                         pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 6, w, h).constrainedWithin (parent);
        }

        void fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor& te) override
        {
            g.setColour (te.findColour (juce::TextEditor::backgroundColourId));
            g.fillRoundedRectangle (juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h), 4.0f);
        }

        void drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& te) override
        {
            g.setColour (te.hasKeyboardFocus (true) ? te.findColour (juce::TextEditor::focusedOutlineColourId)
                                                    : te.findColour (juce::TextEditor::outlineColourId));
            g.drawRoundedRectangle (juce::Rectangle<float> (0.5f, 0.5f, w - 1.0f, h - 1.0f), 4.0f, 1.0f);
        }

        juce::Typeface::Ptr regular, semibold, mono;
    };
}
