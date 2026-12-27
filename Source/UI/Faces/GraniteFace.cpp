// La cara de Granite: la muestra con sus granos, los moduladores y la matriz, sobre granito.
#include "Panel.h"
#include "BinaryData.h"
#include "Engine/Granite/Granite.h"
#include "UI/AudioDrop.h"

namespace valley::faces
{
namespace
{
    using namespace granite;

    const juce::Colour amber { 0xfff0b878 }, frost { 0xffa9cbd6 }, chalk { 0xffeeece8 }, inkDark { 0xff0f0f10 }, lampBright { 0xfffff0d8 }, lampDeep { 0xffd98f3a };
    const char* const sourceTitles[] = { "Key", "Vel", "Note PB", "Slide", "Press", "Env1", "Env2", "LFO", "Rand" };
    const char* const mainTitles[] = { "Position", "Scan", "Grain Size", "Shape", "Variation", "Transpose", "Spread", "LFO Freq", "LFO Amt", "Flt Freq", "Volume" };
    const juce::Identifier viewKey { "graniteView" }, mainKey { "graniteMain" }, autoKey { "graniteAuto" };

    enum View { sampleView, modView, matrixView };

    /** Un texto que se pulsa. */
    struct Act final  : juce::Component, juce::SettableTooltipClient
    {
        void paint (juce::Graphics& g) override                     { if (draw) draw (g, *this, isMouseOver()); }
        void mouseEnter (const juce::MouseEvent&) override          { repaint(); }
        void mouseExit (const juce::MouseEvent&) override           { repaint(); }
        void mouseDown (const juce::MouseEvent& e) override         { if (press && enabled && ! e.mods.isPopupMenu()) press(); }
        std::function<void (juce::Graphics&, Act&, bool over)> draw;
        std::function<void()> press;
        bool enabled = true;
    };

    /** Un selector que enseña lo elegido y abre su lista. */
    struct Menu final  : Picker
    {
        using Picker::Picker;
        std::function<void (juce::Graphics&, Menu&)> painter;
        void paint (juce::Graphics& g) override         { if (painter) painter (g, *this); }
        void mouseMove (const juce::MouseEvent&) override       { if (std::exchange (hover, 0) != 0) repaint(); }
        void mouseDown (const juce::MouseEvent&) override
        {
            juce::PopupMenu m;
            for (int i = 0; i < numChoices(); ++i) m.addItem (i + 1, link.spec().choices[i], true, i == link.choice());
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (*this), [safe = juce::Component::SafePointer<Menu> (this)] (int r)
            {
                if (r > 0 && safe != nullptr) { safe->link.set ((float) (r - 1)); safe->repaint(); }
            });
        }
    };

    /** El valor, corto: sin ceros que no dicen nada. */
    juce::String brief (const fx::ParamSpec& s, float x)
    {
        const auto minus = juce::String::charToString ((juce::juce_wchar) 0x2212);
        const auto number = [&] (float value, int places)
        {
            auto t = juce::String (std::abs (value), places).replaceCharacter ('.', ',');
            if (places > 0) t = t.trimCharactersAtEnd ("0").trimCharactersAtEnd (",");
            return (value < 0 && t != "0" ? minus : juce::String()) + t;
        };
        switch (s.unit)
        {
            case fx::Unit::amount:
            case fx::Unit::count:       return number (std::round (x), 0);
            case fx::Unit::semitones:   return number (x, 2) + " st";
            case fx::Unit::dB:          return x <= -59.9f ? minus + juce::String::charToString ((juce::juce_wchar) 0x221e) + " dB" : number (x, 1) + " dB";
            case fx::Unit::ms:          if (x < 100.0f) return number (x, x < 10.0f ? 1 : 0) + " ms"; return fx::Effect::format (s, x).replaceCharacter ('.', ',');
            case fx::Unit::toggle:      return x >= 0.5f ? txt ("sí") : juce::String ("no");
            default:                    return fx::Effect::format (s, x).replaceCharacter ('.', ',').replaceCharacter ('-', (juce::juce_wchar) 0x2212);
        }
    }
}

class GraniteFace final  : public PanelFace, public AudioDropTarget, public juce::FileDragAndDropTarget
{
    /** Cómo se escribe un valor: en la tira, en una lista o en la matriz. */
    enum class Style { strip, listed, cell };

    //==============================================================================
    /** La onda: un clic pone Position; la rueda acerca. */
    struct WaveArea final  : juce::Component, juce::SettableTooltipClient
    {
        explicit WaveArea (GraniteFace& f)  : face (f)
        {
            setName ("Pantalla");
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
            setTooltip (txt ("Pulsa o arrastra: Position. Rueda: acercar. También puedes soltar aquí un clip o un archivo de audio"));
        }
        ~WaveArea() override                                        { if (link) link->end(); }
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) { face.sampleMenu(); return; }
            link = std::make_unique<Link> (face.audio, face.effect, position);
            link->begin();
            face.select (position, false);
            mouseDrag (e);
        }
        void mouseDrag (const juce::MouseEvent& e) override         { if (link) link->move (100.0f * face.placeAt ((float) getX() + e.position.x)); }
        void mouseUp (const juce::MouseEvent&) override             { if (link) link->end(); link.reset(); }
        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            face.zoom (w.deltaY > 0 ? 0.8f : 1.25f, face.placeAt ((float) getX() + e.position.x));
        }
        GraniteFace& face;
        std::unique_ptr<Link> link;
    };

