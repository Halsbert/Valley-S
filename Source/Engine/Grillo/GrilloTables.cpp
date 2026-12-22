// Generado por Tests/Grillo/make_tables.js a partir de Grillo.html. No editar a mano.
#include "GrilloCore.h"

namespace valley::grillo
{
namespace
{
    const char* const opts0[] = { "NO", "SÍ" };
    const char* const opts1[] = { "SAMPLER", "STRETCH", "GRANULAR", "WAVETABLE", "FM", "ADITIVA", "FÍSICA", "VOCODER" };
    const char* const opts2[] = { "SIERRA", "PULSO", "RUIDO" };
    const char* const opts3[] = { "PB 12", "PA 12", "BANDA 12", "NOTCH 12", "PB 6", "PB 18", "PB 24", "PA 6", "PA 18", "PA 24", "BANDA 24", "PICO 12", "PICO 24", "NOTCH 24", "ESCALERA 6", "ESCALERA 12", "ESCALERA 18", "ESCALERA 24", "ESC. LIMPIA", "ESC. SUCIA", "ESC. ÁCIDA", "ESC. EMS", "PB/PA 6", "PB/PA 12", "PB/BANDA", "PB/PICO", "PB/NOTCH", "PA/BANDA", "PA/PICO", "PA/NOTCH", "BANDA/PICO", "PICO/PICO", "PICO/NOTCH", "NOTCH/NOTCH", "PB·BANDA·PA 12", "PB·BANDA·PA 24", "PB·PICO·PA 12", "PB·PICO·PA 24", "PB·NOTCH·PA 12", "PB·NOTCH·PA 24", "BD·PICO·NOTCH 12", "BD·PICO·NOTCH 24", "PEINE +", "PEINE -", "PEINE BANDA +", "PEINE BANDA -", "PEINE PB +", "PEINE PB -", "FLANGER +", "FLANGER -", "FLANGER BANDA +", "FLANGER BANDA -", "FLANGER PB +", "FLANGER PB -", "PHASER 12 +", "PHASER 12 -", "PHASER 24 +", "PHASER 24 -", "PHASER 36 +", "PHASER 36 -", "PHASER 48 +", "PHASER 48 -", "PHASER 48 PB", "PHASER 48 PA", "EQ GRAVES 6", "EQ GRAVES 12", "EQ BANDA 12", "EQ AGUDOS 6", "EQ AGUDOS 12", "ANILLO", "ANILLO ×2", "MUESTREO", "MUESTREO -", "PEINES", "PASATODO", "REVERB", "PB FRANCÉS", "PB ALEMÁN", "REFUERZO GRAVE", "FORMANTE I", "FORMANTE II", "FORMANTE III", "RECHAZO BANDA", "PEINE DIST 1 PB", "PEINE DIST 1 BANDA", "PEINE DIST 2 PB", "PEINE DIST 2 BANDA", "GRITO PB", "GRITO BANDA", "AVISPA", "MEZCLADOR DJ", "DIFUSOR", "PEINE DOBLE", "EXPANSOR MM", "EXPANSOR BANDA", "POLO-CERO" };
    const char* const opts4[] = { "MONO", "POLI" };
    const char* const opts5[] = { "SUBE", "BAJA", "SUBE·BAJA", "AZAR", "ACORDE" };
    const char* const opts6[] = { "NOTA", "OCTAVA", "QUINTA", "MAYOR", "MENOR", "MAYOR 7", "MENOR 7", "SUS 4" };
    const char* const opts7[] = { "1/4", "1/8", "1/16", "1/32", "1/8T", "1/16T" };
    const Param sndList[] =
    {
        { "start", "INICIO", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "len", "LONGITUD", "%", 0.002, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "tune", "TONO", "st", -24.0, 24.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "fine", "AFINAR", "ct", -100.0, 100.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "rev", "REVERSO", "", 0.0, 1.0, 0.0, Curve::toggle, 0.0, 1.0, opts0, 2 },
        { "loop", "BUCLE", "", 0.0, 1.0, 0.0, Curve::toggle, 0.0, 1.0, opts0, 2 },
        { "engine", "MOTOR", "", 0.0, 7.0, 0.0, Curve::options, 0.0, 1.0, opts1, 8 },
        { "st_speed", "VELOCIDAD", "×", 0.0, 4.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "st_size", "GRANO", "ms", 10.0, 300.0, 70.0, Curve::exp, 2.302585092994046, 3.4011973816621555, nullptr, 0 },
        { "gr_pos", "POSICIÓN", "%", 0.0, 1.0, 0.2, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "gr_size", "TAMAÑO", "ms", 5.0, 600.0, 90.0, Curve::exp, 1.6094379124341003, 4.787491742782046, nullptr, 0 },
        { "gr_dens", "DENSIDAD", "/s", 1.0, 150.0, 25.0, Curve::exp, 0.0, 5.0106352940962555, nullptr, 0 },
        { "gr_spray", "DISPERSAR", "%", 0.0, 1.0, 0.08, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "gr_pitch", "TONO AZAR", "st", 0.0, 24.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "gr_scan", "AVANCE", "×", -2.0, 2.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "gr_width", "ESTÉREO", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "wt_pos", "POSICIÓN", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "wt_bend", "DOBLEZ", "", -1.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "fm_pos", "POSICIÓN", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "fm_ratio", "RATIO", "×", 0.25, 16.0, 2.0, Curve::exp, -1.3862943611198906, 4.1588830833596715, nullptr, 0 },
        { "fm_index", "ÍNDICE", "", 0.0, 12.0, 2.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "fm_fb", "FEEDBACK", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "ad_pos", "POSICIÓN", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "ad_parts", "ARMÓNICOS", "", 1.0, 32.0, 32.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "ad_tilt", "BRILLO", "", -1.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "ad_odd", "PAR·IMPAR", "", -1.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "ad_str", "ESTIRAR", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "ph_decay", "TIEMPO", "%", 0.0, 1.0, 0.6, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "ph_damp", "APAGADO", "%", 0.0, 1.0, 0.35, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "ph_exc", "EXCITAR", "%", 0.0, 1.0, 0.7, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "ph_dry", "DIRECTO", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "vc_car", "PORTADORA", "", 0.0, 2.0, 0.0, Curve::options, 0.0, 1.0, opts2, 3 },
        { "vc_speed", "VELOCIDAD", "×", 0.0, 2.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "vc_form", "FORMANTE", "st", -12.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "vc_q", "NITIDEZ", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "vc_dry", "DIRECTO", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "osc_wave", "FORMA", "", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "osc_lvl", "NIVEL", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "osc_oct", "OCTAVA", "", -3.0, 3.0, 0.0, Curve::integer, 0.0, 1.0, nullptr, 0 },
        { "osc_det", "DESAFINAR", "ct", -100.0, 100.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "flt_type", "TIPO", "", 0.0, 95.0, 0.0, Curve::options, 0.0, 1.0, opts3, 96 },
        { "cut", "CORTE", "Hz", 20.0, 20000.0, 20000.0, Curve::exp, 2.995732273553991, 6.907755278982137, nullptr, 0 },
        { "res", "RESONAN.", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "drive", "DRIVE", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "fenv", "ENVOLV.", "", -1.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "ktrk", "TECLADO", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "fvar", "VAR", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "fpan", "ESTÉREO", "", -1.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "fmix", "MEZCLA", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "flvl", "NIVEL", "dB", -24.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "fa", "ATAQUE", "s", 0.0005, 10.0, 0.002, Curve::exp, -7.600902459542082, 9.903487552536127, nullptr, 0 },
        { "fd", "CAÍDA", "s", 0.001, 10.0, 0.25, Curve::exp, -6.907755278982137, 9.210340371976184, nullptr, 0 },
        { "fs", "SOSTÉN", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "fr", "LIBERAR", "s", 0.001, 10.0, 0.2, Curve::exp, -6.907755278982137, 9.210340371976184, nullptr, 0 },
        { "aa", "ATAQUE", "s", 0.0005, 10.0, 0.001, Curve::exp, -7.600902459542082, 9.903487552536127, nullptr, 0 },
        { "ad", "CAÍDA", "s", 0.001, 10.0, 0.6, Curve::exp, -6.907755278982137, 9.210340371976184, nullptr, 0 },
        { "as", "SOSTÉN", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "ar", "LIBERAR", "s", 0.001, 10.0, 0.04, Curve::exp, -6.907755278982137, 9.210340371976184, nullptr, 0 },
        { "vol", "VOLUMEN", "dB", -60.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "pan", "PANORAMA", "", -1.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "vsens", "DINÁMICA", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "poly", "VOCES", "", 0.0, 1.0, 1.0, Curve::options, 0.0, 1.0, opts4, 2 },
        { "arp_on", "ARPEGIO", "", 0.0, 1.0, 0.0, Curve::toggle, 0.0, 1.0, opts0, 2 },
        { "arp_mode", "MODO", "", 0.0, 4.0, 0.0, Curve::options, 0.0, 1.0, opts5, 5 },
        { "arp_chord", "ACORDE", "", 0.0, 7.0, 0.0, Curve::options, 0.0, 1.0, opts6, 8 },
        { "arp_rate", "RITMO", "", 0.0, 5.0, 2.0, Curve::options, 0.0, 1.0, opts7, 6 },
        { "arp_oct", "OCTAVAS", "", 1.0, 4.0, 1.0, Curve::integer, 0.0, 1.0, nullptr, 0 },
        { "arp_gate", "DURACIÓN", "%", 0.05, 1.0, 0.6, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param mstList[] =
    {
        { "vol", "VOLUMEN", "dB", -60.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const char* const opts8[] = { "SENO", "TRIÁNGULO", "SIERRA ↑", "SIERRA ↓", "CUADRADA", "ALEATORIO", "SUAVE", "DIBUJO", "PUNTOS" };
    const char* const opts9[] = { "LIBRE", "8 COMP", "4 COMP", "2 COMP", "1 COMP", "1/2", "1/4", "1/8", "1/16", "1/32", "1/4T", "1/8T", "1/16T", "1/4·", "1/8·" };
    const char* const opts10[] = { "LIBRE", "NOTA", "UNA VEZ" };
    const char* const opts11[] = { "± BIPOLAR", "+ UNIPOLAR" };
    const Param mod_lfo[] =
    {
        { "shape", "FORMA", "", 0.0, 8.0, 0.0, Curve::options, 0.0, 1.0, opts8, 9 },
        { "rate", "VELOCIDAD", "Hz", 0.02, 40.0, 1.0, Curve::exp, -3.912023005428146, 7.600902459542082, nullptr, 0 },
        { "sync", "COMPÁS", "", 0.0, 14.0, 0.0, Curve::options, 0.0, 1.0, opts9, 15 },
        { "amt", "CANTIDAD", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "phase", "FASE", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "trig", "DISPARO", "", 0.0, 2.0, 0.0, Curve::options, 0.0, 1.0, opts10, 3 },
        { "uni", "POLARIDAD", "", 0.0, 1.0, 0.0, Curve::options, 0.0, 1.0, opts11, 2 },
        { "rise", "SUBIDA", "s", 0.001, 10.0, 0.001, Curve::exp, -6.907755278982137, 9.210340371976184, nullptr, 0 },
        { "delay", "RETARDO", "s", 0.001, 10.0, 0.001, Curve::exp, -6.907755278982137, 9.210340371976184, nullptr, 0 },
        { "smooth", "SUAVIZAR", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param mod_env[] =
    {
        { "a", "ATAQUE", "s", 0.0005, 10.0, 0.01, Curve::exp, -7.600902459542082, 9.903487552536127, nullptr, 0 },
        { "d", "CAÍDA", "s", 0.001, 10.0, 0.3, Curve::exp, -6.907755278982137, 9.210340371976184, nullptr, 0 },
        { "s", "SOSTÉN", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "r", "LIBERAR", "s", 0.001, 10.0, 0.3, Curve::exp, -6.907755278982137, 9.210340371976184, nullptr, 0 },
        { "amt", "CANTIDAD", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param mod_rand[] =
    {
        { "amt", "CANTIDAD", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "uni", "POLARIDAD", "", 0.0, 1.0, 0.0, Curve::options, 0.0, 1.0, opts11, 2 }
    };

    const char* const opts12[] = { "PASO", "1/32", "1/16", "1/8", "1/4", "1/2", "1 COMP" };
    const Param mod_step[] =
    {
        { "rate", "RITMO", "", 0.0, 6.0, 0.0, Curve::options, 0.0, 1.0, opts12, 7 },
        { "steps", "PASOS", "", 1.0, 16.0, 8.0, Curve::integer, 0.0, 1.0, nullptr, 0 },
        { "glide", "SUAVIZAR", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "amt", "CANTIDAD", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const char* const opts13[] = { "ESTE", "ENTRADA", "MASTER", "S01", "S02", "S03", "S04", "S05", "S06", "S07", "S08", "S09", "S10", "S11", "S12", "S13", "S14", "S15", "S16" };
    const Param mod_follow[] =
    {
        { "src", "FUENTE", "", 0.0, 18.0, 0.0, Curve::options, 0.0, 1.0, opts13, 19 },
        { "att", "ATAQUE", "s", 0.001, 1.0, 0.01, Curve::exp, -6.907755278982137, 6.907755278982137, nullptr, 0 },
        { "rel", "LIBERAR", "s", 0.01, 3.0, 0.25, Curve::exp, -4.605170185988091, 5.703782474656201, nullptr, 0 },
        { "gain", "GANANCIA", "×", 0.0, 8.0, 2.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "amt", "CANTIDAD", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param mod_vel[] =
    {
        { "amt", "CANTIDAD", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param mod_key[] =
    {
        { "amt", "CANTIDAD", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param mod_macro[] =
    {
        { "val", "VALOR", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "amt", "CANTIDAD", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param mod_script[] =
    {
        { "a", "A", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "b", "B", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "amt", "CANTIDAD", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const char* const opts14[] = { "SUAVE", "DURA", "PLIEGUE", "VÁLVULA" };
    const Param fx_drive[] =
    {
        { "type", "TIPO", "", 0.0, 3.0, 0.0, Curve::options, 0.0, 1.0, opts14, 4 },
        { "amt", "CANTIDAD", "%", 0.0, 1.0, 0.4, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "tone", "TONO", "%", 0.0, 1.0, 0.7, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "out", "SALIDA", "dB", -24.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "MEZCLA", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_crush[] =
    {
        { "bits", "BITS", "", 1.0, 16.0, 8.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "rate", "MUESTREO", "Hz", 100.0, 48000.0, 11025.0, Curve::exp, 4.605170185988092, 6.173786103901937, nullptr, 0 },
        { "mix", "MEZCLA", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_filter[] =
    {
        { "type", "TIPO", "", 0.0, 95.0, 0.0, Curve::options, 0.0, 1.0, opts3, 96 },
        { "cut", "CORTE", "Hz", 20.0, 20000.0, 1500.0, Curve::exp, 2.995732273553991, 6.907755278982137, nullptr, 0 },
        { "res", "RESONAN.", "%", 0.0, 1.0, 0.3, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "drive", "DRIVE", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "var", "VAR", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "pan", "ESTÉREO", "", -1.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "MEZCLA", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "lvl", "NIVEL", "dB", -24.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_chorus[] =
    {
        { "rate", "VELOCIDAD", "Hz", 0.05, 8.0, 0.5, Curve::exp, -2.995732273553991, 5.075173815233827, nullptr, 0 },
        { "depth", "PROFUND.", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "MEZCLA", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_phaser[] =
    {
        { "rate", "VELOCIDAD", "Hz", 0.02, 8.0, 0.3, Curve::exp, -3.912023005428146, 5.991464547107982, nullptr, 0 },
        { "depth", "PROFUND.", "%", 0.0, 1.0, 0.7, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "fb", "FEEDBACK", "%", 0.0, 0.95, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "MEZCLA", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const char* const opts15[] = { "LIBRE", "1/32", "1/16", "1/16T", "1/16·", "1/8", "1/8T", "1/8·", "1/4", "1/4T", "1/4·", "1/2", "1 COMPÁS" };
    const Param fx_delay[] =
    {
        { "sync", "TIEMPO", "", 0.0, 12.0, 7.0, Curve::options, 0.0, 1.0, opts15, 13 },
        { "time", "MS LIBRE", "ms", 1.0, 2000.0, 300.0, Curve::exp, 0.0, 7.600902459542082, nullptr, 0 },
        { "fb", "FEEDBACK", "%", 0.0, 0.98, 0.45, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "tone", "TONO", "%", 0.0, 1.0, 0.6, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "pp", "PING-PONG", "", 0.0, 1.0, 1.0, Curve::toggle, 0.0, 1.0, opts0, 2 },
        { "mix", "MEZCLA", "%", 0.0, 1.0, 0.3, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_reverb[] =
    {
        { "size", "TAMAÑO", "%", 0.0, 1.0, 0.6, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "damp", "APAGADO", "%", 0.0, 1.0, 0.4, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "pre", "PREDELAY", "ms", 0.0, 200.0, 10.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "width", "ANCHURA", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "MEZCLA", "%", 0.0, 1.0, 0.3, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_comp[] =
    {
        { "thr", "UMBRAL", "dB", -48.0, 0.0, -18.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "ratio", "RATIO", ":1", 1.0, 20.0, 4.0, Curve::exp, 0.0, 2.995732273553991, nullptr, 0 },
        { "att", "ATAQUE", "ms", 0.1, 100.0, 5.0, Curve::exp, -2.3025850929940455, 6.907755278982137, nullptr, 0 },
        { "rel", "LIBERAR", "ms", 10.0, 1000.0, 120.0, Curve::exp, 2.302585092994046, 4.605170185988092, nullptr, 0 },
        { "gain", "GANANCIA", "dB", 0.0, 24.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_eq[] =
    {
        { "low", "GRAVES", "dB", -18.0, 18.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mid", "MEDIOS", "dB", -18.0, 18.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "freq", "FREC. MED", "Hz", 150.0, 8000.0, 1000.0, Curve::exp, 5.0106352940962555, 3.9765615265657175, nullptr, 0 },
        { "high", "AGUDOS", "dB", -18.0, 18.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const char* const opts16[] = { "1/4", "1/2", "1 COMP", "2 COMP" };
    const char* const opts17[] = { "1/16", "1/8", "1/4", "1/2", "1 COMP", "2 COMP" };
    const char* const opts18[] = { "1/4", "1/8", "1/16", "1/32", "1/64", "1/8T", "1/16T" };
    const Param fx_repeat[] =
    {
        { "every", "CADA", "", 0.0, 3.0, 1.0, Curve::options, 0.0, 1.0, opts16, 4 },
        { "chance", "AZAR", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "gate", "DURACIÓN", "", 0.0, 5.0, 2.0, Curve::options, 0.0, 1.0, opts17, 6 },
        { "grid", "REJILLA", "", 0.0, 6.0, 2.0, Curve::options, 0.0, 1.0, opts18, 7 },
        { "vary", "VARIAR", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "pitch", "TONO ↓", "st", 0.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "MEZCLA", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const char* const opts19[] = { "CUERDA", "VIGA", "MARIMBA", "MEMBRANA", "PLACA", "CAMPANA" };
    const Param fx_body[] =
    {
        { "type", "TIPO", "", 0.0, 5.0, 0.0, Curve::options, 0.0, 1.0, opts19, 6 },
        { "note", "NOTA", "nota", 24.0, 96.0, 48.0, Curve::integer, 0.0, 1.0, nullptr, 0 },
        { "fine", "AFINAR", "ct", -100.0, 100.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "decay", "DURACIÓN", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "bright", "BRILLO", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "spread", "ESTÉREO", "%", 0.0, 1.0, 0.3, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "MEZCLA", "%", 0.0, 1.0, 0.4, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const char* const opts20[] = { "TONO", "FRECUENCIA", "ANILLO" };
    const Param fx_shift[] =
    {
        { "mode", "MODO", "", 0.0, 2.0, 0.0, Curve::options, 0.0, 1.0, opts20, 3 },
        { "semi", "SEMITONOS", "st", -24.0, 24.0, 7.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "fine", "AFINAR", "ct", -100.0, 100.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "freq", "FRECUENC.", "Hz", -1000.0, 1000.0, 40.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "win", "VENTANA", "ms", 10.0, 200.0, 60.0, Curve::exp, 2.302585092994046, 2.995732273553991, nullptr, 0 },
        { "fb", "REALIM.", "%", 0.0, 0.95, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "MEZCLA", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_grain[] =
    {
        { "sync", "TIEMPO", "", 0.0, 12.0, 5.0, Curve::options, 0.0, 1.0, opts15, 13 },
        { "time", "MS LIBRE", "ms", 1.0, 2000.0, 250.0, Curve::exp, 0.0, 7.600902459542082, nullptr, 0 },
        { "pitch", "TONO", "st", -24.0, 24.0, 12.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "spray", "DISPERSAR", "ms", 0.0, 500.0, 40.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "rate", "GRANOS", "/s", 2.0, 150.0, 20.0, Curve::exp, 0.6931471805599453, 4.31748811353631, nullptr, 0 },
        { "fb", "REALIM.", "%", 0.0, 0.95, 0.4, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "MEZCLA", "%", 0.0, 1.0, 0.35, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_ott[] =
    {
        { "amt", "CANTIDAD", "%", 0.0, 1.0, 0.6, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "up", "ARRIBA", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "down", "ABAJO", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "time", "TIEMPO", "×", 0.1, 4.0, 1.0, Curve::exp, -2.3025850929940455, 3.6888794541139363, nullptr, 0 },
        { "lo", "GRAVES", "dB", -12.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mid", "MEDIOS", "dB", -12.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "hi", "AGUDOS", "dB", -12.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "out", "SALIDA", "dB", -24.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const char* const opts21[] = { "ESTE", "S01", "S02", "S03", "S04", "S05", "S06", "S07", "S08", "S09", "S10", "S11", "S12", "S13", "S14", "S15", "S16" };
    const Param fx_gate[] =
    {
        { "thr", "UMBRAL", "dB", -80.0, 0.0, -40.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "att", "ATAQUE", "ms", 0.1, 50.0, 1.0, Curve::exp, -2.3025850929940455, 6.214608098422191, nullptr, 0 },
        { "hold", "MANTENER", "ms", 0.0, 500.0, 20.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "rel", "LIBERAR", "ms", 5.0, 2000.0, 120.0, Curve::exp, 1.6094379124341003, 5.991464547107982, nullptr, 0 },
        { "floor", "RANGO", "dB", -80.0, 0.0, -80.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "src", "LLAVE", "", 0.0, 16.0, 0.0, Curve::options, 0.0, 1.0, opts21, 17 }
    };

    const Param fx_echo[] =
    {
        { "sync", "TIEMPO", "", 0.0, 12.0, 7.0, Curve::options, 0.0, 1.0, opts15, 13 },
        { "time", "MS LIBRE", "ms", 1.0, 2000.0, 350.0, Curve::exp, 0.0, 7.600902459542082, nullptr, 0 },
        { "fb", "REALIM.", "%", 0.0, 1.05, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "wow", "OSCILAR", "%", 0.0, 1.0, 0.3, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "sat", "SATURAR", "%", 0.0, 1.0, 0.3, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "tone", "COLOR", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "duck", "DUCKING", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "noise", "RUIDO", "%", 0.0, 1.0, 0.1, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "MEZCLA", "%", 0.0, 1.0, 0.35, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_freeze[] =
    {
        { "on", "CONGELAR", "", 0.0, 1.0, 0.0, Curve::toggle, 0.0, 1.0, opts0, 2 },
        { "size", "TAMAÑO", "ms", 20.0, 500.0, 120.0, Curve::exp, 2.995732273553991, 3.2188758248682006, nullptr, 0 },
        { "spray", "DISPERSAR", "%", 0.0, 1.0, 0.3, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "pitch", "TONO", "st", -12.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "width", "ESTÉREO", "%", 0.0, 1.0, 0.6, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "MEZCLA", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_width[] =
    {
        { "width", "ANCHURA", "%", 0.0, 2.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mono", "MONO", "Hz", 20.0, 500.0, 20.0, Curve::exp, 2.995732273553991, 3.2188758248682006, nullptr, 0 },
        { "bal", "BALANCE", "", -1.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "gain", "GANANCIA", "dB", -24.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_vinyl[] =
    {
        { "crackle", "CRUJIDO", "%", 0.0, 1.0, 0.3, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "noise", "RUIDO", "%", 0.0, 1.0, 0.15, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "wow", "OSCILAR", "%", 0.0, 1.0, 0.2, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "wear", "DESGASTE", "%", 0.0, 1.0, 0.3, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "radio", "RADIO", "%", 0.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "MEZCLA", "%", 0.0, 1.0, 1.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const char* const opts22[] = { "SENO", "TRIÁNGULO", "CUADRADA", "SIERRA" };
    const Param fx_pan[] =
    {
        { "sync", "COMPÁS", "", 0.0, 14.0, 7.0, Curve::options, 0.0, 1.0, opts9, 15 },
        { "rate", "VELOCIDAD", "Hz", 0.05, 30.0, 2.0, Curve::exp, -2.995732273553991, 6.396929655216146, nullptr, 0 },
        { "shape", "FORMA", "", 0.0, 3.0, 0.0, Curve::options, 0.0, 1.0, opts22, 4 },
        { "amt", "CANTIDAD", "%", 0.0, 1.0, 0.7, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "phase", "FASE L/R", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const char* const opts23[] = { "+12", "+7", "+5", "+19", "-12" };
    const Param fx_shimmer[] =
    {
        { "size", "TAMAÑO", "%", 0.0, 1.0, 0.75, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "shim", "BRILLO", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "pitch", "INTERVALO", "", 0.0, 4.0, 0.0, Curve::options, 0.0, 1.0, opts23, 5 },
        { "damp", "APAGADO", "%", 0.0, 1.0, 0.4, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "pre", "PREDELAY", "ms", 0.0, 200.0, 20.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "mix", "MEZCLA", "%", 0.0, 1.0, 0.35, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const Param fx_trans[] =
    {
        { "att", "ATAQUE", "", -1.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "sus", "SOSTÉN", "", -1.0, 1.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "speed", "RAPIDEZ", "%", 0.0, 1.0, 0.5, Curve::lin, 0.0, 1.0, nullptr, 0 },
        { "out", "SALIDA", "dB", -24.0, 12.0, 0.0, Curve::lin, 0.0, 1.0, nullptr, 0 }
    };

    const char* const filterGroups[] = { "BÁSICOS", "ESCALERA", "MORFOS", "PEINES", "PHASER", "ESPECIALES", "MODERNOS" };
}

const ParamList soundParams { sndList, 68 };
const ParamList masterParams { mstList, 1 };

const ModType modTypes[numModTypes] =
{
    { "lfo", "LFO", false, { mod_lfo, 10 } },
    { "env", "ENVOLVENTE", true, { mod_env, 5 } },
    { "rand", "AZAR", true, { mod_rand, 2 } },
    { "step", "PASOS", false, { mod_step, 4 } },
    { "follow", "SEGUIDOR", false, { mod_follow, 5 } },
    { "vel", "DINÁMICA", true, { mod_vel, 1 } },
    { "key", "NOTA", true, { mod_key, 1 } },
    { "macro", "MACRO", false, { mod_macro, 2 } },
    { "script", "SCRIPT", false, { mod_script, 3 } }
};

const FxType fxTypes[numFxTypes] =
{
    { "drive", "SATURACIÓN", { fx_drive, 5 } },
    { "crush", "BITS", { fx_crush, 3 } },
    { "filter", "FILTRO", { fx_filter, 8 } },
    { "chorus", "CHORUS", { fx_chorus, 3 } },
    { "phaser", "PHASER", { fx_phaser, 4 } },
    { "delay", "RETARDO", { fx_delay, 6 } },
    { "reverb", "REVERB", { fx_reverb, 5 } },
    { "comp", "COMPRESOR", { fx_comp, 5 } },
    { "eq", "ECUALIZADOR", { fx_eq, 4 } },
    { "repeat", "REPETIDOR", { fx_repeat, 7 } },
    { "body", "CUERPO", { fx_body, 7 } },
    { "shift", "DESPLAZADOR", { fx_shift, 7 } },
    { "grain", "RETARDO GRANULAR", { fx_grain, 7 } },
    { "ott", "MULTIBANDA", { fx_ott, 8 } },
    { "gate", "PUERTA", { fx_gate, 6 } },
    { "echo", "ECO DE CINTA", { fx_echo, 9 } },
    { "freeze", "CONGELAR", { fx_freeze, 6 } },
    { "width", "ANCHURA", { fx_width, 4 } },
    { "vinyl", "VINILO", { fx_vinyl, 6 } },
    { "pan", "AUTOPANEO", { fx_pan, 5 } },
    { "shimmer", "SHIMMER", { fx_shimmer, 6 } },
    { "trans", "TRANSITORIOS", { fx_trans, 4 } }
};

const FilterType filterTypes[numFilterTypes] =
{
    { "PB 12", "CORTE", "RESONAN.", "GRASA", 0, 1, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PA 12", "CORTE", "RESONAN.", "GRASA", 0, 1, 2, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "BANDA 12", "CORTE", "RESONAN.", "GRASA", 0, 1, 1, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "NOTCH 12", "CORTE", "RESONAN.", "GRASA", 0, 1, 3, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PB 6", "CORTE", "RESONAN.", "GRASA", 0, 2, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PB 18", "CORTE", "RESONAN.", "GRASA", 0, 1, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 1, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PB 24", "CORTE", "RESONAN.", "GRASA", 0, 1, 0, { 0, 0, 0 }, 0, 2, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PA 6", "CORTE", "RESONAN.", "GRASA", 0, 2, 2, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PA 18", "CORTE", "RESONAN.", "GRASA", 0, 1, 2, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 1, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PA 24", "CORTE", "RESONAN.", "GRASA", 0, 1, 2, { 0, 0, 0 }, 0, 2, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "BANDA 24", "CORTE", "RESONAN.", "GRASA", 0, 1, 1, { 0, 0, 0 }, 0, 2, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PICO 12", "CORTE", "RESONAN.", "GRASA", 0, 1, 4, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PICO 24", "CORTE", "RESONAN.", "GRASA", 0, 1, 4, { 0, 0, 0 }, 0, 2, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "NOTCH 24", "CORTE", "RESONAN.", "GRASA", 0, 1, 3, { 0, 0, 0 }, 0, 2, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "ESCALERA 6", "CORTE", "RESONAN.", "GRASA", 1, 3, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "ESCALERA 12", "CORTE", "RESONAN.", "GRASA", 1, 3, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "ESCALERA 18", "CORTE", "RESONAN.", "GRASA", 1, 3, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "ESCALERA 24", "CORTE", "RESONAN.", "GRASA", 1, 3, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "ESC. LIMPIA", "CORTE", "RESONAN.", "COMPENS.", 1, 3, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 1, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "ESC. SUCIA", "CORTE", "RESONAN.", "GRASA", 1, 3, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 2, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "ESC. ÁCIDA", "CORTE", "RESONAN.", "GRASA", 1, 3, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 4, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "ESC. EMS", "CORTE", "RESONAN.", "GRAVES", 1, 3, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 3, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PB/PA 6", "CORTE", "RESONAN.", "MORFO", 2, 2, 0, { 0, 2, 0 }, 2, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PB/PA 12", "CORTE", "RESONAN.", "MORFO", 2, 1, 0, { 0, 2, 0 }, 2, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PB/BANDA", "CORTE", "RESONAN.", "MORFO", 2, 1, 0, { 0, 1, 0 }, 2, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PB/PICO", "CORTE", "RESONAN.", "MORFO", 2, 1, 0, { 0, 4, 0 }, 2, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PB/NOTCH", "CORTE", "RESONAN.", "MORFO", 2, 1, 0, { 0, 3, 0 }, 2, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PA/BANDA", "CORTE", "RESONAN.", "MORFO", 2, 1, 0, { 2, 1, 0 }, 2, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PA/PICO", "CORTE", "RESONAN.", "MORFO", 2, 1, 0, { 2, 4, 0 }, 2, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PA/NOTCH", "CORTE", "RESONAN.", "MORFO", 2, 1, 0, { 2, 3, 0 }, 2, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "BANDA/PICO", "CORTE", "RESONAN.", "MORFO", 2, 1, 0, { 1, 4, 0 }, 2, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PICO/PICO", "CORTE", "RESONAN.", "MORFO", 2, 20, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PICO/NOTCH", "CORTE", "RESONAN.", "MORFO", 2, 1, 0, { 4, 3, 0 }, 2, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "NOTCH/NOTCH", "CORTE", "RESONAN.", "MORFO", 2, 20, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 1, 0 },
    { "PB·BANDA·PA 12", "CORTE", "RESONAN.", "MORFO", 2, 1, 0, { 0, 1, 2 }, 3, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PB·BANDA·PA 24", "CORTE", "RESONAN.", "MORFO", 2, 1, 0, { 0, 1, 2 }, 3, 2, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PB·PICO·PA 12", "CORTE", "RESONAN.", "MORFO", 2, 1, 0, { 0, 4, 2 }, 3, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PB·PICO·PA 24", "CORTE", "RESONAN.", "MORFO", 2, 1, 0, { 0, 4, 2 }, 3, 2, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PB·NOTCH·PA 12", "CORTE", "RESONAN.", "MORFO", 2, 1, 0, { 0, 3, 2 }, 3, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PB·NOTCH·PA 24", "CORTE", "RESONAN.", "MORFO", 2, 1, 0, { 0, 3, 2 }, 3, 2, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "BD·PICO·NOTCH 12", "CORTE", "RESONAN.", "MORFO", 2, 1, 0, { 1, 4, 3 }, 3, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "BD·PICO·NOTCH 24", "CORTE", "RESONAN.", "MORFO", 2, 1, 0, { 1, 4, 3 }, 3, 2, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PEINE +", "TONO", "REALIM.", "AMORTIG.", 3, 6, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PEINE -", "TONO", "REALIM.", "AMORTIG.", 3, 6, 0, { 0, 0, 0 }, 0, 1, -1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PEINE BANDA +", "TONO", "REALIM.", "BANDA", 3, 6, 0, { 0, 0, 0 }, 0, 1, 1, 2, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PEINE BANDA -", "TONO", "REALIM.", "BANDA", 3, 6, 0, { 0, 0, 0 }, 0, 1, -1, 2, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PEINE PB +", "TONO", "REALIM.", "BRILLO", 3, 6, 0, { 0, 0, 0 }, 0, 1, 1, 1, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PEINE PB -", "TONO", "REALIM.", "BRILLO", 3, 6, 0, { 0, 0, 0 }, 0, 1, -1, 1, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "FLANGER +", "TONO", "REALIM.", "AMORTIG.", 3, 6, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 1, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "FLANGER -", "TONO", "REALIM.", "AMORTIG.", 3, 6, 0, { 0, 0, 0 }, 0, 1, -1, 0, 0, false, 0, 0, 4, 1, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "FLANGER BANDA +", "TONO", "REALIM.", "BANDA", 3, 6, 0, { 0, 0, 0 }, 0, 1, 1, 2, 0, false, 0, 0, 4, 1, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "FLANGER BANDA -", "TONO", "REALIM.", "BANDA", 3, 6, 0, { 0, 0, 0 }, 0, 1, -1, 2, 0, false, 0, 0, 4, 1, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "FLANGER PB +", "TONO", "REALIM.", "BRILLO", 3, 6, 0, { 0, 0, 0 }, 0, 1, 1, 1, 0, false, 0, 0, 4, 1, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "FLANGER PB -", "TONO", "REALIM.", "BRILLO", 3, 6, 0, { 0, 0, 0 }, 0, 1, -1, 1, 0, false, 0, 0, 4, 1, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PHASER 12 +", "CORTE", "REALIM.", "DISPERS.", 4, 7, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 4, 0, 0, 0, 0, 0, 0 },
    { "PHASER 12 -", "CORTE", "REALIM.", "DISPERS.", 4, 7, 0, { 0, 0, 0 }, 0, 1, -1, 0, 0, false, 0, 0, 4, 0, 0, 4, 0, 0, 0, 0, 0, 0 },
    { "PHASER 24 +", "CORTE", "REALIM.", "DISPERS.", 4, 7, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 8, 0, 0, 0, 0, 0, 0 },
    { "PHASER 24 -", "CORTE", "REALIM.", "DISPERS.", 4, 7, 0, { 0, 0, 0 }, 0, 1, -1, 0, 0, false, 0, 0, 4, 0, 0, 8, 0, 0, 0, 0, 0, 0 },
    { "PHASER 36 +", "CORTE", "REALIM.", "DISPERS.", 4, 7, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 12, 0, 0, 0, 0, 0, 0 },
    { "PHASER 36 -", "CORTE", "REALIM.", "DISPERS.", 4, 7, 0, { 0, 0, 0 }, 0, 1, -1, 0, 0, false, 0, 0, 4, 0, 0, 12, 0, 0, 0, 0, 0, 0 },
    { "PHASER 48 +", "CORTE", "REALIM.", "DISPERS.", 4, 7, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 16, 0, 0, 0, 0, 0, 0 },
    { "PHASER 48 -", "CORTE", "REALIM.", "DISPERS.", 4, 7, 0, { 0, 0, 0 }, 0, 1, -1, 0, 0, false, 0, 0, 4, 0, 0, 16, 0, 0, 0, 0, 0, 0 },
    { "PHASER 48 PB", "CORTE", "REALIM.", "DISPERS.", 4, 7, 0, { 0, 0, 0 }, 0, 1, 1, 0, 1, false, 0, 0, 4, 0, 0, 16, 0, 0, 0, 0, 0, 0 },
    { "PHASER 48 PA", "CORTE", "REALIM.", "DISPERS.", 4, 7, 0, { 0, 0, 0 }, 0, 1, 1, 0, 3, false, 0, 0, 4, 0, 0, 16, 0, 0, 0, 0, 0, 0 },
    { "EQ GRAVES 6", "CORTE", "Q", "GANANCIA", 5, 5, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 1 },
    { "EQ GRAVES 12", "CORTE", "Q", "GANANCIA", 5, 5, 0, { 0, 0, 0 }, 0, 2, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 1 },
    { "EQ BANDA 12", "CORTE", "Q", "GANANCIA", 5, 5, 4, { 0, 0, 0 }, 0, 2, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 2 },
    { "EQ AGUDOS 6", "CORTE", "Q", "GANANCIA", 5, 5, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 3 },
    { "EQ AGUDOS 12", "CORTE", "Q", "GANANCIA", 5, 5, 0, { 0, 0, 0 }, 0, 2, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 3 },
    { "ANILLO", "FRECUENC.", "SUAVIZAR", "FORMA", 5, 10, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 1, 0, 0, 0, 0, 0 },
    { "ANILLO ×2", "FRECUENC.", "SUAVIZAR", "RELACIÓN", 5, 10, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 2, 0, 0, 0, 0, 0 },
    { "MUESTREO", "FRECUENC.", "RESONAN.", "SUAVIZAR", 5, 11, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "MUESTREO -", "FRECUENC.", "RESONAN.", "SUAVIZAR", 5, 11, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 1, 0, 0, 0, 0 },
    { "PEINES", "TONO", "REALIM.", "AMORTIG.", 5, 18, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PASATODO", "CORTE", "DIFUSIÓN", "ETAPAS", 5, 8, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "REVERB", "TONO", "DECAIM.", "AMORTIG.", 5, 9, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PB FRANCÉS", "CORTE", "RESONAN.", "RESON. 2", 5, 4, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PB ALEMÁN", "CORTE", "RESONAN.", "GRASA", 5, 3, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, true, 0, 5, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "REFUERZO GRAVE", "CORTE", "RESONAN.", "CANTIDAD", 5, 1, 5, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "FORMANTE I", "VOCAL", "NITIDEZ", "DESPLAZ.", 5, 12, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "FORMANTE II", "VOCAL", "NITIDEZ", "DESPLAZ.", 5, 12, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 1, 0, 0, 0 },
    { "FORMANTE III", "DESPLAZ.", "NITIDEZ", "VOCAL", 5, 12, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 2, 1, 0, 0 },
    { "RECHAZO BANDA", "CORTE", "RESONAN.", "ANCHURA", 5, 13, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PEINE DIST 1 PB", "TONO", "REALIM.", "FILTRO", 5, 6, 0, { 0, 0, 0 }, 0, 1, 1, 0, 1, false, 0, 0, 4, 0, 1, 0, 0, 0, 0, 0, 0, 0 },
    { "PEINE DIST 1 BANDA", "TONO", "REALIM.", "FILTRO", 5, 6, 0, { 0, 0, 0 }, 0, 1, 1, 0, 2, false, 0, 0, 4, 0, 1, 0, 0, 0, 0, 0, 0, 0 },
    { "PEINE DIST 2 PB", "TONO", "REALIM.", "FILTRO", 5, 6, 0, { 0, 0, 0 }, 0, 1, 1, 0, 1, false, 0, 0, 4, 0, 2, 0, 0, 0, 0, 0, 0, 0 },
    { "PEINE DIST 2 BANDA", "TONO", "REALIM.", "FILTRO", 5, 6, 0, { 0, 0, 0 }, 0, 1, 1, 0, 2, false, 0, 0, 4, 0, 2, 0, 0, 0, 0, 0, 0, 0 },
    { "GRITO PB", "CORTE", "RESONAN.", "GRITO", 5, 14, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "GRITO BANDA", "CORTE", "RESONAN.", "GRITO", 5, 14, 1, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "AVISPA", "CORTE", "RESONAN.", "MORFO", 6, 15, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "MEZCLADOR DJ", "POSICIÓN", "RESONAN.", "PENDIENTE", 6, 16, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "DIFUSOR", "CORTE", "NITIDEZ", "ETAPAS", 6, 17, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "PEINE DOBLE", "TONO", "REALIM.", "RELACIÓN", 6, 19, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "EXPANSOR MM", "CORTE", "RESONAN.", "MODO", 6, 3, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 6, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "EXPANSOR BANDA", "CORTE", "RESONAN.", "PENDIENTE", 6, 3, 0, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 7, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "POLO-CERO", "CORTE", "RESONAN.", "CERO", 6, 1, 6, { 0, 0, 0 }, 0, 1, 1, 0, 0, false, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0 }
};

const char* const punchNames[numPunch] =
{
    "LOOP 1/4", "LOOP 1/8", "LOOP 1/16", "LOOP 1/32", "UNÍSONO", "OCTAVA ↑", "OCTAVA ↓", "STUTTER", "STUTTER 3", "SCRATCH", "FRENO", "REVERSO", "PASO BAJO", "PASO ALTO", "BITS", "ECO", "UNÍSONO GRAVE", "SCRATCH RÁPIDO", "CUANTIZAR 6/8", "REDISPARO", "CONGELAR", "REPETIR ↓", "TRÉMOLO", "PUERTA", "VINILO", "RADIO", "SHIMMER", "GRANOS", "DESPLAZAR", "ROBOT", "APLASTAR", "CINTA"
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
