// The list picker, typing, storage actions, the editor, the bag and settings.
#include "app.hpp"
#include "pkx/PB7.hpp"
#include "pkx/PK3.hpp"
#include "pkx/PK9.hpp"
#include <cstring>
#include <ctime>

using namespace pksm;
static constexpr auto LANG = Language::ENG;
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
    if (l.big) d += ((b & BtnRight ? 1 : 0) - (b & BtnLeft ? 1 : 0)) * 11 + ((b & BtnR ? 1 : 0) - (b & BtnL ? 1 : 0)) * 22;
    if (d && n) l.at = std::abs(d) == 1 ? (l.at + d + n) % n : std::clamp(l.at + d, 0, n - 1);
    if (b & BtnB) list.reset();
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
    const int per = l.big ? 22 : 10, from = l.at / per * per;
    for (int i = from; i < std::min(n, from + per); i++)
    {
        const int k = i - from; const float cw = l.big ? (w - 56) / 2 : w - 40; Rect r{x + (l.big ? 24 : 20) + (k / 11 && l.big ? cw + 8 : 0), y + 72 + (l.big ? k % 11 : k) * rh, cw, rh - 4};
        if (i == l.at) g.round(r, 8, hex(0x8fecfb));
        g.text(l.all[l.shown[i]].second, r.x + 16, r.y + r.h / 2, 19, i == l.at ? BLACK : WHITE, Left, i == l.at, r.w - 32);
        hit(r, [this, i] { if (list) { list->at = i; pressList(BtnA); } });
    }
    if (l.big) hints({{"A", "Choose"}, {"Y", "Search"}, {"LR", "Page"}, {"B", "Cancel"}}, true); else hints({{"A", "Choose"}, {"B", "Cancel"}}, true);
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
        const std::string e = blocked().empty() ? copying ? s.copy(from, to) : s.move(from, to) : blocked();
        if (e.empty()) held.reset(); // when refused, it stays in hand so another slot can be tried
        show(e); return;
    }
    if (mons[side][slot].empty) { create(); return; }
    if (editing) { edit(); return; }
    if (auto e = blocked(); !e.empty()) { message = e; return; }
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
    o.push_back({8, "Check this whole box"});
    o.push_back({4, "Go to a box"}); o.push_back({5, "Swap this bank box with this game box"}); o.push_back({6, "Release everything in this box"});
    choose(m.empty ? "Empty slot" : m.egg ? "Egg" : m.nickname, o, 0, [this, at, m](int i) {
        if (i == 4)
        {
            std::vector<std::pair<int, std::string>> v; for (int k = 0; k < boxes(side); k++) v.push_back({k, side ? s.view->boxName(k) : "Bank " + num(k + 1)});
            choose("Go to a box", v, box[side], [this](int k) { box[side] = k; loadBoxes(); }); return;
        }
        if (auto e = i == 5 && !s.editable() ? "This save can only be viewed for now." : blocked(); !e.empty()) { message = e; return; }
        if (i == 7) if (auto p = s.get(at)) checkOne(*p);
        if (i == 10) create();
        if (i == 9) { edit(); if (screen == Editor) makeLegal(); }
        if (i == 8) checkBox();
        if (i == 1) startCopy();
        if (i == 2) sure("Release " + (m.egg ? std::string("this egg") : m.nickname) + "?", "Release", [this, at] { show(s.release(at)); });
        if (i == 3) { std::string w; auto e = s.dump(at, w); message = e.empty() ? "Saved as " + w + " in PKSM's folder." : e; }
        if (i == 5) show(s.swapBoxes(box[0], box[1]));
        if (i == 6) sure("Release everything in " + (at.bank ? "Bank " + num(at.box + 1) : s.view->boxName(at.box)) + "?", "Release them all", [this, at] { show(s.clearBox(at.bank, at.box)); });
    });
}
void App::edit()
{
    if (held) return;
    if (mons[side][slot].empty) { create(); return; }
    if (auto e = blocked(); !e.empty()) { message = e; return; }
    pk = s.get(here()); if (!pk) return;
    if (!s.editable() || !s.sameGame(*pk)) { message = "This Pokémon is from a different game. Open a save from that game to edit it."; pk.reset(); return; }
    pkAt = here(); pkChanged = pkNew = false; tab = row = 0; screen = Editor;
}
void App::create()
{
    const Place at = here(); if (auto e = s.canCreate(at); !e.empty()) { message = e; return; }
    std::vector<std::pair<int, std::string>> o; for (auto x : s.sav().availableSpecies()) if (x != Species::None) o.push_back({int(x), x.localize(LANG)});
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
    const float h = std::min(50.f, a.h / v.size()); row = std::clamp<int>(row, 0, v.size() - 1);
    for (int i = 0; i < int(v.size()); i++)
    {
        const Rect r{a.x, a.y + i * h, a.w, h - 2};
        if (i == row) g.round(r, 8, hex(0x8fecfb)); else if (i % 2 == 0) g.round(r, 8, hex(0xffffff, 26));
        const Col c = i == row ? BLACK : WHITE; const float y = r.y + r.h / 2;
        hit(r, [this, i] { row = i; auto v = screen == Settings ? settingRows() : rows(); if (v[i].open) v[i].open(); });
        g.text(v[i].name, r.x + 18, y, 18, c, Left, false, 250);
        g.text(v[i].value, r.x + r.w - (v[i].nudge ? 62 : 20), y, 18, c, Right, true, r.w - 390);
        if (v[i].nudge) for (int k = 0; k < 2; k++)
        {
            const float s0 = std::min(32.f, r.h - 4); Rect q{k ? r.x + r.w - 46 : r.x + 282, y - s0 / 2, 36, s0}; g.round(q, 7, GOLD); g.text(k ? "+" : "−", q.x + 18, y, 20, BLACK, Center, true);
            hit({q.x - 6, r.y, 48, r.h}, [this, i, k] { row = i; auto v = screen == Settings ? settingRows() : rows(); if (v[i].nudge) v[i].nudge(k ? 1 : -1); });
        }
    }
}

