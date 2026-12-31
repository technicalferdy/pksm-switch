#include "session.hpp"
#include "pkx/PK3.hpp"
#include "move_pp.hpp"
#include "pkx/PB7.hpp"
#include "pkx/PK9.hpp"
#include "utils/DateTime.hpp"
#include "sav/Item.hpp"
#include "sav/SavLGPE.hpp"
#include "utils/i18n.hpp"
#include "utils/random.hpp"
#include <algorithm>
#include <cstdio>

using namespace pksm;
static constexpr auto LANG = Language::ENG;
static const char* gameOf(const std::string& k)
{
    return k == "pk3" ? "FireRed or LeafGreen" : k == "pb7" ? "Let's Go" : k == "pk8" ? "Sword or Shield" : k == "pa8" ? "Legends: Arceus" : k == "pk9" ? "Scarlet or Violet" : k == "pa9" ? "Legends: Z-A" : "another game";
}

std::string Session::open(const SaveEntry& e)
{
    close(); entry = e; std::string err;
    if (!platform::readSave(e, original, err)) return err;
    view = SaveView::open(original, err); if (!view) return err;
    if (view->game.empty()) view->game = e.title;
    if (editable()) kind = Bank::kind(*sav().emptyPkm());
    bank.load(platform::dataFolder() + "bank.pknx");
    return "";
}
void Session::close() { view.reset(); original.clear(); kind.clear(); changed = false; bank.changed = false; }

