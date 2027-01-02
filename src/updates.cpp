#include "updates.hpp"
#include <cstdlib>
#include <string>
bool updates::newer(const std::string& a, const std::string& b)
{
    for (size_t i = 0, j = 0; i < a.size() || j < b.size();)
    {
        unsigned long x = 0, y = 0; while (i < a.size() && a[i] != '.') x = x * 10 + (a[i++] - '0'); while (j < b.size() && b[j] != '.') y = y * 10 + (b[j++] - '0');
        if (x != y) return x > y;
        i++; j++;
    }
    return false;
}
#ifdef WITH_CURL
#include "net.hpp"
#include "crash.hpp"
#include "platform.hpp"
#include "utils/crypto.hpp"
#include <SDL.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <sstream>
#include <vector>
#include <unistd.h>
namespace
{
std::string PAGE = "https://github.com/technicalferdy/pksm-switch/releases";
std::atomic<int> now = updates::Idle; std::atomic<bool> quit = false; std::atomic<uint32_t> got = 0;
SDL_Thread* thread = nullptr; bool awake = false, again = false; std::string me, mine, version, hash, problem; uint32_t size = 0; // the thread has these to itself while it runs
std::string part() { return platform::dataFolder() + "update.part"; }
std::string note() { return platform::dataFolder() + "update.txt"; }

size_t words(char* d, size_t, size_t n, void* to) { auto& s = *static_cast<std::string*>(to); if (s.size() + n > 1000) return 0; s.append(d, n); return n; }
struct File { FILE* f; pksm::crypto::SHA256 sum; bool full = false; };
size_t bytes(char* d, size_t, size_t n, void* to)
{
    auto& f = *static_cast<File*>(to); if (got + n > size) return 0;
    f.sum.update({reinterpret_cast<const u8*>(d), n}); if (fwrite(d, 1, n, f.f) != n) { f.full = true; return 0; }
    got += uint32_t(n); return n;
}
int cancel(void*, curl_off_t, curl_off_t, curl_off_t, curl_off_t) { return quit; }
CURLcode get(CURL* c, const std::string& url, curl_write_callback take, void* to)
{
    net::prepare(c, url, take, to, cancel); curl_easy_setopt(c, CURLOPT_USERAGENT, "PKSM-NX"); curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L); curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
#ifdef __SWITCH__ // this is a program that will run, so only from GitHub itself, with its certificate checked
    curl_easy_setopt(c, CURLOPT_PROTOCOLS, long(CURLPROTO_HTTPS)); curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS, long(CURLPROTO_HTTPS));
