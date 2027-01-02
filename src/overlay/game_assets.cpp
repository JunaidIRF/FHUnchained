// game_assets.cpp: the game's own UI pictures for the overlay, read from the player's install.
//
// Nothing is shipped or copied out: at start a background thread opens the few .forge archives
// listed in game_assets_table.h, reads the entries (XXTEA-encrypted tables keyed by file offset,
// payloads Oodle-compressed; decompressed with the game's own oo2core_7_win64.dll) and keeps the
// small textures (BCn, 64x64 and smaller, plus two 256-pixel masks) in memory, about 0.3 MB.
// The render thread turns them into D3D11 textures on first use (ga_tex), so no Direct3D call is
// made off the render thread. Any problem (missing file, other game build) only means no picture:
// the overlay then draws its plain fallback.
//
// Archive format (checked against build 70.737 with research/game_files/forge.py):
//   key: one of 96 CRC-table candidates; the right one decrypts the first 8 bytes to "scimitar".
//   header block (9, 0x411): u32 version, u32 data-header offset; data header (0x2c): +0x24 first
//   table; table (0x30): +0 count, +8 entry array, +0x10 next table; entry (20 bytes, keyed by its
//   offset): u64 offset, u64 fileID, u32 size.
//   payload: Oodle trailer (u32 size, tag 0xF3508EA? with ?=9/11), or a last flag byte (1 = the
//   first 0x400 bytes are XXTEA with key {fid lo, hi, lo, hi} and offset = length), or the 13-byte
//   0xF30508EAAE80503F header.
// Inline TextureMap (class 0xA2B7E917): u64 objectId, u8 0x26/0x27, u32 class, u8 name length,
//   name; then from the name end t: t+2 objectId again, t+10 class, t+18 engine format,
//   t+53/57 width/height, t+65 mips, t+94 chain size, t+98 pixels (largest mip first).
#include <windows.h>
#include <d3d11.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <vector>
#include <map>
#include <string>
#include <algorithm>
#include "game_assets_table.h"

extern "C" void fhx_log(const char *msg);

namespace {

struct Pic {
    int w = 0, h = 0, dxgi = 0, pitch = 0;
    std::vector<uint8_t> data;
    ID3D11ShaderResourceView *srv = nullptr;
    bool failed = false;
};

const int N_ICONS = (int)(sizeof(GA_ICONS) / sizeof(GA_ICONS[0]));
Pic g_ui[GA_COUNT];
Pic g_icon[N_ICONS];
std::vector<unsigned char> g_font[GA_FONT_COUNT];     // whole TrueType files
volatile LONG g_ready;          // 1 = the loader thread is done (g_ui/g_icon data final)
volatile LONG g_started;
ID3D11Device *g_owner;          // device the SRVs belong to

void glog(const char *fmt, ...) {
    char b[400];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    fhx_log(b);
}

// ---------------------------------------------------------------- XXTEA
const uint32_t DELTA = 0x9E3779B9u;
uint32_t g_crc[256];

void crc_init() {
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i << 24;
        for (int j = 0; j < 8; j++) c = (c & 0x80000000u) ? (c << 1) ^ 0x04C11DB7u : (c << 1);
        g_crc[i] = c;
    }
}

void xxtea_dec(uint8_t *d, size_t len, const uint32_t key[4], uint64_t off) {
    uint64_t a = (((uint64_t)key[1] << 32) | key[0]) - off;
    uint64_t b = (((uint64_t)key[3] << 32) | key[2]) + off;
    uint32_t k[4] = { (uint32_t)a, (uint32_t)(a >> 32), (uint32_t)b, (uint32_t)(b >> 32) };
    size_t n = len / 4;
    if (n >= 2) {
        std::vector<uint32_t> v(n);
        memcpy(v.data(), d, n * 4);
        uint32_t rounds = 6 + 52 / (uint32_t)n, sum = rounds * DELTA, y = v[0], z;
        while (rounds--) {
            uint32_t e = (sum >> 2) & 3;
            for (size_t p = n; p-- > 0;) {
                z = v[(p + n - 1) % n];
                uint32_t mx = (((z >> 5) ^ (y << 2)) + ((y >> 3) ^ (z << 4))) ^ ((sum ^ y) + (k[(p & 3) ^ e] ^ z));
                v[p] -= mx;
                y = v[p];
            }
            sum -= DELTA;
        }
        memcpy(d, v.data(), n * 4);
    }
    for (size_t i = n * 4, j = 0; i < len; i++, j++) d[i] ^= (uint8_t)(off >> (8 * j));
}

