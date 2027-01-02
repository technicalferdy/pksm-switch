// Tests editing, the bank and the safe-save steps on made-up saves, including writes that fail on purpose.
#include "session.hpp"
#include "details.hpp"
#include "pkx/PKX.hpp"
#include "utils/i18n.hpp"
#include <cstdio>
#include <filesystem>
#include <map>
#include <set>
namespace fs = std::filesystem; using Bytes = std::vector<uint8_t>;
// A pretend console: one save in memory, which can be told to fail.
static Bytes console; static int failWrites = 0; static bool corrupt = false, backupsFail = false; static std::map<std::string, Bytes> kept; static int writes = 0;
bool platform::readSave(const SaveEntry&, Bytes& o, std::string&) { o = console; return true; }
bool platform::writeSave(const SaveEntry&, const Bytes& d, std::string& e) { writes++; if (failWrites) { failWrites--; console.assign(console.size(), 0xEE); e = "pretend failure"; return false; } console = d; if (corrupt) { corrupt = false; console[1234] ^= 1; } return true; }
bool platform::backup(const SaveEntry&, const Bytes& d, std::string& w) { if (backupsFail) return false; w = "b" + std::to_string(kept.size()); kept[w] = d; return true; }
std::string platform::dataFolder() { return "tmp/"; }
static int bad = 0, done = 0;
#define CHECK(x) do { done++; if (!(x)) { bad++; printf("  FAILED line %d: %s\n", __LINE__, #x); } } while (0)

