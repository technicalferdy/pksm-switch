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

#ifndef SAVBDSP_HPP
#define SAVBDSP_HPP

#include "sav/Sav.hpp"

namespace pksm
{
    // Brilliant Diamond and Shining Pearl: one plain file with an MD5 sum of itself inside.
    // The places of everything follow PKHeX's SAV8BS and its blocks.
    class SavBDSP : public Sav
    {
    private:
        static constexpr u32 ITEMS = 0x563C, PARTY = 0x14098, LAYOUT = 0x148AA, BOXES = 0x14EF4,
                             CONFIG = 0x79B74, STATUS = 0x79BB4, PLAYED = 0x79C04, DEX = 0x7A328,
                             TOWER = 0x95BF4, SPINDA = 0xCEA34, HASH = 0xE9818;
        static constexpr int BOX_COUNT = 40;
        static constexpr u32 PK_SIZE   = 0x158;

        [[nodiscard]] u32 dexPlace(int table, int species) const;
        [[nodiscard]] std::array<u8, 16> hash(void) const;

    public:
        explicit SavBDSP(const std::shared_ptr<u8[]>& dt, size_t length);
        // The size of the file and the revision at its start go together
        [[nodiscard]] static bool isSave(const u8* dt, size_t length);

        void finishEditing(void) override;
        void beginEditing(void) override {}
        [[nodiscard]] bool checksumsValid(void) const override;

        [[nodiscard]] u16 TID(void) const override;
        void TID(u16 v) override;
        [[nodiscard]] u16 SID(void) const override;
        void SID(u16 v) override;
        [[nodiscard]] GameVersion version(void) const override;
        void version(GameVersion v) override;
        [[nodiscard]] Gender gender(void) const override;
        void gender(Gender v) override;
        [[nodiscard]] u8 subRegion(void) const override { return 0; }
        void subRegion(u8) override {}
        [[nodiscard]] u8 country(void) const override { return 0; }
        void country(u8) override {}
        [[nodiscard]] u8 consoleRegion(void) const override { return 0; }
        void consoleRegion(u8) override {}
        [[nodiscard]] Language language(void) const override;
        void language(Language v) override;
        [[nodiscard]] std::string otName(void) const override;
        void otName(const std::string_view& v) override;
        [[nodiscard]] u32 money(void) const override;
        void money(u32 v) override;
        [[nodiscard]] u32 BP(void) const override;
        void BP(u32 v) override;
        [[nodiscard]] u8 badges(void) const override;
        [[nodiscard]] u16 playedHours(void) const override;
        void playedHours(u16 v) override;
        [[nodiscard]] u8 playedMinutes(void) const override;
        void playedMinutes(u8 v) override;
        [[nodiscard]] u8 playedSeconds(void) const override;
        void playedSeconds(u8 v) override;

        [[nodiscard]] u8 currentBox(void) const override;
        void currentBox(u8 v) override;
        [[nodiscard]] u8 unlockedBoxes(void) const override;
        void unlockedBoxes(u8 v) override;
        [[nodiscard]] u8 legendBoxUnlockSize(void) const override { return 0; }
        [[nodiscard]] u32 boxOffset(u8 box, u8 slot) const override;
        [[nodiscard]] u32 partyOffset(u8 slot) const override;

        [[nodiscard]] std::unique_ptr<PKX> pkm(u8 slot) const override;
        void pkm(const PKX& pk, u8 slot) override;
        [[nodiscard]] std::unique_ptr<PKX> pkm(u8 box, u8 slot) const override;
        void pkm(const PKX& pk, u8 box, u8 slot, bool applyTrade) override;
        void trade(PKX& pk, const Date& date = Date::today()) const override;
        [[nodiscard]] std::unique_ptr<PKX> emptyPkm() const override;

        void dex(const PKX& pk) override;
        [[nodiscard]] int dexSeen(void) const override;
        [[nodiscard]] int dexCaught(void) const override;
        [[nodiscard]] int currentGiftAmount(void) const override { return 0; }
        [[nodiscard]] std::unique_ptr<WCX> mysteryGift(int) const override { return nullptr; }
        void mysteryGift(const WCX&, int&) override {}
        void cryptBoxData(bool) override {}
        [[nodiscard]] std::string boxName(u8 box) const override;
        void boxName(u8 box, const std::string_view& name) override;
        [[nodiscard]] u8 boxWallpaper(u8 box) const override;
        void boxWallpaper(u8 box, u8 v) override;
        [[nodiscard]] u8 partyCount(void) const override;
        void partyCount(u8 count) override;
        [[nodiscard]] int maxBoxes(void) const override { return BOX_COUNT; }
        [[nodiscard]] size_t maxWondercards(void) const override { return 0; }
        [[nodiscard]] Generation generation(void) const override { return Generation::EIGHT; }

        void item(const Item& item, Pouch pouch, u16 slot) override;
        [[nodiscard]] std::unique_ptr<Item> item(Pouch pouch, u16 slot) const override;
        [[nodiscard]] SmallVector<std::pair<Pouch, int>, 15> pouches(void) const override;
        [[nodiscard]] SmallVector<std::pair<Pouch, std::span<const int>>, 15> validItems(
            void) const override;
        // Every item has its own place, and one that is used up stays there with a count of 0
        [[nodiscard]] bool pouchIndexedByItem(Pouch) const override { return true; }
    };
}

#endif
