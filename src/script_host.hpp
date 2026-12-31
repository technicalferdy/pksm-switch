// What PKSM's scripts can ask of the app. script_api.cpp turns script calls into these.
// A script runs on its own thread: each question waits here until the person has answered it on screen.
#pragma once
#include "session.hpp"
#include "utils/DateTime.hpp"
#include <memory>
#include <string>
#include <vector>

struct TitleLoader // the names the script API was written against
{
    struct Save { pksm::Sav* s = nullptr; pksm::Sav* operator->() const { return s; } pksm::Sav& operator*() const { return *s; } pksm::Sav* get() const { return s; } };
    static Save save;
};
namespace script
{
    struct Ask { enum Kind { Warn, Choice, Menu, Text, Number, Slot, PickBank } kind; std::string title; std::vector<std::string> options; int max = 0; };
    struct Answer { bool cancelled = true; int choice = -1; std::string text; int box = 0, slot = 0; bool bank = false; };
    struct Entry { std::string name, file; bool own; }; // own: from the SD card

    // For the app
    std::vector<Entry> list(pksm::Sav&);
    void start(Session&, const std::string& file);
    bool running();
    const Ask* asking(int waitMs = 0); // the question on hold, if there is one
    void answer(Answer);
    void stop(); // at the next statement
    std::string splash();
    bool finished(std::string& error); // true once, when it has ended. The error is empty when it went well

    // For the script API
    int menu(const std::string& title, const std::vector<std::string>& options);
    std::string type(const std::string& hint, int max, bool number);
    bool pickSlot(int& bank, int& box, int& slot);
    void pickBank();
    uint32_t address();
    bool bankPut(int box, int slot, const pksm::PKX&);
    std::unique_ptr<pksm::PKX> bankGet(int box, int slot);
    int bankBoxes();
    std::unique_ptr<pksm::PKX> newMon(int species);
    std::string noPath();
    std::string reason(pksm::Sav::BadTransferReason);
    int zip(std::vector<u8>& out, const u8* data, size_t size);
    int unzip(const u8* data, size_t size, std::vector<u8>& out);
}
namespace Gui
{
    void warn(const std::string&);
    bool showChoiceMessage(const std::string&);
    void waitFrame(const std::string&);
}