// ---- editor
std::vector<App::Row> App::rows() { auto v = tab == 0 ? mainRows() : tab == 1 ? statRows() : tab == 2 ? moveRows() : miscRows(); return v; }
#define DID(...) [=, this] { __VA_ARGS__; pkChanged = true; }
std::vector<App::Row> App::mainRows()
{
    auto* p = pk.get(); std::vector<Row> v; auto& sv = s.sav(); const bool g3 = p->generation() == Generation::THREE;
    auto byName = [](auto& a, auto& b) { return a.second < b.second; };
    v.push_back({"Species", p->species().localize(LANG), {}, [=, this, &sv] {
        std::vector<std::pair<int, std::string>> o; for (auto x : sv.availableSpecies()) if (x != Species::None) o.push_back({int(x), x.localize(LANG)});
        std::sort(o.begin(), o.end(), byName); choose("Species", o, int(p->species()), [=, this](int i) { if (i != int(p->species())) { Session::setSpecies(*p, Species(u16(i))); pkChanged = true; } }); }});
    if (const int n = sv.formCount(p->species()); n > 1 && !g3) v.push_back({"Form", num(p->alternativeForm() + 1) + " of " + num(n), [=, this](int d) { p->alternativeForm(u16((p->alternativeForm() + d + n) % n)); p->setAbility(p->abilityNumber() >> 1); pkChanged = true; }, {}});
    v.push_back({"Nickname", p->nickname(), {}, [=, this] { ask("Nickname. Leave empty for the species name", p->nickname(), g3 ? 10 : 12, false, [=, this](std::string t) {
        const bool own = !t.empty(); if (!own) { t = p->species().localize(p->language()); if (g3) for (auto& c : t) c = toupper((unsigned char)c); }
        Session::setNickname(*p, t); p->nicknamed(own); pkChanged = true; }); }});
    const int low = g3 ? 2 : 1; auto level = [=, this](int l) { p->level(u8(std::clamp(l, low, 100))); pkChanged = true; };
    v.push_back({"Level", num(p->level()), [=](int d) { level(p->level() + d); }, [=, this] { askNumber("Level", p->level(), 100, [=](int64_t l) { level(l); }); }});
    const u8 gt = p->genderType(); const bool both = gt != 0 && gt != 254 && gt != 255;
    v.push_back({"Gender", p->gender() == Gender::Male ? "Male ♂" : p->gender() == Gender::Female ? "Female ♀" : "None", both ? std::function<void(int)>([=, this](int) { const bool sh = p->shiny(); p->gender(p->gender() == Gender::Male ? Gender::Female : Gender::Male); Session::setShiny(*p, sh); pkChanged = true; }) : nullptr, {}});
    if (v.back().nudge) v.back().open = [f = v.back().nudge] { f(1); };
    v.push_back({"Shiny", p->shiny() ? "Yes" : "No", [=, this](int) { Session::setShiny(*p, !p->shiny()); pkChanged = true; }, {}});
    v.push_back({"Nature", p->nature().localize(LANG), {}, [=, this] { std::vector<std::pair<int, std::string>> o; for (int i = 0; i < 25; i++) o.push_back({i, Nature(u8(i)).localize(LANG)}); std::sort(o.begin(), o.end(), byName); choose("Nature", o, int(p->nature()), [=, this](int i) { p->nature(Nature(u8(i))); pkChanged = true; }); }});
    v.push_back({"Ability", p->ability().localize(LANG), {}, [=, this] {
        std::vector<std::pair<int, std::string>> o; int now = 0; for (int i = 0; i < (g3 ? 2 : 3); i++) { auto a = p->abilities(u8(i)); if (a == Ability::None || (i == 1 && a == p->abilities(0))) continue; o.push_back({i, a.localize(LANG) + (i == 2 ? " (hidden)" : "")}); if (a == p->ability()) now = i; }
        choose("Ability", o, now, [=, this](int i) { p->setAbility(u8(i)); pkChanged = true; }); }});
    const int held3 = g3 ? static_cast<PK3*>(p)->heldItem3() : p->heldItem();
    if (Bank::kind(*p) != "pb7" && Bank::kind(*p) != "pa8") // those games have no held items
        v.push_back({"Held item", held3 ? s.itemName(held3) : "None", {}, [=, this, &sv] {
            std::vector<std::pair<int, std::string>> o; std::set<int> seen;
            for (auto& [pouch, l] : sv.validItems()) if (pouch != Sav::Pouch::KeyItem && pouch != Sav::Pouch::Recipe && pouch != Sav::Pouch::RotomPower && pouch != Sav::Pouch::Donut) for (int i : l) if (i && seen.insert(i).second) if (auto n = s.itemName(i); !n.empty()) o.push_back({i, n});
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
    if (k == "pa8") return v; // Legends: Arceus uses effort levels, which the core doesn't read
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
    v.push_back({"Friendship", num(p->currentFriendship()), [=, this](int d) { p->currentFriendship(u8(std::clamp(p->currentFriendship() + d * 5, 0, 255))); pkChanged = true; }, [=, this] { askNumber("Friendship", p->currentFriendship(), 255, [=, this](int64_t n) { p->currentFriendship(u8(n)); pkChanged = true; }); }});
    v.push_back({"Level met", num(p->metLevel()), [=, this](int d) { p->metLevel(u8(std::clamp(p->metLevel() + d, 0, 100))); pkChanged = true; }, [=, this] { askNumber("Level met", p->metLevel(), 100, [=, this](int64_t n) { p->metLevel(u8(n)); pkChanged = true; }); }});
    if (Bank::kind(*p) == "pk9")
    {
        auto* q = static_cast<PK9*>(p); const u8 now = q->teraTypeOverride() == 19 ? q->teraTypeOriginal() : q->teraTypeOverride();
        auto name = [](u8 t) { return t == 99 ? std::string("Stellar") : Type(t).localize(LANG); };
        v.push_back({"Tera type", name(now), {}, [=, this] { std::vector<std::pair<int, std::string>> o; for (int i = 0; i < 18; i++) o.push_back({i, name(u8(i))}); o.push_back({99, "Stellar"}); choose("Tera type", o, now, [=, this](int i) { q->teraTypeOverride(u8(i)); pkChanged = true; }); }});
    }
    return v;
}
void App::keep()
{
    if (!pkChanged) { say("Nothing has been changed."); return; }
    bool moves = false; for (u8 i = 0; i < 4; i++) moves |= pk->move(i) != Move::None; // asked first, because the core fills in a move by itself
    if (!moves) { message = "It doesn't know any moves yet. Add one on the Moves tab, or choose Make legal."; return; }
    Session::fixMoves(*pk);
    const std::string e = s.edit(pkAt, *pk);
    if (!e.empty()) { message = e; return; }
    pkChanged = pkNew = false; screen = Storage; loadBoxes(); say("Changed. Choose Save changes when you're ready to write it.");
}
void App::leaveEditor()
{
    if (!pkChanged) { screen = Storage; return; }
    choose(pkNew ? "Keep this new Pokémon?" : "Keep your changes to this Pokémon?", {{0, "Go on editing"}, {1, "Keep them"}, {2, "Throw them away"}}, 1, [this](int i) { if (i == 1) keep(); if (i == 2) { pkChanged = pkNew = false; screen = Storage; } });
}
void App::drawEditor()
{
    g.rect({0, 0, 1280, 720}, NAVY); g.rect({0, 0, 1280, 68}, INDIGO); g.rect({0, 652, 1280, 68}, INDIGO);
    g.text("Editor", 32, 34, 28, WHITE, Left, true); tag(pkNew ? "New Pokémon" : pkChanged ? "Changed" : pkAt.bank ? "Bank " + num(pkAt.box + 1) : s.view->boxName(pkAt.box), MAROON);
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
    const char* t[] = {"Main", "Stats", "Moves", "Other"};
    for (int i = 0; i < 4; i++) { Rect r{388.f + i * 166, 88, 158, 46}; g.round(r, 8, i == tab ? hex(0x8fecfb) : INDIGO); g.text(t[i], r.x + 79, 111, 19, i == tab ? BLACK : WHITE, Center, true); hit(r, [this, i] { tab = i; row = 0; }); }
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
    if (s.editable()) { const int64_t top = s.sav().generation() == Generation::THREE ? 999999 : 9999999; v.push_back({"Money", num(s.view->money), {}, [this, top] { askNumber("Money", s.view->money, top, [this](int64_t n) { s.sav().money(u32(n)); s.view->money = u32(n); s.changed = true; }); }}); }
    v.push_back({"Restore a backup", num(b.size()) + (b.size() == 1 ? " backup" : " backups"), {}, [this, b] {
        if (b.empty()) { message = "There are no backups of this save yet. PKSM makes one each time you save."; return; }
        std::vector<std::pair<int, std::string>> o; for (size_t i = 0; i < b.size(); i++) o.push_back({int(i), b[i].label});
        choose("Restore a backup", o, 0, [this, b](int i) {
            sure("Put back the save from " + b[i].label + "? Unsaved changes are lost.", "Restore it", [this, b, i] { work("Restoring. Keep the console on.", [this, b, i] {
                const std::string e = s.restore(b[i].path); if (e.empty()) { pouches = s.editable() ? s.pouches() : pouches; pouch = line = 0; loadBoxes(); }
                message = e.empty() ? "Restored and checked. The save it replaced was backed up too." : e; }); }); }); }});
    v.push_back({"Legality checker's address", checker.empty() ? "Find it automatically" : checker, {}, [this] {
        ask("The address shown in the checker's window. Leave empty to find it automatically", checker, 15, false, [this](std::string t) {
            checker = t; const std::string f = platform::dataFolder() + "checker.txt"; if (!writeFile(f, {t.begin(), t.end()})) message = "That could not be saved to the SD card."; }); }});
    v.push_back({"PKSM's folder", platform::dataFolder(), {}, {}});
    v.push_back({"Version", "0.7, unofficial", {}, [this] { message = "An unofficial Switch version of PKSM by FlagBrew, built on PKSM-Core. Free software under the GPLv3. Not connected with Nintendo or FlagBrew."; }});
    return v;
}
void App::drawSettings()
{
    g.rect({0, 0, 1280, 720}, NAVY); g.rect({0, 0, 1280, 68}, INDIGO); g.rect({0, 652, 1280, 68}, INDIGO);
    g.text("Settings", 32, 34, 28, WHITE, Left, true); tag(s.view->game, MAROON);
    g.round({140, 100, 1000, 290}, 10, INDIGO); drawRows(settingRows(), {152, 112, 976, 266});
    hints({{"A", "Choose"}, {"B", "Back"}}, true);
}

// ---- legality
void App::loadChecker()
{
    std::vector<uint8_t> d; if (!readFile(platform::dataFolder() + "checker.txt", d)) return;
    for (uint8_t c : d) if (checker.size() < 15 && (isdigit(c) || c == '.')) checker += char(c);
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
    g.text(r.title, 172, 104, 25, WHITE, Left, true, 880 - w); g.round({1108 - w, 84, w, 40}, 20, r.status == 0 ? hex(0x76c266) : r.status == 1 ? hex(0xf08a7a) : GOLD); g.text(word, 1108 - w / 2, 104, 19, BLACK, Center, true);
    const int n = r.lines.size();
    for (int i = r.at; i < std::min(n, r.at + 13); i++) g.text(r.lines[i], 172, 158 + (i - r.at) * 31, 19, WHITE);
    g.text(n > 13 ? "Lines " + num(r.at + 1) + " to " + num(std::min(n, r.at + 13)) + " of " + num(n) : "By PKHeX's rules, on your computer", 172, 606, 16, PALE);
    if (r.go) pill({820, 578, 288, 48}, r.yes, true, [this] { press(BtnA); });
    std::vector<std::pair<std::string, std::string>> h; if (r.go) h.push_back({"A", r.yes}); if (n > 13) h.push_back({"LR", "Scroll"}); h.push_back({"B", r.status == 3 ? "Keep it as it was" : "Close"}); hints(h, true);
}
