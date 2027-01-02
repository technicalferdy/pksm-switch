#include "session.hpp"
#include "details.hpp"
#include "sv_data.hpp"
#include "pkx/PK3.hpp"
#include "move_pp.hpp"
#include "places.hpp"
#include "absent.hpp"
#include "pkx/PB7.hpp"
#include "pkx/PB8.hpp"
#include "utils/BDSPTables.hpp"
#include "pkx/PK9.hpp"
#include "utils/DateTime.hpp"
#include "sav/Item.hpp"
#include "sav/SavLGPE.hpp"
#include "sav/Sav8.hpp"
#include <cstring>
#include "utils/i18n.hpp"
#include "utils/random.hpp"
#include <algorithm>
#include <dirent.h>
#include <map>
#include <set>
#include <span>
#include <tuple>
#include <cmath>
#include <cstdio>

using namespace pksm;
static const char* gameOf(const std::string& k)
{
    return k == "pk1" ? "a Gen 1 game" : k == "pk2" ? "a Gen 2 game" : k == "pk4" ? "a Gen 4 game" : k == "pk5" ? "a Gen 5 game" : k == "pk6" ? "a Gen 6 game" : k == "pk7" ? "a Gen 7 game" : k == "pk3" ? "a Gen 3 game" : k == "pb7" ? "Let's Go" : k == "pk8" ? "Sword or Shield" : k == "pa8" ? "Legends: Arceus" : k == "pb8" ? "Brilliant Diamond or Shining Pearl" : k == "pk9" ? "Scarlet or Violet" : k == "pa9" ? "Legends: Z-A" : "another game";
}

std::string Session::open(const SaveEntry& e)
{
    close(); entry = e; std::string err;
    if (!platform::readSave(e, original, err)) return err;
    view = SaveView::open(original, err); if (!view) return err;
    if (view->game.empty()) view->game = e.title;
    if (view->core()) kind = Bank::kind(*sav().emptyPkm());
    if (bankNames().empty()) bankName = "Main";
    bank.load(bankFile(bankName));
    return "";
}
void Session::close() { view.reset(); original.clear(); kind.clear(); changed = false; bank.changed = false; told = false; note.clear(); }

std::unique_ptr<PKX> Session::get(Place p) const
{
    if (p.bank) return bank.get(p.box, p.slot);
    if (p.box == partyBox())
    {
        if (p.slot >= view->core()->partyCount()) return nullptr;
        auto k = view->core()->pkm(u8(p.slot)); if (!k || k->species() == Species::None) return nullptr;
        if (k->isEncrypted()) k->decrypt();
        return k;
    }
    auto* s = view->core(); if (!s || p.box * 30 + p.slot >= s->maxSlot()) return nullptr;
    auto k = s->pkm(u8(p.box), u8(p.slot));
    if (!k || k->species() == Species::None) return nullptr;
    if (k->isEncrypted()) k->decrypt();
    return k;
}
Mon Session::mon(Place p) const
{
    if (!p.bank && p.box != partyBox()) return view->mon(p.box, p.slot);
    auto k = get(p); return k ? describe(*k) : Mon{};
}
std::string Session::check(Place to, const PKX* pk) const
{
    if (to.bank) return bank.usable() ? "" : bank.error;
    if (!editable()) return locked();
    if (to.box == partyBox()) { if (to.slot >= 6) return "A party only has six places."; }
    else if (to.box * 30 + to.slot >= view->core()->maxSlot()) return "That slot doesn't exist in this game.";
    if (!pk) return "";
    if (Bank::kind(*pk) != kind) return std::string("This Pokémon is from ") + gameOf(Bank::kind(*pk)) + ". It has to be converted first.";
    if (!exists(pk->species(), 0) && !exists(pk->species(), pk->alternativeForm())) return pk->species().localize(LANG) + " doesn't exist in this game.";
    return "";
}

