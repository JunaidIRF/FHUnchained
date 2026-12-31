/* ==========================================================================
 * upc_emu_full.c: an offline upc_r2_loader64.dll (Ubisoft's client library) for For Honor: all 112 exports, local saves, no network.
 *
 * A C version of "Goldberg uplay r2 Open Source v0.0.2" (emu.cpp), changed and extended for For Honor: 2026, JunaidIRF.
 *
 * Copyright (C) 2021 Mr Goldberg
 * Copyright (C) 2026 JunaidIRF (https://junaidirf.github.io)
 *
 * This file is free software; you can redistribute it and/or modify it under the terms of the GNU Lesser General Public License as
 * published by the Free Software Foundation; either version 3 of the License, or (at your option) any later version.
 * It is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU Lesser General Public License for more details (LICENSE in this
 * folder, or <https://www.gnu.org/licenses/>).
 *
 * Build: build.bat in this folder. Settings: uplay_r2.ini next to the DLL.
 * ========================================================================== */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <direct.h>

/* ---- Logging ------------------------------------------------------------ */
static FILE *g_logfile = NULL;
static char g_log_path[MAX_PATH] = {0};

static void emu_log_init(void) {
    if (g_logfile) return;
    /* Try multiple approaches to find a writable log location */
    /* Approach 1: next to the EXE (game root) */
    char path[MAX_PATH];
    GetModuleFileNameA(NULL, path, MAX_PATH);
    char *slash = strrchr(path, '\\');
    if (slash) *(slash+1) = 0; else path[0] = 0;
    strcat(path, "upc_emu.log");
    g_logfile = fopen(path, "a");
    if (g_logfile) { strcpy(g_log_path, path); return; }
    /* Approach 2: temp directory */
    GetTempPathA(MAX_PATH, path);
    strcat(path, "upc_emu.log");
    g_logfile = fopen(path, "a");
    if (g_logfile) { strcpy(g_log_path, path); return; }
}

static void emu_log(const char *fmt, ...) {
    if (!g_logfile) emu_log_init();
    if (!g_logfile) return;
    va_list ap;
    va_start(ap, fmt);
    fprintf(g_logfile, "[%lu] ", GetCurrentThreadId());
    vfprintf(g_logfile, fmt, ap);
    fflush(g_logfile);
    va_end(ap);
}

/* ---- Callback queue (matches Goldberg's per-context pattern) ------------ */
#define MAX_CALLBACKS 256

typedef void (*upc_callback_fn)(unsigned long result, void *data);

typedef struct {
    upc_callback_fn fn;
    void           *data;
    unsigned long   result;
} cb_entry;

typedef struct {
    cb_entry entries[MAX_CALLBACKS];
    int      head;
    int      tail;
    int      count;
} cb_queue;

static void cbq_init(cb_queue *q) { q->head = q->tail = q->count = 0; }
static void cbq_push(cb_queue *q, upc_callback_fn fn, void *data, unsigned long result) {
    if (q->count >= MAX_CALLBACKS) return;
    q->entries[q->tail].fn     = fn;
    q->entries[q->tail].data   = data;
    q->entries[q->tail].result = result;
    q->tail = (q->tail + 1) % MAX_CALLBACKS;
    q->count++;
}
static int cbq_pop(cb_queue *q, cb_entry *out) {
    if (q->count <= 0) return 0;
    *out = q->entries[q->head];
    q->head = (q->head + 1) % MAX_CALLBACKS;
    q->count--;
    return 1;
}

/* ---- Config ------------------------------------------------------------- */
#define MAX_DLCS  128
#define MAX_ITEMS 128
#define EXTRA_SAVE_PADDING (32 + 8)

typedef struct {
    char name[256];
    char email[256];
    char uplay_id[128];
    char language[32];
    char ticket[512];
    char game_appid[128];
    char save_directory[MAX_PATH];
    unsigned int appid;
    unsigned int dlcs[MAX_DLCS];
    int          dlc_count;
    unsigned int items[MAX_ITEMS];
    int          item_count;
} emu_config;

static emu_config g_config;
static int        g_initialized = 0;

/* ---- Context ------------------------------------------------------------ */
typedef struct {
    int        initialized;
    cb_queue   cb;
    emu_config config;
} context_data;

/* ---- Helpers ------------------------------------------------------------ */
static char g_dll_dir[MAX_PATH] = {0};

static const char *get_dll_dir(void) {
    if (g_dll_dir[0] == 0) {
        HMODULE hm = NULL;
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)get_dll_dir, &hm);
        GetModuleFileNameA(hm, g_dll_dir, MAX_PATH);
        char *s = strrchr(g_dll_dir, '\\');
        if (s) *(s+1) = 0;
    }
    return g_dll_dir;
}

static void get_ini_string(const char *section, const char *key,
                           const char *def, const char *inipath,
                           char *buf, int bufsz) {
    GetPrivateProfileStringA(section, key, def, buf, bufsz, inipath);
}

static void ensure_dir(const char *path) {
    char tmp[MAX_PATH];
    strncpy(tmp, path, MAX_PATH-1);
    tmp[MAX_PATH-1] = 0;
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '\\' || *p == '/') {
            char c = *p; *p = 0;
            _mkdir(tmp);
            *p = c;
        }
    }
    _mkdir(tmp);
}

/* ---- Structures matching Goldberg/Ubisoft layout ------------------------ */

typedef struct {
    unsigned int number_chunks;
    unsigned int padding;
    unsigned int *chunk_list;
} chunk_list_t;

typedef struct {
    unsigned int appid;
    unsigned int type;      /* 1=app, 2=dlc, 4=consumable */
    unsigned int state;     /* if type==4 → 4, else 1 */
    unsigned int unk_3;     /* always 3 */
    unsigned int unk_0;     /* always 0 */
    unsigned int unk_1;     /* always 1 */
} product_t;

typedef struct {
    unsigned int  number;
    unsigned int  padding;
    product_t   **out;
} product_list_t;

