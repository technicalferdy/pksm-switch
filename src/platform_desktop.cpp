#ifndef __SWITCH__
#include "platform.hpp"
#include "bank.hpp"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
namespace fs = std::filesystem;
bool platform::init(std::string&) { std::error_code e; fs::create_directories("data/backups", e); fs::create_directories("data/dumps", e); fs::create_directories("data/banks", e); fs::create_directories("data/inject", e); fs::create_directories("data/music", e); fs::create_directories("data/icons", e); return true; }
bool platform::gameIcon(const SaveEntry&, std::vector<uint8_t>&) { return false; }
bool platform::network() { return true; }
uint32_t platform::address() { return htonl(INADDR_LOOPBACK); }
std::vector<uint32_t> platform::broadcasts() { return {htonl(INADDR_LOOPBACK), htonl(INADDR_BROADCAST)}; }
void platform::inBackground(int) {}
void platform::keepAwake(bool) {}
bool platform::canRestart() { return true; }
void platform::startNext(const std::string& f) { printf("Would start %s now\n", f.c_str()); }
bool platform::canStartGame() { return true; }
void platform::startGame(uint64_t app) { printf("Would start game %016llX now\n", (unsigned long long)app); }
void platform::holdHome(bool) {}
std::string platform::dataFolder() { return "data/"; }
bool platform::askText(const std::string&, std::string&, int, bool) { return false; }
bool platform::writeSave(const SaveEntry& s, const std::vector<uint8_t>& d, std::string& error)
{
    if (writeFile(s.path, d)) return true;
    error = "The file could not be written."; return false;
}
void platform::exit() {}
std::string platform::resources() { return "romfs/"; }
uint32_t platform::buttons() { return 0; }
std::string platform::card() { const char* c = getenv("PKSM_CARD"); return c ? c : fs::current_path().string() + "/"; }
std::vector<SaveEntry> platform::listSaves()
{
    std::vector<SaveEntry> v;
    std::error_code ec;
    for (auto& f : fs::directory_iterator("saves", ec))
        if (f.is_regular_file() && f.path().filename().string()[0] != '.')
            v.push_back({"saves folder", f.path().stem().string(), 0, {0, 0}, f.path().string()});
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.title < b.title; });
    return v;
}
bool platform::readSave(const SaveEntry& s, std::vector<uint8_t>& out, std::string& error)
{
    std::ifstream f(s.path, std::ios::binary);
    if (!f) { error = "Could not open the file."; return false; }
    out.assign(std::istreambuf_iterator<char>(f), {});
    return true;
}
#endif
