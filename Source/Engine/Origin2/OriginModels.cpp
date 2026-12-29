#include "OriginModels.h"
#include "../Effects/FastMath.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace valley::origin2
{
namespace fast = valley::fx::fast;

namespace
{
    constexpr float pi = 3.14159265f, flat = 1.41421356f;       // flat: la amortiguación sin resonancia (Butterworth)
    /** Un paso bajo y un paso alto de un polo, como coeficientes: lo que hay en la vuelta de una línea. */
    struct LoopFilter { float tone = 1, cut = 0; };

    /** tan (x) hasta 1,5, sin llamar a la biblioteca. */
    float fastTan (float x)
    {
        const float x2 = x * x;
        return x * (945.0f - x2 * (105.0f - x2)) / (945.0f - x2 * (420.0f - 15.0f * x2));
    }
    float gainOf (float dB)                     { return fast::exp2 (dB / 6.02059991f); }
    float mix (float a, float b, float t)       { return a + (b - a) * t; }
    float unit (float x)                        { return x < 0 ? 0.0f : (x > 1 ? 1.0f : x); }

    using F = Family;
    using K = Kernel;
    using M = Morphs;
    using P = Place;
    const char *const fat = "Pushes the resonance into saturation and gives back the lows it takes away", *const offset = "Where the second filter sits, in octaves from the cutoff",
               *const boost = "How much it boosts or cuts", *const steps = "Where the filter sits between its three shapes",
               *const lowCut = "How much low end is lost in every repeat", *const damp = "How fast the high end dies away", *const inside = "Where the feedback rings: from low to high";

    // El orden es el de FilterModel. Coste: lo medido con Tests/Origin/medir_filtros.py … coste
    const ModelInfo table[] = {
        { "Ladder Lowpass 24",  "Lowpass 24",  F::ladder, K::early, M::fat, "Fat", fat, "", P::lowpass, 0, 0, 5.1f },
        { "Ladder Lowpass 12",  "Lowpass 12",  F::ladder, K::early, M::fat, "Fat", fat, "", P::lowpass, 0, 0, 5.1f },
        { "Ladder Bandpass 12", "Bandpass 12", F::ladder, K::early, M::fat, "Fat", fat, "", P::middle, 0, 0, 5.1f },
        { "Ladder Highpass 24", "Highpass 24", F::ladder, K::early, M::fat, "Fat", fat, "", P::highpass, 0, 0, 5.1f },
        { "SVF Lowpass 12",  "Lowpass 12",  F::lowpass,  K::early, M::fat, "Fat", fat, "", P::lowpass, 0, 0, 1.2f },
        { "SVF Lowpass 24",  "Lowpass 24",  F::lowpass,  K::early, M::fat, "Fat", fat, "", P::lowpass, 0, 0, 1.2f },
        { "SVF Bandpass 12", "Bandpass 12", F::band,     K::early, M::fat, "Fat", fat, "", P::middle, 0, 0, 1.2f },
        { "SVF Highpass 12", "Highpass 12", F::highpass, K::early, M::fat, "Fat", fat, "", P::highpass, 0, 0, 1.2f },
        { "SVF Highpass 24", "Highpass 24", F::highpass, K::early, M::fat, "Fat", fat, "", P::highpass, 0, 0, 1.2f },
        { "SVF Notch 12",    "Notch 12",    F::band,     K::early, M::fat, "Fat", fat, "", P::middle, 0, 0, 1.2f },
        { "SVF Morph 12", "LP - BP - HP 12", F::morph, K::early, M::stops, "Morph", steps, "LP|BP|HP", P::middle, 0, 0, 1.2f },
        { "Formant", "Male", F::voice, K::early, M::vowels, "Vowel", "From A to U: A, E, I, O, U", "", P::throat, 50, 0, 2.3f },
        { "Comb +", "Comb +", F::comb, K::early, M::percent, "Damp", "How fast the high end dies away, like a hand on the string", "", P::note, 60, 0, 5.1f },
        { "Comb -", "Comb -", F::comb, K::early, M::percent, "Damp", "How fast the high end dies away, like a hand on the string", "", P::note, 60, 0, 5.1f },

        { "Ladder Lowpass 6",   "Lowpass 6",   F::ladder, K::early, M::fat, "Fat", fat, "", P::lowpass, 0, 0, 5.1f },
        { "Ladder Lowpass 18",  "Lowpass 18",  F::ladder, K::early, M::fat, "Fat", fat, "", P::lowpass, 0, 0, 5.1f },
        { "Ladder Bandpass 24", "Bandpass 24", F::ladder, K::early, M::fat, "Fat", fat, "", P::middle, 0, 0, 5.1f },
        { "Ladder Highpass 12", "Highpass 12", F::ladder, K::early, M::fat, "Fat", fat, "", P::highpass, 0, 0, 5.1f },
        { "Ladder Notch",       "Notch",       F::ladder, K::early, M::fat, "Fat", fat, "", P::middle, 0, 0, 5.1f },
        { "Ladder Dirty", "Dirty Lowpass 24", F::ladder, K::early, M::percent, "Grit", "The filter's own output shakes its cutoff: from clean to torn", "", P::lowpass, 0, 40, 6.5f },

        { "Diode Lowpass 24", "Diode Lowpass 24", F::analog, K::diode, M::percent, "Bass", "Gives back the lows that resonance takes away", "", P::lowpass, 0, 30, 10.1f },
        { "Acid Lowpass 18",  "Acid Lowpass 18",  F::analog, K::diode, M::percent, "Bass", "Gives back the lows that resonance takes away", "", P::lowpass, 0, 30, 10.1f },
        { "OTA Lowpass 12",   "OTA Lowpass 12",   F::analog, K::ota, M::fat, "Fat", fat, "", P::lowpass, 0, 0, 7.9f },
        { "OTA Lowpass 24",   "OTA Lowpass 24",   F::analog, K::ota, M::fat, "Fat", fat, "", P::lowpass, 0, 0, 7.9f },
        { "OTA Bandpass 12",  "OTA Bandpass 12",  F::analog, K::ota, M::fat, "Fat", fat, "", P::middle, 0, 0, 7.9f },
        { "OTA Highpass 24",  "OTA Highpass 24",  F::analog, K::ota, M::fat, "Fat", fat, "", P::highpass, 0, 0, 7.9f },
        { "OTA SVF Morph",    "OTA LP - Notch - HP 12", F::analog, K::state, M::stops, "Morph", steps, "LP|Notch|HP", P::middle, 0, 0, 7.7f },
        { "OTA SVF Bandpass", "OTA SVF Bandpass 12",    F::analog, K::state, M::fat, "Fat", "Pushes the resonance into saturation", "", P::middle, 0, 0, 7.7f },
        { "Sallen-Key Lowpass",  "Sallen-Key Lowpass 12",  F::analog, K::sallen, M::percent, "Bite", "How early the resonance clips", "", P::lowpass, 0, 30, 3.8f },
        { "Sallen-Key Highpass", "Sallen-Key Highpass 12", F::analog, K::sallen, M::percent, "Bite", "How early the resonance clips", "", P::highpass, 0, 30, 4.1f },
        { "CMOS Morph",       "CMOS LP - Notch - HP 12", F::analog, K::state, M::stops, "Morph", steps, "LP|Notch|HP", P::middle, 0, 0, 7.7f },
        { "Scream Lowpass",   "Scream Lowpass",   F::analog, K::scream, M::percent, "Scream", "How bright the feedback is: from a howl to a scream", "", P::lowpass, 50, 60, 4.6f },
        { "Scream Bandpass",  "Scream Bandpass",  F::analog, K::scream, M::percent, "Scream", "How bright the feedback is: from a howl to a scream", "", P::middle, 50, 60, 4.6f },

        { "SVF Lowpass 6",   "Lowpass 6",   F::lowpass,  K::sections, M::fat, "Fat", fat, "", P::lowpass, 0, 0, 1.7f },
        { "SVF Lowpass 18",  "Lowpass 18",  F::lowpass,  K::sections, M::fat, "Fat", fat, "", P::lowpass, 0, 0, 2 },
        { "SVF Lowpass 36",  "Lowpass 36",  F::lowpass,  K::sections, M::fat, "Fat", fat, "", P::lowpass, 0, 0, 2.7f },
        { "SVF Lowpass 48",  "Lowpass 48",  F::lowpass,  K::sections, M::fat, "Fat", fat, "", P::lowpass, 0, 0, 3.7f },
        { "SVF Highpass 6",  "Highpass 6",  F::highpass, K::sections, M::fat, "Fat", fat, "", P::highpass, 0, 0, 1.7f },
        { "SVF Highpass 18", "Highpass 18", F::highpass, K::sections, M::fat, "Fat", fat, "", P::highpass, 0, 0, 2 },
        { "SVF Highpass 36", "Highpass 36", F::highpass, K::sections, M::fat, "Fat", fat, "", P::highpass, 0, 0, 2.7f },
        { "SVF Highpass 48", "Highpass 48", F::highpass, K::sections, M::fat, "Fat", fat, "", P::highpass, 0, 0, 3.7f },
        { "SVF Bandpass 24", "Bandpass 24", F::band, K::sections, M::fat, "Fat", fat, "", P::middle, 0, 0, 2 },
        { "SVF Peak 12",     "Peak 12",     F::band, K::sections, M::fat, "Fat", fat, "", P::middle, 40, 0, 1.7f },
        { "SVF Peak 24",     "Peak 24",     F::band, K::sections, M::fat, "Fat", fat, "", P::middle, 40, 0, 2 },
        { "SVF Notch 24",    "Notch 24",    F::band, K::sections, M::fat, "Fat", fat, "", P::middle, 0, 0, 2 },
        { "Band Reject",     "Band Reject", F::band, K::sections, M::width, "Width", "How much is taken out around the cutoff", "", P::middle, 0, 33, 3.2f },

        { "SVF Morph 24",       "LP - BP - HP 24",      F::morph, K::sections, M::stops, "Morph", steps, "LP|BP|HP", P::middle, 0, 0, 2 },
        { "Morph LP-Peak-HP",   "LP - Peak - HP 12",    F::morph, K::sections, M::stops, "Morph", steps, "LP|Peak|HP", P::middle, 0, 0, 1.7f },
        { "Morph LP-Notch-HP",  "LP - Notch - HP 12",   F::morph, K::sections, M::stops, "Morph", steps, "LP|Notch|HP", P::middle, 0, 0, 1.7f },
        { "Morph BP-Peak-Notch", "BP - Peak - Notch 12", F::morph, K::sections, M::stops, "Morph", steps, "BP|Peak|Notch", P::middle, 0, 0, 1.7f },
        { "DJ Filter", "DJ Filter", F::morph, K::sections, M::slope, "Slope", "From 12 to 24 dB per octave. Cutoff in the middle: nothing is filtered; to the left, lowpass; to the right, highpass", "", P::centre, 0, 100, 3.7f },

        { "Dual LP + HP",       "LP + HP",       F::dual, K::sections, M::octaves, "Offset", offset, "", P::middle, 0, 25, 2 },
        { "Dual LP + BP",       "LP + BP",       F::dual, K::sections, M::octaves, "Offset", offset, "", P::middle, 0, 75, 2 },
        { "Dual LP + Peak",     "LP + Peak",     F::dual, K::sections, M::octaves, "Offset", offset, "", P::lowpass, 0, 25, 2 },
        { "Dual LP + Notch",    "LP + Notch",    F::dual, K::sections, M::octaves, "Offset", offset, "", P::lowpass, 0, 37.5f, 2 },
        { "Dual HP + BP",       "HP + BP",       F::dual, K::sections, M::octaves, "Offset", offset, "", P::middle, 0, 25, 2 },
        { "Dual HP + Peak",     "HP + Peak",     F::dual, K::sections, M::octaves, "Offset", offset, "", P::highpass, 0, 75, 2 },
        { "Dual HP + Notch",    "HP + Notch",    F::dual, K::sections, M::octaves, "Offset", offset, "", P::highpass, 0, 62.5f, 2 },
        { "Dual BP + Peak",     "BP + Peak",     F::dual, K::sections, M::octaves, "Offset", offset, "", P::middle, 0, 75, 2 },
        { "Dual BP + Notch",    "BP + Notch",    F::dual, K::sections, M::octaves, "Offset", offset, "", P::middle, 0, 62.5f, 2 },
        { "Dual Peak + Peak",   "Peak + Peak",   F::dual, K::sections, M::octaves, "Offset", offset, "", P::middle, 40, 75, 2 },
        { "Dual Peak + Notch",  "Peak + Notch",  F::dual, K::sections, M::octaves, "Offset", offset, "", P::middle, 40, 62.5f, 2 },
        { "Dual Notch + Notch", "Notch + Notch", F::dual, K::sections, M::octaves, "Offset", offset, "", P::middle, 0, 75, 2 },
        { "Dual LP + LP",       "LP + LP",       F::dual, K::sections, M::octaves, "Offset", offset, "", P::lowpass, 40, 37.5f, 2 },
        { "Dual HP + HP",       "HP + HP",       F::dual, K::sections, M::octaves, "Offset", offset, "", P::highpass, 40, 62.5f, 2 },
        { "Dual BP + BP",       "BP + BP",       F::dual, K::sections, M::octaves, "Offset", offset, "", P::middle, 40, 75, 2 },

        { "Low Shelf 6",   "Low Shelf 6",   F::eq, K::sections, M::gain, "Gain", boost, "", P::low, 0, 75, 1.7f },
        { "Low Shelf 12",  "Low Shelf 12",  F::eq, K::sections, M::gain, "Gain", boost, "", P::low, 0, 75, 1.7f },
        { "Bell",          "Bell",          F::eq, K::sections, M::gain, "Gain", boost, "", P::middle, 0, 75, 1.7f },
        { "High Shelf 6",  "High Shelf 6",  F::eq, K::sections, M::gain, "Gain", boost, "", P::high, 0, 75, 1.7f },
        { "High Shelf 12", "High Shelf 12", F::eq, K::sections, M::gain, "Gain", boost, "", P::high, 0, 75, 1.7f },
        { "Tilt",          "Tilt",          F::eq, K::sections, M::gain, "Tilt", "Down on one side of the cutoff, up on the other", "", P::middle, 0, 62.5f, 1.7f },
        { "Low Boost",     "Low Boost",     F::eq, K::sections, M::percent, "Thru", "How much of what is above the cutoff goes through, in phase with the lows", "", P::low, 30, 100, 1.7f },

        { "Formant Female", "Female", F::voice, K::early, M::vowels, "Vowel", "From A to U: A, E, I, O, U", "", P::throat, 50, 0, 2.3f },
        { "Formant Child",  "Child",  F::voice, K::early, M::vowels, "Vowel", "From A to U: A, E, I, O, U", "", P::throat, 50, 0, 2.3f },
        { "Formant Talk",   "Talk",   F::voice, K::early, M::talk, "Mouth", "From closed to open to a smile: U, O, A, E, I. Move it and it talks", "", P::throat, 60, 0, 2.3f },

        { "Comb HP +", "Highpass +", F::comb, K::strings, M::percent, "Low Cut", lowCut, "", P::note, 60, 30, 3.7f },
        { "Comb HP -", "Highpass -", F::comb, K::strings, M::percent, "Low Cut", lowCut, "", P::note, 60, 30, 3.7f },
        { "Comb BP +", "Bandpass +", F::comb, K::strings, M::percent, "Band", inside, "", P::note, 70, 40, 3.8f },
        { "Comb BP -", "Bandpass -", F::comb, K::strings, M::percent, "Band", inside, "", P::note, 70, 40, 3.8f },
        { "Twin Comb +", "Twin +", F::comb, K::strings, M::semitones, "Interval", "How far the second comb is from the first", "", P::note, 60, 64.583333f, 6.6f },
        { "Twin Comb -", "Twin -", F::comb, K::strings, M::semitones, "Interval", "How far the second comb is from the first", "", P::note, 60, 64.583333f, 6.6f },
        { "Dirty Comb LP +", "Dirty Lowpass +",  F::comb, K::dirty, M::octaves, "Comb", "How far below the cutoff the comb inside rings", "", P::middle, 60, 50, 3.6f },
        { "Dirty Comb LP -", "Dirty Lowpass -",  F::comb, K::dirty, M::octaves, "Comb", "How far below the cutoff the comb inside rings", "", P::middle, 60, 50, 3.6f },
        { "Dirty Comb BP +", "Dirty Bandpass +", F::comb, K::dirty, M::octaves, "Comb", "How far below the cutoff the comb inside rings", "", P::middle, 60, 50, 3.6f },
        { "Dirty Comb BP -", "Dirty Bandpass -", F::comb, K::dirty, M::octaves, "Comb", "How far below the cutoff the comb inside rings", "", P::middle, 60, 50, 3.6f },

        { "Flanger LP +", "Lowpass +",  F::flanger, K::flanger, M::percent, "Damp", damp, "", P::note, 50, 20, 3.4f },
        { "Flanger LP -", "Lowpass -",  F::flanger, K::flanger, M::percent, "Damp", damp, "", P::note, 50, 20, 3.4f },
        { "Flanger HP +", "Highpass +", F::flanger, K::flanger, M::percent, "Low Cut", lowCut, "", P::note, 50, 40, 3.4f },
        { "Flanger HP -", "Highpass -", F::flanger, K::flanger, M::percent, "Low Cut", lowCut, "", P::note, 50, 40, 3.4f },
        { "Flanger BP +", "Bandpass +", F::flanger, K::flanger, M::percent, "Band", inside, "", P::note, 60, 50, 3.4f },
        { "Flanger BP -", "Bandpass -", F::flanger, K::flanger, M::percent, "Band", inside, "", P::note, 60, 50, 3.4f },

        { "Phaser LP +", "Lowpass +",  F::phaser, K::phaser, M::percent, "Damp", damp, "", P::middle, 40, 20, 7.4f },
        { "Phaser LP -", "Lowpass -",  F::phaser, K::phaser, M::percent, "Damp", damp, "", P::middle, 40, 20, 7.4f },
        { "Phaser HP +", "Highpass +", F::phaser, K::phaser, M::percent, "Low Cut", lowCut, "", P::middle, 40, 40, 7.4f },
        { "Phaser HP -", "Highpass -", F::phaser, K::phaser, M::percent, "Low Cut", lowCut, "", P::middle, 40, 40, 7.4f },
        { "Phaser BP +", "Bandpass +", F::phaser, K::phaser, M::percent, "Band", inside, "", P::middle, 50, 50, 7.4f },
        { "Phaser BP -", "Bandpass -", F::phaser, K::phaser, M::percent, "Band", inside, "", P::middle, 50, 50, 7.4f },
        { "Phaser Stages", "Stages", F::phaser, K::phaser, M::taps, "Stages", "How many allpass stages: one notch for every two", "", P::middle, 40, 40, 9.8f },

        { "Diffusor",  "Diffusor",  F::space, K::diffusor, M::stages, "Stages", "How many times the sound is smeared", "", P::note, 60, 71.428571f, 10.1f },
        { "Combs",     "Combs",     F::space, K::tank, M::percent, "Damp", damp, "", P::room, 60, 30, 6.9f },
        { "Allpasses", "Allpasses", F::space, K::tank, M::percent, "Damp", damp, "", P::room, 60, 30, 7.7f },
        { "Reverb",    "Reverb",    F::space, K::tank, M::percent, "Damp", damp, "", P::room, 60, 30, 9.1f },
        { "Chord",     "Chord",     F::space, K::strings, M::chord, "Chord", "Four strings tuned to a chord. Cutoff is its root", "", P::note, 70, 50, 12.4f },
        { "Modal",     "Modal",     F::space, K::modal, M::material, "Body", "What the thing that rings is made of", "", P::note, 60, 40, 4.2f },

        { "Ring Mod",      "Ring Mod",      F::digital, K::ring, M::stops, "Shape", "From tremolo (the source stays) to ring modulation (only the sidebands)", "AM|50 %|Ring", P::note, 0, 100, 2.4f },
        { "Ring Mod Wide", "Ring Mod Wide", F::digital, K::ring, M::spread, "Spread", "How far apart the two carriers are, one on each side", "", P::note, 0, 40, 2.4f },
        { "Frequency Shifter", "Frequency Shifter", F::digital, K::shifter, M::stops, "Side", "Shifts everything down, both ways or up", "Down|Both|Up", P::note, 0, 100, 6.4f },
        { "Barber Pole",   "Barber Pole",   F::digital, K::shifter, M::stops, "Side", "Which way the notches move, for ever. Cutoff sets the speed: 1 kHz is one turn a second", "Down|Both|Up", P::throat, 40, 100, 6.4f },
        { "Sample & Hold", "Sample & Hold", F::digital, K::hold, M::bits, "Bits", "How many bits are left", "", P::middle, 0, 0, 2.1f },
        { "Sample & Hold -", "Sample & Hold -", F::digital, K::hold, M::bits, "Bits", "How many bits are left", "", P::middle, 0, 0, 2.1f },
        { "Low Pass Gate", "Low Pass Gate", F::digital, K::sections, M::stops, "Mode", "Lowpass, lowpass and level together, or only the level. It closes slower than it opens", "LP|Both|Gate", P::lowpass, 0, 50, 2 },
        { "Drawn", "Drawn", F::morph, K::sections, M::stops, "A / B", "From the first drawing to the second. Drag the points on the screen; double-click to add or remove one", "A|50 %|B", P::middle, 0, 0, 3.7f },
    };
    static_assert (std::size (table) == numFilterModels);

    // ── De Morph a lo que mueve ──────────────────────────────────────────────────────────────────────────────────
    float octavesOf (float morph)               { return 8.0f * morph - 4.0f; }                 // el segundo filtro, de −4 a 4 octavas
    float combOctaves (float morph)             { return 6.0f * morph - 6.0f; }                 // el comb de dentro de un Dirty, de −6 a 0
    float semitonesOf (float morph)             { return 48.0f * morph - 24.0f; }
    float decibelsOf (float morph)              { return 48.0f * morph - 24.0f; }
    float spreadOf (float morph)                { return 12.0f * morph * morph; }               // en semitonos
    float bitsOf (float morph)                  { return 16.0f - 14.5f * morph; }
    float smearsOf (float morph)                { return 1.0f + 7.0f * morph; }                 // de 1 a 8
    float smearing (float res)                  { return 0.3f + 0.55f * res; }                  // más: lo que entra tarda más en irse
    float tapsOf (float morph)                  { return 2.0f + 10.0f * morph; }                // de 2 a 12

    struct Chord { const char* name; float notes[4]; };
    constexpr Chord chords[] = { { "Octaves", { -12, 0, 12, 24 } }, { "Fifths", { -12, 0, 7, 12 } }, { "Sus 4", { 0, 5, 7, 12 } }, { "Minor", { 0, 3, 7, 12 } }, { "Minor 7", { 0, 3, 7, 10 } },
                                 { "Minor 9", { 0, 3, 10, 14 } }, { "Major 9", { 0, 4, 11, 14 } }, { "Major 7", { 0, 4, 7, 11 } }, { "Major", { 0, 4, 7, 12 } } };

    /** Las frecuencias de los ocho primeros modos entre la del primero, y lo que pesa cada uno. Los de una barra libre, una campana, una membrana redonda y una placa cuadrada son los de
        los libros de acústica (Fletcher y Rossing); la cuerda y el tubo cerrado, los armónicos. */
    struct Material { const char* name; float ratio[8], level[8]; };
    constexpr Material materials[] = { { "String",  { 1, 2, 3, 4, 5, 6, 7, 8 },                                         { 1, .8f, .66f, .55f, .46f, .39f, .33f, .28f } },
                                       { "Tube",    { 1, 3, 5, 7, 9, 11, 13, 15 },                                      { 1, .75f, .58f, .45f, .36f, .29f, .23f, .19f } },
                                       { "Bar",     { 1, 2.756f, 5.404f, 8.933f, 13.345f, 18.638f, 24.814f, 31.87f },   { 1, .7f, .5f, .36f, .26f, .19f, .14f, .1f } },
                                       { "Bell",    { .5f, 1, 1.183f, 1.506f, 2, 2.514f, 2.662f, 3.011f },              { .8f, 1, .8f, .55f, .8f, .5f, .45f, .4f } },
                                       { "Drum",    { 1, 1.594f, 2.136f, 2.296f, 2.653f, 2.918f, 3.156f, 3.501f },      { 1, .8f, .65f, .6f, .5f, .45f, .4f, .35f } },
                                       { "Plate",   { 1, 2.5f, 4, 5, 6.5f, 8.5f, 9, 10 },                               { 1, .8f, .65f, .55f, .45f, .36f, .33f, .28f } } };

    // ── Los que son secciones de dos polos, en cadena o en paralelo ──────────────────────────────────────────────
    /** Una sección: y = m0·x + m1·banda + m2·grave. */
    struct Section { float hz = 1000, k = flat, m0 = 0, m1 = 0, m2 = 0; };
    Section lowpass (float hz, float k)         { return { hz, k, 0, 0, 1 }; }
    Section highpass (float hz, float k)        { return { hz, k, 1, -k, -1 }; }
    Section bandpass (float hz, float k)        { return { hz, k, 0, std::sqrt (flat * k), 0 }; }
    Section notch (float hz, float k)           { return { hz, k, 1, -k, 0 }; }
    Section peak (float hz, float k)            { return { hz, k, 1, std::sqrt (flat * k), 0 }; }
    Section between (Section a, const Section& b, float t)
    {
        a.m0 = mix (a.m0, b.m0, t);
        a.m1 = mix (a.m1, b.m1, t);
        a.m2 = mix (a.m2, b.m2, t);
        return a;
    }
    Section stops (const Section& a, const Section& b, const Section& c, float morph)   { return morph < 0.5f ? between (a, b, 2 * morph) : between (b, c, 2 * morph - 1); }
    float svfDamping (float res)                { return flat * fast::exp2 (-5.14f * res); }       // la de los de siempre
    /** De una amortiguación a la más estrecha (Q de 25), recorriendo todo el mando. */
    float damped (float from, float res)        { return from * fast::exp2 (fast::log2 (0.04f / from) * res); }

    /** dry: lo que pasa sin tocar. gate: lo abierta que está una Low Pass Gate, de 0 a 1. */
    float makeSections (int model, const Tuning& t, float gate, Section (&s)[4], const FilterDrawing* drawing)
    {
        const float hz = t.hz, k = damped (flat, t.res), m = t.morph, second = hz * fast::exp2 (octavesOf (m));
        const auto ends = [&s] (const Section& a, const Section& b) { s[0] = a; s[1] = b; return 0.0f; };
        switch (model)
        {
            // Los de siempre, con lo que hace OriginFilter.cpp
            case svfLow24:  return ends (lowpass (hz, 1.84776f), lowpass (hz, std::max (0.04f, svfDamping (t.res) * 0.5412f)));
            case svfHigh24: return ends (highpass (hz, 1.84776f), highpass (hz, std::max (0.04f, svfDamping (t.res) * 0.5412f)));
            case svfBand12: s[0] = bandpass (hz, svfDamping (t.res)); return 0;
            case svfHigh12: s[0] = highpass (hz, svfDamping (t.res)); return 0;
            case svfNotch:  s[0] = notch (hz, svfDamping (t.res)); return 0;
            case svfLow12:  s[0] = lowpass (hz, svfDamping (t.res)); return 0;

            // Butterworth del orden que toque; la resonancia, en la última sección. La de un polo sale de una de dos con k = 2
            case svfLow6:   s[0] = { hz, damped (2, t.res), 0, 1, 1 }; return 0;
            case svfHigh6:  { const float d = damped (2, t.res); s[0] = { hz, d, 1, 1 - d, -1 }; return 0; }
            case svfLow18:  return ends ({ hz, 2, 0, 1, 1 }, lowpass (hz, damped (1, t.res)));
            case svfHigh18: return ends ({ hz, 2, 1, -1, -1 }, highpass (hz, damped (1, t.res)));
            case svfLow36:  s[0] = lowpass (hz, 1.93185165f); s[1] = lowpass (hz, flat); s[2] = lowpass (hz, damped (0.51763809f, t.res)); return 0;
            case svfHigh36: s[0] = highpass (hz, 1.93185165f); s[1] = highpass (hz, flat); s[2] = highpass (hz, damped (0.51763809f, t.res)); return 0;
            case svfLow48:  s[0] = lowpass (hz, 1.96157056f); s[1] = lowpass (hz, 1.66293922f); s[2] = lowpass (hz, 1.11114047f); s[3] = lowpass (hz, damped (0.39018064f, t.res)); return 0;
            case svfHigh48: s[0] = highpass (hz, 1.96157056f); s[1] = highpass (hz, 1.66293922f); s[2] = highpass (hz, 1.11114047f); s[3] = highpass (hz, damped (0.39018064f, t.res)); return 0;
            case svfBand24: return ends ({ hz, k, 0, k, 0 }, bandpass (hz, k));
            case svfPeak12: s[0] = peak (hz, k); return 0;
            case svfPeak24: return ends ({ hz, k, 0, k, 0 }, bandpass (hz, k)) + 1.0f;
            case svfNotch24:
            {
                // Dos, algo separados: entre los dos queda un hueco ancho
                const float apart = fast::exp2 (0.2f * k);
                return ends (notch (hz / apart, k), notch (hz * apart, k));
            }
            case svfReject:
            {
                const float half = fast::exp2 (3.0f * m), low = hz / half, high = hz * half;
                s[0] = lowpass (low, flat); s[1] = lowpass (low, k); s[2] = highpass (high, flat); s[3] = highpass (high, k);
                return 0;
            }
            case morph24:
            {
                const auto part = [&] (float d, float level) { return stops (lowpass (hz, d), { hz, d, 0, level, 0 }, highpass (hz, d), m); };
                const float d = damped (0.76536686f, t.res);
                return ends (part (1.84775907f, 1.84775907f), part (d, std::sqrt (flat * d)));
            }
            case morphPeak:  s[0] = stops (lowpass (hz, k), peak (hz, k), highpass (hz, k), m); return 0;
            case morphNotch: s[0] = stops (lowpass (hz, k), notch (hz, k), highpass (hz, k), m); return 0;
            case morphBand:  s[0] = stops (bandpass (hz, k), peak (hz, k), notch (hz, k), m); return 0;
            case djFilter:
            {
                // En medio, los dos fuera de lo que se oye. A cada lado, uno barre entero y el otro espera
                const float place = std::clamp (fast::log2 (hz / 632.45553f) * 0.200686663f, -1.0f, 1.0f), left = std::max (0.0f, -place), right = std::max (0.0f, place);
                const float low = 45000.0f * fast::exp2 (-11.135709f * left), high = 8.0f * fast::exp2 (11.287712f * right);
                const auto part = [&] (Section x) { return between ({ x.hz, x.k, 1, 0, 0 }, x, m); };
                s[0] = part (lowpass (low, mix (flat, 1.84775907f, m)));
                s[1] = lowpass (low, damped (mix (flat, 0.76536686f, m), t.res * std::min (1.0f, 8.0f * left)));
                s[2] = part (highpass (high, mix (flat, 1.84775907f, m)));
                s[3] = highpass (high, damped (mix (flat, 0.76536686f, m), t.res * std::min (1.0f, 8.0f * right)));
                return 0;
            }
            case lowHigh:    return ends (lowpass (hz, k), highpass (second, k));
            case lowBand:    return ends (lowpass (hz, k), bandpass (second, k));
            case lowPeak:    return ends (lowpass (hz, k), peak (second, k));
            case lowNotch:   return ends (lowpass (hz, k), notch (second, k));
            case highBand:   return ends (highpass (hz, k), bandpass (second, k));
            case highPeak:   return ends (highpass (hz, k), peak (second, k));
            case highNotch:  return ends (highpass (hz, k), notch (second, k));
            case bandPeak:   return ends (bandpass (hz, k), peak (second, k));
            case bandNotch:  return ends (bandpass (hz, k), notch (second, k));
            case peakPeak:   return ends (peak (hz, k), peak (second, k));
            case peakNotch:  return ends (peak (hz, k), notch (second, k));
            case notchNotch: return ends (notch (hz, k), notch (second, k));
            case lowLow:     return ends (lowpass (hz, k), lowpass (second, k));
            case highHigh:   return ends (highpass (hz, k), highpass (second, k));
            case bandBand:   return ends (bandpass (hz, k), bandpass (second, k));

            // Las fórmulas de siempre de los ecualizadores de dos polos; las de uno, con k = 2 si no hay resonancia. A la mitad de su subida, en el corte
            case lowShelf6:   { const float a = gainOf (0.5f * decibelsOf (m)); s[0] = { hz / a, damped (2, t.res), 1, a * a - 1, a * a - 1 }; return 0; }
            case highShelf6:  { const float a = gainOf (0.5f * decibelsOf (m)); s[0] = { hz * a, damped (2, t.res), a * a, 1 - a * a, 1 - a * a }; return 0; }
            case lowShelf12:  { const float a = gainOf (0.5f * decibelsOf (m)); s[0] = { hz / std::sqrt (a), k, 1, k * (a - 1), a * a - 1 }; return 0; }
            case highShelf12: { const float a = gainOf (0.5f * decibelsOf (m)); s[0] = { hz * std::sqrt (a), k, a * a, k * (1 - a) * a, 1 - a * a }; return 0; }
            case bellFilter:  { const float a = gainOf (0.5f * decibelsOf (m)); s[0] = { hz, k / a, 1, k / a * (a * a - 1), 0 }; return 0; }
            case tiltFilter:  { const float a = gainOf (0.5f * decibelsOf (m)); s[0] = { hz, damped (2, t.res), a, 1 / a - a, 1 / a - a }; return 0; }
            // Un paso bajo con su resonancia y, al lado, lo de siempre con la fase girada igual: así se suman sin cancelarse
            case lowBoost:    { const float d = damped (flat, 0.8f * t.res); s[0] = { hz, d, 0.75f * m, -1.5f * d * m, 1.0f }; return 0; }

            case lowpassGate:
            {
                // Se oscurece y baja a la vez. Con Morph a un lado, solo lo primero; al otro, solo lo segundo
                const float level = fast::exp2 (-10.0f * (1 - gate) * std::sqrt (1 - gate)), closed = 20.0f * fast::exp2 (9.9657843f * gate);
                const float open = std::max (0.0f, 2 * m - 1), gated = std::min (1.0f, 2 * m);
                s[0] = lowpass (closed * fast::exp2 (open * fast::log2 (45000.0f / closed)), damped (1.8f, 0.8f * t.res));
                s[0].m2 = fast::exp2 (gated * fast::log2 (level));
                return 0;
            }
            case drawnFilter:
            {
                static const auto initial = FilterDrawing::initial();
                const auto& d = drawing != nullptr ? *drawing : initial;
                for (int i = 0; i < FilterDrawing::most; ++i)
                {
                    // Resonance estrecha todos los puntos a la vez; la altura de cada uno es la que se dibuja
                    const auto at = d.place (i, m);
                    const float f = hz * fast::exp2 (at.octaves), a = gainOf (0.5f * at.dB);
                    switch (d.nodes[i].kind)
                    {
                        case FilterDrawing::bell:      { const float q = damped (1.0f, 0.9f * t.res) / a; s[i] = { f, q, 1, q * (a * a - 1), 0 }; break; }
                        case FilterDrawing::lowpass:   s[i] = lowpass (f, std::max (0.03f, gainOf (-at.dB - 18.0f * t.res))); break;
                        case FilterDrawing::highpass:  s[i] = highpass (f, std::max (0.03f, gainOf (-at.dB - 18.0f * t.res))); break;
                        case FilterDrawing::lowShelf:  s[i] = { f / std::sqrt (a), k, 1, k * (a - 1), a * a - 1 }; break;
                        case FilterDrawing::highShelf: s[i] = { f * std::sqrt (a), k, a * a, k * (1 - a) * a, 1 - a * a }; break;
                        default:                       s[i] = { f, flat, 1, 0, 0 }; break;
                    }
                }
                return 0;
            }
            default: s[0] = lowpass (hz, k); return 0;
        }
    }

    // ── Los de etapas ────────────────────────────────────────────────────────────────────────────────────────────
    /** Lo mismo que Chain::ladderFeedback, entre la que hace falta para autooscilar: pasa un poco de uno al final del mando. */
    float feedback (float res)                  { const float a = 1.0f - res; return 1.0375f * (1.0f - a * std::sqrt (a)); }

    /** Un ladder de diodos: cada etapa carga a la anterior. Con todas iguales, su polinomio es s⁴+7s³+15s²+10s+1 y autooscila en √(10/7); con el primer condensador a la mitad,
        ½s⁴+4s³+10s²+8s+1 y en √2. need: la realimentación con la que autooscila. */
    struct DiodeShape { float first, turn, need, c4, c3, c2, c1; };
    constexpr DiodeShape diode24 { 1, 1.19522861f, 18.3877551f, 1, 7, 15, 10 }, acid18 { 2, 1.41421356f, 17.0f, 0.5f, 4, 10, 8 };
    const DiodeShape& diodeOf (int model)       { return model == acidLow18 ? acid18 : diode24; }

    /** Sallen-Key: s² + (3 − K)s + 1. Al final autooscila, y lo sujeta la saturación. */
    float sallenGain (float res)                { const float a = 1.0f - res, r2 = res * res; return 3.0f - flat * a * std::sqrt (a) + 0.2f * r2 * r2 * r2; }

    /** Scream: la vuelta de un Sallen-Key pasa por un paso bajo, ratio veces por encima del corte. Con él, autooscila más abajo y pide más vuelta: se corrigen los dos. */
    struct ScreamShape { float ratio, turn, need; };
    ScreamShape screamOf (float morph)
    {
        const float ratio = fast::exp2 (-1.5f + 6.0f * morph);
        return { ratio, std::sqrt (ratio / (ratio + 3.0f)), 3.0f + 1.0f / ratio - 1.0f / (ratio + 3.0f) };
    }

    // ── Los de una línea de retardo ──────────────────────────────────────────────────────────────────────────────
    constexpr bool negative (int model)
    {
        return model == combHighMinus || model == combBandMinus || model == twinMinus || model == dirtyLowMinus || model == dirtyBandMinus || model == flangeLowMinus || model == flangeHighMinus
            || model == flangeBandMinus || model == phaseLowMinus || model == phaseHighMinus || model == phaseBandMinus;
    }
    /** El polo de un paso bajo, y = y + c·(x − y), con el corte ahí. */
    float poleAt (float hz, float rate)         { return 1.0f - fast::exp2 (-2.0f * pi * 1.44269504f * hz / rate); }
    std::complex<float> through (const LoopFilter& f, float w)
    {
        const auto z = std::polar (1.0f, -w);
        const std::complex<float> low = f.tone / (1.0f - (1.0f - f.tone) * z), high = f.cut <= 0 ? 1.0f : 1.0f - f.cut / (1.0f - (1.0f - f.cut) * z);
        return low * high;
    }
    enum class Loop { low, high, band };
    constexpr Loop loopOf (int model)
    {
        switch (model)
        {
            case combHighPlus: case combHighMinus: case flangeHighPlus: case flangeHighMinus: case phaseHighPlus: case phaseHighMinus: return Loop::high;
            case combBandPlus: case combBandMinus: case flangeBandPlus: case flangeBandMinus: case phaseBandPlus: case phaseBandMinus: return Loop::band;
            default: return Loop::low;
        }
    }
    /** El filtro de la vuelta. Se mueve con el corte: suena parecido en todo el teclado. level: lo que hay que subir la vuelta para que donde más pasa sea lo pedido. */
    struct LoopShape { LoopFilter filter; float centre, level; };
    LoopShape loopShape (int model, float hz, float morph, float rate)
    {
        const float top = 0.35f * rate;
        switch (loopOf (model))
        {
            case Loop::high: { const float cut = std::min (top, hz * fast::exp2 (-4.0f + 7.0f * morph)); return { { poleAt (std::min (top, 24000.0f), rate), poleAt (cut, rate) }, std::max (hz, 1.5f * cut), 1 }; }
            case Loop::band:
            {
                const float centre = std::min (12000.0f, hz * fast::exp2 (5.0f * morph)), reach = 2.2f;
                LoopShape s { { poleAt (std::min (top, centre * reach), rate), poleAt (centre / reach, rate) }, centre, 1 };
                s.level = 1.0f / std::abs (through (s.filter, 2 * pi * centre / rate));
                return s;
            }
            default: return { { poleAt (40000.0f * fast::exp2 (-4.5f * morph), rate), 0 }, hz, 1 };
        }
    }
    /** Un periodo (o medio), menos lo que tarda en la vuelta lo que resuena. */
    float loopLength (float hz, float rate, bool minus, const LoopShape& s)
    {
        const float w = 2 * pi * std::min (std::max (s.centre, hz), 0.4f * rate) / rate;
        return std::max (3.0f, rate / hz * (minus ? 0.5f : 1.0f) + std::arg (through (s.filter, w)) / w);
    }
    float combFeedback (float res)              { const float a = 1.0f - res; return 0.992f * (1.0f - a * a); }
    /** Cuanto más resuena, más sube lo que cae en la nota y más baja lo que no: se queda a medio camino. */
    float combLevel (float f)                   { const float s = std::sqrt (1.0f - std::abs (f)); return s * (0.25f + 0.75f * s); }

    int stringsOf (int model)                   { return model == chordStrings ? 4 : model == twinPlus || model == twinMinus ? 2 : 1; }

    /** La afinación de las cuerdas y los modos, en frecuencias. */
    void chordNotes (float morph, float (&hz)[4], float root)
    {
        const float x = settled (morph * (float) (std::size (chords) - 1));
        const int i = std::min ((int) std::size (chords) - 2, (int) x);
        for (int s = 0; s < 4; ++s) hz[s] = root * fast::exp2 (mix (chords[i].notes[s], chords[i + 1].notes[s], x - (float) i) / 12.0f);
    }
    struct Modes { float hz[8], level[8], k; };
    Modes modesOf (const Tuning& t)
    {
        const float x = settled (t.morph * (float) (std::size (materials) - 1));
        const int i = std::min ((int) std::size (materials) - 2, (int) x);
        Modes m;
        m.k = 0.12f * fast::exp2 (-7.0f * t.res);
        float power = 0;
        for (int j = 0; j < 8; ++j)
        {
            const auto &a = materials[i], &b = materials[i + 1];
            m.hz[j] = t.hz * fast::exp2 (mix (fast::log2 (a.ratio[j]), fast::log2 (b.ratio[j]), x - (float) i));
            // Los que se salen por arriba se apagan antes de llegar
            m.level[j] = mix (a.level[j], b.level[j], x - (float) i) * unit ((30000.0f - m.hz[j]) / 10000.0f);
            m.hz[j] = std::min (m.hz[j], 30000.0f);
            power += m.level[j] * m.level[j];
        }
        const float level = 0.5f * std::sqrt (m.k / std::max (0.01f, power));
        for (auto& l : m.level) l *= level;
        return m;
    }

    /** Las salas: el periodo del corte es la línea más larga. Van a la frecuencia de los osciladores, la mitad que aquí. */
    float roomSize (float hz, float rate)       { return 0.5f * rate / std::max (lowestComb, hz); }
    /** Lo que tarda en apagarse 60 dB, en segundos. */
    float roomDecay (float res)                 { return 0.08f * fast::exp2 (6.6f * res); }

    // ── Los que van por su cuenta ────────────────────────────────────────────────────────────────────────────────
    /** Cuánto de lo limpio y de lo multiplicado: de un trémolo a fondo a solo las bandas laterales, con la misma potencia. */
    void ringParts (float morph, float& still, float& turning)  { still = 0.81649658f * (1.0f - morph); turning = std::sqrt (2.0f * (1.0f - still * still)); }
    /** Lo que se realimenta en cada paso de un Sample & Hold: con el signo cambiado, resuena en la mitad de su frecuencia, que es donde está el corte. */
    float holdFeedback (float res)              { return 0.93f * (1.0f - (1.0f - res) * (1.0f - res)); }
    float holdLevel (float r)                   { return (1.0f + r) * std::sqrt (std::sqrt (1.0f - r)); }
}

//==============================================================================
FilterDrawing FilterDrawing::initial()
{
    FilterDrawing d;
    d.nodes[0] = { lowpass, { { 1.5f, 2.0f }, { 3.5f, -3.0f } } };
    d.nodes[1] = { bell, { { -1.0f, 12.0f }, { 1.6f, 15.0f } } };
    d.nodes[2] = { bell, { { 0.8f, 15.0f }, { -1.4f, 10.0f } } };
    d.nodes[3] = { bell, { { 0.0f, -18.0f }, { 0.4f, -24.0f } } };
    return d;
}

const char* FilterDrawing::kindName (int kind)
{
    static constexpr const char* names[] = { "None", "Bell", "Lowpass", "Highpass", "Low Shelf", "High Shelf" };
    static_assert (std::size (names) == numKinds);
    return names[std::clamp (kind, 0, (int) numKinds - 1)];
}

std::string FilterDrawing::text() const
{
    std::string s;
    for (const auto& n : nodes)
    {
        s += (s.empty() ? "" : " ") + std::to_string (n.kind);
        for (const auto& p : n.at) s += " " + std::to_string (std::lround (1000.0f * p.octaves)) + " " + std::to_string (std::lround (1000.0f * p.dB));
    }
    return s;
}

bool FilterDrawing::read (const std::string& s)
{
    FilterDrawing d;
    const char* p = s.c_str();
    const auto next = [&p] (long& v) { char* end = nullptr; v = std::strtol (p, &end, 10); const bool ok = end != p; p = end; return ok; };
    for (auto& n : d.nodes)
    {
        long v[5];
        for (long& x : v) if (! next (x)) return false;
        if (v[0] < 0 || v[0] >= numKinds) return false;
        n.kind = (int) v[0];
        for (int i = 0; i < 2; ++i) n.at[i] = { std::clamp ((float) v[1 + 2 * i] / 1000.0f, -reach, reach), std::clamp ((float) v[2 + 2 * i] / 1000.0f, lowest, highest) };
    }
    *this = d;
    return true;
}

void FilterDrawingBox::write (const FilterDrawing& d)
{
    const auto v = version.load (std::memory_order_relaxed);
    version.store (v + 1, std::memory_order_relaxed);
    std::atomic_thread_fence (std::memory_order_release);
    for (size_t i = 0; i < data.size(); ++i)
    {
        const auto& n = d.nodes[i];
        const float values[] = { (float) n.kind, n.at[0].octaves, n.at[0].dB, n.at[1].octaves, n.at[1].dB };
        for (size_t j = 0; j < 5; ++j) data[i][j].store (values[j], std::memory_order_relaxed);
    }
    version.store (v + 2, std::memory_order_release);
}

void FilterDrawingBox::read (FilterDrawing& into, unsigned& seen) const
{
    const auto v = version.load (std::memory_order_acquire);
    if (v == seen || (v & 1u) != 0) return;
    FilterDrawing d;
    for (size_t i = 0; i < data.size(); ++i)
    {
        float x[5];
        for (size_t j = 0; j < 5; ++j) x[j] = data[i][j].load (std::memory_order_relaxed);
        d.nodes[i] = { (int) x[0], { { x[1], x[2] }, { x[3], x[4] } } };
    }
    std::atomic_thread_fence (std::memory_order_acquire);
    if (version.load (std::memory_order_relaxed) != v) return;
    into = d;
    seen = v;
}

//==============================================================================
SectionShape sectionShape (int model)
{
    switch (model)
    {
        case svfLow24: case svfHigh24: case svfLow18: case svfHigh18: case svfBand24: case svfPeak24: return { 2, 0, 2 };
        case svfNotch24: return { 2, 0, 3 };
        case svfLow36: case svfHigh36: return { 3, 0, 4 };
        case svfLow48: case svfHigh48: return { 4, 0, 8 };
        case svfReject: return { 4, 4, 0 };
        case djFilter: case drawnFilter: return { 4, 0, 0 };
        case lowBand: case highBand: case bandBand: return { 2, 2, 0 };
        case morph24: case lowHigh: case lowPeak: case lowNotch: case highPeak: case highNotch: case bandPeak: case bandNotch: case peakPeak: case peakNotch: case notchNotch: case lowLow: case highHigh: return { 2, 0, 0 };
        default: return {};
    }
}

//==============================================================================
const ModelInfo& modelInfo (int model)          { return table[std::clamp (model, 0, (int) std::size (table) - 1)]; }

bool areKin (int a, int b)
{
    const auto &x = modelInfo (a), &y = modelInfo (b);
    return x.family == y.family && x.place == y.place && x.morphs == y.morphs && std::strcmp (x.morph, y.morph) == 0 && std::strcmp (x.stops, y.stops) == 0;
}

std::vector<int> byFamily (Family f)
{
    // Lo que se guarda es el número, así que los que llegaron después van al final de la tabla: aquí, cada uno a su sitio. Primero por lo que es y después por su pendiente
    std::vector<int> list;
    for (int m = 0; m < numFilterModels; ++m) if (table[m].family == f) list.push_back (m);
    const auto place = [] (int m)
    {
        static constexpr const char* kinds[] = { "Lowpass", "Highpass", "Bandpass", "Peak", "Notch" };
        const char* const brief = table[m].brief;
        int kind = 9;
        for (int i = 4; i >= 0; --i) if (std::strncmp (brief, kinds[i], std::strlen (kinds[i])) == 0) kind = i;
        const char* const last = std::strrchr (brief, ' ');
        const int slope = last != nullptr ? std::atoi (last + 1) : 0;
        return kind * 100 + (kind < 9 ? slope : 0);
    };
    if (f == Family::ladder || f == Family::lowpass || f == Family::highpass || f == Family::band) std::stable_sort (list.begin(), list.end(), [&] (int a, int b) { return place (a) < place (b); });
    return list;
}

std::vector<std::string> modelNames()
{
    std::vector<std::string> names;
    for (auto& m : table) names.push_back (m.name);
    return names;
}

const char* familyName (Family f)
{
    static constexpr const char* names[] = { "Ladder", "Analog", "Lowpass", "Highpass", "Bandpass, Peak & Notch", "Morphing", "Dual", "EQ", "Vocal", "Comb", "Flanger", "Phaser", "Space & Resonators", "Digital & Special" };
    static_assert (std::size (names) == (size_t) Family::numFamilies);
    return names[(int) f];
}

const char* familyHelp (Family f)
{
    static constexpr const char* help[] = { "Warm, squelches when driven", "Diode, OTA, Sallen-Key and CMOS circuits", "Clean, from 6 to 48 dB per octave", "Clean, from 6 to 48 dB per octave", "Clean", "One knob goes through three shapes",
                                            "Two filters in one, tied by an offset", "Shelves, bell and tilt", "Resonances that make a vowel", "Tuned delays that ring like a string", "Notches from a short delay",
                                            "Notches from allpass stages", "Small rooms, strings and bodies", "Ring, shift, hold and gate" };
    static_assert (std::size (help) == (size_t) Family::numFamilies);
    return help[(int) f];
}

PlaceRange rangeOf (Place p)
{
    switch (p)
    {
        case Place::lowpass:  return { 2000, 90, 21000 };
        case Place::highpass: return { 250, 15, 5000 };
        case Place::middle:   return { 900, 60, 8000 };
        case Place::low:      return { 150, 15, 2000 };
        case Place::high:     return { 4000, 500, 12000 };
        case Place::note:     return { 261.6256f, 31, 6000 };
        case Place::throat:   return { 1000, 200, 6000 };
        case Place::room:     return { 55, 20, 1500 };
        default:              return { 632.45553f, 600, 660 };             // DJ Filter: empieza en medio, sin filtrar
    }
}

//==============================================================================
namespace
{
    std::string trimmed (float x, int decimals, const char* unit, bool sign)
    {
        char text[48];
        std::snprintf (text, sizeof (text), sign ? "%+.*f%s" : "%.*f%s", decimals, (double) (std::abs (x) < 0.5f * std::pow (10.0f, (float) -decimals) ? 0.0f : x), unit);
        return text;
    }
    /** Un trozo de un texto partido por barras. */
    std::string piece (const char* text, int which)
    {
        for (; which > 0 && *text != 0; ++text) if (*text == '|') --which;
        const char* end = text;
        while (*end != 0 && *end != '|') ++end;
        return { text, end };
    }
    std::string lower (std::string s)           { for (auto& c : s) if (c >= 'A' && c <= 'Z') c = (char) (c + 32); return s; }
    constexpr const char *vowels = "AEIOU", *mouth = "UOAEI";
}

std::string morphText (int model, float v)
{
    const auto& info = modelInfo (model);
    const float m = unit (0.01f * v);
    const auto letters = [v] (const char* list)
    {
        // La vocal, o las dos entre las que está
        const float x = v * 0.04f;
        const int near = std::clamp ((int) std::floor (x + 0.5f), 0, 4), other = std::clamp (x > (float) near ? near + 1 : near - 1, 0, 4);
        return std::abs (x - (float) near) < 0.12f ? std::string (1, list[near]) : std::string (1, list[std::min (near, other)]) + "-" + list[std::max (near, other)];
    };
    const auto named = [m] (const auto& list)
    {
        const float x = settled (m * (float) (std::size (list) - 1));
        const int near = (int) std::floor (x + 0.5f), low = std::min ((int) x, (int) std::size (list) - 2);
        return std::abs (x - (float) near) < 0.02f ? std::string (list[near].name) : std::string (list[low].name) + " - " + list[low + 1].name;
    };
    switch (info.morphs)
    {
        case Morphs::vowels:    return letters (vowels);
        case Morphs::talk:      return letters (mouth);
        case Morphs::octaves:   return trimmed (info.kernel == Kernel::dirty ? combOctaves (m) : octavesOf (m), 1, " oct", true);
        case Morphs::semitones: return trimmed (semitonesOf (m), 1, " st", true);
        case Morphs::gain:      return trimmed (decibelsOf (m), 1, " dB", true);
        case Morphs::width:     return trimmed (6 * m, 1, " oct", false);
        case Morphs::stages:    return trimmed (smearsOf (m), 1, "", false);
        case Morphs::taps:      return trimmed (tapsOf (m), 1, "", false);
        case Morphs::spread:    return trimmed (spreadOf (m), 2, " st", false);
        case Morphs::bits:      return trimmed (bitsOf (m), 1, " bit", false);
        case Morphs::slope:     return trimmed (12 + 12 * m, 0, " dB/oct", false);
        case Morphs::chord:     return named (chords);
        case Morphs::material:  return named (materials);
        case Morphs::stops:     for (int i = 0; i < 3; ++i) if (std::abs (v - 50.0f * (float) i) < 0.5f) return piece (info.stops, i); [[fallthrough]];
        default:                return trimmed (v, 0, " %", false);
    }
}

bool morphValue (int model, const std::string& typed, float& value)
{
    const auto& info = modelInfo (model);
    std::string text = lower (typed);
    text.erase (0, text.find_first_not_of (" \t"));
    if (const auto last = text.find_last_not_of (" \t"); last != std::string::npos) text.erase (last + 1);
    if (text.empty()) return false;
    const auto put = [&value] (float v) { value = std::clamp (v, 0.0f, 100.0f); return true; };
    // El nombre entero o, si no, el primero que empiece así: «major» no es «major 9»
    const auto byName = [&] (const auto& list)
    {
        for (bool whole : { true, false })
            for (size_t i = 0; i < std::size (list); ++i)
                if (const auto name = lower (list[i].name); whole ? name == text : name.rfind (text, 0) == 0) return put (100.0f * (float) i / (float) (std::size (list) - 1));
        return false;
    };
    if (info.morphs == Morphs::vowels || info.morphs == Morphs::talk)
    {
        // Una vocal, o entre dos: «a-e»
        const auto letters = lower (info.morphs == Morphs::talk ? mouth : vowels);
        const auto one = letters.find (text[0]), two = text.size() == 3 && text[1] == '-' ? letters.find (text[2]) : one;
        if ((text.size() == 1 || text.size() == 3) && one != std::string::npos && two != std::string::npos) return put (12.5f * (float) (one + two));
    }
    if (info.morphs == Morphs::chord && byName (chords)) return true;
    if (info.morphs == Morphs::material && byName (materials)) return true;
    if (info.morphs == Morphs::stops) for (int i = 0; i < 3; ++i) if (lower (piece (info.stops, i)) == text) return put (50.0f * (float) i);

    char* end = nullptr;
    const float x = std::strtof (text.c_str(), &end);
    if (end == text.c_str() || ! std::isfinite (x)) return false;
    if (std::strchr (end, '%') != nullptr) return put (x);
    switch (info.morphs)
    {
        case Morphs::octaves:   return put (info.kernel == Kernel::dirty ? (x + 6.0f) / 0.06f : (x + 4.0f) / 0.08f);
        case Morphs::semitones: return put ((x + 24.0f) / 0.48f);
        case Morphs::gain:      return put ((x + 24.0f) / 0.48f);
        case Morphs::width:     return put (x / 0.06f);
        case Morphs::stages:    return put ((x - 1.0f) / 0.07f);
        case Morphs::taps:      return put ((x - 2.0f) / 0.1f);
        case Morphs::spread:    return put (100.0f * std::sqrt (std::max (0.0f, x) / 12.0f));
        case Morphs::bits:      return put ((16.0f - x) / 0.145f);
        case Morphs::slope:     return put ((x - 12.0f) / 0.12f);
        default:                return put (x);
    }
}

std::string describeModel (int model)
{
    static constexpr const char* kernels[] = { "early", "sections", "ota", "diode", "state", "sallen", "scream", "strings", "dirty", "flanger", "phaser", "diffusor", "tank", "modal", "ring", "shifter", "hold" };
    const auto& i = modelInfo (model);
    const auto place = rangeOf (i.place);
    std::string s = "{\"model\": " + std::to_string (model);
    const auto text = [&s] (const char* key, const std::string& value) { s += std::string (", \"") + key + "\": \"" + value + "\""; };
    const auto number = [&s] (const char* key, float value) { char t[40]; std::snprintf (t, sizeof (t), "%.6g", (double) value); s += std::string (", \"") + key + "\": " + t; };
    text ("name", i.name); text ("brief", i.brief); text ("family", familyName (i.family)); text ("kernel", kernels[(int) i.kernel]); text ("morph", i.morph);
    number ("start", i.start); number ("res", i.res); number ("hz", place.start); number ("low", place.low); number ("high", place.high); number ("cost", i.cost);
    number ("curve", hasCurve (model)); number ("line", usesLine (model)); number ("hot", foldsHighs (model));
    s += ", \"text\": [";
    for (float v : { 0.0f, 25.0f, 50.0f, 75.0f, 100.0f, i.start }) s += (v == 0 && s.back() == '[' ? "\"" : ", \"") + morphText (model, v) + "\"";
    return s + "]}";
}

float settled (float x)
{
    const float whole = std::floor (x), f = unit ((x - whole - 0.35f) / 0.3f);
    return whole + f * f * (3.0f - 2.0f * f);
}

//==============================================================================
bool usesLine (int model)
{
    const auto k = modelInfo (model).kernel;
    return isComb (model) || k == Kernel::strings || k == Kernel::dirty || k == Kernel::flanger || k == Kernel::diffusor || k == Kernel::tank;
}

bool foldsHighs (int model)
{
    const auto k = modelInfo (model).kernel;
    return isLadder (model) || k == Kernel::ota || k == Kernel::diode || k == Kernel::state || k == Kernel::sallen || k == Kernel::scream || k == Kernel::dirty || k == Kernel::ring || k == Kernel::shifter || k == Kernel::hold
        || k == Kernel::diffusor || k == Kernel::tank;
}

bool hasCurve (int model)
{
    const auto k = modelInfo (model).kernel;
    return k != Kernel::ring && k != Kernel::shifter && k != Kernel::tank;
}

int statesOf (int model)
{
    switch (modelInfo (model).kernel)
    {
        case Kernel::early:     return 6;
        case Kernel::sections:  return 2 * sectionShape (model).count;
        case Kernel::ota:       return 8;
        case Kernel::diode:     return 10;
        case Kernel::state:     return 4;
        case Kernel::sallen:    return 4;
        case Kernel::scream:    return 4;
        case Kernel::strings:   return 2 * stringsOf (model);
        case Kernel::dirty:     return 3;
        case Kernel::flanger:   return 2;
        case Kernel::phaser:    return 14;
        case Kernel::diffusor:  return 1;
        case Kernel::tank:      return 8;
        case Kernel::modal:     return 16;
        case Kernel::ring:      return 2;
        case Kernel::shifter:   return 14;
        case Kernel::hold:      return 3;
    }
    return 0;
}

void PhaseNetwork::prepare (float highRate)
{
    if (highRate == rate) return;
    rate = highRate;
    // Dos cadenas de seis pasatodos de primer orden: entre las dos, 90° ± 0,23 de 17 Hz a 20 kHz (la otra banda queda a −54 dB). Los polos, buscados para esto, van en
    // hercios sobre el eje que ya dobla la transformada bilineal: por eso aquí no hay tangente
    static constexpr float one[] = { 6.1746536f, 48.8395964f, 207.871071f, 862.495016f, 3595.65736f, 16781.3003f }, two[] = { 21.7753073f, 101.611802f, 423.576447f, 1757.53978f, 7481.40802f, 59183.4401f };
    for (int i = 0; i < poles; ++i)
    {
        const float g = pi * one[i] / rate, h = pi * two[i] / rate;
        a[i] = f4 (g / (1 + g));
        b[i] = f4 (h / (1 + h));
    }
}

//==============================================================================
void aimModel (int model, const Tuning& t, float rate, ModelMoves& moves, float perStep, float seconds, bool jump, const FilterDrawing* drawing)
{
    const auto& info = modelInfo (model);
    float to[ModelMoves::most];
    int n = 0;
    const auto put = [&] (std::initializer_list<float> values) { for (float v : values) to[n++] = v; };
    // El corte, prevenido: algunos piden más de lo que cabe (el segundo filtro de un Dual, cuatro octavas arriba)
    const auto cut = [rate] (float hz) { return fastTan (pi * std::clamp (hz, 4.0f, 0.42f * rate) / rate); };
    const auto one = [&cut] (float hz) { const float g = cut (hz); return g / (1 + g); };
    const float fatness = info.morphs == Morphs::fat ? t.morph : 0.0f, turn = pi * t.hz / rate;
    const auto put5 = [&] (const Section& s) { put ({ cut (s.hz), s.k, s.m0, s.m1, s.m2 }); };
    switch (info.kernel)
    {
        case Kernel::early:
            // Los SVF de siempre, cuando llevan Fat, son dos secciones como las demás
            if (wasPlain (model))
            {
                Section s[4];
                put ({ makeSections (model, t, 0, s, nullptr), fatness });
                for (int i = 0; i < sectionShape (model).count; ++i) put5 (s[i]);
            }
            break;
        case Kernel::sections:
        {
            float gate = 0;
            if (model == lowpassGate)
            {
                // Como su fotocélula: abre en unos 3 ms y cierra en 70, o en 400 cuando ya queda poca luz
                gate = unit (fast::log2 (t.hz / 20.0f) * 0.100343332f);
                if (! jump && moves.used > 7)
                {
                    const float before = moves.r[7].target, slow = gate > before ? 0.003f : 0.07f + 0.35f * (1 - before) * (1 - before);
                    gate = before + (gate - before) * std::min (1.0f, seconds / (slow + seconds));
                }
            }
            Section s[4];
            put ({ makeSections (model, t, gate, s, drawing), fatness });
            for (int i = 0; i < sectionShape (model).count; ++i) put5 (s[i]);
            if (model == lowpassGate) put ({ gate });
            break;
        }
        // Al autooscilar, la saturación baja el tono: se le devuelve lo medido, y con Key Track al 100 % se puede tocar. turn: π · corte entre frecuencia
        case Kernel::ota:
        {
            const float f = feedback (t.res), past = std::max (0.0f, f - 1.0f) / 0.0375f * (1.0f - fatness * (0.86f - 0.344f * fatness));
            put ({ cut (t.hz) * (1.0f + past * (0.0378f - turn * (0.145f - 0.19f * turn))), 4.0f * f, fatness });
            break;
        }
        case Kernel::diode:
        {
            const auto& d = diodeOf (model);
            const float f = feedback (t.res), k = d.need * f, level = 1.0f + 0.5f * k, past = std::max (0.0f, f - 1.0f) / 0.0375f;
            const float flatness = model == acidLow18 ? 0.0335f - turn * (0.125f - 0.14f * turn) : 0.0125f - 0.035f * turn;
            put ({ cut (t.hz) / d.turn * (1.0f + past * flatness), k, level, t.morph * (1.0f - level / (1.0f + k)), cut (0.5f * t.hz) });
            break;
        }
        case Kernel::state:
        {
            const float k = model == cmosMorph ? damped (flat, t.res) : 0.06f + (flat - 0.06f) * fast::exp2 (-4.0f * t.res);
            Section s = bandpass (t.hz, k);
            if (info.morphs == Morphs::stops) s = stops (lowpass (t.hz, k), notch (t.hz, k), highpass (t.hz, k), t.morph);
            // Aquí, por lo alto, la banda y lo bajo: h = x − k·b − l
            put ({ cut (t.hz), k, s.m0, s.m1 + s.m0 * k, s.m2 + s.m0, fatness });
            break;
        }
        case Kernel::sallen:
        {
            const float bite = fast::exp2 (2.5f * t.morph), k = sallenGain (t.res);
            put ({ cut (t.hz) * (1.0f + 5.0f * std::max (0.0f, k - 3.0f) * (0.002f - 0.2f * turn * turn)), k, bite * bite });
            break;
        }
        case Kernel::scream:
        {
            const auto s = screamOf (t.morph);
            const float loop = 0.35f + 0.95f * t.res, past = std::max (0.0f, loop - 1.0f) / 0.3f, m = t.morph;
            const float base = cut (t.hz) / s.turn * (1.0f + past * (0.0105f + m * (0.004f + 0.013f * m) - turn * (0.15f + 0.085f * m + (0.12f + 0.06f * m) * turn)));
            put ({ base, s.need * loop, base * s.ratio });
            break;
        }
        case Kernel::strings:
        {
            const int strings = stringsOf (model);
            const auto shape = loopShape (model, t.hz, model == twinPlus || model == twinMinus || model == chordStrings ? 0.35f : t.morph, rate);
            const float f = combFeedback (t.res);
            float hz[4] = { t.hz };
            if (model == chordStrings) chordNotes (t.morph, hz, t.hz);
            else if (strings == 2) hz[1] = t.hz * fast::exp2 (semitonesOf (t.morph) / 12.0f);
            put ({ f * shape.level * (negative (model) ? -1.0f : 1.0f), shape.filter.tone, shape.filter.cut, combLevel (f) * (loopOf (model) == Loop::band ? 1.6f : 1.0f) / std::sqrt ((float) strings) });
            for (int i = 0; i < strings; ++i)
            {
                const float note = std::max (lowestComb, hz[i]);
                auto mine = shape;
                mine.centre = std::max (note, shape.filter.cut > 0 ? shape.centre : note);
                put ({ loopLength (note, rate, negative (model), mine) });
            }
            break;
        }
        case Kernel::dirty:
        {
            const bool band = model == dirtyBandPlus || model == dirtyBandMinus;
            const float comb = std::max (lowestComb, t.hz * fast::exp2 (combOctaves (t.morph))), f = 1.15f * (1.0f - (1.0f - t.res) * (1.0f - t.res));
            // En la vuelta, la media de la curva tarda media muestra
            put ({ cut (t.hz), band ? 0.7f : 1.0f, std::max (3.0f, rate / comb * (negative (model) ? 0.5f : 1.0f) - 0.5f), negative (model) ? -f : f, std::sqrt (1.0f - 0.6f * std::min (1.0f, f)) });
            break;
        }
        case Kernel::flanger:
        {
            const float hz = std::max (lowestComb, t.hz), f = 0.96f * (1.0f - (1.0f - t.res) * (1.0f - t.res));
            const auto shape = loopShape (model, hz, t.morph, rate);
            // Lo que va por fuera no lleva el filtro de la vuelta: la línea mide el periodo justo
            put ({ negative (model) ? -f : f, shape.filter.tone, shape.filter.cut, 0.70710678f * std::sqrt (1.0f - f), std::max (3.0f, rate / hz * (negative (model) ? 0.5f : 1.0f)) });
            break;
        }
        case Kernel::phaser:
        {
            const float f = 0.94f * (1.0f - (1.0f - t.res) * (1.0f - t.res));
            const bool band = loopOf (model) == Loop::band, high = loopOf (model) == Loop::high;
            const float around = t.hz * fast::exp2 (6.0f * t.morph - 3.0f);
            const float top = model == phaseStages ? 60000.0f : band ? 2.2f * around : high ? 60000.0f : 40000.0f * fast::exp2 (-6.0f * t.morph), low = band ? around / 2.2f : high ? t.hz * fast::exp2 (7.0f * t.morph - 5.0f) : 0.0f;
            put ({ one (t.hz), negative (model) ? -f : f, one (std::min (top, 60000.0f)), low > 0 ? one (std::min (low, 60000.0f)) : 0.0f, 0.70710678f * std::sqrt (1.0f - f), model == phaseStages ? tapsOf (t.morph) : 8.0f });
            break;
        }
        case Kernel::diffusor:
            put ({ smearing (t.res), smearsOf (t.morph), std::max (18.0f, 0.5f * rate / std::max (2.0f * lowestComb, t.hz)) });
            break;
        case Kernel::tank:
        {
            const float size = roomSize (t.hz, rate), decay = roomDecay (t.res), own = 0.5f * rate;
            // Cada línea pierde en una vuelta lo que le toca por larga: así todas se apagan a la vez. El círculo de pasatodos mide lo que todas juntas
            static constexpr float ratio[] = { 0.97185f, 0.7863f, 0.645f, 0.5203f };
            const auto after = [&] (float turns) { return fast::exp2 (-9.96578428f * turns * size / (own * decay)); };
            put ({ size });
            for (float r : ratio) put ({ after (model == allpassLoop ? 3.15f : r) });
            // Lo que se junta dando vueltas: que una sala larga no suene más que una corta
            const float g = after (model == allpassLoop ? 3.15f : 0.73f);
            put ({ poleAt (18000.0f * fast::exp2 (-4.5f * t.morph), own), std::sqrt (1.0f - g * g) });
            break;
        }
        case Kernel::modal:
        {
            const auto m = modesOf (t);
            put ({ m.k });
            for (float hz : m.hz) put ({ cut (hz) });
            for (float l : m.level) put ({ l });
            break;
        }
        case Kernel::ring:
        {
            float still = 0, turning = flat, apart = 1;
            if (model == ringWide) apart = fast::exp2 (spreadOf (t.morph) / 24.0f);
            else ringParts (t.morph, still, turning);
            put ({ t.hz / apart / rate, t.hz * apart / rate, still, turning, 0.9f * t.res });
            break;
        }
        case Kernel::shifter:
        {
            const bool pole = model == barberPole;
            const float side = 2.0f * t.morph - 1.0f, f = 0.9f * t.res;
            put ({ (pole ? 0.001f * t.hz : t.hz) / rate, side, f, pole ? 1.0f : 0.0f, std::sqrt ((2.0f / (1.0f + side * side)) * (pole ? 0.5f : 1.0f) * (1.0f - 0.7f * f)) });
            break;
        }
        case Kernel::hold:
        {
            const float r = holdFeedback (t.res);
            // El escalón, para una señal que entra a 0,6: con 16 bits o más no hay
            put ({ 2.0f * t.hz / rate, r, holdLevel (r), t.morph <= 0 ? 1.0f / 8388608.0f : fast::exp2 (1.0f - bitsOf (t.morph)) });
            break;
        }
    }
    moves.used = n;
    for (int i = 0; i < n; ++i) { if (jump) moves.r[i].jump (to[i]); else moves.r[i].aim (to[i], perStep); }
}

//==============================================================================
static constexpr float drawnRate = 192000.0f;
/** La tangente de una frecuencia: con ella, lo que se dibuja dobla arriba igual que lo que suena. */
static float bent (float hz)                    { return std::tan (pi * std::clamp (hz, 4.0f, 0.42f * drawnRate) / drawnRate); }

ModelCurve::ModelCurve (int model_, const Tuning& tuning, const FilterDrawing* drawing)  : model (model_), t (tuning)
{
    const auto& info = modelInfo (model);
    const auto keep = [this] (const Section& s) { parts[count++] = { bent (s.hz), s.k, s.m0, s.m1, s.m2 }; };
    switch (info.kernel)
    {
        case Kernel::early: case Kernel::sections:
        {
            Section list[4];
            const auto shape = sectionShape (model);
            dry = makeSections (model, t, unit (fast::log2 (t.hz / 20.0f) * 0.100343332f), list, drawing);
            fresh = shape.fresh;
            for (int i = 0; i < shape.count; ++i) keep (list[i]);
            break;
        }
        case Kernel::state:
        {
            const float k = model == cmosMorph ? damped (flat, t.res) : 0.06f + (flat - 0.06f) * fast::exp2 (-4.0f * t.res);
            keep (info.morphs == Morphs::stops ? stops (lowpass (t.hz, k), notch (t.hz, k), highpass (t.hz, k), t.morph) : bandpass (t.hz, k));
            break;
        }
        case Kernel::modal:
        {
            const auto m = modesOf (t);
            fresh = 0xfeu;
            for (int i = 0; i < 8; ++i) keep ({ m.hz[i], m.k, 0, m.level[i], 0 });
            break;
        }
        case Kernel::strings: case Kernel::flanger: case Kernel::dirty: case Kernel::phaser: aimModel (model, t, drawnRate, moves, 0, 0, true); break;
        default: break;
    }
}

std::complex<float> ModelCurve::at (float hz) const
{
    using C = std::complex<float>;
    const auto& info = modelInfo (model);
    const float w = 2 * pi * hz / drawnRate, up = std::tan (0.5f * w);
    const auto over = [up] (float cutoff) { return C (0.0f, up / bent (cutoff)); };
    switch (info.kernel)
    {
        case Kernel::early: case Kernel::sections: case Kernel::state: case Kernel::modal:
        {
            C sum = dry, chain = 1.0f;
            for (int i = 0; i < count; ++i)
            {
                if (((fresh >> i) & 1u) != 0) { sum += chain; chain = 1.0f; }
                const auto& s = parts[i];
                const C x (0.0f, up / s.turn);
                chain *= s.m0 + (s.m1 * x + s.m2) / (x * x + s.k * x + 1.0f);
            }
            return sum + chain;
        }
        case Kernel::ota:
        {
            const float k = std::min (3.98f, 4.0f * feedback (t.res));
            const C p = 1.0f / (1.0f + over (t.hz)), p2 = p * p, u = (1.0f + (0.5f + 0.5f * t.morph) * k) / (1.0f + k * p2 * p2);
            switch (model)
            {
                case otaLow12:  return u * p2;
                case otaBand12: return u * 2.0f * (p - p2);
                case otaHigh24: { const C q = 1.0f - p; return u * q * q * q * q; }
                default:        return u * p2 * p2;
            }
        }
        case Kernel::diode:
        {
            const auto& d = diodeOf (model);
            const float whole = d.need * feedback (t.res), k = std::min (0.995f * d.need, whole), level = 1.0f + 0.5f * whole;
            const C s = over (t.hz) * d.turn, v = 1.0f / ((((d.c4 * s + d.c3) * s + d.c2) * s + d.c1) * s + 1.0f + k), b = over (0.5f * t.hz);
            return level * v * (model == acidLow18 ? 0.5f * (s + 2.0f) : C (1.0f)) + t.morph * (1.0f - level / (1.0f + whole)) / (b * b + flat * b + 1.0f);
        }
        case Kernel::sallen:
        {
            const C s = over (t.hz);
            return (model == sallenHigh ? s * s : C (1.0f)) / (s * s + std::max (0.01f, 3.0f - sallenGain (t.res)) * s + 1.0f);
        }
        case Kernel::scream:
        {
            const auto shape = screamOf (t.morph);
            const float k = shape.need * std::min (0.985f, 0.35f + 0.95f * t.res);
            const C s = over (t.hz) * shape.turn;
            return (model == screamBand ? s : C (1.0f)) / (s * s + (3.0f - k / (1.0f + s / shape.ratio)) * s + 1.0f);
        }
        case Kernel::strings:
        case Kernel::flanger:
        {
            const auto& m = moves;
            const C back = m.r[0].target * through ({ m.r[1].target, m.r[2].target }, w);
            if (info.kernel == Kernel::flanger) { const C late = std::polar (1.0f, -w * m.r[4].target); return m.r[3].target * (1.0f + (negative (model) ? -1.0f : 1.0f) * late / (1.0f - back * late)); }
            C sum;
            for (int i = 4; i < m.used; ++i) sum += 1.0f / (1.0f - back * std::polar (1.0f, -w * m.r[i].target));
            return m.r[3].target * sum;
        }
        case Kernel::dirty:
        {
            const auto& m = moves;
            const bool band = model == dirtyBandPlus || model == dirtyBandMinus;
            const float k = m.r[1].target, most = band ? 1.0f : 1.1547f;             // lo que más sube el paso bajo con esa amortiguación
            const C s = over (t.hz), h = (band ? k * s : C (1.0f)) / (s * s + k * s + 1.0f);
            const float f = std::clamp (m.r[3].target, -0.97f / most, 0.97f / most);
            return m.r[4].target * h / (1.0f - f * h * std::polar (1.0f, -w * (m.r[2].target + 0.5f)));
        }
        case Kernel::phaser:
        {
            const auto& m = moves;
            const auto pole = [up] (float one) { const float g = one / std::max (1.0e-6f, 1.0f - one); return g <= 0 ? C (0.0f) : 1.0f / (1.0f + C (0.0f, up / g)); };
            const C turn = 2.0f * pole (m.r[0].target) - 1.0f, loop = pole (m.r[2].target) * (1.0f - pole (m.r[3].target));
            const int whole = std::min (10, 2 * (int) (0.5f * m.r[5].target));
            C tap = 1.0f;
            for (int i = 0; i < whole; ++i) tap *= turn;
            tap += (tap * turn * turn - tap) * (0.5f * (m.r[5].target - (float) whole));
            const float f = m.r[1].target;
            return m.r[4].target * (1.0f + (negative (model) ? -1.0f : 1.0f) * tap / (1.0f - f * loop * tap));
        }
        case Kernel::diffusor:
        {
            // En las etapas que hacen falta, enteras, no quita nada; en la que está a medias, sí
            const float a = smearing (t.res), n = smearsOf (t.morph), size = std::max (18.0f, 0.5f * drawnRate / std::max (2.0f * lowestComb, t.hz));
            C h = std::cos (0.5f * w) * 0.5f * (1.0f + std::cos (w));         // bajar a la mitad y volver a subir
            for (int j = 0; j < mostSmears; ++j)
            {
                const C z = std::polar (1.0f, -2.0f * w * std::max (3.0f, size * smearRatios[j]));
                h *= 1.0f + unit (n - (float) j) * ((a + z) / (1.0f + a * z) - 1.0f);
            }
            return h;
        }
        case Kernel::hold:
        {
            // Lo que llega de cada frecuencia a sí misma; lo que se dobla no se dibuja
            const float r = holdFeedback (t.res), period = 2 * pi * hz / (2 * t.hz), half = 0.5f * period;
            const C h = holdLevel (r) / (1.0f + r * std::polar (1.0f, -period)) * (half < 1.0e-4f ? C (1.0f) : std::sin (half) / half * std::polar (1.0f, -half));
            return model == holdDifference ? 1.0f - h : h;
        }
        default: return 1.0f;
    }
}

bool isDense (int model)
{
    const auto k = modelInfo (model).kernel;
    return isFormant (model) || isComb (model) || k == Kernel::strings || k == Kernel::flanger || k == Kernel::dirty || k == Kernel::phaser || k == Kernel::diffusor || k == Kernel::modal || k == Kernel::hold;
}

std::string modelCaption (int model, const Tuning& t)
{
    const auto& info = modelInfo (model);
    const auto hertz = [] (float hz) { return hz < 1000 ? trimmed (hz, hz < 100 ? 1 : 0, " Hz", false) : trimmed (0.001f * hz, hz < 10000 ? 2 : 1, " kHz", false); };
    // Si cae en una nota, su nombre
    const auto note = [&] (float hz)
    {
        static constexpr const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const float x = hzToPitch (hz);
        const int n = (int) std::floor (x + 0.5f);
        return std::abs (x - (float) n) < 0.08f && n >= 0 ? names[n % 12] + std::to_string (n / 12 - 1) : hertz (hz);
    };
    if (info.morphs == Morphs::octaves && info.family == Family::dual)
    {
        const std::string both = info.brief;
        const auto plus = both.find (" + ");
        return both.substr (0, plus) + " " + hertz (t.hz) + "   " + both.substr (plus + 3) + " " + hertz (t.hz * fast::exp2 (octavesOf (t.morph)));
    }
    switch (info.kernel)
    {
        case Kernel::dirty:    return "Comb " + note (std::max (lowestComb, t.hz * fast::exp2 (combOctaves (t.morph))));
        case Kernel::diffusor: return trimmed (1000.0f / std::max (2.0f * lowestComb, t.hz), 2, " ms", false);
        case Kernel::tank:     return "Size " + trimmed (1000.0f / std::max (lowestComb, t.hz), 1, " ms", false) + "   Decay " + trimmed (roomDecay (t.res), 2, " s", false);
        case Kernel::strings:
            if (model == chordStrings) { float hz[4]; chordNotes (t.morph, hz, t.hz); return note (hz[0]) + "  " + note (hz[1]) + "  " + note (hz[2]) + "  " + note (hz[3]); }
            if (stringsOf (model) == 2) return note (t.hz) + "  " + note (t.hz * fast::exp2 (semitonesOf (t.morph) / 12.0f));
            return note (t.hz);
        case Kernel::ring:
            if (model == ringWide) { const float apart = fast::exp2 (spreadOf (t.morph) / 24.0f); return "L " + hertz (t.hz / apart) + "   R " + hertz (t.hz * apart); }
            return "Carrier " + note (t.hz);
        case Kernel::shifter:
        {
            const float side = 2 * t.morph - 1;
            if (model == barberPole) return trimmed (0.001f * t.hz, 2, " Hz", false) + (side > 0.02f ? "  up" : side < -0.02f ? "  down" : "  both ways");
            return (side > 0.02f ? "+" : side < -0.02f ? "-" : "+/-") + hertz (t.hz);
        }
        case Kernel::hold:     return "Rate " + hertz (2 * t.hz) + "   " + trimmed (bitsOf (t.morph), 1, " bit", false);
        default: break;
    }
    if (model == svfReject) { const float half = fast::exp2 (3.0f * t.morph); return hertz (t.hz / half) + " to " + hertz (t.hz * half); }
    if (model == djFilter)
    {
        const float place = fast::log2 (t.hz / 632.45553f) * 0.200686663f;
        return std::abs (place) < 0.03f ? "Flat" : place < 0 ? "Lowpass" : "Highpass";
    }
    return isComb (model) ? note (t.hz) : std::string();
}
}