typedef struct {
    char          *file_name;
    unsigned int  *unknown;
    unsigned int   file_size;
    unsigned int   padding;
    unsigned long long last_modified;
} file_data_t;

typedef struct {
    unsigned int   number;
    unsigned int   padding;
    file_data_t  **files;
} file_list_t;

typedef struct {
    char          *uplay_id;
    char          *username;
    void          *unknown;
    unsigned int  *unknown_int;
} uplay_user_t;

/* ---- DllMain ------------------------------------------------------------ */
BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
    (void)hinstDLL; (void)lpvReserved;
    if (fdwReason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hinstDLL);
        emu_log_init();
        emu_log("=== UPC Emulator DLL loaded (DllMain) ===\n");
    }
    return TRUE;
}

/* ========================================================================
 * UPC EXPORTS — All 112 functions
 * ======================================================================== */

/* ---- Error -------------------------------------------------------------- */

__declspec(dllexport) char * UPC_ErrorToString(int param_1) {
    emu_log("UPC_ErrorToString(%d)\n", param_1);
    switch(param_1) {
    case -14: return "Unavailable";
    case -13: return "Failed precondition";
    case -11: return "Operation aborted";
    case -10: return "Internal error";
    case  -9: return "Unauthorized action";
    case  -7: return "End of file";
    case  -6: return "Not found";
    case  -5: return "Memory error";
    case  -4: return "Communication error";
    case  -3: return "Uninitialized subsystem";
    case  -2: return "Invalid arguments";
    case  -1: return "Declined";
    default:  return "Unknown error";
    }
}

/* ---- Achievement -------------------------------------------------------- */

__declspec(dllexport) int UPC_AchievementImageFree(void *ctx, void *img) {
    emu_log("UPC_AchievementImageFree\n");
    (void)ctx; (void)img;
    return 0;
}

__declspec(dllexport) int UPC_AchievementImageGet(void *ctx, unsigned id,
    void *outImg, void *cb, void *cbd) {
    emu_log("UPC_AchievementImageGet(%u)\n", id);
    (void)ctx; (void)id; (void)outImg; (void)cb; (void)cbd;
    return 0;
}

__declspec(dllexport) int UPC_AchievementListFree(void *ctx, void *list) {
    emu_log("UPC_AchievementListFree\n");
    (void)ctx; (void)list;
    return 0;
}

__declspec(dllexport) int UPC_AchievementListGet(void *ctx, void *userId,
    unsigned filter, void *outList, void *cb, void *cbd) {
    emu_log("UPC_AchievementListGet\n");
    (void)userId; (void)filter; (void)outList;
    context_data *data = (context_data *)ctx;
    cbq_push(&data->cb, (upc_callback_fn)cb, cbd, (unsigned long)-4); /* offline = no achievements */
    return 0x2000;
}

__declspec(dllexport) int UPC_AchievementUnlock(void *ctx, unsigned id,
    void *cb, void *cbd) {
    emu_log("UPC_AchievementUnlock(%u)\n", id);
    (void)ctx; (void)id; (void)cb; (void)cbd;
    return 0;
}

/* ---- Application -------------------------------------------------------- */

__declspec(dllexport) int UPC_ApplicationIdGet(void *ctx, const char **outId) {
    emu_log("UPC_ApplicationIdGet\n");
    context_data *data = (context_data *)ctx;
    *outId = data->config.game_appid;
    return 0;
}

/* ---- Avatar ------------------------------------------------------------- */

__declspec(dllexport) int UPC_AvatarFree(void *ctx, void *img) {
    emu_log("UPC_AvatarFree\n");
    (void)ctx; (void)img;
    return 0;
}

__declspec(dllexport) int UPC_AvatarGet(void *ctx, void *userId, unsigned size,
    void *outImg, void *cb, void *cbd) {
    emu_log("UPC_AvatarGet\n");
    (void)ctx; (void)userId; (void)size; (void)outImg; (void)cb; (void)cbd;
    return 0;
}

/* ---- Blacklist ---------------------------------------------------------- */

__declspec(dllexport) int UPC_BlacklistAdd(void *ctx, void *userId,
    void *cb, void *cbd) {
    emu_log("UPC_BlacklistAdd\n");
    (void)ctx; (void)userId; (void)cb; (void)cbd;
    return 0;
}

__declspec(dllexport) int UPC_BlacklistHas(void *ctx, void *userId) {
    emu_log("UPC_BlacklistHas\n");
    (void)ctx; (void)userId;
    return 0;
}

__declspec(dllexport) int UPC_BlacklistHas_Extended(void *ctx, void *userId,
    void *outBlacklisted) {
    emu_log("UPC_BlacklistHas_Extended\n");
    (void)ctx; (void)userId; (void)outBlacklisted;
    return 0;
}

/* ---- CPU / GPU scores --------------------------------------------------- */

__declspec(dllexport) int UPC_CPUScoreGet(void *ctx, unsigned *outScore) {
    emu_log("UPC_CPUScoreGet\n");
    (void)ctx;
    if (outScore) *outScore = 0x1000;
    return 0;
}

__declspec(dllexport) int UPC_GPUScoreGet(void *ctx, unsigned *outScore,
    float *outConfidence) {
    emu_log("UPC_GPUScoreGet\n");
    (void)ctx;
    if (outScore) *outScore = 0x1000;
    if (outConfidence) *outConfidence = 1.0f;
    return 0;
}

/* ---- Cancel ------------------------------------------------------------- */

__declspec(dllexport) void UPC_Cancel(void *ctx, int handle) {
    emu_log("UPC_Cancel(%d)\n", handle);
    (void)ctx; (void)handle;
}

/* ---- Context ------------------------------------------------------------ */

