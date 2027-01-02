/* ==========================================================================
 * version.dll proxy — For Honor: Unchained (FHU)
 *
 * Multi-strategy approach:
 * 1. Proxy all version.dll calls to the real system DLL
 * 2. Hook WS2_32 getaddrinfo to fail for Ubisoft domains (instant offline)
 * 3. Hook WS2_32 connect to fail for non-localhost connections (fast fallback)
 * 4. Patch the MENUPAGE_PressStartServerConnection getter to return NULL
 * 5a. Patch IsEngineReady to skip StormFacade NULL check and always succeed
 * 5b. Patch IsEngineReady SETZ->MOV AL,1 in success path (ensures bool = true)
 * 6. Patch UIConnectionFailurePage factory to return NULL (suppress error dialog)
 * 7. Patch GetStartupResult to skip StormFacade NULL check and always succeed
 * 8. CheckOnlineConnection always returns "connected"
 * 9. NOP AuthFlowService::OnError's sign-in failure broadcast
 * 10. Complete sign-in at AuthFlow State_OfflineReady (never reach UbiServices)
 * 11. Start the real Storm engine after offline sign-in (needed for LAN party)
 * 12. Run AuthFlow EchoPlayerAdd once Storm starts (gives the player a NetworkPlayerId)
 * 13. GroupService IsJoiningGroup always false (logs the real value and queue)
 * 14. Post AuthFlowEnteredUbiservicesReady at OfflineReady so the
 *     GameflowService leaves State_SystemNotification
 *     (part of the OfflineReady hook, installed with patch 11)
 * 15. Gameflow feature switches use the "not loaded" default (all enabled)
 * 16. GameflowService always enters State_Offline (designed offline mode)
 * +  Control channel: fh_cmd.txt -> in-game console, output -> fh_console.log
 * +  Logging-only detour on GetStormFacade (real facade, no fake object)
 * +  Logging-only detour on SetErrorResult (records each distinct error)
 * +  Engine log capture: all internal log categories -> game_internal.log
 *
 * Build: build.bat (this file includes the other .c files; docs/ARCHITECTURE.md has the map)
 * ========================================================================== */

#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <tlhelp32.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <stdint.h>
#include "fhu_api.h"
/* the modding API's core (fhu_core.inc.c, included at the end) */
static void fhu_tick(void);
static int fhu_try_command(void *console, const char *line);
static void fhu_register_mod_commands(void *console);
static int fhu_link_handle(const char *t, uint32_t ip);
static void fhu_link_periodic(void);
static void fhu_match_start(void);
struct fighter_who;
static void fhu_hero_event(int type, int kind, const struct fighter_who *w, uint32_t t, uint8_t *f);
static void fhu_phase(int ev);
static void fhu_post(int type, int a, int b, int c, const char *s, const void *data, int len);
static uint8_t *volatile g_gp_session;          /* the gameplay session (match prepare / round pause) */
static volatile LONG g_host_selfmods;           /* joined: the host lets players give themselves modifiers */
struct fhmod;
static int fhu_self_request(const struct fhmod *m, int op, char *msg, size_t n);

#pragma comment(lib, "ws2_32")

/* ---- Performance / log settings (FHUnchained\offline.ini [performance]) ----
 *   mod_diagnostics = 0|1  diagnostic "~" lines in fh_console.log (console output
 *                          that OfflineTool shows is always kept)
 *   mod_log         = 0|1  version_proxy.log (start-up and hook log; fresh each
 *                          start, the previous one kept as version_proxy.prev.log)
 *   game_log        = 0|1  game_internal.log (the engine log; the capture hook
 *                          itself stays, the offline profile save reads it)
 *   telemetry       = 0|1  the game's telemetry (telemetry.ini Enabled=false when 0)
 * Read once in DllMain with plain file I/O (no profile API under the loader lock). */
static int g_set_diag = 0, g_set_modlog = 0, g_set_gamelog = 0, g_set_telemetry = 1;
static int g_set_cloth = 0;                     /* fast_cloth=1: clothfix.c (default 0 = the game's own code) */

static void game_dir_file(char *path, const char *name) {
    GetModuleFileNameA(NULL, path, MAX_PATH);
    char *sl = strrchr(path, '\\');
    if (sl) strcpy(sl + 1, name);
}

/* The mod folder next to the game: "FHUnchained" (release packages) or the
 * older "localOfflineREA"; the first that exists, FHUnchained if neither. */
static const char *mod_dir(void) {
    static const char *dir;
    if (!dir) {
        char p[MAX_PATH];
        game_dir_file(p, "FHUnchained");
        DWORD a = GetFileAttributesA(p);
        game_dir_file(p, "localOfflineREA");
        DWORD b = GetFileAttributesA(p);
        dir = (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY)) ? "FHUnchained"
            : (b != INVALID_FILE_ATTRIBUTES && (b & FILE_ATTRIBUTE_DIRECTORY)) ? "localOfflineREA" : "FHUnchained";
    }
    return dir;
}

/* <game>\<mod folder>\<name> */
static void mod_file(char *path, const char *name) {
    char rel[MAX_PATH];
    snprintf(rel, sizeof(rel), "%s\\%s", mod_dir(), name);
    game_dir_file(path, rel);
}

static void perf_settings_load(void) {
    static int done;
    if (done) return;
    done = 1;
    char path[MAX_PATH], line[512];
    mod_file(path, "offline.ini");
    int found = 0, have[5] = { 0, 0, 0, 0, 0 };
    static const char *const keys[5] = { "mod_diagnostics", "mod_log", "game_log", "telemetry", "fast_cloth" };
    int *vals[5] = { &g_set_diag, &g_set_modlog, &g_set_gamelog, &g_set_telemetry, &g_set_cloth };
    FILE *f = fopen(path, "r");
    if (f) {
        int insec = 0;
        while (fgets(line, sizeof(line), f)) {
            char *p = line;
            while (*p == ' ' || *p == '\t') p++;
            if (*p == '[') { insec = !_strnicmp(p, "[performance]", 13); found |= insec; continue; }
            if (!insec || *p == ';' || *p == '#') continue;
            for (int i = 0; i < 5; i++) {
                size_t kl = strlen(keys[i]);
                if (_strnicmp(p, keys[i], kl)) continue;
                char *q = p + kl;
                while (*q == ' ' || *q == '\t') q++;
                if (*q != '=') continue;
                q++;
                while (*q == ' ' || *q == '\t') q++;
                if (*q >= '0' && *q <= '9') { *vals[i] = atoi(q) != 0; have[i] = 1; }
                else if (!_strnicmp(q, "on", 2) || !_strnicmp(q, "true", 4)) { *vals[i] = 1; have[i] = 1; }
                else if (!_strnicmp(q, "off", 3) || !_strnicmp(q, "false", 5)) { *vals[i] = 0; have[i] = 1; }
            }
        }
        fclose(f);
        /* An older offline.ini: add the section (defaults) so it can be edited. */
        if (!found && (f = fopen(path, "a"))) {
            fprintf(f, "\n[performance]\n"
                       "; 1 = on, 0 = off (applies at the next start). Logs off = less disk writing.\n"
                       "; mod_diagnostics: detail lines in fh_console.log. mod_log: version_proxy.log.\n"
                       "; game_log: game_internal.log (engine log). telemetry: the game's telemetry.\n"
                       "mod_diagnostics=%d\nmod_log=%d\ngame_log=%d\ntelemetry=%d\n",
                    g_set_diag, g_set_modlog, g_set_gamelog, g_set_telemetry);
            fclose(f);
        }
    }
    (void)have;
    /* telemetry.ini [TELEMETRY]: Enabled=false when off; the line removed when on
     * (the game default). Text edit, keeps the rest of the file. */
    game_dir_file(path, "telemetry.ini");
    f = fopen(path, "rb");
    if (!f) return;
    char buf[8192];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = 0;
    char out[8400];
    size_t o = 0;
    int insec = 0, wrote = 0, changed = 0;
    for (char *ln = buf; *ln;) {
        char *end = strchr(ln, '\n');
        size_t len = end ? (size_t)(end - ln + 1) : strlen(ln);
        char *p = ln;
        while (*p == ' ' || *p == '\t') p++;
        int drop = 0;
        if (*p == '[') {
            if (insec && !g_set_telemetry && !wrote) { o += (size_t)sprintf(out + o, "Enabled=false\r\n"); wrote = changed = 1; }
            insec = !_strnicmp(p, "[TELEMETRY]", 11);
        } else if (insec && !_strnicmp(p, "Enabled", 7)) {
            if (!g_set_telemetry && !_strnicmp(p, "Enabled=false", 13) && !wrote) wrote = 1;
            else { drop = 1; changed = 1; }
        }
        if (!drop && o + len < sizeof(out) - 32) { memcpy(out + o, ln, len); o += len; }
        if (insec && !g_set_telemetry && !wrote && *p == '[') {
            /* header line just copied: add the switch right under it */
            o += (size_t)sprintf(out + o, "Enabled=false\r\n");
            wrote = changed = 1;
        }
        ln += len;
    }
    if (insec && !g_set_telemetry && !wrote) {
        if (o && out[o - 1] != '\n') o += (size_t)sprintf(out + o, "\r\n");
        o += (size_t)sprintf(out + o, "Enabled=false\r\n");
        changed = 1;
    }
    if (changed && (f = fopen(path, "wb"))) { fwrite(out, 1, o, f); fclose(f); }
}

/* ---- Logging ------------------------------------------------------------ */
#include "logs.c"                               /* features/logs.c: dates, the logs of the last starts */
static uint32_t lc_file(const char *path);      /* lancheck.c */
static void log_keep(const char *path) { char d[MAX_PATH]; mod_file(d, "logs"); log_keep_in(d, path); }
static FILE *g_logfile = NULL;

static void patch_log(const char *fmt, ...) {
    if (!g_set_modlog) return;
    if (!g_logfile) {
        char path[MAX_PATH];
        game_dir_file(path, "version_proxy.log");
        if (log_error_window()) return;
        log_keep(path);                                       /* fresh each start */
        g_logfile = fopen(path, "w");
    }
    if (!g_logfile) return;
    va_list ap;
    va_start(ap, fmt);
    char st[40];
    log_stamp(st, sizeof(st));
    fprintf(g_logfile, "%s ", st);
    vfprintf(g_logfile, fmt, ap);
    fflush(g_logfile);
    va_end(ap);
}

/* ---- Real version.dll forwarding ---------------------------------------- */
static HMODULE g_real_version = NULL;

typedef BOOL (WINAPI *pfnGetFileVersionInfoA)(LPCSTR, DWORD, DWORD, LPVOID);
typedef BOOL (WINAPI *pfnGetFileVersionInfoW)(LPCWSTR, DWORD, DWORD, LPVOID);
typedef BOOL (WINAPI *pfnGetFileVersionInfoExA)(DWORD, LPCSTR, DWORD, DWORD, LPVOID);
typedef BOOL (WINAPI *pfnGetFileVersionInfoExW)(DWORD, LPCWSTR, DWORD, DWORD, LPVOID);
typedef DWORD (WINAPI *pfnGetFileVersionInfoSizeA)(LPCSTR, LPDWORD);
typedef DWORD (WINAPI *pfnGetFileVersionInfoSizeW)(LPCWSTR, LPDWORD);
typedef DWORD (WINAPI *pfnGetFileVersionInfoSizeExA)(DWORD, LPCSTR, LPDWORD);
typedef DWORD (WINAPI *pfnGetFileVersionInfoSizeExW)(DWORD, LPCWSTR, LPDWORD);
typedef BOOL (WINAPI *pfnVerQueryValueA)(LPCVOID, LPCSTR, LPVOID*, PUINT);
typedef BOOL (WINAPI *pfnVerQueryValueW)(LPCVOID, LPCWSTR, LPVOID*, PUINT);
typedef DWORD (WINAPI *pfnVerFindFileA)(DWORD, LPCSTR, LPCSTR, LPCSTR, LPSTR, PUINT, LPSTR, PUINT);
typedef DWORD (WINAPI *pfnVerFindFileW)(DWORD, LPCWSTR, LPCWSTR, LPCWSTR, LPWSTR, PUINT, LPWSTR, PUINT);
typedef DWORD (WINAPI *pfnVerInstallFileA)(DWORD, LPCSTR, LPCSTR, LPCSTR, LPCSTR, LPCSTR, LPSTR, PUINT);
typedef DWORD (WINAPI *pfnVerInstallFileW)(DWORD, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPWSTR, PUINT);
typedef DWORD (WINAPI *pfnVerLanguageNameA)(DWORD, LPSTR, DWORD);
typedef DWORD (WINAPI *pfnVerLanguageNameW)(DWORD, LPWSTR, DWORD);
typedef DWORD (WINAPI *pfnGetFileVersionInfoByHandle)(DWORD, LPCSTR, DWORD*, LPVOID);

static pfnGetFileVersionInfoA        real_GetFileVersionInfoA;
static pfnGetFileVersionInfoW        real_GetFileVersionInfoW;
static pfnGetFileVersionInfoExA      real_GetFileVersionInfoExA;
static pfnGetFileVersionInfoExW      real_GetFileVersionInfoExW;
static pfnGetFileVersionInfoSizeA    real_GetFileVersionInfoSizeA;
static pfnGetFileVersionInfoSizeW    real_GetFileVersionInfoSizeW;
static pfnGetFileVersionInfoSizeExA  real_GetFileVersionInfoSizeExA;
static pfnGetFileVersionInfoSizeExW  real_GetFileVersionInfoSizeExW;
static pfnVerQueryValueA             real_VerQueryValueA;
static pfnVerQueryValueW             real_VerQueryValueW;
static pfnVerFindFileA               real_VerFindFileA;
static pfnVerFindFileW               real_VerFindFileW;
static pfnVerInstallFileA            real_VerInstallFileA;
static pfnVerInstallFileW            real_VerInstallFileW;
static pfnVerLanguageNameA           real_VerLanguageNameA;
static pfnVerLanguageNameW           real_VerLanguageNameW;
static pfnGetFileVersionInfoByHandle real_GetFileVersionInfoByHandle;

static void load_real_version(void) {
    if (g_real_version) return;
    char sys_path[MAX_PATH];
    GetSystemDirectoryA(sys_path, MAX_PATH);
    strcat(sys_path, "\\version.dll");
    g_real_version = LoadLibraryA(sys_path);
    if (!g_real_version) { patch_log("FATAL: Can't load real version.dll from %s\n", sys_path); return; }
    patch_log("Loaded real version.dll from %s\n", sys_path);
    
#define LOAD(name) real_##name = (pfn##name)GetProcAddress(g_real_version, #name)
    LOAD(GetFileVersionInfoA);    LOAD(GetFileVersionInfoW);
    LOAD(GetFileVersionInfoExA);  LOAD(GetFileVersionInfoExW);
    LOAD(GetFileVersionInfoSizeA);LOAD(GetFileVersionInfoSizeW);
    LOAD(GetFileVersionInfoSizeExA); LOAD(GetFileVersionInfoSizeExW);
    LOAD(VerQueryValueA);         LOAD(VerQueryValueW);
    LOAD(VerFindFileA);           LOAD(VerFindFileW);
    LOAD(VerInstallFileA);        LOAD(VerInstallFileW);
    LOAD(VerLanguageNameA);       LOAD(VerLanguageNameW);
    LOAD(GetFileVersionInfoByHandle);
#undef LOAD
}

/* ---- Exported version.dll forwards -------------------------------------- */

__declspec(dllexport) BOOL WINAPI Proxy_GetFileVersionInfoA(LPCSTR a, DWORD b, DWORD c, LPVOID d) {
    load_real_version(); return real_GetFileVersionInfoA ? real_GetFileVersionInfoA(a,b,c,d) : FALSE; }
__declspec(dllexport) BOOL WINAPI Proxy_GetFileVersionInfoW(LPCWSTR a, DWORD b, DWORD c, LPVOID d) {
    load_real_version(); return real_GetFileVersionInfoW ? real_GetFileVersionInfoW(a,b,c,d) : FALSE; }
__declspec(dllexport) BOOL WINAPI Proxy_GetFileVersionInfoExA(DWORD f, LPCSTR a, DWORD b, DWORD c, LPVOID d) {
    load_real_version(); return real_GetFileVersionInfoExA ? real_GetFileVersionInfoExA(f,a,b,c,d) : FALSE; }
__declspec(dllexport) BOOL WINAPI Proxy_GetFileVersionInfoExW(DWORD f, LPCWSTR a, DWORD b, DWORD c, LPVOID d) {
    load_real_version(); return real_GetFileVersionInfoExW ? real_GetFileVersionInfoExW(f,a,b,c,d) : FALSE; }
__declspec(dllexport) DWORD WINAPI Proxy_GetFileVersionInfoSizeA(LPCSTR a, LPDWORD b) {
    load_real_version(); return real_GetFileVersionInfoSizeA ? real_GetFileVersionInfoSizeA(a,b) : 0; }
__declspec(dllexport) DWORD WINAPI Proxy_GetFileVersionInfoSizeW(LPCWSTR a, LPDWORD b) {
    load_real_version(); return real_GetFileVersionInfoSizeW ? real_GetFileVersionInfoSizeW(a,b) : 0; }
__declspec(dllexport) DWORD WINAPI Proxy_GetFileVersionInfoSizeExA(DWORD f, LPCSTR a, LPDWORD b) {
    load_real_version(); return real_GetFileVersionInfoSizeExA ? real_GetFileVersionInfoSizeExA(f,a,b) : 0; }
__declspec(dllexport) DWORD WINAPI Proxy_GetFileVersionInfoSizeExW(DWORD f, LPCWSTR a, LPDWORD b) {
    load_real_version(); return real_GetFileVersionInfoSizeExW ? real_GetFileVersionInfoSizeExW(f,a,b) : 0; }
__declspec(dllexport) BOOL WINAPI Proxy_VerQueryValueA(LPCVOID a, LPCSTR b, LPVOID* c, PUINT d) {
    load_real_version(); return real_VerQueryValueA ? real_VerQueryValueA(a,b,c,d) : FALSE; }
__declspec(dllexport) BOOL WINAPI Proxy_VerQueryValueW(LPCVOID a, LPCWSTR b, LPVOID* c, PUINT d) {
    load_real_version(); return real_VerQueryValueW ? real_VerQueryValueW(a,b,c,d) : FALSE; }
__declspec(dllexport) DWORD WINAPI Proxy_VerFindFileA(DWORD a, LPCSTR b, LPCSTR c, LPCSTR d, LPSTR e, PUINT f, LPSTR g, PUINT h) {
    load_real_version(); return real_VerFindFileA ? real_VerFindFileA(a,b,c,d,e,f,g,h) : 0; }
__declspec(dllexport) DWORD WINAPI Proxy_VerFindFileW(DWORD a, LPCWSTR b, LPCWSTR c, LPCWSTR d, LPWSTR e, PUINT f, LPWSTR g, PUINT h) {
    load_real_version(); return real_VerFindFileW ? real_VerFindFileW(a,b,c,d,e,f,g,h) : 0; }
__declspec(dllexport) DWORD WINAPI Proxy_VerInstallFileA(DWORD a, LPCSTR b, LPCSTR c, LPCSTR d, LPCSTR e, LPCSTR f, LPSTR g, PUINT h) {
    load_real_version(); return real_VerInstallFileA ? real_VerInstallFileA(a,b,c,d,e,f,g,h) : 0; }
__declspec(dllexport) DWORD WINAPI Proxy_VerInstallFileW(DWORD a, LPCWSTR b, LPCWSTR c, LPCWSTR d, LPCWSTR e, LPCWSTR f, LPWSTR g, PUINT h) {
    load_real_version(); return real_VerInstallFileW ? real_VerInstallFileW(a,b,c,d,e,f,g,h) : 0; }
__declspec(dllexport) DWORD WINAPI Proxy_VerLanguageNameA(DWORD a, LPSTR b, DWORD c) {
    load_real_version(); return real_VerLanguageNameA ? real_VerLanguageNameA(a,b,c) : 0; }
__declspec(dllexport) DWORD WINAPI Proxy_VerLanguageNameW(DWORD a, LPWSTR b, DWORD c) {
    load_real_version(); return real_VerLanguageNameW ? real_VerLanguageNameW(a,b,c) : 0; }
__declspec(dllexport) DWORD WINAPI Proxy_GetFileVersionInfoByHandle(DWORD a, LPCSTR b, DWORD *c, LPVOID d) {
    load_real_version(); return real_GetFileVersionInfoByHandle ? real_GetFileVersionInfoByHandle(a,b,c,d) : 0; }

/* ---- IAT Hooking -------------------------------------------------------- */

/* Simple IAT hook: overwrite the import address table entry for a given function */
typedef int (WSAAPI *pfn_getaddrinfo)(PCSTR, PCSTR, const ADDRINFOA*, PADDRINFOA*);
typedef int (WSAAPI *pfn_connect)(SOCKET, const struct sockaddr*, int);

static pfn_getaddrinfo orig_getaddrinfo = NULL;
static pfn_connect     orig_connect = NULL;
static int g_block_count = 0;

/* Check if a hostname belongs to Ubisoft */
static int is_ubisoft_host(const char *hostname) {
    if (!hostname) return 0;
    if (strstr(hostname, "ubisoft") || strstr(hostname, "ubi.com"))
        return 1;
    return 0;
}

/* Our hooked getaddrinfo — block Ubisoft domains */
static int WSAAPI hooked_getaddrinfo(PCSTR pNodeName, PCSTR pServiceName,
                                      const ADDRINFOA *pHints, PADDRINFOA *ppResult) {
    if (pNodeName && is_ubisoft_host(pNodeName)) {
        g_block_count++;
        patch_log("BLOCKED getaddrinfo(%s) [block #%d]\n", pNodeName, g_block_count);
        WSASetLastError(WSAHOST_NOT_FOUND);
        return WSAHOST_NOT_FOUND;
    }
    return orig_getaddrinfo(pNodeName, pServiceName, pHints, ppResult);
}

/* Our hooked connect — block connections to external IPs */
static int WSAAPI hooked_connect(SOCKET s, const struct sockaddr *name, int namelen) {
    if (name && name->sa_family == AF_INET) {
        struct sockaddr_in *sin = (struct sockaddr_in *)name;
        uint32_t ip = ntohl(sin->sin_addr.s_addr);
        uint16_t port = ntohs(sin->sin_port);
        
        /* Allow localhost and LAN */
        int is_local = (ip == 0x7F000001) || /* 127.0.0.1 */
                       ((ip >> 24) == 10) ||  /* 10.x.x.x */
                       ((ip >> 16) == 0xC0A8) || /* 192.168.x.x */
                       ((ip >> 20) == 0xAC1); /* 172.16-31.x.x */
        
        if (!is_local) {
            g_block_count++;
            patch_log("BLOCKED connect(%u.%u.%u.%u:%u) [block #%d]\n",
                      (ip >> 24) & 0xFF, (ip >> 16) & 0xFF,
                      (ip >> 8) & 0xFF, ip & 0xFF, port, g_block_count);
            WSASetLastError(WSAECONNREFUSED);
            return SOCKET_ERROR;
        }
    }
    return orig_connect(s, name, namelen);
}

/* ---- LAN: which local IPv4 addresses the network engine advertises ----
 * Storm builds its peer address list from GetUnicastIpAddressTable
 * (FUN_14264d080, keeps every IPv4 row its own check accepts) and puts it in
 * the host info joiners connect with. VPN/proxy tools can add addresses that
 * no other PC can reach, e.g. 10.255.255.2 on the Loopback adapter, which a
 * host then advertised instead of its LAN address (join failed with
 * CONNECTION_REQUEST_FAILED). Filter: drop non-127 addresses on loopback
 * adapters and 169.254.x.x (no DHCP), and list the adapter that has the
 * best default route (the normal LAN/internet one) first. Optional
 * FHUnchained\offline.ini [lan] ip=<address> keeps only that address
 * (e.g. a Radmin VPN address to play over the VPN). */
typedef DWORD (WINAPI *pfn_GetUnicastTable)(ADDRESS_FAMILY, PMIB_UNICASTIPADDRESS_TABLE *);
typedef int (WSAAPI *pfn_WSAIoctl)(SOCKET, DWORD, LPVOID, DWORD, LPVOID, DWORD, LPDWORD,
                                   LPWSAOVERLAPPED, LPWSAOVERLAPPED_COMPLETION_ROUTINE);
static pfn_GetUnicastTable orig_GetUnicastTable;
static pfn_WSAIoctl orig_WSAIoctl;
static void conlog(const char *fmt, ...);
static uint32_t g_lan_ip; /* host order; 0 = automatic */

/* FHUnchained\offline.ini holds the player settings: [lan] ip= and
 * [player] name..name4. Made on first start, taking over the values of the
 * older lan.ini / player.ini (renamed to *.old). Also moves the gear save
 * FHUnchained\gear.ini to FHUnchained\save\gear.ini once. */
static void offline_ini_path(char *path) {
    mod_file(path, "offline.ini");
}

static void offline_ini_init(void) {
    static int done;
    if (done) return;
    done = 1;
    char path[MAX_PATH], dir[MAX_PATH], old[MAX_PATH], moved[MAX_PATH];
    offline_ini_path(path);
    strcpy(dir, path);
    *strrchr(dir, '\\') = 0;
    snprintf(moved, sizeof(moved), "%s\\save", dir);         /* not in a package: a new player's progress couldn't be written (12-27) */
    CreateDirectoryA(moved, NULL);
    /* gear.ini belongs to the save */
    snprintf(old, sizeof(old), "%s\\gear.ini", dir);
    snprintf(moved, sizeof(moved), "%s\\save\\gear.ini", dir);
    if (GetFileAttributesA(old) != INVALID_FILE_ATTRIBUTES && GetFileAttributesA(moved) == INVALID_FILE_ATTRIBUTES) {
        MoveFileA(old, moved);
    }
    if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) return;
    char ip[64] = "", names[4][32] = { "", "", "", "" };
    static const char *const keys[4] = { "name", "name2", "name3", "name4" };
    snprintf(old, sizeof(old), "%s\\lan.ini", dir);
    FILE *f = fopen(old, "r");
    if (f) {
        char line[256];
        while (fgets(line, sizeof(line), f)) {
            char *q = line;
            while (*q == ' ' || *q == '\t') q++;
            if (_strnicmp(q, "ip", 2) || !strchr(q, '=')) continue;
            q = strchr(q, '=') + 1;
            while (*q == ' ' || *q == '\t') q++;
            sscanf(q, "%63[0-9.]", ip);
        }
        fclose(f);
        snprintf(moved, sizeof(moved), "%s.old", old);
        MoveFileExA(old, moved, MOVEFILE_REPLACE_EXISTING);
    }
    snprintf(old, sizeof(old), "%s\\player.ini", dir);
    if (GetFileAttributesA(old) != INVALID_FILE_ATTRIBUTES) {
        for (int i = 0; i < 4; i++) GetPrivateProfileStringA("player", keys[i], "", names[i], sizeof(names[i]), old);
        snprintf(moved, sizeof(moved), "%s.old", old);
        MoveFileExA(old, moved, MOVEFILE_REPLACE_EXISTING);
    }
    f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "; Offline settings (also editable in OfflineTool.exe). Changes apply at the next start.\n"
               ";\n"
               "; [lan] ip: the IPv4 address this PC tells other players to connect to.\n"
               ";   Empty = automatic (your normal network adapter); e.g. 26.x.x.x for Radmin VPN.\n"
               ";   nonetworkadapter: 1 = the game also starts when every network adapter is disabled or\n"
               ";   unplugged (no \"Ethernet cable\" error). 0 = the game's own check.\n"
               "; [player] names: empty = the game's default (Gamer0, Gamer1, ...); max 15 characters.\n"
               ";   name2..name4 are the extra local players in split screen.\n"
               "; [performance]: 1 = on, 0 = off. Logs off = less disk writing. mod_diagnostics: detail\n"
               ";   lines in fh_console.log. mod_log: version_proxy.log. game_log: game_internal.log.\n"
               ";   telemetry: the game's telemetry (telemetry.ini).\n"
               ";   fast_cloth: 1 = the game's cloth physics (capes, skirts) is worked out faster when many\n"
               ";   fighters are in view, with the same result: more fps in big matches. 0 = the game's own.\n"
               "\n[lan]\nip=%s\nnonetworkadapter=0\n\n[player]\nname=%s\nname2=%s\nname3=%s\nname4=%s\n"
               "\n[performance]\nmod_diagnostics=%d\nmod_log=%d\ngame_log=%d\ntelemetry=%d\nfast_cloth=0\n"
               "\n[console]\n"
               "; enabled: 1 = the in-game console can be opened, 0 = never opens.\n"
               "; key: default (the ` key, same as quick chat; empty = default too)\n"
               ";   or a combo, e.g. shift+`  ctrl+`  alt+`  f10  insert  ctrl+shift+c\n"
               "enabled=1\nkey=default\n"
               "\n[sound]\n"
               "; bigmatch_audio: 1 = more sound memory (else many fighters stay silent), more copies of a sound at once,\n"
               ";   and missing sounds are loaded; with more than 8 fighters the announcer does not quieten the fight.\n"
               ";   0 = the game's own sound.\n"
               "bigmatch_audio=0\n"
               "\n[looks]\n"
               "; mixed_armor: 1 = heroes wear the pieces chosen on the Mixed looks page (save\\mixed_looks.ini). Your\n"
               ";   gear and saves stay as they are. 0 = normal looks.\n"
               "mixed_armor=0\n",
            ip, names[0], names[1], names[2], names[3], g_set_diag, g_set_modlog, g_set_gamelog, g_set_telemetry);
    fclose(f);
}

static void lan_ini_load(void) {
    char path[MAX_PATH], ip[64] = "";
    offline_ini_init();
    offline_ini_path(path);
    GetPrivateProfileStringA("lan", "ip", "", ip, sizeof(ip), path);
    struct in_addr a;
    if (ip[0] && inet_pton(AF_INET, ip, &a) == 1) g_lan_ip = ntohl(a.s_addr);
    if (g_lan_ip)
        patch_log("LAN: offline.ini ip=%u.%u.%u.%u\n", g_lan_ip >> 24, (g_lan_ip >> 16) & 0xFF,
                  (g_lan_ip >> 8) & 0xFF, g_lan_ip & 0xFF);
}

static int lan_addr_drop(uint32_t ip, NET_LUID luid) {
    if ((ip >> 24) == 127) return 0;               /* the engine skips these itself */
    if (g_lan_ip) return ip != g_lan_ip;
    if (luid.Info.IfType == IF_TYPE_SOFTWARE_LOOPBACK) return 1;
    if ((ip >> 16) == 0xA9FE) return 1;            /* 169.254.x.x */
    return 0;
}

static DWORD lan_best_ifindex(void) {
    DWORD idx = 0;
    static DWORD (WINAPI *best)(IPAddr, PDWORD);
    if (!best) best = (DWORD (WINAPI *)(IPAddr, PDWORD))GetProcAddress(LoadLibraryA("iphlpapi.dll"), "GetBestInterface");
    struct in_addr a;
    inet_pton(AF_INET, "1.1.1.1", &a);
    if (!best || best(a.s_addr, &idx) != NO_ERROR) idx = 0;
    return idx;
}

static void lan_filter_table(PMIB_UNICASTIPADDRESS_TABLE t) {
    DWORD best = lan_best_ifindex(), n = 0;
    /* Storm does not take the first address (it picked a Radmin VPN address
     * listed after the LAN one), so in automatic mode keep only the adapter
     * with the best default route when it has a usable address. */
    int best_ok = 0;
    for (DWORD i = 0; best && !g_lan_ip && i < t->NumEntries; i++) {
        MIB_UNICASTIPADDRESS_ROW *r = &t->Table[i];
        if (r->Address.si_family == AF_INET && r->InterfaceIndex == best &&
            !lan_addr_drop(ntohl(r->Address.Ipv4.sin_addr.s_addr), r->InterfaceLuid))
            best_ok = 1;
    }
    char kept[512] = "", dropped[512] = "";
    /* Two passes keep the best adapter's rows first, others after. */
    MIB_UNICASTIPADDRESS_ROW *tmp = (MIB_UNICASTIPADDRESS_ROW *)malloc(sizeof(*tmp) * (t->NumEntries + 1));
    if (!tmp) return;
    for (int pass = 0; pass < 3; pass++) {
        for (DWORD i = 0; i < t->NumEntries; i++) {
            MIB_UNICASTIPADDRESS_ROW *r = &t->Table[i];
            if (r->Address.si_family != AF_INET) {
                if (pass == 2) tmp[n++] = *r;
                continue;
            }
            uint32_t ip = ntohl(r->Address.Ipv4.sin_addr.s_addr);
            int drop = lan_addr_drop(ip, r->InterfaceLuid) ||
                       (best_ok && r->InterfaceIndex != best && (ip >> 24) != 127);
            int first = !drop && best && r->InterfaceIndex == best;
            if ((pass == 0 && first) || (pass == 1 && !drop && !first)) {
                tmp[n++] = *r;
                snprintf(kept + strlen(kept), sizeof(kept) - strlen(kept), " %u.%u.%u.%u",
                         ip >> 24, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF);
            } else if (pass == 2 && drop) {
                snprintf(dropped + strlen(dropped), sizeof(dropped) - strlen(dropped), " %u.%u.%u.%u",
                         ip >> 24, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF);
            }
        }
    }
    memcpy(t->Table, tmp, sizeof(*tmp) * n);
    t->NumEntries = n;
    free(tmp);
    conlog("~ lan: local addresses:%s (dropped:%s)", kept, dropped[0] ? dropped : " none");
}

static int g_nonet_test;                             /* nonet.c */
static void nonet_test_table(PMIB_UNICASTIPADDRESS_TABLE t);
static DWORD WINAPI hooked_GetUnicastTable(ADDRESS_FAMILY fam, PMIB_UNICASTIPADDRESS_TABLE *table) {
    DWORD r = orig_GetUnicastTable(fam, table);
    if (r == NO_ERROR && table && *table && g_nonet_test) nonet_test_table(*table);
    if (r == NO_ERROR && table && *table) lan_filter_table(*table);
    return r;
}

/* Same filter for Winsock's address list query, by looking the address up in
 * the unicast table (to know its adapter). */
static int lan_sockaddr_drop(uint32_t ip) {
    PMIB_UNICASTIPADDRESS_TABLE t = NULL;
    int drop = 0;
    if ((ip >> 16) == 0xA9FE) return 1;
    if ((ip >> 24) == 127) return 0;
    if (orig_GetUnicastTable && orig_GetUnicastTable(AF_INET, &t) == NO_ERROR && t) {
        DWORD best = g_lan_ip ? 0 : lan_best_ifindex();
        int best_ok = 0;
        for (DWORD i = 0; best && i < t->NumEntries; i++)
            if (t->Table[i].InterfaceIndex == best &&
                !lan_addr_drop(ntohl(t->Table[i].Address.Ipv4.sin_addr.s_addr), t->Table[i].InterfaceLuid))
                best_ok = 1;
        for (DWORD i = 0; i < t->NumEntries; i++)
            if (ntohl(t->Table[i].Address.Ipv4.sin_addr.s_addr) == ip)
                drop = lan_addr_drop(ip, t->Table[i].InterfaceLuid) ||
                       (best_ok && t->Table[i].InterfaceIndex != best);
        FreeMibTable(t);
    }
    return drop;
}

/* LAN packet trace: UDP traffic with other PCs (not 127.x), so a failed join
 * shows whether the request reached the host and whether a reply came back.
 * First 60 packets per direction, then every 200th. */
typedef int (WSAAPI *pfn_sendto)(SOCKET, const char *, int, int, const struct sockaddr *, int);
typedef int (WSAAPI *pfn_recvfrom)(SOCKET, char *, int, int, struct sockaddr *, int *);
static pfn_sendto orig_sendto;
static pfn_recvfrom orig_recvfrom;
static volatile LONG g_lan_sent, g_lan_recv;

static void lan_trace(const char *dir, volatile LONG *count, SOCKET s, const struct sockaddr *sa, int len) {
    if (!sa || sa->sa_family != AF_INET) return;
    const struct sockaddr_in *in = (const struct sockaddr_in *)sa;
    uint32_t ip = ntohl(in->sin_addr.s_addr);
    if ((ip >> 24) == 127) return;
    LONG n = InterlockedIncrement(count);
    if (n > 60 && n % 200) return;
    struct sockaddr_in me;
    int ml = sizeof(me);
    unsigned lport = getsockname(s, (struct sockaddr *)&me, &ml) == 0 ? ntohs(me.sin_port) : 0;
    conlog("~ lan %s #%ld %u.%u.%u.%u:%u (local port %u) %d bytes", dir, n, ip >> 24, (ip >> 16) & 0xFF,
           (ip >> 8) & 0xFF, ip & 0xFF, ntohs(in->sin_port), lport, len);
}

/* FHU link peers: the PCs the game itself talks to (source addresses of its
 * incoming packets); see the FHU link further down. */
#define FHLINK_PORT 47815
static int g_link_own = FHLINK_PORT, g_link_peer = FHLINK_PORT;      /* other ones only for two games on one PC (tests): environment FHU_LINK=own:peer */
static volatile LONG g_link_role;   /* 0 none, 1 hosting, 2 joined: see hook_SessionStart / EnterSession */
static volatile ULONGLONG g_sess_start_at;
static volatile ULONGLONG g_snd_match_at;   /* a match started loading (0 = the session was left): see snd_in_match */
#define FHM_MAX 40                     /* more than there are (37 in the game's arcade); until 2026-12-25 it was 8 */
/* who: FHM_* below; target = the player's in-game name for FHM_NAMED */
struct fhmod { uint64_t id; int level; int who; int life; char name[48]; char target[32]; void *handle; };
static struct fhmod g_mods[FHM_MAX];           /* this PC's list (fh_mods) */
static volatile LONG g_mods_n;
/* g_mods is written only by the main thread (fh_command), g_hmods only by the link thread; other
 * threads (match load, link, overlay) read them. Writers take this lock exclusive around the array
 * change, readers on other threads take it shared and copy. Never held while calling out. */
static SRWLOCK g_mods_lock = SRWLOCK_INIT;
#define MODS_W_BEGIN AcquireSRWLockExclusive(&g_mods_lock)
#define MODS_W_END   ReleaseSRWLockExclusive(&g_mods_lock)
#define MODS_R_BEGIN AcquireSRWLockShared(&g_mods_lock)
#define MODS_R_END   ReleaseSRWLockShared(&g_mods_lock)
static void rules_joined(void);
static void match_joined(void);
static struct fhmod g_hmods[FHM_MAX];          /* the host's list, from the FHU link */
static volatile LONG g_hmods_n;
static volatile ULONGLONG g_hmods_at;          /* when it last came; 0 = never */
static HANDLE g_hmods_event;                   /* set when a host list arrives */
static volatile ULONGLONG g_mv_host_at;        /* move editor (moves.c): host's move edits came; 0 = none */
static volatile LONG g_mv_dirty = 1;           /* move editor: apply pass needed */
static uint32_t g_hmods_ip;

#define LINK_PEERS 32                  /* other PCs the mod link talks to (32 humans with fh_humans) */
/* met: last packet of its game. seen: the last one that wasn't only about the search for sessions (ports 62.. and 63..): in a VPN like Radmin there are also
 * strangers who only look for one, and a match alone against bots waited for an answer of theirs (feats of other heroes, placed objects; 2027-01-01) */
static volatile LONG g_frame_no, g_frame_ms;    /* the main thread's frames: counted at the end of each, its time (profile.c) */
static struct { volatile LONG ip; volatile ULONGLONG seen, met; } g_peers[LINK_PEERS];
static volatile LONG g_peer_new;
static void link_peer_seen(const struct sockaddr *sa) {
    if (!sa || sa->sa_family != AF_INET) return;
    const struct sockaddr_in *in = (const struct sockaddr_in *)sa;
    uint32_t ip = ntohl(in->sin_addr.s_addr);
    if (!ip || (ip >> 24) == 127 || ntohs(in->sin_port) == g_link_own || ntohs(in->sin_port) == g_link_peer) return;
    ULONGLONG now = GetTickCount64();
    int free_i = -1, old_i = 0, search = ntohs(in->sin_port) / 100 == 62 || ntohs(in->sin_port) / 100 == 63;
    for (int i = 0; i < LINK_PEERS; i++) {
        if ((uint32_t)g_peers[i].ip == ip) { g_peers[i].met = now; if (!search) g_peers[i].seen = now; return; }
        if (!g_peers[i].ip && free_i < 0) free_i = i;
        if (g_peers[i].met < g_peers[old_i].met) old_i = i;
    }
    int k = free_i >= 0 ? free_i : old_i;
    g_peers[k].ip = (LONG)ip;
    g_peers[k].met = now; g_peers[k].seen = search ? 0 : now;
    g_peer_new = 1;                   /* the link thread sends the modifier list right away */
}

/* fh_lan trace 1 (developer): every packet of the search for matches (ports 6200 and 6300), with its bytes */
static volatile LONG g_lan_search;
static void lan_search_trace(const char *dir, SOCKET s, const struct sockaddr *sa, const char *b, int len) {
    struct sockaddr_in me;
    int ml = sizeof(me);
    if (!g_lan_search || len <= 0 || !sa || sa->sa_family != AF_INET || getsockname(s, (struct sockaddr *)&me, &ml)) return;
    unsigned a = ntohs(me.sin_port), o = ntohs(((const struct sockaddr_in *)sa)->sin_port);
    if (a / 100 != 62 && a / 100 != 63 && o / 100 != 62 && o / 100 != 63) return;
    char h[2 * 260 + 1];
    int k = 0;
    for (int i = 0; i < len && i < 260; i++) k += snprintf(h + k, sizeof(h) - k, "%02x", (uint8_t)b[i]);
    conlog("~ lan search: %s, here %u, there %u, %d bytes %s", dir, a, o, len, h);
}
/* fh_lan lag <ms> [more] (developer): what the game sends to the other players leaves that much later, and up to `more` on top, in its order: two games on one PC as over a slow Wi-Fi */
#define LAG_N 2048
static volatile LONG g_lag, g_lag_more;
static struct lagged { ULONGLONG at; SOCKET s; int len, tolen; struct sockaddr_in to; char b[1500]; } *g_lagged;
static volatile LONG g_lagged_in, g_lagged_out;
static SRWLOCK g_lag_lock = SRWLOCK_INIT;
static DWORD WINAPI lag_thread(LPVOID u) {
    (void)u;
    for (;; Sleep(1))
        while (g_lagged_out != g_lagged_in && g_lagged[g_lagged_out % LAG_N].at <= GetTickCount64()) {
            struct lagged *q = &g_lagged[g_lagged_out % LAG_N];
            orig_sendto(q->s, q->b, q->len, 0, (struct sockaddr *)&q->to, q->tolen);
            InterlockedIncrement(&g_lagged_out);
        }
    return 0;
}
static int lag_send(SOCKET s, const char *buf, int len, const struct sockaddr *to, int tolen) {      /* 1 = it goes later */
    unsigned port = to && to->sa_family == AF_INET && tolen >= (int)sizeof(struct sockaddr_in) ? ntohs(((const struct sockaddr_in *)to)->sin_port) : 0;
    if (port < 3074 || port > 3090 || len <= 0 || len > 1500 || !g_lagged) return 0;
    static ULONGLONG last;
    AcquireSRWLockExclusive(&g_lag_lock);
    int ok = g_lagged_in - g_lagged_out < LAG_N;
    if (ok) {
        struct lagged *q = &g_lagged[g_lagged_in % LAG_N];
        ULONGLONG at = GetTickCount64() + g_lag + (g_lag_more > 0 ? rand() % (g_lag_more + 1) : 0);
        last = q->at = at > last ? at : last;
        q->s = s; q->len = len; q->tolen = sizeof(q->to); memcpy(&q->to, to, sizeof(q->to)); memcpy(q->b, buf, len);
        InterlockedIncrement(&g_lagged_in);
    }
    ReleaseSRWLockExclusive(&g_lag_lock);
    return ok;
}
static void lag_set(int ms, int more) {
    if (ms > 0 && !g_lagged && (g_lagged = calloc(LAG_N, sizeof(*g_lagged)))) CloseHandle(CreateThread(NULL, 0, lag_thread, NULL, 0, NULL));
    InterlockedExchange(&g_lag_more, more); InterlockedExchange(&g_lag, ms);
}
static int WSAAPI hooked_sendto(SOCKET s, const char *buf, int len, int flags, const struct sockaddr *to, int tolen) {
    if ((g_lag || g_lagged_in != g_lagged_out) && lag_send(s, buf, len, to, tolen)) return len;
    if (g_lan_search) lan_search_trace("out", s, to, buf, len);
    int r = orig_sendto(s, buf, len, flags, to, tolen);
    lan_trace(r == SOCKET_ERROR ? "send FAILED" : "send", &g_lan_sent, s, to, len);
    return r;
}

static int lobby_search(const struct sockaddr *from);      /* closelobby.c */
static void lobby_left(void);
static volatile int g_lobby_host;              /* closelobby.c: this PC hosts a session now */
static int WSAAPI hooked_recvfrom(SOCKET s, char *buf, int len, int flags, struct sockaddr *from, int *fromlen) {
    int r = orig_recvfrom(s, buf, len, flags, from, fromlen);
    if (r > 0 && lobby_search(from)) memset(buf, 0, (size_t)r);      /* (emptied: the game can't read it and gives no answer) */
    if (r > 0) { if (g_lan_search) lan_search_trace("in", s, from, buf, r); lan_trace("recv", &g_lan_recv, s, from, r); link_peer_seen(from); }
    return r;
}

/* Two games on one PC (FHU_LINK): the search for matches goes out from port 6300, which the first game keeps for itself, so the second one gets
 * the next port (the answer comes to the port that asked). */
static int (WSAAPI *orig_bind)(SOCKET, const struct sockaddr *, int);
static int WSAAPI hooked_bind(SOCKET s, const struct sockaddr *a, int len) {
    struct sockaddr_in in;
    int r = orig_bind(s, a, len);
    if (r == 0 || !a || a->sa_family != AF_INET || len < (int)sizeof(in) || ((const struct sockaddr_in *)a)->sin_port != htons(6300)) return r;
    memcpy(&in, a, sizeof(in));
    in.sin_port = htons(6301);
    r = orig_bind(s, (struct sockaddr *)&in, sizeof(in));
    conlog("~ lan: port 6300 is taken, searching from 6301: %s", r == 0 ? "yes" : "no");
    return r;
}

/* Replace an ordinal import of WS2_32.dll in the game's IAT. */
static int hook_ws2_ordinal(HMODULE game, WORD ordinal, void *hook, void **orig) {
    uint8_t *b = (uint8_t *)game;
    PIMAGE_NT_HEADERS nt = (PIMAGE_NT_HEADERS)(b + ((PIMAGE_DOS_HEADER)b)->e_lfanew);
    PIMAGE_IMPORT_DESCRIPTOR imp = (PIMAGE_IMPORT_DESCRIPTOR)(b + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for (; imp->Name; imp++) {
        if (_stricmp((const char *)(b + imp->Name), "WS2_32.dll") != 0) continue;
        PIMAGE_THUNK_DATA ot = (PIMAGE_THUNK_DATA)(b + imp->OriginalFirstThunk);
        PIMAGE_THUNK_DATA th = (PIMAGE_THUNK_DATA)(b + imp->FirstThunk);
        for (; ot->u1.AddressOfData; ot++, th++) {
            if (!(ot->u1.Ordinal & IMAGE_ORDINAL_FLAG64) || (WORD)(ot->u1.Ordinal & 0xFFFF) != ordinal) continue;
            *orig = (void *)th->u1.Function;
            DWORD old;
            VirtualProtect(&th->u1.Function, sizeof(void *), PAGE_READWRITE, &old);
            th->u1.Function = (ULONGLONG)hook;
            VirtualProtect(&th->u1.Function, sizeof(void *), old, &old);
            patch_log("IAT hooked: WS2_32.dll ordinal %u\n", ordinal);
            return 1;
        }
    }
    return 0;
}

static int WSAAPI hooked_WSAIoctl(SOCKET s, DWORD code, LPVOID in, DWORD inlen, LPVOID out, DWORD outlen,
                                  LPDWORD ret, LPWSAOVERLAPPED ov, LPWSAOVERLAPPED_COMPLETION_ROUTINE cr) {
    int r = orig_WSAIoctl(s, code, in, inlen, out, outlen, ret, ov, cr);
    if (r == 0 && !ov && code == SIO_ADDRESS_LIST_QUERY && out) {
        SOCKET_ADDRESS_LIST *l = (SOCKET_ADDRESS_LIST *)out;
        int n = 0;
        for (int i = 0; i < l->iAddressCount; i++) {
            SOCKADDR *sa = l->Address[i].lpSockaddr;
            if (sa && sa->sa_family == AF_INET &&
                (g_nonet_test || lan_sockaddr_drop(ntohl(((struct sockaddr_in *)sa)->sin_addr.s_addr))))
                continue;
            l->Address[n++] = l->Address[i];
        }
        if (n != l->iAddressCount) conlog("~ lan: WSAIoctl address list %d -> %d", l->iAddressCount, n);
        l->iAddressCount = n;
    }
    return r;
}

static DWORD (WINAPI *orig_XInputGetState)(DWORD, void *);
int overlay_mode(void);
/* fh_pad (developer, flowcmd.c): a controller made up by the DLL, for tests. Unlike fh_input, which works inside the fight of this PC only, it is
 * the player's own input: in a LAN match the other PCs get it as well. */
static struct { volatile LONG on, asked, held; volatile ULONGLONG until; uint8_t pad[12]; } g_vpad;      /* asked: how often the game read it, held: while something was pressed */
static DWORD WINAPI hk_XInputGetState(DWORD i, void *st) {     /* XINPUT_STATE: packet number, then the 12-byte XINPUT_GAMEPAD */
    DWORD r = orig_XInputGetState(i, st);
    if (g_vpad.on && i == 0 && st) {
        r = 0;
        InterlockedIncrement(&g_vpad.asked);
        *(DWORD *)st = GetTickCount();
        memset((uint8_t *)st + 4, 0, 12);
        if (GetTickCount64() < g_vpad.until) { memcpy((uint8_t *)st + 4, g_vpad.pad, 12); InterlockedIncrement(&g_vpad.held); }
    }
    if (r == 0 && st && overlay_mode()) memset((uint8_t *)st + 4, 0, 12);
    return r;
}
static DWORD (WINAPI *orig_XInputGetCapabilities)(DWORD, DWORD, void *);
static DWORD WINAPI hk_XInputGetCapabilities(DWORD i, DWORD flags, void *caps) {      /* the game takes a controller only when this one answers too (FUN_14069f86c) */
    DWORD r = orig_XInputGetCapabilities(i, flags, caps);
    if (r == 0 || !g_vpad.on || i != 0 || !caps) return r;
    memset(caps, 0xFF, 20);                        /* XINPUT_CAPABILITIES: everything a gamepad has */
    ((uint8_t *)caps)[0] = 1; ((uint8_t *)caps)[1] = 1; ((WORD *)caps)[1] = 0;      /* type and subtype gamepad, no flags */
    return 0;
}
/* Hook a function in the IAT of a given module */
static int hook_iat(HMODULE target_mod, const char *dll_name,
                    const char *func_name, void *hook_func, void **orig_func) {
    uint8_t *base = (uint8_t *)target_mod;
    PIMAGE_DOS_HEADER dos = (PIMAGE_DOS_HEADER)base;
    PIMAGE_NT_HEADERS nt = (PIMAGE_NT_HEADERS)(base + dos->e_lfanew);
    
    DWORD import_rva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (!import_rva) return 0;
    
    PIMAGE_IMPORT_DESCRIPTOR imp = (PIMAGE_IMPORT_DESCRIPTOR)(base + import_rva);
    
    for (; imp->Name; imp++) {
        const char *name = (const char *)(base + imp->Name);
        if (_stricmp(name, dll_name) != 0) continue;
        
        PIMAGE_THUNK_DATA orig_thunk = (PIMAGE_THUNK_DATA)(base + imp->OriginalFirstThunk);
        PIMAGE_THUNK_DATA thunk = (PIMAGE_THUNK_DATA)(base + imp->FirstThunk);
        
        for (; orig_thunk->u1.AddressOfData; orig_thunk++, thunk++) {
            if (orig_thunk->u1.Ordinal & IMAGE_ORDINAL_FLAG64) continue; /* skip ordinal imports */
            
            PIMAGE_IMPORT_BY_NAME import_name = (PIMAGE_IMPORT_BY_NAME)(base + orig_thunk->u1.AddressOfData);
            if (strcmp(import_name->Name, func_name) == 0) {
                /* Found it! Save original and overwrite */
                *orig_func = (void *)thunk->u1.Function;
                
                DWORD old;
                VirtualProtect(&thunk->u1.Function, sizeof(void*), PAGE_READWRITE, &old);
                thunk->u1.Function = (ULONGLONG)hook_func;
                VirtualProtect(&thunk->u1.Function, sizeof(void*), old, &old);
                
                patch_log("IAT hooked: %s!%s at %p -> %p (orig %p)\n",
                          dll_name, func_name, &thunk->u1.Function, hook_func, *orig_func);
                return 1;
            }
        }
    }
    return 0;
}

#include "fhswitch.h"                           /* 1 / 0 in commands (on / off too) */
#include "nonet.c"

/* Helper: write bytes to a code region */
static int mem_patch(void *addr, const void *data, size_t len) {
    DWORD old;
    if (!VirtualProtect(addr, len, PAGE_EXECUTE_READWRITE, &old)) return 0;
    memcpy(addr, data, len);
    VirtualProtect(addr, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), addr, len);
    return 1;
}

/* Patch up to 8 bytes with a single locked write so a game thread executing
 * the target never sees a half-written instruction. Target must not cross a
 * 64-byte cache line. */
static int mem_patch_atomic(void *addr, const void *data, size_t len) {
    if (len > 8 || ((uintptr_t)addr & 63) > 56) return mem_patch(addr, data, len);
    DWORD old;
    if (!VirtualProtect(addr, 8, PAGE_EXECUTE_READWRITE, &old)) return 0;
    uint64_t v = *(volatile uint64_t *)addr;
    memcpy(&v, data, len);
    InterlockedExchange64((volatile LONG64 *)addr, (LONG64)v);
    VirtualProtect(addr, 8, old, &old);
    FlushInstructionCache(GetCurrentProcess(), addr, 8);
    return 1;
}

static void *alloc_near(void *target, size_t size) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    uintptr_t gran = si.dwAllocationGranularity;
    uintptr_t t = (uintptr_t)target & ~(gran - 1);
    for (uintptr_t d = gran; d < 0x7FF00000; d += gran) {
        void *p = VirtualAlloc((void *)(t - d), size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (p) return p;
        p = VirtualAlloc((void *)(t + d), size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (p) return p;
    }
    return NULL;
}

/* ---- SetErrorResult logging detour (diagnostic only, no behavior change) -- */
typedef void *(*pfn_SetErrorResult)(void *res, int type, int code, const char *msg);
static pfn_SetErrorResult orig_SetErrorResult = NULL;
static uint8_t *g_game_base = NULL;
static CRITICAL_SECTION g_err_lock;

#define MAX_SEEN_ERRORS 512
static struct { uint32_t msg_hash; void *caller; int code; } g_seen_errors[MAX_SEEN_ERRORS];
static int g_seen_count = 0;

static uint32_t hash_str(const char *s, int max) {
    uint32_t h = 2166136261u;
    for (int i = 0; s && s[i] && i < max; i++) { h ^= (uint8_t)s[i]; h *= 16777619u; }
    return h;
}

static void *hook_SetErrorResult(void *res, int type, int code, const char *msg) {
    void *caller = __builtin_return_address(0);
    uint32_t h = hash_str(msg, 120);
    int is_new = 1;
    EnterCriticalSection(&g_err_lock);
    for (int i = 0; i < g_seen_count; i++) {
        if (g_seen_errors[i].msg_hash == h && g_seen_errors[i].caller == caller &&
            g_seen_errors[i].code == code) { is_new = 0; break; }
    }
    if (is_new && g_seen_count < MAX_SEEN_ERRORS) {
        g_seen_errors[g_seen_count].msg_hash = h;
        g_seen_errors[g_seen_count].caller = caller;
        g_seen_errors[g_seen_count].code = code;
        g_seen_count++;
    }
    LeaveCriticalSection(&g_err_lock);
    if (is_new) {
        patch_log("ERR [%d-%08X] caller=0x%llX \"%.120s\"\n", type, code,
                  (unsigned long long)((uint8_t *)caller - g_game_base + 0x140000000ULL),
                  msg ? msg : "(null)");
    }
    return orig_SetErrorResult(res, type, code, msg);
}

/* Detour a function whose first `n` bytes (n >= 5) are complete,
 * position-independent instructions (verified against `expect`). Only the
 * first 5 bytes are rewritten; the rest become dead code. Returns a
 * trampoline that runs the original function, or NULL on failure. */
static void conlog(const char *fmt, ...);
/* first: where the way to the original goes. It has to be there before the hook is: other threads run the game's code meanwhile, and one that came into a hook without it called address 0 (the loader in hook_ObjectOf, with the
 * first object of a match, 12-28) */
static void *install_detour_to(void **first, uint8_t *target, const uint8_t *expect, size_t n, void *hook, const char *name) {
    if (n < 5 || n > 16 || memcmp(target, expect, n) != 0) {
        patch_log("HOOK %s SKIPPED: unexpected bytes\n", name);
        conlog("! hook %s left out: the code there is another one", name);
        return NULL;
    }
    uint8_t *stub = alloc_near(target, 0x1000);
    if (!stub) { patch_log("HOOK %s FAILED: no near memory\n", name); return NULL; }

    /* stub+0: JMP [rip+0] -> hook */
    stub[0] = 0xFF; stub[1] = 0x25; memset(stub + 2, 0, 4);
    uintptr_t hook_addr = (uintptr_t)hook;
    memcpy(stub + 6, &hook_addr, 8);

    /* stub+32: original n bytes + JMP [rip+0] -> target+n */
    uint8_t *tramp = stub + 32;
    memcpy(tramp, target, n);
    tramp[n] = 0xFF; tramp[n + 1] = 0x25; memset(tramp + n + 2, 0, 4);
    uintptr_t back = (uintptr_t)(target + n);
    memcpy(tramp + n + 6, &back, 8);
    FlushInstructionCache(GetCurrentProcess(), stub, 64);

    /* target: JMP rel32 stub */
    uint8_t patch[5];
    int32_t rel = (int32_t)((intptr_t)stub - (intptr_t)(target + 5));
    patch[0] = 0xE9;
    memcpy(patch + 1, &rel, 4);
    if (first) { *(void *volatile *)first = tramp; MemoryBarrier(); }
    if (!mem_patch_atomic(target, patch, 5)) {
        patch_log("HOOK %s FAILED: write\n", name);
        if (first) *(void *volatile *)first = NULL;
        return NULL;
    }
    patch_log("HOOK %s installed (stub %p)\n", name, stub);
    return tramp;
}
static void *install_detour(uint8_t *target, const uint8_t *expect, size_t n, void *hook, const char *name) { return install_detour_to(NULL, target, expect, n, hook, name); }

static int install_seterror_hook(uint8_t *base) {
    static const uint8_t expect[] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20 };
    orig_SetErrorResult = (pfn_SetErrorResult)install_detour_to((void **)&orig_SetErrorResult,
        base + 0x0065E904, expect, sizeof(expect), (void *)hook_SetErrorResult, "SetErrorResult");
    return orig_SetErrorResult != NULL;
}

/* ---- GetStormFacade logging detour --------------------------------------- */
typedef void *(*pfn_GetStormFacade)(void);
static pfn_GetStormFacade orig_GetStormFacade = NULL;
static void *volatile g_last_facade = (void *)1;

static void *hook_GetStormFacade(void) {
    void *r = orig_GetStormFacade();
    if (r != g_last_facade) {
        g_last_facade = r;
        void *caller = __builtin_return_address(0);
        patch_log("GetStormFacade -> %p (caller=0x%llX)\n", r,
                  (unsigned long long)((uint8_t *)caller - g_game_base + 0x140000000ULL));
    }
    return r;
}

/* ---- Start Storm when sign-in completes at OfflineReady ------------------ */
typedef void (*pfn_AuthState)(void *authflow);
static pfn_AuthState orig_OfflineReadyEnter = NULL;
static pfn_AuthState g_StormEngineEnter = NULL;

/* After the (patched) OfflineReady enter completes sign-in, run the
 * AuthFlow's own State_StormEngine enter handler, which creates a startup
 * context and calls StormFacade::StartupStormEngine. This is what the
 * server role does at this point in its flow. */
static void *volatile g_authflow = NULL;

/* Event bus used by AuthFlowService notifications. */
typedef void (*pfn_PostEvent)(void *bus, void *event);
typedef void (*pfn_EventDtor)(void *event);
static pfn_PostEvent g_PostEvent = NULL;
static pfn_EventDtor g_EventDtor = NULL;
static void **g_EventBusPtr = NULL;
static void *g_UbiReadyEventVtbl = NULL;
static void *g_BaseEventVtbl = NULL;

/* The GameflowService sits in State_SystemNotification until it receives
 * event 0x967e93d6 (AuthFlowEnteredUbiservicesReady), posted by the
 * State_UbiServicesReady enter handler FUN_1409ee2ac, which then moves it to
 * State_Online_Unrestricted. Offline that state is never reached, so post the
 * same event the same way: {vtable, userId} on the stack. */
static void post_ubiservices_ready(void *authflow) {
    struct { void *vtbl; uint32_t user; uint32_t pad; uint64_t extra[2]; } ev;
    memset(&ev, 0, sizeof(ev));
    ev.vtbl = g_UbiReadyEventVtbl;
    ev.user = *(uint32_t *)((uint8_t *)authflow + 0x210);
    g_PostEvent(*g_EventBusPtr, &ev);
    ev.vtbl = g_BaseEventVtbl;
    g_EventDtor(&ev);
    patch_log("Posted AuthFlowEnteredUbiservicesReady (user=%u)\n", (unsigned)*(uint32_t *)((uint8_t *)authflow + 0x210));
}

static void hook_OfflineReadyEnter(void *authflow) {
    orig_OfflineReadyEnter(authflow);
    g_authflow = authflow;
    patch_log("OfflineReady entered: starting Storm engine (authflow=%p)\n", authflow);
    g_StormEngineEnter(authflow);
    patch_log("Storm engine startup requested\n");
    if (g_PostEvent && *g_EventBusPtr)
        post_ubiservices_ready(authflow);
}

/* ---- GroupService "is joining group" -------------------------------------- */
typedef char (*pfn_IsJoiningGroup)(void *groupsvc);
static pfn_IsJoiningGroup orig_IsJoiningGroup = NULL;
static volatile LONG g_last_joining = -1;

/* FUN_140d3ed8c returns true while the GroupService's active-state list
 * (+0xe0) contains state 4 (joining). Always report "not joining"; log
 * changes of the real value. */
static char hook_IsJoiningGroup(void *svc) {
    char r = orig_IsJoiningGroup(svc);
    if (InterlockedExchange(&g_last_joining, r) != r)
        patch_log("IsJoiningGroup(original) -> %d (forcing 0)\n", r);
    return 0;
}

/* ---- Control channel: file-queued console commands ----------------------
 * A thread watches <gamedir>\fh_cmd.txt; each line is queued and executed on
 * the console's own per-frame update (FUN_1406cf1c0) under the console lock,
 * exactly like a typed command. Everything the console prints is mirrored to
 * <gamedir>\fh_console.log. Lines starting with '!' are handled here. */
typedef void (*pfn_ConsoleUpdate)(void *console);
typedef void (*pfn_ConsoleAddLine)(void *console, const char *text, unsigned *color);
/* FUN_1406d3664(console, const char *line): parses and runs one line. */
typedef char (*pfn_ConsoleExec)(void *console, const char *line);

static pfn_ConsoleUpdate orig_ConsoleUpdate = NULL;
static pfn_ConsoleAddLine orig_ConsoleAddLine = NULL;
static pfn_ConsoleExec g_ConsoleExec = NULL;

static FILE *g_conlog = NULL;
static CRITICAL_SECTION g_conlog_lock;
static CRITICAL_SECTION g_cmd_lock;
#define CMDQ_SIZE 64
#define CMD_LEN 512
static char g_cmdq[CMDQ_SIZE][CMD_LEN];
static int g_cmd_head = 0, g_cmd_tail = 0;
static char g_cmd_path[MAX_PATH], g_cmd_taken[MAX_PATH];

static void conlog(const char *fmt, ...) {
    if (!g_conlog) return;
    if (fmt[0] == '~' && !g_set_diag) return;   /* diagnostics off (offline.ini) */
    char st[40];
    log_stamp(st, sizeof(st));
    va_list ap;
    va_start(ap, fmt);
    EnterCriticalSection(&g_conlog_lock);
    fprintf(g_conlog, "%s ", st);
    vfprintf(g_conlog, fmt, ap);
    fputc('\n', g_conlog);
    fflush(g_conlog);
    LeaveCriticalSection(&g_conlog_lock);
    va_end(ap);
}

/* Readable from p to p+n. An object can span several memory regions (same
 * allocation, separately committed parts), so every region it covers is
 * checked; usually that is one VirtualQuery. */
static int rd_ok(const void *p, size_t n) {
    const uint8_t *a = (const uint8_t *)p, *end = a + (n ? n : 1);
    if ((uintptr_t)p < 0x10000 || end < a) return 0;
    while (a < end) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery(a, &mbi, sizeof(mbi))) return 0;
        if (mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return 0;
        a = (const uint8_t *)mbi.BaseAddress + mbi.RegionSize;
    }
    return 1;
}

/* MSVC x64 RTTI: vtbl[-1] -> CompleteObjectLocator; +0xC = TypeDescriptor RVA;
 * TypeDescriptor+0x10 = decorated name (".?AVFoo@@"). */
static const char *rtti_name(const void *obj, char *buf, size_t cap) {
    snprintf(buf, cap, "?");
    if (!rd_ok(obj, 8)) return buf;
    const uint8_t *vtbl = *(const uint8_t *const *)obj;
    if (!rd_ok(vtbl - 8, 8)) return buf;
    const uint8_t *col = *(const uint8_t *const *)(vtbl - 8);
    if (!rd_ok(col, 0x18) || *(const uint32_t *)col != 1) {
        snprintf(buf, cap, "vtbl 0x%llX", (unsigned long long)(vtbl - g_game_base) + 0x140000000ULL);
        return buf;
    }
    const char *name = (const char *)g_game_base + *(const uint32_t *)(col + 0xC) + 0x10;
    if (rd_ok(name, 4)) snprintf(buf, cap, "%.120s", name);
    return buf;
}

/* Flow-FSM message: { u32 id; const char *name @+8 }. Flow state node:
 * name pointer at +0x80. */
static const char *flow_name(const uint8_t *p, size_t off) {
    const char *n = rd_ok(p + off, 8) ? *(const char *const *)(p + off) : NULL;
    return rd_ok(n, 1) ? n : "?";
}

/* FUN_140d11c30(msg, arg): delivers a flow message to the active states;
 * returns 1 if one took it. Logged with the caller to find who posts what. */
typedef char (*pfn_FlowPost)(void *msg, void *arg);
static pfn_FlowPost orig_FlowPost = NULL;

/* Prologue fix: offline there is no FactionPrologueMissionData, so the
 * StartPrologue handler (FUN_140d1c954) posts TrialComplete in the same
 * call as StartPrologue, before the FSM has entered PrologueMission>Loading;
 * nobody takes it and the flow waits forever behind the war map. Re-post it
 * a few frames later, then QuitToMainMenu (taken by FirstFlow) to land on
 * MainFlow > LandingPage. Driven from hook_ConsoleUpdate (main thread). */
static volatile LONG g_prologue_fix_frames = 0;
static int g_prologue_fix_stage = 0;

/* Character-selection skip (campaign lobby): offline the lobby hero never
 * spawns, so the player can't confirm a look and GameplaySession waits in
 * 'Character Selection' forever. The lobby slot logic still registers the
 * mission's hero after a ~10 s timer; skipping before that fails with
 * 6-133 "No character selected". So once the session enters Character
 * Selection (seen in the engine log), wait 15 s, then NOP the JNZ after
 * CMP byte [rbx+0x25c],0 in FUN_140bb86f4 to take the "Character selection
 * skipped" path, and restore it as soon as that path runs. */
#define CHARSEL_JNZ_RVA 0x00BB872B
static volatile ULONGLONG g_charsel_deadline = 0;
static volatile LONG g_charsel_patched = 0;

static void charsel_set_skip(int on) {
    static const uint8_t orig[] = { 0x75, 0x47 }, nops[] = { 0x90, 0x90 };
    uint8_t *p = g_game_base + CHARSEL_JNZ_RVA;
    if (memcmp(p, on ? orig : nops, 2) != 0) return;
    if (mem_patch_atomic(p, on ? nops : orig, 2)) {
        InterlockedExchange(&g_charsel_patched, on);
        conlog("! charsel skip %s", on ? "armed" : "restored");
    }
}

/* Backing out of a mode page to the main menu (see menu_gap_tick). */
static volatile ULONGLONG g_worldmap_back_at;
/* Backing out of any page opened from a Play submenu (Story, Arcade, Duel, Team, Custom Match, ...)
 * leaves no menu page open offline: the empty map. Menu pages each hold a level-7 input lock
 * (player 0: 1 with no page, 2 with one), so the fix watches for a page close that leaves the
 * count at 1 with nothing pushed back, while the world map shows the main menu, and then reopens
 * the Play submenu that was open (see menu_gap_tick). */
static volatile LONG g_last_submenu;            /* 1 singleplayer, 2 multiplayer (last opened) */
static volatile ULONGLONG g_page_close_at;      /* last page close (Back / WorldMapBack / Close...) */
static volatile ULONGLONG g_menu_gap_at;        /* no menu page left open since then (0 = not) */
static volatile LONG g_wmm_main;                /* world map in its main-menu state */
/* "Quit to multiplayer menu" in a match posts PlayMenuMultiplayer while the session is still
 * shutting down, before the main menu exists; offline nothing opens it once the main menu has
 * loaded (MainFlow isn't taken), so again no page. A submenu asked for while the map isn't on
 * its main menu is kept here and opened when it gets there with no page open. */
static volatile LONG g_landing_request;         /* 1 singleplayer, 2 multiplayer, 0 none */
static volatile ULONGLONG g_landing_request_at;
static volatile ULONGLONG g_landed_at;          /* world map entered its main-menu state */
/* Emblem pages open (first-time EmblemSelect, menu OpenEmblemEditorMenu);
 * see emblem_autoselect_tick. */
static volatile LONG g_emblem_ui;
/* gear_equip.json is waiting to be applied live: done when the Heroes menu
 * closes (CloseBarrack), where reloading the loadouts is safe. */
static volatile LONG g_gear_equip_pending;
static volatile ULONGLONG g_gear_equip_due;
static volatile int g_gear_remove_idx = -1;   /* hero whose generated pieces go at the same moment */

static void props_gone(void);                  /* props.c */
static void dl_world_gone(int ms);
static char hook_FlowPost(void *msg, void *arg) {
    uint8_t *ra = (uint8_t *)__builtin_return_address(0);
    /* before the original: the state change it causes may happen inside it */
    if (strcmp(flow_name(msg, 8), "EnterSession") == 0 && GetTickCount64() - g_sess_start_at > 3000) {
        g_link_role = 2;                    /* joined someone's session: use the host's modifier list */
        MODS_W_BEGIN;
        g_hmods_at = 0;
        g_hmods_n = 0;
        MODS_W_END;
        g_mv_host_at = 0;                   /* and the old host's move edits */
        g_mv_dirty = 1;
        conlog("~ link: joined a session, waiting for the host's modifier list");
        match_joined();                          /* matchno.c */
        rules_joined();                          /* rules.c */
    }
    if (strcmp(flow_name(msg, 8), "WorldMapBack") == 0)
        g_worldmap_back_at = GetTickCount64();
    char taken = orig_FlowPost(msg, arg);
    {
        const char *fn = flow_name(msg, 8);
        if (!strcmp(fn, "ExitSession") || !strcmp(fn, "SessionD_ExitSession")) g_snd_match_at = 0;   /* left while loading too */
        /* the map is gone: dataload.c, props.c. EngineStopped doesn't come on every way out: a match of the CREATE MATCH page is left with ExitSession only, and what was loaded for it is
         * let go when the next session begins, the old map is long gone then */
        static int left;
        if (!strcmp(fn, "EngineStopped")) { left = 0; dl_world_gone(300); props_gone(); }
        if (!strcmp(fn, "ExitSession")) { left = 1; lobby_left(); }
        if (!strcmp(fn, "EnterSession") && left) { left = 0; conlog("~ the last match's map is going"); dl_world_gone(4000); }      /* (it goes behind the loading screen) */
        if (taken) {
            /* only a close as the LAST step counts: going forward (ArcadeMode, SoloPlayer,
             * PlayGameModeSelection, OpenCustomMatch, a submenu, ...) also closes the page it came
             * from, and must never be "repaired" */
            int is_close = !strcmp(fn, "Back") || !strcmp(fn, "WorldMapBack") || !strncmp(fn, "Close", 5);
            int sub = !strcmp(fn, "PlayMenuSingleplayer") ? 1 : !strcmp(fn, "PlayMenuMultiplayer") ? 2 : 0;
            if (sub) {
                InterlockedExchange(&g_last_submenu, sub);
                if (!g_wmm_main) {                  /* asked for before the main menu is there */
                    g_landing_request_at = GetTickCount64();
                    InterlockedExchange(&g_landing_request, sub);
                }
            }
            if (is_close) g_page_close_at = GetTickCount64();
            else { g_page_close_at = 0; g_menu_gap_at = 0; }
        }
        if (!strcmp(fn, "CloseBarrack") && g_gear_equip_pending) g_gear_equip_due = GetTickCount64() + 1500;
        if (!strcmp(fn, "EmblemSelect") || !strcmp(fn, "OpenEmblemEditorMenu")) InterlockedExchange(&g_emblem_ui, 1);
        else if ((!strcmp(fn, "CloseEmblemEditorMenu") || !strcmp(fn, "StartPrologue")) && g_emblem_ui == 1)
            InterlockedExchange(&g_emblem_ui, (LONG)(GetTickCount() | 2)); /* closed at (time), grace 3 s */
    }
    if (!taken && ra == g_game_base + 0x00D1BB48 && strcmp(flow_name(msg, 8), "TrialComplete") == 0) {
        g_prologue_fix_stage = 1;
        InterlockedExchange(&g_prologue_fix_frames, 30);
    }
    fhu_post(FHU_EV_FLOW, taken, 0, 0, flow_name(msg, 8), NULL, 0);
    static LONG count = 0;
    if (InterlockedIncrement(&count) <= 5000)
        conlog("~ flowmsg %.60s taken=%d from 0x%llX", flow_name(msg, 8), taken,
               (unsigned long long)(ra - g_game_base) + 0x140000000ULL);
    return taken;
}

/* ---- DirectInput monitor ------------------------------------------------
 * Gameplay keyboard/mouse input goes through DirectInput 8 (merged into a
 * virtual gamepad by Gear::GamePadKeyboard/GamePadMouse). To find why it
 * dies after key spam, hook the shared IDirectInputDevice8W vtable (found
 * by creating our own keyboard/mouse devices) and log every change of a
 * device's result code per method. `!di` prints the per-device table. */
enum { DI_ACQ, DI_UNACQ, DI_STATE, DI_DATA, DI_COOP, DI_POLL, DI_NMETH };
static const char *const di_meth_name[DI_NMETH] = { "Acquire", "Unacquire", "GetDeviceState",
                                                    "GetDeviceData", "SetCooperativeLevel", "Poll" };
static const int di_meth_slot[DI_NMETH] = { 7, 8, 9, 10, 13, 25 };
typedef struct {
    void *dev;
    unsigned calls[DI_NMETH];
    HRESULT last[DI_NMETH];
    unsigned data_items, data_max, overflows;
    DWORD state_cb;          /* buffer size passed to GetDeviceState (256 = keyboard) */
    uint8_t *state_caller;   /* return address of the game's GetDeviceState call */
    unsigned active_samples; /* GetDeviceState results with a key down / mouse activity */
    DWORD last_active_tick;
    uint8_t last_keys[4];    /* first few DIK codes seen down in the last active sample */
    int kind;                /* 0 not asked yet, 1 mouse, 2 other (GetCapabilities dwDevType) */
} di_stat;
static di_stat g_di[16];
static CRITICAL_SECTION g_di_lock;
static void *g_di_orig[DI_NMETH];

static void di_record(void *dev, int m, HRESULT hr, unsigned items) {
    EnterCriticalSection(&g_di_lock);
    di_stat *s = NULL;
    for (int i = 0; i < 16 && !s; i++)
        if (g_di[i].dev == dev) s = &g_di[i];
    for (int i = 0; i < 16 && !s; i++)
        if (!g_di[i].dev) {
            s = &g_di[i];
            s->dev = dev;
            for (int k = 0; k < DI_NMETH; k++) s->last[k] = 0x7FFFFFFF;
        }
    if (s) {
        s->calls[m]++;
        if (m == DI_DATA) {
            s->data_items += items;
            if (items > s->data_max) s->data_max = items;
            if (hr == 1) s->overflows++; /* DI_BUFFEROVERFLOW */
        }
        if (s->last[m] != hr) {
            conlog("~ di dev=%p %s hr=0x%08lX (was 0x%08lX) call#%u", dev, di_meth_name[m],
                   (unsigned long)hr, (unsigned long)s->last[m], s->calls[m]);
            s->last[m] = hr;
        }
    }
    LeaveCriticalSection(&g_di_lock);
}

/* overlay.cpp (ImGui overlay) */
int overlay_install(void);
void overlay_set_mode(int mode);
int overlay_mode(void);
void overlay_open_tool_top(int page);  /* overlay_tool.inc: a page of the in-game tool, from its top */
void overlay_mouse_move(int dx, int dy, int wheel);
void overlay_mouse_button(int button, int down);

/* In a match the game takes the mouse exclusively (SetCooperativeLevel flags 0x5), so Windows
 * sends no mouse messages and the cursor stands still. While the overlay is open the mouse's
 * own DirectInput readings (which the game then gets blanked) drive the overlay's cursor. */
static int di_is_mouse(void *d) {
    int kind = 0;
    EnterCriticalSection(&g_di_lock);
    for (int i = 0; i < 16; i++) if (g_di[i].dev == d) { kind = g_di[i].kind; break; }
    LeaveCriticalSection(&g_di_lock);
    if (kind) return kind == 1;
    struct { DWORD dwSize, dwFlags, dwDevType, a, b, c, e, f, g, h, k; } caps;     /* DIDEVCAPS */
    memset(&caps, 0, sizeof(caps));
    caps.dwSize = sizeof(caps);
    typedef HRESULT (WINAPI *pfn_caps)(void *, void *);
    HRESULT hr = ((pfn_caps)((*(void ***)d)[3]))(d, &caps);                    /* GetCapabilities */
    kind = (hr == 0 && (caps.dwDevType & 0xFF) == 0x12) ? 1 : 2;               /* DI8DEVTYPE_MOUSE */
    EnterCriticalSection(&g_di_lock);
    for (int i = 0; i < 16; i++) if (g_di[i].dev == d) { g_di[i].kind = kind; break; }
    LeaveCriticalSection(&g_di_lock);
    return kind == 1;
}

typedef HRESULT (WINAPI *pfn_di0)(void *);
typedef HRESULT (WINAPI *pfn_di_state)(void *, DWORD, void *);
typedef HRESULT (WINAPI *pfn_di_data)(void *, DWORD, void *, DWORD *, DWORD);
typedef HRESULT (WINAPI *pfn_di_coop)(void *, HWND, DWORD);

/* While the overlay is open and the game holds the mouse exclusively (a fight), it is switched to shared (non-exclusive) mode, so
 * Windows moves the real cursor with the player's own pointer speed/acceleration; back to the
 * game's own mode when it closes. Done on the game's input thread, inside its GetDeviceState call. */
static int mods_in_match(void);        /* a match is running (modifier controller ticking) */
static void *volatile g_mouse_dev;
static HWND g_mouse_hwnd;
static DWORD g_mouse_flags;             /* what the game asked for last */
static volatile LONG g_mouse_shared;    /* 1 = we switched it to non-exclusive */
static volatile LONG g_mouse_game_acq;  /* the game's last call on the mouse was Acquire (it holds it) */
int fhx_mouse_shared(void) { return (int)g_mouse_shared; }
/* Options > Control Icon Display (0 Auto, 1 Xbox360, 2 PS4) as the game has it now: the options root (DAT_1442bba50, set in
 * FUN_140cef2c8) + 0x494 * 8 is what FUN_140cde428 fills; its IconOverride option is at + 0xDA * 8 (vtable 0x3348660, whose
 * load method FUN_140cdc4b8 reads "IconOverride"), the value at + 0xC. Checked in a running game 12-18 (2 after picking PS4).
 * options.ini gets it only later. -1 = not found. */
int fhx_icon_style(void) {
    uint8_t *root = *(uint8_t **)(g_game_base + 0x042BBA50), *o = root ? root + 0x494 * 8 + 0xDA * 8 : NULL;
    if (!rd_ok(o, 0x10) || *(uint8_t **)o != g_game_base + 0x03348660) return -1;
    int v = *(int *)(o + 0xC);
    return v >= 0 && v <= 2 ? v : -1;
}
/* The game holds the mouse to itself (in a fight: flags 0x5 and acquired; menus use 0x6). After a
 * match the game leaves the flags at 0x5 and unacquires the mouse, so acquisition and a running
 * match are checked too. This decides the overlay's cursor and mouse handling. */
int fhx_mouse_exclusive(void) { return g_mouse_dev && (g_mouse_flags & 1) && g_mouse_game_acq && mods_in_match(); }
/* he plays now: a match, no menu of the game and no console (the HUDs, api->fighting). A menu page holds input lock level 7 from the moment it
 * opens until it closes (2026-12-19, seen in the logs); the mouse is no good for this: the game changes it only twice a second, so up to
 * 0.5 s late. Dying, respawning and the console don't touch level 7. */
static int *volatile g_menu_lock;      /* its counter, hook_ILockPush / Pop */
int fhx_console_open(void);
/* the scoreboard is on the screen: UIScoreboardInGameWidget sets this byte when it comes (its slot 23) and clears it when it goes (25) */
int fhx_scoreboard(void) {
    uint8_t *o = *(uint8_t **)(g_game_base + 0x0436A488);
    static int was, n;
    int on = rd_ok(o, 0xB28) && o[0xB20] == 1;
    if (on != was) { was = on; if (n++ < 40) conlog(on ? "~ hud: hidden, the scoreboard" : "~ hud: the scoreboard is gone"); }
    return on;
}
int fhx_fighting(void) {
    static int was = -1;
    int *lock = g_menu_lock, menu = rd_ok(lock, 4) && *lock > 0, con = fhx_console_open() != 0, st = menu | con << 1;
    if (!mods_in_match()) return 0;
    if (st != was) { static int n; was = st; if (n++ < 200) conlog("~ hud: %s", menu ? "hidden, a game menu" : con ? "hidden, the console" : "shown"); }
    return !menu && !con;
}

static void di_mouse_mode(void *d) {
    int want = overlay_mode() && fhx_mouse_exclusive() && g_mouse_hwnd;
    if (want == (int)g_mouse_shared || d != g_mouse_dev) return;
    DWORD f = want ? ((g_mouse_flags & ~1u) | 2u) : g_mouse_flags;
    ((pfn_di0)g_di_orig[DI_UNACQ])(d);
    HRESULT hr = ((pfn_di_coop)g_di_orig[DI_COOP])(d, g_mouse_hwnd, f);
    HRESULT ha = g_mouse_game_acq ? ((pfn_di0)g_di_orig[DI_ACQ])(d) : 1;   /* only if the game holds it */
    InterlockedExchange(&g_mouse_shared, want);
    conlog("~ overlay: mouse %s (flags 0x%lX, hr 0x%08lX, acquire 0x%08lX)", want ? "shared with Windows" : "back to the game",
           (unsigned long)f, (unsigned long)hr, (unsigned long)ha);
}

static HRESULT WINAPI di_Acquire(void *d) {
    HRESULT hr = ((pfn_di0)g_di_orig[DI_ACQ])(d);
    if (d == g_mouse_dev && hr >= 0) InterlockedExchange(&g_mouse_game_acq, 1);
    di_record(d, DI_ACQ, hr, 0);
    return hr;
}
static HRESULT WINAPI di_Unacquire(void *d) {
    HRESULT hr = ((pfn_di0)g_di_orig[DI_UNACQ])(d);
    if (d == g_mouse_dev) {
        InterlockedExchange(&g_mouse_game_acq, 0);
        if (g_mouse_shared && g_mouse_hwnd) {     /* the game lets go while we had it shared: its own mode back */
            ((pfn_di_coop)g_di_orig[DI_COOP])(d, g_mouse_hwnd, g_mouse_flags);
            InterlockedExchange(&g_mouse_shared, 0);
            conlog("~ overlay: mouse back to the game (released by the game)");
        }
    }
    di_record(d, DI_UNACQ, hr, 0);
    return hr;
}
static HRESULT WINAPI di_Poll(void *d) {
    HRESULT hr = ((pfn_di0)g_di_orig[DI_POLL])(d); di_record(d, DI_POLL, hr, 0); return hr;
}
/* Keys that closed the overlay (Esc, Enter, a number) are still down at the game's next read: it would take them too (Esc opens its
 * pause menu). So keys held while the overlay was open stay hidden from the game until they are let go. */
static uint8_t g_kb_hide[256];
static int g_kb_was_open;
static void kb_after_overlay(uint8_t *k, int open) {
    if (open) {                                     /* remember what is down while the overlay has the keys */
        for (int i = 0; i < 256; i++) g_kb_hide[i] = (k[i] & 0x80) ? 1 : 0;
        g_kb_was_open = 1;
        return;
    }
    if (!g_kb_was_open) return;
    int any = 0;
    for (int i = 0; i < 256; i++) {
        if (!g_kb_hide[i]) continue;
        if (k[i] & 0x80) { k[i] = 0; any = 1; } else g_kb_hide[i] = 0;
    }
    if (!any) g_kb_was_open = 0;
}
static HRESULT WINAPI di_GetDeviceState(void *d, DWORD cb, void *p) {
    uint8_t *ra = (uint8_t *)__builtin_return_address(0);
    if (d == g_mouse_dev) di_mouse_mode(d);
    HRESULT hr = ((pfn_di_state)g_di_orig[DI_STATE])(d, cb, p);
    di_record(d, DI_STATE, hr, 0);
    if (hr == 0 && p && cb == 256) kb_after_overlay((uint8_t *)p, overlay_mode());
    if (hr == 0 && p && overlay_mode()) {                      /* the overlay has the input */
        if ((cb == 16 || cb == 20) && di_is_mouse(d)) {         /* DIMOUSESTATE(2) */
            const LONG *l = (const LONG *)p;
            const uint8_t *bt = (const uint8_t *)p + 12;
            overlay_mouse_move((int)l[0], (int)l[1], (int)l[2]);
            for (int i = 0; i < 3; i++) overlay_mouse_button(i, (bt[i] & 0x80) != 0);   /* repeats are dropped there */
        }
        memset(p, 0, cb);
    }
    if (hr == 0 && p) {
        const uint8_t *b = (const uint8_t *)p;
        int active = 0;
        uint8_t keys[4] = { 0, 0, 0, 0 };
        if (cb == 256) { /* keyboard: DIK_* byte array, high bit = down */
            for (int i = 0, n = 0; i < 256; i++)
                if (b[i] & 0x80) { active = 1; if (n < 4) keys[n++] = (uint8_t)i; }
        } else if (cb >= 16) { /* DIMOUSESTATE(2): lX, lY, lZ, buttons */
            const LONG *l = (const LONG *)b;
            if (l[0] || l[1] || l[2]) active = 1;
            for (DWORD i = 12; i < cb; i++) if (b[i] & 0x80) active = 1;
        }
        EnterCriticalSection(&g_di_lock);
        for (int i = 0; i < 16; i++)
            if (g_di[i].dev == d) {
                g_di[i].state_cb = cb;
                g_di[i].state_caller = ra;
                if (active) {
                    g_di[i].active_samples++;
                    g_di[i].last_active_tick = GetTickCount();
                    memcpy(g_di[i].last_keys, keys, 4);
                }
                break;
            }
        LeaveCriticalSection(&g_di_lock);
    }
    return hr;
}
static HRESULT WINAPI di_GetDeviceData(void *d, DWORD cb, void *p, DWORD *n, DWORD f) {
    HRESULT hr = ((pfn_di_data)g_di_orig[DI_DATA])(d, cb, p, n, f);
    di_record(d, DI_DATA, hr, (p && n) ? *n : 0);
    if (hr == 0 && p && n && overlay_mode()) {
        if (*n && cb >= 16 && di_is_mouse(d)) {                 /* buffered: DIDEVICEOBJECTDATA */
            for (DWORD i = 0; i < *n; i++) {                    /* in order, so a quick click is kept */
                const DWORD *o = (const DWORD *)((const uint8_t *)p + (size_t)i * cb);
                if (o[0] == 0) overlay_mouse_move((int)o[1], 0, 0);
                else if (o[0] == 4) overlay_mouse_move(0, (int)o[1], 0);
                else if (o[0] == 8) overlay_mouse_move(0, 0, (int)o[1]);
                else if (o[0] >= 12 && o[0] < 15) overlay_mouse_button((int)(o[0] - 12), (o[1] & 0x80) != 0);
            }
        }
        *n = 0;
    }
    return hr;
}
static HRESULT WINAPI di_SetCooperativeLevel(void *d, HWND w, DWORD f) {
    if (di_is_mouse(d)) {
        g_mouse_dev = d;
        g_mouse_hwnd = w;
        g_mouse_flags = f;
        if (g_mouse_shared && (f & 1)) f = (f & ~1u) | 2u;     /* the overlay has it shared right now */
    }
    HRESULT hr = ((pfn_di_coop)g_di_orig[DI_COOP])(d, w, f);
    /* logged when it changes: in the background the game repeats it twice a second per device */
    static struct { void *d; HWND w; DWORD f; HRESULT hr; } s_coop[8];
    int k = -1;
    for (int i = 0; i < 8 && k < 0; i++) if (s_coop[i].d == d) k = i;
    for (int i = 0; i < 8 && k < 0; i++) if (!s_coop[i].d) k = i;
    if (k < 0 || s_coop[k].d != d || s_coop[k].w != w || s_coop[k].f != f || s_coop[k].hr != hr) {
        conlog("~ di dev=%p SetCooperativeLevel(hwnd=%p, flags=0x%lX) hr=0x%08lX", d, (void *)w,
               (unsigned long)f, (unsigned long)hr);
        if (k >= 0) { s_coop[k].d = d; s_coop[k].w = w; s_coop[k].f = f; s_coop[k].hr = hr; }
    }
    di_record(d, DI_COOP, hr, 0);
    return hr;
}

static int install_di_monitor(void) {
    static const GUID IID_DI8W = { 0xBF798031, 0x483A, 0x4DA2, { 0xAA, 0x99, 0x5D, 0x64, 0xED, 0x36, 0x97, 0x00 } };
    static const GUID SysKeyboard = { 0x6F1D2B61, 0xD5A0, 0x11CF, { 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00 } };
    static const GUID SysMouse = { 0x6F1D2B60, 0xD5A0, 0x11CF, { 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00 } };
    void *const hooks[DI_NMETH] = { (void *)di_Acquire, (void *)di_Unacquire, (void *)di_GetDeviceState,
                                    (void *)di_GetDeviceData, (void *)di_SetCooperativeLevel, (void *)di_Poll };
    InitializeCriticalSection(&g_di_lock);
    HMODULE dinput = LoadLibraryA("dinput8.dll");
    typedef HRESULT (WINAPI *pfn_Create)(HINSTANCE, DWORD, const GUID *, void **, void *);
    pfn_Create create = dinput ? (pfn_Create)GetProcAddress(dinput, "DirectInput8Create") : NULL;
    void *di = NULL;
    if (!create || create(GetModuleHandleA(NULL), 0x0800, &IID_DI8W, &di, NULL) != 0 || !di) {
        patch_log("DI MONITOR SKIPPED: DirectInput8Create failed\n");
        return 0;
    }
    typedef HRESULT (WINAPI *pfn_CreateDevice)(void *, const GUID *, void **, void *);
    void **di_vt = *(void ***)di;
    void *vts[2] = { NULL, NULL };
    const GUID *kinds[2] = { &SysKeyboard, &SysMouse };
    for (int k = 0; k < 2; k++) {
        void *dev = NULL;
        if (((pfn_CreateDevice)di_vt[3])(di, kinds[k], &dev, NULL) == 0 && dev) {
            vts[k] = *(void **)dev;
            ((ULONG (WINAPI *)(void *))(*(void ***)dev)[2])(dev); /* Release */
        }
    }
    ((ULONG (WINAPI *)(void *))di_vt[2])(di);
    int hooked = 0;
    for (int k = 0; k < 2; k++) {
        if (!vts[k] || (k == 1 && vts[1] == vts[0])) continue;
        void **vt = (void **)vts[k];
        for (int m = 0; m < DI_NMETH; m++) {
            void *cur = vt[di_meth_slot[m]];
            if (cur == hooks[m]) continue;
            if (!g_di_orig[m]) g_di_orig[m] = cur;
            else if (g_di_orig[m] != cur) continue; /* different impl; leave it */
            if (mem_patch(&vt[di_meth_slot[m]], &hooks[m], sizeof(void *))) hooked++;
        }
    }
    patch_log("DI MONITOR: %d vtable slots hooked (kbd vt=%p, mouse vt=%p)\n", hooked, vts[0], vts[1]);
    return hooked > 0;
}

/* Scimitar DI keyboard wrapper: FUN_140693164(this, ?, slot) does
 * GetDeviceState(256, this+0x848+slot*0x100). Track which slots are read,
 * and from where, to find why key data stops reaching gameplay. */
typedef HRESULT (*pfn_KbRead)(uint8_t *self, void *a2, uint64_t slot);
static pfn_KbRead orig_KbRead = NULL;
static uint8_t *volatile g_kb_self = NULL;
static volatile LONG g_kb_slot_calls[8];
static uint8_t *volatile g_kb_caller = NULL;
static volatile LONG g_kb_last_slot = -1;

static HRESULT hook_KbRead(uint8_t *self, void *a2, uint64_t slot) {
    uint8_t *ra = (uint8_t *)__builtin_return_address(0);
    HRESULT hr = orig_KbRead(self, a2, slot);
    if (g_kb_self != self || g_kb_caller != ra) {
        conlog("~ kbread self=%p caller=0x%llX slot=%u", self,
               (unsigned long long)(ra - g_game_base) + 0x140000000ULL, (unsigned)slot);
        g_kb_self = self;
        g_kb_caller = ra;
    }
    InterlockedIncrement(&g_kb_slot_calls[slot & 7]);
    InterlockedExchange(&g_kb_last_slot, (LONG)slot);
    return hr;
}

static void kb_dump(void) {
    uint8_t *s = g_kb_self;
    conlog("! kb self=%p caller=0x%llX last_slot=%ld slot_calls=%ld/%ld/%ld/%ld", s,
           g_kb_caller ? (unsigned long long)(g_kb_caller - g_game_base) + 0x140000000ULL : 0ULL,
           g_kb_last_slot, g_kb_slot_calls[0], g_kb_slot_calls[1], g_kb_slot_calls[2], g_kb_slot_calls[3]);
    if (!s || !rd_ok(s, 0xc48)) return;
    for (int slot = 0; slot < 4; slot++) {
        const uint8_t *b = s + 0x848 + slot * 0x100;
        char keys[64] = "";
        for (int i = 0, n = 0; i < 256 && n < 8; i++)
            if (b[i] & 0x80) { snprintf(keys + strlen(keys), sizeof(keys) - strlen(keys), "%02X ", i); n++; }
        conlog("!    slot%d keys: %s", slot, keys[0] ? keys : "-");
    }
}

/* Virtual gamepad layer: Gear::GamePadKeyboard / GamePadMouse merge the
 * keyboard and mouse into the gamepad the player is bound to. Count their
 * updates, and log device-manager connect/disconnect/add/destroy calls, to
 * see whether the pad stops updating or gets unbound when input dies. */
typedef void (*pfn_PadUpdate)(uint8_t *self, unsigned long t);
typedef void (*pfn_DevMgr)(void *mgr, void *dev);
enum { PAD_KBD, PAD_MOUSE, PAD_N };
static pfn_PadUpdate orig_PadUpdate[PAD_N];
static struct { uint8_t *self; volatile LONG calls; volatile DWORD last_tick; } g_pad[PAD_N];
static pfn_DevMgr orig_DevMgr[4];
static const char *const devmgr_name[4] = { "ConnectDevice", "DisconnectDevice", "DestroyDevice", "AddNewDevice" };

static void pad_note(int k, uint8_t *self) {
    if (g_pad[k].self != self) {
        conlog("~ pad %s self=%p", k == PAD_KBD ? "GamePadKeyboard" : "GamePadMouse", self);
        g_pad[k].self = self;
    }
    InterlockedIncrement(&g_pad[k].calls);
    g_pad[k].last_tick = GetTickCount();
}
static void hook_PadKbd(uint8_t *self, unsigned long t) { pad_note(PAD_KBD, self); orig_PadUpdate[PAD_KBD](self, t); }
static void hook_PadMouse(uint8_t *self, unsigned long t) { pad_note(PAD_MOUSE, self); orig_PadUpdate[PAD_MOUSE](self, t); }

static void devmgr_log(int k, void *mgr, void *dev, uint8_t *ra) {
    char n[160];
    conlog("~ devmgr %s dev=%p (%s) from 0x%llX", devmgr_name[k], dev, rtti_name(dev, n, sizeof(n)),
           (unsigned long long)(ra - g_game_base) + 0x140000000ULL);
    (void)mgr;
}
static void hook_DevConnect(void *m, void *d) { devmgr_log(0, m, d, (uint8_t *)__builtin_return_address(0)); orig_DevMgr[0](m, d); }
static void hook_DevDisconnect(void *m, void *d) { devmgr_log(1, m, d, (uint8_t *)__builtin_return_address(0)); orig_DevMgr[1](m, d); }
static void hook_DevDestroy(void *m, void *d) { devmgr_log(2, m, d, (uint8_t *)__builtin_return_address(0)); orig_DevMgr[2](m, d); }
static void hook_DevAdd(void *m, void *d) { devmgr_log(3, m, d, (uint8_t *)__builtin_return_address(0)); orig_DevMgr[3](m, d); }

static void pad_dump(void) {
    DWORD now = GetTickCount();
    for (int k = 0; k < PAD_N; k++)
        conlog("! pad %s self=%p calls=%ld last=%lums ago", k == PAD_KBD ? "GamePadKeyboard" : "GamePadMouse",
               g_pad[k].self, g_pad[k].calls, g_pad[k].last_tick ? (unsigned long)(now - g_pad[k].last_tick) : 0UL);
}

static int install_pad_hooks(uint8_t *base) {
    static const uint8_t e_kbd[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x68, 0x10 };
    static const uint8_t e_mouse[] = { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x20 };
    static const uint8_t e_mgr_rsi[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10 };
    static const uint8_t e_mgr_rbp[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10 };
    int n = 0;
    if ((orig_PadUpdate[PAD_KBD] = (pfn_PadUpdate)install_detour_to((void **)&orig_PadUpdate[PAD_KBD], base + 0x0039EAE0, e_kbd, sizeof(e_kbd),
                                                                 (void *)hook_PadKbd, "PadKbdUpdate"))) n++;
    if ((orig_PadUpdate[PAD_MOUSE] = (pfn_PadUpdate)install_detour_to((void **)&orig_PadUpdate[PAD_MOUSE], base + 0x0039F30C, e_mouse, sizeof(e_mouse),
                                                                   (void *)hook_PadMouse, "PadMouseUpdate"))) n++;
    if ((orig_DevMgr[0] = (pfn_DevMgr)install_detour_to((void **)&orig_DevMgr[0], base + 0x003822E8, e_mgr_rsi, 10, (void *)hook_DevConnect, "DevConnect"))) n++;
    if ((orig_DevMgr[1] = (pfn_DevMgr)install_detour_to((void **)&orig_DevMgr[1], base + 0x00382378, e_mgr_rsi, 10, (void *)hook_DevDisconnect, "DevDisconnect"))) n++;
    if ((orig_DevMgr[2] = (pfn_DevMgr)install_detour_to((void **)&orig_DevMgr[2], base + 0x003823E8, e_mgr_rbp, 10, (void *)hook_DevDestroy, "DevDestroy"))) n++;
    if ((orig_DevMgr[3] = (pfn_DevMgr)install_detour_to((void **)&orig_DevMgr[3], base + 0x00382224, e_mgr_rsi, 10, (void *)hook_DevAdd, "DevAdd"))) n++;
    patch_log("PAD HOOKS: %d/6 installed\n", n);
    return n > 0;
}

/* INPUT-LOSS FIX. Gameplay keyboard/mouse come from Scimitar DirectInput
 * wrappers; their per-frame update FUN_140692a38(this, float dt) only reads
 * the device while this+0x842 ("acquired") is set. The game flips the
 * devices between exclusive/non-exclusive cooperative levels (Unacquire ->
 * SetCooperativeLevel -> Acquire) and, under key spam, sometimes runs the
 * wrapper Unacquire (FUN_1406928d4, clears +0x842) without ever calling the
 * wrapper Acquire again, so all gameplay input stops for good while
 * DirectInput itself is fine. If a wrapper has a device (+0x828) but has
 * been unacquired for >500 ms while the game window is in front and a match
 * is running, call the wrapper Acquire FUN_140692894 (DI Acquire + sets
 * +0x842). Not in menus: after a match the game releases the mouse on
 * purpose (left exclusive), and re-grabbing it there broke the overlay cursor. */
typedef uint64_t (*pfn_DevUpdate)(uint8_t *self, float dt);
typedef char (*pfn_DevAcquire)(uint8_t *self);
static pfn_DevUpdate orig_DevUpdate = NULL;
static struct { uint8_t *self; DWORD unacq_since, last_try; } g_reacq[8];
static volatile LONG g_reacq_count = 0;

static int game_is_foreground(void) {
    DWORD pid = 0;
    HWND fg = GetForegroundWindow();
    if (!fg) return 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId();
}

static uint8_t *volatile g_input_devs[8]; /* every wrapper seen by the update hook */

static void reacq_check(uint8_t *self) {
    if (*(void **)(self + 0x828) && !self[0x842]) {
        DWORD now = GetTickCount();
        int i, free_i = -1;
        for (i = 0; i < 8 && g_reacq[i].self != self; i++)
            if (!g_reacq[i].self && free_i < 0) free_i = i;
        if (i == 8 && free_i >= 0) {
            i = free_i;
            g_reacq[i].self = self;
            g_reacq[i].unacq_since = now;
            g_reacq[i].last_try = 0;
        }
        if (i < 8 && now - g_reacq[i].unacq_since > 500 && now - g_reacq[i].last_try > 250 &&
            game_is_foreground() && mods_in_match()) {   /* only in a fight: in menus the game lets go on purpose */
            g_reacq[i].last_try = now;
            char ok = ((pfn_DevAcquire)(g_game_base + 0x00692894))(self);
            if (ok) {
                InterlockedIncrement(&g_reacq_count);
                conlog("~ reacquired input device %p after %lums", self,
                       (unsigned long)(now - g_reacq[i].unacq_since));
                g_reacq[i].self = NULL;
            }
        }
    } else {
        for (int i = 0; i < 8; i++)
            if (g_reacq[i].self == self) g_reacq[i].self = NULL;
    }
}

static uint64_t hook_DevUpdate(uint8_t *self, float dt) {
    int known = 0, free_i = -1;
    for (int i = 0; i < 8; i++) {
        if (g_input_devs[i] == self) known = 1;
        else if (!g_input_devs[i] && free_i < 0) free_i = i;
    }
    if (!known && free_i >= 0) {
        g_input_devs[free_i] = self;
        conlog("~ input device wrapper %p", self);
    }
    reacq_check(self);
    return orig_DevUpdate(self, dt);
}

/* Offline stand-in for DEV CHEATS > Account > Unlock Progression and
 * Generate All Gear Locally (FUN_141c21a20 / FUN_141c21aa0). The
 * /unlockallprogression and /generateallgearlocally switches only set config
 * ints that the player-added path (FUN_14172d974) reads, and that path never
 * runs offline, so apply both to local player 0 ourselves. Re-checked once a
 * second: re-applied if a new inventory or a reset shows up.
 *   player = FUN_141101878(index); id = (player+0x20)->vtbl[2]()
 *   progression mgr DAT_1446d2718: SetUnlockAll FUN_14172c510(mgr, id, on),
 *     GetUnlockAll FUN_14172c5a8(mgr, id)
 *   inventory = FUN_141125044(DAT_1446bc8c0, id), generated flag inv+0x38,
 *     GenerateAllGear FUN_1411360e8(inv) */
static uint64_t local_player_id(void) {
    uint8_t *pl = ((uint8_t *(*)(int))(g_game_base + 0x01101878))(0);
    if (!rd_ok(pl + 0x20, 8)) return (uint64_t)-1;
    void *itf = pl + 0x20;
    void **vt = *(void ***)itf;
    if (!rd_ok(vt, 0x18)) return (uint64_t)-1;
    return ((uint64_t (*)(void *))vt[2])(itf);
}

/* Local campaign save: <gamedir>\FHUnchained\save\campaign.txt, one line
 * "mission hero difficulty" (hex, hex, decimal) per mission won. Written from
 * the client-side mission end (hook_ClientMissionEnd), replayed at startup. */
static volatile LONG g_bz_replaying;

static void campaign_save_path(char *out, size_t n) {
    char p[MAX_PATH];
    mod_file(p, "save\\campaign.txt");
    snprintf(out, n, "%s", p);
}

static void campaign_save_record(uint64_t mission, uint64_t hero, unsigned difficulty) {
    char path[MAX_PATH];
    campaign_save_path(path, sizeof(path));
    char dir[MAX_PATH];
    strcpy(dir, path);
    char *slash = strrchr(dir, '\\');
    if (slash) { *slash = 0; CreateDirectoryA(dir, NULL); }
    FILE *f = fopen(path, "a");
    if (!f) { conlog("~ campaign: could not open %s", path); return; }
    fprintf(f, "%llX %llX %u\n", (unsigned long long)mission, (unsigned long long)hero, difficulty);
    fclose(f);
    conlog("~ campaign: saved mission %llX (hero %llX, difficulty %u)", (unsigned long long)mission,
           (unsigned long long)hero, difficulty);
}

/* Local profile save: <gamedir>\FHUnchained\save\profile.txt, one line
 * "SECTIONNAME<TAB>json" per profile section (intro videos seen, first-time
 * flow, campaign loadout/feats last played, emblems, ...). Captured from the
 * engine log's full-section lines ("Updating profile cache section S with key:
 * S and value:{...}"), restored at startup by parsing the text with
 * json::value::parse FUN_14201c4d0 and writing it through the profile
 * service's SetSection (vtable +0xF0; service from FUN_141f492f0(result, user,
 * &service), user = FUN_140f1f138(DAT_1443739a8, bazaar user)). Captures are
 * ignored until the restore ran, so the startup defaults can't overwrite it. */
#define PROFILE_SECTIONS 24
static char *g_profile[PROFILE_SECTIONS];
static CRITICAL_SECTION g_profile_lock;
static volatile LONG g_profile_ready;

static const char *const g_profile_names[PROFILE_SECTIONS] = {
    "PROFILESECTION_DEFAULT", "PROFILESECTION_UIPUBLIC", "PROFILESECTION_UIPRIVATE",
    "PROFILESECTION_UNLOCKEDITEMSPRIVATE", "PROFILESECTION_UNLOCKEDGAMEMODEFAMILIESPRIVATE",
    "PROFILESECTION_BAZAARPRIVATE", "PROFILESECTION_OVERWORLDSTATEDEPLOYPRIVATE",
    "PROFILESECTION_OVERWORLDSTATELASTPRIVATE", "PROFILESECTION_OVERWORLDUMPWARASSETS",
    "PROFILESECTION_OVERWORLDPRIVATE", "PROFILESECTION_OVERWORLDLASTMANUALDEPLOYSTATUSPRIVATE",
    "PROFILESECTION_GAMEPLAYPUBLIC", "PROFILESECTION_GAMEPLAYPRIVATE", "PROFILESECTION_ACHIEVEMENTS",
    "PROFILESECTION_EMBLEMPUBLIC", "PROFILESECTION_EMBLEMPRIVATE_01", "PROFILESECTION_EMBLEMPRIVATE_02",
    "PROFILESECTION_EMBLEMPRIVATE_03", "PROFILESECTION_EMBLEMPRIVATE_04", "PROFILESECTION_OPTIONSPRIVATE",
    "PROFILESECTION_OVERWORLDDEFENDATTACKSUCCESSTURN", "PROFILESECTION_OVERWORLDDEFENDATTACKSUCCESSROUND",
    "PROFILESECTION_OVERWORLDDEFENDATTACKSUCCESSSEASON", NULL,
};

static void profile_save_path(char *out, size_t n) {
    campaign_save_path(out, n);
    char *slash = strrchr(out, '\\');
    if (slash) snprintf(slash + 1, n - (size_t)(slash + 1 - out), "profile.txt");
}

static void profile_write(void) {
    char path[MAX_PATH];
    profile_save_path(path, sizeof(path));
    FILE *f = fopen(path, "w");
    if (!f) return;
    for (int i = 0; i < PROFILE_SECTIONS; i++)
        if (g_profile[i]) fprintf(f, "%s\t%s\n", g_profile_names[i], g_profile[i]);
    fclose(f);
}

static void profile_load(void) {
    char path[MAX_PATH];
    profile_save_path(path, sizeof(path));
    FILE *f = fopen(path, "r");
    if (!f) return;
    static char line[256 * 1024];
    while (fgets(line, sizeof(line), f)) {
        char *tab = strchr(line, '\t');
        if (!tab) continue;
        *tab = 0;
        size_t n = strcspn(tab + 1, "\r\n");
        tab[1 + n] = 0;
        for (int i = 0; i < PROFILE_SECTIONS && g_profile_names[i]; i++)
            if (!strcmp(line, g_profile_names[i])) { free(g_profile[i]); g_profile[i] = _strdup(tab + 1); }
    }
    fclose(f);
}

static void profile_note_key(int i, const char *key, size_t klen, const char *v);

/* Emblems: sections 14 EMBLEMPUBLIC (the shown emblem) and 15..18 the four
 * slots ("active" = selected). The editor's confirm only writes the slot
 * (active false); selecting it on the emblem page copies it to PUBLIC and
 * sets active. So when exactly one slot gets a new design while an emblem
 * page is open, emblem_autoselect_tick selects it the same way. The game's
 * default slot setup writes several slots at once and is ignored. */
static volatile LONG g_profile_restoring, g_emb_slot, g_emb_burst, g_emblem_reload;
static DWORD g_emb_time;

static char *json_set_top(const char *obj, const char *key, size_t klen, const char *val);

/* Same emblem apart from the "active" flag? */
static int emblem_same_design(const char *a, const char *b) {
    char *x = json_set_top(a, "active", 6, "0"), *y = json_set_top(b, "active", 6, "0");
    int same = x && y && !strcmp(x, y);
    free(x);
    free(y);
    return same;
}

static void emblem_slot_written(int slot, const char *old, const char *v) {
    LONG ui = g_emblem_ui;
    int open = ui == 1 || (ui > 1 && GetTickCount() - (DWORD)(ui & ~3) < 3000);
    if (g_profile_restoring || !open || !old || emblem_same_design(old, v)) return;
    DWORD now = GetTickCount();
    if (now - g_emb_time > 300) InterlockedExchange(&g_emb_burst, 0);
    g_emb_time = now;
    InterlockedIncrement(&g_emb_burst);
    InterlockedExchange(&g_emb_slot, slot);
}

/* Called for every engine log line. */
static void profile_note(const char *msg) {
    const char *p = strstr(msg, "PlayerProfile - Updating profile cache section ");
    if (!p || !g_profile_ready) return;
    p += 47;
    const char *w = strstr(p, " with key: ");
    const char *a = w ? strstr(w + 11, " and value:") : NULL;
    if (!a) return;
    size_t nl = (size_t)(w - p), kl = (size_t)(a - (w + 11));
    const char *v = a + 11;
    while (*v == ' ') v++;
    if (kl && (kl != nl || strncmp(w + 11, p, nl))) { /* single-key update */
        for (int i = 0; i < PROFILE_SECTIONS && g_profile_names[i]; i++)
            if (strlen(g_profile_names[i]) == nl && !strncmp(g_profile_names[i], p, nl))
                profile_note_key(i, w + 11, kl, v);
        return;
    }
    if (*v != '{') return;
    for (int i = 0; i < PROFILE_SECTIONS && g_profile_names[i]; i++) {
        if (strlen(g_profile_names[i]) != nl || strncmp(g_profile_names[i], p, nl)) continue;
        EnterCriticalSection(&g_profile_lock);
        if (i >= 15 && i <= 18) emblem_slot_written(i - 14, g_profile[i], v);
        if (!g_profile[i] || strcmp(g_profile[i], v)) {
            free(g_profile[i]);
            g_profile[i] = _strdup(v);
            profile_write();
        }
        LeaveCriticalSection(&g_profile_lock);
        return;
    }
}

/* Sets top-level member `key` of JSON object text `obj` to the JSON text
 * `val` (replacing or appending). Returns a new malloc'd string or NULL. */
static char *json_set_top(const char *obj, const char *key, size_t klen, const char *val) {
    const char *p = obj;
    while (*p == ' ') p++;
    if (*p != '{') return NULL;
    const char *vs = NULL, *ve = NULL, *end = NULL;
    int members = 0;
    p++;
    for (;;) {
        while (*p == ' ' || *p == ',') p++;
        if (*p == '}') { end = p; break; }
        if (*p != '"') return NULL;
        const char *ks = ++p;
        while (*p && *p != '"') p += (*p == '\\' && p[1]) ? 2 : 1;
        if (!*p) return NULL;
        size_t kl = (size_t)(p - ks);
        p++;
        while (*p == ' ') p++;
        if (*p != ':') return NULL;
        p++;
        while (*p == ' ') p++;
        const char *s = p;
        int depth = 0;
        for (; *p; p++) {
            if (*p == '"') {
                for (p++; *p && *p != '"'; p += (*p == '\\' && p[1]) ? 2 : 1) {}
                if (!*p) return NULL;
            } else if (*p == '{' || *p == '[') depth++;
            else if (*p == '}' || *p == ']') { if (!depth) break; depth--; }
            else if (*p == ',' && !depth) break;
        }
        if (!*p) return NULL;
        members++;
        if (kl == klen && !strncmp(ks, key, klen)) { vs = s; ve = p; }
    }
    size_t n = strlen(obj) + klen + strlen(val) + 8;
    char *out = (char *)malloc(n);
    if (!out) return NULL;
    if (vs) snprintf(out, n, "%.*s%s%s", (int)(vs - obj), obj, val, ve);
    else snprintf(out, n, "%.*s%s\"%.*s\":%s%s", (int)(end - obj), obj, members ? "," : "", (int)klen, key, val, end);
    return out;
}

/* Single-key updates ("... with key: Faction and value: 123"): merged into the
 * saved section. The faction (GameplayPublic_SetFaction FUN_141f39d54, section
 * 11 key "Faction") is stored as a string of the faction object id. */
static void profile_note_key(int i, const char *key, size_t klen, const char *v) {
    char val[512];
    size_t vl = strcspn(v, "\r\n");
    while (vl && v[vl - 1] == ' ') vl--;
    if (!vl || vl >= sizeof(val) - 2) return;
    /* The log prints string values without quotes: keep a saved string a
     * string (LastPlayedCharacter is "123"), and the faction always is one. */
    char probe[96];
    snprintf(probe, sizeof(probe), "\"%.*s\":\"", (int)(klen < 80 ? klen : 80), key);
    int was_string = g_profile[i] && strstr(g_profile[i], probe);
    int quote = v[0] != '"' && v[0] != '{' && v[0] != '[' &&
                (was_string || (klen == 7 && !strncmp(key, "Faction", 7)));
    snprintf(val, sizeof(val), quote ? "\"%.*s\"" : "%.*s", (int)vl, v);
    EnterCriticalSection(&g_profile_lock);
    char *merged = json_set_top(g_profile[i] ? g_profile[i] : "{}", key, klen, val);
    if (merged && (!g_profile[i] || strcmp(g_profile[i], merged))) {
        free(g_profile[i]);
        g_profile[i] = merged;
        merged = NULL;
        profile_write();
        conlog("~ profile: saved %s.%.*s = %s", g_profile_names[i], (int)klen, key, val);
    }
    free(merged);
    LeaveCriticalSection(&g_profile_lock);
}

static void profile_restore_idx(uint32_t user, const char *why);

static void profile_restore(uint32_t bazaar_user) {
    uint8_t *reg = *(uint8_t **)(g_game_base + 0x043739A8);
    uint32_t user = ((uint32_t (*)(void *, uint32_t))(g_game_base + 0x00F1F138))(reg, bazaar_user);
    profile_restore_idx(user, "inventory ready");
}

/* user = local player index (FUN_141f492f0 maps it with FUN_140f1f0bc). */
static void profile_restore_idx(uint32_t user, const char *why) {
    uint8_t result[0x40] = { 0 };
    uint8_t *psvc = NULL;
    ((void *(*)(void *, uint64_t, uint8_t **))(g_game_base + 0x01F492F0))(result, user, &psvc);
    ((void (*)(void *))(g_game_base + 0x0065E974))(result);
    int n = 0;
    InterlockedExchange(&g_profile_restoring, 1);
    if (rd_ok(psvc, 8) && rd_ok(*(void **)psvc, 0xf8)) {
        void (*set_section)(void *, int, void *) = (*(void (***)(void *, int, void *))psvc)[0xf0 / 8];
        for (int i = 0; i < PROFILE_SECTIONS; i++) {
            if (!g_profile[i]) continue;
            uint8_t val[0x40] = { 0 };
            ((void *(*)(void *, const char *))(g_game_base + 0x0201C4D0))(val, g_profile[i]);
            set_section(psvc, i, val);
            ((void (*)(void *))(g_game_base + 0x0201C8C0))(val);
            n++;
        }
    }
    InterlockedExchange(&g_profile_restoring, 0);
    if (n || psvc) InterlockedExchange(&g_profile_ready, 1);
    if (n) InterlockedExchange(&g_emblem_reload, 1);
    conlog("~ profile: restored %d saved section(s) for user %u (service %p, %s)", n, user, psvc, why);
}

/* Writes JSON text into profile section `sec` of local player 0 through the
 * profile service (logged by the game, so profile_note saves it). */
static int profile_set_section(int sec, const char *json) {
    uint8_t result[0x40] = { 0 };
    uint8_t *psvc = NULL;
    ((void *(*)(void *, uint64_t, uint8_t **))(g_game_base + 0x01F492F0))(result, 0, &psvc);
    ((void (*)(void *))(g_game_base + 0x0065E974))(result);
    if (!rd_ok(psvc, 8) || !rd_ok(*(void **)psvc, 0xf8)) return 0;
    void (*set_section)(void *, int, void *) = (*(void (***)(void *, int, void *))psvc)[0xf0 / 8];
    uint8_t val[0x40] = { 0 };
    ((void *(*)(void *, const char *))(g_game_base + 0x0201C4D0))(val, json);
    set_section(psvc, sec, val);
    ((void (*)(void *))(g_game_base + 0x0201C8C0))(val);
    return 1;
}

/* Emblem display: UIEmblemManager (global 0x14436A5C8) keeps per-player slot
 * entries and textures; the profile header shows its "OfflineEmblemTexture"
 * until the local player's entries are loaded. Online the profile-updated
 * event 0x78009C22 does that (handler in FUN_141ad0160): index =
 * FUN_140cb5300(players, FUN_140f1f0e0(registry, user)); FUN_141accacc(mgr,
 * index, slot) for slots 0..3 (reads each slot from the profile), then
 * FUN_141acf230(mgr, index) (builds the textures). Done the same way after
 * the saved profile is restored and after an auto-select. */
static int g_emblem_idx, g_emblem_rebuilds = 3;
static ULONGLONG g_emblem_rebuild_at;

static void emblem_reload_tick(void) {
    if (!g_emblem_reload) return;
    void *mgr = *(void **)(g_game_base + 0x0436A5C8);
    uint8_t *reg = *(uint8_t **)(g_game_base + 0x043739A8);
    void *players = *(void **)(g_game_base + 0x043743C0);
    if (!mgr || !reg || !players) return; /* not up yet, try next tick */
    InterlockedExchange(&g_emblem_reload, 0);
    uint32_t user = ((uint32_t (*)(void *, int))(g_game_base + 0x00F1F0BC))(reg, 0);
    uint64_t x = ((uint64_t (*)(void *, uint32_t))(g_game_base + 0x00F1F0E0))(reg, user);
    int idx = ((int (*)(void *, uint64_t))(g_game_base + 0x00CB5300))(players, x);
    if (idx == -1) { conlog("~ emblem: no local player for user %u yet", user); InterlockedExchange(&g_emblem_reload, 1); return; }
    /* Frame art: emblem outlines live in ExpressionDescriptorPacks that are
     * only streamed in while someone holds them. The emblem page does, on
     * open (FUN_141c4addc): owner = FUN_1410fe4a0(player), packs =
     * FUN_1410f3ef4(owner, list), FUN_1410f7440(pack, owner) for each. Do
     * the same once so the header can draw the saved frame; the delayed
     * rebuilds below pick it up once streamed. */
    static int packs_held;
    if (!packs_held) {
        void *owner = ((void *(*)(int))(g_game_base + 0x010FE4A0))(idx);
        if (owner) {
            uint64_t list[8] = { 0 };
            ((void (*)(void *, int))(g_game_base + 0x010F8948))(list, 0);
            ((void (*)(void *, void *))(g_game_base + 0x010F3EF4))(owner, list);
            uint32_t cnt = (uint32_t)list[1] & 0x3fff;
            uint64_t *items = ((uint32_t)list[1] & 0xfffc000) ? (uint64_t *)(uintptr_t)list[0] : NULL;
            for (uint32_t k = 0; items && k < cnt; k++)
                if (items[k]) ((void (*)(void *, void *))(g_game_base + 0x010F7440))((void *)(uintptr_t)items[k], owner);
            ((void (*)(void *))(g_game_base + 0x002F6FA4))(list);
            packs_held = 1;
            conlog("~ emblem: requested %u emblem art pack(s)", cnt);
        }
    }
    for (int s = 0; s < 4; s++)
        ((void (*)(void *, int, int))(g_game_base + 0x01ACCACC))(mgr, idx, s);
    ((void (*)(void *, int))(g_game_base + 0x01ACF230))(mgr, idx);
    conlog("~ emblem: reloaded saved emblems for player %d (user %u)", idx, user);
    /* The frame (ornament) streams in after the design is applied, so the
     * pictures built right now have no frame; the game's own select path
     * ends with the same rebuild (FUN_141acca20 -> FUN_141acf230). Rebuild
     * again once it is loaded (2 s, 6 s and 15 s later). */
    g_emblem_idx = idx;
    g_emblem_rebuild_at = GetTickCount64();
    g_emblem_rebuilds = 0;
}

static void emblem_rebuild_tick(void) {
    static const ULONGLONG delays[] = { 2000, 6000, 15000 };
    if (g_emblem_rebuilds >= 3 || !g_emblem_rebuild_at) return;
    if (GetTickCount64() - g_emblem_rebuild_at < delays[g_emblem_rebuilds]) return;
    void *mgr = *(void **)(g_game_base + 0x0436A5C8);
    if (!mgr) return;
    g_emblem_rebuilds++;
    ((void (*)(void *, int))(g_game_base + 0x01ACF230))(mgr, g_emblem_idx);
    conlog("~ emblem: pictures rebuilt (%d/3)", g_emblem_rebuilds);
    if (g_emblem_rebuilds < 3) return;
    /* Last step: what the player does by hand to get the frame on the
     * header, through the game's own select FUN_141accb5c(mgr, index, slot):
     * select another slot, then the saved one again. */
    int active = -1;
    EnterCriticalSection(&g_profile_lock);
    for (int k = 0; k < 4; k++)
        if (g_profile[15 + k] && strstr(g_profile[15 + k], "\"active\":true")) active = k;
    LeaveCriticalSection(&g_profile_lock);
    if (active < 0) return;
    void (*select)(void *, int, int) = (void (*)(void *, int, int))(g_game_base + 0x01ACCB5C);
    select(mgr, g_emblem_idx, active == 0 ? 1 : 0);
    select(mgr, g_emblem_idx, active);
    conlog("~ emblem: re-selected slot %d", active + 1);
}

/* Selects the emblem slot the editor just saved (see emblem_slot_written):
 * slot active, PUBLIC = that emblem, other slots not active. */
static void emblem_autoselect_tick(void) {
    if (!g_emb_slot || GetTickCount() - g_emb_time < 500) return;
    int slot = (int)InterlockedExchange(&g_emb_slot, 0);
    LONG burst = InterlockedExchange(&g_emb_burst, 0);
    if (burst != 1 || slot < 1 || slot > 4) {
        conlog("~ emblem: %ld slots changed at once, not auto-selecting", burst);
        return;
    }
    char *sel = NULL, *others[4] = { 0 };
    EnterCriticalSection(&g_profile_lock);
    if (g_profile[14 + slot]) sel = json_set_top(g_profile[14 + slot], "active", 6, "true");
    for (int k = 1; k <= 4; k++)
        if (k != slot && g_profile[14 + k] && strstr(g_profile[14 + k], "\"active\":true"))
            others[k - 1] = json_set_top(g_profile[14 + k], "active", 6, "false");
    LeaveCriticalSection(&g_profile_lock);
    if (sel) {
        int ok = profile_set_section(14 + slot, sel) && profile_set_section(14, sel);
        for (int k = 0; k < 4; k++)
            if (others[k]) profile_set_section(15 + k, others[k]);
        conlog("~ emblem: edited slot %d selected automatically%s", slot, ok ? "" : " (FAILED: no profile service)");
        InterlockedExchange(&g_emblem_reload, 1);
    }
    free(sel);
    for (int k = 0; k < 4; k++) free(others[k]);
}

/* ---- First-time flow (after Press Start): faction, emblem, saved profile ----
 * FUN_140d1c14c decides: profile UIPRIVATE "FirstFlowState" > 14 -> normal
 * (FUN_140d1b490, state 0x13 done) else emblem editor (FUN_140d1b5c8, state
 * 0xe), then prologue (0x10), videos, faction select (FUN_140d1c614, 0xd).
 * Offline the saved profile was only restored once the inventory was ready,
 * ~15 s later, so the emblem editor opened on every launch. Now:
 *  - the saved profile is restored right before that decision;
 *  - with no faction saved (GAMEPLAYPUBLIC "Faction"), the faction page comes
 *    first; for a new player the emblem editor follows when the faction page
 *    finishes (the flow's next "done" state 0x12/0x13 is turned into it).
 * FUN_140d1ca40(flow, state, persist) sets the state (logged). */
typedef void (*pfn_flow1)(void *flow);
typedef uint64_t (*pfn_flow1r)(void *flow);
typedef void (*pfn_flowstate)(void *flow, int state, char persist);
static pfn_flow1 orig_FlowDecide, orig_FlowEmblem;
static pfn_flow1r orig_FlowDone;
static pfn_flowstate orig_FlowState;
static volatile LONG g_faction_asked, g_pending_emblem;

static int profile_has_faction(void) {
    if (!g_profile_ready) return 1; /* no saved profile service: leave the flow alone */
    EnterCriticalSection(&g_profile_lock);
    const char *s = g_profile[11] ? strstr(g_profile[11], "\"Faction\":") : NULL;
    int has = s && s[10] && s[10] != '{' && strncmp(s + 10, "\"\"", 2) && strncmp(s + 10, "\"0\"", 3);
    LeaveCriticalSection(&g_profile_lock);
    return has;
}

static void flow_ask_faction(void *flow, int then_emblem) {
    InterlockedExchange(&g_faction_asked, 1);
    InterlockedExchange(&g_pending_emblem, then_emblem);
    conlog("~ firstflow: no faction saved, opening faction select%s", then_emblem ? " (emblem editor after it)" : "");
    ((void (*)(void *))(g_game_base + 0x00D1C614))(flow);
}

static void hook_FlowDecide(void *flow) {
    if (!g_profile_ready) profile_restore_idx(0, "first-time flow");
    orig_FlowDecide(flow);
}

static void hook_FlowEmblem(void *flow) {
    if (!g_faction_asked && !profile_has_faction()) { flow_ask_faction(flow, 1); return; }
    orig_FlowEmblem(flow);
}

static uint64_t hook_FlowDone(void *flow) {
    if (!g_faction_asked && !profile_has_faction()) { flow_ask_faction(flow, 0); return 1; }
    return orig_FlowDone(flow);
}

static void hook_FlowState(void *flow, int state, char persist) {
    conlog("~ firstflow: state %d%s", state, persist ? " (saved)" : "");
    if ((state == 0x12 || state == 0x13) && InterlockedExchange(&g_pending_emblem, 0)) {
        conlog("~ firstflow: faction done, opening the emblem editor");
        orig_FlowEmblem(flow);
        return;
    }
    orig_FlowState(flow, state, persist);
}

static int install_flow_hooks(uint8_t *base) {
    static const uint8_t e_decide[] = { 0x48, 0x8B, 0xC4, 0x53, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x50 };
    static const uint8_t e_emblem[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x55, 0x48, 0x8B, 0xEC, 0x48, 0x83, 0xEC, 0x40 };
    static const uint8_t e_done[] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x40, 0x45, 0x33, 0xC0, 0x48, 0x8B, 0xD9 };
    static const uint8_t e_state[] = { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x20, 0x57, 0x48, 0x83, 0xEC, 0x40 };
    orig_FlowDecide = (pfn_flow1)install_detour_to((void **)&orig_FlowDecide, base + 0x00D1C14C, e_decide, sizeof(e_decide), (void *)hook_FlowDecide, "FirstFlowDecide");
    orig_FlowEmblem = (pfn_flow1)install_detour_to((void **)&orig_FlowEmblem, base + 0x00D1B5C8, e_emblem, sizeof(e_emblem), (void *)hook_FlowEmblem, "FirstFlowEmblem");
    orig_FlowDone = (pfn_flow1r)install_detour_to((void **)&orig_FlowDone, base + 0x00D1B490, e_done, sizeof(e_done), (void *)hook_FlowDone, "FirstFlowDone");
    orig_FlowState = (pfn_flowstate)install_detour_to((void **)&orig_FlowState, base + 0x00D1CA40, e_state, sizeof(e_state), (void *)hook_FlowState, "FirstFlowState");
    return orig_FlowDecide && orig_FlowEmblem && orig_FlowDone && orig_FlowState;
}

/* Collectibles (observables/breakables): the service's
 * UpdateInventoryCacheObjective FUN_140a041f8(service, result, user, param)
 * with a BazaarProgression_CampaignObjectiveEndParam (+0x38 objective,
 * +0x40 value, +0x44 flag, +0x48 mission, +0x50 game id[16], +0x60 hero).
 * Saved as "O objective mission hero value flag gameid" lines. */
typedef void (*pfn_BzObjective)(uint8_t *svc, void *result, uint32_t user, uint8_t *param);
static pfn_BzObjective orig_BzObjective;

static void hook_BzObjective(uint8_t *svc, void *result, uint32_t user, uint8_t *param) {
    orig_BzObjective(svc, result, user, param);
    if (g_bz_replaying || !rd_ok(param, 0x68)) return;
    char path[MAX_PATH];
    campaign_save_path(path, sizeof(path));
    FILE *f = fopen(path, "a");
    if (!f) return;
    fprintf(f, "O %llX %llX %llX %u %u ", (unsigned long long)*(uint64_t *)(param + 0x38),
            (unsigned long long)*(uint64_t *)(param + 0x48), (unsigned long long)*(uint64_t *)(param + 0x60),
            *(uint32_t *)(param + 0x40), param[0x44]);
    for (int i = 0; i < 16; i++) fprintf(f, "%02X", param[0x50 + i]);
    fputc('\n', f);
    fclose(f);
    conlog("~ campaign: saved objective %llX (mission %llX)", (unsigned long long)*(uint64_t *)(param + 0x38),
           (unsigned long long)*(uint64_t *)(param + 0x48));
}

/* Replay saved wins through the service's own UpdateInventoryCacheMission
 * FUN_140a04020(service, result, -, param): param is a
 * BazaarProgression_CampaignMissionEndParam (+0x38 mission, +0x40 difficulty,
 * +0x44 won, +0x48 game id, +0x58 hero). It adds each mission to the campaign
 * progression item and notifies the game, as a finished mission does. */
static void campaign_done(uint8_t *svc, uint64_t mission, uint64_t hero, unsigned difficulty) {
    uint8_t param[0x68] = { 0 }, result[0x40] = { 0 };
    *(uint64_t *)(param + 0x38) = mission;
    *(uint32_t *)(param + 0x40) = difficulty;
    param[0x44] = 1;
    *(uint64_t *)(param + 0x58) = hero;
    ((void (*)(void *, void *, uint64_t, void *))(g_game_base + 0x00A04020))(svc, result, 0, param);
}
static void campaign_replay(uint8_t *svc) {
    char path[MAX_PATH], line[128];
    campaign_save_path(path, sizeof(path));
    FILE *f = fopen(path, "r");
    if (!f) return;
    int n = 0, nobj = 0;
    uint32_t user = ((uint32_t (*)(void *))(g_game_base + 0x00697A90))(svc);
    InterlockedExchange(&g_bz_replaying, 1);
    while (fgets(line, sizeof(line), f)) {
        unsigned long long mission, hero;
        unsigned difficulty;
        if (line[0] == 'O') {
            unsigned long long objective;
            unsigned value, flag;
            char gid[40] = "";
            if (sscanf(line, "O %llx %llx %llx %u %u %32s", &objective, &mission, &hero, &value, &flag, gid) < 5)
                continue;
            uint8_t param[0x68] = { 0 }, result[0x40] = { 0 };
            *(uint64_t *)(param + 0x38) = objective;
            *(uint32_t *)(param + 0x40) = value;
            param[0x44] = (uint8_t)flag;
            *(uint64_t *)(param + 0x48) = mission;
            for (int i = 0; i < 16 && gid[i * 2] && gid[i * 2 + 1]; i++) {
                unsigned b;
                sscanf(gid + i * 2, "%2x", &b);
                param[0x50 + i] = (uint8_t)b;
            }
            *(uint64_t *)(param + 0x60) = hero;
            orig_BzObjective(svc, result, user, param);
            nobj++;
            continue;
        }
        if (sscanf(line, "%llx %llx %u", &mission, &hero, &difficulty) != 3) continue;
        campaign_done(svc, mission, hero, difficulty);
        n++;
    }
    InterlockedExchange(&g_bz_replaying, 0);
    fclose(f);
    conlog("~ campaign: replayed %d saved mission(s), %d objective(s)", n, nobj);
}

/* Local inventory save: <gamedir>\FHUnchained\save\inventory.json, the
 * player's client Bazaar inventory. It holds every hero loadout (an
 * Estate_Loadout item per hero and slot: gear, feats, emotes, executions,
 * signatures/poses, effects/moods, ornament, outfit, material and colors,
 * body-part patterns/symbols/engravings, favorites) plus the campaign state.
 * Written with BazaarInventory::ToJson FUN_14095c700(inventory, node, 1) and
 * JsonNode::ToString FUN_140928200 whenever it changes. Restored at startup
 * the way the online GetItems reply is: BazaarOperationResponse::Generate
 * FUN_140a413a8(&text, catalog) runs BazaarInventoryItem::FromJson for every
 * entry of "result" into the response's item vector (+0x20), which goes to
 * InitInventoryForUser FUN_140961348. */
static uint8_t *g_inv_svc;
static uint32_t g_inv_user;
static volatile LONG g_findloadout_calls; /* loadout lookups, see hook_FindLoadout */
static int g_inv_readonly; /* the save failed to load: never overwrite it */
static int g_inv_fresh;    /* no save existed yet: nothing to reload */
static void game_console(const char *cmd);
static void chat_post_line(int idx, const char *text);
static volatile LONG g_chat_as_line;
static volatile LONG g_chat_mode;
static void chat_test(const char *arg);
static volatile LONG g_chat_watch;
static void chatset_cmd(const char *arg);

static void inventory_save_path(char *out, size_t n, const char *name) {
    campaign_save_path(out, n);
    char *slash = strrchr(out, '\\');
    if (slash) snprintf(slash + 1, n - (size_t)(slash + 1 - out), "%s", name);
}

/* Arcade quests normally come from the server (Adventure_Generate), which
 * puts Quest_Adventure items (catalog adventure + its encounter definition
 * ids) and the Estate_Arcade state into the inventory. FHUnchained\
 * arcade_adventures.json holds one such item per line, built from the
 * catalog's Component_Adventure entries. Returns the lines whose "id" isn't
 * already in the save, joined with commas (malloc'd), or NULL.
 * Facade::Progression_GetGeneratedAdventures only offers the quests listed
 * in the arcade state's "adventures", so when the save already has that
 * item its list is replaced with the file's (*save is reallocated). */
static int g_arcade_off;

/* Replaces the array after the first "adventures" key in *save with the one
 * in line. */
static void arcade_set_list(char **save, const char *line) {
    const char *key = strstr(*save, "\"adventures\"");
    const char *src = strstr(line, "\"adventures\"");
    const char *a = key ? strchr(key, '[') : NULL, *b = a ? strchr(a, ']') : NULL;
    const char *sa = src ? strchr(src, '[') : NULL, *sb = sa ? strchr(sa, ']') : NULL;
    if (!b || !sb) return;
    size_t head = (size_t)(a - *save), list = (size_t)(sb + 1 - sa), tail = strlen(b + 1);
    char *out = malloc(head + list + tail + 1);
    if (!out) return;
    memcpy(out, *save, head);
    memcpy(out + head, sa, list);
    memcpy(out + head + list, b + 1, tail + 1);
    free(*save);
    *save = out;
}

/* Removes the saved copies of generated quests (item ids 0000a4c...) so the
 * current arcade_adventures.json replaces them. */
static void strip_saved_ids(char *save, const char *quoted_prefix) {
    char *p = save;
    while ((p = strstr(p, quoted_prefix))) {
        char *k = p;
        while (k > save && (k[-1] == ' ' || k[-1] == ':')) k--;
        if (k - save < 5 || strncmp(k - 4, "\"id\"", 4)) { p++; continue; }
        char *open = k - 4;
        while (open > save && open[-1] != '{') open--;
        if (open == save) { p++; continue; }
        open--;
        int depth = 0, in_str = 0;
        char *close = open;
        for (; *close; close++) {
            if (in_str) {
                if (*close == '\\' && close[1]) close++;
                else if (*close == '"') in_str = 0;
            } else if (*close == '"') in_str = 1;
            else if (*close == '{') depth++;
            else if (*close == '}' && --depth == 0) break;
        }
        if (!*close) break;
        char *end = close + 1;
        while (*end == ' ' || *end == '\r' || *end == '\n' || *end == '\t') end++;
        if (*end == ',') {
            end++;
        } else {
            /* Last item: drop the comma before it instead. */
            char *c = open;
            while (c > save && (c[-1] == ' ' || c[-1] == '\r' || c[-1] == '\n' || c[-1] == '\t')) c--;
            if (c > save && c[-1] == ',') open = c - 1;
        }
        memmove(open, end, strlen(end) + 1);
        p = open;
    }
}

static char *arcade_items(char **save) {
    strip_saved_ids(*save, "\"0000a4c");
    if (g_arcade_off) return NULL;
    char path[MAX_PATH];
    inventory_save_path(path, sizeof(path), "..\\arcade_adventures.json");
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *src = n > 0 ? malloc((size_t)n + 1) : NULL;
    char *out = n > 0 ? malloc((size_t)n + 1) : NULL;
    if (!src || !out || fread(src, 1, (size_t)n, f) != (size_t)n) {
        fclose(f); free(src); free(out); return NULL;
    }
    fclose(f);
    src[n] = 0;
    size_t len = 0;
    int added = 0, kept = 0;
    for (char *line = strtok(src, "\r\n"); line; line = strtok(NULL, "\r\n")) {
        char id[64];
        const char *p = strstr(line, "\"id\":\"");
        if (*line != '{' || !p || sscanf(p + 6, "%40[^\"]", id) != 1) continue;
        /* Generated quests were stripped above (their ids still appear in
         * the arcade state's list), so only other items can be in the save. */
        if (strncmp(id, "0000a4c", 7) && strstr(*save, id)) {
            if (strstr(line, "\"adventures\"")) arcade_set_list(save, line);
            kept++;
            continue;
        }
        if (len) out[len++] = ',';
        size_t l = strlen(line);
        memcpy(out + len, line, l);
        len += l;
        added++;
    }
    out[len] = 0;
    free(src);
    conlog("~ arcade: %d adventure item(s) added, %d already in the save", added, kept);
    if (!len) { free(out); return NULL; }
    return out;
}

/* Gear: FHUnchained\gear_items.json (OfflineTool.exe --gen-gear) holds real
 * gear inventory items, one per line, like the server used to grant them
 * (catalog Gear template + visual, perk bundle, perks, level). Lines whose
 * "id" is already in the save are skipped, so the saved copy (improved,
 * re-skinned...) wins. Returns them joined with commas (malloc'd) or NULL. */
static char *gear_items_file(char *save, const char *name, int *added, int *kept);
static int g_gear_most[64][6];   /* pieces of each part a hero has had since the start (gear_remove_live) */
static int gear_id(const char *id, unsigned *hero, unsigned *slot, unsigned *no) {
    return sscanf(id, "0000b6e3-%4x-%4x-%4x-", hero, slot, no) == 3 && *hero < 64 && *slot < 6;
}
static void gear_note_ids(const char *text) {
    unsigned h, s, no;
    for (const char *p = text; p && (p = strstr(p, "0000b6e3-")); p += 9)
        if (gear_id(p, &h, &s, &no) && (int)no >= g_gear_most[h][s]) g_gear_most[h][s] = (int)no + 1;
}
/* A loadout with a piece that is no longer made (pieces = n lowered) wears the first one of that part. */
static void gear_missing_to_first(char *save, const char *items) {
    unsigned h, s, no;
    for (char *p = save; items && (p = strstr(p, "0000b6e3-")); p += 9) {
        char id[40];
        if (!gear_id(p, &h, &s, &no) || !no) continue;
        snprintf(id, sizeof(id), "%.36s", p);
        if (strstr(items, id)) continue;
        memcpy(id + 19, "0000", 4);
        if (strstr(items, id)) memcpy(p + 19, "0000", 4);
    }
}
static char *gear_items(char *save) {
    /* gear_equip.json: loadouts equipping the generated gear (written by
     * OfflineTool.exe --gen-gear --adopt when the live update wasn't possible). */
    int ea = 0, ek = 0;
    char *equip = gear_items_file(save, "..\\gear_equip.json", &ea, &ek);
    if (equip) {
        char path[MAX_PATH];
        inventory_save_path(path, sizeof(path), "..\\gear_equip.json");
        DeleteFileA(path);
        conlog("~ gear: %d loadout(s) equip the generated gear", ea);
    }
    char *rest = gear_items_file(save, "..\\gear_items.json", &ea, &ek);
    gear_missing_to_first(save, rest);
    gear_note_ids(rest);
    if (!equip) return rest;
    if (!rest) return equip;
    char *both = malloc(strlen(equip) + strlen(rest) + 2);
    if (both) sprintf(both, "%s,%s", equip, rest);
    free(equip);
    free(rest);
    return both;
}

/* Lines of a FHUnchained file; template items (id == itemId) and
 * generated gear replace the saved copy, other lines only add. */
static char *gear_items_file(char *save, const char *name, int *added_out, int *kept_out) {
    /* Hero progression items (0000b6e2-...) always come from the file. */
    strip_saved_ids(save, "\"0000b6e2");
    /* Earlier gear versions (wrong crafting steps / test pieces). */
    strip_saved_ids(save, "\"0000b6e0");
    strip_saved_ids(save, "\"0000b6e1");
    /* Generated gear: gear.ini decides which heroes have it, so drop every
     * saved piece and add the file's set (same ids keep loadouts working). */
    strip_saved_ids(save, "\"0000b6e3");
    char path[MAX_PATH];
    inventory_save_path(path, sizeof(path), name);
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *src = n > 0 ? malloc((size_t)n + 1) : NULL;
    char *out = n > 0 ? malloc((size_t)n + 1) : NULL;
    if (!src || !out || fread(src, 1, (size_t)n, f) != (size_t)n) {
        fclose(f); free(src); free(out); return NULL;
    }
    fclose(f);
    src[n] = 0;
    size_t len = 0;
    int added = 0, kept = 0;
    for (char *line = strtok(src, "\r\n"); line; line = strtok(NULL, "\r\n")) {
        char id[64];
        const char *p = strstr(line, "\"id\":\"");
        if (*line != '{' || !p || sscanf(p + 6, "%40[^\"]", id) != 1) continue;
        const char *ip = strstr(line, "\"itemId\":\"");
        int template_item = ip && !strncmp(ip + 10, id, strlen(id)) && ip[10 + strlen(id)] == '"';
        if (template_item || !strncmp(id, "0000b6e3", 8)) {
            /* Hero progression and currencies (id == template id) and the
             * generated gear set: the file's copy wins (same ids, so
             * equipped gear stays equipped). */
            char quoted[72];
            snprintf(quoted, sizeof(quoted), "\"%s", id);
            strip_saved_ids(save, quoted);
        } else if (strstr(save, id)) { kept++; continue; }
        if (len) out[len++] = ',';
        size_t l = strlen(line);
        memcpy(out + len, line, l);
        len += l;
        added++;
    }
    out[len] = 0;
    free(src);
    conlog("~ gear: %s: %d item(s) added, %d already in the save", name + 3, added, kept);
    *added_out = added;
    *kept_out = kept;
    if (!len) { free(out); return NULL; }
    return out;
}

/* Returns the saved inventory as a GetItems reply ({"result":[items]}) in an
 * engine string (u32 length at +0, text at +0xc), or NULL. Renames the
 * top-level "items" key; the reply parser ignores "settings". Adds the
 * arcade items (arcade_items) to the front of the list; with no save yet
 * the reply holds just those. */
static uint8_t *inventory_load_reply(void) {
    char path[MAX_PATH];
    inventory_save_path(path, sizeof(path), "inventory.json");
    char *text;
    long n;
    FILE *f = fopen(path, "rb");
    if (f) {
        fseek(f, 0, SEEK_END);
        n = ftell(f);
        fseek(f, 0, SEEK_SET);
        text = n > 0 ? malloc((size_t)n + 1) : NULL;
        if (!text || fread(text, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(text); return NULL; }
        fclose(f);
        text[n] = 0;
    } else {
        text = _strdup("{\"items\":[]}");
    }
    char *extra = arcade_items(&text);
    char *gear = gear_items(text);
    if (gear) {
        if (!extra) extra = gear;
        else {
            char *both = malloc(strlen(extra) + strlen(gear) + 2);
            if (both) sprintf(both, "%s,%s", extra, gear);
            free(extra); free(gear);
            extra = both;
        }
    }
    n = (long)strlen(text);
    char *key = NULL;
    int depth = 0, in_str = 0;
    for (char *p = text; *p && !key; p++) {
        if (in_str) {
            if (*p == '\\' && p[1]) p++;
            else if (*p == '"') in_str = 0;
        } else if (*p == '"') {
            if (depth == 1 && !strncmp(p, "\"items\"", 7)) key = p;
            else in_str = 1;
        } else if (*p == '{' || *p == '[') depth++;
        else if (*p == '}' || *p == ']') depth--;
    }
    char *open = key ? strchr(key + 7, '[') : NULL;
    size_t extra_len = extra ? strlen(extra) : 0;
    uint8_t *s = open ? malloc(0xc + (size_t)n + extra_len + 4) : NULL;
    if (s) {
        size_t head = (size_t)(key - text);
        char *out = (char *)s + 0xc;
        memcpy(out, text, head);
        memcpy(out + head, "\"result\"", 8);
        char *p = out + head + 8;
        memcpy(p, key + 7, (size_t)(open + 1 - (key + 7)));
        p += open + 1 - (key + 7);
        if (extra_len) {
            memcpy(p, extra, extra_len);
            p += extra_len;
            const char *next = open + 1;
            while (*next == ' ' || *next == '\t' || *next == '\r' || *next == '\n') next++;
            if (*next != ']') *p++ = ',';
        }
        strcpy(p, open + 1);
        memset(s, 0, 0xc);
        *(uint32_t *)s = (uint32_t)strlen(out);
    }
    free(extra);
    free(text);
    return s;
}

/* Rebuilds the inventory from the save. Returns the item vector for
 * InitInventoryForUser ({ptr, count, flags}), or NULL to start empty. */
static const void *inventory_restore_items(uint8_t *cache) {
    char path[MAX_PATH], bad[MAX_PATH];
    inventory_save_path(path, sizeof(path), "inventory.json");
    if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) {
        g_inv_fresh = 1;
        conlog("~ inventory: no save yet, starting empty");
    }
    uint8_t *reply = inventory_load_reply();
    uint8_t *resp = reply ? ((uint8_t *(*)(uint8_t **, void *))(g_game_base + 0x00A413A8))(&reply, cache + 0x38) : NULL;
    if (!rd_ok(resp, 0x40) && !g_arcade_off) {
        /* Don't let a bad arcade item cost the save: retry without them. */
        g_arcade_off = 1;
        conlog("~ arcade: the inventory didn't load with the adventure items, retrying without them");
        reply = inventory_load_reply();
        resp = reply ? ((uint8_t *(*)(uint8_t **, void *))(g_game_base + 0x00A413A8))(&reply, cache + 0x38) : NULL;
    }
    /* reply and resp stay allocated: the parsed items are cloned into the
     * inventory, and this runs once per launch. */
    if (g_inv_fresh) return rd_ok(resp, 0x40) ? resp + 0x20 : NULL;
    if (!rd_ok(resp, 0x40)) {
        inventory_save_path(bad, sizeof(bad), "inventory.bad.json");
        CopyFileA(path, bad, FALSE);
        g_inv_readonly = 1;
        conlog("~ inventory: could not parse the save (%s), kept a copy as inventory.bad.json"
               "; not saving this session so the save isn't replaced",
               reply ? "an item failed to load" : "no items key");
        return NULL;
    }
    inventory_save_path(bad, sizeof(bad), "inventory.prev.json");
    CopyFileA(path, bad, FALSE);
    conlog("~ inventory: loaded %u saved item(s)", *(uint32_t *)(resp + 0x28));
    return resp + 0x20;
}

static void inventory_save(int force) {
    static char *last;
    uint8_t *cache = *(uint8_t **)(g_game_base + 0x0462D760);
    if (!g_inv_svc || !cache || g_inv_readonly) return;
    uint8_t *inv = ((uint8_t *(*)(void *, uint32_t))(g_game_base + 0x009612EC))(cache, g_inv_user);
    if (!inv) return;
    uint8_t node[0x100] __attribute__((aligned(16))) = { 0 };
    ((void (*)(void *))(g_game_base + 0x007C5338))(node);
    ((void (*)(void *, void *, int))(g_game_base + 0x0095C700))(inv, node, 1);
    uint8_t *s = NULL;
    ((void (*)(void *, uint8_t **, int))(g_game_base + 0x00928200))(node, &s, 1);
    const char *text = s ? (const char *)s + 0xc : "";
    if (strstr(text, "\"items\"") && (force || !last || strcmp(last, text))) {
        char path[MAX_PATH], tmp[MAX_PATH];
        inventory_save_path(path, sizeof(path), "inventory.json");
        inventory_save_path(tmp, sizeof(tmp), "inventory.json.tmp");
        FILE *f = fopen(tmp, "wb");
        size_t len = strlen(text);
        if (f && fwrite(text, 1, len, f) == len && fclose(f) == 0 &&
            MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            free(last);
            last = _strdup(text);
            conlog("~ inventory: saved (%zu bytes)", len);
        } else {
            conlog("~ inventory: could not write %s", path);
        }
    }
    if (s) ((void (*)(uint8_t **, uint8_t **, void *, void *))(g_game_base + 0x002FF2CC))(
        &s, &s, g_game_base + 0x042BBC76, g_game_base + 0x042BBC77);
    ((void (*)(void *))(g_game_base + 0x00679A0C))(node);
}

/* Did the inventory change? Until v0.0.1 all of it was written as text every 3 s (4 MB, also in a fight) and compared with the last one: a hitch of 60 ms on
 * a fast PC, 100 and more on others, for everybody. Now a few items each frame (main thread), the same way (BazaarInventoryItem's ToJson FUN_140959710 and ToString),
 * only as a sum over all of them; the whole text is only made when that isn't the same as the last time. In the menus all are looked at about every 2 s, in a fight every
 * 20 to 30 s. The inventory: +8 the items, +0x10 their number. */
static void inventory_step(void) {
    static uint32_t at; static uint64_t sum, was; static int known; static ULONGLONG next;
    uint8_t *cache = *(uint8_t **)(g_game_base + 0x0462D760);
    if (!g_inv_svc || !cache || g_inv_readonly || (!at && GetTickCount64() < next)) return;
    uint8_t *inv = ((uint8_t *(*)(void *, uint32_t))(g_game_base + 0x009612EC))(cache, g_inv_user);
    if (!inv) return;
    LARGE_INTEGER t0, t, f;
    QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t0);
    LONGLONG most = f.QuadPart / (mods_in_match() ? 20000 : 2000);      /* 0.05 ms in a fight, else 0.5 ms (and always one item) */
    uint32_t n = *(uint32_t *)(inv + 0x10);
    uint8_t **items = n ? *(uint8_t ***)(inv + 8) : NULL;
    if (!rd_ok(items, 8)) n = 0;
    while (at < n) {
        uint8_t *it = items[at++], *s = NULL;
        if (!it) continue;
        uint8_t node[0x100] __attribute__((aligned(16))) = { 0 };
        ((void (*)(void *))(g_game_base + 0x007C5338))(node);
        ((void (*)(void *, void *))(g_game_base + 0x00959710))(it, node);
        ((void (*)(void *, uint8_t **, int))(g_game_base + 0x00928200))(node, &s, 1);
        uint64_t h = 14695981039346656037ull;
        for (const uint8_t *c = s ? s + 0xC : (const uint8_t *)""; *c; c++) h = (h ^ *c) * 1099511628211ull;
        sum += h ^ h >> 29;                          /* (added up: the order doesn't matter) */
        if (s) ((void (*)(uint8_t **, uint8_t **, void *, void *))(g_game_base + 0x002FF2CC))(&s, &s, g_game_base + 0x042BBC76, g_game_base + 0x042BBC77);
        ((void (*)(void *))(g_game_base + 0x00679A0C))(node);
        QueryPerformanceCounter(&t);
        if (t.QuadPart - t0.QuadPart >= most) break;
    }
    if (at < n) return;
    sum += n;
    if (!known || sum != was) inventory_save(0);     /* (writes only when the text is another one) */
    known = 1; was = sum; sum = 0; at = 0; next = GetTickCount64() + (mods_in_match() ? 10000 : 1000);
}

/* Offline Bazaar (client inventory/progression cache, DAT_14462d760). The
 * per-user OsdkBazaarService only starts its init (vtable +0xB0,
 * FUN_1409fe844) on the online path, so start it here. Its init state machine
 * then downloads checksum.json and the catalog files; patches 21a/21b make it
 * read them from the local download cache instead (bazaar_prepare_cache).
 * Once it reaches WaitForReadyToFetchInventory (state 5) it would fetch the
 * player inventory from the server: instead create it from the local save
 * (or empty) with BazaarData::InitInventoryForUser FUN_140961348(cache, user,
 * items), jump the init to State_Success (10, sets service+0x300
 * initialized) and replay the local campaign save. */
static int su_on(void);                          /* storyunlock.c */
static void su_all(uint8_t *svc);
static void bazaar_tick(void) {
    static int phase;
    static uint8_t *svc;
    static uint32_t user;
    if (phase == 2) return;
    if (phase == 1) {
        int state = ((int (*)(void *))(g_game_base + 0x00D396EC))(svc + 0x2f8);
        if (state != 5) return;
        uint8_t *cache = *(uint8_t **)(g_game_base + 0x0462D760);
        static const uint64_t no_items[2] = { 0, 0 };
        uint32_t uid = ((uint32_t (*)(void *))(g_game_base + 0x00697A90))(svc);
        const void *items = inventory_restore_items(cache);
        ((void (*)(void *, uint32_t, const void *))(g_game_base + 0x00961348))(cache, uid, items ? items : no_items);
        ((void (*)(void *, int))(g_game_base + 0x00D39708))(svc + 0x2f8, 10);
        phase = 2;
        conlog("~ bazaar: offline inventory created for user %u, service ready", uid);
        profile_restore(uid);
        campaign_replay(svc);
        if (su_on()) su_all(svc);
        g_inv_user = uid;
        g_inv_svc = svc;
        return;
    }
    if (*(void **)(g_game_base + 0x0462D760)) return;
    uint8_t *reg = *(uint8_t **)(g_game_base + 0x043739A8);
    if (!reg) return;
    user = ((uint32_t (*)(void *, int))(g_game_base + 0x00F1F0BC))(reg, 0);
    svc = ((uint8_t *(*)(uint32_t))(g_game_base + 0x009F2230))(user);
    if (!rd_ok(svc, 0x300)) return;
    phase = 1;
    game_console("gp_messagingshowmessage 0 \"Loading save...\"");
    /* Cache files are stored in the game's packed file format, so a plain
     * checksum.json can't be read back: write it with the init's own cache
     * writer FUN_1409fedcc(name, {begin, end}). Its type-1 entries match by
     * prefix (catalog.json), type-0/2 by exact name (settings_public.json,
     * store.json, store_loc_en.json). Logical names must not end in .bin:
     * "x.json" and "x" decode the cached x.bin, "x.bin" fails (and a failed
     * decode deletes the cached file). */
    static const char checksum[] =
        "{\"_version\":\"offline\",\"catalog.json\":\"0\",\"offers.json\":\"0\",\"bundles.json\":\"0\","
        "\"settings_public.json\":\"0\",\"store.json\":\"0\",\"store_loc_en.json\":\"0\"}";
    const char *vec[2] = { checksum, checksum + sizeof(checksum) - 1 };
    uint8_t wrote = ((uint8_t (*)(const char *, const char **))(g_game_base + 0x009FEDCC))("checksum.json", vec);
    conlog("~ bazaar: wrote offline checksum.json: %s", wrote ? "ok" : "FAILED");
    ((void (*)(void *))(g_game_base + 0x009FE844))(svc);
    conlog("~ bazaar: started offline init for user %u (service %p)", user, svc);
}

/* Tracing for the init's file processor (BazaarFileProcessTask): FUN_1409ff058
 * (service, verify) parses the file named at service+0x278 from the data
 * vector at service+0x288; FUN_1409fef0c parses JSON (node +0xd2 = valid,
 * +8 = member count). Note ReadDataFromFile consumes cached files: the init
 * writes them back only after they process successfully. */
static void gear_zero_costs(char *buf, size_t size);
typedef uint8_t (*pfn_BzProcess)(uint8_t *svc, char verify);
typedef uint8_t *(*pfn_BzJson)(uint64_t *vec);
static pfn_BzProcess orig_BzProcess;
static pfn_BzJson orig_BzJson;

static uint8_t hook_BzProcess(uint8_t *svc, char verify) {
    uint8_t *s = *(uint8_t **)(svc + 0x278);
    const char *name = rd_ok(s, 0x10) ? (const char *)s + 0xc : "(none)";
    uint64_t *vec = *(uint64_t **)(svc + 0x288);
    unsigned long long size = rd_ok(vec, 0x10) ? vec[1] - vec[0] : 0;
    /* Keep a copy of each decoded file in FHUnchained\analysis\. */
    if (size && size < (64u << 20) && strlen(name) < 64 && !strchr(name, '\\') && !strchr(name, '/')) {
        char path[MAX_PATH];
        GetModuleFileNameA(NULL, path, MAX_PATH);
        char *slash = strrchr(path, '\\');
        if (slash) {
            snprintf(slash + 1, MAX_PATH - (size_t)(slash + 1 - path), "%s\\analysis\\%s.dat", mod_dir(), name);
            FILE *f = fopen(path, "wb");
            if (f) {
                fwrite((void *)(uintptr_t)vec[0], 1, (size_t)size, f);
                fclose(f);
            }
        }
    }
    if (size && !strncmp(name, "settings_public", 15)) gear_zero_costs((char *)(uintptr_t)vec[0], (size_t)size);
    uint8_t r = orig_BzProcess(svc, verify);
    conlog("~ bazaar: process %.64s (%llu bytes, verify=%d) -> %d", name, size, verify, r);
    return r;
}

static uint8_t *hook_BzJson(uint64_t *vec) {
    uint8_t *node = orig_BzJson(vec);
    conlog("~ bazaar: json %llu bytes -> node %p valid=%d members=%d",
           rd_ok(vec, 0x10) ? (unsigned long long)(vec[1] - vec[0]) : 0ULL, node,
           rd_ok(node, 0xd8) ? node[0xd2] : -1, rd_ok(node, 0xd8) ? *(int *)(node + 8) : -1);
    return node;
}

static int install_bazaar_hooks(uint8_t *base) {
    static const uint8_t e_proc[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x55, 0x56, 0x57, 0x41, 0x54 };
    static const uint8_t e_json[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x50 };
    orig_BzProcess = (pfn_BzProcess)install_detour_to((void **)&orig_BzProcess, base + 0x009FF058, e_proc, sizeof(e_proc), (void *)hook_BzProcess, "BzProcessFile");
    orig_BzJson = (pfn_BzJson)install_detour_to((void **)&orig_BzJson, base + 0x009FEF0C, e_json, sizeof(e_json), (void *)hook_BzJson, "BzReadJson");
    static const uint8_t e_obj[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10, 0x4C, 0x89, 0x48, 0x20 };
    orig_BzObjective = (pfn_BzObjective)install_detour_to((void **)&orig_BzObjective, base + 0x00A041F8, e_obj, sizeof(e_obj), (void *)hook_BzObjective, "BzObjectiveEnd");
    InitializeCriticalSection(&g_profile_lock);
    profile_load();
    return orig_BzProcess || orig_BzJson || orig_BzObjective;
}

/* The init's reader deletes each cached file it reads and writes it back only
 * on success, so refill the download cache every launch from the backup in
 * <gamedir>\FHUnchained\bazaar_cache (saved from an online launch). The
 * init asks for the type-0/2 entries by their remote .json names, but the
 * cache reader maps "x.json" to the cached file x.bin, so every file is
 * restored under its .bin name. (Earlier builds wrote settings_public.json /
 * store.json / store_loc_en.json, which the reader never opens; that only
 * worked on a PC that still had the .bin files from an online launch.) The
 * files are encrypted but not tied to a PC. */
static void make_dirs(char *path);
static void bazaar_prepare_cache(void) {
    char dir[MAX_PATH], bak[MAX_PATH], src[MAX_PATH], dst[MAX_PATH];
    DWORD n = GetEnvironmentVariableA("ProgramData", dir, sizeof(dir));
    if (!n || n >= sizeof(dir) - 64) return;
    strcat(dir, "\\For Honor Data\\download\\bazaar\\public\\");
    GetModuleFileNameA(NULL, bak, MAX_PATH);
    char *slash = strrchr(bak, '\\');
    if (!slash) return;
    sprintf(slash + 1, "%s\\bazaar_cache\\", mod_dir());
    make_dirs(dir);
    static const char *const files[] = {
        "catalog.bin", "offers.bin", "bundles.bin", "settings_public.bin", "store.bin", "store_loc_en.bin",
    };
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
        snprintf(src, sizeof(src), "%s%s", bak, files[i]);
        snprintf(dst, sizeof(dst), "%s%s", dir, files[i]);
        if (GetFileAttributesA(dst) == INVALID_FILE_ATTRIBUTES)
            conlog("~ bazaar: restore %s: %s", files[i], CopyFileA(src, dst, TRUE) ? "ok" : "FAILED");
    }
}

/* Runs a game console command on the next console update (same queue as
 * the control channel). */
static int game_console_try(const char *cmd) {   /* 1 = queued */
    size_t n = strlen(cmd);
    int ok = 0;
    if (n >= CMD_LEN) return 0;
    EnterCriticalSection(&g_cmd_lock);
    int next = (g_cmd_tail + 1) % CMDQ_SIZE;
    if (next != g_cmd_head) {
        memcpy(g_cmdq[g_cmd_tail], cmd, n + 1);
        g_cmd_tail = next;
        ok = 1;
    }
    LeaveCriticalSection(&g_cmd_lock);
    return ok;
}
static void game_console(const char *cmd) { game_console_try(cmd); }

/* On-screen save status: the game's own HUD message while the local save
 * loads, cleared once inventory, profile, campaign and loadouts are in place
 * (or an error message for 10 s if the loadouts could not be reloaded). */
static ULONGLONG g_save_msg_clear_at;

static int g_set_maxplayers;
static int g_set_teamsize[5];   /* fh_teamsize: players in team 1-4 (0 = fh_maxplayers) */
/* Agent index ranges (FUN_140b75f44): players 0-15, bots 16-63, NPCs 64-199 (the agent handler's lists grow as
 * needed; the ranges are only these constants). fh_humans <1-32> moves the player/bot boundary inside 0-63:
 * fewer human slots = more bots (fh_humans 1: one player + 63 bots = 32v32 on one PC), more human slots = fewer
 * bots. Patched in the code (player end imm32 at rva 0xB75FA2, bot start imm32 at 0xB75F90), only outside a
 * match. 0 = the game's 16. */
static int g_set_humans;
static void teams_send(void);                     /* teamsel.c */
static void teams_recv(const char *t);
static int humans_slots(void) { return g_set_humans >= 1 && g_set_humans <= 32 ? g_set_humans : 16; }
/* fighters all teams together may have: the bot indices + the humans in the session (at least the host, at most
 * the human slots); the game's 16/48 split keeps the old 48. Defined after the session player list. */
static int fighters_max(void);
#define FIGHTERS_MAX fighters_max()
static int humans_apply(void) {               /* 1 = the code has the wanted split */
    uint8_t *pe = g_game_base + 0x00B75FA2, *bs = g_game_base + 0x00B75F90;
    if (pe[-3] != 0x41 || pe[-2] != 0xC7 || pe[-1] != 0x00 || bs[-2] != 0xC7 || bs[-1] != 0x02) return 0;
    uint32_t h = (uint32_t)humans_slots(), cur_e = *(uint32_t *)pe, cur_s = *(uint32_t *)bs, e = h - 1;
    if (cur_e > 31 || cur_s < 1 || cur_s > 32 || cur_s != cur_e + 1) return 0;     /* not the code we know */
    if (cur_e == e) return 1;
    if (!mem_patch_atomic(pe, &e, 4) || !mem_patch_atomic(bs, &h, 4)) return 0;
    conlog("~ settings: agent indices: players 0-%u, bots %u-63", e, h);
    return 1;
}

/* players a team will have: fh_teamsize, else fh_maxplayers, else the mode's own (4 assumed) */
static int team_size_planned(int team) {
    if (team >= 1 && team <= 4 && g_set_teamsize[team]) return g_set_teamsize[team];
    return g_set_maxplayers > 0 ? g_set_maxplayers : 4;
}

static void save_loaded_signal(int ok) {
    if (ok && g_set_maxplayers) {
        char cmd[CMD_LEN];
        snprintf(cmd, sizeof(cmd), "gp_messagingshowmessage 0 \"Max players per team: %d (fh_maxplayers 0 = default)\"",
                 g_set_maxplayers);
        game_console("gp_messagingclear");
        game_console(cmd);
        g_save_msg_clear_at = GetTickCount64() + 8000;
    } else if (ok) {
        game_console("gp_messagingclear");
    } else {
        game_console("gp_messagingclear");
        game_console("gp_messagingshowmessage 0 \"Save could not be loaded\"");
        g_save_msg_clear_at = GetTickCount64() + 10000;
    }
}

/* Leaving Arcade or Story to the main menu. Entering them switches the world
 * map manager (DAT_1446d4ef0, context at +0x1c8) to a singleplayer context:
 * 4 = arcade (FUN_1418791f4), 2 = campaign (FUN_1418790d8). Backing out
 * (WorldMapBack) enters the main-menu world-map state but offline:
 *  - the context isn't switched back, leaving that map behind the main menu
 *    (and the dev menu's return to main menu landing in the arcade overview);
 *  - the landing page is still on the Play > Singleplayer submenu they were
 *    opened from, so it shows no buttons (the empty map; Tab still works).
 * Fix: switch to the multiplayer context (1, FUN_14187918c, as the
 * multiplayer menu does) and reopen that submenu (back from it then reaches
 * the main menu, as in the retail flow). */
#define MSG_PLAYMENU_SINGLEPLAYER 0x046C9790
#define MSG_PLAYMENU_MULTIPLAYER  0x046CBA10

static int worldmap_context(void) {
    uint8_t *mgr = *(uint8_t **)(g_game_base + 0x046D4EF0);
    return rd_ok(mgr, 0x1d0) ? *(int *)(mgr + 0x1c8) : -1;
}

/* Back to the singleplayer menu: context 2/4 -> 1, then reopen the submenu.
 * Returns whether the submenu took the message. */
static int singleplayer_menu_restore(const char *why) {
    uint8_t *mgr = *(uint8_t **)(g_game_base + 0x046D4EF0);
    int ctx = worldmap_context(), switched = -1;
    if (ctx == 2 || ctx == 4)
        switched = ((char (*)(void *))(g_game_base + 0x0187918C))(mgr);
    char shown = orig_FlowPost ? orig_FlowPost(g_game_base + MSG_PLAYMENU_SINGLEPLAYER, NULL) : 0;
    conlog("~ %s: world map context %d%s, singleplayer menu %d", why, ctx,
           switched < 0 ? "" : switched ? " -> 1" : " (switch failed)", shown);
    return shown;
}

/* The world map's state machine logs every change through the engine log
 * (always hooked, see hook_engine_log), e.g.
 *   "WorldMapManagerStateMachine exiting WMMStateGroup_Active|WMMState_Active_CampaignGroup"
 *   "WorldMapManagerStateMachine entering WMMStateGroup_Active|WMMState_Active_MainMenu"
 * A restore is due when, within 3 s of a WorldMapBack, the map leaves a story
 * (_Campaign...) or arcade (_Arcade...) state and enters the main menu state
 * in the same change. The context can't be used for this: the game sometimes
 * sets it back to 1 itself and the submenu still stays empty. */
static void worldmap_state_line(const char *msg) {
    static const char pre[] = "WorldMapManagerStateMachine ";
    if (strncmp(msg, pre, sizeof(pre) - 1) != 0) return;
    msg += sizeof(pre) - 1;
    if (!strcmp(msg, "entering WMMStateGroup_Active|WMMState_Active_MainMenu")) {
        g_link_role = 0;                    /* back on the main menu: no session */
        lobby_left();
        InterlockedExchange(&g_wmm_main, 1);
        g_landed_at = GetTickCount64();
        g_worldmap_back_at = 0;
    } else if (!strncmp(msg, "entering ", 9)) {
        InterlockedExchange(&g_wmm_main, 0);   /* any other map state (a mode, loading, inactive) */
    }
}

/* The empty map (see g_last_submenu): a page close left no menu page open, nothing pushed one back
 * within 120 ms, and the world map shows the main menu (story/arcade first switch the map back,
 * so this waits for that). Then reopen the Play submenu the closed page came from. */
/* Menu pages open now (level-7 input locks of player 0; 1 = none). */
static uint8_t *ilock_mgr(void);
static int menu_pages_open(void) {
    uint8_t *lm = ilock_mgr();
    if (!lm) return -1;
    uint8_t *o = ((uint8_t *(*)(uint8_t *, int))(g_game_base + 0x0069BBF4))(lm, 0);
    return rd_ok(o, 0xd0) ? *(int *)(o + 0x88 + 7 * 4) - 1 : -1;
}

/* Open Play submenu `kind` (1 singleplayer, 2 multiplayer) if, right now, no menu page is open. */
static void menu_open_submenu(LONG kind, const char *why) {
    int pages = menu_pages_open();
    if (pages != 0) { conlog("~ menu (%s): %d page(s) open, left as it is", why, pages); return; }
    if (kind == 1) singleplayer_menu_restore(why);
    else if (kind == 2) {
        char shown = orig_FlowPost ? orig_FlowPost(g_game_base + MSG_PLAYMENU_MULTIPLAYER, NULL) : 0;
        conlog("~ %s: multiplayer menu %d", why, shown);
    }
}

/* Arrived on the main menu (from a match or loading) with a submenu asked for on the way: open it
 * if, 400 ms after the map got there, the game hasn't opened any page itself. */
static void menu_land_tick(void) {
    ULONGLONG landed = g_landed_at;
    if (!landed) return;
    ULONGLONG now = GetTickCount64();
    if (now - landed < 400) return;
    g_landed_at = 0;
    LONG kind = InterlockedExchange(&g_landing_request, 0);
    if (!kind || now - g_landing_request_at > 120000) return;    /* nothing asked for (or long ago) */
    menu_open_submenu(kind, "arrived on the main menu");
}

static void menu_gap_tick(void) {
    menu_land_tick();
    ULONGLONG gap = g_menu_gap_at;
    if (!gap) return;
    ULONGLONG now = GetTickCount64();
    if (now - gap > 15000) { g_menu_gap_at = 0; return; }          /* never settled on the main menu */
    if (now - gap < 120 || !g_wmm_main) return;
    g_menu_gap_at = 0;
    if (!g_page_close_at) return;                                   /* went forward since: not ours */
    g_page_close_at = 0;
    LONG kind = g_last_submenu;
    if (kind) menu_open_submenu(kind, kind == 1 ? "back to the singleplayer menu" : "back to the multiplayer menu");
    else conlog("~ menu: no page open after a close, but no Play submenu was opened (left as it is)");
}

/* Inactivity kick (0006000009 ReportLocal PlayerInactivity): GameplaySession
 * ReportLocalPlayerInactivity (FUN_140b93658) does nothing while byte
 * 0x144632564 is set: the debug option "GameplaySession - Do not kick players
 * for inactivity" (/noafk). Session setup copies it from the synced debug
 * flags (0x140B9FC63), so it is re-applied every second. fh_afkkick on/off;
 * default off (no kicks). */
static int g_afk_kick;

/* Change Look result for generated gear (hook_ModifyVisual): the page waits
 * for NotificationModifyItemResult with its request id, normally posted by
 * the service when the server answers (0x140A00AED: FUN_1409931e8(notif,
 * user, result, request id), vtable 0x1432FEA40, FUN_14078d584(event
 * manager DAT_1443721d8, notif)). Posted here, a tick after the request. */
static uint64_t g_loadout_heroes[64];   /* heroes whose loadouts were read */
static volatile LONG g_loadout_nheroes;
static volatile int g_gear_fetch_stage;   /* 0 = fetch hero gear + reload loadouts due */
static int gear_equip_live(void);
static int gear_remove_live(int idx);
static volatile LONG g_gear_notify_id;
static uint32_t g_gear_notify_user;
static volatile int g_gear_notify_hero;   /* hero idx + 1 whose look changed */
static int gear_after_look_change(int idx);

static void gear_notify_tick(void) {
    LONG rid = InterlockedExchange(&g_gear_notify_id, 0);
    if (!rid) return;
    int hero = g_gear_notify_hero;
    g_gear_notify_hero = 0;
    if (hero) gear_after_look_change(hero - 1);
    uint64_t notif[8] = { 0 };
    ((void *(*)(void *, uint32_t, void *, uint32_t))(g_game_base + 0x009931E8))(notif, g_gear_notify_user,
                                                                               g_game_base + 0x03E86030, (uint32_t)rid);
    notif[0] = (uint64_t)(uintptr_t)(g_game_base + 0x032FEA40);
    void *events = *(void **)(g_game_base + 0x043721D8);
    if (events) ((void (*)(void *, void *))(g_game_base + 0x0078D584))(events, notif);
    ((void (*)(void *))(g_game_base + 0x0065E974))(&notif[1]);
    conlog("~ gear: Change Look finished (request %ld)", rid);
}

static void link_start(void);
static void looks_tick(uint64_t player);         /* mixlooks.c */
static void looks_command(void *console, const char *a);
static int looks_host_state(void);
static void cheats_tick(void) {
    static DWORD last;
    DWORD now = GetTickCount();
    if (now - last < 1000) return;
    last = now;
    link_start();
    if (!g_afk_kick) *(volatile uint8_t *)(g_game_base + 0x04632564) = 1;
    emblem_autoselect_tick();
    emblem_reload_tick();
    emblem_rebuild_tick();
    gear_notify_tick();
    uint64_t id = local_player_id();
    if (id == (uint64_t)-1) return;
    bazaar_tick();
    if (g_save_msg_clear_at && GetTickCount64() >= g_save_msg_clear_at) {
        g_save_msg_clear_at = 0;
        game_console("gp_messagingclear");
    }
    /* The player's loadouts (gear, cosmetics, feats, executions, ...) are
     * copied from the Bazaar inventory into the UnitLoadoutCustomizationManager
     * DAT_1446bc8b8 when the player joins (FUN_14172d974 -> FUN_14110d9fc(mgr,
     * player, force)). Offline that runs before the saved inventory exists, so
     * load them again once it is restored. Right after the restore the
     * loader can still return before reading any loadout, so retry every
     * 2 s until it has looked one up (FindLoadout calls), up to a minute. */
    static int reload_tries;
    uint8_t *lmgr = *(uint8_t **)(g_game_base + 0x046BC8B8);
    if (g_inv_svc && reload_tries >= 0 && rd_ok(lmgr + 0x1d0, 1) && lmgr[0x1d0] && (now / 1000) % 2 == 0) {
        LONG before = g_findloadout_calls;
        ((void (*)(void *, uint64_t, int))(g_game_base + 0x0110D9FC))(lmgr, id, 1);
        int found = g_findloadout_calls != before;
        if (found || ++reload_tries >= 30) {
            conlog("~ inventory: loadouts %s from the restored inventory for player %016llX",
                   found ? "reloaded" : "NOT reloaded (loader never read one)", (unsigned long long)id);
            reload_tries = -1;
            save_loaded_signal(found || g_inv_fresh);
        }
    }
    /* Equipped real gear: the reload above checks each loadout's gear
     * against the game-side hero gear, which only has the Bazaar gear of a
     * hero after Facade::Inventory_FetchHeroGear (normally when its gear
     * screen opens), so those pieces showed unequipped after every start.
     * Fetch the gear of every hero with a loadout (FUN_140a12ad8(user,
     * hero) -> service vtable +0x120), then load the loadouts again. */
    static ULONGLONG gear_fetch_at;
    if (g_gear_equip_due && now >= g_gear_equip_due) {
        g_gear_equip_due = 0;
        g_gear_equip_pending = 0;
        int changed = gear_equip_live();
        if (g_gear_remove_idx >= 0) {
            changed += gear_remove_live(g_gear_remove_idx);
            g_gear_remove_idx = -1;
        }
        if (changed) g_gear_fetch_stage = 0;   /* fetch hero gear + reload loadouts below */
    }
    if (reload_tries == -1 && g_gear_fetch_stage == 0) {
        int n = 0;
        for (LONG i = 0; i < g_loadout_nheroes; i++)
            n += ((uint8_t (*)(uint32_t, uint64_t))(g_game_base + 0x00A12AD8))(0, g_loadout_heroes[i]) ? 1 : 0;
        conlog("~ gear: fetched hero gear for %d of %ld hero(es) with loadouts", n, (long)g_loadout_nheroes);
        g_gear_fetch_stage = 1;
        gear_fetch_at = now;
    } else if (g_gear_fetch_stage == 1 && now - gear_fetch_at >= 3000) {
        ((void (*)(void *, uint64_t, int))(g_game_base + 0x0110D9FC))(lmgr, id, 1);
        conlog("~ gear: loadouts reloaded with the hero gear");
        g_gear_fetch_stage = 2;
    }
    uint8_t *prog = *(uint8_t **)(g_game_base + 0x046D2718);
    if (prog && !((uint8_t (*)(void *, uint64_t))(g_game_base + 0x0172C5A8))(prog, id)) {
        ((void (*)(void *, uint64_t, int))(g_game_base + 0x0172C510))(prog, id, 1);
        conlog("~ cheats: unlock all progression on for player %016llX", (unsigned long long)id);
    }
    uint8_t *invmgr = *(uint8_t **)(g_game_base + 0x046BC8C0);
    uint8_t *inv = invmgr ? ((uint8_t *(*)(void *, uint64_t))(g_game_base + 0x01125044))(invmgr, id) : NULL;
    static int dev_gear = -1;
    if (dev_gear < 0) {
        char ini[MAX_PATH];
        inventory_save_path(ini, sizeof(ini), "gear.ini");
        dev_gear = (int)GetPrivateProfileIntA("all", "dev_gear", 1, ini);
        conlog("~ cheats: dev gear (Generate All Gear Locally) %s (gear.ini [all] dev_gear)", dev_gear ? "on" : "off");
    }
    if (dev_gear && rd_ok(inv + 0x38, 1) && !inv[0x38]) {
        ((void (*)(void *))(g_game_base + 0x011360E8))(inv);
        conlog("~ cheats: generated all gear locally (inventory %p)", inv);
    }
    if (reload_tries < 0) looks_tick(id);          /* once the loadouts are there */
}

/* Facade calls (game -> online Bazaar service) that change what a local save
 * must keep: loadouts/customization and campaign progress. Discovery only for
 * now: log the raw args (all integers/pointers; arg1 is the result struct),
 * plus 48 bytes behind pointer-looking args, to learn their formats. */
typedef uint64_t (*pfn_fac8)(uint64_t, uint64_t, uint64_t, uint64_t,
                             uint64_t, uint64_t, uint64_t, uint64_t);
static volatile LONG g_fac_logs = 0;

static void facade_note(const char *name, uint8_t *ra, const uint64_t *a, int n) {
    if (InterlockedIncrement(&g_fac_logs) > 2000) return;
    char line[700];
    int k = snprintf(line, sizeof(line), "~ facade %s from 0x%llX:", name,
                     (unsigned long long)(ra - g_game_base) + 0x140000000ULL);
    for (int i = 1; i < n; i++)
        k += snprintf(line + k, sizeof(line) - k, " a%d=%llX", i + 1, (unsigned long long)a[i]);
    conlog("%s", line);
    for (int i = 1; i < n; i++) {
        uint8_t *p = (uint8_t *)(uintptr_t)a[i];
        if (a[i] < 0x10000 || !rd_ok(p, 48)) continue;
        k = snprintf(line, sizeof(line), "~   a%d ->", i + 1);
        for (int j = 0; j < 48; j++)
            k += snprintf(line + k, sizeof(line) - k, " %02X", p[j]);
        conlog("%s", line);
    }
}

#define FACADE_HOOK(N, NARGS)                                                              \
    static pfn_fac8 orig_fac_##N;                                                          \
    static uint64_t hook_fac_##N(uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4,       \
                                 uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8) {     \
        uint64_t a[8] = { a1, a2, a3, a4, a5, a6, a7, a8 };                                \
        facade_note(#N, (uint8_t *)__builtin_return_address(0), a, NARGS);                 \
        return orig_fac_##N(a1, a2, a3, a4, a5, a6, a7, a8);                               \
    }
FACADE_HOOK(SetLoadout, 6)
FACADE_HOOK(SetLoadoutGear, 5)
FACADE_HOOK(SetLoadoutFeats, 6)
FACADE_HOOK(RemoveLoadoutGear, 5)
FACADE_HOOK(ModifyVisual, 4)
FACADE_HOOK(CampaignMissionEnd, 8)
FACADE_HOOK(CampaignObjectiveEnd, 8)
FACADE_HOOK(GameEnd, 6)
FACADE_HOOK(GetLastCompletedMission, 3)

/* Readers of the Bazaar loadouts (Inventory_GetHeroes FUN_14099b270(result,
 * player, out, heroFilter), Inventory_GetHero FUN_14099b0e8(result, player,
 * hero, out)): log who asks and when, the first calls only. */
static volatile LONG g_gethero_logs;
#define READ_HOOK(N)                                                                        \
    static pfn_fac8 orig_fac_##N;                                                           \
    static uint64_t hook_fac_##N(uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4,        \
                                 uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8) {      \
        if (InterlockedIncrement(&g_gethero_logs) <= 60)                                    \
            conlog("~ facade %s from 0x%llX: player=%u a3=%llX a4=%llX", #N,               \
                   (unsigned long long)((uint8_t *)__builtin_return_address(0) - g_game_base) + \
                       0x140000000ULL, (unsigned)a2, (unsigned long long)a3, (unsigned long long)a4); \
        return orig_fac_##N(a1, a2, a3, a4, a5, a6, a7, a8);                                \
    }
READ_HOOK(GetHeroes)
READ_HOOK(GetHero)
READ_HOOK(GetLoadout)

/* OsdkBazaarService loadout-selection getters (vtable +0xE8
 * Inventory_GetLoadoutLastEdited FUN_1409f6368, +0xF0 FUN_1409f6494;
 * (service, result, hero, int *index)): read the profile's
 * Loadout_LastEdited / _LastPlayed entry, 0 if that loadout doesn't exist. */
static volatile LONG g_lastsel_logs;
#define LASTSEL_HOOK(N)                                                                     \
    static pfn_fac8 orig_##N;                                                               \
    static uint64_t hook_##N(uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4,            \
                             uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8) {          \
        uint64_t r = orig_##N(a1, a2, a3, a4, a5, a6, a7, a8);                              \
        if (InterlockedIncrement(&g_lastsel_logs) <= 100)                                   \
            conlog("~ %s from 0x%llX: hero=%llX -> index %d", #N,                           \
                   (unsigned long long)((uint8_t *)__builtin_return_address(0) - g_game_base) + \
                       0x140000000ULL, (unsigned long long)a3,                              \
                   rd_ok((void *)(uintptr_t)a4, 4) ? *(int *)(uintptr_t)a4 : -1);           \
        return r;                                                                           \
    }
LASTSEL_HOOK(LoadoutLastEdited)
LASTSEL_HOOK(LoadoutLastPlayed)

/* Arcade quest start (UI Play: FUN_1418d0064 -> random FUN_141a5e250 /
 * weekly FUN_141a5eb38 -> FUN_141a5e308(mgr, adventure, hero); non-zero =
 * "An error has occurred"). Logs each step's result. */
static volatile LONG g_arc_logs;
#define ARC_HOOK(N)                                                                         \
    static pfn_fac8 orig_##N;                                                               \
    static uint64_t hook_##N(uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4,            \
                             uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8) {          \
        uint64_t r = orig_##N(a1, a2, a3, a4, a5, a6, a7, a8);                              \
        if (InterlockedIncrement(&g_arc_logs) <= 200)                                       \
            conlog("~ arcade %s(%llX, %llX, %llX) from 0x%llX -> %llX", #N,                 \
                   (unsigned long long)a1, (unsigned long long)a2, (unsigned long long)a3,  \
                   (unsigned long long)((uint8_t *)__builtin_return_address(0) - g_game_base) + \
                       0x140000000ULL, (unsigned long long)r);                              \
        return r;                                                                           \
    }
/* Session start FUN_141104a78(0, map, 1, 0, 0x14, options, -1): map +0x20
 * world, +0x28 division, +0x30 context, +0x38 location (as the arcade
 * launch FUN_141a5ec74 fills them). Logged to collect valid map tuples. */
/* Map struct +0x40 = session type (custom match FUN_141c40380: 1 = CREATE
 * ONLINE MATCH, 2 = local; arcade FUN_141a5ec74: 8), +0x5c..+0x60 flags
 * (online custom match sets +0x5f). fh_arcadecoop (experiment) makes arcade
 * launches use the online custom match values so a LAN player can join:
 * 1 = set +0x5f, 2 = also type 1. */
static int g_arcade_coop;
static char g_arcade_cur[64];      /* the custom quest on the Weekly card now ("" = the real weekly) */
/* fh_storycoop: the same rewrite for every other non-network launch (story
 * missions: FUN_141c9a024 / FUN_141dbf274 use type 2 = local or 7). The
 * dev custom match (FUN_141c40380) and arcade are left alone. */
static int g_story_coop;
static int g_story_match;    /* the current match was opened by fh_storycoop */
static volatile LONG g_sess_player_n;
static int fighters_max(void) {
    int h = humans_slots(), p = (int)g_sess_player_n;
    if (h == 16) return 48;
    if (p < 1) p = 1;
    if (p > h) p = h;
    return 64 - h + p;
}
#define STORY_JOIN_WAIT 20
static void sw_new(void);                       /* storywait.c */
static void sw_start(void);
static int sw_says(char *b, size_t n);
static int g_botwait;                            /* 1 armed, 2 waiting, 0 off: see hook_AgentsReady */
static uint64_t fm_options(uint8_t *m, uint8_t *o, int player, int a3, uint32_t a5);      /* flowcmd.c */
static pfn_fac8 orig_SessionStart;
static uint64_t hook_SessionStart(uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4,
                                  uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8) {
    uint8_t *m = (uint8_t *)(uintptr_t)a2;
    uint8_t *ra = (uint8_t *)__builtin_return_address(0);
    int arcade = ra >= g_game_base + 0x01A5EC74 && ra < g_game_base + 0x01A5EF00;
    int custom = ra >= g_game_base + 0x01C40380 && ra < g_game_base + 0x01C40800;
    int story = 0;
    uint8_t fm_opts[0x400] = { 0 };
    if (rd_ok(m, 0x64)) {
        int type = *(int *)(m + 0x40);
        if (arcade && g_arcade_coop) {
            m[0x5f] = 1;
            *(int *)(m + 0x40) = 1;
        } else if (!arcade && !custom && g_story_coop && type != 1) {
            conlog("~ story co-op: session type %d -> 1 (LAN joinable)", type);
            m[0x5f] = 1;
            *(int *)(m + 0x40) = 1;
            story = 1;
            if (!a6) a6 = fm_options(m, fm_opts, (int)a1, (int)(uint8_t)a3, (uint32_t)a5);
        }
        uint64_t *q = (uint64_t *)m;
        conlog("~ session start from 0x%llX: player %d type %d flags %02X %02X %02X %02X %02X arg3 %d%s: "
               "world %llu division %llu context %llu location %llu",
               (unsigned long long)(ra - g_game_base) + 0x140000000ULL, (int)a1, *(int *)(m + 0x40),
               m[0x5c], m[0x5d], m[0x5e], m[0x5f], m[0x60], (int)(uint8_t)a3,
               arcade && g_arcade_coop ? " (arcade co-op test)" : story ? " (story co-op)" : "",
               (unsigned long long)q[4], (unsigned long long)q[5], (unsigned long long)q[6],
               (unsigned long long)q[7]);
    }
    g_link_role = 1;                        /* this PC hosts (EnterSession follows at once) */
    g_story_match = 0; sw_new();
    lobby_left(); g_lobby_host = 1;         /* a new session is open to everybody */
    g_sess_start_at = GetTickCount64();
    /* a match others can join, with bots (map +0x5C): the game asks for the bots only once the fight is on, they came 20 s to a minute later (prop hunt had begun without them, 12-27). So they are waited for, as
     * for teams bigger than the mode's (hook_AgentsReady) */
    if (rd_ok(m, 0x64) && *(int *)(m + 0x40) == 1 && m[0x5c] && (custom || (a6 && a6 == (uint64_t)(uintptr_t)fm_opts))) { g_botwait = 1; conlog("~ bots: a LAN match: the bots come before the fight begins"); }
    uint64_t r = orig_SessionStart(a1, a2, a3, a4, a5, a6, a7, a8);
    if (a6 && a6 == (uint64_t)(uintptr_t)fm_opts) ((void (*)(void *))(g_game_base + 0x00B66D24))(fm_opts);
    return r;
}

/* Other session starts: story missions go through matchmaking (flow
 * StartCampaignMatch -> EnterMatchmaking -> StartLobby), not FUN_141104a78.
 * FUN_141104c9c(player, map, x) = same map struct, host side; FUN_141105274 /
 * FUN_1411054f4(player, found, map) = with a matchmaking result. All logged;
 * fh_storycoop rewrites the host one like hook_SessionStart. */
static void sess_log(const char *tag, uint8_t *m, uint8_t *ra, int rewrite) {
    if (!rd_ok(m, 0x64)) return;
    int type = *(int *)(m + 0x40);
    int changed = 0;
    if (rewrite && g_story_coop && type != 1) {
        m[0x5f] = 1;
        *(int *)(m + 0x40) = 1;
        changed = 1;
    }
    uint64_t *q = (uint64_t *)m;
    conlog("~ session %s from 0x%llX: type %d%s flags %02X %02X %02X %02X %02X: world %llu division %llu context %llu location %llu",
           tag, (unsigned long long)(ra - g_game_base) + 0x140000000ULL, type, changed ? " -> 1 (story co-op)" : "",
           m[0x5c], m[0x5d], m[0x5e], m[0x5f], m[0x60],
           (unsigned long long)q[4], (unsigned long long)q[5], (unsigned long long)q[6], (unsigned long long)q[7]);
}
static pfn_fac8 orig_SessHost, orig_SessFound1, orig_SessFound2, orig_SessMM, orig_SessLobby;
/* FUN_1411432c4(player, lobby, offline, x, y, z): match start from a lobby
 * (story missions: StartCampaignMatch -> matchmaking lobby). The usual map
 * struct is at lobby+0x28 (type +0x68, flag +0x87); offline != 0 forces type
 * 8 (adventure = BeginSession_Offline, like solo arcade). fh_storycoop: clear
 * "offline" (doing its FUN_1410fee80(player) ourselves) and use the online
 * custom match values (type 1, +0x5f), as fh_arcadecoop does. */
static uint64_t hook_SessLobby(uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4,
                               uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8) {
    uint8_t *lob = (uint8_t *)(uintptr_t)a2;
    uint8_t *ra = (uint8_t *)__builtin_return_address(0);
    if (rd_ok(lob, 0x90)) {
        uint8_t *m = lob + 0x28;
        int type = *(int *)(m + 0x40), offline = (uint8_t)a3, changed = 0;
        /* 1: dev custom match type 1 (checked in a match 2026-11-07: partner
         * joins via JOIN MATCH; must be in before the start, see
         * hook_StartTime); 2: keep the story type 5 online (LAN session
         * type 10, which JOIN MATCH does not list: test only). */
        if (g_story_coop && (offline || (g_story_coop == 1 && type != 1))) {
            if (offline) ((void (*)(uint64_t))(g_game_base + 0x010FEE80))(a1);
            a3 &= ~0xFFULL;
            m[0x5f] = 1;
            if (g_story_coop == 1) *(int *)(m + 0x40) = 1;
            changed = g_story_coop;
        }
        g_story_match = changed;
        uint64_t *q = (uint64_t *)m;
        conlog("~ session lobby from 0x%llX: player %d type %d offline %d%s flags %02X %02X %02X %02X: world %llu division %llu context %llu location %llu",
               (unsigned long long)(ra - g_game_base) + 0x140000000ULL, (int)a1, type, offline,
               changed == 1 ? " -> type 1 online (story co-op)" : changed ? " -> online, type kept (story co-op 2 test)" : "", m[0x5c], m[0x5d], m[0x5e], m[0x5f],
               (unsigned long long)q[4], (unsigned long long)q[5], (unsigned long long)q[6], (unsigned long long)q[7]);
    }
    /* this PC starts the match (EnterSession comes inside). Until 2027-01-01 a story mission counted as joined: it waited for a host's lists (moves, modifiers) that never came */
    sw_new();
    g_link_role = 1; g_sess_start_at = GetTickCount64(); lobby_left(); g_lobby_host = 1;
    uint64_t r = orig_SessLobby(a1, a2, a3, a4, a5, a6, a7, a8);
    conlog("~ session lobby -> result %d", (int)r);
    return r;
}
/* FUN_141104fcc(player, x, mm, kind, y): matchmaking session create; kind 1/2/3
 * -> session type 0/6/5. Logged only. */
static uint64_t hook_SessMM(uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4,
                            uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8) {
    uint64_t r = orig_SessMM(a1, a2, a3, a4, a5, a6, a7, a8);
    conlog("~ session matchmaking from 0x%llX: player %d kind %d -> result %d",
           (unsigned long long)((uint8_t *)__builtin_return_address(0) - g_game_base) + 0x140000000ULL,
           (int)a1, (int)a4, (int)r);
    return r;
}
static uint64_t hook_SessHost(uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4,
                              uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8) {
    sess_log("host", (uint8_t *)(uintptr_t)a2, (uint8_t *)__builtin_return_address(0), 1);
    return orig_SessHost(a1, a2, a3, a4, a5, a6, a7, a8);
}
static uint64_t hook_SessFound1(uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4,
                                uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8) {
    sess_log("found-1", (uint8_t *)(uintptr_t)a3, (uint8_t *)__builtin_return_address(0), 0);
    return orig_SessFound1(a1, a2, a3, a4, a5, a6, a7, a8);
}
static uint64_t hook_SessFound2(uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4,
                                uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8) {
    sess_log("found-2", (uint8_t *)(uintptr_t)a3, (uint8_t *)__builtin_return_address(0), 0);
    return orig_SessFound2(a1, a2, a3, a4, a5, a6, a7, a8);
}

/* Leaving an online/LAN match (the joiner, or a lost session) goes through
 * a connection-check flow state: its enter FUN_1416a19a4 starts a timer
 * (tunable, 60 s) and only the timeout FUN_1416a19e0 (ConnectionCheckTimeout)
 * moves on to the main menu, since offline no check ever answers. Restart
 * the timer at 1 s so "processing" ends right away. */
#define CONN_CHECK_SECONDS 1.0f
typedef void (*pfn_ConnCheckEnter)(uint8_t *state);
static pfn_ConnCheckEnter orig_ConnCheckEnter;
static void hook_ConnCheckEnter(uint8_t *state) {
    orig_ConnCheckEnter(state);
    ((void (*)(void *, float, float))(g_game_base + 0x007717F0))(state + 0x48, CONN_CHECK_SECONDS, 0.0f);
    conlog("~ connection check: timeout shortened to %.0f s (offline)", (double)CONN_CHECK_SECONDS);
}

/* Custom arcade quest on the Weekly card (fh_arcade, see custom_text_set). */
static int g_custom_botlevel; /* 0 = from hero gear (game default), 1..4 */
static volatile LONG g_custom_active;

/* Quest start FUN_141a5e308(mgr, adventure, heroLevel): logs the adventure
 * definition (+0x10 -> handle +0x10) and its encounters (+0xa8, 0x30 each,
 * count +0xb0; entry +0 -> handle +0x10 = definition id). The enemies' bot
 * level is clamp(heroLevel / 36, 0, 4); a custom quest's botLevel replaces
 * it when started from the Weekly card (FUN_141a5eb38, return 0x141A5EB79). */
static volatile LONG g_arcm_on;                /* arcmods.c */
static pfn_fac8 orig_ArcStart;
static uint64_t hook_ArcStart(uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4,
                              uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8) {
    if (g_custom_active && g_custom_botlevel &&
        (uint8_t *)__builtin_return_address(0) == g_game_base + 0x01A5EB79)
        a3 = (uint64_t)g_custom_botlevel * 36;
    g_arcm_on = g_custom_active && (uint8_t *)__builtin_return_address(0) == g_game_base + 0x01A5EB79;      /* arcmods.c */
    uint8_t *adv = (uint8_t *)(uintptr_t)a2;
    char line[400] = "";
    if (rd_ok(adv, 0xb8)) {
        uint8_t *h = *(uint8_t **)(adv + 0x10);
        int k = snprintf(line, sizeof(line), "adventure %llu, encounters:",
                         rd_ok(h, 0x18) ? (unsigned long long)*(uint64_t *)(h + 0x10) : 0ULL);
        uint8_t *list = *(uint8_t **)(adv + 0xa8);
        unsigned cnt = *(uint32_t *)(adv + 0xb0) & 0x3fff;
        for (unsigned i = 0; i < cnt && i < 12 && rd_ok(list + i * 0x30, 8); i++) {
            uint8_t *eh = *(uint8_t **)(list + i * 0x30);
            k += snprintf(line + k, sizeof(line) - k, " %llu",
                          rd_ok(eh, 0x18) ? (unsigned long long)*(uint64_t *)(eh + 0x10) : 0ULL);
        }
    }
    uint64_t r = orig_ArcStart(a1, a2, a3, a4, a5, a6, a7, a8);
    conlog("~ arcade start: %s (hero level %llu) -> %llu", line, (unsigned long long)a3, (unsigned long long)r);
    return r;
}
ARC_HOOK(ArcEncounter)
ARC_HOOK(ArcEncounter2)

/* Modifier levels: FUN_141a608cc reads each bot's / the player's
 * "*modifierSlot_N_choices" ids and takes their levels from the encounter's
 * slots (0/1/2 = shown as I/II/III; slots beyond the encounter's get 0), then
 * pairs them in FUN_141a60714(dest, levelsDest, {u64 *ids, count}, {u32
 * *levels, count}). Custom quests pick a level by adding L << 56 (L = 1..3
 * for I..III) to the modifier id; decode it here before the pairing. */
typedef void (*pfn_ModPair)(void *dest, void *levelsDest, uint64_t *ids, uint64_t *levels);
static pfn_ModPair orig_ModPair;

static void hook_ModPair(void *dest, void *levelsDest, uint64_t *ids, uint64_t *levels) {
    if (rd_ok(ids, 0x10) && rd_ok(levels, 0x10)) {
        uint64_t *id = (uint64_t *)(uintptr_t)ids[0];
        uint32_t *lv = (uint32_t *)(uintptr_t)levels[0];
        unsigned n = (unsigned)ids[1] & 0x3fff, nl = (unsigned)levels[1] & 0x3fff;
        for (unsigned i = 0; i < n && i < 4 && rd_ok(id + i, 8); i++) {
            unsigned l = (unsigned)(id[i] >> 56);
            if (!l) continue;
            id[i] &= 0x00FFFFFFFFFFFFFFULL;
            if (l <= 3 && i < nl && rd_ok(lv + i, 4)) lv[i] = l - 1;
        }
    }
    orig_ModPair(dest, levelsDest, ids, levels);
}
ARC_HOOK(ArcLaunch)
ARC_HOOK(ArcPickRandom)

/* ---- Modifiers in any mode (fh_mods) -------------------------------------
 * FUN_141519ff4(ctrl) runs when a fighter spawns (fighter = ctrl+0x10) and
 * adds its spawn modifiers; at the end it applies the arcade chapter's ones
 * (FUN_14151c23c -> FUN_14151b090(ctrl, *DAT_144631d70, fighter, descriptor,
 * 0x12 = ModifierOriginType_GameModeExternal, 0, levels, 0, 0, 0)). Custom
 * matches have no chapter, so nothing. We add our list the same way after it.
 * It runs inside the fight simulation on every PC, so every PC must have the
 * same list (fh_mods on each PC) to stay in sync.
 * Modifier data has to be loaded with the match: the match's data list is
 * collected by FUN_1417482c0 -> FUN_141a5fbe8(adventureMgr, deps), which adds
 * the arcade chapter's ids with FUN_1410460e8(deps, id, 0) inside the
 * allocator scope FUN_140658a6c/FUN_140658a8c ... FUN_140658aac. We add ours
 * there too, so the list has to be set before the match loads.
 * Descriptor = id -> handle FUN_14076c654(&DAT_143e85c60, id, 0) (+0 object,
 * +0xc flags: bit 26 valid, bit 28 loaded). Levels like arcade: one value per
 * descriptor effect (desc+0x38 array, count +0x40; each effect's handle at
 * +8, its level count at object+0x40), clamped, padded to 10, count byte. */
enum { FHM_ALL = 0, FHM_PLAYERS = 1, FHM_BOTS = 2, FHM_TEAM1 = 3, FHM_TEAM2 = 4, FHM_NAMED = 5,
       FHM_TEAM3 = 6, FHM_TEAM4 = 7, FHM_WHO_MAX = 7 };

static const char *mods_target_text(const struct fhmod *m) {
    switch (m->who) {
    case FHM_PLAYERS: return "players";
    case FHM_BOTS:    return "bots";
    case FHM_TEAM1:   return "team 1";
    case FHM_TEAM2:   return "team 2";
    case FHM_TEAM3:   return "team 3";
    case FHM_TEAM4:   return "team 4";
    case FHM_NAMED:   return m->target;
    default:          return "everyone";
    }
}

/* Who a fighter is, from game data every PC has the same (so all PCs pick the
 * same fighters): player = fighter+0x660; team = *(player+0x58)+8, else
 * fighter+0x784 (the fighter's vtable +0x148 getter FUN_141525f44); name =
 * like FUN_14174fddc (kill-streak "PlayerName"): info = player+0x18, its
 * +0x50 (display name) or +0x48 string object, text at +0xc when its first
 * int is non-zero. Both names are kept for matching. */
struct fighter_who { int team; const char *name1, *name2; };

static const char *fw_str(const uint8_t *s) {
    if (!rd_ok(s, 0x10) || !*(const int *)s) return NULL;
    const char *t = (const char *)s + 0xc;
    for (int i = 0; i < 64; i++) {
        if (!rd_ok(t + i, 1)) return NULL;
        if (!t[i]) return i ? t : NULL;
    }
    return NULL;
}

/* The game sometimes gives two bots the same name (2026-12-22: "[BOT]Laddai" twice in one wave), and mods and commands know a fighter by his
 * name. Their internal names (name2, "Bot-18") are different: the second one of a name becomes "[BOT]Laddai 19". One list a match. */
static struct { char name1[48], name2[24], shown[64]; } g_fw_names[256];
static int g_fw_n;
static SRWLOCK g_fw_lock = SRWLOCK_INIT;
static const char *fw_unique(const char *n1, const char *n2) {
    const char *r = n1;
    int same = 0, i;
    AcquireSRWLockExclusive(&g_fw_lock);
    for (i = 0; i < g_fw_n; i++) {
        if (strcmp(g_fw_names[i].name1, n1)) continue;
        if (!strcmp(g_fw_names[i].name2, n2)) break;
        same = 1;
    }
    if (i == g_fw_n && i < 256 && strlen(n1) < 48 && strlen(n2) < 24) {
        strcpy(g_fw_names[i].name1, n1); strcpy(g_fw_names[i].name2, n2);
        if (same) snprintf(g_fw_names[i].shown, 48, "%s %s", n1, n2 + 4); else strcpy(g_fw_names[i].shown, n1);
        g_fw_n++;
    }
    if (i < g_fw_n) r = g_fw_names[i].shown;
    ReleaseSRWLockExclusive(&g_fw_lock);
    return r;
}
static void fw_reset(void) { AcquireSRWLockExclusive(&g_fw_lock); g_fw_n = 0; ReleaseSRWLockExclusive(&g_fw_lock); }

static void fighter_who_get(uint8_t *f, struct fighter_who *w) {
    w->team = -1; w->name1 = w->name2 = NULL;
    uint8_t *pl = rd_ok(f + 0x660, 8) ? *(uint8_t **)(f + 0x660) : NULL;
    uint8_t *tm = pl && rd_ok(pl + 0x58, 8) ? *(uint8_t **)(pl + 0x58) : NULL;
    if (tm && rd_ok(tm + 8, 4)) w->team = *(int *)(tm + 8);
    else if (rd_ok(f + 0x784, 4)) w->team = *(int *)(f + 0x784);
    uint8_t *info = pl && rd_ok(pl + 0x18, 8) ? *(uint8_t **)(pl + 0x18) : NULL;
    if (info && rd_ok(info + 0x58, 8)) {
        w->name1 = fw_str(*(uint8_t **)(info + 0x50));
        w->name2 = fw_str(*(uint8_t **)(info + 0x48));
        if (w->name2 && w->name1 && !strcmp(w->name1, w->name2)) w->name2 = NULL;
        if (!w->name1) { w->name1 = w->name2; w->name2 = NULL; }
        if (w->name1 && w->name2 && !strncmp(w->name2, "Bot-", 4)) w->name1 = fw_unique(w->name1, w->name2);
    }
}

/* kind: 1 player, 2 bot */
static int mods_target_hit(const struct fhmod *m, int kind, const struct fighter_who *w) {
    switch (m->who) {
    case FHM_PLAYERS: return kind == 1;
    case FHM_BOTS:    return kind == 2;
    case FHM_TEAM1:   return w->team == 1;
    case FHM_TEAM2:   return w->team == 2;
    case FHM_TEAM3:   return w->team == 3;
    case FHM_TEAM4:   return w->team == 4;
    case FHM_NAMED:   return m->target[0] && ((w->name1 && !_stricmp(w->name1, m->target)) ||
                                              (w->name2 && !_stricmp(w->name2, m->target)));
    default:          return 1;
    }
}

/* fh_mods add words: 0 level 1-3, 1 all, 2 players, 3 bots, 4 team1, 5 team2,
 * 6 "for", 7 team3, 8 team4, -1 anything else (whole words only) */
static int mods_word_kind(const char *s) {
    static const char *w[] = { "all", "players", "bots", "team1", "team2", "for", "team3", "team4" };
    size_t l = 0;
    while (s[l] && s[l] != ' ') l++;
    if (l == 1 && s[0] >= '1' && s[0] <= '3') return 0;
    for (int i = 0; i < 8; i++)
        if (strlen(w[i]) == l && !_strnicmp(s, w[i], l)) return i + 1;
    return -1;
}
static volatile LONG g_mods_logs;
/* The list frozen when the match loads (hook_ModDeps): the fight only uses this
 * copy, so a list change during a match (fh_mods on the host, or the host's
 * list arriving a moment later on another PC) can't make the PCs differ. */
/* A PC that joined a session uses the host's list (every PC must apply the
 * same modifiers or the fight simulations go apart: "Unable to recover
 * simulation"); otherwise its own. */
static struct fhmod *mods_active(LONG *n) {
    if (g_link_role == 2 && g_hmods_at) { *n = g_hmods_n; return g_hmods; }
    *n = g_mods_n;
    return g_mods;
}

typedef void (*pfn_ModSpawn)(void *ctrl);
static pfn_ModSpawn orig_ModSpawn;
typedef void (*pfn_ModDeps)(void *mgr, void *deps);
static pfn_ModDeps orig_ModDeps;

/* Handle flags (+0xc): bit 26 set = invalid (the game asserts on it), bit 28 =
 * loaded. The game reads +0 directly on its simulation thread (TLS state 3)
 * and only checks bit 28 elsewhere; a non-null object pointer is what matters. */
static uint8_t *handle_obj(void *h) {
    if (!rd_ok(h, 0x10)) return NULL;
    uint32_t fl = *(uint32_t *)((uint8_t *)h + 0xc);
    if ((fl >> 26) & 1) return NULL;
    uint8_t *o = *(uint8_t **)h;
    return rd_ok(o, 0x20) ? o : NULL;
}

/* ---- Mid-match changes and "this life only" --------------------------------
 * Sim time = *(u32 *)DAT_144631d70 in ms. The event loop FUN_140bee234 runs the
 * 30 Hz tick FUN_140bee710 at x00/x33/x66 ms, for normal play and for rollback
 * replays alike. Each fighter's modifier controller (fighter+0x4ce0, vtable
 * 0x1433e16f8) updates every tick in vtable slot 8 = FUN_14151d2e0:
 * hook_ModUpd applies the changes scheduled for exactly this sim time there,
 * so every PC (and every replay) does it at the same moment, for every fighter
 * (also ones a PC that joined mid-match never saw spawn). The host picks the
 * time about 1 s ahead (on a 100 ms step, always a tick) and sends it over the
 * FHU link (EV). Remove = FUN_14151b33c(ctrl, time, &{descriptor, 0, origin,
 * 0}) (instance +0x90 descriptor, +0xa8 origin; 0x15 = any origin). Death
 * FUN_141536d94 calls FUN_14151b7f8(ctrl, time), which removes the game's own
 * "remove on death" modifiers (descriptor flag +0xf3): hook_ModDeath removes
 * our "life" ones there. A Dominion respawn keeps the same fighter and doesn't
 * run the spawn routine, so modifiers stay unless removed. */
#define FHE_MAX 256
enum { FHE_ADD = 1, FHE_REMOVE = 2 };
struct fhev { struct fhmod m; uint32_t t; int op; int seq; };
static struct fhev g_mev[FHE_MAX];            /* this match's changes, in arrival order */
static volatile LONG g_mev_n;
static int g_mev_seq;                         /* the host's order */
static volatile ULONGLONG g_upd_seen;         /* last controller update (= a match is running) */
static volatile LONG g_mev_logs, g_upd_logs, g_death_logs;
static void link_send_events(void);

/* sim time: only valid inside the simulation (spawn, update, death hooks);
 * outside it reads 0. From other threads use sim_seen(): the latest time an
 * update ran at in this match. */
static uint32_t sim_time(void) { return *(volatile uint32_t *)(g_game_base + 0x04631D70); }
/* Settings of a mod that change the fight itself: they go with the rules (rules.c), so that every PC of a LAN switches in the same step. _now = in
 * this step, for the simulation's hooks; g_ffa, g_ft_lock and g_rk_team are the last word, for everything that is only shown */
enum { RX_FFA, RX_FEATS, RX_KEEP, RX_N };          /* free_for_all 1, lock_feats 1, keep_round the team or 9 = nobody can win */
static int rule_extra_now(int x);                  /* 0 = off */
static void rule_extra_set(int x, int v);          /* host */
static volatile LONG g_sim_max;
static uint32_t sim_seen(void) { return (uint32_t)g_sim_max; }
static int mods_in_match(void) { ULONGLONG u = g_upd_seen; return u && GetTickCount64() - u < 1500; }

/* descriptor of an entry (handle looked up once and kept: one reference) */
static uint8_t *mod_desc(struct fhmod *m) {
    void *h = m->handle;
    if (!h) {
        h = ((void *(*)(void *, uint64_t, uint64_t))(g_game_base + 0x0076C654))(g_game_base + 0x03E85C60, m->id, 0);
        m->handle = h;
    }
    return handle_obj(h);
}

struct modlv { uint32_t lv[10]; uint8_t n; };
static void mod_levels(uint8_t *desc, int level, struct modlv *L) {
    memset(L, 0, sizeof(*L));
    uint32_t cnt = rd_ok(desc, 0x48) ? (*(uint32_t *)(desc + 0x40) & 0x3fff) : 0;
    uint8_t **fx = cnt ? *(uint8_t ***)(desc + 0x38) : NULL;
    uint32_t last = (uint32_t)level;
    for (uint32_t k = 0; k < cnt && k < 10; k++) {
        uint8_t *o = rd_ok(fx + k, 8) && rd_ok(fx[k], 0x10) ? handle_obj(*(void **)(fx[k] + 8)) : NULL;
        uint32_t mx = o && rd_ok(o, 0x48) ? (*(uint32_t *)(o + 0x40) & 0x3fff) - 1 : 0;
        last = (uint32_t)level <= mx ? (uint32_t)level : mx;
        L->lv[L->n++] = last;
    }
    while (L->n < 10) L->lv[L->n++] = last;
}

static char mod_add(void *ctrl, uint8_t *f, uint8_t *desc, int level, uint32_t t) {
    struct modlv L;
    mod_levels(desc, level, &L);
    return ((char (*)(void *, uint32_t, void *, void *, uint32_t, uint64_t, void *, uint64_t, uint64_t, uint64_t))
            (g_game_base + 0x0151B090))(ctrl, t, f, desc, 0x12, 0, &L, 0, 0, 0);
}

static void mod_remove(void *ctrl, uint8_t *desc, uint32_t t) {
    struct { void *desc; uint64_t a; uint32_t origin, pad; uint64_t b; uint64_t flag; } F = { desc, 0, 0x12, 0, 0, 1 };
    ((void (*)(void *, uint32_t, void *))(g_game_base + 0x0151B33C))(ctrl, t, &F);
}

/* g_mev indexes sorted by (time, host's order): the same order on every PC */
static int mev_order(int *ord, LONG ne) {
    int n = 0;
    for (LONG i = 0; i < ne && i < FHE_MAX; i++) {
        int j = n++;
        while (j > 0 && (g_mev[ord[j - 1]].t > g_mev[i].t ||
                         (g_mev[ord[j - 1]].t == g_mev[i].t && g_mev[ord[j - 1]].seq > g_mev[i].seq))) {
            ord[j] = ord[j - 1];
            j--;
        }
        ord[j] = (int)i;
    }
    return n;
}

/* What our lists give a fighter at sim time s: the match list (its "life"
 * entries only when with_life), then this match's changes made up to s
 * ("life" changes never: they only apply at their own moment). The last word
 * per modifier wins. */
/* A fighter has 30 places for modifiers (players and bots 20 + 10, soldiers 6), the game's own from feats, boosts and revenge among them; one that finds none free is refused, without a word
 * (12-25: 37 handed out, 10 refused). The list is made with the fighter's state, FUN_1414ff154: "and edi,0xa / add edi,0x14", and can have up to 160: above 32 it takes its longer bit field
 * (FUN_1415b98d8). So 20 becomes 50. The same on every PC of a LAN match, like all of the mod; without modifiers nothing is different. */
static void mod_places_install(uint8_t *base) {
    static const uint8_t x[] = { 0x83, 0xE7, 0x0A, 0x83, 0xC7, 0x14 }, y[] = { 0x83, 0xE7, 0x0A, 0x83, 0xC7, 0x32 };
    uint8_t *p = base + 0x014FFE94;
    int ok = !memcmp(p, x, sizeof(x)) && mem_patch(p, y, sizeof(y));
    conlog(ok ? "~ mods: 60 places for modifiers on a fighter (the game has 30)" : "! mods: a fighter keeps the game's 30 places for modifiers");
}
#define MODSET_MAX (FHM_MAX + 160)             /* (each modifier once) */
struct modset { int n; struct fhmod *src[MODSET_MAX]; int on[MODSET_MAX]; };
static void modset_put(struct modset *S, struct fhmod *m, int on) {
    for (int k = 0; k < S->n; k++)
        if (S->src[k]->id == m->id) { S->src[k] = m; S->on[k] = on; return; }
    if (S->n < MODSET_MAX) { S->src[S->n] = m; S->on[S->n] = on; S->n++; }
}
static struct fhmod g_match_mods[FHM_MAX];
static volatile LONG g_match_mods_n;
static void mods_state(int kind, const struct fighter_who *w, uint32_t s, int with_life, struct modset *S) {
    S->n = 0;
    LONG nb = g_match_mods_n;
    for (LONG i = 0; i < nb && i < FHM_MAX; i++) {
        struct fhmod *m = &g_match_mods[i];
        if ((m->life && !with_life) || !mods_target_hit(m, kind, w)) continue;
        modset_put(S, m, 1);
    }
    int ord[FHE_MAX];
    int ne = mev_order(ord, g_mev_n);
    for (int k = 0; k < ne; k++) {
        struct fhev *e = &g_mev[ord[k]];
        if (e->t > s || e->m.life || !mods_target_hit(&e->m, kind, w)) continue;
        modset_put(S, &e->m, e->op == FHE_ADD);
    }
}

/* All arcade modifiers in the builder data ({"id":..,"name":..,"internal":..}),
 * loaded with every match so any of them can be added mid-match. */
static int mod_all_ids(uint64_t *out, int max) {
    static uint64_t ids[160];
    static int n = -1;
    if (n < 0) {
        n = 0;
        char path[MAX_PATH];
        mod_file(path, "tools\\arcade_builder_data.js");
        FILE *fp = fopen(path, "rb");
        if (fp) {
            fseek(fp, 0, SEEK_END);
            long sz = ftell(fp);
            fseek(fp, 0, SEEK_SET);
            char *buf = sz > 0 ? (char *)malloc((size_t)sz + 1) : NULL;
            if (buf) {
                buf[fread(buf, 1, (size_t)sz, fp)] = 0;
                for (char *q = strstr(buf, "{\"id\":\""); q && n < 160; q = strstr(q + 1, "{\"id\":\"")) {
                    char *end = strchr(q, '}');
                    char *in = strstr(q, "\"internal\":");      /* true/false */
                    if (!end || !in || in > end) continue;
                    uint64_t id = _strtoui64(q + 7, NULL, 10);
                    if (id) ids[n++] = id;
                }
                free(buf);
            }
            fclose(fp);
        }
    }
    int k = 0;
    for (int i = 0; i < n && k < max; i++) out[k++] = ids[i];
    return k;
}

/* Host (or alone), during a match: a change for everyone about 1 s from now,
 * on a 100 ms step (always a tick). Returns its sim time, 0 if full. */
/* A place for one more change. When all are used, the place of an old one that a later change of the same modifier for the same target has replaced (both long past): a mode with many rounds gives and
 * takes the same ones again and again. -1 = none */
static int mev_place(void) {
    LONG n = g_mev_n;
    uint32_t now = sim_seen();
    if (n < FHE_MAX) return (int)n;
    for (int i = 0; i < FHE_MAX; i++) {
        const struct fhev *a = &g_mev[i];
        if (a->m.life || a->t + 5000 > now) continue;
        for (int j = 0; j < FHE_MAX; j++) {
            const struct fhev *b = &g_mev[j];
            if (j == i || b->m.life || b->m.id != a->m.id || b->m.who != a->m.who || strcmp(b->m.target, a->m.target) || b->t + 5000 > now) continue;
            if (b->t > a->t || (b->t == a->t && b->seq > a->seq)) return i;
        }
    }
    return -1;
}
static void mev_put(int i, const struct fhmod *m, uint32_t t, int op, int seq) {
    g_mev[i].t = 0xFFFFFFFF;               /* (the fight reads it meanwhile: not yet) */
    MemoryBarrier();
    g_mev[i].m = *m;
    g_mev[i].m.handle = NULL;
    mod_desc(&g_mev[i].m);                 /* look the data up now, not in the tick */
    g_mev[i].op = op;
    g_mev[i].seq = seq;
    MemoryBarrier();
    g_mev[i].t = t;
    MemoryBarrier();
    if (i == g_mev_n) g_mev_n = i + 1;
}
static uint32_t mods_schedule(const struct fhmod *m, int op) {
    int i = mev_place();
    if (i < 0) return 0;
    uint32_t T = (sim_seen() + 1000 + 99) / 100 * 100;
    mev_put(i, m, T, op, ++g_mev_seq);
    g_mev_logs = 0;
    conlog("~ mods: scheduled %s %s for %s%s at %u", op == FHE_ADD ? "add" : "remove", m->name,
           mods_target_text(m), m->life ? " (this life)" : "", T);
    link_send_events();
    return T;
}

static volatile LONG g_mods_nostory = 1;         /* offline.ini [mods] nostory: 1 = the modifier list (fh_mods, presets) is for normal matches only, not for story missions and the arcade */
static volatile LONG g_host_nostory = 1;         /* joined: the host's */
/* what is being played: the mode's number (GameplaySessionGameType: 4 = the story; FUN_1416f2624), and whether an arcade quest is on (the adventure manager has a current chapter, FUN_141a5fd90) */
static int match_mode(void) {
    uint8_t *g = *(uint8_t **)(g_game_base + 0x0436A5A0), *m = rd_ok(g, 0x3178) ? *(uint8_t **)(g + 0x3170) : NULL;
    return rd_ok(m, 0xC) ? *(int *)(m + 8) : 0;
}
static int match_quest(void) {
    uint8_t *mgr = *(uint8_t **)(g_game_base + 0x046D7AD8);
    return rd_ok(mgr, 0x18) && ((void *(*)(void *))(g_game_base + 0x01A5FD90))(mgr) != NULL;
}
static int match_story_arcade(void) { return match_mode() == 4 || match_quest(); }

static void link_send_all(const char *msg, int len);
static void fi_hp_reset(void);                   /* fightinfo.c */
static void emo_reset(void);                     /* emotes.c */
static void hook_ModDeps(void *mgr, void *deps) {
    orig_ModDeps(mgr, deps);
    /* Joined (also mid-match): the host's list must be in before this PC loads
     * its match data, or it can't load the modifiers already on the fighters it
     * receives. Ask the host and wait up to 2 s (this is the loading screen). */
    if (g_link_role == 2 && !g_hmods_at && g_hmods_event) {
        /* normally never reached: the host sends on the joiner's first packet */
        ResetEvent(g_hmods_event);
        for (int t = 0; t < 4 && !g_hmods_at && g_link_role == 2; t++) {
            link_send_all("FHU1|REQ", 8);
            WaitForSingleObject(g_hmods_event, 500);    /* wakes the moment the list arrives */
        }
        conlog("~ mods: host's modifier list %s", g_hmods_at ? "arrived after asking" : "did not come in 2 s");
    }
    if (g_link_role == 2 && !g_hmods_at)
        conlog("~ mods: joined a session but no modifier list came from the host (older mod or port blocked): using this PC's own list");
    LONG n;
    MODS_R_BEGIN;
    struct fhmod *A = mods_active(&n);
    if (n > FHM_MAX) n = FHM_MAX;
    g_mev_n = 0;                    /* a new match: no changes yet, not running until its first tick */
    g_mev_seq = 0;
    fi_hp_reset();
    emo_reset();
    g_upd_seen = 0;
    g_snd_match_at = GetTickCount64();
    fhu_match_start();
    g_sim_max = 0;
    g_upd_logs = 0;
    g_mev_logs = 0;
    g_death_logs = 0;
    for (LONG i = 0; i < n; i++) { g_match_mods[i] = A[i]; g_match_mods[i].handle = NULL; }
    MODS_R_END;
    if (n && (g_link_role == 2 && g_hmods_at ? g_host_nostory : g_mods_nostory) && match_story_arcade()) {
        conlog("~ mods: story or arcade: the list (%ld) is left out (fh_mods nostory 0 = also there)", (long)n);
        n = 0;
    }
    g_match_mods_n = n;
    g_mods_logs = 0;
    if (!rd_ok(deps, 0x10)) return;
    /* the list's modifiers plus every arcade modifier, so any can be added mid-match */
    uint64_t ids[200];
    int k = 0;
    for (LONG i = 0; i < n; i++) ids[k++] = g_match_mods[i].id;
    uint64_t all[160];
    int na = mod_all_ids(all, 160);
    for (int i = 0; i < na && k < 200; i++) {
        int dup = 0;
        for (int j = 0; j < k && !dup; j++) dup = ids[j] == all[i];
        if (!dup) ids[k++] = all[i];
    }
    ULONGLONG t0 = GetTickCount64();
    for (int i = 0; i < k; i++) {
        ((void (*)(void *))(g_game_base + 0x00658A6C))(*(void **)(g_game_base + 0x04371928));
        ((void (*)(void *))(g_game_base + 0x00658A8C))(*(void **)((uint8_t *)deps + 8));
        ((uint64_t (*)(void *, uint64_t, void *))(g_game_base + 0x010460E8))(deps, ids[i], NULL);
        ((void (*)(void))(g_game_base + 0x00658AAC))();
        ((void (*)(void *))(g_game_base + 0x00658A6C))(NULL);
    }
    conlog("~ mods: match mode %d, arcade quest %d", match_mode(), match_quest());
    conlog("~ mods: %ld modifier(s) in the list (%s), %d modifier(s) added to the match data in %llu ms",
           (long)n, A == g_hmods ? "host's" : "own", k, (unsigned long long)(GetTickCount64() - t0));
}

#include "fightinfo.c"                          /* kills, feats, health ...: the modding API's fight events */

static void link_send_all(const char *msg, int len);
#include "arcmods.c"                            /* custom arcade quests: more than 4 modifiers for one fighter */
static volatile LONG g_modspawn_calls;
static void hook_ModSpawn(void *ctrl) {
    orig_ModSpawn(ctrl);
    uint8_t *f = rd_ok(ctrl, 0x18) ? *(uint8_t **)((uint8_t *)ctrl + 0x10) : NULL;
    int type = rd_ok(f, 0x7a0) ? *(int *)(f + 0x798) : -1;
    /* fighter+0x798: 5 = human player's hero, 1 = bot hero (others: Dominion
     * soldiers etc.). Repeated calls at the same moment are the rollback
     * replaying the spawn: applying again there is correct. */
    int kind = type == 5 ? 1 : type == 1 ? 2 : -1;
    if (kind != 1 && kind != 2) return;
    struct fighter_who w;
    fighter_who_get(f, &w);
    uint32_t s = sim_time();
    fhu_hero_event(FHU_EV_SPAWN, kind, &w, s, f);
    LONG c = InterlockedIncrement(&g_modspawn_calls);
    if (c <= 30)
        conlog("~ mods: spawn #%ld at %u fighter %p %s \"%s\"%s%s%s team %d", (long)c, s, (void *)f,
               kind == 1 ? "player" : "bot", w.name1 ? w.name1 : "", w.name2 ? " / \"" : "",
               w.name2 ? w.name2 : "", w.name2 ? "\"" : "", w.team);
    arcm_spawn(ctrl, f, kind, w.team, s);
    if (!g_match_mods_n && !g_mev_n) return;
    struct modset S;
    mods_state(kind, &w, s, 1, &S);
    for (int k = 0; k < S.n; k++) {
        if (!S.on[k]) continue;
        struct fhmod *m = S.src[k];
        uint8_t *desc = mod_desc(m);
        if (!desc) {
            if (InterlockedIncrement(&g_mods_logs) <= 40)
                conlog("~ mods: %s not loaded with this match (it applies from the next match)", m->name);
            continue;
        }
        char ok = mod_add(ctrl, f, desc, m->level, s);
        if (InterlockedIncrement(&g_mods_logs) <= 40)
            conlog("~ mods: %s level %d on %s \"%s\" (team %d, for %s%s) -> %d", m->name, m->level + 1,
                   kind == 1 ? "player" : "bot", w.name1 ? w.name1 : "", w.team, mods_target_text(m),
                   m->life ? ", this life" : "", ok);
    }
}

/* Every controller update (each tick, each fighter): apply this match's
 * changes scheduled for exactly now. An add first removes the same modifier,
 * so it never stacks and a new level replaces the old one. */
static void mods_apply_now(void *ctrl, uint32_t t) {
    uint8_t *f = rd_ok(ctrl, 0x18) ? *(uint8_t **)((uint8_t *)ctrl + 0x10) : NULL;
    int type = rd_ok(f, 0x7a0) ? *(int *)(f + 0x798) : -1;
    int kind = type == 5 ? 1 : type == 1 ? 2 : -1;
    if (kind < 0) return;
    struct fighter_who w;
    fighter_who_get(f, &w);
    int ord[FHE_MAX];
    int ne = mev_order(ord, g_mev_n);
    for (int k = 0; k < ne; k++) {
        struct fhev *e = &g_mev[ord[k]];
        if (e->t != t || !mods_target_hit(&e->m, kind, &w)) continue;
        uint8_t *desc = mod_desc(&e->m);
        if (!desc) {
            if (InterlockedIncrement(&g_mev_logs) <= 60)
                conlog("~ mods: %s isn't loaded with this match, can't change it now", e->m.name);
            continue;
        }
        mod_remove(ctrl, desc, t);
        char ok = e->op == FHE_ADD ? mod_add(ctrl, f, desc, e->m.level, t) : 1;
        if (InterlockedIncrement(&g_mev_logs) <= 60)
            conlog("~ mods: at %u %s %s level %d %s %s \"%s\" (team %d%s) -> %d", t,
                   e->op == FHE_ADD ? "added" : "removed", e->m.name, e->m.level + 1,
                   e->op == FHE_ADD ? "to" : "from", kind == 1 ? "player" : "bot",
                   w.name1 ? w.name1 : "", w.team, e->m.life ? ", this life" : "", ok);
    }
}

typedef void (*pfn_ModUpd)(void *ctrl);
static pfn_ModUpd orig_ModUpd;
static volatile LONG g_ft_lock;                 /* featgive.c */
static void ft_use_tick(uint8_t *f, uint32_t now);
static void run_note(char k, uint32_t a, uint32_t b);      /* props.c */
static uint8_t *volatile g_apo_f, *volatile g_apo_set;      /* apollyon.c */
static void apo_step(uint8_t *f);
static void hook_ModUpd(void *ctrl) {
    g_upd_seen = GetTickCount64();
    uint32_t now = sim_time();
    if ((LONG)now > g_sim_max) g_sim_max = (LONG)now;
    run_note('M', now, 0);
    LONG ne = g_mev_n;
    if (ne) {
        uint32_t t = now;
        for (LONG i = 0; i < ne && i < FHE_MAX; i++)
            if (g_mev[i].t == t) { mods_apply_now(ctrl, t); break; }
    }
    if (g_sol_want && rd_ok(ctrl, 0x18)) sol_seen(*(uint8_t **)((uint8_t *)ctrl + 0x10), now);      /* soldiers and officers (fightinfo.c) */
    if (g_fih_n && rd_ok(ctrl, 0x18)) fi_hp_tick(*(uint8_t **)((uint8_t *)ctrl + 0x10), now);   /* mods' health changes */
    if ((g_apo_f || g_apo_set) && rd_ok(ctrl, 0x18)) apo_step(*(uint8_t **)((uint8_t *)ctrl + 0x10));      /* fh_apollyon */
    if (g_ft_lock && rd_ok(ctrl, 0x18)) ft_use_tick(*(uint8_t **)((uint8_t *)ctrl + 0x10), now);   /* a given feat, pressed */
    if (g_emos_n && rd_ok(ctrl, 0x18)) emo_sim_tick(*(uint8_t **)((uint8_t *)ctrl + 0x10), now);   /* another emote in a slot */
    orig_ModUpd(ctrl);
}

/* The respawn: fighter vtable 0x1433e18a0 +0x1c8 = FUN_1415299f0(fighter, time,
 * place, respawn info) when a dead hero comes back (health refilled by FUN_141536d94;
 * until 2026-12-19 taken for the death itself, that is hook_ScorePost). Afterwards take
 * off this fighter's "life" modifiers, unless the normal list also gives it
 * the same one. */
static pfn_fac8 orig_ModDeath;
static uint64_t hook_ModDeath(uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4,
                              uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8) {
    uint64_t r = orig_ModDeath(a1, a2, a3, a4, a5, a6, a7, a8);
    uint8_t *f = (uint8_t *)(uintptr_t)a1;
    uint32_t t = sim_time();
    int type = rd_ok(f, 0x7a0) ? *(int *)(f + 0x798) : -1;
    int kind = type == 5 ? 1 : type == 1 ? 2 : -1;
    if (kind < 0) return r;
    void *ctrl = f + 0x4ce0;
    {
        struct fighter_who wd;
        fighter_who_get(f, &wd);
        fhu_hero_event(FHU_EV_RESPAWN, kind, &wd, t, f);
    }
    if (InterlockedIncrement(&g_death_logs) <= 20) {
        struct fighter_who w0;
        fighter_who_get(f, &w0);
        conlog("~ mods: at %u %s came back", t, w0.name1 ? w0.name1 : "fighter");
    }
    LONG nb = g_match_mods_n, ne = g_mev_n;
    int any = 0;
    for (LONG i = 0; i < nb && i < FHM_MAX && !any; i++) any = g_match_mods[i].life;
    for (LONG i = 0; i < ne && i < FHE_MAX && !any; i++) any = g_mev[i].m.life && g_mev[i].op == FHE_ADD;
    if (!any) return r;
    struct fighter_who w;
    fighter_who_get(f, &w);
    struct modset P;
    mods_state(kind, &w, t, 0, &P);
    struct fhmod *L[FHM_MAX + FHE_MAX];
    int nl = 0;
    for (LONG i = 0; i < nb && i < FHM_MAX; i++)
        if (g_match_mods[i].life && mods_target_hit(&g_match_mods[i], kind, &w)) L[nl++] = &g_match_mods[i];
    for (LONG i = 0; i < ne && i < FHE_MAX; i++)
        if (g_mev[i].m.life && g_mev[i].op == FHE_ADD && g_mev[i].t <= t && mods_target_hit(&g_mev[i].m, kind, &w))
            L[nl++] = &g_mev[i].m;
    for (int i = 0; i < nl; i++) {
        int keep = 0;
        for (int k = 0; k < P.n && !keep; k++) keep = P.on[k] && P.src[k]->id == L[i]->id;
        uint8_t *desc = keep ? NULL : mod_desc(L[i]);
        if (desc) mod_remove(ctrl, desc, t);
        if (InterlockedIncrement(&g_mev_logs) <= 60)
            conlog("~ mods: at %u %s died: %s %s", t, w.name1 ? w.name1 : "fighter", L[i]->name,
                   keep ? "kept (also in the normal list)" : desc ? "removed (this life only)" : "not loaded");
    }
    return r;
}

/* ---- FHU link: the mod's own messages between PCs (UDP port 47815) --------
 * One UDP socket per game on FHLINK_PORT, all addresses (allow_lan_firewall.bat
 * allows the whole game exe, any port). Peers = the PCs the game itself talks
 * to (link_peer_seen), so it works on LAN and VPNs alike. Messages are text,
 * "FHU1|<type>|...", so other features can add their own types:
 *   MODS|<n>|<id>,<level>,<who>,<name>|...  host -> peers every second while
 *        hosting: its fh_mods list (also when empty). A PC that joined uses it
 *        instead of its own (mods_active).
 *   REQ  joiner -> peers when its match starts loading without the host's list
 *        (mid-match join): the host answers with MODS at once. */
static SOCKET g_link_sock = INVALID_SOCKET;

static void link_send_all(const char *msg, int len) {
    if (g_link_sock == INVALID_SOCKET || len <= 0) return;
    ULONGLONG now = GetTickCount64();
    for (int i = 0; i < LINK_PEERS; i++) {
        uint32_t ip = (uint32_t)g_peers[i].ip;
        if (!ip || now - g_peers[i].met > 15000) continue;
        struct sockaddr_in to;
        memset(&to, 0, sizeof(to));
        to.sin_family = AF_INET;
        to.sin_port = htons((u_short)g_link_peer);
        to.sin_addr.s_addr = htonl(ip);
        sendto(g_link_sock, msg, len, 0, (struct sockaddr *)&to, sizeof(to));
    }
}

/* one list entry: id,level,who,life,target,name */
static int link_fmt_entry(char *out, size_t sz, const struct fhmod *m) {
    char nm[48], tg[32];
    snprintf(nm, sizeof(nm), "%s", m->name);
    snprintf(tg, sizeof(tg), "%s", m->target);
    for (char *c = nm; *c; c++) if (*c == '|' || *c == ',') *c = ' ';
    for (char *c = tg; *c; c++) if (*c == '|' || *c == ',') *c = ' ';
    return snprintf(out, sz, "%llu,%d,%d,%d,%s,%s", (unsigned long long)m->id, m->level, m->who, m->life, tg, nm);
}

/* parses one entry up to the next '|' (or the end); returns the '|' or NULL */
static int link_parse_entry(const char *p, struct fhmod *m, const char **next) {
    unsigned long long id = 0;
    int lv = 0, who = 0, life = 0, used = 0;
    memset(m, 0, sizeof(*m));
    if (sscanf(p, "%llu,%d,%d,%d,%n", &id, &lv, &who, &life, &used) < 4 || !id || !used) return 0;
    const char *e = strchr(p + used, '|');
    const char *c = strchr(p + used, ',');
    if (!c || (e && c > e)) return 0;
    m->id = id;
    m->level = lv < 0 ? 0 : lv > 2 ? 2 : lv;
    m->who = who < 0 || who > FHM_WHO_MAX ? FHM_ALL : who;
    m->life = life ? 1 : 0;
    snprintf(m->target, sizeof(m->target), "%.*s", (int)(c - (p + used)), p + used);
    snprintf(m->name, sizeof(m->name), "%.*s", e ? (int)(e - (c + 1)) : (int)strlen(c + 1), c + 1);
    if (next) *next = e;
    return 1;
}

/* FHU1|HUMANS|<n>|<team 1>,<team 2>,<team 3>,<team 4>: the host's human slots (fh_humans; 16 = the game's), so a joined PC numbers agents the same way, and the size of the mode's own teams, which only the host sets up
 * (hook_AddTeam): the start places of added bots go by it (botspawn.c, bs_place) */
static uint32_t g_team_orig_cap[16];
static void link_send_humans(void) {
    char m[80];
    int k = snprintf(m, sizeof(m), "FHU1|HUMANS|%d|%u,%u,%u,%u", humans_slots(), g_team_orig_cap[1], g_team_orig_cap[2], g_team_orig_cap[3], g_team_orig_cap[4]);
    link_send_all(m, k);
}

/* FHU1|MODS|<how many>:<number of the first one here>|<entry>|<entry>..: the whole list, in as many messages as it takes */
static void link_send_mods(void) {
    static struct fhmod L[FHM_MAX];                /* (link thread) */
    MODS_R_BEGIN;
    LONG n = g_mods_n;
    for (LONG i = 0; i < n; i++) L[i] = g_mods[i];
    MODS_R_END;
    LONG i = 0;
    do {
        char m[1400];
        int k = snprintf(m, sizeof(m), "FHU1|MODS|%ld:%ld", (long)n, (long)i);
        for (; i < n && k < (int)sizeof(m) - 200; i++) {
            m[k++] = '|';
            k += link_fmt_entry(m + k, sizeof(m) - k, &L[i]);
        }
        link_send_all(m, k);
    } while (i < n);
}

/* The host's changes for this match that haven't happened yet:
 * EV|<sim time>|<1 add, 2 remove>|<order>|<entry>. Sent until their time. */
static void link_send_events(void) {
    if (g_link_role != 1) return;
    LONG ne = g_mev_n;
    uint32_t now = sim_seen();
    for (LONG i = 0; i < ne && i < FHE_MAX; i++) {
        if (g_mev[i].t <= now) continue;
        char m[400];
        int k = snprintf(m, sizeof(m), "FHU1|EV|%u|%d|%d|", g_mev[i].t, g_mev[i].op, g_mev[i].seq);
        k += link_fmt_entry(m + k, sizeof(m) - k, &g_mev[i].m);
        link_send_all(m, k);
    }
}

static void console_print(void *console, const char *text);
#include "moves.c"                              /* move editor: fh_move, movesets files */
static uint8_t *phase_record(void);              /* the match state (below) */
#include "hwwatch.c"                            /* fh_hwwatch: hardware watchpoint (developer command) */
#include "flowcmd.c"                            /* fh_flow: post a menu flow message by name (developer command) */
#include "fxlog.c"                              /* fh_fxlog: every effect and sound (developer) */
#include "dataload.c"                           /* fh_loadset: load a game object by id (developer command) */
#include "bankfix.c"                            /* sounds whose bank nobody brings along ([sound] bigmatch_audio=1) */
static void rootset_command(void *console, const char *a);   /* fhu_core.inc.c: fh_rootset (developer) */
static void input_command(void *console, const char *a);     /* fhu_core.inc.c: fh_input (developer) */
static void storyhero_command(void *console, const char *a);  /* storyhero.c: fh_storyhero */
static void storyunlock_command(void *console, const char *a); /* storyunlock.c: fh_storyunlock */
static void storyunlock_install(uint8_t *base);
static void ornament_command(void *console, const char *a);   /* ornaments.c: fh_ornament */
static void oldmoves_command(void *console, const char *a);  /* oldmoves.c: fh_oldmoves */
static void apollyon_command(void *console, const char *a);  /* apollyon.c: fh_apollyon */
static void npcmoves_command(void *console, const char *a);  /* oldmoves.c: fh_npcmoves */
static void menuscene_command(void *console, const char *a); /* menuscene.c: fh_menuscene */
static void movelog_command(void *console, const char *a);   /* fhu_core.inc.c: fh_movelog */
static void emote_command(void *console, const char *a);     /* emotes.c: fh_emote */
static void enemyemotes_command(void *console, const char *a);
static void modlist_command(void *console, const char *a);   /* fhu_core.inc.c: fh_modlist */
static void help_command(void *console, const char *a);      /* fhu_core.inc.c: fh_help */
static void menuscene_early(void);                          /* menuscene.c: the saved scene, at the start */

static void link_handle(char *buf, uint32_t ip) {
    if (strncmp(buf, "FHU1|", 5)) return;
    char *t = buf + 5;
    if (fhu_link_handle(t, ip)) return;          /* the modding API's messages */
    if (!strncmp(t, "MOVES|", 6)) { moves_link_recv(t + 6, ip); return; }
    if (!strncmp(t, "MOVEANIM|", 9)) { moves_anim_link_recv(t + 9, ip); return; }
    if (!strncmp(t, "MOVECOPY|", 9)) { moves_copy_link_recv(t + 9, ip); return; }       /* the host's private copies of moves */
    if (!strncmp(t, "MOVEREPL|", 9)) { moves_repl_link_recv(t + 9, ip); return; }       /* the host's replaced moves */
    if (!strncmp(t, "MOVELINK|", 9)) { moves_movelink_link_recv(t + 9, ip); return; }   /* the host's added links */
    if (!strncmp(t, "TEAMS|", 6)) { teams_recv(t + 6); return; }                 /* the host's team sizes (teamsel.c) */
    if (!strncmp(t, "HUMANS|", 7)) {             /* the host's fh_humans: the same agent index split on every PC */
        int h = atoi(t + 7);
        unsigned c[4];
        const char *b = strchr(t + 7, '|');
        if (g_link_role == 2 && b && sscanf(b + 1, "%u,%u,%u,%u", &c[0], &c[1], &c[2], &c[3]) == 4) for (int i = 0; i < 4; i++) if (c[i] <= 64) g_team_orig_cap[i + 1] = c[i];
        if (g_link_role == 2 && h >= 1 && h <= 32 && h != humans_slots() && !mods_in_match()) {
            int old = g_set_humans;
            g_set_humans = h;
            if (humans_apply()) conlog("~ link: fh_humans %d from the host %u.%u.%u.%u", h, ip >> 24, (ip >> 16) & 0xFF, (ip >> 8) & 0xFF, ip & 0xFF);
            else g_set_humans = old;
        }
        return;
    }
    if (!strcmp(t, "REQ")) {                     /* a joiner asks for the modifier list */
        if (g_link_role == 1) link_send_mods();
        return;
    }
    if (!strncmp(t, "EV|", 3)) {                 /* a change the host made during the match */
        if (g_link_role != 2) return;
        unsigned tt = 0;
        int op = 0, seq = 0, used = 0;
        if (sscanf(t + 3, "%u|%d|%d|%n", &tt, &op, &seq, &used) < 3 || !used || (op != FHE_ADD && op != FHE_REMOVE)) return;
        struct fhmod m;
        if (!link_parse_entry(t + 3 + used, &m, NULL)) return;
        LONG ne = g_mev_n;
        for (LONG i = 0; i < ne && i < FHE_MAX; i++)
            if (g_mev[i].t == tt && g_mev[i].seq == seq) return;      /* already have it */
        uint32_t now = sim_seen();
        if (!now) return;                                             /* not in the match yet */
        if (tt <= now) {
            conlog("! mods: the host's change (%s %s) came too late (it was for %u, this PC is at %u): this PC may go out of sync",
                   op == FHE_ADD ? "add" : "remove", m.name, tt, now);
            return;
        }
        int place = tt > now + 10000 ? -1 : mev_place();              /* (from an older match) */
        if (place < 0) return;
        mev_put(place, &m, tt, op, seq);
        g_mev_logs = 0;
        conlog("~ link: host's change: %s %s for %s%s at %u (in %u ms)", op == FHE_ADD ? "add" : "remove", m.name,
               mods_target_text(&m), m.life ? " (this life)" : "", tt, tt - now);
        return;
    }
    if (!strncmp(t, "HP|", 3)) { fi_hp_recv(t + 3); return; }      /* a mod's health change (host) */
    if (emo_link_recv(t)) return;                                     /* another emote in a slot */
    if (!strncmp(t, "ARC|", 4)) { if (g_link_role == 2) arcm_recv(t + 4); return; }
    if (!strncmp(t, "MODS|", 5)) {
        if (g_link_role != 2) return;              /* only a PC that joined uses it */
        static struct fhmod tmp[FHM_MAX];          /* (link thread) the parts come in order; one that got lost: the next second brings all of them again */
        static int n;
        int total = 0, first = 0;
        if (sscanf(t + 5, "%d:%d", &total, &first) < 1 || total < 0 || total > FHM_MAX) return;
        if (!first) { memset(tmp, 0, sizeof(tmp)); n = 0; }
        if (first != n) return;
        const char *p = strchr(t + 5, '|');
        while (p && n < FHM_MAX) {
            const char *e = NULL;
            if (!link_parse_entry(p + 1, &tmp[n], &e)) break;
            n++;
            p = e;
        }
        if (n < total) return;
        int changed = n != g_hmods_n;
        for (int i = 0; i < n && !changed; i++)
            changed = tmp[i].id != g_hmods[i].id || tmp[i].level != g_hmods[i].level || tmp[i].who != g_hmods[i].who ||
                      tmp[i].life != g_hmods[i].life || strcmp(tmp[i].target, g_hmods[i].target);
        if (changed) {
            MODS_W_BEGIN;
            for (int i = 0; i < n; i++) g_hmods[i] = tmp[i];
            g_hmods_n = n;
            MODS_W_END;
            g_mods_logs = 0;
        }
        if (changed || !g_hmods_at)
            conlog("~ link: modifier list from the host %u.%u.%u.%u: %d modifier(s)", ip >> 24, (ip >> 16) & 0xFF,
                   (ip >> 8) & 0xFF, ip & 0xFF, n);
        g_hmods_ip = ip;
        g_hmods_at = GetTickCount64();
        if (g_hmods_event) SetEvent(g_hmods_event);
    }
}

static DWORD WINAPI LinkThread(LPVOID unused) {
    (void)unused;
    WSADATA w;
    WSAStartup(MAKEWORD(2, 2), &w);
    char ports[32] = "";
    int own = 0, peer = 0;
    if (GetEnvironmentVariableA("FHU_LINK", ports, sizeof(ports)) && sscanf(ports, "%d:%d", &own, &peer) == 2) { g_link_own = own; g_link_peer = peer; }
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons((u_short)g_link_own);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (s == INVALID_SOCKET || bind(s, (struct sockaddr *)&a, sizeof(a)) != 0) {
        conlog("! link: UDP port %d not available (error %d): modifier lists won't be shared", g_link_own, WSAGetLastError());
        if (s != INVALID_SOCKET) closesocket(s);
        return 0;
    }
    DWORD to = 150;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&to, sizeof(to));
    g_link_sock = s;
    conlog("~ link: listening on UDP port %d", g_link_own);
    ULONGLONG last = 0, last_ev = 0;
    for (;;) {
        char buf[1500];
        struct sockaddr_in from;
        int fl = sizeof(from);
        int r = recvfrom(s, buf, sizeof(buf) - 1, 0, (struct sockaddr *)&from, &fl);
        if (r > 0) {
            buf[r] = 0;
            link_handle(buf, ntohl(from.sin_addr.s_addr));
        }
        ULONGLONG now = GetTickCount64();
        if (now - last >= 1000 || InterlockedExchange(&g_peer_new, 0)) {
            last = now;
            if (g_link_role == 1) { teams_send(); link_send_mods(); arcm_send(); link_send_moves(); link_send_moveanims(); link_send_movelinks(); link_send_movecopies(); link_send_moverepls(); link_send_humans(); }
        }
        static ULONGLONG last_api;
        if (now - last_api >= 150) { last_api = now; fhu_link_periodic(); }
        if ((g_mev_n || g_fih_n || g_emos_n) && now - last_ev >= 150) {     /* resend pending match changes until they happen */
            last_ev = now;
            link_send_events();
            if (g_link_role == 1) { fi_hp_resend(); emo_resend(); }
        }
    }
    return 0;
}

static void link_start(void) {
    static LONG started;
    if (InterlockedExchange(&started, 1) == 0) {
        g_hmods_event = CreateEventA(NULL, TRUE, FALSE, NULL);
        CreateThread(NULL, 0, LinkThread, NULL, 0, NULL);
    }
}

/* Name (internal "BurningToDeath" or title "Burns to death", any case) or id
 * -> id, from <mod>\tools\arcade_builder_data.js (the arcade builder's list). */
/* ---- Modifier presets: <mod>\mod_presets\<name>.json -------------------------
 * {"name":"..","modifiers":[{"id":"5441386672","title":"Burns to death",
 *  "level":1,"who":"player","player":"Player2","life":false}, ...]}
 * level 1-3; who = all, players, bots, team1-4 or player (+ "player" name).
 * Written by fh_mods save and by OfflineTool's Modifiers tab. */
static const char *who_key(int who) {
    switch (who) {
    case FHM_PLAYERS: return "players";
    case FHM_BOTS:    return "bots";
    case FHM_TEAM1:   return "team1";
    case FHM_TEAM2:   return "team2";
    case FHM_TEAM3:   return "team3";
    case FHM_TEAM4:   return "team4";
    case FHM_NAMED:   return "player";
    default:          return "all";
    }
}
static int who_from_key(const char *k) {
    static const struct { const char *k; int w; } t[] = { { "players", FHM_PLAYERS }, { "bots", FHM_BOTS },
        { "team1", FHM_TEAM1 }, { "team2", FHM_TEAM2 }, { "team3", FHM_TEAM3 }, { "team4", FHM_TEAM4 },
        { "player", FHM_NAMED } };
    for (int i = 0; i < 7; i++) if (!_stricmp(k, t[i].k)) return t[i].w;
    return FHM_ALL;
}

/* letters, digits, space, - _ . only; trimmed; no leading dot */
static int preset_name(const char *in, char *out, size_t n) {
    size_t k = 0;
    while (*in == ' ') in++;
    for (; *in && k + 1 < n; in++) {
        char c = *in;
        if (isalnum((unsigned char)c) || c == ' ' || c == '-' || c == '_' || c == '.') out[k++] = c;
        else return 0;
    }
    while (k && out[k - 1] == ' ') k--;
    out[k] = 0;
    return k > 0 && out[0] != '.';
}

static void preset_path(char *path, size_t n, const char *name) {
    char dir[MAX_PATH];
    mod_file(dir, "mod_presets");
    CreateDirectoryA(dir, NULL);
    snprintf(path, n, "%s\\%s.json", dir, name);
}

static void json_put_str(FILE *fp, const char *v) {
    fputc('"', fp);
    for (; *v; v++) {
        if (*v == '"' || *v == '\\') fputc('\\', fp);
        if ((unsigned char)*v >= 0x20) fputc(*v, fp);
    }
    fputc('"', fp);
}

static int preset_save(const char *name, const struct fhmod *L, int n) {
    char path[MAX_PATH];
    preset_path(path, sizeof(path), name);
    FILE *fp = fopen(path, "wb");
    if (!fp) return 0;
    fputs("{\"name\":", fp);
    json_put_str(fp, name);
    fputs(",\"modifiers\":[", fp);
    for (int i = 0; i < n; i++) {
        fprintf(fp, "%s\r\n  {\"id\":\"%llu\",\"title\":", i ? "," : "", (unsigned long long)L[i].id);
        json_put_str(fp, L[i].name);
        fprintf(fp, ",\"level\":%d,\"who\":\"%s\",\"player\":", L[i].level + 1, who_key(L[i].who));
        json_put_str(fp, L[i].who == FHM_NAMED ? L[i].target : "");
        fprintf(fp, ",\"life\":%s}", L[i].life ? "true" : "false");
    }
    fputs("\r\n]}\r\n", fp);
    fclose(fp);
    return 1;
}

/* "key":"value" or "key":value inside [o, e) */
static int json_field(const char *o, const char *e, const char *key, char *out, size_t n) {
    char pat[40];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = o;
    size_t pl = strlen(pat);
    for (; p && p < e; p++) {
        p = strstr(p, pat);
        if (!p || p >= e) return 0;
        const char *q = p + pl;
        while (q < e && (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n')) q++;
        if (q >= e || *q != ':') continue;
        q++;
        while (q < e && (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n')) q++;
        size_t k = 0;
        if (q < e && *q == '"') {
            for (q++; q < e && *q != '"' && k + 1 < n; q++) {
                if (*q == '\\' && q + 1 < e) q++;
                out[k++] = *q;
            }
        } else {
            for (; q < e && *q != ',' && *q != '}' && *q != ' ' && *q != '\r' && *q != '\n' && k + 1 < n; q++) out[k++] = *q;
        }
        out[k] = 0;
        return 1;
    }
    return 0;
}

/* returns the number of entries (0 = empty preset), -1 = no such file */
static int preset_load(const char *name, struct fhmod *L, int max) {
    char path[MAX_PATH];
    preset_path(path, sizeof(path), name);
    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    char *buf = sz > 0 && sz < (1 << 20) ? (char *)malloc((size_t)sz + 1) : NULL;
    if (!buf) { fclose(fp); return 0; }
    buf[fread(buf, 1, (size_t)sz, fp)] = 0;
    fclose(fp);
    int n = 0;
    char *p = strstr(buf, "\"modifiers\"");
    p = p ? strchr(p, '[') : NULL;
    while (p && n < max) {
        char *o = strchr(p, '{');
        char *end = strchr(p, ']');
        if (!o || (end && end < o)) break;
        char *e = strchr(o, '}');
        if (!e) break;
        char v[64];
        struct fhmod m;
        memset(&m, 0, sizeof(m));
        if (json_field(o, e, "id", v, sizeof(v))) m.id = _strtoui64(v, NULL, 10) & 0x00FFFFFFFFFFFFFFULL;
        if (m.id) {
            m.level = json_field(o, e, "level", v, sizeof(v)) ? atoi(v) - 1 : 0;
            if (m.level < 0) m.level = 0;
            if (m.level > 2) m.level = 2;
            m.who = json_field(o, e, "who", v, sizeof(v)) ? who_from_key(v) : FHM_ALL;
            if (m.who == FHM_NAMED && !(json_field(o, e, "player", m.target, sizeof(m.target)) && m.target[0])) m.who = FHM_ALL;
            if (m.who != FHM_NAMED) m.target[0] = 0;
            m.life = json_field(o, e, "life", v, sizeof(v)) && !_stricmp(v, "true");
            if (!json_field(o, e, "title", m.name, sizeof(m.name)) || !m.name[0])
                snprintf(m.name, sizeof(m.name), "%llu", (unsigned long long)m.id);
            L[n++] = m;
        }
        p = e + 1;
    }
    free(buf);
    return n;
}

/* During a match: remove everything this match has given out, from everyone. */
static int mods_clear_live(void) {
    struct fhmod seen[FHM_MAX + FHE_MAX];
    int ns = 0, sched = 0;
    LONG nb = g_match_mods_n, ne = g_mev_n;
    for (LONG i = 0; i < nb + ne; i++) {
        struct fhmod *m = i < nb ? &g_match_mods[i] : &g_mev[i - nb].m;
        if (i >= nb && g_mev[i - nb].op != FHE_ADD) continue;
        int dup = 0;
        for (int j = 0; j < ns && !dup; j++) dup = seen[j].id == m->id;
        if (dup) continue;
        seen[ns] = *m;
        seen[ns].who = FHM_ALL;
        seen[ns].target[0] = 0;
        seen[ns].life = 0;
        if (mods_schedule(&seen[ns], FHE_REMOVE)) sched++;
        ns++;
    }
    return sched;
}

static uint64_t mod_lookup(const char *q, char *name, size_t nn) {
    if (*q >= '0' && *q <= '9') {
        uint64_t id = _strtoui64(q, NULL, 10) & 0x00FFFFFFFFFFFFFFULL;
        snprintf(name, nn, "%llu", (unsigned long long)id);
        return id;
    }
    char path[MAX_PATH];
    mod_file(path, "tools\\arcade_builder_data.js");
    FILE *fp = fopen(path, "rb");
    if (!fp) return 0;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    char *buf = sz > 0 ? (char *)malloc((size_t)sz + 1) : NULL;
    if (!buf) { fclose(fp); return 0; }
    buf[fread(buf, 1, (size_t)sz, fp)] = 0;
    fclose(fp);
    uint64_t found = 0;
    for (char *p = strstr(buf, "{\"id\":\""); p && !found; p = strstr(p + 1, "{\"id\":\"")) {
        char *end = strchr(p, '}');
        if (!end) break;
        const char *keys[2] = { "\"name\":\"", "\"title\":\"" };
        for (int k = 0; k < 2 && !found; k++) {
            char *v = strstr(p, keys[k]);
            if (!v || v > end) continue;
            v += strlen(keys[k]);
            char *ve = strchr(v, '"');
            if (!ve || ve > end) continue;
            if ((size_t)(ve - v) == strlen(q) && !_strnicmp(v, q, (size_t)(ve - v))) {
                found = _strtoui64(p + 7, NULL, 10);
                char *t = strstr(p, "\"title\":\"");
                if (t && t < end) {
                    t += 9;
                    char *te = strchr(t, '"');
                    snprintf(name, nn, "%.*s", te ? (int)(te - t) : 0, t);
                } else snprintf(name, nn, "%s", q);
            }
        }
    }
    free(buf);
    return found;
}


/* Loadout lookup FUN_140a12a44(player, hero, index, result): finds the
 * Estate_Loadout item (key 5/0x2a/hero/index) in the player's Bazaar
 * inventory; 0 means the game falls back to a default loadout. */
static pfn_fac8 orig_FindLoadout;
static volatile LONG g_findloadout_logs;
static uint64_t hook_FindLoadout(uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4,
                                 uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8) {
    uint64_t r = orig_FindLoadout(a1, a2, a3, a4, a5, a6, a7, a8);
    InterlockedIncrement(&g_findloadout_calls);
    if ((unsigned)a1 == 0 && a2) {
        int known = 0;
        for (LONG i = 0; i < g_loadout_nheroes; i++) if (g_loadout_heroes[i] == a2) known = 1;
        if (!known && g_loadout_nheroes < 64) g_loadout_heroes[InterlockedIncrement(&g_loadout_nheroes) - 1] = a2;
    }
    if (InterlockedIncrement(&g_findloadout_logs) <= 100)
        conlog("~ find loadout from 0x%llX: player=%u hero=%llX index=%u -> %llX",
               (unsigned long long)((uint8_t *)__builtin_return_address(0) - g_game_base) + 0x140000000ULL,
               (unsigned)a1, (unsigned long long)a2, (unsigned)a3, (unsigned long long)r);
    return r;
}

/* Client-side Bazaar ("BzClGame"): DAT_14462d760 is the local inventory
 * cache. Before the online mission-end call, FUN_140961ce4(cache, player,
 * hero, mission, difficulty, won, gameId, out) applies the mission end
 * locally: it adds the mission to the campaign progression item (inventory
 * key type 5 / 0x29; item +0x3c campaign points, +0x50 {mission, level}
 * list) using an item template from cache+0x38. */
static pfn_fac8 orig_ClientMissionEnd;
static uint64_t hook_ClientMissionEnd(uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4,
                                      uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8) {
    uint64_t r = orig_ClientMissionEnd(a1, a2, a3, a4, a5, a6, a7, a8);
    conlog("~ bz client mission end player=%u hero=%llX mission=%llX difficulty=%u won=%u -> %u",
           (unsigned)a2, (unsigned long long)a3, (unsigned long long)a4, (unsigned)a5,
           (unsigned)(a6 & 0xff), (unsigned)(r & 0xff));
    if ((r & 0xff) && (a6 & 0xff) && !g_bz_replaying)
        campaign_save_record(a4, a3, (unsigned)a5);
    return r;
}

static void bz_dump(void) {
    uint8_t *bz = *(uint8_t **)(g_game_base + 0x0462D760);
    conlog("! bz cache=%p", bz);
    if (!rd_ok(bz, 0x40)) return;
    uint8_t key[32] = { 0 };
    ((void *(*)(void *, uint64_t, int, uint64_t, uint64_t, uint32_t))(g_game_base + 0x00925ED8))(key, 5, 0x29, 0, 0, 0);
    conlog("! bz campaign key %02X%02X%02X%02X %02X%02X%02X%02X %02X%02X%02X%02X %02X%02X%02X%02X",
           key[0], key[1], key[2], key[3], key[4], key[5], key[6], key[7],
           key[8], key[9], key[10], key[11], key[12], key[13], key[14], key[15]);
    for (int p = 0; p < 2; p++) {
        uint8_t *pd = ((uint8_t *(*)(void *, int))(g_game_base + 0x009612EC))(bz, p);
        if (!rd_ok(pd, 0x60)) { conlog("! bz player %d: no data", p); continue; }
        uint8_t *node = ((uint8_t *(*)(void *, void *))(g_game_base + 0x009338EC))(pd + 0x40, key);
        uint8_t *item = node != pd + 0x40 && rd_ok(node + 0x30, 8) ? *(uint8_t **)(node + 0x30) : NULL;
        conlog("! bz player %d: data=%p map root=%p campaign item=%p", p, pd, *(void **)(pd + 0x50), item);
        if (rd_ok(item, 0x58)) {
            uint8_t *lst = *(uint8_t **)(item + 0x50);
            unsigned n = rd_ok(lst, 0x10) ? *(unsigned *)(lst + 8) & 0x3fff : 0;
            conlog("!   points=%f list=%p count=%u", *(float *)(item + 0x3c), lst, n);
            for (unsigned i = 0; i < n && i < 64; i++) {
                uint8_t *e = *(uint8_t **)lst + i * 16;
                if (rd_ok(e, 16)) conlog("!     mission %llX level %d", *(unsigned long long *)e, *(int *)(e + 8));
            }
        }
    }
    void *tmpl = ((void *(*)(void *, void *))(g_game_base + 0x0092D9D4))(bz + 0x38, key);
    conlog("! bz campaign item template=%p", tmpl);
}

typedef void (*pfn_DevLoc)(void *menu);
static pfn_DevLoc orig_DevLoc;
static void hook_DevLoc(void *menu);
typedef void (*pfn_PageInit)(void *page);
static pfn_PageInit orig_DevMainInit;
static void hook_DevMainInit(void *page);
static pfn_fac8 orig_DevAddItem;
static uint64_t hook_DevAddItem(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);

/* ---- game sound events --------------------------------------------------------------------
 * FUN_140ea7fec(event, emitter, flags, callback, cookie) plays a sound event (Wwise event id at
 * event+8; emitter 0 = the game's default emitter DAT_14463b4d0); about 300 callers, the menus
 * among them. fh_soundlog [n] logs the next n events played (id, object, emitter, caller) and
 * remembers the objects; fh_soundplay <id> plays a remembered one again (default emitter). */
static pfn_fac8 orig_SoundPost;
static volatile LONG g_sound_log;
#define SND_SEEN 128
static struct { uint32_t id; uint64_t obj; } g_snd_seen[SND_SEEN];
static volatile LONG g_snd_nseen;
/* The menus' own hover / click sounds (logged 2026-12-05: hovering a main menu row posts Wwise
 * event 910958959, clicking posts 2625004996, from +0xEDBDDF with the default emitter). We build
 * the same SoundEvent objects ourselves (soundevent.cpp, 0x30 bytes: +0 vtable 0x143364168,
 * +8 event id, +0x10 debug name (0 = only formats "%u" into a scratch buffer, vt+0x48), +0x18
 * flags (0x6488 in the menu's own objects: plain post on the default emitter), +0x20 value
 * passed to the post; the rest unused on this path) and play them with FUN_140ea7fec on the main
 * thread (ui_sound_tick, console update), exactly as the menus do. */
#define SND_UI_HOVER 910958959u
#define SND_UI_CLICK 2625004996u
#define SND_UI_BACK 1608219033u           /* Esc back out of a menu page (logged 2026-12-12, checked by replaying it) */
static uint64_t g_snd_ev[3][6];            /* our SoundEvent objects (0x30 bytes each): hover, click, back */
static int g_snd_ready;
static volatile LONG g_snd_req;
/* which: 0 hover, 1 click, 2 back */
void fhx_ui_sound(int which) { InterlockedOr(&g_snd_req, which >= 2 ? 4 : which ? 2 : 1); }

static void ui_sound_init(void) {
    void **vt = (void **)(g_game_base + 0x03364168);
    if (!rd_ok(vt, 0x50) || vt[0] != (void *)(g_game_base + 0x00EA8784) || vt[9] != (void *)(g_game_base + 0x00E93D84)) {
        patch_log("UI SOUNDS SKIPPED: SoundEvent vtable not as expected\n");
        return;
    }
    static const uint32_t ids[3] = { SND_UI_HOVER, SND_UI_CLICK, SND_UI_BACK };
    for (int i = 0; i < 3; i++) {
        uint8_t *e = (uint8_t *)g_snd_ev[i];
        memset(e, 0, sizeof(g_snd_ev[i]));
        *(void **)e = vt;
        *(uint32_t *)(e + 8) = ids[i];
        *(uint16_t *)(e + 0x18) = 0x6488;
    }
    g_snd_ready = 1;
}

static volatile LONG g_mute_n, g_mute_hits[2];     /* sounds that were not played: at SoundPostEvent, at AK::SoundEngine::PostEvent */
static int fl_muted(const uint8_t *emitter);
static volatile LONG g_mvv_off;
static int mvv_silent(uint8_t *sound, uint8_t *emitter);      /* moves/movevoice.c */
static uint64_t hook_SoundPost(uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8) {
    if (g_sound_log > 0 && a1 && rd_ok((void *)(uintptr_t)a1, 0x28)) {
        uint8_t *ra = (uint8_t *)__builtin_return_address(0);
        uint32_t id = *(uint32_t *)(uintptr_t)(a1 + 8);
        InterlockedDecrement(&g_sound_log);
        const char *nm = *(const char **)(uintptr_t)(a1 + 0x10);
        conlog("~ sound: id %u %.70s obj %p emitter %p flags 0x%X from +0x%llX", id, rd_ok(nm, 8) ? nm : "", (void *)(uintptr_t)a1, (void *)(uintptr_t)a2,
               (unsigned)a3, (unsigned long long)(ra - g_game_base));
        LONG n = g_snd_nseen, i;
        for (i = 0; i < n && i < SND_SEEN; i++) if (g_snd_seen[i].id == id) { g_snd_seen[i].obj = a1; break; }
        if (i == n && n < SND_SEEN) { g_snd_seen[n].id = id; g_snd_seen[n].obj = a1; InterlockedIncrement(&g_snd_nseen); }
    }
    if (g_mute_n && fl_muted((uint8_t *)(uintptr_t)a2)) { InterlockedIncrement(&g_mute_hits[0]); return 0; }      /* fighters.c */
    if (g_mvv_off && mvv_silent((uint8_t *)(uintptr_t)a1, (uint8_t *)(uintptr_t)a2)) return 0;
    return orig_SoundPost(a1, a2, a3, a4, a5, a6, a7, a8);
}

static void ui_sound_tick(void) {
    LONG r = g_snd_req ? InterlockedExchange(&g_snd_req, 0) : 0;
    if (!r || !g_snd_ready) return;
    pfn_fac8 post = orig_SoundPost ? orig_SoundPost : (pfn_fac8)(g_game_base + 0x00EA7FEC);
    post((uint64_t)(uintptr_t)g_snd_ev[(r & 4) ? 2 : (r & 2) ? 1 : 0], 0, 0, 0, 0, 0, 0, 0);   /* back, else click, covers a hover */
}

/* ---- between rounds (diagnostic + hold) -------------------------------------------------------
 * FUN_140bbc7b8(session) runs every frame in the between-rounds pause (InSessionGameplay_MatchSumUp):
 * when session+0x20c ms have passed since session+0x1378 it calls FUN_140bad438, which starts the
 * next round (round number session+0x464 + 1). Skipping it holds the game in the pause.
 * Session +0x204 = rounds to win, +0x208 = most rounds (the custom match option ROUNDS TO WIN:
 * Best of 9 -> 5/9; checked 2026-12-05). Each pause start is logged; fh_holdround 2 holds here. */
static uint8_t *phase_record(void);
static int g_bp_n, g_bp_rw;
static uint64_t g_bp_addr[4];
static PVOID g_bp_veh;
static LONG CALLBACK bp_handler(EXCEPTION_POINTERS *ep);
static DWORD WINAPI BpLogThread(LPVOID p);
static int bp_apply(void);
typedef void (*pfn_SumUpCheck)(uint8_t *session);
static pfn_SumUpCheck orig_SumUpCheck;
static volatile LONG g_round_hold;
static void hook_SumUpCheck(uint8_t *session) {
    static uint32_t last_start;
    g_gp_session = session;
    if (rd_ok(session, 0x13a0)) {
        uint32_t start = *(uint32_t *)(session + 0x1378);
        if (start != last_start) {
            last_start = start;
            conlog("~ round pause: session %p round %d delay %u ms start %u cfg %d/%d/%d state %u",
                   (void *)session, *(int *)(session + 0x464), *(uint32_t *)(session + 0x20c), start,
                   *(int *)(session + 0x200), *(int *)(session + 0x204), *(int *)(session + 0x208),
                   *(uint32_t *)(session + 0xe8));
        }
    }
    if (g_round_hold == 2) return;              /* held: stay in the pause */
    orig_SumUpCheck(session);
}

/* ---- round end events --------------------------------------------------------------------------
 * FUN_14171d368(session, event, arg) = the session's reaction to a round event from the simulation
 * (reached from the message handler FUN_1417b2c60): 1-4 move the session state to 9/10/0xB/0xC,
 * 5 -> 0x13, 6 -> 0x16 or 0xF. In a duel round: event 3 = Resolution (0xB, winner standing),
 * about 9 s later event 4 = EndOfMatch (0xC, fade, pause, next round).
 * Keeping event 4 back does not hold anything: the gameplay session ends the round on its own
 * (the event = the simulation's MatchPhase change, 1 Warmup 2 Combat 3 Resolution 4 EndOfMatch).
 * Hold (fh_holdround 1, tested 2026-12-05): at event 3 the Resolution length (match settings +0x64,
 * 9000 ms in Duel) is set to an hour; on release it is set so the Resolution ends 1.5 s later.
 * Both the fade (FUN_141723ebc) and the match manager's round end (via FUN_141756278, from
 * 1412ED0B5) read that value, so the winner stays standing and the round ends normally after. */
typedef void (*pfn_SessEvent)(uint8_t *session, int ev, uint32_t arg);
static pfn_SessEvent orig_SessEvent;
static DWORD g_main_tid;
/* Match settings object (FUN_1412097f0(DAT_14436a5a0 + 0x1460)): handle at +0x2e8, object = *handle
 * when bit 28 of handle+0xc is set. The flow session's Resolution update fades out at
 * start + settings[0x64] - settings[0xd0]; settings[0x64] is likely the Resolution length the
 * simulation also uses (checked by the read breakpoint armed during Resolution). */
static uint8_t *match_settings(void) {
    if (!g_game_base) return NULL;
    uint8_t *g = *(uint8_t **)(g_game_base + 0x436a5a0);
    if (!rd_ok(g + 0x1748, 8)) return NULL;
    uint8_t *h = *(uint8_t **)(g + 0x1748);
    if (!rd_ok(h, 0x10) || !((*(uint32_t *)(h + 0xc) >> 28) & 1)) return NULL;
    uint8_t *o = *(uint8_t **)h;
    return rd_ok(o, 0x100) ? o : NULL;
}
static uint8_t *g_res_settings;          /* settings whose Resolution length we changed */
static uint32_t g_res_saved, g_res_start;
static volatile LONG g_res_held;
static void hook_SessEvent(uint8_t *session, int ev, uint32_t arg) {
    conlog("~ round event %d arg %u (session %p, thread %s, from %llX)", ev, arg, (void *)session,
           GetCurrentThreadId() == g_main_tid ? "main" : "other",
           (unsigned long long)((uint8_t *)__builtin_return_address(0) - g_game_base + 0x140000000ULL));
    uint8_t *st = match_settings();
    if (ev == 3 && st) {
        uint8_t *rec = phase_record();
        conlog("~ round end: winner team %d, resolution %u ms", rec ? *(int *)(rec + 0x28) : -1,
               *(uint32_t *)(st + 0x64));
        if (g_mw_on) hw_log_hits("the round ended");
        if (g_round_hold == 1) {            /* hold: stretch the Resolution while held */
            g_res_start = rec ? *(uint32_t *)(rec + 0x24) : 0;
            g_res_settings = st;
            g_res_saved = *(uint32_t *)(st + 0x64);
            *(uint32_t *)(st + 0x64) = 3600000;
            InterlockedExchange(&g_res_held, 1);
            conlog("~ resolution held (length %u -> 3600000, start %u)", g_res_saved, g_res_start);
        }
    }
    if (ev != 3 && g_res_settings) {        /* round over: put the length back */
        if (rd_ok(g_res_settings, 0x68)) *(uint32_t *)(g_res_settings + 0x64) = g_res_saved;
        g_res_settings = NULL;
        InterlockedExchange(&g_res_held, 0);
    }
    fhu_phase(ev);                          /* mods: round start / end / over */
    orig_SessEvent(session, ev, arg);
}
static void round_event_tick(void) {
    g_main_tid = GetCurrentThreadId();
    if (g_res_held && g_round_hold != 1 && g_res_settings && rd_ok(g_res_settings, 0x68)) {
        /* release: the Resolution ends 1.5 s from now (same clock as the record's start time) */
        uint32_t now = (uint32_t)(*(int64_t *)(g_game_base + 0x4494758) / 1000);
        uint32_t len = now - g_res_start + 1500;
        *(uint32_t *)(g_res_settings + 0x64) = len;
        InterlockedExchange(&g_res_held, 0);
        conlog("~ resolution released: length %u (now %u)", len, now);
    }
}

/* FUN_140bba9e0(gameplay session): the gameplay session's match prepare (before every round,
 * also round 1): keeps the session for the modding API (rounds to win = +0x204). */
typedef void (*pfn_MatchPrepare)(uint8_t *session);
static pfn_MatchPrepare orig_MatchPrepare;
static void hook_MatchPrepare(uint8_t *session) {
    g_gp_session = session;
    orig_MatchPrepare(session);
}

static int install_facade_hooks(uint8_t *base) {
    static const uint8_t e_movrax[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10 };
    static const uint8_t e_gameend[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x68, 0x10 };
    static const uint8_t e_conncheck[] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9 };
    static const uint8_t e_sessfound[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x55, 0x56, 0x57, 0x41, 0x54 };
    static const uint8_t e_mission[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x44, 0x89, 0x4C, 0x24, 0x20 };
    static const uint8_t e_r11_60[] = { 0x4C, 0x8B, 0xDC, 0x53, 0x48, 0x83, 0xEC, 0x60 };
    static const uint8_t e_r11_40[] = { 0x4C, 0x8B, 0xDC, 0x53, 0x48, 0x83, 0xEC, 0x40 };
    static const uint8_t e_getheroes[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x4C, 0x89, 0x44, 0x24, 0x18 };
    static const uint8_t e_gethero[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10 };
    static const uint8_t e_r11_mov[] = { 0x4C, 0x8B, 0xDC, 0x49, 0x89, 0x5B, 0x08, 0x49, 0x89, 0x73, 0x10 };
    static const uint8_t e_findlo[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x40 };
    static const uint8_t e_lastsel[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10 };
    static const uint8_t e_rax_bx10[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10, 0x48, 0x89, 0x70, 0x18 };
    static const uint8_t e_rax_bx08bp[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x68, 0x10 };
    static const uint8_t e_bx_dx[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x54, 0x24, 0x10 };
    static const uint8_t e_abil[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10 };
    static const uint8_t e_bx_si[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10 };
    static const uint8_t e_bx_di[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x7C, 0x24, 0x10 };
    static const uint8_t e_sumup[] = { 0x48, 0x83, 0xEC, 0x28, 0x8B, 0x81, 0xE8, 0x00, 0x00, 0x00 };
    static const struct { uint32_t rva; const uint8_t *e; size_t n; void *hook; pfn_fac8 *orig; const char *name; } h[] = {
        { 0x00999058, e_movrax, sizeof(e_movrax), (void *)hook_fac_SetLoadout, &orig_fac_SetLoadout, "Fac.SetLoadout" },
        { 0x00998870, e_movrax, sizeof(e_movrax), (void *)hook_fac_SetLoadoutGear, &orig_fac_SetLoadoutGear, "Fac.SetLoadoutGear" },
        { 0x00998A68, e_movrax, sizeof(e_movrax), (void *)hook_fac_SetLoadoutFeats, &orig_fac_SetLoadoutFeats, "Fac.SetLoadoutFeats" },
        { 0x00998684, e_movrax, sizeof(e_movrax), (void *)hook_fac_RemoveLoadoutGear, &orig_fac_RemoveLoadoutGear, "Fac.RemoveLoadoutGear" },
        { 0x0099F15C, e_r11_40, sizeof(e_r11_40), (void *)hook_fac_ModifyVisual, &orig_fac_ModifyVisual, "Fac.ModifyVisual" },
        { 0x0099BFDC, e_mission, sizeof(e_mission), (void *)hook_fac_CampaignMissionEnd, &orig_fac_CampaignMissionEnd, "Fac.CampaignMissionEnd" },
        { 0x0099C2EC, e_movrax, sizeof(e_movrax), (void *)hook_fac_CampaignObjectiveEnd, &orig_fac_CampaignObjectiveEnd, "Fac.CampaignObjectiveEnd" },
        { 0x0099B998, e_gameend, sizeof(e_gameend), (void *)hook_fac_GameEnd, &orig_fac_GameEnd, "Fac.GameEnd" },
        { 0x0099D194, e_r11_60, sizeof(e_r11_60), (void *)hook_fac_GetLastCompletedMission, &orig_fac_GetLastCompletedMission, "Fac.GetLastCompletedMission" },
        { 0x0099B270, e_getheroes, sizeof(e_getheroes), (void *)hook_fac_GetHeroes, &orig_fac_GetHeroes, "Fac.GetHeroes" },
        { 0x0099B0E8, e_gethero, sizeof(e_gethero), (void *)hook_fac_GetHero, &orig_fac_GetHero, "Fac.GetHero" },
        { 0x00998F24, e_r11_mov, sizeof(e_r11_mov), (void *)hook_fac_GetLoadout, &orig_fac_GetLoadout, "Fac.GetLoadout" },
        { 0x00A12A44, e_findlo, sizeof(e_findlo), (void *)hook_FindLoadout, &orig_FindLoadout, "FindLoadout" },
        { 0x009F6368, e_lastsel, sizeof(e_lastsel), (void *)hook_LoadoutLastEdited, &orig_LoadoutLastEdited, "LoadoutLastEdited" },
        { 0x009F6494, e_lastsel, sizeof(e_lastsel), (void *)hook_LoadoutLastPlayed, &orig_LoadoutLastPlayed, "LoadoutLastPlayed" },
        { 0x01A5E308, e_rax_bx10, sizeof(e_rax_bx10), (void *)hook_ArcStart, &orig_ArcStart, "ArcStart" },
        { 0x01A60784, e_rax_bx08bp, sizeof(e_rax_bx08bp), (void *)hook_ArcEncounter, &orig_ArcEncounter, "ArcEncounter" },
        { 0x01A608CC, e_bx_dx, sizeof(e_bx_dx), (void *)hook_ArcEncounter2, &orig_ArcEncounter2, "ArcEncounter2" },
        { 0x01A60714, e_bx_di, sizeof(e_bx_di), (void *)hook_ModPair, (pfn_fac8 *)&orig_ModPair, "ArcModifierLevels" },
        { 0x01A5EC74, e_gethero, sizeof(e_gethero), (void *)hook_ArcLaunch, &orig_ArcLaunch, "ArcLaunch" },
        { 0x01A61040, e_bx_si, sizeof(e_bx_si), (void *)hook_ArcPickRandom, &orig_ArcPickRandom, "ArcPickRandom" },
        { 0x01104A78, e_gethero, sizeof(e_gethero), (void *)hook_SessionStart, &orig_SessionStart, "SessionStart" },
        { 0x01104FCC, e_gameend, sizeof(e_gameend), (void *)hook_SessMM, &orig_SessMM, "SessionMatchmaking" },
        { 0x016A19A4, e_conncheck, sizeof(e_conncheck), (void *)hook_ConnCheckEnter, (pfn_fac8 *)&orig_ConnCheckEnter, "ConnCheckEnter" },
        { 0x011432C4, e_gameend, sizeof(e_gameend), (void *)hook_SessLobby, &orig_SessLobby, "SessionLobby" },
        { 0x01104C9C, e_gameend, sizeof(e_gameend), (void *)hook_SessHost, &orig_SessHost, "SessionHost" },
        { 0x01105274, e_sessfound, sizeof(e_sessfound), (void *)hook_SessFound1, &orig_SessFound1, "SessionFound1" },
        { 0x011054F4, e_sessfound, sizeof(e_sessfound), (void *)hook_SessFound2, &orig_SessFound2, "SessionFound2" },
        { 0x01519FF4, e_rax_bx10, sizeof(e_rax_bx10), (void *)hook_ModSpawn, (pfn_fac8 *)&orig_ModSpawn, "ModifiersOnSpawn" },
        { 0x01A5FBE8, e_lastsel, sizeof(e_lastsel), (void *)hook_ModDeps, (pfn_fac8 *)&orig_ModDeps, "ModifiersMatchData" },
        { 0x015299F0, e_movrax, sizeof(e_movrax), (void *)hook_ModDeath, &orig_ModDeath, "FighterRespawn" },
        { 0x012C2428, e_bx_si, sizeof(e_bx_si), (void *)hook_ScorePost, (pfn_fac8 *)&orig_ScorePost, "ScorePost" },
        { 0x01527030, e_abil, sizeof(e_abil), (void *)hook_AbilityDone, (pfn_fac8 *)&orig_AbilityDone, "AbilityDone" },
        { 0x01625820, e_bx_si, sizeof(e_bx_si), (void *)hook_FeatNotify, (pfn_fac8 *)&orig_FeatNotify, "FeatNotify" },
        { 0x01C40198, e_rax_bx10, sizeof(e_rax_bx10), (void *)hook_DevLoc, (pfn_fac8 *)&orig_DevLoc, "DevMenuLocations" },
        { 0x011A5474, e_movrax, sizeof(e_movrax), (void *)hook_DevAddItem, &orig_DevAddItem, "WidgetAddItem" },
        { 0x00EA7FEC, e_movrax, sizeof(e_movrax), (void *)hook_SoundPost, &orig_SoundPost, "SoundPostEvent" },
        { 0x00BBC7B8, e_sumup, sizeof(e_sumup), (void *)hook_SumUpCheck, (pfn_fac8 *)&orig_SumUpCheck, "RoundPauseCheck" },
        { 0x0171D368, e_lastsel, sizeof(e_lastsel), (void *)hook_SessEvent, (pfn_fac8 *)&orig_SessEvent, "RoundEvent" },
        { 0x00BBA9E0, e_findlo, sizeof(e_findlo), (void *)hook_MatchPrepare, (pfn_fac8 *)&orig_MatchPrepare, "MatchPrepare" },
    };
    int ok = 0;
    for (size_t i = 0; i < sizeof(h) / sizeof(h[0]); i++)
        if ((*h[i].orig = (pfn_fac8)install_detour_to((void **)h[i].orig, base + h[i].rva, h[i].e, h[i].n, h[i].hook, h[i].name)))
            ok++;
    ui_sound_init();
    if ((orig_ClientMissionEnd = (pfn_fac8)install_detour_to((void **)&orig_ClientMissionEnd, base + 0x00961CE4, e_movrax, sizeof(e_movrax),
                                                          (void *)hook_ClientMissionEnd, "BzClientMissionEnd")))
        ok++;
    /* modifier controller update = vtable 0x1433e16f8 slot 8 (only reached through the vtable) */
    void **slot = (void **)(base + 0x033E1738);
    if (*slot == (void *)(base + 0x0151D2E0)) {
        DWORD op;
        if (VirtualProtect(slot, 8, PAGE_READWRITE, &op)) {
            orig_ModUpd = (pfn_ModUpd)*slot;
            *slot = (void *)hook_ModUpd;
            VirtualProtect(slot, 8, op, &op);
            patch_log("HOOK ModifiersUpdate (vtable slot): installed\n");
            ok++;
        }
    } else patch_log("HOOK ModifiersUpdate: vtable slot has unexpected %p, skipped\n", *slot);
    /* DEV CHEATS page init = vtable 0x143459340 slot 23 (only reached through the vtable) */
    slot = (void **)(base + 0x034593F8);
    if (*slot == (void *)(base + 0x01C4351C)) {
        DWORD op;
        if (VirtualProtect(slot, 8, PAGE_READWRITE, &op)) {
            orig_DevMainInit = (pfn_PageInit)*slot;
            *slot = (void *)hook_DevMainInit;
            VirtualProtect(slot, 8, op, &op);
            ok++;
        }
    }
    return ok;
}

/* Called once per frame from the console hook (main thread), in case the
 * game stops calling the update for an unacquired device. */
static void reacq_tick(void) {
    for (int i = 0; i < 8; i++)
        if (g_input_devs[i]) reacq_check(g_input_devs[i]);
}

static int install_input_fix(uint8_t *base) {
    static const uint8_t expect[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x30 };
    orig_DevUpdate = (pfn_DevUpdate)install_detour_to((void **)&orig_DevUpdate, base + 0x00692A38, expect, sizeof(expect),
                                                   (void *)hook_DevUpdate, "InputDevUpdate");
    patch_log("INPUT FIX (re-acquire lost DI wrappers): %s\n", orig_DevUpdate ? "installed" : "FAILED");
    return orig_DevUpdate != NULL;
}

/* Key query FUN_140692eec(this, gameKey, prev) -> float (1.0 = down). Count
 * calls / "down" answers per caller to find the gameplay consumer and see
 * whether it stops asking (or ignores the answer) once input dies. */
typedef float (*pfn_KeyValue)(uint8_t *self, uint64_t key, uint64_t prev);
static pfn_KeyValue orig_KeyValue = NULL;
static struct { uint8_t *ra; volatile LONG calls, downs; volatile DWORD last_down; } g_kq[16];
static volatile LONG g_kq_calls = 0, g_kq_downs = 0;

static float hook_KeyValue(uint8_t *self, uint64_t key, uint64_t prev) {
    uint8_t *ra = (uint8_t *)__builtin_return_address(0);
    float v = orig_KeyValue(self, key, prev);
    InterlockedIncrement(&g_kq_calls);
    if (v != 0.0f) InterlockedIncrement(&g_kq_downs);
    for (int i = 0; i < 16; i++) {
        if (g_kq[i].ra == ra || (!g_kq[i].ra && InterlockedCompareExchangePointer((void **)&g_kq[i].ra, ra, NULL) == NULL)) {
            if (g_kq[i].ra != ra) continue;
            InterlockedIncrement(&g_kq[i].calls);
            if (v != 0.0f) { InterlockedIncrement(&g_kq[i].downs); g_kq[i].last_down = GetTickCount(); }
            break;
        }
    }
    return v;
}

static void kq_dump(void) {
    DWORD now = GetTickCount();
    conlog("! keyquery total calls=%ld downs=%ld", g_kq_calls, g_kq_downs);
    for (int i = 0; i < 16 && g_kq[i].ra; i++)
        conlog("!    caller 0x%llX calls=%ld downs=%ld last_down=%lums ago",
               (unsigned long long)(g_kq[i].ra - g_game_base) + 0x140000000ULL, g_kq[i].calls, g_kq[i].downs,
               g_kq[i].last_down ? (unsigned long)(now - g_kq[i].last_down) : 0UL);
}

static int install_kq_hook(uint8_t *base) {
    static const uint8_t expect[] = { 0x44, 0x8B, 0x89, 0x30, 0x08, 0x00, 0x00, 0x45, 0x33, 0xDB };
    orig_KeyValue = (pfn_KeyValue)install_detour_to((void **)&orig_KeyValue, base + 0x00692EEC, expect, sizeof(expect),
                                                 (void *)hook_KeyValue, "KeyValue");
    return orig_KeyValue != NULL;
}

/* Gameplay input sources (vtables ~0x1432D3B00) hold their device id at +0x18;
 * key queries return 0 while it is 0. Unbind FUN_140697c58(this, int *id)
 * clears it when +0x18 == *id; TryBind FUN_140697bf4(this, int *id) sets it
 * if device id's GUID matches this+0x8/+0x10. Log both to find who unbinds
 * the keyboard/mouse during key spam and why nothing rebinds them. */
typedef void (*pfn_Unbind)(uint8_t *self, int *id);
typedef char (*pfn_TryBind)(uint8_t *self, int *id);
static pfn_Unbind orig_Unbind = NULL;
static pfn_TryBind orig_TryBind = NULL;
static volatile LONG g_unbind_logs = 0, g_trybind_logs = 0;

static void hook_Unbind(uint8_t *self, int *id) {
    uint8_t *ra = (uint8_t *)__builtin_return_address(0);
    int before = *(int *)(self + 0x18), want = id ? *id : -1;
    orig_Unbind(self, id);
    int after = *(int *)(self + 0x18);
    if (before != after && InterlockedIncrement(&g_unbind_logs) <= 400) {
        char n[160];
        conlog("~ UNBIND src=%p (%s) id=%d bound %d->%d from 0x%llX", self, rtti_name(self, n, sizeof(n)),
               want, before, after, (unsigned long long)(ra - g_game_base) + 0x140000000ULL);
    }
}

static char hook_TryBind(uint8_t *self, int *id) {
    uint8_t *ra = (uint8_t *)__builtin_return_address(0);
    int before = *(int *)(self + 0x18), want = id ? *id : -1;
    char r = orig_TryBind(self, id);
    int after = *(int *)(self + 0x18);
    if (before != after && InterlockedIncrement(&g_trybind_logs) <= 400)
        conlog("~ BIND src=%p id=%d bound %d->%d from 0x%llX", self, want, before, after,
               (unsigned long long)(ra - g_game_base) + 0x140000000ULL);
    return r;
}

static int install_bind_hooks(uint8_t *base) {
    static const uint8_t e_unbind[] = { 0x8B, 0x41, 0x18, 0x85, 0xC0 };
    static const uint8_t e_trybind[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10 };
    orig_Unbind = (pfn_Unbind)install_detour_to((void **)&orig_Unbind, base + 0x00697C58, e_unbind, sizeof(e_unbind),
                                             (void *)hook_Unbind, "InputUnbind");
    orig_TryBind = (pfn_TryBind)install_detour_to((void **)&orig_TryBind, base + 0x00697BF4, e_trybind, sizeof(e_trybind),
                                               (void *)hook_TryBind, "InputTryBind");
    return orig_Unbind || orig_TryBind;
}

/* Input-source queries: KeyDown FUN_140697d78(this, key) and AxisValue
 * FUN_140697c68(this, ...) both return 0 while this+0x18 (device id) is 0.
 * Track every source object seen (with its current id) and per-caller
 * counts, to tell "sources no longer polled" from "new unbound sources". */
typedef float (*pfn_SrcQuery)(uint8_t *self, uint64_t a2, uint64_t a3);
static pfn_SrcQuery orig_SrcKey = NULL, orig_SrcAxis = NULL;
static struct { uint8_t *self; volatile LONG calls; volatile int id; volatile DWORD last; } g_src[64];
static struct { uint8_t *ra; volatile LONG calls, unbound; volatile DWORD last; } g_srcq[2][16];

static void src_note(int kind, uint8_t *self, uint8_t *ra) {
    int id = *(int *)(self + 0x18);
    DWORD now = GetTickCount();
    for (int i = 0; i < 64; i++) {
        if (g_src[i].self == self ||
            (!g_src[i].self && InterlockedCompareExchangePointer((void **)&g_src[i].self, self, NULL) == NULL)) {
            if (g_src[i].self != self) continue;
            InterlockedIncrement(&g_src[i].calls);
            g_src[i].id = id;
            g_src[i].last = now;
            break;
        }
    }
    for (int i = 0; i < 16; i++) {
        if (g_srcq[kind][i].ra == ra ||
            (!g_srcq[kind][i].ra && InterlockedCompareExchangePointer((void **)&g_srcq[kind][i].ra, ra, NULL) == NULL)) {
            if (g_srcq[kind][i].ra != ra) continue;
            if (g_srcq[kind][i].calls == 0) {
                /* first time this caller is seen: log the full call chain */
                void *frames[24];
                USHORT n = RtlCaptureStackBackTrace(1, 24, frames, NULL);
                char line[600];
                int k = snprintf(line, sizeof(line), "~ srcstack %s via 0x%llX:", kind ? "axis" : "key",
                                 (unsigned long long)(ra - g_game_base) + 0x140000000ULL);
                for (USHORT f = 0; f < n && k < (int)sizeof(line) - 20; f++) {
                    uint8_t *p = (uint8_t *)frames[f];
                    if (p >= g_game_base && p < g_game_base + 0x5000000)
                        k += snprintf(line + k, sizeof(line) - k, " %llX",
                                      (unsigned long long)(p - g_game_base) + 0x140000000ULL);
                }
                conlog("%s", line);
            }
            InterlockedIncrement(&g_srcq[kind][i].calls);
            if (!id) InterlockedIncrement(&g_srcq[kind][i].unbound);
            g_srcq[kind][i].last = now;
            break;
        }
    }
}
static float hook_SrcKey(uint8_t *self, uint64_t a2, uint64_t a3) {
    src_note(0, self, (uint8_t *)__builtin_return_address(0));
    return orig_SrcKey(self, a2, a3);
}
static float hook_SrcAxis(uint8_t *self, uint64_t a2, uint64_t a3) {
    src_note(1, self, (uint8_t *)__builtin_return_address(0));
    return orig_SrcAxis(self, a2, a3);
}

static void src_dump(void) {
    DWORD now = GetTickCount();
    static const char *const kn[2] = { "key", "axis" };
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < 16 && g_srcq[k][i].ra; i++)
            conlog("! src %s caller 0x%llX calls=%ld unbound=%ld last=%lums ago", kn[k],
                   (unsigned long long)(g_srcq[k][i].ra - g_game_base) + 0x140000000ULL, g_srcq[k][i].calls,
                   g_srcq[k][i].unbound, (unsigned long)(now - g_srcq[k][i].last));
    int n = 0;
    for (int i = 0; i < 64 && g_src[i].self; i++, n++)
        conlog("!    source %p id=%d cur_id=%d calls=%ld last=%lums ago", g_src[i].self, g_src[i].id,
               rd_ok(g_src[i].self + 0x18, 4) ? *(int *)(g_src[i].self + 0x18) : -1, g_src[i].calls,
               (unsigned long)(now - g_src[i].last));
    conlog("! src %d sources seen", n);
}

static int install_src_hooks(uint8_t *base) {
    static const uint8_t e_key[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20 };
    static const uint8_t e_axis[] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20 };
    orig_SrcKey = (pfn_SrcQuery)install_detour_to((void **)&orig_SrcKey, base + 0x00697D78, e_key, sizeof(e_key), (void *)hook_SrcKey, "SrcKey");
    orig_SrcAxis = (pfn_SrcQuery)install_detour_to((void **)&orig_SrcAxis, base + 0x00697C68, e_axis, sizeof(e_axis), (void *)hook_SrcAxis, "SrcAxis");
    return orig_SrcKey || orig_SrcAxis;
}

/* Action layers: FUN_141118fe0(owner, player) walks owner+0x2a8 (0x18-byte
 * layer entries); FUN_14111842c(layer, player) evaluates a layer's actions
 * only while layer+8 (enabled byte) is set. Track every layer and log each
 * enabled flip, to find the gameplay layer that gets switched off. */
typedef void (*pfn_LayerFn)(uint8_t *p, uint64_t player);
static pfn_LayerFn orig_LayerEval = NULL, orig_OwnerEval = NULL;
static __thread uint8_t *t_layer_owner = NULL;
static struct { uint8_t *layer, *owner; volatile LONG calls; volatile int enabled; DWORD last; } g_layer[64];

static void hook_OwnerEval(uint8_t *owner, uint64_t player) {
    uint8_t *prev = t_layer_owner;
    t_layer_owner = owner;
    orig_OwnerEval(owner, player);
    t_layer_owner = prev;
}

static void hook_LayerEval(uint8_t *layer, uint64_t player) {
    int en = layer[8];
    for (int i = 0; i < 64; i++) {
        if (g_layer[i].layer == layer ||
            (!g_layer[i].layer && InterlockedCompareExchangePointer((void **)&g_layer[i].layer, layer, NULL) == NULL)) {
            if (g_layer[i].layer != layer) continue;
            if (g_layer[i].calls == 0) {
                g_layer[i].owner = t_layer_owner;
                g_layer[i].enabled = en;
                conlog("~ layer %p owner=%p id=%016llX enabled=%d", layer, t_layer_owner,
                       (unsigned long long)*(uint64_t *)layer, en);
            } else if (g_layer[i].enabled != en) {
                conlog("~ LAYER %p owner=%p id=%016llX enabled %d->%d", layer, g_layer[i].owner,
                       (unsigned long long)*(uint64_t *)layer, g_layer[i].enabled, en);
                g_layer[i].enabled = en;
            }
            InterlockedIncrement(&g_layer[i].calls);
            g_layer[i].last = GetTickCount();
            break;
        }
    }
    orig_LayerEval(layer, player);
}

static void layers_dump(void) {
    DWORD now = GetTickCount();
    for (int i = 0; i < 64 && g_layer[i].layer; i++) {
        uint8_t *l = g_layer[i].layer;
        uint8_t *acts = rd_ok(l + 0x10, 8) ? *(uint8_t **)(l + 0x10) : NULL;
        unsigned nact = rd_ok(acts, 0x10) ? (*(unsigned *)(acts + 8) & 0x3fff) : 0;
        conlog("! layer %p owner=%p id=%016llX enabled=%d actions=%u calls=%ld last=%lums ago", l,
               g_layer[i].owner, rd_ok(l, 8) ? (unsigned long long)*(uint64_t *)l : 0ULL,
               rd_ok(l + 8, 1) ? l[8] : -1, nact, g_layer[i].calls, (unsigned long)(now - g_layer[i].last));
    }
}

static int install_layer_hooks(uint8_t *base) {
    static const uint8_t e[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10 };
    orig_LayerEval = (pfn_LayerFn)install_detour_to((void **)&orig_LayerEval, base + 0x0111842C, e, sizeof(e), (void *)hook_LayerEval, "LayerEval");
    orig_OwnerEval = (pfn_LayerFn)install_detour_to((void **)&orig_OwnerEval, base + 0x01118FE0, e, sizeof(e), (void *)hook_OwnerEval, "OwnerEval");
    return orig_LayerEval || orig_OwnerEval;
}

/* Per-player input locks: FUN_14069b0c4(lockmgr, player, level) /
 * FUN_14069b10c(...) inc/dec a refcount at obj+0x88+level*4 and set/clear
 * bit `level` in obj+0xcc (obj = FUN_14069bbf4(lockmgr, player)). Any lock
 * bit below a query's level blocks it (FUN_14069b168), so a leaked level-2
 * lock kills all gameplay input. lockmgr = *(DAT_1442bbc00)+0x130. Log
 * every change for player 0 with the call stack to find the leaker. */
typedef char (*pfn_ILock)(uint8_t *lockmgr, int player, uint8_t level);
typedef uint8_t *(*pfn_ILockObj)(uint8_t *lockmgr, int player);
static pfn_ILock orig_ILockPush = NULL, orig_ILockPop = NULL;
static volatile LONG g_ilock_logs = 0;

static uint8_t *ilock_mgr(void) {
    uint8_t *pm = *(uint8_t **)(g_game_base + 0x042BBC00);
    return rd_ok(pm + 0x130, 8) ? *(uint8_t **)(pm + 0x130) : NULL;
}

static void ilock_note(const char *what, uint8_t *lockmgr, int player, uint8_t level, char r) {
    if (player != 0 || InterlockedIncrement(&g_ilock_logs) > 3000) return;
    uint8_t *o = ((pfn_ILockObj)(g_game_base + 0x0069BBF4))(lockmgr, player);
    void *frames[24];
    USHORT n = RtlCaptureStackBackTrace(1, 24, frames, NULL);
    char line[600];
    int k = snprintf(line, sizeof(line), "~ ilock %s lvl=%u r=%d cnt=%d mask=%X stack:", what, level, r,
                     o && level < 0x11 ? *(int *)(o + 0x88 + level * 4) : -1, o ? *(unsigned *)(o + 0xcc) : 0);
    for (USHORT f = 0; f < n && k < (int)sizeof(line) - 20; f++) {
        uint8_t *p = (uint8_t *)frames[f];
        if (p >= g_game_base && p < g_game_base + 0x5000000)
            k += snprintf(line + k, sizeof(line) - k, " %llX", (unsigned long long)(p - g_game_base) + 0x140000000ULL);
    }
    conlog("%s", line);
}
static int ilock_count(uint8_t *lockmgr, int player, uint8_t level) {
    uint8_t *o = ((pfn_ILockObj)(g_game_base + 0x0069BBF4))(lockmgr, player);
    return rd_ok(o, 0xd0) && level < 0x11 ? *(int *)(o + 0x88 + level * 4) : -1;
}
static void menu_lock_note(uint8_t *lockmgr, int player, uint8_t level) {
    if (player != 0 || level != 7) return;
    uint8_t *o = ((pfn_ILockObj)(g_game_base + 0x0069BBF4))(lockmgr, player);
    if (rd_ok(o, 0xd0)) g_menu_lock = (int *)(o + 0x88 + 7 * 4);
}
static char hook_ILockPush(uint8_t *lockmgr, int player, uint8_t level) {
    char r = orig_ILockPush(lockmgr, player, level);
    menu_lock_note(lockmgr, player, level);
    if (player == 0 && level == 7 && ilock_count(lockmgr, 0, 7) >= 2) g_menu_gap_at = 0;   /* a page is open again */
    ilock_note("push", lockmgr, player, level, r);
    return r;
}
static char hook_ILockPop(uint8_t *lockmgr, int player, uint8_t level) {
    char r = orig_ILockPop(lockmgr, player, level);
    menu_lock_note(lockmgr, player, level);
    if (player == 0 && level == 7) {
        ULONGLONG now = GetTickCount64(), c = g_page_close_at;
        int n = ilock_count(lockmgr, 0, 7);
        if (n >= 0 && n <= 1 && c && now - c < 1500) g_menu_gap_at = now;    /* a close left no page */
    }
    ilock_note("pop ", lockmgr, player, level, r);
    return r;
}

static void ilock_dump(void) {
    uint8_t *lm = ilock_mgr();
    for (int p = 0; lm && p < 2; p++) {
        uint8_t *o = ((pfn_ILockObj)(g_game_base + 0x0069BBF4))(lm, p);
        if (!rd_ok(o, 0xd0)) continue;
        char line[300];
        int k = snprintf(line, sizeof(line), "! ilock player %d mask=%X counts:", p, *(unsigned *)(o + 0xcc));
        for (int l = 0; l < 0x11; l++)
            k += snprintf(line + k, sizeof(line) - k, " %d", *(int *)(o + 0x88 + l * 4));
        conlog("%s", line);
    }
}

/* Release every lock held at `level` for all players (public PopInputLock
 * FUN_140888cb4 with player -2 decrements players 0..8 once). */
static void ilock_release(uint8_t level) {
    uint8_t *pm = *(uint8_t **)(g_game_base + 0x042BBC00);
    uint8_t *lm = ilock_mgr();
    uint8_t *o = lm ? ((pfn_ILockObj)(g_game_base + 0x0069BBF4))(lm, 0) : NULL;
    int n = 0;
    while (o && level < 0x11 && *(int *)(o + 0x88 + level * 4) > 0 && n++ < 16)
        ((char (*)(void *, int, uint8_t))(g_game_base + 0x00888CB4))(pm, -2, level);
    conlog("! ilock released level %u (%d pops)", level, n);
}

static int install_ilock_hooks(uint8_t *base) {
    static const uint8_t e_push[] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20 };
    static const uint8_t e_pop[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20 };
    orig_ILockPush = (pfn_ILock)install_detour_to((void **)&orig_ILockPush, base + 0x0069B0C4, e_push, sizeof(e_push), (void *)hook_ILockPush, "ILockPush");
    orig_ILockPop = (pfn_ILock)install_detour_to((void **)&orig_ILockPop, base + 0x0069B10C, e_pop, sizeof(e_pop), (void *)hook_ILockPop, "ILockPop");
    return orig_ILockPush || orig_ILockPop;
}

static int install_kb_hook(uint8_t *base) {
    static const uint8_t expect[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10,
                                      0x48, 0x89, 0x74, 0x24, 0x18 };
    orig_KbRead = (pfn_KbRead)install_detour_to((void **)&orig_KbRead, base + 0x00693164, expect, sizeof(expect),
                                             (void *)hook_KbRead, "KbRead");
    return orig_KbRead != NULL;
}

static void di_dump(void) {
    EnterCriticalSection(&g_di_lock);
    for (int i = 0; i < 16 && g_di[i].dev; i++) {
        di_stat *s = &g_di[i];
        conlog("! di dev=%p acq=%u/%08lX unacq=%u state=%u/%08lX data=%u/%08lX items=%u max=%u ovf=%u poll=%u/%08lX",
               s->dev, s->calls[DI_ACQ], (unsigned long)s->last[DI_ACQ], s->calls[DI_UNACQ],
               s->calls[DI_STATE], (unsigned long)s->last[DI_STATE], s->calls[DI_DATA],
               (unsigned long)s->last[DI_DATA], s->data_items, s->data_max, s->overflows,
               s->calls[DI_POLL], (unsigned long)s->last[DI_POLL]);
        conlog("!    cb=%lu caller=0x%llX active=%u last_active=%lums ago keys=%02X %02X %02X %02X",
               (unsigned long)s->state_cb,
               s->state_caller ? (unsigned long long)(s->state_caller - g_game_base) + 0x140000000ULL : 0ULL,
               s->active_samples, s->last_active_tick ? (unsigned long)(GetTickCount() - s->last_active_tick) : 0UL,
               s->last_keys[0], s->last_keys[1], s->last_keys[2], s->last_keys[3]);
    }
    LeaveCriticalSection(&g_di_lock);
}

/* !vtrace <vtable address> [slots]: counts calls to every method of a
 * vtable. Each slot is redirected to a 32-byte stub
 *   +0  lock inc qword [rip+16]   (counter at +24)
 *   +8  jmp qword [rip+0]         (original at +14)
 * which leaves every register and argument untouched. A thread logs every
 * 0.5 s the slots that were called ("~ vtrace <vt> slot N (fn ..) +k"), so
 * pressing a UI button shows which methods ran. !vtrace off restores all. */
#define VT_MAX 256
static struct { uint64_t *slot; uint64_t orig; uint8_t *stub; LONG64 seen; uint64_t vt; int idx; } g_vt[VT_MAX];
static volatile LONG g_vt_n;
static uint8_t *g_vt_stubs;

static DWORD WINAPI VtraceThread(LPVOID p) {
    (void)p;
    for (;;) {
        Sleep(500);
        for (int i = 0; i < g_vt_n; i++) {
            LONG64 c = *(volatile LONG64 *)(g_vt[i].stub + 24);
            if (c != g_vt[i].seen) {
                conlog("~ vtrace %llX slot %d (fn 0x%llX) +%lld", (unsigned long long)g_vt[i].vt, g_vt[i].idx,
                       (unsigned long long)(g_vt[i].orig - (uint64_t)(uintptr_t)g_game_base + 0x140000000ULL),
                       (long long)(c - g_vt[i].seen));
                g_vt[i].seen = c;
            }
        }
    }
    return 0;
}

static void vtrace_cmd(const char *arg) {
    while (*arg == ' ') arg++;
    if (!strncmp(arg, "off", 3)) {
        int n = g_vt_n;
        for (int i = 0; i < n; i++) {
            DWORD old;
            VirtualProtect(g_vt[i].slot, 8, PAGE_READWRITE, &old);
            *g_vt[i].slot = g_vt[i].orig;
            VirtualProtect(g_vt[i].slot, 8, old, &old);
        }
        g_vt_n = 0;
        conlog("! vtrace: %d slot(s) restored", n);
        return;
    }
    char *end;
    uint64_t addr = strtoull(arg, &end, 16);
    int slots = (int)strtol(end, NULL, 0);
    if (slots <= 0 || slots > 96) slots = 96;
    if (addr >= 0x140000000ULL) addr -= 0x140000000ULL;
    if (!g_vt_stubs) {
        g_vt_stubs = alloc_near(g_game_base + 0x01000000, VT_MAX * 32);
        if (g_vt_stubs) CreateThread(NULL, 0, VtraceThread, NULL, 0, NULL);
    }
    if (!g_vt_stubs) { conlog("! vtrace: no stub memory"); return; }
    uint64_t *vt = (uint64_t *)(g_game_base + addr);
    uint64_t lo = (uint64_t)(uintptr_t)g_game_base + 0x1000, hi = (uint64_t)(uintptr_t)g_game_base + 0x03300000;
    int added = 0;
    for (int s = 0; s < slots && g_vt_n < VT_MAX; s++) {
        if (!rd_ok(vt + s, 8) || vt[s] < lo || vt[s] >= hi) break;   /* past the end of the table */
        int i = g_vt_n;
        uint8_t *st = g_vt_stubs + i * 32;
        static const uint8_t code[14] = { 0xF0, 0x48, 0xFF, 0x05, 0x10, 0, 0, 0, 0xFF, 0x25, 0, 0, 0, 0 };
        memcpy(st, code, sizeof(code));
        memcpy(st + 14, &vt[s], 8);
        memset(st + 22, 0xCC, 2);
        memset(st + 24, 0, 8);
        g_vt[i].slot = vt + s; g_vt[i].orig = vt[s]; g_vt[i].stub = st; g_vt[i].seen = 0;
        g_vt[i].vt = addr + 0x140000000ULL; g_vt[i].idx = s;
        FlushInstructionCache(GetCurrentProcess(), st, 32);
        DWORD old;
        VirtualProtect(vt + s, 8, PAGE_READWRITE, &old);
        vt[s] = (uint64_t)(uintptr_t)st;
        VirtualProtect(vt + s, 8, old, &old);
        InterlockedIncrement(&g_vt_n);
        added++;
    }
    conlog("! vtrace %llX: %d slot(s) traced", (unsigned long long)(addr + 0x140000000ULL), added);
}

/* !findtext <word>: every place in writable memory that holds <word> as
 * ASCII or UTF-16 (to find the chat input's text buffer).
 * !hwbp <addr> [<addr>...] (max 4): CPU data breakpoints (DR0-3, read or
 * write, 2 bytes) on those addresses in every game thread. Each access is
 * recorded by a vectored exception handler as its code address plus the
 * return addresses found on the stack; a thread logs each new distinct
 * call stack ("~ hwbp ...") so pressing a button shows which code read the
 * text. !hwbp off clears them. */
#define BP_SLOTS 256
#define BP_FRAMES 14
static struct { volatile LONG64 hash; volatile LONG count; LONG seen; uint64_t f[BP_FRAMES]; int n; } g_bp[BP_SLOTS];
static volatile LONG g_bp_used;
static uint64_t g_bp_addr[4];
static int g_bp_n;
static int g_bp_rw = 3;               /* DR7 R/W bits: 3 = read or write, 1 = write only */
static PVOID g_bp_veh;

static int bp_is_code(uint64_t v) {
    return v > (uint64_t)(uintptr_t)g_game_base + 0x1000 && v < (uint64_t)(uintptr_t)g_game_base + 0x03300000;
}

static LONG CALLBACK bp_handler(EXCEPTION_POINTERS *ep) {
    if (ep->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP) return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT *c = ep->ContextRecord;
    if (!(c->Dr6 & 0xF)) return EXCEPTION_CONTINUE_SEARCH;
    uint64_t f[BP_FRAMES];
    int n = 0;
    f[n++] = c->Rip;
    uint64_t *sp = (uint64_t *)c->Rsp;
    for (int i = 0; i < 160 && n < BP_FRAMES; i++) {
        uint64_t v;
        if (IsBadReadPtr(sp + i, 8)) break;
        v = sp[i];
        if (bp_is_code(v) && !IsBadReadPtr((void *)(v - 5), 5) &&
            (((uint8_t *)v)[-5] == 0xE8 || ((uint8_t *)v)[-2] == 0xFF || ((uint8_t *)v)[-3] == 0xFF || ((uint8_t *)v)[-6] == 0xFF))
            f[n++] = v;
    }
    uint64_t h = 1469598103934665603ULL;
    for (int i = 0; i < n && i < 8; i++) h = (h ^ f[i]) * 1099511628211ULL;
    int used = g_bp_used;
    for (int i = 0; i < used && i < BP_SLOTS; i++)
        if ((uint64_t)g_bp[i].hash == h) { InterlockedIncrement(&g_bp[i].count); c->Dr6 = 0; return EXCEPTION_CONTINUE_EXECUTION; }
    LONG k = InterlockedIncrement(&g_bp_used) - 1;
    if (k < BP_SLOTS) {
        memcpy(g_bp[k].f, f, sizeof(uint64_t) * n);
        g_bp[k].n = n;
        g_bp[k].count = 1;
        InterlockedExchange64(&g_bp[k].hash, (LONG64)h);
    }
    c->Dr6 = 0;
    return EXCEPTION_CONTINUE_EXECUTION;
}

static DWORD WINAPI BpLogThread(LPVOID p) {
    (void)p;
    for (;;) {
        Sleep(400);
        int used = g_bp_used < BP_SLOTS ? g_bp_used : BP_SLOTS;
        for (int i = 0; i < used; i++) {
            if (!g_bp[i].hash) continue;
            LONG c = g_bp[i].count;
            if (c == g_bp[i].seen) continue;
            char line[600];
            int o = snprintf(line, sizeof(line), "~ hwbp %s #%d x%ld:", g_bp[i].seen ? "again" : "NEW", i, (long)c);
            for (int k = 0; k < g_bp[i].n && o < (int)sizeof(line) - 20; k++)
                o += snprintf(line + o, sizeof(line) - o, " %llX",
                              (unsigned long long)(g_bp[i].f[k] - (uint64_t)(uintptr_t)g_game_base + 0x140000000ULL));
            if (!g_bp[i].seen) conlog("%s", line);
            g_bp[i].seen = c;
        }
    }
    return 0;
}

static int bp_apply_now(void) {
    DWORD me = GetCurrentThreadId(), pid = GetCurrentProcessId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    THREADENTRY32 te = { sizeof(te) };
    int done = 0;
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != pid || te.th32ThreadID == me) continue;
        HANDLE t = OpenThread(THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_SUSPEND_RESUME, FALSE, te.th32ThreadID);
        if (!t) continue;
        if (SuspendThread(t) != (DWORD)-1) {
            CONTEXT c = { 0 };
            c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
            if (GetThreadContext(t, &c)) {
                c.Dr0 = g_bp_n > 0 ? g_bp_addr[0] : 0;
                c.Dr1 = g_bp_n > 1 ? g_bp_addr[1] : 0;
                c.Dr2 = g_bp_n > 2 ? g_bp_addr[2] : 0;
                c.Dr3 = g_bp_n > 3 ? g_bp_addr[3] : 0;
                uint64_t dr7 = 0;
                for (int i = 0; i < g_bp_n; i++)
                    dr7 |= (1ULL << (i * 2)) | ((uint64_t)g_bp_rw << (16 + i * 4)) | (1ULL << (18 + i * 4));   /* enable, R/W or W, 2 bytes */
                c.Dr7 = dr7;
                if (SetThreadContext(t, &c)) done++;
            }
            ResumeThread(t);
        }
        CloseHandle(t);
    }
    CloseHandle(snap);
    return done;
}

static DWORD WINAPI BpApplyThread(LPVOID p) {
    (void)p;
    int t = bp_apply_now();
    conlog("! hwbp: %d address(es) set in %d thread(s)", g_bp_n, t);
    return 0;
}
/* From a helper thread: it can suspend and change the game's main thread,
 * which runs this command. */
static int bp_apply(void) {
    CreateThread(NULL, 0, BpApplyThread, NULL, 0, NULL);
    return -1;
}

static void hwbp_cmd(const char *arg) {
    while (*arg == ' ') arg++;
    g_bp_rw = 3;
    if (*arg == 'w' && arg[1] == ' ') { g_bp_rw = 1; arg += 2; }   /* !hwbp w <addr>: writes only */
    if (!strncmp(arg, "off", 3)) {
        g_bp_n = 0;
        bp_apply();
        conlog("! hwbp: clearing");
        return;
    }
    g_bp_n = 0;
    char *end = (char *)arg;
    while (g_bp_n < 4) {
        uint64_t a = strtoull(end, &end, 16);
        if (!a) break;
        g_bp_addr[g_bp_n++] = a & ~1ULL;
    }
    if (!g_bp_veh) {
        g_bp_veh = AddVectoredExceptionHandler(1, bp_handler);
        CreateThread(NULL, 0, BpLogThread, NULL, 0, NULL);
    }
    bp_apply();
}

/* ---- round phase watch (diagnostic for the card duel hold) -----------------------------------
 * The session's Resolution state (FUN_141723ebc) follows a phase record kept by the simulation:
 * r = DAT_14436a5a0 + 0xbb0; type = *(r+0x1b0), obj = *(r+0x1b8); field index = *(u32)(type+0x20);
 * record = obj + *(u32)(*(type+8) + index*0xc0 + 0x84)  (FUN_140bfd350). Record +0x20 = phase id
 * (5 in a duel round end), +0x24 = when, +0x28 = an id (the round winner?), +0x2c compared by the
 * game with DAT_144631d78. DAT_144494758 = time (the game divides it by 1000). Every change is
 * logged while fh_phasewatch is 1 (off by default). Record = the match manager state: +0x1c MatchPhase,
 * +0x20 MatchResolutionReason, +0x24 MatchResolutionTimeMS, +0x28 MatchResolutionWinnerTeamID. */
static volatile LONG g_phase_watch = 0;
static uint8_t *phase_record(void) {
    uint8_t *b = (uint8_t *)g_game_base;
    if (!b) return NULL;
    uint8_t *g = *(uint8_t **)(b + 0x436a5a0);
    if (!rd_ok(g, 0xbb0 + 0x1c0)) return NULL;
    uint8_t *r = g + 0xbb0;
    uint8_t *type = *(uint8_t **)(r + 0x1b0), *obj = *(uint8_t **)(r + 0x1b8);
    if (!obj || !rd_ok(type, 0x28)) return NULL;
    uint32_t idx = *(uint32_t *)(type + 0x20);
    if (idx >= (*(uint32_t *)(type + 0x10) & 0x3fff)) return NULL;
    uint8_t *fields = *(uint8_t **)(type + 8);
    if (!rd_ok(fields + (size_t)idx * 0xc0, 0x8c)) return NULL;
    uint8_t *rec = obj + *(uint32_t *)(fields + (size_t)idx * 0xc0 + 0x84);
    return rd_ok(rec, 0x30) ? rec : NULL;
}
static void phase_tick(void) {
    static uint8_t *last_rec;
    static uint32_t last[4];
    if (!g_phase_watch) return;
    uint8_t *rec = phase_record();
    if (!rec) { last_rec = NULL; return; }
    uint32_t v[4] = { *(uint32_t *)(rec + 0x20), *(uint32_t *)(rec + 0x24), *(uint32_t *)(rec + 0x28), *(uint32_t *)(rec + 0x2c) };
    if (rec != last_rec || memcmp(v, last, sizeof(v))) {
        int64_t now = *(int64_t *)((uint8_t *)g_game_base + 0x4494758);
        conlog("~ phase %u start %u id %u id2 %u local %u (now %lld ms, record %p)", v[0], v[1], v[2], v[3],
               *(uint32_t *)((uint8_t *)g_game_base + 0x4631d78), (long long)(now / 1000), (void *)rec);
        last_rec = rec;
        memcpy(last, v, sizeof(v));
    }
}

static void findtext_scan(const char *word) {
    /* Reads memory through ReadProcessMemory in 64 KB chunks (a page freed
     * by the game meanwhile only fails the read; direct reads crashed the
     * game). Private (heap) memory only, where UI text lives. */
    while (*word == ' ') word++;
    size_t n = strlen(word);
    if (n < 4 || n > 60) { conlog("! findtext: give a word of 4-60 characters"); return; }
    wchar_t w[64];
    for (size_t i = 0; i <= n; i++) w[i] = (unsigned char)word[i];
    enum { CH = 65536 };
    uint8_t *buf = malloc(CH + 128);
    if (!buf) return;
    HANDLE self = GetCurrentProcess();
    uint8_t *p = (uint8_t *)0x10000;
    MEMORY_BASIC_INFORMATION mbi;
    int hits = 0;
    while (hits < 40 && VirtualQuery(p, &mbi, sizeof(mbi))) {
        uint8_t *next = (uint8_t *)mbi.BaseAddress + mbi.RegionSize;
        if (mbi.State == MEM_COMMIT && mbi.Type == MEM_PRIVATE && (mbi.Protect & PAGE_READWRITE) &&
            !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS | PAGE_NOCACHE | PAGE_WRITECOMBINE)) &&
            mbi.RegionSize <= (SIZE_T)512 << 20) {
            for (uint8_t *c = (uint8_t *)mbi.BaseAddress; c < next && hits < 40; c += CH) {
                SIZE_T want = (SIZE_T)(next - c) < CH + 128 ? (SIZE_T)(next - c) : CH + 128, got = 0;
                if (!ReadProcessMemory(self, c, buf, want, &got) || got < n * 2) continue;
                size_t lim = got < CH ? got : CH;
                for (size_t i = 0; i < lim && hits < 40; i++) {
                    if (buf[i] != (uint8_t)word[0]) continue;
                    if (i + n <= got && !memcmp(buf + i, word, n)) { conlog("! findtext: ascii  %p", (void *)(c + i)); hits++; }
                    else if (i + n * 2 <= got && !memcmp(buf + i, w, n * 2)) { conlog("! findtext: utf16  %p", (void *)(c + i)); hits++; }
                }
            }
        }
        if (next <= p) break;
        p = next;
    }
    free(buf);
    conlog("! findtext '%s': %d hit(s)", word, hits);
}

/* !findobj <vtable address>: objects with that vtable (heap qwords equal to
 * it), same safe background scan as !findtext. Logs each object's address
 * and its first 0x40 bytes. */
static uint64_t g_findobj_vt;
static DWORD WINAPI FindObjThread(LPVOID p) {
    (void)p;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    uint64_t want = g_findobj_vt;
    enum { CH = 65536 };
    uint8_t *buf = malloc(CH);
    if (!buf) return 0;
    HANDLE self = GetCurrentProcess();
    uint8_t *q = (uint8_t *)0x10000;
    MEMORY_BASIC_INFORMATION mbi;
    int hits = 0;
    while (hits < 40 && VirtualQuery(q, &mbi, sizeof(mbi))) {
        uint8_t *next = (uint8_t *)mbi.BaseAddress + mbi.RegionSize;
        if (mbi.State == MEM_COMMIT && mbi.Type == MEM_PRIVATE && (mbi.Protect & PAGE_READWRITE) &&
            !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS | PAGE_NOCACHE | PAGE_WRITECOMBINE)) &&
            mbi.RegionSize <= (SIZE_T)512 << 20) {
            for (uint8_t *c = (uint8_t *)mbi.BaseAddress; c < next && hits < 40; c += CH) {
                SIZE_T want_n = (SIZE_T)(next - c) < CH ? (SIZE_T)(next - c) : CH, got = 0;
                if (!ReadProcessMemory(self, c, buf, want_n, &got)) continue;
                for (size_t i = 0; i + 8 <= got && hits < 40; i += 8) {
                    if (*(uint64_t *)(buf + i) != want) continue;
                    uint8_t o[0x40] = { 0 };
                    SIZE_T g2 = 0;
                    ReadProcessMemory(self, c + i, o, sizeof(o), &g2);
                    char hex[200];
                    int n = 0;
                    for (int k = 8; k < 0x40 && n < 190; k++) n += snprintf(hex + n, sizeof(hex) - n, "%02X%s", o[k], (k & 7) == 7 ? " " : "");
                    conlog("! findobj %p: %s", (void *)(c + i), hex);
                    hits++;
                }
            }
        }
        if (next <= q) break;
        q = next;
    }
    free(buf);
    conlog("! findobj %llX: %d object(s)", (unsigned long long)(want - (uint64_t)(uintptr_t)g_game_base + 0x140000000ULL), hits);
    return 0;
}
static void findobj_cmd(const char *arg) {
    uint64_t a = strtoull(arg, NULL, 16);
    if (a >= 0x140000000ULL) a -= 0x140000000ULL;
    g_findobj_vt = (uint64_t)(uintptr_t)g_game_base + a;
    CreateThread(NULL, 0, FindObjThread, NULL, 0, NULL);
    conlog("! findobj: scanning in the background");
}

/* Debug commands run on the game's main thread (console update): the scan
 * runs on its own low-priority thread so the game keeps running. */
static char g_findtext_word[64];
static DWORD WINAPI FindTextThread(LPVOID p) {
    (void)p;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    findtext_scan(g_findtext_word);
    return 0;
}
static void findtext_cmd(const char *word) {
    snprintf(g_findtext_word, sizeof(g_findtext_word), "%s", word);
    CreateThread(NULL, 0, FindTextThread, NULL, 0, NULL);
    conlog("! findtext: scanning in the background");
}

static DWORD WINAPI CmdPollThread(LPVOID p) {
    (void)p;
    for (;;) {
        Sleep(100);
        if (GetFileAttributesA(g_cmd_path) == INVALID_FILE_ATTRIBUTES) continue;
        DeleteFileA(g_cmd_taken);
        if (!MoveFileA(g_cmd_path, g_cmd_taken)) continue;
        FILE *f = fopen(g_cmd_taken, "r");
        for (int i = 0; !f && i < 100; i++) { Sleep(10); f = fopen(g_cmd_taken, "r"); }      /* a virus scanner can have it open for a moment: the command was lost then */
        if (!f) { conlog("! control channel: a command file could not be read (%d)", errno); continue; }
        char line[CMD_LEN];
        while (fgets(line, sizeof(line), f)) {
            size_t n = strlen(line);
            while (n && (line[n - 1] == '\n' || line[n - 1] == '\r' || line[n - 1] == ' ')) line[--n] = 0;
            if (!n) continue;
            EnterCriticalSection(&g_cmd_lock);
            int next = (g_cmd_tail + 1) % CMDQ_SIZE;
            if (next != g_cmd_head) {
                memcpy(g_cmdq[g_cmd_tail], line, n + 1);
                g_cmd_tail = next;
            }
            LeaveCriticalSection(&g_cmd_lock);
        }
        fclose(f);
        DeleteFileA(g_cmd_taken);
    }
    return 0;
}

/* Players in the current session, from the game's own console lines
 * "Player 'Name' (Name) connected" / "... disconnected" (local one included). */
#define SESS_PLAYERS 32
static char g_sess_players[SESS_PLAYERS][48];
static void fhu_player_left(const char *name);      /* fhu_core.inc.c */
static void sess_player_line(const char *t) {
    if (strncmp(t, "Player '", 8)) return;
    const char *e = strchr(t + 8, 0x27);   /* closing quote */
    if (!e || e - (t + 8) >= 48) return;
    char name[48];
    memcpy(name, t + 8, e - (t + 8));
    name[e - (t + 8)] = 0;
    size_t L = strlen(t);
    int conn = L > 10 && !strcmp(t + L - 10, " connected");
    int disc = L > 13 && !strcmp(t + L - 13, " disconnected");
    if (!conn && !disc) return;
    int i, n = g_sess_player_n;
    for (i = 0; i < n; i++) if (!strcmp(g_sess_players[i], name)) break;
    if (conn && i == n && n < SESS_PLAYERS) { strcpy(g_sess_players[n], name); g_sess_player_n = n + 1; }
    if (disc) fhu_player_left(name);
    if (disc && i < n) { memmove(g_sess_players[i], g_sess_players[i + 1], (n - i - 1) * 48); g_sess_player_n = n - 1; }
}

static void hook_ConsoleAddLine(void *console, const char *text, unsigned *color) {
    if (text && (uintptr_t)text > 0x10000) { conlog("| %.2000s", text); sess_player_line(text); }
    orig_ConsoleAddLine(console, text, color);
}

/* ---- Sound voice limit ----------------------------------------------------
 * Wwise (statically linked, bank version 132). Init.bnk's STMG chunk sets
 * Volume Threshold -48 dB, Max Voice Instances 64, max dangerous virtual
 * voices 50 (CAkBankMgr STMG reader FUN_1426ab240). Setters with a "source"
 * (lower wins; sound engine init FUN_14209f7f0 resets all to 3, the bank
 * uses 2): SetMaxNumVoicesLimit FUN_14209f730(u16 n, src) -> DAT_14474b3a8
 * (source DAT_1441e27d4). The limit is only compared when a voice starts
 * (FUN_1426b2200: counts the playing voices in the list DAT_14474b398 /
 * count DAT_14474b3a0; at the limit it kills the lowest priority voice or
 * refuses the new one), so raising it allocates nothing. 64 voices are
 * enough for 4v4, not for 12v12 or more: sounds dropped out.
 * fh_maxvoices: auto (default) = 64 while teams are normal, 16 per fighter
 * with bigger teams (12v12 = 384, 24v24 = 768; a 12v12 match peaked at 202
 * with 192, and UI sounds lost out); a number = fixed;
 * 0 = the game's own value. Applied with source 0 from the main tick, so a
 * later bank load can't lower it; re-applied after a sound engine restart. */
/* Second limit (found 2026-12-06 after a 24v24 match lost sounds with only
 * ~94 voices playing): per-sound and per-bus "limit sound instances" from the
 * sound data. Max instances of a node = FUN_1426d6450(node, game object)
 * (node+0xA6 & 0x3FF, or a game-parameter value); the global check
 * FUN_1426d6a40 (game object 0) and the per-object check FUN_1426d6bc0 use
 * it, and at the limit the shared limiter FUN_1426b1ff0 steals the lowest
 * priority voice or refuses the new one (0x50 / 2). Tuned for 8 fighters, so
 * global limits (game object 0) are scaled by fighters / 8 (fh_maxvoices auto),
 * or fixed / 64; per-fighter limits stay. Nothing is sized from the value
 * (the limiter keeps it at +0x58, the global check reads it every time). */
static volatile float g_limit_scale = 1.0f;
static volatile LONG g_lim_hits, g_lim_refused;
/* which limits are hit: limiter base L = list - 0x48 (FUN_1426d1580 fills
 * it: +0x10 game object, +0x40 node, +0x58 max), node id = node+0x10 */
struct limstat { uint32_t id; uint16_t max; uint8_t perobj; LONG hits, refused; uint64_t go; };
#define LIMSTAT_N 96
/* fh_soundlimits: 0 off (the game's limits), 1 global (default: limits for
 * all sounds of a kind scaled), 2 all (also the per-fighter / per-object
 * limits, at most x4). Per-object limits are fixed when that object's
 * limiter is made, so a change applies from the next match. */
static int g_set_limits_user = -1;      /* fh_soundlimits: -1 auto (global, all in big matches), else fixed */
static volatile int g_set_limits = 0;   /* in effect, set by audio_tick (0 = the game's own) */
static struct limstat g_limstat[LIMSTAT_N];
static SRWLOCK g_limstat_lock = SRWLOCK_INIT;
static volatile LONG g_lim_hits_obj, g_lim_ref_obj;

typedef uint32_t (*pfn_LimitMax)(void *node, uint64_t gameobj);
static pfn_LimitMax orig_LimitMax;
static uint32_t hook_LimitMax(void *node, uint64_t gameobj) {
    uint32_t r = orig_LimitMax(node, gameobj);
    float k = g_limit_scale;
    /* per-object limits: only through limiter_obj_max (stored max, raised once) */
    if (gameobj || !g_set_limits) k = 1.0f;
    else if (g_set_limits == 2 && k < 2.0f) k = 2.0f;         /* all: at least x2, also in 4v4 (a 4v4 refused 81 of one sound at max 5) */
    if (r && g_set_limits == 3 && !gameobj) return 1000;      /* none: no limit */
    if (r && k > 1.0f) {
        uint32_t v = (uint32_t)((float)r * k + 0.5f);
        r = v > 1000 ? 1000 : v;
    }
    return r;
}

typedef int (*pfn_Limiter)(void *list, uint32_t max, float prio, void *gameobj, char p5, char p6, void *p7, uint32_t p8);
static pfn_Limiter orig_Limiter;
/* Per-object limiters keep their max at +0x58 from when they were made
 * (FUN_1426d1580), and the per-object check FUN_1426d6bc0 compares with it
 * before calling the limiter. Objects that live across matches (a shared
 * sound source) keep the game's value, so with fh_soundlimits all the stored
 * max is raised here, the first time the limiter is reached; the original is
 * remembered so fh_soundlimits global/off puts it back. */
#define LIMORIG_N 512
static struct { void *L; void *node; uint16_t orig; } g_limorig[LIMORIG_N];
static int g_limorig_n;

static uint32_t limiter_obj_max(uint8_t *L, uint32_t max) {
    if (!rd_ok(L, 0x5C)) return max;
    void *node = *(void **)(L + 0x40);
    int i;
    for (i = 0; i < g_limorig_n && g_limorig[i].L != L; i++) ;
    if (i < g_limorig_n && g_limorig[i].node != node) {   /* address reused by another limiter */
        g_limorig[i].node = node;
        g_limorig[i].orig = (uint16_t)max;
    }
    if (i == g_limorig_n) {
        if (g_set_limits < 2 || g_limorig_n >= LIMORIG_N) return max;
        g_limorig[i].L = L;
        g_limorig[i].node = node;
        g_limorig[i].orig = (uint16_t)max;
        g_limorig_n++;
    }
    uint32_t want = g_limorig[i].orig;
    if (g_set_limits == 3) want = 1000;                        /* none: no limit */
    else if (g_set_limits == 2) {
        /* per-source caps (e.g. 2 copies of the hit / parry groups on the
         * player, 2026-12-07 4v4 log: cut ~75 and refused ~46 times a minute):
         * at least x2 in every match, up to x4 with bigger teams */
        float k = g_limit_scale > 4.0f ? 4.0f : g_limit_scale;
        if (k < 2.0f) k = 2.0f;
        want = (uint32_t)((float)want * k + 0.5f);
        if (want > 1000) want = 1000;
    }
    if (*(uint16_t *)(L + 0x58) != (uint16_t)want) *(uint16_t *)(L + 0x58) = (uint16_t)want;
    return want;
}

static int hook_Limiter(void *list, uint32_t max, float prio, void *gameobj, char p5, char p6, void *p7, uint32_t p8) {
    if (gameobj && list) {
        AcquireSRWLockExclusive(&g_limstat_lock);
        max = limiter_obj_max((uint8_t *)list - 0x48, max);
        ReleaseSRWLockExclusive(&g_limstat_lock);
    }
    int r = orig_Limiter(list, max, prio, gameobj, p5, p6, p7, p8);
    InterlockedIncrement(&g_lim_hits);
    if (r != 1) InterlockedIncrement(&g_lim_refused);
    if (gameobj) { InterlockedIncrement(&g_lim_hits_obj); if (r != 1) InterlockedIncrement(&g_lim_ref_obj); }
    uint8_t *L = list ? (uint8_t *)list - 0x48 : NULL;
    uint8_t *node = rd_ok(L, 0x60) ? *(uint8_t **)(L + 0x40) : NULL;
    uint32_t id = rd_ok(node, 0x14) ? *(uint32_t *)(node + 0x10) : 0;
    fxl_limit(id, max, gameobj, r);
    AcquireSRWLockExclusive(&g_limstat_lock);
    int k = -1, lo = 0;
    for (int i = 0; i < LIMSTAT_N; i++) {
        if (g_limstat[i].hits && g_limstat[i].id == id && g_limstat[i].go == (uint64_t)(uintptr_t)gameobj) { k = i; break; }
        if (g_limstat[i].hits < g_limstat[lo].hits) lo = i;
    }
    if (k < 0) { k = lo; g_limstat[k].id = id; g_limstat[k].go = (uint64_t)(uintptr_t)gameobj; g_limstat[k].perobj = gameobj != NULL; g_limstat[k].hits = 0; g_limstat[k].refused = 0; }
    g_limstat[k].max = (uint16_t)max;
    g_limstat[k].hits++;
    if (r != 1) g_limstat[k].refused++;
    ReleaseSRWLockExclusive(&g_limstat_lock);
    return r;
}

/* Third and main cause (2026-12-06: in 24v24 even the "For Honor!" intro
 * shout, the intro cutscene and the player's own execution sounds were
 * silent while voice and instance counts were normal): Wwise memory pools.
 * The sound engine init FUN_140dd8774 sets AkInitSettings.uDefaultPoolSize =
 * 20 MB (0x140DD87B3: C7 45 FC 00 00 40 01; banks' data and every playing
 * voice come from it) and the platform lower engine pool = 8 MB (0x140DD8892:
 * C7 45 C8 00 00 80 00; mixing and decoding memory of the voices), then calls
 * SoundEngine::Init FUN_14209f7f0. Sized for 8 fighters' hero banks; when a
 * pool is full, Malloc FUN_14209ed40(pool, size) returns NULL and the sound
 * silently doesn't play. sound_pools_early() raises both before the game's
 * code runs (DllMain); hook_AkMalloc counts failed allocations per pool and
 * audio_tick logs pool use (table DAT_14470d538, 0x70 per pool, count
 * DAT_14470d530: +0 blocks (0 = free), +0x28 attributes (8 = fixed block pool,
 * e.g. one per loaded bank), +0x64 used, +0x68 reserved). */
#define SND_POOL_DEFAULT_MB 80
#define SND_POOL_LENGINE_MB 32

/* Audio rendering (checked 2026-12-06). For Honor runs Wwise without its own
 * audio thread (AkInitSettings +0x44 bUseSoundBankMgrThread / +0x45
 * bUseLEngineThread, Wwise defaults 1/1, the game sets 0/0 at 0x140DD87CF).
 * Wwise's "AK::AudioScheduler" thread (FUN_142ba6920) waits for the audio
 * device and calls the callback in AkPlatformInitSettings +0x58
 * (FUN_140dd9b30), which schedules the game job "SoundWwiseUpdateTask"
 * (SoundWwiseManager DAT_144632950: +0x22E8 task, +0x22A0 busy flag). The
 * job's work, FUN_140dd9bc4 ("SoundWwiseUpdateTask_Launch", FUN_140b64338),
 * calls Wwise's render FUN_1420a9e80, which fills every free device buffer;
 * the completion FUN_140dd9bf8 clears the flag. A request while the job is
 * busy is skipped, which is harmless: the running job renders all buffers
 * that are free, and 4 refill buffers of 1024 samples (about 85 ms) cover
 * the measured job delays (avg ~1 ms, max 10 ms, once 60 ms in 24v24).
 * hook_AudioReq / hook_AudioDone only measure this. Wwise's own thread mode
 * (+0x45 = 1, thread FUN_1426815d0) runs the same render function; builds
 * 6-17 offered it as offline.ini [sound] audio_thread=1, removed: no benefit,
 * and not the path the game ships with. */
static int g_sound_bigmatch;     /* offline.ini [sound] bigmatch_audio=1 (default 0 = nothing of the game's sound is touched): more sound memory, and voices, copy limits and ducking for matches with more than 8 fighters */
static int g_sound_vanilla = 1; /* = !g_sound_bigmatch: the game's own audio, no memory change, no hooks */
static int g_sound_pools = 1;   /* [sound] pools=0: keep the game's 20/8 MB sound memory */
static int g_sound_hooks = 1;   /* [sound] hooks=0: none of the sound hooks / limits / ducking / sound logs */
static char g_snd_early[400];   /* start-up results, logged by audio_tick once fh_console.log is open */
static LARGE_INTEGER g_qpf;
static volatile LONG64 g_aud_sched;
static volatile LONG g_aud_req, g_aud_skip, g_aud_done, g_aud_late21, g_aud_late42;
static volatile LONG64 g_aud_lat_sum, g_aud_lat_max;   /* microseconds */

static void sound_settings_load(void) {
    char path[MAX_PATH], line[256];
    mod_file(path, "offline.ini");
    FILE *f = fopen(path, "r");
    if (!f) return;
    int insec = 0;
    while (fgets(line, sizeof(line), f)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '[') { insec = !_strnicmp(p, "[sound]", 7); continue; }
        if (!insec) continue;
        int *dst = NULL;
        size_t kl = 0;
        if (!_strnicmp(p, "bigmatch_audio", 14)) { dst = &g_sound_bigmatch; kl = 14; }
        else if (!_strnicmp(p, "pools", 5)) { dst = &g_sound_pools; kl = 5; }
        else if (!_strnicmp(p, "hooks", 5)) { dst = &g_sound_hooks; kl = 5; }
        if (!dst) continue;
        char *q = p + kl;
        while (*q == ' ' || *q == '\t') q++;
        if (*q++ != '=') continue;
        while (*q == ' ' || *q == '\t') q++;
        *dst = (*q == '1' || !_strnicmp(q, "on", 2) || !_strnicmp(q, "true", 4));
    }
    fclose(f);
    g_sound_vanilla = !g_sound_bigmatch;
}

typedef int (*pfn_AkInit)(uint8_t *init, uint8_t *platform);
static pfn_AkInit orig_AkInit;
static int hook_AkInit(uint8_t *init, uint8_t *platform) {   /* only logs what the engine started with */
    int r = orig_AkInit(init, platform);
    size_t k = strlen(g_snd_early);
    snprintf(g_snd_early + k, sizeof(g_snd_early) - k,
             "; sound engine started (result %d): default pool %u MB, lower engine pool %u MB, refills %u, %s",
             r, *(uint32_t *)(init + 0x0C) >> 20, *(uint32_t *)(platform + 0x38) >> 20, *(uint16_t *)(platform + 0x40),
             init[0x45] ? "Wwise's own audio thread" : "audio rendered by the game's job (the game's way)");
    return r;
}

typedef void (*pfn_AudioReq)(void);
static pfn_AudioReq orig_AudioReq;
static void hook_AudioReq(void) {
    uint8_t *mgr = *(uint8_t **)(g_game_base + 0x04632950);
    InterlockedIncrement(&g_aud_req);
    if (mgr && *(volatile int *)(mgr + 0x22A0)) InterlockedIncrement(&g_aud_skip);
    else { LARGE_INTEGER t; QueryPerformanceCounter(&t); g_aud_sched = t.QuadPart; }
    orig_AudioReq();
}

typedef void (*pfn_AudioDone)(void *mgr);
static pfn_AudioDone orig_AudioDone;
static void hook_AudioDone(void *mgr) {
    LONG64 s0 = g_aud_sched;
    if (s0 && g_qpf.QuadPart) {
        LARGE_INTEGER t;
        QueryPerformanceCounter(&t);
        LONG64 us = (t.QuadPart - s0) * 1000000 / g_qpf.QuadPart;
        InterlockedIncrement(&g_aud_done);
        InterlockedAdd64(&g_aud_lat_sum, us);
        if (us > g_aud_lat_max) g_aud_lat_max = us;
        if (us > 21000) InterlockedIncrement(&g_aud_late21);
        if (us > 42000) InterlockedIncrement(&g_aud_late42);
    }
    orig_AudioDone(mgr);
}

/* THE cause of silent fighters in big matches (found 2026-12-16, research/findings/big_lobby_audio.md): the game gives its whole
 * sound engine one memory budget of 300 MB, set at the start by FUN_140dd85f8 (0x140DD8609: mov qword [rcx+0x2320],
 * 0x12C00000) and enforced in the sound engine's allocation hook (FUN_140eeba10 -> FUN_140eeb898; the budget object is
 * *DAT_14463b830: +0 used, +8 limit, +0x18 enforced). Every hero brings its own sound banks: in a 32v32 bot match 233 of
 * 580 bank loads were refused with AK_InsufficientMemory (52), so those heroes' sounds were missing for the whole match.
 * The limit is only a ceiling (the memory is taken as banks load). Raised with bigmatch_audio=1. With only this raised
 * the next limit was the 20 MB default pool (below): full in a 32v32 (203 of 604 loads refused, at most 13 sounds at
 * once). With both: 0 of 494 refused, 580 MB in use, up to 269 sounds at once. */
#define SND_BUDGET_MB 1536
#define SND_RVA_BUDGET 0x0463B830
static void sound_budget_early(uint8_t *base) {
    static const uint8_t ins[] = { 0x48, 0xC7, 0x81, 0x20, 0x23, 0x00, 0x00, 0x00, 0x00, 0xC0, 0x12 };
    uint8_t *a = base + 0x00DD8609;
    uint32_t v = (uint32_t)SND_BUDGET_MB << 20;
    DWORD old;
    if (memcmp(a, ins, sizeof(ins)) || !VirtualProtect(a, sizeof(ins), PAGE_EXECUTE_READWRITE, &old)) {
        patch_log("SOUND: memory budget NOT raised (unexpected bytes)\n");
        return;
    }
    memcpy(a + 7, &v, 4);
    VirtualProtect(a, sizeof(ins), old, &old);
    FlushInstructionCache(GetCurrentProcess(), a, sizeof(ins));
    patch_log("SOUND: memory budget 300 -> %d MB\n", SND_BUDGET_MB);
}
static void sound_budget_now(double *used, double *limit) {     /* MB; 0 before the sound engine is set up */
    uint64_t *b = *(uint64_t **)(g_game_base + SND_RVA_BUDGET);
    *used = b ? b[0] / 1048576.0 : 0;
    *limit = b ? b[1] / 1048576.0 : 0;
}

/* Two games on one PC (tests/live/fhtwo.py; only with the environment variable FHU_LINK): the game looks for its own mutex and says "Game
 * already running", FUN_1403029bc. Its developers' switch for more than one is a flag that no start option of this build sets, so the check of
 * the flag counts as set: the game then takes the next free number. */
static void two_games_early(uint8_t *base) {
    char e[8];
    uint8_t *p = base + 0x00302A3D;
    DWORD old;
    if (!GetEnvironmentVariableA("FHU_LINK", e, sizeof(e)) || p[0] != 0x75 || p[1] != 0xA1) return;
    if (VirtualProtect(p, 1, PAGE_EXECUTE_READWRITE, &old)) { p[0] = 0xEB; VirtualProtect(p, 1, old, &old); }
}
static void sound_pools_early(uint8_t *base) {
    sound_settings_load();
    if (g_sound_vanilla) {
        g_game_base = base;
        snprintf(g_snd_early, sizeof(g_snd_early), "the game's own audio (offline.ini [sound] bigmatch_audio=0)");
        return;
    }
    sound_budget_early(base);
    static const uint8_t def_ins[] = { 0xC7, 0x45, 0xFC, 0x00, 0x00, 0x40, 0x01 };
    static const uint8_t le_ins[]  = { 0xC7, 0x45, 0xC8, 0x00, 0x00, 0x80, 0x00 };
    uint8_t *a = base + 0x00DD87B3, *b = base + 0x00DD8892;
    uint32_t dv = SND_POOL_DEFAULT_MB << 20, lv = SND_POOL_LENGINE_MB << 20;
    DWORD old;
    if (!g_sound_pools) {
        snprintf(g_snd_early, sizeof(g_snd_early), "sound memory left at the game's 20/8 MB (offline.ini [sound] pools=0)");
        a = b = NULL;
    }
    if (a && !memcmp(a, def_ins, 7) && VirtualProtect(a, 7, PAGE_EXECUTE_READWRITE, &old)) {
        memcpy(a + 3, &dv, 4);
        VirtualProtect(a, 7, old, &old);
        snprintf(g_snd_early, sizeof(g_snd_early), "default pool 20 -> %d MB", SND_POOL_DEFAULT_MB);
    } else if (a) snprintf(g_snd_early, sizeof(g_snd_early), "default pool NOT changed (unexpected bytes)");
    if (b && !memcmp(b, le_ins, 7) && VirtualProtect(b, 7, PAGE_EXECUTE_READWRITE, &old)) {
        memcpy(b + 3, &lv, 4);
        VirtualProtect(b, 7, old, &old);
        snprintf(g_snd_early + strlen(g_snd_early), sizeof(g_snd_early) - strlen(g_snd_early), ", lower engine pool 8 -> %d MB", SND_POOL_LENGINE_MB);
    } else if (b) snprintf(g_snd_early + strlen(g_snd_early), sizeof(g_snd_early) - strlen(g_snd_early), ", lower engine pool NOT changed (unexpected bytes)");
    FlushInstructionCache(GetCurrentProcess(), base + 0x00DD8700, 0x200);
    QueryPerformanceFrequency(&g_qpf);
    g_game_base = base;
    /* SoundEngine::Init FUN_14209f7f0: mov [rsp+0x10],rbx / mov [rsp+0x18],rsi */
    static const uint8_t init_expect[] = { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18 };
    orig_AkInit = (pfn_AkInit)install_detour_to((void **)&orig_AkInit, base + 0x0209F7F0, init_expect, sizeof(init_expect), (void *)hook_AkInit, "SoundEngineInit");
    if (!orig_AkInit) {
        size_t k = strlen(g_snd_early);
        snprintf(g_snd_early + k, sizeof(g_snd_early) - k, "; sound engine init hook NOT installed");
    }
}

/* Bus ducking (found 2026-12-06 from the sound banks, scratchpad hirc_dump):
 * the narrator / announcer branch (bus 0xE50ABBC5 and its children) ducks the
 * rest of the mix while it plays, e.g. bus 0x5537870A mutes the whole hero
 * voice branch 0xA572D8D1 (-96 dB, 1 s fade out), 0x57CD7BA4 lowers the
 * sound effects branch 0x1EF93DAB by 4 dB and mutes voice group 0x91CFEAE6.
 * Announcer lines come from kills, zones, revenge...: with 48 fighters they
 * play almost all the time, so voices are muted and effects lowered much of
 * the match. The duck list of each bus (Wwise AkDuckInfo: target bus id,
 * float volume dB, fade out ms, fade in ms, curve, prop) has the same layout
 * in memory as in the bank, so the 16-byte {target, volume, fade out, fade
 * in} of each rule is found by a memory scan (background thread) and its
 * volume set: fh_soundducking off = no ducking, on = the game's values. */
static const struct { uint32_t target; float vol; int32_t fo, fi; } g_duck_rules[] = {
    { 0x8DED3E75, -96.0f, 100, 100 },  { 0xA572D8D1, -96.0f, 1000, 200 }, { 0x91CFEAE6, -96.0f, 200, 200 },
    { 0x1EF93DAB, -4.0f, 500, 800 },   { 0x0049A867, -2.0f, 500, 800 },   { 0xA572D8D1, -2.0f, 200, 500 },
    { 0x91CFEAE6, -96.0f, 200, 500 },  { 0xA572D8D1, -2.0f, 500, 800 },   { 0xA12DFD4E, -6.0f, 1000, 1000 },
    { 0xA12DFD4E, -14.0f, 1000, 1000 }, { 0x6939583F, -96.0f, 1000, 500 }, { 0x667E8D07, -6.0f, 1000, 500 },
    { 0xDE3003FA, -108.0f, 0, 0 },     { 0x88C66F37, -96.0f, 1000, 1000 },
};
#define DUCK_N (int)(sizeof(g_duck_rules) / sizeof(g_duck_rules[0]))
#define DUCK_HITS 64
static float *g_duck_at[DUCK_N][DUCK_HITS];
static int g_duck_found[DUCK_N];
static volatile LONG g_duck_scanning;
static int g_set_ducking_user = -1;     /* fh_soundducking: -1 auto (off in big matches), 1 on, 0 off */
static int g_set_ducking = 1;           /* in effect: 1 = the game's ducking, 0 = off */
static int g_duck_scanned;

static void duck_apply(void) {
    for (int r = 0; r < DUCK_N; r++)
        for (int k = 0; k < g_duck_found[r]; k++) {
            float *v = g_duck_at[r][k];
            uint32_t *tg = (uint32_t *)v - 1;
            if (!rd_ok(tg, 16) || *tg != g_duck_rules[r].target) continue;   /* gone or reused */
            float want = g_set_ducking ? g_duck_rules[r].vol : 0.0f;
            DWORD old;
            if (*v != want && VirtualProtect(v, 4, PAGE_READWRITE, &old)) { *v = want; VirtualProtect(v, 4, old, &old); }
        }
}

static DWORD WINAPI DuckScanThread(LPVOID p) {
    (void)p;
    ULONGLONG t0 = GetTickCount64();
    for (int r = 0; r < DUCK_N; r++) g_duck_found[r] = 0;
    uint8_t pat[DUCK_N][16];
    for (int r = 0; r < DUCK_N; r++) {
        memcpy(pat[r], &g_duck_rules[r].target, 4); memcpy(pat[r] + 4, &g_duck_rules[r].vol, 4);
        memcpy(pat[r] + 8, &g_duck_rules[r].fo, 4); memcpy(pat[r] + 12, &g_duck_rules[r].fi, 4);
    }
    /* rules by the low byte of their target id, so most words cost one lookup */
    uint16_t bylow[256];
    memset(bylow, 0, sizeof(bylow));
    for (int r = 0; r < DUCK_N; r++) bylow[g_duck_rules[r].target & 0xFF] |= (uint16_t)(1u << r);
    /* memory is copied with ReadProcessMemory: a page the game frees during
     * the scan makes the read fail instead of crashing */
    enum { CHUNK = 1 << 20 };
    uint8_t *buf = (uint8_t *)VirtualAlloc(NULL, CHUNK + 16, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    /* Only Wwise's own memory pools (the duck lists live in the bus objects in
     * the default pool): pool table DAT_14470d538, 0x70 per pool, count
     * DAT_14470d530: +0 blocks, +4 block size, +0x10 memory, +0x28 attributes.
     * (The first version scanned all of the game's memory: 10 GB, 45 s of lag.) */
    size_t scanned = 0;
    HANDLE self = GetCurrentProcess();
    int np = *(int *)(g_game_base + 0x0470D530);
    uint8_t *tab = *(uint8_t **)(g_game_base + 0x0470D538);
    if (np > 64) np = 64;
    for (int pi = 0; buf && tab && pi < np; pi++) {
        uint8_t *e = tab + 0x70 * pi;
        if (!*(int *)e || (*(int *)(e + 0x28) & 8)) continue;          /* free, or a bank's block pool */
        uint8_t *b = *(uint8_t **)(e + 0x10);
        size_t sz = (size_t)(uint32_t)*(int *)e * (uint32_t)*(int *)(e + 4);
        if (!b || !sz || sz > ((size_t)1 << 30)) continue;
        {
            for (size_t off = 0; off < sz; off += CHUNK) {
                size_t len = sz - off < CHUNK ? sz - off : CHUNK;
                SIZE_T got = 0;
                if (!ReadProcessMemory(self, b + off, buf, len, &got) || got < 16) continue;
                scanned += got;
                for (size_t i = 0; i + 16 <= got; i += 4) {
                    uint32_t w = *(uint32_t *)(buf + i);
                    uint16_t m = bylow[w & 0xFF];
                    if (!m) continue;
                    for (int r = 0; r < DUCK_N; r++) {
                        if (!(m & (1u << r)) || w != g_duck_rules[r].target || memcmp(buf + i, pat[r], 16)) continue;
                        if (g_duck_found[r] < DUCK_HITS) g_duck_at[r][g_duck_found[r]++] = (float *)(b + off + i + 4);
                    }
                }
            }
        }
    }
    if (buf) VirtualFree(buf, 0, MEM_RELEASE);
    duck_apply();
    g_duck_scanned = 1;
    char s[400];
    int n = 0;
    for (int r = 0; r < DUCK_N && n < (int)sizeof(s) - 12; r++) n += snprintf(s + n, sizeof(s) - n, " %d", g_duck_found[r]);
    conlog("~ sound: ducking rules found in memory (per rule):%s; scanned %zu MB in %llu ms; ducking %s",
           s, scanned >> 20, (unsigned long long)(GetTickCount64() - t0), g_set_ducking ? "on (game)" : "off");
    InterlockedExchange(&g_duck_scanning, 0);
    return 0;
}

static void duck_scan_start(void) {
    if (InterlockedCompareExchange(&g_duck_scanning, 1, 0) == 0) CreateThread(NULL, 0, DuckScanThread, NULL, 0, NULL);
}

/* Sound requests: Wwise PostEvent FUN_14209f470(event id, game object,
 * flags, callback, cookie, external sources, playing id) returns the playing
 * id, or 0 when it fails (event not loaded: FUN_1420a1b30 lookup finds
 * nothing; or FUN_1426a3b20 refuses). Counts requests per sound source and
 * failed events, per match, to compare normal and big matches: do fighters
 * stop asking for sounds, or do the requests fail? */
#define PE_OBJ_N 1024
#define PE_FAIL_N 1024
static struct { uint64_t go; LONG posts, fails; } g_pe_obj[PE_OBJ_N];
static struct { uint32_t ev; LONG fails; uint64_t go; uint32_t ra[3]; ULONGLONG first, last; int loaded; } g_pe_fail[PE_FAIL_N];   /* ra: game code that posted it (rvas) */
static LONG g_pe_total, g_pe_failed, g_pe_obj_n, g_pe_lost;
static LONG g_pe_notloaded;   /* failed because the event is in no loaded bank (lookup FUN_1420a1b30 = NULL) */
static SRWLOCK g_pe_lock = SRWLOCK_INIT;

static void fxl_sound(uint32_t ev, uint64_t go, uint32_t r);     /* fxlog.c */
static volatile int g_apo_on;                                   /* apollyon.c */
static void apo_heard(uint32_t ev, uint64_t go);
typedef uint32_t (*pfn_AkPostEvent)(uint32_t ev, uint64_t go, uint32_t flags, void *cb, void *cookie, void *ext, uint32_t pid);
static pfn_AkPostEvent orig_AkPostEvent;
static uint32_t hook_AkPostEvent(uint32_t ev, uint64_t go, uint32_t flags, void *cb, void *cookie, void *ext, uint32_t pid) {
    if (g_mute_n && go > 0xFFFF && rd_ok((void *)(uintptr_t)go, 0x30) && fl_muted((uint8_t *)(uintptr_t)go)) { InterlockedIncrement(&g_mute_hits[1]); return 0; }      /* (some don't come through SoundPostEvent) */
    uint32_t r = orig_AkPostEvent(ev, go, flags, cb, cookie, ext, pid);
    fxl_sound(ev, go, r);
    if (g_apo_on && r) apo_heard(ev, go);
    int notloaded = 0;
    if (!r) {   /* the same lookup PostEvent starts with (0x14209f489..0x14209f4aa) */
        uint8_t *mgr = *(uint8_t **)(g_game_base + 0x0470D568);
        void **e = mgr ? ((void **(*)(void *, uint32_t))(g_game_base + 0x020A1B30))(mgr + 0xC0, ev) : NULL;
        if (mgr && !e) { notloaded = 1; if (g_sound_bigmatch) bankfix_missing(ev); }
        if (e) ((void (*)(void *))((void **)*e)[2])(e);   /* the lookup adds a reference: release (vtable +0x10) */
    }
    AcquireSRWLockExclusive(&g_pe_lock);
    if (notloaded) g_pe_notloaded++;
    g_pe_total++;
    int i;
    for (i = 0; i < g_pe_obj_n && g_pe_obj[i].go != go; i++) ;
    if (i == g_pe_obj_n) {
        if (g_pe_obj_n < PE_OBJ_N) { g_pe_obj[i].go = go; g_pe_obj[i].posts = 0; g_pe_obj[i].fails = 0; g_pe_obj_n++; }
        else { i = -1; g_pe_lost++; }
    }
    if (i >= 0) g_pe_obj[i].posts++;
    if (!r) {
        g_pe_failed++;
        if (i >= 0) g_pe_obj[i].fails++;
        int k, lo = 0;
        for (k = 0; k < PE_FAIL_N; k++) {
            if (g_pe_fail[k].fails && g_pe_fail[k].ev == ev) break;
            if (g_pe_fail[k].fails < g_pe_fail[lo].fails) lo = k;
        }
        if (k == PE_FAIL_N) { k = lo; g_pe_fail[k].ev = ev; g_pe_fail[k].fails = 0; }
        g_pe_fail[k].last = GetTickCount64();
        if (!g_pe_fail[k].fails) g_pe_fail[k].first = g_pe_fail[k].last;
        g_pe_fail[k].loaded = !notloaded;
        g_pe_fail[k].fails++;
        g_pe_fail[k].go = go;
        if (g_pe_fail[k].fails == 1 || notloaded) {   /* who posts it: the first 3 game frames above this hook */
            void *fr[8];
            USHORT nf = RtlCaptureStackBackTrace(1, 8, fr, NULL);
            int m = 0;
            for (USHORT q = 0; q < nf && m < 3; q++) {
                uintptr_t a = (uintptr_t)fr[q];
                if (a >= (uintptr_t)g_game_base && a < (uintptr_t)g_game_base + 0x08000000) g_pe_fail[k].ra[m++] = (uint32_t)(a - (uintptr_t)g_game_base);
            }
        }
    }
    ReleaseSRWLockExclusive(&g_pe_lock);
    return r;
}

/* Bank loads (diagnostics for the big-match sound): Wwise CAkBankMgr::LoadBank, FUN_1426a8bc0(manager, queue item,
 * &slot, mode, bool, bool): item+4 = bank id (FNV-1 of the bank name), +0x28 = how (2 = from memory: +0x40 size).
 * Every load is logged with its result (1 = done) so a match's banks can be compared (4v4 against 32v32). */
typedef int (*pfn_AkLoadBank)(void *mgr, uint8_t *item, void **slot, int mode, char a, char b);
static pfn_AkLoadBank orig_AkLoadBank;
static LONG g_bank_loads, g_bank_refused;
static int hook_AkLoadBank(void *mgr, uint8_t *item, void **slot, int mode, char a, char b) {
    int r = orig_AkLoadBank(mgr, item, slot, mode, a, b);
    if (item) {
        int how = *(int *)(item + 0x28);
        double used, lim;
        sound_budget_now(&used, &lim);
        conlog("~ sound bank load #%ld: id %u how %d size %u mode %d -> %d (sound memory %.0f of %.0f MB)", (long)InterlockedIncrement(&g_bank_loads),
               *(uint32_t *)(item + 4), how, how == 2 ? *(uint32_t *)(item + 0x40) : 0, mode, r, used, lim);
        if (r == 52 && !InterlockedExchange(&g_bank_refused, 1))
            conlog("! sound: a sound bank did not fit in the sound memory (%.0f of %.0f MB): some heroes will miss sounds", used, lim);
    }
    return r;
}

static void pe_reset(void) {   /* a new match */
    AcquireSRWLockExclusive(&g_pe_lock);
    g_pe_total = g_pe_failed = g_pe_obj_n = g_pe_lost = g_pe_notloaded = 0;
    memset(g_pe_fail, 0, sizeof(g_pe_fail));
    ReleaseSRWLockExclusive(&g_pe_lock);
}

/* every failed event and every source of this match, rewritten at each summary: <game>\fh_sound_fails.txt */
static void pe_dump(void) {
    char p[MAX_PATH];
    GetModuleFileNameA(NULL, p, sizeof(p));
    char *sl = strrchr(p, '\\');
    if (!sl) return;
    strcpy(sl + 1, "fh_sound_fails.txt");
    FILE *f = fopen(p, "w");
    if (!f) return;
    ULONGLONG now = GetTickCount64();
    AcquireSRWLockShared(&g_pe_lock);
    fprintf(f, "# event times first_s_ago last_s_ago in_a_loaded_bank last_source callers\n");
    for (int k = 0; k < PE_FAIL_N; k++)
        if (g_pe_fail[k].fails)
            fprintf(f, "E %u %ld %.1f %.1f %d %llx %x/%x/%x\n", g_pe_fail[k].ev, (long)g_pe_fail[k].fails, (now - g_pe_fail[k].first) / 1000.0,
                    (now - g_pe_fail[k].last) / 1000.0, g_pe_fail[k].loaded, (unsigned long long)g_pe_fail[k].go,
                    g_pe_fail[k].ra[0], g_pe_fail[k].ra[1], g_pe_fail[k].ra[2]);
    fprintf(f, "# source requests failed\n");
    for (int i = 0; i < g_pe_obj_n; i++) fprintf(f, "S %llx %ld %ld\n", (unsigned long long)g_pe_obj[i].go, (long)g_pe_obj[i].posts, (long)g_pe_obj[i].fails);
    ReleaseSRWLockShared(&g_pe_lock);
    fclose(f);
}

static void pe_log(void) {
    pe_dump();
    char b[1500];
    int n = 0;
    AcquireSRWLockShared(&g_pe_lock);
    LONG tot = g_pe_total, fl = g_pe_failed, no = g_pe_obj_n;
    int idx[PE_OBJ_N];
    for (int i = 0; i < no; i++) idx[i] = i;
    for (int i = 0; i < no; i++)                 /* sort by posts */
        for (int j = i + 1; j < no; j++)
            if (g_pe_obj[idx[j]].posts > g_pe_obj[idx[i]].posts) { int t = idx[i]; idx[i] = idx[j]; idx[j] = t; }
    int active = 0;
    for (int i = 0; i < no; i++) if (g_pe_obj[idx[i]].posts >= 20) active++;
    for (int i = 0; i < no && i < 12 && n < (int)sizeof(b) - 60; i++)
        n += snprintf(b + n, sizeof(b) - n, " %llx:%ld/%ld", (unsigned long long)g_pe_obj[idx[i]].go,
                      (long)g_pe_obj[idx[i]].posts, (long)g_pe_obj[idx[i]].fails);
    char f[1500];
    int m = 0;
    char done[PE_FAIL_N] = { 0 };
    for (int j = 0; j < 20 && m < (int)sizeof(f) - 80; j++) {   /* top 20 failed events, with the code posting them */
        int best = -1;
        for (int k = 0; k < PE_FAIL_N; k++)
            if (g_pe_fail[k].fails > 0 && !done[k] && (best < 0 || g_pe_fail[k].fails > g_pe_fail[best].fails)) best = k;
        if (best < 0) break;
        done[best] = 1;
        m += snprintf(f + m, sizeof(f) - m, " %u:%ld@%x/%x/%x", g_pe_fail[best].ev, (long)g_pe_fail[best].fails,
                      g_pe_fail[best].ra[0], g_pe_fail[best].ra[1], g_pe_fail[best].ra[2]);
    }
    ReleaseSRWLockShared(&g_pe_lock);
    b[n] = 0; f[m] = 0;
    conlog("~ sound requests this match: %ld, failed %ld; %ld sources (%d with 20+ requests); busiest (source:requests/failed):%s",
           (long)tot, (long)fl, (long)no, active, b);
    if (fl) conlog("~ sound requests that failed (event id:times; %ld of all failures = event in no loaded sound bank):%s", (long)g_pe_notloaded, f);
}

static int g_set_voices = -1;      /* -1 auto, 0 game default, else fixed */
static int g_voices_game;          /* the bank's value, seen before our change */
static int g_voices_applied;       /* the value we set (0 = none) */
static unsigned g_voices_peak, g_voices_peak_logged;
static ULONGLONG g_voices_peak_at;

/* The big-match sound (voices, copy limits, ducking) is for the match only, not for the menus (2026-12-16: more
 * menu sounds at once after setting 32 players): from the moment the match loads (its intro already needs it) until 5 s
 * after the match stopped running, or at once when the session is left. */
static int snd_in_match(void) {
    static ULONGLONG ran;                                      /* last time the match was running */
    ULONGLONG now = GetTickCount64(), at = g_snd_match_at;
    if (!at) return 0;
    if (mods_in_match()) ran = now;
    return ran >= at ? now - ran < 5000 : now - at < 300000;
}
static int snd_big_match(void) { return snd_in_match() && team_size_planned(1) + team_size_planned(2) > 8; }

static int voices_wanted(void) {
    if (g_set_voices > 0) return g_set_voices;
    if (g_set_voices == 0 || !snd_big_match()) return 0;
    int fighters = team_size_planned(1) + team_size_planned(2);
    if (fighters > 8) { int v = fighters * 16; return v > 1024 ? 1024 : v; }
    return 0;
}

static void audio_tick(void) {
    if (g_sound_vanilla || !g_sound_hooks) {                   /* the game's own audio: touch nothing */
        if (g_snd_early[0] && g_conlog) { conlog("~ sound: %s", g_snd_early); g_snd_early[0] = 0; }
        return;
    }
    uint16_t *lim = (uint16_t *)(g_game_base + 0x0474B3A8);
    int *src = (int *)(g_game_base + 0x041E27D4);
    uint32_t *cnt = (uint32_t *)(g_game_base + 0x0474B3A0);
    if (!*lim) return;                                         /* sound engine not set up yet */
    if (*src != 0) { g_voices_game = *lim; g_voices_applied = 0; }   /* the bank's (or the engine's) own value */
    bankfix_tick();
    int want = voices_wanted();
    if (!want && g_voices_applied && g_voices_game) want = g_voices_game;   /* back to the game's value */
    if (want && *lim != (uint16_t)want) {
        ((uint32_t (*)(int16_t, int))(g_game_base + 0x0209F730))((int16_t)want, 0);
        conlog("~ sound: max voices %d -> %d%s", g_voices_applied ? g_voices_applied : g_voices_game, want,
               want == g_voices_game ? " (game default)" : "");
        g_voices_applied = want;
    }
    /* big match sound profile: with bigger teams than 4v4 the limits and the
     * ducking switch to their big-match values unless set by hand */
    {
        int big = snd_big_match();
        int lim = g_set_limits_user >= 0 ? g_set_limits_user : (snd_in_match() ? 2 : 0);   /* auto: raised in every match (a Warden's armour: 213 of 379 not heard in a match of 5) */
        if (lim != g_set_limits) {
            g_set_limits = lim;
            conlog("~ sound: copy limits mode %d (%s)", lim, g_set_limits_user >= 0 ? "set by hand" : lim ? "auto, in a match" : "auto: the game's own");
        }
        int dk = g_set_ducking_user >= 0 ? g_set_ducking_user : !big;
        if (dk != g_set_ducking) {
            g_set_ducking = dk;
            conlog("~ sound: ducking %s (%s)", dk ? "on" : "off", g_set_ducking_user >= 0 ? "set by hand" : big ? "big match" : "normal match");
            if (!g_duck_scanned) duck_scan_start(); else duck_apply();
        }
    }
    /* instance limits scale (see hook_LimitMax) */
    float k = 1.0f;
    if (g_set_voices > 0) k = g_set_voices / 64.0f;
    else if (g_set_voices < 0 && snd_big_match()) k = (team_size_planned(1) + team_size_planned(2)) / 8.0f;
    if (k < 1.0f) k = 1.0f;
    if (k != g_limit_scale) { g_limit_scale = k; conlog("~ sound: instance limits x%.2f", k); }
    /* voices: all (DAT_14474b330, +1 per started voice) and real ones (minus
     * DAT_14474b324, as the max voices check counts them); peak for the log */
    (void)cnt;
    int all = *(int *)(g_game_base + 0x0474B330), real = all - *(int *)(g_game_base + 0x0474B324);
    unsigned c = real > 0 ? (unsigned)real : 0;
    ULONGLONG now = GetTickCount64();
    if (c > g_voices_peak) { g_voices_peak = c; g_voices_peak_at = now; }
    if (g_voices_peak > g_voices_peak_logged && now - g_voices_peak_at > 3000) {
        g_voices_peak_logged = g_voices_peak;
        conlog("~ sound: voices peak %u real (%d in all, limit %u)", g_voices_peak, all, *lim);
    }
    if (g_snd_early[0] && g_conlog) { conlog("~ sound: %s", g_snd_early); g_snd_early[0] = 0; }
    /* The game's own "ActorCustomizer" log category (struct at 0x143E854E0:
     * +0x18 enabled, +0x24 lowest level logged; FUN_140650e0c). At level 3 it
     * logs "FeedbackTiming %d (%s) was skipped" (FUN_1417963dc: a timed
     * feedback range whose start and end both fall between two frames is
     * skipped) into game_internal.log, with the feedback's name. */
    {
        uint8_t *cat = g_game_base + 0x03E854E0;
        if (g_set_diag && (*(uint8_t *)(cat + 0x18) != 1 || *(int *)(cat + 0x24) > 3)) {
            *(uint8_t *)(cat + 0x18) = 1;
            *(int *)(cat + 0x24) = 3;
            conlog("~ sound: game log category ActorCustomizer on (skipped feedback timings go to game_internal.log)");
        }
    }
    /* frame times during a match: timed sounds/effects depend on them */
    {
        static LARGE_INTEGER last;
        static double sum_ms, max_ms;
        static long frames, over33, over50;
        static ULONGLONG flog;
        LARGE_INTEGER t;
        QueryPerformanceCounter(&t);
        if (last.QuadPart && g_qpf.QuadPart && mods_in_match()) {
            double ms = (double)(t.QuadPart - last.QuadPart) * 1000.0 / (double)g_qpf.QuadPart;
            g_frame_ms = (LONG)ms; InterlockedIncrement(&g_frame_no);      /* profile.c */
            if (ms < 2000.0) {
                sum_ms += ms; frames++;
                if (ms > max_ms) max_ms = ms;
                if (ms > 33.4) over33++;
                if (ms > 50.0) over50++;
                static int slow; if (ms > 80.0 && slow < 300) { slow++; conlog("~ frames: one took %.0f ms", ms); }
            }
        }
        last = t;
        if (frames && now - flog > 10000) {
            flog = now;
            conlog("~ frames: %ld in 10 s, avg %.1f ms (%.0f fps), worst %.1f ms, over 33 ms %ld, over 50 ms %ld",
                   frames, sum_ms / frames, 1000.0 / (sum_ms / frames), max_ms, over33, over50);
            sum_ms = max_ms = 0; frames = over33 = over50 = 0;
        }
    }
    /* audio rendering: requests skipped while the game's job was busy, job delay */
    static ULONGLONG aud_log;
    static LONG aud_last_req;
    if (now - aud_log > 10000 && g_aud_req != aud_last_req) {
        LONG req = g_aud_req, done = g_aud_done;
        aud_log = now;
        aud_last_req = req;
        conlog("~ sound: audio asked %ld times, %ld skipped (game job still busy); job delay avg %.1f ms, max %.1f ms, over 21 ms %ld, over 42 ms %ld",
               (long)req, (long)g_aud_skip, done ? (double)g_aud_lat_sum / done / 1000.0 : 0.0,
               (double)g_aud_lat_max / 1000.0, (long)g_aud_late21, (long)g_aud_late42);
        g_aud_lat_max = 0;   /* max per 10 s */
    }
    {   /* sound requests during a match */
        static ULONGLONG pe_at;
        static LONG pe_last;
        if (now - pe_at > 20000 && g_pe_total != pe_last && mods_in_match()) {
            pe_at = now;
            pe_last = g_pe_total;
            pe_log();
        }
    }
    /* memory pools: use, peak, failed allocations */
    static ULONGLONG pool_log;
    static uint32_t pool_peak[64];
    static int peak_changed;
    {
        int np = *(int *)(g_game_base + 0x0470D530);
        uint8_t *tab = *(uint8_t **)(g_game_base + 0x0470D538);
        if (np > 64) np = 64;
        for (int i = 0; tab && i < np; i++) {
            uint8_t *e = tab + 0x70 * i;
            if (!*(int *)e || (*(int *)(e + 0x28) & 8)) continue;
            uint32_t used = *(uint32_t *)(e + 0x64);
            if (used > pool_peak[i] + (1u << 18)) { pool_peak[i] = used; peak_changed = 1; }
        }
        if (now - pool_log > 10000 && peak_changed) {
            char b[700];
            int n = 0;
            pool_log = now;
            peak_changed = 0;
            for (int i = 0; tab && i < np && n < (int)sizeof(b) - 90; i++) {
                uint8_t *e = tab + 0x70 * i;
                if (!*(int *)e || (*(int *)(e + 0x28) & 8)) continue;
                n += snprintf(b + n, sizeof(b) - n, " [%d%s] %.1f/%.1f MB peak %.1f",
                              i, i == *(int *)(g_game_base + 0x041E27DC) ? " default" : "",
                              *(uint32_t *)(e + 0x64) / 1048576.0, *(uint32_t *)(e + 0x68) / 1048576.0,
                              pool_peak[i] / 1048576.0);
            }
            double bu, bl;
            sound_budget_now(&bu, &bl);
            conlog("~ sound: memory pools (used/size, peak):%s; sound memory in all %.0f of %.0f MB",
                   b, bu, bl);
        }
    }
    static ULONGLONG lim_log;
    static LONG lim_last;
    if (now - lim_log > 10000 && g_lim_hits != lim_last) {
        lim_log = now;
        lim_last = g_lim_hits;
        conlog("~ sound: instance limits reached %ld times so far, %ld sounds refused or made silent "
               "(per-fighter limits: %ld reached, %ld refused); others were made room for by cutting a quieter one",
               (long)g_lim_hits, (long)g_lim_refused, (long)g_lim_hits_obj, (long)g_lim_ref_obj);
        struct limstat t[LIMSTAT_N];
        AcquireSRWLockShared(&g_limstat_lock);
        memcpy(t, g_limstat, sizeof(t));
        ReleaseSRWLockShared(&g_limstat_lock);
        char b[1400];
        int n = 0;
        int objs[LIMSTAT_N];                     /* how many sound sources hit the same sound */
        for (int i = 0; i < LIMSTAT_N; i++) {
            objs[i] = 0;
            for (int j = 0; j < LIMSTAT_N; j++) if (t[j].hits && t[j].id == t[i].id && t[j].perobj) objs[i]++;
        }
        for (int j = 0; j < 12; j++) {           /* top 12 (sound, source) pairs by hits */
            int best = -1;
            for (int i = 0; i < LIMSTAT_N; i++) if (t[i].hits && (best < 0 || t[i].hits > t[best].hits)) best = i;
            if (best < 0) break;
            if (t[best].perobj)
                n += snprintf(b + n, sizeof(b) - n, "%s%u on source %llx (1 of %d sources) max %u: %ld/%ld", j ? ", " : "",
                              t[best].id, (unsigned long long)t[best].go, objs[best], t[best].max, (long)t[best].hits, (long)t[best].refused);
            else
                n += snprintf(b + n, sizeof(b) - n, "%s%u (all sources) max %u: %ld/%ld", j ? ", " : "",
                              t[best].id, t[best].max, (long)t[best].hits, (long)t[best].refused);
            t[best].hits = 0;
            if (n > (int)sizeof(b) - 120) break;
        }
        if (n) conlog("~ sound: most limited (sound, where, max, reached/refused; limits mode %d): %s", g_set_limits, b);
    }
}

static void reacq_tick(void);
static void guard_tick(void);
static void *g_console_obj;
/* the console is open: console +0x30 (set by FUN_1406d1b7c, cleared by FUN_1406d1be4) */
int fhx_console_open(void) { uint8_t *c = (uint8_t *)g_console_obj; return c && c[0x30]; }
static void fh_register_commands(void *console);
static void fh_command(void *console, const char *line);
static void hook_ConsoleUpdate(void *console) {
    orig_ConsoleUpdate(console);
    static int ov_was;                     /* a page opened from the console (fh_mapedit, fh_overlay): it has the keys now, so the console goes */
    int ov = overlay_mode() != 0;
    if (ov && !ov_was && rd_ok(console, 0x38) && ((uint8_t *)console)[0x30]) {
        ((void (*)(void *))(g_game_base + 0x006D1BE4))(console);
        conlog("~ console: closed, a page is open");
    }
    ov_was = ov;
    /* (Re)register every ~5 s in case the console rebuilds its list. */
    static unsigned reg_ticks;
    if (console && (reg_ticks++ % 300) == 0) {
        g_console_obj = console;
        fh_register_commands(console);
    }
    cache_check("the game's frame");         /* fh_lan report 1 (developer) */
    reacq_tick();
    cheats_tick();
    inventory_step();
    static int ov_installed;
    if (!ov_installed) { ov_installed = 1; overlay_install(); }
    ui_sound_tick();                       /* overlay hover / click sounds (main thread) */
    menu_gap_tick();                       /* empty map after backing out of a mode: every frame */
    fhu_tick();                            /* mods: load, events, frame */
    cache_check("fhu_tick");
    round_event_tick();                    /* hands a held round end back to the game */
    audio_tick();                          /* sound voice limit (fh_maxvoices) */
    moves_tick();                          /* move editor: applies movesets edits */
    cache_check("moves_tick");
    guard_tick();                          /* crash guard reports */
    phase_tick();                          /* round phase diagnostic */
    lan_join_tick();                       /* fh_lan join (developer) */
    matchwatch_tick();                     /* fh_matchwatch (developer) */
    if (g_charsel_deadline && GetTickCount64() >= g_charsel_deadline) {
        g_charsel_deadline = 0;
        charsel_set_skip(1);
    }
    if (g_prologue_fix_stage && InterlockedDecrement(&g_prologue_fix_frames) == 0) {
        /* TrialComplete (0x1446C9430), then QuitToMainMenu (0x1446C9A40) */
        uint8_t *m = g_game_base + (g_prologue_fix_stage == 1 ? 0x046C9430 : 0x046C9A40);
        char taken = orig_FlowPost(m, NULL);
        conlog("! prologue fix stage %d: %s taken=%d", g_prologue_fix_stage, flow_name(m, 8), taken);
        if (g_prologue_fix_stage == 1 && taken) {
            g_prologue_fix_stage = 2;
            InterlockedExchange(&g_prologue_fix_frames, 30);
        } else {
            g_prologue_fix_stage = 0;
        }
    }
    char cmd[CMD_LEN];
    int have = 0;
    EnterCriticalSection(&g_cmd_lock);
    if (g_cmd_head != g_cmd_tail) {
        memcpy(cmd, g_cmdq[g_cmd_head], CMD_LEN);
        g_cmd_head = (g_cmd_head + 1) % CMDQ_SIZE;
        have = 1;
    }
    LeaveCriticalSection(&g_cmd_lock);
    if (!have) return;

    if (cmd[0] == '!') {
        if (strcmp(cmd, "!ping") == 0) {
            conlog("! pong (console=%p)", console);
        } else if (strncmp(cmd, "!cmds", 5) == 0) {
            /* console+0x2a8: command pointer array; count = [+0x2b0] & 0x3fff;
             * each command's first field is an engine string: len at +0,
             * chars at +0xC. */
            const char *filter = cmd[5] == ' ' ? cmd + 6 : NULL;
            uint8_t *c = (uint8_t *)console;
            EnterCriticalSection((LPCRITICAL_SECTION)console);
            unsigned count = *(unsigned *)(c + 0x2b0) & 0x3fff;
            uint8_t **arr = *(uint8_t ***)(c + 0x2a8);
            unsigned shown = 0;
            for (unsigned i = 0; arr && i < count; i++) {
                uint8_t *cmdobj = arr[i];
                uint32_t *name = cmdobj ? *(uint32_t **)cmdobj : NULL;
                if (!name) continue;
                const char *s = (const char *)name + 0xC;
                if (filter && !strstr(s, filter)) continue;
                conlog("! cmd %s", s);
                shown++;
            }
            LeaveCriticalSection((LPCRITICAL_SECTION)console);
            conlog("! %u of %u commands", shown, count);
        } else if (strncmp(cmd, "!msg ", 5) == 0) {
            /* FUN_140d11d84(const MessageId *) posts a flow-FSM message,
             * e.g. the landing page's PlayMenuSingleplayer. */
            static const struct { const char *name; uint32_t rva; } msgs[] = {
                { "singleplayer", 0x046C9790 }, { "multiplayer", 0x046CBA10 },
                { "leaderboard", 0x046C99C0 }, { "loading", 0x046C93F0 },
                { "landing9", 0x046D0A40 },
            };
            const char *arg = cmd + 5;
            uint8_t *msg = NULL;
            for (size_t i = 0; i < sizeof(msgs) / sizeof(msgs[0]); i++)
                if (strcmp(arg, msgs[i].name) == 0) msg = g_game_base + msgs[i].rva;
            if (!msg) msg = g_game_base + strtoull(arg, NULL, 16);
            /* FUN_140d11c30(msg, 0) returns 1 if an active state took it. */
            typedef char (*pfn_PostFlowMsg)(void *msg, void *arg);
            char taken = ((pfn_PostFlowMsg)(g_game_base + 0x00D11C30))(msg, NULL);
            conlog("! posted flow message %s (%p) taken=%d", arg, msg, taken);
        } else if (strncmp(cmd, "!call ", 6) == 0) {
            /* !call <rva> [arg...]: '@rva' = game address, else integer. */
            uint64_t a[4] = { 0, 0, 0, 0 };
            char buf[CMD_LEN];
            strncpy(buf, cmd + 6, sizeof(buf) - 1);
            buf[sizeof(buf) - 1] = 0;
            char *tok = strtok(buf, " ");
            uint64_t fn = tok ? strtoull(tok, NULL, 16) : 0;
            int n = 0;
            while ((tok = strtok(NULL, " ")) && n < 4)
                a[n++] = tok[0] == '@' ? (uint64_t)(g_game_base + strtoull(tok + 1, NULL, 16))
                                       : strtoull(tok, NULL, 0);
            typedef uint64_t (*pfn4)(uint64_t, uint64_t, uint64_t, uint64_t);
            uint64_t r = ((pfn4)(g_game_base + fn))(a[0], a[1], a[2], a[3]);
            conlog("! call 0x%llX -> 0x%llX", (unsigned long long)fn + 0x140000000ULL, (unsigned long long)r);
        } else if (strncmp(cmd, "!patch ", 7) == 0) {
            /* !patch <rva> <hex bytes...>: live code/data patch; logs old bytes. */
            char buf[CMD_LEN];
            strncpy(buf, cmd + 7, sizeof(buf) - 1);
            buf[sizeof(buf) - 1] = 0;
            char *tok = strtok(buf, " ");
            uint8_t *addr = tok ? g_game_base + strtoull(tok, NULL, 16) : NULL;
            uint8_t bytes[64];
            size_t n = 0;
            while ((tok = strtok(NULL, " ")) && n < sizeof(bytes))
                bytes[n++] = (uint8_t)strtoul(tok, NULL, 16);
            if (!addr || !n) {
                conlog("! usage: !patch <rva> <hex bytes>");
            } else {
                char old[200] = "";
                for (size_t i = 0; i < n && i < 32; i++)
                    snprintf(old + strlen(old), sizeof(old) - strlen(old), "%02X ", addr[i]);
                int ok = n <= 8 ? mem_patch_atomic(addr, bytes, n) : mem_patch(addr, bytes, n);
                conlog("! patch 0x%llX (%zu bytes) ok=%d, old: %s",
                       (unsigned long long)(addr - g_game_base) + 0x140000000ULL, n, ok, old);
            }
        } else if (strcmp(cmd, "!flow") == 0) {
            /* Flow-FSM manager (FUN_14047f44c): +0xC8 FSM array (0x70 each),
             * count [+0xD0]&0x3fff. FSM +0x48 active-state stack, count [+0x50].
             * State +0x30 transition entries, count [+0x38]; entry[0] = transition
             * (its [2] -> message id), entry[8] = action. */
            typedef uint8_t *(*pfn_GetFlowMgr)(void);
            uint8_t *mgr = ((pfn_GetFlowMgr)(g_game_base + 0x0047F44C))();
            char n1[160], n2[160];
            unsigned nf = rd_ok(mgr + 0xc8, 0x10) ? *(unsigned *)(mgr + 0xd0) & 0x3fff : 0;
            uint8_t *fsms = nf ? *(uint8_t **)(mgr + 0xc8) : NULL;
            conlog("! flow manager %p, %u fsms", mgr, nf);
            for (unsigned f = 0; fsms && f < nf; f++) {
                uint8_t *fsm = fsms + f * 0x70;
                if (!rd_ok(fsm, 0x70)) break;
                unsigned ns = *(unsigned *)(fsm + 0x50) & 0x3fff;
                uint8_t **st = *(uint8_t ***)(fsm + 0x48);
                conlog("! fsm[%u] %p states=%u kind=%d tag=%d", f, fsm, ns,
                       *(int *)(fsm + 0x64), *(uint8_t *)(fsm + 0x68));
                for (unsigned s = 0; s < ns && rd_ok(st + s, 8); s++) {
                    uint8_t *state = st[s];
                    conlog("!   [%u] %p %s", s, state, flow_name(state, 0x80));
                    if (!rd_ok(state + 0x30, 0x10)) continue;
                    unsigned nt = *(unsigned *)(state + 0x38) & 0x3fff;
                    uint64_t **tr = *(uint64_t ***)(state + 0x30);
                    for (unsigned t = 0; t < nt && t < 64 && rd_ok(tr + t, 8); t++) {
                        uint64_t *e = tr[t];
                        if (!rd_ok(e, 0x48)) continue;
                        uint64_t *trans = (uint64_t *)e[0];
                        uint8_t *msgp = rd_ok(trans, 0x18) ? (uint8_t *)trans[2] : NULL;
                        conlog("!       msg %s (0x%llX) %s -> %s", msgp ? flow_name(msgp, 8) : "-",
                               msgp ? (unsigned long long)(msgp - g_game_base) + 0x140000000ULL : 0ULL,
                               rtti_name(trans, n1, sizeof(n1)), rtti_name((void *)e[8], n2, sizeof(n2)));
                    }
                }
            }
        } else if (strncmp(cmd, "!menu", 5) == 0) {
            /* Requested-menu string at *(DAT_14436a488)+0x710 ("Story",
             * "SinglePlayerMenu", ...), read by flow states after a message. */
            uint8_t *g = *(uint8_t **)(g_game_base + 0x0436A488);
            if (cmd[5] == ' ' && g) {
                uint64_t tmp = 0;
                ((void (*)(void *, const char *))(g_game_base + 0x0030033C))(&tmp, cmd + 6);
                ((void (*)(void *, void *))(g_game_base + 0x0030D258))(g + 0x710, &tmp);
                if (tmp)
                    ((void (*)(void *, void *, void *, void *))(g_game_base + 0x002FF2CC))(
                        &tmp, &tmp, g_game_base + 0x042BBC76, g_game_base + 0x042BBC77);
            }
            uint8_t *s = g ? *(uint8_t **)(g + 0x710) : NULL;
            conlog("! menu = \"%s\"", rd_ok(s, 0x10) ? (const char *)s + 0xC : "");
        } else if (strcmp(cmd, "!di") == 0) {
            di_dump();
        } else if (strcmp(cmd, "!kb") == 0) {
            kb_dump();
        } else if (strcmp(cmd, "!pad") == 0) {
            pad_dump();
        } else if (strcmp(cmd, "!kq") == 0) {
            kq_dump();
        } else if (strcmp(cmd, "!src") == 0) {
            src_dump();
        } else if (strcmp(cmd, "!bz") == 0) {
            bz_dump();
        } else if (strcmp(cmd, "!inv") == 0) {
            inventory_save(1);
        } else if (strncmp(cmd, "!bzread ", 8) == 0) {
            /* Refill the cache, then try the init's reader (ReadDataFromFile,
             * FUN_1409fec2c) on a logical name. The data vector is leaked. */
            bazaar_prepare_cache();
            uint64_t *vec = ((uint64_t *(*)(const char *))(g_game_base + 0x009FEC2C))(cmd + 8);
            conlog("! bzread %s -> %p (%llu bytes)", cmd + 8, vec,
                   rd_ok(vec, 0x10) ? (unsigned long long)(vec[1] - vec[0]) : 0ULL);
        } else if (strcmp(cmd, "!charsel") == 0) {
            charsel_set_skip(1);
        } else if (strcmp(cmd, "!ilock") == 0) {
            ilock_dump();
        } else if (strncmp(cmd, "!iunlock ", 9) == 0) {
            ilock_release((uint8_t)strtoul(cmd + 9, NULL, 0));
            ilock_dump();
        } else if (strcmp(cmd, "!layers") == 0) {
            layers_dump();
        } else if (strncmp(cmd, "!layeron ", 9) == 0) {
            uint8_t *l = (uint8_t *)(uintptr_t)strtoull(cmd + 9, NULL, 16);
            if (rd_ok(l + 8, 1)) { l[8] = 1; conlog("! layer %p enabled forced to 1", l); }
            else conlog("! layer %p not readable", l);
        } else if (strncmp(cmd, "!read ", 6) == 0) {
            /* !read <rva|0xabs> <len>: hex dump, VirtualQuery-checked. */
            char *end;
            const char *p = cmd + 6;
            uint64_t v = strtoull(p, &end, 16);
            unsigned len = (unsigned)strtoul(end, NULL, 0);
            if (len == 0 || len > 1024) len = 64;
            uint8_t *addr = v >= 0x10000000000ULL || (p[0] == '0' && (p[1] | 0x20) == 'x')
                                ? (uint8_t *)v : g_game_base + v;
            MEMORY_BASIC_INFORMATION mbi;
            if (!VirtualQuery(addr, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT ||
                (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) ||
                addr + len > (uint8_t *)mbi.BaseAddress + mbi.RegionSize) {
                conlog("! read %p: not readable", addr);
            } else {
                for (unsigned off = 0; off < len; off += 16) {
                    char line[100];
                    int k = snprintf(line, sizeof(line), "%p:", addr + off);
                    for (unsigned j = off; j < off + 16 && j < len; j++)
                        k += snprintf(line + k, sizeof(line) - k, " %02X", addr[j]);
                    conlog("! %s", line);
                }
            }
        } else if (strncmp(cmd, "!q ", 3) == 0) {
            /* !q <0xabs> [count]: qwords; game-image values shown as 14xxxxxxx. */
            char *end;
            uint64_t *q = (uint64_t *)(uintptr_t)strtoull(cmd + 3, &end, 16);
            unsigned cnt = (unsigned)strtoul(end, NULL, 0);
            if (cnt == 0 || cnt > 128) cnt = 16;
            if (!rd_ok(q, cnt * 8)) {
                conlog("! q %p: not readable", (void *)q);
            } else {
                for (unsigned i = 0; i < cnt; i += 4) {
                    char line[200];
                    int k = snprintf(line, sizeof(line), "+%03X:", i * 8);
                    for (unsigned j = i; j < i + 4 && j < cnt; j++) {
                        uint64_t v = q[j];
                        if (v >= (uint64_t)(uintptr_t)g_game_base && v < (uint64_t)(uintptr_t)g_game_base + 0x5000000)
                            k += snprintf(line + k, sizeof(line) - k, " *%llX", (unsigned long long)(v - (uint64_t)(uintptr_t)g_game_base + 0x140000000ULL));
                        else
                            k += snprintf(line + k, sizeof(line) - k, " %llX", (unsigned long long)v);
                    }
                    conlog("! %p %s", (void *)(q + i), line);
                }
            }
        } else if (strncmp(cmd, "!enc ", 5) == 0) {
            /* !enc <data object id>: resolve a game data object (as the arcade
             * start does: FUN_14076b1bc(DAT_1442bb870, id)) and log it. */
            uint64_t id = strtoull(cmd + 5, NULL, 0);
            uint64_t *h = ((uint64_t *(*)(void *, uint64_t))(g_game_base + 0x0076B1BC))(
                *(void **)(g_game_base + 0x042BB870), id);
            uint64_t *data = rd_ok(h, 0x28) ? (uint64_t *)(uintptr_t)h[4] : NULL;
            uint64_t *obj = rd_ok(data, 8) ? (uint64_t *)(uintptr_t)data[0] : NULL;
            conlog("! enc %llu: handle %p data %p flags %08X obj %p vtbl %llX", (unsigned long long)id, (void *)h,
                   (void *)data, rd_ok(data, 0x10) ? ((uint32_t *)data)[3] : 0, (void *)obj,
                   rd_ok(obj, 8) ? (unsigned long long)(obj[0] - (uint64_t)(uintptr_t)g_game_base + 0x140000000ULL) : 0ULL);
        } else if (strncmp(cmd, "!scan ", 6) == 0) {
            /* !scan <rva> [max]: find heap qwords equal to game base + rva
             * (objects with that vtable). */
            char *end;
            uint64_t want = (uint64_t)(uintptr_t)g_game_base + strtoull(cmd + 6, &end, 16);
            unsigned max = (unsigned)strtoul(end, NULL, 0);
            if (max == 0 || max > 500) max = 40;
            unsigned hits = 0;
            uint8_t *p = (uint8_t *)0x10000;
            MEMORY_BASIC_INFORMATION mbi;
            while (hits < max && VirtualQuery(p, &mbi, sizeof(mbi))) {
                uint8_t *next = (uint8_t *)mbi.BaseAddress + mbi.RegionSize;
                if (mbi.State == MEM_COMMIT && mbi.Type != MEM_IMAGE &&
                    (mbi.Protect & (PAGE_READWRITE | PAGE_READONLY)) && !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS))) {
                    uint64_t *q = (uint64_t *)mbi.BaseAddress, *qe = (uint64_t *)next;
                    for (; q < qe && hits < max; q++) {
                        if (*q != want) continue;
                        /* Data objects: name string at +8, object id at +0x18. */
                        const uint8_t *nm = q + 2 <= qe ? (const uint8_t *)(uintptr_t)q[1] : NULL;
                        char name[96] = "";
                        if (rd_ok(nm, 0x10) && *(uint32_t *)nm > 0 && *(uint32_t *)nm < 90 &&
                            rd_ok(nm, 0xc + *(uint32_t *)nm))
                            snprintf(name, sizeof(name), "%.*s", (int)*(uint32_t *)nm, (const char *)nm + 0xc);
                        conlog("! scan hit %p id %llu %s", (void *)q, q + 4 <= qe ? (unsigned long long)q[3] : 0ULL, name);
                        hits++;
                    }
                }
                if (next <= p) break;
                p = next;
            }
            conlog("! scan done: %u hit(s)", hits);
        } else if (strcmp(cmd, "!encdump") == 0) {
            /* Arcade encounter structure (EncounterRecipeDescriptorData, vtable
             * 0x1433EEA20): +8 name, +0x18 id, +0x20 game mode recipe handle,
             * +0x30 m_BotRecipes (EncounterBotRecipe*: +0x10 modifier slots,
             * each a pointer to its u32 level), +0x48 m_ModifierSlots (player).
             * Written to FHUnchained\analysis\encounters.txt as
             * "id name | bot slot levels... | player slot levels". */
            uint64_t want = (uint64_t)(uintptr_t)g_game_base + 0x033EEA20;
            char path[MAX_PATH];
            inventory_save_path(path, sizeof(path), "..\\analysis\\encounters.txt");
            FILE *f = fopen(path, "w");
            unsigned n = 0;
            uint8_t *p = (uint8_t *)0x10000;
            MEMORY_BASIC_INFORMATION mbi;
            while (f && VirtualQuery(p, &mbi, sizeof(mbi))) {
                uint8_t *next = (uint8_t *)mbi.BaseAddress + mbi.RegionSize;
                if (mbi.State == MEM_COMMIT && mbi.Type != MEM_IMAGE &&
                    (mbi.Protect & (PAGE_READWRITE | PAGE_READONLY)) && !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS))) {
                    for (uint64_t *q = (uint64_t *)mbi.BaseAddress; q + 0x14 <= (uint64_t *)next; q++) {
                        if (*q != want) continue;
                        const uint8_t *nm = (const uint8_t *)(uintptr_t)q[1];
                        if (!rd_ok(nm, 0x10) || *(uint32_t *)nm == 0 || *(uint32_t *)nm > 120 ||
                            !rd_ok(nm, 0xc + *(uint32_t *)nm))
                            continue;
                        fprintf(f, "%llu %.*s |", (unsigned long long)q[3], (int)*(uint32_t *)nm, (const char *)nm + 0xc);
                        uint64_t **bots = (uint64_t **)(uintptr_t)q[6];
                        unsigned nb = (unsigned)q[7] & 0x3fff;
                        for (unsigned b = 0; b < nb && b < 8 && rd_ok(bots + b, 8); b++) {
                            uint64_t *bot = bots[b];
                            fprintf(f, " [");
                            if (rd_ok(bot, 0x20)) {
                                uint32_t **sl = (uint32_t **)(uintptr_t)bot[2];
                                unsigned ns = (unsigned)bot[3] & 0x3fff;
                                for (unsigned s = 0; s < ns && s < 8 && rd_ok(sl + s, 8); s++)
                                    fprintf(f, s ? ",%u" : "%u", rd_ok(sl[s], 4) ? *sl[s] : 0);
                            }
                            fprintf(f, "]");
                        }
                        fprintf(f, " |");
                        uint32_t **pl = (uint32_t **)(uintptr_t)q[9];
                        unsigned np = (unsigned)q[10] & 0x3fff;
                        for (unsigned s = 0; s < np && s < 8 && rd_ok(pl + s, 8); s++)
                            fprintf(f, " %u", rd_ok(pl[s], 4) ? *pl[s] : 0);
                        fprintf(f, "\n");
                        n++;
                    }
                }
                if (next <= p) break;
                p = next;
            }
            if (f) fclose(f);
            conlog("! encdump: %u encounters written", n);
        } else if (strncmp(cmd, "!loctext ", 9) == 0) {
            /* !loctext <first> <last>: every non-empty localized string with an
             * id in the range (FUN_140faceec), to analysis\loctext.txt. */
            char *end;
            uint32_t a = (uint32_t)strtoul(cmd + 9, &end, 0), b = (uint32_t)strtoul(end, NULL, 0);
            char path[MAX_PATH];
            inventory_save_path(path, sizeof(path), "..\\analysis\\loctext.txt");
            FILE *f = fopen(path, "w");
            unsigned n = 0;
            for (uint32_t id = a; f && id <= b && b - a <= 200000; id++) {
                uint8_t *s = NULL;
                ((void (*)(uint8_t **, uint32_t))(g_game_base + 0x00FACEEC))(&s, id);
                if (rd_ok(s, 0x10) && *(uint32_t *)s > 0 && *(uint32_t *)s < 4000 && rd_ok(s, 0xc + *(uint32_t *)s)) {
                    fprintf(f, "%u\t", id);
                    for (uint32_t k = 0; k < *(uint32_t *)s; k++) {
                        char c = (char)s[0xc + k];
                        fputc(c == '\n' ? ' ' : c == '\r' ? ' ' : c, f);
                    }
                    fputc('\n', f);
                    n++;
                }
                if (s) ((void (*)(uint8_t **, uint8_t **, void *, void *))(g_game_base + 0x002FF2CC))(
                    &s, &s, g_game_base + 0x042BBC76, g_game_base + 0x042BBC77);
            }
            if (f) fclose(f);
            conlog("! loctext: %u strings written", n);
        } else if (strncmp(cmd, "!chatsys ", 9) == 0) {
            chat_post_line(0, cmd + 9);
            conlog("! chatsys: posted");
        } else if (strncmp(cmd, "!chatset ", 9) == 0) {
            chatset_cmd(cmd + 9);
        } else if (strncmp(cmd, "!write ", 7) == 0) {
            /* !write <absolute hex address> <hex bytes...>: live write to any memory. */
            char buf[CMD_LEN];
            strncpy(buf, cmd + 7, sizeof(buf) - 1);
            buf[sizeof(buf) - 1] = 0;
            char *tok = strtok(buf, " ");
            uint8_t *addr = tok ? (uint8_t *)(uintptr_t)strtoull(tok, NULL, 16) : NULL;
            uint8_t bytes[64];
            size_t n = 0;
            while ((tok = strtok(NULL, " ")) && n < sizeof(bytes)) bytes[n++] = (uint8_t)strtoul(tok, NULL, 16);
            if (!addr || !n || !rd_ok(addr, n)) conlog("! usage: !write <address> <hex bytes> (address readable)");
            else {
                char old[200] = "";
                for (size_t i = 0; i < n && i < 32; i++) snprintf(old + strlen(old), sizeof(old) - strlen(old), "%02X ", addr[i]);
                int ok = mem_patch(addr, bytes, n);
                conlog("! write %p (%zu bytes) ok=%d, old: %s", (void *)addr, n, ok, old);
            }
        } else if (strncmp(cmd, "!chatwatch ", 11) == 0) {
            g_chat_watch = atoi(cmd + 11);
            conlog("! chatwatch: armed for type %ld", (long)g_chat_watch);
        } else if (strncmp(cmd, "!chattest ", 10) == 0) {
            chat_test(cmd + 10);
        } else if (strncmp(cmd, "!chatmode ", 10) == 0) {
            g_chat_mode = atoi(cmd + 10);
            conlog("! chatmode %ld", (long)g_chat_mode);
        } else if (strncmp(cmd, "!chatline ", 10) == 0) {
            g_chat_as_line = atoi(cmd + 10) != 0;
            conlog("! chatline: typed chat as system lines %d", (int)g_chat_as_line);
        } else if (strncmp(cmd, "!findobj ", 9) == 0) {
            findobj_cmd(cmd + 9);
        } else if (strncmp(cmd, "!findtext ", 10) == 0) {
            findtext_cmd(cmd + 10);
        } else if (strncmp(cmd, "!hwbp ", 6) == 0) {
            hwbp_cmd(cmd + 6);
        } else if (strncmp(cmd, "!vtrace ", 8) == 0) {
            vtrace_cmd(cmd + 8);
        } else if (strcmp(cmd, "!defaultlooks") == 0) {
            /* Every hero's gear descriptors (like Generate All Gear Locally,
             * FUN_1411360e8): armor FUN_14122ba14 + visuals FUN_14121f24c,
             * weapon parts FUN_14122bb90 + FUN_14122d818. Writes each
             * descriptor's type (+0x90; the generator skips type 1), slot
             * (FUN_141125110 of the cipher type / +0x28) and look ids to
             * analysis\default_looks.txt. */
            char path[MAX_PATH];
            inventory_save_path(path, sizeof(path), "..\\analysis\\default_looks.txt");
            FILE *f = fopen(path, "w");
            uint8_t *heroes = *(uint8_t **)(g_game_base + 0x0436A660);
            unsigned nh = heroes ? *(uint32_t *)(heroes + 0xe0) & 0x3fff : 0, lines = 0;
            for (unsigned hi = 0; f && hi < nh; hi++) {
                uint64_t *hnd = ((uint64_t **)*(uint64_t *)(heroes + 0xd8))[hi];
                uint8_t *hero = rd_ok(hnd, 0x10) ? (uint8_t *)(uintptr_t)hnd[0] : NULL;
                if (!rd_ok(hero, 0x20)) continue;
                for (int kind = 0; kind < 2; kind++) {
                    uint64_t list[4] = { 0 };
                    ((void (*)(void *, int))(g_game_base + (kind ? 0x01136E38 : 0x01136DCC)))(list, 0);
                    ((void (*)(void *, void *, int))(g_game_base + (kind ? 0x0122BB90 : 0x0122BA14)))(hero, list, 0);
                    unsigned cnt = (uint32_t)list[1] & 0x3fff;
                    uint64_t *ents = (uint64_t *)(uintptr_t)list[0];
                    for (unsigned i = 0; i < cnt && rd_ok(ents, 8 * (i + 1)); i++) {
                        uint8_t *gd = (uint8_t *)(uintptr_t)ents[i];
                        if (!rd_ok(gd, 0x98)) continue;
                        int type = *(int *)(gd + 0x90);
                        uint64_t vis[4] = { 0 };
                        ((void (*)(void *, int))(g_game_base + 0x00BFD940))(vis, 0);
                        ((void (*)(void *, void *))(g_game_base + (kind ? 0x0122D818 : 0x0121F24C)))(gd, vis);
                        unsigned vc = (uint32_t)vis[1] & 0x3fff;
                        uint64_t *vp = ((uint32_t)vis[1] >> 14 & 0x3fff) ? (uint64_t *)(uintptr_t)vis[0] : NULL;
                        for (unsigned v = 0; vp && v < vc && rd_ok(vp, 8 * (v + 1)); v++) {
                            void *c = (void *)(uintptr_t)vp[v];
                            if (!c) continue;
                            uint64_t vid = ((uint64_t (*)(void *))(g_game_base + 0x00769948))(c);
                            int ct = kind ? *(int *)(gd + 0x28) : ((int (*)(void *))(g_game_base + 0x00356390))(c);
                            int slot = ((int (*)(int))(g_game_base + 0x01125110))(ct);
                            fprintf(f, "hero %u kind %d type %d slot %d visual %llu\n", hi, kind, type, slot,
                                    (unsigned long long)vid);
                            lines++;
                        }
                    }
                }
            }
            if (f) fclose(f);
            conlog("! defaultlooks: %u lines (%u heroes)", lines, nh);
        } else if (strncmp(cmd, "!objtext ", 9) == 0) {
            /* !objtext <vtable rva>: for every heap object with that vtable,
             * write to analysis\objtext.txt its id (+0x18), each qword whose
             * low 32 bits name a localized string (FUN_140faceec(&s, id)) with
             * that text, and each pointer whose target has an id at +0x10. */
            uint64_t want = (uint64_t)(uintptr_t)g_game_base + strtoull(cmd + 9, NULL, 16);
            char path[MAX_PATH];
            inventory_save_path(path, sizeof(path), "..\\analysis\\objtext.txt");
            FILE *f = fopen(path, "w");
            unsigned n = 0;
            uint8_t *p = (uint8_t *)0x10000;
            MEMORY_BASIC_INFORMATION mbi;
            while (f && n < 400 && VirtualQuery(p, &mbi, sizeof(mbi))) {
                uint8_t *next = (uint8_t *)mbi.BaseAddress + mbi.RegionSize;
                if (mbi.State == MEM_COMMIT && mbi.Type != MEM_IMAGE &&
                    (mbi.Protect & (PAGE_READWRITE | PAGE_READONLY)) && !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS))) {
                    for (uint64_t *q = (uint64_t *)mbi.BaseAddress; q + 0x30 <= (uint64_t *)next && n < 400; q++) {
                        if (*q != want) continue;
                        fprintf(f, "object %p id %llu\n", (void *)q, (unsigned long long)q[3]);
                        for (int k = 1; k < 0x30; k++) {
                            uint64_t v = q[k];
                            uint32_t lo = (uint32_t)v;
                            if (lo >= 0x1000 && lo < 0x400000 && (v >> 32) != 0 && (v >> 32) < 0x10000) {
                                uint8_t *s = NULL;
                                ((void (*)(uint8_t **, uint32_t))(g_game_base + 0x00FACEEC))(&s, lo);
                                if (rd_ok(s, 0x10) && *(uint32_t *)s > 0 && *(uint32_t *)s < 1000 && rd_ok(s, 0xc + *(uint32_t *)s))
                                    fprintf(f, "  +%03X text %u: %.*s\n", k * 8, lo, (int)*(uint32_t *)s, (const char *)s + 0xc);
                                if (s) ((void (*)(uint8_t **, uint8_t **, void *, void *))(g_game_base + 0x002FF2CC))(
                                    &s, &s, g_game_base + 0x042BBC76, g_game_base + 0x042BBC77);
                            } else if (v > 0x10000 && rd_ok((void *)(uintptr_t)v, 0x18)) {
                                uint64_t id = ((uint64_t *)(uintptr_t)v)[2];
                                if (id > 0x10000000 && id < 0x100000000000ULL)
                                    fprintf(f, "  +%03X ref %llu\n", k * 8, (unsigned long long)id);
                            }
                        }
                        n++;
                    }
                }
                if (next <= p) break;
                p = next;
            }
            if (f) fclose(f);
            conlog("! objtext: %u objects written", n);
        } else if (strcmp(cmd, "!encmap") == 0) {
            /* Catalog encounter definitionIds (analysis\enc_ids.txt, one per
             * line) -> the EncounterRecipeDescriptorData object they resolve
             * to (as the arcade start does), written as "defid objid name"
             * to analysis\encmap.txt. */
            char in[MAX_PATH], out[MAX_PATH], line[64];
            inventory_save_path(in, sizeof(in), "..\\analysis\\enc_ids.txt");
            inventory_save_path(out, sizeof(out), "..\\analysis\\encmap.txt");
            FILE *fi = fopen(in, "r"), *fo = fopen(out, "w");
            unsigned n = 0;
            while (fi && fo && fgets(line, sizeof(line), fi)) {
                uint64_t id = strtoull(line, NULL, 10);
                if (!id) continue;
                uint64_t *h = ((uint64_t *(*)(void *, uint64_t))(g_game_base + 0x0076B1BC))(
                    *(void **)(g_game_base + 0x042BB870), id);
                uint64_t *data = rd_ok(h, 0x28) ? (uint64_t *)(uintptr_t)h[4] : NULL;
                uint64_t *obj = rd_ok(data, 8) ? (uint64_t *)(uintptr_t)data[0] : NULL;
                const uint8_t *nm = rd_ok(obj, 0x20) ? (const uint8_t *)(uintptr_t)obj[1] : NULL;
                if (!rd_ok(nm, 0x10) || *(uint32_t *)nm > 120 || !rd_ok(nm, 0xc + *(uint32_t *)nm)) nm = NULL;
                fprintf(fo, "%llu %llu %.*s\n", (unsigned long long)id, rd_ok(obj, 0x20) ? (unsigned long long)obj[3] : 0ULL,
                        nm ? (int)*(uint32_t *)nm : 1, nm ? (const char *)nm + 0xc : "-");
                n++;
            }
            if (fi) fclose(fi);
            if (fo) fclose(fo);
            conlog("! encmap: %u ids resolved", n);
        } else if (strcmp(cmd, "!divnames") == 0) {
            /* Display name of every world context table entry, as the custom
             * match menu builds it: FUN_140bd5578(entry, &wide string). */
            uint8_t *mgr = *(uint8_t **)(g_game_base + 0x0436A388);
            uint64_t **list = rd_ok(mgr, 0x100) ? *(uint64_t ***)(mgr + 0xF0) : NULL;
            unsigned cnt = list ? *(uint32_t *)(mgr + 0xF8) & 0x3fff : 0;
            char path[MAX_PATH];
            inventory_save_path(path, sizeof(path), "..\\analysis\\divnames.txt");
            FILE *f = fopen(path, "w");
            for (unsigned i = 0; f && i < cnt; i++) {
                uint64_t *e = rd_ok(list + i, 8) ? list[i] : NULL;
                if (!rd_ok(e, 0x30)) continue;
                uint8_t *ws = NULL;
                ((void (*)(void *, uint8_t **))(g_game_base + 0x00BD5578))(e, &ws);
                char name[128] = "";
                if (rd_ok(ws, 0x10)) {
                    const uint16_t *w = (const uint16_t *)(ws + 0xc);
                    size_t k = 0;
                    while (k < sizeof(name) - 1 && rd_ok(w + k, 2) && w[k]) { name[k] = w[k] < 128 ? (char)w[k] : '?'; k++; }
                    name[k] = 0;
                }
                fprintf(f, "%u %llX %llX %s\n", i, (unsigned long long)e[0], (unsigned long long)e[1], name);
            }
            if (f) fclose(f);
            conlog("! divnames: %u entries written", cnt);
        } else if (strcmp(cmd, "!divs") == 0) {
            /* World context table (custom match list source): DAT_14436a388
             * +0xF0 entry pointers, count +0xF8. Writes the first 0x60 bytes of
             * each entry to FHUnchained\analysis\divs.txt. */
            uint8_t *mgr = *(uint8_t **)(g_game_base + 0x0436A388);
            uint64_t **list = rd_ok(mgr, 0x100) ? *(uint64_t ***)(mgr + 0xF0) : NULL;
            unsigned cnt = list ? *(uint32_t *)(mgr + 0xF8) & 0x3fff : 0;
            char path[MAX_PATH];
            inventory_save_path(path, sizeof(path), "..\\analysis\\divs.txt");
            FILE *f = fopen(path, "w");
            for (unsigned i = 0; f && i < cnt; i++) {
                uint64_t *e = rd_ok(list + i, 8) ? list[i] : NULL;
                if (!rd_ok(e, 0x60)) continue;
                fprintf(f, "%u", i);
                for (int k = 0; k < 12; k++) fprintf(f, " %llX", (unsigned long long)e[k]);
                /* +0x28: pointer to a small id list, count at +0x30 & 0x3fff */
                uint64_t *sub = (uint64_t *)(uintptr_t)e[5];
                unsigned sc = (unsigned)e[6] & 0x3fff;
                fprintf(f, " |");
                for (unsigned k = 0; k < sc && k < 16 && rd_ok(sub + k, 8); k++)
                    fprintf(f, " %llu", (unsigned long long)sub[k]);
                fprintf(f, "\n");
            }
            if (f) fclose(f);
            conlog("! divs: %u entries written", cnt);
        } else if (strncmp(cmd, "!refs ", 6) == 0) {
            /* !refs <0xabs> [count]: walk {obj, flags, id} entries, logging
             * each object's vtable and the name string at obj+8 if any. */
            char *end;
            uint64_t *e = (uint64_t *)(uintptr_t)strtoull(cmd + 6, &end, 16);
            unsigned cnt = (unsigned)strtoul(end, NULL, 0);
            if (cnt == 0 || cnt > 200) cnt = 40;
            for (unsigned i = 0; i < cnt && rd_ok(e + i * 3, 0x18); i++) {
                uint64_t *o = (uint64_t *)(uintptr_t)e[i * 3];
                const uint8_t *nm = rd_ok(o, 0x10) ? (const uint8_t *)(uintptr_t)o[1] : NULL;
                char name[96] = "";
                if (rd_ok(nm, 0x10) && *(uint32_t *)nm > 0 && *(uint32_t *)nm < 90 && rd_ok(nm, 0xc + *(uint32_t *)nm))
                    snprintf(name, sizeof(name), "%.*s", (int)*(uint32_t *)nm, (const char *)nm + 0xc);
                conlog("! ref %2u id %llu (0x%llX) obj %p vtbl %llX %s", i, (unsigned long long)e[i * 3 + 2],
                       (unsigned long long)e[i * 3 + 2], (void *)o,
                       rd_ok(o, 8) ? (unsigned long long)(o[0] - (uint64_t)(uintptr_t)g_game_base + 0x140000000ULL) : 0ULL,
                       name);
            }
        } else {
            conlog("! unknown control command: %s", cmd);
        }
        return;
    }
    conlog("> %s", cmd);
    EnterCriticalSection((LPCRITICAL_SECTION)console);
    char ok;
    if (!_strnicmp(cmd, "fh_", 3)) { fh_command(console, cmd); ok = 1; }
    else ok = g_ConsoleExec(console, cmd);
    LeaveCriticalSection((LPCRITICAL_SECTION)console);
    conlog("< done (%s) ok=%d", cmd, ok);
}

/* ---- Offline settings: fh_* console commands ------------------------------
 * Typed in the tilde console (registered there, so autocomplete knows them),
 * answered in the console. Settings last until the game closes.
 *   fh_help                 list the commands and current values
 *   fh_maxplayers <n>       players per team for every match (0 = game default)
 * Team size: the gameplay session keeps a per-team capacity table at +0xF8
 * ({team, capacity, extra}, count at +0x100), filled by AddTeam
 * FUN_140b68c90(session, team, capacity, extra) when the match is set up and
 * read by FUN_140b68d08 (one team), FUN_140b68d40 (total) etc. for joining,
 * slots and bot filling. The hook sits after AddTeam's leading
 * "test edx,edx / je" (0x140B68C94), where the registers still hold the
 * arguments. */
typedef void (*pfn_AddTeam)(void *session, int team, uint32_t capacity, uint32_t extra);
static pfn_AddTeam orig_AddTeam;
static uint32_t g_team_orig_cap[16]; /* the mode's own team sizes, current match */

/* Bot loading. Empty player slots (reserved-slot type 0) only get a bot once
 * the session is in the game states (UpdateReservedSlots FUN_140b75480(h, 0)
 * from FUN_140bb9e80); before game begin the game calls it with fill=1, which
 * skips them. So every slot bot is created after the countdown has started
 * and loads during it: fine for 4v4, but with fh_maxplayers the loading
 * outlasts the countdown and bots drop in after the round started.
 *
 * Fix (host only, only when fh_maxplayers added slots): the pre-begin check
 * GameplaySessionAgentHandler "agents ready" FUN_140b74d40(h) (only caller:
 * the MatchPrepare update FUN_140bb9bec, right before RequestGameBegin) is
 * extended. Once the game's own checks pass, it requests the slot bots now
 * (the same FUN_140b75480(h, 0) call the game makes after begin; idempotent)
 * and reports "not ready" until every requested bot agent is fully in:
 * agent state 9 "Proxy Added" (UpdateSessionAgents FUN_140ba844c moves a bot
 * there once its data is loaded and, over LAN, every peer has it ready;
 * states 2-8 are the game's own "still joining"). Then the normal countdown
 * starts with every bot in. Safety: released after BOTWAIT_MAX_MS.
 *
 * Handler h = session+0x7F0: agents +0x20 (count +0x28): +0 unique id,
 * +0x18 state, +0x5C type (0 player, 1 bot). Reserved slots: teams +0x58
 * (count +0x60), team +8 entries of 0x30 (count +0x10): +0 requested bot id,
 * +0x10 player, +0x18 bot, +0x20 slot type, +0x24 team, +0x28 index,
 * +0x2C removed.
 *
 * fh_startdelay adds manual extra time to the first game begin after the
 * teams are set up (FUN_140bae7e4(session, delayMs) = now + delay, called by
 * RequestGameBegin at 0x140BAB05E). */
static int g_team_extra[16]; /* slots added per team, current match setup */
static ULONGLONG g_begin_at; /* bot wait start or first game begin (bot timing log) */
static int g_bots_added;
static int g_first_begin;
static int g_set_startdelay; /* 0 = off, else seconds */

#define BOTWAIT_MAX_MS 120000
/* g_botwait: 1 armed (extra slots this match, or a LAN match with bots), 2 waiting, 0 off */
static ULONGLONG g_botwait_t0, g_botwait_log;
static int g_botwait_last_ready = -1;
static char g_botwait_last_st[200];
static ULONGLONG g_botwait_change;

typedef char (*pfn_AgentsReady)(uint8_t *h);
static pfn_AgentsReady orig_AgentsReady;

/* The session's agent list (session = h - 0x7F0, +0x810, count +0x818): the
 * list UpdateSessionAgents FUN_140ba844c walks, so state +0x18 and type
 * +0x5C are certain there. Slot entries are only used to know how many bots
 * the slots want. (2026-12-06 first try looked bots up by the slot's request
 * id in h+0x20 and never found them.) */
static uint8_t **botwait_agents(uint8_t *h, uint32_t *n) {
    uint8_t *s = h - 0x7F0;
    *n = 0;
    if (!rd_ok(s + 0x810, 0x10)) return NULL;
    uint32_t c = *(uint32_t *)(s + 0x818) & 0x3fff;
    uint8_t **a = c ? *(uint8_t ***)(s + 0x810) : NULL;
    if (!c || !rd_ok(a, 8 * c)) return NULL;
    *n = c;
    return a;
}

/* how many bots the slots want: entries not removed, without a human, in a
 * team with players (team 9, capacity 0, is not a fighter team) */
static int botwait_need(uint8_t *h) {
    int n = 0;
    uint32_t nt = rd_ok(h + 0x58, 0x10) ? (*(uint32_t *)(h + 0x60) & 0x3fff) : 0;
    uint8_t **teams = nt ? *(uint8_t ***)(h + 0x58) : NULL;
    if (nt && !rd_ok(teams, 8 * nt)) return 0;
    for (uint32_t t = 0; t < nt; t++) {
        uint8_t *team = teams[t];
        uint32_t ne = rd_ok(team, 0x18) ? (*(uint32_t *)(team + 0x10) & 0x3fff) : 0;
        uint8_t *ent = ne ? *(uint8_t **)(team + 8) : NULL;
        if (ne && !rd_ok(ent, 0x30 * ne)) continue;
        for (uint32_t i = 0; i < ne; i++) {
            uint8_t *e = ent + 0x30 * i;
            uint32_t tid = *(uint32_t *)(e + 0x24);
            if (*(uint8_t *)(e + 0x2c) || *(uint64_t *)(e + 0x10)) continue;
            if (tid < 16 && !g_team_orig_cap[tid]) continue;
            n++;
        }
    }
    return n;
}

/* bot agents (type 1) in the session list: *total, return = fully in (state 9+);
 * states = "state:count" summary */
static int botwait_count(uint8_t *h, int *total, char *states, size_t ns) {
    int hist[12] = { 0 }, ready = 0, all = 0;
    uint32_t na;
    uint8_t **ag = botwait_agents(h, &na);
    for (uint32_t a = 0; a < na; a++) {
        if (!rd_ok(ag[a], 0x60) || *(int *)(ag[a] + 0x5c) != 1) continue;
        int st = *(int *)(ag[a] + 0x18);
        all++;
        if (st >= 9) ready++;
        hist[st < 0 ? 0 : st > 11 ? 11 : st]++;
    }
    if (states && ns) {
        int k = 0;
        states[0] = 0;
        for (int i = 0; i < 12 && k < (int)ns - 12; i++)
            if (hist[i]) k += snprintf(states + k, ns - k, " %d:%d", i, hist[i]);
    }
    *total = all;
    return ready;
}

/* Giving up: slots whose requested bot never became an agent get their
 * request id cleared, so the game's own filling after begin requests them
 * again (it only requests slots with id 0). Returns how many were cleared. */
static int botwait_reset(uint8_t *h) {
    int cleared = 0;
    uint32_t nt = rd_ok(h + 0x58, 0x10) ? (*(uint32_t *)(h + 0x60) & 0x3fff) : 0;
    uint8_t **teams = nt ? *(uint8_t ***)(h + 0x58) : NULL;
    uint32_t na;
    uint8_t **ag = botwait_agents(h, &na);
    if (nt && !rd_ok(teams, 8 * nt)) return 0;
    for (uint32_t t = 0; t < nt; t++) {
        uint8_t *team = teams[t];
        uint32_t ne = rd_ok(team, 0x18) ? (*(uint32_t *)(team + 0x10) & 0x3fff) : 0;
        uint8_t *ent = ne ? *(uint8_t **)(team + 8) : NULL;
        if (ne && !rd_ok(ent, 0x30 * ne)) continue;
        for (uint32_t i = 0; i < ne; i++) {
            uint8_t *e = ent + 0x30 * i;
            uint64_t uid = *(uint64_t *)e;
            if (!uid || *(uint8_t *)(e + 0x2c) || *(uint64_t *)(e + 0x10) || *(uint64_t *)(e + 0x18)) continue;
            int found = 0;
            for (uint32_t a = 0; a < na && !found; a++)
                found = rd_ok(ag[a], 8) && *(uint64_t *)ag[a] == uid;
            if (!found) { *(uint64_t *)e = 0; cleared++; }
        }
    }
    return cleared;
}

static char hook_AgentsReady(uint8_t *h) {
    char ok = orig_AgentsReady(h);
    if (!ok || !g_botwait) return ok;
    ULONGLONG now = GetTickCount64();
    if (g_botwait == 1) {
        g_botwait = 2;
        g_botwait_t0 = g_botwait_log = now;
        g_begin_at = now;
        g_bots_added = 0;
        g_botwait_last_ready = -1;
        g_botwait_last_st[0] = 0;
        g_botwait_change = now;
        conlog("~ bots: requesting the slot bots before the countdown");
    }
    /* the game's own in-game slot filling, run now (only fills empty slots) */
    ((void (*)(uint8_t *, char))(g_game_base + 0x00B75480))(h, 0);
    int need = botwait_need(h), total = 0;
    char st[200];
    int ready = botwait_count(h, &total, st, sizeof(st));
    if (ready != g_botwait_last_ready) {
        g_botwait_last_ready = ready;
        conlog("~ bots: %d of %d in at +%llu ms (%d bot agents, state:count%s)", ready, need,
               (unsigned long long)(now - g_botwait_t0), total, st);
    }
    if (strcmp(st, g_botwait_last_st)) { strcpy(g_botwait_last_st, st); g_botwait_change = now; }
    if (ready >= need && total >= need) {
        conlog("~ bots: all %d in after %llu ms, starting the countdown", need, (unsigned long long)(now - g_botwait_t0));
        g_botwait = 0;
        return ok;
    }
    /* no bot created at all after 10 s: the early request did not work here */
    int none = !g_bots_added && now - g_botwait_t0 > 10000;
    int stuck = total >= need && now - g_botwait_change > 20000;   /* all there, nothing moving */
    if (none || stuck || now - g_botwait_t0 > BOTWAIT_MAX_MS) {
        int cleared = botwait_reset(h);
        conlog("~ bots: %s, %d of %d in, starting anyway; %d slot request(s) left to the game (%d bot agents, state:count%s)",
               none ? "no bot created in 10 s" : stuck ? "no progress for 20 s" : "time limit reached", ready, need, cleared, total, st);
        g_botwait = 0;
        return ok;
    }
    return 0;
}

/* Big-match crash guard (crashed twice in 24v24 at the same instruction:
 * 2026-11-06 and 2026-12-06 21:13). Per-fighter update FUN_1404a71d0 reads a
 * handle from the fighter's current state data (slot fighter+0x620 +
 * index*0xA8; field found by FUN_140bfd350) and at 0x1404A759B reads
 * [handle+0x10]. The game handles a 0 handle (null path 0x1404A7597), but in
 * big matches the field sometimes holds garbage (seen 0x7FF7000548DD: not
 * 8-aligned, not a heap address), so it crashed. The stub sends a handle
 * that is not 8-aligned or outside 0x10000..0x7FF000000000 to the game's
 * own null path instead, and records it (logged by audio_tick). Patch at
 * 0x1404A758F: 48 8B 00 / 48 85 C0 / 75 04 -> jmp stub + 3 nop. */
static struct { volatile uint64_t val, who; volatile LONG count; } g_badh;

static void install_handle_guard(uint8_t *base) {
    static const uint8_t expect[] = { 0x48, 0x8B, 0x00, 0x48, 0x85, 0xC0, 0x75, 0x04, 0x33, 0xC9, 0xEB, 0x0D };
    uint8_t *site = base + 0x004A758F;
    if (memcmp(site, expect, sizeof(expect))) { conlog("guard: fighter handle guard NOT installed (unexpected bytes)"); return; }
    uint8_t *st = alloc_near(site, 0x1000);
    if (!st) { conlog("guard: fighter handle guard NOT installed (no memory near the game)"); return; }
    uint64_t good = (uint64_t)(uintptr_t)(base + 0x004A759B), null = (uint64_t)(uintptr_t)(base + 0x004A7597);
    uint64_t lo = 0x10000, hi = 0x7FF000000000ull, rec = (uint64_t)(uintptr_t)&g_badh;
    uint8_t c[0x60];
    int n = 0;
    c[n++] = 0x48; c[n++] = 0x8B; c[n++] = 0x00;                      /* 00 mov rax,[rax] */
    c[n++] = 0x48; c[n++] = 0x85; c[n++] = 0xC0;                      /* 03 test rax,rax */
    c[n++] = 0x74; c[n++] = 0x45;                                     /* 06 jz null (0x4D) */
    c[n++] = 0xA8; c[n++] = 0x07;                                     /* 08 test al,7 */
    c[n++] = 0x75; c[n++] = 0x2C;                                     /* 0A jnz bad (0x38) */
    c[n++] = 0x48; c[n++] = 0xB9; memcpy(c + n, &lo, 8); n += 8;      /* 0C mov rcx,lo */
    c[n++] = 0x48; c[n++] = 0x39; c[n++] = 0xC8;                      /* 16 cmp rax,rcx */
    c[n++] = 0x72; c[n++] = 0x1D;                                     /* 19 jb bad */
    c[n++] = 0x48; c[n++] = 0xB9; memcpy(c + n, &hi, 8); n += 8;      /* 1B mov rcx,hi */
    c[n++] = 0x48; c[n++] = 0x39; c[n++] = 0xC8;                      /* 25 cmp rax,rcx */
    c[n++] = 0x73; c[n++] = 0x0E;                                     /* 28 jae bad */
    c[n++] = 0xFF; c[n++] = 0x25; memset(c + n, 0, 4); n += 4; memcpy(c + n, &good, 8); n += 8;   /* 2A jmp good */
    c[n++] = 0x48; c[n++] = 0xB9; memcpy(c + n, &rec, 8); n += 8;     /* 38 bad: mov rcx,&g_badh */
    c[n++] = 0x48; c[n++] = 0x89; c[n++] = 0x01;                      /* 42 mov [rcx],rax */
    c[n++] = 0x48; c[n++] = 0x89; c[n++] = 0x79; c[n++] = 0x08;       /* 45 mov [rcx+8],rdi (the fighter) */
    c[n++] = 0xF0; c[n++] = 0xFF; c[n++] = 0x41; c[n++] = 0x10;       /* 49 lock inc dword [rcx+0x10] */
    c[n++] = 0xFF; c[n++] = 0x25; memset(c + n, 0, 4); n += 4; memcpy(c + n, &null, 8); n += 8;   /* 4D null: jmp null path */
    if (n != 0x5B) { conlog("guard: stub size %d, NOT installed", n); return; }
    memcpy(st, c, n);
    FlushInstructionCache(GetCurrentProcess(), st, n);
    uint8_t patch[8];
    int32_t rel = (int32_t)((intptr_t)st - (intptr_t)(site + 5));
    patch[0] = 0xE9; memcpy(patch + 1, &rel, 4); patch[5] = patch[6] = patch[7] = 0x90;
    if (mem_patch_atomic(site, patch, 8)) conlog("guard: fighter handle guard installed (stub %p)", (void *)st);
    else conlog("guard: fighter handle guard NOT installed (write failed)");
}

int overlay_present_count(void);                /* overlay.cpp: frames shown since the start */
#include "clothfix.c"                           /* faster cloth grouping with many fighters in view */
static int fh_bool_arg(const char *a);
#include "diffver.c"                            /* fh_allowdiffver: only PCs with the same version come in */
#include "closelobby.c"                         /* fh_closelobby: nobody else comes in */
#include "teamsel.c"                            /* the team selection with more than the mode's own players in a team */
#include "profile.c"                            /* fh_profile: where the time goes (developer) */
#include "bigfix.c"                             /* the revenge list overflow in big matches; crash log */
#include "botspawn.c"                           /* bots that come and go during a match (fh_bots, mod API 9) */
#include "roundkeep.c"                          /* a round one team can't win (mod API 9 keep_round) */

static void guard_tick(void) {
    rv_log();
    static LONG seen;
    LONG gc = g_badh.count;
    if (gc != seen) {
        seen = gc;
        conlog("guard: a fighter's state had a broken handle %llx (fighter %llx); used the game's no-handle path instead of crashing (%ld so far)",
               (unsigned long long)g_badh.val, (unsigned long long)g_badh.who, (long)gc);
    }
}

static volatile LONG g_sw_go;                    /* storywait.c: the host has waited for the others and started */
static void storywait_install(uint8_t *base);
typedef uint32_t (*pfn_StartTime)(void *session, uint32_t delay);
static pfn_StartTime orig_StartTime;

static uint32_t hook_StartTime(void *session, uint32_t delay) {
    if ((uint8_t *)__builtin_return_address(0) == g_game_base + 0x00BAB063 && g_first_begin) {
        g_first_begin = 0;
        int extra = 0;
        for (int t = 0; t < 16; t++) { extra += g_team_extra[t]; g_team_extra[t] = 0; }
        if (g_botwait) { conlog("~ bots: game begin without the bot wait (state %d)", g_botwait); g_botwait = 0; }
        uint32_t add = g_set_startdelay > 0 ? (uint32_t)g_set_startdelay * 1000 : 0;
        /* Story co-op: a partner who joins after the mission has started
         * desyncs ("Unable to recover simulation"). If they are already in,
         * start normally; if not yet, give them STORY_JOIN_WAIT seconds
         * (or fh_startdelay if set) to join before the start. (Since 2027-01-02 the host waits before the mission, storywait.c: only if that hook is missing) */
        if (g_story_match) {
            int players = g_sess_player_n;
            add = players >= 2 || g_sw_go ? 0 : g_set_startdelay > 0 ? (uint32_t)g_set_startdelay * 1000 : STORY_JOIN_WAIT * 1000;
            conlog("~ story co-op: %d player(s) in at game begin -> %s", players,
                   players >= 2 ? "start now" : "waiting for the partner to join");
        }
        if (add > 300000) add = 300000;
        if (!g_bots_added) g_begin_at = GetTickCount64();   /* keep the bot wait's timing */
        conlog("~ settings: game begin, %d extra player(s), start in %u ms (+%u ms fh_startdelay)", extra, delay + add, add);
        delay += add;
    }
    return orig_StartTime(session, delay);
}

/* Agent indices (GameplaySessionAgentHandler::AllocateUniqueIndex
 * FUN_140b75fa8, ranges FUN_140b75f44): Player 0-15, Bot 16-63 (48),
 * HighPriorityLocalNPC 64-199, LowPriorityLocalNPC 200-799, objects
 * 800-1023. More bots than the bot range -> "0006000120 Agent index
 * overflow"; fh_humans moves the player/bot boundary (see humans_apply), so
 * all teams together are clamped to FIGHTERS_MAX. */
static void *g_addteam_session;

static int g_setup_total;       /* fighter slots of the teams set up so far, this match */

static void hook_AddTeam(void *session, int team, uint32_t capacity, uint32_t extra) {
    uint32_t cap = capacity;
    if (capacity > 0) {
        if (team >= 1 && team <= 4 && g_set_teamsize[team]) cap = (uint32_t)g_set_teamsize[team];
        else if (g_set_maxplayers > 0) cap = (uint32_t)g_set_maxplayers;
    } else if (extra > 0 && team >= 1 && team <= 4 && g_set_teamsize[team]) {
        /* an AI-only team (Hero Tactics: capacity 0 + 1 extra), only when asked: its extra slots are fighters too
         * (32v32 try 2: 32 + 1 extra -> 65 fighters -> "Agent index overflow") */
        int want = g_set_teamsize[team] - (int)extra;
        cap = want > 0 ? (uint32_t)want : 0;
    }
    if (session != g_addteam_session || !g_first_begin) {    /* a new match setup */
        g_addteam_session = session;
        if (g_pe_total) { conlog("~ sound requests: summary of the last match"); pe_log(); }
        pe_reset();
        g_setup_total = 0;
        for (int t = 0; t < 16; t++) g_team_orig_cap[t] = 0;
        g_voices_peak = g_voices_peak_logged = 0;
        g_botwait = 0;
        g_bots_added = 0;
        g_begin_at = 0;
        for (int t = 0; t < 16; t++) g_team_extra[t] = 0;
    }
    /* all teams together (their extra slots too) stay within FIGHTERS_MAX (a
     * bigger total ends in "Agent index overflow"); never below the mode's own size */
    if (cap > capacity && g_setup_total + (int)(cap + extra) > FIGHTERS_MAX) {
        int r = FIGHTERS_MAX - g_setup_total - (int)extra;
        uint32_t room = r > 0 ? (uint32_t)r : 0;
        uint32_t c2 = room > capacity ? room : capacity;
        conlog("~ settings: team %d size %u (+%u extra) would pass %d fighters in all, using %u", team, cap, extra, FIGHTERS_MAX, c2);
        cap = c2;
    }
    g_setup_total += (int)(cap + extra);
    if (team >= 0 && team < 16) g_team_orig_cap[team] = capacity;
    if (team >= 0 && team < 16) g_team_extra[team] = cap > capacity ? (int)(cap - capacity) : 0;
    if (cap > capacity) g_botwait = 1;   /* added slots: wait for their bots before the countdown */
    g_first_begin = 1;
    conlog("~ settings: team %d capacity %u -> %u (extra %u)", team, capacity, cap, extra);
    orig_AddTeam(session, team, cap, extra);
}

/* GameplaySessionAgentHandler::AllocateUniqueIndex FUN_140b75fa8(handler,
 * type): called when an agent is created. Logs when each bot was created,
 * relative to the bot wait (or the game begin), to measure bot loading. */
typedef int (*pfn_AgentIndex)(void *handler, int type);
static pfn_AgentIndex orig_AgentIndex;

static int hook_AgentIndex(void *handler, int type) {
    int idx = orig_AgentIndex(handler, type);
    if (type == 1 && g_begin_at) {
        g_bots_added++;
        conlog("~ bot %d created (index %d) at +%llu ms", g_bots_added, idx,
               (unsigned long long)(GetTickCount64() - g_begin_at));
    }
    return idx;
}

/* Mission end "RETRIEVING DATA": the post-game menu state
 * State_PresentFlow_WaitForRewards (enter FUN_141c1d020, update
 * FUN_141c1d0a8) asks FUN_141d804d8(player, rewards) ->
 * Facade::Reward_GetRewardsForGame -> OsdkBazaarService::Reward_GetGameRewards
 * FUN_1409fbae0, which looks for the reward items the server grants after
 * the game (by game id) in the local Bazaar cache. Offline there are none,
 * so the ready check FUN_141d8050c (rewards+0x40 and +0x780 == 2, or
 * +0x5f8 == 2, or +0x7a0 == 2) never passes and the menu waits ~60 s, then
 * fails. When nothing came back, mark the mission-contract section
 * (+0x7a0, "MisConId") as received with its empty contents (the struct was
 * reset by FUN_14098fa94), so the flow continues at once. */
typedef char (*pfn_GetGameRewards)(int player, uint8_t *rewards);
static pfn_GetGameRewards orig_GetGameRewards;

static char hook_GetGameRewards(int player, uint8_t *rewards) {
    char ok = orig_GetGameRewards(player, rewards);
    if (!rewards) return ok;
    int *st40 = (int *)(rewards + 0x40), *st780 = (int *)(rewards + 0x780);
    int *st5f8 = (int *)(rewards + 0x5F8), *st7a0 = (int *)(rewards + 0x7A0);
    int ready = (*st40 == 2 && *st780 == 2) || *st5f8 == 2 || *st7a0 == 2;
    if (!ready) {
        *st7a0 = 2;
        conlog("~ rewards: no server rewards for this game (player %d, ok=%d), continuing without them", player, ok);
        ok = 1;
    }
    return ok;
}

/* Text chat permission: PrivacyFacade::IsTextChatEnabled FUN_141f37ea8 and
 * IsTextChatAllowed FUN_141f37fd8 (result, player/user, ?, bool *out). Offline
 * the privacy service has no permissions for the account ("No Permissions
 * were found for Player"), so the answer is "off". Report on: *out = 1 and an
 * OK result (FUN_14065e938(result, OK 0x143E86030)). The first calls are
 * logged with their caller to follow the chat path. */
typedef void *(*pfn_ChatPriv)(void *res, uint64_t a2, uint64_t a3, uint8_t *out);
static pfn_ChatPriv orig_ChatEnabled, orig_ChatAllowed;
static volatile LONG g_chat_logs;

static void *chat_priv(pfn_ChatPriv orig, const char *what, void *res, uint64_t a2, uint64_t a3, uint8_t *out, void *caller) {
    void *r = orig(res, a2, a3, out);
    int was = out ? *out : -1;
    if (out && !*out) {
        *out = 1;
        ((void (*)(void *, void *))(g_game_base + 0x0065E938))(res, g_game_base + 0x03E86030);
    }
    if (InterlockedIncrement(&g_chat_logs) <= 40)
        conlog("~ chat: %s(%llx, %llx) was %d -> 1, from 0x%llX", what, (unsigned long long)a2, (unsigned long long)a3, was,
               (unsigned long long)((uint8_t *)caller - g_game_base + 0x140000000ULL));
    return r;
}
static void *hook_ChatEnabled(void *res, uint64_t a2, uint64_t a3, uint8_t *out) {
    return chat_priv(orig_ChatEnabled, "IsTextChatEnabled", res, a2, a3, out, __builtin_return_address(0));
}
static void *hook_ChatAllowed(void *res, uint64_t a2, uint64_t a3, uint8_t *out) {
    return chat_priv(orig_ChatAllowed, "IsTextChatAllowed", res, a2, a3, out, __builtin_return_address(0));
}
/* IsTextChatAllowed by NetworkPlayerId FUN_141f37f1c(result, ?, &netPlayerId,
 * bool *out): maps the player to a Ubisoft user id first, which offline finds
 * nothing for, so the answer was "not allowed" without reaching the check
 * above. FUN_140f6dbec uses it for each player's "text chat muted" flag
 * (UIPlayerTextChatData +0x2c, the red icon on the scoreboard), which made the
 * chat window drop every message. Report allowed. */
static pfn_ChatPriv orig_ChatAllowedNet;
static void *hook_ChatAllowedNet(void *res, uint64_t a2, uint64_t a3, uint8_t *out) {
    return chat_priv(orig_ChatAllowedNet, "IsTextChatAllowed(netId)", res, a2, a3, out, __builtin_return_address(0));
}

/* Text chat send path (traced 2026-11-07): chat input submit
 * FUN_140fcbad8(input, cancelled, std::string *text, scope) -> chat manager
 * (DAT_14436a398) senders by scope: 1 FUN_140f6d2c4, 3 FUN_140f6d138,
 * 4 FUN_140f6cfb0 (mgr, localIdx, engine string) -> 2 sent / 1 spam / 0 failed;
 * they call the session send FUN_140bd7e98(session, scope 0 all/1 team/2 ?,
 * player entry, text) -> 1 sent. Diagnostic logging of each step. */
typedef void (*pfn_ChatSubmit)(uint8_t *input, char cancelled, uint64_t *text, int scope);
typedef int (*pfn_ChatScopeSend)(uint8_t *mgr, uint32_t idx, void *text);
typedef uint64_t (*pfn_SessChatSend)(uint8_t *session, int scope, uint64_t *player, void *text);
static pfn_ChatSubmit orig_ChatSubmit;
static pfn_ChatScopeSend orig_ChatSendGroup, orig_ChatSendTeam, orig_ChatSendAll;
static pfn_SessChatSend orig_SessChatSend;

static const char *std_str(uint64_t *s) {   /* MSVC std::string: SSO when capacity (+0x18) <= 15 */
    if (!rd_ok(s, 0x20)) return "?";
    return s[3] > 0xF ? (rd_ok((void *)(uintptr_t)s[0], 1) ? (const char *)(uintptr_t)s[0] : "?") : (const char *)s;
}
static void hook_ChatSubmit(uint8_t *input, char cancelled, uint64_t *text, int scope) {
    conlog("~ chat: submit scope %d cancelled %d open %d text '%.80s'", scope, cancelled,
           rd_ok(input, 0x130) ? input[0x120] : -1, std_str(text));
    orig_ChatSubmit(input, cancelled, text, scope);
}
static int chat_scope_send(pfn_ChatScopeSend orig, const char *what, uint8_t *mgr, uint32_t idx, void *text) {
    uint64_t *pp = *(uint64_t **)(g_game_base + 0x0436A388);
    uint64_t sess = rd_ok(pp, 8) ? *pp : 0;
    uint64_t sess8 = rd_ok((void *)(uintptr_t)sess, 0x10) ? ((uint64_t *)(uintptr_t)sess)[1] : 0;
    int r = orig(mgr, idx, text);
    conlog("~ chat: %s(idx %u) -> %d  (session %llx, session+8 %llx, flag524 %d)", what, idx, r,
           (unsigned long long)sess, (unsigned long long)sess8,
           rd_ok((void *)(uintptr_t)sess8, 0x528) ? ((uint8_t *)(uintptr_t)sess8)[0x524] : -1);
    return r;
}
static int hook_ChatSendGroup(uint8_t *m, uint32_t i, void *t) { return chat_scope_send(orig_ChatSendGroup, "send group(1)", m, i, t); }
static int hook_ChatSendTeam(uint8_t *m, uint32_t i, void *t) { return chat_scope_send(orig_ChatSendTeam, "send team(3)", m, i, t); }
static int hook_ChatSendAll(uint8_t *m, uint32_t i, void *t) { return chat_scope_send(orig_ChatSendAll, "send all(4)", m, i, t); }
static uint64_t g_local_netid;   /* our NetworkPlayerId, from the last chat send */
static uint64_t hook_SessChatSend(uint8_t *session, int scope, uint64_t *player, void *text) {
    if (rd_ok(player, 8)) g_local_netid = player[0];
    uint64_t r = orig_SessChatSend(session, scope, player, text);
    conlog("~ chat: session send scope %d player %llx -> %llu", scope,
           rd_ok(player, 8) ? (unsigned long long)player[0] : 0ULL, (unsigned long long)(r & 0xFF));
    return r;
}

/* Chat display trace: chat window listener FUN_140fcba14(window, record)
 * (record +0 type, +0x3c target) and the display post FUN_1413654f8
 * (display, record). */
typedef void (*pfn_ChatDisplay)(uint8_t *disp, int *rec);
static pfn_ChatDisplay orig_ChatDisplay;
static volatile LONG g_chat_disp_logs;
/* Engine string (holder = pointer to {u32 len, ..., char text[] at +0xc}). */
static int eng_str(uint64_t holder, char *out, int cap) {
    uint8_t *s = (uint8_t *)(uintptr_t)holder;
    out[0] = 0;
    if (!rd_ok(s, 0x10)) return 0;
    uint32_t n = *(uint32_t *)s;
    if (n >= (uint32_t)cap) n = cap - 1;
    if (!rd_ok(s, 0xc + n)) return 0;
    memcpy(out, s + 0xc, n);
    out[n] = 0;
    return (int)n;
}

/* Posts a chat-window system line (type 6, FUN_140f6d4ac(mgr, playerIdx,
 * &engineString)): the line the chat shows for "message not sent" etc. */
static void chat_post_line(int idx, const char *text) {
    uint8_t *mgr = *(uint8_t **)(g_game_base + 0x0436A398);
    if (!mgr) return;
    uint64_t s = 0;
    ((void (*)(uint64_t *, const char *))(g_game_base + 0x0030033C))(&s, text);
    ((void (*)(void *, int, uint64_t *))(g_game_base + 0x00F6D4AC))(mgr, idx, &s);
    if (s) ((void (*)(uint64_t *, uint64_t *, void *, void *))(g_game_base + 0x002FF2CC))(
        &s, &s, g_game_base + 0x042BBC76, g_game_base + 0x042BBC77);
}

/* Typed chat (type 3 team, 4 all) reaches the chat screen but its page
 * script drops it offline, while quick chat (9) and system lines (6) show.
 * Re-post typed messages as system lines "Name: text" (record +0x8 text,
 * +0x18 sender name). */
static volatile LONG g_chat_as_line = 0;   /* !chatline 1: typed chat as system lines */
static volatile LONG g_chat_mode = 2;      /* !chatmode: 0 as is, 1 target = own window, 2 as type 9 (shows as player chat), 3 system line, 4 original + type 9 copy (default: live line + T history) */
typedef void (*pfn_ChatListen)(int *win, int *rec);
static pfn_ChatListen orig_ChatListen;
static int *g_chat_win;   /* last chat window seen (for !chattest) */
static uint64_t g_chat_win_session;   /* match session the window was seen in */

/* !chatset <offset> <size 1|2|4|8> <value> [type]: live override of a field
 * of chat records before the chat window gets them (type 3/4 typed chat by
 * default, or only the given type); !chatset clear removes all. Lets a fix
 * be tried without rebuilding. */
static struct { int off, size, type; uint64_t val; } g_chatset[8];
static volatile LONG g_chatset_n;
static void chatset_cmd(const char *arg) {
    while (*arg == ' ') arg++;
    if (!strncmp(arg, "clear", 5)) { g_chatset_n = 0; conlog("! chatset: cleared"); return; }
    int off = 0, size = 4, type = 0;
    unsigned long long val = 0;
    if (sscanf(arg, "%i %i %lli %i", &off, &size, &val, &type) < 3 || off < 0 || off + size > 0x40 ||
        (size != 1 && size != 2 && size != 4 && size != 8) || g_chatset_n >= 8) {
        conlog("! usage: !chatset <offset 0-0x3f> <size 1|2|4|8> <value> [type] | clear");
        return;
    }
    int i = g_chatset_n;
    g_chatset[i].off = off; g_chatset[i].size = size; g_chatset[i].val = val; g_chatset[i].type = type;
    g_chatset_n = i + 1;
    conlog("! chatset #%d: +0x%X (%d bytes) = 0x%llX for type %s", i, off, size, val, type ? "given" : "3/4");
}
static void chatset_apply(int *rec) {
    for (int i = 0; i < g_chatset_n; i++) {
        if (g_chatset[i].type ? rec[0] != g_chatset[i].type : (rec[0] != 3 && rec[0] != 4)) continue;
        memcpy((uint8_t *)rec + g_chatset[i].off, &g_chatset[i].val, g_chatset[i].size);
    }
}

/* !chattest <type> <sub +0x34> <target +0x3c> <flag +0x3a> <senderIdx +0x30>:
 * feeds a made-up chat record straight to the chat window (no mode changes),
 * text "t<type> s<sub> g<target> f<flag> i<idx>", to find which records the
 * chat screen shows / keeps in the T history. */
static void chat_test(const char *arg) {
    int ty = 4, sub = 0, tgt = -2, fl = 0, idx = 0;
    sscanf(arg, "%d %d %d %d %d", &ty, &sub, &tgt, &fl, &idx);
    if (!g_chat_win) { conlog("! chattest: no chat window yet (send any chat first)"); return; }
    char text[96];
    snprintf(text, sizeof(text), "t%d s%d g%d f%d i%d", ty, sub, tgt, fl, idx);
    int rec[16];
    memset(rec, 0, sizeof(rec));
    uint64_t t = 0, n = 0;
    ((void (*)(uint64_t *, const char *))(g_game_base + 0x0030033C))(&t, text);
    ((void (*)(uint64_t *, const char *))(g_game_base + 0x0030033C))(&n, "Tester");
    rec[0] = ty;
    *(uint64_t *)(rec + 2) = t;
    *(uint64_t *)(rec + 6) = n;
    rec[8] = 2;
    *(uint64_t *)(rec + 10) = g_local_netid;
    rec[0xc] = idx;
    rec[0xd] = sub;
    ((uint8_t *)rec)[0x3a] = (uint8_t)fl;
    rec[0xf] = tgt;
    orig_ChatListen(g_chat_win, rec);
    void (*release)(uint64_t *, uint64_t *, void *, void *) = (void *)(g_game_base + 0x002FF2CC);
    if (t) release(&t, &t, g_game_base + 0x042BBC76, g_game_base + 0x042BBC77);
    if (n) release(&n, &n, g_game_base + 0x042BBC76, g_game_base + 0x042BBC77);
    conlog("! chattest: posted '%s'", text);
}

static uint64_t chat_session(void) {
    uint64_t *pp = *(uint64_t **)(g_game_base + 0x0436A388);
    return rd_ok(pp, 8) ? *pp : 0;
}

static void hook_ChatListen(int *win, int *rec) {
    if (rd_ok(win, 0x140)) { g_chat_win = win; g_chat_win_session = chat_session(); }
    if (g_chatset_n && rd_ok(rec, 0x40)) chatset_apply(rec);
    if (InterlockedIncrement(&g_chat_disp_logs) <= 60 && rd_ok(rec, 0x40) && rd_ok(win, 0x140))
        conlog("~ chat: window got type %d target %d sender %d (window scope %d, opt %d, idx %d)",
               rec[0], rec[0xf], rec[0xc], win[0x4c], win[0x4d], win[0]);
    if (rd_ok(rec, 0x40) && (rec[0] == 3 || rec[0] == 4 || rec[0] == 9)) {
        /* record dump (+0x28 = sender id the screen may need) */
        const uint8_t *b = (const uint8_t *)rec;
        char hex[200];
        int n = 0;
        for (int k = 0x20; k < 0x40 && n < 190; k++) n += snprintf(hex + n, sizeof(hex) - n, "%02X%s", b[k], (k & 7) == 7 ? " " : "");
        char t[120], nm[48];
        eng_str(*(uint64_t *)(rec + 2), t, sizeof(t));
        eng_str(*(uint64_t *)(rec + 6), nm, sizeof(nm));
        conlog("~ chat: record type %d +20: %s text '%s' name '%s' (mode %ld)", rec[0], hex, t, nm, (long)g_chat_mode);
        /* Typed records built for our own echo leave the sender id empty. */
        if ((rec[0] == 3 || rec[0] == 4) && *(uint64_t *)(rec + 10) == 0 && rec[0xf] == -2 && g_local_netid) {
            *(uint64_t *)(rec + 10) = g_local_netid;
            conlog("~ chat: filled sender id %llx into own typed message", (unsigned long long)g_local_netid);
        }
        if ((rec[0] == 3 || rec[0] == 4) && rd_ok(win, 0x140)) {
            if (g_chat_mode == 4 && (rec[0xf] == -2 || rec[0xf] == win[0])) {
                /* Both: the original typed record (kept for the T chat
                 * history) and a type 9 copy, which the screen shows as the
                 * live player line. The window copies records properly when
                 * it queues them (FUN_140fcb07c), so a stack copy is fine. */
                int live[16];
                memcpy(live, rec, sizeof(live));
                live[0] = 9;
                live[0xf] = win[0];
                /* The quick-chat line format shows no scope: tag team lines. */
                uint64_t tagged = 0;
                if (rec[0] == 3) {
                    char t[300], line[320];
                    eng_str(*(uint64_t *)(rec + 2), t, sizeof(t));
                    snprintf(line, sizeof(line), "[Team] %s", t);
                    ((void (*)(uint64_t *, const char *))(g_game_base + 0x0030033C))(&tagged, line);
                    if (tagged) *(uint64_t *)(live + 2) = tagged;
                }
                orig_ChatListen(win, rec);
                orig_ChatListen(win, live);
                if (tagged) ((void (*)(uint64_t *, uint64_t *, void *, void *))(g_game_base + 0x002FF2CC))(
                    &tagged, &tagged, g_game_base + 0x042BBC76, g_game_base + 0x042BBC77);
                return;
            }
            if (g_chat_mode == 1 || g_chat_mode == 2) rec[0xf] = win[0];
            if (g_chat_mode == 2) {
                /* The quick-chat line format has no channel label: team lines
                 * get a colored "(Team)" in the game's own text markup (as the
                 * quick chat text uses). The record is the caller's, so the
                 * text is swapped only for this call. */
                if (rec[0] == 3) {
                    char t[300], line[360];
                    eng_str(*(uint64_t *)(rec + 2), t, sizeof(t));
                    for (char *c = t; *c; c++) if (*c == '<') *c = '(';   /* no markup from players */
                    snprintf(line, sizeof(line), "<font color=\"#00C800\">(Team)</font> %s", t);
                    uint64_t tagged = 0, orig_text = *(uint64_t *)(rec + 2);
                    ((void (*)(uint64_t *, const char *))(g_game_base + 0x0030033C))(&tagged, line);
                    if (tagged) {
                        *(uint64_t *)(rec + 2) = tagged;
                        rec[0] = 9;
                        orig_ChatListen(win, rec);
                        *(uint64_t *)(rec + 2) = orig_text;
                        ((void (*)(uint64_t *, uint64_t *, void *, void *))(g_game_base + 0x002FF2CC))(
                            &tagged, &tagged, g_game_base + 0x042BBC76, g_game_base + 0x042BBC77);
                        return;
                    }
                }
                rec[0] = 9;
            }
        }
    }
    if ((g_chat_as_line || g_chat_mode == 3) && rd_ok(rec, 0x40) && rd_ok(win, 0x140) && (rec[0] == 3 || rec[0] == 4) &&
        (rec[0xf] == -2 || rec[0xf] == win[0])) {
        char text[300], name[64], line[400];
        eng_str(*(uint64_t *)(rec + 2), text, sizeof(text));
        eng_str(*(uint64_t *)(rec + 6), name, sizeof(name));
        if (text[0]) {
            snprintf(line, sizeof(line), "%s%s: %s", rec[0] == 3 ? "[Team] " : "", name[0] ? name : "?", text);
            conlog("| [chat] %s", line);
            chat_post_line(win[0], line);
            return;
        }
    }
    orig_ChatListen(win, rec);
}
/* !chatwatch <type>: when the next chat record of that type is posted to the
 * chat screen, put CPU data breakpoints on the event the post just created
 * (last entry of the event list DAT_1446bbdf0, vtable 0x14340a280; record copy
 * at +0x38): type, sender id +0x28, +0x34 and target +0x3c. Readers are logged
 * as "~ hwbp NEW" stacks (the screen's checks). One shot. */
static volatile LONG g_chat_watch;
static void hook_ChatDisplay(uint8_t *disp, int *rec) {
    if (InterlockedIncrement(&g_chat_disp_logs) <= 60)
        conlog("~ chat: display post type %d (page %d)", rd_ok(rec, 4) ? rec[0] : -1,
               rd_ok(disp, 0x280) ? *(int *)(disp + 0x278) : -9);
    orig_ChatDisplay(disp, rec);
    if (g_chat_watch && rd_ok(rec, 4) && rec[0] == g_chat_watch) {
        uint64_t *vec = (uint64_t *)(g_game_base + 0x046BBDF0);
        uint32_t cnt = rd_ok(vec, 0x10) ? ((uint32_t)vec[1] & 0x3fff) : 0;
        uint64_t *arr = cnt ? (uint64_t *)(uintptr_t)vec[0] : NULL;
        uint8_t *ev = rd_ok(arr, 8 * cnt) ? (uint8_t *)(uintptr_t)arr[cnt - 1] : NULL;
        if (rd_ok(ev, 0x78) && *(uint64_t *)ev == (uint64_t)(uintptr_t)(g_game_base + 0x0340A280)) {
            g_chat_watch = 0;
            g_bp_addr[0] = (uint64_t)(uintptr_t)(ev + 0x38);
            g_bp_addr[1] = (uint64_t)(uintptr_t)(ev + 0x38 + 0x28);
            g_bp_addr[2] = (uint64_t)(uintptr_t)(ev + 0x38 + 0x34);
            g_bp_addr[3] = (uint64_t)(uintptr_t)(ev + 0x38 + 0x3c);
            g_bp_n = 4;
            if (!g_bp_veh) {
                g_bp_veh = AddVectoredExceptionHandler(1, bp_handler);
                CreateThread(NULL, 0, BpLogThread, NULL, 0, NULL);
            }
            bp_apply();
            conlog("! chatwatch: event %p (type %d) watched", (void *)ev, rec[0]);
        } else conlog("! chatwatch: event not found (count %u)", cnt);
    }
}

/* Bot creation for a reserved slot: FUN_14171a05c(entries, agentId, team,
 * slotIndex) (session manager vtable +0x120, via FUN_140ba9c44). Round-based
 * modes (Brawl "DoubleDuel", Elimination "TeamLastManStanding") place each
 * bot from a per-slot start position that only exists for the mode's own
 * team size, so slots beyond it were silently dropped. Map those to an
 * existing slot (index modulo the original size): the extra fighters start
 * at a teammate's position. Dominion-style modes are unaffected (their
 * slots resolve either way). */
typedef void (*pfn_BotForSlot)(void *entries, uint64_t agent, int team, int index);
static pfn_BotForSlot orig_BotForSlot;

static void hook_BotForSlot(void *entries, uint64_t agent, int team, int index) {
    int orig = (team >= 0 && team < 16) ? (int)g_team_orig_cap[team] : 0;
    if (orig > 0 && index >= orig) {
        conlog("~ settings: bot for team %d slot %d uses start slot %d", team, index, index % orig);
        index %= orig;
    }
    orig_BotForSlot(entries, agent, team, index);
}

/* Local player names from <gamedir>\FHUnchained\offline.ini:
 *   [player]
 *   name=...     local player 1 (default Gamer0)
 *   name2=...    local player 2 in split screen (default Gamer1), name3/name4
 * FUN_1409b66b8(out engine string, local index) builds the default name
 * ("Gamer%u", or "LanAccount%u" / a configured name in other modes); the
 * hook only replaces it when the ini sets one. Names are cut to 15 chars,
 * the game's own limit for configured names. */
typedef void *(*pfn_LocalName)(void **out, unsigned index);
static pfn_LocalName orig_LocalName;
static char g_player_name[4][16];

/* ---- helpers for overlay.cpp ---- */
void fhx_log(const char *msg) { conlog("%s", msg); }
void fhx_cmd(const char *cmd) { game_console(cmd); }
void fhx_mod_file(char *path, const char *name) { mod_file(path, name); }
const char *fhx_player_name(void) { return g_player_name[0]; }
int fhx_can_change_mods(void) { return !(mods_in_match() && g_link_role == 2) ? 1 : g_host_selfmods ? 2 : 0; }      /* 2 = joined, only your own (the host allows it) */
int fhx_in_match(void) { return mods_in_match(); }
int fhx_lan_fight(void) { return mv_lan_active() && mods_in_match(); }
/* ---- for the in-game tool (overlay_tool.inc): this session's settings, files and lists ---- */
static int humans_slots(void);
int fhx_get_setting(const char *k) {
    if (!k) return 0;
    if (!strcmp(k, "maxplayers")) return g_set_maxplayers;
    if (!strcmp(k, "humans")) return humans_slots();
    if (!strcmp(k, "startdelay")) return g_set_startdelay;
    if (!strcmp(k, "afkkick")) return g_afk_kick;
    if (!strcmp(k, "closelobby")) return g_lobby_closed;
    if (!strcmp(k, "allowdiffver")) return diffver_allowed();
    if (!strcmp(k, "closelobby_host")) return g_link_role == 1 && g_lobby_host;
    if (!strcmp(k, "arcadecoop")) return g_arcade_coop;
    if (!strcmp(k, "storycoop")) return g_story_coop;
    if (!strcmp(k, "looks_host")) return looks_host_state();     /* 0 not joined, 1 the host has mixed looks off, 2 on */
    if (!strncmp(k, "teamsize", 8) && k[8] >= '1' && k[8] <= '4' && !k[9]) return g_set_teamsize[k[8] - '0'];
    return 0;
}
void fhx_ini_path(char *path) { offline_ini_path(path); }
const char *fhx_arcade_current(void) { return g_arcade_cur; }
static int names_in(const char *pattern, char *buf, int n) {        /* the .json names, one a line; returns how many */
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    int c = 0, k = 0;
    if (n > 0) buf[0] = 0;
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        char *dot = strrchr(fd.cFileName, '.');
        if (dot) *dot = 0;
        if (k + (int)strlen(fd.cFileName) + 2 >= n) break;
        k += snprintf(buf + k, n - k, "%s%s", c ? "\n" : "", fd.cFileName);
        c++;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return c;
}
int fhx_custom_quests(char *buf, int n) {
    char pattern[MAX_PATH];
    inventory_save_path(pattern, sizeof(pattern), "..\\custom_arcade\\*.json");
    return names_in(pattern, buf, n);
}
int fhx_presets(char *buf, int n) {
    char dir[MAX_PATH], pattern[MAX_PATH + 8];
    mod_file(dir, "mod_presets");
    snprintf(pattern, sizeof(pattern), "%s\\*.json", dir);
    return names_in(pattern, buf, n);
}
/* render thread: the i-th modifier of the list (fh_mods), level 1-3, who = FHM_*; 0 = there is none */
int fhx_mods_get(int i, unsigned long long *id, int *level, int *who, char *target, int n) {
    int ok = 0;
    MODS_R_BEGIN;
    if (i >= 0 && i < g_mods_n && i < FHM_MAX) {
        *id = g_mods[i].id; *level = g_mods[i].level + 1; *who = g_mods[i].who;
        snprintf(target, n, "%s", g_mods[i].target);
        ok = 1;
    }
    MODS_R_END;
    return ok;
}

static void player_names_load(void) {
    char path[MAX_PATH];
    offline_ini_init();
    offline_ini_path(path);
    static const char *const keys[4] = { "name", "name2", "name3", "name4" };
    for (int i = 0; i < 4; i++) {
        GetPrivateProfileStringA("player", keys[i], "", g_player_name[i], sizeof(g_player_name[i]), path);
        if (g_player_name[i][0]) conlog("~ player name %d: %s", i + 1, g_player_name[i]);
    }
}

static void *hook_LocalName(void **out, unsigned index) {
    if (index < 4 && g_player_name[index][0]) {
        *out = NULL;
        ((void (*)(void **, const char *))(g_game_base + 0x0030033C))(out, g_player_name[index]);
        return out;
    }
    return orig_LocalName(out, index);
}

/* Prints a line in the tilde console: FUN_1406cfec0(console, text). */
/* ---- World locations (dev Create Match menu) --------------------------------
 * World database = *(DAT_1442bb880): list of world objects at +0x18 {ptr, count},
 * lock at +0x30 (FUN_1408aa3b0 enters it, FUN_1408aa3f8 leaves). Each world:
 * 0x58-byte location entries at +0x90, count +0x98: +0x1c text id (the menu's
 * name; most have no text -> "Unlocalized Location"), +0x20 world context,
 * +0x28 location data, +0x48 flag (FUN_140335dc8 builds the menu's list). */
static void text_by_id(uint32_t id, char *out, size_t n) {
    void *str = NULL;
    out[0] = 0;
    ((void *(*)(void **, uint32_t))(g_game_base + 0x00FACEEC))(&str, id);
    if (str && rd_ok(str, 0x10) && *(int *)str) snprintf(out, n, "%s", (const char *)str + 0xC);
    if (str) ((void (*)(void **, void **, void *, void *))(g_game_base + 0x002FF2CC))(&str, &str, g_game_base + 0x042BBC76, g_game_base + 0x042BBC77);
}

static void hexline(FILE *fp, const char *tag, const uint8_t *p, size_t n) {
    fprintf(fp, "%s", tag);
    for (size_t i = 0; i < n; i += 8) {
        if (!rd_ok(p + i, 8)) { fprintf(fp, " ??"); break; }
        fprintf(fp, " %02zx:%016llx", i, *(unsigned long long *)(p + i));
    }
    fputc('\n', fp);
}

static int worlds_dump(char *msg, size_t msz) {
    uint8_t *db = *(uint8_t **)(g_game_base + 0x042BB880);
    if (!rd_ok(db, 0x40)) { snprintf(msg, msz, "World data isn't loaded yet."); return 0; }
    char path[MAX_PATH];
    mod_file(path, "worlds_dump.txt");
    FILE *fp = fopen(path, "w");
    if (!fp) { snprintf(msg, msz, "Could not write %s", path); return 0; }
    void *lock[2] = { 0, 0 };
    ((void (*)(void *, void *))(g_game_base + 0x008AA3B0))(lock, db + 0x30);
    uint8_t **arr = *(uint8_t ***)(db + 0x18);
    unsigned nw = *(uint32_t *)(db + 0x20) & 0x3fff;
    int total = 0;
    for (unsigned w = 0; w < nw && rd_ok(arr + w, 8); w++) {
        uint8_t *wo = arr[w];
        if (!rd_ok(wo, 0xa0)) continue;
        char tag[64];
        snprintf(tag, sizeof(tag), "WORLD %u %p", w, (void *)wo);
        hexline(fp, tag, wo, 0xa0);
        uint8_t *ents = *(uint8_t **)(wo + 0x90);
        unsigned ne = *(uint32_t *)(wo + 0x98);
        for (unsigned e = 0; e < ne && e < 512; e++) {
            uint8_t *en = ents + e * 0x58;
            if (!rd_ok(en, 0x58)) break;
            char name[128];
            text_by_id(*(uint32_t *)(en + 0x1c), name, sizeof(name));
            fprintf(fp, "  LOC %u.%u name \"%s\"\n", w, e, name);
            hexline(fp, "    entry", en, 0x58);
            uint8_t *ctx = *(uint8_t **)(en + 0x20);
            if (rd_ok(ctx, 0x80)) hexline(fp, "    context", ctx, 0x80);
            uint8_t *ld = *(uint8_t **)(en + 0x28);
            if (rd_ok(ld, 0x100)) {
                hexline(fp, "    data", ld, 0x100);
                uint8_t *o = *(uint8_t **)ld;               /* in case it's a handle */
                if (rd_ok(o, 0x100)) hexline(fp, "    data+0", o, 0x100);
            }
            total++;
        }
    }
    ((void (*)(void *))(g_game_base + 0x008AA3F8))(lock);
    fclose(fp);
    snprintf(msg, msz, "%u world(s), %d location(s) written to %s", nw, total, path);
    return 1;
}

static void console_print(void *console, const char *text);
/* Dev Create Match menu: FUN_141c40198(menu) rebuilds its World Location list
 * for the selected World Context (menu+0x620 = context id): location ids in
 * menu order at menu+0x698 (count +0x6a0), option widget menu+0x598 (selected
 * index widget+0xb48), selected id menu+0x630. Hooked only to remember the
 * menu for fh_location; the menu itself is unchanged. */
static uint8_t *g_devmenu;
static void *g_devmenu_vt;
static void loc_label(const char *n, char *out, size_t sz);
/* fh_devnames: while on, the menu's World Location entries get readable
 * labels as it adds them (widget add-item FUN_1411a5474, only for this
 * widget, during this rebuild, on this thread). Off = the game's own text. */
static volatile LONG g_devnames;
static uint8_t *g_dev_widget;
static DWORD g_dev_tid;
static int g_dev_n, g_dev_k;
static char g_dev_lab[128][96];
static uint64_t hook_DevAddItem(uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4,
                                uint64_t a5, uint64_t a6, uint64_t a7, uint64_t a8) {
    if (g_dev_widget && (uint8_t *)(uintptr_t)a1 == g_dev_widget && GetCurrentThreadId() == g_dev_tid) {
        int k = g_dev_k++;
        if (k < g_dev_n && g_dev_lab[k][0]) {
            void *str = NULL;
            ((void (*)(void **, const char *))(g_game_base + 0x0030033C))(&str, g_dev_lab[k]);
            uint64_t r = orig_DevAddItem(a1, (uint64_t)(uintptr_t)&str, a3, a4, a5, a6, a7, a8);
            if (str) ((void (*)(void **, void **, void *, void *))(g_game_base + 0x002FF2CC))(&str, &str, g_game_base + 0x042BBC76, g_game_base + 0x042BBC77);
            return r;
        }
    }
    return orig_DevAddItem(a1, a2, a3, a4, a5, a6, a7, a8);
}

/* the labels for a context, in the order the menu lists them (FUN_140335dc8:
 * every world's entries whose context matches) */
static int dev_labels(uint64_t ctx) {
    int n = 0;
    uint8_t *db = *(uint8_t **)(g_game_base + 0x042BB880);
    if (!rd_ok(db, 0x40)) return 0;
    void *lock[2] = { 0, 0 };
    ((void (*)(void *, void *))(g_game_base + 0x008AA3B0))(lock, db + 0x30);
    uint8_t **arr = *(uint8_t ***)(db + 0x18);
    unsigned nw = *(uint32_t *)(db + 0x20) & 0x3fff;
    for (unsigned w = 0; w < nw && rd_ok(arr + w, 8); w++) {
        uint8_t *wo = arr[w];
        if (!rd_ok(wo, 0xa0)) continue;
        uint8_t *ents = *(uint8_t **)(wo + 0x90);
        unsigned ne = *(uint32_t *)(wo + 0x98);
        for (unsigned e = 0; e < ne && e < 1024 && n < 128; e++) {
            uint8_t *en = ents + e * 0x58;
            if (!rd_ok(en, 0x58)) break;
            if (*(uint64_t *)(en + 0x20) != ctx) continue;
            char name[32];
            size_t k = 0;
            while (k < 0x1b && en[k] >= 0x20 && en[k] < 0x7f) { name[k] = (char)en[k]; k++; }
            name[k] = 0;
            if (name[0]) loc_label(name, g_dev_lab[n], sizeof(g_dev_lab[n]));
            else g_dev_lab[n][0] = 0;
            n++;
        }
    }
    ((void (*)(void *))(g_game_base + 0x008AA3F8))(lock);
    return n;
}

static void hook_DevLoc(void *menu) {
    if (g_devnames && rd_ok(menu, 0x6a8)) {
        g_dev_n = dev_labels(*(uint64_t *)((uint8_t *)menu + 0x620));
        g_dev_k = 0;
        g_dev_tid = GetCurrentThreadId();
        g_dev_widget = *(uint8_t **)((uint8_t *)menu + 0x598);
    }
    orig_DevLoc(menu);
    g_dev_widget = NULL;
    if (rd_ok(menu, 0x6a8)) { g_devmenu = (uint8_t *)menu; g_devmenu_vt = *(void **)menu; }
}

/* ---- FHU rows on the DEV CHEATS page (UIDeveloperMainPage) -----------------
 * The page's init (vtable 0x143459340 slot 23 = FUN_141c4351c, only reached
 * through the vtable) fills its list page+0x580 ("MenuMainList") with buttons.
 * We add rows after it, built like SESSION OPTIONS builds its rows
 * (FUN_141c46f6c): widget = FUN_1411a3994(kind: 2 choice, 3 on/off,
 * 6 header); callback = delegate FUN_140726068(tmp, page, &{fn, 0}) copied to
 * widget+0xf68 (0x28 bytes), called as fn(page, widget); choice items
 * FUN_1411a5474(w, &str, 0), index w+0xb48 (+ notify *(w+0xb40) vtable[1]);
 * on/off state FUN_1411a3740(w, float), read back FUN_140f98728(w+0xa80);
 * FUN_1411b7d68(list, w) adds it; label w+0x8b0 (string assign FUN_14030d258,
 * notify *(w+0x8a8) vtable[1]). The callbacks only queue fh_ commands, so a
 * row does exactly what the console command does. */
static char g_ui_presets[24][64];
static int g_ui_npresets;

static void ui_str(void **s, const char *t) { *s = NULL; ((void (*)(void **, const char *))(g_game_base + 0x0030033C))(s, t); }
static void ui_unstr(void **s) {
    if (*s) ((void (*)(void **, void **, void *, void *))(g_game_base + 0x002FF2CC))(s, s, g_game_base + 0x042BBC76, g_game_base + 0x042BBC77);
}
static void ui_notify(void *obj) { void **o = (void **)obj; if (rd_ok(*o, 0x10)) ((void (*)(void *))(((void **)*o)[1]))(o); }

static uint8_t *ui_new(int kind, void *page, void *fn) {
    uint8_t *w = ((uint8_t *(*)(int))(g_game_base + 0x011A3994))(kind);
    if (!w) return NULL;
    if (fn) {
        struct { void *fn; uint32_t a, pad; } d = { fn, 0, 0 };
        uint8_t tmp[0x40];
        uint8_t *r = ((uint8_t *(*)(void *, void *, void *))(g_game_base + 0x00726068))(tmp, page, &d);
        memcpy(w + 0xf68, r + 8, 0x28);
    }
    return w;
}

static void ui_attach(void *list, uint8_t *w, const char *label) {
    ((void (*)(void *, void *))(g_game_base + 0x011B7D68))(list, w);
    void *s;
    ui_str(&s, label);
    ((void (*)(void *, void **))(g_game_base + 0x0030D258))(w + 0x8b0, &s);
    ui_notify(w + 0x8a8);
    ui_unstr(&s);
}

static void ui_choice_item(uint8_t *w, const char *text) {
    void *s;
    ui_str(&s, text);
    ((void (*)(void *, void **, uint64_t))(g_game_base + 0x011A5474))(w, &s, 0);
    ui_unstr(&s);
}

static void ui_choice_index(uint8_t *w, int idx) {
    if (*(int *)(w + 0xb48) != idx) { *(int *)(w + 0xb48) = idx; ui_notify(w + 0xb40); }
}

static int ui_toggle_value(uint8_t *w) {
    float v = ((float (*)(void *))(g_game_base + 0x00F98728))(w + 0xa80);
    return v > 0.5f || v < -0.5f;
}

/* the game calls a row's callback twice per change: act only on a new value */
static int g_ui_last_preset, g_ui_last_afk, g_ui_last_devnames;

static void ui_cb_preset(void *page, uint8_t *w) {
    (void)page;
    int i = *(int *)(w + 0xb48);
    if (i == g_ui_last_preset) return;
    g_ui_last_preset = i;
    char cmd[96];
    if (i <= 0) snprintf(cmd, sizeof(cmd), "fh_mods clear");
    else if (i <= g_ui_npresets) snprintf(cmd, sizeof(cmd), "fh_mods load %s", g_ui_presets[i - 1]);
    else return;
    game_console(cmd);
}
static void ui_cb_afk(void *page, uint8_t *w) {
    (void)page;
    int v = ui_toggle_value(w);
    if (v == g_ui_last_afk) return;
    g_ui_last_afk = v;
    game_console(v ? "fh_afkkick 1" : "fh_afkkick 0");
}
static void ui_cb_devnames(void *page, uint8_t *w) {
    (void)page;
    int v = ui_toggle_value(w);
    if (v == g_ui_last_devnames) return;
    g_ui_last_devnames = v;
    game_console(v ? "fh_devnames 1" : "fh_devnames 0");
}

static void hook_DevMainInit(void *page) {
    orig_DevMainInit(page);
    uint8_t *p = (uint8_t *)page;
    void *list = rd_ok(p + 0x580, 8) ? *(void **)(p + 0x580) : NULL;
    if (!list) return;
    /* presets from FHUnchained\mod_presets */
    g_ui_npresets = 0;
    char dir[MAX_PATH], pat[MAX_PATH];
    mod_file(dir, "mod_presets");
    snprintf(pat, sizeof(pat), "%s\\*.json", dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (g_ui_npresets >= 24) break;
            snprintf(g_ui_presets[g_ui_npresets], sizeof(g_ui_presets[0]), "%s", fd.cFileName);
            char *dot = strrchr(g_ui_presets[g_ui_npresets], '.');
            if (dot) *dot = 0;
            g_ui_npresets++;
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    g_ui_last_preset = 0;
    g_ui_last_afk = g_afk_kick ? 1 : 0;
    g_ui_last_devnames = g_devnames ? 1 : 0;
    uint8_t *w = ui_new(6, page, NULL);
    if (w) ui_attach(list, w, "FOR HONOR: UNCHAINED");
    if ((w = ui_new(2, page, (void *)ui_cb_preset))) {
        ui_choice_item(w, "None");
        for (int i = 0; i < g_ui_npresets; i++) ui_choice_item(w, g_ui_presets[i]);
        ui_choice_index(w, 0);
        ui_attach(list, w, "Modifier preset");
    }
    if ((w = ui_new(3, page, (void *)ui_cb_afk))) {
        ((void (*)(void *, float))(g_game_base + 0x011A3740))(w, g_afk_kick ? 1.0f : 0.0f);
        ui_attach(list, w, "AFK kick");
    }
    if ((w = ui_new(3, page, (void *)ui_cb_devnames))) {
        ((void (*)(void *, float))(g_game_base + 0x011A3740))(w, g_devnames ? 1.0f : 0.0f);
        ui_attach(list, w, "Readable location names");
    }
    conlog("~ ui: FHU rows added to DEV CHEATS (%d preset(s))", g_ui_npresets);
}

/* rebuild the open menu's location list (goes back to the first location) */
static int dev_refresh(void) {
    uint8_t *m = g_devmenu;
    if (!m || !rd_ok(m, 0x6a8) || *(void **)m != g_devmenu_vt) return 0;
    hook_DevLoc(m);
    return 1;
}

/* internal name of a location id in a context (world database, under its lock) */
static int loc_name(uint64_t ctx, uint64_t id, char *out, size_t n) {
    out[0] = 0;
    uint8_t *db = *(uint8_t **)(g_game_base + 0x042BB880);
    if (!rd_ok(db, 0x40)) return 0;
    void *lock[2] = { 0, 0 };
    ((void (*)(void *, void *))(g_game_base + 0x008AA3B0))(lock, db + 0x30);
    uint8_t **arr = *(uint8_t ***)(db + 0x18);
    unsigned nw = *(uint32_t *)(db + 0x20) & 0x3fff;
    for (unsigned w = 0; w < nw && !out[0] && rd_ok(arr + w, 8); w++) {
        uint8_t *wo = arr[w];
        if (!rd_ok(wo, 0xa0)) continue;
        uint8_t *ents = *(uint8_t **)(wo + 0x90);
        unsigned ne = *(uint32_t *)(wo + 0x98);
        for (unsigned e = 0; e < ne && e < 1024; e++) {
            uint8_t *en = ents + e * 0x58;
            if (!rd_ok(en, 0x58)) break;
            if (*(uint64_t *)(en + 0x28) != id || *(uint64_t *)(en + 0x20) != ctx) continue;
            size_t k = 0;
            while (k < 0x1b && k + 1 < n && en[k] >= 0x20 && en[k] < 0x7f) { out[k] = (char)en[k]; k++; }
            out[k] = 0;
            break;
        }
    }
    ((void (*)(void *))(g_game_base + 0x008AA3F8))(lock);
    return out[0] != 0;
}

static int has_word(const char *s, const char *w) {
    for (const char *p = s; (p = strstr(p, w)); p++) return 1;
    return 0;
}

/* readable label from the internal name */
static void loc_label(const char *n, char *out, size_t sz) {
    char low[64];
    size_t i;
    for (i = 0; n[i] && i + 1 < sizeof(low); i++) low[i] = (char)tolower((unsigned char)n[i]);
    low[i] = 0;
    out[0] = 0;
    if (isdigit((unsigned char)n[0]) && isdigit((unsigned char)n[1]) && !strncmp(n + 2, "_M_", 3)) {
        const char *f = n[5] == 'K' ? "Knights" : n[5] == 'V' ? "Vikings" : n[5] == 'S' ? "Samurai" : "?";
        snprintf(out, sz, "story mission (%s %c%c)", f, n[6], n[7]);
        return;
    }
    if (has_word(low, "worldmap")) { snprintf(out, sz, "war map (menu background)"); return; }
    if (has_word(low, "event") || has_word(low, "gme") || !strcmp(low, "burnt")) {
        /* Event_GMES28TU1_Winter, EventS32_TU2_Mongolian, Event_GMES15TU2_A1, ... */
        char buf[64], words[64] = "", look[8] = "", week[8] = "";
        int season = 0, update = 0;
        snprintf(buf, sizeof(buf), "%s", n);
        for (char *t = strtok(buf, "_"); t; t = strtok(NULL, "_")) {
            char *q = t;
            if (!strncmp(q, "Event", 5)) q += 5;
            if (!strncmp(q, "GMES", 4)) q += 4;
            else if (!strncmp(q, "GME", 3)) q += 3;
            if (*q == 'S' && isdigit((unsigned char)q[1])) q++;
            if (isdigit((unsigned char)*q) && q != t) { season = atoi(q); while (isdigit((unsigned char)*q)) q++; }
            if (!strncmp(q, "TU", 2) && isdigit((unsigned char)q[2])) { update = atoi(q + 2); continue; }
            if (*q == 'W' && isdigit((unsigned char)q[1])) {
                snprintf(week, sizeof(week), "%s", q + 1);
                for (char *c = week; *c; c++) if (*c == 'W') *c = '-';
                continue;
            }
            if (!*q) continue;
            if (q[0] >= 'A' && q[0] <= 'C' && (!q[1] || isdigit((unsigned char)q[1]) || (q[0] == 'A' && q[1] == 'C' && !q[2]))) { snprintf(look, sizeof(look), "%s", q); continue; }
            if (!strcmp(q, "Location")) continue;
            size_t wl = strlen(words);
            snprintf(words + wl, sizeof(words) - wl, "%s%s", wl ? " " : "", q);
        }
        char parts[64] = "";
        size_t k = 0;
        if (season) k += snprintf(parts + k, sizeof(parts) - k, "season %d", season);
        if (update) k += snprintf(parts + k, sizeof(parts) - k, "%supdate %d", k ? ", " : "", update);
        if (week[0]) k += snprintf(parts + k, sizeof(parts) - k, "%sweek %s", k ? ", " : "", week);
        if (look[0]) k += snprintf(parts + k, sizeof(parts) - k, "%slook %s", k ? ", " : "", look);
        snprintf(out, sz, "event%s%s%s%s%s", words[0] ? ": " : "", words, parts[0] ? " (" : "", parts, parts[0] ? ")" : "");
        return;
    }
    const char *land = has_word(low, "ashfeld") ? "Ashfeld (Knights' lands)" : has_word(low, "valkenheim") ? "Valkenheim (Vikings' lands)"
                     : has_word(low, "myre") ? "Myre (Samurai lands)" : NULL;
    char var[2] = { 0, 0 };
    size_t L = strlen(n);
    if (L >= 2 && (n[L - 2] == '_' || n[L - 2] == ' ') && isupper((unsigned char)n[L - 1])) var[0] = n[L - 1];
    else if (L >= 9 && !strncmp(n, "Location", 8) && isupper((unsigned char)n[L - 1])) var[0] = n[L - 1];
    int dom = has_word(low, "dom");
    if (land) snprintf(out, sz, "%s%s%s%s", land, var[0] ? ", look " : "", var, dom ? ", Dominion version" : "");
    else if (!strncmp(low, "location", 8)) snprintf(out, sz, "standard look%s%s", var[0] ? " " : "", var);
    else {                                          /* [Jorogumo_Origins_Location], A02_VikingArena */
        char c[64];
        size_t k = 0;
        for (const char *q = n; *q && k + 1 < sizeof(c); q++)
            if (*q != '[' && *q != ']') c[k++] = *q == '_' ? ' ' : *q;
        c[k] = 0;
        snprintf(out, sz, "%s", c);
    }
}

static void cmd_location(void *console, char *msg, size_t msz) {
    uint8_t *m = g_devmenu;
    if (!m || !rd_ok(m, 0x6a8) || *(void **)m != g_devmenu_vt) {
        console_print(console, "Open DEV CHEATS > CUSTOM MATCH > CREATE MATCH first and change World Context.");
        return;
    }
    uint64_t ctx = *(uint64_t *)(m + 0x620);
    uint64_t *ids = *(uint64_t **)(m + 0x698);
    unsigned n = *(uint32_t *)(m + 0x6a0) & 0x3fff;
    uint8_t *wd = *(uint8_t **)(m + 0x598);
    unsigned sel = rd_ok(wd, 0xb50) ? *(uint32_t *)(wd + 0xb48) : 0xffffffff;
    if (!n || !rd_ok(ids, (size_t)n * 8)) { console_print(console, "This World Context has no locations."); return; }
    snprintf(msg, msz, "World Locations (%u, > = selected):", n);
    console_print(console, msg);
    for (unsigned i = 0; i < n && i < 64; i++) {
        char name[64], label[96];
        if (!loc_name(ctx, ids[i], name, sizeof(name))) snprintf(name, sizeof(name), "?");
        loc_label(name, label, sizeof(label));
        snprintf(msg, msz, "%s%2u. %s   (%s)", i == sel ? "> " : "  ", i + 1, label, name);
        console_print(console, msg);
    }
}

/* a line for the console; one wider than a 1280 window shows goes on in the next line, a bit further in */
#define CON_COLS 110
static void console_print(void *console, const char *text) {
    if (!console) console = g_console_obj;
    if (!console || !text) return;
    char b[CON_COLS + 8];
    const char *in = "";
    for (;;) {
        size_t room = CON_COLS - strlen(in), n = strcspn(text, "\n");
        int line = text[n] == '\n';              /* a new line of the text itself: not further in */
        if (n > room) {
            line = 0;
            for (n = room; n > room / 2 && text[n] != ' '; n--) {}
            if (text[n] != ' ') n = room;
            while (n < strlen(text) && ((unsigned char)text[n] & 0xC0) == 0x80) n--;       /* not inside a UTF-8 letter */
        }
        snprintf(b, sizeof(b), "%s%.*s", in, (int)n, text);
        ((void (*)(void *, const char *))(g_game_base + 0x006CFEC0))(console, b);
        text += n;
        if (line) { text++; in = ""; } else { while (*text == ' ') text++; in = "    "; }
        if (!*text) return;
    }
}

/* Whole file as a malloc'd string, or NULL. */
static char *read_text(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *t = n >= 0 ? malloc((size_t)n + 1) : NULL;
    if (t && fread(t, 1, (size_t)n, f) != (size_t)n) { free(t); t = NULL; }
    fclose(f);
    if (t) t[n] = 0;
    return t;
}

/* Custom arcade quest text and bot level (custom_arcade\<name>.json
 * "custom": {"title", "story", "story2", "botLevel"}).
 * UI text comes from the localization lookup FUN_1406fe518(mgr, textId,
 * &wideString, 0, 0). The quest card shows its base weekly's title and two
 * story lines; custom-text quests use the "Weekly 33 Infiltration" base, whose
 * English texts are recognised below to learn their ids, and while such a
 * quest is loaded those ids return the custom text (a new game wide string
 * from FUN_1406ad6f8(&slot, wchar*), the old one freed). */
/* The base's 4 chapters have a title and a description each (chapter
 * loading screen); custom keys ch1..ch4 / ch1text..ch4text. Titles are short
 * common words, so they must match exactly (g_txt_exact). */
enum { TXT_TITLE, TXT_STORY, TXT_STORY2, TXT_CH1, TXT_CH4 = TXT_CH1 + 3, TXT_CH1D, TXT_CH4D = TXT_CH1D + 3, TXT_COUNT };
static const wchar_t *const g_txt_match[TXT_COUNT] = {
    L"From a Warden", L"received a letter from an old friend", L"mission right up your alley",
    L"Infiltration", L"In the War Chamber", L"The Midgard Serpent", L"The Curse",
    L"to win without peril", L"The Vikings call it the Hamarr of Ragnarok",
    L"you'll reach the Midgard Circle", L"my intel told me the weapon may be under some spell",
};
static const char g_txt_exact[TXT_COUNT] = { 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0 };
static uint32_t g_txt_id[TXT_COUNT];
static wchar_t *g_txt_custom[TXT_COUNT];

typedef char (*pfn_LocText)(void *mgr, uint32_t id, uint8_t **out, uint64_t a4, uint64_t a5);
static pfn_LocText orig_LocText;

static char hook_LocText(void *mgr, uint32_t id, uint8_t **out, uint64_t a4, uint64_t a5) {
    char ok = orig_LocText(mgr, id, out, a4, a5);
    if (!ok || !out) return ok;
    int known = 0;   /* an id already taken by another text (story and story2 phrases share one string) */
    for (int i = 0; i < TXT_COUNT; i++) known |= g_txt_id[i] == id;
    for (int i = 0; i < TXT_COUNT; i++) {
        if (!g_txt_id[i] && !known && rd_ok(*out, 0x10) && *(uint32_t *)*out < 2000 &&
            (g_txt_exact[i] ? !wcscmp((const wchar_t *)(*out + 0xc), g_txt_match[i]) &&
                                  g_txt_id[TXT_TITLE] && id - g_txt_id[TXT_TITLE] + 64u < 128u   /* near the card text */
                            : wcsstr((const wchar_t *)(*out + 0xc), g_txt_match[i]) != NULL)) {
            g_txt_id[i] = id;
            known = 1;
            conlog("~ arcade: text %d (%s) is localized string %u", i, i < TXT_CH1 ? "card" : i < TXT_CH1D ? "chapter title" : "chapter text", id);
        }
        if (id == g_txt_id[i] && g_custom_active && g_txt_custom[i]) {
            if (*out) ((void (*)(uint8_t **, uint8_t **, void *, void *))(g_game_base + 0x002FF2CC))(
                out, out, g_game_base + 0x042BBC76, g_game_base + 0x042BBC77);
            *out = NULL;
            ((void (*)(uint8_t **, const wchar_t *))(g_game_base + 0x006AD6F8))(out, g_txt_custom[i]);
        }
    }
    return ok;
}

/* Value of the JSON string member "key" inside text (first match), unescaped
 * to UTF-16 (malloc'd), or NULL. */
static wchar_t *json_wstr(const char *text, const char *key) {
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(text, pat);
    if (!p) return NULL;
    p += strlen(pat);
    while (*p == ' ' || *p == ':' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p != '"') return NULL;
    p++;
    char *buf = malloc(strlen(p) + 1);
    size_t n = 0;
    if (!buf) return NULL;
    for (; *p && *p != '"'; p++) {
        if (*p != '\\' || !p[1]) { buf[n++] = *p; continue; }
        p++;
        switch (*p) {
        case 'n': buf[n++] = '\n'; break;
        case 't': buf[n++] = '\t'; break;
        case 'u': {
            unsigned cp = 0;
            if (sscanf(p + 1, "%4x", &cp) == 1) {
                p += 4;
                if (cp < 0x80) buf[n++] = (char)cp;
                else if (cp < 0x800) { buf[n++] = (char)(0xC0 | cp >> 6); buf[n++] = (char)(0x80 | (cp & 0x3F)); }
                else { buf[n++] = (char)(0xE0 | cp >> 12); buf[n++] = (char)(0x80 | (cp >> 6 & 0x3F)); buf[n++] = (char)(0x80 | (cp & 0x3F)); }
            }
            break;
        }
        default: buf[n++] = *p; break;
        }
    }
    buf[n] = 0;
    int wn = MultiByteToWideChar(CP_UTF8, 0, buf, -1, NULL, 0);
    wchar_t *w = wn > 0 ? malloc((size_t)wn * sizeof(wchar_t)) : NULL;
    if (w) MultiByteToWideChar(CP_UTF8, 0, buf, -1, w, wn);
    free(buf);
    return w;
}

static void custom_text_set(const char *file) {
    static const char *const keys[TXT_COUNT] = { "title", "story", "story2", "ch1", "ch2", "ch3", "ch4",
                                                 "ch1text", "ch2text", "ch3text", "ch4text" };
    const char *c = file ? strstr(file, "\"custom\"") : NULL;
    for (int i = 0; i < TXT_COUNT; i++) {
        free(g_txt_custom[i]);
        g_txt_custom[i] = c ? json_wstr(c, keys[i]) : NULL;
        /* An empty custom string would show the base text; use a space.
         * Chapter keys are only written when set (missing = base text). */
        if (g_txt_custom[i] && !g_txt_custom[i][0]) { free(g_txt_custom[i]); g_txt_custom[i] = _wcsdup(L" "); }
    }
    /* The base card has one story string holding both paragraphs: show
     * story and story2 together in it. */
    if (g_txt_custom[TXT_STORY2] && wcscmp(g_txt_custom[TXT_STORY2], L" ")) {
        const wchar_t *a = g_txt_custom[TXT_STORY] ? g_txt_custom[TXT_STORY] : L"";
        size_t n = wcslen(a) + wcslen(g_txt_custom[TXT_STORY2]) + 4;
        wchar_t *both = malloc(n * sizeof(wchar_t));
        if (both) {
            both[0] = 0;
            if (*a && wcscmp(a, L" ")) { wcscat(both, a); wcscat(both, L"\n\n"); }
            wcscat(both, g_txt_custom[TXT_STORY2]);
            free(g_txt_custom[TXT_STORY]);
            g_txt_custom[TXT_STORY] = both;
        }
    }
    const char *b = c ? strstr(c, "\"botLevel\"") : NULL;
    g_custom_botlevel = 0;
    if (b && sscanf(strchr(b, ':') ? strchr(b, ':') + 1 : "", "%d", &g_custom_botlevel) != 1) g_custom_botlevel = 0;
    if (g_custom_botlevel < 0 || g_custom_botlevel > 4) g_custom_botlevel = 0;
    wchar_t *more = c ? json_wstr(c, "more") : NULL;            /* more than 4 modifiers for one fighter: arcmods.c */
    size_t mn = more ? wcslen(more) : 0;
    char *mt = mn ? malloc(mn + 1) : NULL;
    if (mt) { for (size_t i = 0; i <= mn; i++) mt[i] = (char)more[i]; }
    arcm_file(mt);
    free(mt); free(more);
    InterlockedExchange(&g_custom_active, file != NULL);
}

/* fh_arcade <name|off>: custom arcade quests on the Weekly card, live. The
 * card shows the Scheduled adventure listed in the arcade state, i.e. the
 * last id of the state line in arcade_adventures.json. Its inventory item
 * (map inv+0x40, FUN_1409338ec(map, 16-byte id from FUN_14078868c)) is
 * reloaded in place with BazaarInventoryItem::FromJson FUN_1409589a8(item,
 * json, catalog cache+0x38), which replaces the encounter list; the JSON is
 * parsed with FUN_1409fef0c({begin, end}). The quest file
 * custom_arcade\<name>.json (from OfflineTool's Arcade tab) is an item
 * object whose "id" is replaced with the weekly item's; "off" reloads the
 * original weekly line. Returns a message for the console. */
static void arcade_custom_load(const char *name, char *msg, size_t n) {
    char path[MAX_PATH];
    uint8_t *cache = *(uint8_t **)(g_game_base + 0x0462D760);
    uint8_t *inv = cache && g_inv_svc ? ((uint8_t *(*)(void *, uint32_t))(g_game_base + 0x009612EC))(cache, g_inv_user) : NULL;
    if (!inv) { snprintf(msg, n, "Arcade: the inventory isn't loaded yet"); return; }
    inventory_save_path(path, sizeof(path), "..\\arcade_adventures.json");
    char *gen = read_text(path);
    char *state = gen ? strstr(gen, "\"adventures\":[") : NULL;
    char *end = state ? strchr(state, ']') : NULL;
    char weekly[40] = "";
    if (end && end - state > 20 && end[-1] == '"') {
        char *q = end - 2;
        while (q > state && *q != '"') q--;
        snprintf(weekly, sizeof(weekly), "%.*s", (int)(end - 1 - (q + 1)), q + 1);
    }
    if (!weekly[0]) { free(gen); snprintf(msg, n, "Arcade: no weekly quest found in arcade_adventures.json"); return; }
    char *text = NULL;
    if (!_stricmp(name, "off")) {
        char key[64];
        snprintf(key, sizeof(key), "{\"id\":\"%s\"", weekly);
        char *line = strstr(gen, key);
        char *eol = line ? strchr(line, '\n') : NULL;
        if (line) text = _strdup(line);
        if (text && eol) text[eol - line] = 0;
    } else {
        char rel[MAX_PATH];
        snprintf(rel, sizeof(rel), "..\\custom_arcade\\%s.json", name);
        inventory_save_path(path, sizeof(path), rel);
        char *file = read_text(path);
        char *id = file ? strstr(file, "\"id\"") : NULL;
        char *v1 = id ? strchr(id + 4, '"') : NULL;
        char *v2 = v1 ? strchr(v1 + 1, '"') : NULL;
        if (v2) {
            size_t head = (size_t)(v1 + 1 - file);
            text = malloc(strlen(file) + 64);
            if (text) {
                memcpy(text, file, head);
                strcpy(text + head, weekly);
                strcat(text, v2);
            }
        }
        free(file);
        if (!text) {
            free(gen);
            snprintf(msg, n, "Arcade: couldn't read custom_arcade\\%s.json", name);
            return;
        }
    }
    free(gen);
    if (!text) { snprintf(msg, n, "Arcade: the weekly quest line is missing"); return; }
    uint8_t key16[32] = { 0 };
    ((void *(*)(void *, const char *))(g_game_base + 0x0078868C))(key16, weekly);
    uint8_t *map = inv + 0x40;
    uint8_t *node = ((uint8_t *(*)(void *, void *))(g_game_base + 0x009338EC))(map, key16);
    uint8_t *item = node && node != map && rd_ok(node, 0x38) ? *(uint8_t **)(node + 0x30) : NULL;
    uint64_t vec[2] = { (uint64_t)(uintptr_t)text, (uint64_t)(uintptr_t)(text + strlen(text)) };
    uint8_t *json = item ? ((uint8_t *(*)(uint64_t *))(g_game_base + 0x009FEF0C))(vec) : NULL;
    char ok = json && rd_ok(json, 0xd8) && json[0xd2]
                  ? ((char (*)(void *, void *, void *))(g_game_base + 0x009589A8))(item, json, cache + 0x38) : 0;
    /* text and the parsed node stay allocated (small, once per command). */
    custom_text_set(ok && _stricmp(name, "off") ? text : NULL);
    conlog("~ arcade: fh_arcade %s -> weekly %s item %p json %p ok %d, bot level %d", name, weekly, item, json, ok,
           g_custom_botlevel);
    if (ok) snprintf(g_arcade_cur, sizeof(g_arcade_cur), "%s", _stricmp(name, "off") ? name : "");
    if (!item) snprintf(msg, n, "Arcade: the weekly quest isn't in the inventory");
    else if (!ok) snprintf(msg, n, "Arcade: the quest file could not be loaded (check its JSON)");
    else if (!_stricmp(name, "off")) snprintf(msg, n, "Arcade: the Weekly card is back to the real weekly quest");
    else snprintf(msg, n, "Arcade: custom quest '%s' is on the Weekly card", name);
}

/* Matches the command word exactly ("fh_arcade" does not match
 * "fh_arcadecoop"); returns the argument text (spaces skipped) or NULL. */
static const char *fh_word(const char *line, const char *name) {
    size_t n = strlen(name);
    if (_strnicmp(line, name, n) || (line[n] && line[n] != ' ' && line[n] != '\t')) return NULL;
    const char *a = line + n;
    while (*a == ' ' || *a == '\t') a++;
    return a;
}

/* Argument "0"/"1" (also off/on): 0/1, -1 = none given, -2 = invalid. */
static int fh_bool_arg(const char *a) {
    char w[16] = "";
    if (sscanf(a, "%15s", w) != 1) return -1;
    if (fh_is_on(w)) return 1;
    if (fh_is_off(w)) return 0;
    return -2;
}

/* Whole-number argument in [lo, hi]: value, -1 = none, -2 = invalid. */
static int fh_int_arg(const char *a, int lo, int hi) {
    char w[16] = "", *end;
    if (sscanf(a, "%15s", w) != 1) return -1;
    long v = strtol(w, &end, 10);
    return (*end || v < lo || v > hi) ? -2 : (int)v;
}

static void fh_show_maxplayers(void *console, char *msg, size_t n) {
    if (g_set_maxplayers) snprintf(msg, n, "fh_maxplayers %d (players per team from the next match)", g_set_maxplayers);
    else snprintf(msg, n, "fh_maxplayers 0 (game default)");
    console_print(console, msg);
}

static void fh_show_teamsize(void *console, char *msg, size_t n) {
    int k = snprintf(msg, n, "fh_teamsize:"), any = 0;
    for (int t = 1; t <= 4 && k < (int)n - 40; t++) if (g_set_teamsize[t]) k += snprintf(msg + k, n - k, "%s team %d = %d", any++ ? "," : "", t, g_set_teamsize[t]);
    snprintf(msg + k, n - k, any ? " (from the next match)" : " not set");
    console_print(console, msg);
}

static void fh_show_maxvoices(void *console, char *msg, size_t n) {
    int w = voices_wanted(), now = *(uint16_t *)(g_game_base + 0x0474B3A8);
    if (g_set_voices > 0) snprintf(msg, n, "fh_maxvoices %d (now %d)", g_set_voices, now);
    else if (g_set_voices == 0) snprintf(msg, n, "fh_maxvoices 0 (normal, now %d)", now);
    else snprintf(msg, n, "fh_maxvoices auto (now %d)", now);
    (void)w;
    console_print(console, msg);
}

static void fh_show_startdelay(void *console, char *msg, size_t n) {
    if (g_set_startdelay) snprintf(msg, n, "fh_startdelay %d", g_set_startdelay);
    else snprintf(msg, n, "fh_startdelay 0 (off)");
    console_print(console, msg);
}

static void fh_show_arcadecoop(void *console, char *msg, size_t n) {
    snprintf(msg, n, "fh_arcadecoop %d (%s)", g_arcade_coop,
             g_arcade_coop ? "on: friends join with CUSTOM MATCH > JOIN MATCH" : "off");
    console_print(console, msg);
}

static void fh_show_storycoop(void *console, char *msg, size_t n) {
    snprintf(msg, n, "fh_storycoop %d (%s)", g_story_coop,
             g_story_coop == 1 ? "on: a friend joins with CUSTOM MATCH > JOIN MATCH" :
             g_story_coop == 2 ? "test mode" : "off");
    console_print(console, msg);
}

static void fh_show_afkkick(void *console, char *msg, size_t n) {
    snprintf(msg, n, "fh_afkkick %d (%s)", g_afk_kick,
             g_afk_kick ? "on" : "off");
    console_print(console, msg);
}

/* ---- Offline gear: fh_gear, Change Look, live updates ---------------------
 * FHUnchained\gear.ini is the source of truth; OfflineTool.exe --gen-gear turns it
 * into gear_items.json (+ gear_heroes.txt: index|internal|name|progression
 * id|on, + gear_report.txt). fh_gear and Change Look edit gear.ini, run the
 * generator, then push the hero's items through the game's own "server
 * partial update" (OsdkBazaarService FUN_140a01ac4(svc, items, 0, 0):
 * clones + applies them with FUN_14095d334 and notifies the screens), and
 * reload the loadouts (FUN_14110d9fc). Pieces a hero no longer has are only
 * removed at the next start. */
struct gear_hero { int idx; char internal[40]; char name[32]; char prog[40]; int on; };
static struct gear_hero g_gear_heroes[64];
static int g_gear_nheroes;
static volatile uint64_t g_gear_cur_hash; /* hero of the last gear screen (FetchHeroGear) */

static int gear_load_heroes(void) {
    char path[MAX_PATH], line[256];
    inventory_save_path(path, sizeof(path), "..\\gear_heroes.txt");
    FILE *f = fopen(path, "r");
    g_gear_nheroes = 0;
    if (!f) return 0;
    while (g_gear_nheroes < 64 && fgets(line, sizeof(line), f)) {
        struct gear_hero *h = &g_gear_heroes[g_gear_nheroes];
        memset(h, 0, sizeof(*h));
        if (sscanf(line, "%d|%39[^|]|%31[^|]|%39[^|]|%d", &h->idx, h->internal, h->name, h->prog, &h->on) == 5)
            g_gear_nheroes++;
        else if (sscanf(line, "%d|%39[^|]||%39[^|]|%d", &h->idx, h->internal, h->prog, &h->on) == 4)
            g_gear_nheroes++;
    }
    fclose(f);
    return g_gear_nheroes;
}

static struct gear_hero *gear_hero_by_name(const char *w) {
    for (int i = 0; i < g_gear_nheroes; i++)
        if (!_stricmp(w, g_gear_heroes[i].internal) || (g_gear_heroes[i].name[0] && !_stricmp(w, g_gear_heroes[i].name)))
            return &g_gear_heroes[i];
    return NULL;
}

/* Hero hash (as the menus pass it) -> hero: the catalog Estate_Progression
 * template of that hero (FUN_140925ed8(out, 5, 0x2b, hero, 0, 0), as
 * Progression_GetHeroProgressionValue does) is the hero's progression id. */
static struct gear_hero *gear_hero_by_hash(uint64_t hash) {
    if (!hash) return NULL;
    uint8_t uuid[64] = { 0 };
    ((void *(*)(void *, int, int, uint64_t, uint64_t, uint64_t))(g_game_base + 0x00925ED8))(uuid, 5, 0x2b, hash, 0, 0);
    const char *s = ((const char *(*)(void *))(g_game_base + 0x00788E78))(uuid);
    if (!rd_ok(s, 8)) return NULL;
    for (int i = 0; i < g_gear_nheroes; i++)
        if (g_gear_heroes[i].prog[0] && !_stricmp(s, g_gear_heroes[i].prog)) return &g_gear_heroes[i];
    return NULL;
}

/* Facade::Inventory_FetchHeroGear FUN_1409980c4(result, user, hero, out):
 * the gear screens ask for the shown hero's gear. */
typedef void *(*pfn_FetchHeroGear)(void *result, uint32_t user, uint64_t hero, void *out);
static pfn_FetchHeroGear orig_FetchHeroGear;
static volatile LONG g_fetchgear_logs;

static void *hook_FetchHeroGear(void *result, uint32_t user, uint64_t hero, void *out) {
    uint64_t h = hero;
    if (hero >> 32 && rd_ok((void *)(uintptr_t)hero, 8)) h = *(uint32_t *)(uintptr_t)hero;
    if (h != g_gear_cur_hash) {
        /* Tell OfflineTool.exe which hero's gear screen is open. */
        if (!g_gear_nheroes) gear_load_heroes();
        struct gear_hero *gh = gear_hero_by_hash(h);
        char path[MAX_PATH];
        inventory_save_path(path, sizeof(path), "..\\gear_current.txt");
        FILE *f = gh ? fopen(path, "w") : NULL;
        if (f) { fprintf(f, "%s\n", gh->internal); fclose(f); }
    }
    g_gear_cur_hash = h;
    if (InterlockedIncrement(&g_fetchgear_logs) <= 20)
        conlog("~ gear: screen asks for hero %llX (arg %llX, user %u)", (unsigned long long)h,
               (unsigned long long)hero, user);
    return orig_FetchHeroGear(result, user, hero, out);
}

static int gear_run_gen_flag(const char *flag, const char *hero);
static int gear_run_gen(const char *adopt) { return gear_run_gen_flag(adopt ? "--adopt" : NULL, adopt); }
static int gear_run_gen_flag(const char *flag, const char *adopt) {
    /* The generator is built into OfflineTool.exe (C#, .NET that ships with
     * Windows): no Python needed. It writes the report itself (--report). */
    char tool[MAX_PATH], report[MAX_PATH], cmd[2 * MAX_PATH + 96];
    inventory_save_path(tool, sizeof(tool), "..\\OfflineTool.exe");
    inventory_save_path(report, sizeof(report), "..\\gear_report.txt");
    if (flag && adopt) snprintf(cmd, sizeof(cmd), "\"%s\" --gen-gear %s %s --report \"%s\"", tool, flag, adopt, report);
    else snprintf(cmd, sizeof(cmd), "\"%s\" --gen-gear --report \"%s\"", tool, report);
    STARTUPINFOA si = { sizeof(si) };
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi;
    DWORD code = 1;
    if (GetFileAttributesA(tool) != INVALID_FILE_ATTRIBUTES &&
        CreateProcessA(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        if (WaitForSingleObject(pi.hProcess, 60000) == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    } else {
        code = 9009;   /* OfflineTool.exe missing */
    }
    conlog("~ gear: generator exit %lu", (unsigned long)code);
    gear_load_heroes();
    return (int)code;
}

/* Pushes the hero's lines of gear_items.json (its gear 0000b6e3-<idx>-* and
 * its progression item) into the live inventory. */
static int gear_live_apply(const struct gear_hero *h) {
    uint8_t *cache = *(uint8_t **)(g_game_base + 0x0462D760);
    if (!cache || !g_inv_svc) return 0;
    char path[MAX_PATH], prefix[32];
    inventory_save_path(path, sizeof(path), "..\\gear_items.json");
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *src = n > 0 ? malloc((size_t)n + 1) : NULL;
    uint8_t *s = n > 0 ? malloc(0xc + (size_t)n + 32) : NULL;
    if (!src || !s || fread(src, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(src); free(s); return 0; }
    fclose(f);
    src[n] = 0;
    snprintf(prefix, sizeof(prefix), "\"0000b6e3-%04x-", h->idx);
    char *out = (char *)s + 0xc;
    size_t len = (size_t)sprintf(out, "{\"result\":[");
    int items = 0;
    for (char *line = strtok(src, "\r\n"); line; line = strtok(NULL, "\r\n")) {
        if (*line != '{' || !(strstr(line, prefix) || (h->prog[0] && strstr(line, h->prog)))) continue;
        if (items++) out[len++] = ',';
        size_t l = strlen(line);
        memcpy(out + len, line, l);
        len += l;
        gear_note_ids(line);
    }
    /* gear_equip.json (loadouts equipping the generated pieces, from
     * --adopt) is NOT sent live: reloading the loadouts after a live change
     * crashes the gear screens (FUN_1411255b4 on a stale gear object). It is
     * applied at the next start, where the loadouts load normally. */
    memcpy(out + len, "]}", 3);
    len += 2;
    free(src);
    memset(s, 0, 0xc);
    *(uint32_t *)s = (uint32_t)len;
    uint8_t *reply = s;
    uint8_t *resp = ((uint8_t *(*)(uint8_t **, void *))(g_game_base + 0x00A413A8))(&reply, cache + 0x38);
    if (!rd_ok(resp, 0x40)) { conlog("~ gear: live update: items did not parse"); return 0; }
    ((void (*)(void *, void *, uint32_t, uint8_t))(g_game_base + 0x00A01AC4))(g_inv_svc, resp + 0x20, 0, 0);
    conlog("~ gear: live update: %d item(s) for %s", items, h->internal);
    return items;
}

/* Sends gear_equip.json (loadouts equipping the generated pieces) through
 * the server partial update and removes it. Called from the tick after the
 * Heroes menu closed. */
static int gear_equip_live(void) {
    uint8_t *cache = *(uint8_t **)(g_game_base + 0x0462D760);
    char path[MAX_PATH];
    inventory_save_path(path, sizeof(path), "..\\gear_equip.json");
    FILE *f = cache && g_inv_svc ? fopen(path, "rb") : NULL;
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *s = n > 0 ? malloc(0xc + (size_t)n + 32) : NULL;
    char *src = n > 0 ? malloc((size_t)n + 1) : NULL;
    if (!s || !src || fread(src, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(s); free(src); return 0; }
    fclose(f);
    src[n] = 0;
    char *out = (char *)s + 0xc;
    size_t len = (size_t)sprintf(out, "{\"result\":[");
    int items = 0;
    for (char *line = strtok(src, "\r\n"); line; line = strtok(NULL, "\r\n")) {
        if (*line != '{') continue;
        if (items++) out[len++] = ',';
        size_t l = strlen(line);
        memcpy(out + len, line, l);
        len += l;
    }
    memcpy(out + len, "]}", 3);
    len += 2;
    free(src);
    memset(s, 0, 0xc);
    *(uint32_t *)s = (uint32_t)len;
    uint8_t *reply = s;
    uint8_t *resp = ((uint8_t *(*)(uint8_t **, void *))(g_game_base + 0x00A413A8))(&reply, cache + 0x38);
    if (!rd_ok(resp, 0x40)) { conlog("~ gear: equip: loadouts did not parse (kept for the next start)"); return 0; }
    ((void (*)(void *, void *, uint32_t, uint8_t))(g_game_base + 0x00A01AC4))(g_inv_svc, resp + 0x20, 0, 0);
    DeleteFileA(path);
    conlog("~ gear: equip: %d loadout(s) now use the generated gear", items);
    return items;
}

/* Removes the hero's generated pieces from the live inventory the way a
 * server transaction does (BazaarInventory apply FUN_14095d334 with a
 * removed-id list, as FUN_1409618d0 does for dismantles), then dispatches
 * the change notification (FUN_140a01d80, as the partial update does). Run
 * after its loadouts dropped them (gear_equip_live). */
static int gear_remove_live(int idx) {
    uint8_t *cache = *(uint8_t **)(g_game_base + 0x0462D760);
    if (!cache || !g_inv_svc) return 0;
    uint8_t *inv = ((uint8_t *(*)(void *, uint32_t))(g_game_base + 0x009612EC))(cache, g_inv_user);
    if (!inv) return 0;
    uint64_t items[4] = { 0 }, removed[4] = { 0 }, other[4] = { 0 };
    ((void (*)(void *, int))(g_game_base + 0x0095C504))(items, 0);
    ((void (*)(void *, int))(g_game_base + 0x0070109C))(removed, 0);
    ((void (*)(void *, int))(g_game_base + 0x00A149D4))(other, 0);
    int n = 0;
    for (int k = 0; k < 6 * 30; k++) {
        char id[48];
        uint64_t uuid[2] = { 0, 0 };
        int s = k % 6, no = k / 6;
        if (no && (idx < 0 || idx >= 64 || no >= g_gear_most[idx][s])) continue;
        snprintf(id, sizeof(id), "0000b6e3-%04x-%04x-%04x-000000000000", idx, s, no);
        ((void *(*)(void *, const char *))(g_game_base + 0x0078868C))(uuid, id);
        if (!uuid[0] && !uuid[1]) continue;
        ((void (*)(void *, void *, uint64_t))(g_game_base + 0x005F155C))(removed, uuid, 0);
        n++;
    }
    uint8_t *notif = calloc(1, 0x400);
    if (!notif || !n) { free(notif); return 0; }
    ((void *(*)(void *))(g_game_base + 0x0095AFC8))(notif);
    ((void (*)(void *, void *, void *, void *, void *))(g_game_base + 0x0095D334))(inv, items, removed, other, notif);
    ((void (*)(void *, void *, uint32_t, uint32_t, uint8_t))(g_game_base + 0x00A01D80))(g_inv_svc, notif, 0, 0, 0);
    conlog("~ gear: removed %d generated piece(s) of hero %d", n, idx);
    return n;
}

/* Writes key=value into the hero's gear.ini section ([Name], or [internal]
 * when the hero has no known name, or [all]). value NULL deletes the key;
 * key NULL deletes the section. */
static void gear_ini_set(const struct gear_hero *h, const char *key, const char *value) {
    char path[MAX_PATH];
    inventory_save_path(path, sizeof(path), "gear.ini");
    const char *sec = !h ? "all" : h->name[0] ? h->name : h->internal;
    WritePrivateProfileStringA(sec, key, value, path);
}

/* Prints the generator's report lines for the hero (or all). */
static void gear_print_report(void *console, const struct gear_hero *h) {
    char path[MAX_PATH], line[256];
    inventory_save_path(path, sizeof(path), "..\\gear_report.txt");
    FILE *f = fopen(path, "r");
    if (!f) return;
    int in = 0, any = 0, more = 0;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] == ' ' && line[1] == ' ' && line[2] != ' ') {
            char w[48] = "";
            sscanf(line, "%47s", w);
            in = !h || !_stricmp(w, h->internal);
        } else if (line[0] != ' ') {
            in = 0;
            if (!h) console_print(console, line);
            continue;
        }
        if (in) {                                     /* helm.2 ...: only how many, there can be 180 lines */
            char w[24] = "";
            any = 1;
            if (!strncmp(line, "      ", 6) && sscanf(line, "%23s", w) == 1 && strchr(w, '.')) { more++; continue; }
            console_print(console, line + 2);
        }
    }
    fclose(f);
    if (more) { snprintf(line, sizeof(line), "    and %d more piece(s) to choose from (gear_report.txt has them all)", more); console_print(console, line); }
    if (h && !any) {
        char msg[160];
        snprintf(msg, sizeof(msg), "%s: fresh (no gear set). Example: fh_gear %s max", h->name[0] ? h->name : h->internal,
                 h->name[0] ? h->name : h->internal);
        console_print(console, msg);
    }
}

static const char *const gear_pieces[] = { "helm", "arms", "chest", "weapon1", "weapon2", "weapon3" };

/* After a change: regenerate, then update live (or say restart). */
static void gear_apply(void *console, const struct gear_hero *h, int removes) {
    char msg[200];
    /* First time this hero is switched on: keep its equipped looks and
     * equip the generated pieces (OfflineTool.exe --gen-gear --adopt). */
    int code = h && removes ? gear_run_gen_flag("--unequip", h->internal)
                            : gear_run_gen(h && !h->on && !removes ? h->internal : NULL);
    if (code == 9009) {
        console_print(console, "Saved, but not applied: OfflineTool.exe is missing from the mod folder.");
        return;
    }
    if (code) {
        console_print(console, "Saved, but not applied (why: gear_report.txt in the mod folder).");
        return;
    }
    gear_print_report(console, h);
    int live = 0;
    if (h) {
        struct gear_hero *fresh = gear_hero_by_name(h->internal);
        live = gear_live_apply(fresh ? fresh : h);
    } else {
        for (int i = 0; i < g_gear_nheroes; i++) live += gear_live_apply(&g_gear_heroes[i]) > 0;
    }
    char epath[MAX_PATH];
    inventory_save_path(epath, sizeof(epath), "..\\gear_equip.json");
    if (h && removes) {
        g_gear_remove_idx = h->idx;
        g_gear_equip_pending = 1;
        console_print(console, "Takes effect when you leave the Heroes menu.");
    } else if (GetFileAttributesA(epath) != INVALID_FILE_ATTRIBUTES) {
        g_gear_equip_pending = 1;
        console_print(console, "Equipped when you leave the Heroes menu.");
    }
    if (!live) snprintf(msg, sizeof(msg), "Saved. Applies after a restart.");
    else if (removes) snprintf(msg, sizeof(msg), "Applied.");
    else snprintf(msg, sizeof(msg), "Applied.");
    console_print(console, msg);
}

/* fh_gear [hero|all] [piece] <setting> <value>  |  max | off | reset | (show) */
static void fh_gear(void *console, const char *args) {
    char w[6][48] = { { 0 } }, msg[220];
    int n = sscanf(args, "%47s %47s %47s %47s %47s %47s", w[0], w[1], w[2], w[3], w[4], w[5]);
    if (n < 0) n = 0;
    if (!g_gear_nheroes && !gear_load_heroes()) gear_run_gen(NULL);
    int k = 0, all = 0;
    struct gear_hero *h = NULL;
    if (k < n && !_stricmp(w[k], "all")) { all = 1; k++; }
    else if (k < n && (h = gear_hero_by_name(w[k]))) k++;
    /* two-word names (Black Prior, Jiang Jun, Varangian Guard) */
    if (!all && !h && k + 1 < n) {
        char two[100];
        snprintf(two, sizeof(two), "%s %s", w[k], w[k + 1]);
        if ((h = gear_hero_by_name(two))) k += 2;
    }
    if (!_stricmp(w[k < n ? k : 0], "help")) {
        console_print(console, "fh_gear                  this hero's gear (the last gear screen you opened)");
        console_print(console, "fh_gear max [1,2,4]      everything max, with these perks");
        console_print(console, "fh_gear gearlevel 25-30  |  gearscore 150-180");
        console_print(console, "fh_gear perks 1,2,4|auto perk rows 1-7, top to bottom");
        console_print(console, "fh_gear perks 1:700,4:600    with values");
        console_print(console, "fh_gear level 0-5  |  overcraft 0-4  |  rarity legendary  |  look <n>");
        console_print(console, "fh_gear rep 0-99  |  herolevel 1-20");
        console_print(console, "fh_gear helm look 7      one piece: helm chest arms weapon1-3");
        console_print(console, "fh_gear helm perks 1,4   its 2 perks, the bigger one first");
        console_print(console, "fh_gear pieces 4         4 of each part to choose from (1-30); one part: fh_gear helm pieces 4");
        console_print(console, "fh_gear helm 2 look 7    the second helm (also perks, level, rarity, overcraft)");
        console_print(console, "fh_gear 0 | 1 | reset    0 = back to normal, 1 = on again (reset forgets the settings)");
        console_print(console, "fh_gear <hero> ...  |  fh_gear all ...");
        console_print(console, "Saved in save\\gear.ini");
        return;
    }
    if (!all && !h) h = gear_hero_by_hash(g_gear_cur_hash);
    if (!all && !h) {
        console_print(console, "fh_gear: open a hero's gear screen first, or name one: fh_gear warden ...");
        return;
    }
    const char *who = all ? "all heroes" : h->name[0] ? h->name : h->internal;
    if (k >= n) {
        if (all) gear_print_report(console, NULL);
        else gear_print_report(console, h);
        return;
    }
    const struct gear_hero *target = all ? NULL : h;
    if (!_stricmp(w[k], "max")) {
        gear_ini_set(target, "enabled", "1");
        gear_ini_set(target, "rarity", "Legendary");
        gear_ini_set(target, "level", "max");
        gear_ini_set(target, "overcraft", "max");
        gear_ini_set(target, "reputation", "max");
        gear_ini_set(target, "hero_level", "max");
        if (k + 1 < n) gear_ini_set(target, "perks", w[k + 1]);
        snprintf(msg, sizeof(msg), "fh_gear: %s set to max%s%s.", who, k + 1 < n ? ", perks " : "", k + 1 < n ? w[k + 1] : "");
        console_print(console, msg);
        gear_apply(console, target, 0);
        return;
    }
    if (fh_is_off(w[k]) || fh_is_on(w[k])) {
        int on = fh_is_on(w[k]);
        gear_ini_set(target, "enabled", on ? "1" : "0");
        snprintf(msg, sizeof(msg), "fh_gear: %s %s.", who, on ? "switched on" : "back to fresh");
        console_print(console, msg);
        gear_apply(console, target, !on);
        return;
    }
    if (!_stricmp(w[k], "apply")) {
        /* gear.ini was edited (OfflineTool.exe): rebuild and update live. */
        snprintf(msg, sizeof(msg), "fh_gear: %s rebuilt from gear.ini.", who);
        console_print(console, msg);
        gear_apply(console, target, 0);
        return;
    }
    if (!_stricmp(w[k], "reset")) {
        if (all) {
            gear_ini_set(NULL, "enabled", "0");
        } else {
            gear_ini_set(target, NULL, NULL);
            if (h->name[0]) { char path[MAX_PATH]; inventory_save_path(path, sizeof(path), "gear.ini");
                              WritePrivateProfileStringA(h->internal, NULL, NULL, path); }
        }
        snprintf(msg, sizeof(msg), "fh_gear: %s reset to fresh.", who);
        console_print(console, msg);
        gear_apply(console, target, 1);
        return;
    }
    const char *piece = NULL;
    char numbered[16];
    for (size_t i = 0; i < 6; i++)
        if (!_stricmp(w[k], gear_pieces[i])) { piece = gear_pieces[i]; k++; break; }
    if (piece && k < n && w[k][0] >= '0' && w[k][0] <= '9') {      /* the second, third ... one of that part */
        int no = atoi(w[k++]);
        if (no < 1 || no > 30) { console_print(console, "fh_gear: pieces have the numbers 1-30"); return; }
        if (no > 1) { snprintf(numbered, sizeof(numbered), "%s.%d", piece, no); piece = numbered; }
    }
    if (k + 1 >= n) {
        console_print(console, "fh_gear: value missing, e.g. fh_gear perks 1,2,4");
        return;
    }
    const char *key = w[k], *val = w[k + 1];
    if (!_stricmp(key, "rep")) key = "reputation";
    else if (!_stricmp(key, "herolevel")) key = "hero_level";
    else if (!_stricmp(key, "score")) key = "gearscore";
    static const char *const keys[] = { "perks", "level", "overcraft", "rarity", "look", "reputation", "hero_level",
                                        "gearlevel", "gearscore", "pieces" };
    int ok = 0;
    for (size_t i = 0; i < 10; i++) if (!_stricmp(key, keys[i])) { key = keys[i]; ok = 1; }
    if (!ok || (piece && (!strcmp(key, "reputation") || !strcmp(key, "hero_level") || !strcmp(key, "gearscore") ||
                           (piece == numbered && !strcmp(key, "pieces"))))) {
        console_print(console, "fh_gear: no such setting (fh_gear help)");
        return;
    }
    char full[64];
    snprintf(full, sizeof(full), piece ? "%s.%s" : "%s%s", piece ? piece : "", key);
    gear_ini_set(target, "enabled", "1");
    gear_ini_set(target, full, val);
    snprintf(msg, sizeof(msg), "fh_gear: %s %s = %s", who, full, val);
    console_print(console, msg);
    if (!strcmp(key, "pieces")) console_print(console, "Choose one on the gear screen. With a lower number the others go at the next start.");
    gear_apply(console, target, 0);
}

/* Rebuild + live update after a Change Look, outside the page's call. */
static int gear_after_look_change(int idx) {
    if (gear_run_gen(NULL)) return 0;
    for (int i = 0; i < g_gear_nheroes; i++)
        if (g_gear_heroes[i].idx == idx) return gear_live_apply(&g_gear_heroes[i]);
    return 0;
}

/* Change Look: OsdkBazaarService::Crafting_ModifyVisual FUN_1409f93a8(svc,
 * result, item id, visual) normally sends a server command (and charges
 * steel). For generated gear (0000b6e3-<hero>-<slot>) the look is written to
 * gear.ini and applied locally; the result is an immediate success. */
typedef void *(*pfn_ModifyVisual)(void *svc, uint64_t *result, void *item, uint64_t visual);
static pfn_ModifyVisual orig_ModifyVisual;

static void *hook_ModifyVisual(void *svc, uint64_t *result, void *item, uint64_t visual) {
    const char *id = ((const char *(*)(void *))(g_game_base + 0x00788E78))(item);
    unsigned hi = 0, si = 0, no = 0;
    conlog("~ gear: Change Look item %s visual %llu", rd_ok(id, 8) ? id : "?", (unsigned long long)visual);
    if (rd_ok(id, 36) && gear_id(id, &hi, &si, &no)) {
        if (!g_gear_nheroes) gear_load_heroes();
        struct gear_hero *h = NULL;
        for (int i = 0; i < g_gear_nheroes; i++) if ((unsigned)g_gear_heroes[i].idx == hi) h = &g_gear_heroes[i];
        if (h) {
            char key[32], val[32];
            if (no) snprintf(key, sizeof(key), "%s.%u.look", gear_pieces[si], no + 1);
            else snprintf(key, sizeof(key), "%s.look", gear_pieces[si]);
            snprintf(val, sizeof(val), "%llu", (unsigned long long)visual);
            gear_ini_set(h, key, val);
            g_gear_notify_hero = h->idx + 1;   /* rebuilt + applied in gear_notify_tick */
            /* Success with our own request id; gear_notify_tick posts the
             * matching NotificationModifyItemResult on the next tick. */
            static LONG next_rid = 0x7EAD0000;
            LONG rid = InterlockedIncrement(&next_rid);
            ((void (*)(void *, void *))(g_game_base + 0x0065E938))(result, g_game_base + 0x03E86030);
            *(uint32_t *)(result + 3) = (uint32_t)rid;
            result[0] = (uint64_t)(uintptr_t)(g_game_base + 0x032FCB00);
            g_gear_notify_user = ((uint32_t (*)(void *))(g_game_base + 0x00697A90))(svc);
            InterlockedExchange(&g_gear_notify_id, rid);
            conlog("~ gear: %s %s look set to %llu", h->internal, gear_pieces[si], (unsigned long long)visual);
            return result;
        }
    }
    return orig_ModifyVisual(svc, result, item, visual);
}

/* Look changes cost steel (Setting_Gear rarities modifyCost / eventModifyFee
 * / modifyExtraCost); offline they are free: zero those numbers in the
 * decoded settings file before it is parsed (in place, padded with spaces). */
static void gear_zero_costs(char *buf, size_t size) {
    static const char *const keys[] = { "\"modifyCost\"", "\"eventModifyFee\"" };
    char *end = buf + size;
    int zeroed = 0;
    for (size_t k = 0; k < 2; k++) {
        size_t kl = strlen(keys[k]);
        for (char *p = buf; p + kl < end; p++) {
            if (memcmp(p, keys[k], kl)) continue;
            char *q = p + kl;
            while (q < end && (*q == ' ' || *q == ':')) q++;
            if (q < end && *q >= '0' && *q <= '9') {
                *q++ = '0';
                while (q < end && *q >= '0' && *q <= '9') *q++ = ' ';
                zeroed++;
            }
        }
    }
    /* modifyExtraCost: {"Rarity_X": {"iron": N, "material": M}, ...} */
    static const char extra[] = "\"modifyExtraCost\"";
    for (char *p = buf; p + sizeof(extra) < end; p++) {
        if (memcmp(p, extra, sizeof(extra) - 1)) continue;
        char *q = p + sizeof(extra) - 1;
        int depth = 0;
        for (; q < end; q++) {
            if (*q == '{') depth++;
            else if (*q == '}') { if (--depth <= 0) break; }
            else if (depth && *q == ':' && q + 1 < end) {
                char *d = q + 1;
                while (d < end && *d == ' ') d++;
                if (d < end && *d >= '0' && *d <= '9') {
                    *d++ = '0';
                    while (d < end && *d >= '0' && *d <= '9') *d++ = ' ';
                    zeroed++;
                }
            }
        }
    }
    conlog("~ gear: look changes made free (%d cost value(s) zeroed)", zeroed);
}

#include <ctype.h>
/* ---- Console hotkey (offline.ini [console] key=) -------------------------
 * The tilde console (object at DAT_1442bb768) opens with FUN_1406d1b14 and
 * closes with FUN_1406d1b50: both ask the keyboard FUN_14069b35c(kb, mode,
 * console+0x34 key). That key is ` by default, which is also the quick chat
 * key. With [console] key = a combo (shift+`, ctrl+`, f10, insert, ...) both
 * checks use that combo instead (exact Ctrl/Shift/Alt match, game window in
 * front). While the console is open its typing loop drops characters while
 * the console key is held (call at 0x1406D2ABF), so the combo's own character
 * (e.g. ~ from shift+`) never lands in the input line; that call follows the
 * combo too, plus a short grace time after each toggle. key = default leaves
 * the game's own key handling untouched. fh_consolekey changes it live. */
struct conkey { int vk, ctrl, shift, alt; char text[48]; };
static struct conkey g_conkey;          /* vk 0 = the game's own key (`) */
static int g_conkey_ready;              /* all three hooks in place */
static int g_console_enabled = 1;       /* [console] enabled=0: the console never opens */
static ULONGLONG g_conkey_edge_at;
static int g_conkey_prev;

static const struct { const char *name; int vk; } g_conkey_names[] = {
    { "`", 0xC0 }, { "~", 0xC0 }, { "tilde", 0xC0 }, { "grave", 0xC0 }, { "backquote", 0xC0 },
    { "-", 0xBD }, { "=", 0xBB }, { "[", 0xDB }, { "]", 0xDD }, { "\\", 0xDC }, { ";", 0xBA },
    { "'", 0xDE }, { ",", 0xBC }, { ".", 0xBE }, { "/", 0xBF },
    { "insert", 0x2D }, { "ins", 0x2D }, { "delete", 0x2E }, { "del", 0x2E }, { "home", 0x24 },
    { "end", 0x23 }, { "pageup", 0x21 }, { "pgup", 0x21 }, { "pagedown", 0x22 }, { "pgdn", 0x22 },
    { "pause", 0x13 }, { "scrolllock", 0x91 }, { "tab", 0x09 }, { "space", 0x20 },
};

/* "shift+`", "Ctrl + F10", "insert", "default" -> k. Returns 1 if valid. */
static int conkey_parse(const char *in, struct conkey *k) {
    memset(k, 0, sizeof(*k));
    char buf[64];
    size_t j = 0;
    for (const char *p = in; *p && j < sizeof(buf) - 1; p++)
        if (*p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') buf[j++] = (char)tolower((unsigned char)*p);
    buf[j] = 0;
    if (!buf[0] || !strcmp(buf, "default")) { strcpy(k->text, "default (`)"); return 1; }
    char *tok = buf;
    while (tok && *tok) {
        char *plus = strchr(tok + 1, '+');   /* tok + 1: a key named "+" is not supported */
        if (plus) *plus = 0;
        if (!strcmp(tok, "ctrl") || !strcmp(tok, "control")) k->ctrl = 1;
        else if (!strcmp(tok, "shift")) k->shift = 1;
        else if (!strcmp(tok, "alt")) k->alt = 1;
        else {
            if (k->vk) return 0;                 /* two main keys */
            int vk = 0, n;
            if (strlen(tok) == 1 && tok[0] >= 'a' && tok[0] <= 'z') vk = 'A' + (tok[0] - 'a');
            else if (strlen(tok) == 1 && tok[0] >= '0' && tok[0] <= '9') vk = tok[0];
            else if (tok[0] == 'f' && sscanf(tok + 1, "%d", &n) == 1 && n >= 1 && n <= 24 && strlen(tok) <= 3) vk = 0x70 + n - 1;
            else if ((!strncmp(tok, "numpad", 6) && strlen(tok) == 7 && isdigit((unsigned char)tok[6])) ||
                     (!strncmp(tok, "num", 3) && strlen(tok) == 4 && isdigit((unsigned char)tok[3])))
                vk = 0x60 + (tok[strlen(tok) - 1] - '0');
            else
                for (size_t i = 0; i < sizeof(g_conkey_names) / sizeof(g_conkey_names[0]); i++)
                    if (!strcmp(tok, g_conkey_names[i].name)) { vk = g_conkey_names[i].vk; break; }
            if (!vk) return 0;
            k->vk = vk;
        }
        tok = plus ? plus + 1 : NULL;
    }
    if (!k->vk) return 0;                        /* only modifiers */
    char key[16];
    if (k->vk >= 'A' && k->vk <= 'Z') snprintf(key, sizeof(key), "%c", k->vk);
    else if (k->vk >= '0' && k->vk <= '9') snprintf(key, sizeof(key), "%c", k->vk);
    else if (k->vk >= 0x70 && k->vk <= 0x87) snprintf(key, sizeof(key), "F%d", k->vk - 0x6F);
    else if (k->vk >= 0x60 && k->vk <= 0x69) snprintf(key, sizeof(key), "Num%d", k->vk - 0x60);
    else {
        static const struct { int vk; const char *s; } pretty[] = {
            { 0xC0, "`" }, { 0xBD, "-" }, { 0xBB, "=" }, { 0xDB, "[" }, { 0xDD, "]" }, { 0xDC, "\\" },
            { 0xBA, ";" }, { 0xDE, "'" }, { 0xBC, "," }, { 0xBE, "." }, { 0xBF, "/" }, { 0x2D, "Insert" },
            { 0x2E, "Delete" }, { 0x24, "Home" }, { 0x23, "End" }, { 0x21, "PageUp" }, { 0x22, "PageDown" },
            { 0x13, "Pause" }, { 0x91, "ScrollLock" }, { 0x09, "Tab" }, { 0x20, "Space" },
        };
        snprintf(key, sizeof(key), "?");
        for (size_t i = 0; i < sizeof(pretty) / sizeof(pretty[0]); i++)
            if (pretty[i].vk == k->vk) { snprintf(key, sizeof(key), "%s", pretty[i].s); break; }
    }
    snprintf(k->text, sizeof(k->text), "%s%s%s%s", k->ctrl ? "Ctrl+" : "", k->shift ? "Shift+" : "",
             k->alt ? "Alt+" : "", key);
    return 1;
}

static int game_has_focus(void) {
    HWND w = GetForegroundWindow();
    DWORD pid = 0;
    if (w) GetWindowThreadProcessId(w, &pid);
    return pid == GetCurrentProcessId();
}

static int key_down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

/* The combo is held right now (exact modifiers, game in front). */
static int conkey_down(void) {
    if (!g_conkey.vk || !key_down(g_conkey.vk) || !game_has_focus()) return 0;
    return key_down(VK_CONTROL) == g_conkey.ctrl && key_down(VK_SHIFT) == g_conkey.shift &&
           key_down(VK_MENU) == g_conkey.alt;
}

/* Pressed since the last check (one console check runs per frame). */
static int conkey_pressed(void) {
    int down = conkey_down();
    int edge = down && !g_conkey_prev;
    g_conkey_prev = down;
    if (edge) g_conkey_edge_at = GetTickCount64();
    return edge;
}

typedef char (*pfn_ConKeyCheck)(uint8_t *console);
static pfn_ConKeyCheck orig_ConOpenCheck, orig_ConCloseCheck;

static char hook_ConOpenCheck(uint8_t *c) {
    if (!g_console_enabled) return 0;   /* [console] enabled=0: never opens (closing still works) */
    if (!g_conkey.vk) return orig_ConOpenCheck(c);
    /* same gates as the game: console key set, not the retail mode (+4 == 1) */
    if (!rd_ok(c, 0x38) || *(int *)(c + 0x34) == 0) return 0;
    uint8_t *cfg = *(uint8_t **)(g_game_base + 0x042BC0D8);
    if (rd_ok(cfg, 8) && *(int *)(cfg + 4) == 1) return 0;
    return (char)conkey_pressed();
}

static char hook_ConCloseCheck(uint8_t *c) {
    if (!g_conkey.vk) return orig_ConCloseCheck(c);
    if (!rd_ok(c, 0x38) || *(int *)(c + 0x34) == 0) return 0;
    return (char)conkey_pressed();
}

/* Console typing loop: "is the console key held?" -> drop the character. */
static char hook_ConCharKeyHeld(void *kb, char mode, unsigned key) {
    if (!g_conkey.vk)
        return ((char (*)(void *, char, unsigned))(g_game_base + 0x0069B35C))(kb, mode, key);
    return (char)(conkey_down() || GetTickCount64() - g_conkey_edge_at < 250);
}

static void conkey_ini_path(char *path) { mod_file(path, "offline.ini"); }

static void conkey_load(void) {
    char path[MAX_PATH], val[64];
    conkey_ini_path(path);
    if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) return;
    DWORD n = GetPrivateProfileStringA("console", "key", "\x01", val, sizeof(val), path);
    if (n == 1 && val[0] == '\x01') {
        /* older offline.ini: add the section so it can be edited */
        FILE *f = fopen(path, "a");
        if (f) {
            fprintf(f, "\n[console]\n"
                       "; enabled: 1 = the in-game console can be opened, 0 = never opens.\n"
                       "; key: default (the ` key, same as quick chat; empty = default too)\n"
                       ";   or a combo, e.g. shift+`  ctrl+`  alt+`  f10  insert  ctrl+shift+c\n"
                       "enabled=1\n"
                       "key=default\n");
            fclose(f);
        }
        strcpy(val, "default");
    }
    char en[16];
    GetPrivateProfileStringA("console", "enabled", "1", en, sizeof(en), path);
    g_console_enabled = !(en[0] == '0' || !_stricmp(en, "off") || !_stricmp(en, "false") || !_stricmp(en, "no"));
    struct conkey k;
    if (conkey_parse(val, &k)) g_conkey = k;
    else patch_log("console key: '%s' not understood, using the game default\n", val);
    patch_log("console: %s, key %s\n", g_console_enabled ? "enabled" : "DISABLED",
              g_conkey.vk ? g_conkey.text : "default (`)");
}

static void console_enabled_save(int on) {
    char path[MAX_PATH];
    conkey_ini_path(path);
    WritePrivateProfileStringA("console", "enabled", on ? "1" : "0", path);
}

static void conkey_save(const struct conkey *k, const char *as_typed) {
    char path[MAX_PATH], v[64];
    conkey_ini_path(path);
    snprintf(v, sizeof(v), "%s", k->vk ? as_typed : "default");
    for (char *p = v; *p; p++) *p = (char)tolower((unsigned char)*p);
    WritePrivateProfileStringA("console", "key", v, path);
}

static int install_console_key(uint8_t *base) {
    static const uint8_t chk_expect[] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x8B, 0x59, 0x34 };
    conkey_load();
    orig_ConOpenCheck = (pfn_ConKeyCheck)install_detour_to((void **)&orig_ConOpenCheck, base + 0x006D1B14, chk_expect, sizeof(chk_expect),
                                                        (void *)hook_ConOpenCheck, "ConsoleOpenKey");
    orig_ConCloseCheck = (pfn_ConKeyCheck)install_detour_to((void **)&orig_ConCloseCheck, base + 0x006D1B50, chk_expect, sizeof(chk_expect),
                                                         (void *)hook_ConCloseCheck, "ConsoleCloseKey");
    /* the typing loop's call FUN_14069b35c at 0x1406D2ABF -> hook_ConCharKeyHeld */
    uint8_t *site = base + 0x006D2ABF;
    static const uint8_t call_expect[] = { 0xE8, 0x98, 0x88, 0xFC, 0xFF };
    int ok = orig_ConOpenCheck && orig_ConCloseCheck;
    if (memcmp(site, call_expect, sizeof(call_expect)) == 0) {
        uint8_t *stub = alloc_near(site, 0x1000);
        if (stub) {
            stub[0] = 0xFF; stub[1] = 0x25; memset(stub + 2, 0, 4);
            uintptr_t h = (uintptr_t)hook_ConCharKeyHeld;
            memcpy(stub + 6, &h, 8);
            FlushInstructionCache(GetCurrentProcess(), stub, 16);
            uint8_t call[5] = { 0xE8 };
            int32_t rel = (int32_t)((intptr_t)stub - (intptr_t)(site + 5));
            memcpy(call + 1, &rel, 4);
            if (!mem_patch_atomic(site, call, 5)) ok = 0;
        } else ok = 0;
    } else {
        patch_log("console key: typing filter SKIPPED (unexpected bytes)\n");
        ok = 0;
    }
    g_conkey_ready = ok;
    if (!ok) {
        /* never leave a half-installed state: the game's own key keeps working */
        g_conkey.vk = 0;
        patch_log("console key: custom key disabled (hooks not complete)\n");
    }
    return ok;
}

/* Adds one modifier entry: to the list for later matches, and during a match (host or solo) to
 * the running fight 1 s later. fh_mods add and the overlay's cards both come here. Returns 1 if
 * it was added (msg says what happens), 0 if not (msg says why). Main thread only. */
static int mods_add_entry(const struct fhmod *mp, char *msg, size_t msgn) {
    struct fhmod m = *mp;
    int live = mods_in_match(), life = m.life, level = m.level + 1;
    const char *nm = m.name;
    if (live && g_link_role == 2) {
        if (g_host_selfmods) return fhu_self_request(&m, FHE_ADD, msg, msgn);   /* for yourself, if the host allows */
        snprintf(msg, msgn, "Only the host can change modifiers here.");
        return 0;
    }
    int loaded = 1;
    if (live) {
        struct fhmod probe = m;
        loaded = mod_desc(&probe) != NULL;
    }
    if (!life && g_mods_n >= FHM_MAX && !live) {
        snprintf(msg, msgn, "Too many modifiers (max 40). fh_mods clear first.");
        return 0;
    }
    if (!life || !live) {               /* the list for later matches (and later spawns) */
        MODS_W_BEGIN;
        if (g_mods_n < FHM_MAX) { g_mods[g_mods_n] = m; g_mods_n = g_mods_n + 1; }
        MODS_W_END;
    }
    g_mods_logs = 0;
    if (live && loaded && mods_schedule(&m, FHE_ADD))
        snprintf(msg, msgn, "Adding %s (level %d) for %s%s in 1 second.", nm, level,
                 mods_target_text(&m), life ? " until they die" : "");
    else if (live && !loaded)
        snprintf(msg, msgn, "%s applies from the next match.", nm);
    else if (live) {
        snprintf(msg, msgn, "Too many changes in this match (max %d).", FHE_MAX);
        return 0;
    } else
        snprintf(msg, msgn, "Added %s (level %d, for %s%s), from the next match you host.",
                 nm, level, mods_target_text(&m), life ? ", until they die" : "");
    return 1;
}

static void prop_command(void *console, const char *a);      /* props.c: fh_prop */
static void boosts_command(void *console, const char *a);
void overlay_shot(const char *path);            /* overlay.cpp */
void overlay_devkey(const char *name, int ms);
static void ffa_command(void *console, const char *a);
static void mw_command(void *console, const char *who);        /* modview.c */
static void mw_icons_set(int on);
static void mw_time_start(void);
static volatile LONG g_mw_icons;
static void spectate_command(void *console, const char *a);
static void camera_command(void *console, const char *a);
static void hud_command(void *console, const char *a);
static void rule_command(void *console, const char *a);
static void fighter_command(void *console, const char *a);
static void respawn_command(void *console, const char *a);   /* fhu_core.inc.c */
static void fh_command(void *console, const char *line) {
    if (fhu_try_command(console, line)) return;     /* fh_gamemode and the mods' commands */
    char msg[300];
    const char *a;
    int v;
    conlog("~ settings command: %s", line);
    if ((a = fh_word(line, "fh_maxplayers"))) {
        v = fh_int_arg(a, 0, 32);
        if (v == -2) console_print(console, "Usage: fh_maxplayers <0-32>  (players per team, 0 = normal; over 24 see fh_humans)");
        else if (v >= 0) g_set_maxplayers = v;
        if (v != -2) fh_show_maxplayers(console, msg, sizeof(msg));
    } else if ((a = fh_word(line, "fh_humans"))) {
        v = fh_int_arg(a, 1, 32);
        if (v == -2) console_print(console, "Usage: fh_humans <1-32>  (player slots, bots get the rest of 64; normal 16, 32v32 with bots 1)");
        else {
            if (v >= 1 && mods_in_match()) console_print(console, "fh_humans: change it outside a match (in the menu)");
            else if (v >= 1) {
                int old = g_set_humans;
                g_set_humans = v;
                if (!humans_apply()) { g_set_humans = old; console_print(console, "fh_humans: the game code is not as expected, nothing changed"); }
            }
            snprintf(msg, sizeof(msg), "fh_humans %d: %d bot slots, from the next match", humans_slots(), 64 - humans_slots());
            console_print(console, msg);
        }
    } else if ((a = fh_word(line, "fh_teamsize"))) {
        int t = 0, sz = -1;
        char w1[16] = "", w2[16] = "";
        int nw = sscanf(a, "%15s %15s", w1, w2);
        if (nw >= 1 && ((nw == 1 && fh_is_off(w1)) || !_stricmp(w1, "clear"))) {
            for (int i = 1; i <= 4; i++) g_set_teamsize[i] = 0;
            fh_show_teamsize(console, msg, sizeof(msg));
        } else if (nw <= 0) {
            fh_show_teamsize(console, msg, sizeof(msg));
        } else {
            char *e1, *e2;
            t = (int)strtol(w1, &e1, 10);
            sz = nw == 2 ? (int)strtol(w2, &e2, 10) : -1;
            if (*e1 || t < 1 || t > 4 || nw != 2 || *e2 || sz < 0 || sz > 32)
                console_print(console, "Usage: fh_teamsize <team 1-4> <0-32> | 0 (all teams normal)  (48 in all at most, more with fh_humans)");
            else {
                g_set_teamsize[t] = sz;
                fh_show_teamsize(console, msg, sizeof(msg));
            }
        }
    } else if ((a = fh_word(line, "fh_soundducking"))) {
        if (!_strnicmp(a, "auto", 4) && (!a[4] || a[4] == ' ')) v = -3;
        else v = fh_bool_arg(a);
        if (v == -2) console_print(console, "Usage: fh_soundducking auto | 1 | 0  (0 = the announcer doesn't quieten the fight)");
        else {
            if (v == -3) g_set_ducking_user = -1;
            else if (v >= 0) g_set_ducking_user = v;
            snprintf(msg, sizeof(msg), "fh_soundducking %s (%s)",
                     g_set_ducking_user < 0 ? "auto" : g_set_ducking_user ? "1" : "0",
                     g_set_ducking_user < 0 ? "off in big matches"
                     : g_set_ducking_user ? "normal" : "the announcer doesn't quieten the fight");
            console_print(console, msg);
        }
    } else if ((a = fh_word(line, "fh_soundthreshold"))) {
        /* Wwise volume threshold (Init.bnk: -48 dB): quieter sounds are made
         * silent (virtual). SetVolumeThreshold FUN_14209f620(dB, source 0). */
        char w[16] = "";
        float *cur = (float *)(g_game_base + 0x0422ACDC);
        if (sscanf(a, "%15s", w) == 1) {
            float db = !_stricmp(w, "default") ? -48.0f : (float)atof(w);
            if (db < -96.0f || db > 0.0f || (!_stricmp(w, "default") ? 0 : !(w[0] == '-' || w[0] == '0')))
                console_print(console, "Usage: fh_soundthreshold <-96 to 0 | default>  (dB, quieter sounds are silent; normal -48)");
            else {
                int r = ((int (*)(float, int))(g_game_base + 0x0209F620))(db, 0);
                conlog("~ sound: volume threshold -> %.1f dB (result %d)", db, r);
            }
        }
        snprintf(msg, sizeof(msg), "fh_soundthreshold %.1f dB (normal -48)", *cur);
        console_print(console, msg);
    } else if ((a = fh_word(line, "fh_soundlimits"))) {
        char w[16] = "";
        if (sscanf(a, "%15s", w) == 1) {
            if (!_stricmp(w, "auto")) g_set_limits_user = -1;
            else if (fh_is_off(w)) g_set_limits_user = 0;
            else if (!_stricmp(w, "global") || !strcmp(w, "1")) g_set_limits_user = 1;
            else if (!_stricmp(w, "all") || !strcmp(w, "2")) g_set_limits_user = 2;
            else if (!_stricmp(w, "none") || !strcmp(w, "3")) g_set_limits_user = 3;
            else { console_print(console, "Usage: fh_soundlimits <auto | global | all | none | 0>"); w[0] = 0; }
        }
        int u = g_set_limits_user;
        snprintf(msg, sizeof(msg), "fh_soundlimits %s (%s)",
                 u < 0 ? "auto" : u == 3 ? "none" : u == 2 ? "all" : u == 1 ? "global" : "0",
                 u < 0 ? "raised in big matches"
                 : u == 3 ? "no limits, a test"
                 : u == 2 ? "all raised"
                 : u == 1 ? "raised, but not the limits per fighter"
                 : "the game's own limits");
        console_print(console, msg);
    } else if ((a = fh_word(line, "fh_maxvoices"))) {
        if (!_strnicmp(a, "auto", 4) && (!a[4] || a[4] == ' ')) v = -3;
        else v = fh_int_arg(a, 0, 1024);
        if (v == -2 || (v > 0 && v < 32)) { console_print(console, "Usage: fh_maxvoices <32-1024 | auto | 0>  (sounds at once, 0 = normal 64)"); v = -2; }
        else if (v == -3) g_set_voices = -1;
        else if (v >= 0) g_set_voices = v;
        if (v != -2) fh_show_maxvoices(console, msg, sizeof(msg));
    } else if ((a = fh_word(line, "fh_closelobby"))) {
        closelobby_command(console, a);
    } else if ((a = fh_word(line, "fh_allowdiffver"))) {
        diffver_command(console, a);
    } else if ((a = fh_word(line, "fh_startdelay"))) {
        if (!_strnicmp(a, "auto", 4) && (!a[4] || a[4] == ' ')) {
            v = 0;   /* old setting: bots are now waited for on their own */
            console_print(console, "auto isn't needed any more: the countdown waits for every bot.");
        } else v = fh_int_arg(a, 0, 300);
        if (v == -2) console_print(console, "Usage: fh_startdelay <0-300>  (seconds before round 1, 0 = off)");
        else if (v >= 0) g_set_startdelay = v;
        if (v != -2) fh_show_startdelay(console, msg, sizeof(msg));
    } else if ((a = fh_word(line, "fh_arcadecoop"))) {
        v = fh_bool_arg(a);
        if (v == -2) console_print(console, "Usage: fh_arcadecoop <1 | 0>");
        else if (v >= 0) g_arcade_coop = v;
        if (v != -2) fh_show_arcadecoop(console, msg, sizeof(msg));
    } else if ((a = fh_word(line, "fh_storycoop"))) {
        v = !_stricmp(a, "on") ? 1 : !_stricmp(a, "off") ? 0 : fh_int_arg(a, 0, 2);
        if (!_stricmp(a, "start")) { sw_start(); v = -1; }
        if (v == -2) console_print(console, "Usage: fh_storycoop <1 | 0>, fh_storycoop start (the mission, when everybody is in)");
        else if (v >= 0) g_story_coop = v;
        if (v != -2) fh_show_storycoop(console, msg, sizeof(msg));
        if (v != -2 && sw_says(msg, sizeof(msg))) console_print(console, msg);
    } else if ((a = fh_word(line, "fh_console"))) {
        v = fh_bool_arg(a);
        if (v == -2) console_print(console, "Usage: fh_console 1 | 0  (0 = can't be opened any more)");
        else if (v >= 0) { g_console_enabled = v; console_enabled_save(v); }
        if (v != -2) {
            snprintf(msg, sizeof(msg), "fh_console %d (%s)", g_console_enabled,
                     g_console_enabled ? "the console opens with its key" : "the console won't open again; this one closes normally");
            console_print(console, msg);
        }
    } else if ((a = fh_word(line, "fh_consolekey"))) {
        while (*a == ' ') a++;
        struct conkey k;
        if (!*a) {
            snprintf(msg, sizeof(msg), "fh_consolekey %s", g_conkey.vk ? g_conkey.text : "default (`)");
            console_print(console, msg);
        } else if (!conkey_parse(a, &k)) {
            console_print(console, "Usage: fh_consolekey <key | default>  e.g. shift+`  f10  ctrl+shift+c");
        } else if (k.vk && !g_conkey_ready) {
            console_print(console, "fh_consolekey: not possible with this game version");
        } else {
            g_conkey = k;
            g_conkey_prev = 1;   /* the keys used to type this don't count as a press */
            conkey_save(&k, a);
            snprintf(msg, sizeof(msg), "Console key is now %s (saved).", k.vk ? k.text : "the game default (`)");
            console_print(console, msg);
        }
    } else if ((a = fh_word(line, "fh_mods"))) {
        /* fh_mods                                       list
         * fh_mods add <name|id> [1-3] [all|players|bots|team1-4|for <player>] [life]
         * fh_mods remove <name|id> [all|players|bots|team1-4|for <player>]
         * fh_mods clear
         * During a match (host or alone) add/remove/clear happen about 1 s later
         * for everyone in it (mods_schedule); otherwise from the next match. */
        char w[16] = "";
        sscanf(a, "%15s", w);
        int is_add = !_stricmp(w, "add"), is_rem = !_stricmp(w, "remove") || !_stricmp(w, "rm") || !_stricmp(w, "del");
        int is_clear = !_stricmp(w, "clear") || !_stricmp(w, "off");
        int is_load = !_stricmp(w, "load");
        int live = mods_in_match();
        if (!_stricmp(w, "nostory")) {                    /* a lasting preference */
            int v = 0;
            if (sscanf(a + strlen(w), "%d", &v) == 1) {
                char ini[MAX_PATH]; offline_ini_path(ini);
                InterlockedExchange(&g_mods_nostory, v != 0);
                WritePrivateProfileStringA("mods", "nostory", v ? "1" : "0", ini);
            }
            console_print(console, g_mods_nostory ? "fh_mods nostory 1: the list is not used in the story and the arcade (saved)" : "fh_mods nostory 0: the list is used everywhere, also in the story and the arcade (saved)");
            return;
        }
        if (!_stricmp(w, "on")) { mw_command(console, a + strlen(w)); return; }        /* what the fighters really have on */
        if (!_stricmp(w, "icons")) {                      /* a lasting preference */
            int v = 0;
            if (strstr(a + strlen(w), "time")) { mw_time_start(); console_print(console, "Measuring the icons for 5 seconds, then see fh_console.log"); return; }      /* dev */
            if (sscanf(a + strlen(w), "%d", &v) == 1) mw_icons_set(v);
            console_print(console, g_mw_icons ? "fh_mods icons 1: more than 4 modifiers take turns over the fighters (saved)" : "fh_mods icons 0: 4 icons over the fighters, as in the game (saved)");
            return;
        }
        const char *arg = a + strlen(w);
        while (*arg == ' ') arg++;
        char pname[64] = "";
        if ((is_clear || is_load || ((is_add || is_rem) && !g_host_selfmods)) && live && g_link_role == 2) {
            console_print(console, g_host_selfmods ? "You can only change your own modifiers here."
                                                   : "Only the host can change modifiers here.");
        } else if (!_stricmp(w, "save") || is_load || !_stricmp(w, "delete")) {
            if (!preset_name(arg, pname, sizeof(pname))) {
                snprintf(msg, sizeof(msg), "fh_mods %s <name>: letters, numbers, spaces, - and _ only.", w);
                console_print(console, msg);
            } else if (!_stricmp(w, "save")) {
                LONG n = g_mods_n;
                struct fhmod tmp[FHM_MAX];
                for (LONG i = 0; i < n; i++) tmp[i] = g_mods[i];
                if (preset_save(pname, tmp, (int)n))
                    snprintf(msg, sizeof(msg), "Saved %ld modifier(s) as \"%s\".", (long)n, pname);
                else snprintf(msg, sizeof(msg), "Could not write preset \"%s\".", pname);
                console_print(console, msg);
            } else if (!_stricmp(w, "delete")) {
                char path[MAX_PATH];
                preset_path(path, sizeof(path), pname);
                snprintf(msg, sizeof(msg), DeleteFileA(path) ? "Deleted preset \"%s\"." : "No preset called \"%s\".", pname);
                console_print(console, msg);
            } else {
                struct fhmod tmp[FHM_MAX];
                int n = preset_load(pname, tmp, FHM_MAX);
                if (n < 0) {
                    snprintf(msg, sizeof(msg), "No preset called \"%s\" (fh_mods presets lists them).", pname);
                    console_print(console, msg);
                } else {
                    int added = 0, notloaded = 0;
                    if (live) {
                        mods_clear_live();
                        for (int i = 0; i < n; i++) {
                            struct fhmod probe = tmp[i];
                            if (!mod_desc(&probe)) { notloaded++; continue; }
                            if (mods_schedule(&tmp[i], FHE_ADD)) added++;
                        }
                    }
                    MODS_W_BEGIN;
                    for (int i = 0; i < n; i++) g_mods[i] = tmp[i];
                    g_mods_n = n;
                    MODS_W_END;
                    g_mods_logs = 0;
                    if (live)
                        snprintf(msg, sizeof(msg), "Loaded \"%s\" (%d modifier(s))%s.", pname, n,
                                 notloaded ? ", some weren't loaded with this match (from the next match)" : "");
                    else
                        snprintf(msg, sizeof(msg), "Loaded \"%s\" (%d modifier(s)), from the next match you host.", pname, n);
                    console_print(console, msg);
                    for (int i = 0; i < n; i++) {
                        snprintf(msg, sizeof(msg), "  %s level %d, for %s%s", tmp[i].name, tmp[i].level + 1,
                                 mods_target_text(&tmp[i]), tmp[i].life ? ", until they die" : "");
                        console_print(console, msg);
                    }
                    (void)added;
                }
            }
        } else if (!_stricmp(w, "presets")) {
            char dir[MAX_PATH], pat[MAX_PATH];
            mod_file(dir, "mod_presets");
            snprintf(pat, sizeof(pat), "%s\\*.json", dir);
            WIN32_FIND_DATAA fd;
            HANDLE h = FindFirstFileA(pat, &fd);
            int cnt = 0;
            if (h != INVALID_HANDLE_VALUE) {
                do {
                    char nm[MAX_PATH];
                    snprintf(nm, sizeof(nm), "%s", fd.cFileName);
                    char *dot = strrchr(nm, '.');
                    if (dot) *dot = 0;
                    if (!cnt++) console_print(console, "Modifier presets (fh_mods load <name>):");
                    snprintf(msg, sizeof(msg), "  %s", nm);
                    console_print(console, msg);
                } while (FindNextFileA(h, &fd));
                FindClose(h);
            }
            if (!cnt) console_print(console, "No presets yet. fh_mods save <name> saves the current list.");
        } else if (is_clear) {
            if (live) {
                int sched = mods_clear_live();
                snprintf(msg, sizeof(msg), "Modifiers cleared: %d removed from everyone in 1 second.", sched);
                console_print(console, msg);
            } else console_print(console, "Modifiers cleared.");
            MODS_W_BEGIN;
            g_mods_n = 0;
            MODS_W_END;
        } else if (is_add || is_rem) {
            const char *p = a + strlen(w);
            while (*p == ' ') p++;
            char line2[160];
            snprintf(line2, sizeof(line2), "%s", p);
            for (size_t j = strlen(line2); j && line2[j - 1] == ' '; j--) line2[j - 1] = 0;
            int life = 0;
            /* "life" (or "once") at the end: only until that fighter dies */
            size_t L2 = strlen(line2);
            if (is_add && L2 > 5 && (!_stricmp(line2 + L2 - 5, " life") || !_stricmp(line2 + L2 - 5, " once"))) {
                life = 1;
                line2[L2 - 5] = 0;
                for (size_t j = strlen(line2); j && line2[j - 1] == ' '; j--) line2[j - 1] = 0;
            }
            p = line2;
            char q[96] = "", tgt[32] = "";
            int level = 1, who = FHM_ALL, target_given = 0;
            /* The modifier name may contain spaces: it ends at the first later word
             * that is a level, a target word or "for". Anything else after it is a
             * player's in-game name ("for" is only needed when there's no level). */
            const char *e = p + strlen(p);
            for (const char *s2 = p; *s2; s2++) {
                if (s2 > p && s2[-1] == ' ' && mods_word_kind(s2) >= 0) { e = s2; break; }
            }
            snprintf(q, sizeof(q), "%.*s", (int)(e - p), p);
            for (size_t k = strlen(q); k && q[k - 1] == ' '; k--) q[k - 1] = 0;
            for (const char *s2 = e; *s2; ) {
                while (*s2 == ' ') s2++;
                if (!*s2) break;
                int k = mods_word_kind(s2);
                if (k == 0) level = *s2 - '0';
                else if ((k >= 1 && k <= 5) || k == 7 || k == 8) {
                    who = k == 1 ? FHM_ALL : k == 2 ? FHM_PLAYERS : k == 3 ? FHM_BOTS : k == 4 ? FHM_TEAM1 :
                          k == 5 ? FHM_TEAM2 : k == 7 ? FHM_TEAM3 : FHM_TEAM4;
                    target_given = 1;
                } else {                                /* "for <name>" or a bare name: rest of the line */
                    if (k == 6) { while (*s2 && *s2 != ' ') s2++; while (*s2 == ' ') s2++; }
                    snprintf(tgt, sizeof(tgt), "%s", s2);
                    for (size_t j = strlen(tgt); j && tgt[j - 1] == ' '; j--) tgt[j - 1] = 0;
                    if (tgt[0]) { who = FHM_NAMED; target_given = 1; }
                    break;
                }
                while (*s2 && *s2 != ' ') s2++;
            }
            char nm[48] = "";
            uint64_t id = q[0] ? mod_lookup(q, nm, sizeof(nm)) : 0;
            /* "fh_mods add Burns to death Player2": no level or target word, so the
             * player's name ended up in the modifier name. Try shorter names and
             * take the words cut off as the player. */
            if (!id && who == FHM_ALL && level == 1 && !(e[0])) {
                for (size_t k = strlen(q); k > 0 && !id; k--) {
                    if (q[k - 1] != ' ') continue;
                    char head[96];
                    snprintf(head, sizeof(head), "%.*s", (int)(k - 1), q);
                    for (size_t j = strlen(head); j && head[j - 1] == ' '; j--) head[j - 1] = 0;
                    if (!head[0] || !(id = mod_lookup(head, nm, sizeof(nm)))) continue;
                    snprintf(tgt, sizeof(tgt), "%s", q + k);
                    who = FHM_NAMED;
                    target_given = 1;
                }
            }
            struct fhmod m;
            memset(&m, 0, sizeof(m));
            m.id = id;
            m.level = level - 1;
            m.who = who;
            m.life = life;
            snprintf(m.target, sizeof(m.target), "%s", who == FHM_NAMED ? tgt : "");
            snprintf(m.name, sizeof(m.name), "%s", nm);
            if (!id) {
                snprintf(msg, sizeof(msg), "No modifier '%s' (names as in the arcade builder, e.g. Burns to death)", q);
                console_print(console, msg);
            } else if (is_add) {
                mods_add_entry(&m, msg, sizeof(msg));
                console_print(console, msg);
            } else if (live && g_link_role == 2) {            /* fh_selfmods: ask the host, for yourself */
                fhu_self_request(&m, FHE_REMOVE, msg, sizeof(msg));
                console_print(console, msg);
            } else {
                /* remove from the list: entries of this modifier (only that target if one was given) */
                int removed = 0;
                MODS_W_BEGIN;
                for (LONG i = 0; i < g_mods_n; ) {
                    struct fhmod *x = &g_mods[i];
                    int hit = x->id == id && (!target_given || (x->who == who &&
                              (who != FHM_NAMED || !_stricmp(x->target, tgt))));
                    if (hit) {
                        for (LONG j = i; j + 1 < g_mods_n; j++) g_mods[j] = g_mods[j + 1];
                        g_mods_n = g_mods_n - 1;
                        removed++;
                    } else i++;
                }
                MODS_W_END;
                if (live && mods_schedule(&m, FHE_REMOVE))
                    snprintf(msg, sizeof(msg), "Removing %s from %s in 1 second.", nm, mods_target_text(&m));
                else if (live)
                    snprintf(msg, sizeof(msg), "Too many changes in this match (max %d).", FHE_MAX);
                else
                    snprintf(msg, sizeof(msg), removed ? "Removed %s from the list." : "%s isn't in the list.", nm);
                console_print(console, msg);
            }
        } else {
            if (g_link_role == 2) {
                if (!g_hmods_at) console_print(console, "The host's modifier list hasn't come yet.");
                else {
                    snprintf(msg, sizeof(msg), "In someone's session: using the host's list (%u.%u.%u.%u), %ld modifier(s):",
                             g_hmods_ip >> 24, (g_hmods_ip >> 16) & 0xFF, (g_hmods_ip >> 8) & 0xFF, g_hmods_ip & 0xFF, (long)g_hmods_n);
                    console_print(console, msg);
                    struct fhmod hl[FHM_MAX];
                    MODS_R_BEGIN;
                    LONG hn = g_hmods_n > FHM_MAX ? FHM_MAX : g_hmods_n;
                    for (LONG i = 0; i < hn; i++) hl[i] = g_hmods[i];
                    MODS_R_END;
                    for (LONG i = 0; i < hn; i++) {
                        snprintf(msg, sizeof(msg), "  %s level %d, for %s%s", hl[i].name, hl[i].level + 1,
                                 mods_target_text(&hl[i]), hl[i].life ? ", until they die" : "");
                        console_print(console, msg);
                    }
                }
                console_print(console, "This PC's own list:");
            }
            if (!g_mods_n) console_print(console, "No modifiers. fh_mods add <name> [1-3] [who] [life]");
            for (LONG i = 0; i < g_mods_n; i++) {
                snprintf(msg, sizeof(msg), "%ld. %s level %d, for %s%s", (long)i + 1, g_mods[i].name, g_mods[i].level + 1,
                         mods_target_text(&g_mods[i]), g_mods[i].life ? ", until they die" : "");
                console_print(console, msg);
            }
            if (live && g_mev_n) {
                snprintf(msg, sizeof(msg), "Changes made during this match: %ld", (long)g_mev_n);
                console_print(console, msg);
            }
        }
    } else if ((a = fh_word(line, "fh_overlay"))) {
        static const char *const pages[] = { "settings", "arcade", "moves", "gear", "looks", "modifiers" };   /* TOOL_* order */
        int pg = -1;
        for (int i = 0; i < 6; i++) if (!_stricmp(a, pages[i])) pg = i;
        if (pg >= 0) { overlay_open_tool_top(pg); console_print(console, "Overlay open on that page (Esc goes back)."); }
        else if (*a) console_print(console, "Usage: fh_overlay [settings | moves | gear | modifiers | looks | arcade]");
        else {
            overlay_set_mode(overlay_mode() ? 0 : 1);
            console_print(console, overlay_mode() ? "Overlay open (Esc closes it)." : "Overlay closed.");
        }
    } else if ((a = fh_word(line, "fh_devnames"))) {
        while (*a == ' ') a++;
        if (*a == '1' || *a == '0') g_devnames = *a == '1';
        else g_devnames = !g_devnames;
        int open = dev_refresh();           /* rebuild the list now (goes back to the first location) */
        snprintf(msg, sizeof(msg), g_devnames ? "fh_devnames 1%s"
                                              : "fh_devnames 0%s",
                 open ? "" : " (shows when you change World Context)");
        console_print(console, msg);
    } else if ((a = fh_word(line, "fh_phasewatch"))) {        /* diagnostic */
        while (*a == ' ') a++;
        InterlockedExchange(&g_phase_watch, *a != '0');
        console_print(console, g_phase_watch ? "Phase watch on (fh_console.log)." : "Phase watch off.");
    } else if ((a = fh_word(line, "fh_holdround"))) {         /* diagnostic */
        while (*a == ' ') a++;
        InterlockedExchange(&g_round_hold, *a == '1' ? 1 : *a == '2' ? 2 : 0);
        console_print(console, g_round_hold == 1 ? "Round hold on: the round end waits with the winner standing."
                             : g_round_hold == 2 ? "Round hold on: the next round waits in the pause." : "Round hold off.");
    } else if ((a = fh_word(line, "fh_soundlog"))) {          /* diagnostic */
        int n = atoi(a);
        if (*a == 0 || n < 0) n = 200;
        InterlockedExchange(&g_sound_log, n);
        snprintf(msg, sizeof(msg), n ? "Logging the next %d sound events to fh_console.log." : "Sound log off.", n);
        console_print(console, msg);
    } else if ((a = fh_word(line, "fh_soundplay"))) {         /* diagnostic, not listed */
        uint32_t id = (uint32_t)strtoul(a, NULL, 10);
        uint64_t obj = 0;
        for (LONG i = 0; i < g_snd_nseen && i < SND_SEEN; i++) if (g_snd_seen[i].id == id) obj = g_snd_seen[i].obj;
        if (!orig_SoundPost) snprintf(msg, sizeof(msg), "Sound hook not installed.");
        else if (!obj || !rd_ok((void *)(uintptr_t)obj, 0x28) || *(uint32_t *)(uintptr_t)(obj + 8) != id)
            snprintf(msg, sizeof(msg), "Sound %u not seen yet (fh_soundlog first).", id);
        else {
            uint64_t r = orig_SoundPost(obj, 0, 0, 0, 0, 0, 0, 0);
            snprintf(msg, sizeof(msg), "Played sound %u (result %llu).", id, (unsigned long long)r);
        }
        console_print(console, msg);
    } else if ((a = fh_word(line, "fh_location"))) {
        cmd_location(console, msg, sizeof(msg));
    } else if ((a = fh_word(line, "fh_worlds"))) {
        /* diagnostic: dump the world/location data behind the dev Create Match menu */
        worlds_dump(msg, sizeof(msg));
        console_print(console, msg);
    } else if ((a = fh_word(line, "fh_menu"))) {
        /* the menu fix by hand: empty map without buttons after leaving a mode */
        while (*a == ' ') a++;
        if (!*a || !strncmp(a, "single", 6)) {
            int ok = singleplayer_menu_restore("fh_menu singleplayer");
            console_print(console, ok ? "Singleplayer menu opened." : "Singleplayer menu could not be opened here.");
        } else if (!strncmp(a, "multi", 5)) {
            char ok = orig_FlowPost ? orig_FlowPost(g_game_base + MSG_PLAYMENU_MULTIPLAYER, NULL) : 0;
            console_print(console, ok ? "Multiplayer menu opened." : "Multiplayer menu could not be opened here.");
        } else {
            console_print(console, "Usage: fh_menu [singleplayer | multiplayer]  (when the map shows no buttons)");
        }
    } else if ((a = fh_word(line, "fh_afkkick"))) {
        v = fh_bool_arg(a);
        if (v == -2) console_print(console, "Usage: fh_afkkick <1 | 0>");
        else if (v >= 0) {
            g_afk_kick = v;
            *(volatile uint8_t *)(g_game_base + 0x04632564) = v ? 0 : 1;
        }
        if (v != -2) fh_show_afkkick(console, msg, sizeof(msg));
    } else if ((a = fh_word(line, "fh_arcade"))) {
        char name[64] = "";
        if (!_stricmp(a, "/play")) {               /* developer: what the Weekly card's button does (FUN_1418d0064) */
            int r = ((int (*)(void *, uint32_t))(g_game_base + 0x01A5EB38))(*(void **)(g_game_base + 0x046D7AD8), 0);
            snprintf(msg, sizeof(msg), "fh_arcade /play: %d (0 = started)", r);
            console_print(console, msg);
        } else if (sscanf(a, "%63s", name) == 1) {
            if (fh_is_off(name)) strcpy(name, "off");
            arcade_custom_load(name, msg, sizeof(msg));
            console_print(console, msg);
        } else {
            console_print(console, "Usage: fh_arcade <quest name> | 0  (shows on the Weekly card, 0 = the real weekly)");
            char pattern[MAX_PATH];
            inventory_save_path(pattern, sizeof(pattern), "..\\custom_arcade\\*.json");
            WIN32_FIND_DATAA fd;
            HANDLE h = FindFirstFileA(pattern, &fd);
            if (h == INVALID_HANDLE_VALUE) {
                console_print(console, "No custom quests yet (make them in OfflineTool.exe, Arcade tab)");
            } else {
                char all[4000];
                int k = snprintf(all, sizeof(all), "Your quests: "), q = 0;
                do {
                    char *dot = strrchr(fd.cFileName, '.');
                    if (dot) *dot = 0;
                    if (k < (int)sizeof(all) - 300) k += snprintf(all + k, sizeof(all) - k, "%s%s", q++ ? ", " : "", fd.cFileName);
                } while (FindNextFileA(h, &fd));
                FindClose(h);
                console_print(console, all);
            }
        }
    } else if ((a = fh_word(line, "fh_gear"))) {
        fh_gear(console, a);
    } else if ((a = fh_word(line, "fh_move"))) {
        moves_command(console, a);
    } else if ((a = fh_word(line, "fh_hwwatch"))) {
        hwwatch_command(console, a);
    } else if ((a = fh_word(line, "fh_matchwatch"))) {
        matchwatch_command(console, a);
    } else if ((a = fh_word(line, "fh_flow"))) {
        flow_command(console, a);
    } else if ((a = fh_word(line, "fh_match"))) {        /* developer, flowcmd.c */
        match_command(console, a);
    } else if ((a = fh_word(line, "fh_pad"))) {          /* developer, flowcmd.c */
        pad_command(console, a);
    } else if ((a = fh_word(line, "fh_lan"))) {          /* developer, flowcmd.c */
        lan_command(console, a);
    } else if ((a = fh_word(line, "fh_autostart"))) {
        autostart_command(console);
    } else if ((a = fh_word(line, "fh_clothfix"))) {      /* developer, clothfix.c */
        clothfix_command(console, a);
    } else if ((a = fh_word(line, "fh_profile"))) {       /* developer, profile.c */
        profile_command(console, a);
    } else if ((a = fh_word(line, "fh_revengetest"))) {   /* developer, bigfix.c */
        revengetest_command(console, a);
    } else if ((a = fh_word(line, "fh_looks"))) {
        looks_command(console, a);
    } else if ((a = fh_word(line, "fh_oldmoves"))) {
        oldmoves_command(console, a);
    } else if ((a = fh_word(line, "fh_ornament"))) {
        ornament_command(console, a);
    } else if ((a = fh_word(line, "fh_storyunlock"))) {
        storyunlock_command(console, a);
    } else if ((a = fh_word(line, "fh_storyhero"))) {
        storyhero_command(console, a);
    } else if ((a = fh_word(line, "fh_apollyon"))) {
        apollyon_command(console, a);
    } else if ((a = fh_word(line, "fh_npcmoves"))) {
        npcmoves_command(console, a);
    } else if ((a = fh_word(line, "fh_menuscene"))) {
        menuscene_command(console, a);
    } else if ((a = fh_word(line, "fh_movelog"))) {
        movelog_command(console, a);
    } else if ((a = fh_word(line, "fh_fighters"))) {
        fighters_command(console, a);
    } else if ((a = fh_word(line, "fh_feat"))) {
        feat_command(console, a);
    } else if ((a = fh_word(line, "fh_keepround"))) {     /* developer, roundkeep.c */
        keepround_command(console, a);
    } else if ((a = fh_word(line, "fh_bots"))) {     /* botspawn.c */
        bots_command(console, a);
    } else if ((a = fh_word(line, "fh_uikey"))) {        /* developer, overlay.cpp */
        char k[24] = ""; int ms = 80;
        sscanf(a, "%23s %d", k, &ms);
        if (k[0]) overlay_devkey(k, ms < 20 ? 20 : ms > 5000 ? 5000 : ms);
        console_print(console, "fh_uikey <a-z | 0-9 | enter | esc | up | down | left | right | shift | ctrl | space | del | tab | f1 | lmb | rmb | mmb | wheel+ | wheel- | at:x,y | turn:x,y> [ms]: for the overlay only");
    } else if ((a = fh_word(line, "fh_shot"))) {         /* developer, overlay.cpp */
        overlay_shot(a[0] ? a : "fh_shot.bmp");
        console_print(console, "fh_shot: the next frame is saved (fh_shot.bmp in the game folder, or the path you give)");
    } else if ((a = fh_word(line, "fh_fighter"))) {      /* developer, fighters.c */
        fighter_command(console, a);
    } else if ((a = fh_word(line, "fh_rule"))) {         /* developer, rules.c */
        rule_command(console, a);
    } else if ((a = fh_word(line, "fh_hud"))) {          /* developer, hud.c */
        hud_command(console, a);
    } else if ((a = fh_word(line, "fh_camera"))) {       /* developer, camera.c */
        camera_command(console, a);
    } else if ((a = fh_word(line, "fh_spectate"))) {     /* ffa.c */
        spectate_command(console, a);
    } else if ((a = fh_word(line, "fh_ffa"))) {          /* developer, ffa.c */
        ffa_command(console, a);
    } else if ((a = fh_word(line, "fh_prop"))) {         /* props.c */
        prop_command(console, a);
    } else if ((a = fh_word(line, "fh_boosts"))) {       /* developer, boosts.c */
        boosts_command(console, a);
    } else if ((a = fh_word(line, "fh_respawn"))) {      /* developer */
        respawn_command(console, a);
    } else if ((a = fh_word(line, "fh_timer"))) {        /* developer: the round's time in seconds */
        timer_command(console, a);
    } else if ((a = fh_word(line, "fh_teleport"))) {
        teleport_command(console, a);
    } else if ((a = fh_word(line, "fh_modlist"))) {
        modlist_command(console, a);
    } else if ((a = fh_word(line, "fh_enemyemotes"))) {
        enemyemotes_command(console, a);
    } else if ((a = fh_word(line, "fh_emote"))) {
        emote_command(console, a);
    } else if ((a = fh_word(line, "fh_fxlog"))) {
        fxlog_command(console, a);
    } else if ((a = fh_word(line, "fh_loadset"))) {
        loadset_command(console, a);
    } else if ((a = fh_word(line, "fh_rootset"))) {
        rootset_command(console, a);
    } else if ((a = fh_word(line, "fh_input"))) {
        input_command(console, a);
    } else if ((a = fh_word(line, "fh_help"))) {
        help_command(console, a);
    } else {
        char w[48] = "";
        sscanf(line, "%47s", w);
        snprintf(msg, sizeof(msg), "No command '%s' (fh_help)", w);
        console_print(console, msg);
    }
}

/* Typed lines: Enter runs FUN_1406d3664(console, console+0x90), which ends
 * with FUN_1406d2908(console, line) = add the line to the Up/Down history.
 * fh_ lines are answered here, so that step is done here too. */
static char hook_ConsoleExec(void *console, const char *line) {
    const char *p = line;
    while (p && (*p == ' ' || *p == '\t')) p++;
    if (p && !_strnicmp(p, "fh_", 3)) {
        fh_command(console, p);
        ((void (*)(void *, const char *))(g_game_base + 0x006D2908))(console, line);
        return 1;
    }
    return g_ConsoleExec(console, line);
}

/* Registers the fh_* commands in the console's command list (console +0x2A8
 * array of 16-byte entries {name engine string, command object}, count at
 * +0x2B0), so autocomplete and help know them. Command objects are a vtable
 * (+0x00 dtor, +0x08 description, +0x10 help, +0x18 category, +0x20 arg
 * count, +0x28 arg(i) -> {u32, name chars}, +0x30 execute) plus two list
 * links. Execution never reaches them: hook_ConsoleExec answers first. */
struct fh_arg { uint32_t kind; char name[28]; };
struct fh_cmd { void **vtbl; void *link[2]; const char *name; const char *help; const struct fh_arg *arg; int args; };      /* args: how many at arg, 0 = one */
static void *fh_vt_dtor(struct fh_cmd *c, int flags) { (void)flags; return c; }
static const char *fh_vt_help(struct fh_cmd *c) { return c->help; }
static int fh_vt_category(struct fh_cmd *c) { (void)c; return 5; }
static int fh_vt_argc(struct fh_cmd *c) { return !c->arg ? 0 : c->args ? c->args : 1; }
static const struct fh_arg *fh_vt_arg(struct fh_cmd *c, int i) { return c->arg && i > 0 && i < c->args ? c->arg + i : c->arg; }
static int fh_vt_exec(struct fh_cmd *c) { (void)c; return 1; }
static void *fh_vtable[7] = { (void *)fh_vt_dtor, (void *)fh_vt_help, (void *)fh_vt_help, (void *)fh_vt_category,
                              (void *)fh_vt_argc, (void *)fh_vt_arg, (void *)fh_vt_exec };
static const struct fh_arg fh_arg_players = { 0, "0-32" };
static const struct fh_arg fh_arg_humans = { 0, "1-32" };
static const struct fh_arg fh_arg_overlay = { 0, "page" };
static const struct fh_arg fh_arg_delay = { 0, "0-300" };
static const struct fh_arg fh_arg_voices = { 0, "32-1024|auto|0" };
static const struct fh_arg fh_arg_teamsize[] = { { 0, "team 1-4" }, { 0, "0-32" } };
static const struct fh_arg fh_arg_soundlimits = { 0, "auto|global|all|none|0" };
static const struct fh_arg fh_arg_soundthr = { 0, "-96 to 0|default" };
static const struct fh_arg fh_arg_npcmoves = { 0, "guardian|captain|king|0" };
static const struct fh_arg fh_arg_menuscene = { 0, "number|0|list" };
static const struct fh_arg fh_arg_teleport[] = { { 0, "who" }, { 0, "to whom|x y z" } };
static const struct fh_arg fh_arg_emote = { 0, "name|1-4|list" };
static const struct fh_arg fh_arg_movelog = { 0, "1|all|0" };
static const struct fh_arg fh_arg_onoff2 = { 0, "auto|1|0" };
static const struct fh_arg fh_arg_quest = { 0, "quest name|0" };
static const struct fh_arg fh_arg_coop = { 0, "1|0" };
static const struct fh_arg fh_arg_menu = { 0, "singleplayer|multiplayer" };
static const struct fh_arg fh_arg_mods[] = { { 0, "add|remove|clear|on|list" }, { 0, "name" }, { 0, "1-3" }, { 0, "who" } };
static const struct fh_arg fh_arg_conkey = { 0, "key|default" };
static const struct fh_arg fh_arg_onoff = { 0, "1|0" };
static const struct fh_arg fh_arg_hero = { 0, "hero|0" };
static const struct fh_arg fh_arg_apo = { 0, "1|0|sword beta|sword story" };
static const struct fh_arg fh_arg_gear[] = { { 0, "hero" }, { 0, "setting" }, { 0, "value" } };
static const struct fh_arg fh_arg_gamemode = { 0, "name|0" };
static const struct fh_arg fh_arg_hold = { 0, "1|2|0" };
static const struct fh_arg fh_arg_count = { 0, "count|0" };
static const struct fh_arg fh_arg_soundid = { 0, "sound id" };
static const struct fh_arg fh_arg_orn = { 0, "hero 0-4 setting value" };
static const struct fh_arg fh_arg_move = { 0, "reload|list|set|anim|link" };
/* the console shows " <name>" for each that isn't typed yet (FUN_1406d3360) */
static const struct fh_arg fh_arg_bots[] = { { 0, "add|remove|change|kinds" }, { 0, "team" }, { 0, "how many|character" } };
static const struct fh_arg fh_arg_prop[] = { { 0, "add|move|tilt|link|remove" }, { 0, "name|number|all" }, { 0, "x y z heading size" } };
static struct fh_cmd fh_cmds[] = {
    { fh_vtable, { 0, 0 }, "fh_maxplayers", "Players per team in every match (0 = game default)", &fh_arg_players },
    { fh_vtable, { 0, 0 }, "fh_bots", "Bots in a running match (host): add 2, add 2 Ragnar, remove 2, change <name>, kinds [text] = who can come", fh_arg_bots, 3 },
    { fh_vtable, { 0, 0 }, "fh_prop", "Objects in a running match (host): add <name>, move, tilt, link, remove <n | all>, list, save, load", fh_arg_prop, 3 },
    { fh_vtable, { 0, 0 }, "fh_startdelay", "Extra seconds before the first round (0 = off)", &fh_arg_delay },
    { fh_vtable, { 0, 0 }, "fh_teamsize", "Players in one team: <team> <size>, size 0 = as fh_maxplayers; 0 alone = all teams", fh_arg_teamsize, 2 },
    { fh_vtable, { 0, 0 }, "fh_humans", "Player slots, bots get the rest of 64 (normal 16; 1 = 32v32 with bots). In the menu", &fh_arg_humans },
    { fh_vtable, { 0, 0 }, "fh_looks", "Mixed looks: any hero's armor, weapon and skin on any hero (choose in fh_overlay looks; saved)", &fh_arg_onoff },
    { fh_vtable, { 0, 0 }, "fh_oldmoves", "Your hero's moves from the game's launch (the 12 launch heroes)", &fh_arg_onoff },
    { fh_vtable, { 0, 0 }, "fh_spectate", "After your fall you can watch everybody, also enemies", &fh_arg_onoff },
    { fh_vtable, { 0, 0 }, "fh_ornament", "Mixed looks: move, turn and resize a hero's ornament, and wear up to four more (also other heroes')", &fh_arg_orn },
    { fh_vtable, { 0, 0 }, "fh_storyunlock", "Every mission of the story is open (saved); 0 = as you finish them, from the next start", &fh_arg_onoff },
    { fh_vtable, { 0, 0 }, "fh_storyhero", "Play the story with another hero, with your own gear (until you close the game)", &fh_arg_hero },
    { fh_vtable, { 0, 0 }, "fh_apollyon", "Your Warden is Apollyon, the boss of the story; sword beta (normal) or sword story: which of her two swords", &fh_arg_apo },
    { fh_vtable, { 0, 0 }, "fh_npcmoves", "Your hero fights like the Breach guardian, a captain or the commander", &fh_arg_npcmoves },
    { fh_vtable, { 0, 0 }, "fh_menuscene", "The menu map's decorations and music of a live event, from the next start (list = all)", &fh_arg_menuscene },
    { fh_vtable, { 0, 0 }, "fh_movelog", "Move names on screen: 1 = yours, all = everyone's, 0 = off (saved)", &fh_arg_movelog },
    { fh_vtable, { 0, 0 }, "fh_emote", "Any emote of your hero: a name or part of it, 1-4 = the equipped ones, list", &fh_arg_emote },
    { fh_vtable, { 0, 0 }, "fh_enemyemotes", "1 = you can join the paired emotes of enemies too, not only of team mates (saved)", &fh_arg_onoff },
    { fh_vtable, { 0, 0 }, "fh_modlist", "The loaded mods, and the ones that failed", NULL },
    { fh_vtable, { 0, 0 }, "fh_teleport", "Any hero somewhere else: <who> to <whom>, or <who> <x> <y> <z> (me = you)", fh_arg_teleport, 2 },
    { fh_vtable, { 0, 0 }, "fh_fighters", "Every hero in the match: place, health, stamina, kills, feats", NULL },
    { fh_vtable, { 0, 0 }, "fh_soundducking", "0 = the announcer no longer quietens the fight; auto = off in big matches", &fh_arg_onoff2 },
    { fh_vtable, { 0, 0 }, "fh_soundthreshold", "Quieter sounds than this (dB) are silent, normal -48", &fh_arg_soundthr },
    { fh_vtable, { 0, 0 }, "fh_soundlimits", "Limit of equal sounds: auto = raised in big matches, 0 = the game's own", &fh_arg_soundlimits },
    { fh_vtable, { 0, 0 }, "fh_maxvoices", "Sounds playing at once (auto = more with bigger teams, 0 = normal 64)", &fh_arg_voices },
    { fh_vtable, { 0, 0 }, "fh_arcade", "Custom arcade quest on the Weekly card (0 = real weekly)", &fh_arg_quest },
    { fh_vtable, { 0, 0 }, "fh_mods", "Arcade modifiers in any match: add <name> [1-3] [who] [life], remove, clear, on, list, save, load", fh_arg_mods, 4 },
    { fh_vtable, { 0, 0 }, "fh_overlay", "The Unchained window, or one page: settings, moves, gear, modifiers, looks, arcade", &fh_arg_overlay },
    { fh_vtable, { 0, 0 }, "fh_gamemode", "A game mode of a mod (host): <name> or 0, alone = list", &fh_arg_gamemode },
    { fh_vtable, { 0, 0 }, "fh_selfmods", "Host: 1 = players can give themselves modifiers (saved)", &fh_arg_onoff },
    { fh_vtable, { 0, 0 }, "fh_devnames", "Readable World Locations in the dev Create Match menu", &fh_arg_onoff },
    { fh_vtable, { 0, 0 }, "fh_location", "Lists the World Locations of the dev Create Match menu", NULL },
    { fh_vtable, { 0, 0 }, "fh_menu","Reopen the singleplayer (default) or multiplayer menu when the map shows no buttons", &fh_arg_menu },
    { fh_vtable, { 0, 0 }, "fh_allowdiffver", "Host: 0 = only players with the same version of FHUnchained can join (default), 1 = everybody (saved)", &fh_arg_onoff },
    { fh_vtable, { 0, 0 }, "fh_closelobby", "Close your lobby (host): nobody else can join, whoever is in stays. 1 = closed, 0 = open", &fh_arg_onoff },
    { fh_vtable, { 0, 0 }, "fh_afkkick", "Kick players for inactivity (1 = on, 0 = off, default 0)", &fh_arg_onoff },
    { fh_vtable, { 0, 0 }, "fh_arcadecoop", "Host arcade quests as LAN-joinable co-op (1 = on, 0 = off)", &fh_arg_coop },
    { fh_vtable, { 0, 0 }, "fh_storycoop", "Host story missions as LAN-joinable co-op (1 = on, 0 = off)", &fh_arg_coop },
    { fh_vtable, { 0, 0 }, "fh_gear", "Gear, perks, looks and level of a hero, or of the one shown last (fh_gear help)", fh_arg_gear, 3 },
    { fh_vtable, { 0, 0 }, "fh_console", "Allow opening this console (1 = on, 0 = off; saved)", &fh_arg_onoff },
    { fh_vtable, { 0, 0 }, "fh_consolekey", "Key that opens this console, e.g. shift+` or f10 (default = `; saved)", &fh_arg_conkey },
    { fh_vtable, { 0, 0 }, "fh_holdround", "(diagnostic) Hold the round end: 1 = winner standing, 2 = in the pause, 0 = release", &fh_arg_hold },
    { fh_vtable, { 0, 0 }, "fh_phasewatch", "(diagnostic) Log round phase changes and what changes them: 1 = on, 0 = off", &fh_arg_onoff },
    { fh_vtable, { 0, 0 }, "fh_soundlog", "(diagnostic) Log the next n sound events the game plays (0 = off)", &fh_arg_count },
    { fh_vtable, { 0, 0 }, "fh_soundplay", "(diagnostic) Play a sound event seen by fh_soundlog: fh_soundplay <id>", &fh_arg_soundid },
    { fh_vtable, { 0, 0 }, "fh_move", "Move changes: damage, speed, animations, whole moves (alone = status)", &fh_arg_move },
    { fh_vtable, { 0, 0 }, "fh_help", "All commands; fh_help <command> = what it does", NULL },
};

static void fh_register_commands(void *console) {
    uint8_t *c = (uint8_t *)console;
    EnterCriticalSection((LPCRITICAL_SECTION)console);
    for (size_t k = 0; k < sizeof(fh_cmds) / sizeof(fh_cmds[0]); k++) {
        unsigned count = *(unsigned *)(c + 0x2b0) & 0x3fff;
        uint8_t **arr = *(uint8_t ***)(c + 0x2a8);
        int present = 0;
        for (unsigned i = 0; arr && i < count; i++) {
            uint32_t *name = arr[i] ? *(uint32_t **)arr[i] : NULL;
            if (name && !strcmp((const char *)name + 0xC, fh_cmds[k].name)) present = 1;
        }
        if (present) continue;
        void **entry = calloc(1, 16);
        if (!entry) break;
        conlog("~ settings: registered console command %s", fh_cmds[k].name);
        ((void (*)(void **, const char *))(g_game_base + 0x0030033C))(&entry[0], fh_cmds[k].name);
        entry[1] = &fh_cmds[k];
        ((void (*)(void *, void ***, int))(g_game_base + 0x0030DB04))(c + 0x2a8, (void ***)&entry, 0);
    }
    fhu_register_mod_commands(console);
    LeaveCriticalSection((LPCRITICAL_SECTION)console);
}

/* The game closes: its console frees the command list's entries with the game's allocator (FUN_1406cef80). Ours come from calloc, which
 * crashed the closing game (2026-12-19), so they are taken out first. */
static int fhu_is_mod_command(const void *cmd);  /* fhu_core.inc.c */
typedef void (*pfn_ConsoleDown)(void *console);
static pfn_ConsoleDown orig_ConsoleDown;
static void hook_ConsoleDown(void *console) {
    uint8_t *c = (uint8_t *)console;
    void ***arr = *(void ****)(c + 0x2a8);
    uint32_t n = *(uint32_t *)(c + 0x2b0) & 0x3fff, k = 0;
    g_console_obj = NULL;
    g_closing = 1;
    for (uint32_t i = 0; arr && i < n; i++) {
        uint8_t *cmd = arr[i] ? (uint8_t *)arr[i][1] : NULL;
        if (cmd && ((cmd >= (uint8_t *)fh_cmds && cmd < (uint8_t *)fh_cmds + sizeof(fh_cmds)) || fhu_is_mod_command(cmd))) continue;
        arr[k++] = arr[i];
    }
    *(uint32_t *)(c + 0x2b0) = (*(uint32_t *)(c + 0x2b0) & ~0x3fffu) | k;
    conlog("~ settings: the console closes, %u of our commands taken out", n - k);
    orig_ConsoleDown(console);
}

static void ffa_install(uint8_t *base);
static void mw_install(uint8_t *base, const char *ini);
static void fxpool_install(uint8_t *base);
static void rules_install(uint8_t *base);
static void fighters_install(uint8_t *base);
static void featlock_install(uint8_t *base);     /* featgive.c (after this file's own code) */
static int install_control_channel(uint8_t *base) {
    static const uint8_t upd_expect[] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20 };
    static const uint8_t add_expect[] = { 0x48, 0x89, 0x5C, 0x24, 0x08 };

    char dir[MAX_PATH];
    GetModuleFileNameA(NULL, dir, MAX_PATH);
    char *sl = strrchr(dir, '\\');
    if (sl) *(sl + 1) = 0;
    snprintf(g_cmd_path, MAX_PATH, "%sfh_cmd.txt", dir);
    snprintf(g_cmd_taken, MAX_PATH, "%sfh_cmd.taken", dir);
    char conpath[MAX_PATH];
    snprintf(conpath, MAX_PATH, "%s%s", dir, log_error_window() ? "fh_console_error.log" : "fh_console.log");      /* (the game starts itself again only to say that it crashed: the log that says why has to stay) */
    if (!log_error_window()) log_keep(conpath);      /* the one of the last start goes to FHUnchained\\logs */
    g_conlog = fopen(conpath, "w");
    char own[MAX_PATH];
    game_dir_file(own, "version.dll");
    if (g_conlog) log_first_lines(g_conlog, lc_file(own));
    DeleteFileA(g_cmd_path);

    g_ConsoleExec = (pfn_ConsoleExec)(base + 0x006D3664);
    static const uint8_t down_expect[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10 };
    orig_ConsoleDown = (pfn_ConsoleDown)install_detour_to((void **)&orig_ConsoleDown, base + 0x006CEF80, down_expect, sizeof(down_expect), (void *)hook_ConsoleDown, "ConsoleDown");

    orig_ConsoleAddLine = (pfn_ConsoleAddLine)install_detour_to((void **)&orig_ConsoleAddLine,
        base + 0x006D26E8, add_expect, sizeof(add_expect), (void *)hook_ConsoleAddLine, "ConsoleAddLine");
    orig_ConsoleUpdate = (pfn_ConsoleUpdate)install_detour_to((void **)&orig_ConsoleUpdate,
        base + 0x006CF1C0, upd_expect, sizeof(upd_expect), (void *)hook_ConsoleUpdate, "ConsoleUpdate");
    if (!orig_ConsoleUpdate) return 0;

    static const uint8_t post_expect[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10 };
    orig_FlowPost = (pfn_FlowPost)install_detour_to((void **)&orig_FlowPost,
        base + 0x00D11C30, post_expect, sizeof(post_expect), (void *)hook_FlowPost, "FlowPost");
    flowcmd_install(base);                     /* fh_autostart: press start without input (dev, flowcmd.c) */

    /* Offline settings commands (fh_*) typed in the tilde console. The
     * control channel keeps calling the original through the trampoline. */
    static const uint8_t exec_expect[] = { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x55, 0x56, 0x57, 0x48, 0x8B, 0xEC };
    pfn_ConsoleExec tramp = (pfn_ConsoleExec)install_detour_to((void **)&g_ConsoleExec,
        base + 0x006D3664, exec_expect, sizeof(exec_expect), (void *)hook_ConsoleExec, "ConsoleExec");
    if (!tramp) g_ConsoleExec = (pfn_ConsoleExec)(base + 0x006D3664);
    static const uint8_t addteam_expect[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10 };
    orig_AddTeam = (pfn_AddTeam)install_detour_to((void **)&orig_AddTeam,
        base + 0x00B68C94, addteam_expect, sizeof(addteam_expect), (void *)hook_AddTeam, "AddTeam");
    teamsel_install(base);
    storywait_install(base);
    storyunlock_install(base);
    closelobby_install(base);
    diffver_install(base);
    /* cmp dword [rcx+0x508],-1 / mov r8d,edx (no relative operands) */
    static const uint8_t start_expect[] = { 0x83, 0xB9, 0x08, 0x05, 0x00, 0x00, 0xFF, 0x44, 0x8B, 0xC2 };
    orig_StartTime = (pfn_StartTime)install_detour_to((void **)&orig_StartTime,
        base + 0x00BAE7E4, start_expect, sizeof(start_expect), (void *)hook_StartTime, "MatchStartTime");
    /* mov [rsp+8],rbx / mov [rsp+0x10],rbp */
    if (!g_sound_vanilla && g_sound_hooks) {
    /* audio request callback FUN_140dd9b30: push rbx / sub rsp,0x40 */
    static const uint8_t areq_expect[] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x40 };
    orig_AudioReq = (pfn_AudioReq)install_detour_to((void **)&orig_AudioReq,
        base + 0x00DD9B30, areq_expect, sizeof(areq_expect), (void *)hook_AudioReq, "SoundAudioRequest");
    /* audio job completion FUN_140dd9bf8: mov [rsp+8],rbx / mov [rsp+0x10],rsi */
    static const uint8_t adone_expect[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10 };
    orig_AudioDone = (pfn_AudioDone)install_detour_to((void **)&orig_AudioDone,
        base + 0x00DD9BF8, adone_expect, sizeof(adone_expect), (void *)hook_AudioDone, "SoundAudioJobDone");
    /* sub rsp,0x58 / movzx r8d,word [rcx+0xA6] */
    static const uint8_t limmax_expect[] = { 0x48, 0x83, 0xEC, 0x58, 0x44, 0x0F, 0xB7, 0x81, 0xA6, 0x00, 0x00, 0x00 };
    orig_LimitMax = (pfn_LimitMax)install_detour_to((void **)&orig_LimitMax,
        base + 0x026D6450, limmax_expect, sizeof(limmax_expect), (void *)hook_LimitMax, "SoundLimitMax");
    /* mov r11,rsp / push rbp / push r12 / push r13 / push r15 */
    static const uint8_t limiter_expect[] = { 0x4C, 0x8B, 0xDC, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x57 };
    orig_Limiter = (pfn_Limiter)install_detour_to((void **)&orig_Limiter,
        base + 0x026B1FF0, limiter_expect, sizeof(limiter_expect), (void *)hook_Limiter, "SoundLimiter");
    /* Wwise PostEvent: mov [rsp+0x18],rsi / mov [rsp+0x20],rdi */
    static const uint8_t akpe_expect[] = { 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24, 0x20 };
    orig_AkPostEvent = (pfn_AkPostEvent)install_detour_to((void **)&orig_AkPostEvent,
        base + 0x0209F470, akpe_expect, sizeof(akpe_expect), (void *)hook_AkPostEvent, "SoundPostEvent");
    /* Wwise bank load: mov [rsp+0x20],r9d / mov [rsp+0x18],r8 / mov [rsp+8],rcx */
    static const uint8_t akbank_expect[] = { 0x44, 0x89, 0x4C, 0x24, 0x20, 0x4C, 0x89, 0x44, 0x24, 0x18, 0x48, 0x89, 0x4C, 0x24, 0x08 };
    orig_AkLoadBank = (pfn_AkLoadBank)install_detour_to((void **)&orig_AkLoadBank,
        base + 0x026A8BC0, akbank_expect, sizeof(akbank_expect), (void *)hook_AkLoadBank, "SoundLoadBank");
    }
    install_handle_guard(base);
    bigfix_install(base);
    report_guard_install(base);
    mod_places_install(base);
    if (g_set_cloth) clothfix_install(base);   /* off by default: the game's own code stays as it is */
    moves_install(base);                   /* move editor: track loaded move nodes */
    static const uint8_t ardy_expect[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10 };
    orig_AgentsReady = (pfn_AgentsReady)install_detour_to((void **)&orig_AgentsReady,
        base + 0x00B74D40, ardy_expect, sizeof(ardy_expect), (void *)hook_AgentsReady, "AgentsReady");
    botspawn_install(base);
    roundkeep_install(base);
    featlock_install(base);
    rules_install(base);
    fighters_install(base);
    ffa_install(base);
    fxpool_install(base);
    { char ini[MAX_PATH]; offline_ini_path(ini); mw_install(base, ini); }
    fm_install(base);
    static const uint8_t loc_expect[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x68, 0x10 };
    orig_LocText = (pfn_LocText)install_detour_to((void **)&orig_LocText,
        base + 0x006FE518, loc_expect, sizeof(loc_expect), (void *)hook_LocText, "LocText");
    player_names_load();
    static const uint8_t name_expect[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x30 };
    orig_LocalName = (pfn_LocalName)install_detour_to((void **)&orig_LocalName,
        base + 0x009B66B8, name_expect, sizeof(name_expect), (void *)hook_LocalName, "LocalName");
    static const uint8_t aidx_expect[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x55, 0x56, 0x57, 0x48, 0x8D, 0x6C, 0x24, 0xB9 };
    orig_AgentIndex = (pfn_AgentIndex)install_detour_to((void **)&orig_AgentIndex,
        base + 0x00B75FA8, aidx_expect, sizeof(aidx_expect), (void *)hook_AgentIndex, "AgentIndex");
    static const uint8_t rew_expect[] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x40, 0x4C, 0x8B, 0xC2, 0x8B, 0xD1 };
    orig_GetGameRewards = (pfn_GetGameRewards)install_detour_to((void **)&orig_GetGameRewards,
        base + 0x01D804D8, rew_expect, sizeof(rew_expect), (void *)hook_GetGameRewards, "GetGameRewards");
    static const uint8_t chaten_expect[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20 };
    orig_ChatEnabled = (pfn_ChatPriv)install_detour_to((void **)&orig_ChatEnabled,
        base + 0x01F37EA8, chaten_expect, sizeof(chaten_expect), (void *)hook_ChatEnabled, "IsTextChatEnabled");
    static const uint8_t chatal_expect[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18 };
    orig_ChatAllowed = (pfn_ChatPriv)install_detour_to((void **)&orig_ChatAllowed,
        base + 0x01F37FD8, chatal_expect, sizeof(chatal_expect), (void *)hook_ChatAllowed, "IsTextChatAllowed");
    static const uint8_t chnet_expect[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x68, 0x10, 0x48, 0x89, 0x70, 0x18, 0x57 };
    orig_ChatAllowedNet = (pfn_ChatPriv)install_detour_to((void **)&orig_ChatAllowedNet,
        base + 0x01F37F1C, chnet_expect, sizeof(chnet_expect), (void *)hook_ChatAllowedNet, "IsTextChatAllowedNet");
    static const uint8_t chlis_expect[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20 };
    orig_ChatListen = (pfn_ChatListen)install_detour_to((void **)&orig_ChatListen,
        base + 0x00FCBA14, chlis_expect, sizeof(chlis_expect), (void *)hook_ChatListen, "ChatWindowListen");
    orig_ChatDisplay = (pfn_ChatDisplay)install_detour_to((void **)&orig_ChatDisplay,
        base + 0x013654F8, chlis_expect, sizeof(chlis_expect), (void *)hook_ChatDisplay, "ChatDisplayPost");
    static const uint8_t chsub_expect[] = { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24, 0x20, 0x55 };
    orig_ChatSubmit = (pfn_ChatSubmit)install_detour_to((void **)&orig_ChatSubmit,
        base + 0x00FCBAD8, chsub_expect, sizeof(chsub_expect), (void *)hook_ChatSubmit, "ChatSubmit");
    static const uint8_t chsnd_expect[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x48, 0x89, 0x7C, 0x24, 0x18, 0x55 };
    orig_ChatSendGroup = (pfn_ChatScopeSend)install_detour_to((void **)&orig_ChatSendGroup,
        base + 0x00F6D2C4, chsnd_expect, sizeof(chsnd_expect), (void *)hook_ChatSendGroup, "ChatSendGroup");
    orig_ChatSendTeam = (pfn_ChatScopeSend)install_detour_to((void **)&orig_ChatSendTeam,
        base + 0x00F6D138, chsnd_expect, sizeof(chsnd_expect), (void *)hook_ChatSendTeam, "ChatSendTeam");
    orig_ChatSendAll = (pfn_ChatScopeSend)install_detour_to((void **)&orig_ChatSendAll,
        base + 0x00F6CFB0, chsnd_expect, sizeof(chsnd_expect), (void *)hook_ChatSendAll, "ChatSendAll");
    static const uint8_t sess_expect[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x18, 0x4C, 0x89, 0x48, 0x20, 0x89, 0x50, 0x10 };
    orig_SessChatSend = (pfn_SessChatSend)install_detour_to((void **)&orig_SessChatSend,
        base + 0x00BD7E98, sess_expect, sizeof(sess_expect), (void *)hook_SessChatSend, "SessionChatSend");
    static const uint8_t fhg_expect[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x8B, 0xC2 };
    orig_FetchHeroGear = (pfn_FetchHeroGear)install_detour_to((void **)&orig_FetchHeroGear,
        base + 0x009980C4, fhg_expect, sizeof(fhg_expect), (void *)hook_FetchHeroGear, "FetchHeroGear");
    static const uint8_t mv_expect[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10, 0x48, 0x89, 0x78, 0x18 };
    orig_ModifyVisual = (pfn_ModifyVisual)install_detour_to((void **)&orig_ModifyVisual,
        base + 0x009F93A8, mv_expect, sizeof(mv_expect), (void *)hook_ModifyVisual, "ModifyVisual");
    gear_load_heroes();
    static const uint8_t botslot_expect[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x30 };
    orig_BotForSlot = (pfn_BotForSlot)install_detour_to((void **)&orig_BotForSlot,
        base + 0x0171A05C, botslot_expect, sizeof(botslot_expect), (void *)hook_BotForSlot, "BotForSlot");

    CreateThread(NULL, 0, CmdPollThread, NULL, 0, NULL);
    conlog("control channel ready: write commands to %s", g_cmd_path);
    patch_log("CONTROL CHANNEL: %s -> console, output -> %s\n", g_cmd_path, conpath);
    return 1;
}

/* ---- Register the local player with Storm before the LAN party ---------- */
typedef void *(*pfn_CreateLanSession)(void *storm, void *result, void *out);
typedef char (*pfn_IsEngineStarted)(void *storm);
static pfn_CreateLanSession orig_CreateLanSession = NULL;
static pfn_IsEngineStarted g_IsEngineStarted = NULL;
static pfn_GetStormFacade g_GetStormFacade = NULL;
static pfn_AuthState g_EchoPlayerAdd = NULL;
static volatile LONG g_echo_done = 0;

/* The AuthFlow's State_EchoPlayerAdd handler writes the local player's
 * identity into Storm's local peer descriptor; without it the group member
 * has NetworkPlayerId -1 and the UI never leaves "Joining Group". Run it once,
 * the first time the GroupService tries to create its LAN session with the
 * Storm engine started. */
static void *hook_CreateLanSession(void *storm, void *result, void *out) {
    if (!g_echo_done && g_authflow) {
        void *facade = g_GetStormFacade();
        if (facade && g_IsEngineStarted(facade) &&
            InterlockedCompareExchange(&g_echo_done, 1, 0) == 0) {
            patch_log("Storm started: running EchoPlayerAdd (authflow=%p)\n", g_authflow);
            g_EchoPlayerAdd(g_authflow);
            patch_log("EchoPlayerAdd done\n");
        }
    }
    return orig_CreateLanSession(storm, result, out);
}

/* ---- Engine internal log capture ----------------------------------------- */
static FILE *g_gamelog = NULL;
static CRITICAL_SECTION g_gamelog_lock;
static DWORD g_gamelog_last_flush = 0;
static long long g_gamelog_bytes = 0;
#define GAMELOG_MAX_BYTES (512LL * 1024 * 1024)

static int plausible_ptr(const void *p) { return (uintptr_t)p > 0x10000; }

/* Replaces FUN_140657f9c(lock, level, category, flags, message, extra).
 * *category is the category name; message is already formatted. The original
 * is not called: in retail it only feeds internal listeners, and level 4 can
 * hit assert/debug-break paths now that every category is forced on. */
static void hook_engine_log(void *lock, int level, const char **category,
                            unsigned *flags, const char *msg, void *extra) {
    (void)lock; (void)flags; (void)extra;
    if (!plausible_ptr(msg)) msg = "(null)";
    profile_note(msg);
    worldmap_state_line(msg);
    /* The automatic 15 s skip is off: DEV CHEATS > Account > Unlock Progression
     * + Generate All Gear Locally makes the real "final look" screen work.
     * `!charsel` still arms the skip by hand. */
    if (strstr(msg, "GameplaySession")) {
        if (g_charsel_patched && strstr(msg, "Character selection skipped"))
            charsel_set_skip(0);
        else if (strstr(msg, "'Shutting Down'"))
            g_charsel_deadline = 0;
    }
    if (!g_gamelog || g_gamelog_bytes > GAMELOG_MAX_BYTES) return;
    const char *cat = (plausible_ptr(category) && plausible_ptr(*category)) ? *category : "?";
    char st[40];
    log_stamp(st, sizeof(st));
    EnterCriticalSection(&g_gamelog_lock);
    int n = fprintf(g_gamelog, "%s[T%05lu][L%d][%.40s] %.1000s\n", st, GetCurrentThreadId(), level, cat, msg);
    if (n > 0) g_gamelog_bytes += n;
    DWORD now = GetTickCount();
    if (now - g_gamelog_last_flush > 250) { fflush(g_gamelog); g_gamelog_last_flush = now; }
    LeaveCriticalSection(&g_gamelog_lock);
}

static int install_engine_log_capture(uint8_t *base) {
    uint8_t *gate = base + 0x00650E0C;
    uint8_t *writer = base + 0x00657F9C;
    static const uint8_t gate_expect[] = { 0x32, 0xC0, 0x38, 0x41, 0x18, 0x74 };
    static const uint8_t writer_expect[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x10 };
    if (memcmp(gate, gate_expect, sizeof(gate_expect)) != 0 ||
        memcmp(writer, writer_expect, sizeof(writer_expect)) != 0) {
        patch_log("LOGCAPTURE SKIPPED: unexpected bytes\n");
        return 0;
    }

    char path[MAX_PATH];
    GetModuleFileNameA(NULL, path, MAX_PATH);
    char *s = strrchr(path, '\\');
    if (s) *(s + 1) = 0;
    strcat(path, "game_internal.log");
    /* game_log = 0: the hook stays (profile save, character select), only the
     * file isn't written. */
    if (log_error_window()) {
        /* (the crashed game's log stays) */
    } else if (g_set_gamelog) {
        log_keep(path);
        g_gamelog = fopen(path, "w");
        if (g_gamelog) setvbuf(g_gamelog, NULL, _IOFBF, 1 << 16);
        else patch_log("LOGCAPTURE: can't open %s (log file off)\n", path);
    } else {
        DeleteFileA(path);
    }

    uint8_t *stub = alloc_near(writer, 0x1000);
    if (!stub) { patch_log("LOGCAPTURE FAILED: no near memory\n"); return 0; }
    stub[0] = 0xFF; stub[1] = 0x25; memset(stub + 2, 0, 4);
    uintptr_t hook_addr = (uintptr_t)hook_engine_log;
    memcpy(stub + 6, &hook_addr, 8);
    FlushInstructionCache(GetCurrentProcess(), stub, 16);

    uint8_t wpatch[5];
    int32_t rel = (int32_t)((intptr_t)stub - (intptr_t)(writer + 5));
    wpatch[0] = 0xE9;
    memcpy(wpatch + 1, &rel, 4);
    if (!mem_patch_atomic(writer, wpatch, 5)) { patch_log("LOGCAPTURE FAILED: writer\n"); return 0; }

    uint8_t gpatch[] = { 0xB0, 0x01, 0xC3 };
    if (!mem_patch_atomic(gate, gpatch, 3)) { patch_log("LOGCAPTURE FAILED: gate\n"); return 0; }

    patch_log("LOGCAPTURE installed: all engine log categories -> %s\n", path);
    return 1;
}

/* ---- Apply all patches -------------------------------------------------- */
static void apply_patches(void) {
    HMODULE game = GetModuleHandleA(NULL);
    if (!game) { patch_log("ERROR: Can't get game module\n"); return; }
    
    uint8_t *base = (uint8_t *)game;
    PIMAGE_DOS_HEADER dos = (PIMAGE_DOS_HEADER)base;
    PIMAGE_NT_HEADERS nt = (PIMAGE_NT_HEADERS)(base + dos->e_lfanew);
    size_t image_size = nt->OptionalHeader.SizeOfImage;
    patch_log("Game base: %p, size: 0x%zX\n", base, image_size);
    
    int patches = 0;
    
    /* controllers: while the overlay is open the game sees an idle pad (the overlay reads the pad itself, overlay.cpp
     * feed_menu_input), like its keyboard and mouse (DirectInput hooks) */
    if (hook_iat(game, "XINPUT9_1_0.dll", "XInputGetState", (void *)hk_XInputGetState, (void **)&orig_XInputGetState))
        patch_log("XInputGetState IAT hook installed\n"), hook_iat(game, "XINPUT9_1_0.dll", "XInputGetCapabilities", (void *)hk_XInputGetCapabilities, (void **)&orig_XInputGetCapabilities);
    else patch_log("XInputGetState IAT hook FAILED\n");

    /* --- STRATEGY 1: Hook getaddrinfo to block Ubisoft DNS resolution --- */
    if (hook_iat(game, "WS2_32.dll", "getaddrinfo",
                 (void *)hooked_getaddrinfo, (void **)&orig_getaddrinfo)) {
        patch_log("PATCH 1: getaddrinfo IAT hook installed\n");
        patches++;
    } else {
        patch_log("PATCH 1 FAILED: Could not hook getaddrinfo\n");
    }
    
    /* --- STRATEGY 2: Hook connect to block external connections --- */
    /* WS2_32 connect is imported by ordinal, so we need a different approach */
    /* Let's try to find it by ordinal in the IAT */
    {
        uint8_t *b = (uint8_t *)game;
        PIMAGE_DOS_HEADER d = (PIMAGE_DOS_HEADER)b;
        PIMAGE_NT_HEADERS n = (PIMAGE_NT_HEADERS)(b + d->e_lfanew);
        DWORD irva = n->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
        PIMAGE_IMPORT_DESCRIPTOR imp = (PIMAGE_IMPORT_DESCRIPTOR)(b + irva);
        for (; imp->Name; imp++) {
            const char *name = (const char *)(b + imp->Name);
            if (_stricmp(name, "WS2_32.dll") != 0) continue;
            
            PIMAGE_THUNK_DATA ot = (PIMAGE_THUNK_DATA)(b + imp->OriginalFirstThunk);
            PIMAGE_THUNK_DATA th = (PIMAGE_THUNK_DATA)(b + imp->FirstThunk);
            for (; ot->u1.AddressOfData; ot++, th++) {
                if (ot->u1.Ordinal & IMAGE_ORDINAL_FLAG64) {
                    WORD ord = (WORD)(ot->u1.Ordinal & 0xFFFF);
                    /* connect is ordinal 4 in WS2_32.dll */
                    if (ord == 4) {
                        orig_connect = (pfn_connect)th->u1.Function;
                        DWORD old;
                        VirtualProtect(&th->u1.Function, sizeof(void*), PAGE_READWRITE, &old);
                        th->u1.Function = (ULONGLONG)hooked_connect;
                        VirtualProtect(&th->u1.Function, sizeof(void*), old, &old);
                        patch_log("PATCH 2: connect (ordinal %d) IAT hook installed\n", ord);
                        patches++;
                        break;
                    }
                }
            }
            break;
        }
    }
    
    /* --- LAN: filter the local addresses the network engine advertises --- */
    lan_ini_load();
    nonet_init(game);
    if (hook_iat(game, "IPHLPAPI.DLL", "GetUnicastIpAddressTable",
                 (void *)hooked_GetUnicastTable, (void **)&orig_GetUnicastTable))
        patches++;
    else
        patch_log("LAN: GetUnicastIpAddressTable hook FAILED\n");
    if (hook_iat(game, "WS2_32.dll", "WSAIoctl", (void *)hooked_WSAIoctl, (void **)&orig_WSAIoctl))
        patches++;
    else
        patch_log("LAN: WSAIoctl hook FAILED\n");
    if (hook_ws2_ordinal(game, 20, (void *)hooked_sendto, (void **)&orig_sendto)) patches++;
    if (hook_ws2_ordinal(game, 17, (void *)hooked_recvfrom, (void **)&orig_recvfrom)) patches++;
    if (GetEnvironmentVariableA("FHU_LINK", NULL, 0)) hook_ws2_ordinal(game, 2, (void *)hooked_bind, (void **)&orig_bind);

    /* --- STRATEGY 3: Patch the MENUPAGE_PressStartServerConnection getter ---
     * At RVA 0x00FAD6CC, the function is:
     *   48 8D 05 xx xx xx xx    LEA rax, [rip+...] -> "MENUPAGE_PressStartServerConnection"
     *   C3                      RET
     * Change to: xor eax,eax; ret; (return NULL — page won't be created)
     */
    {
        uint8_t *getter = base + 0x00FAD6CC;
        patch_log("ServerConnection getter at %p: %02X %02X %02X ... %02X\n",
                  getter, getter[0], getter[1], getter[2], getter[7]);
        if (getter[0] == 0x48 && getter[1] == 0x8D && getter[2] == 0x05 && getter[7] == 0xC3) {
            uint8_t patch[] = { 0x31, 0xC0, 0xC3, 0x90, 0x90, 0x90, 0x90, 0x90 };
            if (mem_patch(getter, patch, 8)) {
                patch_log("PATCH 3: ServerConnection getter -> return NULL\n");
                patches++;
            }
        }
    }
    
    patch_log("Total patches applied: %d/3\n", patches);

    /* --- STRATEGY 4 (CRITICAL): Patch WaitTitleScreenOnlineReady Execute ---
     * At RVA 0x00D1D261, there's a JZ +0x28 instruction (opcode 74 28) in the
     * GameStateLoadingCommand_WaitTitleScreenOnlineReady::Execute function.
     * 
     * When the global WaitCmd pointer is NULL (which it is initially), the JZ
     * takes a branch that goes straight to the vtable "completion" call.
     * When it's NOT NULL, it falls through to the check-and-wait logic.
     *
     * By changing JZ (0x74) to JMP (0xEB), the function ALWAYS calls completion
     * immediately, effectively saying "online ready check passed" and the game
     * proceeds to the main menu without waiting for Ubisoft services.
     * 
     * File offset: 0x00D1C661
     * RVA: 0x00D1D261
     * Original: 74 28  (JZ +0x28)
     * Patched:  EB 28  (JMP +0x28 — unconditional)
     */
    {
        uint8_t *jz_addr = base + 0x00D1D261;
        patch_log("WaitOnlineReady JZ at %p: %02X %02X\n", jz_addr, jz_addr[0], jz_addr[1]);
        if (jz_addr[0] == 0x74 && jz_addr[1] == 0x28) {
            uint8_t patch_jmp = 0xEB; /* JMP short (unconditional) */
            if (mem_patch(jz_addr, &patch_jmp, 1)) {
                patch_log("PATCH 4 APPLIED: WaitTitleScreenOnlineReady JZ->JMP (skip online check!)\n");
                patches++;
            } else {
                patch_log("PATCH 4 FAILED: Could not write to %p\n", jz_addr);
            }
        } else {
            patch_log("PATCH 4 SKIPPED: Unexpected bytes %02X %02X (expected 74 28)\n",
                      jz_addr[0], jz_addr[1]);
        }
    }
    
    /* --- STRATEGY 5a: Skip GetStormFacade call in IsEngineReady ---
     * FUN_140e37538 (IsEngineReady) calls GetStormFacade which returns NULL
     * offline. The NULL triggers an error path producing [2-00000604].
     *
     * At RVA 0x00E37548 (5 bytes): E8 7B BB 4F FF  (CALL GetStormFacade)
     * Patched: C6 07 01 EB 2A
     *   C6 07 01  = MOV byte ptr [RDI], 1  (write true to output bool)
     *   EB 2A     = JMP +0x2A              (jump to success path at 0x140e37577)
     */
    {
        uint8_t *call_addr = base + 0x00E37548;
        patch_log("IsEngineReady CALL at %p: %02X %02X %02X %02X %02X\n",
                  call_addr, call_addr[0], call_addr[1], call_addr[2], call_addr[3], call_addr[4]);
        if (call_addr[0] == 0xE8 && call_addr[1] == 0x7B && call_addr[2] == 0xBB) {
            uint8_t patch[] = { 0xC6, 0x07, 0x01, 0xEB, 0x2A };
            if (mem_patch(call_addr, patch, 5)) {
                patch_log("PATCH 5a APPLIED: IsEngineReady skip facade, write true, jmp success\n");
                patches++;
            } else {
                patch_log("PATCH 5a FAILED: Could not write to %p\n", call_addr);
            }
        } else {
            patch_log("PATCH 5a SKIPPED: Unexpected bytes at %p\n", call_addr);
        }
    }

    /* --- STRATEGY 5b: Patch IsEngineReady SETZ->MOV AL,1 in success path ---
     * The success path at 0x140e37584 does MOV [RDI], AL. Since we jump into
     * this path from 5a, AL must be 1 to keep the bool true.
     *
     * At RVA 0x00E37581: 0F 94 C0 (SETZ AL)
     * Patched: B0 01 90 (MOV AL, 1; NOP)
     */
    {
        uint8_t *setz_addr = base + 0x00E37581;
        patch_log("IsEngineReady SETZ at %p: %02X %02X %02X\n",
                  setz_addr, setz_addr[0], setz_addr[1], setz_addr[2]);
        if (setz_addr[0] == 0x0F && setz_addr[1] == 0x94 && setz_addr[2] == 0xC0) {
            uint8_t patch[] = { 0xB0, 0x01, 0x90 };
            if (mem_patch(setz_addr, patch, 3)) {
                patch_log("PATCH 5b APPLIED: IsEngineReady SETZ->MOV AL,1\n");
                patches++;
            } else {
                patch_log("PATCH 5b FAILED: Could not write to %p\n", setz_addr);
            }
        } else {
            patch_log("PATCH 5b SKIPPED: Unexpected bytes %02X %02X %02X (expected 0F 94 C0)\n",
                      setz_addr[0], setz_addr[1], setz_addr[2]);
        }
    }

    /* --- STRATEGY 6: Patch UIConnectionFailurePage factory to return NULL ---
     * At RVA 0x01BE64D4, the UIConnectionFailurePage factory function starts:
     *   48 8B C4        MOV RAX, RSP
     *   48 89 58 08     MOV [RAX+8], RBX
     *   ...
     *
     * This factory creates the CONNECTION FAILED dialog. Even with Storm
     * reporting ready, the error handler might still fire from the blocked
     * TCP connections. By making the factory return NULL (no page), the
     * dialog is never shown and the game continues.
     *
     * Original: 48 8B C4 48  (MOV RAX, RSP; MOV...)
     * Patched:  48 31 C0 C3  (XOR RAX, RAX; RET — return NULL)
     */
    {
        uint8_t *factory = base + 0x01BE64D4;
        patch_log("UIConnectionFailurePage factory at %p: %02X %02X %02X %02X\n",
                  factory, factory[0], factory[1], factory[2], factory[3]);
        if (factory[0] == 0x48 && factory[1] == 0x8B && factory[2] == 0xC4 && factory[3] == 0x48) {
            uint8_t patch[] = { 0x48, 0x31, 0xC0, 0xC3 };
            if (mem_patch(factory, patch, 4)) {
                patch_log("PATCH 6 APPLIED: UIConnectionFailurePage factory -> return NULL\n");
                patches++;
            } else {
                patch_log("PATCH 6 FAILED: Could not write to %p\n", factory);
            }
        } else {
            patch_log("PATCH 6 SKIPPED: Unexpected bytes %02X %02X %02X %02X (expected 48 8B C4 48)\n",
                      factory[0], factory[1], factory[2], factory[3]);
        }
    }

    /* --- STRATEGY 7: Skip GetStormFacade call in GetStartupResult ---
     * FUN_140e3759c (GetStartupResult) also calls GetStormFacade and takes
     * the error path when NULL, producing the same [2-00000604] error.
     * Its caller FUN_140d77308 (groupservice_osdk.cpp) dispatches the error.
     *
     * At RVA 0x00E375A5 (13 bytes):
     *   E8 1E BB 4F FF     CALL GetStormFacade
     *   48 8B CB            MOV RCX, RBX
     *   48 85 C0            TEST RAX, RAX
     *   75 17               JNZ success
     *
     * Patched (13 bytes):
     *   48 8D 15 84 EA 04 03  LEA RDX, [rip+0x0304EA84]  (dummy success ptr)
     *   48 89 D9               MOV RCX, RBX               (param_1)
     *   EB 1F                  JMP +0x1F                   (to CALL SetSuccessResult)
     *   90                     NOP
     */
    {
        uint8_t *gsr_call = base + 0x00E375A5;
        patch_log("GetStartupResult CALL at %p: %02X %02X %02X %02X %02X\n",
                  gsr_call, gsr_call[0], gsr_call[1], gsr_call[2], gsr_call[3], gsr_call[4]);
        if (gsr_call[0] == 0xE8 && gsr_call[1] == 0x1E && gsr_call[2] == 0xBB) {
            uint8_t patch[] = {
                0x48, 0x8D, 0x15, 0x84, 0xEA, 0x04, 0x03,
                0x48, 0x89, 0xD9,
                0xEB, 0x1F,
                0x90
            };
            if (mem_patch(gsr_call, patch, 13)) {
                patch_log("PATCH 7 APPLIED: GetStartupResult skip facade, jmp success\n");
                patches++;
            } else {
                patch_log("PATCH 7 FAILED: Could not write to %p\n", gsr_call);
            }
        } else {
            patch_log("PATCH 7 SKIPPED: Unexpected bytes at %p\n", gsr_call);
        }
    }

    /* --- STRATEGY 8: CheckOnlineConnection always reports "connected" ---
     * FUN_141f2e8e0 returns 1 when the Ubiservices grace period expires; its
     * caller then broadcasts a connection-lost event. Return 0 instead.
     * Original: 48 8B C4 55 53 57 (MOV RAX,RSP; PUSH RBP; PUSH RBX; PUSH RDI)
     * Patched:  31 C0 C3          (XOR EAX,EAX; RET)
     */
    {
        uint8_t *coc = base + 0x01F2E8E0;
        static const uint8_t expect[] = { 0x48, 0x8B, 0xC4, 0x55, 0x53, 0x57 };
        if (memcmp(coc, expect, sizeof(expect)) == 0) {
            uint8_t patch[] = { 0x31, 0xC0, 0xC3 };
            if (mem_patch_atomic(coc, patch, 3)) {
                patch_log("PATCH 8 APPLIED: CheckOnlineConnection -> return 0\n");
                patches++;
            } else {
                patch_log("PATCH 8 FAILED: Could not write to %p\n", coc);
            }
        } else {
            patch_log("PATCH 8 SKIPPED: Unexpected bytes at %p\n", coc);
        }
    }

    /* --- STRATEGY 9: Don't announce sign-in failure from AuthFlowService::OnError ---
     * In FUN_1409e9f08 (OnError), when the flow was SignIn it calls
     * FUN_1409f1830 which posts the failed result on the event bus — the UI
     * listens for that and shows CONNECTION FAILED. NOP only this call site;
     * the function's other two callers are untouched.
     * At RVA 0x009EA0D3: E8 58 77 00 00 (CALL FUN_1409f1830)
     * Patched:           0F 1F 44 00 00 (5-byte NOP)
     */
    {
        uint8_t *call = base + 0x009EA0D3;
        static const uint8_t expect[] = { 0xE8, 0x58, 0x77, 0x00, 0x00 };
        if (memcmp(call, expect, sizeof(expect)) == 0) {
            uint8_t patch[] = { 0x0F, 0x1F, 0x44, 0x00, 0x00 };
            if (mem_patch_atomic(call, patch, 5)) {
                patch_log("PATCH 9 APPLIED: AuthFlow OnError sign-in failure broadcast -> NOP\n");
                patches++;
            } else {
                patch_log("PATCH 9 FAILED: Could not write to %p\n", call);
            }
        } else {
            patch_log("PATCH 9 SKIPPED: Unexpected bytes at %p\n", call);
        }
    }

    /* --- STRATEGY 10: Finish sign-in at State_OfflineReady ---
     * AuthFlowService's OfflineReady enter handler (FUN_1409edb64) checks the
     * process role: role 1 ends the flow here with a success notification
     * (FUN_1409f19a0); every other role continues to FirstParty -> UbiServices,
     * which needs Ubisoft servers. Take the "finish here" branch regardless of
     * role, without changing the role itself.
     * At RVA 0x009EDB9E: 75 11 (JNZ -> continue to State_FirstParty)
     * Patched:           90 90
     */
    {
        uint8_t *jnz = base + 0x009EDB9E;
        if (jnz[-3] == 0x83 && jnz[-2] == 0xF8 && jnz[-1] == 0x01 && jnz[0] == 0x75 && jnz[1] == 0x11) {
            uint8_t patch[] = { 0x90, 0x90 };
            if (mem_patch_atomic(jnz, patch, 2)) {
                patch_log("PATCH 10 APPLIED: AuthFlow OfflineReady -> complete sign-in (skip UbiServices)\n");
                patches++;
            } else {
                patch_log("PATCH 10 FAILED: Could not write to %p\n", jnz);
            }
        } else {
            patch_log("PATCH 10 SKIPPED: Unexpected bytes at %p\n", jnz);
        }
    }

    /* --- STRATEGY 11: Start the real Storm engine after offline sign-in ---
     * (a) NOP the OnError call in the State_StormEngine enter handler
     *     (FUN_1409ef89c) so a Storm startup failure is logged rather than
     *     rolling back sign-in. At RVA 0x009EF926: E8 DD A5 FF FF.
     * (b) Detour the OfflineReady enter handler (FUN_1409edb64) to run the
     *     Storm startup handler after sign-in completes.
     * The GroupService needs Storm ready to create its local LAN party.
     */
    g_game_base = base;
    menuscene_early();                  /* before the menu world loads (fh_menuscene) */
    {
        uint8_t *onerr = base + 0x009EF926;
        static const uint8_t expect[] = { 0xE8, 0xDD, 0xA5, 0xFF, 0xFF };
        static const uint8_t ready_expect[] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x30 };
        if (memcmp(onerr, expect, sizeof(expect)) != 0) {
            patch_log("PATCH 11 SKIPPED: unexpected bytes at StormEngine OnError call\n");
        } else {
            uint8_t nop5[] = { 0x0F, 0x1F, 0x44, 0x00, 0x00 };
            if (mem_patch_atomic(onerr, nop5, 5)) {
                g_StormEngineEnter = (pfn_AuthState)(base + 0x009EF89C);
                g_PostEvent = (pfn_PostEvent)(base + 0x0078D584);
                g_EventDtor = (pfn_EventDtor)(base + 0x0078D064);
                g_EventBusPtr = (void **)(base + 0x043721D8);
                g_UbiReadyEventVtbl = base + 0x03300560;
                g_BaseEventVtbl = base + 0x033003D0;
                orig_OfflineReadyEnter = (pfn_AuthState)install_detour_to((void **)&orig_OfflineReadyEnter, 
                    base + 0x009EDB64, ready_expect, sizeof(ready_expect),
                    (void *)hook_OfflineReadyEnter, "OfflineReadyEnter");
                if (orig_OfflineReadyEnter) {
                    patch_log("PATCH 11 APPLIED: start Storm engine at OfflineReady\n");
                    patches++;
                }
            }
        }
    }

    {
        static const uint8_t expect[] = { 0x40, 0x55, 0x53, 0x48, 0x8B, 0xEC };
        orig_GetStormFacade = (pfn_GetStormFacade)install_detour_to((void **)&orig_GetStormFacade, 
            base + 0x003330C8, expect, sizeof(expect), (void *)hook_GetStormFacade, "GetStormFacade");
        if (orig_GetStormFacade) patches++;
    }

    /* --- STRATEGY 12: Register the local player with Storm (EchoPlayerAdd) ---
     * (a) NOP the state-transition request at the end of the EchoPlayerAdd
     *     handler (FUN_1409efc48), which would push the AuthFlow into the
     *     online-only states. At RVA 0x009EFF44: E8 03 A2 FF FF.
     * (b) Detour the Storm LAN-session create (FUN_140e3ac24) to run the
     *     handler once Storm has started. Prologue: two 5-byte MOVs.
     */
    {
        uint8_t *req = base + 0x009EFF44;
        static const uint8_t req_expect[] = { 0xE8, 0x03, 0xA2, 0xFF, 0xFF };
        static const uint8_t lan_expect[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x7C, 0x24, 0x10 };
        if (memcmp(req, req_expect, sizeof(req_expect)) != 0) {
            patch_log("PATCH 12 SKIPPED: unexpected bytes at EchoPlayerAdd state request\n");
        } else {
            uint8_t nop5[] = { 0x0F, 0x1F, 0x44, 0x00, 0x00 };
            if (mem_patch_atomic(req, nop5, 5)) {
                g_EchoPlayerAdd = (pfn_AuthState)(base + 0x009EFC48);
                g_IsEngineStarted = (pfn_IsEngineStarted)(base + 0x00E3ABF0);
                g_GetStormFacade = (pfn_GetStormFacade)(base + 0x003330C8);
                orig_CreateLanSession = (pfn_CreateLanSession)install_detour_to((void **)&orig_CreateLanSession, 
                    base + 0x00E3AC24, lan_expect, sizeof(lan_expect),
                    (void *)hook_CreateLanSession, "CreateLanSession");
                if (orig_CreateLanSession) {
                    patch_log("PATCH 12 APPLIED: EchoPlayerAdd before first LAN session create\n");
                    patches++;
                }
            }
        }
    }

    /* --- STRATEGY 13: GroupService never reports "joining group" ---
     * The war map shows "Joining Group" while FUN_140d3ed8c sees a type-4
     * request in the GroupService queue; offline that request never clears.
     * Prologue: 48 89 5C 24 08 (MOV [RSP+8],RBX).
     */
    {
        static const uint8_t expect[] = { 0x48, 0x89, 0x5C, 0x24, 0x08 };
        orig_IsJoiningGroup = (pfn_IsJoiningGroup)install_detour_to((void **)&orig_IsJoiningGroup, 
            base + 0x00D3ED8C, expect, sizeof(expect), (void *)hook_IsJoiningGroup, "IsJoiningGroup");
        if (orig_IsJoiningGroup) {
            patch_log("PATCH 13 APPLIED: IsJoiningGroup -> always 0 (logs original)\n");
            patches++;
        }
    }

    /* --- STRATEGY 15: Feature switches use the game's "not loaded" default ---
     * GameflowService picks State_Closed when feature switch 1 is off and
     * State_Offline when any of 2,4,6,8,9,10,0x11 is off. Offline the switch
     * table is marked loaded but lacks these, so the game decided "Closed".
     * FUN_140d6318c begins: 80 79 68 00 (CMP [RCX+0x68],0) 75 07 (JNZ lookup)
     * then returns (id != 0x15) when the table isn't loaded. NOP the JNZ so
     * every query takes that default path.
     * At RVA 0x00D63190: 75 07 -> 90 90
     */
    {
        uint8_t *jnz = base + 0x00D63190;
        static const uint8_t expect[] = { 0x80, 0x79, 0x68, 0x00, 0x75, 0x07, 0x83, 0xFA, 0x15 };
        if (memcmp(jnz - 4, expect, sizeof(expect)) == 0) {
            uint8_t nop2[] = { 0x90, 0x90 };
            if (mem_patch_atomic(jnz, nop2, 2)) {
                patch_log("PATCH 15 APPLIED: feature switches -> default (all on except 0x15)\n");
                patches++;
            }
        } else {
            patch_log("PATCH 15 SKIPPED: unexpected bytes at feature switch lookup\n");
        }
    }

    /* --- STRATEGY 16: GameflowService always picks State_Offline ---
     * FUN_140d63280(this, int *state) overrides the requested gameflow state
     * (Closed=2 / Offline=3) based on feature switches. Make it always write
     * 3 so the game runs in its designed offline mode (mode value 1) instead
     * of Online_Unrestricted, whose UI waits on a Ubisoft-backed group.
     * Original: 48 89 5C 24 08 57 48 83
     * Patched:  C7 02 03 00 00 00 C3     (MOV dword [RDX],3; RET)
     */
    {
        uint8_t *ovr = base + 0x00D63280;
        static const uint8_t expect[] = { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83 };
        if (memcmp(ovr, expect, sizeof(expect)) == 0) {
            uint8_t patch[] = { 0xC7, 0x02, 0x03, 0x00, 0x00, 0x00, 0xC3 };
            if (mem_patch_atomic(ovr, patch, sizeof(patch))) {
                patch_log("PATCH 16 APPLIED: Gameflow -> State_Offline\n");
                patches++;
            }
        } else {
            patch_log("PATCH 16 SKIPPED: unexpected bytes at gameflow override\n");
        }
    }

    /* --- STRATEGY 17/18: menus stop waiting on the offline preview hero ---
     * Offline, the menu preview hero never spawns (no inventory), so:
     * 17: LoadingLandingPageAssetStateFSM::IsDone (FUN_1416a969c) -> true,
     *     so MainFlow > LandingPage reaches Display and its buttons work.
     * 18: FUN_14187935c ("hero present in current world") -> true, so a
     *     campaign map node opens MENUPAGE_CampaignCard instead of bouncing
     *     back to CampaignRegionView.
     * 20: debug-hotkey handler FUN_1402f6d58. Key spam hits the chord that
     *     opens the Scry debug window (FUN_14074d0b8 state 2), which draws
     *     nothing here but holds a level-2 input lock for all players
     *     (FUN_140eb603c), killing gameplay input until closed. The same
     *     block has a deliberate crash hotkey (0xdeadc0de) but also the
     *     tilde console (FUN_1406cf1f4), so only these are cut:
     *     a) NOP the Scry open call at 0x1402f6dc5;
     *     b) crash hotkey je -> jmp at 0x1402f6e2b;
     *     c) NOP the debug-keys toggle store at 0x1402f6d8e, so spam can't
     *        flip DAT_143e332f0 (default 1) off and with it the console.
     */
    {
        static const struct { uint32_t rva; uint8_t expect[6]; uint8_t patch[6]; size_t n; const char *name; } p[] = {
            { 0x016A969C, { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20 }, { 0xB0, 0x01, 0xC3 }, 3, "17 landing IsDone" },
            { 0x0187935C, { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48 }, { 0xB8, 0x01, 0x00, 0x00, 0x00, 0xC3 }, 6, "18 campaign node hero check" },
            { 0x002F6DC5, { 0xE8, 0xEE, 0x62, 0x45, 0x00, 0x44 }, { 0x90, 0x90, 0x90, 0x90, 0x90 }, 5, "20a no Scry hotkey" },
            { 0x002F6E2B, { 0x74, 0x1C, 0xBA, 0x01, 0x00, 0x00 }, { 0xEB, 0x1C }, 2, "20b no crash hotkey" },
            { 0x002F6D8E, { 0x88, 0x05, 0x5C, 0xC5, 0xB3, 0x03 }, { 0x90, 0x90, 0x90, 0x90, 0x90, 0x90 }, 6, "20c debug keys stay on" },
            /* 21: offline Bazaar catalog (see bazaar_tick):
             * a) MoveToNextFile FUN_140a0e2d0: also read checksum.json from the
             *    local download cache (it normally skips it and downloads);
             * b) FUN_140a0f804 -> 0: the file task skips checksum checks. */
            { 0x00A0E35D, { 0x74, 0x1A, 0x48, 0x85, 0xD2, 0x48 }, { 0x90, 0x90 }, 2, "21a local checksum.json" },
            { 0x00A0F804, { 0x48, 0x83, 0xEC, 0x28, 0xE8, 0x3B }, { 0x31, 0xC0, 0xC3 }, 3, "21b no bazaar checksum check" },
            /* 22: OsdkBazaarService IsProcessing (vtable +0xD0, FUN_1409fea9c:
             * service+0x188 pending operations) -> 0. Offline every server
             * call (loadout save etc.) stays pending until it times out, and
             * the hero menus show PROCESSING all that time. The local cache
             * is already updated before those calls, so nothing waits on them. */
            { 0x009FEA9C, { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57 }, { 0x31, 0xC0, 0xC3 }, 3, "22 bazaar never processing" },
            /* 23: OnlineHttpOperation::BuildMorphUrlAndHeaders FUN_1409e2054:
             * the service URL lookup FUN_140e7a5d0 -> 0, so every web call
             * fails at once ("no parameter name configured") instead of
             * waiting for a network timeout. The menus wait on these results
             * (PROCESSING after leaving a hero). */
            { 0x009E2090, { 0xE8, 0x3B, 0x85, 0x49, 0x00, 0x48 }, { 0x31, 0xC0, 0x90, 0x90, 0x90 }, 5, "23 web calls fail fast" },
            /* 25: LAN play. Storm session create (FUN_141fa6774) and join
             * (FUN_140e34264) take the routing type from config unless
             * FUN_1409b7bc8() is false, then use 1 = RoutingThroughAnyPeer.
             * Config gives 5 = RoutingThroughRelayOnly: Ubisoft relay servers
             * only, so a LAN join never sent a packet to the host
             * (CONNECTION_REQUEST_FAILED). call -> xor eax,eax: always type 1,
             * direct connections. */
            { 0x00E342DA, { 0xE8, 0xE9, 0x38, 0xB8, 0xFF, 0x84 }, { 0x31, 0xC0, 0x90, 0x90, 0x90 }, 5, "25a LAN join direct routing" },
            { 0x01FA6895, { 0xE8, 0x2E, 0x13, 0xA1, 0xFE, 0x84 }, { 0x31, 0xC0, 0x90, 0x90, 0x90 }, 5, "25b LAN host direct routing" },
        };
        /* 19 (character-selection skip) is applied on a timer; see charsel_set_skip. */
        for (size_t i = 0; i < sizeof(p) / sizeof(p[0]); i++) {
            uint8_t *t = base + p[i].rva;
            if (memcmp(t, p[i].expect, sizeof(p[i].expect)) == 0 && mem_patch_atomic(t, p[i].patch, p[i].n)) {
                patch_log("PATCH %s APPLIED\n", p[i].name);
                patches++;
            } else {
                patch_log("PATCH %s SKIPPED: unexpected bytes\n", p[i].name);
            }
        }
    }

    if (install_control_channel(base))
        patches++;
    if (install_console_key(base))
        patches++;
    if (install_di_monitor())
        patches++;
    if (install_kb_hook(base))
        patches++;
    if (install_pad_hooks(base))
        patches++;
    if (install_input_fix(base))
        patches++;
    if (install_kq_hook(base))
        patches++;
    if (install_bind_hooks(base))
        patches++;
    if (install_src_hooks(base))
        patches++;
    if (install_ilock_hooks(base))
        patches++;
    if (install_facade_hooks(base))
        patches++;
    if (install_bazaar_hooks(base))
        patches++;
    bazaar_prepare_cache();
    if (install_layer_hooks(base))
        patches++;

    if (install_flow_hooks(base))
        patches++;
    if (install_seterror_hook(base))
        patches++;
    if (install_engine_log_capture(base))
        patches++;

    patch_log("FINAL: Total patches applied: %d\n", patches);
}

/* ---- First-run setup on any PC (runs in DllMain, before the game's WinMain) ----
 * The game keeps its download cache in %ProgramData%\For Honor Data (normally
 * made by the Ubisoft installer). At startup FUN_1403040e8 creates it and then
 * FUN_140303cd0 opens it with WRITE_DAC to add "Everyone" access; when that
 * fails (folder made by another account/installer, restricted ProgramData) the
 * game quits with "Unable to access data folder <Appdata folder detection
 * error>". That ACL is only for other Windows users, so it's made non-fatal
 * (-> true) and the folders are created here. Only kernel32 calls: this runs
 * under the loader lock. */
static void make_dirs(char *path) {
    for (char *p = path + 3; *p; p++) {
        if (*p == '\\') {
            *p = 0;
            CreateDirectoryA(path, NULL);
            *p = '\\';
        }
    }
    CreateDirectoryA(path, NULL);
}

static void portable_setup(void) {
    uint8_t *base = (uint8_t *)GetModuleHandleA(NULL);
    static const uint8_t acl_expect[] = { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48 };
    static const uint8_t acl_patch[] = { 0xB0, 0x01, 0xC3 };
    uint8_t *acl = base + 0x00303CD0;
    DWORD old;
    if (memcmp(acl, acl_expect, sizeof(acl_expect)) == 0 &&
        VirtualProtect(acl, sizeof(acl_patch), PAGE_EXECUTE_READWRITE, &old)) {
        memcpy(acl, acl_patch, sizeof(acl_patch));
        VirtualProtect(acl, sizeof(acl_patch), old, &old);
        FlushInstructionCache(GetCurrentProcess(), acl, sizeof(acl_patch));
        patch_log("PATCH 24 APPLIED: data folder ACL step non-fatal\n");
    } else {
        patch_log("PATCH 24 SKIPPED: unexpected bytes at data folder ACL step\n");
    }

    char dir[MAX_PATH], sub[MAX_PATH];
    DWORD n = GetEnvironmentVariableA("ProgramData", dir, sizeof(dir));
    if (!n || n >= sizeof(dir) - 64) strcpy(dir, "C:\\ProgramData");
    static const char *const subs[] = { "download\\bazaar\\public", "temp" };
    for (size_t i = 0; i < sizeof(subs) / sizeof(subs[0]); i++) {
        snprintf(sub, sizeof(sub), "%s\\For Honor Data\\%s", dir, subs[i]);
        make_dirs(sub);
        DWORD a = GetFileAttributesA(sub);
        patch_log("data folder %s: %s\n", sub,
                  a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) ? "ok" : "MISSING (no write access?)");
    }
}

/* ---- Patch thread ------------------------------------------------------- */
static DWORD WINAPI PatchThread(LPVOID lpParam) {
    (void)lpParam;
    /* Wait for game to finish loading DLLs and IAT to be populated */
    Sleep(1000);
    patch_log("=== Patch thread starting ===\n");
    apply_patches();
    patch_log("=== Patch thread done ===\n");
    return 0;
}

/* ---- DllMain ------------------------------------------------------------ */
BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
    (void)lpvReserved;
    if (fdwReason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinstDLL);
        InitializeCriticalSection(&g_err_lock);
        InitializeCriticalSection(&g_gamelog_lock);
        InitializeCriticalSection(&g_conlog_lock);
        InitializeCriticalSection(&g_cmd_lock);
        perf_settings_load();
        patch_log("=== version.dll proxy loaded (For Honor: Unchained, mod folder %s) ===\n", mod_dir());
        patch_log("Performance settings: mod_diagnostics=%d mod_log=%d game_log=%d telemetry=%d\n",
                  g_set_diag, g_set_modlog, g_set_gamelog, g_set_telemetry);
        load_real_version();
        portable_setup();
        two_games_early((uint8_t *)GetModuleHandleA(NULL));
        sound_pools_early((uint8_t *)GetModuleHandleA(NULL));
        CreateThread(NULL, 0, PatchThread, NULL, 0, NULL);
    }
    else if (fdwReason == DLL_PROCESS_DETACH) {
        if (g_real_version) FreeLibrary(g_real_version);
        if (g_logfile) fclose(g_logfile);
        if (g_gamelog) fflush(g_gamelog);
    }
    return TRUE;
}

#include "fhu_core.inc.c"
#include "mixlooks.c"                        /* mixed looks (fh_looks) */
#include "apollyon.c"                        /* fh_apollyon: the Warden is the story's boss */
#include "ornaments.c"                       /* fh_ornament: ornaments moved, resized, more of them (Mixed looks) */
#include "storyhero.c"                       /* fh_storyhero: another hero in the story */
#include "storyunlock.c"                     /* fh_storyunlock: every mission open */
#include "storywait.c"                       /* fh_storycoop: the host waits for the others before a mission */
