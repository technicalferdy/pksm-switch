// An open save plus the bank: every change goes through here, and so does writing back.
#pragma once
#include "bank.hpp"
#include "platform.hpp"
#include "save_view.hpp"
#include "sav/Sav.hpp"

struct Place { bool bank; int box, slot; bool operator==(const Place&) const = default; };

class Session
{
public:
    std::unique_ptr<SaveView> view;
    Bank bank;
    bool changed = false; // the game's save has unsaved changes
    bool dirty() const { return changed || bank.changed; }

    std::string open(const SaveEntry&); // "" when it worked, otherwise why not
    void close();
    bool editable() const { return view && view->core(); }
    pksm::Sav& sav() { return *view->core(); }

    std::unique_ptr<pksm::PKX> get(Place) const; // null when empty
    Mon mon(Place) const;
    // These return "" or a reason they were refused. Nothing changes when refused.
    std::string move(Place from, Place to); // swaps when the target is taken
    std::string copy(Place from, Place to);
    std::string release(Place);
    std::string clearBox(bool bank, int box);
    std::string swapBoxes(int bankBox, int gameBox);
    std::string edit(Place, pksm::PKX&);
    std::string canCreate(Place) const; // "" when a new Pokémon can go there
    std::unique_ptr<pksm::PKX> create(pksm::Species); // a new one, caught by this save's own trainer
    pksm::Language language() const; // the game's language
    std::string dump(Place, std::string& where);

    std::string save(std::string& backup);              // the whole safe-save sequence
    std::string restore(const std::string& backupFile); // puts a backup into the game, after backing up what is there

    // Bag
    struct Pouch { pksm::Sav::Pouch id; int slots; bool locked; std::string name; };
    struct Line { int slot, item, count; std::string name; };
    std::vector<Pouch> pouches();
    std::vector<Line> lines(const Pouch&);
    std::vector<std::pair<int, std::string>> addable(const Pouch&);
    int maxCount(const Pouch&);
    void setCount(const Pouch&, const Line&, int count); // 0 removes it
    std::string addItem(const Pouch&, int item);
    bool sameGame(const pksm::PKX& pk) const { return Bank::kind(pk) == kind; } // same format as this save
    std::string itemName(int id); // in this save's own item numbering

    static void setNickname(pksm::PKX&, const std::string&);
    static void setTrainerName(pksm::PKX&, const std::string&);
    static int maxPP(const pksm::PKX&, int move);
    static void healPP(pksm::PKX&);
    static void fixMoves(pksm::PKX&); // closes gaps between moves
    static void setShiny(pksm::PKX&, bool);
    static void setSpecies(pksm::PKX&, pksm::Species);
    static int stat(const pksm::PKX&, pksm::Stat); // worked out fresh; -1 when this game's formula isn't supported
    static void finish(pksm::PKX&); // checksum and the stats stored beside the Pokémon

private:
    std::string check(Place to, const pksm::PKX* pk) const;
    void put(Place, const pksm::PKX* pk);
    std::string partyLock(Place) const;
    pksm::GameVersion version() const;
    std::string writeChecked(const std::vector<uint8_t>& out, std::string& backup);
    static bool same(SaveView& a, SaveView& b);
    SaveEntry entry;
    std::vector<uint8_t> original; // the file as it is on the console
    std::string kind;
};
