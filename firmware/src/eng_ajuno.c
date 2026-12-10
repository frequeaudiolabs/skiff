/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Freaque Audio Labs (Skiff: AJ6) */
/* AJ6: a polyphonic analog-style synth in the manner of the six-voice instrument of 1985 that followed the JUNO-106: one
 * oscillator a voice with a choice of saw, pulse and sub-oscillator waves, noise, the high-pass filter in four steps, the
 * resonant four-pole low-pass filter, and what sets it apart from JUN6: a multi-stage envelope for the filter and another
 * for the amplifier (T1 L1 T2 L2 T3 L3 T4: three times to three levels, then the release; the key shortens them), the
 * velocity's own depth on each. The LFO has its delay as JUN6's. The three saw / three pulse / six sub waves are AJ6's own
 * (a saw with its octave or its twelfth added, a clipped saw; a square, a pulse at the width, a pulse swept by the LFO;
 * a pulse of 50 / 25 / 12 % one or two octaves below): meant to be tuned by ear.
 * A sound is 39 values, the track's slots P_X0.. in order (a preset only fills them: aj_seed, from preset_fill; a track, a
 * project, an automation lane, a user preset and the editor hold the edited sound as any other). The imported sounds are
 * frames of the .syx files in ajuno_syx/ (tools/gen_ajuno_bank.py): 32 places, INIT until a file takes one. Its chorus is the track's
 * CHORUS send (the frame holds its class). EDIT 1 and 2 are offsets to CUTOFF, RES, ENV amount, the tuning, PW, SUB LEVEL,
 * and the first and last times (T1, T4) of both envelopes.
 * Up to six voices (AJ_POLY); the engine's own envelope is the voice's amplitude (ownenv, as JUN6). Float maths on the FPU,
 * no tables: 2^x by a small polynomial. The part's state lives in the shared engine area (engines.c eng_mem / eng_lite). */
#include "ajuno_bank.h"                        /* tools/gen_ajuno_bank.py: AJ_NBANK, AJ_BANK[][39], AJ_BANK_LIST */
#define AJ_POLY 6u
#define AJ_RAW 39u
#define AJ_OUT 24000.0f                        /* (one voice's level: a full saw through the open filter) */
_Static_assert(sizeof(AJ_BANK[0]) == AJ_RAW, "AJ6: gen_ajuno_bank.py and eng_ajuno.c agree on the sound's size");

/* ---- the sound as the track's slots (P_X0..), in the order of the raw sound (a frame, aj_seed_raw) */
#define P_AJ_SAW (P_X0 + 0)
#define P_AJ_PULSE (P_X0 + 1)
#define P_AJ_PW (P_X0 + 2)
#define P_AJ_PWM (P_X0 + 3)
#define P_AJ_SUBW (P_X0 + 4)
#define P_AJ_SUBL (P_X0 + 5)
#define P_AJ_NOISE (P_X0 + 6)
#define P_AJ_RANGE (P_X0 + 7)
#define P_AJ_HPF (P_X0 + 8)
#define P_AJ_CUT (P_X0 + 9)
#define P_AJ_RES (P_X0 + 10)
#define P_AJ_ENV (P_X0 + 11)
#define P_AJ_KEY (P_X0 + 12)
#define P_AJ_POL (P_X0 + 13)
#define P_AJ_VLFO (P_X0 + 14)
#define P_AJ_VDYN (P_X0 + 15)
#define P_AJ_RATE (P_X0 + 16)
#define P_AJ_DELAY (P_X0 + 17)
#define P_AJ_VIB (P_X0 + 18)                   /* (slot 19 is dead) */
#define P_AJ_FT (P_X0 + 20)                    /* the filter's T1 T2 T3 T4, L1 L2 L3, KF: 20..27 */
#define P_AJ_AT (P_X0 + 28)                    /* the amplifier's: 28..35 */
#define P_AJ_VCA (P_X0 + 36)
#define P_AJ_LEVEL (P_X0 + 37)
#define P_AJ_ADYN (P_X0 + 38)
#define AJ_T1 0                                /* an envelope's slots from its base */
#define AJ_T4 3
#define AJ_L1 4
#define AJ_KF 7

