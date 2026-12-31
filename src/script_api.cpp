/*
 *   This file is part of PKSM
 *   Copyright (C) 2016-2025 Bernardo Giordano, Admiral Fish, piepie62, FM1337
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
 *
 *   Changed for PKSM-NX in December 2026: its own menus, bank and save session; every read or write
 *   of the save is checked against its size; pkx_decrypt and pkx_encrypt no longer swapped;
 *   sav_get_string reads its length from the right argument; no web, JSON or Discord parts.
 */

#include "script_host.hpp"
#include "base64.hpp"
#include "utils/i18n.hpp"
#include "pkx/PB7.hpp"
#include "pkx/PK1.hpp"
#include "pkx/PK2.hpp"
#include "pkx/PK3.hpp"
#include "pkx/PK4.hpp"
#include "pkx/PK5.hpp"
#include "pkx/PK6.hpp"
#include "pkx/PK7.hpp"
#include "pkx/PK8.hpp"
#include "sav/Sav3.hpp"
#include "sav/Sav4.hpp"
#include "sav/Sav8.hpp"
#include "utils/flagUtil.hpp"
#include "utils/genToPkx.hpp"
#include "utils/random.hpp"
#include "utils/utils.hpp"
#include "wcx/PGF.hpp"
#include "wcx/PGT.hpp"
#include "wcx/WB7.hpp"
#include "wcx/WC4.hpp"
#include "wcx/WC6.hpp"
#include "wcx/WC7.hpp"
#include "wcx/WC8.hpp"
#include <algorithm>
#include <cstring>
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <netinet/in.h>
#include <optional>
#include <unistd.h>
#include <sys/socket.h>

extern "C" {
#define UNIX_HOST
#include "picoc/picoc.h"
}
#undef min

constexpr int PKSM_PORT = 34567; // the same as the 3DS version
struct pkm { int species, form; };
namespace
{
    void* strToRet(const std::string& str)
    {
        char* ret = (char*)malloc(str.size() + 1);
        if (ret)
        {
            std::copy(str.begin(), str.end(), ret);
            ret[str.size()] = '\0';
        }
        return (void*)ret;
    }

    void* strToRet(const std::u16string& str)
    {
        u16* ret = (u16*)malloc((str.size() + 1) * 2);
        if (ret)
        {
            std::copy(str.begin(), str.end(), ret);
            ret[str.size()] = u'\0';
        }
        return (void*)ret;
    }

    void* bufToRet(const void* buf, size_t size)
    {
        void* ret = malloc(size);
        if (ret)
        {
            std::memcpy(ret, buf, size);
        }
        return ret;
    }

    u8* bufToRet(std::span<const u8> buf)
    {
        return (u8*)bufToRet(buf.data(), buf.size_bytes());
    }

    template <typename... Ts>
    [[noreturn]] void scriptFail(struct ParseState* Parser, const std::string& str, Ts... args)
    {
        ProgramFail(Parser, str.c_str(), args...);
        std::abort(); // Dummy call to suppress compiler warning: ProgramFail does not return
    }

    template <>
    [[noreturn]] void scriptFail<>(struct ParseState* Parser, const std::string& str)
    {
        ProgramFail(Parser, str.c_str());
        std::abort(); // Dummy call to suppress compiler warning: ProgramFail does not return
    }

    void checkGen(struct ParseState* Parser, pksm::Generation gen)
    {
        switch (gen)
        {
            case pksm::Generation::ONE:
            case pksm::Generation::TWO:
            case pksm::Generation::THREE:
            case pksm::Generation::FOUR:
            case pksm::Generation::FIVE:
            case pksm::Generation::SIX:
            case pksm::Generation::SEVEN:
            case pksm::Generation::LGPE:
            case pksm::Generation::EIGHT:
                return;
            case pksm::Generation::NINE:
            case pksm::Generation::UNUSED:
                break;
        }
        scriptFail(Parser, "Generation is not possible!");
    }

    struct Value* getNextVarArg(struct Value* arg)
    {
        return (
            struct Value*)((char*)arg + MEM_ALIGN(sizeof(struct Value) + TypeStackSizeValue(arg)));
    }

    std::unique_ptr<pksm::PKX> getPokemon(u8* data, pksm::Generation gen, bool isParty)
    {
        std::unique_ptr<pksm::PKX> ret = nullptr;
        switch (gen)
        {
            case pksm::Generation::ONE:
                if (data[pksm::PK1::JP_LENGTH_WITH_NAMES - 1] == 0x50)
                {
                    return pksm::PKX::getPKM<pksm::Generation::ONE>(
                        data, pksm::PK1::JP_LENGTH_WITH_NAMES, true);
                }
                return pksm::PKX::getPKM<pksm::Generation::ONE>(
                    data, pksm::PK1::INT_LENGTH_WITH_NAMES, true);
            case pksm::Generation::TWO:
                if (data[pksm::PK2::JP_LENGTH_WITH_NAMES - 1] == 0x50)
                {
                    return pksm::PKX::getPKM<pksm::Generation::TWO>(
                        data, pksm::PK2::JP_LENGTH_WITH_NAMES, true);
                }
                return pksm::PKX::getPKM<pksm::Generation::TWO>(
                    data, pksm::PK2::INT_LENGTH_WITH_NAMES, true);
            case pksm::Generation::THREE:
                ret = pksm::PKX::getPKM<pksm::Generation::THREE>(
                    nullptr, isParty ? pksm::PK3::PARTY_LENGTH : pksm::PK3::BOX_LENGTH);
                std::copy(data, data + ret->getLength(), ret->rawData().begin());
                return ret;
            case pksm::Generation::FOUR:
                return pksm::PKX::getPKM<pksm::Generation::FOUR>(
                    data, isParty ? pksm::PK4::PARTY_LENGTH : pksm::PK4::BOX_LENGTH, true);
            case pksm::Generation::FIVE:
                return pksm::PKX::getPKM<pksm::Generation::FIVE>(
                    data, isParty ? pksm::PK5::PARTY_LENGTH : pksm::PK5::BOX_LENGTH, true);
            case pksm::Generation::SIX:
                return pksm::PKX::getPKM<pksm::Generation::SIX>(
                    data, isParty ? pksm::PK6::PARTY_LENGTH : pksm::PK6::BOX_LENGTH, true);
            case pksm::Generation::SEVEN:
                return pksm::PKX::getPKM<pksm::Generation::SEVEN>(
                    data, isParty ? pksm::PK7::PARTY_LENGTH : pksm::PK7::BOX_LENGTH, true);
            case pksm::Generation::LGPE:
                return pksm::PKX::getPKM<pksm::Generation::LGPE>(
                    data, isParty ? pksm::PB7::PARTY_LENGTH : pksm::PB7::BOX_LENGTH, true);
            case pksm::Generation::EIGHT:
                return pksm::PKX::getPKM<pksm::Generation::EIGHT>(
                    data, isParty ? pksm::PK8::PARTY_LENGTH : pksm::PK8::BOX_LENGTH, true);
            default:
                return nullptr;
        }
    }
}

