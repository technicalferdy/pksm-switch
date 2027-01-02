// Finding a save anywhere on the SD card, and keeping it on the first screen. The file stays where it is, and is edited there.
#include "app.hpp"
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>

static std::string num(int64_t v) { return std::to_string(v); }
static std::string low(std::string s) { for (auto& c : s) c = tolower((unsigned char)c); return s; }
static std::string nameIn(const std::string& p) { return p.substr(p.find_last_of('/') + 1); }
static std::string above(const std::string& dir) { const auto at = dir.find_last_of('/', dir.size() - 2); return at == std::string::npos ? dir : dir.substr(0, at + 1); } // folders end in /
static std::string shown(const std::string& p) { const auto root = platform::card(); return p == root ? "SD card" : p.starts_with(root) ? "SD card/" + p.substr(root.size()) : p; }

static bool mayBeSave(const std::string& name)
{
    const std::string n = low(name); const auto dot = n.find_last_of('.');
    if (dot == std::string::npos) return n == "main" || n == "savedata" || n == "backup";
    for (const char* e : {".sav", ".srm", ".dsv", ".sa1", ".ram", ".fla", ".sgm", ".main"}) if (n.substr(dot) == e) return true;
    return n == "savedata.bin" || n == "main.bak";
}
struct Found { std::string name; bool folder; };
static std::vector<Found> look(const std::string& dir)
{
    std::vector<Found> v; DIR* d = opendir(dir.c_str()); if (!d) return v;
    while (dirent* e = readdir(d))
    {
        if (e->d_name[0] == '.') continue;
        bool folder = e->d_type == DT_DIR;
        if (e->d_type != DT_DIR && e->d_type != DT_REG) { struct stat st; if (stat((dir + e->d_name).c_str(), &st) != 0) continue; folder = S_ISDIR(st.st_mode); }
        v.push_back({e->d_name, folder});
    }
    closedir(d);
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.folder != b.folder ? a.folder : low(a.name) < low(b.name); });
    return v;
}
// Empty when it is a Pokémon save, or else why not
static std::string notASave(const std::string& path)
{
    struct stat st; if (stat(path.c_str(), &st) != 0) return "That file could not be read.";
    if (st.st_size < 0x8000 || st.st_size > 0x1000000) return nameIn(path) + " isn't the size of a Pokémon save.";
    std::vector<uint8_t> d; std::string e; if (!readFile(path, d)) return "That file could not be read.";
    if (!SaveView::open(d, e)) return e;
    if (d.size() == 0x100000 && memcmp(&d[0xB8610], "FEEB", 4) != 0) return "PKSM doesn't recognise this save, or it is damaged."; // the size of a Let's Go save, but without its mark
    return "";
}
static std::string listFile() { return platform::dataFolder() + "added.txt"; }
static std::vector<std::string> added()
{
    std::vector<uint8_t> d; std::vector<std::string> v; if (!readFile(listFile(), d)) return v;
    std::stringstream in(std::string(d.begin(), d.end())); std::string l;
    while (std::getline(in, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); if (!l.empty() && std::find(v.begin(), v.end(), l) == v.end()) v.push_back(l); }
    return v;
}
static bool keepAdded(const std::vector<std::string>& v) { std::string t; for (auto& p : v) t += p + "\n"; return writeFile(listFile(), {t.begin(), t.end()}); }
static SaveEntry entryFor(const std::string& path)
{
    std::string t = nameIn(path); if (const auto dot = t.find_last_of('.'); dot != std::string::npos && dot) t = t.substr(0, dot);
    const std::string n = low(t), dir = path.substr(0, path.find_last_of('/') + 1);
    if ((n == "main" || n == "savedata" || n == "backup") && dir != platform::card()) { const auto up = above(dir); t = dir.substr(up.size(), dir.size() - up.size() - 1);
        if (isdigit((unsigned char)t[0]) && up != platform::card()) { const auto game = above(up); t = up.substr(game.size(), up.size() - game.size() - 1) + " " + t; } } // a save manager's dated backup // the folder says more
    SaveEntry e; e.user = "Added by you"; e.title = t; e.path = path; e.added = true; return e;
}