__declspec(dllexport) void * UPC_ContextCreate(unsigned inVersion, void *inOptSetting) {
    emu_log("UPC_ContextCreate(ver=%u, opt=%p)\n", inVersion, inOptSetting);
    context_data *data = (context_data *)calloc(1, sizeof(context_data));
    if (!data) return NULL;
    cbq_init(&data->cb);
    data->config = g_config;
    data->initialized = 1;
    return data;
}

__declspec(dllexport) int UPC_ContextFree(void *ctx) {
    emu_log("UPC_ContextFree\n");
    if (ctx) free(ctx);
    return 0;
}

/* ---- CrossBoot ---------------------------------------------------------- */

__declspec(dllexport) int UPC_CrossBootStatusGet(void *ctx, void *outStatus,
    void *cb, void *cbd) {
    emu_log("UPC_CrossBootStatusGet\n");
    (void)ctx; (void)outStatus; (void)cb; (void)cbd;
    return 0;
}

__declspec(dllexport) int UPC_CrossBootStatusListFree(void *ctx, void *list) {
    emu_log("UPC_CrossBootStatusListFree\n");
    (void)ctx; (void)list;
    return 0;
}

/* ---- Email -------------------------------------------------------------- */

__declspec(dllexport) const char * UPC_EmailGet(void *ctx) {
    emu_log("UPC_EmailGet\n");
    context_data *data = (context_data *)ctx;
    return data->config.email;
}

__declspec(dllexport) int UPC_EmailGet_Extended(void *ctx, const char **outEmail) {
    emu_log("UPC_EmailGet_Extended\n");
    context_data *data = (context_data *)ctx;
    *outEmail = data->config.email;
    return 0;
}

/* ---- Events ------------------------------------------------------------- */

static int g_peek_count = 0;
static int g_poll_count = 0;

__declspec(dllexport) int UPC_EventNextPeek(void *ctx, void *outEvent) {
    if (g_peek_count < 3) { emu_log("UPC_EventNextPeek\n"); g_peek_count++; }
    (void)ctx; (void)outEvent;
    return 0;
}

__declspec(dllexport) int UPC_EventNextPoll(void *ctx, void *outEvent) {
    if (g_poll_count < 3) { emu_log("UPC_EventNextPoll\n"); g_poll_count++; }
    (void)ctx; (void)outEvent;
    return -6; /* not found */
}

__declspec(dllexport) int UPC_EventRegisterHandler(void *ctx, unsigned type,
    void *handler, void *data) {
    emu_log("UPC_EventRegisterHandler(type=%u)\n", type);
    (void)ctx; (void)handler; (void)data;
    return 0;
}

__declspec(dllexport) int UPC_EventUnregisterHandler(void *ctx, unsigned type,
    void *handler) {
    emu_log("UPC_EventUnregisterHandler(type=%u)\n", type);
    (void)ctx; (void)handler;
    return 0;
}

/* ---- Friends ------------------------------------------------------------ */

__declspec(dllexport) int UPC_FriendAdd(void *ctx, void *search,
    void *cb, void *cbd) {
    emu_log("UPC_FriendAdd\n");
    (void)ctx; (void)search; (void)cb; (void)cbd;
    return 0;
}

__declspec(dllexport) int UPC_FriendCheck(void *ctx, char *userId) {
    emu_log("UPC_FriendCheck\n");
    (void)ctx; (void)userId;
    return 0;
}

__declspec(dllexport) int UPC_FriendCheck_Extended(void *ctx, char *userId,
    void *outIsFriend) {
    emu_log("UPC_FriendCheck_Extended\n");
    (void)ctx; (void)userId; (void)outIsFriend;
    return 0;
}

__declspec(dllexport) int UPC_FriendListFree(void *ctx, void *list) {
    emu_log("UPC_FriendListFree\n");
    (void)ctx; (void)list;
    return 0;
}

__declspec(dllexport) int UPC_FriendListGet(void *ctx, unsigned filter,
    void *outList, void *cb, void *cbd) {
    emu_log("UPC_FriendListGet\n");
    (void)ctx; (void)filter; (void)outList; (void)cb; (void)cbd;
    return (int)0xFFFFFFF3; /* -0xD = "Failed precondition" — offline */
}

__declspec(dllexport) int UPC_FriendRemove(void *ctx, void *userId,
    void *cb, void *cbd) {
    emu_log("UPC_FriendRemove\n");
    (void)ctx; (void)userId; (void)cb; (void)cbd;
    return 0;
}

/* ---- Id ----------------------------------------------------------------- */

__declspec(dllexport) const char * UPC_IdGet(void *ctx) {
    emu_log("UPC_IdGet\n");
    context_data *data = (context_data *)ctx;
    return data->config.uplay_id;
}

__declspec(dllexport) int UPC_IdGet_Extended(void *ctx, const char **outId) {
    emu_log("UPC_IdGet_Extended\n");
    context_data *data = (context_data *)ctx;
    *outId = data->config.uplay_id;
    return 0;
}

/* ---- Init / Uninit ------------------------------------------------------ */

