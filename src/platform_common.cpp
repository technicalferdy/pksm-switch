// Backups work the same everywhere: one dated folder each, checked after writing.
#include "platform.hpp"
#include "bank.hpp"
#include <algorithm>
#include <cstdio>
#include <ctime>
#include <dirent.h>
#include <sys/stat.h>

static std::string folderOf(const SaveEntry& s)
{
    std::string t; for (char c : s.title) if (isalnum((unsigned char)c) || c == ' ' || c == '-') t += c;
    char id[64]; snprintf(id, sizeof id, " %016llX%016llX", (unsigned long long)s.uid[0], (unsigned long long)s.uid[1]);
    // Saves from different folders can have the same name, so each of those gets a number from its place
    uint32_t h = 2166136261u; for (char c : s.path) h = (h ^ uint8_t(c)) * 16777619u; char place[16]; snprintf(place, sizeof place, " %08X", unsigned(h));
    return platform::dataFolder() + "backups/" + t + (s.app ? id : s.added ? place : "");
}
static std::string nameOf(const SaveEntry& s) { return s.path.substr(s.path.find_last_of('/') + 1); }

bool platform::backup(const SaveEntry& s, const std::vector<uint8_t>& d, std::string& where)
{
    const std::string base = folderOf(s); mkdir(base.c_str(), 0777);
    const time_t now = time(nullptr); char t[32]; strftime(t, sizeof t, "%Y-%m-%d %H-%M-%S", localtime(&now));
    where = base + "/" + t; struct stat st; // two in one second get their own folders
    for (int i = 2; stat(where.c_str(), &st) == 0; i++) where = base + "/" + t + " " + std::to_string(i);
    if (mkdir(where.c_str(), 0777) != 0) return false;
    return writeFile(where + "/" + nameOf(s), d);
}
std::vector<BackupFile> platform::backups(const SaveEntry& s)
{
    std::vector<BackupFile> v; const std::string base = folderOf(s);
    if (DIR* d = opendir(base.c_str()))
    {
        while (dirent* e = readdir(d)) if (e->d_name[0] != '.') v.push_back({e->d_name, base + "/" + e->d_name + "/" + nameOf(s)});
        closedir(d);
    }
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.label > b.label; });
    return v;
}
bool platform::icon(const SaveEntry& s, std::vector<uint8_t>& out)
{
    for (const char* end : {".png", ".jpg", ".jpeg"}) if (readFile(dataFolder() + "icons/" + s.title + end, out)) return true;
    return gameIcon(s, out);
}
