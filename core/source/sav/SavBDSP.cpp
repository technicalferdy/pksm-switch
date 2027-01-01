/*
 *   This file is part of PKSM-Core
 *   Copyright (C) 2016-2022 Bernardo Giordano, Admiral Fish, piepie62
 *
 *   This program is free software: you can redistribute it and/or modify
 *   it under the terms of the GNU General Public License as published by
 *   the Free Software Foundation, either version 3 of the License, or
 *   (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *   GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *   along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 *   Additional Terms 7.b and 7.c of GPLv3 apply to this file:
 *       * Requiring preservation of specified reasonable legal notices or
 *         author attributions in that material or in the Appropriate Legal
 *         Notices displayed by works containing it.
 *       * Prohibiting misrepresentation of the origin of that material,
 *         or requiring that modified versions of such material be marked in
 *         reasonable ways as different from the original version.
 */

#include "sav/SavBDSP.hpp"
#include "pkx/PB8.hpp"
#include "sav/Item.hpp"
#include "utils/BDSPTables.hpp"
#include "utils/endian.hpp"
#include "utils/utils.hpp"
#include <algorithm>
#include <cstring>
#include <iterator>
#include <vector>

namespace
{
    // MD5 (RFC 1321)
    std::array<u8, 16> md5(std::vector<u8> m)
    {
        static constexpr u32 K[64] = {
            0xd76aa478,0xe8c7b756,0x242070db,0xc1bdceee,0xf57c0faf,0x4787c62a,0xa8304613,0xfd469501,0x698098d8,0x8b44f7af,0xffff5bb1,0x895cd7be,0x6b901122,0xfd987193,0xa679438e,0x49b40821,
            0xf61e2562,0xc040b340,0x265e5a51,0xe9b6c7aa,0xd62f105d,0x02441453,0xd8a1e681,0xe7d3fbc8,0x21e1cde6,0xc33707d6,0xf4d50d87,0x455a14ed,0xa9e3e905,0xfcefa3f8,0x676f02d9,0x8d2a4c8a,
            0xfffa3942,0x8771f681,0x6d9d6122,0xfde5380c,0xa4beea44,0x4bdecfa9,0xf6bb4b60,0xbebfbc70,0x289b7ec6,0xeaa127fa,0xd4ef3085,0x04881d05,0xd9d4d039,0xe6db99e5,0x1fa27cf8,0xc4ac5665,
            0xf4292244,0x432aff97,0xab9423a7,0xfc93a039,0x655b59c3,0x8f0ccc92,0xffeff47d,0x85845dd1,0x6fa87e4f,0xfe2ce6e0,0xa3014314,0x4e0811a1,0xf7537e82,0xbd3af235,0x2ad7d2bb,0xeb86d391};
        static constexpr int S[4][4] = {{7,12,17,22},{5,9,14,20},{4,11,16,23},{6,10,15,21}};
        const u64 bits = u64(m.size()) * 8;
        m.push_back(0x80);
        while (m.size() % 64 != 56) m.push_back(0);
        for (int i = 0; i < 8; i++) m.push_back(u8(bits >> (8 * i)));
        u32 h[4] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476};
        for (size_t p = 0; p < m.size(); p += 64)
        {
            u32 a = h[0], b = h[1], c = h[2], d = h[3];
            for (int i = 0; i < 64; i++)
            {
                u32 f; int g;
                if (i < 16) { f = (b & c) | (~b & d); g = i; }
                else if (i < 32) { f = (d & b) | (~d & c); g = (5 * i + 1) & 15; }
                else if (i < 48) { f = b ^ c ^ d; g = (3 * i + 5) & 15; }
                else { f = c ^ (b | ~d); g = (7 * i) & 15; }
                f += a + K[i] + LittleEndian::convertTo<u32>(&m[p + g * 4]);
                a = d; d = c; c = b;
                int s = S[i / 16][i % 4];
                b += f << s | f >> (32 - s);
            }
            h[0] += a; h[1] += b; h[2] += c; h[3] += d;
        }
        std::array<u8, 16> out;
        for (int i = 0; i < 16; i++) out[i] = u8(h[i / 4] >> (8 * (i % 4)));
        return out;
    }

    std::span<const int> itemsOf(pksm::Sav::Pouch pouch)
    {
        using P = pksm::Sav::Pouch;
        switch (pouch)
        {
            case P::NormalItem:
                return pksm::bdsp::GENERAL;
            case P::KeyItem:
                return pksm::bdsp::KEY;
            case P::TM:
                return pksm::bdsp::MACHINE;
            case P::Medicine:
                return pksm::bdsp::MEDICINE;
            case P::Berry:
                return pksm::bdsp::BERRY;
            case P::Ball:
                return pksm::bdsp::BALLS;
            case P::Battle:
                return pksm::bdsp::BATTLE;
            case P::Treasure:
                return pksm::bdsp::TREASURE;
            default:
                return {};
        }
    }

    constexpr pksm::Sav::Pouch POUCHES[] = {pksm::Sav::Pouch::NormalItem, pksm::Sav::Pouch::KeyItem,
        pksm::Sav::Pouch::TM, pksm::Sav::Pouch::Medicine, pksm::Sav::Pouch::Berry,
        pksm::Sav::Pouch::Ball, pksm::Sav::Pouch::Battle, pksm::Sav::Pouch::Treasure};

    // The Pokedex: a state for each species, four lists of flags, the forms, and the languages
    constexpr int SPECIES = 493;
    constexpr struct
    {
        int species, count;
    } FORMS[] = {{201, 28}, {351, 4}, {386, 4}, {412, 3}, {413, 3}, {414, 3}, {421, 2}, {422, 2},
        {423, 2}, {479, 6}, {487, 2}, {492, 2}, {493, 18}};
    constexpr int formFlags = []
    {
        int n = 0;
        for (auto& f : FORMS)
        {
            n += 2 * f.count;
        }
        return n;
    }();

    enum DexTable
    {
        State,
        MaleShiny,
        FemaleShiny,
        Male,
        Female,
        Forms
    };
}

