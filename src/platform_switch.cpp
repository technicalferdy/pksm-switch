#ifdef __SWITCH__
#include "platform.hpp"
#include "bank.hpp"
#include <algorithm>
#include <cstdio>
#include <memory>
#include <dirent.h>
#include <sys/stat.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <unistd.h>
#include <switch.h>
namespace
{
    // The file we expect, or else the only .sav in the save, in case a game names it differently.
    std::string findFile(const std::string& expected)
    {
        const std::string root = "save:/";
        if (FILE* f = fopen((root + expected).c_str(), "rb")) { fclose(f); return root + expected; }
        std::string found;
        if (DIR* d = opendir(root.c_str()))
        {
            while (dirent* e = readdir(d))
            {
                const std::string n = e->d_name;
                if (n.size() > 4 && n.compare(n.size() - 4, 4, ".sav") == 0) { if (!found.empty()) { found.clear(); break; } found = root + n; }
            }
            closedir(d);
        }
        return found;
    }

    PadState pad; PadRepeater repeat;
    bool account = false, sockets = false, games = false;
    struct Title { u64 id; const char *name, *file; };
    constexpr Title TITLES[] = {
        {0x010003F003A34000, "Let's Go, Pikachu!", "savedata.bin"}, {0x0100187003A36000, "Let's Go, Eevee!", "savedata.bin"},
        {0x0100ABF008968000, "Sword", "main"}, {0x01008DB008C2C000, "Shield", "main"},
        {0x0100000011D90000, "Brilliant Diamond", "SaveData.bin"}, {0x010018E011D92000, "Shining Pearl", "SaveData.bin"},
        {0x01001F5010DFA000, "Legends: Arceus", "main"}, {0x0100A3D008C5C000, "Scarlet", "main"},
        {0x01008F6008C5E000, "Violet", "main"}, {0x0100F43008C44000, "Legends: Z-A", "main"},
        // The 2026 releases: each language is its own game. The files are plain Game Boy Advance saves.
        {0x0100554023408000, "FireRed", "FireRed_e.sav"}, {0x010034D02340E000, "LeafGreen", "LeafGreen_e.sav"},
        {0x0100EB702342C000, "FireRed (Spanish)", "FireRed_s.sav"}, {0x01002B5023434000, "LeafGreen (Spanish)", "LeafGreen_s.sav"},
        {0x01007F8023416000, "FireRed (German)", "FireRed_d.sav"}, {0x0100FD6023430000, "LeafGreen (German)", "LeafGreen_d.sav"},
        {0x010092302342A000, "FireRed (Italian)", "FireRed_i.sav"}, {0x01005C7023432000, "LeafGreen (Italian)", "LeafGreen_i.sav"},
        {0x01004B3023412000, "FireRed (French)", "FireRed_f.sav"}, {0x010087C02342E000, "LeafGreen (French)", "LeafGreen_f.sav"},
        {0x01006FA0233F8000, "FireRed (Japanese)", "FireRed_j.sav"}, {0x0100F1E0233FA000, "LeafGreen (Japanese)", "LeafGreen_j.sav"}};

