// The list picker, typing, storage actions, the editor, the bag and settings.
#include "app.hpp"
#include "builtin.hpp"
#include "details.hpp"
#include "pictures.hpp"
#include "updates.hpp"
#include "script_host.hpp"
#include "pkx/PB7.hpp"
#include "pkx/PK3.hpp"
#include "pkx/PK8.hpp"
#include "pkx/PK9.hpp"
#include "utils/DateTime.hpp"
#include <cstring>
#include <ctime>

using namespace pksm;
static std::string num(int64_t v) { return std::to_string(v); }

// ---- list
static std::string lower(std::string s) { for (auto& c : s) c = tolower((unsigned char)c); return s; }
void App::filterList()
{
    auto& l = *list; l.shown.clear(); const std::string f = lower(l.find);
    for (size_t i = 0; i < l.all.size(); i++) if (f.empty() || lower(l.all[i].second).find(f) != std::string::npos) l.shown.push_back(i);
    l.at = 0;
}
void App::choose(std::string title, std::vector<std::pair<int, std::string>> o, int now, std::function<void(int)> done)
{
    list = List{std::move(title), std::move(o), std::move(done), "", {}, 0, false}; list->big = list->all.size() > 10; filterList();
    for (size_t i = 0; i < list->all.size(); i++) if (list->all[i].first == now) { list->at = i; break; }
}
void App::pressList(uint32_t b)
{
    auto& l = *list; const int n = l.shown.size();
    int d = (b & BtnDown ? 1 : 0) - (b & BtnUp ? 1 : 0);
    if (l.big) d += ((b & BtnRight ? 1 : 0) - (b & BtnLeft ? 1 : 0)) * 11 + ((b & BtnR ? 1 : 0) - (b & BtnL ? 1 : 0)) * (l.wide ? 11 : 22);
    if (d && n) l.at = std::abs(d) == 1 ? (l.at + d + n) % n : std::clamp(l.at + d, 0, n - 1);
    if (b & BtnB) { auto back = std::move(l.back); list.reset(); if (back) back(); }
    else if ((b & BtnY) && l.big) ask("Search: " + l.title, l.find, 24, false, [this](std::string t) { if (list) { list->find = t; filterList(); } });
    else if ((b & BtnA) && n) { auto done = std::move(l.done); const int v = l.all[l.shown[l.at]].first; list.reset(); done(v); }
}
void App::drawList()
{
    auto& l = *list; g.rect({0, 0, 1280, 720}, hex(0, 190)); g.rect({0, 652, 1280, 68}, NAVY); const int n = l.shown.size();
    const float w = l.big ? 1000 : 640, rh = l.big ? 44 : 52, h = l.big ? 590 : 92 + n * rh, x = 640 - w / 2, y = l.big ? 60 : 345 - h / 2;
    g.frame({x, y, w, h}, 14, 4, WHITE, INDIGO);
    g.text(l.title, x + 32, y + 40, 23, WHITE, Left, true, l.big ? w - 330 : w - 64);
    if (l.big) g.text(n ? num(l.at + 1) + " of " + num(n) : "", x + w - 32, y + 40, 17, PALE, Right);
    if (!n) g.text("Nothing matches \"" + l.find + "\"", 640, y + 280, 20, WHITE, Center);
    const bool two = l.big && !l.wide; const int per = two ? 22 : l.big ? 11 : 10, from = l.at / per * per;
    for (int i = from; i < std::min(n, from + per); i++)
    {
        const int k = i - from; const float cw = two ? (w - 56) / 2 : w - (l.big ? 48 : 40); Rect r{x + (l.big ? 24 : 20) + (k / 11 && two ? cw + 8 : 0), y + 72 + (two ? k % 11 : k) * rh, cw, rh - 4};
        if (i == l.at) g.round(r, 8, hex(0x8fecfb));
        g.text(l.all[l.shown[i]].second, r.x + 16, r.y + r.h / 2, 19, i == l.at ? BLACK : WHITE, Left, i == l.at, r.w - 32);
        hit(r, [this, i] { if (list) { list->at = i; pressList(BtnA); } });
    }
    if (l.big) hints({{"A", "Choose"}, {"Y", "Search"}, {"LR", "Page"}, {"B", l.no}}, true); else hints({{"A", "Choose"}, {"B", l.no}}, true);
}

// ---- typing
void App::ask(const std::string& title, const std::string& now, int max, bool numbers, std::function<void(std::string)> done)
{
    if (!typed.empty()) { auto t = typed.front(); typed.pop_front(); done(t); return; }
#ifdef __SWITCH__
    std::string t = now; if (platform::askText(title, t, max, numbers)) done(t);
#else
    typing = Typing{title, now, max, numbers, std::move(done)};
#endif
}
void App::askNumber(const std::string& title, int64_t now, int64_t max, std::function<void(int64_t)> done)
{
    ask(title + " (0 to " + num(max) + ")", num(now), num(max).size(), true, [max, done](std::string t) { if (!t.empty() && t.find_first_not_of("0123456789") == std::string::npos && t.size() < 12) done(std::min<int64_t>(max, std::stoll(t))); });
}

