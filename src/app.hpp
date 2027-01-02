// The app: shared drawing, the save picker, the menu and storage. The other screens are in screens.cpp. GPLv3, like PKSM.
#pragma once
#define VERSION "0.14.0"
#include "gfx.hpp"
#include "legality.hpp"
#include "session.hpp"
#include "utils/i18n.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <functional>
#include <optional>
#include <sstream>

constexpr Col NAVY = hex(0x0f1659), INDIGO = hex(0x283593), WHITE = hex(0xffffff), BLACK = hex(0), MAROON = hex(0x4d1414), PALE = hex(0xbbd0fe), GOLD = hex(0xf3c243);

struct App
{
    enum Screen { Picker, Menu, Storage, Editor, Bag, Settings, Tools, Hex };
    Gfx g;
    Screen screen = Picker;
    bool quit = false, art = false;
    std::vector<SaveEntry> saves;
    int pick = 0, menu = 0;
    Session s;
    std::string message;
    struct Hit { Rect r; std::function<void()> go; };
    std::vector<Hit> hits;
    void hit(Rect r, std::function<void()> f) { hits.push_back({r, std::move(f)}); }

    // ---- a list to choose from, on top of any screen
    struct List { std::string title; std::vector<std::pair<int, std::string>> all; std::function<void(int)> done; std::string find; std::vector<int> shown; int at = 0; bool big = false, wide = false; std::function<void()> back = {}; std::string no = "Cancel"; };
    std::optional<List> list;
    void choose(std::string title, std::vector<std::pair<int, std::string>> options, int now, std::function<void(int)> done);
    void filterList();
    void pressList(uint32_t);
    void drawList();

    // ---- typing. The console shows its own keyboard; the Mac preview has a simple box.
    struct Typing { std::string title, text; int max; bool numbers; std::function<void(std::string)> done; };
    std::optional<Typing> typing;
    std::deque<std::string> typed; // answers for the automatic tests
    void ask(const std::string& title, const std::string& now, int max, bool numbers, std::function<void(std::string)> done);
    void askNumber(const std::string& title, int64_t now, int64_t max, std::function<void(int64_t)> done);

    // ---- legality, checked by a computer on the same Wi-Fi
    struct Report { int status; std::string title; std::vector<std::string> lines; int at = 0; std::function<void()> back; std::string yes = {}; std::function<void()> go = {}; };
    std::optional<Report> report;
    std::string checker; // the computer's address, or empty to look for it
    bool music = true;
    void loadSettings();
    void offerPictures(); // the first time, asks; after that goes on by itself
    std::string wantPictures; // "", "yes" or "no"
    bool downloading(); void drawDownload(); void stopDownload(); // has the screen to itself
    uint32_t downloadSince = 0; int downloadFrom = 0;
    bool lookForUpdates = true, askedForUpdate = false, tellUpdate = false; std::string skipVersion;
    void pumpUpdates(); void offerUpdate(); bool canRestart();
    void getPictures();
    void saveSettings();
    void setLanguage(pksm::Language);
    void checkOne(const pksm::PKX&);
    void checkBox();
    void makeLegal(); // works on the Pokémon in the editor
    void showReport(const std::string& name, const legality::Answer&, std::function<void()> back = {}, std::function<void()> fix = {});
    void boxResults(std::vector<std::string> names, std::vector<legality::Answer>, std::vector<int> slots, int at);
    void drawReport();

    std::function<void()> later; std::string busy; // slow work, run after "Saving..." is on screen
    void work(const std::string& text, std::function<void()> f) { busy = text; later = std::move(f); }

    // ---- storage: side 0 is the bank, side 1 the game
    int side = 1, slot = 0, box[2] = {0, 0};
    bool editing = false; // opened from "Editor": A edits instead of picking up
    std::optional<Place> held; bool copying = false;
    std::vector<Mon> mons[2];
    std::string note; uint32_t noteUntil = 0;
    void say(const std::string& t) { note = t; noteUntil = SDL_GetTicks() + 3500; }
    Place here() const { return {side == 0, box[side], slot}; }
    int boxes(int k) const { return k ? s.gameBoxes() : s.bank.boxes(); }
    std::string boxName(int k, int b) const { return k ? s.gameBoxName(b) : s.bank.boxName(b); }
    // several at once: first a corner is marked, then the whole block is in hand
    std::optional<Place> corner; std::vector<Place> group; int groupX = 0, groupY = 0;
    bool inBlock(int k, int i) const { if (!corner || corner->bank != (k == 0) || corner->box != box[k] || side != k) return false; const int a = corner->slot, b = slot; return i % 6 >= std::min(a % 6, b % 6) && i % 6 <= std::max(a % 6, b % 6) && i / 6 >= std::min(a / 6, b / 6) && i / 6 <= std::max(a / 6, b / 6); }
    struct Filter { std::string name; std::function<bool(const pksm::PKX&)> fits; bool invert = false; };
    void startGroup();
    void blockMenu(); // what else can be done with the marked block
    void findAll(std::vector<Filter>); // everything that fits, in every box of the game and the bank
    bool findNext = false; void offerFind(); // asks what to look for
    void dropGroup();
    void boxTools();
    void sortMenu();
    void banks();
    // filters: what doesn't fit is drawn faintly
    std::vector<Filter> filters; bool faint[2][30] = {};
    void filterMenu();
    void addFilter();
    void loadBoxes() { for (int k = 0; k < 2; k++)
        {
            box[k] = std::clamp(box[k], 0, boxes(k) - 1); mons[k].clear();
            for (int i = 0; i < 30; i++)
            {
                const Place p{k == 0, box[k], i}; mons[k].push_back(s.mon(p)); faint[k][i] = false;
                if (!filters.empty() && !mons[k][i].empty) if (auto q = s.get(p)) for (auto& f : filters) if (f.fits(*q) == f.invert) faint[k][i] = true;
            }
        } }
    void turn(int k, int d) { box[k] = (box[k] + d + boxes(k)) % boxes(k); loadBoxes(); }
    std::string blocked() const { return side && !s.view->core() ? s.locked() : ""; }
    void show(const std::string& e) { if (!e.empty()) message = e; else if (!s.note.empty()) say(s.note); s.note.clear(); loadBoxes(); }
    void pressSlot();
    void startCopy();
    void actions();
    void edit();
    void create(); // a new Pokémon in the empty slot under the cursor
    void sure(const std::string& title, const std::string& yes, std::function<void()> f) { choose(title, {{0, "Cancel"}, {1, yes}}, 0, [f](int i) { if (i) f(); }); }