// ---------------------------------------------------------------- Oodle (the game's DLL)
typedef int64_t(__stdcall *pfn_OodleDec)(const void *, int64_t, void *, int64_t, int, int, int, void *, int64_t, void *, void *, void *, int64_t, int);
pfn_OodleDec g_oodle;

bool oodle_init(const wchar_t *dir) {
    HMODULE m = GetModuleHandleW(L"oo2core_7_win64.dll");
    if (!m) {
        wchar_t p[MAX_PATH];
        _snwprintf(p, MAX_PATH, L"%ls\\oo2core_7_win64.dll", dir);
        m = LoadLibraryW(p);
    }
    if (m) g_oodle = (pfn_OodleDec)GetProcAddress(m, "OodleLZ_Decompress");
    return g_oodle != nullptr;
}

bool oodle(const uint8_t *src, size_t n, uint32_t size, std::vector<uint8_t> &out) {
    if (!g_oodle || size == 0 || size > (64u << 20)) return false;
    out.resize(size);
    int64_t r = g_oodle(src, (int64_t)n, out.data(), size, 1, 0, 0, nullptr, 0, nullptr, nullptr, nullptr, 0, 3);
    return r == (int64_t)size;
}

// ---------------------------------------------------------------- archive
struct Entry { uint64_t off, fid; uint32_t size; };

struct Forge {
    HANDLE f = INVALID_HANDLE_VALUE;
    uint64_t fsize = 0;
    uint32_t key[4] = {};
    std::vector<Entry> ents;

    ~Forge() { if (f != INVALID_HANDLE_VALUE) CloseHandle(f); }