static const char *const N_AJSAW[] = {"OFF", "S1", "S2", "S3", "S4", "S5"};
static const char *const N_AJPUL[] = {"OFF", "P1", "P2", "P3"};
static const char *const N_AJSUB[] = {"1 50", "1 25", "1 12", "2 50", "2 25", "2 12"};   /* octaves below, the pulse's width in % */
static const char *const N_AJRANGE[] = {"32'", "16'", "8'", "4'"};
static const char *const N_AJHPF[] = {"OFF", "1", "2", "3"};
static const char *const N_AJPOL[] = {"+", "-"};
static const char *const N_AJVCA[] = {"ENV", "GATE"};
static const param_desc_t AJ_X[39] = {            /* the defaults are AJ INIT's */
    {"SAW", N_AJSAW, 0, 5, 1, F_ENUM, 0},         {"PULSE", N_AJPUL, 0, 3, 0, F_ENUM, 0},
    {"PW", 0, 0, 127, 64, F_INT, 0},              {"PWM", 0, 0, 127, 0, F_INT, 0},
    {"SUB WV", N_AJSUB, 0, 5, 0, F_ENUM, 0},      {"SUB LVL", 0, 0, 127, 0, F_INT, 0},
    {"NOISE", 0, 0, 127, 0, F_INT, 0},            {"RANGE", N_AJRANGE, 0, 3, 2, F_ENUM, 0},
    {"HPF", N_AJHPF, 0, 3, 0, F_ENUM, 0},         {"CUTOFF", 0, 0, 127, 100, F_INT, 0},
    {"RES", 0, 0, 127, 0, F_INT, 0},              {"ENV AMT", 0, 0, 127, 0, F_INT, 0},
    {"KEY FLW", 0, 0, 127, 64, F_INT, 0},         {"ENV POL", N_AJPOL, 0, 1, 0, F_ENUM, 0},
    {"VCF LFO", 0, 0, 127, 0, F_INT, 0},          {"VCF DYN", 0, 0, 127, 0, F_INT, 0},
    {"LFO RATE", 0, 0, 127, 40, F_INT, 0},        {"LFO DLY", 0, 0, 127, 0, F_INT, 0},
    {"VIBRATO", 0, 0, 127, 0, F_INT, 0},          {"-", 0, 0, 0, 0, F_INT, 0},
    {"F T1", 0, 0, 127, 0, F_INT, 0},             {"F T2", 0, 0, 127, 0, F_INT, 0},
    {"F T3", 0, 0, 127, 0, F_INT, 0},             {"F T4", 0, 0, 127, 30, F_INT, 0},
    {"F L1", 0, 0, 127, 127, F_INT, 0},           {"F L2", 0, 0, 127, 127, F_INT, 0},
    {"F L3", 0, 0, 127, 127, F_INT, 0},           {"F KF", 0, 0, 127, 0, F_INT, 0},
    {"A T1", 0, 0, 127, 0, F_INT, 0},             {"A T2", 0, 0, 127, 0, F_INT, 0},
    {"A T3", 0, 0, 127, 0, F_INT, 0},             {"A T4", 0, 0, 127, 30, F_INT, 0},
    {"A L1", 0, 0, 127, 127, F_INT, 0},           {"A L2", 0, 0, 127, 127, F_INT, 0},
    {"A L3", 0, 0, 127, 127, F_INT, 0},           {"A KF", 0, 0, 127, 0, F_INT, 0},
    {"VCA", N_AJVCA, 0, 1, 0, F_ENUM, 0},         {"VCA LVL", 0, 0, 127, 100, F_INT, 0},
    {"VCA DYN", 0, 0, 127, 64, F_INT, 0},
};
static const char *const AJ_XT[10] = {"AJ OSC", "AJ OSC 2", "AJ VCF", "AJ VCF 2", "AJ LFO", "AJ F TIME", "AJ F LEVEL", "AJ A TIME",
                                       "AJ A LEVEL", "AJ VCA"};

