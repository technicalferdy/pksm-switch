// Asks the checker running on a computer on the same Wi-Fi (checker/Program.cs) whether Pokémon are legal, by PKHeX's rules.
#pragma once
#include "pkx/PKX.hpp"
#include <memory>
#include <string>
#include <vector>

namespace legality
{
    struct Answer { int status = 2; std::string text; }; // 0 legal, 1 not legal, 2 couldn't check
    // address is the computer to ask, or "" to look for it. At most 30 Pokémon. "" when it worked, otherwise why not.
    std::string check(const std::vector<std::unique_ptr<pksm::PKX>>&, const std::string& address, std::vector<Answer>&);
    // Asks for a legal version. answer.status: 0 already legal, 1 made (in "made"), 2 none found.
    std::string fix(const pksm::PKX&, const std::string& address, Answer& answer, std::unique_ptr<pksm::PKX>& made);
}
