// Generado por Tests/Grillo/make_tables.js a partir de Grillo.html. No editar a mano.
#include "GrilloCore.h"

namespace valley::grillo
{
namespace
{
    const char* const opts0[] = { "NO", "YES" };
    const char* const opts1[] = { "SAMPLER", "STRETCH", "GRANULAR", "WAVETABLE", "FM", "ADDITIVE", "PHYSICAL", "VOCODER" };
    const char* const opts2[] = { "SAW", "PULSE", "NOISE" };
    const char* const opts3[] = { "LP 12", "HP 12", "BP 12", "NOTCH 12", "LP 6", "LP 18", "LP 24", "HP 6", "HP 18", "HP 24", "BP 24", "PEAK 12", "PEAK 24", "NOTCH 24", "LADDER 6", "LADDER 12", "LADDER 18", "LADDER 24", "CLEAN LADDER", "DIRTY LADDER", "ACID LADDER", "EMS LADDER", "LP/HP 6", "LP/HP 12", "LP/BP", "LP/PEAK", "LP/NOTCH", "HP/BP", "HP/PEAK", "HP/NOTCH", "BP/PEAK", "PEAK/PEAK", "PEAK/NOTCH", "NOTCH/NOTCH", "LP·BP·HP 12", "LP·BP·HP 24", "LP·PEAK·HP 12", "LP·PEAK·HP 24", "LP·NOTCH·HP 12", "LP·NOTCH·HP 24", "BP·PEAK·NOTCH 12", "BP·PEAK·NOTCH 24", "COMB +", "COMB -", "COMB BP +", "COMB BP -", "COMB LP +", "COMB LP -", "FLANGER +", "FLANGER -", "FLANGER BP +", "FLANGER BP -", "FLANGER LP +", "FLANGER LP -", "PHASER 12 +", "PHASER 12 -", "PHASER 24 +", "PHASER 24 -", "PHASER 36 +", "PHASER 36 -", "PHASER 48 +", "PHASER 48 -", "PHASER 48 LP", "PHASER 48 HP", "EQ LOW 6", "EQ LOW 12", "EQ BP 12", "EQ HIGH 6", "EQ HIGH 12", "RING MOD", "RING ×2", "SAMPLE RATE", "DOWNSAMPLE", "COMBS", "ALL PASS", "REVERB", "FRENCH LP", "GERMAN LP", "BASS BOOST", "FORMANT I", "FORMANT II", "FORMANT III", "BAND STOP", "COMB DIST 1 LP", "COMB DIST 1 BP", "COMB DIST 2 LP", "COMB DIST 2 BP", "SCREAM LP", "SCREAM BP", "WASP", "DJ MIXER", "DIFFUSER", "DUAL COMB", "MM EXPANDER", "BAND EXPANDER", "POLE-ZERO" };
    const char* const opts4[] = { "MONO", "POLY" };
    const char* const opts5[] = { "UP", "DOWN", "UP·DOWN", "RANDOM", "CHORD" };
    const char* const opts6[] = { "NOTE", "OCTAVE", "FIFTH", "MAJOR", "MINOR", "MAJOR 7", "MINOR 7", "SUS 4" };
    const char* const opts7[] = { "1/4", "1/8", "1/16", "1/32", "1/8T", "1/16T" };
    const Param sndList[] =
    {
        { "start", "START", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "len", "LENGTH", "%", 0.002, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "tune", "PITCH", "st", -24.0, 24.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "fine", "TUNE", "ct", -100.0, 100.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "rev", "REVERSE", "", 0.0, 1.0, 0.0, Curve::toggle, 0.0, 1.0, opts0, 2 },
        { "loop", "LOOP", "", 0.0, 1.0, 0.0, Curve::toggle, 0.0, 1.0, opts0, 2 },
        { "engine", "ENGINE", "", 0.0, 7.0, 0.0, Curve::options, 0.0, 1.0, opts1, 8 },
        { "st_speed", "VELOCITY", "×", 0.0, 4.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "st_size", "GRAIN", "ms", 10.0, 300.0, 70.0, Curve::exp, 2.302585092994046, 3.4011973816621555, nullptr, 0 },
        { "gr_pos", "POSITION", "%", 0.0, 1.0, 0.2, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "gr_size", "SIZE", "ms", 5.0, 600.0, 90.0, Curve::exp, 1.6094379124341003, 4.787491742782046, nullptr, 0 },
        { "gr_dens", "DENSITY", "/s", 1.0, 150.0, 25.0, Curve::exp, 0.0, 5.0106352940962555, nullptr, 0 },
        { "gr_spray", "SCATTER", "%", 0.0, 1.0, 0.08, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "gr_pitch", "RANDOM PITCH", "st", 0.0, 24.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "gr_scan", "FORWARD", "×", -2.0, 2.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "gr_width", "STEREO", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "wt_pos", "POSITION", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "wt_bend", "FOLD", "", -1.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "fm_pos", "POSITION", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "fm_ratio", "RATIO", "×", 0.25, 16.0, 2.0, Curve::exp, -1.3862943611198906, 4.1588830833596715, nullptr, 0 },
        { "fm_index", "INDEX", "", 0.0, 12.0, 2.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "fm_fb", "FEEDBACK", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "ad_pos", "POSITION", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "ad_parts", "HARMONICS", "", 1.0, 32.0, 32.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "ad_tilt", "BRIGHTNESS", "", -1.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "ad_odd", "EVEN·ODD", "", -1.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "ad_str", "STRETCH", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "ph_decay", "TIME", "%", 0.0, 1.0, 0.6, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "ph_damp", "OFF", "%", 0.0, 1.0, 0.35, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "ph_exc", "EXCITE", "%", 0.0, 1.0, 0.7, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "ph_dry", "DRY", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "vc_car", "CARRIER", "", 0.0, 2.0, 0.0, Curve::options, 0.0, 1.0, opts2, 3 },
        { "vc_speed", "VELOCITY", "×", 0.0, 2.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "vc_form", "FORMANT", "st", -12.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "vc_q", "CLARITY", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "vc_dry", "DRY", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "osc_wave", "SHAPE", "", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "osc_lvl", "LEVEL", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "osc_oct", "OCTAVE", "", -3.0, 3.0, 0.0, Curve::integer, 0.0, 1.0, nullptr, 0 },
        { "osc_det", "DETUNE", "ct", -100.0, 100.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "flt_type", "TYPE", "", 0.0, 95.0, 0.0, Curve::options, 0.0, 1.0, opts3, 96 },
        { "cut", "CUTOFF", "Hz", 20.0, 20000.0, 20000.0, Curve::exp, 2.995732273553991, 6.907755278982137, nullptr, 0 },
        { "res", "RES", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "drive", "DRIVE", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "fenv", "ENV", "", -1.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "ktrk", "KEYBOARD", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "fvar", "VAR", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "fpan", "STEREO", "", -1.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "fmix", "DRY/WET", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "flvl", "LEVEL", "dB", -24.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "fa", "ATTACK", "s", 0.0005, 10.0, 0.002, Curve::exp, -7.600902459542082, 9.903487552536127, nullptr, 0 },
        { "fd", "DECAY", "s", 0.001, 10.0, 0.25, Curve::exp, -6.907755278982137, 9.210340371976184, nullptr, 0 },
        { "fs", "SUSTAIN", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "fr", "RELEASE", "s", 0.001, 10.0, 0.2, Curve::exp, -6.907755278982137, 9.210340371976184, nullptr, 0 },
        { "aa", "ATTACK", "s", 0.0005, 10.0, 0.001, Curve::exp, -7.600902459542082, 9.903487552536127, nullptr, 0 },
        { "ad", "DECAY", "s", 0.001, 10.0, 0.6, Curve::exp, -6.907755278982137, 9.210340371976184, nullptr, 0 },
        { "as", "SUSTAIN", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "ar", "RELEASE", "s", 0.001, 10.0, 0.04, Curve::exp, -6.907755278982137, 9.210340371976184, nullptr, 0 },
        { "vol", "VOLUME", "dB", -60.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "pan", "PAN", "", -1.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "vsens", "DYNAMICS", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "poly", "VOICES", "", 0.0, 1.0, 1.0, Curve::options, 0.0, 1.0, opts4, 2 },
        { "arp_on", "ARP", "", 0.0, 1.0, 0.0, Curve::toggle, 0.0, 1.0, opts0, 2 },
        { "arp_mode", "MODE", "", 0.0, 4.0, 0.0, Curve::options, 0.0, 1.0, opts5, 5 },
        { "arp_chord", "CHORD", "", 0.0, 7.0, 0.0, Curve::options, 0.0, 1.0, opts6, 8 },
        { "arp_rate", "RHYTHM", "", 0.0, 5.0, 2.0, Curve::options, 0.0, 1.0, opts7, 6 },
        { "arp_oct", "OCTAVES", "", 1.0, 4.0, 1.0, Curve::integer, 0.0, 1.0, nullptr, 0 },
        { "arp_gate", "LENGTH", "%", 0.05, 1.0, 0.6, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param mstList[] =
    {
        { "vol", "VOLUME", "dB", -60.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const char* const opts8[] = { "SINE", "TRIANGLE", "SAW UP", "SAW DOWN", "SQUARE", "RANDOM", "SOFT", "SHAPE", "POINTS" };
    const char* const opts9[] = { "FREE", "8 BARS", "4 BARS", "2 BARS", "1 BAR", "1/2", "1/4", "1/8", "1/16", "1/32", "1/4T", "1/8T", "1/16T", "1/4·", "1/8·" };
    const char* const opts10[] = { "FREE", "NOTE", "ONE SHOT" };
    const char* const opts11[] = { "± BIPOLAR", "+ UNIPOLAR" };
    const Param mod_lfo[] =
    {
        { "shape", "SHAPE", "", 0.0, 8.0, 0.0, Curve::options, 0.0, 1.0, opts8, 9 },
        { "rate", "VELOCITY", "Hz", 0.02, 40.0, 1.0, Curve::exp, -3.912023005428146, 7.600902459542082, nullptr, 0 },
        { "sync", "BAR", "", 0.0, 14.0, 0.0, Curve::options, 0.0, 1.0, opts9, 15 },
        { "amt", "AMOUNT", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "phase", "PHASE", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "trig", "TRIGGER", "", 0.0, 2.0, 0.0, Curve::options, 0.0, 1.0, opts10, 3 },
        { "uni", "POLARITY", "", 0.0, 1.0, 0.0, Curve::options, 0.0, 1.0, opts11, 2 },
        { "rise", "RISE", "s", 0.001, 10.0, 0.001, Curve::exp, -6.907755278982137, 9.210340371976184, nullptr, 0 },
        { "delay", "DELAY", "s", 0.001, 10.0, 0.001, Curve::exp, -6.907755278982137, 9.210340371976184, nullptr, 0 },
        { "smooth", "SMOOTH", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param mod_env[] =
    {
        { "a", "ATTACK", "s", 0.0005, 10.0, 0.01, Curve::exp, -7.600902459542082, 9.903487552536127, nullptr, 0 },
        { "d", "DECAY", "s", 0.001, 10.0, 0.3, Curve::exp, -6.907755278982137, 9.210340371976184, nullptr, 0 },
        { "s", "SUSTAIN", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "r", "RELEASE", "s", 0.001, 10.0, 0.3, Curve::exp, -6.907755278982137, 9.210340371976184, nullptr, 0 },
        { "amt", "AMOUNT", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param mod_rand[] =
    {
        { "amt", "AMOUNT", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "uni", "POLARITY", "", 0.0, 1.0, 0.0, Curve::options, 0.0, 1.0, opts11, 2 }
    };

    const char* const opts12[] = { "STEP", "1/32", "1/16", "1/8", "1/4", "1/2", "1 BAR" };
    const Param mod_step[] =
    {
        { "rate", "RHYTHM", "", 0.0, 6.0, 0.0, Curve::options, 0.0, 1.0, opts12, 7 },
        { "steps", "STEPS", "", 1.0, 16.0, 8.0, Curve::integer, 0.0, 1.0, nullptr, 0 },
        { "glide", "SMOOTH", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "amt", "AMOUNT", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const char* const opts13[] = { "THIS", "INPUT", "MASTER", "S01", "S02", "S03", "S04", "S05", "S06", "S07", "S08", "S09", "S10", "S11", "S12", "S13", "S14", "S15", "S16" };
    const Param mod_follow[] =
    {
        { "src", "SOURCE", "", 0.0, 18.0, 0.0, Curve::options, 0.0, 1.0, opts13, 19 },
        { "att", "ATTACK", "s", 0.001, 1.0, 0.01, Curve::exp, -6.907755278982137, 6.907755278982137, nullptr, 0 },
        { "rel", "RELEASE", "s", 0.01, 3.0, 0.25, Curve::exp, -4.605170185988091, 5.703782474656201, nullptr, 0 },
        { "gain", "GAIN", "×", 0.0, 8.0, 2.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "amt", "AMOUNT", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param mod_vel[] =
    {
        { "amt", "AMOUNT", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param mod_key[] =
    {
        { "amt", "AMOUNT", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param mod_macro[] =
    {
        { "val", "VALUE", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "amt", "AMOUNT", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param mod_script[] =
    {
        { "a", "A", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "b", "B", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "amt", "AMOUNT", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const char* const opts14[] = { "SOFT", "HARD", "FOLD", "TUBE" };
    const Param fx_drive[] =
    {
        { "type", "TYPE", "", 0.0, 3.0, 0.0, Curve::options, 0.0, 1.0, opts14, 4 },
        { "amt", "AMOUNT", "%", 0.0, 1.0, 0.4, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "tone", "PITCH", "%", 0.0, 1.0, 0.7, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "out", "OUTPUT", "dB", -24.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "DRY/WET", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_crush[] =
    {
        { "bits", "BITS", "", 1.0, 16.0, 8.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "rate", "SAMPLE RATE", "Hz", 100.0, 48000.0, 11025.0, Curve::exp, 4.605170185988092, 6.173786103901937, nullptr, 0 },
        { "mix", "DRY/WET", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_filter[] =
    {
        { "type", "TYPE", "", 0.0, 95.0, 0.0, Curve::options, 0.0, 1.0, opts3, 96 },
        { "cut", "CUTOFF", "Hz", 20.0, 20000.0, 1500.0, Curve::exp, 2.995732273553991, 6.907755278982137, nullptr, 0 },
        { "res", "RES", "%", 0.0, 1.0, 0.3, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "drive", "DRIVE", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "var", "VAR", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "pan", "STEREO", "", -1.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "DRY/WET", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "lvl", "LEVEL", "dB", -24.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_chorus[] =
    {
        { "rate", "VELOCITY", "Hz", 0.05, 8.0, 0.5, Curve::exp, -2.995732273553991, 5.075173815233827, nullptr, 0 },
        { "depth", "DEPTH", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "DRY/WET", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_phaser[] =
    {
        { "rate", "VELOCITY", "Hz", 0.02, 8.0, 0.3, Curve::exp, -3.912023005428146, 5.991464547107982, nullptr, 0 },
        { "depth", "DEPTH", "%", 0.0, 1.0, 0.7, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "fb", "FEEDBACK", "%", 0.0, 0.95, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "DRY/WET", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const char* const opts15[] = { "FREE", "1/32", "1/16", "1/16T", "1/16·", "1/8", "1/8T", "1/8·", "1/4", "1/4T", "1/4·", "1/2", "1 BAR" };
    const Param fx_delay[] =
    {
        { "sync", "TIME", "", 0.0, 12.0, 7.0, Curve::options, 0.0, 1.0, opts15, 13 },
        { "time", "FREE MS", "ms", 1.0, 2000.0, 300.0, Curve::exp, 0.0, 7.600902459542082, nullptr, 0 },
        { "fb", "FEEDBACK", "%", 0.0, 0.98, 0.45, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "tone", "PITCH", "%", 0.0, 1.0, 0.6, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "pp", "PING-PONG", "", 0.0, 1.0, 1.0, Curve::toggle, 0.0, 1.0, opts0, 2 },
        { "mix", "DRY/WET", "%", 0.0, 1.0, 0.3, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_reverb[] =
    {
        { "size", "SIZE", "%", 0.0, 1.0, 0.6, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "damp", "OFF", "%", 0.0, 1.0, 0.4, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "pre", "PREDELAY", "ms", 0.0, 200.0, 10.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "width", "WIDTH", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "DRY/WET", "%", 0.0, 1.0, 0.3, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_comp[] =
    {
        { "thr", "THRESHOLD", "dB", -48.0, 0.0, -18.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "ratio", "RATIO", ":1", 1.0, 20.0, 4.0, Curve::exp, 0.0, 2.995732273553991, nullptr, 0 },
        { "att", "ATTACK", "ms", 0.1, 100.0, 5.0, Curve::exp, -2.3025850929940455, 6.907755278982137, nullptr, 0 },
        { "rel", "RELEASE", "ms", 10.0, 1000.0, 120.0, Curve::exp, 2.302585092994046, 4.605170185988092, nullptr, 0 },
        { "gain", "GAIN", "dB", 0.0, 24.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_eq[] =
    {
        { "low", "LOWS", "dB", -18.0, 18.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mid", "MIDS", "dB", -18.0, 18.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "freq", "MID FREQ", "Hz", 150.0, 8000.0, 1000.0, Curve::exp, 5.0106352940962555, 3.9765615265657175, nullptr, 0 },
        { "high", "HIGHS", "dB", -18.0, 18.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const char* const opts16[] = { "1/4", "1/2", "1 BAR", "2 BARS" };
    const char* const opts17[] = { "1/16", "1/8", "1/4", "1/2", "1 BAR", "2 BARS" };
    const char* const opts18[] = { "1/4", "1/8", "1/16", "1/32", "1/64", "1/8T", "1/16T" };
    const Param fx_repeat[] =
    {
        { "every", "EVERY", "", 0.0, 3.0, 1.0, Curve::options, 0.0, 1.0, opts16, 4 },
        { "chance", "RANDOM", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "gate", "LENGTH", "", 0.0, 5.0, 2.0, Curve::options, 0.0, 1.0, opts17, 6 },
        { "grid", "GRID", "", 0.0, 6.0, 2.0, Curve::options, 0.0, 1.0, opts18, 7 },
        { "vary", "RANDOMIZE", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "pitch", "PITCH DOWN", "st", 0.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "DRY/WET", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const char* const opts19[] = { "STRING", "BEAM", "MARIMBA", "MEMBRANE", "PLATE", "BELL" };
    const Param fx_body[] =
    {
        { "type", "TYPE", "", 0.0, 5.0, 0.0, Curve::options, 0.0, 1.0, opts19, 6 },
        { "note", "NOTE", "nota", 24.0, 96.0, 48.0, Curve::integer, 0.0, 1.0, nullptr, 0 },
        { "fine", "TUNE", "ct", -100.0, 100.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "decay", "LENGTH", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "bright", "BRIGHTNESS", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "spread", "STEREO", "%", 0.0, 1.0, 0.3, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "DRY/WET", "%", 0.0, 1.0, 0.4, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const char* const opts20[] = { "PITCH", "FREQUENCY", "RING MOD" };
    const Param fx_shift[] =
    {
        { "mode", "MODE", "", 0.0, 2.0, 0.0, Curve::options, 0.0, 1.0, opts20, 3 },
        { "semi", "SEMITONES", "st", -24.0, 24.0, 7.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "fine", "TUNE", "ct", -100.0, 100.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "freq", "FREQ", "Hz", -1000.0, 1000.0, 40.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "win", "WINDOW", "ms", 10.0, 200.0, 60.0, Curve::exp, 2.302585092994046, 2.995732273553991, nullptr, 0 },
        { "fb", "FEEDBACK", "%", 0.0, 0.95, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "DRY/WET", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_grain[] =
    {
        { "sync", "TIME", "", 0.0, 12.0, 5.0, Curve::options, 0.0, 1.0, opts15, 13 },
        { "time", "FREE MS", "ms", 1.0, 2000.0, 250.0, Curve::exp, 0.0, 7.600902459542082, nullptr, 0 },
        { "pitch", "PITCH", "st", -24.0, 24.0, 12.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "spray", "SCATTER", "ms", 0.0, 500.0, 40.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "rate", "GRAINS", "/s", 2.0, 150.0, 20.0, Curve::exp, 0.6931471805599453, 4.31748811353631, nullptr, 0 },
        { "fb", "FEEDBACK", "%", 0.0, 0.95, 0.4, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "DRY/WET", "%", 0.0, 1.0, 0.35, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_ott[] =
    {
        { "amt", "AMOUNT", "%", 0.0, 1.0, 0.6, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "up", "UP", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "down", "DOWN", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "time", "TIME", "×", 0.1, 4.0, 1.0, Curve::exp, -2.3025850929940455, 3.6888794541139363, nullptr, 0 },
        { "lo", "LOWS", "dB", -12.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mid", "MIDS", "dB", -12.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "hi", "HIGHS", "dB", -12.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "out", "OUTPUT", "dB", -24.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const char* const opts21[] = { "THIS", "S01", "S02", "S03", "S04", "S05", "S06", "S07", "S08", "S09", "S10", "S11", "S12", "S13", "S14", "S15", "S16" };
    const Param fx_gate[] =
    {
        { "thr", "THRESHOLD", "dB", -80.0, 0.0, -40.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "att", "ATTACK", "ms", 0.1, 50.0, 1.0, Curve::exp, -2.3025850929940455, 6.214608098422191, nullptr, 0 },
        { "hold", "HOLD", "ms", 0.0, 500.0, 20.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "rel", "RELEASE", "ms", 5.0, 2000.0, 120.0, Curve::exp, 1.6094379124341003, 5.991464547107982, nullptr, 0 },
        { "floor", "RANGE", "dB", -80.0, 0.0, -80.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "src", "KEY", "", 0.0, 16.0, 0.0, Curve::options, 0.0, 1.0, opts21, 17 }
    };

    const Param fx_echo[] =
    {
        { "sync", "TIME", "", 0.0, 12.0, 7.0, Curve::options, 0.0, 1.0, opts15, 13 },
        { "time", "FREE MS", "ms", 1.0, 2000.0, 350.0, Curve::exp, 0.0, 7.600902459542082, nullptr, 0 },
        { "fb", "FEEDBACK", "%", 0.0, 1.05, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "wow", "OSCILLATE", "%", 0.0, 1.0, 0.3, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "sat", "SATURATE", "%", 0.0, 1.0, 0.3, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "tone", "COLOR", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "duck", "DUCKING", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "noise", "NOISE", "%", 0.0, 1.0, 0.1, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "DRY/WET", "%", 0.0, 1.0, 0.35, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_freeze[] =
    {
        { "on", "FREEZE", "", 0.0, 1.0, 0.0, Curve::toggle, 0.0, 1.0, opts0, 2 },
        { "size", "SIZE", "ms", 20.0, 500.0, 120.0, Curve::exp, 2.995732273553991, 3.2188758248682006, nullptr, 0 },
        { "spray", "SCATTER", "%", 0.0, 1.0, 0.3, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "pitch", "PITCH", "st", -12.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "width", "STEREO", "%", 0.0, 1.0, 0.6, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "DRY/WET", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_width[] =
    {
        { "width", "WIDTH", "%", 0.0, 2.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mono", "MONO", "Hz", 20.0, 500.0, 20.0, Curve::exp, 2.995732273553991, 3.2188758248682006, nullptr, 0 },
        { "bal", "BALANCE", "", -1.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "gain", "GAIN", "dB", -24.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_vinyl[] =
    {
        { "crackle", "CRACKLE", "%", 0.0, 1.0, 0.3, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "noise", "NOISE", "%", 0.0, 1.0, 0.15, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "wow", "OSCILLATE", "%", 0.0, 1.0, 0.2, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "wear", "WEAR", "%", 0.0, 1.0, 0.3, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "radio", "RADIUS", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "DRY/WET", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const char* const opts22[] = { "SINE", "TRIANGLE", "SQUARE", "SAW" };
    const Param fx_pan[] =
    {
        { "sync", "BAR", "", 0.0, 14.0, 7.0, Curve::options, 0.0, 1.0, opts9, 15 },
        { "rate", "VELOCITY", "Hz", 0.05, 30.0, 2.0, Curve::exp, -2.995732273553991, 6.396929655216146, nullptr, 0 },
        { "shape", "SHAPE", "", 0.0, 3.0, 0.0, Curve::options, 0.0, 1.0, opts22, 4 },
        { "amt", "AMOUNT", "%", 0.0, 1.0, 0.7, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "phase", "L/R PHASE", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const char* const opts23[] = { "+12", "+7", "+5", "+19", "-12" };
    const Param fx_shimmer[] =
    {
        { "size", "SIZE", "%", 0.0, 1.0, 0.75, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "shim", "BRIGHTNESS", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "pitch", "INTERVAL", "", 0.0, 4.0, 0.0, Curve::options, 0.0, 1.0, opts23, 5 },
        { "damp", "OFF", "%", 0.0, 1.0, 0.4, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "pre", "PREDELAY", "ms", 0.0, 200.0, 20.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "DRY/WET", "%", 0.0, 1.0, 0.35, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_trans[] =
    {
        { "att", "ATTACK", "", -1.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "sus", "SUSTAIN", "", -1.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "speed", "RATE", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "out", "OUTPUT", "dB", -24.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const char* const filterGroups[] = { "BASIC", "LADDER", "MORPHS", "COMBS", "PHASER", "SPECIAL", "MODERN" };
}

const ParamList soundParams { sndList, 68 };
const ParamList masterParams { mstList, 1 };

const ModType modTypes[numModTypes] =
{
    { "lfo", "LFO", false, { mod_lfo, 10 } },
    { "env", "ENVELOPE", true, { mod_env, 5 } },
    { "rand", "RANDOM", true, { mod_rand, 2 } },
    { "step", "STEPS", false, { mod_step, 4 } },
    { "follow", "FOLLOWER", false, { mod_follow, 5 } },
    { "vel", "DYNAMICS", true, { mod_vel, 1 } },
    { "key", "NOTE", true, { mod_key, 1 } },
    { "macro", "MACRO", false, { mod_macro, 2 } },
    { "script", "SCRIPT", false, { mod_script, 3 } }
};

const FxType fxTypes[numFxTypes] =
{
    { "drive", "SATURATION", { fx_drive, 5 } },
    { "crush", "BITS", { fx_crush, 3 } },
    { "filter", "FILTER", { fx_filter, 8 } },
    { "chorus", "CHORUS", { fx_chorus, 3 } },
    { "phaser", "PHASER", { fx_phaser, 4 } },
    { "delay", "DELAY", { fx_delay, 6 } },
    { "reverb", "REVERB", { fx_reverb, 5 } },
    { "comp", "COMPRESSOR", { fx_comp, 5 } },
    { "eq", "EQUALIZER", { fx_eq, 4 } },
    { "repeat", "REPEATER", { fx_repeat, 7 } },
    { "body", "BODY", { fx_body, 7 } },
    { "shift", "SHIFTER", { fx_shift, 7 } },
    { "grain", "GRANULAR DELAY", { fx_grain, 7 } },
    { "ott", "MULTIBAND", { fx_ott, 8 } },
    { "gate", "GATE", { fx_gate, 6 } },
    { "echo", "TAPE ECHO", { fx_echo, 9 } },
    { "freeze", "FREEZE", { fx_freeze, 6 } },
    { "width", "WIDTH", { fx_width, 4 } },
    { "vinyl", "VINYL", { fx_vinyl, 6 } },
    { "pan", "AUTO PAN", { fx_pan, 5 } },
    { "shimmer", "SHIMMER", { fx_shimmer, 6 } },
    { "trans", "TRANSIENTS", { fx_trans, 4 } }
};

const FilterType filterTypes[numFilterTypes] =
{
    { "LP 12", "CUTOFF", "RES", "FAT", 0, 1, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "HP 12", "CUTOFF", "RES", "FAT", 0, 1, 2, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "BP 12", "CUTOFF", "RES", "FAT", 0, 1, 1, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "NOTCH 12", "CUTOFF", "RES", "FAT", 0, 1, 3, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "LP 6", "CUTOFF", "RES", "FAT", 0, 2, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "LP 18", "CUTOFF", "RES", "FAT", 0, 1, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 1, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "LP 24", "CUTOFF", "RES", "FAT", 0, 1, 0, { 0, 0, 0 }, 0, 2, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "HP 6", "CUTOFF", "RES", "FAT", 0, 2, 2, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "HP 18", "CUTOFF", "RES", "FAT", 0, 1, 2, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 1, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "HP 24", "CUTOFF", "RES", "FAT", 0, 1, 2, { 0, 0, 0 }, 0, 2, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "BP 24", "CUTOFF", "RES", "FAT", 0, 1, 1, { 0, 0, 0 }, 0, 2, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PEAK 12", "CUTOFF", "RES", "FAT", 0, 1, 4, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PEAK 24", "CUTOFF", "RES", "FAT", 0, 1, 4, { 0, 0, 0 }, 0, 2, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "NOTCH 24", "CUTOFF", "RES", "FAT", 0, 1, 3, { 0, 0, 0 }, 0, 2, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "LADDER 6", "CUTOFF", "RES", "FAT", 1, 3, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "LADDER 12", "CUTOFF", "RES", "FAT", 1, 3, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "LADDER 18", "CUTOFF", "RES", "FAT", 1, 3, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "LADDER 24", "CUTOFF", "RES", "FAT", 1, 3, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "CLEAN LADDER", "CUTOFF", "RES", "MAKEUP", 1, 3, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 1, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "DIRTY LADDER", "CUTOFF", "RES", "FAT", 1, 3, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 2, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "ACID LADDER", "CUTOFF", "RES", "FAT", 1, 3, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 4, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "EMS LADDER", "CUTOFF", "RES", "LOWS", 1, 3, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 3, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "LP/HP 6", "CUTOFF", "RES", "MORPH", 2, 2, 0, { 0, 2, 0 }, 2, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "LP/HP 12", "CUTOFF", "RES", "MORPH", 2, 1, 0, { 0, 2, 0 }, 2, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "LP/BP", "CUTOFF", "RES", "MORPH", 2, 1, 0, { 0, 1, 0 }, 2, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "LP/PEAK", "CUTOFF", "RES", "MORPH", 2, 1, 0, { 0, 4, 0 }, 2, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "LP/NOTCH", "CUTOFF", "RES", "MORPH", 2, 1, 0, { 0, 3, 0 }, 2, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "HP/BP", "CUTOFF", "RES", "MORPH", 2, 1, 0, { 2, 1, 0 }, 2, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "HP/PEAK", "CUTOFF", "RES", "MORPH", 2, 1, 0, { 2, 4, 0 }, 2, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "HP/NOTCH", "CUTOFF", "RES", "MORPH", 2, 1, 0, { 2, 3, 0 }, 2, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "BP/PEAK", "CUTOFF", "RES", "MORPH", 2, 1, 0, { 1, 4, 0 }, 2, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PEAK/PEAK", "CUTOFF", "RES", "MORPH", 2, 20, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PEAK/NOTCH", "CUTOFF", "RES", "MORPH", 2, 1, 0, { 4, 3, 0 }, 2, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "NOTCH/NOTCH", "CUTOFF", "RES", "MORPH", 2, 20, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 1, 0 },
    { "LP·BP·HP 12", "CUTOFF", "RES", "MORPH", 2, 1, 0, { 0, 1, 2 }, 3, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "LP·BP·HP 24", "CUTOFF", "RES", "MORPH", 2, 1, 0, { 0, 1, 2 }, 3, 2, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "LP·PEAK·HP 12", "CUTOFF", "RES", "MORPH", 2, 1, 0, { 0, 4, 2 }, 3, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "LP·PEAK·HP 24", "CUTOFF", "RES", "MORPH", 2, 1, 0, { 0, 4, 2 }, 3, 2, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "LP·NOTCH·HP 12", "CUTOFF", "RES", "MORPH", 2, 1, 0, { 0, 3, 2 }, 3, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "LP·NOTCH·HP 24", "CUTOFF", "RES", "MORPH", 2, 1, 0, { 0, 3, 2 }, 3, 2, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "BP·PEAK·NOTCH 12", "CUTOFF", "RES", "MORPH", 2, 1, 0, { 1, 4, 3 }, 3, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "BP·PEAK·NOTCH 24", "CUTOFF", "RES", "MORPH", 2, 1, 0, { 1, 4, 3 }, 3, 2, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "COMB +", "PITCH", "FEEDBACK", "DAMPING", 3, 6, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "COMB -", "PITCH", "FEEDBACK", "DAMPING", 3, 6, 0, { 0, 0, 0 }, 0, 1, -1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "COMB BP +", "PITCH", "FEEDBACK", "BAND", 3, 6, 0, { 0, 0, 0 }, 0, 1, 1, 2, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "COMB BP -", "PITCH", "FEEDBACK", "BAND", 3, 6, 0, { 0, 0, 0 }, 0, 1, -1, 2, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "COMB LP +", "PITCH", "FEEDBACK", "BRIGHTNESS", 3, 6, 0, { 0, 0, 0 }, 0, 1, 1, 1, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "COMB LP -", "PITCH", "FEEDBACK", "BRIGHTNESS", 3, 6, 0, { 0, 0, 0 }, 0, 1, -1, 1, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "FLANGER +", "PITCH", "FEEDBACK", "DAMPING", 3, 6, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 1, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "FLANGER -", "PITCH", "FEEDBACK", "DAMPING", 3, 6, 0, { 0, 0, 0 }, 0, 1, -1, 0, 0, false, 0, 0, 4, 1, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "FLANGER BP +", "PITCH", "FEEDBACK", "BAND", 3, 6, 0, { 0, 0, 0 }, 0, 1, 1, 2, 0, false, 0, 0, 4, 1, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "FLANGER BP -", "PITCH", "FEEDBACK", "BAND", 3, 6, 0, { 0, 0, 0 }, 0, 1, -1, 2, 0, false, 0, 0, 4, 1, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "FLANGER LP +", "PITCH", "FEEDBACK", "BRIGHTNESS", 3, 6, 0, { 0, 0, 0 }, 0, 1, 1, 1, 0, false, 0, 0, 4, 1, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "FLANGER LP -", "PITCH", "FEEDBACK", "BRIGHTNESS", 3, 6, 0, { 0, 0, 0 }, 0, 1, -1, 1, 0, false, 0, 0, 4, 1, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PHASER 12 +", "CUTOFF", "FEEDBACK", "SPREAD", 4, 7, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 4, 0, 0, 0, 0, 0, 0 },
    { "PHASER 12 -", "CUTOFF", "FEEDBACK", "SPREAD", 4, 7, 0, { 0, 0, 0 }, 0, 1, -1, 0, 0, false, 0, 0, 4, 0, 0, 4, 0, 0, 0, 0, 0, 0 },
    { "PHASER 24 +", "CUTOFF", "FEEDBACK", "SPREAD", 4, 7, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 8, 0, 0, 0, 0, 0, 0 },
    { "PHASER 24 -", "CUTOFF", "FEEDBACK", "SPREAD", 4, 7, 0, { 0, 0, 0 }, 0, 1, -1, 0, 0, false, 0, 0, 4, 0, 0, 8, 0, 0, 0, 0, 0, 0 },
    { "PHASER 36 +", "CUTOFF", "FEEDBACK", "SPREAD", 4, 7, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 12, 0, 0, 0, 0, 0, 0 },
    { "PHASER 36 -", "CUTOFF", "FEEDBACK", "SPREAD", 4, 7, 0, { 0, 0, 0 }, 0, 1, -1, 0, 0, false, 0, 0, 4, 0, 0, 12, 0, 0, 0, 0, 0, 0 },
    { "PHASER 48 +", "CUTOFF", "FEEDBACK", "SPREAD", 4, 7, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 16, 0, 0, 0, 0, 0, 0 },
    { "PHASER 48 -", "CUTOFF", "FEEDBACK", "SPREAD", 4, 7, 0, { 0, 0, 0 }, 0, 1, -1, 0, 0, false, 0, 0, 4, 0, 0, 16, 0, 0, 0, 0, 0, 0 },
    { "PHASER 48 LP", "CUTOFF", "FEEDBACK", "SPREAD", 4, 7, 0, { 0, 0, 0 }, 0, 1, 1, 0, 1, false, 0, 0, 4, 0, 0, 16, 0, 0, 0, 0, 0, 0 },
    { "PHASER 48 HP", "CUTOFF", "FEEDBACK", "SPREAD", 4, 7, 0, { 0, 0, 0 }, 0, 1, 1, 0, 3, false, 0, 0, 4, 0, 0, 16, 0, 0, 0, 0, 0, 0 },
    { "EQ LOW 6", "CUTOFF", "Q", "GAIN", 5, 5, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 1 },
    { "EQ LOW 12", "CUTOFF", "Q", "GAIN", 5, 5, 0, { 0, 0, 0 }, 0, 2, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 1 },
    { "EQ BP 12", "CUTOFF", "Q", "GAIN", 5, 5, 4, { 0, 0, 0 }, 0, 2, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 2 },
    { "EQ HIGH 6", "CUTOFF", "Q", "GAIN", 5, 5, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 3 },
    { "EQ HIGH 12", "CUTOFF", "Q", "GAIN", 5, 5, 0, { 0, 0, 0 }, 0, 2, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 3 },
    { "RING MOD", "FREQ", "SMOOTH", "SHAPE", 5, 10, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 1, 0, 0, 0, 0, 0 },
    { "RING ×2", "FREQ", "SMOOTH", "RATIO", 5, 10, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 2, 0, 0, 0, 0, 0 },
    { "SAMPLE RATE", "FREQ", "RES", "SMOOTH", 5, 11, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "DOWNSAMPLE", "FREQ", "RES", "SMOOTH", 5, 11, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 1, 0, 0, 0, 0 },
    { "COMBS", "PITCH", "FEEDBACK", "DAMPING", 5, 18, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "ALL PASS", "CUTOFF", "DIFFUSION", "STAGES", 5, 8, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "REVERB", "PITCH", "DECAY", "DAMPING", 5, 9, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "FRENCH LP", "CUTOFF", "RES", "RES 2", 5, 4, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "GERMAN LP", "CUTOFF", "RES", "FAT", 5, 3, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 5, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "BASS BOOST", "CUTOFF", "RES", "AMOUNT", 5, 1, 5, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "FORMANT I", "VOCAL", "CLARITY", "OFFSET", 5, 12, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "FORMANT II", "VOCAL", "CLARITY", "OFFSET", 5, 12, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 1, 0, 0, 0 },
    { "FORMANT III", "OFFSET", "CLARITY", "VOCAL", 5, 12, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 2, 1, 0, 0 },
    { "BAND STOP", "CUTOFF", "RES", "WIDTH", 5, 13, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "COMB DIST 1 LP", "PITCH", "FEEDBACK", "FILTER", 5, 6, 0, { 0, 0, 0 }, 0, 1, 1, 0, 1, false, 0, 0, 4, 0, 1, 0, 0, 0, 0, 0, 0, 0 },
    { "COMB DIST 1 BP", "PITCH", "FEEDBACK", "FILTER", 5, 6, 0, { 0, 0, 0 }, 0, 1, 1, 0, 2, false, 0, 0, 4, 0, 1, 0, 0, 0, 0, 0, 0, 0 },
    { "COMB DIST 2 LP", "PITCH", "FEEDBACK", "FILTER", 5, 6, 0, { 0, 0, 0 }, 0, 1, 1, 0, 1, false, 0, 0, 4, 0, 2, 0, 0, 0, 0, 0, 0, 0 },
    { "COMB DIST 2 BP", "PITCH", "FEEDBACK", "FILTER", 5, 6, 0, { 0, 0, 0 }, 0, 1, 1, 0, 2, false, 0, 0, 4, 0, 2, 0, 0, 0, 0, 0, 0, 0 },
    { "SCREAM LP", "CUTOFF", "RES", "SCREAM", 5, 14, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "SCREAM BP", "CUTOFF", "RES", "SCREAM", 5, 14, 1, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "WASP", "CUTOFF", "RES", "MORPH", 6, 15, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "DJ MIXER", "POSITION", "RES", "SLOPE", 6, 16, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "DIFFUSER", "CUTOFF", "CLARITY", "STAGES", 6, 17, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "DUAL COMB", "PITCH", "FEEDBACK", "RATIO", 6, 19, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "MM EXPANDER", "CUTOFF", "RES", "MODE", 6, 3, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 6, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "BAND EXPANDER", "CUTOFF", "RES", "SLOPE", 6, 3, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 7, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "POLE-ZERO", "CUTOFF", "RES", "ZERO", 6, 1, 6, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 }
};

const char* const punchNames[numPunch] =
{
    "LOOP 1/4", "LOOP 1/8", "LOOP 1/16", "LOOP 1/32", "UNISON", "OCTAVE ↑", "OCTAVE ↓", "STUTTER", "STUTTER 3", "SCRATCH", "BRAKE", "REVERSE", "STEP BASS", "STEP ALTO", "BITS", "ECHO", "LOW UNISON", "FAST SCRATCH", "QUANTIZE 6/8", "RETRIGGER", "FREEZE", "REPEAT ↓", "TREMOLO", "GATE", "VINYL", "RADIUS", "SHIMMER", "GRAINS", "SHIFT", "ROBOT", "CRUSH", "TAPE"
};

const int punchBanks[2][16] = { { 1, 2, 3, 4, 5, 17, 6, 7, 8, 9, 10, 18, 19, 20, 12, 11 }, { 13, 14, 15, 16, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32 } };

const double expanderModes[15][5] =
{
    { 0, 0, 0, 0, 1 }, { 0, 0, 0, 1, 0 }, { 0, 0, 1, 0, 0 }, { 0, 1, 0, 0, 0 }, { 1, -1, 0, 0, 0 }, { 1, -2, 1, 0, 0 }, { 1, -3, 3, -1, 0 }, { 0, 0, 4, -8, 4 }, { 0, 2, -2, 0, 0 }, { 1, -2, 2, 0, 0 }, { 1, -3, 6, -4, 0 }, { 0, 1, -2, 1, 0 }, { 0, 1, -3, 3, -1 }, { 0, 1, -2, 2, 0 }, { 0, 1, -3, 6, -4 }
};

const double formants[3][5][3] =
{
    { { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 270, 2290, 3010 }, { 570, 840, 2410 }, { 300, 870, 2240 } },
    { { 850, 1220, 2810 }, { 610, 2330, 2990 }, { 310, 2790, 3310 }, { 590, 920, 2710 }, { 370, 950, 2670 } },
    { { 800, 1150, 2900 }, { 350, 2000, 2800 }, { 270, 2140, 2950 }, { 450, 800, 2830 }, { 325, 700, 2700 } }
};

const double defaultLfoPoints[5][3] = { { 0, 0, -0.19 }, { 0.25, 1, 0.19 }, { 0.5, 0, -0.19 }, { 0.75, -1, 0.19 }, { 1, 0, 0 } };
const int numDefaultLfoPoints = 5;
}