extern "C" {
#include "picoc/pksm_api.h"
#include "picoc/pksm_random.h"
void PKSM_Rand(struct ParseState*, struct Value* ReturnValue, struct Value**, int) { ReturnValue->Val->Integer = pksm::randomNumber(0, 0x7FFFFFFF); }
void PKSM_Srand(struct ParseState*, struct Value*, struct Value** Param, int) { pksm::seedRand(Param[0]->Val->Integer); }

void gui_warn(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    Gui::warn((char*)Param[0]->Val->Pointer);
}

void gui_choice(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    ReturnValue->Val->Integer = (int)Gui::showChoiceMessage((char*)Param[0]->Val->Pointer);
}

void gui_splash(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    Gui::waitFrame((char*)Param[0]->Val->Pointer);
}

void gui_menu6x5(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    char** labels = (char**)Param[2]->Val->Pointer; pkm* mons = (pkm*)Param[3]->Val->Pointer; std::vector<std::string> v;
    for (int i = 0; i < Param[1]->Val->Integer; i++) v.push_back(labels && labels[i] ? labels[i] : mons && mons[i].species > 0 ? pksm::Species(u16(mons[i].species)).localize(LANG) : std::to_string(i + 1));
    ReturnValue->Val->Integer = script::menu((char*)Param[0]->Val->Pointer, v);
}

void gui_menu10x2(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    char** labels = (char**)Param[2]->Val->Pointer; std::vector<std::string> v;
    for (int i = 0; i < Param[1]->Val->Integer; i++) v.push_back(labels && labels[i] ? labels[i] : std::to_string(i + 1));
    ReturnValue->Val->Integer = script::menu((char*)Param[0]->Val->Pointer, v);
}

void sav_sbo(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    if (TitleLoader::save->generation() == pksm::Generation::FOUR)
    {
        ReturnValue->Val->Integer = ((pksm::Sav4*)TitleLoader::save.get())->getSBO();
    }
    else
    {
        ReturnValue->Val->Integer = 0;
    }
}

void sav_gbo(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    if (TitleLoader::save->generation() == pksm::Generation::FOUR)
    {
        ReturnValue->Val->Integer = ((pksm::Sav4*)TitleLoader::save.get())->getGBO();
    }
    else
    {
        ReturnValue->Val->Integer = 0;
    }
}

void sav_boxDecrypt(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    TitleLoader::save->cryptBoxData(true);
}

void sav_boxEncrypt(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    TitleLoader::save->cryptBoxData(false);
}

void gui_keyboard(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    char* out = (char*)Param[0]->Val->Pointer; const int n = Param[2]->Val->Integer; // the script has room for three bytes a character
    const std::string t = script::type((char*)Param[1]->Val->Pointer, std::max(1, n - 1), false);
    std::strncpy(out, t.c_str(), n * 3 - 1); out[n * 3 - 1] = 0;
}

void gui_numpad(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    *(unsigned int*)Param[0]->Val->Pointer = unsigned(std::strtoul(script::type((char*)Param[1]->Val->Pointer, Param[2]->Val->Integer, true).c_str(), nullptr, 10));
}

void current_directory(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    std::string fileName      = Parser->FileName;
    fileName                  = fileName.substr(0, fileName.rfind('/'));
    ReturnValue->Val->Pointer = strToRet(fileName);
}

void read_directory(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    struct dirData { int amount; char** data; };
    const std::string dir = (char*)Param[0]->Val->Pointer; std::vector<std::string> v;
    if (DIR* d = opendir(dir.c_str())) { while (dirent* e = readdir(d)) if (e->d_name[0] != '.') v.push_back(dir + '/' + e->d_name); closedir(d); }
    std::sort(v.begin(), v.end());
    dirData* ret = (dirData*)malloc(sizeof(dirData)); ret->amount = v.size(); ret->data = v.empty() ? nullptr : (char**)malloc(sizeof(char*) * v.size());
    for (size_t i = 0; i < v.size(); i++) ret->data[i] = (char*)strToRet(v[i]);
    ReturnValue->Val->Pointer = ret;
}

void delete_directory(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    struct dirData
    {
        int amount;
        char** data;
    };

    dirData* dir = (dirData*)Param[0]->Val->Pointer;
    if (dir)
    {
        for (int i = 0; i < dir->amount; i++)
        {
            free(dir->data[i]);
        }
        free(dir->data);
        free(dir);
    }
}

void save_path(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int numArgs)
{
    ReturnValue->Val->Pointer = nullptr; // the save isn't a file a script can open
}

void sav_inject_pkx(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    u8* data             = (u8*)Param[0]->Val->Pointer;
    pksm::Generation gen = pksm::Generation(Param[1]->Val->Integer);
    int box              = Param[2]->Val->Integer;
    int slot             = Param[3]->Val->Integer;
    bool doTradeEdits    = Param[4]->Val->Integer;
    if (box < 0 || slot < 0 || box * 30 + slot >= TitleLoader::save->maxSlot()) scriptFail(Parser, "This save has no box %i, slot %i", box + 1, slot + 1);
    checkGen(Parser, gen);

    auto pkm = getPokemon(data, gen, false);

    if (pkm)
    {
        pkm = TitleLoader::save->transfer(*pkm);
        if (!pkm)
        {
            Gui::warn(script::noPath());
            return;
        }
        auto invalidReason = TitleLoader::save->invalidTransferReason(*pkm);
        if (!(pkm->species() == pksm::Species::None &&
                invalidReason == pksm::Sav::BadTransferReason::SPECIES) &&
            invalidReason != pksm::Sav::BadTransferReason::OKAY)
        {
            Gui::warn(script::reason(invalidReason));
        }
        else
        {
            pkm->refreshChecksum();
            TitleLoader::save->pkm(*pkm, box, slot, doTradeEdits);
            TitleLoader::save->dex(*pkm);
        }
    }
}

void cfg_default_ot(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    ReturnValue->Val->Pointer = strToRet(TitleLoader::save->otName());
}

void cfg_default_tid(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    ReturnValue->Val->UnsignedShortInteger = TitleLoader::save->TID();
}

void cfg_default_sid(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    ReturnValue->Val->UnsignedShortInteger = TitleLoader::save->SID();
}

void cfg_default_day(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    ReturnValue->Val->Integer = Date::today().day();
}

void cfg_default_month(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    ReturnValue->Val->Integer = Date::today().month();
}

void cfg_default_year(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    ReturnValue->Val->Integer = Date::today().year();
}

void gui_boxes(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    int *bank = (int*)Param[0]->Val->Pointer, *box = (int*)Param[1]->Val->Pointer, *slot = (int*)Param[2]->Val->Pointer;
    ReturnValue->Val->Integer = script::pickSlot(*bank, *box, *slot) ? 0 : -1;
}

void net_udp_receiver(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    char* buffer       = (char*)Param[0]->Val->Pointer;
    int size           = (int)Param[1]->Val->Integer;
    int* bytesReceived = (int*)Param[2]->Val->Pointer;

    struct sockaddr_in addr;
    socklen_t addrlen = sizeof(addr);
    int fd            = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0)
    {
        ReturnValue->Val->Integer = errno;
        return;
    }
    memset(&addr, 0, addrlen);
    addr.sin_family      = AF_INET;
    addr.sin_port        = htons(PKSM_PORT);
    addr.sin_addr.s_addr = INADDR_ANY;
    if (bind(fd, (struct sockaddr*)&addr, addrlen) < 0)
    {
        ReturnValue->Val->Integer = errno;
        close(fd);
        return;
    }
    *bytesReceived = 0;
    while (*bytesReceived < size)
    {
        int n = recvfrom(fd, buffer + *bytesReceived, size, 0, (struct sockaddr*)&addr, &addrlen);
        *bytesReceived += n;
        if (n <= 0)
        {
            break;
        }
    }

    close(fd);
    ReturnValue->Val->Integer = 0;
}

void net_tcp_receiver(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    char* buffer       = (char*)Param[0]->Val->Pointer;
    int size           = (int)Param[1]->Val->Integer;
    int* bytesReceived = (int*)Param[2]->Val->Pointer;

    struct sockaddr_in addr;
    socklen_t addrlen = sizeof(addr);
    int fd            = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
    if (fd < 0)
    {
        ReturnValue->Val->Integer = errno;
        return;
    }
    memset(&addr, 0, addrlen);
    addr.sin_family      = AF_INET;
    addr.sin_port        = htons(PKSM_PORT);
    addr.sin_addr.s_addr = INADDR_ANY;
    if (bind(fd, (struct sockaddr*)&addr, addrlen) < 0)
    {
        ReturnValue->Val->Integer = errno;
        close(fd);
        return;
    }
    if (listen(fd, 5) < 0)
    {
        ReturnValue->Val->Integer = errno;
        close(fd);
        return;
    }
    int fdconn;
    if ((fdconn = accept(fd, (struct sockaddr*)&addr, &addrlen)) < 0)
    {
        ReturnValue->Val->Integer = errno;
        close(fd);
        return;
    }
    *bytesReceived = 0;
    while (*bytesReceived < size)
    {
        int n           = recv(fdconn, buffer + *bytesReceived, size, 0);
        *bytesReceived += n;
        if (n <= 0)
        {
            break;
        }
    }

    close(fdconn);
    close(fd);
    ReturnValue->Val->Integer = 0;
}

