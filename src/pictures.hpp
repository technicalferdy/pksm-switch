// Downloads the Pokémon pictures straight from PokeAPI's and PKHeX's own pages, makes them small, and keeps them on the SD card.
// romfs/pictures.txt says where each one is. PKSM shows nothing else meanwhile, as it keeps the console busy. It can be stopped at any time, and goes on where it was.
#pragma once
#include <string>
class Gfx;
namespace pictures
{
    bool possible();                  // this build can download
    void open(Gfx&, const std::string& list, const std::string& folder); // what was downloaded before
    int have(); int all();            // how many pictures
    bool running();
    std::string start();              // "" when it has started
    void stop();                      // waits for what is under way
    void pump();                      // every frame: puts finished pictures on the card
    std::string news();               // said once, when the download ends
    std::string state();              // in words, for Settings
}
