// Builds made-up saves with the core's own code, for testing the app without a real one.
//   make_test_save letsgo out.bin | frlg out.sav | violet out
#include "session.hpp"
#include "sav/Sav.hpp"
#include "sav/SavFRLG.hpp"
#include "sav/SavLGPE.hpp"
#include "sav/SavSV.hpp"
#include "pkx/PKX.hpp"
#include "utils/crypto.hpp"
#include "utils/i18n.hpp"
#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstring>
#include <vector>
static void fill(pksm::Sav& s, int count, int step)
{
    int n = 0;
    for (auto sp : s.availableSpecies())
    {
        if (n >= count) break;
        if (sp == pksm::Species::None || int(sp) % step) continue;
        auto p = s.emptyPkm()->partyClone(); const int i = n++;
        p->encryptionConstant(0x1234567u * (i + 3)); p->PID(0x89ABCDEu * (i + 5));
        p->language(pksm::Language::ENG); p->species(sp); p->nickname(sp.localize(pksm::Language::ENG)); p->otName("Tester"); p->TID(12345); p->SID(1);
        p->version(s.version()); p->ball(pksm::Ball(u8(4))); p->setAbility(0);
        p->level(5 + i % 95); p->nature(pksm::Nature(u8(i % 25))); p->move(0, pksm::Move(u16(33))); p->healPP();
        for (int k = 0; k < 6; k++) p->iv(pksm::Stat(k), (i * 7 + k * 5) % 32);
        Session::finish(*p);
        s.pkm(*p, i / 30, i % 30, false);
    }
}
// Scarlet/Violet saves are a list of scrambled blocks, sorted by key, then a SHA-256.
struct Stream // the same number stream as the core's SCBlock
{
    u32 s; int c = 0;
    static void step(u32& k) { k ^= k << 2; k ^= k >> 15; k ^= k << 13; }
    explicit Stream(u32 key) : s(key) { for (int i = std::popcount(key); i > 0; i--) step(s); }
    u8 next() { u8 r = u8(s >> (c * 8)); if (c == 3) { step(s); c = 0; } else c++; return r; }
};
static void block(std::vector<u8>& o, u32 key, u8 type, std::vector<u8> d)
{
    std::vector<u8> b{type};
    if (type == 4) for (int i = 0; i < 4; i++) b.push_back(u8(d.size() >> (8 * i)));
    b.insert(b.end(), d.begin(), d.end());
    Stream x(key); for (auto& v : b) v ^= x.next();
    for (int i = 0; i < 4; i++) o.push_back(u8(key >> (8 * i)));
    o.insert(o.end(), b.begin(), b.end());
}
int main(int, char** v)
{
    i18n::init(pksm::Language::ENG);
    const std::string what = v[1]; size_t size = what == "frlg" ? 0x20000 : what == "violet" ? 0x31CF7C : 0xB8800;
    std::shared_ptr<u8[]> d(new u8[size]());
    auto put = [&](size_t o, u32 x, int n) { for (int i = 0; i < n; i++) d[o + i] = u8(x >> (8 * i)); };
    if (what == "frlg")
    {
        // Two copies of 14 sectors, each with an id, a signature and a save counter. The second is newer and rotated.
        for (int c = 0; c < 2; c++) for (int i = 0; i < 14; i++)
        {
            const int id = (i + c * 5) % 14; const size_t o = size_t(c * 14 + i) * 0x1000;
            put(o + 0xFF4, id, 2); put(o + 0xFF8, 0x08012025, 4); put(o + 0xFFC, 7 + c, 4);
            if (id == 0) { put(o + 0xAC, 1, 4); memset(&d[o], 0xFF, 8); }
        }
        pksm::SavFRLG s(d);
        s.otName("Leaf"); s.TID(12345); s.SID(1); s.money(4321); fill(s, 300, 1); s.finishEditing();
    }
    else if (what == "violet")
    {
        using S = pksm::SavSV; struct B { u32 key; u8 type; size_t n; };
        std::vector<B> bs = {{0x0D66012C, 4, 32 * 30 * 0x158}, {0x3AA1A9AD, 4, 6 * 0x158 + 4}, {0xE3E89BD1, 4, 0x68}, {0x21C9BD44, 4, 3000 * 16}, {0x19722C89, 4, 32 * 0x22}, {0x017C3CBB, 8, 1}, {0x71825204, 8, 1}, {0x2EB1B190, 4, 32}, {0x4F35D0DD, 10, 4}, {0xEEAEB167, 10, 4}, {0xEDAFF794, 4, 12}, {0xADB4FE17, 10, 4}, {0x0DEAAEBD, 4, 1200 * 0x18}, {0xF5D7C0E2, 4, 1200 * 0x20}, {0x8205ECAD, 1, 0}, {0x3B819021, 1, 0}, {0xCDA61DED, 1, 0}, {0x46B6CB30, 1, 0}, {0xB4C3AFE6, 1, 0}, {0xA803FAAD, 1, 0}, {0x89306FE6, 1, 0}, {0xF90EFD79, 1, 0}};
        size_t used = 32; for (auto& b : bs) used += 5 + (b.type == 4 ? 4 : 0) + b.n;
        bs.push_back({0x00000101, 4, size - used - 9}); // stands in for everything the app doesn't read
        std::sort(bs.begin(), bs.end(), [](auto& a, auto& b) { return a.key < b.key; });
        std::vector<u8> o;
        for (auto& b : bs) { std::vector<u8> x(b.n); if (b.key == 0xE3E89BD1) x[4] = 51; if (b.key == 0x00000101) for (size_t i = 0; i < x.size(); i++) x[i] = u8(i * 31 >> 3); block(o, b.key, b.type, x); }
        o.resize(size); std::copy(o.begin(), o.end(), d.get());
        pksm::crypto::swsh::applyXor(d, size); pksm::crypto::swsh::sign(d, size);
        S s(d, size); s.beginEditing();
        s.otName("Juliana"); s.TID(12345); s.SID(1); s.money(98765); fill(s, 200, 3);
        for (int i = 0; i < 5; i++) { auto it = s.item(pksm::Sav::Pouch::Medicine, i); it->count(10 + i); s.item(*it, pksm::Sav::Pouch::Medicine, i); }
        s.finishEditing();
    }
    else { pksm::SavLGPE s(d, size); s.version(pksm::GameVersion::GP); s.otName("Tester"); s.TID(12345); s.SID(1); s.money(54321); for (int i = 0; i < 6; i++) s.partyBoxSlot(i, 1001); fill(s, 70, 1); s.finishEditing(); }
    FILE* f = fopen(v[2], "wb"); fwrite(d.get(), 1, size, f); fclose(f);
}
