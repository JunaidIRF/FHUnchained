// overlay_images.inc (included by overlay.cpp): the mods' own pictures (mod API version 6).
// image_load("mymod/logo.png") = FHUnchained\mods\mymod\logo.png. Any thread may call it; a worker thread reads the
// file with Windows' own picture codecs (PNG, JPG, BMP, GIF's first frame, TIFF) into RGBA and makes the smaller
// versions (box filter), so a big picture drawn small stays smooth: ImGui's sampler only ever reads level 0, so each
// level gets its own view and the draw picks the one nearest above the drawn size. Textures are made on the render
// thread at the first draw; the pixels stay in memory for a new graphics device.
#include <wincodec.h>

#define IMG_MAX 256
#define IMG_SIDE 4096                              // the longest side taken
struct ModImage {
    char file[MAX_PATH];                           // as asked, with '/' (the key)
    volatile LONG state;                           // 0 waiting, 1 ready, -1 failed
    int w, h;
    std::vector<std::vector<uint8_t>> lv;          // RGBA, level 0 = the file's size
    ID3D11Texture2D *tex;
    ID3D11ShaderResourceView *srv[14];
    bool tex_failed;
};
static ModImage g_img[IMG_MAX];
static volatile LONG g_img_n;
static SRWLOCK g_img_lock = SRWLOCK_INIT;          // adding an entry
static HANDLE g_img_event;

static bool img_decode(IWICImagingFactory *f, ModImage &m, char *why, size_t nwhy) {
    char rel[MAX_PATH], path[MAX_PATH];
    snprintf(rel, sizeof(rel), "mods\\%s", m.file);
    for (char *c = rel; *c; c++) if (*c == '/') *c = '\\';
    fhx_mod_file(path, rel);
    if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) { snprintf(why, nwhy, "no such file: %s", path); return false; }
    WCHAR wp[MAX_PATH];
    if (!MultiByteToWideChar(CP_ACP, 0, path, -1, wp, MAX_PATH)) { snprintf(why, nwhy, "bad path"); return false; }
    IWICBitmapDecoder *dec = nullptr; IWICBitmapFrameDecode *fr = nullptr; IWICFormatConverter *cv = nullptr;
    UINT w = 0, h = 0;
    HRESULT hr = f->CreateDecoderFromFilename(wp, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &dec);
    if (SUCCEEDED(hr)) hr = dec->GetFrame(0, &fr);
    if (SUCCEEDED(hr)) hr = fr->GetSize(&w, &h);
    bool ok = SUCCEEDED(hr) && w && h && w <= IMG_SIDE && h <= IMG_SIDE;
    if (SUCCEEDED(hr) && !ok) snprintf(why, nwhy, "%u x %u is too big (at most %d a side)", w, h, IMG_SIDE);
    if (FAILED(hr)) snprintf(why, nwhy, "not a picture Windows can read (error %08lx)", (unsigned long)hr);
    if (ok) {
        hr = f->CreateFormatConverter(&cv);
        if (SUCCEEDED(hr)) hr = cv->Initialize(fr, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom);
        std::vector<uint8_t> px((size_t)w * h * 4);
        if (SUCCEEDED(hr)) hr = cv->CopyPixels(nullptr, w * 4, (UINT)px.size(), px.data());
        if (FAILED(hr)) { ok = false; snprintf(why, nwhy, "could not convert it (error %08lx)", (unsigned long)hr); }
        else { m.w = (int)w; m.h = (int)h; m.lv.push_back(std::move(px)); }
    }
    if (cv) cv->Release();
    if (fr) fr->Release();
    if (dec) dec->Release();
    // the smaller versions: 2x2 averages weighted by alpha (no dark or bright rims around see-through parts)
    for (int lw = m.w, lh = m.h; ok && (lw > 1 || lh > 1);) {
        const std::vector<uint8_t> &a = m.lv.back();
        int nw = lw > 1 ? lw / 2 : 1, nh = lh > 1 ? lh / 2 : 1;
        std::vector<uint8_t> b((size_t)nw * nh * 4);
        for (int y = 0; y < nh; y++)
            for (int x = 0; x < nw; x++) {
                int x0 = lw > 1 ? x * 2 : 0, y0 = lh > 1 ? y * 2 : 0, x1 = lw > 1 ? x0 + 1 : x0, y1 = lh > 1 ? y0 + 1 : y0;
                const uint8_t *p[4] = { &a[((size_t)y0 * lw + x0) * 4], &a[((size_t)y0 * lw + x1) * 4], &a[((size_t)y1 * lw + x0) * 4], &a[((size_t)y1 * lw + x1) * 4] };
                unsigned sa = p[0][3] + p[1][3] + p[2][3] + p[3][3];
                uint8_t *d = &b[((size_t)y * nw + x) * 4];
                for (int c = 0; c < 3; c++) {
                    unsigned s = 0;
                    for (int k = 0; k < 4; k++) s += p[k][c] * (sa ? p[k][3] : 1u);
                    d[c] = (uint8_t)(sa ? (s + sa / 2) / sa : s / 4);
                }
                d[3] = (uint8_t)((sa + 2) / 4);
            }
        m.lv.push_back(std::move(b));
        lw = nw; lh = nh;
    }
    if (!ok) m.lv.clear();
    return ok;
}
static DWORD WINAPI img_thread(void *) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IWICImagingFactory *f = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory, (void **)&f);
    for (LONG i = 0;; i++) {
        while (i >= g_img_n) WaitForSingleObject(g_img_event, INFINITE);
        ModImage &m = g_img[i];
        char why[320] = "Windows' picture codecs are not available", line[700];
        bool ok = SUCCEEDED(hr) && f && img_decode(f, m, why, sizeof(why));
        if (ok) snprintf(line, sizeof(line), "~ mods api: picture %s: %d x %d", m.file, m.w, m.h);
        else snprintf(line, sizeof(line), "! mods api: picture %s not loaded: %s", m.file, why);
        fhx_log(line);
        InterlockedExchange(&m.state, ok ? 1 : -1);
    }
}

