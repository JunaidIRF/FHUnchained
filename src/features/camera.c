/* camera.c (included by fhu_core.inc.c, 2026-12-23): where a place of the map is in the picture (the HUD kit's to_screen and marker).
 *
 * DAT_1442fe900 = the engine's CameraManager, +0x98 its views (8, the first is the player's): +8 handle of the active Camera (FUN_140b4b1c8; ICamera +0x20 where it is,
 * +0x30 its rotation x y z w), +0x18 what the renderer has (FUN_140b4b49c; +0x150 the projection, row by row: [0] and [5] = how many half pictures one metre at one
 * metre's distance is). The camera looks along its y, x is right, z up. The same way FUN_14110128c works out whether something is in the picture. */
#define CAM_RVA_MGR 0x042FE900
static int cam_rd(const void *p, void *out, size_t n) {       /* any thread, also while the game changes cameras: a freed one only fails */
    SIZE_T got = 0;
    return (uintptr_t)p > 0x10000 && ReadProcessMemory(GetCurrentProcess(), p, out, n, &got) && got == n;
}
static SRWLOCK g_cam_lock = SRWLOCK_INIT;
static struct { int on; float at[4], q[4], fov; } g_cam_own;      /* a mod's own camera (camera_set below) */
/* the player's camera: c = where it is (3), -, its rotation x y z w; pr = the projection */
static uint8_t *cam_player(float *c, float *pr) {
    uint8_t *mgr, **views, *view, *part[4], *cam;
    uint64_t h[2];
    if (!g_game_base || !cam_rd(g_game_base + CAM_RVA_MGR, &mgr, 8) || !cam_rd(mgr + 0x98, &views, 8) || !cam_rd(views, &view, 8) || !cam_rd(view, part, sizeof(part))) return NULL;
    if (!cam_rd(part[1], h, 16) || !(h[1] >> 60 & 1) || !(cam = (uint8_t *)(uintptr_t)h[0]) || !cam_rd(cam + 0x20, c, 32) || (pr && !cam_rd(part[3] + 0x150, pr, 24))) return NULL;
    if (g_cam_own.on) {                           /* the game writes its own place there first, in every frame: read in between, a line through the mouse began at the hero for one picture */
        AcquireSRWLockShared(&g_cam_lock); memcpy(c, g_cam_own.at, 16); memcpy(c + 4, g_cam_own.q, 16); ReleaseSRWLockShared(&g_cam_lock);
    }
    return cam;
}
/* out: -1 (left, top) to 1 (right, bottom). 1 = in the picture, 0 = not: out is the direction to it, on the picture's edge; -1 = no camera */
int fhx_to_screen(const float *at, float *out) {
    float c[8], pr[6];
    if (!cam_player(c, pr)) return -1;
    const float *q = c + 4;                       /* turned back by it: into the camera's own axes */
    float d[3] = { at[0] - c[0], at[1] - c[1], at[2] - c[2] }, x = -q[0], y = -q[1], z = -q[2], w = q[3];
    float t[3] = { 2 * (y * d[2] - z * d[1]), 2 * (z * d[0] - x * d[2]), 2 * (x * d[1] - y * d[0]) };
    float r[3] = { d[0] + w * t[0] + y * t[2] - z * t[1], d[1] + w * t[1] + z * t[0] - x * t[2], d[2] + w * t[2] + x * t[1] - y * t[0] };
    float u = r[0] * pr[0], v = -r[2] * pr[5], f = r[1];
    if (!(fabsf(u) < 1e9f && fabsf(v) < 1e9f && fabsf(f) < 1e9f)) return -1;
    if (f > 0.05f && fabsf(u) <= f && fabsf(v) <= f) { out[0] = u / f; out[1] = v / f; return 1; }
    float m = fabsf(u) > fabsf(v) ? fabsf(u) : fabsf(v);      /* outside or behind: the way to turn */
    if (m < 1e-4f) { u = 0; v = m = 1; }
    out[0] = u / m; out[1] = v / m;
    return 0;
}
/* the other way round: the line that goes from the camera through a place of the picture (sx, sy: -1 .. 1). 0 = no camera */
static void cam_turn(const float *q, const float *v, float *o) {       /* v, in the camera's axes, into the world's */
    float t[3] = { 2 * (q[1] * v[2] - q[2] * v[1]), 2 * (q[2] * v[0] - q[0] * v[2]), 2 * (q[0] * v[1] - q[1] * v[0]) };
    o[0] = v[0] + q[3] * t[0] + q[1] * t[2] - q[2] * t[1];
    o[1] = v[1] + q[3] * t[1] + q[2] * t[0] - q[0] * t[2];
    o[2] = v[2] + q[3] * t[2] + q[0] * t[1] - q[1] * t[0];
}
int fhx_screen_ray(float sx, float sy, float *from, float *dir) {
    float c[8], pr[6];
    if (!cam_player(c, pr) || !(fabsf(pr[0]) > 1e-3f) || !(fabsf(pr[5]) > 1e-3f)) return 0;
    float v[3] = { sx / pr[0], 1, -sy / pr[5] }, l = sqrtf(v[0] * v[0] + 1 + v[2] * v[2]);
    for (int i = 0; i < 3; i++) v[i] /= l;
    memcpy(from, c, 12);
    cam_turn(c + 4, v, dir);
    return 1;
}

