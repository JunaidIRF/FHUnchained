/* logs.c: the log of the last start goes to the logs folder with its date, ten of each are kept, the newest ones; other files there stay. */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "logs.c"
static int bad;
#define CK(c, t) do { if (!(c)) { printf("FAIL: %s\n", t); bad++; } } while (0)
static void put(const char *p, const char *t) { FILE *f = fopen(p, "w"); if (f) { fputs(t, f); fclose(f); } }
static int there(const char *p) { return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES; }
int main(void) {
    char tmp[MAX_PATH], root[MAX_PATH], dir[MAX_PATH + 16], log[MAX_PATH + 32], other[MAX_PATH + 32], p[MAX_PATH + 96], l[64];
    GetTempPathA(MAX_PATH, tmp);
    snprintf(root, sizeof(root), "%sfhu_logs_%lu", tmp, GetCurrentProcessId()); CreateDirectoryA(root, NULL);
    snprintf(dir, sizeof(dir), "%s\\logs", root); snprintf(log, sizeof(log), "%s\\fh_console.log", root); snprintf(other, sizeof(other), "%s\\logs\\fh_console_mine.log", root);
    log_keep_in(dir, log); CK(!there(dir), "no log yet: nothing is made");
    for (int d = 1; d <= 14; d++) {
        snprintf(l, sizeof(l), "[2026-12-%02d 08:40:01.123] first line\n[2026-12-%02d 09:00:00.000] last\n", d, d);
        put(log, l); log_keep_in(dir, log);
        CK(!there(log), "the log has moved");
        if (d == 1) put(other, "a player's own copy\n");
    }
    for (int d = 1; d <= 14; d++) { snprintf(p, sizeof(p), "%s\\fh_console_2026-12-%02d_08-40-01.log", dir, d); CK(there(p) == (d > 4), d > 4 ? "the newest ten are there" : "the oldest are gone"); }
    CK(there(other), "a file with another name stays");
    put(log, "[08:40:01.123] a log of version 0.0.1, without a date\n"); log_keep_in(dir, log);
    SYSTEMTIME t; GetLocalTime(&t); snprintf(p, sizeof(p), "%s\\fh_console_%04d-%02d-%02d_*.log", dir, t.wYear, t.wMonth, t.wDay);
    WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(p, &fd); CK(h != INVALID_HANDLE_VALUE, "an old log gets the date of its file"); if (h != INVALID_HANDLE_VALUE) FindClose(h);
    put(log, ""); log_keep_in(dir, log); CK(there(log), "an empty one isn't kept");
    HANDLE open = CreateFileA(log, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); DWORD n; WriteFile(open, "x", 1, &n, NULL); log_keep_in(dir, log); CK(there(log), "one that is in use stays where it is"); CloseHandle(open);
    FILE *f = fopen(log, "w"); log_first_lines(f, 0x1a2b3c4d); fclose(f); f = fopen(log, "r"); char a[300] = "", b[300] = ""; fgets(a, sizeof(a), f); fgets(b, sizeof(b), f); fclose(f);
    CK(strstr(a, "] For Honor: Unchained v" FHU_VERSION " (version.dll 1a2b3c4d)") && a[0] == '[' && a[5] == '-', "the first line"); CK(strstr(b, "Windows build ") && strstr(b, "graphics: ") && !strstr(b, "build ?"), "the second line");
    printf("   %s   %s", a, b);
    snprintf(p, sizeof(p), "cmd /c rmdir /s /q \"%s\"", root); system(p);
    puts(bad ? "FAILED" : "OK: logs"); return bad;
}
