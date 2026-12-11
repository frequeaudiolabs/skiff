/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Freaque Audio Labs (Skiff), on tests/jun6_test.c's harness */
/* AJ6 (src/eng_ajuno.c, a six-voice analog-style synth of multi-stage envelopes) on the host, through hostsim.c:
 *   build/host/aj6_test    (built with -I<dir of ajuno_bank.h made from tests/aj6_fixture/>: three sounds, then INIT)
 * 1. the engine: selectable (engine 16), the name, its places (32, INIT where no file took one), GRAIN and PHYS left out.
 * 2. every place sounds, stays under full scale, ends after the release; at most six voices.
 * 3. the envelopes: T1 (attack), L3 (sustain level), T4 (release), a pluck by L2 and L3 at zero, the key's shortening,
 *    the filter's envelope, the velocity's depth.
 * 4. the waves: every saw, pulse and sub keeps the pitch; the octave and the sub's octave; no DC from a narrow sub.
 * 5. the range, the high-pass filter, the gate mode and its level, EDIT (cutoff, tune, attack, release), bounded at full resonance.
 * 6. the record (a user preset holds the 39 values and EDIT), the frames (tools/gen_ajuno_bank.py and the emulator's export agree).  */
#include <stdarg.h>
#define main hostsim_main
#include "hostsim.c"
#define UP_HOST 1
#include "../firmware/src/upreset.c"            /* (the record: up_set_sound, up_params; no flash) */
#undef main

static int fails;
static void check(const char *what, int ok, const char *fmt, ...)
{
    printf("aj6: %-72s %s", what, ok ? "ok" : "FAIL");
    if (fmt) {
        va_list ap;
        va_start(ap, fmt);
        printf("  (");
        vprintf(fmt, ap);
        printf(")");
        va_end(ap);
    }
    printf("\n");
    fails += !ok;
}

#define MAXN (FS * 8u)
static int32_t buf[MAXN];

static track_t *tk(uint32_t pi)
{
    track_t *t = &trk[0];
    uint32_t i;
    host_tracks_init();
    memset(eng_mem, 0, sizeof eng_mem);
    memset(eng_lite, 0, sizeof eng_lite);
    memset(t->v, 0, sizeof t->v);
    host_preset(t, ENGI_AJ6, pi);
    for (i = 0; i < 4u; i++)
        t->p[P_DIST + i] = 0;
    return t;
}
static void run(uint32_t from, uint32_t n)
{
    uint32_t i, k;
    for (k = 0; k < n; k += CTL) {
        int32_t o[2 * CTL];
        mix_block(o, CTL);
        for (i = 0; i < CTL && k + i < n; i++)
            buf[from + k + i] = o[2 * i];
    }
}
static uint32_t nact(track_t *t)
{
    uint32_t i, c = 0;
    for (i = 0; i < NVOICE; i++)
        c += t->v[i].active;
    return c;
}
static void chord(track_t *t, uint32_t n_notes)
{
    static const uint8_t N[4] = {48, 55, 60, 64};
    uint32_t i;
    for (i = 0; i < n_notes; i++)
        trk_note_on(t, N[i], 100);
}
static void release(track_t *t, uint32_t n_notes)
{
    static const uint8_t N[4] = {48, 55, 60, 64};
    uint32_t i;
    for (i = 0; i < n_notes; i++)
        trk_note_off(t, N[i]);
}
static int32_t peak(uint32_t a, uint32_t b)
{
    int32_t p = 0;
    uint32_t i;
    for (i = a; i < b; i++)
        p = abs(buf[i]) > p ? abs(buf[i]) : p;
    return p;
}
static double dc(uint32_t a, uint32_t b)
{
    double s = 0;
    uint32_t i;
    for (i = a; i < b; i++)
        s += buf[i];
    return s / (b - a);
}
static double hf(uint32_t a, uint32_t b)             /* energy of the first difference: the high end */
{
    double s = 0;
    uint32_t i;
    for (i = a + 1; i < b; i++)
        s += (double)(buf[i] - buf[i - 1]) * (buf[i] - buf[i - 1]);
    return sqrt(s / (b - a));
}
static double rms(uint32_t a, uint32_t b)
{
    double s = 0;
    uint32_t i;
    for (i = a; i < b; i++)
        s += (double)buf[i] * buf[i];
    return sqrt(s / (b - a));
}
static double hz(uint32_t a, uint32_t b, double expect)   /* the pitch near EXPECT Hz: the lag of the best autocorrelation within -+ 40 % of it */
{
    uint32_t lag, lo = (uint32_t)(FS / (expect * 1.4)), hi = (uint32_t)(FS / (expect / 1.4)), best = lo, i;
    double bv = -1e30;
    for (lag = lo; lag <= hi; lag++) {
        double c = 0;
        for (i = a; i + lag < b; i++)
            c += (double)buf[i] * buf[i + lag];
        if (c > bv * 1.0005) {
            bv = c;
            best = lag;
        }
    }
    return (double)FS / (double)best;
}
static uint32_t silent_at(uint32_t from, uint32_t to, int32_t lim)    /* the first block (sample index) after FROM that stays under LIM to TO, or TO */
{
    uint32_t i, last = from;
    for (i = from; i < to; i++)
        if (abs(buf[i]) > lim)
            last = i;
    return last;
}
static void note_run(track_t *t, uint32_t n, uint32_t len)
{
    trk_note_on(t, n, 100);
    run(0, len);
}
static int close_to(double a, double b, double tol) { return fabs(a - b) <= tol * b; }

