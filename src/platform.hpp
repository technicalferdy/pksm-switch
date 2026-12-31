// Everything that differs between the Switch and the desktop preview.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct SaveEntry
{
    std::string user, title;
    uint64_t app = 0;        // Switch: the game's title id
    uint64_t uid[2] = {0, 0}; // Switch: the user it belongs to
    std::string path;        // desktop: file to open; Switch: file name inside the save
    bool locked = false;     // it exists, but the console would not open it just now
};

enum Button : uint32_t { BtnA = 1, BtnB = 2, BtnX = 4, BtnY = 8, BtnL = 16, BtnR = 32, BtnPlus = 64, BtnUp = 128, BtnDown = 256, BtnLeft = 512, BtnRight = 1024 };

namespace platform
{
    bool init(std::string& error);
    void exit();
    std::string resources(); // folder holding fonts, i18n and personal
    std::vector<SaveEntry> listSaves();
    bool readSave(const SaveEntry&, std::vector<uint8_t>& out, std::string& error); // read-only
    uint32_t buttons(); // pressed since last call; Switch only, the desktop uses the keyboard
}
