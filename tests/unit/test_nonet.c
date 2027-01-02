/* test_nonet.c: src/features/nonet.c with made-up adapters, and against this PC's real ones. Prints ok / FAIL lines. */
#include <winsock2.h>
#include <windows.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
static void conlog(const char *f, ...) { (void)f; }
static void patch_log(const char *f, ...) { (void)f; }
static void offline_ini_path(char *p) { strcpy(p, "test_nonet.ini"); }
static int hook_iat(HMODULE m, const char *d, const char *n, void *h, void **o) { (void)m; (void)h; *o = (void *)GetProcAddress(LoadLibraryA(d), n); return 1; }
static int hook_ws2_ordinal(HMODULE m, WORD w, void *h, void **o) { (void)m; (void)h; *o = (void *)GetProcAddress(LoadLibraryA("ws2_32.dll"), MAKEINTRESOURCEA(w)); return 1; }
static int g_nonet_test;
#include "nonet.c"
static int bad;
static void ck(const char *n, int c) { printf("%s %s\n", c ? "ok  " : "FAIL", n); if (!c) bad++; }

static int game_link_up(void) {                 /* FUN_1407a8ed0, as the game does it */
    ULONG len = sizeof(IP_ADAPTER_INFO);
    IP_ADAPTER_INFO *b = malloc(len);
    ULONG r = hooked_GetAdaptersInfo(b, &len);
    if (r == ERROR_BUFFER_OVERFLOW) { b = realloc(b, len); r = hooked_GetAdaptersInfo(b, &len); }
    int up = 0;
    if (r == 0) for (IP_ADAPTER_INFO *a = b; a && !up; a = a->Next)
        for (IP_ADDR_STRING *s = &a->IpAddressList; s; s = s->Next) if (strcmp(s->IpAddress.String, "0.0.0.0")) { up = 1; break; }
    free(b);
    return up;
}
static int dtest_addresses(void) {              /* FUN_141ec1aac */
    ULONG len = 0x3c00, r; int n = 0;
    IP_ADAPTER_ADDRESSES *b = malloc(len);
    r = hooked_GetAdaptersAddresses(0, 0x1ae, NULL, b, &len);
    if (r == ERROR_BUFFER_OVERFLOW) { b = realloc(b, len); r = hooked_GetAdaptersAddresses(0, 0x1ae, NULL, b, &len); }
    if (r == 0) for (IP_ADAPTER_ADDRESSES *a = b; a; a = a->Next)
        if (a->IfType != 0x18) for (IP_ADAPTER_UNICAST_ADDRESS *u = a->FirstUnicastAddress; u; u = u->Next)
            if (u->Address.lpSockaddr->sa_family == 2) n++;
    free(b);
    return n;
}
static int fake_kind;                           /* 0 none, 1 one adapter 0.0.0.0 (unplugged), 2 real address second */
static ULONG WINAPI fake_info(PIP_ADAPTER_INFO i, PULONG len) {
    if (fake_kind == 0) return ERROR_NO_DATA;
    ULONG need = sizeof(*i) * fake_kind;
    if (*len < need) { *len = need; return ERROR_BUFFER_OVERFLOW; }
    memset(i, 0, need);
    strcpy(i[0].IpAddressList.IpAddress.String, "0.0.0.0");
    if (fake_kind == 2) { i[0].Next = &i[1]; strcpy(i[1].IpAddressList.IpAddress.String, "192.168.1.50"); }
    return 0;
}
static struct hostent *WSAAPI no_host(const char *n) { return strcmp(n, "127.0.0.1") ? NULL : gethostbyname(n); }

int main(void) {
    WSADATA w; WSAStartup(0x202, &w);
    char ini[MAX_PATH]; GetFullPathNameA("test_nonet.ini", MAX_PATH, ini, NULL);
    static const struct { const char *v; int on; } vals[] = { {"1",1},{"true",1},{"True",1},{"yes",1},{"on",1},{"0",0},{"false",0},{"",0},{"off",0} };
    for (int i = 0; i < 9; i++) { WritePrivateProfileStringA("lan", "nonetworkadapter", vals[i].v, ini);
        char t[64]; snprintf(t, sizeof(t), "nonetworkadapter=%s -> %d", vals[i].v, vals[i].on); ck(t, ini_flag("lan", "nonetworkadapter", ini) == vals[i].on); }
    DeleteFileA(ini);
    orig_GetAdaptersAddresses = GetAdaptersAddresses; orig_gethostbyname = gethostbyname; orig_GetAdaptersInfo = GetAdaptersInfo;
    ck("this PC, setting on: Windows' own answer", (g_nonet = 1, game_link_up() == 1 && g_nonet_state != 1));
    int real = dtest_addresses(); g_nonet = 0; ck("same address list with the setting on and off", real == dtest_addresses());
    g_nonet_test = 1;
    ck("told no adapters, setting off: cable error", !game_link_up()); ck("told no adapters, setting off: no addresses", dtest_addresses() == 0);
    g_nonet = 1;
    ck("told no adapters, setting on: no error", game_link_up()); ck("told no adapters, setting on: one address", dtest_addresses() == 1);
    g_nonet_test = 0; orig_GetAdaptersInfo = fake_info;
    for (fake_kind = 0; fake_kind < 3; fake_kind++) { char t[64];
        g_nonet = 0; snprintf(t, sizeof(t), "adapters kind %d, setting off: the game's own result", fake_kind); ck(t, game_link_up() == (fake_kind == 2));
        g_nonet = 1; snprintf(t, sizeof(t), "adapters kind %d, setting on: up", fake_kind); ck(t, game_link_up() && g_nonet_state == (fake_kind != 2)); }
    char me[256]; gethostname(me, sizeof(me)); orig_gethostbyname = no_host;
    struct hostent *h = hooked_gethostbyname(me); ck("own name without adapters -> 127.0.0.1", h && *(uint32_t *)h->h_addr_list[0] == htonl(0x7F000001));
    ck("another name stays unknown", !hooked_gethostbyname("nobody.invalid"));
    PMIB_UNICASTIPADDRESS_TABLE t = NULL; GetUnicastIpAddressTable(AF_UNSPEC, &t); nonet_test_table(t); ck("test table keeps only 127.0.0.1", t->NumEntries == 1);
    printf(bad ? "%d FAILED\n" : "nonet: all ok\n", bad);
    return bad != 0;
}
