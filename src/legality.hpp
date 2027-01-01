// Asks the checker running on a computer on the same Wi-Fi (checker/Program.cs) whether Pokémon are legal, by PKHeX's rules.
#pragma once
#include "pkx/PKX.hpp"
#include <memory>
#include <string>
#include <vector>

namespace legality
{
    extern bool computer; // ask a computer, even when PKHeX is built in
    struct Answer { int status = 2; std::string text; }; // 0 legal, 1 not legal, 2 couldn't check
    // address is the computer to ask, or "" to look for it. At most 30 Pokémon. "" when it worked, otherwise why not.
    std::string check(const std::vector<std::unique_ptr<pksm::PKX>>&, const std::string& address, std::vector<Answer>&);
    // Asks for a legal version. answer.status: 0 already legal, 1 made (in "made"), 2 none found.
    struct Trainer { std::string name; uint32_t id; uint8_t gender, language, version; };
    // Event Pokémon from PKHeX's collection: the list for one kind of game, and one of them as this trainer would get it.
    std::string events(const std::string& kind, const std::string& address, std::vector<std::pair<int, std::string>>& out);
    std::string event(const std::string& kind, int which, const Trainer&, const std::string& address, Answer& answer, std::unique_ptr<pksm::PKX>& made);
    std::string fix(const pksm::PKX&, const std::string& address, Answer& answer, std::unique_ptr<pksm::PKX>& made);
}