    bool pread(uint64_t off, void *dst, size_t n) {
        if (off + n > fsize) return false;
        OVERLAPPED ov = {};
        ov.Offset = (DWORD)off;
        ov.OffsetHigh = (DWORD)(off >> 32);
        DWORD got = 0;
        return ReadFile(f, dst, (DWORD)n, &got, &ov) && got == n;
    }
    bool block(uint64_t off, size_t n, std::vector<uint8_t> &out) {
        out.resize(n);
        if (!pread(off, out.data(), n)) return false;
        xxtea_dec(out.data(), n, key, off);
        return true;
    }
    bool open(const wchar_t *path) {
        f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE) return false;
        LARGE_INTEGER sz;
        if (!GetFileSizeEx(f, &sz)) return false;
        fsize = (uint64_t)sz.QuadPart;
        uint8_t head[8];
        if (!pread(0, head, 8)) return false;
        static const int sets[3][4] = { { 6, 5, 2, 1 }, { 6, 4, 3, 2 }, { 7, 6, 4, 2 } };
        bool found = false;
        for (int s = 0; s < 3 && !found; s++)
            for (int r = 0; r < 32 && !found; r++) {
                uint32_t k[4];
                for (int j = 0; j < 4; j++) k[j] = g_crc[r * 8 + sets[s][j]];
                uint8_t t[8];
                memcpy(t, head, 8);
                xxtea_dec(t, 8, k, 0);
                if (!memcmp(t, "scimitar", 8)) { memcpy(key, k, sizeof(key)); found = true; }
            }
        if (!found) return false;
        std::vector<uint8_t> h, dh, t, raw;
        if (!block(9, 0x411, h)) return false;
        uint32_t dho;
        memcpy(&dho, h.data() + 4, 4);
        if (!block(dho, 0x2c, dh)) return false;
        uint64_t table;
        memcpy(&table, dh.data() + 0x24, 8);
        for (int guard = 0; table && table != ~0ULL && guard < 4096; guard++) {
            if (!block(table, 0x30, t)) return false;
            uint32_t cnt;
            uint64_t arr;
            memcpy(&cnt, t.data(), 4);
            memcpy(&arr, t.data() + 8, 8);
            memcpy(&table, t.data() + 0x10, 8);
            if (cnt > 2000000) return false;
            raw.resize((size_t)cnt * 20);
            if (cnt && !pread(arr, raw.data(), raw.size())) return false;
            for (uint32_t i = 0; i < cnt; i++) {
                uint8_t *e = raw.data() + (size_t)i * 20;
                xxtea_dec(e, 20, key, arr + (uint64_t)i * 20);
                Entry en;
                memcpy(&en.off, e, 8);
                memcpy(&en.fid, e + 8, 8);
                memcpy(&en.size, e + 16, 4);
                ents.push_back(en);
            }
        }
        return !ents.empty();
    }

    static bool trailer(const std::vector<uint8_t> &b, size_t n, uint32_t *sz) {
        if (n < 8) return false;
        uint32_t s, tag;
        memcpy(&s, b.data() + n - 8, 4);
        memcpy(&tag, b.data() + n - 4, 4);
        if ((tag & 0xFFFFFFF0u) != 0xF3508EA0u || ((tag & 0xF) != 9 && (tag & 0xF) != 11)) return false;
        *sz = s;
        return true;
    }

    bool read(uint64_t fid, std::vector<uint8_t> &out) {
        const Entry *e = nullptr;
        for (const Entry &x : ents) if (x.fid == fid) { e = &x; break; }
        return read_entry(e, out);
    }
    bool read_entry(const Entry *e, std::vector<uint8_t> &out) {
        if (!e || e->size == 0 || e->size > (64u << 20)) return false;
        std::vector<uint8_t> raw(e->size);
        if (!pread(e->off, raw.data(), raw.size())) return false;
        size_t n = raw.size();
        uint32_t sz;
        if (trailer(raw, n, &sz)) return oodle(raw.data(), n - 8, sz, out);
        uint8_t flag = raw[--n];
        if (flag) {
            uint32_t k[4] = { (uint32_t)e->fid, (uint32_t)(e->fid >> 32), (uint32_t)e->fid, (uint32_t)(e->fid >> 32) };
            xxtea_dec(raw.data(), n < 0x400 ? n : 0x400, k, n);
        }
        if (trailer(raw, n, &sz)) return oodle(raw.data(), n - 8, sz, out);
        uint64_t magic;
        if (n >= 13 && (memcpy(&magic, raw.data(), 8), magic == 0xF30508EAAE80503FULL)) {
            memcpy(&sz, raw.data() + 8, 4);
            return oodle(raw.data() + 13, n - 13, sz, out);
        }
        out.assign(raw.begin(), raw.begin() + n);
        return true;
    }
};

// ---------------------------------------------------------------- textures
bool dxgi_of(int fmt, int *dxgi, int *block) {
    switch (fmt) {
    case 2: case 3: *dxgi = DXGI_FORMAT_BC1_UNORM; *block = 8; return true;
    case 4: *dxgi = DXGI_FORMAT_BC2_UNORM; *block = 16; return true;
    case 5: *dxgi = DXGI_FORMAT_BC3_UNORM; *block = 16; return true;
    case 6: *dxgi = DXGI_FORMAT_BC5_UNORM; *block = 16; return true;
    case 14: *dxgi = DXGI_FORMAT_BC4_UNORM; *block = 8; return true;
    case 16: *dxgi = DXGI_FORMAT_BC7_UNORM; *block = 16; return true;
    }
    return false;
}

