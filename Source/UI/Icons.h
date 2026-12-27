#pragma once

#include "Common.h"

/*
    Valley S. · iconos de la interfaz (dibujos vectoriales de 14 × 14, trazo fino) y el logo.
    Se dibujan con el color que se pida: en el SVG, #FF00FF es «el color del icono».
*/
namespace valley::Icons
{
    inline const char* svgFor (const juce::String& name)
    {
        static const std::map<juce::String, const char*> icons {
            { "start",     R"svg(<path d="M3 3v8M11 3 5 7l6 4z" fill="#FF00FF" stroke="#FF00FF" stroke-width="1.2" stroke-linejoin="round"/>)svg" },
            { "rew",       R"svg(<path d="M7 3 2 7l5 4zM12 3 7 7l5 4z" fill="#FF00FF"/>)svg" },
            { "ff",        R"svg(<path d="M2 3l5 4-5 4zM7 3l5 4-5 4z" fill="#FF00FF"/>)svg" },
            { "play",      R"svg(<path d="M3.5 2.5l8 4.5-8 4.5z" fill="#FF00FF"/>)svg" },
            { "stop",      R"svg(<rect x="3" y="3" width="8" height="8" rx="1" fill="#FF00FF"/>)svg" },
            { "rec",       R"svg(<circle cx="7" cy="7" r="4.5" fill="#FF00FF"/>)svg" },
            { "cycle",     R"svg(<path d="M2.5 6V5a2 2 0 0 1 2-2h6l-1.5-1.5M11.5 8v1a2 2 0 0 1-2 2h-6L5 12.5" fill="none" stroke="#FF00FF" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"/>)svg" },
            { "metro",     R"svg(<path d="M5 2h4l2.5 10h-9zM7 9l3.5-5" fill="none" stroke="#FF00FF" stroke-width="1.5" stroke-linejoin="round" stroke-linecap="round"/>)svg" },
            { "mixer",     R"svg(<path d="M3.5 2v10M7 2v10M10.5 2v10" stroke="#FF00FF" stroke-width="1.5" stroke-linecap="round"/><rect x="2" y="7.5" width="3" height="2" rx=".5" fill="#FF00FF"/><rect x="5.5" y="4" width="3" height="2" rx=".5" fill="#FF00FF"/><rect x="9" y="8.5" width="3" height="2" rx=".5" fill="#FF00FF"/>)svg" },
            { "editor",    R"svg(<rect x="2" y="2.5" width="10" height="9" rx="1.5" fill="none" stroke="#FF00FF" stroke-width="1.5"/><path d="M2 8h10" stroke="#FF00FF" stroke-width="1.5"/>)svg" },
            { "browser",   R"svg(<rect x="2" y="2.5" width="10" height="9" rx="1.5" fill="none" stroke="#FF00FF" stroke-width="1.5"/><path d="M8.5 2.5v9" stroke="#FF00FF" stroke-width="1.5"/>)svg" },
            { "inspector", R"svg(<rect x="2" y="2.5" width="10" height="9" rx="1.5" fill="none" stroke="#FF00FF" stroke-width="1.5"/><path d="M5.5 2.5v9" stroke="#FF00FF" stroke-width="1.5"/>)svg" },
            { "search",    R"svg(<circle cx="6" cy="6" r="3.8" fill="none" stroke="#FF00FF" stroke-width="1.5"/><path d="M9 9l3 3" stroke="#FF00FF" stroke-width="1.5" stroke-linecap="round"/>)svg" },
            { "power",     R"svg(<path d="M4.6 4.2a4 4 0 1 0 4.8 0M7 2v4.5" fill="none" stroke="#FF00FF" stroke-width="1.5" stroke-linecap="round"/>)svg" },
            { "loop",      R"svg(<path d="M3 6a3 3 0 0 1 3-3h4.5M11 8a3 3 0 0 1-3 3H3.5M9 1.5l1.5 1.5L9 4.5M5 9.5 3.5 11 5 12.5" fill="none" stroke="#FF00FF" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"/>)svg" },
            { "chev",      R"svg(<path d="M4 5.5l3 3 3-3" fill="none" stroke="#FF00FF" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"/>)svg" },
            { "chevr",     R"svg(<path d="M5.5 4l3 3-3 3" fill="none" stroke="#FF00FF" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"/>)svg" },
            { "folder",    R"svg(<path d="M2 4.5v6.5h10V5.5H7L6 4H2z" fill="none" stroke="#FF00FF" stroke-width="1.5" stroke-linejoin="round"/>)svg" },
            { "wave",      R"svg(<path d="M1.5 7h1.5l1-3 1.5 6 1.5-8 1.5 8 1.5-5 1 2h2" fill="none" stroke="#FF00FF" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"/>)svg" },
            { "keys",      R"svg(<rect x="2" y="2.5" width="10" height="9" rx="1" fill="none" stroke="#FF00FF" stroke-width="1.5"/><path d="M5.3 2.5v6M8.7 2.5v6" stroke="#FF00FF" stroke-width="1.5"/>)svg" },
            { "fx",        R"svg(<path d="M2 12c2-1 2-9 4-9M3 6.5h3.5M7.5 6l4 5M11.5 6l-4 5" fill="none" stroke="#FF00FF" stroke-width="1.5" stroke-linecap="round"/>)svg" },
            { "plug",      R"svg(<path d="M5 2v3M9 2v3M3.5 5h7v2.5a3.5 3.5 0 0 1-7 0zM7 11v1.5" fill="none" stroke="#FF00FF" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"/>)svg" },
            { "clock",     R"svg(<circle cx="7" cy="7" r="4.8" fill="none" stroke="#FF00FF" stroke-width="1.5"/><path d="M7 4.5V7l1.8 1.2" fill="none" stroke="#FF00FF" stroke-width="1.5" stroke-linecap="round"/>)svg" },
            { "monitor",   R"svg(<path d="M3 8.5V7a4 4 0 0 1 8 0v1.5M3 8.5h1.5v3H3zM9.5 8.5H11v3H9.5z" fill="none" stroke="#FF00FF" stroke-width="1.5" stroke-linejoin="round"/>)svg" },
            { "plus",      R"svg(<path d="M7 3v8M3 7h8" stroke="#FF00FF" stroke-width="1.5" stroke-linecap="round"/>)svg" },
            { "auto",      R"svg(<path d="M1.5 10.5 5 6l3 3 4.5-5.5" fill="none" stroke="#FF00FF" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"/><circle cx="5" cy="6" r="1.3" fill="#FF00FF"/><circle cx="8" cy="9" r="1.3" fill="#FF00FF"/>)svg" },
            { "gear",      R"svg(<circle cx="7" cy="7" r="2" fill="none" stroke="#FF00FF" stroke-width="1.5"/><path d="M7 1.5v2M7 10.5v2M1.5 7h2M10.5 7h2M3.1 3.1l1.4 1.4M9.5 9.5l1.4 1.4M3.1 10.9l1.4-1.4M9.5 4.5l1.4-1.4" stroke="#FF00FF" stroke-width="1.5" stroke-linecap="round"/>)svg" },
            { "close",     R"svg(<path d="M3.5 3.5l7 7M10.5 3.5l-7 7" stroke="#FF00FF" stroke-width="1.5" stroke-linecap="round"/>)svg" },
            { "left",      R"svg(<path d="M8.5 3.5 5 7l3.5 3.5" fill="none" stroke="#FF00FF" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"/>)svg" },
            { "right",     R"svg(<path d="M5.5 3.5 9 7l-3.5 3.5" fill="none" stroke="#FF00FF" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"/>)svg" },
            { "open",      R"svg(<path d="M8 2.5h3.5V6M11.5 2.5 6.5 7.5M10 8.5v3H2.5V4h3" fill="none" stroke="#FF00FF" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"/>)svg" },
            { "typing",    R"svg(<rect x="1.2" y="3.2" width="11.6" height="7.6" rx="1.4" fill="none" stroke="#FF00FF" stroke-width="1.3"/><path d="M3.6 5.7h.1M5.9 5.7h.1M8.1 5.7h.1M10.4 5.7h.1M4.4 8.5h5.2" stroke="#FF00FF" stroke-width="1.4" stroke-linecap="round"/>)svg" },
            { "pencil",    R"svg(<path d="M2.5 11.5l.6-2.7 6.3-6.3 2.1 2.1-6.3 6.3zM8.1 3.8l2.1 2.1" fill="none" stroke="#FF00FF" stroke-width="1.4" stroke-linejoin="round" stroke-linecap="round"/>)svg" },
            { "midi",      R"svg(<circle cx="7" cy="7" r="5" fill="none" stroke="#FF00FF" stroke-width="1.4"/><circle cx="4.6" cy="6.4" r=".9" fill="#FF00FF"/><circle cx="7" cy="4.6" r=".9" fill="#FF00FF"/><circle cx="9.4" cy="6.4" r=".9" fill="#FF00FF"/><circle cx="5.5" cy="9" r=".9" fill="#FF00FF"/><circle cx="8.5" cy="9" r=".9" fill="#FF00FF"/>)svg" },
            // El logo: la V son las laderas del valle; la S, el río (en turquesa)
            { "logo",      R"svg(<g transform="scale(0.4375)"><path d="M3 6 L16 27 L29 6" fill="none" stroke="#FF00FF" stroke-width="3" stroke-linejoin="round" stroke-linecap="round"/><path d="M19.5 9 C13 9 12.5 15 16 16 C19.5 17 19 23 12.5 23" fill="none" stroke="#36B9B2" stroke-width="2.8" stroke-linecap="round"/></g>)svg" },
        };

        auto it = icons.find (name);
        return it != icons.end() ? it->second : "";
    }

    /** Dibuja un icono centrado en @p area (tamaño natural 14 px, escalado al área). */
    inline void draw (juce::Graphics& g, const juce::String& name, juce::Rectangle<float> area, juce::Colour colour)
    {
        static std::map<juce::String, std::unique_ptr<juce::Drawable>> cache;
        auto& d = cache[name];

        if (d == nullptr)
        {
            d = juce::Drawable::createFromSVGString (juce::String ("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"14\" height=\"14\" viewBox=\"0 0 14 14\">")
                                                     + svgFor (name) + "</svg>");

            if (d == nullptr)
                return;
        }

        auto copy = d->createCopy();
        copy->replaceColour (juce::Colour (0xffff00ff), colour);
        copy->drawWithin (g, area, juce::RectanglePlacement::centred, 1.0f);
    }

    /** El icono suelto, para un menú. */
    inline std::unique_ptr<juce::Drawable> create (const juce::String& name, juce::Colour colour)
    {
        auto d = juce::Drawable::createFromSVGString (juce::String ("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"14\" height=\"14\" viewBox=\"0 0 14 14\">")
                                                      + svgFor (name) + "</svg>");
        if (d != nullptr) d->replaceColour (juce::Colour (0xffff00ff), colour);
        return d;
    }

    /**
        Botón con icono (como los de la maqueta): borde fino; encendido, relleno de su color
        y el icono oscuro. Puede ser de quita y pon (setClickingTogglesState) o mostrar un estado.
    */
    class IconButton  : public juce::Button
    {
    public:
        IconButton (const juce::String& iconName, const juce::String& tooltip, juce::Colour onColour = Colours::accent,
                    juce::Colour iconColour = Colours::textDim)
            : juce::Button (tooltip), icon (iconName), on (onColour), off (iconColour)
        {
            setTooltip (tooltip);
            setWantsKeyboardFocus (false);
            setMouseClickGrabsKeyboardFocus (false);
        }

        void setIcon (const juce::String& name)        { icon = name; repaint(); }
        void setIconColour (juce::Colour c)           { off = c; repaint(); }
        void setOnColour (juce::Colour c)             { on = c; repaint(); }
        /** Texto a la derecha del icono (opcional). */
        void setLabel (const juce::String& t)         { label = t; repaint(); }
        /** Encendido discreto (para mostrar u ocultar paneles): fondo S3 e icono ámbar. */
        void setSubtle (bool s)                       { subtle = s; repaint(); }

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            const bool lit = getToggleState();

            if (subtle)
            {
                g.setColour (lit ? Colours::panelHi : (over || down) ? Colours::panelHi.withAlpha (0.6f) : juce::Colours::transparentBlack);
                g.fillRoundedRectangle (r, 4.0f);
                g.setColour (Colours::outline);
                g.drawRoundedRectangle (r, 4.0f, 1.0f);
                Icons::draw (g, icon, r.withSizeKeepingCentre (14.0f, 14.0f), lit ? on : off);
                return;
            }

            g.setColour (lit ? on : (down ? Colours::panelHi : over ? Colours::panelHi.withAlpha (0.7f) : juce::Colours::transparentBlack));
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (lit ? on : Colours::outline);
            g.drawRoundedRectangle (r, 4.0f, 1.0f);

            const auto c = ! isEnabled() ? Colours::textFaint.withAlpha (0.6f) : lit ? Colours::background : off;

            if (label.isEmpty())
            {
                Icons::draw (g, icon, r.withSizeKeepingCentre (14.0f, 14.0f), c);
                return;
            }

            auto area = r.reduced (7.0f, 0.0f);
            Icons::draw (g, icon, area.removeFromLeft (14.0f).withSizeKeepingCentre (14.0f, 14.0f), c);
            area.removeFromLeft (5.0f);
            g.setColour (lit ? Colours::background : Colours::textDim);
            g.setFont (juce::Font (Fonts::ui (11.5f)));
            g.drawText (label, area, juce::Justification::centredLeft, true);
        }

    private:
        juce::String icon, label;
        juce::Colour on, off;
        bool subtle = false;
    };
}
