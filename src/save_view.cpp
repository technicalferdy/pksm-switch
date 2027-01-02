#include "save_view.hpp"
#include "pkx/PKX.hpp"
#include "sav/Sav.hpp"
#include "sav/SavBDSP.hpp"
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
    out.insert(out.end(), s->rawData().get(), s->rawData().get() + s->getEntireLengthIncludingFooter()); // with what an emulator put after the save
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
}

std::unique_ptr<SaveView> SaveView::open(const std::vector<uint8_t>& f, std::string& error)
{
    // Nintendo's emulators can put a small "SRAM" header in front of a Game Boy Advance save.
    constexpr size_t GBA = 0x20000;
    size_t start = 0, size = f.size();
    if (size > GBA && std::memcmp(f.data(), "SRAM", 4) == 0) { start = size - GBA; size = GBA; }
    std::shared_ptr<u8[]> copy(new u8[size ? size : 1]);
    std::memcpy(copy.get(), f.data() + start, size);
    if (size > 4 && pksm::SavBDSP::isSave(copy.get(), size) && !pksm::SavBDSP(copy, size).checksumsValid()) { error = "This save's checksum is wrong, so it may be damaged."; return nullptr; }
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