    // Read-only unless a checked save is being written.
    bool mount(u64 app, AccountUid uid, Result& rc, bool write = false)
    {
        FsFileSystem fs;
        if (R_FAILED(rc = write ? fsOpen_SaveData(&fs, app, uid) : fsOpen_SaveDataReadOnly(&fs, app, uid))) return false;
        return fsdevMountDevice("save", fs) != -1;
    }
}
bool platform::init(std::string& error)
{
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    padRepeaterInitialize(&repeat, 20, 5);
    for (const char* d : {"sdmc:/switch", "sdmc:/switch/pksm", "sdmc:/switch/pksm/backups", "sdmc:/switch/pksm/dumps", "sdmc:/switch/pksm/banks", "sdmc:/switch/pksm/inject", "sdmc:/switch/pksm/saves", "sdmc:/switch/pksm/music", "sdmc:/switch/pksm/icons", "sdmc:/switch/pksm/scripts", "sdmc:/switch/pksm/scripts/universal"}) mkdir(d, 0777);
    if (R_FAILED(romfsInit())) { error = "Could not open the app's own files."; return false; }
    account = R_SUCCEEDED(accountInitialize(AccountServiceType_System)) || R_SUCCEEDED(accountInitialize(AccountServiceType_Application));
    return true;
}
void platform::exit() { if (games) nsExit(); if (sockets) socketExit(); if (account) accountExit(); romfsExit(); }
std::string platform::resources() { return "romfs:/"; }
bool platform::gameIcon(const SaveEntry& s, std::vector<uint8_t>& out)
{
    if (!s.app) return false;
    if (!games) games = R_SUCCEEDED(nsInitialize());
    if (!games) return false;
    auto data = std::make_unique<NsApplicationControlData>(); u64 size = 0; // too big for the stack
    if (R_FAILED(nsGetApplicationControlData(NsApplicationControlSource_Storage, s.app, data.get(), sizeof *data, &size)) || size <= sizeof data->nacp || size > sizeof *data) return false;
    out.assign(data->icon, data->icon + (size - sizeof data->nacp)); return true;
}
bool platform::network()
{
    if (!sockets) sockets = R_SUCCEEDED(socketInitializeDefault());
    const u32 ip = sockets ? gethostid() : 0;
    return ip != 0 && ip != htonl(INADDR_LOOPBACK);
}
uint32_t platform::address() { return gethostid(); }
std::vector<uint32_t> platform::broadcasts()
{
    // The usual home network shares the first three numbers, so its last address is .255.
    return {htonl(INADDR_BROADCAST), uint32_t(gethostid()) | htonl(0xFF)};
}
void platform::inBackground(int worker)
{
    u64 cores = 0; svcGetInfo(&cores, InfoType_CoreMask, CUR_PROCESS_HANDLE, 0); const s32 core = (worker + 1) % 3; // drawing is on core 0, and goes first there
    if (cores & BIT(core)) svcSetThreadCoreMask(CUR_THREAD_HANDLE, core, BIT(core));
    svcSetThreadPriority(CUR_THREAD_HANDLE, 0x30);
}
void platform::keepAwake(bool on) { appletSetMediaPlaybackState(on); appletSetCpuBoostMode(on ? ApmCpuBoostMode_FastLoad : ApmCpuBoostMode_Normal); }
bool platform::canRestart() { return envHasNextLoad(); }
void platform::startNext(const std::string& f) { envSetNextLoad(f.c_str(), ("\"" + f + "\" --updated").c_str()); }
bool platform::canStartGame() { const auto t = appletGetAppletType(); return t == AppletType_Application || t == AppletType_SystemApplication; } // not from the Album
extern "C" { extern u32 __nx_applet_exit_mode; }
void platform::startGame(uint64_t app)
{
    if (R_FAILED(appletRequestLaunchApplication(app, nullptr))) return; // then PKSM just closes as usual
    __nx_applet_exit_mode = 1; // so the Homebrew Menu doesn't come back in between
    for (int i = 0; i < 300 && appletMainLoop(); i++) svcSleepThread(10'000'000); // the console asks PKSM to close, then starts the game
}
void platform::holdHome(bool on) { if (on) appletBeginBlockingHomeButton(0); else appletEndBlockingHomeButton(); }
std::string platform::dataFolder() { return "sdmc:/switch/pksm/"; }
bool platform::askText(const std::string& title, std::string& text, int maxLength, bool numbers)
{
    SwkbdConfig k; if (R_FAILED(swkbdCreate(&k, 0))) return false;
    swkbdConfigMakePresetDefault(&k);
    if (numbers) swkbdConfigSetType(&k, SwkbdType_NumPad);
    swkbdConfigSetHeaderText(&k, title.c_str()); swkbdConfigSetInitialText(&k, text.c_str()); swkbdConfigSetStringLenMax(&k, maxLength);
    char out[256] = {}; const Result rc = swkbdShow(&k, out, sizeof out); swkbdClose(&k);
    if (R_FAILED(rc)) return false;
    text = out; return true;
}
bool platform::writeSave(const SaveEntry& s, const std::vector<uint8_t>& d, std::string& error)
{
    if (!s.app) { if (writeFile(s.path, d)) return true; error = "The file could not be written."; return false; }
    AccountUid uid; uid.uid[0] = s.uid[0]; uid.uid[1] = s.uid[1]; Result rc = 0;
    if (!mount(s.app, uid, rc, true)) { error = "The console would not open the save for writing. Is the game still running?"; return false; }
    bool ok = false; const std::string file = findFile(s.path);
    if (FILE* f = file.empty() ? nullptr : fopen(file.c_str(), "r+b")) // same size, so it is overwritten in place
    {
        ok = fwrite(d.data(), 1, d.size(), f) == d.size(); ok = fclose(f) == 0 && ok;
    }
    // Nothing is kept by the console until this commit. Without it the old save stays.
    if (ok && R_FAILED(rc = fsdevCommitDevice("save"))) ok = false;
    fsdevUnmountDevice("save");
    if (!ok) error = "The console refused the new save.";
    return ok;
}
uint32_t platform::buttons()
{
    padUpdate(&pad);
    constexpr u64 dirs = HidNpadButton_AnyUp | HidNpadButton_AnyDown | HidNpadButton_AnyLeft | HidNpadButton_AnyRight;
    padRepeaterUpdate(&repeat, padGetButtons(&pad) & dirs);
    const u64 k = padGetButtonsDown(&pad) | padRepeaterGetButtons(&repeat);
    uint32_t r = 0;
    auto map = [&](u64 from, uint32_t to) { if (k & from) r |= to; };
    map(HidNpadButton_A, BtnA); map(HidNpadButton_B, BtnB); map(HidNpadButton_X, BtnX); map(HidNpadButton_Y, BtnY);
    map(HidNpadButton_L, BtnL); map(HidNpadButton_R, BtnR); map(HidNpadButton_Plus, BtnPlus); map(HidNpadButton_ZL, BtnZL); map(HidNpadButton_ZR, BtnZR);
    map(HidNpadButton_AnyUp, BtnUp); map(HidNpadButton_AnyDown, BtnDown); map(HidNpadButton_AnyLeft, BtnLeft); map(HidNpadButton_AnyRight, BtnRight);
    return r;
}
std::string platform::card() { return "sdmc:/"; }
std::vector<SaveEntry> platform::listSaves()
{
    std::vector<SaveEntry> v;
    AccountUid ids[ACC_USER_LIST_SIZE]; s32 n = 0;
    if (!account || R_FAILED(accountListAllUsers(ids, ACC_USER_LIST_SIZE, &n))) return v;
    for (s32 i = 0; i < n; i++)
    {
        std::string name = "User " + std::to_string(i + 1);
        AccountProfile p; AccountProfileBase base;
        if (R_SUCCEEDED(accountGetProfile(&p, ids[i])))
        {
            if (R_SUCCEEDED(accountProfileGet(&p, nullptr, &base)) && base.nickname[0]) name = base.nickname;
            accountProfileClose(&p);
        }
        for (auto& t : TITLES)
        {
            Result rc;
            const bool ok = mount(t.id, ids[i], rc);
            if (ok) fsdevUnmountDevice("save");
            // Error 2002-1002 just means this user has no save for this game. Anything else gets shown.
            else if (R_SUCCEEDED(rc) || (R_MODULE(rc) == 2 && R_DESCRIPTION(rc) == 1002)) continue;
            v.push_back({name, t.name, t.id, {ids[i].uid[0], ids[i].uid[1]}, t.file, !ok});
        }
    }
    // Saves from older games, kept as files. They are opened and written in place.
    const std::string dir = dataFolder() + "saves/"; std::vector<std::string> names;
    if (DIR* d = opendir(dir.c_str())) { while (dirent* e = readdir(d)) if (e->d_name[0] != '.') names.push_back(e->d_name); closedir(d); }
    std::sort(names.begin(), names.end()); for (auto& n : names) v.push_back({"saves folder", n.substr(0, n.find_last_of('.')), 0, {0, 0}, dir + n});
    return v;
}
bool platform::readSave(const SaveEntry& s, std::vector<uint8_t>& out, std::string& error)
{
    if (!s.app) { if (readFile(s.path, out)) return true; error = "That file could not be read."; return false; }
    AccountUid uid; uid.uid[0] = s.uid[0]; uid.uid[1] = s.uid[1];
    Result rc = 0;
    if (!mount(s.app, uid, rc))
    {
        char b[96]; snprintf(b, sizeof b, "Could not open the save (error %04d-%04d). Is the game running?", 2000 + R_MODULE(rc), R_DESCRIPTION(rc));
        error = b; return false;
    }
    bool ok = false;
    if (FILE* f = fopen(findFile(s.path).c_str(), "rb"))
    {
        fseek(f, 0, SEEK_END); long size = ftell(f); rewind(f);
        if (size > 0 && size < 0x1000000) { out.resize(size); ok = fread(out.data(), 1, size, f) == size_t(size); }
        fclose(f);
    }
    fsdevUnmountDevice("save");
    if (!ok) error = "The save opened, but its file could not be read.";
    return ok;
}
#endif