std::unique_ptr<PKX> Session::get(Place p) const
{
    if (p.bank) return bank.get(p.box, p.slot);
    auto* s = view->core(); if (!s || p.box * 30 + p.slot >= s->maxSlot()) return nullptr;
    auto k = s->pkm(u8(p.box), u8(p.slot));
    if (!k || k->species() == Species::None) return nullptr;
    if (k->isEncrypted()) k->decrypt();
    return k;
}
Mon Session::mon(Place p) const
{
    if (!p.bank) return view->mon(p.box, p.slot);
    auto k = bank.get(p.box, p.slot); return k ? describe(*k) : Mon{};
}
std::string Session::check(Place to, const PKX* pk) const
{
    if (to.bank) return bank.usable() ? "" : bank.error;
    if (!editable()) return "Changing Brilliant Diamond and Shining Pearl saves isn't supported yet.";
    if (to.box * 30 + to.slot >= view->core()->maxSlot()) return "That slot doesn't exist in this game.";
    if (!pk) return "";
    if (Bank::kind(*pk) != kind) return std::string("This Pokémon is from ") + gameOf(Bank::kind(*pk)) + ". Moving Pokémon between different games isn't supported yet.";
    if (view->core()->availableSpecies().count(pk->species()) == 0) return pk->species().localize(LANG) + " doesn't exist in this game.";
    return "";
}
// Let's Go keeps the party inside the boxes and expects no gaps, so its Pokémon can be edited and copied out, not moved.
std::string Session::partyLock(Place p) const
{
    return !p.bank && kind == "pb7" ? "Let's Go keeps your party inside the boxes, so moving or releasing Pokémon there isn't supported yet. You can still edit them, or copy them to the bank." : "";
}
void Session::put(Place p, const PKX* pk)
{
    if (p.bank) { bank.put(p.box, p.slot, pk); return; }
    auto& s = sav();
    if (pk) { s.pkm(*pk, u8(p.box), u8(p.slot), false); s.dex(*pk); }
    else s.pkm(*s.emptyPkm(), u8(p.box), u8(p.slot), false);
    changed = true;
}
std::string Session::move(Place a, Place b)
{
    if (a == b) return "";
    auto x = get(a), y = get(b); if (!x) return "There's nothing in that slot.";
    for (auto& e : {partyLock(a), partyLock(b), check(b, x.get()), check(a, y.get())}) if (!e.empty()) return e;
    put(b, x.get()); put(a, y.get()); return "";
}
std::string Session::copy(Place a, Place b)
{
    auto x = get(a); if (!x) return "There's nothing in that slot.";
    if (get(b)) return "Pick an empty slot for the copy.";
    for (auto& e : {partyLock(b), check(b, x.get())}) if (!e.empty()) return e;
    put(b, x.get()); return "";
}
std::string Session::release(Place p)
{
    for (auto& e : {partyLock(p), check(p, nullptr)}) if (!e.empty()) return e;
    put(p, nullptr); return "";
}
std::string Session::clearBox(bool inBank, int box)
{
    for (auto& e : {partyLock({inBank, box, 0}), check({inBank, box, 0}, nullptr)}) if (!e.empty()) return e;
    for (int i = 0; i < 30; i++) if (check({inBank, box, i}, nullptr).empty() && get({inBank, box, i})) put({inBank, box, i}, nullptr);
    return "";
}
std::string Session::swapBoxes(int bankBox, int gameBox)
{
    for (int i = 0; i < 30; i++)
    {
        auto x = get({true, bankBox, i}), y = get({false, gameBox, i});
        for (auto& e : {partyLock({false, gameBox, i}), check({true, bankBox, i}, y.get()), check({false, gameBox, i}, x.get())}) if (!e.empty()) return e;
    }
    for (int i = 0; i < 30; i++)
    {
        const Place p{true, bankBox, i}, q{false, gameBox, i};
        auto x = get(p), y = get(q); if (x || y) { put(p, y.get()); put(q, x.get()); }
    }
    return "";
}
std::string Session::edit(Place p, PKX& pk)
{
    if (auto e = check(p, &pk); !e.empty()) return e;
    finish(pk); put(p, &pk); return "";
}
std::string Session::canCreate(Place p) const
{
    if (!editable()) return "This save can only be viewed for now, so PKSM can't make a new Pokémon for it.";
    if (get(p)) return "There's already a Pokémon in that slot.";
    if (!p.bank && kind == "pb7") return "Let's Go keeps your party inside the boxes, so adding Pokémon there isn't supported yet.";
    return check(p, nullptr);
}
GameVersion Session::version() const
{
    // FireRed and LeafGreen saves look the same, so go by the game that the save came from.
    if (kind == "pk3") return (entry.title + entry.path).find("Leaf") != std::string::npos ? GameVersion::LG : GameVersion::FR;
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
    p->language(language()); p->version(version());
    p->TID(s.TID()); p->SID(s.SID()); setTrainerName(*p, s.otName()); p->otGender(s.gender());
    p->nature(Nature(u8(any(24)))); p->gender(any(1) ? Gender::Female : Gender::Male);
    p->ball(kind == "pa8" ? Ball::LAPoke : Ball::Poke);
    p->species(sp); setSpecies(*p, sp); p->level(50); p->metLevel(50); p->metDate(Date::today());
    for (Stat t : {Stat::HP, Stat::ATK, Stat::DEF, Stat::SPD, Stat::SPATK, Stat::SPDEF}) p->iv(t, u16(any(31)));
    p->currentFriendship(p->baseFriendship());
    if (kind == "pk9") { auto& q = static_cast<PK9&>(*p); q.teraTypeOriginal(u8(p->type1())); q.teraTypeOverride(19); }
    auto d = p->rawData(); // positions from PKHeX: no ribbon on show (a zero there is a real ribbon), and it obeys at its own level
    if (kind == "pk8") d[0xE8] = 0xFF; else if (kind == "pa8") d[0xF8] = 0xFF; else if (kind == "pk9" || kind == "pa9") { d[0xD4] = 0xFF; d[0x11F] = 50; }
    setShiny(*p, false); finish(*p); return p;
}
std::string Session::dump(Place p, std::string& where)
{
    auto x = get(p); if (!x) return "There's nothing in that slot.";
    char n[96]; snprintf(n, sizeof n, "%04d %08X.%s", int(x->species()), unsigned(x->PID()), Bank::kind(*x).c_str());
    where = std::string("dumps/") + n;
    auto r = x->rawData();
    return writeFile(platform::dataFolder() + where, {r.begin(), r.end()}) ? "" : "The file could not be written to the SD card.";
}