/* ---- the sounds: INIT, then the 32 places of ajuno_syx/ (INIT until a file takes one) */
#define AJ_NTP 1u
#define AJ_NALL (AJ_NTP + AJ_NBANK)
_Static_assert(AJ_NALL <= 250u, "AJ6: a preset is a byte (the track stores its number)");
/*                 saw pul pw pwm sw sl nse rng hpf cut res env key pol vl vd  rate dly vib -   F: T1 T2 T3 T4  L1  L2  L3 KF  A: T1 T2 T3 T4  L1  L2  L3 KF  vca lvl dyn */
static const uint8_t AJ_OWN[AJ_NTP][AJ_RAW] = {
    {1, 0, 64, 0, 0, 0, 0, 2, 0, 100, 0, 0, 64, 0, 0, 0, 40, 0, 0, 0,
     0, 0, 0, 30, 127, 127, 127, 0, 0, 0, 0, 30, 127, 127, 127, 0, 0, 100, 64},          /* INIT */
};

static const int16_t AJ_HPF_G[4] = {0, 34, 100, 320};     /* the high-pass filter's coefficient * 1000 (JUN6's) */

typedef struct {
    float z[4], hp, amp_prev, g_prev, ef, ea, ga, last;
    uint32_t phase, subph;
    int32_t noise;
    uint8_t stf, sta;                          /* an envelope's stage: 0 off, 1..3 on its way to L1 L2 L3, 4 held at L3, 5 release */
} aj_voice_t;
typedef struct {
    aj_voice_t voice[AJ_POLY];
    uint32_t lfo_ph;
    float lfo, lfo_gain, res, level, nlvl, slvl, pw, pwm_lfo, pwm_depth, vcf_env, vcf_lfo, dco_lfo, vdyn, adyn, shi, slo;
    float fR[4], fL[3], aR[4], aL[3], fkf, akf;    /* the envelopes: a step a block for the whole swing, the levels, the key's shortening */
    int32_t cut, tune16, range16, kybd, hpf_g1000;
    uint32_t sthr;                             /* the sub pulse's width (its phase below this: high) */
    uint8_t saw, pulse, gate, man, delay, sshift;
} aj_part_t;
static inline aj_part_t *aj_part_of(const track_t *t) { return (aj_part_t *)eng_part(t); }
static inline aj_voice_t *aj_voice(track_t *t, voice_t *v) { return &aj_part_of(t)->voice[(uint32_t)(v - t->v) % AJ_POLY]; }

/* 2^x (|x| < 100), a polynomial in the fraction: the error is under 1e-4 */
static inline float aj_exp2(float x)
{
    int32_t i = (int32_t)x;
    union { float f; uint32_t u; } b;
    float f;
    if ((float)i > x)
        i--;
    f = x - (float)i;
    b.f = 1.0f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * 0.00961813f)));
    b.u += (uint32_t)i << 23;
    return b.f;
}
static inline float aj_clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
static inline float aj_blep(uint32_t ph, uint32_t inc)      /* the step at the wrap of the phase, band-limited */
{
    if (!inc)
        return 0.0f;
    if (ph < inc) {
        float x = (float)ph / (float)inc;
        return x + x - x * x - 1.0f;
    }
    if (ph > 0xFFFFFFFFu - inc) {
        float x = -(float)(0xFFFFFFFFu - ph) / (float)inc;
        return x * x + x + x + 1.0f;
    }
    return 0.0f;
}
static inline float aj_ramp(uint32_t ph, uint32_t inc)      /* -1 .. 1 rising, the fall at the wrap band-limited */
{
    return (float)(ph >> 8) * (1.0f / 8388608.0f) - 1.0f - aj_blep(ph, inc);
}

/* a sound (39 values) into the track's parameters: preset_fill calls it after the defaults */
static void aj_seed_raw(int16_t *p, const uint8_t *r)
{
    uint32_t i;
    for (i = 0; i < AJ_RAW; i++)
        p[P_X0 + i] = r[i];
}
static void aj_seed(int16_t *p, uint32_t pi)
{
    aj_seed_raw(p, pi < AJ_NTP ? AJ_OWN[pi] : AJ_BANK[(pi - AJ_NTP) % (AJ_NBANK + 1u)]);
}
static inline int32_t aj_v(const track_t *t, uint32_t id, int32_t e) { return clamp((int32_t)t->p[id] + e, 0, 127); }

