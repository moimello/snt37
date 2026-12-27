/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 M. Geisler (genkigenki/makkuro)
 * Changed for SNT37 (2026-12-26): out of plat_fm1.c, so the simulator and a test run it too; a rest position that is
 * found again, ranges a lone bad reading cannot stretch, times in milliseconds. */
/* The M-Vave SMK-37's wheels, from their raw readings (mux C, 0..1023; hardware notes, 6.5: on a unit the pitch wheel
 * rests at ~535 and travels ~445..640, the mod wheel ~474..629, up = lower). The travel is short and differs between
 * units, and a spring does not bring a wheel back to quite the same place.
 *
 * Pitch, -127..127. The centre is where the wheel rests: taken once the reading has stood still for 0.3 s after
 * power-on (nothing bends before that); from then on, standing still close to the usual rest takes the centre there, so the wheel is
 * in tune wherever the spring leaves it. A wheel held at power-on (a reading far from the usual rest) is doubted: the
 * next place where it stands still is taken, until that is a usual one. A full bend comes at the end of the travel seen
 * so far, and at least at 75 counts, at most at 130: a wrong reading cannot make the wheel weak for good.
 * Mod, 0..127, up = more, from the travel seen, held to what a wheel can do. */
enum { WHL_NOM = 535, WHL_SURE = 35, WHL_NEAR = 20, WHL_FAR = 36, WHL_DEAD = 10, WHL_FULL0 = 75, WHL_FULLMAX = 130,
       WHL_STILL = 3, WHL_MLO0 = 485, WHL_MHI0 = 615, WHL_MLOMIN = 440, WHL_MHIMAX = 665, WHL_MDEAD = 12 };
static struct {
    uint8_t started, ready, doubt;       /* a first reading; the centre is known; it may be a held wheel's */
    int8_t beyond[4];                    /* steps in a row past each end: pitch down, up, mod up, down */
    int32_t raw, centre, home;           /* home: the usual rest; the centre moves around it with the spring */
    int32_t full[2];                     /* counts from the centre to a full bend: down, up */
    int32_t ref, mlo, mhi, out_p, out_m;
    uint32_t still_t, ref_t, move_t;
} whl;

/* an end moves out only when the readings stay past it: three steps in a row */
static int whl_past(uint32_t i, int past)
{
    whl.beyond[i] = (int8_t)(!past ? 0 : whl.beyond[i] < 3 ? whl.beyond[i] + 1 : 3);
    return whl.beyond[i] >= 3;
}

/* the readings are not to be trusted now: standing still starts over, so nothing is learnt from them (SNT37) */
static void whl_hold(uint32_t ms)
{
    if (whl.started)
        whl.still_t = whl.ref_t = whl.move_t = ms;
}

/* one step (a few a hundredth of a second): 1 = *pitch or *modw changed; both are written either way */
static int whl_step(int32_t p, int32_t m, uint32_t ms, int32_t *pitch, int32_t *modw)
{
    int32_t d, a, h, b = 0, mw, side, still, was_p = whl.out_p, was_m = whl.out_m;
    if (!whl.started) {
        whl.started = 1;
        whl.ref = p;
        whl.still_t = whl.ref_t = whl.move_t = ms;
        whl.centre = whl.home = WHL_NOM;
        whl.full[0] = whl.full[1] = WHL_FULL0;
        whl.mlo = WHL_MLO0;
        whl.mhi = WHL_MHI0;
    }
    whl.raw = p;
    if (p - whl.ref > WHL_STILL || whl.ref - p > WHL_STILL) {
        whl.ref = p;
        whl.still_t = whl.ref_t = ms;
    } else if (ms - whl.ref_t >= 200u) {         /* (noise around a rest is no movement) */
        whl.ref += (p > whl.ref) - (p < whl.ref);
        whl.ref_t = ms;
    }
    still = (int32_t)(ms - whl.still_t);
    d = p - whl.centre;
    a = d < 0 ? -d : d;
    h = p < whl.home ? whl.home - p : p - whl.home;
    if (!whl.ready) {
        int usual = p - WHL_NOM <= WHL_SURE && WHL_NOM - p <= WHL_SURE;
        if (still >= (usual ? 300 : 1500)) {
            whl.centre = whl.home = p;
            whl.ready = 1;
            whl.doubt = (uint8_t)!usual;
        }
        d = a = 0;
    } else if (whl.doubt && a > WHL_NEAR && still >= 1500) {
        whl.centre = whl.home = p;
        whl.doubt = (uint8_t)!(p - WHL_NOM <= WHL_SURE && WHL_NOM - p <= WHL_SURE);
        whl.full[0] = whl.full[1] = WHL_FULL0;
        d = a = 0;
    } else if (((h <= WHL_NEAR && still >= 300) || (h <= WHL_FAR && still >= 4000)) && ms - whl.move_t >= 15u) {
        whl.centre += d / 4 + (d > 0) - (d < 0);   /* at rest: the centre goes there, in a tenth of a second */
        if (h > WHL_NEAR)
            whl.home += p > whl.home ? 1 : -1;     /* (it rests there for long: so that is home) */
        whl.move_t = ms;
        d = p - whl.centre;
        a = d < 0 ? -d : d;
    }
    side = d > 0;
    if (whl_past(0, d < -whl.full[0]) || whl_past(1, d > whl.full[1]))
        whl.full[side] = a < WHL_FULLMAX ? a : WHL_FULLMAX;
    if (a > WHL_DEAD) {
        b = (a - WHL_DEAD) * 127 / (whl.full[side] * 7 / 8 - WHL_DEAD);
        b = b > 127 ? 127 : b;
    }
    whl.out_p = d < 0 ? -b : b;
    if (whl_past(2, m < whl.mlo))
        whl.mlo = m > WHL_MLOMIN ? m : WHL_MLOMIN;
    if (whl_past(3, m > whl.mhi))
        whl.mhi = m < WHL_MHIMAX ? m : WHL_MHIMAX;
    mw = whl.mhi - m <= WHL_MDEAD ? 0 : (whl.mhi - m - WHL_MDEAD) * 127 / (whl.mhi - whl.mlo - WHL_MDEAD - 3);
    whl.out_m = mw > 127 ? 127 : mw;
    *pitch = whl.out_p;
    *modw = whl.out_m;
    return whl.out_p != was_p || whl.out_m != was_m;
}
