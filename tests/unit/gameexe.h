/* gameexe.h: loads the game's exe as data (nothing of it runs by itself), from the folder above the repo or FHU_GAME */
#pragma once
static uint8_t *load_game_exe(void) {
    const char *d = getenv("FHU_GAME"); char p[MAX_PATH];
    snprintf(p, sizeof(p), "%s\\scimitar_memtagfinal_x64.exe", d ? d : "..\\..\\..");
    uint8_t *m = (uint8_t *)LoadLibraryExA(p, NULL, DONT_RESOLVE_DLL_REFERENCES);
    if (!m) printf("FAIL  %s does not load (%lu): set FHU_GAME to the game folder\n", p, GetLastError());
    return m;
}