// ---- storage
void App::pressSlot()
{
    if (held)
    {
        const Place to = here(), from = *held;
        if (from == to) { held.reset(); return; }
        if (!to.bank && s.wouldConvert(from, to))
        {
            choose("This one is from " + s.gameName(from) + ". Convert it?", {{0, "Cancel"}, {1, copying ? "Convert and put the copy here" : "Convert it for good"}}, 0, [this, from, to](int i) {
                if (!i) return; const std::string e = copying ? s.copy(from, to, true) : s.move(from, to, true); if (e.empty()) { held.reset(); say("Converted. Moves, items and abilities this game doesn't have were left behind."); } show(e); });
            return;
        }
        const std::string e = blocked().empty() ? copying ? s.copy(from, to) : s.move(from, to) : blocked();
        if (e.empty()) held.reset(); // when refused, it stays in hand so another slot can be tried
        show(e); return;
    }
    if (mons[side][slot].empty) { create(); return; }
    if (editing) { edit(); return; }
    if (auto e = side && !s.editable() ? s.locked() + (s.old() ? " Use Copy instead." : "") : ""; !e.empty()) { message = e; return; }
    held = here(); copying = false;
}
void App::startCopy()
{
    if (held || mons[side][slot].empty) return;
    if (auto e = blocked(); !e.empty()) { message = e; return; }
    held = here(); copying = true;
}
void App::actions()
{
    if (held) return;
    const Mon m = mons[side][slot]; const Place at = here(); std::vector<std::pair<int, std::string>> o;
    if (m.empty) o.push_back({10, "New Pokémon"});
    if (!m.empty) { o.push_back({1, "Copy"}); o.push_back({2, "Release"}); o.push_back({7, "Check legality"}); o.push_back({9, "Make legal"}); o.push_back({3, "Save to a file on the SD card"}); }
    o.push_back({11, "Select several"}); o.push_back({13, "Search every box"}); o.push_back({12, "Box tools"});
    choose(m.empty ? "Empty slot" : m.egg ? "Egg" : m.nickname, o, 0, [this, at, m](int i) {
        if (i == 11) { startGroup(); return; }
        if (i == 12) { boxTools(); return; }
        if (i == 13) { offerFind(); return; }
        if (auto e = blocked(); !e.empty()) { message = e; return; }
        if (i == 7) if (auto p = s.get(at)) checkOne(*p);
        if (i == 10) create();
        if (i == 9) { edit(); if (screen == Editor) makeLegal(); }
        if (i == 1) startCopy();
        if (i == 2) sure("Release " + (m.egg ? std::string("this egg") : m.nickname) + "?", "Release", [this, at] { show(s.release(at)); });
        if (i == 3) { std::string w; auto e = s.dump(at, w); message = e.empty() ? "Saved as " + w + " in PKSM's folder." : e; }
    });
}
static std::string languageName(int i) { static const char* n[] = {"None", "Japanese", "English", "French", "Italian", "German", "None", "Spanish", "Korean", "Chinese, simplified", "Chinese, traditional"}; return i >= 0 && i < 11 ? n[i] : "Other"; }
void App::boxTools()
{
    const bool party = side && box[1] == s.partyBox(); std::vector<std::pair<int, std::string>> o = {{4, "Go to a box"}, {1, "Filter"}, {2, "Sort"}, {8, "Check this whole box"}};
    if (!side && s.bank.usable()) o.push_back({3, "Name this bank box"});
    if (side && !party && s.editable() && s.boxNameLength()) o.push_back({3, "Name this box"});
    if (!party) { o.push_back({5, "Swap this bank box with this game box"}); o.push_back({6, "Release everything in this box"}); }
    o.push_back({7, "Banks"});
    choose("Box tools", o, 4, [this](int i) {
        if (i == 4) { std::vector<std::pair<int, std::string>> v; for (int k = 0; k < boxes(side); k++) v.push_back({k, boxName(side, k)}); choose("Go to a box", v, box[side], [this](int k) { box[side] = k; loadBoxes(); }); }
        if (i == 1) filterMenu();
        if (i == 7) banks();
        if (i == 8) checkBox();
        if (i == 3 && side) { ask("Name for this box", s.gameBoxName(box[1]), s.boxNameLength(), false, [this](std::string t) { show(s.renameBox(box[1], t)); }); return; }
        if (i == 3) ask("Name for this box", s.bank.boxName(box[0]), 20, false, [this](std::string t) { s.bank.boxName(box[0], t); });
        if (i == 2) sortMenu();
        if (i != 5 && i != 6) return;
        if (auto e = side || i == 5 ? s.locked() : ""; !e.empty()) { message = e; return; }
        if (i == 5) show(s.swapBoxes(box[0], box[1]));
        if (i == 6) sure("Release everything in " + boxName(side, box[side]) + "?", "Release them all", [this] { show(s.clearBox(side == 0, box[side])); });
    });
}
void App::sortMenu()
{
    std::vector<std::pair<int, std::string>> v; auto& n = Session::sortNames(); for (size_t i = 0; i < n.size(); i++) v.push_back({int(i), n[i]});
    choose("Sort by", v, 0, [this](int by) {
        choose("Sort by " + Session::sortNames()[by], {{0, "This box, lowest or A first"}, {1, "This box, highest or Z first"}, {2, side ? "Every game box, lowest or A first" : "The whole bank, lowest or A first"}, {3, side ? "Every game box, highest or Z first" : "The whole bank, highest or Z first"}}, 0, [this, by](int k) {
            work("Sorting.", [this, by, k] { show(s.sort(side == 0, k < 2 ? box[side] : -1, by, k % 2)); }); }); });
}
void App::startGroup()
{
    if (!corner) { if (side && box[1] == s.partyBox()) { message = "Party Pokémon have to be moved one at a time."; return; } corner = here(); copying = false; return; }
    if (side && !s.editable() && !copying) { message = s.locked(); corner.reset(); return; }
    group.clear(); groupX = std::min(corner->slot % 6, slot % 6); groupY = std::min(corner->slot / 6, slot / 6);
    for (int i = 0; i < 30; i++) if (inBlock(side, i)) group.push_back({side == 0, box[side], i});
    bool any = false; for (auto& p : group) any |= bool(s.get(p)); if (!any) group.clear();
    slot = groupY * 6 + groupX; corner.reset();
}
void App::dropGroup()
{
    std::vector<Place> from, to;
    for (auto& p : group)
    {
        const int c = slot % 6 + p.slot % 6 - groupX, r = slot / 6 + p.slot / 6 - groupY;
        if (c > 5 || r > 4) { if (s.get(p)) { say("They don't fit there."); return; } continue; }
        from.push_back(p); to.push_back({side == 0, box[side], r * 6 + c});
    }
    if (!to.empty() && to[0] == from[0] && !copying) { group.clear(); return; }
    for (size_t i = 0; i < from.size(); i++) if (s.wouldConvert(from[i], to[i])) { message = "Some of these are from another game. Move those one at a time, so you can choose whether to convert them."; return; }
    const std::string e = s.moveGroup(from, to, copying); if (e.empty()) group.clear(); show(e);
}
void App::banks()
{
    std::vector<std::pair<int, std::string>> o; auto names = Session::bankNames(); int now = -1;
    if (std::find(names.begin(), names.end(), s.bankName) == names.end()) names.push_back(s.bankName);
    for (size_t i = 0; i < names.size(); i++) { o.push_back({int(i), names[i] + (names[i] == s.bankName ? "  (open)" : "")}); if (names[i] == s.bankName) now = i; }
    o.push_back({1000, "New bank"}); o.push_back({1001, "Rename this bank"}); o.push_back({1002, "Change its number of boxes (" + num(s.bank.boxes()) + ")"}); o.push_back({1003, "Delete a bank"});
    auto fine = [](std::string t) { std::string v; for (char c : t) if (!strchr("/\\:*?\"<>|.", c)) v += c; while (!v.empty() && v.back() == ' ') v.pop_back(); return v; };
    choose("Banks", o, now, [=, this](int i) {
        if (i < 1000) { if (names[i] == s.bankName) return; auto e = s.openBank(names[i]); box[0] = 0; saveSettings(); show(e); }
        if (i == 1000) ask("Name for the new bank", "", 24, false, [=, this](std::string t) { t = fine(t); if (t.empty()) return; if (std::find(names.begin(), names.end(), t) != names.end()) { message = "There's already a bank with that name."; return; } auto e = s.openBank(t); if (e.empty()) { box[0] = 0; s.bank.changed = true; saveSettings(); say("It's written the next time you save."); } show(e); });
        if (i == 1001) ask("New name for this bank", s.bankName, 24, false, [=, this](std::string t) { t = fine(t); if (t.empty() || t == s.bankName) return; auto e = s.renameBank(t); saveSettings(); show(e); });
        if (i == 1002) askNumber("How many boxes?", s.bank.boxes(), Bank::MOST, [this](int64_t n) { show(s.bank.resize(int(n))); });
        if (i == 1003) { std::vector<std::pair<int, std::string>> v; for (size_t k = 0; k < names.size(); k++) if (names[k] != s.bankName) v.push_back({int(k), names[k]}); if (v.empty()) { message = "The only bank is the open one."; return; } choose("Delete a bank", v, 0, [=, this](int k) { sure("Delete " + names[k] + " and everything in it?", "Delete it", [=, this] { show(s.deleteBank(names[k])); }); }); }
    });
}
void App::filterMenu()
{
    std::vector<std::pair<int, std::string>> o; for (size_t i = 0; i < filters.size(); i++) o.push_back({int(i), "Remove: " + std::string(filters[i].invert ? "not " : "") + filters[i].name});
    if (filters.empty()) { addFilter(); return; }
    o.push_back({102, "Find these in every box"}); o.push_back({100, "Add another"}); o.push_back({101, "Clear them all"});
    choose("Filter", o, 100, [this](int i) { if (i == 100) { addFilter(); return; } if (i == 102) { findAll(filters); return; } if (i == 101) filters.clear(); else filters.erase(filters.begin() + i); loadBoxes(); });
}
void App::offerFind() { findNext = true; addFilter(); if (!list) findNext = false; }
void App::findAll(std::vector<Filter> want)
{
    work("Looking through every box.", [this, want] {
        std::vector<Place> at; std::vector<std::pair<int, std::string>> o; bool more = false;
        for (int k = 1; k >= 0; k--) for (int b = 0; b < boxes(k); b++)
        {
            const bool party = k && b == s.partyBox(); if (party && Bank::kind(*s.sav().emptyPkm()) == "pb7") continue; // in Let's Go they are in a box as well
            for (int i = 0; i < (party ? 6 : 30); i++)
            {
                const Place p{k == 0, b, i}; auto x = s.get(p); if (!x) continue;
                bool fits = true; for (auto& f : want) if (f.fits(*x) == f.invert) { fits = false; break; }
                if (!fits) continue; if (at.size() >= 2000) { more = true; continue; }
                const Mon m = describe(*x); const std::string name = x->species().localize(LANG);
                o.push_back({int(at.size()), (m.egg ? name + " egg" : lower(m.nickname) == lower(name) ? name : m.nickname + " (" + name + ")") + ", Lv. " + num(x->level()) + (x->shiny() ? ", shiny" : "") + "  -  " + (k ? "" : "Bank, ") + boxName(k, b) + ", slot " + num(i + 1)}); at.push_back(p);
            }
        }
        std::string t; for (auto& f : want) t += (t.empty() ? "" : ", ") + std::string(f.invert ? "not " : "") + f.name;
        if (at.empty()) { message = "Nothing in the game or this bank matches: " + t + "."; return; }
        choose(num(at.size()) + (more ? " or more" : "") + " found: " + t, o, 0, [this, at](int i) { side = at[i].bank ? 0 : 1; box[side] = at[i].box; slot = at[i].slot; screen = Storage; loadBoxes(); });
        list->big = list->wide = true;
    });
}
void App::blockMenu()
{
    std::vector<Place> v; int shiny = 0; for (int i = 0; i < 30; i++) if (inBlock(side, i) && !mons[side][i].empty && !faint[side][i]) { v.push_back({side == 0, box[side], i}); if (auto p = s.get(v.back())) shiny += p->shiny(); }
    if (v.empty()) { say(filters.empty() ? "There are no Pokémon in there" : "Nothing in there fits the filter"); return; }
    const std::string n = num(v.size()) + " Pokémon", which = n + (filters.empty() ? "" : " that fit the filter");
    choose(which, {{1, "Save them to files on the SD card"}, {2, "Release them"}}, 1, [=, this](int i) {
        if (i == 1) { int done = 0; std::string e, w; for (auto& p : v) { e = s.dump(p, w); if (!e.empty()) break; done++; } corner.reset(); message = e.empty() ? n + " saved in the dumps folder, in PKSM's folder." : e + " " + num(done) + " were written."; }
        if (i == 2) sure("Release " + which + "?" + (shiny ? " " + num(shiny) + (shiny == 1 ? " is shiny." : " are shiny.") : ""), "Release " + n, [=, this] { const auto e = s.releaseGroup(v); if (e.empty()) { corner.reset(); if (s.note.empty()) say("Released. It's final once you save"); } show(e); });
    });
}
void App::addFilter()
{
    const bool find = findNext; findNext = false;
    if (!s.view->core()) { message = s.locked(); return; }
    auto add = [this, find](std::string n, std::function<bool(const PKX&)> f) { if (find) { findAll({{n, f, false}}); return; } choose(n, {{0, "Show these"}, {1, "Hide these"}, {2, "Find these in every box"}}, 0, [=, this](int i) { if (i == 2) { findAll({{n, f, false}}); return; } filters.push_back({n, f, i == 1}); loadBoxes(); }); };
    auto pick = [this](const std::string& title, std::vector<std::pair<int, std::string>> v, std::function<void(int, std::string)> f) { std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.second < b.second; }); choose(title, v, 0, [v, f](int i) { for (auto& [k, n] : v) if (k == i) { f(i, n); return; } }); };
    choose(find ? "Search every box for" : "Show only", {{13, "Name"}, {0, "Species"}, {1, "Type"}, {2, "Move"}, {3, "Ability"}, {4, "Nature"}, {5, "Held item"}, {6, "Ball"}, {7, "Shiny"}, {8, "Gender"}, {9, "Level or higher"}, {10, "Perfect IVs, or more"}, {11, "Caught by this save's trainer"}, {12, "Eggs"}}, find ? 13 : 0, [=, this](int i) {
        auto& sv = s.sav(); std::vector<std::pair<int, std::string>> v;
        if (i == 0) { for (auto x : s.species()) if (int(x)) v.push_back({int(x), x.localize(LANG)}); pick("Species", v, [add](int k, std::string n) { add(n, [k](const PKX& p) { return int(p.species()) == k; }); }); }
        if (i == 1) { for (int t = 0; t < 18; t++) v.push_back({t, Type(u8(t)).localize(LANG)}); pick("Type", v, [add](int k, std::string n) { add(n + " type", [k](const PKX& p) { return int(p.type1()) == k || int(p.type2()) == k; }); }); }
        if (i == 2) { for (auto x : sv.availableMoves()) if (int(x)) v.push_back({int(x), x.localize(LANG)}); pick("Move", v, [add](int k, std::string n) { add("Knows " + n, [k](const PKX& p) { for (u8 m = 0; m < 4; m++) if (int(p.move(m)) == k) return true; return false; }); }); }
        if (i == 3) { for (auto x : sv.availableAbilities()) if (int(x)) v.push_back({int(x), x.localize(LANG)}); pick("Ability", v, [add](int k, std::string n) { add(n, [k](const PKX& p) { return int(p.ability()) == k; }); }); }
        if (i == 4) { for (int t = 0; t < 25; t++) v.push_back({t, Nature(u8(t)).localize(LANG)}); pick("Nature", v, [add](int k, std::string n) { add(n + " nature", [k](const PKX& p) { return int(p.nature()) == k; }); }); }
        if (i == 5) add("Holding an item", [](const PKX& p) { return p.heldItem() != 0; });
        if (i == 6) { for (auto x : sv.availableBalls()) if (int(x)) v.push_back({int(x), x.localize(LANG)}); pick("Ball", v, [add](int k, std::string n) { add(n, [k](const PKX& p) { return int(p.ball()) == k; }); }); }
        if (i == 7) add("Shiny", [](const PKX& p) { return p.shiny(); });
        if (i == 8) choose("Gender", {{0, "Male"}, {1, "Female"}, {2, "None"}}, 0, [add](int k) { add(k == 0 ? "Male" : k == 1 ? "Female" : "No gender", [k](const PKX& p) { return int(u8(p.gender())) == k; }); });
        if (i == 9) askNumber("Level", 50, 100, [add](int64_t n) { add("Level " + num(n) + " or higher", [n](const PKX& p) { return p.level() >= n; }); });
        if (i == 10) askNumber("How many perfect IVs, or more?", 3, 6, [add](int64_t n) { add(num(n) + " perfect IVs or more", [n](const PKX& p) { int c = 0; for (int x : describe(p).ivs) c += x == 31; return c >= n; }); });
        if (i == 11) { const int t = sv.TID(), d = sv.SID(); const std::string n = sv.otName(); add("Caught by " + n, [=](const PKX& p) { return p.TID() == t && p.SID() == d && p.otName() == n; }); }
        if (i == 13) ask("Part of its nickname or species name", "", 12, false, [add](std::string t) { if (t.empty()) return; const std::string l = lower(t); add("Name has \"" + t + "\"", [l](const PKX& p) { return lower(p.nickname()).find(l) != std::string::npos || lower(p.species().localize(LANG)).find(l) != std::string::npos; }); });
        if (i == 12) add("Eggs", [](const PKX& p) { return p.egg(); });
    });
}
void App::edit()
{
    if (held) return;
    if (mons[side][slot].empty) { create(); return; }
    if (auto e = blocked(); !e.empty()) { message = e; return; }
    pk = s.get(here()); if (!pk) return;
    if (!s.editable()) { message = s.locked(); pk.reset(); return; }
    if (!s.sameGame(*pk)) { message = "This Pokémon is from a different game. Open a save from that game to edit it."; pk.reset(); return; }
    pkAt = here(); pkChanged = pkNew = false; tab = row = 0; screen = Editor;
}
void App::create()
{
    const Place at = here(); if (auto e = s.canCreate(at); !e.empty()) { message = e; return; }
    std::vector<std::pair<int, std::string>> o; for (auto x : s.species()) if (x != Species::None) o.push_back({int(x), x.localize(LANG)});
    std::sort(o.begin(), o.end(), [](auto& a, auto& b) { return a.second < b.second; });
    choose("New Pokémon", o, 0, [this, at](int i) {
        pk = s.create(Species(u16(i))); pkAt = at; pkChanged = pkNew = true; tab = row = 0; screen = Editor;
        const Mon m = describe(*pk); char id[32]; snprintf(id, sizeof id, s.sav().generation() == Generation::THREE ? "%05u" : "%06u", unsigned(m.tid));
        say("Trainer: " + m.ot + ", ID " + id + ". Make legal gives it moves and a place it was met."); });
}