// top mip of a BCn picture (w, h multiples of 4, as D3D11 needs for block formats)
bool set_pic(Pic &p, int fmt, int w, int h, const uint8_t *src, size_t avail) {
    int dxgi, block;
    if (!dxgi_of(fmt, &dxgi, &block) || w <= 0 || h <= 0 || w > 4096 || h > 4096 || (w & 3) || (h & 3)) return false;
    size_t pitch = (size_t)(w / 4) * block, need = pitch * (h / 4);
    if (need > avail) return false;
    p.w = w; p.h = h; p.dxgi = dxgi; p.pitch = (int)pitch;
    p.data.assign(src, src + need);
    return true;
}

bool find_inline(const std::vector<uint8_t> &d, const char *name, Pic &p) {
    const uint32_t TM = 0xA2B7E917u;
    size_t nl = strlen(name);
    for (size_t i = 9; i + 5 + nl + 98 <= d.size(); i++) {
        uint32_t c;
        memcpy(&c, d.data() + i, 4);
        if (c != TM || (d[i - 1] != 0x26 && d[i - 1] != 0x27) || d[i + 4] != nl || memcmp(d.data() + i + 5, name, nl)) continue;
        size_t s = i - 9, t = i + 5 + nl;
        uint64_t oid, oid2;
        uint32_t c2, fmt, w, h;
        memcpy(&oid, d.data() + s, 8);
        memcpy(&oid2, d.data() + t + 2, 8);
        memcpy(&c2, d.data() + t + 10, 4);
        memcpy(&fmt, d.data() + t + 18, 4);
        memcpy(&w, d.data() + t + 53, 4);
        memcpy(&h, d.data() + t + 57, 4);
        if (oid != oid2 || c2 != TM) continue;
        return set_pic(p, (int)fmt, (int)w, (int)h, d.data() + t + 98, d.size() - (t + 98));
    }
    return false;
}

DWORD WINAPI LoaderThread(LPVOID) {
    DWORD t0 = GetTickCount();
    wchar_t dir[MAX_PATH];
    GetModuleFileNameW(nullptr, dir, MAX_PATH);
    wchar_t *slash = wcsrchr(dir, L'\\');
    if (slash) *slash = 0;
#ifdef GA_TEST
    // the tools of src/preview are in <game>\<repo>\build\preview: the game folder is three levels up, or FHU_GAME
    if (_wgetenv(L"FHU_GAME")) wcsncpy(dir, _wgetenv(L"FHU_GAME"), MAX_PATH - 1);
    else for (int up = 0; up < 3; up++) { wchar_t *sl = wcsrchr(dir, L'\\'); if (sl) *sl = 0; }
#endif
    crc_init();
    int ok_ui = 0, ok_icons = 0, ok_fonts = 0;
    if (!oodle_init(dir)) {
        glog("! assets: oo2core_7_win64.dll not found, overlay uses plain shapes");
    } else {
        // open each archive once, in table order
        const char *names[16];
        Forge *forges[16];
        int nf = 0;
        auto get = [&](const char *name) -> Forge * {
            for (int i = 0; i < nf; i++) if (!strcmp(names[i], name)) return forges[i];
            if (nf >= 16) return nullptr;
            wchar_t p[MAX_PATH];
            _snwprintf(p, MAX_PATH, L"%ls\\%hs.forge", dir, name);
            Forge *f = new Forge();
            if (!f->open(p)) { glog("! assets: cannot read %s.forge", name); delete f; f = nullptr; }
            names[nf] = name;
            forges[nf++] = f;
            return f;
        };
        std::vector<uint8_t> d;
        uint64_t last_fid = 0;
        const char *last_forge = nullptr;
        for (int i = 0; i < GA_COUNT; i++) {
            const GaEntry &e = GA_UI[i];
            Forge *f = get(e.forge);
            if (!f) continue;
            if (!(last_forge == e.forge && last_fid == e.fid)) {     // same container as the previous entry: reuse
                d.clear();
                last_forge = nullptr;
                if (!f->read(e.fid, d)) continue;
                last_forge = e.forge;
                last_fid = e.fid;
            }
            bool ok = e.map ? find_inline(d, e.map, g_ui[i])
                            : (!d.empty() && d.back() == 0 && set_pic(g_ui[i], e.fmt, e.w, e.h, d.data(), d.size() - 1));
            if (ok) ok_ui++;
        }
        for (int i = 0; i < N_ICONS; i++) {
            Forge *f = get(GA_ICONS[i].forge);
            if (f && f->read(GA_ICONS[i].fid, d) && find_inline(d, GA_ICONS[i].map, g_icon[i])) ok_icons++;
        }
        for (int i = 0; i < GA_FONT_COUNT; i++) {       // a TrueType file whose name record is the expected one
            Forge *f = get(GA_FONTS[i].forge);
            if (!f || !f->read(GA_FONTS[i].fid, d) || d.size() < 1024 || memcmp(d.data(), "\x00\x01\x00\x00", 4)) continue;
            std::vector<unsigned char> u16;
            for (const char *c = GA_FONTS[i].name; *c; c++) { u16.push_back(0); u16.push_back((unsigned char)*c); }
            bool named = false;
            for (size_t k = 0; k + u16.size() <= d.size() && !named; k++) named = !memcmp(d.data() + k, u16.data(), u16.size());
            if (named) { g_font[i].swap(d); ok_fonts++; }
        }
        for (int i = 0; i < nf; i++) delete forges[i];
    }
    glog("~ assets: %d/%d UI pictures, %d/%d modifier icons, %d/%d fonts from the game files (%lu ms)", ok_ui, (int)GA_COUNT,
         ok_icons, N_ICONS, ok_fonts, (int)GA_FONT_COUNT, (unsigned long)(GetTickCount() - t0));
    InterlockedExchange(&g_ready, 1);
    return 0;
}

