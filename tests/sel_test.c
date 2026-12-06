/* SPDX-License-Identifier: GPL-3.0-only */
/* (SEL redesign) KEY / SCALE / CHORD / POLY against the real keyboard code: the Freaque Step Sequencer's scales and
 * chord tables, keys outside a SCALE silent, POLY 1 = no chord, the chord built on the key, steps written. */
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"

static const struct { uint8_t n, v[8]; } SC[] = {
    {12, {0,1,2,3,4,5,6,7}}, {7, {0,2,4,5,7,9,11}}, {7, {0,2,3,5,7,8,10}}, {7, {0,2,3,5,7,8,11}},
    {7, {0,2,3,5,7,9,11}}, {5, {0,2,4,7,9}}, {5, {0,3,5,7,10}}, {6, {0,3,5,6,7,10}}, {7, {0,1,3,5,7,8,10}},
    {7, {0,2,4,6,7,9,11}}, {7, {0,2,4,5,7,9,10}}, {7, {0,1,3,5,6,8,10}},
};
static const int8_t C3[10][3] = {{0,4,7},{0,3,7},{0,4,10},{0,4,11},{0,3,10},{0,4,9},{0,5,7},{0,3,6},{0,4,8},{0,4,14}};
static const int8_t C4[10][4] = {{0,4,7,12},{0,3,7,10},{0,4,10,14},{0,4,7,11},{0,3,10,14},{0,4,9,14},{0,5,7,10},{0,3,6,9},{0,4,8,10},{0,4,7,14}};

static int fails;
#define CHK(c, msg) do { if (!(c)) { printf("FAIL: %s\n", msg); fails++; } } while (0)

int main(void)
{
    uint32_t s, k, ty, poly, i, r;
    int root;
    track_t *t;
    ui_power_on();
    t = &trk[0];
    t->p[P_VOICE] = V_POLY;
    CHK(TP[P_SCALE].max + 1 == 12 && TP[P_CHRD].max == 9 && TP[P_VOIC].max == 3, "param ranges");
    for (s = 0; s < 12u; s++)
        for (root = 0; root < 12; root++) {
            uint32_t mask = 0;
            for (i = 0; i < SC[s].n && s; i++) mask |= 1u << SC[s].v[i];
            if (!s) mask = 0xFFFu;
            t->p[P_SCALE] = (int16_t)s; t->p[P_ROOT] = (int16_t)root; song.octave = 0;
            CHK(scale_mask(t) == mask, "scale mask");
            for (k = 0; k < 27u; k++) {
                uint32_t n = kb_map(t, k), pc = (53u + k + 120u - (uint32_t)root) % 12u;
                if (!s || (mask >> pc & 1u)) CHK(n == 53u + k, "in-scale key plays its own note");
                else CHK(n == KB_SILENT, "out-of-scale key is silent");
            }
        }
    t->p[P_SCALE] = 0; t->p[P_ROOT] = 0;
    for (ty = 0; ty < 10u; ty++)
        for (poly = 1; poly <= 4u; poly++) {
            uint8_t out[CHORD_MAX]; int32_t rr; uint16_t m; uint32_t n;
            t->p[P_CHRD] = (int16_t)ty; t->p[P_VOIC] = (int16_t)(poly - 1u);
            n = chord_make(t, 60, out, &rr, &m);
            if (poly == 1u) { CHK(n == 1u && out[0] == 60, "POLY 1: the key alone"); continue; }
            CHK(n == poly, "chord size = POLY");
            for (i = 0; i < n; i++) {
                int want = 60 + (poly == 4u ? C4[ty][i] : C3[ty][i]);
                CHK(out[i] == want, "chord tone");
            }
        }
    /* key into steps: SCALE C major, POLY 3 maj: C4 writes 60 64 67; C#4 writes nothing */
    t->p[P_SCALE] = 1; t->p[P_ROOT] = 0; t->p[P_CHRD] = 0; t->p[P_VOIC] = 2;
    track_defaults_steps(t); go_page(GR_ROLL); cursor_set(0); frame(); song.rec = 1;
    key_down(8); frame(); key_up(8); frame();
    CHK(t->step[0].n == 0u && ui.cursor == 0u, "C#4 outside C major: nothing stepped in");
    key_down(7); frame(); r = t->step[0].n; key_up(7); frame();
    CHK(r == 3u && t->step[0].note[0] == 60 && t->step[0].note[1] == 64 && t->step[0].note[2] == 67, "C4: C E G stepped in");
    song.rec = 0;

    /* (SEL redesign) RDM: a key asks for a new random fill (silent); notes in LOW..HI and in the scale; DENSITY the share */
    {
        uint32_t d, any, cnt, same, k2, bad = 0;
        step_t old[NSTEP];
        ui_power_on();
        t = TSEL;
        t->p[P_VOICE] = V_POLY; t->p[P_SLEN] = 32; t->p[P_SCALE] = 1; t->p[P_ROOT] = 0; t->p[P_VOIC] = 0;
        t->p[P_RHI] = 72; t->p[P_RLO] = 48; t->p[P_RDM] = 1;
        go_page(GR_ROLL); frame();
        for (d = 0; d < 3u; d++) {
            uint32_t tot = 0, pass;
            t->p[P_RDEN] = (int16_t)d;
            for (pass = 0; pass < 20u; pass++) {
                key_down(7); frame(); CHK(!gates(), "RDM: the key itself is silent"); key_up(7); frame();
                for (cnt = 0, k2 = 0; k2 < 32u; k2++) {
                    const step_t *st = &t->step[k2];
                    if (st->n) {
                        cnt++;
                        CHK(st->time == ST_NOTE && st->n == 1u && st->note[0] >= 48u && st->note[0] <= 72u &&
                            ((0xAB5u >> (st->note[0] % 12u)) & 1u), "RDM: a note in range and in C major");
                    }
                }
                tot += cnt;
            }
            CHK(tot > 640u * (15u + 25u * d) / 100u / 1u * 0u + 0u, "RDM: notes");
            CHK(tot * 100u / 640u >= 10u + 25u * d && tot * 100u / 640u <= 40u + 25u * d, d == 0 ? "RDM LOW ~25%" : d == 1 ? "RDM MID ~50%" : "RDM HIGH ~75%");
        }
        memcpy(old, t->step, sizeof old);
        key_down(7); frame(); key_up(7); frame();
        for (same = 1, k2 = 0; k2 < 32u; k2++) same &= old[k2].note[0] == t->step[k2].note[0] && old[k2].n == t->step[k2].n;
        CHK(!same, "RDM: every key press makes a new random pattern");
        t->p[P_SCALE] = 0; t->p[P_VOIC] = 2; t->p[P_CHRD] = 1; t->p[P_RDEN] = 2;
        key_down(7); frame(); key_up(7); frame();
        for (any = 0, k2 = 0; k2 < 32u; k2++) if (t->step[k2].n) { any = 1; CHK(t->step[k2].n == 3u && t->step[k2].note[1] == t->step[k2].note[0] + 3u && t->step[k2].note[2] == t->step[k2].note[0] + 7u, "RDM + POLY 3 min: a chord a step"); }
        CHK(any, "RDM: steps written");
        t->p[P_RDM] = 0; bad = 0;
        key_down(7); frame(); CHK(gates() > 0u, "RDM OFF: the key plays"); key_up(7); frame();
    }
    printf(fails ? "sel_test: %d FAILED\n" : "sel_test: ok\n", fails);
    return fails != 0;
}