// ---- rows
void App::pressRows(const std::vector<Row>& v, uint32_t b)
{
    const int n = v.size(); row = std::clamp(row, 0, n - 1);
    if (b & BtnDown) row = (row + 1) % n;
    if (b & BtnUp) row = (row + n - 1) % n;
    if (b & (BtnLeft | BtnRight) && v[row].nudge) v[row].nudge(b & BtnRight ? 1 : -1);
    if ((b & BtnA) && v[row].open) v[row].open(); else if ((b & BtnA) && v[row].nudge) v[row].nudge(1);
}
void App::drawRows(const std::vector<Row>& v, Rect a)
{
    const int n = v.size(), fit = std::min(n, std::max(1, int(a.h / 34))); row = std::clamp(row, 0, n - 1); const float h = std::min(50.f, a.h / fit); const int top = std::clamp(row - fit / 2, 0, n - fit);
    for (int i = top; i < top + fit; i++)
    {
        const Rect r{a.x, a.y + (i - top) * h, a.w, h - 2};
        if (i == row) g.round(r, 8, hex(0x8fecfb)); else if (i % 2 == 0) g.round(r, 8, hex(0xffffff, 26));
        const Col c = i == row ? BLACK : WHITE; const float y = r.y + r.h / 2;
        hit(r, [this, i] { row = i; auto v = screenRows(); if (v[i].open) v[i].open(); });
        g.text(v[i].name, r.x + 18, y, 18, c, Left, false, 250);
        g.text(v[i].value, r.x + r.w - (v[i].nudge ? 62 : 20), y, 18, c, Right, true, r.w - 390);
        if (v[i].nudge) for (int k = 0; k < 2; k++)
        {
            const float s0 = std::min(32.f, r.h - 4); Rect q{k ? r.x + r.w - 46 : r.x + 282, y - s0 / 2, 36, s0}; g.round(q, 7, GOLD); g.text(k ? "+" : "−", q.x + 18, y, 20, BLACK, Center, true);
            hit({q.x - 6, r.y, 48, r.h}, [this, i, k] { row = i; auto v = screenRows(); if (v[i].nudge) v[i].nudge(k ? 1 : -1); });
        }
    }
}