public:
    GraniteFace (AudioEngine& a, fx::Effect& e)
        : PanelFace (a, e, { "Ebrima", "Regular", "Bold", 14.5f, chalk, amber, inkDark, juce::Colour (0x24ffffff), amber, juce::Colour (0xfff6f3ec), 40.0f },
                     { 36.0f, 36.0f, 37.0f, 360.0f, -30.0f, 1.2f, 0.5f, 900.0f },
                     BinaryData::mando_mate_png, BinaryData::mando_mate_pngSize, { 1080, 930 }, {}),
          plugin (dynamic_cast<Granite&> (e)), waveArea (*this)
    {
        shine = 0.035f;
        scene.setVisible (false);
        const auto& state = plugin.state;
        view = juce::jlimit (0, 2, (int) state.getProperty (viewKey, 0));
        chosen = juce::jlimit (0, numMains - 1, (int) state.getProperty (mainKey, (int) grainSize));
        follow = state.getProperty (autoKey, true);

        // Los once mandos; LFO Freq cambia de papel con su modo
        for (int m = 0; m < numMains; ++m) mains[m] = &mainDial (m, m, mainTitles[m]);
        for (int m : { (int) shape, (int) volume }) mains[m]->words = [this, m] (float x) { return brief (effect.getSpecs()[(size_t) m], x); };
        mains[transpose]->words = [this] (float x) { return brief (effect.getSpecs()[transpose], x) + " st"; };
        rates[0] = mains[lfoFreq];
        rates[1] = &mainDial (lfoNote, lfoFreq, "LFO Note");
        rates[2] = &mainDial (lfoRatio, lfoFreq, "LFO Ratio");

        // Los moduladores y lo propio de cada mando
        for (int m = 0; m < numMains; ++m)
            for (int s = 0; s < numSources; ++s)
                if (const int i = modIndex (m, s); i >= 0)
                {
                    if (m == scan && s == key) toggle (i, "Key"); else field (i, sourceTitles[s]);
                    byName[i]->setTitle (juce::String (mainTitles[m]) + " " + sourceTitles[s]);
                    dynamic_cast<juce::SettableTooltipClient*> (byName[i])->setTooltip (modTip (m, s));
                }
        for (auto [i, name] : { std::pair { (int) posVariation, "Var. Pos" }, { (int) scanDistance, "Distance" }, { (int) density, "Density" }, { (int) reverse, "Reverse" }, { (int) sizeVariation, "Var. Grain" }, { (int) tune, "Tune" },
                                { (int) pitchVariation, "Var. Tr" }, { (int) volumeVariation, "Var. Vol" }, { (int) lfoQuant, "Quant" }, { (int) env1Key, "Key" }, { (int) env1A, "A" }, { (int) env1D, "D" }, { (int) env1S, "S" }, { (int) env1R, "R" },
                                { (int) env2Key, "Key" }, { (int) env2A, "A" }, { (int) env2D, "D" }, { (int) env2S, "S" }, { (int) env2R, "R" }, { (int) lfoPhase, "Phase" }, { (int) lfoStereo, "Stereo" }, { (int) fltRes, "Res" }, { (int) fltWidth, "Width" }, { (int) glide, "Glide" } })
            field (i, name);
        toggle (scanLoop, "Loop");
        toggle (lfoModWheel, "Mod Wheel");
        for (int i : { (int) env1Key, (int) env1A, (int) env1D, (int) env1S, (int) env1R }) byName[i]->setTitle ("Env 1 " + byName[i]->getName());
        for (int i : { (int) env2Key, (int) env2A, (int) env2D, (int) env2S, (int) env2R }) byName[i]->setTitle ("Env 2 " + byName[i]->getName());
        dynamic_cast<Dial*> (byName[glide])->setTooltip (txt ("En Mono, lo que tarda en llegar a la siguiente nota ligada, con todas sus modulaciones"));

        // Selectores
        auto& mode = picker (grainMode, "Grain Mode");
        mode.setTooltip (txt ("Classic: dos granos que se cruzan. Loop: un bucle con fundido, como un sampler. Cloud: hasta 20 granos sueltos por lado"));
        mode.cell = [&mode] (int i) { const float h = (float) mode.getHeight() / 3.0f; return juce::Rectangle<float> (0, h * (float) i, (float) mode.getWidth(), h); };
        mode.draw = [this] (juce::Graphics& g, int i, juce::Rectangle<float> r, bool on, bool over) { drawMode (g, i, r, on, over); };
        lampSwitch (picker (mono, "Mono"), look, "Mono", lampBright, lampDeep, 13.0f);
        lampSwitch (picker (hold, "Hold"), look, "Hold", lampBright, lampDeep, 13.0f);
        lampSwitch (picker (fltOn, "Filter"), look, "Filter", lampBright, lampDeep, 12.5f);
        for (auto* p : pickers)
            for (int i : { (int) mono, (int) hold, (int) fltOn }) if (p->link.index == i) byName[i] = p;
        byName[grainMode] = &mode;
        dynamic_cast<Picker*> (byName[hold])->setTooltip (txt ("Las notas siguen al soltarlas, hasta que toques otra"));

        const auto options = [this] (int index, const char* name, juce::StringArray items)
        {
            auto& p = picker (index, name);
            p.cell = [&p, items] (int i) { const float w = (float) p.getWidth() / (float) items.size(); return juce::Rectangle<float> (w * (float) i, 0, w, (float) p.getHeight()); };
            p.draw = [this, items] (juce::Graphics& g, int i, juce::Rectangle<float> r, bool on, bool over)
            {
                write (g, items[i], { r.getCentreX(), r.getCentreY() + 4.3f }, look.words (12.0f, on), on ? amber : look.ink.withAlpha (over ? 0.8f : 0.42f), juce::Justification::horizontallyCentred);
            };
            byName[index] = &p;
        };
        options (lfoMode, "LFO Mode", { "Hz", "Nota", "Ratio" });
        options (lfoPhaseMode, "LFO Phase Mode", { "Free", "Phase" });
        dynamic_cast<Picker*> (byName[lfoPhaseMode])->setTooltip (txt ("Free: cada nota empieza el LFO por donde caiga. Phase: siempre en la misma fase"));
        list (granite::lfoShape, "LFO Shape", "Shape");
        list (fltType, "Flt Type", {});

        // Arrastrar en los dibujos
        for (int e2 = 0; e2 < 2; ++e2)
        {
            auto& d = envelopes[e2];
            d = std::make_unique<DragArea> (a, e, e2 == 0 ? "Env 1" : "Env 2", txt ("Arrastra los puntos: ataque, caída y nivel, y salida"));
            d->axes = [this, e2] (juce::Point<float> p)
            {
                const int first = e2 == 0 ? env1A : env2A;
                const auto pt = envelopePoints (e2);
                const auto at = p + envelopes[e2]->getPosition().toFloat();
                int best = 0;
                for (int i = 1; i < 3; ++i) if (std::abs (pt[(size_t) i].x - at.x) < std::abs (pt[(size_t) best].x - at.x)) best = i;
                if (best == 1) return std::pair { DragArea::Axis { first + 1, 1.0f / 160.0f }, DragArea::Axis { first + 2, 1.0f / 80.0f } };
                return std::pair { DragArea::Axis { best == 0 ? first : first + 3, 1.0f / 160.0f }, DragArea::Axis {} };
            };
            addAndMakeVisible (*d);
        }
        filterArea = std::make_unique<DragArea> (a, e, "Filter", txt ("Arrastra: a los lados, Flt Freq; arriba y abajo, Res"));
        filterArea->axes = [this] (juce::Point<float>) { return std::pair { DragArea::Axis { fltFreq, 0.0f, 10.0f / juce::jmax (40.0f, (float) filterArea->getWidth()) }, DragArea::Axis { fltRes, 1.0f / 120.0f } }; };
        addAndMakeVisible (*filterArea);

        // Vistas, muestra y captura
        const char* const views[] = { "Muestra", "Moduladores", "Matriz" };
        for (int i = 0; i < 3; ++i)
        {
            act (viewActs[i], views[i], [this, i] { show (i); });
            viewActs[i].draw = [this, i, name = juce::String (views[i])] (juce::Graphics& g, Act& b, bool over)
            {
                const auto r = b.getLocalBounds().toFloat();
                if (view == i) { g.setColour (juce::Colour (0xe60e0e0f)); g.fillRoundedRectangle (r, 4.0f); g.setColour (juce::Colour (0x14ffffff)); g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f); }
                write (g, name, { 8.0f, r.getCentreY() + 4.3f }, look.words (12.0f, view == i), view == i ? amber : look.ink.withAlpha (over ? 0.95f : 0.62f));
            };
        }
        act (autoAct, "Auto", [this] { follow = ! follow; plugin.state.setProperty (autoKey, follow, nullptr); autoAct.repaint(); });
        autoAct.setTooltip (txt ("Al coger un mando, enseña la vista que le toca"));
        autoAct.draw = [this] (juce::Graphics& g, Act& b, bool over)
        {
            const float y = (float) b.getHeight() * 0.5f;
            drawLamp (g, { 12.0f, y }, 4.0f, follow, lampBright, lampDeep);
            write (g, "Auto", { 24.0f, y + 4.3f }, look.words (12.0f), look.ink.withAlpha (over ? 0.95f : 0.62f));
        };

        words (nameAct, "Muestra", [this] { return plugin.isMissing() ? "Falta: " + plugin.getSampleName() : plugin.getCaptureState() == Granite::Capture::taken ? juce::String ("Captura sin guardar") : plugin.getSampleName(); }, [this] { sampleMenu(); }, true, juce::Justification::left);
        nameAct.draw = [this, before = nameAct.draw] (juce::Graphics& g, Act& a, bool over)
        {
            before (g, a, over);
            const auto sound = plugin.getSound();
            const auto name = plugin.getCaptureState() == Granite::Capture::taken ? juce::String ("Captura sin guardar") : plugin.getSampleName();
            const float at = widthOf (look.words (11.75f, true), name) + 9.0f;
            if (sound != nullptr && at < (float) a.getWidth() - 34.0f)
                write (g, juce::String (sound->seconds(), 1).replaceCharacter ('.', ',') + " s", { at, (float) a.getHeight() * 0.5f + 4.2f }, look.words (11.75f), look.ink.withAlpha (0.62f));
        };
        nameAct.setTooltip (txt ("Elegir un archivo o volver al sonido de fábrica. También puedes soltar un clip del arreglo encima"));
        words (captureAct, "Capturar", [] { return juce::String ("Capturar"); }, [this] { doCapture(); }, true);
        captureAct.setTooltip (txt ("Los últimos segundos de la fuente pasan a ser la muestra"));
        words (saveAct, "Guardar", [] { return juce::String ("Guardar"); }, [this] { juce::String error; if (! plugin.saveCapture (error)) audiodrop::showError ("Granite", error); refreshActs(); });
        saveAct.setTooltip (txt ("Deja la captura en el proyecto"));
        words (cancelAct, "Cancelar", [] { return juce::String ("Cancelar"); }, [this] { plugin.cancelCapture(); refreshActs(); });
        cancelAct.setTooltip (txt ("Descarta la captura y vuelve a la muestra de antes"));
        words (sourceAct, "Fuente", [this] { return "Fuente  " + sourceName(); }, [this] { sourceMenu(); });
        sourceAct.draw = [this, before = sourceAct.draw] (juce::Graphics& g, Act& a, bool over)
        {
            before (g, a, over);
            if (inputShare <= 0.0f) return;
            g.setColour (frost);
            g.fillRect (0.0f, (float) a.getHeight() - 1.6f, inputShare * juce::jmin (90.0f, (float) a.getWidth()), 1.4f);
        };
        sourceAct.setTooltip (txt ("De dónde se captura: otra pista (tal como suena, con sus efectos) o el propio Granite"));
        words (lengthAct, "Length", [this] { return "Length  " + juce::String (plugin.getCaptureSeconds()) + " s"; }, [this] { lengthMenu(); });
        words (zoomIn, "Acercar", [] { return juce::String ("+"); }, [this] { zoom (0.5f, v (position) * 0.01f); });
        words (zoomOut, "Alejar", [] { return juce::String::charToString ((juce::juce_wchar) 0x2212); }, [this] { zoom (2.0f, (from + to) * 0.5f); });
        words (zoomAll, "Todo", [] { return juce::String ("Todo"); }, [this] { from = 0; to = 1; peaksFor = {}; repaint(); });
        addAndMakeVisible (waveArea);
        refreshActs();
    }

    //==============================================================================
    // Audio soltado encima
    double getMaxSeconds() const override                                       { return Granite::maxSeconds; }
    void audioOver (juce::Point<int>, bool on) override                         { if (std::exchange (dropping, on) != on) repaint(); }
    bool audioDropped (const AudioPiece& piece, juce::Point<int>, juce::String& error) override
    {
        const bool ok = plugin.setSample (piece, error);
        if (ok) show (sampleView);
        return ok;
    }
    bool isInterestedInFileDrag (const juce::StringArray& files) override       { return audiodrop::hasAudioFiles (files); }
    void fileDragEnter (const juce::StringArray&, int, int) override            { audioOver ({}, true); }
    void fileDragExit (const juce::StringArray&) override                       { audioOver ({}, false); }
    void filesDropped (const juce::StringArray& files, int, int) override
    {
        audioOver ({}, false);
        for (auto& f : files)
            if (AudioEngine::isAudioFile (juce::File (f))) { audiodrop::dropFiles (*this, { f }, [] (int) { return juce::Point<int>(); }); return; }    // solo cabe una
    }

