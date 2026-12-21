#pragma once

#include "Common.h"

/*
    El hipopótamo de Kickopotamus: sustituye al grillo de Bombo.
    Dibujo de línea en una caja de 84 × 60 (como el grillo), con el ojo en (61, 30), que es donde Bombo lo pinta.
    Cinco trazos, en el mismo orden que los del grillo (cuerpo, cabeza, detalles, pata trasera, pata delantera y
    mandíbula). Con cada golpe abre la boca, da una coz con la pata de atrás y salen las rayas de movimiento.
*/
namespace valley::hippo
{
    inline const char* const idle[5] = {
        "M50 27C46 15 24 10 12 20C4 27 4 41 11 47C18 53 34 53 46 50",
        "M50 27C53 24 57 24 58 26C59 23 64 23 65 26C70 26 75 25 79 27C84 29 84 36 81 39L64 40",
        "M53 25c-1-4 2-6 4-4M76 29h1.5M9 24c-3-1-5 0-6 2",
        "M15 48v8h8v-5",
        "M38 51v5h8v-6M64 40L80 41C80 46 75 49 68 49C60 49 52 50 46 50"
    };

    inline const char* const hit[5] = {
        idle[0],
        idle[1],
        idle[2],
        "M15 47l-9 4 2 5 9-3",
        "M38 51v5h8v-6M64 40L77 50C77 55 71 57 64 55C58 54 52 51 46 50M73 51v-4M79 39v3"
    };

    /** Rayas de movimiento detrás (solo se ven al golpear). */
    inline const char* const lines = "M1 30l4 3M0 39h5M1 48l4-3";

    /** Icono de la cabecera (en lugar del grillo). */
    inline juce::String svg()
    {
        juce::String s ("<svg viewBox=\"0 0 84 60\" fill=\"none\" stroke=\"currentColor\" stroke-width=\"3\" "
                        "stroke-linecap=\"round\" stroke-linejoin=\"round\">");

        for (auto* d : idle)
            s << "<path d=\"" << d << "\"/>";

        s << "<circle cx=\"61\" cy=\"30\" r=\"1.6\" fill=\"currentColor\"/>"
          << "<path d=\"" << lines << "\" stroke-width=\"2.4\"/></svg>";
        return s;
    }

    /** Lo que necesita la ventana de Bombo para dibujarlo. */
    inline juce::var asVar()
    {
        auto* o = new juce::DynamicObject();
        juce::Array<juce::var> a, b;

        for (int i = 0; i < 5; ++i)
        {
            a.add (juce::String (idle[i]));
            b.add (juce::String (hit[i]));
        }

        o->setProperty ("idle", a);
        o->setProperty ("hit", b);
        o->setProperty ("lines", juce::String (lines));
        o->setProperty ("svg", svg());
        return juce::var (o);
    }
}