// ---- Let's Go keeps all its Pokémon in one list of 1,000 without gaps. The party is six numbers of places in that list,
// with a seventh for the partner. So a change is made first, then those numbers are put right and the gaps closed.
static constexpr u16 NOBODY = 1001; static constexpr int ROW = 1000, PARTNER = 6, EACH = 260, SPIRIT = 0xAC, MOOD = 0xAD;
static SavLGPE& row(Sav& s) { return static_cast<SavLGPE&>(s); }
static std::span<u8> rowAt(Sav& s, int i) { return {&s.rawData()[s.boxOffset(u8(i / 30), u8(i % 30))], size_t(EACH)}; }
static Place rowPlace(int i) { return {false, i / 30, i % 30}; }
static bool rowEmpty(std::span<const u8> d) { return Bank::make("pb7", std::vector<u8>(d.begin(), d.end()).data(), EACH)->species() == Species::None; }
int Session::rowCount() { int n = 0; for (int i = 0; i < ROW; i++) n += !rowEmpty(rowAt(sav(), i)); return n; }
std::string Session::inRow(bool stays, const std::function<std::string()>& change)
{
    if (kind != "pb7") { const bool outer = inside; std::string e; try { e = change(); } catch (...) { inside = outer; throw; } inside = outer; return e; }
    if (inside) return change();
    auto& s = row(sav()); const std::span<u8> all{&s.rawData()[0], s.getLength()}; const std::vector<u8> before(all.begin(), all.end()); const Bank bankBefore = bank; const bool changedBefore = changed;
    const auto was = [&](int i) { return std::span<const u8>(before).subspan(s.boxOffset(u8(i / 30), u8(i % 30)), EACH); };
    const auto undo = [&](std::string e) { std::ranges::copy(before, all.begin()); bank = bankBefore; changed = changedBefore; return e; };
    inside = true; std::string e; try { e = change(); } catch (...) { inside = false; undo(""); throw; }
    inside = false; if (!e.empty()) return undo(e);
    // Where did the party and the partner go?
    std::vector<u8> same(ROW), used(ROW); for (int i = 0; i < ROW; i++) same[i] = std::ranges::equal(was(i), rowAt(s, i));
    std::map<int, int> moved; const int partyBefore = s.partyCount(); const u16 partner = s.partyBoxSlot(PARTNER); std::set<int> left;
    for (u8 k = 0; k <= PARTNER; k++)
    {
        const int i = s.partyBoxSlot(k); if (i >= ROW || same[i]) continue;
        if (!moved.count(i))
        {
            int to = NOBODY; const bool taken = !rowEmpty(rowAt(s, i));
            if (stays && taken) to = i; // edited where it is
            else for (int j = 0; j < ROW && to == NOBODY; j++) if (!same[j] && !used[j] && std::ranges::equal(was(i), rowAt(s, j))) { to = j; used[j] = 1; }
            if (to == NOBODY && i == partner) return undo("Your partner has to stay in the game. Copy it to the bank instead.");
            if (to == NOBODY && taken) to = i; // it changed places with one from the bank, which joins the party instead
            moved[i] = to;
        }
        s.partyBoxSlot(k, u16(moved[i]));
    }
    s.fixParty(); if (partyBefore && !s.partyCount()) return undo("You need at least one Pokémon in your party.");
    // Close the gaps.
    int n = 0; bool gaps = false;
    for (int i = 0; i < ROW; i++)
    {
        if (rowEmpty(rowAt(s, i))) continue;
        if (i != n) { auto a = rowAt(s, i), b = rowAt(s, n); std::swap_ranges(a.begin(), a.end(), b.begin()); gaps = true; for (u8 k = 0; k <= PARTNER; k++) if (s.partyBoxSlot(k) == i) s.partyBoxSlot(k, u16(n)); }
        n++;
    }
    s.boxedPkm(u16(n)); rest(before);
    if (gaps && !told) { told = true; note = "Let's Go has no gaps between Pokémon, so they close up"; }
    return "";
}
// Spirit and mood only change in the party. Everyone else has them at 100, except the partner.
void Session::rest(const std::vector<u8>& before)
{
    auto& s = row(sav());
    for (int i = 0; i < ROW; i++)
    {
        auto d = rowAt(s, i); const size_t at = s.boxOffset(u8(i / 30), u8(i % 30)); bool party = false, was = false;
        for (u8 k = 0; k <= PARTNER; k++) { party |= s.partyBoxSlot(k) == i; u16 o; std::memcpy(&o, &before[0x5A00 + k * 2], 2); was |= o < ROW && std::equal(d.begin(), d.end(), before.begin() + s.boxOffset(u8(o / 30), u8(o % 30))); }
        if (party || (!was && std::equal(d.begin(), d.end(), before.begin() + at))) continue;
        auto p = get(rowPlace(i)); if (!p) continue;
        const int sp = int(p->species()), form = p->alternativeForm(); auto r = p->rawData();
        if ((sp == 25 && form == 8) || (sp == 133 && form == 1) || (r[SPIRIT] == 100 && r[MOOD] == 100)) continue;
        r[SPIRIT] = r[MOOD] = 100; finish(*p); s.pkm(*p, u8(i / 30), u8(i % 30), false);
    }
}
bool Session::inParty(Place p) const
{
    if (p.bank || kind != "pb7" || p.box == partyBox()) return false;
    auto& s = static_cast<const SavLGPE&>(*view->core()); for (u8 k = 0; k < 6; k++) if (s.partyBoxSlot(k) == p.box * 30 + p.slot) return true;
    return false;
}
// Anything between the party and somewhere else.
std::string Session::rowParty(Place a, Place b, bool conv, bool copies)
{
    auto& s = row(sav()); const int n = s.partyCount(); const auto isParty = [&](Place p) { return !p.bank && p.box == partyBox(); };
    if (!get(a)) return "There's nothing in that slot.";
    if (isParty(b) && b.slot >= 6) return "A party only has six places.";
    const int from = isParty(a) ? s.partyBoxSlot(u8(a.slot)) : a.bank ? -1 : a.box * 30 + a.slot; const bool taken = bool(get(b));
    const auto inParty = [&](int i) { for (int k = 0; k < n; k++) if (s.partyBoxSlot(u8(k)) == i) return k; return -1; };
    const auto isPartner = [&](int k) { return s.partyBoxSlot(u8(k)) == s.partyBoxSlot(PARTNER); };
    static const char* STAY = "Your partner has to stay in your party.";
    if (copies && taken) return "Pick an empty slot for the copy.";
    if (isParty(b) && (copies || a.bank)) // a new one for the list
    {
        if (taken) return move(a, rowPlace(s.partyBoxSlot(u8(b.slot))), conv);
        const int to = rowCount(); if (to >= ROW) return "Your boxes are full.";
        return inRow(false, [&] { const std::string e = copies ? copy(a.bank ? a : rowPlace(from), rowPlace(to), conv) : move(a, rowPlace(to), conv); if (e.empty()) s.partyBoxSlot(u8(n), u16(to)); return e; });
    }
    if (b.bank) return move(rowPlace(from), b, conv);
    if (!isParty(b) && copies) return copy(rowPlace(from), b, conv);
    return inRow(false, [&]() -> std::string {
        if (isParty(a) && isParty(b)) // a new order
        {
            const u16 x = s.partyBoxSlot(u8(a.slot));
            if (taken) { s.partyBoxSlot(u8(a.slot), s.partyBoxSlot(u8(b.slot))); s.partyBoxSlot(u8(b.slot), x); }
            else { for (int k = a.slot; k + 1 < n; k++) s.partyBoxSlot(u8(k), s.partyBoxSlot(u8(k + 1))); s.partyBoxSlot(u8(n - 1), x); }
        }
        else if (isParty(b)) // joins the party, and stays in its box
        {
            if (inParty(from) >= 0) return "That Pokémon is already in your party.";
            if (taken && isPartner(b.slot)) return STAY;
            s.partyBoxSlot(u8(taken ? b.slot : n), u16(from));
        }
        else // leaves the party, and stays in its box
        {
            const int to = b.box * 30 + b.slot, k = taken ? inParty(to) : -1;
            if (k >= 0 && k != a.slot) { s.partyBoxSlot(u8(k), u16(from)); s.partyBoxSlot(u8(a.slot), u16(to)); changed = true; return ""; }
            if (isPartner(a.slot)) return STAY;
            if (taken && to != from) s.partyBoxSlot(u8(a.slot), u16(to));
            else { if (n < 2) return "You need at least one Pokémon in your party."; for (int j = a.slot; j + 1 < n; j++) s.partyBoxSlot(u8(j), s.partyBoxSlot(u8(j + 1))); s.partyBoxSlot(u8(n - 1), NOBODY); note = "Out of your party. It's still in its box"; }
        }
        changed = true; return "";
    });
}
// A Pokémon coming in from outside counts as traded, the way the games do it, unless it is this save's own.
void Session::arrive(PKX& pk)
{
    if (!sameGame(pk)) return;
    auto& s = sav(); details::arrive(pk, {s.otName(), s.TID(), s.SID(), s.gender(), language(), version(), s.country(), s.subRegion()}); finish(pk);
}
void Session::put(Place p, const PKX* pk)
{
    if (p.bank) { bank.put(p.box, p.slot, pk); return; }
    if (p.box == partyBox()) { partyPut(p.slot, pk); return; }
    auto& s = sav();
    if (pk && kind == "pb8" && !pk->isParty()) { auto c = pk->partyClone(); finish(*c); s.pkm(*c, u8(p.box), u8(p.slot), false); s.dex(*c); } // its boxes keep the stats too
    else if (pk) { s.pkm(*pk, u8(p.box), u8(p.slot), false); s.dex(*pk); }
    else s.pkm(*s.emptyPkm(), u8(p.box), u8(p.slot), false);
    changed = true;
}
void Session::partyPut(int slot, const PKX* pk)
{
    auto& s = sav(); const int n = s.partyCount(); changed = true;
    if (pk)
    {
        auto c = pk->partyClone(); if (c->isEncrypted()) c->decrypt();
        finish(*c); const int at = std::min(slot, n); s.pkm(*c, u8(at)); if (at == n) s.partyCount(u8(n + 1)); s.dex(*c); return;
    }
    if (slot >= n) return;
    for (int i = slot; i + 1 < n; i++) { auto next = s.pkm(u8(i + 1)); if (next->isEncrypted()) next->decrypt(); s.pkm(*next, u8(i)); } // no gaps
    s.pkm(*s.emptyPkm()->partyClone(), u8(n - 1)); s.partyCount(u8(n - 1));
}
std::string Session::move(Place a, Place b, bool conv)
{
    if (a == b) return "";
    if (kind == "pb7" && ((!a.bank && a.box == partyBox()) || (!b.bank && b.box == partyBox()))) return rowParty(a, b, conv, false);
    if (!inside && !(a.bank && b.bank)) return inRow(false, [&] { inside = true; return move(a, b, conv); });
    auto x = get(a), y = get(b); if (!x) return "There's nothing in that slot.";
    if (!a.bank && a.box == partyBox() && !y && (b.bank || b.box != partyBox()) && sav().partyCount() < 2) return "You need at least one Pokémon in your party.";
    if (!a.bank && a.box == partyBox() && !b.bank && b.box == partyBox() && !y) return ""; // a gap at the end isn't a place
    if (conv && !b.bank) { std::string e; auto c = convert(*x, e); if (!c) return e; x = std::move(c); }
    for (auto& e : {check(b, x.get()), check(a, y.get())}) if (!e.empty()) return e;
    if (a.bank && !b.bank) arrive(*x);
    if (y && b.bank && !a.bank) arrive(*y);
    put(b, x.get()); put(a, y.get()); return "";
}
std::string Session::copy(Place a, Place b, bool conv)
{
    if (kind == "pb7" && ((!a.bank && a.box == partyBox() && !b.bank) || (!b.bank && b.box == partyBox()))) return rowParty(a, b, conv, true);
    if (!inside && !b.bank) return inRow(false, [&] { inside = true; return copy(a, b, conv); });
    auto x = get(a); if (!x) return "There's nothing in that slot.";
    if (get(b)) return "Pick an empty slot for the copy.";
    if (conv && !b.bank) { std::string e; auto c = convert(*x, e); if (!c) return e; x = std::move(c); }
    for (auto& e : {check(b, x.get())}) if (!e.empty()) return e;
    if (a.bank && !b.bank) arrive(*x);
    put(b, x.get()); return "";
}
std::string Session::release(Place p)
{
    if (kind == "pb7" && !p.bank && p.box == partyBox()) { if (!get(p)) return "There's nothing in that slot."; p = rowPlace(row(sav()).partyBoxSlot(u8(p.slot))); }
    if (!inside && !p.bank) return inRow(false, [&] { inside = true; return release(p); });
    if (auto e = check(p, nullptr); !e.empty()) return e;
    if (!p.bank && p.box == partyBox() && sav().partyCount() < 2) return "You need at least one Pokémon in your party.";
    put(p, nullptr); return "";
}
std::string Session::releaseGroup(const std::vector<Place>& v)
{
    if (v.empty()) return "";
    if (!v[0].bank && v[0].box == partyBox()) return "Party Pokémon have to be released one at a time.";
    if (!inside && !v[0].bank) return inRow(false, [&] { inside = true; return releaseGroup(v); }); // in Let's Go the gaps close after the last one, not in between
    for (auto& p : v) if (auto e = check(p, nullptr); !e.empty()) return e;
    const auto inParty = [&](const Place& p) { if (p.bank || kind != "pb7") return false; for (u8 k = 0; k <= PARTNER; k++) if (row(sav()).partyBoxSlot(k) == p.box * 30 + p.slot) return true; return false; };
    for (auto& p : v) if (inParty(p)) note = "Your party stayed"; else if (get(p)) put(p, nullptr);
    return "";
}
std::string Session::clearBox(bool inBank, int box)
{
    if (!inBank && box == partyBox()) return "The party can't be emptied.";
    if (!inside && !inBank) return inRow(false, [&] { inside = true; return clearBox(inBank, box); });
    if (auto e = check({inBank, box, 0}, nullptr); !e.empty()) return e;
    const auto keep = [&](int i) { if (inBank || kind != "pb7") return false; for (u8 k = 0; k <= PARTNER; k++) if (row(sav()).partyBoxSlot(k) == box * 30 + i) { note = "Your party stayed"; return true; } return false; };
    for (int i = 0; i < 30; i++) if (!keep(i) && check({inBank, box, i}, nullptr).empty() && get({inBank, box, i})) put({inBank, box, i}, nullptr);
    return "";
}
std::string Session::swapBoxes(int bankBox, int gameBox)
{
    if (gameBox == partyBox()) return "The party can't be swapped with a whole box.";
    if (!inside) return inRow(false, [&] { inside = true; return swapBoxes(bankBox, gameBox); });
    for (int i = 0; i < 30; i++)
    {
        auto x = get({true, bankBox, i}), y = get({false, gameBox, i});
        for (auto& e : {check({true, bankBox, i}, y.get()), check({false, gameBox, i}, x.get())}) if (!e.empty()) return e;
    }
    for (int i = 0; i < 30; i++)
    {
        const Place p{true, bankBox, i}, q{false, gameBox, i};
        auto x = get(p), y = get(q); if (x) arrive(*x); if (x || y) { put(p, y.get()); put(q, x.get()); }
    }
    return "";
}
std::string Session::edit(Place p, PKX& pk)
{
    if (kind == "pb7" && !p.bank && p.box == partyBox())
    {
        auto& s = row(sav()); const int n = s.partyCount(); if (p.slot < n) return edit(rowPlace(s.partyBoxSlot(u8(p.slot))), pk);
        const int to = rowCount(); if (to >= ROW) return "Your boxes are full.";
        return inRow(true, [&] { const std::string e = edit(rowPlace(to), pk); if (e.empty()) s.partyBoxSlot(u8(n), u16(to)); return e; });
    }
    if (!inside && !p.bank) return inRow(true, [&] { inside = true; return edit(p, pk); });
    if (auto e = check(p, &pk); !e.empty()) return e;
    finish(pk); put(p, &pk); return "";
}
std::string Session::canCreate(Place p) const
{
    if (!editable()) return "This save can only be viewed for now, so PKSM can't make a new Pokémon for it.";
    if (get(p)) return "There's already a Pokémon in that slot.";
    return check(p, nullptr);
}
GameVersion Session::version() const
{
    // FireRed and LeafGreen saves look the same, so go by the game that the save came from.
    if (kind == "pk3" && view->core()->version() == GameVersion::FR) return (entry.title + entry.path).find("Leaf") != std::string::npos ? GameVersion::LG : GameVersion::FR;
    return view->core()->version();
}
Language Session::language() const
{
    auto& s = *view->core(); if (kind != "pk3") return s.language() == Language::None ? Language::ENG : s.language();
    // These two don't store a language, but the trainer's own Pokémon do.
    for (int i = 0; i < s.maxSlot(); i++) if (auto p = get({false, i / 30, i % 30})) if (p->TID() == s.TID() && p->SID() == s.SID() && p->otName() == s.otName() && p->language() != Language::None) return p->language();
    return s.language();
}
std::unique_ptr<PKX> Session::create(Species sp)
{
    auto& s = sav(); auto p = s.emptyPkm()->partyClone(); const auto any = [](u32 most) { return pksm::randomNumber(0, most); };
    p->encryptionConstant(any(0xFFFFFFFE) + 1); p->PID(any(0xFFFFFFFE) + 1);
    setMine(*p);
    p->nature(Nature(u8(any(24)))); if (details::where(*p).holderLanguage) p->rawData()[0x20] = p->rawData()[0x21]; // the core only sets one of the two for Sword and Shield
    p->gender(any(1) ? Gender::Female : Gender::Male);
    p->ball(kind == "pa8" ? Ball::LAPoke : Ball::Poke);
    p->species(sp); defaultName(*p, sp); setSpecies(*p, sp); firstForm(*p); p->level(50); p->metLevel(50); p->metDate(Date::today());
    for (Stat t : {Stat::HP, Stat::ATK, Stat::DEF, Stat::SPD, Stat::SPATK, Stat::SPDEF}) p->iv(t, u16(any(31)));
    p->currentFriendship(p->baseFriendship());
    if (kind == "pk9") { auto& q = static_cast<PK9&>(*p); q.teraTypeOriginal(u8(p->type1())); q.teraTypeOverride(19); }
    auto d = p->rawData(); // positions from PKHeX: no ribbon on show (a zero there is a real ribbon), and it obeys at its own level
    if (kind == "pk8" || kind == "pb8") d[0xE8] = 0xFF; else if (kind == "pa8") d[0xF8] = 0xFF; else if (kind == "pk9" || kind == "pa9") { d[0xD4] = 0xFF; d[0x11F] = 50; }
    setShiny(*p, false); finish(*p); return p;
}
std::string Session::dump(Place p, std::string& where)
{
    auto x = get(p); if (!x) return "There's nothing in that slot.";
    char n[96]; snprintf(n, sizeof n, "%04d %08X.%s", int(x->species()), unsigned(x->PID()), Bank::kind(*x).c_str());
    where = std::string("dumps/") + n;
    const auto r = x->rawData(); const std::vector<uint8_t> d(r.begin(), r.end()); std::vector<uint8_t> was;
    for (int i = 2; i < 100 && readFile(platform::dataFolder() + where, was) && was != d; i++) { snprintf(n, sizeof n, "%04d %08X %d.%s", int(x->species()), unsigned(x->PID()), i, Bank::kind(*x).c_str()); where = std::string("dumps/") + n; } // another one of the same is kept too
    return writeFile(platform::dataFolder() + where, d) ? "" : "The file could not be written to the SD card.";
}

