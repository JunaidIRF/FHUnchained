/* ---- fh_loadset (developer, 2026-12-10): load a game object (e.g. a hero's decision root set = its moves) by id ----
 * The game's async loader (DAT_143E862F0) takes requests "load object <id>, then call this delegate":
 * FUN_14079c190(loader, id, &delegate, 0, 1, 0), delegate = { fn, unused, this, invoker 0x14034D8AC } (the invoker
 * does `rcx = delegate->this; jmp delegate->fn`). Used by the game's test framework for actor root sets
 * (ActorManagerGameData FUN_141589318, callback FUN_141589728: result = { int status (3 = failed), ..., +8 handle },
 * keeps the object with an object reference FUN_14076c7dc(handle manager, id, obj)).
 * Here: the callback logs the result and takes the same kind of reference so the data stays loaded until
 * `fh_loadset release` (FUN_14076c95c drops it). Purpose: load another hero's moves + animation groups into a match
 * so `fh_move anim` can use a hero who is not playing (research/findings/animgroups.md). */
#define DL_RVA_REQUEST  0x0079C190
#define DL_RVA_LOADER   0x03E862F0
#define DL_RVA_INVOKER  0x0034D8AC
#define DL_RVA_OBJREF   0x0076C7DC      /* (mgr, id, obj) -> handle, object count +1 */
#define DL_RVA_OBJDROP  0x0076C95C      /* (mgr, handle) object count -1 */
#define DL_RVA_HMGR     0x03E85C60
typedef char (*pfn_dl_request)(void *loader, uint64_t id, void *delegate, uint64_t a4, uint32_t a5, void *a6);
typedef uint8_t *(*pfn_dl_objref)(void *mgr, uint64_t id, void *obj);
typedef void (*pfn_dl_objdrop)(void *mgr, void *h);
struct dl_delegate { void *fn; void *unused; void *self; void *invoker; };
struct dl_req { uint64_t id; volatile LONG state; uint8_t *h; uint8_t *obj; ULONGLONG at; int all, prop; uint64_t inner; struct dl_snap *snap; };   /* 0 waiting, 1 loaded, 2 failed */
#define DL_MAX 1024
static struct dl_req g_dl[DL_MAX];
static volatile LONG g_dl_n;

/* Keep an object with everything it links to. Many links between the game's objects don't keep the other object loaded (it is freed as soon as the
 * loader has handed out its result); in the game's own modes the map holds those. Seen with a boss (BotSpawnDescriptor): its BotActorConfig was
 * gone 2 ms after the callback, crash when his fighter was made. So in the callback, while all is still there: walk the objects from the first one,
 * nearest first, and take a reference on each. An object's size comes from its class (vtable slot 7 = `lea rax, [class]; ret`, size at +0x50);
 * a link is a handle { obj, counts, id } whose object has the same id at +0x18, the rest are plain pointers and arrays (pointer, count | room << 14).
 * Only what was not in memory yet when the character was asked for is held and walked (dl_snap): the rest belongs to the map or the game, which free it when they are
 * done. Holding those too kept two GrassFields of the old map alive after a match while their textures went away: crash at c4b956 on the way to the menu (2026-12-23).
 * When the match's world is gone (flow message EngineStopped), all of it is let go (dl_drop_tick): the next match loads its characters anew, and nothing kept
 * leads to things that went with the old map. */
#define DL_ALL_MAX 40000
static uint8_t g_dla_deep[DL_ALL_MAX];                     /* plain pointers followed since the last link: two at most (they also lead to managers) */
static uint8_t *g_dla_q[DL_ALL_MAX], *g_dla_set[131072];
static uintptr_t g_dla_page[65536];                       /* pages known to be readable (bit 0) or not */
/* which handles had their object at some moment. The manager keeps them in blocks of 0x4000 ({ object, counts, id }, 0x18 bytes; mgr +0xE8 { block, .. } 0x10 bytes each, +0xF0
 * how many & 0x3fff), a block never moves (FUN_14076c3e8, FUN_14076b6fc) */
