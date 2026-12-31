#include "save_view.hpp"
#include "bdsp_save.hpp"
#include "pkx/PKX.hpp"
#include "sav/Sav.hpp"
#include "utils/i18n.hpp"
#include <cstring>

pksm::Language LANG = pksm::Language::ENG;
Mon describe(const pksm::PKX& p)
{
    Mon m;
    m.empty       = false;
    m.species     = int(p.species());
    m.form        = p.alternativeForm();
    m.level       = p.level(); if (p.isParty() && p.partyLevel() == 0) m.level = 1;
    m.gender      = p.gender() == pksm::Gender::Male ? 0 : p.gender() == pksm::Gender::Female ? 1 : 2;
    m.speciesName = p.species().localize(LANG);
    m.nickname    = p.nickname();
    m.ot          = p.otName();
    m.nature      = p.nature().localize(LANG);
    const int v   = int(u8(p.version())); // games from Sun and Moon on show six digits. The core misses some of the newer ones
    const bool six = (v >= 30 && v <= 33) || (v >= 42 && v <= 45) || v >= 47;
    m.tid         = six ? (u32(p.SID()) << 16 | p.TID()) % 1000000 : p.TID();
    m.shiny       = p.shiny();
    m.egg         = p.egg();
    m.ball        = int(p.ball());
    m.types.push_back(p.type1().localize(LANG));
    if (p.type2() != p.type1()) m.types.push_back(p.type2().localize(LANG));
    using enum pksm::Stat;
    m.ivs = {p.iv(HP), p.iv(ATK), p.iv(DEF), p.iv(SPATK), p.iv(SPDEF), p.iv(SPD)};
    return m;
}
std::vector<uint8_t> SaveView::exportFile()
{
    auto* s = core();
    s->finishEditing();
    std::vector<uint8_t> out = header;
    out.insert(out.end(), s->rawData().get(), s->rawData().get() + s->getLength());
    s->beginEditing();
    return out;
}

namespace
{

    class CoreSave : public SaveView
    {
        std::unique_ptr<pksm::Sav> sav;

    public:
        explicit CoreSave(std::unique_ptr<pksm::Sav> s) : sav(std::move(s))
        {
            generation = std::string(sav->generation());
            // FireRed and LeafGreen saves look the same, so the file name has to say which it is.
            if (sav->generation() != pksm::Generation::THREE) game = i18n::game(LANG, sav->version());
            trainer    = sav->otName();
            tid        = sav->displayTID();
            money      = sav->money();
            badges     = sav->badges();
            hours      = sav->playedHours();
            boxes      = sav->maxBoxes();
            currentBox = sav->currentBox() % (boxes ? boxes : 1);
            dexSeen    = sav->dexSeen();
            dexCaught  = sav->dexCaught();
        }
        std::string boxName(int b) const override
        {
            auto s = sav->boxName(b);
            return s.find_first_not_of(" ") == std::string::npos ? "Box " + std::to_string(b + 1) : s;
        }
        Mon mon(int b, int s) const override
        {
            if (b * 30 + s >= sav->maxSlot()) return {};
            auto p = sav->pkm(u8(b), u8(s));
            return !p || p->species() == pksm::Species::None ? Mon{} : describe(*p);
        }
        pksm::Sav* core() override { return sav.get(); }
    };

    class BdspSave : public SaveView
    {
        bdsp::Save sav;

    public:
        explicit BdspSave(bdsp::Save s) : sav(std::move(s))
        {
            game = sav.game(); generation = "8"; trainer = sav.ot(); tid = sav.displayTID();
            money = sav.money(); badges = sav.badges(); hours = sav.hours();
            boxes = bdsp::Save::BOXES; currentBox = sav.currentBox() % boxes; healthy = sav.hashValid();
        }
        std::string boxName(int b) const override { return sav.boxName(b); }
        Mon mon(int b, int s) const override
        {
            Mon m;
            auto p = bdsp::PB8::decrypt(sav.boxRaw(b, s));
            if (!p.species() || p.species() > 493) return m;
            const u32 id = bdsp::r32(p.d, 0x0C), pid = bdsp::r32(p.d, 0x1C), iv = bdsp::r32(p.d, 0x8C);
            m.empty = false; m.species = p.species(); m.form = p.form(); m.level = p.level(); m.egg = p.egg();
            m.speciesName = pksm::Species(p.species()).localize(LANG);
            m.nickname = p.nickname(); m.ot = p.ot(); m.tid = id % 1000000;
            m.gender = p.d[0x22] >> 2 & 3; m.ball = p.d[0x124];
            m.nature = pksm::Nature(p.d[0x20]).localize(LANG);
            m.shiny  = ((id ^ id >> 16 ^ pid ^ pid >> 16) & 0xFFFF) < 16;
            m.ivs = {int(iv & 31), int(iv >> 5 & 31), int(iv >> 10 & 31), int(iv >> 20 & 31), int(iv >> 25 & 31), int(iv >> 15 & 31)};
            return m;
        }
    };
}

std::unique_ptr<SaveView> SaveView::open(const std::vector<uint8_t>& f, std::string& error)
{
    if (auto b = bdsp::Save::open(f))
    {
        auto v = std::make_unique<BdspSave>(std::move(*b));
        if (!v->healthy) { error = "This save's checksum is wrong, so it may be damaged."; return nullptr; }
        return v;
    }
    // Nintendo's emulators can put a small "SRAM" header in front of a Game Boy Advance save.
    constexpr size_t GBA = 0x20000;
    size_t start = 0, size = f.size();
    if (size > GBA && std::memcmp(f.data(), "SRAM", 4) == 0) { start = size - GBA; size = GBA; }
    std::shared_ptr<u8[]> copy(new u8[size ? size : 1]);
    std::memcpy(copy.get(), f.data() + start, size);
    try
    {
        if (auto s = pksm::Sav::getSave(copy, size))
        {
            if (s->generation() == pksm::Generation::THREE && !s->checksumsValid()) { error = "This save's checksum is wrong, so it may be damaged."; return nullptr; }
            auto v = std::make_unique<CoreSave>(std::move(s)); v->header.assign(f.begin(), f.begin() + start);
            return v;
        }
        error = "PKSM doesn't recognise this save, or it is damaged.";
    }
    catch (const std::exception& e) { error = std::string("Could not read this save: ") + e.what(); }
    return nullptr;
}