void net_tcp_sender(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    char* ip     = (char*)Param[0]->Val->Pointer;
    int port     = (int)Param[1]->Val->Integer;
    char* buffer = (char*)Param[2]->Val->Pointer;
    int size     = (int)Param[3]->Val->Integer;

    struct sockaddr_in addr;
    socklen_t addrlen = sizeof(addr);
    int fd            = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == -1)
    {
        ReturnValue->Val->Integer = errno;
        return;
    }
    memset(&addr, 0, addrlen);
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(port);
    inet_pton(AF_INET, ip, &addr.sin_addr);
    if (connect(fd, (struct sockaddr*)&addr, addrlen) < 0)
    {
        ReturnValue->Val->Integer = errno;
        close(fd);
        return;
    }

    int total = 0;
    int chunk = 1024;
    int n;
    while (total < size)
    {
        size_t tosend = size - total > chunk ? chunk : size - total;
        n             = send(fd, buffer + total, tosend, 0);
        if (n == -1)
        {
            break;
        }
        total += n;
    }

    close(fd);
    ReturnValue->Val->Integer = total == size ? 0 : errno;
}

void bank_inject_pkx(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    checkGen(Parser, pksm::Generation(Param[1]->Val->Integer));
    auto pkm = getPokemon((u8*)Param[0]->Val->Pointer, pksm::Generation(Param[1]->Val->Integer), false); pkm->refreshChecksum();
    const int box = Param[2]->Val->Integer, slot = Param[3]->Val->Integer;
    if (!script::bankPut(box + slot / 30, slot % 30, *pkm)) scriptFail(Parser, "There's no box %i in the bank, or it is damaged", box + 1);
}

void bank_get_pkx(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    const int box = Param[1]->Val->Integer, slot = Param[2]->Val->Integer;
    auto pkm = script::bankGet(box + slot / 30, slot % 30); if (!pkm) scriptFail(Parser, "There's no box %i in the bank", box + 1);
    *(pksm::Generation*)Param[0]->Val->Pointer = pkm->generation();
    u8* out = (u8*)malloc(0x200); std::memset(out, 0, 0x200); std::ranges::copy(pkm->rawData(), out); ReturnValue->Val->Pointer = (void*)out;
}

void bank_get_size(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    ReturnValue->Val->Integer = script::bankBoxes();
}

void bank_select(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    script::pickBank();
}

void net_ip(struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    static char ip[INET_ADDRSTRLEN]; in_addr a; a.s_addr = script::address(); inet_ntop(AF_INET, &a, ip, sizeof ip); ReturnValue->Val->Pointer = (void*)ip;
}

void pkx_box_size(struct ParseState*, struct Value*, struct Value**, int);
static size_t boxSize(struct ParseState* Parser, pksm::Generation gen)
{
    struct Value in = {}, out = {}, *args[1] = {&in}; union AnyValue a, b; in.Val = &a; out.Val = &b; a.Integer = int(gen); b.Integer = 0;
    pkx_box_size(Parser, &out, args, 1); return size_t(b.Integer);
}
void sav_get_pkx(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    u8* data = (u8*)Param[0]->Val->Pointer;
    int box  = Param[1]->Val->Integer;
    int slot = Param[2]->Val->Integer;

    if (box < 0 || slot < 0 || box * 30 + slot >= TitleLoader::save->maxSlot()) scriptFail(Parser, "This save has no box %i, slot %i", box + 1, slot + 1);
    auto pkm = TitleLoader::save->pkm(box, slot);
    std::ranges::copy(pkm->rawData().subspan(0, std::min(pkm->rawData().size(), boxSize(Parser, pkm->generation()))), data);
}

void party_get_pkx(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    u8* data = (u8*)Param[0]->Val->Pointer;
    int slot = Param[1]->Val->Integer;
    if (slot < 0 || slot > 5) scriptFail(Parser, "The party has no slot %i", slot + 1);

    auto pkm = TitleLoader::save->pkm(slot);
    std::ranges::copy(pkm->rawData(), data);
}

void i18n_species(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    ReturnValue->Val->Pointer = (void*)i18n::species(
        LANG, pksm::Species{u16(Param[0]->Val->Integer)})
                                    .c_str();
}

void i18n_form(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    ReturnValue->Val->Pointer = (void*)i18n::form(LANG,
        pksm::GameVersion{u8(Param[0]->Val->Integer)}, pksm::Species{u16(Param[1]->Val->Integer)},
        u8(Param[2]->Val->Integer))
                                    .c_str();
}

void pkx_decrypt(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    u8* data             = (u8*)Param[0]->Val->Pointer;
    pksm::Generation gen = pksm::Generation(Param[1]->Val->Integer);
    bool isParty         = (bool)Param[2]->Val->Integer;

    checkGen(Parser, gen);

    [[maybe_unused]] std::unique_ptr<pksm::PKX> pkm = nullptr;

    // Will automatically decrypt data; explicitly meant to not use getPokemon
    switch (gen)
    {
        case pksm::Generation::ONE:
        case pksm::Generation::TWO:
            break; // no encryption
        case pksm::Generation::THREE:
            pkm = pksm::PKX::getPKM<pksm::Generation::THREE>(
                data, isParty ? pksm::PK3::PARTY_LENGTH : pksm::PK3::BOX_LENGTH, true);
            break;
        case pksm::Generation::FOUR:
            pkm = pksm::PKX::getPKM<pksm::Generation::FOUR>(
                data, isParty ? pksm::PK4::PARTY_LENGTH : pksm::PK4::BOX_LENGTH, true);
            break;
        case pksm::Generation::FIVE:
            pkm = pksm::PKX::getPKM<pksm::Generation::FIVE>(
                data, isParty ? pksm::PK5::PARTY_LENGTH : pksm::PK5::BOX_LENGTH, true);
            break;
        case pksm::Generation::SIX:
            pkm = pksm::PKX::getPKM<pksm::Generation::SIX>(
                data, isParty ? pksm::PK6::PARTY_LENGTH : pksm::PK6::BOX_LENGTH, true);
            break;
        case pksm::Generation::SEVEN:
            pkm = pksm::PKX::getPKM<pksm::Generation::SEVEN>(
                data, isParty ? pksm::PK7::PARTY_LENGTH : pksm::PK7::BOX_LENGTH, true);
            break;
        case pksm::Generation::LGPE:
            pkm = pksm::PKX::getPKM<pksm::Generation::LGPE>(
                data, isParty ? pksm::PB7::PARTY_LENGTH : pksm::PB7::BOX_LENGTH, true);
            break;
        case pksm::Generation::EIGHT:
            pkm = pksm::PKX::getPKM<pksm::Generation::EIGHT>(
                data, isParty ? pksm::PK8::PARTY_LENGTH : pksm::PK8::BOX_LENGTH, true);
            break;
        default:
            break;
    }
}

void pkx_encrypt(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    u8* data             = (u8*)Param[0]->Val->Pointer;
    pksm::Generation gen = pksm::Generation(Param[1]->Val->Integer);
    bool isParty         = (bool)Param[2]->Val->Integer;

    checkGen(Parser, gen);

    std::unique_ptr<pksm::PKX> pkm = getPokemon(data, gen, isParty);
    pkm->encrypt();
    if (gen == pksm::Generation::THREE)
    {
        std::ranges::copy(pkm->rawData(), data);
    }
}

void pksm_utf8_to_ucs2(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    ReturnValue->Val->Pointer = strToRet(StringUtils::UTF8toUTF16((char*)Param[0]->Val->Pointer));
}

void pksm_ucs2_to_utf8(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    ReturnValue->Val->Pointer =
        strToRet(StringUtils::UTF16toUTF8((char16_t*)Param[0]->Val->Pointer));
}

void party_inject_pkx(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    u8* data             = (u8*)Param[0]->Val->Pointer;
    pksm::Generation gen = pksm::Generation(Param[1]->Val->Integer);
    int slot             = Param[2]->Val->Integer;
    if (slot < 0 || slot > 5) scriptFail(Parser, "The party has no slot %i", slot + 1);
    checkGen(Parser, gen);

    auto pkm = getPokemon(data, gen, false);

    if (pkm)
    {
        pkm = TitleLoader::save->transfer(*pkm);
        if (!pkm)
        {
            Gui::warn(script::noPath());
            return;
        }
        auto invalidReason = TitleLoader::save->invalidTransferReason(*pkm);
        if (invalidReason != pksm::Sav::BadTransferReason::OKAY)
        {
            Gui::warn(script::reason(invalidReason));
        }
        else
        {
            pkm->refreshChecksum();
            if (pkm->isParty())
            {
                pkm->updatePartyData();
            }
            TitleLoader::save->pkm(*pkm, slot);
            TitleLoader::save->fixParty();
            TitleLoader::save->dex(*pkm);
        }
    }
}

