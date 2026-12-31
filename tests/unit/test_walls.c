/* test_walls.c: src/features/walls.c with shapes made of boxes: where a thrown fighter hits a wall and where he gets through. OK: at the end = passed. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "walls.c"
struct box { float a[3], b[3]; };
struct shape { int n; struct box v[24]; };
static int bad, rays;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("FAILED line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static float ray(void *ctx, float x, float y, float z, float dx, float dy, float len) {
    const struct shape *s = ctx; float best = WALL_OPEN;
    rays++;
    for (int i = 0; i < s->n; i++) {
        const struct box *q = &s->v[i];
        if (z < q->a[2] || z > q->b[2]) continue;
        float t = dx ? ((dx > 0 ? q->a[0] : q->b[0]) - x) / dx : ((dy > 0 ? q->a[1] : q->b[1]) - y) / dy, o = dx ? y : x;
        if (o < q->a[dx ? 1 : 0] || o > q->b[dx ? 1 : 0] || t < 0 || t > len) continue;      /* (from inside nothing, like a mesh) */
        if (t < best) best = t;
    }
    return best;
}
static struct walls measure(struct shape *s) {
    float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
    struct walls w;
    for (int i = 0; i < s->n; i++) for (int k = 0; k < 3; k++) { lo[k] = fminf(lo[k], s->v[i].a[k]); hi[k] = fmaxf(hi[k], s->v[i].b[k]); }
    rays = 0;
    walls_measure(ray, s, lo, hi, lo[2], hi[2], &w);
    return w;
}
/* somebody flies from a to b: which line stops him (from its outer side), -1 = none */
static int flies(const struct walls *w, float ax, float ay, float bx, float by) {
    for (int i = 0; i < w->n; i++) {
        const float *q = w->seg[i];
        float ex = q[2] - q[0], ey = q[3] - q[1], nx = ey, ny = -ex;      /* the outer side: right of the way */
        float da = (ax - q[0]) * nx + (ay - q[1]) * ny, db = (bx - q[0]) * nx + (by - q[1]) * ny;
        if (da <= 0 || db > 0) continue;
        float t = da / (da - db), x = ax + (bx - ax) * t, y = ay + (by - ay) * t, s = ((x - q[0]) * ex + (y - q[1]) * ey) / (ex * ex + ey * ey);
        if (s >= 0 && s <= 1) return i;
    }
    return -1;
}
static void show(const char *n, const struct walls *w) { printf("%s: %s, %d line(s), %d rays\n", n, w->rect ? "closed" : "open", w->n, rays); if (w->rect) return; for (int i = 0; i < w->n; i++) printf("   %.2f %.2f -> %.2f %.2f\n", w->seg[i][0], w->seg[i][1], w->seg[i][2], w->seg[i][3]); }
int main(void) {
    struct shape crate = { 1, { { { -.5f, -.5f, 0 }, { .5f, .5f, 1 } } } };
    struct walls w = measure(&crate); show("crate", &w); CHECK(w.rect, "a crate is closed all round");
    /* a big door: a flat wall with posts, a bar that sticks out, set 0.3 m into the ground */
    struct shape door = { 4, { { { -2, -.1f, -.3f }, { 2, .1f, 4 } }, { { -2.2f, -.3f, -.3f }, { -1.9f, .3f, 4.2f } }, { { 1.9f, -.3f, -.3f }, { 2.2f, .3f, 4.2f } }, { { -2, -.2f, 1.1f }, { 2, .2f, 1.3f } } } };
    w = measure(&door); show("door", &w); CHECK(w.rect || (flies(&w, 0, 3, 0, -3) >= 0 && flies(&w, 0, -3, 0, 3) >= 0), "a closed door is a wall from both sides");
    /* an arch: two legs, 2 m apart, the top at 3 m */
    struct shape arch = { 3, { { { -2, -.5f, 0 }, { -1, .5f, 4 } }, { { 1, -.5f, 0 }, { 2, .5f, 4 } }, { { -2, -.5f, 3 }, { 2, .5f, 4 } } } };
    w = measure(&arch); show("arch", &w);
    CHECK(!w.rect && w.n >= 8, "an arch is no closed box");
    CHECK(flies(&w, 0, 3, 0, -3) < 0 && flies(&w, 0, -3, 0, 3) < 0 && flies(&w, .6f, 3, .6f, -3) < 0, "through the arch he flies");
    CHECK(flies(&w, 1.5f, 3, 1.5f, 0) >= 0 && flies(&w, -1.5f, -3, -1.5f, 0) >= 0, "against its legs not");
    CHECK(flies(&w, 0, 0, 1.6f, 0) >= 0 && flies(&w, 0, 0, -1.6f, 0) >= 0, "nor from inside against them");
    CHECK(flies(&w, 4, 0, 1.5f, 0) >= 0 && flies(&w, -4, 0, -1.5f, 0) >= 0, "nor from the side");
    /* an open door in a long wall */
    struct shape gate = { 3, { { { -5, -.2f, 0 }, { -.6f, .2f, 3 } }, { { .6f, -.2f, 0 }, { 5, .2f, 3 } }, { { -.6f, -.2f, 2.2f }, { .6f, .2f, 3 } } } };
    w = measure(&gate); show("wall with a doorway", &w);
    CHECK(flies(&w, 0, 3, 0, -3) < 0 && flies(&w, 3, 3, 3, -3) >= 0 && flies(&w, -3, -3, -3, 3) >= 0, "through the doorway, not through the wall");
    /* bars, 0.4 m apart: nobody gets through */
    struct shape bars = { 0 };
    for (int i = 0; i < 9; i++) bars.v[bars.n++] = (struct box){ { i * .5f - 2.05f, -.05f, 0 }, { i * .5f - 1.95f, .05f, 3 } };
    w = measure(&bars); show("bars", &w); CHECK(w.rect || (flies(&w, .2f, 3, .2f, -3) >= 0 && flies(&w, .3f, -3, .3f, 3) >= 0), "bars are a wall");
    /* stairs, 10 steps of 0.17 x 0.28: up from -y, a wall from behind and from the sides */
    struct shape stairs = { 0 };
    for (int i = 0; i < 10; i++) stairs.v[stairs.n++] = (struct box){ { -1, i * .28f, 0 }, { 1, 2.8f, (i + 1) * .17f } };
    w = measure(&stairs); show("stairs", &w);
    CHECK(flies(&w, 0, -2, 0, 2) < 0, "up the stairs there is no wall"); CHECK(flies(&w, 0, 5, 0, 1) >= 0, "their back is one"); CHECK(flies(&w, 3, 2.6f, 0, 2.6f) >= 0, "and the high side");
    /* a low platform and a low wall */
    struct shape floor_ = { 1, { { { -3, -3, -.2f }, { 3, 3, .2f } } } }; w = measure(&floor_); CHECK(!w.rect && !w.n, "a floor is no wall");
    struct shape low = { 1, { { { -2, -.2f, 0 }, { 2, .2f, .6f } } } }; w = measure(&low); show("low wall", &w); CHECK(w.rect, "0.6 m high: closed, as before");
    /* a corner of two fences: the box's empty quarter stays free */
    struct shape corner = { 2, { { { 0, 0, 0 }, { 4, .1f, 1.5f } }, { { 0, 0, 0 }, { .1f, 4, 1.5f } } } };
    w = measure(&corner); show("corner", &w);
    CHECK(!w.rect && flies(&w, 4, 4, 2, 2) < 0 && flies(&w, 2, 2, 2, -1) >= 0 && flies(&w, 2, -2, 2, 1) >= 0 && flies(&w, 2, 2, -1, 2) >= 0, "a corner: free inside, a wall at both fences");
    /* a slanted wall of small pieces, 30 degrees */
    struct shape slant = { 0 };
    for (int i = 0; i < 20; i++) slant.v[slant.n++] = (struct box){ { i * .2f, i * .115f, 0 }, { i * .2f + .2f, i * .115f + .2f, 2 } };
    w = measure(&slant); show("slanted wall", &w); CHECK(!w.rect && w.n <= 10 && flies(&w, 2, 4, 2, -1) >= 0 && flies(&w, 2, -2, 2, 3) >= 0, "a slanted wall is one, in few pieces");
    /* only a roof on thin posts: through it from every side */
    struct shape roof = { 5, { { { -3, -3, 2.5f }, { 3, 3, 3 } }, { { -3, -3, 0 }, { -2.8f, -2.8f, 2.5f } }, { { 2.8f, -3, 0 }, { 3, -2.8f, 2.5f } }, { { -3, 2.8f, 0 }, { -2.8f, 3, 2.5f } }, { { 2.8f, 2.8f, 0 }, { 3, 3, 2.5f } } } };
    w = measure(&roof); show("roof", &w); CHECK(!w.rect && flies(&w, 0, 5, 0, -5) < 0 && flies(&w, 5, 0, -5, 0) < 0, "under a roof one can walk");
    for (int i = 0; i < w.n; i++) CHECK(hypotf(w.seg[i][2] - w.seg[i][0], w.seg[i][3] - w.seg[i][1]) < .5f, "its posts are small");
    if (!bad) printf("OK: walls are where a shape is closed\n");
    return bad != 0;
}
