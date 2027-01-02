/* logs.c (included by version_proxy.c, 2027-01-02): every line of a log has its date, and the logs of the last starts are kept.
 * The log of this start is where it always was (<game>\fh_console.log, game_internal.log, version_proxy.log). At the next start it goes to FHUnchained\logs with the time it began in its name:
 * fh_console_2027-01-02_08-40-01.log. The newest LOGS_KEEP of each are kept. So the log of a crash is still there after the game was started again. */
#include "../fhu_version.h"
#define LOGS_KEEP 10
static int log_stamp(char *b, size_t n) {          /* "[2027-01-02 08:40:01.123]" */
    SYSTEMTIME t;
    GetLocalTime(&t);
    return snprintf(b, n, "[%04d-%02d-%02d %02d:%02d:%02d.%03d]", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
}
static int log_error_window(void) { return strstr(GetCommandLineA(), "/showerror:") != NULL; }      /* the game starts itself again only to say that it crashed: the logs of the crash stay as they are */
/* when a log began: the date of its first line, else when it was written last */
static void log_began(const char *path, char *b, size_t n) {
    char l[32] = "";
    int y, mo, d, h, mi, s;
    FILE *f = fopen(path, "r");
    if (f) { if (!fgets(l, sizeof(l), f)) l[0] = 0; fclose(f); }
    if (sscanf(l, "[%4d-%2d-%2d %2d:%2d:%2d", &y, &mo, &d, &h, &mi, &s) != 6) {
        WIN32_FILE_ATTRIBUTE_DATA a; FILETIME lt; SYSTEMTIME t;
        if (!GetFileAttributesExA(path, GetFileExInfoStandard, &a) || !FileTimeToLocalFileTime(&a.ftLastWriteTime, &lt) || !FileTimeToSystemTime(&lt, &t)) GetLocalTime(&t);
        y = t.wYear; mo = t.wMonth; d = t.wDay; h = t.wHour; mi = t.wMinute; s = t.wSecond;
    }
    snprintf(b, n, "%04d-%02d-%02d_%02d-%02d-%02d", y, mo, d, h, mi, s);
}
/* before a log is opened anew: dir = FHUnchained\logs, path = <game>\<name>.log */
static void log_keep_in(const char *dir, const char *path) {
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &a) || (!a.nFileSizeLow && !a.nFileSizeHigh)) return;
    const char *nm = strrchr(path, '\\'); nm = nm ? nm + 1 : path;
    int ln = (int)strlen(nm) - 4;                  /* without ".log" */
    if (ln < 1 || ln > 60) return;
    char at[40], to[MAX_PATH * 2], find[MAX_PATH * 2];
    log_began(path, at, sizeof(at));
    CreateDirectoryA(dir, NULL);
    snprintf(to, sizeof(to), "%s\\%.*s_%s.log", dir, ln, nm, at);
    if (!MoveFileExA(path, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) return;
    for (int guard = 0; guard < 200; guard++) {    /* the date is in the name: the smallest name is the oldest */
        WIN32_FIND_DATAA fd; char old[MAX_PATH] = ""; int n = 0;
        snprintf(find, sizeof(find), "%s\\%.*s_20*.log", dir, ln, nm);
        HANDLE h = FindFirstFileA(find, &fd);
        if (h == INVALID_HANDLE_VALUE) return;
        do { n++; if (!old[0] || _stricmp(fd.cFileName, old) < 0) snprintf(old, sizeof(old), "%s", fd.cFileName); } while (FindNextFileA(h, &fd));
        FindClose(h);
        if (n <= LOGS_KEEP) return;
        snprintf(to, sizeof(to), "%s\\%s", dir, old);
        if (!DeleteFileA(to)) return;
    }
}
/* the log's first lines: what a report needs to be understood (nothing about the player). sum: of this version.dll, tells two builds of one version apart */
static void log_first_lines(FILE *f, uint32_t sum) {
    char st[40], build[32] = "?", gpu[3][128] = { "", "", "" };
    DWORD n = sizeof(build), ubr = 0, u = sizeof(ubr);
    int g = 0;
    log_stamp(st, sizeof(st));
    RegGetValueA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", "CurrentBuild", RRF_RT_REG_SZ, NULL, build, &n);
    RegGetValueA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", "UBR", RRF_RT_REG_DWORD, NULL, &ubr, &u);
    DISPLAY_DEVICEA d;
    for (DWORD i = 0; g < 3; i++) {
        memset(&d, 0, sizeof(d)); d.cb = sizeof(d);
        if (!EnumDisplayDevicesA(NULL, i, &d, 0)) break;
        int there = 0;
        for (int k = 0; k < g; k++) there |= !strcmp(gpu[k], d.DeviceString);
        if (!there && d.DeviceString[0]) snprintf(gpu[g++], sizeof(gpu[0]), "%s", d.DeviceString);      /* each screen of a card is one */
    }
    MEMORYSTATUSEX m; m.dwLength = sizeof(m);
    if (!GlobalMemoryStatusEx(&m)) m.ullTotalPhys = 0;
    fprintf(f, "%s For Honor: Unchained v%s (version.dll %08x)\n", st, FHU_VERSION, (unsigned)sum);
    fprintf(f, "%s Windows build %s.%lu, %.0f GB of memory, graphics: %s%s%s%s%s\n", st, build, (unsigned long)ubr, m.ullTotalPhys / 1073741824.0, g ? gpu[0] : "?",
            g > 1 ? ", " : "", gpu[1], g > 2 ? ", " : "", gpu[2]);
    fflush(f);
}
