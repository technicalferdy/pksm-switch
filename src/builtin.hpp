// PKHeX inside PKSM-NX itself: the checker of the checker folder, run by mono-nx. Only the builds made on GitHub have it (see pkhex-app).
#pragma once
#include <string>
namespace builtin
{
    bool made();    // this build has it
    bool there();   // and it can be used now: it needs the memory of a real game, which the Album doesn't give
    const char* version(); // of PKHeX
    void allow();   // the user wants it again after it failed to start
    std::string ask(const std::string& request, std::string& answer); // "" when it worked. The first time takes a few seconds
    bool used();    // it was started since PKSM opened
    void stop();    // last of all, before the program ends
}