#define DL_BLOCK 0x4000
struct dl_snap { uint32_t area[1024]; int n; uint8_t *block[256]; uint32_t bits[256][DL_BLOCK / 32]; };
static uint64_t dla_rd(const uint8_t *p);
static struct dl_snap *dl_snap_make(void) {                /* main thread, 2 ms */
    uint8_t *mgr = g_game_base + 0x03E85C60, *list = *(uint8_t **)(mgr + 0xE8);
    int n = (int)(*(uint32_t *)(mgr + 0xF0) & 0x3fff);
    struct dl_snap *s = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*s));
    if (!s) return NULL;
    for (int b = 0; b < n && b < 256 && rd_ok(list, (size_t)n * 16); b++) {
        uint8_t *h = *(uint8_t **)(list + b * 16);
        s->n = b + 1;                                      /* (the same numbers as the manager's) */
        if (!rd_ok(h, DL_BLOCK * 0x18)) continue;
        s->block[b] = h;
        for (int i = 0; i < DL_BLOCK; i++) {
            uint64_t o = *(uint64_t *)(h + i * 0x18);
            if (!o || !(*(uint32_t *)(h + i * 0x18 + 0xc) >> 28 & 1)) continue;
            s->bits[b][i >> 5] |= 1u << (i & 31);
            uint32_t g = (uint32_t)(o >> 32) & 0x7fff;       /* where the game has objects, in pieces of 4 GB (and the ones beside them) */
            for (uint32_t k = g ? g - 1 : 0; k <= g + 1 && k < 0x8000; k++) s->area[k >> 5] |= 1u << (k & 31);
        }
    }
    return s;
}
static int dl_snap_had(const struct dl_snap *s, const uint8_t *h) {
    for (int b = 0; s && b < s->n; b++) if (s->block[b] && h >= s->block[b] && h < s->block[b] + DL_BLOCK * 0x18) { size_t i = (size_t)(h - s->block[b]) / 0x18; return s->bits[b][i >> 5] >> (i & 31) & 1; }
    return 0;
}
/* the same for an object: its handle's number is in it (+0x10, the bits 0xe1ffffff, less 1: FUN_14076c30c) */
static int dl_snap_had_obj(const struct dl_snap *s, const uint8_t *o) {
    uint32_t i = ((uint32_t)dla_rd(o + 0x10) & 0xe1ffffff) - 1, b = i >> 14;
    return s && i != 0xffffffff && b < (uint32_t)s->n && (s->bits[b][(i & 0x3fff) >> 5] >> (i & 31) & 1);
}
#define DL_KEPT_MAX 120000
static uint8_t **g_dl_kept;                                /* the handles held for this match */
static volatile LONG g_dl_kept_n;
static const struct dl_snap *g_dla_snap;
static int g_dla_n, g_dla_held, g_dla_others;
static FILE *g_dla_out;                                  /* developer (fh_loadset dump): what is held, one line each */
static uint8_t *g_dla_from;
/* The walk takes up to 2 s and other threads free memory meanwhile, also a page that was fine a moment ago (seen: a crash in the seventh run). So
 * every read of the game's data goes through these two: a fault at their one memory access is turned into "no" by dla_veh. */
int fhu_rd8(const void *p, uint64_t *out);                /* 1 = read */
int fhu_inc4(void *p);                                    /* 1 = counted up */
extern const uint8_t fhu_rd8_at[], fhu_rd8_no[], fhu_inc4_at[], fhu_inc4_no[];
__asm__(".text\n.globl fhu_rd8\n.globl fhu_rd8_at\n.globl fhu_rd8_no\n.globl fhu_inc4\n.globl fhu_inc4_at\n.globl fhu_inc4_no\n.p2align 4\n"
    "fhu_rd8:\n fhu_rd8_at: movq (%rcx), %rax\n movq %rax, (%rdx)\n movl $1, %eax\n ret\n fhu_rd8_no: xorl %eax, %eax\n ret\n"
    "fhu_inc4:\n fhu_inc4_at: lock incl (%rcx)\n movl $1, %eax\n ret\n fhu_inc4_no: xorl %eax, %eax\n ret\n");
