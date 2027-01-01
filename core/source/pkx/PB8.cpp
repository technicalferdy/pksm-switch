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

#include "pkx/PB8.hpp"
#include "sav/Sav.hpp"
#include "utils/endian.hpp"
#include <algorithm>

namespace
{
    // Brought from another game to Sword and Shield, a Pokemon shows that game as its place. (PKHeX's LocationsHOME)
    constexpr struct
    {
        u8 version;
        u16 place;
        pksm::GameVersion shownAs;
    } HOME[] = {{47, 60000, pksm::GameVersion::SW}, {48, 59999, pksm::GameVersion::SW},
        {49, 59998, pksm::GameVersion::SH}, {50, 59997, pksm::GameVersion::SW},
        {51, 59996, pksm::GameVersion::SH}};
}

namespace pksm
{
    PB8::PB8(PrivateConstructor, u8* dt, bool party, bool direct)
        : PK8(PrivateConstructor{}, dt, party, direct)
    {
    }

    std::unique_ptr<PKX> PB8::clone(void) const
    {
        return PKX::getPKM<PB8>(data, isParty() ? PARTY_LENGTH : BOX_LENGTH);
    }

    std::unique_ptr<PB8> PB8::blank(void)
    {
        auto ret = PKX::getPKM<PB8>(nullptr, PARTY_LENGTH);
        ret->metLocation(NO_PLACE);
        ret->eggLocation(NO_PLACE);
        ret->rawData()[0xE8] = 0xFF; // no ribbon on show
        return ret;
    }

    std::unique_ptr<PB8> PB8::from(const PK8& pk)
    {
        auto ret = blank();
        std::copy(pk.rawData().begin(), pk.rawData().begin() + BOX_LENGTH, ret->rawData().begin());
        if (pk.extension() != ".pb8")
        {
            auto d = ret->rawData();
            // Sword and Shield only: Gigantamax, sociability, fullness, Dynamax level, Alcremie's
            // topping, Poke Jobs and the moves learned from TRs
            d[0x16] &= ~0x10;
            auto clear = [&d](size_t from, size_t to) { std::fill(&d[from], &d[to], 0); };
            clear(0x48, 0x4C);
            clear(0x90, 0x91);
            clear(0x98, 0x9C);
            clear(0xCE, 0xDC);
            clear(0xDC, 0xDE);
            clear(0x127, 0x135);
            for (auto& home : HOME)
            {
                if (pk.metLocation() == home.place)
                {
                    ret->version(GameVersion(home.version));
                }
            }
            if (ret->eggLocation() == 0)
            {
                ret->eggLocation(NO_PLACE);
            }
            else if (ret->eggLocation() == 0xFFFE) // Sword and Shield's word for the Nursery
            {
                ret->eggLocation(60010);
            }
            if (ret->metLocation() == 0)
            {
                ret->metLocation(NO_PLACE);
            }
        }
        ret->updatePartyData();
        ret->refreshChecksum();
        return ret;
    }

    std::unique_ptr<PK8> PB8::convertToG8(Sav& save) const
    {
        if (save.version() != GameVersion::SW && save.version() != GameVersion::SH)
        {
            return PKX::getPKM<PB8>(data, isParty() ? PARTY_LENGTH : BOX_LENGTH);
        }
        auto ret  = PKX::getPKM<PK8>(data, BOX_LENGTH);
        u16 egg   = eggLocation() == NO_PLACE ? 0 : eggLocation();
        u16 place = metLocation() == NO_PLACE ? 0 : metLocation();
        for (auto& home : HOME)
        {
            if (u8(version()) == home.version)
            {
                place = home.place;
                egg   = egg > 60000 ? 0xFFFE : egg ? home.place : 0;
                ret->version(home.shownAs);
            }
        }
        ret->metLocation(place);
        ret->eggLocation(egg);
        ret->refreshChecksum();
        return ret;
    }

    std::unique_ptr<PKX> PB8::convertToG9(Sav& save) const
    {
        auto ret = PK8::convertToG9(save);
        if (ret->eggLocation() == NO_PLACE)
        {
            ret->eggLocation(0);
        }
        if (ret->metLocation() == NO_PLACE)
        {
            ret->metLocation(0);
        }
        ret->refreshChecksum();
        return ret;
    }

    u16 PB8::formSpecies(void) const
    {
        const u16 plain = u16(species());
        const u8 form   = u8(alternativeForm());
        if (form == 0 || form >= PersonalBDSP::formCount(plain))
        {
            return plain;
        }
        const u16 first = PersonalBDSP::formStatIndex(plain);
        return first ? first + form - 1 : plain;
    }
}
