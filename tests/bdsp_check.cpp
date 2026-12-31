// Opens a BDSP save read-only and prints what it finds. It never writes a file.
#include "bdsp_save.hpp"
#include <cstdio>
#include <fstream>
#include <iterator>
using namespace bdsp;
int main(int argc, char** argv)
{
    if (argc < 2) { puts("usage: bdsp_check SaveData.bin [species.txt]"); return 2; }
    std::ifstream f(argv[1], std::ios::binary);
    if (!f) { puts("Could not open that file."); return 2; }
    std::vector<u8> v((std::istreambuf_iterator<char>(f)), {});
    std::vector<std::string> names;
    if (argc > 2) { std::ifstream n(argv[2]); for (std::string l; std::getline(n, l);) { if (!l.empty() && l.back() == '\r') l.pop_back(); names.push_back(l); } }
    auto s = Save::open(std::move(v));
    if (!s) { puts("Not a Brilliant Diamond / Shining Pearl save I recognise."); return 1; }
    const bool hash = s->hashValid();
    printf("%s, save version %s\nChecksum: %s\nTrainer: %s  ID %06u  Money %u  Badges %d  Hours %d\nBoxes unlocked: %d  Current box: %d\n", s->game(), s->revision(), hash ? "valid" : "BAD",
        s->ot().c_str(), s->displayTID(), s->money(), s->badges(), s->hours(), s->boxesUnlocked(), s->currentBox() + 1);
    int total = 0, bad = 0, trip = 0;
    auto show = [&](Bytes raw, int slot) {
        auto p = PB8::decrypt(raw);
        auto e = p.encrypt();
        if (std::memcmp(e.data(), raw.data(), e.size())) trip++;
        if (!p.species()) return;
        total++; const bool ok = p.checksumValid(); bad += !ok;
        const auto sp = p.species() < names.size() ? names[p.species()] : "#" + std::to_string(p.species());
        printf("  %2d. %s%s  Lv.%d  \"%s\"  OT %s%s%s\n", slot + 1, sp.c_str(), p.form() ? (" (form " + std::to_string(p.form()) + ")").c_str() : "", p.level(), p.nickname().c_str(), p.ot().c_str(), p.egg() ? "  [egg]" : "", ok ? "" : "  BAD CHECKSUM");
    };
    puts("\nParty"); for (int i = 0; i < s->partyCount(); i++) show(s->partyRaw(i), i);
    for (int b = 0; b < Save::BOXES; b++)
    {
        bool any = false; for (int i = 0; i < 30; i++) any |= PB8::decrypt(s->boxRaw(b, i)).species() != 0;
        if (any) printf("\n%s\n", s->boxName(b).c_str());
        for (int i = 0; i < 30; i++) show(s->boxRaw(b, i), i);
    }
    printf("\n%d Pokemon, %d with bad checksums. Re-encoding differs on %d slots.\n", total, bad, trip);
    return hash && !bad && !trip ? 0 : 1;
}