// ---- writing back
bool Session::same(SaveView& a, SaveView& b)
{
    if (a.trainer != b.trainer || a.tid != b.tid || a.money != b.money || a.boxes != b.boxes) return false;
    auto &x = *a.core(), &y = *b.core();
    if (x.partyCount() != y.partyCount()) return false;
    for (int i = 0; i < x.partyCount(); i++)
    {
        auto p = x.pkm(u8(i)), q = y.pkm(u8(i));
        if (p->isEncrypted()) p->decrypt();
        if (q->isEncrypted()) q->decrypt();
        if (!std::ranges::equal(p->rawData(), q->rawData())) return false;
    }
    for (int i = 0; i < x.maxSlot(); i++)
    {
        auto p = x.pkm(u8(i / 30), u8(i % 30)), q = y.pkm(u8(i / 30), u8(i % 30));
        if (p->isEncrypted()) p->decrypt();
        if (q->isEncrypted()) q->decrypt();
        if (!std::ranges::equal(p->rawData(), q->rawData())) return false;
    }
    for (auto& [pouch, n] : x.pouches()) if (pouch != Sav::Pouch::Donut) for (int i = 0; i < n; i++)
    {
        auto p = x.item(pouch, i)->bytes(), q = y.item(pouch, i)->bytes();
        if (!std::ranges::equal(p, q)) return false;
    }
    return true;
}
std::string Session::writeChecked(const std::vector<uint8_t>& out, std::string& backup)
{
    std::string e; std::vector<uint8_t> now;
    if (out.size() != original.size()) return "The new save came out the wrong size, so nothing was written.";
    if (!platform::readSave(entry, now, e)) return e + " Nothing was written.";
    if (now != original) return "The game's save has changed since you opened it, so nothing was written. Go back and open it again.";
    if (!platform::backup(entry, original, backup)) return "The backup could not be made, so nothing was written. Is the SD card full?";
    if (platform::writeSave(entry, out, e) && platform::readSave(entry, now, e) && now == out) { original = out; return ""; }
    std::string e2; // it went wrong part-way: put the original back
    if (platform::writeSave(entry, original, e2) && platform::readSave(entry, now, e2) && now == original) return "The save could not be written, so PKSM put your original back. Nothing is lost. " + e;
    return "The save could not be written, and putting the original back failed too. Don't start the game. Restore this backup with your save manager: " + backup;
}
std::string Session::save(std::string& backup)
{
    std::string e;
    std::vector<uint8_t> out;
    if (changed)
    {
        // First prove PKSM can rewrite the untouched save exactly. If it can't, it doesn't understand this save well enough to change it.
        auto plain = SaveView::open(original, e); const auto back = plain && plain->core() ? plain->exportFile() : std::vector<uint8_t>{};
        // An old save kept as a file on the SD card may be tidied up a little on the way, as long as it holds the same things.
        std::string e2; std::unique_ptr<SaveView> tidy; if (entry.app == 0 && back != original && back.size() == original.size()) tidy = SaveView::open(back, e2);
        if (back != original && !(tidy && tidy->core() && same(*plain, *tidy) && [&] { auto again = tidy->exportFile(); size_t n = 0; for (size_t i = 0; i < back.size(); i++) n += again[i] != back[i]; return n <= 160; }())) // Gen 7 signs its saves with something random
        {
            size_t n = 0, at = 0; for (size_t i = 0; i < std::min(back.size(), original.size()); i++) if (back[i] != original[i] && !n++) at = i;
            char t[200]; snprintf(t, sizeof t, "PKSM can't yet rewrite this save exactly, so nothing was written. Your save is safe. Details: %u bytes differ, first at 0x%X.", unsigned(n), unsigned(at)); return t;
        }
        out = view->exportFile();
        // The result has to open again and hold exactly what is on screen before it goes anywhere near the game.
        auto again = SaveView::open(out, e);
        if (!again || !again->core() || !same(*view, *again)) return "PKSM's own check of the new save failed, so nothing was written. " + e;
    }
    // Bank first: if the game's save then fails, the bank goes back to how it was, so no Pokémon can vanish between the two.
    const std::string file = bankFile(bankName); std::vector<uint8_t> before; const bool had = readFile(file, before), touched = bank.changed;
    if (!bank.save(e)) return e + " Nothing was written to the game.";
    if (changed)
    {
        if (e = writeChecked(out, backup); !e.empty())
        {
            if (touched) { if (had) writeFile(file, before); else remove(file.c_str()); bank.changed = true; }
            return e;
        }
        changed = false;
    }
    return "";
}
std::string Session::restore(const std::string& f)
{
    std::vector<uint8_t> d; std::string e, b;
    if (!readFile(f, d)) return "That backup could not be read.";
    if (!SaveView::open(d, e)) return "That backup doesn't open, so it wasn't used. " + e;
    if (e = writeChecked(d, b); !e.empty()) return e;
    const SaveEntry same = entry; return open(same);
}