extern "C" int overlay_image_load(const char *file) {
    if (!file || !*file || strlen(file) >= MAX_PATH - 8) return 0;
    char key[MAX_PATH];
    snprintf(key, sizeof(key), "%s", file);
    for (char *c = key; *c; c++) if (*c == '\\') *c = '/';
    if (key[0] == '/' || strchr(key, ':') || strstr(key, "..")) {      // only inside the mods folder
        char line[MAX_PATH + 100];
        snprintf(line, sizeof(line), "! mods api: picture %s refused: give a path inside the mods folder, e.g. mymod/logo.png", key);
        fhx_log(line);
        return 0;
    }
    AcquireSRWLockExclusive(&g_img_lock);
    int r = 0;
    for (LONG i = 0; i < g_img_n && !r; i++) if (!_stricmp(g_img[i].file, key)) r = (int)i + 1;
    if (!r && g_img_n < IMG_MAX) {
        if (!g_img_event) {
            g_img_event = CreateEventA(nullptr, FALSE, FALSE, nullptr);
            HANDLE t = CreateThread(nullptr, 0, img_thread, nullptr, 0, nullptr);
            if (t) CloseHandle(t);
        }
        snprintf(g_img[g_img_n].file, MAX_PATH, "%s", key);
        r = (int)InterlockedIncrement(&g_img_n);
        SetEvent(g_img_event);
    }
    ReleaseSRWLockExclusive(&g_img_lock);
    return r;
}
extern "C" int overlay_image_size(int img, int *w, int *h) {
    if (w) *w = 0;
    if (h) *h = 0;
    if (img < 1 || img > g_img_n) return -1;
    ModImage &m = g_img[img - 1];
    if (m.state != 1) return (int)m.state;
    if (w) *w = m.w;
    if (h) *h = m.h;
    return 1;
}

