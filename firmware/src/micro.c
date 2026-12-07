/* SPDX-License-Identifier: GPL-3.0-only */
/* (Micro) MICROSTEP: a step of a track played as up to 16 parts of its own, each a note (pitch, velocity, length in parts).
 * A step with no division (MIC_DIV 0) plays as ever. Set to N parts (SEQ held, KNOB 1) a step that holds a note starts as
 * one long note over all N, which the micro page (SEQ page 2) edits; the notes of a step play from its first part on,
 * one at a time (seq.c seq_micro). Only the first MIC_STEPS steps of each track have it: the data is a fixed table
 * (6 x 16 x 16 x 3 B) kept with the track, not (yet) with the pattern. Included by seq.c after follow.c */
#define MIC_STEPS 16u
#define MIC_MAX 16u
typedef struct {
    uint8_t note;                /* the pitch */
    uint8_t vel;                 /* 0: no note starts here */
    uint8_t len;                 /* its length in parts, 1.. (to the end of the step at most) */
} mic_t;
static mic_t mic_d[NTRK][MIC_STEPS][MIC_MAX];
static uint8_t mic_div[NTRK][MIC_STEPS];         /* parts of the step: 0 none (the step as ever), else 1..MIC_MAX */
static uint8_t mic_run[NTRK], mic_step[NTRK], mic_next[NTRK];   /* the step playing in parts, the next part to start */
static uint8_t mic_cur;                          /* the part the micro page has selected */
static uint32_t micro_gate;                      /* seq_step: the gate of a part (0: the step's own) */

/* a project loaded or started: no step in parts (phase 1: they are not stored with it) */
static void mic_clear_all(void)
{
    memset(mic_d, 0, sizeof mic_d);
    memset(mic_div, 0, sizeof mic_div);
    memset(mic_run, 0, sizeof mic_run);
    mic_cur = 0;
}
static uint32_t mic_on(const track_t *t, uint32_t i) { return i < MIC_STEPS && mic_div[trk_index(t)][i] != 0u; }
static uint32_t mic_divs(const track_t *t, uint32_t i) { return i < MIC_STEPS ? mic_div[trk_index(t)][i] : 0u; }

/* the part j's note of step i started here? (a note starts at its part), else -1: the one that covers j, or MIC_MAX */
static uint32_t mic_at(const track_t *t, uint32_t i, uint32_t j)
{
    const mic_t *m = mic_d[trk_index(t)][i % MIC_STEPS];
    uint32_t d = mic_divs(t, i), q;
    if (j < d && m[j].vel)
        return j;
    for (q = 0; q < j && q < d; q++)                 /* one that started before and still sounds */
        if (m[q].vel && q + m[q].len > j)
            return q;
    return MIC_MAX;
}

/* step i of t into n parts (0: none, the step as ever). From none: a note step becomes one long note over all of them;
 * from another number: its notes keep their place and length in proportion (a note landing on one's place is dropped) */
static void mic_set_div(track_t *t, uint32_t i, uint32_t n)
{
    mic_t *m, old[MIC_MAX];
    uint8_t *dv;
    uint32_t d, j, q;
    if (i >= MIC_STEPS)
        return;
    m = mic_d[trk_index(t)][i];
    dv = &mic_div[trk_index(t)][i];
    d = *dv;
    n = n > MIC_MAX ? MIC_MAX : n;
    if (n == d)
        return;
    memcpy(old, m, sizeof old);
    memset(m, 0, sizeof old);
    *dv = (uint8_t)n;
    if (!n)
        return;
    if (!d) {                                        /* the step's note, long */
        const step_t *s = &t->step[i];
        if (s->time == ST_NOTE && s->n) {
            m[0].note = s->note[0];
            m[0].vel = (uint8_t)(s->vel ? s->vel : 96u);
            m[0].len = (uint8_t)n;
        }
        mic_cur = 0;
        return;
    }
    for (j = 0; j < d; j++) {
        if (!old[j].vel)
            continue;
        q = j * n / d;
        if (m[q].vel)
            continue;
        m[q] = old[j];
        m[q].len = (uint8_t)clamp((int32_t)(old[j].len * n / d), 1, (int32_t)(n - q));
    }
    if (mic_cur >= n)
        mic_cur = (uint8_t)(n - 1u);
}

/* the micro page's edits of the selected step i, on the part under mic_cur: a note there is the one starting at it or
 * covering it, an empty part makes a new one (the step's note or C4, 1 part, 96) the first turn */
static mic_t *mic_pick(track_t *t, uint32_t i, uint32_t make)
{
    uint32_t d = mic_divs(t, i), j = mic_cur, q;
    mic_t *m = mic_d[trk_index(t)][i % MIC_STEPS];
    if (!d)
        return 0;
    if (j >= d)
        j = d - 1u;
    q = mic_at(t, i, j);
    if (q < MIC_MAX)
        return &m[q];
    if (!make)
        return 0;
    m[j].note = t->step[i].n ? t->step[i].note[0] : 60u;
    m[j].vel = 96;
    m[j].len = 1;
    return &m[j];
}
static void mic_pitch(track_t *t, uint32_t i, int32_t s)
{
    mic_t *m = mic_pick(t, i, 1);
    if (m)
        m->note = (uint8_t)clamp((int32_t)m->note + s, 0, 127);
}
static void mic_vel(track_t *t, uint32_t i, int32_t s)
{
    mic_t *m = mic_pick(t, i, 1);
    if (!m)
        return;
    s = (int32_t)m->vel + s;
    m->vel = (uint8_t)clamp(s, 0, 127);               /* 0: the note is gone */
}
static void mic_length(track_t *t, uint32_t i, int32_t s)
{
    mic_t *m = mic_pick(t, i, 1);
    uint32_t j, d = mic_divs(t, i);
    if (!m)
        return;
    j = (uint32_t)(m - mic_d[trk_index(t)][i % MIC_STEPS]);
    m->len = (uint8_t)clamp((int32_t)m->len + s, 1, (int32_t)(d - j));
}
static void mic_start(track_t *t, uint32_t i, int32_t s)   /* the note one part later (s > 0) or earlier, into a free place */
{
    mic_t *m = mic_pick(t, i, 0), *a = mic_d[trk_index(t)][i % MIC_STEPS];
    uint32_t j, d = mic_divs(t, i);
    int32_t nj;
    if (!m)
        return;
    j = (uint32_t)(m - a);
    nj = (int32_t)j + (s > 0 ? 1 : -1);
    if (nj < 0 || nj >= (int32_t)d || a[nj].vel)
        return;
    a[nj] = *m;
    a[nj].len = (uint8_t)clamp((int32_t)a[nj].len, 1, (int32_t)d - nj);
    memset(m, 0, sizeof *m);
    mic_cur = (uint8_t)nj;
}