// ---- Pokémon helpers
// FireRed and LeafGreen fill the rest of a typed name with FF. The core leaves zeros, which the games never do.
static void fill3(PKX& pk, size_t from, size_t size)
{
    if (pk.generation() != Generation::THREE) return;
    auto d = pk.rawData(); bool end = false;
    for (size_t i = from; i < from + size; i++) { if (d[i] == 0xFF) end = true; if (end) d[i] = 0xFF; }
}
// The names of places depend on the game the Pokémon comes from.
std::vector<std::pair<int, std::string>> Session::places(const PKX& pk)
{
    std::vector<std::pair<int, std::string>> v; auto from = [&](auto& t) { for (auto& p : t) v.push_back({p.id, p.name}); };
    const std::string k = Bank::kind(pk); const int o = int(u8(pk.version())); Generation g = pk.generation();
    if (o == 47 || k == "pa8") { from(PLACES_PLA); return v; }
    if (o == 48 || o == 49 || (k == "pb8" && o < 20)) { from(PLACES_BDSP); return v; }
    if (o == 52 || (k == "pa9" && o < 42)) { from(PLACES_ZA); return v; }
    if (o == 50 || o == 51 || (k == "pk9" && o < 20)) { from(PLACES_SV); return v; }
    if (g > Generation::FIVE || g == Generation::LGPE) g = o >= 44 && o <= 49 ? Generation::EIGHT : o == 42 || o == 43 ? Generation::LGPE : o >= 30 && o <= 41 ? Generation::SEVEN : o >= 24 && o <= 27 ? Generation::SIX : o >= 20 && o <= 23 ? Generation::FIVE : k == "pb7" ? Generation::LGPE : k == "pk6" ? Generation::SIX : k == "pk7" ? Generation::SEVEN : Generation::EIGHT;
    for (auto& [i, n] : i18n::rawLocations(LANG, g)) if (i && !n.empty()) v.push_back({i, n});
    return v;
}
int Session::forms(Species sp) const
{
    if (kind != "pb7") return std::max<int>(1, view->core()->formCount(sp));
    static const std::set<int> alolan = {19, 20, 26, 27, 28, 37, 38, 50, 51, 52, 53, 74, 75, 76, 88, 89, 103, 105}; return alolan.count(int(sp)) ? 2 : 1; // the core has no count for Let's Go
}
bool Session::exists(Species sp, int form) const
{
    const auto& s = *view->core(); if (!s.availableSpecies().count(sp) || (form && form >= forms(sp))) return false;
    auto none = [&](auto& t) { for (auto& a : t) if (a.species == u16(sp) && (a.form == form || a.form == 255)) return true; return false; };
    return !(kind == "pb7" ? none(ABSENT_7B) : kind == "pk8" ? none(ABSENT_8) : kind == "pa8" ? none(ABSENT_8A) : kind == "pk9" ? none(ABSENT_9) : kind == "pa9" ? none(ABSENT_9A) : false);
}
std::vector<Species> Session::species() const { std::vector<Species> v; for (auto x : view->core()->availableSpecies()) for (int f = 0; int(x) && f < forms(x); f++) if (exists(x, f)) { v.push_back(x); break; } return v; }
void Session::firstForm(PKX& pk) const { const int n = forms(pk.species()); if (exists(pk.species(), pk.alternativeForm())) return; for (int f = 0; f < n; f++) if (exists(pk.species(), f)) { pk.alternativeForm(u16(f)); pk.setAbility(pk.abilityNumber() >> 1); return; } }
int Session::maxPP(const PKX& pk, int i)
{
    const std::string k = Bank::kind(pk); const size_t m = size_t(int(pk.move(u8(i))));
    auto from = [m](auto& t) { return m < std::size(t) ? int(t[m]) : 0; };
    const int base = k == "pk3" ? from(PP_3) : k == "pk4" ? from(PP_4) : k == "pk5" ? from(PP_5) : k == "pk6" ? from(PP_6) : k == "pk7" ? from(PP_7) : k == "pb7" ? from(PP_7B) : k == "pk8" ? from(PP_8) : k == "pb8" ? from(PP_8B) : k == "pa8" ? from(PP_8A) : k == "pk9" ? from(PP_9) : k == "pa9" ? from(PP_9A) : -1;
    if (base < 0) return pk.maxPP(u8(i));
    return base * (k == "pa8" ? 5 : 5 + pk.PPUp(u8(i))) / 5;
}
// Z-A keeps a PP value even in an empty move slot, so empty slots get what the game's own list says.
void Session::fixMoves(PKX& pk) { pk.fixMoves(); for (int i = 0; i < 4; i++) if (pk.move(u8(i)) == Move::None) pk.PP(u8(i), u8(maxPP(pk, i))); }
void Session::healPP(PKX& pk) { for (int i = 0; i < 4; i++) pk.PP(u8(i), u8(maxPP(pk, i))); }
void Session::setNickname(PKX& pk, const std::string& n) { pk.nickname(n); fill3(pk, 0x08, 10); }
void Session::setTrainerName(PKX& pk, const std::string& n) { pk.otName(n); fill3(pk, 0x14, 7); if (pk.generation() == Generation::THREE && pk.language() == Language::JPN) pk.rawData()[0x14 + 6] = 0; }

