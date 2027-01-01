#include "pictures.hpp"
#include "gfx.hpp"
#include "platform.hpp"
#if __has_include(<curl/curl.h>) && defined(WITH_CURL)
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#define STBI_WRITE_NO_STDIO
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "stb_image_write.h"
#pragma GCC diagnostic pop
#include "stb_image.h"
#include <SDL.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <curl/curl.h>
#include <deque>
#include <zlib.h>
#include <fstream>
#include <mutex>
#include <sstream>
#include <utility>

namespace
{
using Bytes = std::vector<uint8_t>;
struct Item { std::string id; std::vector<std::string> names; bool big; }; // id: what git calls this file's contents
struct Batch { std::vector<Item> items; int tries = 0; };
struct Done { std::vector<std::string> names; Bytes small, large; };
constexpr int WORKERS = 3, TOGETHER = 32, LARGE = 240, SMALL = 104; // the sizes the details panel and a box slot need on a 1080p TV
std::vector<Item> list; std::deque<Batch> todo; std::deque<Done> done; std::mutex lock;
std::atomic<bool> quit = false, checkServer = true; std::atomic<int> busy = 0; std::atomic<uint32_t> waitUntil = 0; std::atomic<int> failures = 0; int missing = 0; uint32_t rest = 0;
std::vector<SDL_Thread*> threads; std::string problem, what, from[2]; Gfx* gfx = nullptr; int got = 0;

// ---- making a picture small: cut away the empty edges, shrink, and keep the 255 colours that matter most
struct Image { int w = 0, h = 0; std::vector<float> p; }; // red, green and blue already multiplied by alpha
Image load(const Bytes& d)
{
    Image o; int w, h, c; if (!stbi_info_from_memory(d.data(), d.size(), &w, &h, &c) || w > 1024 || h > 1024) return o;
    uint8_t* px = stbi_load_from_memory(d.data(), d.size(), &w, &h, &c, 4); if (!px) return o;
    int x0 = w, y0 = h, x1 = 0, y1 = 0;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (px[(y * w + x) * 4 + 3]) { x0 = std::min(x0, x); x1 = std::max(x1, x + 1); y0 = std::min(y0, y); y1 = std::max(y1, y + 1); }
    if (x1 > x0)
    {
        o.w = x1 - x0; o.h = y1 - y0; o.p.resize(size_t(o.w) * o.h * 4);
        for (int y = 0; y < o.h; y++) for (int x = 0; x < o.w; x++)
        {
            const uint8_t* s = &px[((y + y0) * w + x + x0) * 4]; float* t = &o.p[(size_t(y) * o.w + x) * 4];
            for (int k = 0; k < 3; k++) t[k] = s[k] * (s[3] / 255.f);
            t[3] = s[3];
        }
    }
    stbi_image_free(px); return o;
}
// Every new pixel is the average of the area it covers, first across and then down.
Image shrink(const Image& in, int most)
{
    const float k = std::max(in.w, in.h) / float(most); if (k <= 1) return in;
    const int w = std::max(1, int(std::lround(in.w / k))), h = std::max(1, int(std::lround(in.h / k)));
    // For each new position: which old ones it covers, and how much of each.
    auto cover = [](int from, int to, int i, auto&& f) { const float r = from / float(to), a = i * r, b = std::min((i + 1) * r, float(from)); for (int j = int(a); j < from && j < b; j++) f(j, (std::min(b, j + 1.f) - std::max(a, float(j))) / (b - a)); };
    std::vector<float> mid(size_t(w) * in.h * 4, 0.f); Image o; o.w = w; o.h = h; o.p.assign(size_t(w) * h * 4, 0.f);
    for (int x = 0; x < w; x++) cover(in.w, w, x, [&](int j, float part) { for (int y = 0; y < in.h; y++) for (int c = 0; c < 4; c++) mid[(size_t(y) * w + x) * 4 + c] += in.p[(size_t(y) * in.w + j) * 4 + c] * part; });
    for (int y = 0; y < h; y++) cover(in.h, h, y, [&](int j, float part) { for (int x = 0; x < w * 4; x++) o.p[size_t(y) * w * 4 + x] += mid[size_t(j) * w * 4 + x] * part; });
    return o;
}
Bytes png(const Image& in)
{
    const size_t n = size_t(in.w) * in.h; using Px = std::array<uint8_t, 4>; std::vector<Px> px(n); std::vector<uint32_t> id; std::vector<uint8_t> out(n, 0);
    for (size_t i = 0; i < n; i++)
    {
        const float* s = &in.p[i * 4]; const int a = std::clamp(int(s[3] + .5f), 0, 255); if (!a) continue;
        for (int k = 0; k < 3; k++) px[i][k] = uint8_t(std::clamp(int(s[k] * 255 / s[3] + .5f), 0, 255));
        px[i][3] = uint8_t(a); id.push_back(uint32_t(i));
    }
    // The box of colours with the most spread is cut in two until there are 255.
    struct Box { uint32_t from, to; int axis; float worth; }; std::vector<Box> box;
    auto look = [&](uint32_t from, uint32_t to) {
        double sum[4] = {}, sq[4] = {}; for (uint32_t i = from; i < to; i++) for (int k = 0; k < 4; k++) { const double v = px[id[i]][k]; sum[k] += v; sq[k] += v * v; }
        Box b{from, to, 0, -1}; for (int k = 0; k < 4; k++) { const float v = float(sq[k] - sum[k] * sum[k] / (to - from)); if (v > b.worth) { b.worth = v; b.axis = k; } } return b; };
    if (!id.empty()) box.push_back(look(0, uint32_t(id.size())));
    while (!box.empty() && box.size() < 255)
    {
        auto it = std::max_element(box.begin(), box.end(), [](auto& a, auto& b) { return a.worth < b.worth; }); if (it->worth < 1) break;
        const Box b = *it; double sum = 0; for (uint32_t i = b.from; i < b.to; i++) sum += px[id[i]][b.axis];
        const double mean = sum / (b.to - b.from);
        const uint32_t cut = uint32_t(std::partition(id.begin() + b.from, id.begin() + b.to, [&](uint32_t i) { return px[i][b.axis] <= mean; }) - id.begin());
        if (cut == b.from || cut == b.to) { it->worth = 0; continue; }
        *it = look(b.from, cut); box.push_back(look(cut, b.to));
    }
    Bytes plte(3), trns(1);
    for (size_t k = 0; k < box.size(); k++)
    {
        uint64_t sum[4] = {}; const uint32_t m = box[k].to - box[k].from;
        for (uint32_t i = box[k].from; i < box[k].to; i++) { for (int c = 0; c < 4; c++) sum[c] += px[id[i]][c]; out[id[i]] = uint8_t(k + 1); }
        for (int c = 0; c < 3; c++) plte.push_back(uint8_t((sum[c] + m / 2) / m));
        trns.push_back(uint8_t((sum[3] + m / 2) / m));
    }
    Bytes raw; raw.reserve(n + in.h); for (int y = 0; y < in.h; y++) { raw.push_back(0); raw.insert(raw.end(), out.begin() + size_t(y) * in.w, out.begin() + size_t(y + 1) * in.w); }
    int size = 0; uint8_t* z = stbi_zlib_compress(raw.data(), int(raw.size()), &size, 8); if (!z) return {};
    Bytes f = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    auto be = [](Bytes& b, uint32_t v) { for (int s = 24; s >= 0; s -= 8) b.push_back(uint8_t(v >> s)); };
    auto chunk = [&](const char* type, const uint8_t* d, size_t len) {
        be(f, uint32_t(len)); const size_t at = f.size(); f.insert(f.end(), type, type + 4); f.insert(f.end(), d, d + len);
        uint32_t c = ~0u; for (size_t i = at; i < f.size(); i++) { c ^= f[i]; for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0); } be(f, ~c); };
    Bytes head; be(head, in.w); be(head, in.h); head.insert(head.end(), {8, 3, 0, 0, 0});
    chunk("IHDR", head.data(), head.size()); chunk("PLTE", plte.data(), plte.size()); chunk("tRNS", trns.data(), trns.size()); chunk("IDAT", z, size); chunk("IEND", nullptr, 0);
    STBIW_FREE(z); return f;
}