namespace pksm
{
    SavBDSP::SavBDSP(const std::shared_ptr<u8[]>& dt, size_t length) : Sav(dt, length)
    {
        game  = Game::BDSP;
        Box   = BOXES;
        Party = PARTY;
    }

    bool SavBDSP::isSave(const u8* dt, size_t length)
    {
        static constexpr std::pair<size_t, u32> KNOWN[] = {
            {0xE9828, 0x25}, {0xEDC20, 0x2C}, {0xEED8C, 0x32}, {0xEF0A4, 0x34}};
        return std::any_of(std::begin(KNOWN), std::end(KNOWN), [&](auto& k)
            { return k.first == length && LittleEndian::convertTo<u32>(dt) == k.second; });
    }

    std::array<u8, 16> SavBDSP::hash(void) const
    {
        std::vector<u8> all(&data[0], &data[length]);
        std::fill_n(all.begin() + HASH, 16, 0);
        return md5(std::move(all));
    }

    void SavBDSP::finishEditing(void)
    {
        auto h = hash();
        std::copy(h.begin(), h.end(), &data[HASH]);
    }

    bool SavBDSP::checksumsValid(void) const
    {
        auto h = hash();
        return std::equal(h.begin(), h.end(), &data[HASH]);
    }

#define FIELD(type, name, place)                                                                   \
    type SavBDSP::name(void) const { return LittleEndian::convertTo<type>(&data[place]); }         \
    void SavBDSP::name(type v) { LittleEndian::convertFrom<type>(&data[place], v); }
    FIELD(u16, TID, STATUS + 0x1C)
    FIELD(u16, SID, STATUS + 0x1E)
    FIELD(u16, playedHours, PLAYED)
    FIELD(u8, playedMinutes, PLAYED + 2)
    FIELD(u8, playedSeconds, PLAYED + 3)
    FIELD(u32, BP, TOWER + 0xC)
#undef FIELD

    u32 SavBDSP::money(void) const
    {
        return LittleEndian::convertTo<u32>(&data[STATUS + 0x20]);
    }

    void SavBDSP::money(u32 v)
    {
        LittleEndian::convertFrom<u32>(&data[STATUS + 0x20], std::min<u32>(v, 999999));
    }

    GameVersion SavBDSP::version(void) const
    {
        return data[STATUS + 0x2B] == 1 ? GameVersion::SP : GameVersion::BD;
    }

    void SavBDSP::version(GameVersion v)
    {
        data[STATUS + 0x2B] = v == GameVersion::SP ? 1 : 0;
    }

    Gender SavBDSP::gender(void) const // kept as "is male"
    {
        return data[STATUS + 0x24] == 1 ? Gender::Male : Gender::Female;
    }

    void SavBDSP::gender(Gender v)
    {
        data[STATUS + 0x24] = v == Gender::Male ? 1 : 0;
    }

    Language SavBDSP::language(void) const
    {
        return Language(data[CONFIG + 4]);
    }

    void SavBDSP::language(Language v)
    {
        LittleEndian::convertFrom<u32>(&data[CONFIG + 4], u8(v));
    }

    std::string SavBDSP::otName(void) const
    {
        return StringUtils::getString(data.get(), STATUS, 13);
    }

    void SavBDSP::otName(const std::string_view& v)
    {
        std::fill_n(&data[STATUS], 26, 0);
        StringUtils::setString(data.get(), v, STATUS, 13);
    }

