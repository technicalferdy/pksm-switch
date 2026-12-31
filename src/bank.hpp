// The bank: Pokémon kept in PKSM's own file, away from any game. Each one is stored with its exact
// format name ("pk9", "pa9"...), because several games' formats are the same size and must not be mixed up.
#pragma once
#include "pkx/PKX.hpp"
#include <memory>
#include <string>
#include <vector>

class Bank
{
public:
    static constexpr int NEW = 40, MOST = 500, SLOTS = 30;
    int boxes() const { return int(all.size()) / SLOTS; }
    std::string boxName(int box) const { return names[box].empty() ? "Bank " + std::to_string(box + 1) : names[box]; }
    void boxName(int box, const std::string& name) { names[box] = name; changed = true; }
    std::string resize(int boxes); // refuses to drop a box that has Pokémon in it
    // error is set when a bank file exists but can't be trusted. It is then left alone and the bank stays closed.
    void load(const std::string& file);
    bool save(std::string& error); // writes a new file, checks it, then swaps it in and keeps the old one as .bak
    bool usable() const { return error.empty(); }
    std::unique_ptr<pksm::PKX> get(int box, int slot) const; // null when empty
    void put(int box, int slot, const pksm::PKX* pk);
    static std::string kind(const pksm::PKX& pk) { return std::string(pk.extension().substr(1)); }
    static std::unique_ptr<pksm::PKX> make(const std::string& kind, const uint8_t* data, size_t size);
    bool changed = false;
    std::string error;

private:
    struct Entry { std::string kind; std::vector<uint8_t> data; };
    std::vector<uint8_t> pack() const;
    bool unpack(const std::vector<uint8_t>&);
    std::vector<Entry> all = std::vector<Entry>(NEW * SLOTS);
    std::vector<std::string> names = std::vector<std::string>(NEW);
    std::string path;
};

bool readFile(const std::string& path, std::vector<uint8_t>& out);
bool writeFile(const std::string& path, const std::vector<uint8_t>& data); // also reads it back to check