static void run(const char* file, const char* name, bool moves)
{
    printf("%s\n", name); fs::remove_all("tmp"); fs::create_directories("tmp/dumps"); fs::create_directories("tmp/banks"); fs::create_directories("tmp/inject");
    CHECK(readFile(file, console)); const Bytes first = console; SaveEntry e; e.title = name; e.path = file; std::string b;
    {
        Session s; CHECK(s.open(e) == ""); CHECK(s.editable()); CHECK(!s.dirty());
        auto x = s.view->exportFile(); CHECK(x == first); // opening and exporting with no change gives back the same file
        writes = 0; CHECK(s.save(b) == ""); CHECK(writes == 0);
    }
    Session s; CHECK(s.open(e) == "");
    auto name0 = s.mon({false, 0, 0}).nickname, name1 = s.mon({false, 0, 1}).nickname; const Place g0{false, 0, 0}, g1{false, 0, 1}, k0{true, 0, 0}, k1{true, 3, 7};
    // edit one
    auto p = s.get(g0); p->level(77); p->nickname("Zed"); p->nicknamed(true); p->iv(pksm::Stat::ATK, 31); p->ev(pksm::Stat::SPD, 100); p->nature(pksm::Nature(u8(3)));
    const bool was = p->shiny(); Session::setShiny(*p, !was); CHECK(p->shiny() == !was); Session::setShiny(*p, was); CHECK(p->shiny() == was); Session::setShiny(*p, true); CHECK(p->shiny());
    p->nature(p->nature()); CHECK(s.edit(g0, *p) == ""); CHECK(s.changed);
    { // stats follow an edit: checked against numbers worked out by hand
        auto c = s.get(g0); const std::string k = Bank::kind(*c);
        Session::setSpecies(*c, pksm::Species(u16(6))); c->level(100); c->nature(pksm::Nature(u8(15))); for (int i = 0; i < 6; i++) { c->iv(pksm::Stat(i), 31); c->ev(pksm::Stat(i), 0); }
        c->ev(pksm::Stat::SPATK, 252); c->ev(pksm::Stat::SPD, 252); // Modest Charizard at level 100: 297 HP, 183 Atk, 192 Def, 348 Sp. Atk, 206 Sp. Def, 299 Speed
        if (k == "pk9" || k == "pk3") { const std::pair<pksm::Stat, int> want[] = {{pksm::Stat::HP, 297}, {pksm::Stat::ATK, 183}, {pksm::Stat::DEF, 192}, {pksm::Stat::SPATK, 348}, {pksm::Stat::SPDEF, 206}, {pksm::Stat::SPD, 299}};
            for (auto& [a, n] : want) { CHECK(Session::stat(*c, a) == n); if (Session::stat(*c, a) != n) printf("    stat %d is %d, not %d\n", int(a), Session::stat(*c, a), n); }
            Session::finish(*c); if (c->isParty()) CHECK(c->partyStat(pksm::Stat::SPATK) == 348); }
        for (int n = 0; n < 25; n++) { const bool sh = c->shiny(); const auto g = c->gender(); c->nature(pksm::Nature(u8(n))); CHECK(int(c->nature()) == n && c->shiny() == sh && c->gender() == g); }
    }
    if (moves && Bank::kind(*s.get(g0)) == "pk3") // typed names are filled out with FF, as the games do
    {
        auto c = s.get(g0); Session::setNickname(*c, "Rex"); Session::setTrainerName(*c, "Ann"); auto d = c->rawData();
        CHECK(c->nickname() == "Rex" && c->otName() == "Ann"); for (int i = 3; i < 10; i++) CHECK(d[8 + i] == 0xFF);
        for (int i = 3; i < 7; i++) CHECK(d[0x14 + i] == 0xFF);
    }
    auto q = s.get(g0); CHECK(q->level() == 77 && q->nickname() == "Zed" && q->shiny() && q->iv(pksm::Stat::ATK) == 31); CHECK(s.mon(g1).nickname == name1);
    // copy to the bank, then species change
    CHECK(s.copy(g1, k0) == ""); CHECK(s.mon(k0).nickname == name1); CHECK(s.copy(g1, k0) != "");
    auto t = s.get(k0); const auto sp = pksm::Species(u16(25)); Session::setSpecies(*t, sp); CHECK(s.edit(k0, *t) == "");  CHECK(s.mon(k0).species == 25);
    if (moves)
    {
        CHECK(s.move(g1, k1) == ""); CHECK(s.mon(g1).empty && s.mon(k1).nickname == name1); CHECK(s.move(k1, g0) == ""); CHECK(s.mon(g0).nickname == name1 && s.mon(k1).nickname == "Zed"); CHECK(s.move(g0, k1) == "");
        CHECK(s.mon(g0).nickname == "Zed"); CHECK(s.release({false, 0, 5}) == ""); CHECK(s.mon({false, 0, 5}).empty);
        auto one = s.mon({false, 1, 3}).nickname; CHECK(s.swapBoxes(5, 1) == ""); CHECK(s.mon({true, 5, 3}).nickname == one && s.mon({false, 1, 3}).empty); CHECK(s.swapBoxes(5, 1) == ""); CHECK(s.mon({false, 1, 3}).nickname == one);
        CHECK(s.clearBox(false, 2) == ""); CHECK(s.mon({false, 2, 0}).empty);
    }
    else { CHECK(s.move(g1, k1) == ""); CHECK(s.mon(k1).nickname == name1); CHECK(s.release(k1) == ""); } // tests/lets_go_moves.cpp goes into the rest
    { // a new Pokémon belongs to the save's trainer
        const Place spot{true, 9, 9}; CHECK(s.canCreate(spot) == ""); CHECK(s.canCreate(g0) != ""); auto n = s.create(pksm::Species(u16(25)));
        CHECK(n->TID() == s.sav().TID() && n->SID() == s.sav().SID() && n->otName() == s.sav().otName() && n->otGender() == s.sav().gender() && !n->shiny() && n->level() == 50 && n->species() == pksm::Species(u16(25)));
        CHECK(s.edit(spot, *n) == ""); CHECK(s.mon(spot).ot == s.sav().otName()); CHECK(s.canCreate({false, 0, 5}).empty() == moves); CHECK(s.release(spot) == "");
    }
    // bag
    for (auto& po : s.pouches()) if (!po.locked)
    {
        auto add = s.addable(po); if (add.empty()) { printf("  (%s: nothing to add)\n", po.name.c_str()); continue; }
        const size_t n = s.lines(po).size(); CHECK(s.addItem(po, add[0].first) == ""); auto l = s.lines(po); CHECK(l.size() == n + 1);
        for (auto& i : l) if (i.item == add[0].first) { s.setCount(po, i, 5000); break; }
        for (auto& i : s.lines(po)) if (i.item == add[0].first) CHECK(i.count == s.maxCount(po));
        if (add.size() > 1) { s.addItem(po, add[1].first); auto m = s.lines(po); for (auto& i : m) if (i.item == add[0].first) { s.setCount(po, i, 0); break; } auto r = s.lines(po); CHECK(r.size() == m.size() - 1); bool left = false; for (auto& i : r) { CHECK(i.item != add[0].first); left |= i.item == add[1].first; } CHECK(left); }
    }
    // failures: every one must leave the console holding the original
    auto keep = [&] { return console == first; };
    failWrites = 1; auto m = s.save(b); CHECK(m.find("original back") != std::string::npos); CHECK(keep()); CHECK(s.dirty()); CHECK(kept[b] == first); CHECK(!fs::exists("tmp/banks/Main.pknx"));
    corrupt = true; m = s.save(b); CHECK(m != ""); CHECK(keep());
    backupsFail = true; writes = 0; CHECK(s.save(b) != ""); CHECK(keep() && writes == 0); backupsFail = false;
    console[99] ^= 1; writes = 0; CHECK(s.save(b).find("changed since") != std::string::npos); CHECK(writes == 0); console[99] ^= 1;
    // the real thing, then open it again
    CHECK(s.save(b) == ""); CHECK(!s.dirty()); CHECK(console != first && console.size() == first.size()); CHECK(kept[b] == first);
    Session r; CHECK(r.open(e) == ""); CHECK(r.mon(g0).nickname == "Zed" && r.mon(g0).level == 77 && r.mon(g0).shiny); CHECK(r.mon(k0).species == 25); if (moves) CHECK(r.mon(k1).nickname == name1 && r.mon(g1).empty);
    for (auto& po : s.pouches()) { auto a = s.lines(po), c = r.lines(po); CHECK(a.size() == c.size()); for (size_t i = 0; i < std::min(a.size(), c.size()); i++) CHECK(a[i].item == c[i].item && a[i].count == c[i].count); }
    // put the backup back
    writeFile("tmp/old", first); CHECK(r.restore("tmp/old") == ""); CHECK(keep()); CHECK(r.mon(g0).nickname == name0);
    std::string w; CHECK(r.dump(g0, w) == ""); CHECK(fs::exists("tmp/" + w));
}
// What 0.8 added: the party, groups, sorting, several banks and converting.
static void extras(const char* violet, const char* fire)
{
    printf("Party, groups, sorting and banks\n"); fs::remove_all("tmp"); fs::create_directories("tmp/banks"); fs::create_directories("tmp/inject"); std::string b;
    readFile(fire, console); SaveEntry e; e.title = "FireRed"; e.path = fire; { Session f; CHECK(f.open(e) == ""); CHECK(f.copy({false, 0, 0}, {true, 0, 29}) == ""); CHECK(f.save(b) == ""); }
    readFile(violet, console); e.title = "Violet"; e.path = violet; Session s; CHECK(s.open(e) == "");
    // a FireRed Pokémon goes into Violet only when asked to convert, and a copy leaves the first one alone
    const Place old{true, 0, 29}, spot{false, 20, 0}; CHECK(!s.mon(old).empty); CHECK(s.wouldConvert(old, spot)); CHECK(s.copy(old, spot) != ""); CHECK(s.mon(spot).empty);
    const std::string r = s.copy(old, spot, true); if (r.empty()) { CHECK(s.mon(spot).species == s.mon(old).species); CHECK(Bank::kind(*s.get(spot)) == "pk9"); CHECK(Bank::kind(*s.get(old)) == "pk3"); } else printf("  %s\n", r.c_str());
    // a group moves together, and nothing moves when one of them can't
    std::vector<Place> from, to; std::vector<std::string> names; for (int i = 0; i < 6; i++) { from.push_back({false, 0, i}); to.push_back({true, 2, i + 6}); names.push_back(s.mon(from.back()).nickname); }
    CHECK(s.moveGroup(from, to, false) == ""); for (int i = 0; i < 6; i++) { CHECK(s.mon(from[i]).empty); CHECK(s.mon(to[i]).nickname == names[i]); }
    CHECK(s.moveGroup(to, from, true) == ""); for (int i = 0; i < 6; i++) { CHECK(s.mon(from[i]).nickname == names[i]); CHECK(s.mon(to[i]).nickname == names[i]); }
    { std::vector<Place> f2 = {{true, 0, 29}, {true, 2, 6}}, t2 = {{false, 21, 0}, {false, 21, 1}}; CHECK(s.moveGroup(f2, t2, false) != ""); CHECK(!s.mon(f2[0]).empty && !s.mon(f2[1]).empty && s.mon(t2[1]).empty); }
    // sorting keeps every Pokémon
    auto all = [&] { std::multiset<std::string> v; for (int k = 0; k < s.view->boxes; k++) for (int i = 0; i < 30; i++) if (auto m = s.mon({false, k, i}); !m.empty) v.insert(m.nickname + std::to_string(m.species) + "." + std::to_string(m.level)); return v; };
    const auto before = all(); for (int by = 0; by < int(Session::sortNames().size()); by++) { CHECK(s.sort(false, -1, by, by % 2) == ""); CHECK(all() == before); }
    CHECK(s.sort(false, -1, 0, false) == ""); int last = 0; bool order = true; for (int i = 0; i < 30; i++) if (auto m = s.mon({false, 0, i}); !m.empty) { order &= m.species >= last; last = m.species; } CHECK(order);
    // the party never has a gap, and never becomes empty
    if (s.hasParty())
    {
        const int p = s.partyBox(); auto count = [&] { int n = 0; for (int i = 0; i < 6; i++) n += !s.mon({false, p, i}).empty; return n; }; int n = count();
        while (n > 1) { CHECK(s.move({false, p, 0}, {true, 4, n}) == ""); CHECK(count() == n - 1); CHECK(!s.mon({false, p, 0}).empty); n--; }
        if (n == 1) CHECK(s.move({false, p, 0}, {true, 4, 0}) != "");
    }
    // banks: names, sizes, and more than one
    s.bank.boxName(2, "Shinies"); CHECK(s.bank.resize(2) != ""); CHECK(s.bank.resize(60) == ""); CHECK(s.save(b) == ""); CHECK(s.openBank("Second") == ""); CHECK(s.mon({true, 2, 6}).empty); s.bank.changed = true; CHECK(s.save(b) == "");
    CHECK(s.openBank("Main") == ""); CHECK(s.bank.boxes() == 60 && s.bank.boxName(2) == "Shinies" && s.mon({true, 2, 6}).nickname == names[0]); CHECK(Session::bankNames().size() == 2);
    CHECK(s.deleteBank("Second") == ""); CHECK(Session::bankNames().size() == 1); CHECK(s.renameBank("Mine") == ""); CHECK(s.bankName == "Mine" && s.mon({true, 2, 6}).nickname == names[0]);
    { Session t; t.bankName = "Mine"; CHECK(t.open(e) == ""); CHECK(t.mon({true, 2, 6}).nickname == names[0]); }
}
// What 0.9 added: trades, box names and unlocking. The details were also compared with PKHeX, byte for byte.
static void trades(const char* violet)
{
    printf("Trades, box names and unlocking\n"); fs::remove_all("tmp"); fs::create_directories("tmp/banks"); std::string b;
    readFile(violet, console); SaveEntry e; e.title = "Violet"; e.path = violet; Session s; CHECK(s.open(e) == ""); const std::string me = s.sav().otName();
    auto now = [&](Place p) { return s.get(p)->rawData()[0xC4]; };
    auto p = s.create(pksm::Species::Pikachu); CHECK(p->rawData()[0x20] == p->rawData()[0x21]); p->TID(s.sav().TID() + 1); Session::setTrainerName(*p, "Misty");
    const Place bank{true, 0, 0}, spot{false, 25, 0}, next{false, 25, 1}; CHECK(s.edit(bank, *p) == ""); CHECK(details::holder(*s.get(bank)) == "");
    CHECK(s.copy(bank, spot) == ""); CHECK(details::holder(*s.get(spot)) == me && now(spot) == 1 && s.get(spot)->otName() == "Misty"); CHECK(details::holder(*s.get(bank)) == "");
    CHECK(s.moveGroup({bank}, {next}, false) == ""); CHECK(details::holder(*s.get(next)) == me && now(next) == 1);
    auto q = s.create(pksm::Species::Pikachu); CHECK(s.edit(bank, *q) == ""); CHECK(s.move(bank, spot) == ""); CHECK(details::holder(*s.get(spot)) == "" && now(spot) == 0); // its own trainer's
    for (int i = 0; i < 6; i++) { CHECK(details::mark(*q, i) == 0); details::nextMark(*q, i); details::nextMark(*q, i); } for (int i = 0; i < 6; i++) CHECK(details::mark(*q, i) == 2);
    CHECK(s.renameBox(3, "Sixteen letters!") == ""); CHECK(s.gameBoxName(3) == "Sixteen letters!" && s.gameBoxName(4) != "Sixteen letters!");
    CHECK(s.unlocks().size() == 7); for (auto& [i, n] : s.unlocks()) s.unlock(i);
    CHECK(s.save(b) == ""); Session r; CHECK(r.open(e) == ""); CHECK(r.gameBoxName(3) == "Sixteen letters!"); CHECK(details::holder(*r.get(next)) == me);
}