// Let's Go: friendship raises every stat but HP, and awakening points are added on top. These formulas follow PKHeX's PB7.cs.
static int plain7(const PB7& p, Stat s) // before friendship and awakening
{
    const int base = s == Stat::HP ? p.baseHP() : s == Stat::ATK ? p.baseAtk() : s == Stat::DEF ? p.baseDef() : s == Stat::SPATK ? p.baseSpa() : s == Stat::SPDEF ? p.baseSpd() : p.baseSpe();
    const int bit = s == Stat::HP ? 0 : s == Stat::ATK ? 1 : s == Stat::DEF ? 2 : s == Stat::SPATK ? 3 : s == Stat::SPDEF ? 4 : 5, lv = p.level();
    const int n = ((p.rawData()[0xDE] >> bit & 1 ? 31 : p.iv(s)) + 2 * base) * lv / 100;
    if (s == Stat::HP) return n + 10 + lv;
    const int nature = int(u8(p.nature())), up = nature / 5 + 1, down = nature % 5 + 1, v = n + 5;
    const int amp = up == down ? v : up == int(u8(s)) ? v * 110 / 100 : down == int(u8(s)) ? v * 90 / 100 : v;
    return amp * int(((p.currentFriendship() / 255.0f / 10.0f) + 1.0f) * 100.0f) / 100;
}
static int cp7(const PB7& p)
{
    int sum = 0, awake = 0; for (Stat s : {Stat::HP, Stat::ATK, Stat::DEF, Stat::SPD, Stat::SPATK, Stat::SPDEF}) { sum += plain7(p, s); awake += p.awakened(s); }
    float base = sum * 6.0f; base *= p.level(); base /= 100.0f;
    float per = p.level() * 4.0f; per /= 100.0f; per += 2.0f;
    return std::min(10000, int(base) + int(awake * per));
}
struct Grow : PKX { static u32 need(const PKX& p, u8 i) { return (p.*(&Grow::expTable))(i, p.expType()); } };
// Party Pokémon carry their level twice; this is the one worked out from experience.
int Session::trueLevel(const PKX& pk) { u8 i = 1; while (pk.experience() >= Grow::need(pk, i) && ++i < 100) {} return i; }
// For the two newest games the core only reads back the stats stored earlier, so they are worked out here after an edit.
int Session::stat(const PKX& pk, Stat s)
{
    const std::string k = Bank::kind(pk);
    if (k == "pa8") // Legends: Arceus has its own formula and effort levels. This follows PKHeX's PA8.cs.
    {
        static const int MUL[] = {0, 2, 3, 4, 7, 8, 9, 14, 15, 16, 25}; const auto d = pk.rawData(); const int lv = trueLevel(pk);
        const int bit = s == Stat::HP ? 0 : s == Stat::ATK ? 1 : s == Stat::DEF ? 2 : s == Stat::SPATK ? 3 : s == Stat::SPDEF ? 4 : 5;
        const int base = s == Stat::HP ? pk.baseHP() : s == Stat::ATK ? pk.baseAtk() : s == Stat::DEF ? pk.baseDef() : s == Stat::SPATK ? pk.baseSpa() : s == Stat::SPDEF ? pk.baseSpd() : pk.baseSpe();
        const int iv = d[0x13E] >> bit & 1 ? 31 : pk.iv(s), bias = iv >= 31 ? 3 : iv >= 26 ? 2 : iv >= 20 ? 1 : 0;
        const int extra = int(std::round((float(std::sqrt(double(base)) * MUL[std::min(10, d[0xA4 + int(u8(s))] + bias)]) + lv) / 2.5f));
        if (s == Stat::HP) return extra + int(((lv / 100.0f) + 1.0f) * base + lv);
        const int n = int((((lv / 50.0f) + 1.0f) * base) / 1.5f), nature = d[0x21], up = nature / 5 + 1, down = nature % 5 + 1;
        return extra + (up == down ? n : up == int(u8(s)) ? n * 110 / 100 : down == int(u8(s)) ? n * 90 / 100 : n);
    }
    if (k == "pb7") { auto& p = static_cast<const PB7&>(pk); return plain7(p, s) + p.awakened(s); }
    if (k != "pk9" && k != "pa9" && k != "pk8" && k != "pb8") return pk.stat(s);
    const auto d = pk.rawData(); int base = 0, bit = 0; // the bits of the hyper training byte are in the games' order
    switch (s)
    {
        case Stat::HP: base = pk.baseHP(); bit = 0; break;
        case Stat::ATK: base = pk.baseAtk(); bit = 1; break;
        case Stat::DEF: base = pk.baseDef(); bit = 2; break;
        case Stat::SPATK: base = pk.baseSpa(); bit = 3; break;
        case Stat::SPDEF: base = pk.baseSpd(); bit = 4; break;
        case Stat::SPD: base = pk.baseSpe(); bit = 5; break;
    }
    const int iv = d[0x126] >> bit & 1 ? 31 : pk.iv(s), sum = 2 * base + iv + pk.ev(s) / 4, lv = pk.level();
    if (s == Stat::HP) return pk.species() == Species::Shedinja ? 1 : sum * lv / 100 + lv + 10;
    const int nature = d[0x21], up = nature / 5 + 1, down = nature % 5 + 1, n = sum * lv / 100 + 5;
    return up == down ? n : up == int(u8(s)) ? n * 110 / 100 : down == int(u8(s)) ? n * 90 / 100 : n;
}
void Session::finish(PKX& pk)
{
    const std::string k = Bank::kind(pk);
    if (pk.isParty() && (k == "pk9" || k == "pa9" || k == "pk8" || k == "pb8" || k == "pa8" || k == "pb7"))
    {
        pk.partyLevel(u8(trueLevel(pk))); pk.partyCurrHP(u16(stat(pk, Stat::HP)));
        for (Stat s : {Stat::HP, Stat::ATK, Stat::DEF, Stat::SPD, Stat::SPATK, Stat::SPDEF}) pk.partyStat(s, u16(stat(pk, s)));
    }
    else if (pk.isParty()) pk.updatePartyData();
    if (k == "pb7") static_cast<PB7&>(pk).partyCP(u16(cp7(static_cast<PB7&>(pk))));
    pk.refreshChecksum();
}
void Session::setShiny(PKX& pk, bool on)
{
    if (pk.shiny() == on) return;
    pk.shiny(on);
    if (pk.shiny() == on || pk.generation() < Generation::SIX) return;
    // The core leaves this alone for Scarlet/Violet, so change the personality value directly.
    const u32 pid = pk.PID(), low = pid & 0xFFFF;
    pk.PID(on ? (u32(pk.TID() ^ pk.SID() ^ low) << 16 | low) : pid ^ 0x10000000);
}
void Session::defaultName(PKX& pk, Species s) { std::string n = s.localize(pk.language()); if (pk.generation() <= Generation::FOUR) std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return c < 0x80 ? toupper(c) : c; }); setNickname(pk, n); pk.nicknamed(false); }
void Session::setSpecies(PKX& pk, Species s) // the same steps as PKSM's species list
{
    const bool shiny = pk.shiny(), named = pk.nicknamed(); const u8 lv = pk.level();
    if (!named) defaultName(pk, s);
    pk.species(s); pk.alternativeForm(0); pk.setAbility(0);
    const u8 g = pk.genderType(); // some species have only one gender, or none
    const Gender want = g == 255 ? Gender::Genderless : g == 254 ? Gender::Female : g == 0 ? Gender::Male : pk.gender() == Gender::Genderless ? Gender::Male : pk.gender();
    if (pk.generation() != Generation::THREE && pk.gender() != want) pk.gender(want); // in FireRed and LeafGreen it comes from the PID
    pk.PID(PKX::getRandomPID(pk.species(), want, pk.version(), pk.nature(), 0, pk.abilityNumber(), shiny, pk.TSV(), pk.PID(), pk.generation()));
    pk.level(std::clamp<u8>(lv, 1, 100)); setShiny(pk, shiny);
    if (!named) pk.nicknamed(false);
}