void App::findSaves()
{
    saves = platform::listSaves(); struct stat st;
    for (auto& p : added()) if (stat(p.c_str(), &st) == 0) saves.push_back(entryFor(p)); // one that is missing just now stays on the list for later
    pick = std::clamp(pick, 0, std::max(0, int(saves.size()) - 1));
}
void App::addSave(const std::string& path)
{
    for (size_t i = 0; i < saves.size(); i++) if (!saves[i].app && saves[i].path == path) { pick = i; say("That save is already here"); return; }
    if (const auto e = notASave(path); !e.empty()) { message = e; return; }
    auto v = added(); if (std::find(v.begin(), v.end(), path) == v.end()) v.push_back(path);
    if (!keepAdded(v)) { message = "The list of saves could not be written. Is the SD card full?"; return; }
    findSaves(); for (size_t i = 0; i < saves.size(); i++) if (!saves[i].app && saves[i].path == path) pick = i;
    say("Added. The file stays where it is");
}
void App::removeSave()
{
    if (saves.empty() || !saves[pick].added) return;
    sure("Take " + saves[pick].title + " off this screen? The file is kept.", "Take it off", [this, path = saves[pick].path] {
        auto v = added(); std::erase(v, path); if (!keepAdded(v)) { message = "The list of saves could not be written. Is the SD card full?"; return; } findSaves(); });
}
// What is in one folder: first what can be done there, then its folders, then its files
void App::browse(const std::string& dir, const std::string& at, bool all)
{
    const auto v = look(dir); const bool top = dir == platform::card(); int files = 0, now = 0;
    std::vector<std::pair<int, std::string>> o{{-1, "Search this folder and the ones in it"}};
    if (!top) o.push_back({-2, "Up one folder"});
    for (size_t i = 0; i < v.size(); i++)
    {
        if (v[i].folder) o.push_back({int(i), v[i].name + "/"});
        else if (all || mayBeSave(v[i].name)) { o.push_back({int(i), v[i].name}); files++; }
        if (v[i].name == at) now = int(i);
    }
    if (!all) o.push_back({-3, "Show every file"});
    choose(shown(dir), o, at.empty() ? -1 : now, [=, this](int i) {
        if (i == -1) work("Looking for saves. This can take a minute.", [=, this] { search(dir); });
        else if (i == -2) browse(above(dir), nameIn(dir.substr(0, dir.size() - 1)), all);
        else if (i == -3) browse(dir, "", true);
        else if (v[i].folder) browse(dir + v[i].name + "/", "", all);
        else addSave(dir + v[i].name); });
    list->big = list->wide = true; list->no = top ? "Cancel" : "Up";
    if (!top) list->back = [=, this] { browse(above(dir), nameIn(dir.substr(0, dir.size() - 1)), all); };
}
void App::search(const std::string& from)
{
    std::vector<std::string> todo{from}, found; const uint32_t start = SDL_GetTicks(); bool whole = true;
    const std::string root = platform::card(), mine = low(platform::dataFolder());
    while (!todo.empty())
    {
        const std::string dir = todo.back(); todo.pop_back();
        for (auto& f : look(dir))
        {
            if (SDL_GetTicks() - start > 60000 || found.size() >= 300) { whole = false; todo.clear(); break; }
            const std::string p = dir + f.name;
            if (!f.folder) { if (mayBeSave(f.name) && notASave(p).empty()) found.push_back(p); continue; }
            const std::string n = low(p) + "/"; // the system's own folders, and PKSM's, which is already on the screen or a backup
            if (n == mine || (dir == root && (n == low(root) + "nintendo/" || n == low(root) + "emummc/" || n == low(root) + "atmosphere/"))) continue;
            if (std::count(p.begin(), p.end(), '/') < 14) todo.push_back(p + "/");
        }
    }
    if (found.empty()) { message = whole ? "There are no Pokémon saves in there." : "PKSM didn't find a save before it ran out of time. Try again in a folder closer to it."; return; }
    std::sort(found.begin(), found.end(), [](auto& a, auto& b) { return low(a) < low(b); });
    std::vector<std::pair<int, std::string>> o; for (size_t i = 0; i < found.size(); i++) o.push_back({int(i), found[i].substr(from.size())});
    choose(num(found.size()) + (found.size() == 1 ? " save in " : " saves in ") + shown(from) + (whole ? "" : ", and maybe more"), o, 0, [this, found](int i) { addSave(found[i]); });
    list->big = list->wide = true; list->no = "Back"; list->back = [this, from] { browse(from); };
}
