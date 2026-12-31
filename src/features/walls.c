/* walls.c (included by props.c, 2026-12-25): where an object is a wall, measured from its solid shape. A wall line of the fight (props.c, prop_lines) is what a thrown fighter hits; the maps have theirs
 * from the level designers. Here rays go into the shape from its four sides at five heights: a wall is where they are stopped at the height of a body, none where a fighter fits through (0.8 m), and
 * none where each higher ray gets farther in (stairs, a ramp: he walks up). From the middle of an opening rays go to both sides as well: the inner sides of an arch.
 * No game in here: tests/unit/test_walls.c runs it with shapes of its own. All in the object's axes, metres. */
#define WALL_MAX 40                                /* lines of one object */
#define WALL_RAYS 64                               /* across a side */
#define WALL_OUT 0.3f                              /* the rays start that far before the side */
#define WALL_GAP 0.8f                              /* a fighter gets through an opening from this width on */
#define WALL_FLAT 0.25f                            /* closed all round and nowhere farther in than this: its box is exact enough */
#define WALL_OPEN 1e9f
typedef float (*wall_ray_fn)(void *ctx, float x, float y, float z, float dx, float dy, float len);      /* how far, WALL_OPEN = nothing there */
struct walls { int n, rect; float seg[WALL_MAX][4]; };      /* from x y to x y, the outer side on the right of the way (as the game's: cross(a - b, up) points into the wall); rect: closed all round, its box will do */
struct wall_scan { wall_ray_fn ray; void *ctx; float z, high; int open, slope, deep; float mid[8]; int nmid; struct walls *w; };