ID3D11ShaderResourceView *srv_of(Pic &p, ID3D11Device *dev) {
    if (p.srv || p.failed || p.data.empty() || !dev) return p.srv;
    D3D11_TEXTURE2D_DESC td = {};
    td.Width = p.w;
    td.Height = p.h;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = (DXGI_FORMAT)p.dxgi;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_IMMUTABLE;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA sd = { p.data.data(), (UINT)p.pitch, 0 };
    ID3D11Texture2D *tex = nullptr;
    if (FAILED(dev->CreateTexture2D(&td, &sd, &tex)) || !tex) { p.failed = true; return nullptr; }
    if (FAILED(dev->CreateShaderResourceView(tex, nullptr, &p.srv))) { p.srv = nullptr; p.failed = true; }
    tex->Release();
    return p.srv;
}

// ---------------------------------------------------------------- pictures of the looks (Mixed looks page)
// Read when the page first shows them, on their own thread; the 240 last used stay. Only the render thread touches the
// map's pictures; the thread hands finished ones over under the lock.
CRITICAL_SECTION g_look_cs;
volatile LONG g_look_init;
HANDLE g_look_ev;
std::vector<uint64_t> g_look_want;                                   // newest last
std::vector<std::pair<uint64_t, Pic *>> g_look_done;
struct LookPic { Pic *p = nullptr; unsigned used = 0; };             // p null = on its way
std::map<uint64_t, LookPic> g_look;
unsigned g_look_clock;