void pkx_box_size(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    pksm::Generation gen = pksm::Generation(Param[0]->Val->Integer);
    checkGen(Parser, gen);

    switch (gen)
    {
        case pksm::Generation::ONE:
            ReturnValue->Val->Integer = TitleLoader::save->language() == pksm::Language::JPN
                                          ? pksm::PK1::JP_LENGTH_WITH_NAMES
                                          : pksm::PK1::INT_LENGTH_WITH_NAMES;
            break;
        case pksm::Generation::TWO:
            ReturnValue->Val->Integer = TitleLoader::save->language() == pksm::Language::JPN
                                          ? pksm::PK2::JP_LENGTH_WITH_NAMES
                                          : pksm::PK2::INT_LENGTH_WITH_NAMES;
            break;
        case pksm::Generation::THREE:
            ReturnValue->Val->Integer = pksm::GenToPkx<pksm::Generation::THREE>::PKX::BOX_LENGTH;
            break;
        case pksm::Generation::FOUR:
            ReturnValue->Val->Integer = pksm::GenToPkx<pksm::Generation::FOUR>::PKX::BOX_LENGTH;
            break;
        case pksm::Generation::FIVE:
            ReturnValue->Val->Integer = pksm::GenToPkx<pksm::Generation::FIVE>::PKX::BOX_LENGTH;
            break;
        case pksm::Generation::SIX:
            ReturnValue->Val->Integer = pksm::GenToPkx<pksm::Generation::SIX>::PKX::BOX_LENGTH;
            break;
        case pksm::Generation::SEVEN:
            ReturnValue->Val->Integer = pksm::GenToPkx<pksm::Generation::SEVEN>::PKX::BOX_LENGTH;
            break;
        case pksm::Generation::LGPE:
            ReturnValue->Val->Integer = pksm::GenToPkx<pksm::Generation::LGPE>::PKX::BOX_LENGTH;
            break;
        case pksm::Generation::EIGHT:
            ReturnValue->Val->Integer = pksm::GenToPkx<pksm::Generation::EIGHT>::PKX::BOX_LENGTH;
            break;
        case pksm::Generation::NINE:
        case pksm::Generation::UNUSED:
            break;
    }
}

void pkx_party_size(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    pksm::Generation gen = pksm::Generation(Param[0]->Val->Integer);
    checkGen(Parser, gen);

    switch (gen)
    {
        case pksm::Generation::ONE:
            ReturnValue->Val->Integer = TitleLoader::save->language() == pksm::Language::JPN
                                          ? pksm::PK1::JP_LENGTH_WITH_NAMES
                                          : pksm::PK1::INT_LENGTH_WITH_NAMES;
            break;
        case pksm::Generation::TWO:
            ReturnValue->Val->Integer = TitleLoader::save->language() == pksm::Language::JPN
                                          ? pksm::PK2::JP_LENGTH_WITH_NAMES
                                          : pksm::PK2::INT_LENGTH_WITH_NAMES;
            break;
        case pksm::Generation::THREE:
            ReturnValue->Val->Integer = pksm::GenToPkx<pksm::Generation::THREE>::PKX::PARTY_LENGTH;
            break;
        case pksm::Generation::FOUR:
            ReturnValue->Val->Integer = pksm::GenToPkx<pksm::Generation::FOUR>::PKX::PARTY_LENGTH;
            break;
        case pksm::Generation::FIVE:
            ReturnValue->Val->Integer = pksm::GenToPkx<pksm::Generation::FIVE>::PKX::PARTY_LENGTH;
            break;
        case pksm::Generation::SIX:
            ReturnValue->Val->Integer = pksm::GenToPkx<pksm::Generation::SIX>::PKX::PARTY_LENGTH;
            break;
        case pksm::Generation::SEVEN:
            ReturnValue->Val->Integer = pksm::GenToPkx<pksm::Generation::SEVEN>::PKX::PARTY_LENGTH;
            break;
        case pksm::Generation::LGPE:
            ReturnValue->Val->Integer = pksm::GenToPkx<pksm::Generation::LGPE>::PKX::PARTY_LENGTH;
            break;
        case pksm::Generation::EIGHT:
            ReturnValue->Val->Integer = pksm::GenToPkx<pksm::Generation::EIGHT>::PKX::PARTY_LENGTH;
            break;
        case pksm::Generation::NINE:
        case pksm::Generation::UNUSED:
            break;
    }
}

void pkx_generate(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    auto pkm = script::newMon(Param[1]->Val->Integer); // scripts leave room for the box size, not the party size
    std::ranges::copy(pkm->rawData().subspan(0, std::min(pkm->rawData().size(), boxSize(Parser, pkm->generation()))), (u8*)Param[0]->Val->Pointer);
}

void sav_get_max(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    SAV_MAX_FIELD field = SAV_MAX_FIELD(Param[0]->Val->Integer);

    switch (field)
    {
        case MAX_SLOTS:
            if (NumArgs != 1)
            {
                scriptFail(Parser, "Incorrect number of args (%i) for MAX_SLOTS", NumArgs);
            }
            ReturnValue->Val->Integer = TitleLoader::save->maxSlot();
            break;
        case MAX_BOXES:
            if (NumArgs != 1)
            {
                scriptFail(Parser, "Incorrect number of args (%i) for MAX_BOXES", NumArgs);
            }
            ReturnValue->Val->Integer = TitleLoader::save->maxBoxes();
            break;
        case MAX_WONDER_CARDS:
            if (NumArgs != 1)
            {
                scriptFail(Parser, "Incorrect number of args (%i) for MAX_WONDER_CARDS", NumArgs);
            }
            ReturnValue->Val->Integer = TitleLoader::save->maxWondercards();
            break;
        case MAX_FORM:
            if (NumArgs != 2)
            {
                scriptFail(Parser, "Incorrect number of args (%i) for MAX_FORM", NumArgs);
            }
            ReturnValue->Val->Integer = TitleLoader::save->formCount(
                pksm::Species{u16(getNextVarArg(Param[0])->Val->Integer)});
            break;
        case MAX_IN_POUCH:
            if (NumArgs != 2)
            {
                scriptFail(Parser, "Incorrect number of args (%i) for MAX_IN_POUCH", NumArgs);
            }
            else
            {
                auto pouches           = TitleLoader::save->pouches();
                pksm::Sav::Pouch pouch = pksm::Sav::Pouch(getNextVarArg(Param[0])->Val->Integer);
                auto found             = std::find_if(pouches.begin(), pouches.end(),
                                [pouch](const std::pair<pksm::Sav::Pouch, int>& item)
                                { return item.first == pouch; });
                if (found != pouches.end())
                {
                    ReturnValue->Val->Integer = found->second;
                }
                else
                {
                    ReturnValue->Val->Integer = 0;
                }
            }
            break;
        default:
            scriptFail(Parser, "Field number %i is invalid", (int)field);
    }
}

