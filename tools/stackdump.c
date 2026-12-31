/* Build: gcc -O2 -o stackdump.exe stackdump.c -ldbghelp -lpsapi
 * stackdump <pid>: print every thread's call stack (game-module RVAs) of a
 * running process. Read-only: suspends each thread briefly while walking. */
#include <windows.h>
#include <dbghelp.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

int main(int argc, char **argv) {
    if (argc < 2) return 1;
    DWORD pid = strtoul(argv[1], NULL, 0);
    HANDLE proc = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid);
    if (!proc) { printf("OpenProcess failed %lu\n", GetLastError()); return 1; }
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
    SymInitialize(proc, NULL, TRUE);
    HMODULE mods[1024];
    DWORD need;
    EnumProcessModules(proc, mods, sizeof(mods), &need);
    uint64_t base = (uint64_t)mods[0];
    MODULEINFO mi;
    GetModuleInformation(proc, mods[0], &mi, sizeof(mi));
    uint64_t end = base + mi.SizeOfImage;
    printf("base %llx\n", (unsigned long long)base);
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 te = { sizeof(te) };
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != pid) continue;
        HANDLE th = OpenThread(THREAD_ALL_ACCESS, FALSE, te.th32ThreadID);
        if (!th) continue;
        SuspendThread(th);
        CONTEXT ctx = { 0 };
        ctx.ContextFlags = CONTEXT_FULL;
        if (GetThreadContext(th, &ctx)) {
            FILETIME c, e, k, u;
            GetThreadTimes(th, &c, &e, &k, &u);
            unsigned long long cpu = (((unsigned long long)u.dwHighDateTime << 32) | u.dwLowDateTime) / 10000;
            STACKFRAME64 sf = { 0 };
            sf.AddrPC.Offset = ctx.Rip; sf.AddrPC.Mode = AddrModeFlat;
            sf.AddrFrame.Offset = ctx.Rbp; sf.AddrFrame.Mode = AddrModeFlat;
            sf.AddrStack.Offset = ctx.Rsp; sf.AddrStack.Mode = AddrModeFlat;
            char line[4096];
            int n = snprintf(line, sizeof(line), "tid %lu cpu %llums:", te.th32ThreadID, cpu);
            int game = 0;
            for (int i = 0; i < 40; i++) {
                if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, proc, th, &sf, &ctx, NULL,
                                 SymFunctionTableAccess64, SymGetModuleBase64, NULL)) break;
                uint64_t pc = sf.AddrPC.Offset;
                if (!pc) break;
                if (pc >= base && pc < end) { n += snprintf(line + n, sizeof(line) - n, " %llx", (unsigned long long)(pc - base + 0x140000000ULL)); game++; }
                else n += snprintf(line + n, sizeof(line) - n, " .");
                if (n > (int)sizeof(line) - 40) break;
            }
            if (game) printf("%s\n", line);
        }
        ResumeThread(th);
        CloseHandle(th);
    }
    return 0;
}