// where every file of the picture archives is (about 900,000), by file id: built once, when the page is first opened
struct Where { uint64_t fid, off; uint32_t size; uint16_t forge; };
std::vector<Where> g_where;
std::vector<Forge *> g_where_f;
void where_build(const wchar_t *dir) {
    DWORD t0 = GetTickCount();
    for (const wchar_t *mask : { L"gamedatapc_*.forge", L"gameassetpc_*.forge" }) {
        wchar_t p[MAX_PATH];
        _snwprintf(p, MAX_PATH, L"%ls\\%ls", dir, mask);
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW(p, &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (wcsstr(fd.cFileName, L"_sound")) continue;
            _snwprintf(p, MAX_PATH, L"%ls\\%ls", dir, fd.cFileName);
            Forge *f = new Forge();
            if (!f->open(p)) { delete f; continue; }
            for (const Entry &e : f->ents) g_where.push_back({ e.fid, e.off, e.size, (uint16_t)g_where_f.size() });
            std::vector<Entry>().swap(f->ents);
            g_where_f.push_back(f);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    g_where.shrink_to_fit();
    std::sort(g_where.begin(), g_where.end(), [](const Where &a, const Where &b) { return a.fid < b.fid; });
    glog("~ assets: look pictures: %u files in %u archives (%lu ms)", (unsigned)g_where.size(), (unsigned)g_where_f.size(), (unsigned long)(GetTickCount() - t0));
}
bool where_read(uint64_t fid, std::vector<uint8_t> &out) {
    auto it = std::lower_bound(g_where.begin(), g_where.end(), fid, [](const Where &a, uint64_t v) { return a.fid < v; });
    if (it == g_where.end() || it->fid != fid) return false;
    Entry e = { it->off, it->fid, it->size };
    return g_where_f[it->forge]->read_entry(&e, out);
}
// a file's first TextureMap: its pixels are in the record, or (the looks) in a file of their own, named 30 bytes after the name
bool look_pic(const std::vector<uint8_t> &d, Pic &p) {
    const uint32_t TM = 0xA2B7E917u;
    for (size_t i = 9; i + 5 + 98 <= d.size(); i++) {
        uint32_t c;
        memcpy(&c, d.data() + i, 4);
        if (c != TM || (d[i - 1] != 0x26 && d[i - 1] != 0x27)) continue;
        size_t t = i + 5 + d[i + 4], q = t + 0x34;
        if (q + 98 > d.size()) continue;
        std::string name((const char *)d.data() + i + 5, d[i + 4]);
        if (find_inline(d, name.c_str(), p)) return true;
        uint64_t oid, oid2, blob;
        uint32_t c2, fmt, w, h;
        memcpy(&oid, d.data() + i - 9, 8);
        memcpy(&oid2, d.data() + q + 2, 8);
        memcpy(&c2, d.data() + q + 10, 4);
        memcpy(&fmt, d.data() + q + 18, 4);
        memcpy(&w, d.data() + q + 53, 4);
        memcpy(&h, d.data() + q + 57, 4);
        memcpy(&blob, d.data() + t + 30, 8);
        std::vector<uint8_t> b;
        if (oid == oid2 && c2 == TM && where_read(blob, b) && b.size() > 1 && set_pic(p, (int)fmt, (int)w, (int)h, b.data(), b.size() - 1)) return true;
    }
    return false;
}

DWORD WINAPI LookThread(LPVOID) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);      // a match may be on: the fight comes first
    while (!g_ready) Sleep(50);                                      // the key table and the unpacker are set up there
    wchar_t dir[MAX_PATH];
    GetModuleFileNameW(nullptr, dir, MAX_PATH);
    wchar_t *slash = wcsrchr(dir, L'\\');
    if (slash) *slash = 0;
#ifdef GA_TEST
    if (_wgetenv(L"FHU_GAME")) wcsncpy(dir, _wgetenv(L"FHU_GAME"), MAX_PATH - 1);
    else for (int up = 0; up < 3; up++) { wchar_t *sl = wcsrchr(dir, L'\\'); if (sl) *sl = 0; }
#endif
    where_build(dir);
    std::vector<uint8_t> d;
    for (;;) {
        uint64_t id = 0;
        EnterCriticalSection(&g_look_cs);
        if (!g_look_want.empty()) { id = g_look_want.back(); g_look_want.pop_back(); }
        LeaveCriticalSection(&g_look_cs);
        if (!id) { WaitForSingleObject(g_look_ev, INFINITE); continue; }
        Pic *pic = new Pic();
        bool got = false;
        for (int back = 0; back < 3 && !got; back++)                 // the file is named after its first object, the picture comes 1-2 after
            got = where_read(id - back, d) && look_pic(d, *pic);
        pic->failed = !got;
        EnterCriticalSection(&g_look_cs);
        g_look_done.push_back({ id, pic });
        LeaveCriticalSection(&g_look_cs);
    }
}

} // namespace