static LONG CALLBACK dla_veh(EXCEPTION_POINTERS *e) {
    const uint8_t *at = (const uint8_t *)e->ContextRecord->Rip;
    if (at == fhu_rd8_at) e->ContextRecord->Rip = (uint64_t)fhu_rd8_no;
    else if (at == fhu_inc4_at) e->ContextRecord->Rip = (uint64_t)fhu_inc4_no;
    else return EXCEPTION_CONTINUE_SEARCH;
    return EXCEPTION_CONTINUE_EXECUTION;
}
static void dla_guard(void) { static void *veh; if (!veh) veh = AddVectoredExceptionHandler(1, dla_veh); }
static uint64_t dla_rd(const uint8_t *p) { uint64_t v; return fhu_rd8(p, &v) ? v : 0; }
/* is it one of the manager's handles? Their blocks are never freed, so this needs no look at the memory: most links are handles, and asking Windows about each page
 * made the walk take 0.8 s, in which the whole game stood still. By 64 KB pieces, a block is 6 of them */
static struct { uintptr_t piece; uint8_t *block; } g_dla_blk[4096];
static void dla_blocks(void) {
    uint8_t *mgr = g_game_base + 0x03E85C60, *list = *(uint8_t **)(mgr + 0xE8);
    int n = (int)(*(uint32_t *)(mgr + 0xF0) & 0x3fff);
    memset(g_dla_blk, 0, sizeof(g_dla_blk));
    for (int b = 0; b < n && b < 400 && rd_ok(list, (size_t)n * 16); b++) {
        uintptr_t h = *(uintptr_t *)(list + b * 16);
        for (uintptr_t q = h >> 16; h && q <= (h + DL_BLOCK * 0x18 - 1) >> 16; q++) {
            uint32_t i = (uint32_t)(q * 2654435761u) >> 20;
            while (g_dla_blk[i].piece) i = (i + 1) & 4095;
            g_dla_blk[i].piece = q; g_dla_blk[i].block = (uint8_t *)h;
        }
    }
}
static int dla_is_handle(const uint8_t *v) {
    uintptr_t q = (uintptr_t)v >> 16;
    for (uint32_t i = (uint32_t)(q * 2654435761u) >> 20; g_dla_blk[i].piece; i = (i + 1) & 4095)
        if (g_dla_blk[i].piece == q && v >= g_dla_blk[i].block && v < g_dla_blk[i].block + DL_BLOCK * 0x18 && !((size_t)(v - g_dla_blk[i].block) % 0x18)) return 1;
    return 0;
}
static int dla_ok(const uint8_t *p, size_t n) {             /* rd_ok for 8-aligned data of up to a page, with the pages remembered */
    uintptr_t a = (uintptr_t)p, e = a + n - 1;
    if ((a & 7) || a < 0x10000 || a > 0x7fffffff0000ull) return 0;
    for (a &= ~(uintptr_t)4095; a <= e; a += 4096) {
        uintptr_t *c = &g_dla_page[(a >> 12) & 65535];
        if ((*c & ~(uintptr_t)1) != a) {
            uint64_t v; SIZE_T got;                      /* (VirtualQuery takes milliseconds on the game's big blocks) */
            *c = a | (ReadProcessMemory(GetCurrentProcess(), (void *)a, &v, 8, &got) && got == 8);
        }
        if (!(*c & 1)) return 0;
    }
    return 1;
}
static uint32_t dla_size(uint8_t *o) {                      /* the size of a game object, 0 = not one */
    if (!dla_ok(o, 0x20)) return 0;
    uint8_t *vt = (uint8_t *)dla_rd(o);
    if (vt < g_game_base + 0x1000 || vt > g_game_base + 0x05000000 || !dla_ok(vt, 0x40)) return 0;
    uint8_t *f = *(uint8_t **)(vt + 0x38);
    if (f < g_game_base + 0x1000 || f > g_game_base + 0x05000000 || !dla_ok((uint8_t *)((uintptr_t)f & ~(uintptr_t)7), 16) || f[0] != 0x48 || f[1] != 0x8d || f[2] != 0x05 || f[7] != 0xc3) return 0;
    uint8_t *c = f + 7 + *(int32_t *)(f + 3);
    uint32_t n = dla_ok(c, 0x58) ? *(uint32_t *)(c + 0x50) : 0;
    return n >= 0x20 && n < 0x10000 ? n : 0;
}
/* an object for the match (dl_load_prop): only what it is made of is needed. Following everything held other parts of the same map section, with their skeletons (after the
 * match the game crashed when they were let go: WelderGroup, 12-24), and leaving out what was there before lost a collision shape in the second match. Class header: +0x4C crc32 of
 * its name, +0x68 the parent's */
