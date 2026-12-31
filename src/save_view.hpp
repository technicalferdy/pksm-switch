// One read-only view over any supported save, whichever library reads it.
#pragma once
#include "enums/Language.hpp"
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct Mon
{
    int species = 0, form = 0, level = 0, gender = 2, ball = 0; // gender: 0 male, 1 female, 2 none
    std::string speciesName, nickname, ot, nature;
    std::vector<std::string> types;
    uint32_t tid = 0;
    std::array<int, 6> ivs{}; // HP Atk Def SpA SpD Spe
    bool shiny = false, egg = false, empty = true;
};

namespace pksm { class PKX; class Sav; }
extern pksm::Language LANG; // for the names of Pokémon, moves, items and so on
Mon describe(const pksm::PKX&);

struct SaveView
{
    std::string game, generation, trainer; // game is empty when the save does not say which one it is
    uint32_t tid = 0;
    long money = 0;
    int badges = 0, hours = 0, boxes = 0, currentBox = 0;
    int dexSeen = -1, dexCaught = -1; // -1: not read yet for this game
    bool healthy = true;

    virtual ~SaveView() = default;
    virtual std::string boxName(int box) const = 0;
    virtual Mon mon(int box, int slot) const = 0;

    virtual pksm::Sav* core() { return nullptr; } // null when this game can only be viewed
    std::vector<uint8_t> exportFile(); // the whole file with its changes, ready to write. Needs core()
    std::vector<uint8_t> header;       // anything in front of the save itself, kept as it was
    // Works on a private copy of the file.
    static std::unique_ptr<SaveView> open(const std::vector<uint8_t>& file, std::string& error);
};