#endif
    return curl_easy_perform(c);
}
std::string why(CURLcode r)
{
    if (r == CURLE_PEER_FAILED_VERIFICATION || r == CURLE_SSL_CONNECT_ERROR || r == CURLE_SSL_CACERT_BADFILE) return "PKSM couldn't make sure it was talking to GitHub. Check that the console's date is right.";
    if (r == CURLE_HTTP_RETURNED_ERROR) return "GitHub didn't have it just now. Try again later.";
    return std::string("GitHub couldn't be reached: ") + curl_easy_strerror(r) + ".";
}
int looking(void*)
{
    platform::inBackground(1); CURL* c = curl_easy_init(); std::string t, v, h; uint32_t n = 0;
    const CURLcode r = c ? get(c, PAGE + "/latest/download/latest.txt", words, &t) : CURLE_FAILED_INIT; if (c) curl_easy_cleanup(c);
    std::istringstream in(t); in >> v >> n >> h;
    const bool good = r == CURLE_OK && !v.empty() && v.size() < 20 && v.find_first_not_of("0123456789.") == std::string::npos && n > 1000000 && n < 400000000 && h.size() == 64 && h.find_first_not_of("0123456789abcdef") == std::string::npos;
    if (good) { version = v; size = n; hash = h; } else problem = r == CURLE_OK ? "GitHub's answer made no sense. Try again later." : why(r);
    now = !good ? updates::Failed : updates::newer(v, mine) ? updates::Found : updates::UpToDate; return 0;
}
int downloading(void*)
{
    platform::inBackground(1); CURL* c = curl_easy_init(); File f{fopen(part().c_str(), "wb"), {}}; CURLcode r = CURLE_FAILED_INIT;
    if (c && f.f) r = get(c, PAGE + "/download/v" + version + "/pksm.nro", bytes, &f);
    if (c) curl_easy_cleanup(c);
    const bool written = f.f && fflush(f.f) == 0 && fsync(fileno(f.f)) == 0; if (f.f && fclose(f.f) != 0) f.full = true;
    std::string h; for (u8 b : f.sum.finish()) { char t[3]; snprintf(t, sizeof t, "%02x", b); h += t; }
    if (!f.f || f.full || !written) problem = "The SD card didn't take the new version. Is it full?";
    else if (r != CURLE_OK) problem = why(r);
    else if (got != size || h != hash) problem = "What arrived isn't what GitHub said it would be. Nothing was changed. Try again later.";
    else if (FILE* t = fopen(note().c_str(), "wb")) { const bool ok = fprintf(t, "%s %u\n", version.c_str(), unsigned(size)) > 0; if (fclose(t) == 0 && ok) { now = updates::Ready; return 0; } problem = "The SD card didn't take the new version. Is it full?"; }
    else problem = "The SD card didn't take the new version. Is it full?";
    remove(part().c_str()); remove(note().c_str()); now = updates::Failed; return 0;
}
bool begin(SDL_ThreadFunction f, updates::State s)
{
    if (thread) return false;
    problem.clear(); quit = false; got = 0;
    if (!platform::network()) { problem = "There is no internet connection. Connect to Wi-Fi and try again."; now = updates::Failed; return false; }
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) { problem = "The download couldn't start."; now = updates::Failed; return false; }
    now = s; thread = SDL_CreateThreadWithStackSize(f, "updates", 0x40000, nullptr);
    if (!thread) { curl_global_cleanup(); problem = "The download couldn't start."; now = updates::Failed; }
    return thread;
}
void join() { SDL_WaitThread(thread, nullptr); thread = nullptr; curl_global_cleanup(); if (awake) platform::keepAwake(awake = false); }
}
bool updates::possible() { return !me.empty(); }
void updates::open(const char* self, const std::string& v)
{
    mine = v; const std::string s = self ? self : "";
#ifndef __SWITCH__
    if (const char* p = getenv("PKSM_UPDATES")) PAGE = p; else return; // only for trying it out
#endif
    if (s.size() < 5 || access(s.c_str(), F_OK) != 0) return;
#ifdef __SWITCH__
    if (s.rfind("sdmc:/", 0) != 0 || s.substr(s.size() - 4) != ".nro") return;
#endif
    me = s;
    std::string w; unsigned n = 0; long there = -1; char b[24] = {};
    if (FILE* f = fopen(note().c_str(), "rb")) { if (fscanf(f, "%23s %u", b, &n) == 2) w = b; fclose(f); }
    if (FILE* f = fopen(part().c_str(), "rb")) { fseek(f, 0, SEEK_END); there = ftell(f); fclose(f); }
    if (!w.empty() && there == long(n) && newer(w, mine)) { version = w; size = n; now = Ready; return; } // downloaded, but PKSM was shut before it could finish
    if (there >= 0) remove(part().c_str());
    if (!w.empty()) remove(note().c_str());
}
void updates::look() { if (possible() && now != Ready) begin(looking, Looking); }
void updates::download() { if (possible() && now == Found && begin(downloading, Downloading)) platform::keepAwake(awake = true); }
void updates::stop() { if (!thread) return; const bool load = now == Downloading; quit = true; join(); if (load && now == Failed) { problem.clear(); now = Found; } }
bool updates::pump()
{
    if (!thread || now == Looking || now == Downloading) return false;
    join(); return true;
}
updates::State updates::state() { return State(now.load()); }
std::string updates::latest() { return now == Looking ? "" : version; }
std::string updates::trouble() { return now == Failed ? problem : ""; }
int updates::percent() { return size ? int(uint64_t(got) * 100 / size) : 0; }
void updates::restartAfter() { again = true; }
void updates::finish()
{
    if (now != Ready) return;
    const std::string old = platform::dataFolder() + "previous.nro.bak"; remove(old.c_str());
    if (rename(me.c_str(), old.c_str()) != 0) { crash::step("update: the old version couldn't be moved"); return; }
    if (rename(part().c_str(), me.c_str()) != 0) { crash::step("update: the new version couldn't be moved"); rename(old.c_str(), me.c_str()); return; }
    remove(note().c_str()); crash::step("update: done"); if (again) platform::startNext(me);
}
#else
bool updates::possible() { return false; }
void updates::open(const char*, const std::string&) {}
void updates::look() {}
void updates::download() {}
void updates::stop() {}
bool updates::pump() { return false; }
updates::State updates::state() { return Idle; }
std::string updates::latest() { return ""; }
std::string updates::trouble() { return ""; }
int updates::percent() { return 0; }
void updates::restartAfter() {}
void updates::finish() {}
#endif