static uint8_t *g_dla_only;                               /* that object, NULL = keep everything */
static int dla_foreign(uint8_t *o) {
    static const uint32_t part[] = { 0xec658d29 /* Visual */, 0x228f402a /* RigidBody */, 0x1fe50be1 /* TextureBase */, 0x83e68fab /* MaterialBase */, 0xd70e6670 /* TextureSet */, 0x5a5d1303 /* ObjectShape */, 0x51dc6b80 /* LODSelector */, 0x24aecb7c /* Skeleton */, 0x824a23ba /* FX */, 0x67c0f01e /* FXInstance */, 0xfc9e1595 /* CompiledMesh */, 0x59ce4d13 /* CompiledHighResolutionTextureMap */, 0xbcfb3c7a /* MaterialTemplate */, 0x13237fe9 /* CompiledTextureMap */, 0x1d4b87a3 /* CompiledMip */, 0x804fe334 /* ClothSettings */, 0x245f5ca5 /* TextureGradient */, 0x0b1d34c1 /* MeshInstancingData */, 0xec6ac357 /* parent of Mesh */, 0x2aa7dccc /* parent of the material's extends */ };
    if (!g_dla_only || o == g_dla_only || !dla_size(o)) return 0;
    uint8_t *f = *(uint8_t **)(*(uint8_t **)o + 0x38), *c = f + 7 + *(int32_t *)(f + 3);
    for (int i = 0; i < 12 && c > g_game_base && c < g_game_base + 0x05000000 && dla_ok(c, 0x70); i++, c = *(uint8_t **)(c + 0x68)) {
        uint32_t crc = *(uint32_t *)(c + 0x4C);
        if (crc == 0xcb0f23f4) return (uint8_t *)dla_rd(o + 0x20) != g_dla_only;     /* Component: +0x20 its Owner */
        for (size_t k = 0; k < sizeof(part) / sizeof(part[0]); k++) if (crc == part[k]) return 0;
    }
    if (g_dla_out && g_dla_from) fprintf(g_dla_out, "SKIP %x %x\n", (unsigned)(dla_rd(o) - (uint64_t)(uintptr_t)g_game_base), (unsigned)(dla_rd(g_dla_from) - (uint64_t)(uintptr_t)g_game_base));
    return 1;
}
static void dla_add(uint8_t *o, int deep) {
    if (g_dla_n >= DL_ALL_MAX || deep > 2 || dla_foreign(o)) return;
    uint32_t i = (uint32_t)(((uintptr_t)o >> 4) * 2654435761u) & 131071;
    for (; g_dla_set[i]; i = (i + 1) & 131071) if (g_dla_set[i] == o) return;
    g_dla_set[i] = o; g_dla_deep[g_dla_n] = (uint8_t)deep; g_dla_q[g_dla_n++] = o;
}
/* can it be an address of the game's data? Most numbers that look like one are not, and dla_ok costs 2 us for each new page */
static int dla_maybe(uint64_t q) { uint32_t k = (uint32_t)(q >> 32); return !(q & 7) && q > 0x10000 && k < 0x8000 && (!g_dla_snap || (g_dla_snap->area[k >> 5] >> (k & 31) & 1)); }
static int dla_links(const uint8_t *p, uint32_t bytes) {   /* an array with links has one early on; one of numbers (positions, curves) is not worth the walk */
    for (uint32_t i = 0; i + 8 <= bytes && i < 256; i += 8) { uint64_t q; if (!dla_ok(p + i, 8) || !fhu_rd8(p + i, &q)) return 0; if (dla_maybe(q)) return 1; }
    return 0;
}
static void dla_scan(uint8_t *p, uint32_t bytes, int arrays, int deep) {
    for (uint32_t i = 0; i + 8 <= bytes; i += 8) {
        uint64_t q;
        if (!dla_ok(p + i, 8) || !fhu_rd8(p + i, &q)) return;
        uint8_t *v = (uint8_t *)q;
        if (!dla_maybe(q)) continue;
        if (dla_is_handle(v)) {
            uint8_t *o = *(uint8_t **)v; uint64_t id = *(uint64_t *)(v + 0x10);
            uint32_t hc = *(uint32_t *)(v + 0xc);
            if (!(hc >> 28 & 1) || !id) continue;                                /* its object is not loaded */
            if (dl_snap_had(g_dla_snap, v)) { g_dla_others++; if (!g_dla_only) continue; }        /* it was there before: not ours, and not walked */
            if (!dla_ok(o, 0x20) || dla_rd(o + 0x18) != id || !dla_size(o)) continue;
            if ((hc >> 26 & 1) || g_dla_n >= DL_ALL_MAX || !g_dl_kept || g_dl_kept_n >= DL_KEPT_MAX) continue;
            int before = g_dla_n;
            dla_add(o, 0);
            if (g_dla_n == before) continue;
            if (g_dla_out && !(hc & 0xc0ffffff)) fprintf(g_dla_out, "OWNED %llx %x %p %p\n", (unsigned long long)id, (unsigned)(dla_rd(o) - (uint64_t)(uintptr_t)g_game_base), (void *)v, (void *)o);
            if (!(hc & 0xc0ffffff)) continue;             /* nobody counts it: it belongs to another object, which deletes it (a graph its nodes). Counted up and down again it would
                                                           * be freed before its owner, who then calls it: crash after a match (d094f0, 12-24). It is walked all the same */
            if (!fhu_inc4(v + 0xc)) { g_dla_n--; continue; }              /* the object's count (what DL_RVA_OBJREF does) */
            g_dl_kept[g_dl_kept_n] = v; InterlockedIncrement(&g_dl_kept_n);
            g_dla_held++;
            if (g_dla_out) fprintf(g_dla_out, "%llx %x %x %p %p\n", (unsigned long long)id, (unsigned)(dla_rd(o) - (uint64_t)(uintptr_t)g_game_base), hc & 0xffffff, (void *)o, (void *)g_dla_from);
            continue;
        }
        if (!dla_ok(v, 0x18)) continue;
        if (dla_size(v)) { if (dl_snap_had_obj(g_dla_snap, v)) { g_dla_others++; if (!g_dla_only) continue; } dla_add(v, deep + 1); continue; }
        uint32_t c = arrays && i + 16 <= bytes && dla_ok(p + i, 16) ? (uint32_t)dla_rd(p + i + 8) : 0, n = c & 0x3fff, room = c >> 14 & 0x3fff;
        if (n && n <= room && dla_links(v, n * 8)) dla_scan(v, n * 8, 0, deep);
    }
}
static void dl_keep_all(uint8_t *obj, const struct dl_snap *snap, int only) {                     /* (loading thread, one at a time) */
    dla_guard();
    LARGE_INTEGER a, b, f; QueryPerformanceCounter(&a); QueryPerformanceFrequency(&f);
    if (!g_dl_kept) g_dl_kept = HeapAlloc(GetProcessHeap(), 0, DL_KEPT_MAX * sizeof(g_dl_kept[0]));
    g_dla_snap = snap;
    dla_blocks();
    memset(g_dla_set, 0, sizeof(g_dla_set)); memset(g_dla_page, 0, sizeof(g_dla_page)); g_dla_n = g_dla_held = g_dla_others = 0;
    if (g_dla_out) fprintf(g_dla_out, "LOAD %p\n", (void *)obj);
    g_dla_only = only ? obj : NULL;
    dla_add(obj, 0);
    int i = 0, last = 0, held = 0; double lastms = 0;
    for (b = a; i < g_dla_n && b.QuadPart - a.QuadPart < f.QuadPart * 2; i++) {
        g_dla_from = g_dla_q[i];
        uint32_t n = dla_size(g_dla_q[i]);                  /* 0 = freed meanwhile */
        if (n) dla_scan(g_dla_q[i] + 0x20, n - 0x20, 1, g_dla_deep[i]);
        QueryPerformanceCounter(&b);
        if (g_dla_held != held) { held = g_dla_held; last = i; lastms = (b.QuadPart - a.QuadPart) * 1000.0 / f.QuadPart; }
    }
    if (g_dla_out) fflush(g_dla_out);
    conlog("~ fh_loadset: kept with what it links to: %d of %d objects walked, %d held, %d links to what was there before (%d ms); the last one at object %d after %.1f ms", i, g_dla_n, g_dla_held, g_dla_others, (int)((b.QuadPart - a.QuadPart) * 1000 / f.QuadPart), last, lastms);
}