// ---- bag
static int idOf(const Item& i)
{
    const auto g = i.generation();
    return g == Generation::ONE ? static_cast<const Item1&>(i).id1() : g == Generation::TWO ? static_cast<const Item2&>(i).id2() : g == Generation::THREE ? static_cast<const Item3&>(i).id3() : i.id();
}
static void setId(Item& i, int id)
{
    const auto g = i.generation();
    if (g == Generation::ONE) static_cast<Item1&>(i).id1(u16(id)); else if (g == Generation::TWO) static_cast<Item2&>(i).id2(u16(id)); else if (g == Generation::THREE) static_cast<Item3&>(i).id3(u16(id)); else i.id(u16(id));
}
std::string Session::itemName(int id) 
{
    const auto g = sav().generation();
    if (kind == "pb8" && id >= 420 && id <= 427) return "TM" + std::to_string(id - 327); // HMs in the other games with these numbers
    return g == Generation::ONE ? i18n::item1(LANG, u8(id)) : g == Generation::TWO ? i18n::item2(LANG, u8(id)) : g == Generation::THREE ? i18n::item3(LANG, u16(id)) : i18n::item(LANG, u16(id));
}
std::vector<Session::Pouch> Session::pouches()
{
    using P = Sav::Pouch;
    static const std::pair<P, const char*> names[] = {{P::NormalItem, "Items"}, {P::KeyItem, "Key Items"}, {P::TM, "TMs"}, {P::Mail, "Mail"}, {P::Medicine, "Medicine"}, {P::Berry, "Berries"}, {P::Ball, "Poké Balls"}, {P::Battle, "Battle Items"}, {P::Candy, "Candy"}, {P::ZCrystals, "Z-Crystals"}, {P::Treasure, "Treasures"}, {P::Ingredient, "Ingredients"}, {P::PCItem, "PC Items"}, {P::RotomPower, "Rotom Powers"}, {P::CatchingItem, "Catching"}, {P::MegaStones, "Mega Stones"}, {P::Recipe, "Recipes"}};
    std::vector<Pouch> v;
    for (auto& [id, n] : sav().pouches())
        for (auto& [k, t] : names) if (k == id)
            v.push_back({id, n, id == P::KeyItem || id == P::ZCrystals || id == P::RotomPower || id == P::MegaStones || id == P::Recipe, id == P::Candy && kind == "pk9" ? "Materials" : t});
    return v;
}
std::vector<Session::Line> Session::lines(const Pouch& p)
{
    std::vector<Line> v; const bool fixed = sav().pouchIndexedByItem(p.id);
    for (int i = 0; i < p.slots; i++)
    {
        auto it = sav().item(p.id, u16(i)); const int id = idOf(*it);
        if (!fixed && id == 0) break;
        if (it->count() > 0 && id) v.push_back({i, id, it->count(), itemName(id)});
    }
    return v;
}
int Session::maxCount(const Pouch& p) { return std::min<int>(sav().maxCount(p.id), sav().item(p.id, 0)->maxCount()); }
std::vector<std::pair<int, std::string>> Session::addable(const Pouch& p)
{
    std::vector<std::pair<int, std::string>> v; auto have = lines(p);
    for (auto& [id, list] : sav().validItems()) if (id == p.id) for (int i : list)
        if (i && std::none_of(have.begin(), have.end(), [&](auto& l) { return l.item == i; }))
            if (auto n = itemName(i); !n.empty() && n.find('?') == std::string::npos) v.push_back({i, n});
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.second < b.second; });
    return v;
}
void Session::setCount(const Pouch& p, const Line& l, int c)
{
    auto it = sav().item(p.id, u16(l.slot)); changed = true;
    if (c > 0) { it->count(u16(std::min(c, maxCount(p)))); sav().item(*it, p.id, u16(l.slot)); return; }
    if (sav().pouchIndexedByItem(p.id)) { it->count(0); sav().item(*it, p.id, u16(l.slot)); return; }
    int s = l.slot; // close the gap, because the game stops reading at the first empty slot
    for (; s + 1 < p.slots; s++) { auto n = sav().item(p.id, u16(s + 1)); if (!idOf(*n)) break; sav().item(*n, p.id, u16(s)); }
    auto e = sav().item(p.id, u16(s)); e->count(0); setId(*e, 0); sav().item(*e, p.id, u16(s));
}
std::string Session::addItem(const Pouch& p, int id)
{
    const bool fixed = sav().pouchIndexedByItem(p.id);
    for (int i = 0; i < p.slots; i++)
    {
        auto it = sav().item(p.id, u16(i)); const int was = idOf(*it);
        if (fixed ? was != id : was != 0) continue;
        if (!fixed) setId(*it, id);
        it->count(1); sav().item(*it, p.id, u16(i)); changed = true; return "";
    }
    return "This pouch is full.";
}

// ---- banks
std::vector<std::string> Session::bankNames()
{
    std::vector<std::string> v;
    if (DIR* d = opendir((platform::dataFolder() + "banks").c_str()))
    {
        while (dirent* e = readdir(d)) { std::string n = e->d_name; if (n.size() > 5 && n.ends_with(".pknx")) v.push_back(n.substr(0, n.size() - 5)); }
        closedir(d);
    }
    std::sort(v.begin(), v.end()); return v;
}
static std::unique_ptr<SaveView> reopen(SaveView& old, const std::vector<uint8_t>& f, std::string& e) { auto v = SaveView::open(f, e); if (v && v->game.empty()) v->game = old.game; return v; }
Session::Snapshot Session::snapshot()
{
    Snapshot b{view->exportFile(), bank, changed};
    if (kind == "pk7") for (int k = 0; k < 3; k++) { const auto f = view->exportFile(); for (size_t i = 0; i < f.size(); i++) if (f[i] != b.file[i]) { if (!b.to || i < b.from) b.from = i; b.to = std::max(b.to, i + 1); } } // Gen 7 signs its saves with something random
    return b;
}
void Session::revert(const Snapshot& b) { std::string e; if (auto v = reopen(*view, b.file, e)) view = std::move(v); bank = b.bank; changed = b.changed; }
std::string Session::settle(const Snapshot& before, bool& same)
{
    const auto out = view->exportFile(); same = out.size() == before.file.size(); for (size_t i = 0; same && i < out.size(); i++) if (i < before.from || i >= before.to) same = out[i] == before.file[i];
    if (same && bank.changed == before.bank.changed) return "";
    std::string e; auto v = reopen(*view, out, e); if (!v || !v->core() || Bank::kind(*v->core()->emptyPkm()) != kind) return "The save can't be read any more after this script. " + e;
    view = std::move(v); changed = changed || !same; return "";
}
std::string Session::openBank(const std::string& n)
{
    if (bank.changed) return "Save your changes first, then switch banks.";
    bankName = n; bank.load(bankFile(n)); return bank.error;
}
std::string Session::deleteBank(const std::string& n)
{
    if (n == bankName) return "That bank is open. Switch to another one first.";
    // Kept as a .bak, so a slip of the finger isn't the end of it.
    const std::string f = bankFile(n), old = f + ".bak"; remove(old.c_str());
    return rename(f.c_str(), old.c_str()) == 0 ? "" : "That bank could not be deleted.";
}
std::string Session::renameBank(const std::string& to)
{
    if (bank.changed) return "Save your changes first, then rename the bank.";
    for (auto& n : bankNames()) if (n == to) return "There's already a bank with that name.";
    std::vector<uint8_t> d; const std::string f = bankFile(bankName), t = bankFile(to);
    if (readFile(f, d) && rename(f.c_str(), t.c_str()) != 0) return "That bank could not be renamed.";
    rename((f + ".bak").c_str(), (t + ".bak").c_str()); bankName = to; bank.load(t); return bank.error;
}