__declspec(dllexport) int UPC_Init(unsigned inVersion, int appid) {
    emu_log("UPC_Init(ver=%u, appid=%d)\n", inVersion, appid);

    const char *dll_dir = get_dll_dir();
    char ini_path[MAX_PATH];
    snprintf(ini_path, MAX_PATH, "%suplay_r2.ini", dll_dir);

    int save_type = GetPrivateProfileIntA("Settings", "SaveType", 0, ini_path);

    if (save_type == 1) {
        char rel[MAX_PATH];
        get_ini_string("Settings", "SavePath", "SAVE_GAMES", ini_path, rel, MAX_PATH);
        snprintf(g_config.save_directory, MAX_PATH, "%s%s", dll_dir, rel);
    } else if (save_type == 2) {
        get_ini_string("Settings", "SavePath", "SAVE_GAMES", ini_path,
                       g_config.save_directory, MAX_PATH);
    } else {
        char appdata[MAX_PATH] = {0};
        if (SUCCEEDED(SHGetFolderPathA(NULL, CSIDL_APPDATA, NULL, 0, appdata))) {
            snprintf(g_config.save_directory, MAX_PATH,
                     "%s\\Goldberg UplayEmu Saves", appdata);
        } else {
            strcpy(g_config.save_directory, "SAVE");
        }
    }

    /* Append appid to save path */
    {
        char tmp[MAX_PATH];
        snprintf(tmp, MAX_PATH, "%s\\%d", g_config.save_directory, appid);
        strcpy(g_config.save_directory, tmp);
    }
    ensure_dir(g_config.save_directory);

    get_ini_string("Settings", "Email", "gold@berg", ini_path, g_config.email, 256);
    get_ini_string("Settings", "Language", "en-US", ini_path, g_config.language, 32);
    get_ini_string("Settings", "Username", "Mr_Goldberg", ini_path, g_config.name, 256);
    get_ini_string("Settings", "UserId",
                   "80f33a39-e682-4d1f-b693-39267e890df2", ini_path, g_config.uplay_id, 128);
    get_ini_string("Settings", "GameId",
                   "66333333-e688-4d1f-b693-39267e890df2", ini_path, g_config.game_appid, 128);
    /* Provide a fake but non-empty ticket so the game doesn't choke on empty string.
     * Real tickets are base64-encoded Ubisoft auth tokens, but the game should
     * skip validation when /uplaypc:off or UPC_IsInOfflineMode returns 1. */
    strcpy(g_config.ticket, "OFFLINE_MODE_TICKET_ForHonor_569");
    g_config.appid = (unsigned int)appid;

    /* Parse DLC list */
    {
        char raw[32767] = {0};
        GetPrivateProfileSectionA("DLC", raw, sizeof(raw), ini_path);
        char *p = raw;
        g_config.dlc_count = 0;
        while (*p && g_config.dlc_count < MAX_DLCS) {
            unsigned int val = (unsigned int)strtoul(p, NULL, 10);
            if (val > 0) g_config.dlcs[g_config.dlc_count++] = val;
            p += strlen(p) + 1;
        }
    }

    /* Parse Items list */
    {
        char raw[32767] = {0};
        GetPrivateProfileSectionA("Items", raw, sizeof(raw), ini_path);
        char *p = raw;
        g_config.item_count = 0;
        while (*p && g_config.item_count < MAX_ITEMS) {
            unsigned int val = (unsigned int)strtoul(p, NULL, 10);
            if (val > 0) g_config.items[g_config.item_count++] = val;
            p += strlen(p) + 1;
        }
    }

    g_initialized = 1;
    emu_log("UPC_Init OK: save=%s user=%s lang=%s appid=%u dlcs=%d items=%d\n",
            g_config.save_directory, g_config.name, g_config.language,
            g_config.appid, g_config.dlc_count, g_config.item_count);
    return 0;
}

__declspec(dllexport) void UPC_Uninit(void) {
    emu_log("UPC_Uninit\n");
    g_initialized = 0;
}

/* ---- Install chunks ----------------------------------------------------- */

__declspec(dllexport) int UPC_InstallChunkListFree(void *ctx, void *cl) {
    emu_log("UPC_InstallChunkListFree\n");
    if (!ctx || !cl) return -13;
    chunk_list_t *chunks = (chunk_list_t *)cl;
    if (chunks->chunk_list) free(chunks->chunk_list);
    free(chunks);
    return 0;
}

__declspec(dllexport) int UPC_InstallChunkListGet(void *ctx, void **outList) {
    emu_log("UPC_InstallChunkListGet\n");
    if (!ctx || !outList) return -13;
    chunk_list_t *cl = (chunk_list_t *)calloc(1, sizeof(chunk_list_t));
    cl->number_chunks = 0;
    cl->chunk_list = NULL;
    *outList = cl;
    return 0;
}

__declspec(dllexport) int UPC_InstallChunksOrderUpdate(void *ctx, void *ids,
    unsigned count) {
    emu_log("UPC_InstallChunksOrderUpdate\n");
    (void)ctx; (void)ids; (void)count;
    return 0;
}

__declspec(dllexport) int UPC_InstallChunksOrderUpdate_Extended(void *ctx,
    void *ids, unsigned count, void *u1, void *u2) {
    emu_log("UPC_InstallChunksOrderUpdate_Extended\n");
    (void)ctx; (void)ids; (void)count; (void)u1; (void)u2;
    return 0;
}

__declspec(dllexport) int UPC_InstallChunksPresenceCheck(void *ctx, void *ids,
    unsigned count) {
    emu_log("UPC_InstallChunksPresenceCheck(%u chunks)\n", count);
    (void)ctx; (void)ids;
    return 0;
}

__declspec(dllexport) const char * UPC_InstallLanguageGet(void *ctx) {
    emu_log("UPC_InstallLanguageGet\n");
    context_data *data = (context_data *)ctx;
    return data->config.language;
}

__declspec(dllexport) int UPC_InstallLanguageGet_Extended(void *ctx,
    const char **outLang) {
    emu_log("UPC_InstallLanguageGet_Extended\n");
    context_data *data = (context_data *)ctx;
    *outLang = data->config.language;
    return 0;
}

/* ---- CrossBoot / Offline ------------------------------------------------ */

__declspec(dllexport) int UPC_IsCrossBootAllowed(void *ctx, void *outAllowed) {
    emu_log("UPC_IsCrossBootAllowed\n");
    (void)ctx; (void)outAllowed;
    return 0;
}

__declspec(dllexport) int UPC_IsInOfflineMode(void *ctx, int *outOffline) {
    emu_log("UPC_IsInOfflineMode -> offline=1\n");
    (void)ctx;
    if (outOffline) *outOffline = 1;
    return 0;
}

/* ---- Launch ------------------------------------------------------------- */

__declspec(dllexport) int UPC_LaunchApp(void *ctx, unsigned productId, void *u) {
    emu_log("UPC_LaunchApp(%u)\n", productId);
    (void)ctx; (void)u;
    return 0;
}