static void dl_callback(void *self, int *result) {
    struct dl_req *r = self;
    uint8_t *h = result ? *(uint8_t **)((uint8_t *)result + 8) : NULL;
    int status = result ? result[0] : -1;
    uint8_t *obj = (h && mv_ptr_ok(h) && rd_ok(h, 0x18)) ? *(uint8_t **)h : NULL;
    if (r->inner && status != 3) {                /* wanted: another object of the same file (dl_load_prop); the rest may go again */
        h = ((uint8_t *(*)(void *, uint64_t, uint64_t))(g_game_base + 0x0076C654))(g_game_base + DL_RVA_HMGR, r->inner, 0);
        obj = rd_ok(h, 0x18) ? *(uint8_t **)h : NULL;
    }
    if (status != 3 && obj && mv_ptr_ok(obj)) {
        uint64_t id = *(uint64_t *)(h + 0x10);
        r->h = ((pfn_dl_objref)(g_game_base + DL_RVA_OBJREF))(g_game_base + DL_RVA_HMGR, id, obj);
        r->obj = obj;
        if (r->all) dl_keep_all(obj, r->snap, r->prop);
        InterlockedExchange(&r->state, 1);
        conlog("~ fh_loadset: %llx loaded (object %p, handle %p, status %d)", (unsigned long long)r->id, (void *)obj, (void *)r->h, status);
    } else {
        InterlockedExchange(&r->state, 2);
        conlog("! fh_loadset: %llx not loaded (status %d, handle %p)", (unsigned long long)r->id, status, (void *)h);
    }
    if (r->snap) { HeapFree(GetProcessHeap(), 0, r->snap); r->snap = NULL; }
}