// ---- moving several, sorting and converting
std::string Session::moveGroup(const std::vector<Place>& from, const std::vector<Place>& to, bool copies)
{
    const auto game = [](const std::vector<Place>& v) { return std::any_of(v.begin(), v.end(), [](Place p) { return !p.bank; }); };
    if (!inside && (game(from) || game(to))) return inRow(false, [&] { inside = true; return moveGroup(from, to, copies); });
    std::vector<std::unique_ptr<PKX>> a, b; const auto in = [](const std::vector<Place>& v, Place p) { return std::find(v.begin(), v.end(), p) != v.end(); };
    for (size_t i = 0; i < from.size(); i++)
    {
        if (from[i].box == partyBox() && !from[i].bank) return "Party Pokémon have to be moved one at a time.";
        if (to[i].box == partyBox() && !to[i].bank) return "Party Pokémon have to be moved one at a time.";
        a.push_back(get(from[i])); b.push_back(get(to[i]));
        if (copies && a[i] && b[i]) return "There isn't room for the copies there.";
        for (auto& e : {check(to[i], a[i].get()), copies ? std::string() : check(from[i], b[i].get())}) if (!e.empty()) return e;
    }
    for (size_t i = 0; i < from.size(); i++) { if (a[i] && from[i].bank && !to[i].bank) arrive(*a[i]); if (b[i] && to[i].bank && !from[i].bank) arrive(*b[i]); }
    if (copies) { for (size_t i = 0; i < from.size(); i++) if (a[i]) put(to[i], a[i].get()); return ""; }
    // What is pushed out of the target goes into the places that become free, in order.
    std::vector<std::unique_ptr<PKX>> out; std::vector<Place> room;
    for (size_t i = 0; i < from.size(); i++) { if (!in(from, to[i])) out.push_back(std::move(b[i])); if (!in(to, from[i])) room.push_back(from[i]); }
    for (size_t i = 0; i < from.size(); i++) put(to[i], a[i].get());
    for (size_t i = 0; i < room.size(); i++) put(room[i], out[i].get());
    return "";
}
bool Session::wouldConvert(Place a, Place b) const { if (b.bank || !editable()) return false; auto x = get(a); return x && !sameGame(*x); }
std::string Session::gameName(Place p) const { auto x = get(p); return x ? gameOf(Bank::kind(*x)) : ""; }
std::unique_ptr<PKX> Session::convert(const PKX& pk, std::string& e)
{
    auto& s = sav(); if (sameGame(pk)) return pk.clone();
    e = std::string("There's no way to bring a Pokémon from ") + gameOf(Bank::kind(pk)) + " into this game.";
    if (pk.egg()) { e = "Eggs can't be converted."; return nullptr; }
    // Ask this first: the core looks up the new game's numbers for it, and there are none for one that isn't in the game
    if (pk.generation() > Generation::TWO && !s.availableSpecies().count(pk.species())) { e = pk.species().localize(LANG) + " doesn't exist in this game."; return nullptr; }
    std::unique_ptr<PKX> c; try { c = s.transfer(pk); } catch (const std::exception&) { return nullptr; }
    if (c && kind == "pb8" && Bank::kind(*c) == "pk8") c = PB8::from(static_cast<const PK8&>(*c));
    if (!c || Bank::kind(*c) != kind) return nullptr;
    c = c->partyClone(); if (c->isEncrypted()) c->decrypt();
    // The core works the ability and level out from the plain form, or an old species number. Keep the experience, and the same ability slot.
    c->experience(pk.experience());
    if (pk.generation() >= Generation::SIX && c->generation() >= Generation::SIX) for (u8 n = 0; n < 3; n++) if (pk.abilityNumber() == 1 << n) c->setAbility(n);
    if (!exists(c->species(), 0) && !exists(c->species(), c->alternativeForm())) { e = c->species().localize(LANG) + " doesn't exist in this game."; return nullptr; }
    if (!exists(c->species(), c->alternativeForm())) { e = "This form of " + c->species().localize(LANG) + " doesn't exist in this game."; return nullptr; }
    // Leave behind what this game doesn't have.
    const auto known = s.availableMoves(); int kept = 0;
    for (u8 i = 0; i < 4; i++)
    {
        if (c->move(i) != Move::None && !known.count(c->move(i))) { c->move(i, Move::None); c->PPUp(i, 0); }
        if (c->generation() >= Generation::SIX && !known.count(c->relearnMove(i))) c->relearnMove(i, Move::None);
        kept += c->move(i) != Move::None;
    }
    if (!kept) { e = "None of its moves exist in this game. Give it one that does first."; return nullptr; }
    if (c->generation() != Generation::THREE && c->generation() > Generation::TWO)
    {
        if (!s.availableItems().count(c->heldItem())) c->heldItem(0);
        if (!s.availableAbilities().count(c->ability())) c->setAbility(0);
        if (!s.availableBalls().count(c->ball())) c->ball(Ball::Poke);
    }
    // Let's Go's moves to be reminded of don't count anywhere else, and nothing goes back there, so drop them as Pokémon HOME does.
    if (Bank::kind(pk) == "pb7") for (u8 i = 0; i < 4; i++) c->relearnMove(i, Move::None);
    { // What the core leaves out: its size, the ribbon on show, and the level it obeys at
        const auto &was = details::where(pk), &now = details::where(*c); auto from = pk.rawData(); auto to = c->rawData(); const std::string k = Bank::kind(pk);
        if (now.height && was.height) { to[now.height] = from[was.height]; to[now.weight] = from[was.weight]; if (now.scale) to[now.scale] = from[was.scale ? was.scale : was.height]; }
        if (now.holderName && details::holder(*c).empty()) to[now.holderFriend] = to[now.holderGender] = to[now.holderIsNow] = 0; // nobody to be friends with
        if (k == "pa8" && now.height) // Legends: Arceus. Its own Poké Balls are kept too, as Pokémon HOME does
        {
            to[now.height] = from[0x50]; to[now.weight] = from[0x51]; if (now.scale) to[now.scale] = from[0x52];
            if (kind != "pk7") to[0x124] = from[0x137];
        }
        const auto shown = [](const std::string& x) { return x == "pk8" || x == "pb8" ? 0xE8 : x == "pk9" || x == "pa9" ? 0xD4 : 0; };
        if (const int at = shown(kind)) to[at] = shown(k) ? from[shown(k)] : 0xFF;
        if (kind == "pk9" || kind == "pa9") to[0x11F] = k == "pk9" || k == "pa9" ? from[0x11F] : u8(trueLevel(*c));
    }
    fixMoves(*c); healPP(*c); finish(*c); e.clear(); return c;
}
const std::vector<std::string>& Session::sortNames()
{
    static const std::vector<std::string> v = {"Pokédex number", "Species name", "Level", "Nickname", "Type", "Nature", "Shiny first", "Total IVs", "HP IV", "Attack IV", "Defense IV", "Sp. Atk IV", "Sp. Def IV", "Speed IV", "HP", "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed", "Trainer name", "Trainer ID", "Friendship", "Ball"};
    return v;
}
std::string Session::sort(bool inBank, int box, int by, bool down)
{
    if (!inBank && box == partyBox()) return "The party can't be sorted.";
    if (auto e = check({inBank, std::max(0, box), 0}, nullptr); !e.empty()) return e;
    if (!inside && !inBank) return inRow(false, [&] { inside = true; return sort(inBank, box, by, down); });
    struct Key { std::string text; long number; std::unique_ptr<PKX> pk; }; std::vector<Key> v; std::vector<Place> places;
    static const Stat o[] = {Stat::HP, Stat::ATK, Stat::DEF, Stat::SPATK, Stat::SPDEF, Stat::SPD};
    const int first = box < 0 ? 0 : box, last = box < 0 ? (inBank ? bank.boxes() : view->boxes) - 1 : box;
    for (int b = first; b <= last; b++) for (int i = 0; i < 30; i++)
    {
        const Place p{inBank, b, i}; if (!check(p, nullptr).empty()) continue;
        places.push_back(p); auto k = get(p); if (!k) continue;
        Key q{"", 0, nullptr}; const Mon m = describe(*k);
        if (by == 0) q.number = m.species * 100 + m.form; else if (by == 1) q.text = m.speciesName; else if (by == 2) q.number = m.level; else if (by == 3) q.text = m.nickname;
        else if (by == 4) q.text = m.types[0]; else if (by == 5) q.text = m.nature; else if (by == 6) q.number = !m.shiny; else if (by == 7) for (int x : m.ivs) q.number += x;
        else if (by <= 13) q.number = m.ivs[by - 8]; else if (by <= 19) q.number = stat(*k, o[by - 14]); else if (by == 20) q.text = m.ot; else if (by == 21) q.number = m.tid; else if (by == 22) q.number = k->currentFriendship(); else q.number = m.ball;
        q.pk = std::move(k); v.push_back(std::move(q));
    }
    std::stable_sort(v.begin(), v.end(), [&](const Key& a, const Key& b) { return down ? std::tie(b.text, b.number) < std::tie(a.text, a.number) : std::tie(a.text, a.number) < std::tie(b.text, b.number); });
    for (size_t i = 0; i < places.size(); i++) { if (i < v.size()) put(places[i], v[i].pk.get()); else if (get(places[i])) put(places[i], nullptr); }
    return "";
}