    // ---- editor, bag and settings: rows with a value that can be nudged or opened
    struct Row { std::string name, value; std::function<void(int)> nudge; std::function<void()> open; };
    std::unique_ptr<pksm::PKX> pk; Place pkAt{}; bool pkChanged = false, pkNew = false; int tab = 0, row = 0;
    std::vector<Row> rows();
    std::vector<Row> mainRows(), statRows(), moveRows(), miscRows(), metRows(), moreRows(), settingRows(), toolRows();
    std::vector<Row> screenRows() { return screen == Settings ? settingRows() : screen == Tools ? toolRows() : rows(); }
    void batchMenu();
    void ribbons();
    void markings(int at = 0);
    void contest(int at = 0);
    int hexAt = 0;
    void pressHex(uint32_t);
    void drawHex();
    void drawTools();
    std::vector<std::pair<int, std::string>> events; std::string eventsFor;
    void openEvents();
    // scripts: see script_host.hpp
    void openScripts();
    void runScript(const std::string& file, const std::string& name);
    void pump(bool wait = false); // passes a running script's questions to the screen, and the answers back
    std::string scriptName; std::optional<Session::Snapshot> before; bool asked = false; int scriptAt = 0;
    void takeEvent(int);
    void keep();
    void leaveEditor();
    void drawEditor();
    void drawRows(const std::vector<Row>&, Rect);
    void pressRows(const std::vector<Row>&, uint32_t);
    int pouch = 0, line = 0; std::vector<Session::Pouch> pouches; std::vector<Session::Line> lines;
    void loadPouch(int p);
    void pressBag(uint32_t);
    void drawBag();
    void addItem();
    void countItem();
    void bump(int d);
    void drawSettings();

    // ---- saves kept anywhere on the SD card: see finder.cpp
    void findSaves();
    void addSave(const std::string& path);
    void removeSave();
    void browse(const std::string& dir, const std::string& at = "", bool all = false);
    void search(const std::string& from);

    void openSave()
    {
        filters.clear(); group.clear(); corner.reset();
        if (saves.empty()) return;
        if (auto e = s.open(saves[pick]); !e.empty()) { message = e; return; }
        box[0] = 0; box[1] = s.view->currentBox; slot = 0; side = 1; menu = 0; held.reset(); pouch = line = 0; pouches.clear();
        if (s.editable()) { pouches = s.pouches(); }
        loadBoxes(); screen = Menu;
        if (!s.bank.usable()) message = s.bank.error;
    }
    void saveNow(std::function<void()> then = {})
    {
        if (!s.dirty()) { say("There's nothing to save yet."); return; }
        note.clear(); work("Saving. Keep the console on.", [this, then] {
            std::string b; const bool game = s.changed; const std::string e = s.save(b); loadBoxes();
            if (!e.empty()) { message = e; return; }
            if (then) then();
            message = game ? "Saved and checked. A backup of the save from before is in your backups." : "Your bank is saved.";
        });
    }
    void askSave(std::function<void()> then = {})
    {
        if (!s.dirty()) { say("There's nothing to save yet."); return; }
        choose(s.changed ? "Save your changes to " + s.view->game + "?" : "Save your bank?", {{0, "Cancel"}, {1, s.changed ? "Back up, then save" : "Save the bank"}}, 1, [this, then](int i) { if (i) saveNow(then); });
    }
    // closes PKSM and starts the game this save belongs to
    uint64_t startGame = 0;
    bool canPlay() const { return !saves.empty() && saves[pick].app && platform::canStartGame(); }
    void play()
    {
        if (!canPlay()) return; const std::string n = saves[pick].title; auto go = [this] { message.clear(); startGame = saves[pick].app; quit = true; };
        if (!s.dirty()) { choose("Close PKSM and start " + n + "?", {{0, "Stay here"}, {1, "Start the game"}}, 1, [go](int i) { if (i) go(); }); return; }
        choose("Start " + n + "? You have unsaved changes", {{0, "Stay here"}, {1, "Save them, then start the game"}, {2, "Start without saving"}}, 1, [this, go](int i) { if (i == 1) saveNow(go); if (i == 2) go(); });
    }
    void leaveSave()
    {
        auto out = [this] { s.close(); held.reset(); screen = Picker; };
        if (!s.dirty()) { out(); return; }
        choose("You have unsaved changes", {{0, "Stay here"}, {1, "Save them, then close"}, {2, "Close without saving"}}, 0, [this, out](int i) { if (i == 1) saveNow(out); if (i == 2) out(); });
    }
    std::string scriptBusy();
    void openScreen(int m)
    {
        menu = m;
        if (m == 0 || m == 1) { editing = m == 1; held.reset(); screen = Storage; loadBoxes(); }
        else if (m != 5 && !s.editable()) message = s.locked();
        else if (m == 2) openEvents();
        else if (m == 3) { row = 0; screen = Tools; }
        else if (m == 4) { loadPouch(pouch); screen = Bag; }
        else { row = 0; screen = Settings; }
    }