/* request one object (main thread); 1 = queued now, 2 = requested before and not failed, 0 = refused / no room.
 * The object stays loaded (we keep a reference) until fh_loadset release. Also used by moveanim.c: an animation copy
 * from a hero who is not in the match loads that hero's root set and animation content (heroanim_table.h). */
static int g_dl_all;                                      /* 1 while a load keeps all (dl_load_all) */
static uint64_t g_dl_inner;
static int g_dl_prop;                                     /* 1 = an object for the match (props.c) */
static int dl_load(uint64_t id) {
    for (int i = 0; i < g_dl_n; i++) if (g_dl[i].id == id && g_dl[i].inner == g_dl_inner && g_dl[i].state != 2) return 2;
    int slot = 0;
    while (slot < g_dl_n && g_dl[slot].id) slot++;             /* one that was let go, or a new one */
    if (slot >= DL_MAX) return 0;
    if (*(volatile uint8_t *)(g_game_base + DL_RVA_LOADER)) return 0;      /* (the loader object is not set up) */
    struct dl_req *r = &g_dl[slot];
    memset(r, 0, sizeof(*r));
    r->id = id; r->at = GetTickCount64(); r->all = g_dl_all; r->prop = g_dl_prop; r->inner = g_dl_inner;
    if (r->all && !(r->snap = dl_snap_make())) { r->id = 0; return 0; }
    static struct dl_delegate d;                 /* copied by the request (32 bytes) */
    d.fn = (void *)dl_callback; d.unused = NULL; d.self = r; d.invoker = g_game_base + DL_RVA_INVOKER;
    if (slot == g_dl_n) InterlockedIncrement(&g_dl_n);
    char ok = ((pfn_dl_request)(g_game_base + DL_RVA_REQUEST))(g_game_base + DL_RVA_LOADER, id, &d, 0, 1, NULL);
    conlog("~ fh_loadset: %llx requested (%s)", (unsigned long long)id, ok ? "queued" : "refused");
    if (!ok) { r->state = 2; r->id = 0; if (r->snap) HeapFree(GetProcessHeap(), 0, r->snap); r->snap = NULL; return 0; }     /* (the slot is free again) */
    return 1;
}
/* the match's world is gone: let go of the characters loaded for it (main thread). An object with no other holder is freed by the game itself */
static volatile ULONGLONG g_dl_drop_at;
static void dl_world_gone(int ms) {
    int any = g_dl_kept_n > 0;
    for (int i = 0; i < g_dl_n; i++) any |= g_dl[i].all && g_dl[i].id;
    if (any) g_dl_drop_at = GetTickCount64() + (ULONGLONG)ms;
}
static void spike_release(void);                           /* props.c */
static int dl_unref(uint8_t *h) {                          /* as the game does it: count - 1, at 0 FUN_14076c95c puts it on the list to be freed (1 = it is) */
    if ((uint32_t)InterlockedDecrement((volatile LONG *)(h + 0xc)) & 0xc0ffffff) return 0;
    int there = *(uint64_t *)h != 0;
    ((pfn_dl_objdrop)(g_game_base + DL_RVA_OBJDROP))(g_game_base + DL_RVA_HMGR, h);
    return there;
}
/* one after the other, in the order they were found (the character first), each when the one before is really gone: some objects delete the ones they link to
 * themselves (BotFightActionGraph its nodes), and with all let go at once those were deleted twice (crash at 2fb416) */