// ---------------------------------------------------------------- interface (overlay.cpp, render thread)
void ga_start(void) {
    if (InterlockedExchange(&g_started, 1)) return;
    HANDLE h = CreateThread(nullptr, 0, LoaderThread, nullptr, 0, nullptr);
    if (h) CloseHandle(h);
}

void ga_release(void) {
    for (Pic &p : g_ui) { if (p.srv) p.srv->Release(); p.srv = nullptr; p.failed = false; }
    for (Pic &p : g_icon) { if (p.srv) p.srv->Release(); p.srv = nullptr; p.failed = false; }
    for (auto &l : g_look) if (l.second.p && l.second.p->srv) { l.second.p->srv->Release(); l.second.p->srv = nullptr; }
    g_owner = nullptr;
}

static bool ga_device(ID3D11Device *dev) {
    if (!g_ready || !dev) return false;
    if (g_owner != dev) { ga_release(); g_owner = dev; }
    return true;
}

ID3D11ShaderResourceView *ga_tex(int id, ID3D11Device *dev, int *w, int *h) {
    if (id < 0 || id >= GA_COUNT || !ga_device(dev)) return nullptr;
    if (w) *w = g_ui[id].w;
    if (h) *h = g_ui[id].h;
    return srv_of(g_ui[id], dev);
}

// the game's font file i (GA_FONT_*), or null while loading / if it couldn't be read
const std::vector<unsigned char> *ga_font(int i) {
    if (!g_ready || i < 0 || i >= GA_FONT_COUNT || g_font[i].empty()) return nullptr;
    return &g_font[i];
}
bool ga_loaded(void) { return g_ready != 0; }

static void look_start(void) {
    static volatile LONG once;
    if (InterlockedExchange(&once, 1)) return;
    InitializeCriticalSection(&g_look_cs);
    g_look_ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HANDLE t = CreateThread(nullptr, 0, LookThread, nullptr, 0, nullptr);
    if (t) CloseHandle(t);
    InterlockedExchange(&g_look_init, 1);
}
// any thread: a match with a game mode begins to load. Where the pictures of its cards are is looked up now and not when the first card comes: that reads the tables of 216 archives, a second or two, and
// in survival it was the moment in which new enemies were loaded: the host of a LAN match stood still for it, and the match ended (2027-01-01)
extern "C" void ga_look_prepare(void) { if (g_started) look_start(); }

// the picture of a look (its id in looks_list.txt); null while it is read or when there is none (*none = true)
ID3D11ShaderResourceView *ga_look(uint64_t id, ID3D11Device *dev, int *w, int *h, bool *none) {
    if (none) *none = !id;
    if (!id || !ga_device(dev)) return nullptr;
    look_start();
    if (!g_look_init) return nullptr;
    EnterCriticalSection(&g_look_cs);
    std::vector<std::pair<uint64_t, Pic *>> done;
    done.swap(g_look_done);
    auto it = g_look.find(id);
    if (it == g_look.end()) {
        if (g_look_want.size() > 60) {                               // scrolled past: the oldest wishes are dropped
            for (size_t i = 0; i < 30; i++) g_look.erase(g_look_want[i]);
            g_look_want.erase(g_look_want.begin(), g_look_want.begin() + 30);
        }
        g_look_want.push_back(id);
        g_look[id].used = g_look_clock;
        SetEvent(g_look_ev);
    }
    LeaveCriticalSection(&g_look_cs);
    for (auto &x : done) {
        LookPic &l = g_look[x.first];
        if (l.p) { if (l.p->srv) l.p->srv->Release(); delete l.p; }
        l.p = x.second;
        l.used = g_look_clock;
    }
    LookPic &l = g_look[id];
    l.used = ++g_look_clock;
    Pic *pic = l.p;
    ID3D11ShaderResourceView *s = pic ? srv_of(*pic, dev) : nullptr;
    if (pic) { if (w) *w = pic->w; if (h) *h = pic->h; if (none) *none = pic->failed; }
    return s;
}
// once a frame, before any drawing: pictures not shown for long go (never one this frame's draw list still uses)
void ga_look_trim(void) {
    while (g_look.size() > 240) {
        auto old = g_look.end();
        for (auto it = g_look.begin(); it != g_look.end(); ++it) if (it->second.p && (old == g_look.end() || it->second.used < old->second.used)) old = it;
        if (old == g_look.end()) return;
        if (old->second.p->srv) old->second.p->srv->Release();
        delete old->second.p;
        g_look.erase(old);
    }
}