    u8 SavBDSP::badges(void) const
    {
        return data[STATUS + 0x29];
    }

    u8 SavBDSP::currentBox(void) const
    {
        return data[LAYOUT + 0x61E];
    }

    void SavBDSP::currentBox(u8 v)
    {
        data[LAYOUT + 0x61E] = v;
    }

    u8 SavBDSP::unlockedBoxes(void) const
    {
        return data[LAYOUT + 0x61D];
    }

    void SavBDSP::unlockedBoxes(u8 v)
    {
        data[LAYOUT + 0x61D] = std::min<u8>(v, BOX_COUNT);
    }

    u32 SavBDSP::boxOffset(u8 box, u8 slot) const
    {
        return BOXES + PK_SIZE * (box * 30 + slot);
    }

    u32 SavBDSP::partyOffset(u8 slot) const
    {
        return PARTY + PK_SIZE * slot;
    }

    std::unique_ptr<PKX> SavBDSP::pkm(u8 slot) const
    {
        return PKX::getPKM<PB8>(&data[partyOffset(slot)], PB8::PARTY_LENGTH);
    }

    std::unique_ptr<PKX> SavBDSP::pkm(u8 box, u8 slot) const
    {
        return PKX::getPKM<PB8>(&data[boxOffset(box, slot)], PB8::PARTY_LENGTH);
    }

    std::unique_ptr<PKX> SavBDSP::emptyPkm() const
    {
        return PB8::blank();
    }

    void SavBDSP::pkm(const PKX& pk, u8 slot)
    {
        if (pk.generation() != Generation::EIGHT || pk.extension() == ".pa8")
        {
            return;
        }
        // Boxes hold the party's extra data too, so a Pokemon without it has to get it first
        std::unique_ptr<PKX> out = pk.extension() == ".pb8"
                                     ? pk.partyClone()
                                     : PB8::from(static_cast<const PK8&>(pk));
        out->encrypt();
        std::ranges::copy(out->rawData(), &data[partyOffset(slot)]);
    }

    void SavBDSP::pkm(const PKX& pk, u8 box, u8 slot, bool applyTrade)
    {
        if (pk.generation() != Generation::EIGHT || pk.extension() == ".pa8")
        {
            return;
        }
        std::unique_ptr<PKX> out = pk.extension() == ".pb8"
                                     ? pk.partyClone()
                                     : PB8::from(static_cast<const PK8&>(pk));
        if (applyTrade)
        {
            trade(*out);
        }
        out->encrypt();
        std::ranges::copy(out->rawData(), &data[boxOffset(box, slot)]);
    }

    void SavBDSP::trade(PKX& pk, const Date& date) const
    {
        if (pk.extension() != ".pb8")
        {
            return;
        }
        if (pk.otName() == otName() && pk.TID() == TID() && pk.SID() == SID() &&
            pk.otGender() == gender() && pk.version() == version())
        {
            pk.currentHandler(PKXHandler::OT);
            return;
        }
        if (pk.egg() && pk.metLocation() != 30001)
        {
            pk.metLocation(30001);
            pk.metDate(date);
        }
        auto& pb8 = static_cast<PB8&>(pk);
        pk.currentHandler(PKXHandler::NonOT);
        if (pb8.htName() != otName() || pb8.htGender() != gender())
        {
            pb8.htName(otName());
            pb8.htGender(gender());
            pb8.htLanguage(language());
            pk.htFriendship(pk.baseFriendship());
        }
    }

    u32 SavBDSP::dexPlace(int table, int species) const
    {
        return DEX + 4 * (table * SPECIES + species - 1);
    }

    void SavBDSP::dex(const PKX& pk)
    {
        const int species = int(pk.species());
        if (species < 1 || species > SPECIES || pk.egg())
        {
            return;
        }
        auto set = [this](u32 place, u32 v) { LittleEndian::convertFrom<u32>(&data[place], v); };
        const u32 before = LittleEndian::convertTo<u32>(&data[dexPlace(State, species)]);
        const bool shiny = pk.shiny();
        set(dexPlace(State, species), 3);
        if (pk.gender() != Gender::Female)
        {
            set(dexPlace(shiny ? MaleShiny : Male, species), 1);
        }
        if (pk.gender() != Gender::Male)
        {
            set(dexPlace(shiny ? FemaleShiny : Female, species), 1);
        }
        const u32 languages = DEX + 4 * (Forms * SPECIES + formFlags + species - 1);
        if (const int l = u8(pk.language()); l >= 1 && l <= 10 && l != 6)
        {
            set(languages, LittleEndian::convertTo<u32>(&data[languages]) | 1u << (l - (l > 6 ? 2 : 1)));
        }
        u32 at = DEX + 4 * Forms * SPECIES;
        for (auto& f : FORMS)
        {
            if (f.species == species && pk.alternativeForm() < f.count)
            {
                set(at + 4 * (pk.alternativeForm() + (shiny ? f.count : 0)), 1);
            }
            at += 8 * f.count;
        }
        if (species == 327) // the spots of the first Spinda of each kind
        {
            const u32 place = SPINDA + 4 * ((u8(pk.gender()) & 1) + (shiny ? 2 : 0));
            if (before < 2)
            {
                set(place, pk.encryptionConstant());
            }
            if (before < 3)
            {
                set(place + 0x10, pk.encryptionConstant());
            }
        }
    }

