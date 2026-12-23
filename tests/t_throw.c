// kl_throw.h: a throw keeps the motion it was made with. `make throw`, in `make check`.
#include <stdio.h>
#include "../runtime/xr/kl_throw.h"

static int fails;
static void ok(const char *what, int good) { printf("  %s %s\n", good ? "ok  " : "FAIL", what); fails += !good; }
static float elev(const float *v) { return asinf(v[1] / kl_throw_speed(v)) * 57.29578f; }
// A sample at `t` with speed `sp`, `deg` above the horizon.
static int step(kl_throw_state *s, double t, int held, float sp, float deg, float *v) {
    float r = deg / 57.29578f, w[3] = { sp, 0, 0 };
    v[0] = 0; v[1] = sp * sinf(r); v[2] = -sp * cosf(r);
    return kl_throw_step(s, t, held, v, w);
}

int main(void) {
    float v[3];
    printf("=== throws ===\n");
    {   // His second throw of 2026-12-23: 1.89 m/s at 60 degrees, down to 0.69 at 39 when the button opens.
        kl_throw_state s = {0};
        step(&s, 1.00, 1, 0.64f, 70, v); step(&s, 1.04, 1, 1.66f, 65, v);
        int passed = fabsf(kl_throw_speed(v) - 1.66f) < 1e-4f;
        step(&s, 1.06, 1, 1.89f, 60, v); step(&s, 1.10, 1, 1.30f, 48, v);
        ok("held, the motion passes through", passed);
        int r = step(&s, 1.12, 0, 0.69f, 39, v);
        ok("released late, it flies as fast and as high as it was thrown",
           r == 1 && fabsf(kl_throw_speed(v) - 1.89f) < 1e-3f && fabsf(elev(v) - 60) < 0.1f);
        r = step(&s, 1.16, 0, 0.40f, 5, v);
        ok("...and the frames after it say the same", r == 2 && fabsf(elev(v) - 60) < 0.1f);
        r = step(&s, 1.24, 0, 0.30f, 0, v);
        ok("...until the moment is over", r == 0 && fabsf(kl_throw_speed(v) - 0.30f) < 1e-4f);
    }
    {
        kl_throw_state s = {0};
        step(&s, 1.00, 1, 1.0f, 50, v); step(&s, 1.02, 0, 1.5f, 45, v);
        int r = step(&s, 1.04, 0, 2.0f, 30, v);
        ok("released early, the speed still grows but the direction stays",
           r == 2 && fabsf(kl_throw_speed(v) - 2.0f) < 1e-3f && fabsf(elev(v) - 45) < 0.1f);
        r = step(&s, 1.05, 1, 0.5f, 0, v);
        ok("grabbing again ends it", r == 0 && fabsf(kl_throw_speed(v) - 0.5f) < 1e-4f);
    }
    {
        kl_throw_state s = {0};
        step(&s, 1.00, 1, 0.6f, 0, v);
        ok("laying something down is no throw", step(&s, 1.02, 0, 0.3f, 0, v) == 0 && kl_throw_speed(v) < 0.31f);
        step(&s, 2.00, 1, 2.0f, 0, v);
        ok("nor is stopping first and then letting go", step(&s, 2.05, 0, 0.1f, 0, v) == 0);
        step(&s, 3.00, 1, 2.0f, 0, v); step(&s, 3.15, 1, 0.5f, 0, v);
        ok("nor a fast move that is over", step(&s, 3.17, 0, 0.5f, 0, v) == 0);
    }
    printf("%s\n", fails ? "FAIL" : "PASS");
    return fails != 0;
}
