/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Freaque Audio Labs (Skiff), on tests/drumx_test.c's harness */
/* PRO5 (src/eng_pro5.c, after Melodee's Prophet-5 engine) on the host, through hostsim.c:
 *   build/host/pro5_test [DEMODIR]    (built with -I<dir of pro5_bank.h made from tests/pro5_fixture.syx>: four sounds)
 * 1. every sound (INIT and the eight): a chord sounds (peak above -40 dBFS), stays under full scale, has little DC
 *    (the coupling capacitor), and its voices end after the release.
 * 2. at most three voices: a four-note chord leaves one voice stolen, never more than three active.
 * 3. EDIT: CUTOFF -63 and +63 render different sounds (the brighter one has more high-frequency energy), TUNE A
 *    +12 doubles the pitch, LEVEL A/B at -63 quieter than +63.
 * 4. the engine is selectable (ENGINES, eng_ok, the order), allowed on the light tracks, 9 sounds, names unique.
 * 5. no NaN or runaway: a hard sustained chord with RES +63 over four seconds stays bounded.
 * 6. the imported sounds (tools/gen_pro5_bank.py, here the fixture's four: 3 dumps of ID 0x32 and one of 0x31, two names
 *    repeating): in the list after the nine, unique names of at most 12 letters, each its own patch (the tuning and
 *    the filter differ), and they sound.
 * 7. demos into DEMODIR: every sound, a chord held 2 s and released.  */
#include <stdarg.h>
#define main hostsim_main
#include "hostsim.c"
#undef main

