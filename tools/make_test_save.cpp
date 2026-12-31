// Builds made-up saves with the core's own code, for testing the app without a real one.
// make_test_save letsgo out.bin   or   make_test_save frlg out.sav
#include "sav/Sav.hpp"
#include "sav/SavFRLG.hpp"
#include "sav/SavLGPE.hpp"
#include "pkx/PKX.hpp"
#include "utils/i18n.hpp"
#include <cstdio>
#include <cstring>
static void fill(pksm::Sav& s, int count, int step)
{
    for (int i = 0; i < count; i++)
    {
        auto p = s.emptyPkm();
        p->encryptionConstant(0x1234567u * (i + 3)); p->PID(0x89ABCDEu * (i + 5));
        p->species(pksm::Species(u16(i * step % 151 + 1))); p->nickname(p->species().localize(pksm::Language::ENG)); p->otName("Tester"); p->TID(12345); p->SID(1);
        p->level(5 + i % 95); p->nature(pksm::Nature(u8(i % 25)));
        for (int k = 0; k < 6; k++) p->iv(pksm::Stat(k), (i * 7 + k * 5) % 32);
        p->refreshChecksum();
        s.pkm(*p, i / 30, i % 30, false);
    }
}
int main(int, char** v)
{
    i18n::init(pksm::Language::ENG);
    const bool gba = !strcmp(v[1], "frlg"); const size_t size = gba ? 0x20000 : 0xB8800;
    std::shared_ptr<u8[]> d(new u8[size]());
    auto put = [&](size_t o, u32 x, int n) { for (int i = 0; i < n; i++) d[o + i] = u8(x >> (8 * i)); };
    if (gba)
    {
        // Two copies of 14 sectors, each with an id, a signature and a save counter. The second is newer and rotated.
        for (int c = 0; c < 2; c++) for (int i = 0; i < 14; i++)
        {
            const int id = (i + c * 5) % 14; const size_t o = size_t(c * 14 + i) * 0x1000;
            put(o + 0xFF4, id, 2); put(o + 0xFF8, 0x08012025, 4); put(o + 0xFFC, 7 + c, 4);
            if (id == 0) { put(o + 0xAC, 1, 4); memset(&d[o], 0xFF, 8); }
        }
        pksm::SavFRLG s(d);
        s.otName("Leaf"); s.TID(12345); s.SID(1); s.money(4321); fill(s, 420, 1); s.finishEditing();
    }
    else { pksm::SavLGPE s(d, size); s.otName("Tester"); s.TID(12345); s.SID(1); s.money(54321); for (int i = 0; i < 6; i++) s.partyBoxSlot(i, 1001); fill(s, 70, 2); s.finishEditing(); }
    FILE* f = fopen(v[2], "wb"); fwrite(d.get(), 1, size, f); fclose(f);
}
