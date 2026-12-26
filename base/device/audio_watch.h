/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 autores do SNT37 */
/* What the audio interrupt does with a free half, and why one was late (plat.h plat_audio_t). Written for SNT37
 * (2026-12-26); apart from main_fm1.c so testes/app_audio.c can run it against a simulated DMA. The includer gives:
 *   AW_FREE()      the half the DMA is not playing (0 / 1)      AW_ACK()     clear its pending flag
 *   AW_TICKS()     a free-running counter                       AW_PER_US    its ticks in a microsecond
 *   AW_MS()        milliseconds since boot                      AW_WRITING() a flash erase or program is under way
 *   AW_RENDER(h)   fill half h                                  AW_BUDGET    a half's time, us
 *   AW_SHED()      over 90 % of it: the app sheds what it can */
static plat_audio_t pa_now;
static struct { uint32_t entry, us; uint8_t seen; } aw;     /* the last entry, the last render's time */

static void audio_note(uint32_t why, uint32_t pct, uint32_t held)
{
    pa_now.why = why;
    pa_now.why_pct = pct;
    pa_now.why_held = held;
    pa_now.why_ms = AW_MS();
    pa_now.why_n++;                      /* (the app keeps what it was playing in that very block) */
}

/* the interrupt: one half, and the next at once if the DMA moved on meanwhile. Its flag rose during the render and the
 * ack clears it: without the second pass that half would play its old sound once more, a gap of a whole block for a
 * render a hair too long. Twice at most: a render that never fits must leave the main loop some time. */
static void audio_half(void)
{
    uint32_t pass, now = AW_TICKS(), gap = (now - aw.entry) / AW_PER_US, held = 0;
    if (aw.seen && gap > AW_BUDGET)
        held = (gap - AW_BUDGET) * 100u / AW_BUDGET;         /* how late it was called, in % of a block */
    aw.seen = 1;
    if (held >= 100u && !AW_WRITING()) {                     /* whole halves went by with no call: a gap, whatever follows */
        pa_now.late++;
        pa_now.held++;
        if (pa_now.why != AUDIO_LATE)
            audio_note(AUDIO_HELD, 0, held);
    }
    for (pass = 0; pass < 2u; pass++) {
        uint32_t half = AW_FREE(), t0 = aw.entry = AW_TICKS(), pct;
        AW_RENDER(half);
        aw.us = (AW_TICKS() - t0) / AW_PER_US;
        pct = aw.us * 100u / AW_BUDGET;
        if (pct > pa_now.max_pct)
            pa_now.max_pct = pct;
        if (pct > 90u) {
            pa_now.heavy++;
            if (pa_now.why != AUDIO_LATE)
                audio_note(AUDIO_HEAVY, pct, 0);
            AW_SHED();
        }
        AW_ACK();
        if (AW_FREE() == half)
            break;
        /* the DMA moved on. The render's fault, or was it called late: by a flash write (made only in silence, over a
         * cleared buffer: nothing to hear, and counted with the writes), or by something else that held interrupts */
        if (pct <= 90u && AW_WRITING()) {
            held = 0;
            continue;
        }
        if (held >= 100u && pct <= 90u) {                    /* (counted above) */
            held = 0;
            continue;
        }
        pa_now.late++;
        if (pct > 90u) {
            audio_note(AUDIO_LATE, pct, 0);
        } else {
            pa_now.held++;
            if (pa_now.why != AUDIO_LATE)
                audio_note(AUDIO_HELD, pct, held);
        }
        held = 0;
    }
}
