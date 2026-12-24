#pragma once

#include "../Kick/KickCore.h"

/*
    El kit de Percuspín (el «kit» de la página, en el mismo JSON): 8 pads, cada uno con su sonido (un «K» como el de
    Suricaja), su nota, su grupo de corte, su mezcla y su ritmo. Sin JUCE, como el resto del motor.
*/
namespace valley::percu
{
    static constexpr int numPads = 8;

    struct Pad
    {
        kick::Kick snd;
        std::string fam, pat;
        int note = 36, grp = 0, tune = 0;     // grupo 0: ninguno
        double vol = -4, pan = 0;
        bool mute = false, solo = false;
    };

    struct Kit
    {
        std::string name, style;
        double bpm = 174;
        std::vector<Pad> pads;                // siempre 8

        /** M y S, como en la página: con algún S, solo suenan los que lo llevan. */
        bool isAudible (int pad) const;
    };

    bool parseKit (const std::string& jsonText, Kit&);

    /** Los dos dan los mismos golpes (el nombre, la CURVA, CORTAR y el tempo guardado no cuentan). */
    bool sameSound (const kick::Kick&, const kick::Kick&);

    /** Un golpe del BUCLE: posición en el compás (0..1), pad y fuerza. */
    struct Hit { double at = 0; int pad = 0; float force = 1; };

    /** Los compases del BUCLE hasta que se repite (Player.bar de la página). */
    std::vector<std::vector<Hit>> bars (const Kit&);

    /** Ganancias de un pad por su VOL y su PAN (el panorama estéreo de WebAudio, el de la página):
        L = ll·l + rl·r, R = lr·l + rr·r. */
    struct Mix { float ll = 1, rl = 0, lr = 0, rr = 1; };
    Mix mixOf (double volDb, double pan);

    /** El texto del sonido de un pad dentro del texto del kit: principio y largo. Largo 0 si no está. */
    std::pair<size_t, size_t> findSound (const std::string& kitJson, int pad);
    /** Lo mismo con un valor de un objeto. */
    std::pair<size_t, size_t> findMember (const std::string& json, size_t objectStart, const std::string& key);
}