static void aj_note_on(track_t *t, voice_t *v)
{
    aj_part_t *P = aj_part_of(t);
    aj_voice_t *s = aj_voice(t, v);
    uint32_t k, others = 0;
    if (!s)
        return;
    for (k = 0; k < AJ_POLY; k++)
        others |= P->voice[k].sta != 0u;
    if (!others && t->p[P_AJ_DELAY])             /* the LFO's delay starts with the first key */
        P->lfo_gain = 0.0f;
    if (!s->sta) {                              /* a voice that was free (a retrigger keeps its filter, phase, envelopes) */
        memset(s, 0, sizeof *s);
        s->phase = v->ph[0];
        s->subph = v->ph[0];
        s->noise = (int32_t)(0x5A1793u + v->age * 17u + (uint32_t)(v - t->v) * 101u);
    }
    s->stf = 1;
    s->sta = 1;
}
static int aj_done(track_t *t, voice_t *v)
{
    aj_voice_t *s = aj_voice(t, v);
    return !s || (!v->gate && s->sta == 0u);
}

/* one envelope's step a block: its time (0..127: 1.5 ms .. 12 s for the whole swing) */
static inline float aj_rate(int32_t tv)
{
    return ((float)CTL / (float)FS) * 666.667f * aj_exp2(-(float)tv * (12.9658f / 127.0f));
}

/* once per block and part: the sound and EDIT to numbers, the LFO, the envelopes' steps */
static void aj_block(track_t *t)
{
    aj_part_t *P = aj_part_of(t);
    int32_t e[8], k;
    float tri, ts;
    if (!P)
        return;
    for (k = 0; k < 8; k++)
        e[k] = t->p[P_E0 + k];
    {
        int32_t cut = aj_v(t, P_AJ_CUT, e[0]), res = aj_v(t, P_AJ_RES, e[1]), env = aj_v(t, P_AJ_ENV, e[2]);
        int32_t pw = aj_v(t, P_AJ_PW, e[4]), sub = aj_v(t, P_AJ_SUBL, e[5]);
        int32_t rate = aj_v(t, P_AJ_RATE, 0), delay = aj_v(t, P_AJ_DELAY, 0);
        int32_t range = clamp(t->p[P_AJ_RANGE], 0, 3), sw = clamp(t->p[P_AJ_SUBW], 0, 5);
        uint32_t inc;
        P->saw = (uint8_t)clamp(t->p[P_AJ_SAW], 0, 5);
        P->pulse = (uint8_t)clamp(t->p[P_AJ_PULSE], 0, 3);
        P->gate = t->p[P_AJ_VCA] != 0;
        P->delay = (uint8_t)delay;
        P->cut = 288 + cut * 1712 / 127;                       /* the pitch (1/16 semitone) of the cutoff: 23 Hz .. 12 kHz */
        P->res = (float)res * (4.0f / 127.0f);
        P->vcf_env = (float)env * (1536.0f / 127.0f) * (t->p[P_AJ_POL] ? -1.0f : 1.0f);   /* up to 8 octaves */
        P->vcf_lfo = (float)aj_v(t, P_AJ_VLFO, 0) * (768.0f / 127.0f);                     /* up to 4 octaves */
        P->dco_lfo = (float)aj_v(t, P_AJ_VIB, 0) * (24.0f / 127.0f);                       /* up to 1.5 semitones */
        P->kybd = aj_v(t, P_AJ_KEY, 0);
        P->pw = (float)pw;
        P->pwm_depth = (float)aj_v(t, P_AJ_PWM, 0) * 0.5f;
        P->nlvl = (float)aj_v(t, P_AJ_NOISE, 0) * (0.5f / 127.0f);
        P->slvl = (float)sub * (0.5f / 127.0f);
        P->vdyn = (float)aj_v(t, P_AJ_VDYN, 0) * (1.0f / 127.0f);
        P->adyn = (float)aj_v(t, P_AJ_ADYN, 0) * (1.0f / 127.0f);
        P->level = P->gate ? (float)aj_v(t, P_AJ_LEVEL, 0) * (1.0f / 127.0f) : 1.0f;     /* the level slider: gate mode only */
        P->hpf_g1000 = AJ_HPF_G[clamp(t->p[P_AJ_HPF], 0, 3)];
        P->tune16 = e[3] * 16;
        P->range16 = (range - 2) * 192;                                                  /* 32' 16' 8' 4' */
        {                                                                                 /* the sub: 1 or 2 octaves below, 50 / 25 / 12 % wide */
            const uint32_t d = (uint32_t)(sw % 3);
            const float duty = d == 0u ? 0.5f : d == 1u ? 0.25f : 0.125f;
            P->sshift = (uint8_t)(sw < 3 ? 1 : 2);
            P->sthr = d == 0u ? 0x80000000u : d == 1u ? 0x40000000u : 0x20000000u;
            P->shi = 2.0f * (1.0f - duty);                                                /* no DC: the mean is 0 */
            P->slo = -2.0f * duty;
        }
        /* the LFO (a triangle), its delay (0 .. 3 s) */
        inc = (uint32_t)(0.1f * aj_exp2((float)rate * (8.2288f / 127.0f)) * (4294967296.0f / (float)FS) * (float)CTL);
        P->lfo_ph += inc;
        ts = (float)(int32_t)P->lfo_ph;
        tri = (ts < 0.0f ? -ts : ts) * (1.0f / 1073741824.0f) - 1.0f;
        if (delay)
            P->lfo_gain = P->lfo_gain < 1.0f ? P->lfo_gain + 0.0307f / (float)delay : 1.0f;
        else
            P->lfo_gain = 1.0f;
        P->pwm_lfo = tri;
        P->lfo = tri * P->lfo_gain;
        /* the envelopes: T1 and T4 take EDIT's ATTACK and RELEASE */
        for (k = 0; k < 4; k++) {
            int32_t d = k == 0 ? e[6] : k == 3 ? e[7] : 0;
            P->fR[k] = aj_rate(aj_v(t, P_AJ_FT + AJ_T1 + (uint32_t)k, d));
            P->aR[k] = aj_rate(aj_v(t, P_AJ_AT + AJ_T1 + (uint32_t)k, d));
        }
        for (k = 0; k < 3; k++) {
            P->fL[k] = (float)aj_v(t, P_AJ_FT + AJ_L1 + (uint32_t)k, 0) * (1.0f / 127.0f);
            P->aL[k] = (float)aj_v(t, P_AJ_AT + AJ_L1 + (uint32_t)k, 0) * (1.0f / 127.0f);
        }
        P->fkf = (float)aj_v(t, P_AJ_FT + AJ_KF, 0) * (1.0f / 127.0f);
        P->akf = (float)aj_v(t, P_AJ_AT + AJ_KF, 0) * (1.0f / 127.0f);
    }
}