__declspec(dllexport) int UPC_LaunchAppParamListFree(void *ctx, void *list) {
    emu_log("UPC_LaunchAppParamListFree\n");
    (void)ctx; (void)list;
    return 0;
}

__declspec(dllexport) int UPC_LaunchAppParamListGet(void *ctx, void *outList,
    void *cb, void *cbd) {
    emu_log("UPC_LaunchAppParamListGet\n");
    (void)ctx; (void)outList; (void)cb; (void)cbd;
    return 0;
}

/* ---- Multiplayer -------------------------------------------------------- */

__declspec(dllexport) int UPC_MultiplayerInvite(void *ctx, void *userId,
    void *cb, void *cbd) {
    emu_log("UPC_MultiplayerInvite\n");
    (void)ctx; (void)userId; (void)cb; (void)cbd;
    return 0;
}

__declspec(dllexport) int UPC_MultiplayerInviteAnswer(void *ctx, void *sender,
    unsigned accepted, void *cb, void *cbd) {
    emu_log("UPC_MultiplayerInviteAnswer\n");
    (void)ctx; (void)sender; (void)accepted; (void)cb; (void)cbd;
    return 0;
}

__declspec(dllexport) int UPC_MultiplayerSessionClear(void *ctx) {
    emu_log("UPC_MultiplayerSessionClear\n");
    (void)ctx;
    return 0;
}

__declspec(dllexport) int UPC_MultiplayerSessionClear_Extended(void *ctx,
    void *cb, void *cbd) {
    emu_log("UPC_MultiplayerSessionClear_Extended\n");
    (void)ctx; (void)cb; (void)cbd;
    return 0;
}

__declspec(dllexport) int UPC_MultiplayerSessionFree(void *ctx, void *session) {
    emu_log("UPC_MultiplayerSessionFree\n");
    (void)ctx; (void)session;
    return 0;
}

__declspec(dllexport) int UPC_MultiplayerSessionGet(void *ctx, void *outSession) {
    emu_log("UPC_MultiplayerSessionGet\n");
    (void)ctx; (void)outSession;
    return 0;
}

__declspec(dllexport) int UPC_MultiplayerSessionSet(void *ctx, void *session) {
    emu_log("UPC_MultiplayerSessionSet\n");
    (void)ctx; (void)session;
    return 0;
}

__declspec(dllexport) int UPC_MultiplayerSessionSet_Extended(void *ctx,
    void *session, void *cb, void *cbd) {
    emu_log("UPC_MultiplayerSessionSet_Extended\n");
    (void)ctx; (void)session; (void)cb; (void)cbd;
    return 0;
}

/* ---- Name --------------------------------------------------------------- */

__declspec(dllexport) const char * UPC_NameGet(void *ctx) {
    emu_log("UPC_NameGet\n");
    context_data *data = (context_data *)ctx;
    return data->config.name;
}

__declspec(dllexport) int UPC_NameGet_Extended(void *ctx, const char **outName) {
    emu_log("UPC_NameGet_Extended\n");
    context_data *data = (context_data *)ctx;
    *outName = data->config.name;
    return 0;
}

/* ---- Overlay ------------------------------------------------------------ */

__declspec(dllexport) int UPC_OverlayBrowserUrlShow(void *ctx, void *url) {
    emu_log("UPC_OverlayBrowserUrlShow\n");
    (void)ctx; (void)url;
    return 0;
}

__declspec(dllexport) int UPC_OverlayFriendInvitationShow(void *ctx,
    void *idList, unsigned idCount) {
    emu_log("UPC_OverlayFriendInvitationShow\n");
    (void)ctx; (void)idList; (void)idCount;
    return 0;
}

__declspec(dllexport) int UPC_OverlayFriendInvitationShow_Extended(void *ctx,
    void *idList, unsigned idCount, void *u1, void *u2) {
    emu_log("UPC_OverlayFriendInvitationShow_Extended\n");
    (void)ctx; (void)idList; (void)idCount; (void)u1; (void)u2;
    return 0;
}

__declspec(dllexport) int UPC_OverlayFriendSelectionFree(void *ctx, void *sel) {
    emu_log("UPC_OverlayFriendSelectionFree\n");
    (void)ctx; (void)sel;
    return 0;
}

__declspec(dllexport) int UPC_OverlayFriendSelectionShow(void *ctx,
    void *idList, unsigned idCount, void *outSel, void *cb, void *cbd) {
    emu_log("UPC_OverlayFriendSelectionShow\n");
    (void)ctx; (void)idList; (void)idCount; (void)outSel; (void)cb; (void)cbd;
    return 0;
}

__declspec(dllexport) int UPC_OverlayMicroAppShow(void *ctx, void *appName,
    void *paramList, void *u1, void *u2) {
    emu_log("UPC_OverlayMicroAppShow\n");
    (void)ctx; (void)appName; (void)paramList; (void)u1; (void)u2;
    return 0;
}

__declspec(dllexport) int UPC_OverlayNotificationShow(void *ctx, unsigned id) {
    emu_log("UPC_OverlayNotificationShow(%u)\n", id);
    (void)ctx;
    return 0;
}

__declspec(dllexport) int UPC_OverlayNotificationShow_Extended(void *ctx,
    unsigned id, void *u1) {
    emu_log("UPC_OverlayNotificationShow_Extended(%u)\n", id);
    (void)ctx; (void)u1;
    return 0;
}

__declspec(dllexport) int UPC_OverlayShow(void *ctx, unsigned section,
    void *cb, void *cbd) {
    emu_log("UPC_OverlayShow(%u)\n", section);
    (void)ctx; (void)cb; (void)cbd;
    return 0;
}

/* ---- Product ------------------------------------------------------------ */

__declspec(dllexport) int UPC_ProductAddonTrack(void *ctx, unsigned productId,
    void *cb, void *cbd) {
    emu_log("UPC_ProductAddonTrack(%u)\n", productId);
    (void)ctx; (void)cb; (void)cbd;
    return 0;
}

