"""test_modlist_lan.py: the modifier list on its way from the host to another PC (FHU1|MODS), with the code of src/version_proxy.c itself: empty, one, all 40, a part that gets lost, a changed list;
and FHU1|ARC (src/features/arcmods.c): the modifiers of an arcade quest above the game's 4 for one fighter."""
import os, re, subprocess, sys
here = os.path.dirname(os.path.abspath(__file__)); src = open(os.path.join(here, '..', '..', 'src', 'version_proxy.c'), encoding='utf-8').read().replace('\r\n', '\n')
def fn(head):
    i = src.index(head); return src[i:src.index('\n}\n', i) + 3]
recv = src[src.index('    if (!strncmp(t, "MODS|", 5)) {'):]; recv = recv[:recv.index('\n    }\n}\n') + 7]
c = r'''
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define FHM_ALL 0
#define FHM_WHO_MAX 7
''' + re.search(r'#define FHM_MAX \d+', src)[0] + '\n' + re.search(r'struct fhmod \{[^}]*\};', src)[0] + r'''
static struct fhmod g_mods[FHM_MAX], g_hmods[FHM_MAX]; static volatile LONG g_mods_n, g_hmods_n; static int g_mods_logs, g_link_role = 1; static ULONGLONG g_hmods_at; static uint32_t g_hmods_ip; static HANDLE g_hmods_event;
#define MODS_W_BEGIN
#define MODS_W_END
#define MODS_R_BEGIN
#define MODS_R_END
#define conlog(...) (void)0
static char q[16][1500]; static int nq, big;
static void link_send_all(const char *m, int n) { if (n > big) big = n; memcpy(q[nq], m, n); q[nq++][n] = 0; }
''' + fn('static int link_fmt_entry(') + fn('static int link_parse_entry(') + fn('static void link_send_mods(') + '''
static void recv_(const char *t, uint32_t ip) {
''' + recv + r'''}
static uint8_t *g_game_base; static int rd_ok(const void *p, size_t n) { (void)n; return p != NULL; }
static uint8_t *mod_desc(struct fhmod *m) { return (uint8_t *)m; }
static char mod_add(void *c, uint8_t *f, uint8_t *d, int l, uint32_t t) { return 1; }
#include "''' + os.path.join(here, '..', '..', 'src', 'features', 'arcmods.c').replace('\\', '/') + r'''"
static void arc(int lose) { nq = 0; arcm_send(); for (int i = 0; i < nq; i++) if (i != lose) arcm_recv(q[i] + 9); }
static int arc_same(void) { if (g_arcm_host.n != g_arcm_file.n) return 0; for (LONG i = 0; i < g_arcm_file.n; i++) { struct arcm *a = &g_arcm_file.e[i], *b = &g_arcm_host.e[i]; if (a->ch != b->ch || a->who != b->who || a->level != b->level || a->m.id != b->m.id) return 0; } return 1; }
static void fill(int n, int s) { memset(g_mods, 0, sizeof(g_mods)); g_mods_n = n; for (int i = 0; i < n; i++) { g_mods[i].id = 0x100000000ull + 977 * i + s; g_mods[i].level = i % 3; g_mods[i].who = i % 8; g_mods[i].life = i & 1;
    snprintf(g_mods[i].name, 48, "Modifier number %d with a really long name.....", i); snprintf(g_mods[i].target, 32, "[BOT]Some_Long_Player_Name_%d", i); } }
static int same(void) { if (g_mods_n != g_hmods_n) return 0; for (int i = 0; i < g_mods_n; i++) if (memcmp(&g_mods[i], &g_hmods[i], offsetof(struct fhmod, handle))) return 0; return 1; }
static int bad; static void want(int ok, const char *w) { if (!ok) { printf("FAIL %s\n", w); bad++; } }
static void go(int lose) { nq = 0; g_link_role = 1; link_send_mods(); g_link_role = 2; for (int i = 0; i < nq; i++) if (i != lose) recv_(q[i] + 5, 1); }
int main(void) {
    fill(0, 0); go(-1); want(same() && g_hmods_at, "empty list");
    fill(1, 0); go(-1); want(same(), "one");
    fill(FHM_MAX, 0); go(-1); want(same(), "all"); want(nq > 1, "in parts"); want(big <= 1400, "size");
    fill(FHM_MAX, 5); go(1); want(!same() && g_hmods[0].id == 0x100000000ull, "a lost part: the old list stays"); go(-1); want(same(), "and the next second it is there");
    fill(7, 9); go(-1); want(same(), "shorter");
    static char t[40000]; int k = 0;
    for (int i = 0; i < 300; i++) k += sprintf(t + k, "%s%d:%d:%d:%llu", i ? " " : "", i / 50, i % 5, i % 4, 5441398105ull + i);
    arcm_file(t); want(g_arcm_file.n == 300 && g_arcm_file.e[299].ch == 5 && g_arcm_file.e[299].who == 4 && g_arcm_file.e[299].level == 2 && g_arcm_file.e[0].level == 0, "quest: read");
    arc(-1); want(g_arcm_host.n == 0, "quest: nothing goes out while another one is played");
    g_arcm_on = 1; big = 0; arc(2); want(g_arcm_host.n == 0, "quest: a lost part"); arc(-1); want(arc_same() && nq > 3 && big <= 1400, "quest: all there");
    arcm_file("0:4:3:77 junk"); want(g_arcm_file.n == 1, "quest: junk"); arc(-1); want(arc_same(), "quest: changed"); arcm_file(NULL); arc(-1); want(g_arcm_host.n == 0, "quest: off");
    if (!bad) printf("OK: the modifier list on a LAN (%d modifiers in messages of up to %d bytes)\n", FHM_MAX, big);
    return bad;
}
'''
b = os.path.join(here, '..', '..', 'build', 'tests'); os.makedirs(b, exist_ok=True); f = os.path.join(b, 'modlist_lan.c'); open(f, 'w').write(c)
r = subprocess.run(['gcc', '-O1', '-Wall', '-Wno-unused', '-Wno-format-truncation', '-o', f[:-2] + '.exe', f], capture_output=True, text=True)
if r.returncode: print(r.stderr[:3000]); sys.exit(1)
sys.exit(subprocess.run([f[:-2] + '.exe']).returncode)