// UI picture id as straight-alpha RGBA8, top row first (the stored order is bottom row first).
// BC3 only (the formats of the pictures this is used for); false otherwise.
bool ga_rgba(int id, std::vector<uint8_t> &out, int *w, int *h) {
    if (!g_ready || id < 0 || id >= GA_COUNT) return false;
    const Pic &p = g_ui[id];
    if (p.data.empty() || p.dxgi != DXGI_FORMAT_BC3_UNORM) return false;
    int W = p.w, H = p.h, bw = W / 4, bh = H / 4;
    if ((size_t)bw * bh * 16 > p.data.size()) return false;
    out.assign((size_t)W * H * 4, 0);
    for (int by = 0; by < bh; by++)
        for (int bx = 0; bx < bw; bx++) {
            const uint8_t *b = p.data.data() + ((size_t)by * bw + bx) * 16;
            // alpha: two endpoints + 3-bit indices
            uint8_t a[8] = { b[0], b[1] };
            if (a[0] > a[1]) for (int i = 1; i < 7; i++) a[i + 1] = (uint8_t)(((7 - i) * a[0] + i * a[1]) / 7);
            else { for (int i = 1; i < 5; i++) a[i + 1] = (uint8_t)(((5 - i) * a[0] + i * a[1]) / 5); a[6] = 0; a[7] = 255; }
            uint64_t ai = 0;
            for (int i = 0; i < 6; i++) ai |= (uint64_t)b[2 + i] << (8 * i);
            // colour: two RGB565 endpoints + 2-bit indices (always the 4-colour mode in BC3)
            uint16_t c0 = (uint16_t)(b[8] | b[9] << 8), c1 = (uint16_t)(b[10] | b[11] << 8);
            uint8_t c[4][3];
            for (int k = 0; k < 2; k++) {
                uint16_t v = k ? c1 : c0;
                c[k][0] = (uint8_t)(((v >> 11) & 31) * 255 / 31);
                c[k][1] = (uint8_t)(((v >> 5) & 63) * 255 / 63);
                c[k][2] = (uint8_t)((v & 31) * 255 / 31);
            }
            for (int j = 0; j < 3; j++) {
                c[2][j] = (uint8_t)((2 * c[0][j] + c[1][j]) / 3);
                c[3][j] = (uint8_t)((c[0][j] + 2 * c[1][j]) / 3);
            }
            uint32_t ci = (uint32_t)(b[12] | b[13] << 8 | b[14] << 16 | (uint32_t)b[15] << 24);
            for (int py = 0; py < 4; py++)
                for (int px = 0; px < 4; px++) {
                    int k = py * 4 + px, sy = by * 4 + py, dy = H - 1 - sy;   // flip to top row first
                    uint8_t *o = &out[((size_t)dy * W + bx * 4 + px) * 4];
                    const uint8_t *cc = c[(ci >> (2 * k)) & 3];
                    o[0] = cc[0]; o[1] = cc[1]; o[2] = cc[2];
                    o[3] = a[(ai >> (3 * k)) & 7];
                }
        }
    *w = W;
    *h = H;
    return true;
}

ID3D11ShaderResourceView *ga_icon(uint64_t mod_id, int level, ID3D11Device *dev) {      // level 1-3
    if (!ga_device(dev)) return nullptr;
    int first = -1;
    for (int i = 0; i < N_ICONS; i++) if (GA_ICONS[i].mod == mod_id) { if (GA_ICONS[i].level == level) return srv_of(g_icon[i], dev); if (first < 0) first = i; }
    return first >= 0 ? srv_of(g_icon[first], dev) : nullptr;
}