__declspec(dllexport) int UPC_ProductConsume(void *ctx, unsigned productId,
    unsigned quantity, void *txId, void *sig, void *outRespSig,
    void *cb, void *cbd) {
    emu_log("UPC_ProductConsume(%u)\n", productId);
    (void)ctx; (void)quantity; (void)txId; (void)sig; (void)outRespSig;
    (void)cb; (void)cbd;
    return 0;
}

__declspec(dllexport) int UPC_ProductConsumeSignatureFree(void *ctx, void *sig) {
    emu_log("UPC_ProductConsumeSignatureFree\n");
    (void)ctx; (void)sig;
    return 0;
}

__declspec(dllexport) int UPC_ProductListFree(void *ctx, void *pl) {
    emu_log("UPC_ProductListFree\n");
    if (pl) {
        product_list_t *plist = (product_list_t *)pl;
        if (plist->out) {
            for (unsigned i = 0; i < plist->number; i++) {
                if (plist->out[i]) free(plist->out[i]);
            }
            free(plist->out);
        }
        free(plist);
    }
    return 0;
}

__declspec(dllexport) int UPC_ProductListGet(void *ctx, char *userId,
    unsigned filter, void **outList, void *cb, void *cbd) {
    emu_log("UPC_ProductListGet(user=%s, filter=%u)\n",
            userId ? userId : "(null)", filter);
    context_data *data = (context_data *)ctx;
    cbq_push(&data->cb, (upc_callback_fn)cb, cbd, 0);

    int total = 1 + data->config.dlc_count + data->config.item_count;
    product_list_t *pl = (product_list_t *)calloc(1, sizeof(product_list_t));
    pl->out = (product_t **)calloc(total, sizeof(product_t *));

    int idx = 0;
    /* Main app */
    {
        product_t *p = (product_t *)calloc(1, sizeof(product_t));
        p->appid = data->config.appid; p->type = 1; p->state = 1;
        p->unk_3 = 3; p->unk_0 = 0; p->unk_1 = 1;
        pl->out[idx++] = p;
    }
    /* DLCs */
    for (int i = 0; i < data->config.dlc_count; i++) {
        product_t *p = (product_t *)calloc(1, sizeof(product_t));
        p->appid = data->config.dlcs[i]; p->type = 2; p->state = 1;
        p->unk_3 = 3; p->unk_0 = 0; p->unk_1 = 1;
        pl->out[idx++] = p;
    }
    /* Items */
    for (int i = 0; i < data->config.item_count; i++) {
        product_t *p = (product_t *)calloc(1, sizeof(product_t));
        p->appid = data->config.items[i]; p->type = 4; p->state = 4;
        p->unk_3 = 3; p->unk_0 = 0; p->unk_1 = 1;
        pl->out[idx++] = p;
    }

    pl->number = (unsigned int)idx;
    *outList = pl;
    return 0x10000;
}

/* ---- Rich Presence ------------------------------------------------------ */

__declspec(dllexport) int UPC_RichPresenceSet(void *ctx, unsigned id, void *tokens) {
    emu_log("UPC_RichPresenceSet(%u)\n", id);
    (void)ctx; (void)tokens;
    return 0;
}

__declspec(dllexport) int UPC_RichPresenceSet_Extended(void *ctx, unsigned id,
    void *tokens, void *u1) {
    emu_log("UPC_RichPresenceSet_Extended(%u)\n", id);
    (void)ctx; (void)tokens; (void)u1;
    return 0;
}

/* ---- Browser ------------------------------------------------------------ */

__declspec(dllexport) int UPC_ShowBrowserUrl(void *ctx, void *url) {
    emu_log("UPC_ShowBrowserUrl\n");
    (void)ctx; (void)url;
    return 0;
}

/* ---- Storage ------------------------------------------------------------ */

__declspec(dllexport) int UPC_StorageFileClose(void *ctx, unsigned handle) {
    emu_log("UPC_StorageFileClose(%u)\n", handle);
    (void)ctx;
    _close((int)handle);
    return 0;
}

__declspec(dllexport) int UPC_StorageFileDelete(void *ctx, char *filename) {
    emu_log("UPC_StorageFileDelete(%s)\n", filename ? filename : "(null)");
    context_data *data = (context_data *)ctx;
    char path[MAX_PATH];
    snprintf(path, MAX_PATH, "%s\\%s", data->config.save_directory, filename);
    if (DeleteFileA(path)) return 0;
    return -1;
}

__declspec(dllexport) int UPC_StorageFileListFree(void *ctx, void *fl) {
    emu_log("UPC_StorageFileListFree\n");
    if (!fl) return -13;
    file_list_t *flist = (file_list_t *)fl;
    for (unsigned i = 0; i < flist->number; i++) {
        if (flist->files[i]) {
            if (flist->files[i]->file_name) free(flist->files[i]->file_name);
            if (flist->files[i]->unknown) free(flist->files[i]->unknown);
            free(flist->files[i]);
        }
    }
    if (flist->files) free(flist->files);
    free(flist);
    return 0;
}