void sav_get_value(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    ReturnValue->Val->LongInteger = 0;
    SAV_FIELD field = SAV_FIELD(Param[0]->Val->Integer);

    switch (field)
    {
        case SAV_OT_NAME:
            if (NumArgs != 1)
            {
                scriptFail(Parser, "Incorrect number of args (%i) for SAV_OT_NAME", NumArgs);
            }
            ReturnValue->Val->Pointer = strToRet(TitleLoader::save->otName());
            break;
        case SAV_TID:
            if (NumArgs != 1)
            {
                scriptFail(Parser, "Incorrect number of args (%i) for SAV_TID", NumArgs);
            }
            ReturnValue->Val->Integer = TitleLoader::save->TID();
            break;
        case SAV_SID:
            if (NumArgs != 1)
            {
                scriptFail(Parser, "Incorrect number of args (%i) for SAV_SID", NumArgs);
            }
            ReturnValue->Val->Integer = TitleLoader::save->SID();
            break;
        case SAV_GENDER:
            if (NumArgs != 1)
            {
                scriptFail(Parser, "Incorrect number of args (%i) for SAV_GENDER", NumArgs);
            }
            ReturnValue->Val->Integer = int(TitleLoader::save->gender());
            break;
        case SAV_COUNTRY:
            if (NumArgs != 1)
            {
                scriptFail(Parser, "Incorrect number of args (%i) for SAV_COUNTRY", NumArgs);
            }
            ReturnValue->Val->Integer = TitleLoader::save->country();
            break;
        case SAV_SUBREGION:
            if (NumArgs != 1)
            {
                scriptFail(Parser, "Incorrect number of args (%i) for SAV_SUBREGION", NumArgs);
            }
            ReturnValue->Val->Integer = TitleLoader::save->subRegion();
            break;
        case SAV_REGION:
            if (NumArgs != 1)
            {
                scriptFail(Parser, "Incorrect number of args (%i) for SAV_REGION", NumArgs);
            }
            ReturnValue->Val->Integer = TitleLoader::save->consoleRegion();
            break;
        case SAV_LANGUAGE:
            if (NumArgs != 1)
            {
                scriptFail(Parser, "Incorrect number of args (%i) for SAV_LANGUAGE", NumArgs);
            }
            ReturnValue->Val->Integer = u8(TitleLoader::save->language());
            break;
        case SAV_MONEY:
            if (NumArgs != 1)
            {
                scriptFail(Parser, "Incorrect number of args (%i) for SAV_MONEY", NumArgs);
            }
            ReturnValue->Val->Integer = TitleLoader::save->money();
            break;
        case SAV_BP:
            if (NumArgs != 1)
            {
                scriptFail(Parser, "Incorrect number of args (%i) for SAV_BP", NumArgs);
            }
            ReturnValue->Val->Integer = TitleLoader::save->BP();
            break;
        case SAV_HOURS:
            if (NumArgs != 1)
            {
                scriptFail(Parser, "Incorrect number of args (%i) for SAV_HOURS", NumArgs);
            }
            ReturnValue->Val->Integer = TitleLoader::save->playedHours();
            break;
        case SAV_MINUTES:
            if (NumArgs != 1)
            {
                scriptFail(Parser, "Incorrect number of args (%i) for SAV_MINUTES", NumArgs);
            }
            ReturnValue->Val->Integer = TitleLoader::save->playedMinutes();
            break;
        case SAV_SECONDS:
            if (NumArgs != 1)
            {
                scriptFail(Parser, "Incorrect number of args (%i) for SAV_SECONDS", NumArgs);
            }
            ReturnValue->Val->Integer = TitleLoader::save->playedSeconds();
            break;
        case SAV_ITEM:
            if (NumArgs != 3)
            {
                scriptFail(Parser, "Incorrect number of args (%i) for SAV_ITEM", NumArgs);
            }
            else
            {
                struct Value* nextArg  = getNextVarArg(Param[0]);
                pksm::Sav::Pouch pouch = pksm::Sav::Pouch(nextArg->Val->Integer);
                if (auto item =
                        TitleLoader::save->item(pouch, getNextVarArg(nextArg)->Val->Integer))
                {
                    ReturnValue->Val->Integer = item->id();
                }
                else
                {
                    ReturnValue->Val->Integer = 0;
                }
            }
            break;
        default:
            scriptFail(Parser, "Field number %i is invalid", (int)field);
    }
}

void sav_check_value(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    SAV_VALUE_CHECK field = SAV_VALUE_CHECK(Param[0]->Val->Integer);
    int value             = Param[1]->Val->Integer;

    switch (field)
    {
        case SAV_VALUE_SPECIES:
            ReturnValue->Val->Integer =
                TitleLoader::save->availableSpecies().count(pksm::Species{u16(value)});
            break;
        case SAV_VALUE_MOVE:
            ReturnValue->Val->Integer =
                TitleLoader::save->availableMoves().count(pksm::Move{u16(value)});
            break;
        case SAV_VALUE_ITEM:
            ReturnValue->Val->Integer = TitleLoader::save->availableItems().count(value);
            break;
        case SAV_VALUE_ABILITY:
            ReturnValue->Val->Integer =
                TitleLoader::save->availableAbilities().count(pksm::Ability{u16(value)});
            break;
        case SAV_VALUE_BALL:
            ReturnValue->Val->Integer =
                TitleLoader::save->availableBalls().count(pksm::Ball{u8(value)});
            break;
        default:
            scriptFail(Parser, "Field number %i is invalid", (int)field);
    }
}

void pkx_is_valid(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    u8* data             = (u8*)Param[0]->Val->Pointer;
    pksm::Generation gen = pksm::Generation(Param[1]->Val->Integer);
    checkGen(Parser, gen);

    auto pkm = getPokemon(data, gen, false);

    if (pkm->species() == pksm::Species::None || pkm->species() > pksm::PKX::PKSM_MAX_SPECIES)
    {
        ReturnValue->Val->Integer = 0;
    }
    else
    {
        ReturnValue->Val->Integer = 1;
    }
}