// ---- downloading. One request brings 32 pictures, the way git itself fetches files, so GitHub isn't asked thousands of times.
std::string id(const uint8_t* d, size_t n) // what git calls these contents, which also proves they arrived whole
{
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0}; const std::string head = "blob " + std::to_string(n) + '\0';
    const uint64_t all = head.size() + n; const size_t padded = size_t((all + 8) / 64 + 1) * 64;
    auto at = [&](size_t i) -> uint32_t { return i < head.size() ? uint8_t(head[i]) : i < all ? d[i - head.size()] : i == all ? 0x80 : i >= padded - 8 ? uint8_t(all * 8 >> (padded - 1 - i) * 8) : 0; };
    auto rol = [](uint32_t v, int s) { return v << s | v >> (32 - s); };
    for (size_t p = 0; p < padded; p += 64)
    {
        uint32_t w[80], a = h[0], b = h[1], c = h[2], e = h[3], f = h[4];
        for (int i = 0; i < 80; i++) w[i] = i < 16 ? at(p + i * 4) << 24 | at(p + i * 4 + 1) << 16 | at(p + i * 4 + 2) << 8 | at(p + i * 4 + 3) : rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        for (int i = 0; i < 80; i++)
        {
            const uint32_t t = rol(a, 5) + f + w[i] + (i < 20 ? ((b & c) | (~b & e)) + 0x5A827999 : i < 40 ? (b ^ c ^ e) + 0x6ED9EBA1 : i < 60 ? ((b & c) | (b & e) | (c & e)) + 0x8F1BBCDC : (b ^ c ^ e) + 0xCA62C1D6);
            f = e; e = c; c = rol(b, 30); b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += e; h[4] += f;
    }
    char o[41]; snprintf(o, sizeof o, "%08x%08x%08x%08x%08x", unsigned(h[0]), unsigned(h[1]), unsigned(h[2]), unsigned(h[3]), unsigned(h[4])); return o;
}
std::string line(const std::string& s) { char n[5]; snprintf(n, sizeof n, "%04x", unsigned(s.size() + 4)); return n + s; }
// The answer is a git pack inside numbered pieces. Gives every whole file in it to f.
template <class F> void unpack(const Bytes& d, F&& f)
{
    Bytes p;
    for (size_t i = 0; i + 4 <= d.size();)
    {
        const std::string t(d.begin() + i, d.begin() + i + 4); const size_t n = strtoul(t.c_str(), nullptr, 16);
        if (n < 4) { i += 4; continue; }
        if (i + n > d.size()) break;
        if (n > 5 && d[i + 4] == 1) p.insert(p.end(), d.begin() + i + 5, d.begin() + i + n);
        i += n;
    }
    if (p.size() < 12 || std::memcmp(p.data(), "PACK", 4) != 0) return;
    Bytes o;
    for (size_t at = 12; at < p.size() && !quit;)
    {
        const int type = p[at] >> 4 & 7; uint64_t size = p[at] & 15; int shift = 4;
        while (p[at++] & 128) { if (at >= p.size() || shift > 32) return; size |= uint64_t(p[at] & 127) << shift; shift += 7; }
        if (type == 6) { while (at < p.size() && p[at] & 128) at++; at++; } else if (type == 7) at += 20; // a difference from another file: passed over, and asked for again alone
        if (size > 4000000 || at >= p.size()) return;
        o.resize(size + 1); z_stream z{}; if (inflateInit(&z) != Z_OK) return;
        z.next_in = &p[at]; z.avail_in = uInt(p.size() - at); z.next_out = o.data(); z.avail_out = uInt(o.size());
        const int r = inflate(&z, Z_FINISH); const size_t used = z.total_in, made = z.total_out; inflateEnd(&z);
        if (r != Z_STREAM_END || made != size) return;
        at += used; if (type == 3) { o.resize(size); f(o); }
    }
}
size_t take(char* d, size_t, size_t n, void* to) { auto& b = *static_cast<Bytes*>(to); if (b.size() + n > 48000000) return 0; b.insert(b.end(), d, d + n); return n; }
int cancel(void*, curl_off_t, curl_off_t, curl_off_t, curl_off_t) { return quit; }
int work(void* number)
{
    platform::inBackground(int(reinterpret_cast<intptr_t>(number)));
    CURL* c = curl_easy_init(); curl_slist* head = nullptr;
    for (const char* h : {"Content-Type: application/x-git-upload-pack-request", "Accept: application/x-git-upload-pack-result", "Git-Protocol: version=2", "Expect:"}) head = curl_slist_append(head, h);
    while (c && !quit)
    {
        if (int32_t(waitUntil - SDL_GetTicks()) > 0) { SDL_Delay(100); continue; }
        Batch b; { std::lock_guard g(lock); if (todo.empty()) break; if (done.size() < 60) { b = std::move(todo.front()); todo.pop_front(); } }
        if (b.items.empty()) { SDL_Delay(50); continue; } // the card is slower than the network just now
        std::string ask = line("command=fetch") + line("agent=PKSM-NX") + line("object-format=sha1") + "0001" + line("no-progress\n");
        for (auto& i : b.items) ask += line("want " + i.id + "\n");
        ask += line("done\n") + "0000";
        Bytes d; curl_easy_reset(c);
        curl_easy_setopt(c, CURLOPT_URL, (from[b.items[0].big] + "/git-upload-pack").c_str()); curl_easy_setopt(c, CURLOPT_USERAGENT, "git/2 PKSM-NX (github.com/technicalferdy/pksm-switch)");
        curl_easy_setopt(c, CURLOPT_HTTPHEADER, head); curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, long(ask.size())); curl_easy_setopt(c, CURLOPT_POSTFIELDS, ask.c_str());
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, take); curl_easy_setopt(c, CURLOPT_WRITEDATA, &d); curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L); curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 15L); curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 200L); curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 20L);
        curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L); curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, cancel);
        if (!checkServer) { curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L); curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 0L); }
        const CURLcode r = curl_easy_perform(c); long code = 0; curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
        if (quit) break;
        if (r == CURLE_OK)
        {
            failures = 0;
            unpack(d, [&](const Bytes& file) {
                const std::string name = id(file.data(), file.size()); auto it = std::find_if(b.items.begin(), b.items.end(), [&](auto& i) { return i.id == name; }); if (it == b.items.end()) return;
                Done o{std::move(it->names), {}, {}}; const bool big = it->big; b.items.erase(it); const Image full = load(file);
                if (full.w) { o.small = png(big ? shrink(full, SMALL) : full); if (big) o.large = png(shrink(full, LARGE)); }
                std::lock_guard g(lock); if (o.small.empty() || (big && o.large.empty())) missing++; else done.push_back(std::move(o)); });
            std::lock_guard g(lock); rest = 0; if (b.items.empty() || quit) continue;
            if (b.items.size() == 1 && ++b.tries > 2) { missing++; continue; } // it can be tried again another day
            if (b.items.size() == 1) todo.push_back(std::move(b)); else for (auto& i : b.items) todo.push_back({{std::move(i)}, 0}); // one that's gone spoils the whole answer
            continue;
        }
        // An older console may not know who signs GitHub's certificate now. Nothing is trusted because of it: a file counts only if its contents match the list PKSM came with.
        if ((r == CURLE_PEER_FAILED_VERIFICATION || r == CURLE_SSL_CONNECT_ERROR) && checkServer.exchange(false)) { std::lock_guard g(lock); todo.push_front(std::move(b)); continue; }
        curl_off_t after = 0; curl_easy_getinfo(c, CURLINFO_RETRY_AFTER, &after);
        std::lock_guard g(lock); todo.push_back(std::move(b));
        if (code == 429 || code == 403 || code >= 500) // asked to slow down: everyone waits, a little longer each time
        {
            if (int32_t(waitUntil - SDL_GetTicks()) <= 0) { rest = std::clamp<uint32_t>(rest * 2, 5, 120); waitUntil = SDL_GetTicks() + 1000 * std::clamp<uint32_t>(uint32_t(after), rest, 600); }
        }
        else waitUntil = SDL_GetTicks() + 2000;
        if (++failures > 15) { problem = std::string("The download stopped: ") + curl_easy_strerror(r) + "."; quit = true; }
    }
    curl_slist_free_all(head); if (c) curl_easy_cleanup(c);
    busy--; return 0;
}
void join() { for (auto* t : threads) SDL_WaitThread(t, nullptr); threads.clear(); curl_global_cleanup(); platform::keepAwake(false); }
bool owned(const Item& i) { return gfx->has(i.names[0]) && (!i.big || gfx->has("h" + i.names[0])); }
}
bool pictures::possible() { return true; }
void pictures::open(Gfx& g, const std::string& file, const std::string& folder)
{
    gfx = &g; g.openStore(folder + "pictures"); std::ifstream in(file); std::string l;
    while (std::getline(in, l))
    {
        std::stringstream s(l); std::string k, where, names, n; s >> k >> where >> names;
        if (k == "@H" || k == "@P") from[k == "@H"] = where;
        if ((k != "H" && k != "P") || names.empty()) continue;
        Item i{where, {}, k == "H"}; std::stringstream t(names); while (std::getline(t, n, ',')) if (n.size() < 22) i.names.push_back(n);
        if (!i.names.empty()) { got += owned(i); list.push_back(std::move(i)); }
    }
}
int pictures::have() { return got; }
int pictures::all() { return int(list.size()); }
bool pictures::running() { return !threads.empty(); }
std::string pictures::start()
{
    if (running()) return "";
    if (!platform::network()) return "There is no internet connection. Connect to Wi-Fi, then choose Pokémon pictures in Settings.";
    todo.clear(); done.clear(); for (auto& i : list) if (!owned(i)) { if (todo.empty() || todo.back().items.size() >= TOGETHER || todo.back().items[0].big != i.big) todo.emplace_back(); todo.back().items.push_back(i); }
    quit = false; waitUntil = SDL_GetTicks(); failures = 0; missing = 0; rest = 0; problem.clear(); if (todo.empty()) return "";
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) return "The download couldn't start.";
    for (int i = 0; i < WORKERS; i++) { busy++; if (auto* t = SDL_CreateThreadWithStackSize(work, "pictures", 0x100000, reinterpret_cast<void*>(intptr_t(i)))) threads.push_back(t); else busy--; }
    if (threads.empty()) { curl_global_cleanup(); return "The download couldn't start."; }
    platform::keepAwake(true); return "";
}
void pictures::stop() { if (!running()) return; quit = true; join(); pump(); }
void pictures::pump()
{
    std::vector<Done> now; { std::lock_guard g(lock); while (!done.empty() && (now.size() < 6 || quit)) { now.push_back(std::move(done.front())); done.pop_front(); } }
    bool ok = true; for (auto& d : now) if (ok) { ok = gfx->store(d.names, d.small, "") && (d.large.empty() || gfx->store(d.names, d.large, "h")); got += ok; }
    if (!now.empty() && !gfx->settle()) ok = false;
    if (!ok && !quit) { problem = "The SD card didn't take the pictures. Is it full?"; quit = true; }
    if (running() && !busy && done.empty()) { join(); what = !problem.empty() ? problem + " Settings can go on with it." : got >= all() ? "All the Pokémon pictures are here" : "The pictures are here, except " + std::to_string(all() - got); }
}
std::string pictures::news() { return std::exchange(what, ""); }
std::string pictures::state()
{
    const std::string n = std::to_string(got) + " of " + std::to_string(all());
    if (running()) return int32_t(waitUntil - SDL_GetTicks()) > 4000 ? "Waiting a moment, " + n : "Downloading, " + n;
    if (!problem.empty()) return "Stopped at " + n;
    return got >= all() ? "All downloaded" : got ? n + ". Press A to go on" : "Not downloaded yet";
}
#else
bool pictures::possible() { return false; }
void pictures::open(Gfx&, const std::string&, const std::string&) {}
int pictures::have() { return 0; }
int pictures::all() { return 0; }
bool pictures::running() { return false; }
std::string pictures::start() { return "This build can't download them."; }
void pictures::stop() {}
void pictures::pump() {}
std::string pictures::news() { return ""; }
std::string pictures::state() { return "Not added yet"; }
#endif