static void dl_drop_tick(void) {
    static uint8_t *wait; static ULONGLONG since; static LONG at; static int chars;
    ULONGLONG now = GetTickCount64();
    if (!g_dl_drop_at || now < g_dl_drop_at) return;
    spike_release();
    if (wait && *(volatile uint64_t *)wait && now - since < 500) return;
    wait = NULL;
    for (int i = 0; i < g_dl_n; i++) if (g_dl[i].all && g_dl[i].id && !g_dl[i].state) return;      /* one is still loading */
    for (int i = 0; i < g_dl_n; i++) if (g_dl[i].all && g_dl[i].id) {
        uint8_t *h = g_dl[i].state == 1 ? g_dl[i].h : NULL;
        g_dl[i].h = NULL; g_dl[i].obj = NULL; g_dl[i].state = 2; g_dl[i].all = 0; g_dl[i].id = 0; g_dl[i].inner = 0; chars++;
        if (h && dl_unref(h)) { wait = h; since = now; return; }
    }
    while (at < g_dl_kept_n) if (dl_unref(g_dl_kept[at++])) { wait = g_dl_kept[at - 1]; since = now; return; }
    conlog("~ fh_loadset: %d character(s) and what came with them let go (%ld objects)", chars, (long)g_dl_kept_n);
    g_dl_drop_at = 0; g_dl_kept_n = 0; at = 0; chars = 0;
}
static int dl_waiting(void) { int n = 0; for (int i = 0; i < g_dl_n; i++) n += g_dl[i].id && !g_dl[i].state; return n; }      /* how many are still on their way (moves/moves.c) */
static int dl_load_all(uint64_t id) { if (g_dl_drop_at) return 0; g_dl_all = 1; int r = dl_load(id); g_dl_all = 0; return r; }   /* and everything it links to */
/* an object that is not the head of a file: the head is loaded, the object in it is kept with all it links to. Its request is found by the head's id and its own (inner) */
static int dl_load_inner(uint64_t head, uint64_t id) { g_dl_inner = id; int r = dl_load_all(head); g_dl_inner = 0; return r; }
/* an object to put into the match (props.c; head 0 = it is a file of its own): with its own parts and their models, shapes and textures only (dla_foreign), but also those that were there before */
static int g_dl_prop_all;                                 /* developer (fh_prop all 1): with everything it links to */
static int dl_load_prop(uint64_t head, uint64_t id) { g_dl_inner = head ? id : 0; g_dl_prop = !g_dl_prop_all; int r = dl_load_all(head ? head : id); g_dl_inner = 0; g_dl_prop = 0; return r; }
static void loadset_command(void *console, const char *a) {
    char w[40] = "", m[200];
    sscanf(a, "%39s", w);
    if (!_stricmp(w, "dump")) { char path[MAX_PATH]; mod_file(path, "analysis\\held.txt"); if (!g_dla_out) g_dla_out = fopen(path, "w"); console_print(console, g_dla_out ? "fh_loadset dump: analysis\\held.txt" : "fh_loadset dump: no file"); return; }
    if (!w[0] || !_stricmp(w, "list")) {
        snprintf(m, sizeof(m), "fh_loadset: %ld request(s)", (long)g_dl_n);
        console_print(console, m);
        for (int i = 0; i < g_dl_n; i++) {
            snprintf(m, sizeof(m), "  %llx %s", (unsigned long long)g_dl[i].id, g_dl[i].state == 1 ? "loaded" : g_dl[i].state == 2 ? "failed" : "waiting");
            console_print(console, m);
        }
        console_print(console, "Usage: fh_loadset <id hex> | list | release   (developer; wrong ids can crash the game)");
        return;
    }
    if (!_stricmp(w, "release")) {
        int n = 0;
        for (int i = 0; i < g_dl_n; i++)
            if (g_dl[i].state == 1 && g_dl[i].h) {
                ((pfn_dl_objdrop)(g_game_base + DL_RVA_OBJDROP))(g_game_base + DL_RVA_HMGR, g_dl[i].h);
                g_dl[i].h = NULL; g_dl[i].state = 2; n++;
            }
        snprintf(m, sizeof(m), "fh_loadset: %d object(s) released", n);
        console_print(console, m);
        return;
    }
    char *e;
    uint64_t id = _strtoui64(w, &e, 16);
    if (!id || *e) { console_print(console, "fh_loadset: give the id in hex"); return; }
    int r = dl_load(id);
    snprintf(m, sizeof(m), "fh_loadset: %llx %s", (unsigned long long)id, r == 1 ? "requested (queued)" : r == 2 ? "already requested" : "refused (loader busy or too many requests)");
    console_print(console, m);
}
