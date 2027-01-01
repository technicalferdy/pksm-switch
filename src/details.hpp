// The smaller things a Pokémon keeps that PKSM-Core has no common name for: who has it now, size, markings, alpha and so on.
// Where each one is kept follows PKHeX's PKM classes; "arrive" follows its UpdateHandler.
#pragma once
#include "bank.hpp"
#include <string>
namespace details
{
// Offsets in the decrypted data; 0 means this kind of Pokémon doesn't have it.
struct Where { const char* kind; int holderName, holderGender, holderLanguage, holderIsNow, holderFriend, memory, mark, markWide, height, weight, scale; };
inline const Where& where(const std::string& k)
{
    static const Where w[] = {
        {"pk3", 0, 0, 0, 0, 0, 0, 0x1B, 0, 0, 0, 0},
        {"pk4", 0, 0, 0, 0, 0, 0, 0x16, 0, 0, 0, 0},
        {"pk5", 0, 0, 0, 0, 0, 0, 0x16, 0, 0, 0, 0},
        {"pk6", 0x78, 0x92, 0, 0x93, 0xA2, 0xA4, 0x2A, 0, 0, 0, 0},
        {"pk7", 0x78, 0x92, 0, 0x93, 0xA2, 0xA4, 0x16, 1, 0, 0, 0},
        {"pb7", 0x78, 0x92, 0, 0x93, 0xA2, 0, 0x16, 1, 0, 0, 0}, // its size also changes its CP, so that isn't offered
        {"pk8", 0xA8, 0xC2, 0xC3, 0xC4, 0xC8, 0xC9, 0x18, 1, 0x50, 0x51, 0},
        {"pb8", 0xA8, 0xC2, 0xC3, 0xC4, 0xC8, 0xC9, 0x18, 1, 0x50, 0x51, 0},
        {"pa8", 0xB8, 0xD2, 0xD3, 0xD4, 0xD8, 0xD9, 0x18, 1, 0, 0, 0}, // keeps the measured size beside it as well
        {"pk9", 0xA8, 0xC2, 0xC3, 0xC4, 0xC8, 0xC9, 0x18, 1, 0x48, 0x49, 0x4A},
        {"pa9", 0xA8, 0xC2, 0xC3, 0xC4, 0xC8, 0xC9, 0x18, 1, 0x48, 0x49, 0x4A}};
    static const Where none{};
    for (auto& x : w) if (k == x.kind) return x;
    return none;
}
inline const Where& where(const pksm::PKX& p) { return where(Bank::kind(p)); }
std::string holder(const pksm::PKX&);               // the last trainer it was traded to; "" when it never was
void holder(pksm::PKX&, const std::string& name);
int marks(const pksm::PKX&);                        // how many markings there are
const char* markName(int);
int mark(const pksm::PKX&, int);                    // 0 off, 1 on (blue), 2 pink
void nextMark(pksm::PKX&, int);
int markColours(const pksm::PKX&);
struct Trainer { std::string name; uint16_t tid, sid; pksm::Gender gender; pksm::Language language; pksm::GameVersion version; uint8_t country, region; };
void arrive(pksm::PKX&, const Trainer&);            // it was put into this trainer's game
}
