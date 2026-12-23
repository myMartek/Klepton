// What a throw was meant to be: the hand's motion at the moment of letting go.
//
// A grip button opens later than the hand means it to: on the traces of
// 2026-12-23 (Half-Life: Alyx, PS VR2 Sense) three of seven throws reached
// 1.9–2.3 m/s and were down to 0.7 when the button opened, and the arm had
// turned on by 10–17 degrees below the arc it was thrown at. A guest that reads
// the velocity then throws short and flat ("I aim higher than it flies").
//
// So for a moment after the release the motion published is that of the fastest
// sample shortly before it. While something is held, and once the moment is
// over, everything passes through unchanged; a slow release (laying something
// down) always does. Header-only, and no more than arithmetic: tests/t_throw.c.
#pragma once
#include <math.h>
#include <string.h>

#define KL_THROW_LOOKBACK 0.10   // s before the release that count
#define KL_THROW_HOLD     0.08   // s after it the choice is published
#define KL_THROW_MIN      1.0f   // m/s: anything slower is not a throw
#define KL_THROW_STOPPED  0.25f  // released at less than this share of the peak:
                                 // the hand had stopped first, so it was put down
#define KL_THROW_N        32

typedef struct {
    struct { double t; float v[3], w[3]; } h[KL_THROW_N];
    int    n, at;                // samples kept, the next one's place
    int    held;
    double until;                // the end of the hold, 0: none
    float  v[3], w[3];           // what is published until then
} kl_throw_state;

static inline float kl_throw_speed(const float *v) {
    return sqrtf(v[0]*v[0] + v[1]*v[1] + v[2]*v[2]);
}

// One sample of a hand: `held` is its grab button, v and w (3 floats each) its
// measured motion, replaced where a throw says otherwise. 1 on the sample that
// starts a throw, 2 while one is published, else 0.
static inline int kl_throw_step(kl_throw_state *s, double now, int held, float *v, float *w) {
    int out = 0;
    if (held) s->until = 0;
    if (s->held && !held) {
        float here = kl_throw_speed(v), best = here;
        memcpy(s->v, v, sizeof s->v); memcpy(s->w, w, sizeof s->w);
        for (int i = 0; i < s->n; i++) {
            double age = now - s->h[i].t;
            float sp = kl_throw_speed(s->h[i].v);
            if (age < 0 || age > KL_THROW_LOOKBACK || sp <= best) continue;
            best = sp;
            memcpy(s->v, s->h[i].v, sizeof s->v); memcpy(s->w, s->h[i].w, sizeof s->w);
        }
        if (best >= KL_THROW_MIN && here >= KL_THROW_STOPPED * best) {
            s->until = now + KL_THROW_HOLD;
            out = 1;
        }
    }
    s->held = held;
    if (held) {
        s->h[s->at].t = now;
        memcpy(s->h[s->at].v, v, sizeof s->v); memcpy(s->h[s->at].w, w, sizeof s->w);
        s->at = (s->at + 1) % KL_THROW_N;
        if (s->n < KL_THROW_N) s->n++;
    } else {
        s->n = s->at = 0;
    }
    if (s->until > 0 && now < s->until) {
        // The arm may still be getting faster: keep the direction, take the speed.
        float have = kl_throw_speed(s->v), sp = kl_throw_speed(v);
        if (sp > have && have > 0) for (int i = 0; i < 3; i++) s->v[i] *= sp / have;
        memcpy(v, s->v, sizeof s->v); memcpy(w, s->w, sizeof s->w);
        if (!out) out = 2;
    } else {
        s->until = 0;
    }
    return out;
}
