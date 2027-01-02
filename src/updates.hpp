// Looks on GitHub for a newer PKSM-NX, downloads it when asked, and puts it in place of this one as PKSM closes.
// The version before it is kept as previous.nro.bak in PKSM's folder.
#pragma once
#include <string>
namespace updates
{
    enum State { Idle, Looking, UpToDate, Found, Downloading, Ready, Failed };
    bool possible();
    void open(const char* self, const std::string& version); // self: where this pksm.nro is on the SD card
    void look();
    void download();
    void stop();
    bool pump();              // every frame; true when a check or a download has just ended
    State state();
    std::string latest();     // the newer version's number
    std::string trouble();    // why it failed
    int percent();
    void restartAfter();      // start the new version straight away once this one has closed
    void finish();            // the very last thing PKSM does, when it has closed its own file
    bool newer(const std::string& a, const std::string& b);
}