// ---- editor
std::vector<App::Row> App::rows() { return tab == 0 ? mainRows() : tab == 1 ? statRows() : tab == 2 ? moveRows() : tab == 3 ? miscRows() : tab == 4 ? metRows() : moreRows(); }
#define DID(...) [=, this] { __VA_ARGS__; pkChanged = true; }
std::vector<App::Row> App::mainRows()
{
    auto* p = pk.get(); std::vector<Row> v; auto& sv = s.sav(); const bool g3 = p->generation() == Generation::THREE;
    auto byName = [](auto& a, auto& b) { return a.second < b.second; };
    v.push_back({"Species", p->species().localize(LANG), {}, [=, this, &sv] {
        std::vector<std::pair<int, std::string>> o; for (auto x : s.species()) if (x != Species::None) o.push_back({int(x), x.localize(LANG)});
        std::sort(o.begin(), o.end(), byName); choose("Species", o, int(p->species()), [=, this](int i) { if (i != int(p->species())) { Session::setSpecies(*p, Species(u16(i))); s.firstForm(*p); pkChanged = true; } }); }});
    if (const int n = s.forms(p->species()); n > 1 && !g3) v.push_back({"Form", num(p->alternativeForm() + 1) + " of " + num(n), [=, this](int d) { int f = p->alternativeForm(); for (int k = 0; k < n; k++) { f = (f + d + n) % n; if (s.exists(p->species(), f)) break; } p->alternativeForm(u16(f)); p->setAbility(p->abilityNumber() >> 1); pkChanged = true; }, {}});
    v.push_back({"Nickname", p->nickname(), {}, [=, this] { ask("Nickname. Leave empty for the species name", p->nickname(), g3 ? 10 : 12, false, [=, this](std::string t) {
        const bool own = !t.empty(); if (!own) { t = p->species().localize(p->language()); if (g3) for (auto& c : t) c = toupper((unsigned char)c); }
        Session::setNickname(*p, t); p->nicknamed(own); pkChanged = true; }); }});
    const int low = g3 ? 2 : 1; auto level = [=, this](int l) { p->level(u8(std::clamp(l, low, 100))); pkChanged = true; };
    v.push_back({"Level", num(p->level()), [=](int d) { level(p->level() + d); }, [=, this] { askNumber("Level", p->level(), 100, [=](int64_t l) { level(l); }); }});
    const u8 gt = p->genderType(); const bool both = gt != 0 && gt != 254 && gt != 255;
    v.push_back({"Gender", p->gender() == Gender::Male ? "Male ♂" : p->gender() == Gender::Female ? "Female ♀" : "None", both ? std::function<void(int)>([=, this](int) { const bool sh = p->shiny(); p->gender(p->gender() == Gender::Male ? Gender::Female : Gender::Male); Session::setShiny(*p, sh); pkChanged = true; }) : nullptr, {}});
    if (v.back().nudge) v.back().open = [f = v.back().nudge] { f(1); };
    v.push_back({"Shiny", p->shiny() ? "Yes" : "No", [=, this](int) { Session::setShiny(*p, !p->shiny()); pkChanged = true; }, {}});
    const bool mints = !details::where(*p).holderLanguage ? false : true; // from Sword and Shield on, a mint changes the stats and leaves the nature
    auto naturePick = [=, this](const std::string& what, u8 now, std::function<void(u8)> f) { std::vector<std::pair<int, std::string>> o; for (int i = 0; i < 25; i++) o.push_back({i, Nature(u8(i)).localize(LANG)}); std::sort(o.begin(), o.end(), byName); choose(what, o, now, [=, this](int i) { f(u8(i)); pkChanged = true; }); };
    if (mints)
    {
        auto d = p->rawData(); const u8 born = d[0x20], stats = d[0x21];
        v.push_back({"Nature", Nature(born).localize(LANG), {}, [=] { naturePick("Nature", born, [=](u8 n) { d[0x20] = d[0x21] = n; }); }});
        v.push_back({"Nature from a mint", stats == born ? "None" : Nature(stats).localize(LANG), {}, [=] { naturePick("Stats grow as if its nature were", stats, [=](u8 n) { d[0x21] = n; }); }});
    }
    else v.push_back({"Nature", p->nature().localize(LANG), {}, [=, this] { std::vector<std::pair<int, std::string>> o; for (int i = 0; i < 25; i++) o.push_back({i, Nature(u8(i)).localize(LANG)}); std::sort(o.begin(), o.end(), byName); choose("Nature", o, int(p->nature()), [=, this](int i) { p->nature(Nature(u8(i))); pkChanged = true; }); }});
    v.push_back({"Ability", p->ability().localize(LANG), {}, [=, this] {
        std::vector<std::pair<int, std::string>> o; int now = 0; for (int i = 0; i < (g3 ? 2 : 3); i++) { auto a = p->abilities(u8(i)); if (a == Ability::None || (i == 1 && a == p->abilities(0))) continue; o.push_back({i, a.localize(LANG) + (i == 2 ? " (hidden)" : "")}); if (a == p->ability()) now = i; }
        choose("Ability", o, now, [=, this](int i) { p->setAbility(u8(i)); pkChanged = true; }); }});
    const int held3 = g3 ? static_cast<PK3*>(p)->heldItem3() : p->heldItem();
    if (Bank::kind(*p) != "pb7" && Bank::kind(*p) != "pa8") // those games have no held items
        v.push_back({"Held item", held3 ? s.itemName(held3) : "None", {}, [=, this, &sv] {
            std::vector<std::pair<int, std::string>> o; std::set<int> seen;
            for (auto& [pouch, l] : sv.validItems()) if (pouch != Sav::Pouch::KeyItem && pouch != Sav::Pouch::Recipe && pouch != Sav::Pouch::RotomPower && pouch != Sav::Pouch::Donut) for (int i : l) if (i && s.canHold(i) && seen.insert(i).second) if (auto n = s.itemName(i); !n.empty()) o.push_back({i, n});
            std::sort(o.begin(), o.end(), byName); o.insert(o.begin(), {0, "None"});
            choose("Held item", o, held3, [=, this](int i) { if (g3) static_cast<PK3*>(p)->heldItem3(u16(i)); else p->heldItem(u16(i)); pkChanged = true; }); }});
    v.push_back({"Ball", p->ball().localize(LANG), {}, [=, this, &sv] { std::vector<std::pair<int, std::string>> o; for (auto x : sv.availableBalls()) if (int(x)) o.push_back({int(x), x.localize(LANG)}); choose("Ball", o, int(p->ball()), [=, this](int i) { p->ball(Ball(u8(i))); pkChanged = true; }); }});
    return v;
}
static const Stat STATS[] = {Stat::HP, Stat::ATK, Stat::DEF, Stat::SPATK, Stat::SPDEF, Stat::SPD};
static const char* STAT[] = {"HP", "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed"};
std::vector<App::Row> App::statRows()
{
    auto* p = pk.get(); std::vector<Row> v; const std::string k = Bank::kind(*p);
    for (int i = 0; i < 6; i++)
    {
        const Stat t = STATS[i]; auto set = [=, this](int n) { p->iv(t, u16(std::clamp(n, 0, 31))); pkChanged = true; };
        v.push_back({std::string(STAT[i]) + " IV", num(p->iv(t)), [=](int d) { set((p->iv(t) + d + 32) % 32); }, [=, this] { askNumber(std::string(STAT[i]) + " IV", p->iv(t), 31, [=](int64_t n) { set(n); }); }});
    }
    v.push_back({"All IVs to 31", "", {}, DID(for (auto t : STATS) p->iv(t, 31))});
    if (k == "pa8") // Legends: Arceus uses effort levels from 0 to 10 instead of EVs
    {
        for (int i = 0; i < 6; i++) { const int at = 0xA4 + int(u8(STATS[i])); v.push_back({std::string(STAT[i]) + " effort level", num(p->rawData()[at]), [=, this](int d) { auto x = p->rawData(); x[at] = u8(std::clamp(x[at] + d, 0, 10)); pkChanged = true; }, {}}); }
        return v;
    }
    const bool aw = k == "pb7"; const int top = aw ? 200 : k == "pk3" ? 255 : 252; const std::string word = aw ? " Awakening" : " EV";
    auto value = [=](Stat t) { return aw ? int(static_cast<PB7*>(p)->awakened(t)) : int(p->ev(t)); };
    for (int i = 0; i < 6; i++)
    {
        const Stat t = STATS[i];
        auto set = [=, this](int n) {
            int rest = 0; for (auto o : STATS) if (o != t) rest += value(o);
            n = std::clamp(n, 0, aw ? top : std::max(0, std::min(top, 510 - rest)));
            if (aw) static_cast<PB7*>(p)->awakened(t, u8(n)); else p->ev(t, u16(n));
            pkChanged = true; };
        v.push_back({STAT[i] + word, num(value(t)), [=](int d) { set(value(t) + d * 4); }, [=, this] { askNumber(STAT[i] + word + (aw ? "" : ", 510 in total"), value(t), top, [=](int64_t n) { set(n); }); }});
    }
    return v;
}
std::vector<App::Row> App::moveRows()
{
    auto* p = pk.get(); std::vector<Row> v; auto& sv = s.sav();
    auto pick = [=, this, &sv](Move now, std::function<void(Move)> f) {
        std::vector<std::pair<int, std::string>> o; for (auto x : sv.availableMoves()) if (x != Move::None) o.push_back({int(x), x.localize(LANG)});
        std::sort(o.begin(), o.end(), [](auto& a, auto& b) { return a.second < b.second; }); o.insert(o.begin(), {0, "None"});
        choose("Move", o, int(now), [=, this](int i) { f(Move(u16(i))); pkChanged = true; }); };
    for (u8 i = 0; i < 4; i++)
    {
        const Move m = p->move(i);
        v.push_back({"Move " + num(i + 1), m == Move::None ? "None" : m.localize(LANG), {}, [=] { pick(m, [=](Move x) { p->move(i, x); p->PPUp(i, 0); p->PP(i, x == Move::None ? 0 : Session::maxPP(*p, i)); }); }});
        if (Bank::kind(*p) != "pa8") // Legends: Arceus has no PP Ups
        v.push_back({"    PP Ups", m == Move::None ? "" : num(p->PPUp(i)) + "   (PP " + num(p->PP(i)) + "/" + num(Session::maxPP(*p, i)) + ")", m == Move::None ? std::function<void(int)>() : [=, this](int d) { p->PPUp(i, u8((p->PPUp(i) + d + 4) % 4)); p->PP(i, Session::maxPP(*p, i)); pkChanged = true; }, {}});
    }
    v.push_back({"Restore all PP", "", {}, DID(Session::healPP(*p))});
    if (p->generation() >= Generation::SIX) for (u8 i = 0; i < 4; i++) { const Move m = p->relearnMove(i); v.push_back({"Relearn move " + num(i + 1), m == Move::None ? "None" : m.localize(LANG), {}, [=] { pick(m, [=](Move x) { p->relearnMove(i, x); }); }}); }
    return v;
}
std::vector<App::Row> App::miscRows()
{
    auto* p = pk.get(); std::vector<Row> v; const bool g3 = p->generation() == Generation::THREE;
    v.push_back({"Trainer name", p->otName(), {}, [=, this] { ask("Trainer name", p->otName(), g3 ? 7 : 12, false, [=, this](std::string t) { if (!t.empty()) { Session::setTrainerName(*p, t); pkChanged = true; } }); }});
    v.push_back({"Trainer gender", p->otGender() == Gender::Female ? "Female ♀" : "Male ♂", [=, this](int) { p->otGender(p->otGender() == Gender::Female ? Gender::Male : Gender::Female); pkChanged = true; }, {}});
    // Newer games show one 32-bit number as a six-digit ID and a four-digit secret ID.
    const bool six = !g3; const u32 all = u32(p->SID()) << 16 | p->TID();
    const u32 id = six ? all % 1000000 : p->TID(), sid = six ? all / 1000000 : p->SID();
    auto set = [=, this](u32 a, u32 b) { const bool sh = p->shiny(); if (six) { const u64 n = std::min<u64>(u64(b) * 1000000 + a, 0xFFFFFFFF); p->TID(u16(n)); p->SID(u16(n >> 16)); } else { p->TID(u16(a)); p->SID(u16(b)); } Session::setShiny(*p, sh); pkChanged = true; };
    v.push_back({"Trainer ID", num(id), {}, [=, this] { askNumber("Trainer ID", id, six ? 999999 : 65535, [=](int64_t n) { set(n, sid); }); }});
    v.push_back({"Secret ID", num(sid), {}, [=, this] { askNumber("Secret ID", sid, six ? 4293 : 65535, [=](int64_t n) { set(id, n); }); }});
    v.push_back({"Make it this save's own", "", {}, [this] { s.setMine(*pk); pkChanged = true; say("It now has this save's trainer."); }});
    if (const auto& w = details::where(*p); w.holderName) // who it was traded to
    {
        auto d = p->rawData(); const std::string now = details::holder(*p);
        v.push_back({"Traded to", now.empty() ? "Nobody" : now, {}, [=, this] { ask("Traded to. Leave empty for nobody", now, 12, false, [=, this](std::string t) { details::holder(*p, t); if (t.empty()) d[w.holderGender] = d[w.holderIsNow] = d[w.holderFriend] = 0; else if (now.empty()) { d[w.holderIsNow] = 1; d[w.holderFriend] = p->baseFriendship(); if (w.holderLanguage) d[w.holderLanguage] = u8(s.language()); } pkChanged = true; }); }});
        if (!now.empty())
        {
            v.push_back({"Is with", d[w.holderIsNow] ? now : p->otName(), [=, this](int) { d[w.holderIsNow] = !d[w.holderIsNow]; pkChanged = true; }, {}});
            v.push_back({"Their gender", d[w.holderGender] ? "Female ♀" : "Male ♂", [=, this](int) { d[w.holderGender] = !d[w.holderGender]; pkChanged = true; }, {}});
        }
    }
    v.push_back({"Friendship", num(p->currentFriendship()), [=, this](int d) { p->currentFriendship(u8(std::clamp(p->currentFriendship() + d * 5, 0, 255))); pkChanged = true; }, [=, this] { askNumber("Friendship", p->currentFriendship(), 255, [=, this](int64_t n) { p->currentFriendship(u8(n)); pkChanged = true; }); }});
    if (!g3 || true) v.push_back({"Language", languageName(int(u8(p->language()))), {}, [=, this] {
        std::vector<std::pair<int, std::string>> o; for (int i = 1; i < 11; i++) if (i != 6 && (!g3 || i < 8)) o.push_back({i, languageName(i)});
        choose("Language", o, int(u8(p->language())), [=, this](int i) { p->language(Language(u8(i))); if (!p->nicknamed()) Session::defaultName(*p, p->species()); pkChanged = true; }); }});
    return v;
}
// ---- where, when and the rest
static std::string dateText(const Date& d) { if (!d.year() || !d.month()) return "Not set"; static const char* m[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"}; return num(d.day()) + " " + m[(d.month() - 1) % 12] + " " + num(d.year()); }
std::vector<App::Row> App::metRows()
{
    auto* p = pk.get(); std::vector<Row> v; const auto g = p->generation(); const std::string k = Bank::kind(*p);
    auto date = [this](const std::string& name, Date now, std::function<void(Date)> set) { return Row{name, dateText(now), {}, [=, this] {
        char b[16]; snprintf(b, sizeof b, "%04u%02u%02u", unsigned(now.year()), unsigned(now.month()), unsigned(now.day()));
        ask(name + ", as year, month, day: 20261231", now.year() && now.month() ? b : "", 8, true, [=, this](std::string t) { if (t.size() != 8 || t.find_first_not_of("0123456789") != std::string::npos) return; const int y = std::stoi(t.substr(0, 4)), m = std::stoi(t.substr(4, 2)), d = std::stoi(t.substr(6)); if (y < 2000 || y > 2099 || m < 1 || m > 12 || d < 1 || d > 31) { message = "That isn't a date PKSM can use."; return; } set(Date(u8(d), u8(m), u32(y))); pkChanged = true; }); }}; };
    const auto all = Session::places(*p); const u16 nowhere = k == "pb8" ? 0xFFFF : 0; // there, place 0 is a real one
    auto place = [&all, this, nowhere](const std::string& name, u16 now, std::function<void(u16)> set) { const u16 none = nowhere; std::string t = now != none ? "Place " + num(now) : "None"; for (auto& [i, n] : all) if (i == now && now != none) t = n; return Row{name, t, {}, [=, this] { auto o = Session::places(*pk); std::stable_sort(o.begin(), o.end(), [](auto& a, auto& b) { return a.second < b.second; }); o.insert(o.begin(), {none, "None"}); choose(name, o, now, [=, this](int i) { set(u16(i)); pkChanged = true; }); }}; };
    v.push_back(place("Met at", p->metLocation(), [p](u16 x) { p->metLocation(x); }));
    if (g > Generation::THREE) v.push_back(date("Met on", p->metDate(), [p](Date d) { p->metDate(d); }));
    v.push_back({"Level met", num(p->metLevel()), [=, this](int d) { p->metLevel(u8(std::clamp(p->metLevel() + d, 0, 100))); pkChanged = true; }, [=, this] { askNumber("Level met", p->metLevel(), 100, [=, this](int64_t n) { p->metLevel(u8(n)); pkChanged = true; }); }});
    v.push_back({"Origin game", i18n::game(LANG, p->version()), {}, [=, this] { std::vector<std::pair<int, std::string>> o; for (int i = 1; i <= 52; i++) if (auto n = i18n::game(LANG, GameVersion(u8(i))); !n.empty() && n != "?" && i != 6 && i != 9) o.push_back({i, n}); choose("Origin game", o, int(u8(p->version())), [=, this](int i) { p->version(GameVersion(u8(i))); pkChanged = true; }); }});
    if (g > Generation::THREE) { v.push_back(place("Egg from", p->eggLocation(), [p](u16 x) { p->eggLocation(x); })); v.push_back(date("Egg on", p->eggDate(), [p](Date d) { p->eggDate(d); })); }
    v.push_back({"Is an egg", p->egg() ? "Yes" : "No", [=, this](int) { p->egg(!p->egg()); pkChanged = true; }, {}});
    if (k != "pk9" && k != "pa9" && k != "pa8" && k != "pb7") v.push_back({"Pokérus", p->pkrs() ? p->pkrsDays() ? "Infected" : "Cured" : "No", [=, this](int) { if (!p->pkrs()) p->pkrs(0x14); else if (p->pkrsDays()) p->pkrsDays(0); else p->pkrs(0); pkChanged = true; }, {}});
    return v;
}
std::vector<App::Row> App::moreRows()
{
    auto* p = pk.get(); std::vector<Row> v; const auto g = p->generation(); const std::string k = Bank::kind(*p);
    if (g <= Generation::SEVEN && g > Generation::TWO) v.push_back({"Hidden Power", p->hpType().localize(LANG), {}, [=, this] { std::vector<std::pair<int, std::string>> o; for (int i = 1; i < 17; i++) o.push_back({i - 1, Type(u8(i)).localize(LANG)}); choose("Hidden Power. This changes its IVs a little", o, 0, [=, this](int i) { p->hpType(Type(u8(i + 1))); pkChanged = true; }); }});
    if (k == "pk8")
    {
        auto* q = static_cast<PK8*>(p);
        v.push_back({"Gigantamax", q->canGiga() ? "Yes" : "No", [=, this](int) { q->canGiga(!q->canGiga()); pkChanged = true; }, {}});
        v.push_back({"Dynamax level", num(q->dynamaxLevel()), [=, this](int d) { q->dynamaxLevel(u8(std::clamp(q->dynamaxLevel() + d, 0, 10))); pkChanged = true; }, {}});
        v.push_back({"Fullness", num(q->fullness()), [=, this](int d) { q->fullness(u8(std::clamp(q->fullness() + d * 5, 0, 255))); pkChanged = true; }, [=, this] { askNumber("Fullness", q->fullness(), 255, [=, this](int64_t n) { q->fullness(u8(n)); pkChanged = true; }); }});
        v.push_back({"Enjoyment", num(q->enjoyment()), [=, this](int d) { q->enjoyment(u8(std::clamp(q->enjoyment() + d * 5, 0, 255))); pkChanged = true; }, [=, this] { askNumber("Enjoyment", q->enjoyment(), 255, [=, this](int64_t n) { q->enjoyment(u8(n)); pkChanged = true; }); }});
    }
    if (Bank::kind(*p) == "pk9")
    {
        auto* q = static_cast<PK9*>(p); const u8 now = q->teraTypeOverride() == 19 ? q->teraTypeOriginal() : q->teraTypeOverride();
        auto name = [](u8 t) { return t == 99 ? std::string("Stellar") : Type(t).localize(LANG); };
        v.push_back({"Tera type", name(now), {}, [=, this] { std::vector<std::pair<int, std::string>> o; for (int i = 0; i < 18; i++) o.push_back({i, name(u8(i))}); o.push_back({99, "Stellar"}); choose("Tera type", o, now, [=, this](int i) { q->teraTypeOverride(u8(i)); pkChanged = true; }); }});
    }
    if (k == "pk9")
    {
        auto d = p->rawData(); const u8 was = d[0x94]; auto name = [](u8 t) { return t == 99 ? std::string("Stellar") : Type(t).localize(LANG); };
        v.push_back({"Tera type when met", name(was), {}, [=, this] { std::vector<std::pair<int, std::string>> o; for (int i = 0; i < 18; i++) o.push_back({i, name(u8(i))}); choose("Tera type when met", o, was, [=, this](int i) { d[0x94] = u8(i); pkChanged = true; }); }});
    }
    if (k == "pa8" || k == "pa9")
    {
        auto d = p->rawData(); const int at = k == "pa8" ? 0x16 : 0x23, bit = k == "pa8" ? 32 : 1; const bool on = d[at] & bit;
        v.push_back({"Alpha", on ? "Yes" : "No", [=, this](int) { d[at] = u8(on ? d[at] & ~bit : d[at] | bit); if (!on && k == "pa9") d[0x4A] = 255; pkChanged = true; }, {}}); // an alpha is always the largest size
    }
    {
        const auto& w = details::where(*p); auto d = p->rawData();
        for (auto [name, at] : {std::pair{"Size", w.scale}, std::pair{"Height", w.height}, std::pair{"Weight", w.weight}}) if (at) v.push_back({name, num(d[at]) + " of 255", [=, this](int n) { d[at] = u8(std::clamp(d[at] + n * 5, 0, 255)); pkChanged = true; }, [=, this] { askNumber(name, d[at], 255, [=, this](int64_t n) { d[at] = u8(n); pkChanged = true; }); }});
    }
    if (g > Generation::TWO)
    {
        v.push_back({"Event Pokémon", p->fatefulEncounter() ? "Yes" : "No", [=, this](int) { p->fatefulEncounter(!p->fatefulEncounter()); pkChanged = true; }, {}});
        std::string m; for (int i = 0; i < details::marks(*p); i++) if (details::mark(*p, i)) m += (m.empty() ? "" : ", ") + std::string(details::markName(i));
        v.push_back({"Markings", m.empty() ? "None" : m, {}, [this] { markings(); }});
        if (k != "pb7") v.push_back({"Contest stats", "", {}, [this] { contest(); }});
    }
    if (g > Generation::TWO && k != "pb7") v.push_back({"Ribbons and marks", "", {}, [this] { ribbons(); }});
    v.push_back({"Raw data", "For experts", {}, [this] { hexAt = 0; screen = Hex; }});
    return v;
}
void App::markings(int at)
{
    std::vector<std::pair<int, std::string>> o; const bool wide = details::markColours(*pk) == 3;
    for (int i = 0; i < details::marks(*pk); i++) { const int m = details::mark(*pk, i); o.push_back({i, std::string(details::markName(i)) + ": " + (m == 0 ? "off" : !wide ? "on" : m == 1 ? "blue" : "pink")}); }
    choose("Markings", o, at, [this](int i) { details::nextMark(*pk, i); pkChanged = true; markings(i); });
}
void App::contest(int at)
{
    static const char* names[] = {"Cool", "Beauty", "Cute", "Smart", "Tough", "Sheen"}; std::vector<std::pair<int, std::string>> o;
    for (int i = 0; i < 6; i++) o.push_back({i, std::string(names[i]) + ": " + num(pk->contest(u8(i)))});
    o.push_back({6, "All to 255"});
    choose("Contest stats", o, at, [this](int i) {
        if (i == 6) { for (u8 k = 0; k < 6; k++) pk->contest(k, 255); pkChanged = true; contest(6); return; }
        askNumber(names[i], pk->contest(u8(i)), 255, [this, i](int64_t n) { pk->contest(u8(i), u8(n)); pkChanged = true; contest(i); }); });
}
void App::ribbons()
{
    // Only the ones this kind of Pokémon can hold: setting any other does nothing.
    std::vector<std::pair<int, std::string>> o; auto t = pk->clone(); auto& names = i18n::rawRibbons(LANG); int have = 0;
    for (size_t i = 0; i < names.size(); i++) { const Ribbon x = Ribbon(u32(i)); if (names[i].empty()) continue; const bool on = pk->ribbon(x); t->ribbon(x, !on); if (t->ribbon(x) == on) continue; t->ribbon(x, on); have += on; o.push_back({int(i), (on ? "✓ " : "") + names[i]}); }
    if (o.empty()) { message = "PKSM can't change this Pokémon's ribbons."; return; }
    choose("Ribbons and marks (" + num(have) + ")", o, o[0].first, [this](int i) { const Ribbon x = Ribbon(u32(i)); pk->ribbon(x, !pk->ribbon(x)); pkChanged = true; ribbons(); if (list) for (size_t k = 0; k < list->all.size(); k++) if (list->all[k].first == i) list->at = k; });
}
void App::pressHex(uint32_t b)
{
    const int n = pk->rawData().size(); int d = (b & BtnRight ? 1 : 0) - (b & BtnLeft ? 1 : 0) + 16 * ((b & BtnDown ? 1 : 0) - (b & BtnUp ? 1 : 0)) + 256 * ((b & BtnR ? 1 : 0) - (b & BtnL ? 1 : 0));
    hexAt = std::clamp(hexAt + d, 0, n - 1); auto x = pk->rawData();
    if (b & (BtnZL | BtnZR)) { x[hexAt] += b & BtnZR ? 1 : -1; pkChanged = true; }
    if (b & BtnA) { char t[4]; snprintf(t, sizeof t, "%02X", x[hexAt]); ask("New value, 00 to FF", t, 2, false, [this](std::string t) { if (t.empty() || t.size() > 2 || t.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) return; pk->rawData()[hexAt] = u8(std::stoi(t, nullptr, 16)); pkChanged = true; }); }
    if (b & BtnB) { screen = Editor; if (pkChanged && (int(pk->species()) < 1 || int(pk->species()) > 1025)) message = "It has no valid species now. Choose Throw them away when you leave, or fix it."; }
}
void App::drawHex()
{
    g.rect({0, 0, 1280, 720}, NAVY); g.rect({0, 0, 1280, 68}, INDIGO); g.rect({0, 652, 1280, 68}, INDIGO); auto d = pk->rawData(); const int n = d.size(), page = hexAt / 256;
    g.text("Raw data", 32, 34, 28, WHITE, Left, true); tag(describe(*pk).nickname, MAROON); g.round({100, 84, 1080, 552}, 10, INDIGO); char t[64];
    snprintf(t, sizeof t, "Byte 0x%03X = %u. Wrong values here can spoil the Pokémon.", unsigned(hexAt), unsigned(d[hexAt])); g.text(t, 124, 108, 17, PALE);
    for (int i = page * 256; i < std::min(n, page * 256 + 256); i++)
    {
        const int r = i % 256 / 16, c = i % 16; if (c == 0) { snprintf(t, sizeof t, "%03X", unsigned(i)); g.text(t, 124, 146 + r * 30, 16, PALE); }
        Rect q{190.f + c * 60, 132.f + r * 30, 54, 28}; if (i == hexAt) g.round(q, 6, hex(0x8fecfb)); snprintf(t, sizeof t, "%02X", d[i]); g.text(t, q.x + 27, q.y + 14, 17, i == hexAt ? BLACK : d[i] ? WHITE : hex(0x8893d8), Center, i == hexAt); hit(q, [this, i] { if (hexAt == i) press(BtnA); else hexAt = i; });
    }
    hints({{"A", "Change"}, {"LR", "Page"}, {"B", "Back"}}, true);
}

void App::keep()
{
    if (!pkChanged) { say("Nothing has been changed."); return; }
    bool moves = false; for (u8 i = 0; i < 4; i++) moves |= pk->move(i) != Move::None; // asked first, because the core fills in a move by itself
    if (!moves) { message = "It doesn't know any moves yet. Add one on the Moves tab, or choose Make legal."; return; }
    Session::fixMoves(*pk);
    const std::string e = s.edit(pkAt, *pk);
    if (!e.empty()) { message = e; return; }
    pkChanged = pkNew = false; screen = Storage; s.note.clear(); loadBoxes(); say("Changed. Choose Save changes when you're ready to write it.");
}
void App::leaveEditor()
{
    if (!pkChanged) { screen = Storage; return; }
    choose(pkNew ? "Keep this new Pokémon?" : "Keep your changes to this Pokémon?", {{0, "Go on editing"}, {1, "Keep them"}, {2, "Throw them away"}}, 1, [this](int i) { if (i == 1) keep(); if (i == 2) { pkChanged = pkNew = false; screen = Storage; } });
}
void App::drawEditor()
{
    g.rect({0, 0, 1280, 720}, NAVY); g.rect({0, 0, 1280, 68}, INDIGO); g.rect({0, 652, 1280, 68}, INDIGO);
    g.text("Editor", 32, 34, 28, WHITE, Left, true); tag(pkNew ? "New Pokémon" : pkChanged ? "Changed" : boxName(pkAt.bank ? 0 : 1, pkAt.box), MAROON);
    const Mon m = describe(*pk);
    g.round({32, 88, 336, 548}, 10, INDIGO); g.round({48, 104, 304, 208}, 8, hex(0xa9e2a3)); token(m, 200, 208, 150, true); g.image("ball" + num(m.ball), {56, 110, 36, 36});
    g.text(m.nickname, 52, 338, 23, WHITE, Left, true, 230); g.text("Lv. " + num(m.level), 348, 338, 19, WHITE, Right);
    for (size_t i = 0; i < m.types.size(); i++) { Rect r{52.f + i * 150, 360, 140, 26}; Mon t; t.types = {m.types[i]}; g.round(r, 5, typeColour(t)); g.text(m.types[i], r.x + 70, r.y + 13, 15, BLACK, Center, true); }
    for (int i = 0; i < 6; i++)
    {
        const float y = 406 + i * 32; const int n = Session::stat(*pk, STATS[i]);
        if (n < 0) { if (!i) g.text("Stats aren't shown for this game", 52, y, 16, PALE); break; }
        g.text(STAT[i], 52, y, 17, PALE); g.text(num(n), 186, y, 18, WHITE, Right, true); g.round({200, y - 6, 148, 12}, 6, NAVY); g.round({200, y - 6, std::clamp(n * 148 / 500.f, 12.f, 148.f), 12}, 6, n > 250 ? hex(0x76c266) : n > 120 ? GOLD : hex(0xf08040));
    }
    pill({48, 592, 146, 38}, "Check", false, [this] { checkOne(*pk); }); pill({206, 592, 146, 38}, "Make legal", false, [this] { makeLegal(); });
    const char* t[] = {"Main", "Stats", "Moves", "Trainer", "Met", "More"};
    for (int i = 0; i < 6; i++) { Rect r{388.f + i * 111, 88, 104, 46}; g.round(r, 8, i == tab ? hex(0x8fecfb) : INDIGO); g.text(t[i], r.x + 52, 111, 19, i == tab ? BLACK : WHITE, Center, true); hit(r, [this, i] { tab = i; row = 0; }); }
    pill({1064, 88, 184, 46}, "Keep changes", true, [this] { keep(); }, pkChanged);
    g.round({388, 146, 860, 490}, 10, INDIGO); drawRows(rows(), {398, 154, 840, 476});
    hints({{"A", "Change"}, {"LR", "Tab"}, {"Y", "Check legality"}, {"X", "Keep changes"}, {"B", "Back"}}, true);
}

// ---- bag
void App::loadPouch(int p) { if (pouches.empty()) { lines.clear(); return; } if (p != pouch) line = 0; pouch = p; lines = s.lines(pouches[p]); line = std::clamp<int>(line, 0, std::max<int>(0, int(lines.size()) - 1)); }
void App::addItem()
{
    if (pouches.empty() || pouches[pouch].locked) { say("These can only be viewed."); return; }
    auto o = s.addable(pouches[pouch]); if (o.empty()) { say("There's nothing more to add here."); return; }
    choose("Add to " + pouches[pouch].name, o, 0, [this](int i) { const auto e = s.addItem(pouches[pouch], i); if (!e.empty()) message = e; loadPouch(pouch); for (size_t k = 0; k < lines.size(); k++) if (lines[k].item == i) line = k; });
}
void App::bump(int d) { if (lines.empty() || pouches[pouch].locked) return; const auto l = lines[line]; s.setCount(pouches[pouch], l, std::clamp(l.count + d, 1, s.maxCount(pouches[pouch]))); loadPouch(pouch); }
void App::countItem()
{
    if (lines.empty()) { addItem(); return; }
    if (pouches[pouch].locked) { say("These can only be viewed."); return; }
    const auto l = lines[line]; askNumber(l.name + ": how many? 0 removes it", l.count, s.maxCount(pouches[pouch]), [this, l](int64_t n) { s.setCount(pouches[pouch], l, int(n)); loadPouch(pouch); });
}
void App::pressBag(uint32_t b)
{
    const int n = lines.size(), np = pouches.size();
    if (np && b & (BtnL | BtnR)) loadPouch((pouch + (b & BtnR ? 1 : np - 1)) % np);
    else if (b & (BtnUp | BtnDown | BtnLeft | BtnRight)) line = std::clamp(line + (b & BtnDown ? 1 : 0) - (b & BtnUp ? 1 : 0) + (b & BtnRight ? 9 : 0) - (b & BtnLeft ? 9 : 0), 0, std::max(0, n - 1));
    else if (b & BtnA) countItem();
    else if (b & BtnY) addItem();
    else if (b & (BtnZL | BtnZR)) bump(b & BtnZR ? 1 : -1);
    else if ((b & BtnX) && n) { if (pouches[pouch].locked) { say("These can only be viewed."); return; } const auto l = lines[line]; sure("Remove " + l.name + "?", "Remove", [this, l] { s.setCount(pouches[pouch], l, 0); loadPouch(pouch); }); }
    else if (b & BtnB) screen = Menu;
}
void App::drawBag()
{
    g.rect({0, 0, 1280, 720}, NAVY); g.rect({0, 0, 1280, 68}, INDIGO); g.rect({0, 652, 1280, 68}, INDIGO);
    g.text("Bag", 32, 34, 28, WHITE, Left, true); tag(s.view->game, MAROON);
    g.round({32, 88, 268, 548}, 10, INDIGO); g.round({316, 88, 932, 548}, 10, INDIGO);
    for (int i = 0; i < int(pouches.size()); i++) { Rect r{42, 98.f + i * 48, 248, 44}; if (i == pouch) g.round(r, 8, hex(0x8fecfb)); g.text(pouches[i].name, r.x + 16, r.y + 22, 19, i == pouch ? BLACK : WHITE, Left, i == pouch); hit(r, [this, i] { loadPouch(i); }); }
    if (pouches.empty()) return;
    const auto& p = pouches[pouch]; const int n = lines.size(), page = line / 18;
    g.text(p.name, 340, 118, 21, WHITE, Left, true); g.text(p.locked ? "View only" : n > 18 ? "Page " + num(page + 1) + " of " + num((n + 17) / 18) : num(n) + (n == 1 ? " item" : " items"), 1224, 118, 17, PALE, Right);
    if (!n) { g.text("Nothing in this pouch", 782, 340, 21, WHITE, Center, true); if (!p.locked) g.text("Press Y to add something", 782, 374, 17, PALE, Center); }
    for (int i = page * 18; i < std::min(n, page * 18 + 18); i++)
    {
        const int k = i - page * 18; Rect r{328.f + k / 9 * 458, 142.f + k % 9 * 46, 450, 42}; const bool on = i == line;
        g.round(r, 8, on ? hex(0x8fecfb) : hex(0xffffff, 22)); g.text(lines[i].name, r.x + 14, r.y + 21, 18, on ? BLACK : WHITE, Left, on, 300); g.text("x" + num(lines[i].count), r.x + (on && !p.locked ? 388 : 436), r.y + 21, 18, on ? BLACK : WHITE, Right, true);
        hit(r, [this, i] { if (line == i) countItem(); else line = i; });
        if (on && !p.locked) for (int q = 0; q < 2; q++) { Rect z{r.x + (q ? 408 : 300), r.y + 5, 34, 32}; g.round(z, 7, GOLD); g.text(q ? "+" : "−", z.x + 17, z.y + 16, 20, BLACK, Center, true); hit({z.x - 4, r.y, 42, 42}, [this, q] { bump(q ? 1 : -1); }); }
    }
    if (!p.locked) { pill({328, 574, 220, 50}, "Add an item", true, [this] { addItem(); }); pill({562, 574, 220, 50}, "Remove", false, [this] { pressBag(BtnX); }, n); pill({796, 574, 220, 50}, "Set amount", false, [this] { countItem(); }, n); }
    if (p.locked) hints({{"LR", "Pouch"}, {"B", "Back"}}, true); else hints({{"A", "Set amount"}, {"Y", "Add"}, {"X", "Remove"}, {"LR", "Pouch"}, {"B", "Back"}}, true);
}

// ---- settings
std::vector<App::Row> App::settingRows()
{
    std::vector<Row> v; auto b = platform::backups(saves[pick]);
    v.push_back({"Restore a backup", num(b.size()) + (b.size() == 1 ? " backup" : " backups"), {}, [this, b] {
        if (b.empty()) { message = "There are no backups of this save yet. PKSM makes one each time you save."; return; }
        std::vector<std::pair<int, std::string>> o; for (size_t i = 0; i < b.size(); i++) o.push_back({int(i), b[i].label});
        choose("Restore a backup", o, 0, [this, b](int i) {
            sure("Put back the save from " + b[i].label + "? Unsaved changes are lost.", "Restore it", [this, b, i] { work("Restoring. Keep the console on.", [this, b, i] {
                const std::string e = s.restore(b[i].path); if (e.empty()) { pouches = s.editable() ? s.pouches() : pouches; pouch = line = 0; loadBoxes(); }
                message = e.empty() ? "Restored and checked. The save it replaced was backed up too." : e; }); }); }); }});
    if (builtin::made()) v.push_back({"Legality checks run on", legality::computer || !builtin::there() ? std::string("My computer") : "This Switch, PKHeX " + std::string(builtin::version()), [this](int) {
        if (!legality::computer && builtin::there()) legality::computer = true;
        else { legality::computer = false; builtin::allow(); if (!builtin::there()) message = "The built-in checker needs more memory than the Album gives. Open the Homebrew Menu by holding R while you start a game."; }
        saveSettings(); }, {}});
    if (!builtin::there() || legality::computer) v.push_back({"Legality checker's address", checker.empty() ? "Find it automatically" : checker, {}, [this] {
        ask("The address shown in the checker's window. Leave empty to find it automatically", checker, 15, false, [this](std::string t) {
            checker = t; saveSettings(); }); }});
    static const std::vector<std::pair<int, std::string>> langs = {{1, "Japanese"}, {2, "English"}, {3, "French"}, {4, "Italian"}, {5, "German"}, {7, "Spanish"}};
    std::string now = "English"; for (auto& [k, n] : langs) if (k == int(u8(LANG))) now = n;
    v.push_back({"Names shown in", now, {}, [this] { choose("Names of Pokémon, moves and items", langs, int(u8(LANG)), [this](int i) { setLanguage(Language(u8(i))); saveSettings(); loadBoxes(); }); }});
    if (!art) v.push_back({"Pokémon pictures", pictures::state(), {}, [this] {
        if (!pictures::possible()) { message = "Copy art.pak into the switch/pksm folder on the SD card, and open PKSM-NX again. The README at github.com/technicalferdy/pksm-switch says where to get it."; return; }
        if (pictures::have() >= pictures::all()) { message = "You have them all. They are in " + platform::dataFolder() + "pictures.dat."; return; }
        getPictures(); }});
    v.push_back({"Music", !music ? "Off" : platform::songs() ? num(platform::songs()) + (platform::songs() == 1 ? " song" : " songs") : "Add .mp3 files to the music folder", [this](int) { music = !music; platform::playMusic(music); saveSettings(); }, {}});
    v.push_back({"PKSM's folder", platform::dataFolder(), {}, {}});
    v.push_back({"Credits", "Everyone whose work is in PKSM-NX", {}, [this] {
        std::vector<uint8_t> d; readFile(platform::resources() + "credits.txt", d); Report r{4, "Credits", {}}; std::stringstream in(std::string(d.begin(), d.end())); std::string l;
        while (std::getline(in, l)) { if (l.empty()) r.lines.push_back(""); for (auto& w : wrap(l, 19, false, 930)) r.lines.push_back(w); }
        if (d.empty()) message = "The credits aren't in this build. They are in the project's README."; else report = std::move(r); }});
    if (updates::possible())
    {
        const auto st = updates::state(); const std::string n = updates::latest();
        v.push_back({"Updates", st == updates::Looking ? "Looking..." : st == updates::Found ? "PKSM-NX " + n + " is out" : st == updates::Ready ? n + " goes in when you close PKSM-NX" : !lookForUpdates ? "Only when you ask" : "Looked for when PKSM-NX opens", {}, [this] {
            const auto st = updates::state(); if (st == updates::Looking) return;
            if (st == updates::Found) { offerUpdate(); return; }
            if (st == updates::Ready) { tellUpdate = true; return; }
            choose("Updates", {{0, "Look for one now"}, {1, lookForUpdates ? "Don't look when PKSM-NX opens" : "Look when PKSM-NX opens"}}, 0, [this](int i) {
                if (i) { lookForUpdates = !lookForUpdates; saveSettings(); } else { askedForUpdate = true; updates::look(); if (!updates::trouble().empty()) { message = updates::trouble(); askedForUpdate = false; } } }); }});
    }
    v.push_back({"Version", VERSION, {}, [this] { message = "PKSM-NX is an unofficial Switch version of PKSM by FlagBrew, built on PKSM-Core. Free software under the GPLv3. Not connected with Nintendo or FlagBrew."; }});
    return v;
}
void App::drawSettings()
{
    g.rect({0, 0, 1280, 720}, NAVY); g.rect({0, 0, 1280, 68}, INDIGO); g.rect({0, 652, 1280, 68}, INDIGO);
    g.text("Settings", 32, 34, 28, WHITE, Left, true); tag(s.view->game, MAROON);
    g.round({140, 100, 1000, 374}, 10, INDIGO); drawRows(settingRows(), {152, 112, 976, 350});
    hints({{"A", "Choose"}, {"B", "Back"}}, true);
}

// ---- legality
void App::setLanguage(Language l)
{
    static const std::map<int, std::string> folder = {{1, "jpn"}, {3, "fre"}, {4, "ita"}, {5, "ger"}, {7, "spa"}};
    if (auto f = folder.find(int(u8(l))); f != folder.end()) { std::vector<uint8_t> d; if (!readFile(platform::resources() + "i18n/" + f->second + "/species.txt", d)) { l = Language::ENG; say("Those names aren't in this build, so PKSM is using English."); } else i18n::init(l); }
    LANG = l;
}
void App::loadSettings()
{
    std::vector<uint8_t> d; if (!readFile(platform::dataFolder() + "settings.txt", d)) return;
    std::stringstream in(std::string(d.begin(), d.end())); std::string l;
    while (std::getline(in, l))
    {
        const auto e = l.find('='); if (e == std::string::npos) continue; const std::string k = l.substr(0, e), v = l.substr(e + 1);
        if (k == "checker") { for (char c : v) if (checker.size() < 15 && (isdigit((unsigned char)c) || c == '.')) checker += c; }
        if (k == "bank" && !v.empty() && v.find('/') == std::string::npos) s.bankName = v;
        if (k == "checks") legality::computer = v == "computer";
        if (k == "pictures") wantPictures = v;
        if (k == "updates") lookForUpdates = v != "ask";
        if (k == "skip") skipVersion = v;
        if (k == "music") music = v != "off";
        if (k == "names" && v.size() == 1 && strchr("1234577", v[0])) setLanguage(Language(u8(v[0] - '0')));
    }
}
void App::getPictures()
{
    wantPictures = "yes"; saveSettings(); if (const std::string e = pictures::start(); !e.empty()) message = e;
}
void App::offerPictures()
{
    if (art || !pictures::possible() || pictures::have() >= pictures::all() || wantPictures == "no") return;
    if (wantPictures == "yes") { pictures::start(); return; } // without a word when there is no Wi-Fi today
    choose("Get the Pokémon pictures?", {{1, "Download them now"}, {0, "Not now"}}, 1, [this](int i) {
        if (i) { getPictures();}
        else { wantPictures = "no"; saveSettings(); message = "You can get them later in Settings. Until then, Pokémon are shown by their first letters."; } });
}
bool App::downloading() { return pictures::running() || updates::state() == updates::Downloading; }
void App::stopDownload()
{
    if (pictures::running()) { pictures::stop(); wantPictures.clear(); saveSettings(); say("What it has so far is kept"); } // asks again next time
    else { updates::stop(); say("The update was stopped"); }
    downloadSince = 0;
}
void App::drawDownload()
{
    const bool art = pictures::running(); const int at = art ? pictures::have() : updates::percent(), all = art ? std::max(1, pictures::all()) : 100;
    const uint32_t t = SDL_GetTicks(); if (!downloadSince || at < downloadFrom) { downloadSince = t; downloadFrom = at; }
    g.rect({0, 0, 1280, 720}, NAVY); g.rect({0, 0, 1280, 68}, INDIGO); g.rect({0, 652, 1280, 68}, INDIGO);
    g.text(art ? "Getting the Pokémon pictures" : "Getting PKSM-NX " + updates::latest(), 32, 34, 28, WHITE, Left, true);
    g.round({140, 150, 1000, 380}, 10, INDIGO);
    g.text(num(at * 100 / all) + "%", 640, 220, 52, WHITE, Center, true);
    g.round({220, 278, 840, 28}, 14, NAVY); if (const float w = 840.f * at / all; w >= 28) g.round({220, 278, w, 28}, 14, hex(0x8fecfb));
    g.text(art ? pictures::state() : "Downloading", 220, 334, 18, WHITE);
    const uint32_t spent = t - downloadSince; const int done = at - downloadFrom; std::string left = "Working out how long it takes";
    if (spent > 8000 && done > 0) { const uint32_t m = uint32_t(uint64_t(spent) * (all - at) / done / 60000); left = m ? "About " + num(m + 1) + " minutes left" : "Less than a minute left"; }
    g.text(left, 1060, 334, 18, WHITE, Right);
    const char* words[2][2] = {{canRestart() ? "PKSM-NX restarts by itself when this is done." : "The new version goes in when you close PKSM-NX.", "The version you have now is kept as a backup."}, {"They come straight from PokeAPI and PKHeX on GitHub, about 375 MB, just this once.", "You can stop at any time. What has arrived is kept, and it goes on from there."}};
    for (int i = 0; i < 2; i++) g.text(words[art][i], 640, 396 + i * 30, 18, PALE, Center);
    pill({500, 462, 280, 46}, art ? "Do it later" : "Stop", true, [this] { stopDownload(); });
    hints({{"B", art ? "Do it later" : "Stop"}}, true);
}
// The checker can only be closed by leaving through the HOME Menu, so after it has run PKSM can't start itself again.
bool App::canRestart() { return !s.dirty() && !builtin::used() && platform::canRestart(); }
void App::offerUpdate()
{
    const std::string n = updates::latest();
    choose("PKSM-NX " + n + " is out. You have " VERSION ".", {{0, "Download it now"}, {1, "Not now"}, {2, "Skip this version"}}, 0, [this, n](int i) {
        if (i == 2) { skipVersion = n; saveSettings(); }
        if (i == 0) { askedForUpdate = true; updates::download(); if (!updates::trouble().empty()) message = updates::trouble(); } });
}
void App::pumpUpdates()
{
    if (updates::pump()) tellUpdate = true;
    if (!downloading()) downloadSince = 0;
    if (!tellUpdate || downloading() || list || report || typing || later || !message.empty() || script::running()) return; // it can wait
    const auto st = updates::state();
    if (st == updates::Found && !askedForUpdate) { if (updates::latest() == skipVersion) { tellUpdate = false; return; } if (screen != Picker) return; }
    tellUpdate = false;
    if (st == updates::Found) offerUpdate();
    if (st == updates::Ready)
    {
        if (askedForUpdate && canRestart()) { updates::restartAfter(); quit = true; }
        else message = "PKSM-NX " + updates::latest() + " is ready. " + (s.dirty() ? "Save your changes first. " : "") + "It goes in when you close PKSM-NX, and your saves, banks and settings stay as they are. Press + on the first screen to close it, then open it again.";
    }
    if (st == updates::UpToDate && askedForUpdate) message = "PKSM-NX " VERSION " is the latest version.";
    if (st == updates::Failed && askedForUpdate) message = updates::trouble(); // when it looked by itself, no news is fine
    askedForUpdate = false;
}
void App::saveSettings()
{
    const std::string t = "checker=" + checker + "\nchecks=" + (legality::computer ? "computer" : "switch") + "\npictures=" + wantPictures + "\nupdates=" + (lookForUpdates ? "look" : "ask") + "\nskip=" + skipVersion + "\nbank=" + s.bankName + "\nmusic=" + (music ? "on" : "off") + "\nnames=" + num(int(u8(LANG))) + "\n";
    if (!writeFile(platform::dataFolder() + "settings.txt", {t.begin(), t.end()})) message = "Your settings could not be saved to the SD card.";
}
void App::checkOne(const PKX& p)
{
    std::shared_ptr<PKX> c = p.clone(); Session::finish(*c); // what would be saved, without touching the one being edited
    work("Checking. This can take a few seconds.", [this, c] {
        std::vector<std::unique_ptr<PKX>> v; v.push_back(c->clone()); std::vector<legality::Answer> a;
        const std::string e = legality::check(v, checker, a);
        if (!e.empty()) message = e; else showReport(describe(*c).nickname, a[0], {}, [this] { if (screen != Editor) edit(); if (screen == Editor) makeLegal(); });
    });
}
void App::checkBox()
{
    work("Checking the box. This can take a few seconds.", [this] {
        std::vector<std::unique_ptr<PKX>> v; std::vector<std::string> names; std::vector<legality::Answer> a; std::vector<int> slots;
        for (int i = 0; i < 30; i++) if (auto p = s.get({side == 0, box[side], i})) { names.push_back(mons[side][i].egg ? "Egg" : mons[side][i].nickname); v.push_back(std::move(p)); slots.push_back(i); }
        if (v.empty()) { message = "This box is empty."; return; }
        const std::string e = legality::check(v, checker, a);
        if (!e.empty()) message = e; else boxResults(names, a, slots, 0);
    });
}
void App::boxResults(std::vector<std::string> names, std::vector<legality::Answer> a, std::vector<int> slots, int at)
{
    int bad = 0; std::vector<std::pair<int, std::string>> o; // the ones with problems come first
    for (int k : {1, 2, 0}) for (size_t i = 0; i < a.size(); i++) if (a[i].status == k) { bad += k != 0; o.push_back({int(i), names[i] + (k == 1 ? ": not legal" : k == 2 ? ": couldn't check" : ": legal")}); }
    choose(bad ? num(bad) + " of " + num(a.size()) + (bad == 1 ? " needs a look" : " need a look") : "All " + num(a.size()) + " are legal", o, at, [=, this](int i) {
        showReport(names[i], a[i], [=, this] { boxResults(names, a, slots, i); }, [=, this] { slot = slots[i]; edit(); if (screen == Editor) makeLegal(); }); });
}
void App::showReport(const std::string& name, const legality::Answer& a, std::function<void()> back, std::function<void()> fix)
{
    Report r{a.status, name, {}, 0, std::move(back)}; std::stringstream in(a.text); std::string l;
    while (std::getline(in, l)) for (auto& w : wrap(l, 19, false, 900)) r.lines.push_back(w);
    if (a.status == 1 && fix) { r.yes = "Make legal"; r.go = std::move(fix); }
    report = std::move(r);
}
// What is different between two versions of a Pokémon, in words.
static std::vector<std::string> differences(Session& s, const PKX& a, const PKX& b)
{
    auto list = [&](const PKX& p) {
        const std::string k = Bank::kind(p); auto six = [&](auto f) { std::string t; for (int i = 0; i < 6; i++) t += (i ? " / " : "") + num(f(STATS[i])); return t; };
        auto mv = [&](auto f) { std::string t; for (u8 i = 0; i < 4; i++) if (const Move m = f(i); m != Move::None) t += (t.empty() ? "" : ", ") + m.localize(LANG); return t.empty() ? std::string("none") : t; };
        const int item = k == "pk3" ? static_cast<const PK3&>(p).heldItem3() : p.heldItem(); const Mon m = describe(p); char ids[32]; snprintf(ids, sizeof ids, "%06u", unsigned(m.tid));
        std::vector<std::pair<std::string, std::string>> v = {{"Nickname", p.nickname()}, {"Form", num(p.alternativeForm() + 1)}, {"Level", num(p.level())}, {"Gender", m.gender == 0 ? "Male" : m.gender == 1 ? "Female" : "None"}, {"Shiny", m.shiny ? "Yes" : "No"}, {"Nature", m.nature}, {"Ability", p.ability().localize(LANG)},
            {"Held item", item ? s.itemName(item) : "None"}, {"Ball", p.ball().localize(LANG)}, {"Moves", mv([&](u8 i) { return p.move(i); })}, {"IVs", six([&](Stat t) { return int(p.iv(t)); })}};
        if (k == "pb7") v.push_back({"Awakening", six([&](Stat t) { return int(static_cast<const PB7&>(p).awakened(t)); })}); else v.push_back({"EVs", six([&](Stat t) { return int(p.ev(t)); })});
        if (k != "pk3") v.push_back({"Relearn moves", mv([&](u8 i) { return p.relearnMove(i); })});
        if (k == "pk9") { auto& q = static_cast<const PK9&>(p); const u8 t = q.teraTypeOverride() == 19 ? q.teraTypeOriginal() : q.teraTypeOverride(); v.push_back({"Tera type", t == 99 ? "Stellar" : Type(t).localize(LANG)}); }
        v.push_back({"Trainer", m.ot + ", ID " + ids}); v.push_back({"Friendship", num(p.currentFriendship())}); v.push_back({"Level met", num(p.metLevel())});
        return v; };
    const auto x = list(a), y = list(b); std::vector<std::string> out;
    for (size_t i = 0; i < x.size(); i++) if (x[i].second != y[i].second) out.push_back(x[i].first + ": " + x[i].second + "  →  " + y[i].second);
    if (a.metLocation() != b.metLocation() || a.version() != b.version()) out.push_back("Where it was met");
    if (a.PID() != b.PID() || a.encryptionConstant() != b.encryptionConstant()) out.push_back("Its hidden ID numbers");
    if (out.empty()) out.push_back("Only hidden details, such as stats, markings or ribbons");
    return out;
}
void App::makeLegal()
{
    std::shared_ptr<PKX> c = pk->clone(); Session::finish(*c);
    work("Looking for a legal version. This can take a minute.", [this, c] {
        legality::Answer a; std::unique_ptr<PKX> made; const std::string e = legality::fix(*c, checker, a, made);
        if (!e.empty()) { message = e; return; }
        if (!made) { message = a.text; return; }
        Report r{3, describe(*c).nickname, {}, 0, {}}; for (auto& w : wrap(a.text, 19, false, 900)) r.lines.push_back(w);
        r.lines.push_back("");
        for (auto& d : differences(s, *c, *made)) for (auto& w : wrap(d, 19, false, 900)) r.lines.push_back(w);
        std::shared_ptr<PKX> m = std::move(made); r.yes = "Use these changes"; r.go = [this, m] { pk = m->clone(); pkChanged = true; say("Changed. Choose Keep changes if you're happy with it."); }; report = std::move(r);
    });
}
void App::drawReport()
{
    auto& r = *report; g.rect({0, 0, 1280, 720}, hex(0, 190)); g.rect({0, 652, 1280, 68}, NAVY); g.frame({140, 60, 1000, 580}, 14, 4, WHITE, INDIGO);
    const char* word = r.status == 0 ? "Legal" : r.status == 1 ? "Not legal" : r.status == 3 ? "What would change" : "Couldn't check"; const float w = g.width(word, 19, true) + 40;
    g.text(r.title, 172, 104, 25, WHITE, Left, true, 880 - w); if (r.status != 4) { g.round({1108 - w, 84, w, 40}, 20, r.status == 0 ? hex(0x76c266) : r.status == 1 ? hex(0xf08a7a) : GOLD); g.text(word, 1108 - w / 2, 104, 19, BLACK, Center, true); }
    const int n = r.lines.size();
    for (int i = r.at; i < std::min(n, r.at + 13); i++) { bool head = r.status == 4 && !r.lines[i].empty(); for (char c : r.lines[i]) head &= !(c >= 'a' && c <= 'z'); g.text(r.lines[i], 172, 158 + (i - r.at) * 31, 19, head ? hex(0x8fecfb) : WHITE, Left, head); }
    g.text(n > 13 ? "Lines " + num(r.at + 1) + " to " + num(std::min(n, r.at + 13)) + " of " + num(n) : legality::computer || !builtin::there() ? "By PKHeX's rules, on your computer" : "By PKHeX's rules, on this console", 172, 606, 16, PALE);
    if (r.go) pill({820, 578, 288, 48}, r.yes, true, [this] { press(BtnA); });
    std::vector<std::pair<std::string, std::string>> h; if (r.go) h.push_back({"A", r.yes}); if (n > 13) h.push_back({"LR", "Page"}); h.push_back({"B", r.status == 3 ? "Keep it as it was" : "Close"}); hints(h, true);
}

// ---- tools
std::vector<App::Row> App::toolRows()
{
    std::vector<Row> v; auto& sv = s.sav(); const int64_t top = sv.generation() == Generation::THREE || Bank::kind(*sv.emptyPkm()) == "pb8" ? 999999 : 9999999; const bool six = s.sixDigits(); const u32 all = u32(sv.SID()) << 16 | sv.TID(), id = six ? all % 1000000 : sv.TID(), sid = six ? all / 1000000 : sv.SID();
    v.push_back({"Money", num(s.view->money), {}, [this, top] { askNumber("Money", s.view->money, top, [this](int64_t n) { s.sav().money(u32(n)); s.view->money = u32(n); s.changed = true; }); }});
    if (const auto g = sv.generation(); g == Generation::THREE ? sv.version() == GameVersion::E : g != Generation::LGPE && Bank::kind(*sv.emptyPkm()) != "pa8")
    {
        const std::string k = Bank::kind(*sv.emptyPkm()), name = k == "pk9" ? "League Points" : k == "pa9" ? "Ticket points" : k == "pk4" ? "Game Corner coins" : "Battle Points"; const int64_t most = k == "pk9" || k == "pa9" ? 9999999 : k == "pk4" ? 50000 : 9999;
        v.push_back({name, num(sv.BP()), {}, [=, this] { askNumber(name, s.sav().BP(), most, [this](int64_t n) { s.sav().BP(u32(n)); s.changed = true; }); }});
    }
    v.push_back({"Trainer name", sv.otName(), {}, [=, this] { ask("Trainer name", s.sav().otName(), s.sav().generation() == Generation::THREE ? 7 : 12, false, [=, this](std::string t) { if (!t.empty()) s.setTrainer(t, id, sid); }); }});
    v.push_back({"Trainer ID", num(id), {}, [=, this] { askNumber("Trainer ID", id, six ? 999999 : 65535, [=, this](int64_t n) { s.setTrainer("", unsigned(n), sid); }); }});
    v.push_back({"Secret ID", num(sid), {}, [=, this] { askNumber("Secret ID", sid, six ? 4293 : 65535, [=, this](int64_t n) { s.setTrainer("", id, unsigned(n)); }); }});
    v.push_back({"Get every TM", "", {}, [this] { int n = 0; const auto e = s.giveTMs(n); lines.clear(); message = !e.empty() ? e : n ? num(n) + " added to your bag." : "You already have them all."; }});
    v.push_back({"Get one of every Pokémon", "Fills empty slots", {}, [this] { sure("Fill your empty slots with every Pokémon you don't have? They won't be legal as they are.", "Fill them", [this] { work("Making them.", [this] { int n = 0; const auto e = s.livingDex(n); loadBoxes(); message = e.empty() ? num(n) + " added to your boxes." : e; }); }); }});
    v.push_back({"Complete the Pokédex", num(s.view->dexCaught) + " caught", {}, [this] { sure("Mark every Pokémon as caught?", "Complete it", [this] { work("Filling in the Pokédex.", [this] { const int n = s.fillDex(); message = num(n) + " marked as caught."; }); }); }});
    if (!s.unlocks().empty()) v.push_back({"Unlock things in the game", "Fly locations, clothing and more", {}, [this] { auto o = s.unlocks(); choose("Unlock", o, 0, [this, o](int i) { sure("Unlock this: " + o[i].second + "? Only a backup can undo it.", "Unlock it", [this, i] { const int n = s.unlock(i); message = n ? "Done. Choose Save changes in the menu to keep it." : "This save doesn't have that part of the game yet."; }); }); }});
    v.push_back({"Scripts for this game", "By FlagBrew, and your own", {}, [this] { openScripts(); }});
    v.push_back({"Change many at once", "", {}, [this] { batchMenu(); }});
    v.push_back({"Add Pokémon from files", "From the inject folder", {}, [this] { int n = 0, bad = 0; const auto e = s.importFiles(n, bad); loadBoxes(); message = !e.empty() ? e : num(n) + " added to your bank." + (bad ? " " + num(bad) + " files weren't Pokémon PKSM knows." : ""); }});
    return v;
}
void App::batchMenu()
{
    choose("Change which ones?", {{0, "This game box: " + s.gameBoxName(std::min(box[1], s.view->boxes - 1))}, {1, "Every box in the game"}, {2, "This bank box: " + s.bank.boxName(box[0])}, {3, "The whole bank"}}, 0, [this](int w) {
        choose("Change what?", {{0, "Set their level"}, {1, "All IVs to 31"}, {2, "Make them shiny"}, {3, "Make them not shiny"}, {4, "Make them this save's own"}, {5, "Friendship to 255"}, {6, "Restore PP, with 3 PP Ups"}, {7, "Take their items away"}, {8, "Remove nicknames"}, {9, "Change their ball"}}, 0, [this, w](int k) {
            auto go = [this, w](std::function<void(PKX&)> f) { sure("Change them all? Only Pokémon in this game's format are changed.", "Change them", [this, w, f] { work("Changing them.", [this, w, f] { const int n = s.batch(w > 1, w == 0 ? std::min(box[1], s.view->boxes - 1) : w == 2 ? box[0] : -1, f); loadBoxes(); message = num(n) + " changed."; }); }); };
            if (k == 0) askNumber("Level", 100, 100, [go](int64_t n) { go([n](PKX& p) { p.level(u8(std::max<int64_t>(n, p.generation() == Generation::THREE ? 2 : 1))); }); });
            if (k == 1) go([](PKX& p) { for (auto t : STATS) p.iv(t, 31); });
            if (k == 2) go([](PKX& p) { Session::setShiny(p, true); });
            if (k == 3) go([](PKX& p) { Session::setShiny(p, false); });
            if (k == 4) go([this](PKX& p) { s.setMine(p); });
            if (k == 5) go([](PKX& p) { p.currentFriendship(255); });
            if (k == 6) go([](PKX& p) { if (Bank::kind(p) != "pa8") for (u8 i = 0; i < 4; i++) if (p.move(i) != Move::None && Session::maxPP(p, i) > 1) p.PPUp(i, 3); Session::healPP(p); });
            if (k == 7) go([](PKX& p) { if (p.generation() == Generation::THREE) static_cast<PK3&>(p).heldItem3(0); else p.heldItem(0); });
            if (k == 8) go([](PKX& p) { if (!p.nicknamed()) return; Session::defaultName(p, p.species()); });
            if (k == 9) { std::vector<std::pair<int, std::string>> o; for (auto x : s.sav().availableBalls()) if (int(x)) o.push_back({int(x), x.localize(LANG)}); choose("Ball", o, 4, [go](int b) { go([b](PKX& p) { p.ball(Ball(u8(b))); }); }); }
        }); });
}
void App::drawTools()
{
    g.rect({0, 0, 1280, 720}, NAVY); g.rect({0, 0, 1280, 68}, INDIGO); g.rect({0, 652, 1280, 68}, INDIGO);
    g.text("Tools", 32, 34, 28, WHITE, Left, true); tag(s.view->game, MAROON);
    g.round({140, 100, 1000, 474}, 10, INDIGO); drawRows(toolRows(), {152, 112, 976, 450}); g.text("Nothing is written until you choose Save changes in the menu.", 640, 606, 17, PALE, Center);
    hints({{"A", "Choose"}, {"B", "Back"}}, true);
}

// ---- events, from PKHeX's collection
void App::openEvents()
{
    const std::string kind = Bank::kind(*s.sav().emptyPkm()); auto show = [this] { choose("Event Pokémon", events, events[0].first, [this](int i) { takeEvent(i); }); };
    if (eventsFor == kind && !events.empty()) { show(); return; }
    work("Getting the list of events.", [this, kind, show] { std::vector<std::pair<int, std::string>> v; const auto e = legality::events(kind, checker, v); if (!e.empty()) { message = e; return; } if (v.empty()) { message = "PKHeX has no event Pokémon for this game."; return; } events = std::move(v); eventsFor = kind; show(); });
}
void App::takeEvent(int i)
{
    work("Getting it.", [this, i] {
        auto& sv = s.sav(); legality::Trainer t{sv.otName(), u32(sv.SID()) << 16 | sv.TID(), u8(u8(sv.gender())), u8(u8(s.language())), u8(u8(s.create(Species(u16(25)))->version()))}; legality::Answer a; std::unique_ptr<PKX> p;
        const std::string kind = eventsFor, e = legality::event(kind, i, t, checker, a, p); if (!e.empty()) { message = e; return; } if (!p) { message = a.text; return; }
        // first empty place in the game's boxes
        for (int k = s.hasParty() ? 1 : 0; k >= 0; k--) for (int b = 0; b < (k ? s.view->boxes : s.bank.boxes()); b++) for (int q = 0; q < 30; q++) { const Place at{k == 0, b, q}; if (s.canCreate(at).empty()) { const auto r = s.edit(at, *p); if (!r.empty()) { message = r; return; } side = k; box[k] = b; slot = q; loadBoxes(); message = describe(*p).nickname + " is in " + boxName(k, b) + ". " + a.text; return; } }
        message = "There's no empty slot for it.";
    });
}