    int SavBDSP::dexSeen(void) const
    {
        int n = 0;
        for (int i = 1; i <= SPECIES; i++)
        {
            n += LittleEndian::convertTo<u32>(&data[dexPlace(State, i)]) >= 2;
        }
        return n;
    }

    int SavBDSP::dexCaught(void) const
    {
        int n = 0;
        for (int i = 1; i <= SPECIES; i++)
        {
            n += LittleEndian::convertTo<u32>(&data[dexPlace(State, i)]) >= 3;
        }
        return n;
    }

    std::string SavBDSP::boxName(u8 box) const
    {
        return StringUtils::getString(data.get(), LAYOUT + 0x22 * box, 17);
    }

    void SavBDSP::boxName(u8 box, const std::string_view& name)
    {
        std::fill_n(&data[LAYOUT + 0x22 * box], 0x22, 0);
        StringUtils::setString(data.get(), name, LAYOUT + 0x22 * box, 17);
    }

    u8 SavBDSP::boxWallpaper(u8 box) const
    {
        return data[LAYOUT + 0x620 + box] - 1;
    }

    void SavBDSP::boxWallpaper(u8 box, u8 v)
    {
        data[LAYOUT + 0x620 + box] = v + 1;
    }

    u8 SavBDSP::partyCount(void) const
    {
        return std::min<u8>(6, data[PARTY + 6 * PK_SIZE]);
    }

    void SavBDSP::partyCount(u8 v)
    {
        data[PARTY + 6 * PK_SIZE] = v;
    }

    std::unique_ptr<Item> SavBDSP::item(Pouch pouch, u16 slot) const
    {
        auto ret         = std::make_unique<Item8a>();
        const auto items = itemsOf(pouch);
        if (slot < items.size())
        {
            ret->id(items[slot]);
            ret->count(std::clamp(LittleEndian::convertTo<s32>(&data[ITEMS + 16 * items[slot]]), 0, 999));
        }
        return ret;
    }

    // u32 count, u32 "has been looked at", u32 favourite, u16 place in the order things were got
    void SavBDSP::item(const Item& item, Pouch pouch, u16 slot)
    {
        const auto items = itemsOf(pouch);
        if (slot >= items.size() || (item.id() != items[slot] && item.id() != 0))
        {
            return;
        }
        u8* at = &data[ITEMS + 16 * items[slot]];
        if (LittleEndian::convertTo<u16>(at + 12) == 0) // never had one
        {
            if (item.count() == 0)
            {
                return;
            }
            u16 last = 0;
            for (int i : items)
            {
                last = std::max(last, LittleEndian::convertTo<u16>(&data[ITEMS + 16 * i + 12]));
            }
            LittleEndian::convertFrom<u32>(at + 4, 0);
            LittleEndian::convertFrom<u32>(at + 8, 0);
            LittleEndian::convertFrom<u16>(at + 12, last + 1);
        }
        LittleEndian::convertFrom<u32>(at, item.count());
    }

    SmallVector<std::pair<Sav::Pouch, int>, 15> SavBDSP::pouches(void) const
    {
        SmallVector<std::pair<Pouch, int>, 15> ret;
        for (auto p : POUCHES)
        {
            ret.emplace_back(p, int(itemsOf(p).size()));
        }
        return ret;
    }

    SmallVector<std::pair<Sav::Pouch, std::span<const int>>, 15> SavBDSP::validItems(void) const
    {
        static const auto released = []
        {
            std::array<std::vector<int>, std::size(POUCHES)> ret;
            for (size_t i = 0; i < ret.size(); i++)
            {
                for (int id : itemsOf(POUCHES[i]))
                {
                    if (std::ranges::find(bdsp::UNRELEASED, id) == std::end(bdsp::UNRELEASED))
                    {
                        ret[i].push_back(id);
                    }
                }
            }
            return ret;
        }();
        SmallVector<std::pair<Pouch, std::span<const int>>, 15> ret;
        for (size_t i = 0; i < released.size(); i++)
        {
            ret.emplace_back(POUCHES[i], std::span<const int>(released[i]));
        }
        return ret;
    }
}