void pkx_set_value(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    u8* data              = (u8*)Param[0]->Val->Pointer;
    pksm::Generation gen  = pksm::Generation(Param[1]->Val->Integer);
    PKX_FIELD field       = PKX_FIELD(Param[2]->Val->Integer);
    struct Value* nextArg = getNextVarArg(Param[2]);
    checkGen(Parser, gen);

    // Slight overhead from constructing and deconstructing the unique_ptr, but avoids a logic
    // repetition
    pksm::PKX* pkm = getPokemon(data, gen, false).release();

    switch (field)
    {
        case OT_NAME:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for OT_NAME", NumArgs);
            }
            pkm->otName((char*)nextArg->Val->Pointer);
            break;
        case TID:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for TID", NumArgs);
            }
            pkm->TID(nextArg->Val->Integer);
            break;
        case SID:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for SID", NumArgs);
            }
            pkm->SID(nextArg->Val->Integer);
            break;
        case SHINY:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for SHINY", NumArgs);
            }
            pkm->shiny((bool)nextArg->Val->Integer);
            break;
        case LANGUAGE:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for LANGUAGE", NumArgs);
            }
            pkm->language(
                getSafeLanguage(pkm->generation(), pksm::Language(nextArg->Val->Integer)));
            break;
        case MET_LOCATION:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for MET_LOCATION", NumArgs);
            }
            pkm->metLocation(nextArg->Val->Integer);
            break;
        case MOVE:
            if (NumArgs != 5)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for MOVE", NumArgs);
            }
            pkm->move(nextArg->Val->Integer, pksm::Move{u16(getNextVarArg(nextArg)->Val->Integer)});
            break;
        case BALL:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for BALL", NumArgs);
            }
            pkm->ball(pksm::Ball{u8(nextArg->Val->Integer)});
            break;
        case LEVEL:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for LEVEL", NumArgs);
            }
            pkm->level(nextArg->Val->Integer);
            break;
        case GENDER:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for GENDER", NumArgs);
            }
            pkm->gender(pksm::Gender{u8(nextArg->Val->Integer)});
            break;
        case ABILITY:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for ABILITY", NumArgs);
            }
            pkm->ability(pksm::Ability{u8(nextArg->Val->Integer)});
            break;
        case IV_HP:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for IV_HP", NumArgs);
            }
            pkm->iv(pksm::Stat::HP, nextArg->Val->Integer);
            break;
        case IV_ATK:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for IV_ATK", NumArgs);
            }
            pkm->iv(pksm::Stat::ATK, nextArg->Val->Integer);
            break;
        case IV_DEF:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for IV_DEF", NumArgs);
            }
            pkm->iv(pksm::Stat::DEF, nextArg->Val->Integer);
            break;
        case IV_SPATK:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for IV_SPATK", NumArgs);
            }
            pkm->iv(pksm::Stat::SPATK, nextArg->Val->Integer);
            break;
        case IV_SPDEF:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for IV_SPDEF", NumArgs);
            }
            pkm->iv(pksm::Stat::SPDEF, nextArg->Val->Integer);
            break;
        case IV_SPEED:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for IV_SPEED", NumArgs);
            }
            pkm->iv(pksm::Stat::SPD, nextArg->Val->Integer);
            break;
        case NICKNAME:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for NICKNAME", NumArgs);
            }
            pkm->nickname((char*)nextArg->Val->Pointer);
            break;
        case ITEM:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for ITEM", NumArgs);
            }
            pkm->heldItem(nextArg->Val->Integer);
            break;
        case POKERUS:
            if (NumArgs != 5)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for POKERUS", NumArgs);
            }
            pkm->pkrsStrain(nextArg->Val->Integer);
            pkm->pkrsDays(getNextVarArg(nextArg)->Val->Integer);
            break;
        case EGG_DAY:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for EGG_DAY", NumArgs);
            }
            {
                Date date = pkm->eggDate();
                date.day((u8)nextArg->Val->Integer);
                pkm->eggDate(date);
            }
            break;
        case EGG_MONTH:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for EGG_MONTH", NumArgs);
            }
            {
                Date date = pkm->eggDate();
                date.month((u8)nextArg->Val->Integer);
                pkm->eggDate(date);
            }
            break;
        case EGG_YEAR:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for EGG_YEAR", NumArgs);
            }
            {
                Date date = pkm->eggDate();
                date.year((u32)nextArg->Val->Integer);
                pkm->eggDate(date);
            }
            break;
        case MET_DAY:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for MET_DAY", NumArgs);
            }
            {
                Date date = pkm->metDate();
                date.day((u8)nextArg->Val->Integer);
                pkm->metDate(date);
            }
            break;
        case MET_MONTH:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for MET_MONTH", NumArgs);
            }
            {
                Date date = pkm->metDate();
                date.month((u8)nextArg->Val->Integer);
                pkm->metDate(date);
            }
            break;
        case MET_YEAR:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for MET_YEAR", NumArgs);
            }
            {
                Date date = pkm->metDate();
                date.year((u32)nextArg->Val->Integer);
                pkm->metDate(date);
            }
            break;
        case FORM:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for FORM", NumArgs);
            }
            pkm->alternativeForm(nextArg->Val->Integer);
            break;
        case EV_HP:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for EV_HP", NumArgs);
            }
            pkm->ev(pksm::Stat::HP, nextArg->Val->Integer);
            break;
        case EV_ATK:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for EV_ATK", NumArgs);
            }
            pkm->ev(pksm::Stat::ATK, nextArg->Val->Integer);
            break;
        case EV_DEF:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for EV_DEF", NumArgs);
            }
            pkm->ev(pksm::Stat::DEF, nextArg->Val->Integer);
            break;
        case EV_SPATK:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for EV_SPATK", NumArgs);
            }
            pkm->ev(pksm::Stat::SPATK, nextArg->Val->Integer);
            break;
        case EV_SPDEF:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for EV_SPDEF", NumArgs);
            }
            pkm->ev(pksm::Stat::SPDEF, nextArg->Val->Integer);
            break;
        case EV_SPEED:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for EV_SPEED", NumArgs);
            }
            pkm->ev(pksm::Stat::SPD, nextArg->Val->Integer);
            break;
        case SPECIES:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for SPECIES", NumArgs);
            }
            pkm->species(pksm::Species{u16(nextArg->Val->Integer)});
            break;
        case PID:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for PID", NumArgs);
            }
            pkm->PID(nextArg->Val->Integer);
            break;
        case NATURE:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for NATURE", NumArgs);
            }
            pkm->nature(pksm::Nature{u8(nextArg->Val->Integer)});
            break;
        case FATEFUL:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for FATEFUL", NumArgs);
            }
            pkm->fatefulEncounter((bool)nextArg->Val->Integer);
            break;
        case PP:
            if (NumArgs != 5)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for PP", NumArgs);
            }
            pkm->PP(nextArg->Val->Integer, getNextVarArg(nextArg)->Val->Integer);
            break;
        case PP_UPS:
            if (NumArgs != 5)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for PP_UPS", NumArgs);
            }
            pkm->PPUp(nextArg->Val->Integer, getNextVarArg(nextArg)->Val->Integer);
            break;
        case EGG:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for EGG", NumArgs);
            }
            pkm->egg((bool)nextArg->Val->Integer);
            break;
        case NICKNAMED:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for NICKNAMED", NumArgs);
            }
            pkm->nicknamed((bool)nextArg->Val->Integer);
            break;
        case EGG_LOCATION:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for EGG_LOCATION", NumArgs);
            }
            pkm->eggLocation(nextArg->Val->Integer);
            break;
        case MET_LEVEL:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for MET_LEVEL", NumArgs);
            }
            pkm->metLevel(nextArg->Val->Integer);
            break;
        case OT_GENDER:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for OT_GENDER", NumArgs);
            }
            pkm->otGender(pksm::Gender{u8(nextArg->Val->Integer)});
            break;
        case ORIGINAL_GAME:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for ORIGINAL_GAME", NumArgs);
            }
            pkm->version(pksm::GameVersion(nextArg->Val->Integer));
            break;
        default:
            delete pkm;
            scriptFail(Parser, "Field number %i is invalid", (int)field);
    }
    if (gen == pksm::Generation::THREE)
    {
        std::ranges::copy(pkm->rawData(), data);
    }
    delete pkm;
}

void pkx_get_value(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    ReturnValue->Val->LongInteger = 0;
    u8* data              = (u8*)Param[0]->Val->Pointer;
    pksm::Generation gen  = pksm::Generation(Param[1]->Val->Integer);
    PKX_FIELD field       = PKX_FIELD(Param[2]->Val->Integer);
    struct Value* nextArg = getNextVarArg(Param[2]);
    checkGen(Parser, gen);

    pksm::PKX* pkm = getPokemon(data, gen, false).release();

    switch (field)
    {
        case OT_NAME:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for OT_NAME", NumArgs);
            }
            ReturnValue->Val->Pointer = strToRet(pkm->otName());
            break;
        case TID:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for TID", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = pkm->TID();
            break;
        case SID:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for SID", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = pkm->SID();
            break;
        case SHINY:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for SHINY", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = pkm->shiny();
            break;
        case LANGUAGE:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for LANGUAGE", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = u8(pkm->language());
            break;
        case MET_LOCATION:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for MET_LOCATION", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = pkm->metLocation();
            break;
        case MOVE:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for MOVE", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = u16(pkm->move(nextArg->Val->Integer));
            break;
        case BALL:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for BALL", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = u8(pkm->ball());
            break;
        case LEVEL:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for LEVEL", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = pkm->level();
            break;
        case GENDER:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for GENDER", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = u8(pkm->gender());
            break;
        case ABILITY:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for ABILITY", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = u16(pkm->ability());
            break;
        case IV_HP:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for IV_HP", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = pkm->iv(pksm::Stat::HP);
            break;
        case IV_ATK:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for IV_ATK", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = pkm->iv(pksm::Stat::ATK);
            break;
        case IV_DEF:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for IV_DEF", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = pkm->iv(pksm::Stat::DEF);
            break;
        case IV_SPATK:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for IV_SPATK", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = pkm->iv(pksm::Stat::SPATK);
            break;
        case IV_SPDEF:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for IV_SPDEF", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = pkm->iv(pksm::Stat::SPDEF);
            break;
        case IV_SPEED:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for IV_SPEED", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = pkm->iv(pksm::Stat::SPD);
            break;
        case NICKNAME:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for NICKNAME", NumArgs);
            }
            ReturnValue->Val->Pointer = strToRet(pkm->nickname());
            break;
        case ITEM:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for ITEM", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = pkm->heldItem();
            break;
        case POKERUS:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for POKERUS", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = pkm->pkrs();
            break;
        case EGG_DAY:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for EGG_DAY", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = pkm->eggDate().day();
            break;
        case EGG_MONTH:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for EGG_MONTH", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = pkm->eggDate().month();
            break;
        case EGG_YEAR:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for EGG_YEAR", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = pkm->eggDate().year();
            break;
        case MET_DAY:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for MET_DAY", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = pkm->metDate().day();
            break;
        case MET_MONTH:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for MET_MONTH", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = pkm->metDate().month();
            break;
        case MET_YEAR:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for MET_YEAR", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = pkm->metDate().year();
            break;
        case FORM:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for FORM", NumArgs);
            }
            ReturnValue->Val->UnsignedInteger = pkm->alternativeForm();
            break;
        case EV_HP:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for EV_HP", NumArgs);
            }
            ReturnValue->Val->Integer = pkm->ev(pksm::Stat::HP);
            break;
        case EV_ATK:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for EV_ATK", NumArgs);
            }
            ReturnValue->Val->Integer = pkm->ev(pksm::Stat::ATK);
            break;
        case EV_DEF:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for EV_DEF", NumArgs);
            }
            ReturnValue->Val->Integer = pkm->ev(pksm::Stat::DEF);
            break;
        case EV_SPATK:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for EV_SPATK", NumArgs);
            }
            ReturnValue->Val->Integer = pkm->ev(pksm::Stat::SPATK);
            break;
        case EV_SPDEF:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for EV_SPDEF", NumArgs);
            }
            ReturnValue->Val->Integer = pkm->ev(pksm::Stat::SPDEF);
            break;
        case EV_SPEED:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for EV_SPEED", NumArgs);
            }
            ReturnValue->Val->Integer = pkm->ev(pksm::Stat::SPD);
            break;
        case SPECIES:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for SPECIES", NumArgs);
            }
            ReturnValue->Val->Integer = u16(pkm->species());
            break;
        case PID:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for PID", NumArgs);
            }
            ReturnValue->Val->Integer = pkm->PID();
            break;
        case NATURE:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for NATURE", NumArgs);
            }
            ReturnValue->Val->Integer = u8(pkm->nature());
            break;
        case FATEFUL:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for FATEFUL", NumArgs);
            }
            ReturnValue->Val->Integer = pkm->fatefulEncounter();
            break;
        case PP:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for PP", NumArgs);
            }
            ReturnValue->Val->Integer = pkm->PP(nextArg->Val->Integer);
            break;
        case PP_UPS:
            if (NumArgs != 4)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for PP_UPS", NumArgs);
            }
            ReturnValue->Val->Integer = pkm->PPUp(nextArg->Val->Integer);
            break;
        case EGG:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for EGG", NumArgs);
            }
            ReturnValue->Val->Integer = pkm->egg();
            break;
        case NICKNAMED:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for NICKNAMED", NumArgs);
            }
            ReturnValue->Val->Integer = pkm->nicknamed();
            break;
        case EGG_LOCATION:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for EGG_LOCATION", NumArgs);
            }
            ReturnValue->Val->Integer = pkm->eggLocation();
            break;
        case MET_LEVEL:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for MET_LEVEL", NumArgs);
            }
            ReturnValue->Val->Integer = pkm->metLevel();
            break;
        case OT_GENDER:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for OT_GENDER", NumArgs);
            }
            ReturnValue->Val->Integer = u8(pkm->otGender());
            break;
        case ORIGINAL_GAME:
            if (NumArgs != 3)
            {
                delete pkm;
                scriptFail(Parser, "Incorrect number of args (%i) for ORIGINAL_GAME", NumArgs);
            }
            ReturnValue->Val->Integer = u8(pkm->version());
            break;
        default:
            delete pkm;
            scriptFail(Parser, "Field number %i is invalid", (int)field);
    }
    delete pkm;
}

