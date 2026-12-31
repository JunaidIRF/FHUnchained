// offline test of ga_look (pictures of the looks): look_test <id> [id ...]
#include <windows.h>
#include <d3d11.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
extern "C" void fhx_log(const char *m) { printf("%s\n", m); }
void ga_start(void);
void ga_look_trim(void);
ID3D11ShaderResourceView *ga_look(uint64_t id, ID3D11Device *dev, int *w, int *h, bool *none);
int main(int c, char **v) {
    ID3D11Device *dev = nullptr; ID3D11DeviceContext *ctx = nullptr; D3D_FEATURE_LEVEL fl;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &dev, &fl, &ctx))) return 1;
    ga_start();
    int ok = 0, n = 0; DWORD t0 = GetTickCount();
    for (int i = 1; i < c; i++) {
        uint64_t id = strtoull(v[i], nullptr, 0); int w = 0, h = 0; bool none = false; ID3D11ShaderResourceView *s = nullptr;
        for (int k = 0; k < 1500 && !s && !none; k++) { s = ga_look(id, dev, &w, &h, &none); if (!s) Sleep(5); }
        ga_look_trim();
        n++; ok += s != nullptr;
        if (n <= 12 || !s) printf("%llx %dx%d %s (%lu ms)\n", (unsigned long long)id, w, h, s ? "ok" : "FAIL", GetTickCount() - t0);
    }
    printf("pictures %d of %d%s\n", ok, n, ok == n ? ", all ok" : "");
    return ok != n;
}