    // ---- input
    bool scriptIdle(); // a script is busy and has asked nothing
    void stopScript();
    void press(uint32_t b) { try { handle(b); } catch (const std::exception& e) { message = std::string("Something went wrong and that step was skipped. ") + e.what(); } }
    void handle(uint32_t b)
    {
        if (later) return;
        if (downloading()) { if (b & BtnB) stopDownload(); return; }
        if (scriptIdle()) { if (b & BtnB) stopScript(); return; }
        if (!message.empty()) { if (b & (BtnA | BtnB)) message.clear(); return; }
        if (typing) return;
        if (report)
        {
            report->at += ((b & BtnDown ? 1 : 0) - (b & BtnUp ? 1 : 0)) + ((b & (BtnR | BtnRight) ? 1 : 0) - (b & (BtnL | BtnLeft) ? 1 : 0)) * 13;
            report->at = std::clamp<int>(report->at, 0, std::max<int>(0, int(report->lines.size()) - 13));
            if ((b & BtnA) && report->go) { auto go = std::move(report->go); report.reset(); go(); }
            else if (b & (BtnA | BtnB)) { auto back = std::move(report->back); report.reset(); if (back) back(); }
            return;
        }
        if (list) { pressList(b); return; }
        const int dx = (b & BtnRight ? 1 : 0) - (b & BtnLeft ? 1 : 0), dy = (b & BtnDown ? 1 : 0) - (b & BtnUp ? 1 : 0);
        if (screen == Picker)
        {
            const int n = saves.size();
            if (n && (dx || dy)) { int t = pick + dx + dy * 4; if (t >= 0 && t < n) pick = t; }
            if (b & BtnA) openSave();
            else if (b & BtnY) browse(platform::card());
            else if (b & BtnX) removeSave();
            if (b & BtnPlus) quit = true;
        }
        else if (screen == Menu)
        {
            int c = std::clamp(menu % 2 + dx, 0, 1), r = std::clamp(menu / 2 + dy, 0, 2); menu = r * 2 + c;
            if (b & BtnA) openScreen(menu);
            else if (b & BtnX) askSave();
            else if (b & BtnY) play();
            else if (b & BtnB) leaveSave();
        }
        else if (screen == Storage)
        {
            int c = side * 6 + slot % 6 + dx, r = slot / 6 + dy;
            if (corner) c = std::clamp(c, side * 6, side * 6 + 5); // a block stays inside one box
            c = (c + 12) % 12; r = (r + 5) % 5; side = c / 6; slot = r * 6 + c % 6;
            if (corner || !group.empty())
            {
                if (!corner && (b & (BtnL | BtnR))) turn(side, b & BtnR ? 1 : -1);
                if (b & BtnA) { if (corner) startGroup(); else dropGroup(); }
                if ((b & BtnX) && corner) { copying = true; startGroup(); }
                else if ((b & BtnY) && corner) blockMenu();
                if (b & BtnB) { corner.reset(); group.clear(); }
                return;
            }
            if (b & BtnL) turn(side, -1);
            if (b & BtnR) turn(side, 1);
            if ((b & BtnZL) && !held) { startGroup(); return; }
            if (b & BtnZR) { filterMenu(); return; }
            if (b & BtnA) pressSlot();
            else if (b & BtnY) edit();
            else if (b & BtnX) actions();
            else if (b & BtnB) { if (held) held.reset(); else screen = Menu; }
        }
        else if (screen == Editor)
        {
            if (b & (BtnL | BtnR)) { tab = (tab + (b & BtnR ? 1 : 5)) % 6; row = 0; }
            else if (b & BtnX) keep();
            else if (b & BtnY) checkOne(*pk);
            else if (b & BtnB) leaveEditor();
            else pressRows(rows(), b);
        }
        else if (screen == Bag) pressBag(b);
        else if (screen == Hex) pressHex(b);
        else if (b & BtnB) screen = Menu;
        else pressRows(screenRows(), b);
    }
    void tap(float x, float y)
    {
        if (later || typing) return;
        if (!message.empty()) { message.clear(); return; }
        try { for (int i = int(hits.size()) - 1; i >= 0; i--) if (hits[i].r.has(x, y)) { auto f = hits[i].go; f(); return; } }
        catch (const std::exception& e) { message = std::string("Something went wrong and that step was skipped. ") + e.what(); }
    }

