// Generado por Tests/Grillo/make_tables.js a partir de Grillo.html. No editar a mano.
#pragma once

namespace valley::grillo
{
    /** Número de cada parámetro del sonido (el orden de SND_P). */
    namespace si
    {
        enum : int { start, len, tune, fine, rev, loop, engine, st_speed, st_size, gr_pos, gr_size, gr_dens, gr_spray, gr_pitch, gr_scan, gr_width, wt_pos, wt_bend, fm_pos, fm_ratio, fm_index, fm_fb, ad_pos, ad_parts, ad_tilt, ad_odd, ad_str, ph_decay, ph_damp, ph_exc, ph_dry, vc_car, vc_speed, vc_form, vc_q, vc_dry, osc_wave, osc_lvl, osc_oct, osc_det, flt_type, cut, res, drive, fenv, ktrk, fvar, fpan, fmix, flvl, fa, fd, fs, fr, aa, ad, as, ar, vol, pan, vsens, poly, arp_on, arp_mode, arp_chord, arp_rate, arp_oct, arp_gate, count };
    }

    enum ModKind : int { modLfo, modEnv, modRand, modStep, modFollow, modVel, modKey, modMacro, modScript, numModTypes };
    enum FxKind : int { fxDrive, fxCrush, fxFilter, fxChorus, fxPhaser, fxDelay, fxReverb, fxComp, fxEq, fxRepeat, fxBody, fxShift, fxGrain, fxOtt, fxGate, fxEcho, fxFreeze, fxWidth, fxVinyl, fxPan, fxShimmer, fxTrans, numFxTypes };

    constexpr int numFilterTypes = 96, numPunch = 32;
}
