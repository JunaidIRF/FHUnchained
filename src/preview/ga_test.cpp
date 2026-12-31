// offline test of game_assets.cpp: load everything, make D3D11 (WARP) textures, report
#include <windows.h>
#include <d3d11.h>
#include <stdio.h>
#include <stdint.h>
#include "game_assets_table.h"
extern "C" void fhx_log(const char *m) { printf("%s\n", m); }
void ga_start(void);
ID3D11ShaderResourceView *ga_tex(int id, ID3D11Device *dev, int *w, int *h);
ID3D11ShaderResourceView *ga_icon(uint64_t mod_id, int level, ID3D11Device *dev);
int main() {
    ID3D11Device *dev = nullptr; ID3D11DeviceContext *ctx = nullptr; D3D_FEATURE_LEVEL fl;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &dev, &fl, &ctx))) { printf("no device\n"); return 1; }
    ga_start();
    for (int i = 0; i < 200 && !ga_tex(0, dev, nullptr, nullptr); i++) Sleep(50);
    int ok = 0;
    for (int i = 0; i < GA_COUNT; i++) { int w = 0, h = 0; auto *s = ga_tex(i, dev, &w, &h); printf("ui %2d %-28s %dx%d %s\n", i, GA_UI[i].map ? GA_UI[i].map : "(blob)", w, h, s ? "ok" : "FAIL"); ok += s != nullptr; }
    int ic = 0;
    for (auto &e : GA_ICONS) ic += ga_icon(e.mod, e.level, dev) != nullptr;
    printf("ui %d/%d icons %d/%d\n", ok, (int)GA_COUNT, ic, (int)(sizeof(GA_ICONS) / sizeof(GA_ICONS[0])));
    return 0;
}