/* the sound of a slot's list: a table of (slot, value) set on an INIT track */
#define SET(t, id, v) ((t)->p[(id)] = (int16_t)(v))

int main(int argc, char **argv)
{
    track_t *t;
    uint32_t pi, k;
    (void)argc;
    (void)argv;
    /* 1 */
    check("the engine is number 16 and has a name", ENGINES[ENGI_AJ6] == &ENG_AJ6 && ENGI_AJ6 == 16u && !strcmp(ENG_AJ6.name, "AJ6") &&
              !strcmp(N_ENGNAME[16], "AJ6"), 0);
    check("39 slots, 10 pages of titles, the sheet's engine (xe_sheet)", ENG_AJ6.nx == 39 && ENG_AJ6.xtitle && ENG_AJ6.xedit, 0);
    check("AJ INIT then the 32 places", ENG_AJ6.npresets == 1u + 32u && AJ_NBANK == 32u && !strcmp(ENG_AJ6.presets[0].name, "AJ INIT"), "%u presets",
          (unsigned)ENG_AJ6.npresets);
    check("the places: the fixture's sounds by their file names, then INIT's as \"AJ nn\"",
          !strcmp(ENG_AJ6.presets[1].name, "ACID") && !strcmp(ENG_AJ6.presets[2].name, "PAIR 01") &&
              !strcmp(ENG_AJ6.presets[3].name, "PAIR 02") && !strcmp(ENG_AJ6.presets[4].name, "AJ 04") &&
              !strcmp(ENG_AJ6.presets[32].name, "AJ 32"), "%s %s %s", ENG_AJ6.presets[1].name, ENG_AJ6.presets[4].name, ENG_AJ6.presets[32].name);
    {
        int ok = 1;
        for (k = 0; k < AJ_RAW; k++)                  /* the slots' defaults are AJ INIT's; the generator's INIT is the same */
            ok &= AJ_X[k].def == AJ_OWN[0][k] && AJ_BANK[3][k] == AJ_OWN[0][k];
        check("INIT: the slots' defaults, the engine's, and the generator's places agree", ok, 0);
    }
#if !FELUCCA_GRAIN && !FELUCCA_PHYS
    check("GRAIN and PHYS are left out (their numbers stay, not offered)", !eng_ok(ENGI_GRAIN) && !eng_ok(ENGI_PHYS) && eng_ok(ENGI_AJ6) &&
              NENG_SHOWN == NENGINES - 3u + 0u * FELUCCA_FM4, 0);
#endif
    /* 2 */
    for (pi = 0; pi < ENG_AJ6.npresets; pi++) {
        if (pi > 6 && pi < 30)
            continue;                                   /* (the INIT places are the same: a few of them) */
        t = tk(pi);
        chord(t, 3);
        run(0, FS * 2u);
        release(t, 3);
        run(FS * 2u, FS * 3u);
        if (peak(FS / 8u, FS * 2u) < 800 || peak(0, FS * 2u) >= 32000 || silent_at(FS * 2u + FS / 2u, FS * 5u, 40) > FS * 2u + FS / 2u + 2u)
            check("a place sounds, is under full scale, ends", 0, "%s: peak %d, last loud at %u", ENG_AJ6.presets[pi].name,
                  (int)peak(0, FS * 2u), (unsigned)silent_at(FS * 2u + FS / 2u, FS * 5u, 40));
    }
    check("every place sounds, is under full scale, ends after the release", fails == 0, 0);
    {
        uint32_t n;
        t = tk(0);
        for (k = 0; k < 8u; k++)
            trk_note_on(t, 40u + 3u * k, 100);
        run(0, FS / 4u);
        n = nact(t);
        check("at most six voices", n <= 6u && n >= 3u, "%u voices", (unsigned)n);
    }
    /* 3 the envelopes */
    {
        double r0, r1;
        t = tk(0);
        SET(t, P_AJ_AT + AJ_T1, 90);                 /* a slow attack: quiet early, loud late */
        note_run(t, 57, FS * 3u);
        r0 = rms(FS / 8u, FS / 4u);
        r1 = rms(FS * 2u, FS * 3u);
        check("A T1: a slow attack (quieter early)", r0 < r1 * 0.5 && r1 > 500, "rms %.0f -> %.0f", r0, r1);
        t = tk(0);
        note_run(t, 57, FS * 2u);
        r0 = rms(FS, FS * 2u);
        t = tk(0);
        SET(t, P_AJ_AT + AJ_L1 + 2, 64);             /* L3 half: the held level is about half (the stage reaches it from L2 at T3) */
        SET(t, P_AJ_AT + AJ_L1 + 1, 64);
        SET(t, P_AJ_AT + AJ_L1, 64);
        note_run(t, 57, FS * 2u);
        r1 = rms(FS, FS * 2u);
        check("A L1 L2 L3: the held level follows L3", close_to(r1, r0 * 64.0 / 127.0, 0.12), "rms %.0f against %.0f x 0.50", r1, r0);
    }
    {
        double r0, r1;
        uint32_t e0, e1;
        t = tk(0);
        SET(t, P_AJ_AT + AJ_T4, 10);
        trk_note_on(t, 57, 100);
        run(0, FS / 2u);
        trk_note_off(t, 57);
        run(FS / 2u, FS * 3u);
        e0 = silent_at(FS / 2u, FS * 3u, 40);
        t = tk(0);
        SET(t, P_AJ_AT + AJ_T4, 90);
        trk_note_on(t, 57, 100);
        run(0, FS / 2u);
        trk_note_off(t, 57);
        run(FS / 2u, FS * 3u);
        e1 = silent_at(FS / 2u, FS * 3u, 40);
        check("A T4: the release's time", e1 > e0 + FS / 2u, "ends at %u and %u samples", (unsigned)e0, (unsigned)e1);
        t = tk(0);                                    /* a pluck: L2 and L3 at 0, T2 at 60: loud at first, gone while the key is held */
        SET(t, P_AJ_AT + AJ_T1 + 1, 60);
        SET(t, P_AJ_AT + AJ_L1 + 1, 0);
        SET(t, P_AJ_AT + AJ_L1 + 2, 0);
        note_run(t, 57, FS * 3u);
        r0 = rms(0, FS / 16u);
        r1 = rms(FS * 2u, FS * 3u);
        check("A L2 = L3 = 0: a pluck that dies with the key held", r0 > 800 && r1 < r0 * 0.02, "rms %.0f -> %.0f", r0, r1);
    }
    {
        uint32_t e_lo, e_hi;
        t = tk(0);
        SET(t, P_AJ_AT + AJ_T4, 75);
        SET(t, P_AJ_AT + AJ_KF, 127);
        trk_note_on(t, 36, 100);
        run(0, FS / 4u);
        trk_note_off(t, 36);
        run(FS / 4u, FS * 6u);
        e_lo = silent_at(FS / 4u, FS * 6u, 40);
        t = tk(0);
        SET(t, P_AJ_AT + AJ_T4, 75);
        SET(t, P_AJ_AT + AJ_KF, 127);
        trk_note_on(t, 84, 100);
        run(0, FS / 4u);
        trk_note_off(t, 84);
        run(FS / 4u, FS * 6u);
        e_hi = silent_at(FS / 4u, FS * 6u, 40);
        check("A KF: a high key shortens the times", e_hi + FS / 4u < e_lo, "ends at %u (low) and %u (high)", (unsigned)e_lo, (unsigned)e_hi);
    }
    {
        double h0, h1;
        t = tk(0);                                    /* the filter's envelope: the cutoff falls from L1 to L3 = 0 */
        SET(t, P_AJ_CUT, 30);
        SET(t, P_AJ_ENV, 127);
        SET(t, P_AJ_FT + AJ_T1 + 1, 75);
        SET(t, P_AJ_FT + AJ_L1 + 1, 0);
        SET(t, P_AJ_FT + AJ_L1 + 2, 0);
        SET(t, P_AJ_SAW, 1);
        note_run(t, 48, FS * 3u);
        h0 = hf(FS / 16u, FS / 8u);
        h1 = hf(FS * 2u, FS * 3u);
        check("F T2 L2 L3 and ENV AMT: the filter closes through the note", h0 > h1 * 3.0, "hf %.0f -> %.0f", h0, h1);
        t = tk(0);
        SET(t, P_AJ_CUT, 30);
        SET(t, P_AJ_ENV, 127);
        SET(t, P_AJ_POL, 1);                          /* inverted: the cutoff goes down with the envelope */
        SET(t, P_AJ_FT + AJ_L1, 0);
        SET(t, P_AJ_FT + AJ_L1 + 1, 0);
        SET(t, P_AJ_FT + AJ_L1 + 2, 0);
        note_run(t, 48, FS);
        h1 = hf(FS / 2u, FS);
        t = tk(0);
        SET(t, P_AJ_CUT, 30);
        SET(t, P_AJ_ENV, 127);
        SET(t, P_AJ_FT + AJ_L1, 0);
        SET(t, P_AJ_FT + AJ_L1 + 1, 0);
        SET(t, P_AJ_FT + AJ_L1 + 2, 0);
        note_run(t, 48, FS);
        h0 = hf(FS / 2u, FS);
        check("ENV POL: the same levels, either way (L at 0: the same)", close_to(h0, h1, 0.05), "hf %.0f and %.0f", h0, h1);
    }
    {
        double soft, hard;
        t = tk(0);
        SET(t, P_AJ_ADYN, 127);
        trk_note_on(t, 57, 30);
        run(0, FS);
        soft = rms(FS / 2u, FS);
        t = tk(0);
        SET(t, P_AJ_ADYN, 127);
        trk_note_on(t, 57, 127);
        run(0, FS);
        hard = rms(FS / 2u, FS);
        check("VCA DYN: the velocity's depth", soft < hard * 0.4, "rms %.0f soft, %.0f hard", soft, hard);
        t = tk(0);
        SET(t, P_AJ_ADYN, 0);
        trk_note_on(t, 57, 30);
        run(0, FS);
        soft = rms(FS / 2u, FS);
        t = tk(0);
        SET(t, P_AJ_ADYN, 0);
        trk_note_on(t, 57, 127);
        run(0, FS);
        hard = rms(FS / 2u, FS);
        check("VCA DYN 0: the velocity does nothing", close_to(soft, hard, 0.06), "rms %.0f and %.0f", soft, hard);
    }
    /* 4 the waves */
    {
        static const char *const NM[6] = {"off", "S1", "S2", "S3", "S4", "S5"};
        double f, r[6], h[6], cr[6];
        int ok = 1;
        for (k = 1; k < 6u; k++) {
            t = tk(0);
            SET(t, P_AJ_SAW, k);
            SET(t, P_AJ_CUT, 127);
            note_run(t, 57, FS);
            f = hz(FS / 2u, FS / 2u + 4096u, 220.0);
            r[k] = rms(FS / 2u, FS);
            h[k] = hf(FS / 2u, FS) / r[k];                  /* the brightness: the high end against the level */
            cr[k] = (double)peak(FS / 2u, FS) / r[k];       /* and the crest */
            ok &= close_to(f, 220.0, 0.02) && r[k] > 400;
            if (!close_to(f, 220.0, 0.02))
                check("a saw keeps the pitch", 0, "%s: %.1f Hz", NM[k], f);
        }
        check("every saw (S1..S5) keeps the pitch (220 Hz) and sounds", ok, 0);
        {
            int distinct = 1;
            uint32_t a, b2;
            for (a = 1; a < 6u; a++)
                for (b2 = a + 1u; b2 < 6u; b2++)
                    distinct &= fabs(h[a] - h[b2]) > 0.0025 || fabs(cr[a] - cr[b2]) > 0.04 * cr[a];
            check("the five saws are five different sounds (the high end / the level, all apart)", distinct, "hf/rms %.4f %.4f %.4f %.4f %.4f, crest %.2f %.2f %.2f %.2f %.2f", h[1], h[2], h[3], h[4], h[5],
                  cr[1], cr[2], cr[3], cr[4], cr[5]);
            check("the saws are as loud as the plain one (within 3 dB)", r[2] > r[1] * 0.7 && r[2] < r[1] * 1.4 && r[3] > r[1] * 0.7 && r[3] < r[1] * 1.4 &&
                  r[4] > r[1] * 0.7 && r[4] < r[1] * 1.4 && r[5] > r[1] * 0.7 && r[5] < r[1] * 1.4, "rms %.0f %.0f %.0f %.0f %.0f", r[1], r[2], r[3], r[4], r[5]);
        }
    }
    {
        double f;
        int ok = 1;
        for (k = 1; k < 4u; k++) {
            t = tk(0);
            SET(t, P_AJ_SAW, 0);
            SET(t, P_AJ_PULSE, k);
            SET(t, P_AJ_PW, 40);
            SET(t, P_AJ_PWM, 100);
            SET(t, P_AJ_CUT, 127);
            note_run(t, 57, FS);
            f = hz(FS / 2u, FS / 2u + 4096u, 220.0);
            ok &= close_to(f, 220.0, 0.03) && rms(FS / 2u, FS) > 400;
        }
        check("the pulses (P1 P2 P3) keep the pitch and sound", ok, 0);
        {
            double r1, r2, r3a, r3b, r2b;                    /* P1 a square, P2 a pulse of 25 %, P3 by PW: three sounds; P2 does not follow PW */
            t = tk(0);
            SET(t, P_AJ_SAW, 0);
            SET(t, P_AJ_PULSE, 1);
            SET(t, P_AJ_CUT, 127);
            note_run(t, 57, FS);
            r1 = rms(FS / 2u, FS);
            t = tk(0);
            SET(t, P_AJ_SAW, 0);
            SET(t, P_AJ_PULSE, 2);
            SET(t, P_AJ_PW, 10);
            SET(t, P_AJ_CUT, 127);
            note_run(t, 57, FS);
            r2 = rms(FS / 2u, FS);
            t = tk(0);
            SET(t, P_AJ_SAW, 0);
            SET(t, P_AJ_PULSE, 2);
            SET(t, P_AJ_PW, 120);
            SET(t, P_AJ_CUT, 127);
            note_run(t, 57, FS);
            r2b = rms(FS / 2u, FS);
            t = tk(0);
            SET(t, P_AJ_SAW, 0);
            SET(t, P_AJ_PULSE, 3);
            SET(t, P_AJ_PW, 10);
            SET(t, P_AJ_CUT, 127);
            note_run(t, 57, FS);
            r3a = rms(FS / 2u, FS);
            t = tk(0);
            SET(t, P_AJ_SAW, 0);
            SET(t, P_AJ_PULSE, 3);
            SET(t, P_AJ_PW, 120);
            SET(t, P_AJ_CUT, 127);
            note_run(t, 57, FS);
            r3b = rms(FS / 2u, FS);
            check("P1 (square), P2 (25 %) are two sounds: the square is the louder (2 sqrt(d (1 - d)))", r1 > r2 * 1.1 && r2 > 300.0, "rms %.0f and %.0f", r1, r2);
            check("P2 is fixed: PW does not move it", close_to(r2b, r2, 0.03), "rms %.0f and %.0f", r2, r2b);
            check("P3 follows PW: a wide pulse is thin (PW 10 is near the square, PW 120 near nothing)", r3a > r3b * 1.8 && r3a > r2, "rms %.0f and %.0f", r3a, r3b);
        }
        t = tk(0);
        SET(t, P_AJ_SAW, 0);
        SET(t, P_AJ_PULSE, 3);
        SET(t, P_AJ_PWM, 127);
        SET(t, P_AJ_PW, 127);
        SET(t, P_AJ_RATE, 60);
        SET(t, P_AJ_CUT, 127);
        note_run(t, 57, FS * 2u);
        {
            /* the width moves the loudness of a pulse of no mean (2 sqrt(d (1 - d))): window by window it swings with the LFO */
            double a = rms(FS / 4u, FS / 4u + FS / 16u), b = rms(FS / 2u, FS / 2u + FS / 16u), c = rms(FS, FS + FS / 16u);
            double d2 = rms(FS + FS / 4u, FS + FS / 4u + FS / 16u);
            double mx = fmax(fmax(a, b), fmax(c, d2)), mn = fmin(fmin(a, b), fmin(c, d2));
            check("P3: the LFO sweeps the width (the sound swings with it)", mx > mn * 1.5, "rms %.0f %.0f %.0f %.0f", a, b, c, d2);
        }
    }
    {
        double f0, f1, f2, d, r;
        int ok = 1;
        for (k = 0; k < 6u; k++) {                     /* the sub alone: 1 or 2 octaves below the note */
            const double exp = (k < 4u ? 110.0 : 55.0);
            t = tk(0);
            SET(t, P_AJ_SAW, 0);
            SET(t, P_AJ_SUBW, k);
            SET(t, P_AJ_SUBL, 127);
            SET(t, P_AJ_CUT, 127);
            note_run(t, 57, FS);
            f0 = hz(FS / 2u, FS / 2u + 8192u, exp);
            ok &= close_to(f0, exp, 0.03) && rms(FS / 2u, FS) > 300;
            if (k == 1u || k == 2u || k == 3u) {
                d = dc(FS / 2u, FS);
                r = rms(FS / 2u, FS);
                check("SUB WV: no DC offset from the pulse or the gated waves", fabs(d) < r * 0.1, "type %u: dc %.0f of rms %.0f", (unsigned)k, d, r);
            }
        }
        check("SUB WV: 1 octave below (4 waves) or 2 below (2 waves): 110 and 55 Hz for a 220 Hz note", ok, "last %.1f Hz", f0);
        t = tk(0);
        SET(t, P_AJ_SAW, 1);
        SET(t, P_AJ_RANGE, 2);
        note_run(t, 57, FS);
        f1 = hz(FS / 2u, FS / 2u + 4096u, 220.0);
        t = tk(0);
        SET(t, P_AJ_RANGE, 3);
        note_run(t, 57, FS);
        f2 = hz(FS / 2u, FS / 2u + 4096u, 440.0);
        t = tk(0);
        SET(t, P_AJ_RANGE, 0);
        note_run(t, 57, FS);
        f0 = hz(FS / 2u, FS / 2u + 8192u, 55.0);
        check("RANGE: 32' 8' 4' are 55, 220, 440 Hz for the note A3", close_to(f1, 220.0, 0.02) && close_to(f2, 440.0, 0.02) && close_to(f0, 55.0, 0.04),
              "%.1f %.1f %.1f Hz", f0, f1, f2);
    }
    /* 5 */
    {
        double r0, r1, h0, h1;
        t = tk(0);
        note_run(t, 36, FS);
        r0 = rms(FS / 2u, FS);
        t = tk(0);
        SET(t, P_AJ_HPF, 3);                          /* 220 Hz */
        note_run(t, 36, FS);
        r1 = rms(FS / 2u, FS);
        check("HPF 220 takes the low end of a low note", r1 < r0 * 0.6, "rms %.0f -> %.0f", r0, r1);
        t = tk(0);
        SET(t, P_AJ_HPF, 0);                          /* BOOST: +6 dB around 106 Hz: a note of 110 Hz is louder */
        note_run(t, 45, FS);
        r0 = rms(FS / 2u, FS);
        t = tk(0);
        note_run(t, 45, FS);
        r1 = rms(FS / 2u, FS);
        check("HPF BOOST lifts a note near 106 Hz (FLAT is INIT's)", r0 > r1 * 1.4 && r0 < r1 * 2.3, "rms %.0f against %.0f", r0, r1);
        t = tk(0);
        SET(t, P_AJ_VCA, 1);
        SET(t, P_AJ_LEVEL, 127);
        note_run(t, 57, FS);
        r0 = rms(FS / 2u, FS);
        t = tk(0);
        SET(t, P_AJ_VCA, 1);
        SET(t, P_AJ_LEVEL, 64);
        note_run(t, 57, FS);
        r1 = rms(FS / 2u, FS);
        check("VCA GATE: VCA LVL is the level", close_to(r1, r0 * 64.0 / 127.0, 0.1), "rms %.0f against %.0f x 0.50", r1, r0);
        t = tk(0);
        note_run(t, 57, FS);
        h0 = hf(FS / 2u, FS);
        t = tk(0);
        SET(t, P_E0, 30);                             /* EDIT CUTOFF: an offset on top of the sound's */
        note_run(t, 57, FS);
        h1 = hf(FS / 2u, FS);
        check("EDIT CUTOFF opens the filter", h1 > h0 * 1.2, "hf %.0f -> %.0f", h0, h1);
        t = tk(0);
        SET(t, P_E3, 12);                             /* EDIT TUNE: an octave up */
        note_run(t, 57, FS);
        h1 = hz(FS / 2u, FS / 2u + 4096u, 440.0);
        check("EDIT TUNE +12: an octave up", close_to(h1, 440.0, 0.02), "%.1f Hz", h1);
        t = tk(0);
        SET(t, P_E6, 63);                             /* EDIT ATTACK slows both envelopes' T1 */
        note_run(t, 57, FS);
        r1 = rms(FS / 64u, FS / 32u);
        r0 = rms(FS / 2u, FS);
        check("EDIT ATTACK: a slower attack", r1 < r0 * 0.5, "rms %.0f -> %.0f", r1, r0);
    }
    {
        int32_t pk;
        t = tk(0);
        SET(t, P_AJ_RES, 127);
        SET(t, P_AJ_CUT, 127);
        chord(t, 4);
        run(0, FS * 2u);
        pk = peak(0, FS * 2u);
        check("bounded at full resonance, four notes", pk < 32000, "peak %d", (int)pk);
    }
    /* 6 the record, the frames */
    {
        up_rec_t r;
        int16_t def[P_COUNT], v[P_COUNT];
        uint32_t kk, same = 1;
        double ra, rb;
        t = tk(0);
        SET(t, P_AJ_SAW, 3);
        SET(t, P_AJ_PULSE, 2);
        SET(t, P_AJ_SUBW, 4);
        SET(t, P_AJ_SUBL, 33);
        SET(t, P_AJ_AT + AJ_T1, 41);
        SET(t, P_AJ_AT + AJ_L1 + 2, 99);
        SET(t, P_AJ_FT + AJ_KF, 77);
        SET(t, P_AJ_ADYN, 5);
        SET(t, P_E0, -20);
        memset(&r, 0, sizeof r);
        r.used = UP_USED;
        r.engine = ENGI_AJ6;
        memcpy(r.name, "MY AJ", 6);
        up_set_sound(&r, t->p);
        for (kk = 0; kk < P_COUNT; kk++)
            def[kk] = TP[kk].def;
        up_params(&r, v, def);
        for (kk = 0; kk < P_COUNT; kk++)
            same &= v[kk] == t->p[kk];
        check("a user preset holds the 39 values and EDIT (the record, by stored id)", same && r.np == SID_COUNT && SID_COUNT <= UP_SIDS, "np %u of %u",
              (unsigned)r.np, (unsigned)UP_SIDS);
        trk_note_on(t, 48, 100);
        run(0, FS);
        ra = rms(FS / 2u, FS);
        t = tk(0);
        memcpy(t->p, v, sizeof v);
        trk_note_on(t, 48, 100);
        run(0, FS);
        rb = rms(FS / 2u, FS);
        check("loaded from the record the sound is the same (the level; the phase of a start differs)", ra > 100.0 && close_to(rb, ra, 0.03), "rms %.0f against %.0f", ra, rb);
    }
    {
        /* the emulator's export (web_syx in felucca_web.c) as a frame: F0 7D 41 4A 36 <chorus> <39> F7, and the generator reads it back */
        uint8_t fr[47];
        uint32_t kk;
        int ok = 1;
        FILE *f;
        t = tk(2);                                    /* a place: PAIR 01 (the fixture's) */
        for (kk = 0; kk < AJ_RAW; kk++)
            ok &= t->p[P_X0 + kk] == AJ_BANK[1][kk];
        check("a place seeds the slots from its sound", ok, 0);
        fr[0] = 0xF0; fr[1] = 0x7D; fr[2] = 0x41; fr[3] = 0x4A; fr[4] = 0x36; fr[5] = 0;
        for (kk = 0; kk < AJ_RAW; kk++)
            fr[6 + kk] = (uint8_t)t->p[P_X0 + kk];
        fr[6 + AJ_RAW] = 0xF7;
        f = fopen("build/aj6_frame.syx", "wb");
        if (f) {
            fwrite(fr, 1, 7u + AJ_RAW, f);
            fclose(f);
        }
        check("the frame is 46 bytes", 7u + AJ_RAW == 46u && f != 0, 0);
    }
    printf("aj6: %d FAILED\n", fails);
    return fails != 0;
}