/* one envelope a block: e its level, st its stage, R the four steps, L the three levels, km the key's shortening */
static inline void aj_env(float *e, uint8_t *st, const float *R, const float *L, float km, int gate)
{
    float x = *e, tg, d;
    if (!gate && *st && *st != 5u)
        *st = 5;
    if (*st >= 1u && *st <= 4u) {
        const uint32_t i = *st > 3u ? 2u : (uint32_t)*st - 1u;
        tg = L[i];
        d = R[i] * km;
        if (x < tg) {
            x += d;
            if (x >= tg) {
                x = tg;
                if (*st < 4u)
                    (*st)++;
            }
        } else {
            x -= d;
            if (x <= tg) {
                x = tg;
                if (*st < 4u)
                    (*st)++;
            }
        }
    } else if (*st == 5u) {
        x -= R[3] * km;
        if (x <= 0.0f) {
            x = 0.0f;
            *st = 0;
        }
    }
    *e = x;
}

static void aj_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    aj_part_t *P = aj_part_of(t);
    aj_voice_t *s = aj_voice(t, v);
    uint32_t i, inc, thr, saw, pul, hpf, sinc, sthr;
    int32_t pitch, cp, gate_mode, last = 0;
    float a1, g1, w, k, comp, fa, da, g, dg, hg, ma, dma, pw, vel, oct, vd;
    if (!P || !s)
        return;
    if (!v->active && !m->amp1) {               /* a stolen voice's last block: fade its last sample to zero */
        if (n > 1u) {
            int32_t step = (int32_t)s->last / (int32_t)(n - 1u);
            for (i = 0; i < n - 1u; i++)
                out[i] += (int32_t)s->last - step * (int32_t)i;
        }
        s->last = 0.0f;
        return;
    }
    gate_mode = P->gate;
    /* the envelopes: once per block, the key shortening their times */
    oct = aj_clampf((float)(m->pitch16 - 60 * 16) * (1.0f / 192.0f), -5.0f, 5.0f);
    aj_env(&s->ef, &s->stf, P->fR, P->fL, aj_exp2(P->fkf * oct), v->gate);
    aj_env(&s->ea, &s->sta, P->aR, P->aL, aj_exp2(P->akf * oct), v->gate);
    if (gate_mode) {                            /* the gate: a few ms to open and close */
        s->ga += ((v->gate ? 1.0f : 0.0f) - s->ga) * 0.15f;
        if (!v->gate && s->ga < 0.001f) {
            s->ga = 0.0f;
            s->sta = 0;
            s->stf = 0;
        }
    }
    /* the amplitude: the envelope or the gate, the level slider (gate mode), the velocity as deep as VCA DYN says */
    vel = (float)v->mvel * (1.0f / 127.0f);
    a1 = (gate_mode ? s->ga * P->level : s->ea) * ((1.0f - P->adyn) + P->adyn * vel);
    vd = (1.0f - P->vdyn) + P->vdyn * vel;
    /* the filter's cutoff: the slider, the envelope (and the velocity), the LFO, the key, the track's own modulation */
    cp = P->cut + (int32_t)(s->ef * P->vcf_env * vd) + (int32_t)(P->lfo * P->vcf_lfo) +
         ((m->pitch16 - 60 * 16) * P->kybd) / 127 + m->cutoff / 19;
    cp = clamp(cp, 0, 2047);
    w = (float)pitch_inc((uint32_t)cp) * 1.4629181e-9f;      /* 2 pi f / FS */
    g1 = w / (1.0f + w);
    k = P->res * (1.0f - 0.7f * g1);
    comp = 1.0f + 0.3f * k;                                   /* the resonance takes some level from the passband */
    /* the pitch: the key, the range, EDIT's tuning, the vibrato */
    pitch = m->pitch16 + P->range16 + P->tune16 + (int32_t)(P->lfo * P->dco_lfo);
    inc = cents_inc(clamp(pitch, 0, 2047), 0, m->fine);
    /* the pulse width: P1 a square, P2 by PW, P3 PW swept by the LFO (PWM deep); the track's SHAPE moves it */
    pw = P->pw + (float)(m->shape - (64 << 8)) * (1.0f / 256.0f);
    if (P->pulse == 3u)
        pw += P->pwm_depth * P->pwm_lfo;
    thr = P->pulse == 1u ? 0x80000000u : 0x80000000u + (uint32_t)(aj_clampf(pw, 0.0f, 127.0f) * 15218388.0f);
    saw = P->saw;
    pul = P->pulse;
    hpf = (uint32_t)P->hpf_g1000;
    sinc = inc >> P->sshift;
    sthr = P->sthr;
    fa = s->amp_prev;
    da = (a1 - fa) * (1.0f / (float)n);
    g = s->g_prev ? s->g_prev : g1;
    dg = (g1 - g) * (1.0f / (float)n);
    hg = (float)hpf * 0.001f;
    ma = (float)m->amp0 * (1.0f / 32768.0f);              /* the track's own amplitude over the block (its fades: voice.c) */
    dma = ((float)m->amp1 - (float)m->amp0) * (1.0f / 32768.0f) / (float)n;
    {
        uint32_t ph = s->phase, sp = s->subph;
        float z0 = s->z[0], z1 = s->z[1], z2 = s->z[2], z3 = s->z[3], hp = s->hp;
        const float nl = P->nlvl, sl = P->slvl, shi = P->shi * P->slvl, slo = P->slo * P->slvl;
        for (i = 0; i < n; i++) {
            float x = 0.0f, u, y;
            ph += inc;
            sp += sinc;
            switch (saw) {
            case 1:                                           /* S1: the saw */
                x = aj_ramp(ph, inc) * 0.5f;
                break;
            case 2:                                           /* S2: and its octave, half as loud */
                x = (aj_ramp(ph, inc) + 0.5f * aj_ramp(ph << 1, inc << 1)) * (0.5f / 1.5f);
                break;
            case 3:                                           /* S3: and its twelfth */
                x = (aj_ramp(ph, inc) + 0.5f * aj_ramp(ph * 3u, inc * 3u)) * (0.5f / 1.5f);
                break;
            case 4:                                           /* S4: the saw clipped: a flatter top and bottom */
                x = aj_clampf(aj_ramp(ph, inc) * 1.6f, -1.0f, 1.0f) * 0.5f;
                break;
            case 5:                                           /* S5: and its octave and double octave */
                x = (aj_ramp(ph, inc) + 0.5f * aj_ramp(ph << 1, inc << 1) + 0.25f * aj_ramp(ph << 2, inc << 2)) * (0.5f / 1.75f);
                break;
            default:
                break;
            }
            if (pul)
                x += ((ph < thr ? 1.0f : -1.0f) + aj_blep(ph, inc) - aj_blep(ph - thr, inc)) * 0.5f;
            if (sl > 0.0f)
                x += sp < sthr ? shi : slo;
            if (nl > 0.0f)
                x += (float)(int32_t)noise32(&s->noise) * (1.0f / 2147483648.0f) * nl;
            if (hpf) {
                hp += hg * (x - hp);
                x -= hp;
            }
            u = x - k * z3;
            u = aj_clampf(u, -1.5f, 1.5f);
            u -= 0.1481481f * u * u * u;
            z0 += g * (u - z0);
            z1 += g * (z0 - z1);
            z2 += g * (z1 - z2);
            z3 += g * (z2 - z3);
            y = aj_clampf(z3 * comp, -2.0f, 2.0f) * fa * ma;
            last = (int32_t)(y * AJ_OUT);
            out[i] += last;
            fa += da;
            ma += dma;
            g += dg;
        }
        s->phase = ph;
        s->subph = sp;
        s->z[0] = z0;
        s->z[1] = z1;
        s->z[2] = z2;
        s->z[3] = z3;
        s->hp = hp;
    }
    s->amp_prev = a1;
    s->g_prev = g1;
    s->last = (float)last;
}

