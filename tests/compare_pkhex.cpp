// Compares every field PKSM reads or changes with what PKHeX says: compare_pkhex samples.bin samples.txt
#include "session.hpp"
#include "pkx/PB7.hpp"
#include "pkx/PK3.hpp"
#include "pkx/PK8.hpp"
#include "pkx/PK9.hpp"
#include "utils/DateTime.hpp"
#include <functional>
#include <set>
#include "utils/i18n.hpp"
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
using namespace pksm;
int main(int, char** v)
{
    i18n::init(Language::ENG); std::vector<uint8_t> d; readFile(v[1], d); std::ifstream in(v[2]); std::string l; size_t at = 0; std::map<std::string, std::pair<int, std::string>> bad; std::map<std::string, int> n;
    while (std::getline(in, l))
    {
        std::vector<std::string> f; std::stringstream s(l); std::string x; while (std::getline(s, x, '|')) f.push_back(x);
        std::string k((char*)&d[at], 3); uint32_t z; memcpy(&z, &d[at + 3], 4); auto p = Bank::make(k, &d[at + 7], z); at += 7 + z; n[k]++;
        auto is = [&](const char* w, std::string got, std::string want) { if (got != want) { auto& b = bad[k + " " + w]; if (!b.first++) b.second = f[3] + " form " + f[2] + ": PKSM " + got + ", PKHeX " + want; } };
        auto S = [](auto x) { return std::to_string(int(x)); };
        const Stat o[] = {Stat::HP, Stat::ATK, Stat::DEF, Stat::SPATK, Stat::SPDEF, Stat::SPD};
        auto six = [&](auto g) { std::string r; for (auto t : o) r += (r.empty() ? "" : ",") + std::to_string(int(g(t))); return r; };
        auto fields = [&](const PKX& q) {
            std::vector<std::pair<std::string, std::string>> r; auto a = [&](const char* w, std::string g) { r.push_back({w, g}); };
            a("species", q.species().localize(Language::ENG)); if (k != "pk3") a("form", S(q.alternativeForm())); a("level", S(q.level())); a("nature", S(q.nature())); a("ability", q.ability().localize(Language::ENG)); a("gender", S(int(u8(q.gender())))); a("ball", S(q.ball())); a("shiny", S(q.shiny()));
            a("type 1", q.type1().localize(Language::ENG)); a("type 2", q.type2().localize(Language::ENG)); a("stats", six([&](Stat t) { return Session::stat(q, t); })); a("IVs", six([&](Stat t) { return q.iv(t); })); if (k != "pb7") a("EVs", six([&](Stat t) { return q.ev(t); }));
            a("friendship", S(q.currentFriendship())); a("TID", S(q.TID())); a("SID", S(q.SID())); a("max PP", S(Session::maxPP(q, 0)) + "," + S(Session::maxPP(q, 1)) + "," + S(Session::maxPP(q, 2))); a("PP", S(q.PP(0)) + "," + S(q.PP(1)) + "," + S(q.PP(2)));
            a("moves", S(q.move(0)) + "," + S(q.move(1)) + "," + S(q.move(2)) + "," + S(q.move(3))); a("OT gender", S(int(u8(q.otGender())))); a("met level", S(q.metLevel())); a("language", S(q.language())); if (k != "pk3") { a("relearn 1", S(q.relearnMove(0))); a("relearn 4", S(q.relearnMove(3))); }
            a("item", S(k == "pk3" ? static_cast<const PK3&>(q).heldItem3() : q.heldItem())); a("nickname", q.nickname()); a("OT", q.otName()); if (k == "pk9") a("tera", S(static_cast<const PK9&>(q).teraTypeOverride()));
            auto day = [](const Date& d) { char t[12]; snprintf(t, 12, "%04u%02u%02u", unsigned(d.year()), unsigned(d.month()), unsigned(d.day())); return std::string(t); };
            a("met location", S(q.metLocation())); if (k != "pk3") { a("met date", day(q.metDate())); a("egg location", S(q.eggLocation())); a("egg date", day(q.eggDate())); } a("version", S(q.version()));
            if (k != "pk9" && k != "pa9" && k != "pa8" && k != "pb7") a("pokerus", S(q.pkrsStrain()) + "," + S(q.pkrsDays())); if (k <= "pk7" && k != "pb7" && k[1] == 'k') a("hidden power", S(q.hpType())); if (k == "pk8") a("fullness", S(static_cast<const PK8&>(q).fullness()) + "," + S(static_cast<const PK8&>(q).enjoyment())); return r; };
        const std::map<std::string, std::string> want = {{"species", f[3]}, {"form", f[2]}, {"level", f[4]}, {"nature", f[5]}, {"ability", f[6]}, {"gender", f[7]}, {"ball", f[8]}, {"shiny", f[9]}, {"type 1", f[10]}, {"type 2", f[11]}, {"stats", f[12]}, {"IVs", f[13]}, {"EVs", f[14]}, {"friendship", f[15]}, {"TID", f[17]}, {"SID", f[18]}, {"max PP", f[19] + "," + f[20] + "," + f[21]}, {"PP", f[19] + "," + f[20] + "," + f[21]}, {"moves", f[22]}, {"OT gender", f[23]}, {"met level", f[24]}, {"language", f[25]}, {"relearn 1", f[26]}, {"relearn 4", f[27]}, {"item", f[28]}, {"nickname", f[29]}, {"OT", f[30]}, {"tera", f[31]}, {"met location", f[34]}, {"met date", f[35]}, {"egg location", f[36]}, {"egg date", f[37]}, {"version", f[38]}, {"pokerus", f[39] + "," + f[40]}, {"hidden power", std::to_string(std::stoi(f[41]) + 1)}, {"fullness", f[42] + "," + f[43]}};
        const auto base = fields(*p); for (auto& [w, g] : base) is(w.c_str(), g, want.at(w));
        // each editor change must do its one thing and leave the other fields alone
        auto change = [&](const std::string& name, std::string to, std::set<std::string> may, std::function<void(PKX&)> go) {
            auto q = p->clone(); go(*q); auto now = fields(*q);
            for (size_t i = 0; i < now.size(); i++) { if (now[i].first == name) is(("set " + name).c_str(), now[i].second, to); else if (!may.count(now[i].first)) is(("set " + name + " also changed " + now[i].first).c_str(), now[i].second, base[i].second); } };
        const bool g3 = k == "pk3", now9 = k == "pk9" || k == "pa9" || k == "pa8" || k == "pb7";
        change("level", "42", {"stats"}, [](PKX& q) { q.level(42); }); if (!g3) change("nature", "7", {"stats"}, [](PKX& q) { q.nature(Nature(u8(7))); });
        const u8 gt = p->genderType(); if (!g3 && gt != 0 && gt != 254 && gt != 255) change("gender", f[7] == "0" ? "1" : "0", {}, [](PKX& q) { q.gender(q.gender() == Gender::Male ? Gender::Female : Gender::Male); });
        change("ball", "3", {}, [](PKX& q) { q.ball(Ball(u8(3))); }); change("shiny", f[9] == "1" ? "0" : "1", {}, [&](PKX& q) { Session::setShiny(q, !q.shiny()); });
        change("IVs", "31,30,29,28,27,26", {"stats"}, [&](PKX& q) { for (int i = 0; i < 6; i++) q.iv(o[i], 31 - i); }); if (k != "pb7") change("EVs", "1,2,3,4,5,6", {"stats"}, [&](PKX& q) { for (int i = 0; i < 6; i++) q.ev(o[i], i + 1); });
        change("friendship", "99", {"stats"}, [](PKX& q) { q.currentFriendship(99); }); change("OT gender", f[23] == "1" ? "0" : "1", {}, [](PKX& q) { q.otGender(q.otGender() == Gender::Female ? Gender::Male : Gender::Female); }); change("met level", "55", {}, [](PKX& q) { q.metLevel(55); });
        change("nickname", "Rexy", {}, [](PKX& q) { Session::setNickname(q, "Rexy"); q.nicknamed(true); }); change("OT", "Bob", {}, [](PKX& q) { Session::setTrainerName(q, "Bob"); }); change("item", "50", {}, [&](PKX& q) { if (g3) static_cast<PK3&>(q).heldItem3(50); else q.heldItem(50); });
        change("TID", "777", {"shiny"}, [](PKX& q) { q.TID(777); }); if (!g3) { change("relearn 1", "10", {}, [](PKX& q) { q.relearnMove(0, Move(u16(10))); }); change("relearn 4", "12", {}, [](PKX& q) { q.relearnMove(3, Move(u16(12))); }); }
        change("met location", "77", {}, [](PKX& q) { q.metLocation(77); }); if (!g3) { change("met date", "20210909", {}, [](PKX& q) { q.metDate(Date(9, 9, 2021)); }); change("egg location", "66", {}, [](PKX& q) { q.eggLocation(66); }); change("egg date", "20220504", {}, [](PKX& q) { q.eggDate(Date(4, 5, 2022)); }); }
        if (!now9) { change("pokerus", "1,4", {}, [](PKX& q) { q.pkrs(0x14); }); if (k != "pk8" && k != "pb8") change("hidden power", "5", {"IVs", "stats"}, [](PKX& q) { q.hpType(Type(u8(5))); }); }
        if (k == "pk9") change("tera", "9", {}, [](PKX& q) { static_cast<PK9&>(q).teraTypeOverride(9); });
        for (u8 n = 0; n < (g3 ? 2 : 3); n++) if (p->abilities(n) != Ability::None) change("ability", p->abilities(n).localize(Language::ENG), {}, [n](PKX& q) { q.setAbility(n); });
        auto c = p->clone(); c->species(p->species()); Session::finish(*c); auto a = c->rawData(), b = p->rawData(); // writing back what was read must not change a byte
        for (size_t i = 0; i < a.size(); i++) if (a[i] != b[i]) { char t[40]; snprintf(t, 40, "0x%zX", i); is("bytes", t, "same"); break; }
    }
    for (auto& [k, c] : n) printf("%s: %d\n", k.c_str(), c);
    for (auto& [w, b] : bad) printf("MISMATCH %s: %d, e.g. %s\n", w.c_str(), b.first, b.second.c_str());
}