/* A camera of a mod's own (version 10 camera_set, 12-25). FUN_1415cd498, slot 29 of HeroNodeDrivenCamera (the camera of every match), works out in each frame where it is (+0x20 place, +0x30 rotation,
 * +0x68 FOV in radians); the picture is made from those three afterwards. What a mod wants goes in there right after. The game's own is worked out anew every time, so it is back when the mod lets
 * go; off at the next match. */
typedef void (*pfn_CamFrame)(uint8_t *cam);
static pfn_CamFrame orig_CamFrame;
static void hook_CamFrame(uint8_t *cam) {
    orig_CamFrame(cam);
    float c[8];
    if (!g_cam_own.on || cam_player(c, NULL) != cam) return;
    AcquireSRWLockShared(&g_cam_lock);
    memcpy(cam + 0x20, g_cam_own.at, 16); memcpy(cam + 0x30, g_cam_own.q, 16);
    if (g_cam_own.fov > 0) *(float *)(cam + 0x68) = g_cam_own.fov;
    ReleaseSRWLockShared(&g_cam_lock);
}
static int api_camera_get(fhu_camera *o) {
    float c[8], fov = 0;
    uint8_t *cam = o ? cam_player(c, NULL) : NULL;
    if (!cam) return 0;
    const float y[3] = { 0, 1, 0 };
    float f[3];
    cam_turn(c + 4, y, f);
    cam_rd(cam + 0x68, &fov, 4);
    o->x = c[0]; o->y = c[1]; o->z = c[2];
    o->heading = atan2f(f[0], f[1]) * 57.29578f; o->pitch = asinf(fmaxf(-1, fminf(1, f[2]))) * 57.29578f; o->fov = fov * 57.29578f;
    return 1;
}
static int api_camera_set(const fhu_camera *n) {
    if (!n) { g_cam_own.on = 0; return 1; }
    static const uint8_t b[] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x60 };
    if (!mods_in_match() || !(fabsf(n->x) < 10000 && fabsf(n->y) < 10000 && fabsf(n->z) < 10000 && fabsf(n->pitch) < 90 && fabsf(n->heading) < 1e6f)) return 0;
    if (!orig_CamFrame) orig_CamFrame = (pfn_CamFrame)install_detour_to((void **)&orig_CamFrame, g_game_base + 0x015CD498, b, sizeof(b), (void *)hook_CamFrame, "CameraFrame");
    if (!orig_CamFrame) return 0;
    float h = -n->heading * 0.00872665f, p = n->pitch * 0.00872665f, sh = sinf(h), ch = cosf(h), sp = sinf(p), cp = cosf(p);
    AcquireSRWLockExclusive(&g_cam_lock);
    g_cam_own.at[0] = n->x; g_cam_own.at[1] = n->y; g_cam_own.at[2] = n->z; g_cam_own.at[3] = 0;
    g_cam_own.q[0] = ch * sp; g_cam_own.q[1] = sh * sp; g_cam_own.q[2] = sh * cp; g_cam_own.q[3] = ch * cp;      /* about z by the heading, then up by the pitch */
    g_cam_own.fov = n->fov > 5 && n->fov < 150 ? n->fov * 0.0174533f : 0;
    g_cam_own.on = 1;
    ReleaseSRWLockExclusive(&g_cam_lock);
    return 1;
}
static void camera_reset(void) { g_cam_own.on = 0; }
static void camera_command(void *console, const char *a) {      /* developer: fh_camera <x> <y> <z> <heading> <pitch> [fov] | 0 */
    fhu_camera c = { 0 };
    char m[160];
    if (a && sscanf(a, "%f %f %f %f %f %f", &c.x, &c.y, &c.z, &c.heading, &c.pitch, &c.fov) >= 5) api_camera_set(&c);
    else if (a && !strcmp(a, "0")) api_camera_set(NULL);
    if (api_camera_get(&c)) snprintf(m, sizeof(m), "fh_camera: at %.2f %.2f %.2f, heading %.1f, pitch %.1f, fov %.1f%s", c.x, c.y, c.z, c.heading, c.pitch, c.fov, g_cam_own.on ? " (0 = the game's)" : "");
    else snprintf(m, sizeof(m), "fh_camera <x> <y> <z> <heading> <pitch> [fov] | 0 (in a match)");
    console_print(console, m);
}