static const float WALL_AT[5] = { 0.3f, 0.6f, 0.9f, 1.2f, 1.6f };
/* the five rays above one another: how far away the wall is, WALL_OPEN = no wall */
static float wall_depth(struct wall_scan *c, const float *d) {
    int lo = 0, n = 0, last;
    float near_ = WALL_OPEN;
    while (lo < 5 && d[lo] >= WALL_OPEN) lo++;
    if (lo == 5) return WALL_OPEN;
    for (last = lo; last < 5 && d[last] < WALL_OPEN; last++) n++;
    last--;
    int up = lo <= 1 && n >= 2;                    /* each one farther in than the one below, 50 degrees or flatter */
    for (int k = lo; up && k < last; k++) up = d[k + 1] - d[k] > 0.05f;
    if (up && d[last] - d[lo] >= 0.8f * (WALL_AT[last] - WALL_AT[lo])) { c->slope = 1; return WALL_OPEN; }
    for (int k = 1; k < 5; k++) if (d[k] < near_) near_ = d[k];
    if (near_ >= WALL_OPEN && c->high < 0.65f) near_ = d[0];
    return near_;
}
static void wall_put(struct walls *w, float ax, float ay, float bx, float by) {
    float dx = bx - ax, dy = by - ay, l = sqrtf(dx * dx + dy * dy);
    if (w->n >= WALL_MAX || l < 0.1f) return;
    dx /= l; dy /= l;
    for (int i = 0; i < w->n; i++) {               /* there already (seen through another opening) */
        const float *q = w->seg[i];
        float ex = q[2] - q[0], ey = q[3] - q[1], m = sqrtf(ex * ex + ey * ey);
        ex /= m; ey /= m;
        if (ex * dx + ey * dy < 0.95f) continue;
        float s0 = (ax - q[0]) * ex + (ay - q[1]) * ey, s1 = (bx - q[0]) * ex + (by - q[1]) * ey, o0 = (ax - q[0]) * ey - (ay - q[1]) * ex, o1 = (bx - q[0]) * ey - (by - q[1]) * ex;
        if (s0 > -0.25f && s1 < m + 0.25f && fabsf(o0) < 0.25f && fabsf(o1) < 0.25f) return;
    }
    float *q = w->seg[w->n++];
    q[0] = ax; q[1] = ay; q[2] = bx; q[3] = by;
    for (int k = 0; k < 4; k++) q[k] = floorf(q[k] * 16 + 0.5f) / 16;      /* the same on every PC of a LAN, wherever the object stands */
}
/* the run of depths a..b as few straight pieces (0.15 m) */
static void wall_run(struct wall_scan *c, const float *o, const float *al, const float *d, float ds, const float *dep, int a, int b, float s0, float s1) {
    int far_ = -1;
    float most = 0.15f, d0 = dep[a], d1 = dep[b];
    for (int k = a + 1; k < b; k++) { float e = fabsf(dep[k] - (d0 + (d1 - d0) * (k - a) / (b - a))); if (e > most) { most = e; far_ = k; } }
    if (far_ > 0) {
        float m = (far_ + 0.5f) * ds;
        wall_run(c, o, al, d, ds, dep, a, far_, s0, m);
        wall_run(c, o, al, d, ds, dep, far_, b, m, s1);
        return;
    }
    if (fabsf(d1 - d0) > 1.2f * (s1 - s0)) return;     /* steep: the rays of another side see it */
    wall_put(c->w, o[0] + al[0] * s0 + d[0] * d0, o[1] + al[1] * s0 + d[1] * d0, o[0] + al[0] * s1 + d[0] * d1, o[1] + al[1] * s1 + d[1] * d1);
}
/* rays from o + along * (0 .. wide) in the direction d (along is d turned to the right), len far */
static void wall_side(struct wall_scan *c, const float *o, const float *d, float wide, float len, int inner) {
    const float al[2] = { d[1], -d[0] };
    int n = (int)ceilf(wide / 0.2f);
    if (n > WALL_RAYS) n = WALL_RAYS;
    if (n < 2) n = 2;
    const float ds = wide / n;
    float dep[WALL_RAYS], front = WALL_OPEN;
    c->nmid = 0;
    for (int k = 0; k < n; k++) {
        float s = (k + 0.5f) * ds, at[5];
        for (int h = 0; h < 5; h++) at[h] = WALL_AT[h] < c->high ? c->ray(c->ctx, o[0] + al[0] * s, o[1] + al[1] * s, c->z + WALL_AT[h], d[0], d[1], len) : WALL_OPEN;
        dep[k] = wall_depth(c, at);
        if (dep[k] < front) front = dep[k];
    }
    if (!inner) for (int k = 0; k < n; k++) if (dep[k] < WALL_OPEN && dep[k] > WALL_OUT + WALL_FLAT) c->deep = 1;
    /* too narrow to go through: closed (bars, planks, a hole for the arrows) */
    int most = (int)(WALL_GAP / ds) + 1;
    for (int a = 0; a < n; a++) {
        if (dep[a] >= WALL_OPEN) continue;
        for (int b = a + 2; b < n && (b - a - 1) * ds < WALL_GAP && b <= a + most; b++) {
            if (dep[b] >= WALL_OPEN || fabsf(dep[b] - dep[a]) > 0.5f) continue;
            int hole = 1;
            for (int k = a + 1; k < b && hole; k++) hole = dep[k] > fmaxf(dep[a], dep[b]) + 0.3f;
            if (hole) { for (int k = a + 1; k < b; k++) dep[k] = dep[a] + (dep[b] - dep[a]) * (k - a) / (b - a); break; }
        }
    }
    for (int k = 0; k < n && !inner;) {            /* where he can go in */
        int e = k;
        while (e < n && dep[e] > front + 0.8f) e++;
        if ((e - k) * ds >= WALL_GAP || (e - k == n)) { c->open = 1; if (c->nmid < 8) c->mid[c->nmid++] = (k + e) * 0.5f * ds; }
        k = e > k ? e : k + 1;
    }
    const float step = fmaxf(0.4f, 1.5f * ds);
    for (int a = 0; a < n;) {
        if (dep[a] >= WALL_OPEN) { a++; continue; }
        int b = a;
        while (b + 1 < n && dep[b + 1] < WALL_OPEN && fabsf(dep[b + 1] - dep[b]) <= step) b++;
        wall_run(c, o, al, d, ds, dep, a, b, a * ds, (b + 1) * ds);
        a = b + 1;
    }
}
/* short pieces that lie along a longer line and look the same way (a slanted wall, seen from the side) go */
static void wall_tidy(struct walls *w) {
    for (int i = 0; i < w->n; i++) {
        const float *p = w->seg[i];
        float dx = p[2] - p[0], dy = p[3] - p[1], l = sqrtf(dx * dx + dy * dy);
        int gone = l < 0.05f;
        for (int j = 0; j < w->n && !gone; j++) {
            const float *q = w->seg[j];
            float ex = q[2] - q[0], ey = q[3] - q[1], m = sqrtf(ex * ex + ey * ey);
            if (j == i || m <= l * 1.5f || (ex * dx + ey * dy) / (m * l) < 0.35f) continue;
            gone = 1;
            for (int e = 0; e < 4 && gone; e += 2) {
                float s = ((p[e] - q[0]) * ex + (p[e + 1] - q[1]) * ey) / m, o = ((p[e] - q[0]) * ey - (p[e + 1] - q[1]) * ex) / m;
                gone = s > -0.3f && s < m + 0.3f && fabsf(o) < 0.3f;
            }
        }
        if (gone) { memmove(w->seg[i], w->seg[i + 1], (size_t)(w->n - i - 1) * sizeof(w->seg[0])); w->n--; i--; }
    }
}
/* lo, hi: the shape's box; z0, z1: how high. The ground he stands on is at 0, or at z0 when that is higher */
static void walls_measure(wall_ray_fn ray, void *ctx, const float *lo, const float *hi, float z0, float z1, struct walls *w) {
    static const float dir[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
    struct wall_scan c = { ray, ctx, fmaxf(z0, 0), z1 - fmaxf(z0, 0), .w = w };
    memset(w, 0, sizeof(*w));
    if (c.high < 0.5f || !(hi[0] > lo[0]) || !(hi[1] > lo[1])) return;
    const float size[2] = { hi[0] - lo[0], hi[1] - lo[1] };
    float mid[4][8]; int nmid[4];
    for (int f = 0; f < 4; f++) {
        const float *d = dir[f], al[2] = { d[1], -d[0] };
        const float o[2] = { d[0] ? (d[0] < 0 ? hi[0] + WALL_OUT : lo[0] - WALL_OUT) : al[0] > 0 ? lo[0] : hi[0], d[1] ? (d[1] < 0 ? hi[1] + WALL_OUT : lo[1] - WALL_OUT) : al[1] > 0 ? lo[1] : hi[1] };
        wall_side(&c, o, d, d[0] ? size[1] : size[0], (d[0] ? size[0] : size[1]) + 2 * WALL_OUT, 0);
        memcpy(mid[f], c.mid, sizeof(c.mid)); nmid[f] = c.nmid;
    }
    if (!c.open && !c.slope && !c.deep) { w->rect = 1; w->n = 0; return; }
    for (int f = 0; f < 4; f++) for (int m = 0; m < nmid[f]; m++) {
        const float *d = dir[f], al[2] = { d[1], -d[0] }, thick = d[0] ? size[0] : size[1], wide = d[0] ? size[1] : size[0], s = mid[f][m];
        const float o[2] = { (d[0] ? (d[0] < 0 ? hi[0] : lo[0]) : al[0] > 0 ? lo[0] : hi[0]) + al[0] * s, (d[1] ? (d[1] < 0 ? hi[1] : lo[1]) : al[1] > 0 ? lo[1] : hi[1]) + al[1] * s };
        const float far_[2] = { o[0] + d[0] * thick, o[1] + d[1] * thick }, back[2] = { -al[0], -al[1] };
        wall_side(&c, far_, al, thick, wide - s, 1);       /* (al turned to the right = the way back out) */
        wall_side(&c, o, back, thick, s, 1);
    }
    wall_tidy(w);
}