private:
    //==============================================================================
    struct Slot { Style style = Style::strip; juce::String label; };

    static juce::String modTip (int m, int s)
    {
        const juce::String what = mainTitles[m];
        switch (s)
        {
            case key:       return m == scan ? txt ("La velocidad sigue al tono, como en una cinta") : txt ("Cuánto sigue a la nota ") + what;
            case vel:       return txt ("Cuánto mueve la fuerza de la nota a ") + what;
            case notePB:    return txt ("Cuánto mueve la rueda de tono a ") + what;
            case slide:     return txt ("Cuánto mueve CC 74 (Slide, en MPE) a ") + what;
            case press:     return txt ("Cuánto mueve la presión a ") + what;
            case env1:      return txt ("Cuánto mueve la envolvente 1 a ") + what;
            case env2:      return txt ("Cuánto mueve la envolvente 2 a ") + what;
            case lfo:       return txt ("Cuánto mueve el LFO a ") + what;
            default:        return txt ("Un valor al azar en cada nota, para ") + what;
        }
    }

    static float widthOf (const juce::Font& f, const juce::String& t)       { return juce::GlyphArrangement::getStringWidth (f, t); }

    Dial& mainDial (int index, int m, const juce::String& name)
    {
        auto& d = dial (index, name, [this, m] (juce::Graphics& g, Dial& k)
        {
            paintKnob (g, k, { piece, [this] (float size, bool bold) { return look.words (size, bold); }, chosen == m ? amber : look.ink, look.mark, look.track,
                               m <= variation ? amber : frost, look.most, m == transpose ? 0.5f : 0.0f, getHeight() < 250 });
        });
        d.onDragStart = [this, &d, m] { d.link.begin(); select (m, true); };
        d.setTooltip (txt ("Al cogerlo, debajo de la pantalla salen sus moduladores"));
        return d;
    }

    void field (int i, const juce::String& name)
    {
        byName[(size_t) i] = &dial (i, name, [this, i] (juce::Graphics& g, Dial& d) { drawField (g, d, i, d.isHot()); });
    }

    void toggle (int i, const juce::String& name)
    {
        auto& p = picker (i, name);
        p.cell = [&p] (int) { return p.getLocalBounds().toFloat(); };
        p.draw = [this, &p, i] (juce::Graphics& g, int n, juce::Rectangle<float>, bool, bool over) { if (n == 1) drawField (g, p, i, over); };
        byName[(size_t) i] = &p;
    }

    void list (int i, const juce::String& name, const juce::String& label)
    {
        auto* m = new Menu (audio, effect, i, name);
        pickers.add (m);
        shown.insert (i);
        addAndMakeVisible (m);
        m->painter = [this, label] (juce::Graphics& g, Menu& p)
        {
            const float y = (float) p.getHeight() * 0.5f + 4.3f, w = (float) p.getWidth();
            if (label.isNotEmpty()) write (g, label, { 0.0f, y }, look.words (12.0f), look.ink.withAlpha (0.62f));
            const auto colour = label.isEmpty() ? amber : look.ink;
            write (g, p.link.spec().choices[p.link.choice()], { w, y }, look.words (12.0f, true), p.isMouseOver() ? colour.brighter (0.3f) : colour, juce::Justification::right);
        };
        byName[(size_t) i] = m;
    }

    void drawField (juce::Graphics& g, juce::Component& c, int i, bool hot)
    {
        const auto& spec = effect.getSpecs()[(size_t) i];
        const auto& slot = slots[(size_t) i];
        const float x = v (i), w = (float) c.getWidth(), h = (float) c.getHeight();
        const auto text = brief (spec, x);
        const bool isMod = i >= numMains && i < posVariation, toggled = spec.unit == fx::Unit::toggle;
        const float share = toggled ? x : juce::jlimit (-1.0f, 1.0f, x / juce::jmax (1.0f, std::abs (spec.max)) * (spec.unit == fx::Unit::amount ? 2.0f : 1.0f));
        const auto ink = look.ink, dim = ink.withAlpha (hot ? 0.95f : 0.62f);

        if (slot.style == Style::cell)
        {
            const float size = juce::jlimit (8.0f, 11.5f, h * 0.72f), mid = w * 0.5f;
            const bool any = std::abs (x) > 0.004f;
            g.setColour (ink.withAlpha (hot ? 0.25f : 0.09f));
            g.fillRect (0.0f, h - 2.4f, w, 1.3f);
            if (any)
            {
                const auto colour = share > 0 ? amber : frost;
                const float len = mid * std::abs (share), from2 = share > 0 ? mid : mid - len;
                g.setColour (colour.withAlpha (0.20f));
                g.fillRect (from2, 1.0f, len, h - 3.0f);
                g.setColour (colour);
                g.fillRect (from2, h - 2.4f, len, 1.6f);
            }
            write (g, text, { mid, h * 0.5f + size * 0.35f }, look.words (size, any), any ? ink : ink.withAlpha (hot ? 0.8f : 0.34f), juce::Justification::horizontallyCentred);
            return;
        }

        const float size = slot.style == Style::listed ? juce::jlimit (8.5f, 12.0f, h * 0.9f) : 12.25f, y = h * 0.5f + size * 0.36f;
        const auto plain = look.words (size), bold = look.words (size, true);
        write (g, slot.label, { 0.0f, y }, plain, dim);
        if (slot.style == Style::listed)
        {
            write (g, text, { w, y }, bold, ink, juce::Justification::right);
            return;
        }
        write (g, text, { widthOf (plain, slot.label) + 7.0f, y }, bold, ink);
        if (! isMod || toggled) return;
        const float wide = juce::jmin (w, widthOf (plain, slot.label) + 32.0f), mid = wide * 0.5f, len = mid * std::abs (share);
        g.setColour (ink.withAlpha (hot ? 0.28f : 0.14f));
        g.fillRect (0.0f, h - 1.8f, wide, 1.5f);
        g.setColour (frost);
        g.fillRect (share > 0 ? mid : mid - len, h - 1.8f, len, 1.5f);
    }

    void drawMode (juce::Graphics& g, int i, juce::Rectangle<float> r, bool on, bool over)
    {
        const float y = r.getCentreY();
        juce::Path p;
        const auto arch = [&p] (int steps, auto&& at)
        {
            for (int k = 0; k <= steps; ++k)
            {
                const juce::Point<float> q = at ((float) k / (float) steps);
                if (k == 0) p.startNewSubPath (q); else p.lineTo (q);
            }
        };
        const float pi = juce::MathConstants<float>::pi;
        if (i == classic) for (float o : { 0.0f, 7.0f }) arch (20, [&] (float t) { return juce::Point<float> (4.0f + o + t * 14.0f, y + 4.0f - 11.0f * std::pow (juce::jmax (0.0f, std::sin (t * pi)), 0.6f)); });
        if (i == loop) for (float o : { 0.0f, 8.0f }) { p.startNewSubPath (4 + o, y + 4); p.lineTo (7 + o, y - 6); p.lineTo (13 + o, y - 6); p.lineTo (16 + o, y + 4); }
        if (i == cloud) for (auto [a, b] : { std::pair<float, float> { 0.0f, 4.0f }, { 9.0f, 4.0f }, { 4.5f, -1.0f }, { 13.0f, -1.0f }, { 9.0f, -6.0f } })
            arch (10, [&, a2 = a, b2 = b] (float t) { return juce::Point<float> (2.0f + a2 + t * 9.0f, y + b2 - 4.0f * std::sin (t * pi)); });
        g.setColour (on ? amber : look.ink.withAlpha (over ? 0.7f : 0.34f));
        g.strokePath (p, juce::PathStrokeType (1.4f));
        write (g, i == classic ? "Classic" : i == loop ? "Loop" : "Cloud", { 34.0f, y + 4.4f }, look.words (12.5f, on), look.ink.withAlpha (on ? 1.0f : over ? 0.95f : 0.62f));
    }

    //==============================================================================
    void act (Act& a, const juce::String& name, std::function<void()> press)
    {
        a.setName (name);
        a.setTitle (name);
        a.press = std::move (press);
        a.setMouseCursor (juce::MouseCursor::PointingHandCursor);
        addAndMakeVisible (a);
    }

    /** Un texto que se pulsa; con dos espacios, lo de antes es el nombre y lo de después el valor. */
    void words (Act& a, const juce::String& name, std::function<juce::String()> text, std::function<void()> press, bool strong = false, juce::Justification just = juce::Justification::horizontallyCentred)
    {
        act (a, name, std::move (press));
        a.draw = [this, text = std::move (text), strong, just] (juce::Graphics& g, Act& b, bool over)
        {
            const auto t = text();
            const float w = (float) b.getWidth(), y = (float) b.getHeight() * 0.5f + 4.2f;
            const auto plain = look.words (11.75f), bold = look.words (11.75f, true);
            if (const int cut2 = t.indexOf ("  "); cut2 > 0)
            {
                const auto label = t.substring (0, cut2);
                const float at = widthOf (plain, label) + 7.0f;
                write (g, label, { 0.0f, y }, plain, look.ink.withAlpha (0.62f));
                write (g, fitted (bold, t.substring (cut2 + 2), w - at), { at, y }, bold, over ? amber : look.ink);
                return;
            }
            const auto colour = ! b.enabled ? look.ink.withAlpha (0.30f) : strong && ! just.testFlags (juce::Justification::left) ? amber : look.ink.withAlpha (strong || over ? 1.0f : 0.75f);
            write (g, fitted (strong ? bold : plain, t, w), { just.testFlags (juce::Justification::left) ? 0.0f : w * 0.5f, y }, strong ? bold : plain, over && b.enabled ? colour.brighter (0.3f) : colour, just);
        };
    }

    static juce::String fitted (const juce::Font& f, juce::String t, float w)
    {
        if (widthOf (f, t) <= w) return t;
        const auto dots = juce::String::charToString ((juce::juce_wchar) 0x2026);
        while (t.length() > 1 && widthOf (f, t + dots) > w) t = t.dropLastCharacters (1);
        return t + dots;
    }

    void refreshActs()
    {
        const bool taken = plugin.getCaptureState() == Granite::Capture::taken;
        captureAct.enabled = plugin.isListening();
        saveAct.enabled = cancelAct.enabled = taken;
        for (auto* a : { &nameAct, &captureAct, &saveAct, &cancelAct, &sourceAct, &lengthAct }) a->repaint();
    }

    juce::String sourceName() const
    {
        if (plugin.usesOwnOutput()) return "Granite";
        if (const auto id = plugin.getSidechainSourceID(); id.isValid())
            for (auto* t : audio.getTracks())
                if (t->itemID == id) return t->getName();
        return "ninguna";
    }

    void sourceMenu()
    {
        const auto tracks = audio.getTracks();
        const auto now = plugin.getSidechainSourceID();
        juce::PopupMenu m;
        m.addItem (1, "Ninguna", true, ! plugin.isListening());
        m.addItem (2, "Granite (remuestrear)", true, plugin.usesOwnOutput());
        m.addSeparator();
        for (int i = 0; i < tracks.size(); ++i)
            if (tracks[i] != plugin.getOwnerTrack()) m.addItem (i + 3, tracks[i]->getName(), true, ! plugin.usesOwnOutput() && tracks[i]->itemID == now);
        std::vector<te::EditItemID> ids;
        for (auto* t : tracks) ids.push_back (t->itemID);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (sourceAct), [safe = juce::Component::SafePointer<GraniteFace> (this), ids] (int r)
        {
            if (r == 0 || safe == nullptr) return;
            safe->plugin.setOwnOutput (r == 2);
            safe->audio.setEffectSidechain (safe->plugin, r >= 3 ? ids[(size_t) (r - 3)] : te::EditItemID());
            if (safe != nullptr) safe->refreshActs();
        });
    }

    void lengthMenu()
    {
        juce::PopupMenu m;
        for (int s = 1; s <= Granite::longestCapture; ++s) m.addItem (s, juce::String (s) + " s", true, s == plugin.getCaptureSeconds());
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (lengthAct), [safe = juce::Component::SafePointer<GraniteFace> (this)] (int r)
        {
            if (r > 0 && safe != nullptr) { safe->plugin.setCaptureSeconds (r); safe->refreshActs(); }
        });
    }

    void sampleMenu()
    {
        juce::PopupMenu m;
        m.addItem (1, txt ("Elegir un archivo de audio…"));
        m.addItem (2, txt ("Sonido de fábrica: Cuerdas en Do"));
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (nameAct), [safe = juce::Component::SafePointer<GraniteFace> (this)] (int r)
        {
            if (safe == nullptr) return;
            if (r == 2) { safe->plugin.clearSample(); safe->refreshActs(); }
            if (r != 1) return;
            safe->chooser = std::make_unique<juce::FileChooser> (txt ("Muestra para Granite"), juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
            safe->chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& c)
            {
                if (safe != nullptr && c.getResult().existsAsFile()) audiodrop::dropFiles (*safe, { c.getResult().getFullPathName() }, [] (int) { return juce::Point<int>(); });
            });
        });
    }

    void doCapture()
    {
        juce::String error;
        if (! plugin.capture (error)) audiodrop::showError ("Granite", error);
        refreshActs();
    }

    //==============================================================================
    void select (int m, bool byHand)
    {
        const int old = view;
        if (byHand && follow && view != matrixView) view = m <= variation ? sampleView : modView;
        if (m == chosen && view == old) return;
        chosen = m;
        plugin.state.setProperty (mainKey, m, nullptr);
        plugin.state.setProperty (viewKey, view, nullptr);
        relayout();
    }

    void show (int i)
    {
        if (view == i) return;
        view = i;
        plugin.state.setProperty (viewKey, view, nullptr);
        relayout();
    }

    void relayout()     { resized(); rebuild(); repaint(); }

    float columnX (int m) const     { return first + (float) m * pitch; }

    void place (int i, juce::Rectangle<float> r, Style style, const juce::String& label = {})
    {
        auto* c = byName[(size_t) i];
        slots[(size_t) i] = { style, label.isEmpty() ? c->getName() : label };
        c->setBounds (r.toNearestInt());
        c->setVisible (true);
        c->repaint();
    }

    void arrange() override
    {
        const float w = (float) getWidth(), h = (float) getHeight();
        const float margin = juce::jlimit (4.0f, 14.0f, 4.0f + (h - 222.0f) / 5.0f), low = juce::jlimit (74.0f, 88.0f, h * 0.31f);
        const bool small = w < 1000.0f;
        dialTop = h - low - margin;
        first = small ? 178.0f : 184.0f;
        pitch = small ? 56.0f : 69.0f;
        laidMode = juce::roundToInt (v (lfoMode));

        for (auto* c : byName) if (c != nullptr) c->setVisible (false);
        for (int m = 0; m < numMains; ++m)
            for (auto* d : { mains[m], m == lfoFreq ? rates[1] : nullptr, m == lfoFreq ? rates[2] : nullptr })
                if (d != nullptr)
                {
                    d->setBounds (juce::Rectangle<float> (columnX (m) - pitch * 0.5f + 1.0f, dialTop, pitch - 2.0f, low).toNearestInt());
                    d->setVisible (m != lfoFreq || d == rates[(size_t) laidMode]);
                    d->repaint();
                }

        // A la izquierda, las vistas y los modos; a la derecha, las voces
        const bool low2 = dialTop < 165.0f;
        const float step = juce::jmin (29.0f, (dialTop - (low2 ? 41.0f : 77.0f)) / 4.0f);
        for (int i = 0; i < 3; ++i) viewActs[(size_t) i].setBounds (juce::Rectangle<float> (13.0f, 41.0f + step * (float) i, 87.0f, step - 3.0f).toNearestInt());
        autoAct.setBounds (juce::Rectangle<float> (13.0f, 41.0f + step * 3.0f, 64.0f, step - 3.0f).toNearestInt());
        place (grainMode, { 16.0f, dialTop + 4.0f, 100.0f, juce::jmin (72.0f, low - 4.0f) }, Style::strip);
        right = w - 150.0f;
        const float part = low / 88.0f;
        place (mono, { right - 3.0f, dialTop + 44.0f * part - 10.0f, 60.0f, 20.0f }, Style::strip);
        place (glide, { right + 66.0f, dialTop + 44.0f * part - 10.0f, 70.0f, 20.0f }, Style::listed);
        place (hold, { right - 3.0f, dialTop + 72.0f * part - 10.0f, 60.0f, 20.0f }, Style::strip);

        const float px = 106.0f, py = 42.0f, pw = w - 120.0f, tall = dialTop - 42.0f - py;
        // Con el panel bajo, las vistas llegan hasta los modos y la tira empieza a su lado
        strip = { low2 ? px : 14.0f, dialTop - 34.0f, w - 14.0f - (low2 ? px : 14.0f), 28.0f };
        for (juce::Component* c : { (juce::Component*) &waveArea, (juce::Component*) &nameAct, (juce::Component*) &captureAct, (juce::Component*) &saveAct, (juce::Component*) &cancelAct,
                                    (juce::Component*) &sourceAct, (juce::Component*) &lengthAct, (juce::Component*) &zoomIn, (juce::Component*) &zoomOut, (juce::Component*) &zoomAll })
            c->setVisible (view == sampleView);
        for (auto& e : envelopes) e->setVisible (view == modView);
        filterArea->setVisible (view == modView);

        if (view == matrixView)
        {
            screens = { { px, py, pw, dialTop - 4.0f - py } };
            const auto& r = screens[0];
            const float rh = (r.getHeight() - 8.0f) / (float) numSources, wide = juce::jmin (50.0f, pitch - 12.0f);
            for (int m = 0; m < numMains; ++m)
                for (int s = 0; s < numSources; ++s)
                    if (const int i = modIndex (m, s); i >= 0) place (i, { columnX (m) - wide * 0.5f, py + 4.0f + rh * (float) s, wide, rh }, Style::cell);
            const std::pair<int, const char*> own[] = { { scanDistance, "Distance" }, { scanLoop, "Loop" }, { density, "Density" }, { reverse, "Reverse" }, { tune, "Tune" }, { lfoQuant, "Quant" }, { lfoModWheel, "Mod Wheel" },
                                                        { posVariation, "Var. Pos" }, { sizeVariation, "Var. Grain" }, { pitchVariation, "Var. Tr" }, { volumeVariation, "Var. Vol" } };
            const float x = columnX (numMains - 1) + 42.0f, eh = (r.getHeight() - 8.0f) / 11.0f;
            int k = 0;
            for (auto [i, name] : own) place (i, { x, py + 4.0f + eh * (float) k++, r.getRight() - 10.0f - x, eh }, Style::listed, name);
            return;
        }

        arrangeStrip();

        if (view == sampleView)
        {
            screens = { { px, py, pw, tall }, strip };
            waveArea.setBounds (juce::Rectangle<float> (px + 10.0f, py + 3.0f, pw - 20.0f, tall - 27.0f).toNearestInt());
            const float k = pw / 960.0f, y = py + tall - 22.0f;
            const auto put = [&] (juce::Component& c, float x, float wide) { c.setBounds (juce::Rectangle<float> (px + x * k, y, wide * k, 20.0f).toNearestInt()); };
            put (nameAct, 12, 222); put (captureAct, 250, 62); put (saveAct, 318, 56); put (cancelAct, 380, 58);
            put (sourceAct, 470, 215); put (lengthAct, 712, 80); put (zoomIn, 846, 24); put (zoomOut, 870, 24); put (zoomAll, 902, 46);
            return;
        }

        const float lw = juce::jmax (176.0f, pw * 0.198f), fw = juce::jmax (146.0f, pw * 0.173f), ew = (pw - lw - fw - 24.0f) * 0.5f;
        screens = { { px, py, ew, tall }, { px + ew + 8.0f, py, ew, tall }, { px + 2.0f * ew + 16.0f, py, lw, tall }, { px + 2.0f * ew + lw + 24.0f, py, fw, tall }, strip };
        for (int e = 0; e < 2; ++e)
        {
            const auto& r = screens[(size_t) e];
            const float rh = (tall - 10.0f) / 5.0f;
            for (int i = 0; i < 5; ++i) place ((e == 0 ? env1Key : env2Key) + i, { r.getRight() - 90.0f, py + 5.0f + rh * (float) i, 78.0f, rh }, Style::listed);
            envelopes[(size_t) e]->setBounds (juce::Rectangle<float> (r.getX() + 4.0f, py + 24.0f, ew - 100.0f, tall - 26.0f).toNearestInt());
        }
        const auto& l = screens[2];
        lfoDrawn = tall >= 90.0f;
        const float lh = (tall - 32.0f) / 4.0f, lx = l.getX() + 98.0f, lr = l.getRight() - 11.0f - lx;
        place (lfoMode, { l.getRight() - 124.0f, py + 4.0f, 118.0f, 20.0f }, Style::strip);
        if (lfoDrawn)
        {
            place (granite::lfoShape, { lx, py + 28.0f, lr, lh }, Style::strip);
            place (lfoPhaseMode, { lx - 6.0f, py + 28.0f + lh, lr + 8.0f, lh }, Style::strip);
            place (lfoPhase, { lx, py + 28.0f + lh * 2.0f, lr, lh }, Style::listed);
            place (lfoStereo, { lx, py + 28.0f + lh * 3.0f, lr, lh }, Style::listed);
        }
        else
        {
            // Sin sitio para la onda: los cuatro, de dos en dos
            const float half = (lw - 38.0f) * 0.5f, th = (tall - 28.0f) * 0.5f, x1 = l.getX() + 12.0f, x2 = x1 + half + 14.0f;
            place (granite::lfoShape, { x1, py + 25.0f, half, th }, Style::strip);
            place (lfoPhaseMode, { x1 - 6.0f, py + 25.0f + th, half + 8.0f, th }, Style::strip);
            place (lfoPhase, { x2, py + 25.0f, half, th }, Style::listed);
            place (lfoStereo, { x2, py + 25.0f + th, half, th }, Style::listed);
        }
        const auto& f = screens[3];
        place (fltOn, { f.getX() + 8.0f, py + 4.0f, 62.0f, 20.0f }, Style::strip);
        place (fltType, { f.getRight() - 62.0f, py + 4.0f, 50.0f, 20.0f }, Style::strip);
        place (fltRes, { f.getX() + 11.0f, py + tall - 21.0f, 45.0f, 18.0f }, Style::listed);
        place (fltWidth, { f.getX() + 66.0f, py + tall - 21.0f, fw - 77.0f, 18.0f }, Style::listed);
        filterArea->setBounds (juce::Rectangle<float> (f.getX() + 8.0f, py + 26.0f, fw - 16.0f, tall - 48.0f).toNearestInt());
    }

    /** Los moduladores del mando elegido, y lo que es solo suyo. */
    void arrangeStrip()
    {
        std::vector<std::pair<int, juce::String>> items;
        for (int s = 0; s < numSources; ++s) if (const int i = modIndex (chosen, s); i >= 0) items.emplace_back (i, sourceTitles[s]);
        switch (chosen)
        {
            case position:      items.emplace_back (posVariation, "Variation"); break;
            case scan:          items.emplace_back (scanDistance, "Distance"); items.emplace_back (scanLoop, "Loop"); break;
            case grainSize:     items.emplace_back (density, "Density"); items.emplace_back (reverse, "Reverse"); items.emplace_back (sizeVariation, "Variation"); break;
            case variation:     items.emplace_back (posVariation, "Pos"); items.emplace_back (sizeVariation, "Grain"); items.emplace_back (pitchVariation, "Tr"); items.emplace_back (volumeVariation, "Vol"); break;
            case transpose:     items.emplace_back (tune, "Tune"); items.emplace_back (pitchVariation, "Variation"); break;
            case lfoFreq:       items.emplace_back (lfoQuant, "Quant"); break;
            case lfoAmt:        items.emplace_back (lfoModWheel, "Mod Wheel"); break;
            case volume:        items.emplace_back (volumeVariation, "Variation"); break;
            default:            break;
        }
        const auto font = look.words (12.25f);
        const auto need = [&] (const std::pair<int, juce::String>& it) { const auto u = effect.getSpecs()[(size_t) it.first].unit; return widthOf (font, it.second) + (u == fx::Unit::amount || u == fx::Unit::toggle || u == fx::Unit::count ? 40.0f : 60.0f); };
        float total = 0.0f;
        for (auto& it : items) total += need (it);
        const float room = strip.getWidth() - 100.0f, gap = juce::jlimit (-20.0f, 34.0f, (room - total) / (float) items.size());
        float x = strip.getX() + 96.0f;
        for (auto& it : items)
        {
            const float w = need (it);
            place (it.first, { x, strip.getY() + 3.0f, w + juce::jmin (0.0f, gap), 22.0f }, Style::strip, it.second);
            x += w + gap;
        }
    }

    //==============================================================================
    void material (juce::Image& image, float s) override
    {
        // Granito negro pulido: grano claro, motas oscuras y alguna de cobre. Se calcula una vez por tamaño
        if (stone.getWidth() != image.getWidth() || stone.getHeight() != image.getHeight() || stoneScale != s)
        {
            stone = px::blank (image.getWidth(), image.getHeight());
            stoneScale = s;
            px::shade (stone, s, getLocalBounds().toFloat(), [] (float x, float y, px::Layer& c, int i, int j)
            {
                const float light = (1.2f - 0.5f * std::hypot (x - 360.0f, y + 30.0f) / 900.0f) * (y < 30.0f ? 0.74f : 1.0f);
                const float k = 36.0f + 9.0f * (px::fbm (x * 0.07f, y * 0.07f, 4) - 0.45f);
                const float bright = px::smooth (0.60f, 0.70f, px::fbm (x * 0.8f + 3.0f, y * 0.8f, 3)), copper = px::smooth (0.62f, 0.70f, px::fbm (x * 0.55f + 40.0f, y * 0.55f + 9.0f, 3)),
                            dark = px::smooth (0.60f, 0.70f, px::fbm (x * 0.7f + 90.0f, y * 0.7f + 50.0f, 3)), spark = px::smooth (0.988f, 0.999f, px::hash (i >> 1, j >> 1)) * bright;
                const float all = 15.0f * bright - 13.0f * dark + 46.0f * spark;
                c.over ((k + all + 15.0f * copper) * light, (k + all + 11.0f * copper) * light, (k * 1.02f + all + 9.0f * copper) * light, 1.0f);
            });
        }
        juce::Graphics g (image);
        g.drawImageAt (stone, 0, 0);
    }

    void still (juce::Graphics& g) override
    {
        const auto ink = look.ink;
        const auto bold = look.words (12.25f, true), plain = look.words (12.25f);
        g.setColour (juce::Colours::white.withAlpha (0.09f));
        g.fillRect (0.0f, 30.2f, (float) getWidth(), 0.9f);
        for (int m : { (int) shape, (int) variation }) g.fillRect (columnX (m) + pitch * 0.5f - 0.4f, dialTop + 6.0f, 0.8f, (float) getHeight() - dialTop - 22.0f);

        if (view == matrixView)
        {
            const auto& r = screens[0];
            const float rh = (r.getHeight() - 8.0f) / (float) numSources, size = juce::jlimit (8.0f, 11.5f, rh * 0.72f), x = columnX (numMains - 1) + 34.0f;
            for (int s = 0; s < numSources; ++s)
            {
                const float y = r.getY() + 4.0f + rh * (float) s;
                g.setColour (juce::Colours::white.withAlpha (0.03f));
                if (s % 2 == 0) g.fillRect (r.getX() + 1.0f, y, x - 6.0f - r.getX(), rh);
                write (g, sourceTitles[s], { r.getX() + 9.0f, y + rh * 0.5f + size * 0.35f }, look.words (size), ink.withAlpha (0.72f));
                for (int m = 0; m < numMains; ++m)
                    if (modIndex (m, s) < 0) dot (g, { columnX (m), y + rh * 0.5f }, 1.0f, ink.withAlpha (0.13f));
            }
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.fillRect (x, r.getY() + 6.0f, 0.8f, r.getHeight() - 12.0f);
            return;
        }

        write (g, chosen == lfoFreq && laidMode > 0 ? juce::String (laidMode == 1 ? "LFO Note" : "LFO Ratio") : juce::String (mainTitles[chosen]), { strip.getX() + 12.0f, strip.getCentreY() + 4.5f }, look.words (12.75f, true), amber);
        juce::Path arrow;
        const float x = columnX (chosen), y = strip.getBottom() - 1.0f;
        arrow.addTriangle (x - 7.0f, y, x + 7.0f, y, x, y + 7.0f);
        g.setColour (inkDark);
        g.fillPath (arrow);

        if (view == sampleView)
        {
            const auto& r = screens[0];
            g.setColour (juce::Colours::white.withAlpha (0.07f));
            g.fillRect (r.getX() + 1.0f, r.getBottom() - 23.0f, r.getWidth() - 2.0f, 0.8f);
            return;
        }

        const float ty = screens[0].getY() + 18.5f;
        write (g, "Env 1, volumen", { screens[0].getX() + 12.0f, ty }, bold, ink);
        write (g, "Env 2", { screens[1].getX() + 12.0f, ty }, bold, ink);
        write (g, "LFO", { screens[2].getX() + 12.0f, ty }, bold, ink);
        if (! lfoDrawn) return;
        const float by = screens[2].getBottom() - 9.0f;
        write (g, "I", { screens[2].getX() + 12.0f, by }, look.words (11.0f, true), amber);
        write (g, "D", { screens[2].getX() + 24.0f, by }, look.words (11.0f, true), frost);
    }

    //==============================================================================
    float placeAt (float x) const
    {
        const auto r = waveArea.getBounds().toFloat();
        return juce::jlimit (0.0f, 1.0f, from + (x - r.getX()) / r.getWidth() * (to - from));
    }
    float waveX (float t) const     { const auto r = waveArea.getBounds().toFloat(); return r.getX() + (t - from) / (to - from) * r.getWidth(); }

    void zoom (float factor, float centre)
    {
        const auto sound = plugin.getSound();
        if (sound == nullptr) return;
        const float width = juce::jlimit (juce::jmin (1.0f, 480.0f / (float) juce::jmax (1, sound->length)), 1.0f, (to - from) * factor);
        const float share = (centre - from) / (to - from);
        from = juce::jlimit (0.0f, 1.0f - width, centre - share * width);
        to = from + width;
        peaksFor = {};
        repaint();
    }

    void findPeaks()
    {
        const auto r = waveArea.getBounds().toFloat();
        const std::array<float, 4> now { r.getWidth(), from, to, (float) plugin.getRevision() };
        if (now == peaksFor) return;
        peaksFor = now;
        peaks.assign ((size_t) juce::jmax (1, (int) (r.getWidth() * 0.5f)), {});
        const auto sound = plugin.getSound();
        if (sound == nullptr || sound->length < 1) return;
        const auto& level = sound->levels[0];
        for (size_t i = 0; i < peaks.size(); ++i)
        {
            const auto at = [&] (size_t k) { return juce::jlimit (0, sound->length - 1, (int) ((from + (to - from) * (float) k / (float) peaks.size()) * (float) sound->length)); };
            const int a = at (i), b = juce::jmax (a + 1, at (i + 1));
            float low = 1.0f, high = -1.0f;
            for (int c = 0; c < (sound->stereo ? 2 : 1); ++c)
                for (int k = a; k < b; ++k) { const float x = level.data[c][(size_t) (k + Sound::pad)]; low = juce::jmin (low, x); high = juce::jmax (high, x); }
            peaks[i] = { low, high };
        }
    }

    bool listen (bool) override
    {
        const auto& d = plugin.getView();
        const unsigned frame = d.frame.load (std::memory_order_acquire);
        quiet = frame != lastFrame ? 0 : juce::jmin (100, quiet + 1);
        lastFrame = frame;
        const int now = quiet < 8 && plugin.isEnabled() ? d.numVoices.load() : 0;
        if (now != voices) { voices = now; repaint (juce::Rectangle<float> (right - 4.0f, dialTop, 150.0f, 32.0f).toNearestInt()); }

        if (revision != plugin.getRevision()) { revision = plugin.getRevision(); from = 0.0f; to = 1.0f; refreshActs(); repaint(); }
        const auto status = juce::String ((int) plugin.isListening()) + sourceName() + juce::String (plugin.getCaptureSeconds()) + plugin.getSampleName() + juce::String ((int) plugin.getCaptureState());
        if (status != lastStatus) { lastStatus = status; refreshActs(); }
        if (laidMode != juce::roundToInt (v (lfoMode))) relayout();

        // Lo que ahora no actúa, apagado
        const bool clouds = juce::roundToInt (v (grainMode)) == cloud, second = juce::roundToInt (v (fltType)) != lp12 && juce::roundToInt (v (fltType)) != notch1 && juce::roundToInt (v (fltType)) != hp12;
        const auto lit = [] (juce::Component* c, bool on) { const float a = on ? 1.0f : 0.42f; if (c->getAlpha() != a) c->setAlpha (a); };
        lit (mains[shape], ! clouds);
        lit (byName[density], clouds);
        lit (byName[glide], v (mono) >= 0.5f);
        lit (byName[lfoPhase], v (lfoPhaseMode) >= 0.5f);
        lit (byName[fltWidth], second);
        for (int i : { (int) posVariation, (int) sizeVariation, (int) pitchVariation, (int) volumeVariation }) lit (byName[(size_t) i], v (variation) > 0.0f || varies());
        return voices > 0 || (plugin.isListening() && view == sampleView);
    }

    /** Algo mueve Variation, aunque el mando esté a cero. */
    bool varies() const
    {
        for (int s = 0; s < numSources; ++s) if (const int i = modIndex (variation, s); i >= 0 && v (i) != 0.0f) return true;
        return false;
    }

    void draw (juce::Graphics& g) override
    {
        PanelFace::draw (g);
        write (g, "Voces", { right, dialTop + 20.0f }, look.words (12.25f), look.ink.withAlpha (0.62f));
        write (g, juce::String (voices) + " / 8", { (float) getWidth() - 14.0f, dialTop + 20.0f }, look.words (12.25f, true), look.ink, juce::Justification::right);

        if (dropping)
        {
            const auto r = screens[0].getUnion (view == modView ? screens[3] : screens[0]);
            g.setColour (inkDark.withAlpha (0.8f));
            g.fillRoundedRectangle (r, corner);
            g.setColour (amber);
            g.drawRoundedRectangle (r.reduced (1.0f), corner, 1.6f);
            write (g, txt ("Suelta para usarlo como muestra"), { r.getCentreX(), r.getCentreY() + 5.0f }, look.words (14.0f, true), amber, juce::Justification::horizontallyCentred);
        }
    }

    void live (juce::Graphics& g) override
    {
        if (view == sampleView) drawWave (g);
        if (view != modView) return;
        drawEnvelope (g, 0);
        drawEnvelope (g, 1);
        drawLfo (g);
        drawFilter (g);
    }

    void drawWave (juce::Graphics& g)
    {
        const auto r = waveArea.getBounds().toFloat();
        const float mid = r.getCentreY(), half = r.getHeight() * 0.46f;
        findPeaks();
        juce::RectangleList<float> bars;
        for (size_t i = 0; i < peaks.size(); ++i)
            bars.addWithoutMerging ({ r.getX() + (float) i * 2.0f, mid - peaks[i].second * half, 1.2f, juce::jmax (0.8f, (peaks[i].second - peaks[i].first) * half) });
        g.setColour (look.ink.withAlpha (0.30f));
        g.fillRectList (bars);

        if (plugin.isMissing())
            write (g, txt ("Falta la muestra de este proyecto. Suelta otra aquí"), { r.getCentreX(), mid + 4.0f }, look.words (13.0f, true), amber, juce::Justification::horizontallyCentred);

        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (r.expanded (6.0f, 0.0f).toNearestInt());

        // Lo que recorre Scan, desde Position; lo que se sale vuelve a entrar por el principio
        const float start = v (position) * 0.01f, reach = v (scanDistance) * 0.01f, x = waveX (start);
        const auto zone = [&] (float a, float b, float strongA, float strongB)
        {
            const float xa = waveX (a), xb = waveX (b);
            if (xb - xa < 1.0f) return;
            g.setGradientFill (juce::ColourGradient (amber.withAlpha (strongA), xa, 0.0f, amber.withAlpha (strongB), xb, 0.0f, false));
            g.fillRect (xa, r.getY(), xb - xa, r.getHeight());
        };
        if (v (scan) > 0.0f || modulated (scan))
        {
            const float over = juce::jmax (0.0f, start + reach - 1.0f), cut2 = reach > 0.0f ? 0.16f - 0.13f * (reach - over) / reach : 0.16f;
            zone (start, juce::jmin (1.0f, start + reach), 0.16f, over > 0.0f ? cut2 : 0.02f);
            if (over > 0.0f) zone (0.0f, over, cut2, 0.02f);
        }

        const auto& d = plugin.getView();
        if (voices > 0)
        {
            const int mode = juce::roundToInt (v (grainMode)), count = d.numGrains.load();
            const float form = v (shape) * 0.01f;
            for (int i = 0; i < count; ++i)
            {
                const auto& o = d.grains[(size_t) i];
                const float a = o.start.load(), b = o.end.load(), phase = o.phase.load(), level = o.level.load();
                const int seed = juce::roundToInt (a * 99991.0f);
                const float xa = waveX (a), wide = juce::jmax (3.0f, waveX (b) - xa), high = half * (0.35f + 0.65f * std::sqrt (juce::jmax (0.0f, level))) * (0.62f + 0.38f * px::hash (seed, 5)),
                            y = mid + (px::hash (seed, 17) - 0.5f) * 0.34f * half * (mode == cloud ? 2.0f : 1.0f), strong = 0.25f + 0.75f * std::sin (juce::MathConstants<float>::pi * juce::jlimit (0.0f, 1.0f, phase));
                if (xa > r.getRight() || xa + wide < r.getX()) continue;
                juce::Path p;
                const auto w = [&] (float t) { return Engine::window (mode, form, juce::jlimit (0.001f, 0.999f, t), 4096.0f) * high * 0.8f; };
                for (int k = 0; k <= 28; ++k) { const float t = (float) k / 28.0f; const juce::Point<float> q (xa + t * wide, y - w (t)); if (k == 0) p.startNewSubPath (q); else p.lineTo (q); }
                for (int k = 28; k >= 0; --k) { const float t = (float) k / 28.0f; p.lineTo (xa + t * wide, y + w (t)); }
                p.closeSubPath();
                const auto colour = o.channel.load() == 0 ? frost : amber;
                g.setColour (colour.withAlpha (0.15f * strong));
                g.fillPath (p);
                g.setColour (colour.withAlpha (strong));
                g.strokePath (p, juce::PathStrokeType (1.1f));
                const float now = xa + juce::jlimit (0.0f, 1.0f, phase) * wide, tall = juce::jmax (2.0f, w (phase));
                g.setColour (juce::Colours::white.withAlpha (strong));
                g.fillRect (now - 0.6f, y - tall, 1.2f, tall * 2.0f);
            }
            const float at = waveX (d.position.load());
            g.setColour (juce::Colours::white.withAlpha (0.35f));
            g.fillRect (at - 0.4f, r.getY() + 1.0f, 0.8f, r.getHeight() - 2.0f);
        }

        g.setColour (juce::Colour (0xfffff3e2));
        g.fillRect (x - 0.7f, r.getY() + 1.0f, 1.4f, r.getHeight() - 2.0f);
        juce::Path arrow;
        arrow.addTriangle (x - 5.0f, r.getY() + 1.0f, x + 5.0f, r.getY() + 1.0f, x, r.getY() + 8.0f);
        g.fillPath (arrow);

        // Lo que llega de la fuente, en una raya debajo de su nombre
        if (plugin.isListening())
        {
            inputShare = juce::jlimit (0.0f, 1.0f, 1.0f + juce::Decibels::gainToDecibels (plugin.getInputLevel(), -60.0f) / 60.0f);
        }
        else inputShare = 0.0f;
        meter();
    }

    void meter()
    {
        if (std::abs (inputShare - meterShown) < 0.01f) return;
        meterShown = inputShare;
        sourceAct.repaint();
    }

    bool modulated (int m) const
    {
        for (int s = 0; s < numSources; ++s) if (const int i = modIndex (m, s); i >= 0 && v (i) != 0.0f) return true;
        return false;
    }

    /** Ataque, sostenimiento y final, en puntos. */
    std::array<juce::Point<float>, 3> envelopePoints (int e) const
    {
        const auto r = envelopes[(size_t) e]->getBounds().toFloat();
        const int f = e == 0 ? env1A : env2A;
        const float x = r.getX() + 10.0f, w = r.getWidth() - 16.0f, floorY = r.getBottom() - 12.0f, high = r.getHeight() - 22.0f;
        const float a = 0.03f + 0.29f * n (f), d = 0.05f + 0.32f * n (f + 1), rel = 0.03f + 0.23f * n (f + 3), s = v (f + 2) <= -59.9f ? 0.0f : juce::Decibels::decibelsToGain (v (f + 2));
        return { juce::Point<float> { x + a * w, floorY - high }, { x + (a + d) * w, floorY - s * high }, { x + (0.74f + rel) * w, floorY } };
    }

    void drawEnvelope (juce::Graphics& g, int e)
    {
        const auto r = envelopes[(size_t) e]->getBounds().toFloat();
        const auto pt = envelopePoints (e);
        const float x = r.getX() + 10.0f, w = r.getWidth() - 16.0f, floorY = r.getBottom() - 12.0f, high = r.getHeight() - 22.0f, holdX = x + 0.74f * w;
        const auto fall = [] (float t) { return (std::exp (-4.0f * t) - std::exp (-4.0f)) / (1.0f - std::exp (-4.0f)); };
        juce::Path p;
        p.startNewSubPath (x, floorY);
        p.lineTo (pt[0]);
        for (int i = 1; i <= 24; ++i) { const float t = (float) i / 24.0f; p.lineTo (pt[0].x + (pt[1].x - pt[0].x) * t, pt[1].y + (pt[0].y - pt[1].y) * fall (t)); }
        p.lineTo (holdX, pt[1].y);
        for (int i = 1; i <= 24; ++i) { const float t = (float) i / 24.0f; p.lineTo (holdX + (pt[2].x - holdX) * t, floorY + (pt[1].y - floorY) * fall (t)); }
        const auto colour = e == 0 ? amber : frost;
        fillUnder (g, p, floorY, pt[0].y, colour.withAlpha (0.25f), colour.withAlpha (0.02f));
        line (g, p, colour, 1.8f);
        for (auto& q : pt) dot (g, q, 3.4f, juce::Colour (0xff121213), juce::Colours::white, 1.3f);

        const auto& d = plugin.getView();
        const int stage = e == 0 ? d.stage1.load() : d.stage2.load();
        if (voices == 0 || stage < 0) return;
        const float t = juce::jlimit (0.0f, 1.0f, e == 0 ? d.time1.load() : d.time2.load()), level = e == 0 ? d.env1.load() : d.env2.load();
        const float at = stage == 0 ? x + (pt[0].x - x) * t : stage == 1 ? pt[0].x + (pt[1].x - pt[0].x) * t : stage == 2 ? (pt[1].x + holdX) * 0.5f : holdX + (pt[2].x - holdX) * t;
        dot (g, { at, floorY - high * juce::jlimit (0.0f, 1.0f, level) }, 3.0f, colour.brighter (0.6f));
    }

    static float lfoAt (int type, float t)
    {
        if (type <= rect) return Engine::lfoWave (type, t);
        const float q = t * 5.0f + 20.0f, i = std::floor (q), f = q - i;
        const auto at = [] (float k) { return 2.0f * px::hash ((int) k, 9) - 1.0f; };
        return type == sampleHold ? at (i) : type == randomWalk ? px::mix (at (i), at (i + 1.0f), f) : px::mix (at (i), at (i + 1.0f), f * f * (3.0f - 2.0f * f));
    }

    void drawLfo (juce::Graphics& g)
    {
        if (! lfoDrawn) return;
        const auto& r = screens[2];
        const float x = r.getX() + 13.0f, w = 70.0f, y = r.getY() + r.getHeight() * 0.53f, h = juce::jmin (20.0f, r.getHeight() * 0.18f), offset = v (lfoStereo) / 360.0f;
        const int type = juce::roundToInt (v (granite::lfoShape));
        const auto shapeOf = [&] (float shift) { return curve (90, [&] (float t) { return juce::Point<float> (x + t * w, y - h * lfoAt (type, t + shift)); }); };
        if (offset > 0.0f) dashed (g, shapeOf (offset), frost, 1.1f);
        glow (g, shapeOf (0.0f), amber, 1.7f, 4.0f);
        if (voices == 0) return;
        const auto& d = plugin.getView();
        const float at = x + w * d.lfoPhase.load();
        dot (g, { at, y - h * juce::jlimit (-1.0f, 1.0f, d.lfoLeft.load()) }, 3.0f, amber.brighter (0.6f));
        if (offset > 0.0f) dot (g, { at, y - h * juce::jlimit (-1.0f, 1.0f, d.lfoRight.load()) }, 2.6f, frost.brighter (0.4f));
    }

    void drawFilter (juce::Graphics& g)
    {
        const auto r = filterArea->getBounds().toFloat().reduced (4.0f, 2.0f);
        static constexpr int kinds[][2] = { { 0, -1 }, { 0, 0 }, { 0, 1 }, { 0, 2 }, { 2, -1 }, { 2, 2 }, { 1, 2 }, { 1, -1 }, { 1, 1 } };
        const int type = juce::jlimit (0, numFilterTypes - 1, juce::roundToInt (v (fltType)));
        const bool fixed = type == lpHp || type == lpNotch, on = v (fltOn) >= 0.5f;
        const float cut = voices > 0 ? plugin.getView().cutoff.load() : v (fltFreq), other = juce::jlimit (20.0f, 20000.0f, cut * std::exp2 (v (fltWidth) / 12.0f)), k1 = 1.0f / juce::jmax (0.3f, v (fltRes));
        const auto one = [] (int kind, float w, float k)
        {
            const float a = 1.0f - w * w, below = std::sqrt (a * a + k * k * w * w);
            return (kind == 0 ? 1.0f : kind == 1 ? w * w : std::abs (a)) / juce::jmax (1.0e-6f, below);
        };
        const auto p = curve (160, [&] (float t)
        {
            const float hz = xToHz (t), h = one (kinds[type][0], hz / cut, k1) * (kinds[type][1] < 0 ? 1.0f : one (kinds[type][1], hz / other, fixed ? 1.0f : k1));
            return juce::Point<float> (r.getX() + t * r.getWidth(), px::mix (r.getBottom(), r.getY(), juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (h, -80.0f) + 42.0f) / 60.0f)));
        });
        if (! on) { line (g, p, look.ink.withAlpha (0.25f), 1.5f); return; }
        fillUnder (g, p, r.getBottom(), r.getY(), amber.withAlpha (0.14f), amber.withAlpha (0.0f));
        glow (g, p, amber, 1.8f, 5.0f);
    }

    //==============================================================================
    Granite& plugin;
    int view = sampleView, chosen = grainSize, laidMode = 0, voices = 0, quiet = 100;
    bool follow = true, dropping = false, lfoDrawn = true;
    unsigned lastFrame = 0, revision = 0;
    juce::String lastStatus;
    float first = 184.0f, pitch = 69.0f, dialTop = 198.0f, right = 930.0f, from = 0.0f, to = 1.0f, stoneScale = 0.0f, inputShare = 0.0f, meterShown = 0.0f;
    juce::Rectangle<float> strip;
    juce::Image stone;
    std::array<Dial*, numMains> mains {};
    std::array<Dial*, 3> rates {};
    std::array<juce::Component*, numParams> byName {};
    std::array<Slot, numParams> slots;
    std::vector<std::pair<float, float>> peaks;
    std::array<float, 4> peaksFor {};
    WaveArea waveArea;
    std::array<std::unique_ptr<DragArea>, 2> envelopes;
    std::unique_ptr<DragArea> filterArea;
    std::array<Act, 3> viewActs;
    Act autoAct, nameAct, captureAct, saveAct, cancelAct, sourceAct, lengthAct, zoomIn, zoomOut, zoomAll;
    std::unique_ptr<juce::FileChooser> chooser;
};

std::unique_ptr<Face> createGranite (AudioEngine& a, fx::Effect& e)     { return std::make_unique<GraniteFace> (a, e); }
}
