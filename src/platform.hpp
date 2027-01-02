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
    bool added = false;      // a file the user picked on the SD card
};
struct BackupFile { std::string label, path; };

enum Button : uint32_t { BtnA = 1, BtnB = 2, BtnX = 4, BtnY = 8, BtnL = 16, BtnR = 32, BtnPlus = 64, BtnUp = 128, BtnDown = 256, BtnLeft = 512, BtnRight = 1024, BtnZL = 2048, BtnZR = 4096 };

namespace platform
{
    bool init(std::string& error);
    void exit();
    std::string resources();  // folder holding fonts, artwork, i18n and personal
    std::string dataFolder(); // PKSM's own folder: the bank, backups and dumps
    std::string card();       // the top of the SD card, ending in /
    std::vector<SaveEntry> listSaves();
    bool readSave(const SaveEntry&, std::vector<uint8_t>& out, std::string& error); // opens the save read-only
    bool writeSave(const SaveEntry&, const std::vector<uint8_t>& data, std::string& error); // only Session calls this, after its checks
    bool backup(const SaveEntry&, const std::vector<uint8_t>& data, std::string& where);
    std::vector<BackupFile> backups(const SaveEntry&); // newest first
    bool gameIcon(const SaveEntry&, std::vector<uint8_t>& out); // the picture the HOME Menu shows, straight from the console
    bool icon(const SaveEntry&, std::vector<uint8_t>& out); // the user's own picture from the icons folder, or else the game's
    bool network(); // turns Wi-Fi use on the first time it is needed
    uint32_t address(); // this device's own, in network byte order
    std::vector<uint32_t> broadcasts(); // addresses that reach every device on the network, in network byte order
    void stopMusic(); // for good, before closing
    void playMusic(bool on); // the .mp3 files in the music folder, in a random order
    int songs();
    void inBackground(int worker); // called by a thread: moves it off the processor core that draws
    void keepAwake(bool on); // for a download: no dimming or sleeping by itself, and a faster processor
    bool canRestart();                      // whether another program can be started as this one ends
    void startNext(const std::string& nro); // that program, once this one has closed
    bool canStartGame();          // whether a game can be started from here
    void startGame(uint64_t app); // the last thing PKSM does
    void holdHome(bool on); // keeps the HOME button from interrupting a save
    uint32_t buttons(); // pressed since last call; Switch only, the desktop uses the keyboard
    // The console's own keyboard. False when cancelled. The desktop version is handled in main.cpp.
    bool askText(const std::string& title, std::string& text, int maxLength, bool numbers);
}