    // ---- shared pieces
    void hints(std::vector<std::pair<std::string, std::string>> h, bool dark)
    {
        float w = -30; for (auto& [k, t] : h) w += (k == "LR" ? 60 : k[0] == 'Z' ? 38 : 28) + 6 + g.width(t, 17, false) + 30;
        float x = 640 - w / 2;
        for (auto& [k, t] : h)
        {
            const float from = x;
            if (k[0] == 'Z') { g.round({x, 678, 38, 28}, 14, dark ? WHITE : NAVY); g.text(k, x + 19, 692, 14, dark ? NAVY : WHITE, Center, true); x += 42; }
            else for (char c : k) { g.round({x, 678, 28, 28}, 14, dark ? WHITE : NAVY); g.text(std::string(1, c), x + 14, 692, 15, dark ? NAVY : WHITE, Center, true); x += 32; }
            x += 2 + g.text(t, x + 2, 692, 17, dark ? WHITE : BLACK) + 30;
            const uint32_t b = k == "A" ? BtnA : k == "B" ? BtnB : k == "X" ? BtnX : k == "Y" ? BtnY : k == "+" ? BtnPlus : k == "ZL" ? BtnZL : k == "ZR" ? BtnZR : 0;
            if (b) hit({from - 6, 664, x - from - 18, 56}, [this, b] { press(b); });
        }
    }
    void backdrop(Col tl, Col tr, Col bl, Col br, Col arc, Col shade)
    {
        g.quad({0, 0, 1280, 720}, tl, tr, bl, br);
        Col ln = hex(0xffffff, 60);
        for (int j = -2; j < 24; j++) for (int i = -4; i < 32; i++)
        {
            auto p = [&](float a, float b) { float x = i * 44 + a, y = j * 38 + b + 200; return SDL_FPoint{x * .978f + y * .208f - 40, y * .978f - x * .208f}; };
            auto a = p(0, 38), b = p(22, 0), c = p(44, 38), d = p(0, 0), e = p(44, 0);
            if (std::max(a.y, c.y) < 40 || std::min(b.y, e.y) > 690) continue;
            g.line(a.x, a.y, b.x, b.y, 1.2f, ln); g.line(b.x, b.y, c.x, c.y, 1.2f, ln); g.line(d.x, d.y, e.x, e.y, 1.2f, ln);
        }
        auto curve = [](float x) { float t = x / 1280; return 80 * t * (1 - t); };
        const int N = 64;
        for (int k = 0; k < 2; k++) for (int i = 0; i < N; i++)
        {
            float x0 = 1280.f * i / N, x1 = 1280.f * (i + 1) / N, o = k ? 0 : 5; Col c = k ? arc : shade;
            float a = 84 - curve(x0) + o, b = 84 - curve(x1) + o, A = 630 + curve(x0) - o, B = 630 + curve(x1) - o;
            column(x0, x1, 0, 0, a, b, c); column(x0, x1, A, B, 720, 720, c);
        }
    }
    void column(float x0, float x1, float t0, float t1, float b0, float b1, Col c) { g.strip(x0, x1, t0, t1, b0, b1, c); }
    void tag(const std::string& s, Col c)
    {
        float w = g.width(s, 20, true) + 60;
        g.round({1280 - w, 14, w + 10, 40}, 6, c); g.text(s, 1248, 34, 20, WHITE, Right, true);
    }
    void pill(Rect r, const std::string& t, bool gold, std::function<void()> f, bool on = true)
    {
        g.round({r.x, r.y + 3, r.w, r.h}, r.h / 2, hex(0x141946, 100)); g.round(r, r.h / 2, WHITE);
        g.round({r.x + 3, r.y + 3, r.w - 6, r.h - 6}, r.h / 2, gold ? hex(0xa87708) : hex(0x1c7fd0));
        g.round({r.x + 6, r.y + 6, r.w - 12, r.h - 12}, r.h / 2, gold ? hex(0xffe08a) : hex(0xe6fdff), gold ? GOLD : hex(0x9deefb));
        if (!on) g.round(r, r.h / 2, hex(0xdfe6dd, 170));
        g.text(t, r.x + r.w / 2, r.y + r.h / 2, 19, on ? BLACK : hex(0x4c584a), Center, true);
        hit(r, std::move(f));
    }
    static Col typeColour(const Mon& m)
    {
        static const std::map<std::string, uint32_t> c = {{"Normal", 0xc9c3b4}, {"Fighting", 0xd0603c}, {"Flying", 0x9db8ee}, {"Poison", 0xa565c0}, {"Ground", 0xd9b45c}, {"Rock", 0xbfa65a}, {"Bug", 0xa9bd38}, {"Ghost", 0x8273b5}, {"Steel", 0xb1bdc8}, {"Fire", 0xf08040}, {"Water", 0x5f9cec}, {"Grass", 0x76c266}, {"Electric", 0xf4cf3c}, {"Psychic", 0xf47fa3}, {"Ice", 0x8fdcdc}, {"Dragon", 0x7a74e6}, {"Dark", 0x8c7a6c}, {"Fairy", 0xf0a8d4}};
        if (!m.types.empty()) 
        {
            if (auto i = c.find(m.types[0]); i != c.end() && ::LANG == pksm::Language::ENG) return hex(i->second);
            for (int t = 0; t < 18; t++) if (pksm::Type(u8(t)).localize(::LANG) == m.types[0]) if (auto i = c.find(pksm::Type(u8(t)).localize(pksm::Language::ENG)); i != c.end()) return hex(i->second);
        }
        static const uint32_t f[] = {0x76c266, 0xf08040, 0x5f9cec, 0xf4cf3c, 0xb79ad8, 0xf0a8d4, 0x8fdcdc, 0xd9b45c};
        return hex(f[m.species % 8]);
    }
    // Picture names to try, best match first. The rules for forms and genders follow PKHeX's SpriteName.cs.
    static std::vector<std::string> pictures(const Mon& m, bool large)
    {
        if (m.egg) return {"egg"};
        static const int plain[] = {414, 664, 665, 744, 778, 854, 855, 892, 982, 1012, 1013}, byGender[] = {449, 450, 521, 592, 593, 668};
        auto in = [&](auto& list) { return std::find(std::begin(list), std::end(list), m.species) != std::end(list); };
        const int form = in(plain) ? 0 : m.form;
        const std::string id = std::to_string(m.species), sh = m.shiny ? "s" : "";
        std::vector<std::string> v;
        auto name = [&](int f) {
            std::string n = id;
            if (f || m.species == 869) n += "-" + std::to_string(f);
            if ((m.species == 25 && f == 8) || (m.species == 133 && f == 1)) n += "p";
            if (m.species == 869) n += "-0"; // Alcremie: the sweet on top isn't read yet
            return n + (m.gender == 1 && !f && in(byGender) ? "f" : "");
        };
        if (m.gender == 1 && !form && m.species != 869) v.push_back(id + "f" + sh); // where the female looks different
        v.push_back(name(form) + sh);
        if (m.shiny) v.push_back(name(form));
        if (form) { v.push_back(name(0) + sh); v.push_back(name(0)); }
        if (large) { const auto small = v; for (auto& n : v) n = "h" + n; v.insert(v.end(), small.begin(), small.end()); }
        return v;
    }
    // The Pokémon's picture, or a coloured disc with its first letters when there is no artwork.
    void token(const Mon& m, float cx, float cy, float s, bool large = false)
    {
        const Rect b = large ? Rect{cx - 80, cy - 78, 160, 156} : Rect{cx - 34, cy - 32, 68, 64};
        for (auto& n : pictures(m, large)) if (g.image(n, b, large ? 9 : 1.6f)) { if (m.shiny) star(b.x + b.w - (large ? 8 : 9), b.y + (large ? 16 : 11), large ? 14 : 8); return; }
        g.frame({cx - s / 2, cy - s / 2, s, s}, s * .42f, std::max(2.f, s / 26), hex(0x000000, 170), typeColour(m));
        std::string t; int n = 0;
        for (size_t i = 0; i < m.speciesName.size() && n < 3; n++) { size_t k = 1; while (i + k < m.speciesName.size() && (m.speciesName[i + k] & 0xC0) == 0x80) k++; t += m.speciesName.substr(i, k); i += k; }
        g.text(m.egg ? "Egg" : t, cx, cy, s * .32f, BLACK, Center, true);
        if (m.shiny) star(cx + s * .42f, cy - s * .4f, s * .17f);
    }
    void star(float x, float y, float r)
    {
        for (int i = 0; i < 5; i++) { float a = -1.5708f + i * 1.2566f; auto p = [&](float t, float q) { return SDL_FPoint{x + std::cos(t) * q, y + std::sin(t) * q}; }; g.poly({p(a, r), p(a + .6283f, r * .45f), {x, y}, p(a - .6283f, r * .45f)}, hex(0xd42a2a)); }
    }

