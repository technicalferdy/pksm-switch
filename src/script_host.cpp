#include "script_host.hpp"
#include "sav/Sav4.hpp"
#include <SDL.h>
#include <algorithm>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>
extern "C" {
#define UNIX_HOST
#include "picoc/picoc.h"
#include "bzip2/bzlib.h"
extern volatile int PicocStop;
}
using namespace pksm;
TitleLoader::Save TitleLoader::save;
namespace
{
SDL_Thread* thread = nullptr; SDL_mutex* lock = nullptr; SDL_cond* bell = nullptr; Session* session = nullptr;
std::string path, error, shown; script::Ask ask; script::Answer reply; bool waiting = false, answered = false, ended = false;
bool isDir(const std::string& p) { struct stat s; return stat(p.c_str(), &s) == 0 && S_ISDIR(s.st_mode); }

script::Answer question(script::Ask a) // on the script's thread
{
    SDL_LockMutex(lock); ask = std::move(a); waiting = true; answered = false; SDL_CondBroadcast(bell);
    while (!answered) SDL_CondWait(bell, lock);
    waiting = false; auto r = reply; SDL_UnlockMutex(lock);
    if (r.cancelled) PicocStop = 1; // the script ends at its next statement, and the save goes back to how it was
    return r;
}
// The original's simple scripts: a list of places in the save and what to put there.
std::string simple(const std::vector<uint8_t>& d)
{
    auto& s = *TitleLoader::save; if (d.size() < 10 || memcmp(d.data(), "PKSMSCRIPT", 10)) return "This isn't a PKSM script.";
    auto n = [&](size_t i) { uint32_t v; memcpy(&v, &d[i], 4); return v; };
    for (int pass = 0; pass < 2; pass++) // look first, then write
        for (size_t i = 10; i < d.size();)
        {
            if (i + 12 > d.size()) return "This script is damaged."; uint64_t at = n(i); const uint64_t len = n(i + 4); if (len > d.size() || i + 12 + len > d.size()) return "This script is damaged.";
            const uint64_t times = n(i + 8 + len);
            if (s.generation() == Generation::FOUR) { auto& f = static_cast<Sav4&>(s); const uint32_t sbo = f.getSBO(), gbo = f.getGBO(); at += s.boxOffset(0, 0) - sbo <= at && s.boxOffset(u8(s.maxBoxes()), 0) - sbo >= at ? sbo : gbo; }
            if (at + len * times > s.getLength()) return "This script is for another game: it reaches outside this save.";
            if (pass) for (uint64_t k = 0; k < times; k++) memcpy(s.rawData().get() + at + k * len, &d[i + 8], len);
            i += 12 + len;
        }
    return "";
}
std::string printed(FILE* f) { std::string t; if (!f) return t; fflush(f); fseek(f, 0, SEEK_SET); char b[512]; for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) t.append(b, n); fclose(f); while (!t.empty() && isspace((unsigned char)t.back())) t.pop_back(); return t; }
}
static Picoc* newPicoc()
{
    static Picoc pc; memset(&pc, 0, sizeof pc); PicocInitialize(&pc, 1 << 20); return &pc;
}
extern "C" FILE* PicocOutput; FILE* PicocOutput = nullptr;
static int SDLCALL run(void*)
{
    std::string e; std::vector<uint8_t> d;
    if (path.size() > 5 && path.compare(path.size() - 5, 5, ".pksm") == 0) e = readFile(path, d) ? simple(d) : "The script could not be read.";
    else
    {
        PicocStop = 0; const std::string log = platform::dataFolder() + "script.log"; PicocOutput = fopen(log.c_str(), "w+");
        Picoc* pc = newPicoc(); static char version; version = char(u8(TitleLoader::save->version())); static char* args[1]; args[0] = &version;
        if (!PicocPlatformSetExitPoint(pc)) { PicocPlatformScanFile(pc, path.c_str()); PicocCallMain(pc, 1, args); }
        const int code = pc->PicocExitValue; PicocCleanup(pc); const std::string out = printed(PicocOutput); PicocOutput = nullptr; remove(log.c_str());
        TitleLoader::save->cryptBoxData(false);
        if (PicocStop) e = "Stopped."; else if (code) e = out.empty() ? "The script ended without finishing." : "The script has a fault. " + out;
    }
    SDL_LockMutex(lock); error = e; ended = true; SDL_CondBroadcast(bell); SDL_UnlockMutex(lock); return 0;
}
// ---- the app's side
void script::start(Session& s, const std::string& file)
{
    if (!lock) { lock = SDL_CreateMutex(); bell = SDL_CreateCond(); }
    session = &s; TitleLoader::save.s = &s.sav(); path = file; shown.clear(); error.clear(); waiting = answered = ended = false;
    thread = SDL_CreateThreadWithStackSize(run, "script", 4 << 20, nullptr);
    if (!thread) { error = "The script could not be started."; ended = true; }
}
bool script::running() { return session != nullptr; }
const script::Ask* script::asking(int ms) { SDL_LockMutex(lock); if (!waiting && !ended && ms) SDL_CondWaitTimeout(bell, lock, ms); const bool w = waiting && !answered; SDL_UnlockMutex(lock); return w ? &ask : nullptr; }
void script::answer(Answer a) { SDL_LockMutex(lock); reply = std::move(a); answered = true; SDL_CondBroadcast(bell); SDL_UnlockMutex(lock); }
void script::stop() { PicocStop = 1; }
std::string script::splash() { SDL_LockMutex(lock); auto t = shown; SDL_UnlockMutex(lock); return t; }
bool script::finished(std::string& e)
{
    SDL_LockMutex(lock); const bool done = ended; if (done) e = error; SDL_UnlockMutex(lock); if (!done) return false;
    if (thread) SDL_WaitThread(thread, nullptr); thread = nullptr; session = nullptr; TitleLoader::save.s = nullptr; ended = false; return true;
}
std::vector<script::Entry> script::list(Sav& s)
{
    const int v = u8(s.version()); const std::string game = v <= 2 ? "rs" : v == 3 ? "e" : v <= 5 ? "frlg" : v == 7 || v == 8 ? "hgss" : v == 10 || v == 11 ? "dp" : v == 12 ? "pt" : v == 20 || v == 21 ? "bw" : v == 22 || v == 23 ? "b2w2" : v == 24 || v == 25 ? "xy" : v == 26 || v == 27 ? "oras" : v == 30 || v == 31 ? "sm" : v == 32 || v == 33 ? "usum" : v == 42 || v == 43 ? "lgpe" : v == 44 || v == 45 ? "swsh" : "";
    std::vector<Entry> out; if (game.empty()) return out;
    // Some of the shared scripts are for a few games only.
    static const std::vector<std::pair<std::string, std::string>> only = {
        {"BWB2W2 - ", "bw b2w2"}, {"DPPt", "dp pt"}, {"dppt-", "dp pt"}, {"RSE-RTC", "rs e"}, {"RSEFrLg - ", "rs e frlg"}, {"SMUSUM - ", "sm usum"}, {"All Clothing - Switch", "swsh"}, {"All Clothing.", "xy oras sm usum"},
        {"Add Gamesync ID", "bw b2w2 xy oras sm usum"}, {"palpark", "dp pt hgss"}, {"swarms", "dp pt hgss"}, {"vivillon", "xy oras sm usum"}, {"renew-wondercards", "dp pt hgss bw b2w2 xy oras sm usum"}, {"Text Speed Editor", "dp pt hgss bw b2w2 xy oras sm usum"}, {"save-language", "dp pt hgss bw b2w2 xy oras sm usum lgpe swsh"}};
    auto walk = [&](auto& self, const std::string& dir, const std::string& label, bool own, bool shared) -> void {
        if (DIR* d = opendir(dir.c_str()))
        {
            while (dirent* e = readdir(d))
            {
                const std::string n = e->d_name, f = dir + "/" + n; if (n[0] == '.') continue;
                if (isDir(f)) { self(self, f, label + n + ": ", own, shared); continue; }
                const bool c = n.size() > 2 && n.compare(n.size() - 2, 2, ".c") == 0, p = n.size() > 5 && n.compare(n.size() - 5, 5, ".pksm") == 0; if (!c && !p) continue;
                bool fits = true; if (shared) for (auto& [start, games] : only) if ((label + n).compare(0, start.size(), start) == 0) fits = (" " + games + " ").find(" " + game + " ") != std::string::npos;
                if (fits) out.push_back({label + n.substr(0, n.size() - (c ? 2 : 5)), f, own});
            }
            closedir(d);
        }
    };
    for (bool own : {false, true}) for (bool shared : {false, true}) walk(walk, (own ? platform::dataFolder() : platform::resources()) + "scripts/" + (shared ? "universal" : game), "", own, shared);
    std::sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.own != b.own ? a.own : a.name < b.name; }); return out;
}
// ---- the script's side
void Gui::warn(const std::string& t) { auto a = question({script::Ask::Warn, t, {}}); (void)a; }
bool Gui::showChoiceMessage(const std::string& t) { return question({script::Ask::Choice, t, {}}).choice == 1; }
void Gui::waitFrame(const std::string& t) { SDL_LockMutex(lock); shown = t; SDL_UnlockMutex(lock); }
int script::menu(const std::string& t, const std::vector<std::string>& o) { return std::max(0, question({Ask::Menu, t, o}).choice); }
std::string script::type(const std::string& t, int max, bool number) { auto a = question({number ? Ask::Number : Ask::Text, t, {}, max}); return a.text; }
bool script::pickSlot(int& bank, int& box, int& slot) { auto a = question({Ask::Slot, "Choose a Pokémon", {}}); bank = a.bank; box = a.box; slot = a.slot; return !a.cancelled; }
void script::pickBank() { question({Ask::PickBank, "Which bank?", Session::bankNames()}); }
uint32_t script::address() { return platform::network() ? platform::address() : 0; }
bool script::bankPut(int box, int slot, const PKX& p) { if (box < 0 || slot < 0 || box >= session->bank.boxes() || !session->bank.usable()) return false; auto c = p.clone(); if (c->isEncrypted()) c->decrypt(); session->bank.put(box, slot, c->species() == Species::None ? nullptr : c.get()); return true; }
std::unique_ptr<PKX> script::bankGet(int box, int slot) { if (box < 0 || slot < 0 || box >= session->bank.boxes()) return nullptr; auto p = session->bank.get(box, slot); return p ? std::move(p) : session->sav().emptyPkm(); }
int script::bankBoxes() { return session->bank.boxes(); }
std::unique_ptr<PKX> script::newMon(int sp) { return session->create(Species(u16(sp))); }
std::string script::noPath() { return "There's no way to bring this Pokémon into this game."; }
std::string script::reason(Sav::BadTransferReason r) { using enum Sav::BadTransferReason; return std::string("This Pokémon can't go into this game because of its ") + (r == MOVE ? "moves." : r == SPECIES ? "species." : r == FORM ? "form." : r == ABILITY ? "ability." : r == ITEM ? "item." : "ball."); }
int script::zip(std::vector<u8>& out, const u8* d, size_t n) { unsigned z = n + n / 100 + 600; out.resize(z); const int e = BZ2_bzBuffToBuffCompress((char*)out.data(), &z, (char*)d, n, 5, 0, 0); out.resize(e ? 0 : z); return e; }
int script::unzip(const u8* d, size_t n, std::vector<u8>& out) { for (size_t room = std::max<size_t>(n * 8, 4096); room <= 64 << 20; room *= 4) { unsigned z = room; out.resize(z); const int e = BZ2_bzBuffToBuffDecompress((char*)out.data(), &z, (char*)d, n, 0, 0); if (e != BZ_OUTBUFF_FULL) { out.resize(e ? 0 : z); return e; } } return BZ_OUTBUFF_FULL; }
extern "C" void bz_internal_error(int) { abort(); }
