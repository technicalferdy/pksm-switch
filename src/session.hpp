// An open save plus the bank: every change goes through here, and so does writing back.
#pragma once
#include "bank.hpp"
#include "platform.hpp"
#include "save_view.hpp"
#include "sav/Sav.hpp"
#include <functional>

struct Place { bool bank; int box, slot; bool operator==(const Place&) const = default; };

class Session
{
public:
    std::unique_ptr<SaveView> view;
    Bank bank;
    bool changed = false; // the game's save has unsaved changes
    bool dirty() const { return changed || bank.changed; }

    std::string bankName = "Main"; // which bank file is open
    std::string openBank(const std::string& name);
    static std::vector<std::string> bankNames();
    static std::string bankFile(const std::string& name) { return platform::dataFolder() + "banks/" + name + ".pknx"; }
    std::string deleteBank(const std::string& name);
    std::string renameBank(const std::string& to);

    std::string open(const SaveEntry&); // "" when it worked, otherwise why not
    void close();
    bool editable() const { return view && view->core() && !old(); }
    bool old() const { return kind == "pk1" || kind == "pk2"; } // Gen 1 and 2: look and copy out only, because their saves don't come out right yet
    std::string locked() const { return editable() ? "" : old() ? "Gen 1 and 2 saves can be looked at and copied from, but not changed." : "This save can only be viewed."; }
    pksm::Sav& sav() { return *view->core(); }

    // The party counts as one more game box, after the real ones. In Let's Go its Pokémon are in the boxes as well.
    bool hasParty() const { return editable(); }
    bool inParty(Place) const; // in Let's Go: a Pokémon in a box that is in the party too
    std::string note; // something worth saying about what just happened
    int partyBox() const { return hasParty() ? view->boxes : -1; }
    int gameBoxes() const { return view->boxes + (hasParty() ? 1 : 0); }
    std::string gameBoxName(int box) const { return box == partyBox() ? "Party" : view->boxName(box); }

    std::unique_ptr<pksm::PKX> get(Place) const; // null when empty
    Mon mon(Place) const;
    // These return "" or a reason they were refused. Nothing changes when refused.
    std::string move(Place from, Place to, bool convert = false); // swaps when the target is taken
    std::string copy(Place from, Place to, bool convert = false);
    std::string releaseGroup(const std::vector<Place>&); // all in one box
    std::string moveGroup(const std::vector<Place>& from, const std::vector<Place>& to, bool copies);
    bool wouldConvert(Place from, Place to) const; // it would have to become another game's format
    std::string gameName(Place) const;             // the game a Pokémon is from
    std::unique_ptr<pksm::PKX> convert(const pksm::PKX&, std::string& error);
    std::string sort(bool bank, int box, int by, bool down); // box -1 sorts them all
    static const std::vector<std::string>& sortNames();

    // Tools
    std::string giveTMs(int& added);
    std::string livingDex(int& made);
    std::string importFiles(int& added, int& skipped);
    int fillDex();
    int batch(bool bank, int box, const std::function<void(pksm::PKX&)>&); // box -1 is every box
    void setMine(pksm::PKX&); // under this save's trainer
    void setTrainer(const std::string& name, unsigned tid, unsigned sid);
    bool sixDigits() const;
    std::string release(Place);
    std::string clearBox(bool bank, int box);
    std::string swapBoxes(int bankBox, int gameBox);
    std::string edit(Place, pksm::PKX&);
    std::string canCreate(Place) const; // "" when a new Pokémon can go there
    std::unique_ptr<pksm::PKX> create(pksm::Species); // a new one, caught by this save's own trainer
    pksm::Language language() const; // the game's language
    std::string dump(Place, std::string& where);
    void arrive(pksm::PKX&); // records this save's trainer as the one who has it now
    std::vector<std::pair<int, std::string>> unlocks(); // Scarlet and Violet's extras; empty for other games
    int unlock(int which); // how many things it changed
    int boxNameLength() const; // 0: this game's boxes have no names
    std::string renameBox(int box, const std::string&);

    // Around a script: the save and bank as they were, to go back to.
    struct Snapshot { std::vector<uint8_t> file; Bank bank; bool changed; size_t from = 0, to = 0; }; // from, to: a part that is different every time
    Snapshot snapshot();
    void revert(const Snapshot&);
    std::string settle(const Snapshot&, bool& same); // reads the save afresh after a script; "" or what is wrong with it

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
    bool canHold(int item) const;             // whether this game lets a Pokémon hold it
    static bool canHold(const pksm::PKX&);    // whether it can hold anything
    std::string itemName(int id); // in this save's own item numbering

    static void setNickname(pksm::PKX&, const std::string&);
    static void setTrainerName(pksm::PKX&, const std::string&);
    static int trueLevel(const pksm::PKX&);
    static std::vector<std::pair<int, std::string>> places(const pksm::PKX&);
    int forms(pksm::Species) const;
    bool exists(pksm::Species, int form) const; // in the open game
    std::vector<pksm::Species> species() const;
    void firstForm(pksm::PKX&) const; // some regional kinds have no ordinary form in Legends: Arceus
    static void defaultName(pksm::PKX&, pksm::Species);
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
    // Let's Go's one list of Pokémon
    std::string inRow(bool stays, const std::function<std::string()>& change); // stays: Pokémon are changed where they are
    std::string rowParty(Place from, Place to, bool convert, bool copies);
    void rest(const std::vector<uint8_t>& before);
    int rowCount();
    bool inside = false, told = false;
    pksm::GameVersion version() const;
    std::string writeChecked(const std::vector<uint8_t>& out, std::string& backup);
    static bool same(SaveView& a, SaveView& b);
    SaveEntry entry;
    std::vector<uint8_t> original; // the file as it is on the console
    std::string kind;
    void partyPut(int slot, const pksm::PKX*);
};