    // ---- screens
    std::map<std::string, bool> covers; // by game: whether it has a picture
    bool cover(const SaveEntry& s, Rect r)
    {
        const std::string name = "cover " + s.title; auto it = covers.find(name);
        if (it == covers.end()) { std::vector<uint8_t> d; it = covers.emplace(name, platform::icon(s, d) && g.add(name, d)).first; }
        return it->second && g.image(name, r);
    }
    void drawPicker()
    {
        g.rect({0, 0, 1280, 720}, NAVY); g.rect({0, 0, 1280, 68}, INDIGO); g.rect({0, 652, 1280, 68}, INDIGO);
        g.text("Choose a save to open", 32, 34, 28, WHITE, Left, true); g.text("PKSM-NX " VERSION, 1248, 34, 17, PALE, Right);
        g.round({32, 92, 760, 536}, 10, INDIGO); g.round({816, 92, 432, 536}, 10, INDIGO);
        g.text("Saves found", 52, 126, 20, WHITE, Left, true);
        if (saves.empty()) { g.text("No supported saves found.", 412, 340, 22, WHITE, Center, true); g.text("Start a game once so it has a save, or press Y to find one on the SD card.", 412, 376, 17, hex(0xbbd0fe), Center); }
        const int page = pick / 8, from = page * 8;
        for (int i = from; i < std::min<int>(saves.size(), from + 8); i++)
        {
            int k = i - from; Rect r{52.f + k % 4 * 184, 154.f + k / 4 * 232, 168, 216};
            g.frame(r, 10, 4, i == pick ? hex(0x8fecfb) : NAVY, NAVY);
            static const uint32_t pal[] = {0x1d7fb8, 0xb3205e, 0x3f6d86, 0xb9301f, 0x6a35a5, 0x1f7a4d, 0xa8662e, 0x2b4fa3};
            uint32_t h = 7; for (char c : saves[i].title) h = h * 31 + uint8_t(c);
            if (const Rect c{r.x + 12, r.y + 12, 144, 144}; !cover(saves[i], c)) { g.round(c, 6, hex(pal[h % 8])); g.text(saves[i].title.substr(0, 1), r.x + 84, r.y + 84, 60, WHITE, Center, true); }
            g.text(saves[i].title, r.x + 84, r.y + 174, 16, WHITE, Center, true, 148);
            g.text(saves[i].locked ? "In use or locked" : saves[i].user, r.x + 84, r.y + 198, 15, saves[i].locked ? hex(0xffd27a) : hex(0xbbd0fe), Center, false, 148);
            hit(r, [this, i] { if (pick == i) openSave(); else pick = i; });
        }
        if (saves.size() > 8) g.text("Page " + std::to_string(page + 1) + " of " + std::to_string((saves.size() + 7) / 8), 772, 126, 17, WHITE, Right);
        if (!saves.empty())
        {
            auto& s = saves[pick];
            g.text(s.title, 836, 140, 24, WHITE, Left, true, 392); g.text(s.added ? s.path.substr(s.path.find('/') + 1) : "User: " + s.user, 836, 174, 17, hex(0xbbd0fe), Left, false, 392);
            g.round({836, 204, 392, 150}, 8, hex(0x1b257d));
            g.text("Opening a save is safe", 856, 232, 18, WHITE, Left, true);
            const char* t[] = {"Nothing is written until you choose", "Save. PKSM backs the save up first,", "then checks what it wrote."};
            for (int i = 0; i < 3; i++) g.text(t[i], 856, 264 + i * 26, 16, WHITE);
            cover(s, {948, 368, 168, 168});
            pill({836, 556, 392, 52}, "Load", true, [this] { openSave(); });
        }
        if (!saves.empty() && saves[pick].added) hints({{"A", "Load"}, {"Y", "Find a save"}, {"X", "Take off"}, {"+", "Exit"}}, true);
        else hints({{"A", "Load"}, {"Y", "Find a save"}, {"+", "Exit"}}, true);
    }
    void icon(int i, float x, float y)
    {
        Col c = hex(0xc5cae9); auto L = [&](float a, float b, float d, float e) { g.line(x + a, y + b, x + d, y + e, 4, c); };
        if (i == 0) { L(0, 14, 26, 2); L(26, 2, 52, 14); L(0, 14, 26, 26); L(26, 26, 52, 14); L(0, 14, 0, 40); L(52, 14, 52, 40); L(26, 26, 26, 52); L(0, 40, 26, 52); L(52, 40, 26, 52); }
        else if (i == 1) { L(4, 8, 28, 8); L(4, 8, 4, 48); L(4, 48, 44, 48); L(44, 48, 44, 28); L(18, 36, 22, 24); L(22, 24, 44, 2); L(44, 2, 52, 10); L(52, 10, 30, 32); L(30, 32, 18, 36); }
        else if (i == 2) { L(2, 16, 50, 16); L(2, 16, 2, 26); L(50, 16, 50, 26); L(2, 26, 50, 26); L(6, 26, 6, 50); L(46, 26, 46, 50); L(6, 50, 46, 50); L(26, 16, 26, 50); L(26, 16, 14, 4); L(26, 16, 38, 4); }
        else if (i == 3) { L(8, 2, 34, 2); L(34, 2, 46, 14); L(46, 14, 46, 52); L(8, 2, 8, 52); L(8, 52, 46, 52); L(22, 24, 16, 32); L(16, 32, 22, 40); L(32, 24, 38, 32); L(38, 32, 32, 40); }
        else if (i == 4) { L(6, 18, 48, 18); L(6, 18, 6, 50); L(48, 18, 48, 50); L(6, 50, 48, 50); L(16, 18, 16, 6); L(16, 6, 38, 6); L(38, 6, 38, 18); L(6, 32, 48, 32); }
        else { for (int k = 0; k < 8; k++) { float a = k * .7854f; L(26 + std::cos(a) * 17, 26 + std::sin(a) * 17, 26 + std::cos(a) * 26, 26 + std::sin(a) * 26); } g.frame({x + 9, y + 9, 34, 34}, 17, 4, c, INDIGO); g.round({x + 21, y + 21, 10, 10}, 5, c); }
    }
    void drawMenu()
    {
        backdrop(hex(0x9ebae9), hex(0x8babdd), hex(0x8babdd), hex(0x6f97cf), hex(0xeefcff), hex(0x33496f, 90));
        g.text("PKSM-NX", 32, 34, 28, BLACK, Left, true); tag(!s.view->core() ? "View only" : s.old() && !s.dirty() ? "Look and copy" : s.dirty() ? "Unsaved changes" : "No changes", s.dirty() ? MAROON : hex(0x0f3050));
        g.round({32, 103, 420, 484}, 10, hex(0x141946, 77)); g.round({32, 100, 420, 484}, 10, hex(0xf0faff, 220));
        g.text(s.view->game, 56, 136, 24, BLACK, Left, true, 372); g.text(saves[pick].user, 56, 168, 17, BLACK, Left, false, 372);
        char id[24]; snprintf(id, sizeof id, "%06u", unsigned(s.view->tid));
        auto n = [](int v) { return v < 0 ? std::string("Not read yet") : std::to_string(v); };
        std::pair<const char*, std::string> rows[] = {{"Generation", s.view->generation}, {"Trainer Name", s.view->trainer}, {"Trainer ID", id}, {"Badges", n(s.view->badges)}, {"Money", std::to_string(s.view->money)}, {"Hours played", n(s.view->hours)}, {"Dex seen / caught", s.view->dexSeen < 0 ? "Not read yet" : n(s.view->dexSeen) + " / " + n(s.view->dexCaught)}};
        for (int i = 0; i < 7; i++) { float y = 198 + i * 54; if (i % 2 == 0) g.rect({32, y, 420, 54}, hex(0x5d86c1, 64)); g.text(rows[i].first, 56, y + 27, 19, BLACK); g.text(rows[i].second, 428, y + 27, 19, BLACK, Right, true, 200); }
        const char* names[] = {"Storage", "Editor", "Events", "Tools", "Bag", "Settings"};
        for (int i = 0; i < 6; i++)
        {
            Rect r{476.f + i % 2 * 394, 100.f + i / 2 * 150, 378, 134};
            if (i == menu) g.round({r.x - 5, r.y - 5, r.w + 10, r.h + 14}, 12, WHITE);
            g.round({r.x, r.y + 4, r.w, r.h}, 8, hex(0x0f1659, 150)); g.round(r, 8, NAVY); g.round({r.x + 10, r.y, r.w - 10, r.h}, 8, INDIGO); g.rect({r.x + 10, r.y, 8, r.h}, INDIGO);
            const bool soon = false; icon(i, r.x + 44, r.y + 41); g.text(names[i], r.x + 126, r.y + (soon ? 52 : 67), 26, WHITE, Left, true);
            if (soon) g.text("Not built yet", r.x + 126, r.y + 88, 16, hex(0xc5cae9));
            hit(r, [this, i] { openScreen(i); });
        }
        pill({476, 552, 772, 52}, "Save changes", true, [this] { askSave(); }, s.dirty());
        if (canPlay()) hints({{"A", "Select"}, {"X", "Save changes"}, {"Y", "Play"}, {"B", "Back"}}, false); else hints({{"A", "Select"}, {"X", "Save changes"}, {"B", "Back"}}, false);
    }
    void boxBar(float x, const std::string& name, int k0)
    {
        g.rect({x, 95, 456, 48}, hex(0x144614, 100)); g.quad({x, 92, 456, 48}, hex(0xddd6cd), hex(0xddd6cd), WHITE, WHITE);
        for (int k = 0; k < 2; k++) { Rect r{x + k * 404, 92, 52, 48}; g.rect(r, GOLD); g.text(k ? "R" : "L", r.x + 26, 116, 20, BLACK, Center, true); hit(r, [this, k, k0] { turn(k0, k ? 1 : -1); }); }
        g.text(name, x + 228, 116, 22, BLACK, Center, true, 330);
        g.frame({x, 152, 456, 360}, 8, 2, WHITE, hex(0xa9e2a3));
    }
    void drawStorage()
    {
        backdrop(hex(0xa1e99e), hex(0x7dd177), hex(0x90dd8b), hex(0x65c15d), hex(0xf3ffe9), hex(0x3f7a3a, 90));
        g.text("Storage", 32, 34, 28, BLACK, Left, true); if (!filters.empty()) { const std::string t = filters.size() == 1 ? "Showing: " + std::string(filters[0].invert ? "not " : "") + filters[0].name : std::to_string(filters.size()) + " filters on"; const float w = g.width(t, 17, true) + 32; g.round({176, 18, w, 32}, 16, MAROON); g.text(t, 192, 34, 17, WHITE, Left, true); } tag(s.view->game, MAROON);
        boxBar(32, boxName(0, box[0]), 0); boxBar(792, boxName(1, box[1]), 1);
        for (int k = 0; k < 2; k++) for (int i = 0; i < 30; i++)
        {
            Rect r{32.f + k * 760 + i % 6 * 76, 152.f + i / 6 * 72, 76, 72};
            const bool lifted = held && *held == Place{k == 0, box[k], i};
            if (k == side && i == slot) g.round(r, 8, hex(0xffffff, 200));
            else if (lifted) g.round(r, 8, hex(0xf3c243, 170));
            const bool taken = std::find(group.begin(), group.end(), Place{k == 0, box[k], i}) != group.end();
            if (inBlock(k, i)) g.round(r, 8, hex(0x8fecfb, 190)); else if (taken) g.round(r, 8, hex(0xf3c243, 170));
            if (k && box[1] == s.partyBox() && i >= 6) continue;
            if (!mons[k][i].empty && !((lifted || taken) && !copying)) { token(mons[k][i], r.x + 38, r.y + 36, 54); if (faint[k][i]) g.round(r, 8, hex(0xa9e2a3, 205)); if (k && s.inParty({false, box[1], i})) { g.round({r.x + 50, r.y + 4, 22, 22}, 11, MAROON); g.text("P", r.x + 61, r.y + 15, 14, WHITE, Center, true); } }
            hit(r, [this, k, i] { if (corner && side != k) return; if (corner || !group.empty()) { side = k; slot = i; press(BtnA); return; } if (side == k && slot == i) pressSlot(); else { side = k; slot = i; if (held) pressSlot(); } });
        }
        if (!s.bank.usable()) { g.rect({32, 152, 456, 360}, hex(0xf3fdef, 230)); g.text("The bank file is damaged", 260, 320, 20, BLACK, Center, true); g.text("PKSM has left it untouched", 260, 350, 17, BLACK, Center); }
        float px = 32 + side * 760 + slot % 6 * 76 + 36, py = 152 + slot / 6 * 72 - 16 + std::sin(SDL_GetTicks() / 180.f) * 3;
        g.poly({{px, py + 42}, {px - 3, py + 11}, {px + 24, py - 1}, {px + 18, py + 22}}, WHITE); g.poly({{px + 2, py + 37}, {px, py + 13}, {px + 20, py + 3}, {px + 15, py + 20}}, hex(0xd42a2a));
        const Mon lift = held ? s.mon(*held) : Mon{};
        if (held) token(lift, px + 4, py + 40, 54);
        // details
        g.round({512, 95, 256, 420}, 10, hex(0x144614, 90)); g.round({512, 92, 256, 420}, 10, hex(0xf3fdef));
        const Mon& m = held ? lift : mons[side][slot];
        if (m.empty) g.text("Empty slot", 640, 300, 20, BLACK, Center, true);
        else
        {
            token(m, 640, 174, 136, true);
            g.image("ball" + std::to_string(m.ball), {522, 98, 34, 34});
            g.text(m.egg ? "Egg" : m.nickname, 528, 272, 21, BLACK, Left, true, 196);
            if (m.gender < 2) g.text(m.gender ? "♀" : "♂", 752, 272, 21, m.gender ? hex(0xb3205e) : hex(0x1d5fb8), Right, true);
            g.text("#" + std::to_string(m.species) + " " + m.speciesName, 528, 298, 16, BLACK, Left, false, 160); g.text("Lv. " + std::to_string(m.level), 752, 298, 16, BLACK, Right);
            for (size_t i = 0; i < m.types.size(); i++) { Rect r{528.f + i * 116, 314, m.types.size() == 1 ? 224.f : 108.f, 24}; Mon t; t.types = {m.types[i]}; g.round(r, 5, typeColour(t)); g.text(m.types[i], r.x + r.w / 2, r.y + 12, 15, BLACK, Center, true); }
            auto dash = [&](float y) { for (float x = 528; x < 752; x += 12) g.rect({x, y, 7, 2}, hex(0x4a8a44)); };
            char id[24]; snprintf(id, sizeof id, "ID %06u", unsigned(m.tid));
            dash(350); g.text(m.ot, 528, 374, 17, BLACK, Left, false, 116); g.text(id, 752, 374, 17, BLACK, Right); g.text("Nature", 528, 400, 17, BLACK); g.text(m.nature, 752, 400, 17, BLACK, Right); dash(420);
            const char* k[] = {"HP", "Atk", "Def", "SpA", "SpD", "Spe"};
            for (int i = 0; i < 6; i++) { float x = 547 + i * 37.3f; g.text(k[i], x, 446, 13, BLACK, Center); g.text(std::to_string(m.ivs[i]), x, 472, 17, BLACK, Center, true); }
        }
        if (!group.empty())
        {
            for (auto& p : group) { const int c = side * 6 + slot % 6 + p.slot % 6 - groupX, r = slot / 6 + p.slot / 6 - groupY; if (c < side * 6 || c > side * 6 + 5 || r > 4) continue; const Mon m = s.mon(p); if (!m.empty) token(m, 32 + side * 760 + c % 6 * 76 + 42, 152 + r * 72 + 26, 50); }
            const std::string t = std::to_string(group.size()) + (copying ? " to copy" : " in hand"); g.round({px + 26, py - 20, g.width(t, 15, true) + 20, 26}, 13, MAROON); g.text(t, px + 36, py - 7, 15, WHITE, Left, true);
        }
        const bool on = !m.empty;
        std::pair<const char*, std::function<void()>> b[] = {{on ? "Edit" : "New Pokémon", [this] { edit(); }}, {held ? "Put back" : "Move", [this] { if (held) held.reset(); else { editing = false; pressSlot(); } }}, {"Copy", [this] { startCopy(); }}, {"More", [this] { actions(); }}, {"Save changes", [this] { askSave(); }}};
        for (int i = 0; i < 5; i++) pill({32.f + i * 246, 536, 232, 56}, b[i].first, i == 4, b[i].second, i == 4 ? s.dirty() : i == 3 || (i == 0 && !held) || on);
        if (corner) hints({{"A", "Pick these up"}, {"X", "Copy these"}, {"Y", "Release or save to files"}, {"B", "Cancel"}}, false);
        else if (!group.empty()) hints({{"A", "Put them here"}, {"LR", "Change box"}, {"B", "Cancel"}}, false);
        else if (held) hints({{"A", copying ? "Put the copy here" : "Put it here"}, {"LR", "Change box"}, {"B", "Cancel"}}, false);
        else if (editing) hints({{"A", on ? "Edit" : "New Pokémon"}, {"X", "More"}, {"ZL", "Several"}, {"ZR", "Filter"}, {"LR", "Change box"}, {"B", "Back"}}, false);
        else if (!on) hints({{"A", "New Pokémon"}, {"X", "More"}, {"ZL", "Several"}, {"ZR", "Filter"}, {"LR", "Change box"}, {"B", "Back"}}, false);
        else hints({{"A", "Move"}, {"Y", "Edit"}, {"X", "More"}, {"ZL", "Several"}, {"ZR", "Filter"}, {"LR", "Change box"}, {"B", "Back"}}, false);
    }
    std::vector<std::string> wrap(const std::string& t, float size, bool bold, float w)
    {
        std::vector<std::string> v; std::stringstream in(t); std::string word, l;
        while (in >> word) { const std::string n = l.empty() ? word : l + " " + word; if (!l.empty() && g.width(n, size, bold) > w) { v.push_back(l); l = word; } else l = n; }
        if (!l.empty()) v.push_back(l);
        return v;
    }
    void draw()
    {
        hits.clear(); g.begin(); if (downloading()) { drawDownload(); return; }
        switch (screen) { case Picker: drawPicker(); break; case Menu: drawMenu(); break; case Storage: drawStorage(); break; case Editor: drawEditor(); break; case Bag: drawBag(); break; case Tools: drawTools(); break; case Hex: drawHex(); break; default: drawSettings(); }
        if (!note.empty() && SDL_GetTicks() < noteUntil) { const float w = g.width(note, 18, true) + 56, y = screen == Editor ? 12 : 606; g.round({640 - w / 2, y, w, 44}, 22, NAVY); g.text(note, 640, y + 22, 18, WHITE, Center, true); }
        if (list) { hits.clear(); drawList(); }
        if (report) { hits.clear(); drawReport(); }
        const std::string t = later ? busy : scriptIdle() ? scriptBusy() : typing ? typing->title : message;
        if (!t.empty())
        {
            auto l = wrap(t, 20, true, 680); const float h = 96 + l.size() * 30, y = 360 - h / 2; hits.clear();
            g.rect({0, 0, 1280, 720}, hex(0, 190)); g.frame({260, y, 760, h}, 14, 4, WHITE, INDIGO);
            for (size_t i = 0; i < l.size(); i++) g.text(l[i], 640, y + 44 + i * 30, 20, WHITE, Center, true);
            if (typing) { g.round({300, y + h - 54, 680, 38}, 6, NAVY); g.text(typing->text + "|", 316, y + h - 35, 20, WHITE); }
            else if (scriptIdle()) g.text("Press B to stop it", 640, y + h - 32, 17, PALE, Center);
            else if (!later) g.text("Press A or tap to continue", 640, y + h - 32, 17, PALE, Center);
        }
    }
};