int main(int c, char** v)
{
    if (c < 4) return 2;
    i18n::init(pksm::Language::ENG);
    run(v[1], "Violet", true); 
    { // a Violet Pokémon must not go into FireRed, and a damaged bank must be left alone
        Bytes d; readFile(v[2], console); SaveEntry e; e.title = "FireRed"; e.path = v[2]; Session s; CHECK(s.open(e) == ""); auto m = s.move({true, 3, 7}, {false, 0, 0}); printf("  %s\n", m.c_str()); CHECK(m.find("converted first") != std::string::npos); CHECK(s.swapBoxes(3, 0) != ""); CHECK(!s.dirty());
        readFile("tmp/banks/Main.pknx", d); d[500] ^= 1; writeFile("tmp/banks/Main.pknx", d); Session t; t.open(e); CHECK(!t.bank.usable()); CHECK(t.copy({false, 0, 0}, {true, 0, 0}) != ""); std::string b; CHECK(t.save(b) == ""); Bytes n; readFile("tmp/banks/Main.pknx", n); CHECK(n == d);
    }
    run(v[2], "FireRed", true); run(v[3], "Let's Go", false);
    extras(v[1], v[2]); trades(v[1]);
    fs::remove_all("tmp"); printf("%d checks, %d failed\n", done, bad); return bad != 0;
}