// ---- writing back
bool Session::same(SaveView& a, SaveView& b)
{
    if (a.trainer != b.trainer || a.tid != b.tid || a.money != b.money || a.boxes != b.boxes) return false;
    auto &x = *a.core(), &y = *b.core();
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
        if (back != original)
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
    const std::string file = platform::dataFolder() + "bank.pknx"; std::vector<uint8_t> before; const bool had = readFile(file, before), touched = bank.changed;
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
int Session::maxPP(const PKX& pk, int i)
{
    const std::string k = Bank::kind(pk); const size_t m = size_t(int(pk.move(u8(i))));
    auto from = [m](auto& t) { return m < std::size(t) ? int(t[m]) : 0; };
    const int base = k == "pk3" ? from(PP_3) : k == "pb7" ? from(PP_7B) : k == "pk8" ? from(PP_8) : k == "pa8" ? from(PP_8A) : k == "pk9" ? from(PP_9) : from(PP_9A);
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
// For the two newest games the core only reads back the stats stored earlier, so they are worked out here after an edit.
int Session::stat(const PKX& pk, Stat s)
{
    const std::string k = Bank::kind(pk);
    if (k == "pa8") return -1;
    if (k == "pb7") { auto& p = static_cast<const PB7&>(pk); return plain7(p, s) + p.awakened(s); }
    if (k != "pk9" && k != "pa9" && k != "pk8") return pk.stat(s);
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
    if (pk.isParty() && (k == "pk9" || k == "pa9" || k == "pk8" || k == "pb7"))
    {
        pk.partyLevel(pk.level()); pk.partyCurrHP(u16(stat(pk, Stat::HP)));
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
void Session::setSpecies(PKX& pk, Species s) // the same steps as PKSM's species list
{
    const bool shiny = pk.shiny(), named = pk.nicknamed(); const u8 lv = pk.level();
    if (!named) { std::string n = s.localize(pk.language()); if (pk.generation() <= Generation::FOUR) std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return c < 0x80 ? toupper(c) : c; }); setNickname(pk, n); }
    pk.species(s); pk.alternativeForm(0); pk.setAbility(0);
    const u8 g = pk.genderType(); // some species have only one gender, or none
    const Gender want = g == 255 ? Gender::Genderless : g == 254 ? Gender::Female : g == 0 ? Gender::Male : pk.gender() == Gender::Genderless ? Gender::Male : pk.gender();
    if (pk.generation() != Generation::THREE && pk.gender() != want) pk.gender(want); // in FireRed and LeafGreen it comes from the PID
    pk.PID(PKX::getRandomPID(pk.species(), want, pk.version(), pk.nature(), 0, pk.abilityNumber(), shiny, pk.TSV(), pk.PID(), pk.generation()));
    pk.level(lv); setShiny(pk, shiny);
    if (!named) pk.nicknamed(false);
}

// ---- bag
static int idOf(const Item& i) { return i.generation() == Generation::THREE ? static_cast<const Item3&>(i).id3() : i.id(); }
std::string Session::itemName(int id) { return sav().generation() == Generation::THREE ? i18n::item3(LANG, u16(id)) : i18n::item(LANG, u16(id)); }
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
    auto e = sav().item(p.id, u16(s)); e->count(0); if (e->generation() == Generation::THREE) static_cast<Item3&>(*e).id3(0); else e->id(0); sav().item(*e, p.id, u16(s));
}
std::string Session::addItem(const Pouch& p, int id)
{
    const bool fixed = sav().pouchIndexedByItem(p.id);
    for (int i = 0; i < p.slots; i++)
    {
        auto it = sav().item(p.id, u16(i)); const int was = idOf(*it);
        if (fixed ? was != id : was != 0) continue;
        if (!fixed) { if (it->generation() == Generation::THREE) static_cast<Item3&>(*it).id3(u16(id)); else it->id(u16(id)); }
        it->count(1); sav().item(*it, p.id, u16(i)); changed = true; return "";
    }
    return "This pouch is full.";
}