// render thread ------------------------------------------------------------------------------------------------
static void img_release(void) {                    // a new graphics device: the textures go, the pixels stay
    for (LONG i = 0; i < g_img_n; i++) {
        ModImage &m = g_img[i];
        for (auto &s : m.srv) if (s) { s->Release(); s = nullptr; }
        if (m.tex) { m.tex->Release(); m.tex = nullptr; }
        m.tex_failed = false;
    }
}
// the view for a picture whose whole width is drawn over px screen pixels; null = not ready
static ID3D11ShaderResourceView *img_view(int img, float px) {
    if (img < 1 || img > g_img_n || !g_dev) return nullptr;
    ModImage &m = g_img[img - 1];
    if (m.state != 1 || m.tex_failed) return nullptr;
    int n = (int)m.lv.size();
    if (!m.tex) {
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = m.w; td.Height = m.h; td.MipLevels = n; td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM; td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_IMMUTABLE; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        std::vector<D3D11_SUBRESOURCE_DATA> sd(n);
        for (int k = 0, w = m.w; k < n; k++, w = w > 1 ? w / 2 : 1) { sd[k].pSysMem = m.lv[k].data(); sd[k].SysMemPitch = w * 4; }
        if (FAILED(g_dev->CreateTexture2D(&td, sd.data(), &m.tex)) || !m.tex) {
            m.tex = nullptr; m.tex_failed = true;
            ovlog("! mods api: picture %s: no graphics memory for it", m.file);
            return nullptr;
        }
    }
    int k = 0;
    for (float w = m.w * 0.5f; k + 1 < n && w >= px && px > 0; w *= 0.5f) k++;
    if (!m.srv[k]) {
        D3D11_SHADER_RESOURCE_VIEW_DESC vd = {};
        vd.Format = DXGI_FORMAT_R8G8B8A8_UNORM; vd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        vd.Texture2D.MostDetailedMip = k; vd.Texture2D.MipLevels = 1;
        if (FAILED(g_dev->CreateShaderResourceView(m.tex, &vd, &m.srv[k]))) m.srv[k] = nullptr;
    }
    return m.srv[k];
}
// a size the mod left out (0): from the picture's shape
static bool img_fit(int img, float part_w, float part_h, float *w, float *h) {
    int iw, ih;
    if (overlay_image_size(img, &iw, &ih) != 1 || part_w <= 0 || part_h <= 0) return false;
    float a = iw * part_w / (ih * part_h);
    if (*w <= 0 && *h <= 0) { *w = iw * part_w; *h = ih * part_h; }
    else if (*h <= 0) *h = *w / a;
    else if (*w <= 0) *w = *h * a;
    return true;
}
static int ui_image_part(int img, float x, float y, float w, float h, float u0, float v0, float u1, float v1, uint32_t rgba) {
    if ((!g_ui_begun && !g_hud_drawing) || !img_fit(img, fabsf(u1 - u0), fabsf(v1 - v0), &w, &h)) return 0;
    ID3D11ShaderResourceView *s = img_view(img, w * g_s / fabsf(u1 - u0));
    if (!s) return 0;
    g_ui_dl->AddImage((ImTextureID)(uintptr_t)s, P(x, y), P(x + w, y + h), ImVec2(u0, v0), ImVec2(u1, v1),
                      IM_COL32((rgba >> 24) & 255, (rgba >> 16) & 255, (rgba >> 8) & 255, rgba & 255));
    return 1;
}
static int ui_image(int img, float x, float y, float w, float h, float alpha) {
    int a = (int)((alpha < 0 ? 0 : alpha > 1 ? 1 : alpha) * 255.0f + 0.5f);
    return ui_image_part(img, x, y, w, h, 0, 0, 1, 1, 0xFFFFFF00u | (uint32_t)a);
}
// a picture as a button: takes part in the focus like the other items, with the game's focus frame
static int ui_image_button(int img, float x, float y, float w, float h) {
    if (!g_ui_begun) return 0;
    if (!img_fit(img, 1, 1, &w, &h) && (w <= 0 || h <= 0)) { g_f->n++; return 0; }      // not there yet: keeps its place in the focus
    ImVec2 a = P(x, y), b = P(x + w, y + h);
    char id[24];
    snprintf(id, sizeof(id), "##im%d", g_f->n);
    int n = g_f->n;
    bool hov, clicked = hit_area(id, a, b, &hov), sel = focus_take(hov, clicked);
    if (!ui_image(img, x, y, w, h, sel ? 1.0f : 0.85f)) g_ui_dl->AddRectFilled(a, b, col(0, 5, 10, 0.55f));
    if (sel) focus(g_ui_dl, a, b, pulse(2, n));
    bool act = clicked || (sel && g_enter);
    if (act) fhx_ui_sound(1);
    return act ? 1 : 0;
}

// version 8: a box with a text in its middle (up to two lines) as an item: the focus, the game's focus frame, its sounds
static int ui_text_button(float x, float y, float w, float h, const char *label) {
    if (!g_ui_begun) return 0;
    ImVec2 a = P(x, y), b = P(x + w, y + h);
    char id[24];
    snprintf(id, sizeof(id), "##tb%d", g_f->n);
    int n = g_f->n;
    bool hov, clicked = hit_area(id, a, b, &hov), sel = focus_take(hov, clicked);
    g_ui_dl->AddRectFilled(a, b, col(0, 5, 10, sel ? 0.85f : 0.7f));
    g_ui_dl->AddRect(a, b, IM_COL32(255, 255, 255, 40));
    if (sel) focus(g_ui_dl, a, b, pulse(2, n));
    ImFont *f = F_DESC;
    std::string t = label ? label : "", t2;
    float fit = b.x - a.x - 20 * g_s;
    auto width = [&](const std::string &s) { return f->CalcTextSizeA(f->FontSize, FLT_MAX, 0, s.c_str()).x; };
    if (width(t) > fit) {                                    // two lines: the break that fills the first one best
        size_t cut = std::string::npos;
        for (size_t k = t.find(' '); k != std::string::npos; k = t.find(' ', k + 1)) if (width(t.substr(0, k)) <= fit) cut = k;
        if (cut != std::string::npos) { t2 = t.substr(cut + 1); t = t.substr(0, cut); }
        while (t2.size() > 4 && width(t2) > fit) { t2.resize(t2.size() - 4); t2 += "..."; }
        while (t2.empty() && t.size() > 4 && width(t) > fit) { t.resize(t.size() - 4); t += "..."; }
    }
    float lh = f->FontSize * 1.1f, ty = (a.y + b.y) * 0.5f - (t2.empty() ? lh * 0.5f : lh), mx = (a.x + b.x) * 0.5f;
    ImU32 tc = IM_COL32(255, 255, 255, sel ? 255 : 215);
    g_ui_dl->AddText(f, f->FontSize, ImVec2(mx - width(t) * 0.5f, ty), tc, t.c_str());
    if (!t2.empty()) g_ui_dl->AddText(f, f->FontSize, ImVec2(mx - width(t2) * 0.5f, ty + lh), tc, t2.c_str());
    bool act = clicked || (sel && g_enter);
    if (act) fhx_ui_sound(1);
    return act ? 1 : 0;
}
