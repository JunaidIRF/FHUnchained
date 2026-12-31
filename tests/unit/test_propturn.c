/* test_propturn.c: src/features/propturn.c: the picture (rows), the solid part (quaternion) and the box of a turned and tilted object belong together, also in the example mod's own way to work it out. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../../src/features/propturn.c"
static float rnd(float a, float b) { return a + (b - a) * (float)rand() / RAND_MAX; }
static float worst[6];
static void most(int i, float d) { d = fabsf(d); if (d > worst[i]) worst[i] = d; }
int main(void) {
    srand(7);
    for (int t = 0; t < 200000; t++) {
        float h = rnd(-720, 720), p = t % 3 ? rnd(-360, 360) : 0, r = t % 5 ? rnd(-360, 360) : 0, m[9], q[4];
        if (t % 7 == 0) { h = 90.0f * (float)(rand() % 5); p = 90.0f * (float)(rand() % 4); }
        turn_rows(h, p, r, m); turn_quat(h, p, r, q);
        for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) { float d = 0; for (int k = 0; k < 3; k++) d += m[a * 3 + k] * m[b * 3 + k]; most(0, d - (a == b)); }
        const float v[3] = { rnd(-5, 5), rnd(-5, 5), rnd(-5, 5) };
        float byrow[3], u[3], byq[3];
        for (int k = 0; k < 3; k++) byrow[k] = v[0] * m[k] + v[1] * m[3 + k] + v[2] * m[6 + k];
        const float c[3] = { q[1] * v[2] - q[2] * v[1], q[2] * v[0] - q[0] * v[2], q[0] * v[1] - q[1] * v[0] };
        for (int k = 0; k < 3; k++) u[k] = c[k] + q[3] * v[k];
        const float w[3] = { q[1] * u[2] - q[2] * u[1], q[2] * u[0] - q[0] * u[2], q[0] * u[1] - q[1] * u[0] };
        for (int k = 0; k < 3; k++) { byq[k] = v[k] + 2 * w[k]; most(1, byq[k] - byrow[k]); }
        if (p == 0 && r == 0) { float cs, sn; turn_of(h, &cs, &sn); most(2, m[0] - cs); most(2, m[1] + sn); most(2, m[3] - sn); most(2, m[4] - cs); most(2, m[8] - 1); }
        float in[6], out[6], got[6] = { 1e9f, 1e9f, 1e9f, -1e9f, -1e9f, -1e9f };
        for (int k = 0; k < 3; k++) { in[k] = rnd(-9, 9); in[k + 3] = in[k] + rnd(0, 9); }
        turn_box(h, p, r, in, out);
        for (int i = 0; i < 8; i++) for (int k = 0; k < 3; k++) { float x = in[i & 1 ? 3 : 0] * m[k] + in[i & 2 ? 4 : 1] * m[3 + k] + in[i & 4 ? 5 : 2] * m[6 + k]; if (x < got[k]) got[k] = x; if (x > got[k + 3]) got[k + 3] = x; }
        for (int k = 0; k < 6; k++) most(3, out[k] - got[k]);
        /* turned back by its heading only: the same as a tilt alone, turned afterwards (the wall lines go by that) */
        float flat[9], one[9]; turn_rows(0, p, r, flat); turn_rows(h, 0, 0, one);
        for (int a = 0; a < 3; a++) for (int k = 0; k < 3; k++) most(4, m[a * 3 + k] - (flat[a * 3] * one[k] + flat[a * 3 + 1] * one[3 + k] + flat[a * 3 + 2] * one[6 + k]));
        const float R = 0.0174532925f, C = cosf(h * R), S = sinf(h * R), cp = cosf(p * R), sp = sinf(p * R), cr = cosf(r * R), sr = sinf(r * R);      /* as examples/mapedit has it */
        const float right[3] = { C, -S, 0 }, up[3] = { -S * sp, -C * sp, cp }, front[3] = { S * cp, C * cp, sp };
        for (int k = 0; k < 3; k++) { most(5, m[k] - (right[k] * cr - up[k] * sr)); most(5, m[3 + k] - front[k]); most(5, m[6 + k] - (up[k] * cr + right[k] * sr)); }
    }
    float a[9]; turn_rows(0, 30, 0, a); int back = a[5] > 0.49f; turn_rows(0, 0, 30, a); int right = a[2] < -0.49f;
    printf("rows %g, quaternion %g, upright %g, box %g, heading after the tilt %g, the mod's %g; pitch: front up %d, roll: right side down %d\n", worst[0], worst[1], worst[2], worst[3], worst[4], worst[5], back, right);
    int ok = worst[0] < 1e-5f && worst[1] < 1e-4f && worst[2] < 1e-6f && worst[3] < 1e-4f && worst[4] < 1e-5f && worst[5] < 1e-4f && back && right;
    puts(ok ? "OK: propturn" : "FAILED");
    return !ok;
}