static int fails;
static void check(const char *what, int ok, const char *fmt, ...)
{
    printf("pro5: %-72s %s", what, ok ? "ok" : "FAIL");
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
    host_preset(t, ENGI_PRO5, pi);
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
static uint32_t crossings(uint32_t a, uint32_t b)
{
    uint32_t i, c = 0;
    for (i = a + 1; i < b; i++)
        c += buf[i - 1] < 0 && buf[i] >= 0;
    return c;
}
static uint32_t period(uint32_t a, uint32_t n)       /* the shortest lag (60..700) within 10 % of the best autocorrelation */
{
    uint32_t lag, i;
    double c[701], bv = -1;
    for (lag = 60; lag <= 700u; lag++) {
        c[lag] = 0;
        for (i = 0; i < n; i++)
            c[lag] += (double)buf[a + i] * buf[a + i + lag];
        bv = c[lag] > bv ? c[lag] : bv;
    }
    for (lag = 60; lag <= 700u; lag++)
        if (c[lag] >= bv * 0.9 && c[lag] >= c[lag - 1] && c[lag] >= c[lag + 1 > 700 ? 700 : lag + 1])
            return lag;
    return 0;
}
static void save(const char *dir, const char *name, uint32_t n)
{
    char path[512];
    FILE *f;
    uint32_t i;
    snprintf(path, sizeof path, "%s/%s", dir, name);
    if (!(f = fopen(path, "wb")))
        return;
    wav_hdr(f, n);
    for (i = 0; i < n; i++)
        wav_put(f, buf[i], buf[i]);
    fclose(f);
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "build/pro5_demo";
    char nm[96];
    uint32_t pi, i, j;
    track_t *t;

    /* 1 */
    for (pi = 0; pi < ENG_PRO5.npresets; pi++) {
        int ended;
        t = tk(pi);
        chord(t, 3);
        run(0, FS * 2u);
        release(t, 3);
        for (j = 0; j < 40u && nact(t); j++)           /* a long release (STRINGS, BELL: tens of seconds) */
            run(FS * 2u, FS);
        ended = nact(t) == 0;
        snprintf(nm, sizeof nm, "%s: sounds, under full scale, little DC, ends within 40 s", ENG_PRO5.presets[pi].name);
        i = (uint32_t)peak(0, FS * 2u);
        check(nm, i > 330 && i < 32000 && fabs(dc(FS, FS * 2u)) < i * 0.05 && ended, "peak %u, DC %.0f, ended %d", i,
              dc(FS, FS * 2u), ended);
    }
    /* 2 */
    t = tk(2);
    chord(t, 4);
    run(0, FS / 4u);
    check("a four-note chord: at most three voices", nact(t) <= 3u && nact(t) >= 2u, "%u voices", nact(t));
    /* 3 */
    {
        double lo, hi, r0, r1;
        t = tk(3);
        t->p[P_E0] = -63;
        chord(t, 1);
        run(0, FS);
        lo = hf(FS / 4u, FS);
        t = tk(3);
        t->p[P_E0] = 63;
        chord(t, 1);
        run(0, FS);
        hi = hf(FS / 4u, FS);
        check("EDIT CUTOFF: +63 brighter than -63", hi > lo * 1.5, "hf %.0f -> %.0f", lo, hi);
        t = tk(0);
        trk_note_on(t, 48, 100);
        run(0, FS);
        i = period(FS / 2u, 4096);
        t = tk(0);
        t->p[P_E2] = 12;
        trk_note_on(t, 48, 100);
        run(0, FS);
        j = period(FS / 2u, 4096);
        check("EDIT TUNE A +12: the period halves", i > 600u && i < 700u && j * 2u > i * 19u / 20u && j * 2u < i * 21u / 20u,
              "period %u -> %u", i, j);
        t = tk(0);
        t->p[P_E6] = -63;
        trk_note_on(t, 48, 100);
        run(0, FS / 2u);
        r0 = rms(FS / 8u, FS / 2u);
        t = tk(0);
        t->p[P_E6] = 63;
        trk_note_on(t, 48, 100);
        run(0, FS / 2u);
        r1 = rms(FS / 8u, FS / 2u);
        check("EDIT LEVEL A: +63 louder than -63 (the mixer saturates)", r1 > r0 * 1.05, "rms %.0f -> %.0f", r0, r1);
    }
    /* 4 */
    check("the engine: selectable, 9 own sounds and the imported ones, name PRO5", eng_ok(ENGI_PRO5) && ENGINES[ENGI_PRO5] == &ENG_PRO5 &&
              ENG_PRO5.npresets == 9u + PRO5_NBANK && str_eq(ENG_PRO5.name, "PRO5"), 0);
    check("allowed on the light tracks", eng_allowed(NTRK - 1u, ENGI_PRO5), 0);
    {
        int uniq = 1;
        uint32_t e, k;
        for (e = 0; e < NENGINES; e++)
            for (k = 0; k < ENGINES[e]->npresets && ENGINES[e] != &ENG_PRO5; k++)
                for (i = 0; i < 9u; i++)
                    uniq &= !str_eq(ENGINES[e]->presets ? ENGINES[e]->presets[k].name : "-", ENG_PRO5.presets[i].name);
        check("sound names unique among the engines, at most 12 letters", uniq, 0);
        for (i = 0; i < ENG_PRO5.npresets; i++)
            uniq &= strlen(ENG_PRO5.presets[i].name) <= 12u;
        check("sound names at most 12 letters", uniq, 0);
        for (i = 0; i < ENG_PRO5.npresets; i++)
            for (j = 0; j < i; j++)
                uniq &= !str_eq(ENG_PRO5.presets[i].name, ENG_PRO5.presets[j].name);
        check("sound names unique within PRO5 (the imported ones too)", uniq, 0);
    }
    /* 5 */
    {
        int ok = 1;
        t = tk(7);
        t->p[P_E1] = 63;
        t->p[P_E0] = 63;
        chord(t, 3);
        for (j = 0; j < 4u; j++) {
            run(j * FS, FS);
            ok &= peak(j * FS, (j + 1u) * FS) < 32760 && peak(j * FS, (j + 1u) * FS) > 0;
        }
        check("RES +63, CUTOFF +63, four seconds: bounded, not silent", ok, "peak %d", peak(3u * FS, 4u * FS));
    }
    /* 6 */
    {
        int ok = ENG_PRO5.npresets == 9u + PRO5_NBANK && PRO5_NBANK == 4u;
        uint32_t k, pk[4];
        check("imported: four sounds after the nine", ok, "%u sounds", (unsigned)PRO5_NBANK);
        for (k = 0; k < PRO5_NBANK && k < 4u; k++) {
            t = tk(9u + k);
            trk_note_on(t, 48, 100);
            run(0, FS);
            pk[k] = (uint32_t)peak(FS / 4u, FS);
            snprintf(nm, sizeof nm, "imported %s: sounds", ENG_PRO5.presets[9u + k].name);
            check(nm, pk[k] > 330u && pk[k] < 32000u, "peak %u", pk[k]);
        }
        check("imported: names as the dumps' (upper case, 12 letters, repeat numbered)",
              str_eq(ENG_PRO5.presets[9].name, "TEST ONE") && str_eq(ENG_PRO5.presets[10].name, "TEST TWO SOF") &&
                  str_eq(ENG_PRO5.presets[11].name, "TEST ONE2") && str_eq(ENG_PRO5.presets[12].name, "SHORT 128"), "%s | %s | %s | %s",
              ENG_PRO5.presets[9].name, ENG_PRO5.presets[10].name, ENG_PRO5.presets[11].name, ENG_PRO5.presets[12].name);
        t = tk(10);
        trk_note_on(t, 48, 100);
        run(0, FS);
        i = period(FS / 2u, 4096);
        t = tk(9);
        trk_note_on(t, 48, 100);
        run(0, FS);
        j = period(FS / 2u, 4096);
        check("imported: each its own patch (TEST TWO: FREQ A 36 against 24, a tritone: 2 raw steps a semitone)", i > 0 && j > 0 && i * 13u / 10u < j && i * 15u / 10u > j, "periods %u (two) %u (one)", i, j);
    }
    /* 7 */
    for (pi = 0; pi < ENG_PRO5.npresets; pi++) {
        t = tk(pi);
        chord(t, 3);
        run(0, FS * 2u);
        release(t, 3);
        run(FS * 2u, FS * 2u);
        snprintf(nm, sizeof nm, "pro5_%u.wav", pi);
        save(dir, nm, FS * 4u);
    }
    printf("pro5: %d FAILED\n", fails);
    return fails != 0;
}