/* ---- the engine */
#define AJ_CH(c) ((c) == 1 ? 45 : (c) == 2 ? 70 : 0)         /* the chorus send of chorus class 1, 2 (as JUN6's) */
#define AJP(name, tag, mono, c) {name, {0, 0, 0, 0, 0, 0, 0, 0}, {0, 0, 127, 0}, 0, mono, FX(0, AJ_CH(c), 0, 0), TAG(tag)}
#define AJB(nm, c, tg) AJP(nm, tg, 0, c),
static const preset_t AJ6_PRESETS[AJ_NALL] = {
    AJP("AJ INIT", PT_LEAD, 0, 0),
    AJ_BANK_LIST(AJB)
};
static const engine_t ENG_AJ6 = {
    .name = "AJ6",
    .page_title = {"FILTER", "OSC ENV"},
    .edit = {
        {"CUTOFF", 0, -63, 63, 0, F_INT, 0},
        {"RES", 0, -63, 63, 0, F_INT, 0},
        {"ENV", 0, -63, 63, 0, F_INT, 0},
        {"TUNE", 0, -24, 24, 0, F_SEMI, 0},
        {"PW", 0, -63, 63, 0, F_INT, 0},
        {"SUB", 0, -63, 63, 0, F_INT, 0},
        {"ATTACK", 0, -63, 63, 0, F_INT, 0},
        {"RELEASE", 0, -63, 63, 0, F_INT, 0},
    },
    .presets = AJ6_PRESETS,
    .npresets = AJ_NALL,
    .poly = AJ_POLY,
    .ownenv = 1,
    .note_on = aj_note_on,
    .render = aj_render,
    .done = aj_done,
    .block = aj_block,
    .knob = {P_E0, P_E1, P_E2, P_E6},
    .seed = aj_seed,
    .xedit = AJ_X,
    .xtitle = AJ_XT,
    .nx = 39,
};