__declspec(dllexport) int UPC_StorageFileListGet(void *ctx, void **outList) {
    emu_log("UPC_StorageFileListGet\n");
    if (!ctx || !outList) return -13;
    context_data *data = (context_data *)ctx;

    /* Count files */
    WIN32_FIND_DATAA fd;
    char pattern[MAX_PATH];
    snprintf(pattern, MAX_PATH, "%s\\*", data->config.save_directory);
    HANDLE hFind = FindFirstFileA(pattern, &fd);

    file_list_t *fl = (file_list_t *)calloc(1, sizeof(file_list_t));
    fl->number = 0;
    fl->files = NULL;

    if (hFind == INVALID_HANDLE_VALUE) {
        *outList = fl;
        return 0;
    }

    /* First pass: count */
    int count = 0;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            DWORD sz = fd.nFileSizeLow;
            if (sz >= EXTRA_SAVE_PADDING) count++;
        }
    } while (FindNextFileA(hFind, &fd));
    FindClose(hFind);

    if (count == 0) {
        *outList = fl;
        return 0;
    }

    fl->files = (file_data_t **)calloc(count, sizeof(file_data_t *));

    /* Second pass: fill */
    hFind = FindFirstFileA(pattern, &fd);
    int idx = 0;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            DWORD sz = fd.nFileSizeLow;
            if (sz >= EXTRA_SAVE_PADDING && idx < count) {
                file_data_t *f = (file_data_t *)calloc(1, sizeof(file_data_t));
                f->file_name = _strdup(fd.cFileName);
                f->unknown = (unsigned int *)calloc(1, sizeof(unsigned int));
                f->file_size = sz - EXTRA_SAVE_PADDING;
                f->padding = 0;
                /* Convert FILETIME to ms since epoch */
                ULARGE_INTEGER uli;
                uli.LowPart = fd.ftLastWriteTime.dwLowDateTime;
                uli.HighPart = fd.ftLastWriteTime.dwHighDateTime;
                f->last_modified = (uli.QuadPart - 116444736000000000ULL) / 10000ULL;
                fl->files[idx++] = f;
            }
        }
    } while (FindNextFileA(hFind, &fd));
    FindClose(hFind);

    fl->number = (unsigned int)idx;
    *outList = fl;
    return 0;
}

__declspec(dllexport) int UPC_StorageFileOpen(void *ctx, char *filename,
    unsigned flags, int *outHandle) {
    emu_log("UPC_StorageFileOpen(%s, flags=%u)\n", filename ? filename : "(null)", flags);
    context_data *data = (context_data *)ctx;
    char path[MAX_PATH];
    snprintf(path, MAX_PATH, "%s\\%s", data->config.save_directory, filename);

    int oflag = _O_BINARY | _O_CREAT | _O_RDWR;
    if (flags == 0x2) oflag |= _O_TRUNC;
    int fh = _open(path, oflag, _S_IREAD | _S_IWRITE);
    *outHandle = fh;
    return 0;
}

__declspec(dllexport) int UPC_StorageFileRead(void *ctx, int handle,
    int bytesToRead, unsigned offset, void *outData, int *outBytesRead,
    void *cb, void *cbd) {
    emu_log("UPC_StorageFileRead(h=%d, sz=%d, off=%u)\n", handle, bytesToRead, offset);
    context_data *data = (context_data *)ctx;
    _lseek(handle, (long)(offset + EXTRA_SAVE_PADDING), SEEK_SET);
    int ret = _read(handle, outData, bytesToRead);
    int result = 0;
    if (ret >= 0) {
        *outBytesRead = ret;
    } else {
        result = -1;
    }
    cbq_push(&data->cb, (upc_callback_fn)cb, cbd, (unsigned long)result);
    return 0x10000;
}

__declspec(dllexport) int UPC_StorageFileWrite(void *ctx, int handle,
    void *inData, int size, void *cb, void *cbd) {
    emu_log("UPC_StorageFileWrite(h=%d, sz=%d)\n", handle, size);
    context_data *data = (context_data *)ctx;
    char padding[EXTRA_SAVE_PADDING] = {0};
    _write(handle, padding, sizeof(padding));
    int ret = _write(handle, inData, size);
    int result = (ret < 0) ? -1 : 0;
    cbq_push(&data->cb, (upc_callback_fn)cb, cbd, (unsigned long)result);
    return 0x10000;
}

/* ---- Store -------------------------------------------------------------- */

__declspec(dllexport) int UPC_StoreCheckout(void *ctx, unsigned id) {
    emu_log("UPC_StoreCheckout(%u)\n", id);
    (void)ctx;
    return 0;
}

__declspec(dllexport) int UPC_StoreIsEnabled(void *ctx) {
    emu_log("UPC_StoreIsEnabled\n");
    (void)ctx;
    return 1; /* true */
}

__declspec(dllexport) int UPC_StoreIsEnabled_Extended(void *ctx, int *outEnabled) {
    emu_log("UPC_StoreIsEnabled_Extended\n");
    (void)ctx;
    if (outEnabled) *outEnabled = 1;
    return 0;
}

__declspec(dllexport) int UPC_StoreLanguageSet(void *ctx, char *lang) {
    emu_log("UPC_StoreLanguageSet(%s)\n", lang ? lang : "(null)");
    (void)ctx;
    return 0;
}

__declspec(dllexport) int UPC_StorePartnerGet(void *ctx) {
    emu_log("UPC_StorePartnerGet\n");
    (void)ctx;
    return 0;
}

__declspec(dllexport) int UPC_StorePartnerGet_Extended(void *ctx, void *out) {
    emu_log("UPC_StorePartnerGet_Extended\n");
    (void)ctx; (void)out;
    return 0;
}

__declspec(dllexport) int UPC_StoreProductDetailsShow(void *ctx, unsigned id) {
    emu_log("UPC_StoreProductDetailsShow(%u)\n", id);
    (void)ctx;
    return 0;
}

__declspec(dllexport) int UPC_StoreProductListFree(void *ctx, void *list) {
    emu_log("UPC_StoreProductListFree\n");
    (void)ctx; (void)list;
    return 0;
}

__declspec(dllexport) int UPC_StoreProductListGet(void *ctx, void *outList,
    void *cb, void *cbd) {
    emu_log("UPC_StoreProductListGet\n");
    (void)ctx; (void)outList; (void)cb; (void)cbd;
    return 0;
}

__declspec(dllexport) int UPC_StoreProductsShow(void *ctx, unsigned *tags) {
    emu_log("UPC_StoreProductsShow\n");
    (void)ctx; (void)tags;
    return 0;
}

/* ---- Streaming ---------------------------------------------------------- */

