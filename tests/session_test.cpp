// Tests editing, the bank and the safe-save steps on made-up saves, including writes that fail on purpose.
#include "session.hpp"
#include "pkx/PKX.hpp"
#include "utils/i18n.hpp"
#include <cstdio>
#include <filesystem>
#include <map>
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
    printf("%s\n", name); fs::remove_all("tmp"); fs::create_directories("tmp/dumps");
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
    else { CHECK(s.move(g1, k1) != ""); CHECK(s.release(g1) != ""); CHECK(!s.mon(g1).empty); }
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
    failWrites = 1; auto m = s.save(b); CHECK(m.find("original back") != std::string::npos); CHECK(keep()); CHECK(s.dirty()); CHECK(kept[b] == first); CHECK(!fs::exists("tmp/bank.pknx"));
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
int main(int c, char** v)
{
    if (c < 4) return 2;
    i18n::init(pksm::Language::ENG);
    run(v[1], "Violet", true); 
    { // a Violet Pokémon must not go into FireRed, and a damaged bank must be left alone
        Bytes d; readFile(v[2], console); SaveEntry e; e.title = "FireRed"; e.path = v[2]; Session s; CHECK(s.open(e) == ""); auto m = s.move({true, 3, 7}, {false, 0, 0}); printf("  %s\n", m.c_str()); CHECK(m.find("different games") != std::string::npos); CHECK(s.swapBoxes(3, 0) != ""); CHECK(!s.dirty());
        readFile("tmp/bank.pknx", d); d[500] ^= 1; writeFile("tmp/bank.pknx", d); Session t; t.open(e); CHECK(!t.bank.usable()); CHECK(t.copy({false, 0, 0}, {true, 0, 0}) != ""); std::string b; CHECK(t.save(b) == ""); Bytes n; readFile("tmp/bank.pknx", n); CHECK(n == d);
    }
    run(v[2], "FireRed", true); run(v[3], "Let's Go", false);
    fs::remove_all("tmp"); printf("%d checks, %d failed\n", done, bad); return bad != 0;
}
