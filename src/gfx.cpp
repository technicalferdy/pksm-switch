#define STB_TRUETYPE_IMPLEMENTATION
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG // the icons of Switch games
#define STBI_NO_STDIO
#include "gfx.hpp"
#include "stb_image.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <unistd.h>

static SDL_Color sc(Col c) { return {c.r, c.g, c.b, c.a}; }
static Col mix(Col a, Col b, float t) { t = std::clamp(t, 0.f, 1.f); auto m = [t](int x, int y) { return uint8_t(x + (y - x) * t); }; return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), m(a.a, b.a)}; }
static std::vector<int> decode(const std::string& s)
{
    std::vector<int> v;
    for (size_t i = 0; i < s.size();)
    {
        uint8_t c = s[i]; int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4, cp = n == 1 ? c : c & (0xFF >> (n + 1));
        for (int k = 1; k < n && i + k < s.size(); k++) cp = cp << 6 | (s[i + k] & 63);
        v.push_back(cp); i += n;
    }
    return v;
}

bool Gfx::init(SDL_Renderer* ren, const std::string& dir)
{
    r = ren;
    const char* names[2] = {"Medium.ttf", "Bold.ttf"};
    for (int i = 0; i < 2; i++)
    {
        FILE* f = fopen((dir + names[i]).c_str(), "rb");
        if (!f) return false;
        fseek(f, 0, SEEK_END); data[i].resize(ftell(f)); rewind(f);
        bool ok = fread(data[i].data(), 1, data[i].size(), f) == data[i].size(); fclose(f);
        if (!ok || !stbtt_InitFont(&font[i], data[i].data(), 0)) return false;
    }
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    return true;
}
void Gfx::close()
{
    for (auto& [k, t] : cache) if (t.t) SDL_DestroyTexture(t.t);
    for (auto* m : {&pics, &added}) { for (auto& [k, t] : *m) if (t.t) SDL_DestroyTexture(t.t); m->clear(); }
    cache.clear(); order.clear(); index.clear(); stored.clear(); for (FILE** f : {&art, &store1, &store2}) if (*f) { fclose(*f); *f = nullptr; }
}
void Gfx::begin()
{
    int w, h; SDL_GetRendererOutputSize(r, &w, &h);
    float s = std::min(w / float(W), h / float(H));
    if (s != scale) { for (auto& [k, t] : cache) SDL_DestroyTexture(t.t); cache.clear(); order.clear(); scale = s; }
    SDL_SetRenderDrawColor(r, 0, 0, 0, 255); SDL_RenderClear(r);
}
void Gfx::quad(Rect q, Col a, Col b, Col c, Col d)
{
    float x = q.x * scale, y = q.y * scale, X = (q.x + q.w) * scale, Y = (q.y + q.h) * scale;
    SDL_Vertex v[4] = {{{x, y}, sc(a), {}}, {{X, y}, sc(b), {}}, {{x, Y}, sc(c), {}}, {{X, Y}, sc(d), {}}};
    int i[6] = {0, 1, 2, 1, 3, 2};
    SDL_RenderGeometry(r, nullptr, v, 4, i, 6);
}
// A convex shape plus a one-pixel transparent rim, which smooths its edges.
void Gfx::fan(const std::vector<SDL_FPoint>& p, Col top, Col bottom, float y0, float y1)
{
    const int n = p.size(); if (n < 3) return;
    SDL_FPoint mid{0, 0}; for (auto& q : p) { mid.x += q.x / n; mid.y += q.y / n; }
    std::vector<SDL_Vertex> v; std::vector<int> ix;
    auto colour = [&](float y) { return mix(top, bottom, y1 > y0 ? (y - y0) / (y1 - y0) : 0); };
    v.push_back({{mid.x * scale, mid.y * scale}, sc(colour(mid.y)), {}});
    for (int i = 0; i < n; i++)
    {
        auto a = p[(i + n - 1) % n], b = p[(i + 1) % n];
        float dx = b.x - a.x, dy = b.y - a.y, l = std::hypot(dx, dy); if (l < 1e-4f) l = 1;
        float nx = dy / l, ny = -dx / l; if (nx * (p[i].x - mid.x) + ny * (p[i].y - mid.y) < 0) { nx = -nx; ny = -ny; }
        Col c = colour(p[i].y), clear = c; clear.a = 0;
        v.push_back({{p[i].x * scale - nx * .5f, p[i].y * scale - ny * .5f}, sc(c), {}});
        v.push_back({{p[i].x * scale + nx * .5f, p[i].y * scale + ny * .5f}, sc(clear), {}});
        int in = 1 + i * 2, nin = 1 + (i + 1) % n * 2;
        for (int k : {0, in, nin, in, in + 1, nin, in + 1, nin + 1, nin}) ix.push_back(k);
    }
    SDL_RenderGeometry(r, nullptr, v.data(), v.size(), ix.data(), ix.size());
}
void Gfx::strip(float x0, float x1, float t0, float t1, float b0, float b1, Col c)
{
    const float a = x0 * scale, b = x1 * scale; Col z = c; z.a = 0;
    const float ys[4][2] = {{t0 * scale - 1, t1 * scale - 1}, {t0 * scale, t1 * scale}, {b0 * scale, b1 * scale}, {b0 * scale + 1, b1 * scale + 1}};
    SDL_Vertex v[8]; std::vector<int> ix;
    for (int i = 0; i < 4; i++) { Col k = i == 1 || i == 2 ? c : z; v[i * 2] = {{a, ys[i][0]}, sc(k), {}}; v[i * 2 + 1] = {{b, ys[i][1]}, sc(k), {}}; }
    for (int i = 0; i < 3; i++) for (int k : {0, 1, 2, 1, 3, 2}) ix.push_back(i * 2 + k);
    SDL_RenderGeometry(r, nullptr, v, 8, ix.data(), ix.size());
}
void Gfx::poly(const std::vector<SDL_FPoint>& p, Col c) { fan(p, c, c, 0, 0); }
void Gfx::round(Rect q, float rad, Col a, Col b)
{
    if (q.w <= 0 || q.h <= 0) return;
    rad = std::clamp(rad, 0.f, std::min(q.w, q.h) / 2);
    if (rad < .5f) { quad(q, a, a, b, b); return; }
    std::vector<SDL_FPoint> p; const int n = 5 + int(rad / 4);
    for (int k = 0; k < 4; k++)
        for (int i = 0; i <= n; i++)
        {
            float t = float(M_PI) * (1 + k * .5f + i * .5f / n);
            p.push_back({(k == 1 || k == 2 ? q.x + q.w - rad : q.x + rad) + std::cos(t) * rad, (k < 2 ? q.y + rad : q.y + q.h - rad) + std::sin(t) * rad});
        }
    fan(p, a, b, q.y, q.y + q.h);
}
void Gfx::line(float x1, float y1, float x2, float y2, float w, Col c)
{
    float l = std::hypot(x2 - x1, y2 - y1), nx = (y1 - y2) / l * w / 2, ny = (x2 - x1) / l * w / 2;
    poly({{x1 + nx, y1 + ny}, {x2 + nx, y2 + ny}, {x2 - nx, y2 - ny}, {x1 - nx, y1 - ny}}, c);
}
bool Gfx::openArt(const std::string& file)
{
    art = fopen(file.c_str(), "rb"); if (!art) return false;
    char h[12]; uint32_t n = 0;
    if (fread(h, 1, 12, art) == 12 && std::memcmp(h, "PKSMART1", 8) == 0) std::memcpy(&n, h + 8, 4);
    if (n > 20000) n = 0;
    std::vector<char> t(n * 32);
    if (!n || fread(t.data(), 1, t.size(), art) != t.size()) { fclose(art); art = nullptr; return false; }
    for (uint32_t i = 0; i < n; i++)
    {
        uint32_t v[2]; std::memcpy(v, &t[i * 32 + 24], 8);
        index[std::string(&t[i * 32], strnlen(&t[i * 32], 24))] = {v[0], v[1]};
    }
    return true;
}
void Gfx::openStore(const std::string& path)
{
    auto open = [&](const char* end, long& size) { FILE* f = fopen((path + end).c_str(), "r+b"); if (!f) f = fopen((path + end).c_str(), "w+b"); size = 0; if (f) { fseek(f, 0, SEEK_END); size = ftell(f); } return f; };
    long a = 0, b = 0; store1 = open(".dat", a); store2 = open(".idx", b); if (!store1 || !store2) return;
    std::vector<char> t(b / 32 * 32); rewind(store2); if (fread(t.data(), 1, t.size(), store2) != t.size()) t.clear();
    size_t good = 0; // lines after a cut-off one, or about pictures that never arrived, are written over
    for (; good < t.size(); good += 32)
    {
        uint32_t v[2]; std::memcpy(v, &t[good + 24], 8); if (!v[1] || uint64_t(v[0]) + v[1] > uint64_t(a)) break;
        stored[std::string(&t[good], strnlen(&t[good], 24))] = {v[0], v[1]}; storeEnd = std::max(storeEnd, v[0] + v[1]);
    }
    if (long(good) != b && ftruncate(fileno(store2), good) != 0) { fclose(store2); store2 = nullptr; return; }
    fseek(store2, long(good), SEEK_SET);
}
bool Gfx::store(const std::vector<std::string>& names, const std::vector<uint8_t>& d, const std::string& prefix)
{
    if (!store1 || !store2 || fseek(store1, storeEnd, SEEK_SET) != 0 || fwrite(d.data(), 1, d.size(), store1) != d.size()) return false;
    for (auto& n : names)
    {
        const std::string k = prefix + n; if (k.size() > 23) continue;
        char l[32] = {}; const uint32_t v[2] = {storeEnd, uint32_t(d.size())}; std::memcpy(l, k.data(), k.size()); std::memcpy(l + 24, v, 8);
        lines.insert(lines.end(), l, l + 32); stored[k] = {v[0], v[1]};
    }
    storeEnd += uint32_t(d.size()); return true;
}
bool Gfx::settle() // the pictures first, and only then the lines about them
{
    if (!store1 || !store2 || fflush(store1) != 0) return false;
    const bool ok = fwrite(lines.data(), 1, lines.size(), store2) == lines.size() && fflush(store2) == 0; lines.clear();
    if (!ok || SDL_GetTicks() - settled < 5000) return ok;
    settled = SDL_GetTicks(); return fsync(fileno(store1)) == 0 && fsync(fileno(store2)) == 0; // now and then, safe against a flat battery too
}
Gfx::Pic Gfx::picture(const std::vector<uint8_t>& d)
{
    Pic p{nullptr, 0, 0, 0}; int c;
    if (!stbi_info_from_memory(d.data(), d.size(), &p.w, &p.h, &c) || p.w > 2048 || p.h > 2048) return p;
    if (uint8_t* px = stbi_load_from_memory(d.data(), d.size(), &p.w, &p.h, &c, 4))
    {
        if ((p.t = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, p.w, p.h)))
        { SDL_UpdateTexture(p.t, nullptr, px, p.w * 4); SDL_SetTextureBlendMode(p.t, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(p.t, SDL_ScaleModeLinear); }
        stbi_image_free(px);
    }
    return p;
}
bool Gfx::add(const std::string& name, const std::vector<uint8_t>& d) { if (Pic p = picture(d); p.t) { added[name] = p; return true; } return false; }
bool Gfx::image(const std::string& name, Rect b, float maxZoom)
{
    auto it = added.find(name); const bool own = it != added.end(); if (!own) it = pics.find(name);
    if (!own && it == pics.end())
    {
        auto e = index.find(name); FILE* f = art; if (e == index.end()) { e = stored.find(name); f = store1; if (e == stored.end()) return false; }
        if (!f || e->second.second > 0x400000) return false;
        Pic p{nullptr, 0, 0, 0};
        std::vector<uint8_t> d(e->second.second);
        if (fseek(f, e->second.first, SEEK_SET) == 0 && fread(d.data(), 1, d.size(), f) == d.size()) p = picture(d);
        if (pics.size() >= 160)
        {
            auto old = std::min_element(pics.begin(), pics.end(), [](auto& x, auto& y) { return x.second.used < y.second.used; });
            if (old->second.t) SDL_DestroyTexture(old->second.t);
            pics.erase(old);
        }
        it = pics.emplace(name, p).first;
    }
    Pic& p = it->second; p.used = ++tick; if (!p.t) return false;
    const float k = std::min({b.w / p.w, b.h / p.h, maxZoom}), w = p.w * k, h = p.h * k;
    SDL_FRect d{(b.x + (b.w - w) / 2) * scale, (b.y + (b.h - h) / 2) * scale, w * scale, h * scale};
    SDL_RenderCopyF(r, p.t, nullptr, &d);
    return true;
}
float Gfx::width(const std::string& s, float size, bool bold)
{
    auto& f = font[bold]; float k = stbtt_ScaleForPixelHeight(&f, size * 1.4f), w = 0; int adv, lsb;
    for (int c : decode(s)) { stbtt_GetCodepointHMetrics(&f, c, &adv, &lsb); w += adv * k; }
    return w;
}
// y is the vertical middle of the line.
float Gfx::text(const std::string& in, float x, float y, float size, Col c, Align al, bool bold, float maxW)
{
    std::string s = in; if (s.empty()) return 0;
    if (maxW > 0 && width(s, size, bold) > maxW)
    {
        while (!s.empty() && width(s + "…", size, bold) > maxW) { do s.pop_back(); while (!s.empty() && (s.back() & 0xC0) == 0x80); if (!s.empty() && uint8_t(s.back()) >= 0xC0) s.pop_back(); }
        s += "…";
    }
    const std::string key = std::to_string(int(size * 4)) + (bold ? "b" : "m") + s;
    auto it = cache.find(key);
    if (it == cache.end())
    {
        auto& f = font[bold]; const float px = size * 1.4f * scale, k = stbtt_ScaleForPixelHeight(&f, px);
        int asc, desc, gap; stbtt_GetFontVMetrics(&f, &asc, &desc, &gap);
        int w = int(std::ceil(width(s, size, bold) * scale)) + 4, h = int(std::ceil(px)) + 4;
        std::vector<uint32_t> img(w * h, 0x00FFFFFF); float pen = 1;
        for (int cp : decode(s))
        {
            int adv, lsb, gw, gh, ox, oy; stbtt_GetCodepointHMetrics(&f, cp, &adv, &lsb);
            float whole = std::floor(pen);
            if (uint8_t* g = stbtt_GetCodepointBitmapSubpixel(&f, k, k, pen - whole, 0, cp, &gw, &gh, &ox, &oy))
            {
                for (int j = 0; j < gh; j++) for (int i = 0; i < gw; i++)
                {
                    int X = int(whole) + ox + i, Y = int(asc * k) + 2 + oy + j;
                    if (X >= 0 && Y >= 0 && X < w && Y < h) { uint32_t& d = img[Y * w + X]; d = std::max<uint32_t>(d >> 24, g[j * gw + i]) << 24 | 0xFFFFFF; }
                }
                stbtt_FreeBitmap(g, nullptr);
            }
            pen += adv * k;
        }
        SDL_Texture* t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
        SDL_UpdateTexture(t, nullptr, img.data(), w * 4); SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        if (cache.size() >= 400) { auto old = cache.find(order.back()); SDL_DestroyTexture(old->second.t); cache.erase(old); order.pop_back(); }
        order.push_front(key);
        it = cache.emplace(key, Tex{t, float(w), float(h), order.begin()}).first;
    }
    else order.splice(order.begin(), order, it->second.use);
    auto& t = it->second; const float w = (t.w - 4) / scale;
    x -= al == Center ? w / 2 : al == Right ? w : 0;
    SDL_SetTextureColorMod(t.t, c.r, c.g, c.b); SDL_SetTextureAlphaMod(t.t, c.a);
    SDL_FRect d{std::round(x * scale), std::round(y * scale - t.h / 2), t.w, t.h}; SDL_RenderCopyF(r, t.t, nullptr, &d);
    return w;
}