__declspec(dllexport) int UPC_StreamingCurrentUserCountryFree(void *ctx, void *c) {
    emu_log("UPC_StreamingCurrentUserCountryFree\n");
    (void)ctx; (void)c;
    return 0;
}

__declspec(dllexport) int UPC_StreamingCurrentUserCountryGet(void *ctx, void *out) {
    emu_log("UPC_StreamingCurrentUserCountryGet\n");
    (void)ctx; (void)out;
    return 0;
}

__declspec(dllexport) int UPC_StreamingDeviceTypeGet(void *ctx, void *out) {
    emu_log("UPC_StreamingDeviceTypeGet\n");
    (void)ctx; (void)out;
    return 0;
}

__declspec(dllexport) int UPC_StreamingInputGamepadTypeGet(void *ctx, void *out) {
    emu_log("UPC_StreamingInputGamepadTypeGet\n");
    (void)ctx; (void)out;
    return 0;
}

__declspec(dllexport) int UPC_StreamingInputTypeGet(void *ctx, void *out) {
    emu_log("UPC_StreamingInputTypeGet\n");
    (void)ctx; (void)out;
    return 0;
}

__declspec(dllexport) int UPC_StreamingNetworkDelayForInputGet(void *ctx, void *out) {
    emu_log("UPC_StreamingNetworkDelayForInputGet\n");
    (void)ctx; (void)out;
    return 0;
}

__declspec(dllexport) int UPC_StreamingNetworkDelayForVideoGet(void *ctx, void *out) {
    emu_log("UPC_StreamingNetworkDelayForVideoGet\n");
    (void)ctx; (void)out;
    return 0;
}

__declspec(dllexport) int UPC_StreamingNetworkDelayRoundtripGet(void *ctx, void *out) {
    emu_log("UPC_StreamingNetworkDelayRoundtripGet\n");
    (void)ctx; (void)out;
    return 0;
}

__declspec(dllexport) int UPC_StreamingResolutionFree(void *ctx, void *res) {
    emu_log("UPC_StreamingResolutionFree\n");
    (void)ctx; (void)res;
    return 0;
}

__declspec(dllexport) int UPC_StreamingResolutionGet(void *ctx, void *out) {
    emu_log("UPC_StreamingResolutionGet\n");
    (void)ctx; (void)out;
    return 0;
}

__declspec(dllexport) int UPC_StreamingTextEntryClose(void *ctx) {
    emu_log("UPC_StreamingTextEntryClose\n");
    (void)ctx;
    return 0;
}

__declspec(dllexport) int UPC_StreamingTextEntryOpen(void *ctx, void *params) {
    emu_log("UPC_StreamingTextEntryOpen\n");
    (void)ctx; (void)params;
    return 0;
}

__declspec(dllexport) int UPC_StreamingTypeGet(void *ctx, void *out) {
    emu_log("UPC_StreamingTypeGet\n");
    (void)ctx; (void)out;
    return 0;
}

/* ---- Ticket ------------------------------------------------------------- */

__declspec(dllexport) const char * UPC_TicketGet(void *ctx) {
    emu_log("UPC_TicketGet\n");
    context_data *data = (context_data *)ctx;
    return data->config.ticket;
}

__declspec(dllexport) int UPC_TicketGet_Extended(void *ctx, const char **outTicket) {
    emu_log("UPC_TicketGet_Extended\n");
    context_data *data = (context_data *)ctx;
    *outTicket = data->config.ticket;
    return 0;
}

/* ---- Update ------------------------------------------------------------- */

static int g_update_count = 0;

__declspec(dllexport) int UPC_Update(void *ctx) {
    if (g_update_count < 5) { emu_log("UPC_Update\n"); g_update_count++; }
    context_data *data = (context_data *)ctx;
    cb_entry e;
    while (cbq_pop(&data->cb, &e)) {
        emu_log("UPC_Update: dispatching callback result=%lu\n", e.result);
        if (e.fn) e.fn(e.result, e.data);
    }
    return 0;
}

/* ---- User --------------------------------------------------------------- */

__declspec(dllexport) int UPC_UserAccountCountryGet(void *ctx, void *outCountry) {
    emu_log("UPC_UserAccountCountryGet\n");
    (void)ctx; (void)outCountry;
    return 0;
}

__declspec(dllexport) int UPC_UserFree(void *ctx, void *user) {
    emu_log("UPC_UserFree\n");
    if (!ctx || !user) return -13;
    uplay_user_t *u = (uplay_user_t *)user;
    if (u->uplay_id) free(u->uplay_id);
    if (u->username) free(u->username);
    if (u->unknown_int) free(u->unknown_int);
    free(u);
    return 0;
}

__declspec(dllexport) int UPC_UserGet(void *ctx, char *optUserId,
    void **outUser, void *cb, void *cbd) {
    emu_log("UPC_UserGet(user=%s)\n", optUserId ? optUserId : "(self)");
    context_data *data = (context_data *)ctx;
    cbq_push(&data->cb, (upc_callback_fn)cb, cbd, 0);

    uplay_user_t *u = (uplay_user_t *)calloc(1, sizeof(uplay_user_t));
    u->uplay_id = _strdup(data->config.uplay_id);
    u->username = _strdup(data->config.name);
    u->unknown = NULL;
    u->unknown_int = (unsigned int *)calloc(1, sizeof(unsigned int));
    *(u->unknown_int) = 1;

    *outUser = u;
    return 0x10000;
}

__declspec(dllexport) int UPC_UserPlayedWithAdd(void *ctx, char *userIdList,
    int listLen) {
    emu_log("UPC_UserPlayedWithAdd\n");
    (void)ctx; (void)userIdList; (void)listLen;
    return 0;
}

__declspec(dllexport) int UPC_UserPlayedWithAdd_Extended(void *ctx,
    char *userIdList, int listLen, void *u1) {
    emu_log("UPC_UserPlayedWithAdd_Extended\n");
    (void)ctx; (void)userIdList; (void)listLen; (void)u1;
    return 0;
}