void pkx_update_party_data(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    u8* data             = (u8*)Param[0]->Val->Pointer;
    pksm::Generation gen = pksm::Generation(Param[1]->Val->Integer);

    checkGen(Parser, gen);

    auto pkm = getPokemon(data, gen, true);

    if (!pkm)
    {
        scriptFail(Parser, "Not a Pokemon");
    }

    pkm->refreshChecksum();
    pkm->updatePartyData();
}

void pkx_ribbon_exists(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    pksm::Generation gen = pksm::Generation(Param[0]->Val->Integer);
    pksm::Ribbon ribbon  = pksm::Ribbon(Param[1]->Val->Integer);

    checkGen(Parser, gen);

    ReturnValue->Val->Integer = TitleLoader::save->emptyPkm()->hasRibbon(ribbon) ? 1 : 0;
}

void pkx_get_ribbon(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    u8* data             = (u8*)Param[0]->Val->Pointer;
    pksm::Generation gen = pksm::Generation(Param[1]->Val->Integer);
    pksm::Ribbon ribbon  = pksm::Ribbon(Param[2]->Val->Integer);

    checkGen(Parser, gen);

    auto pkm = getPokemon(data, gen, false);

    ReturnValue->Val->Integer = pkm->ribbon(ribbon) ? 1 : 0;
}

void pkx_set_ribbon(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    u8* data             = (u8*)Param[0]->Val->Pointer;
    pksm::Generation gen = pksm::Generation(Param[1]->Val->Integer);
    pksm::Ribbon ribbon  = pksm::Ribbon(Param[2]->Val->Integer);
    int shouldHave       = Param[3]->Val->Integer;

    checkGen(Parser, gen);

    auto pkm = getPokemon(data, gen, false);

    pkm->ribbon(ribbon, shouldHave != 0);
}

void sav_get_palpark(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    u8** out     = (u8**)Param[0]->Val->Pointer;
    int* outSize = (int*)Param[1]->Val->Pointer;

    if (TitleLoader::save->generation() != pksm::Generation::FOUR)
    {
        Gui::warn("PalPark is only in Gen 4");
        ReturnValue->Val->Integer = 0;
        *outSize                  = 0;
        return;
    }

    std::optional<std::array<std::unique_ptr<pksm::PK4>, 6>> mons =
        (static_cast<pksm::Sav4&>(*TitleLoader::save)).palPark();

    if (!mons)
    {
        Gui::warn("No PalPark Pokemon Stored");
        ReturnValue->Val->Integer = 0;
        *outSize                  = 0;
        return;
    }

    for (int i = 0; i < 6; i++)
    {
        out[i] = bufToRet((*mons)[i]->rawData());
    }

    *outSize = 6;

    ReturnValue->Val->Integer = 1;
}

void sav_set_palpark(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    u8** data                     = (u8**)Param[0]->Val->Pointer;
    pksm::Generation* generations = (pksm::Generation*)Param[1]->Val->Pointer;
    int inSize                    = Param[2]->Val->Integer;

    if (TitleLoader::save->generation() != pksm::Generation::FOUR)
    {
        Gui::warn("PalPark is only in Gen 4");
        ReturnValue->Val->Integer = 0;
        return;
    }

    if (inSize != 6)
    {
        Gui::warn("Please provide 6 Pokemon");
        ReturnValue->Val->Integer = 0;
        return;
    }

    for (int i = 0; i < 6; i++)
    {
        checkGen(Parser, generations[i]);
    }

    std::array<std::unique_ptr<pksm::PK4>, 6> mons;

    std::array<pksm::Sav::BadTransferReason, 6> reasons = {pksm::Sav::BadTransferReason::OKAY,
        pksm::Sav::BadTransferReason::OKAY, pksm::Sav::BadTransferReason::OKAY,
        pksm::Sav::BadTransferReason::OKAY, pksm::Sav::BadTransferReason::OKAY,
        pksm::Sav::BadTransferReason::OKAY};

    for (int i = 0; i < 6; i++)
    {
        auto pkx = getPokemon(data[i], generations[i], true);

        mons[i] = std::unique_ptr<pksm::PK4>{
            static_cast<pksm::PK4*>(TitleLoader::save->transfer(*pkx).release())};

        reasons[i] = TitleLoader::save->invalidTransferReason(*pkx);
    }

    for (int i = 0; i < 6; i++)
    {
        if (!mons[i])
        {
            Gui::warn(script::noPath());
            ReturnValue->Val->Integer = 0;
            return;
        }

        if (reasons[i] != pksm::Sav::BadTransferReason::OKAY)
        {
            Gui::warn(script::reason(reasons[i]));
            ReturnValue->Val->Integer = 0;
            return;
        }
    }

    static_cast<pksm::Sav4&>(*TitleLoader::save).palPark(mons);

    ReturnValue->Val->Integer = 1;
}

void sav_inject_wcx(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    u8* data             = (u8*)Param[0]->Val->Pointer;
    pksm::Generation gen = pksm::Generation(Param[1]->Val->Integer);
    int slot             = Param[2]->Val->Integer;
    bool alternateFormat = (bool)(Param[3]->Val->Integer);
    checkGen(Parser, gen);

    std::unique_ptr<pksm::WCX> wcx = nullptr;

    switch (gen)
    {
        case pksm::Generation::FOUR:
            if (alternateFormat)
            {
                wcx = std::make_unique<pksm::WC4>(data);
            }
            else
            {
                wcx = std::make_unique<pksm::PGT>(data);
            }
            break;
        case pksm::Generation::FIVE:
            wcx = std::make_unique<pksm::PGF>(data);
            break;
        case pksm::Generation::SIX:
            wcx = std::make_unique<pksm::WC6>(data, alternateFormat);
            break;
        case pksm::Generation::SEVEN:
            wcx = std::make_unique<pksm::WC7>(data, alternateFormat);
            break;
        case pksm::Generation::LGPE:
            wcx = std::make_unique<pksm::WB7>(data, alternateFormat);
            break;
        case pksm::Generation::EIGHT:
            wcx = std::make_unique<pksm::WC8>(data);
            break;
        case pksm::Generation::UNUSED:
        case pksm::Generation::THREE:
        case pksm::Generation::ONE:
        case pksm::Generation::TWO:
        case pksm::Generation::NINE:
            return;
    }

    if (wcx && gen == TitleLoader::save->generation())
    {
        TitleLoader::save->mysteryGift(*wcx, slot);
    }
}