// ---- tools
bool Session::sixDigits() const { const auto g = view->core()->generation(); return g >= Generation::SEVEN; }
void Session::setMine(PKX& p)
{
    auto& s = sav(); const bool shiny = p.shiny();
    if (p.generation() != Generation::ONE) p.version(version());
    p.language(language()); p.TID(s.TID()); p.SID(s.SID()); setTrainerName(p, s.otName()); if (p.generation() != Generation::ONE) p.otGender(s.gender());
    setShiny(p, shiny);
}
void Session::setTrainer(const std::string& n, unsigned tid, unsigned sid)
{
    auto& s = sav(); if (!n.empty()) s.otName(n);
    if (sixDigits()) { const u64 all = std::min<u64>(u64(sid) * 1000000 + tid, 0xFFFFFFFF); s.TID(u16(all)); s.SID(u16(all >> 16)); } else { s.TID(u16(tid)); s.SID(u16(sid)); }
    view->trainer = s.otName(); view->tid = s.displayTID(); changed = true;
}
std::string Session::giveTMs(int& n)
{
    n = 0; bool any = false;
    for (auto& p : pouches()) if (p.id == Sav::Pouch::TM)
    {
        any = true; for (auto& [id, name] : addable(p)) { if (name.starts_with("HM")) continue; if (auto e = addItem(p, id); !e.empty()) return n ? "" : e; n++; }
    }
    return any ? "" : "This game doesn't keep TMs in its bag.";
}
std::string Session::livingDex(int& n)
{
    n = 0; if (!inside) return inRow(true, [&] { inside = true; return livingDex(n); });
    std::set<int> have; std::vector<Place> room; for (int b = 0; b < view->boxes; b++) for (int i = 0; i < 30; i++) { const Place p{false, b, i}; if (!check(p, nullptr).empty()) continue; if (auto k = get(p)) have.insert(int(k->species())); else room.push_back(p); }
    std::vector<Species> need; for (auto sp : species()) if (sp != Species::None && !have.count(int(sp))) need.push_back(sp);
    std::sort(need.begin(), need.end(), [](auto a, auto b) { return int(a) < int(b); });
    if (need.empty()) return "Your boxes already have one of everything.";
    if (need.size() > room.size()) return "That needs " + std::to_string(need.size()) + " empty slots, and your boxes have " + std::to_string(room.size()) + ".";
    for (auto sp : need) { auto p = create(sp); p->move(0, Move::Tackle); healPP(*p); finish(*p); put(room[n++], p.get()); }
    return "";
}
int Session::fillDex()
{
    int n = 0; for (auto sp : species()) if (sp != Species::None) { auto p = create(sp); sav().dex(*p); n++; }
    changed = true; view->dexSeen = sav().dexSeen(); view->dexCaught = sav().dexCaught(); return n;
}
std::string Session::importFiles(int& added, int& skipped)
{
    added = skipped = 0; const std::string dir = platform::dataFolder() + "inject/"; std::vector<std::string> files;
    if (DIR* d = opendir(dir.c_str())) { while (dirent* e = readdir(d)) if (e->d_name[0] != '.') files.push_back(e->d_name); closedir(d); }
    std::sort(files.begin(), files.end()); if (files.empty()) return "There are no files in the inject folder.";
    if (!bank.usable()) return bank.error;
    int at = 0;
    for (auto& f : files)
    {
        std::string k = f.substr(f.find_last_of('.') + 1); for (auto& c : k) c = tolower((unsigned char)c);
        std::vector<uint8_t> d; std::unique_ptr<PKX> p; if (readFile(dir + f, d) && d.size() <= 0x178) p = Bank::make(k, d.data(), d.size());
        if (p && p->isEncrypted()) p->decrypt();
        if (!p || int(p->species()) == 0 || int(p->species()) > 1025) { skipped++; continue; }
        while (at < bank.boxes() * 30 && bank.get(at / 30, at % 30)) at++;
        if (at >= bank.boxes() * 30) return "The bank is full. " + std::to_string(added) + " were added.";
        bank.put(at / 30, at % 30, p.get()); added++;
    }
    return "";
}
int Session::batch(bool inBank, int box, const std::function<void(PKX&)>& f)
{
    int n = 0; if (!inside && !inBank) { inRow(true, [&] { inside = true; n = batch(inBank, box, f); return std::string(); }); return n; }
    const int first = box < 0 ? 0 : box, last = box < 0 ? (inBank ? bank.boxes() : view->boxes) - 1 : box;
    for (int b = first; b <= last; b++) for (int i = 0; i < 30; i++)
    {
        const Place p{inBank, b, i}; auto k = get(p); if (!k || !sameGame(*k) || k->egg()) continue;
        f(*k); if (edit(p, *k).empty()) n++;
    }
    return n;
}

// ---- Scarlet and Violet: what PKHeX's trainer window can unlock
std::vector<std::pair<int, std::string>> Session::unlocks()
{
    if (kind != "pk9") return {};
    return {{0, "Every fly location"}, {1, "Every TM recipe"}, {2, "All clothing"}, {3, "Every ride upgrade"}, {4, "Pull up all the stakes"}, {5, "Every club room coach (Indigo Disk)"}, {6, "Snacksworth's Pokémon (Indigo Disk)"}};
}
int Session::unlock(int which)
{
    if (kind != "pk9") return 0;
    auto& s = static_cast<Sav8&>(sav()); int n = 0;
    auto hash = [](const std::string& t) { u64 h = 0xCBF29CE484222645ull; for (unsigned char c : t) { h ^= c; h *= 0x00000100000001B3ull; } return u32(h); };
    auto yes = [&](u32 key) { if (auto b = s.getBlock(key)) n += b->boolean(true); };
    auto number = [&](u32 key, size_t size, u8 v) { if (auto b = s.getBlock(key)) { u8* d = b->decryptedData(); std::memset(d, 0, size); d[0] = v; n++; } };
    char t[64];
    if (which == 0) for (u32 k : svdata::FLY) yes(k);
    if (which == 1) for (int i = 1; i <= 229; i++) { snprintf(t, sizeof t, "FSYS_UI_WAZA_MACHINE_RELEASE_%03d", i); yes(hash(t)); }
    if (which == 2)
    {
        auto add = [&](const svdata::Clothes& c) {
            auto b = s.getBlock(c.key); if (!b) return; u8* d = b->decryptedData(); size_t at = 0; const size_t size = b->length(); std::set<int> need;
            for (auto [from, to] : c.items) for (int i = from; i <= to; i++) need.insert(i);
            for (; at + 8 <= size; at += 8) { const int i = d[at] | d[at + 1] << 8; if (i == 0xFFFF) break; need.erase(i); }
            for (int i : need) { if (at + 8 > size) break; const u8 line[8] = {u8(i), u8(i >> 8), 0, 0, 1, 0, 0, 0}; std::memcpy(d + at, line, 8); at += 8; n++; } }; // marked as new
        for (auto& c : svdata::CLOTHES) add(c);
        add(svdata::UNIFORM[s.gender() == Gender::Female]);
    }
    if (which == 3) for (auto r : svdata::RIDE) yes(hash("FSYS_RIDE_" + std::string(r) + "_ENABLE"));
    if (which == 4)
    {
        for (int i = 14; i <= 17; i++) for (int f = 1; f <= 8; f++) { snprintf(t, sizeof t, "FEVT_SUB_%03d_KUI_%02d_RELEASE", i, f); yes(hash(t)); }
        for (auto c : {"014_EVENT_STATE_UTHUWA", "015_EVENT_STATE_TSURUGI", "016_EVENT_STATE_MOKKAN", "017_EVENT_STATE_MAGATAMA"}) number(hash("WEVT_SUB_" + std::string(c)), 4, 1);
        for (u32 k : svdata::SHRINES) number(k, 8, 10);
    }
    if (which == 5) for (auto c : svdata::COACHES) yes(hash("FSYS_CLUB_HUD_COACH_" + std::string(c)));
    if (which == 6) for (int i = 13; i <= 37; i++) { snprintf(t, sizeof t, "WEVT_S2_SUB_%03d_STATE", i); number(hash(t), 4, 1); }
    changed |= n > 0; return n;
}
// ---- the names of the game's own boxes
int Session::boxNameLength() const
{
    if (kind == "pk3" || kind == "pk4" || kind == "pk5") return 8;
    if (kind == "pk6" || kind == "pk7" || kind == "pk8" || kind == "pb8" || kind == "pk9" || kind == "pa9") return 16;
    return 0; // the others have no box names
}
std::string Session::renameBox(int box, const std::string& to)
{
    if (!editable()) return locked();
    if (!boxNameLength()) return "This game doesn't let boxes have names.";
    sav().boxName(u8(box), to); changed = true; return "";
}
bool Session::canHold(int id) const { return kind != "pb8" || std::ranges::find(bdsp::HELD, id) != std::end(bdsp::HELD); }
bool Session::canHold(const PKX& p) { const std::string k = Bank::kind(p); return k != "pb7" && k != "pa8"; } // Let's Go and Legends: Arceus have no held items