void sav_wcx_free_slot(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    int ret = TitleLoader::save->currentGiftAmount();
    if ((size_t)ret == TitleLoader::save->maxWondercards())
    {
        ret--;
    }
    ReturnValue->Val->Integer = ret;
}

void pksm_base64_decode(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    u8** out     = (u8**)Param[0]->Val->Pointer;
    int* outSize = (int*)Param[1]->Val->Pointer;
    char* in     = (char*)Param[2]->Val->Pointer;
    int inSize   = Param[3]->Val->Integer;

    auto data = base64_decode({in, (size_t)inSize});

    *outSize = data.size();
    *out     = (u8*)malloc(data.size());
    if (*out)
    {
        std::copy(data.begin(), data.end(), *out);
    }
}

void pksm_base64_encode(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    char** out   = (char**)Param[0]->Val->Pointer;
    int* outSize = (int*)Param[1]->Val->Pointer;
    u8* in       = (u8*)Param[2]->Val->Pointer;
    int inSize   = Param[3]->Val->Integer;

    auto data = base64_encode({in, (size_t)inSize});

    *outSize = data.size();
    *out     = (char*)strToRet(data);
}

// A place in the save, once it is known to be inside it. off1 is a block key in Sword and Shield, a section in Gen 3, and otherwise added to off2.
static u8* place(struct ParseState* Parser, s32 off1, s32 off2, u64 size)
{
    auto& s = *TitleLoader::save; u8* from = s.rawData().get(); s64 at = s64(off1) + off2, end = s.getLength();
    if (s.generation() == pksm::Generation::EIGHT)
    {
        auto block = static_cast<pksm::Sav8&>(s).getBlock(u32(off1)); if (!block) scriptFail(Parser, "This save has no block %x", off1);
        from = block->decryptedData(); at = off2; end = std::min<s64>(std::max<s64>(block->length() * 8, 16), s.rawData().get() + s.getLength() - from); // lists count in items, not bytes
    }
    else if (s.generation() == pksm::Generation::THREE)
    {
        at = off2; if (off1 != -1) { if (off1 < 0 || off1 > 13) scriptFail(Parser, "This save has no section %i", off1); from = static_cast<pksm::Sav3&>(s).getBlock(off1); end = 0xF80; }
    }
    if (at < 0 || at + s64(size) > end) scriptFail(Parser, "The script tried to reach outside the save (%x)", int(at));
    return from + at;
}
#define ARG(n) Param[n]->Val->Integer
#define API(name) void name(struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
API(sav_get_data) { std::memcpy(Param[0]->Val->Pointer, place(Parser, ARG(2), ARG(3), Param[1]->Val->UnsignedInteger), Param[1]->Val->UnsignedInteger); }
API(sav_set_data) { std::memcpy(place(Parser, ARG(2), ARG(3), Param[1]->Val->UnsignedInteger), Param[0]->Val->Pointer, Param[1]->Val->UnsignedInteger); }
API(sav_get_bit) { ReturnValue->Val->Integer = pksm::FlagUtil::getFlag(place(Parser, ARG(0), ARG(1) + ARG(2) / 8, 1), 0, ARG(2) % 8); }
API(sav_set_bit) { pksm::FlagUtil::setFlag(place(Parser, ARG(1), ARG(2) + ARG(3) / 8, 1), 0, ARG(3) % 8, bool(ARG(0))); }
API(sav_get_byte) { ReturnValue->Val->UnsignedCharacter = *place(Parser, ARG(0), ARG(1), 1); }
API(sav_set_byte) { *place(Parser, ARG(1), ARG(2), 1) = Param[0]->Val->UnsignedCharacter; }
API(sav_get_short) { ReturnValue->Val->ShortInteger = LittleEndian::convertTo<u16>(place(Parser, ARG(0), ARG(1), 2)); }
API(sav_set_short) { LittleEndian::convertFrom<u16>(place(Parser, ARG(1), ARG(2), 2), u16(Param[0]->Val->ShortInteger)); }
API(sav_get_int) { ReturnValue->Val->Integer = LittleEndian::convertTo<u32>(place(Parser, ARG(0), ARG(1), 4)); }
API(sav_set_int) { LittleEndian::convertFrom<u32>(place(Parser, ARG(1), ARG(2), 4), u32(ARG(0))); }
API(sav_set_string)
{
    const char* t = (char*)Param[0]->Val->Pointer; const u32 n = Param[3]->Val->UnsignedInteger; const auto g = TitleLoader::save->generation();
    u8* at = place(Parser, ARG(1), ARG(2), u64(n) * (g == pksm::Generation::THREE ? 1 : 2));
    if (g == pksm::Generation::FOUR) StringUtils::setString4(at, t, 0, n);
    else if (g == pksm::Generation::THREE) StringUtils::setString3(at, t, 0, n, TitleLoader::save->language() == pksm::Language::JPN);
    else StringUtils::setString(at, t, 0, n, g == pksm::Generation::FIVE ? u'\uFFFF' : u'\0');
}
API(sav_get_string)
{
    const u32 n = Param[2]->Val->UnsignedInteger; const auto g = TitleLoader::save->generation(); const u8* at = place(Parser, ARG(0), ARG(1), u64(n) * (g == pksm::Generation::THREE ? 1 : 2));
    ReturnValue->Val->Pointer = strToRet(g == pksm::Generation::FOUR ? StringUtils::getString4(at, 0, n) : g == pksm::Generation::THREE ? StringUtils::getString3(at, 0, n, TitleLoader::save->language() == pksm::Language::JPN) : StringUtils::getString(at, 0, n, g == pksm::Generation::FIVE ? u'\uFFFF' : u'\0'));
}

void pksm_get_max_pp(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    pksm::Generation gen = pksm::Generation(Param[0]->Val->Integer);
    int move             = Param[1]->Val->Integer;
    int ups              = Param[2]->Val->Integer;
    checkGen(Parser, gen);

    if (move <= int(pksm::Move::SurgingStrikes))
    {
        ReturnValue->Val->Integer =
            pksm::VersionTables::movePP(gen, pksm::Move{static_cast<u16>(move)}, ups);
    }
    else
    {
        ReturnValue->Val->Integer = 0;
    }
}

// int bz2_decompress(unsigned char** out, int* outSize, unsigned char* data, int size);
void pksm_bz2_decompress(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    u8** out     = (u8**)Param[0]->Val->Pointer;
    int* outSize = (int*)Param[1]->Val->Pointer;
    u8* data     = (u8*)Param[2]->Val->Pointer;
    int size     = Param[3]->Val->Integer;

    std::vector<u8> outData;
    if (script::unzip(data, size, outData) != 0)
    {
        ReturnValue->Val->Integer = 0;
        *out                      = nullptr;
        *outSize                  = 0;
    }
    else
    {
        ReturnValue->Val->Integer = 1;
        *out                      = (u8*)malloc(outData.size());
        std::copy(outData.begin(), outData.end(), *out);
        *outSize = outData.size();
    }
}

// int bz2_compress(unsigned char** out, int* outSize, unsigned char* data, int size);
void pksm_bz2_compress(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    u8** out     = (u8**)Param[0]->Val->Pointer;
    int* outSize = (int*)Param[1]->Val->Pointer;
    u8* data     = (u8*)Param[2]->Val->Pointer;
    int size     = Param[3]->Val->Integer;

    std::vector<u8> outData;
    if (script::zip(outData, data, size) != 0)
    {
        ReturnValue->Val->Integer = 0;
        *out                      = nullptr;
        *outSize                  = 0;
    }
    else
    {
        ReturnValue->Val->Integer = 1;
        *out                      = (u8*)malloc(outData.size());
        std::copy(outData.begin(), outData.end(), *out);
        *outSize = outData.size();
    }
}

// void sav_register_pkx_dex(char* data, enum Generation gen);
void sav_register_pkx_dex(
    struct ParseState* Parser, struct Value* ReturnValue, struct Value** Param, int NumArgs)
{
    u8* data             = (u8*)Param[0]->Val->Pointer;
    pksm::Generation gen = pksm::Generation(Param[1]->Val->Integer);

    auto pkm = getPokemon(data, gen, false);

    if (pkm)
    {
        TitleLoader::save->dex(*pkm);
    }
}
}
