// Runs PKSM's scripts: shows their questions, and puts everything back when one fails or is stopped.
#include "app.hpp"
#include "script_host.hpp"
using script::Ask; using script::Answer;

void App::openScripts()
{
    const auto all = script::list(s.sav()); if (all.empty()) { message = "PKSM's scripts don't cover this game. They are for FireRed to Sword and Shield."; return; }
    std::vector<std::pair<int, std::string>> o; for (size_t i = 0; i < all.size(); i++) o.push_back({int(i), (all[i].own ? "Yours: " : "") + all[i].name});
    choose("Scripts", o, scriptAt, [this, all](int i) {
        scriptAt = i; choose(all[i].name, {{0, "Cancel"}, {1, "Run it"}}, 1, [this, all, i](int y) { if (y) runScript(all[i].file, all[i].name); else openScripts(); }); });
}
void App::runScript(const std::string& file, const std::string& name) { scriptName = name; before = s.snapshot(); asked = false; script::start(s, file); }
bool App::scriptIdle() { return script::running() && !asked; }
void App::stopScript() { script::stop(); }
std::string App::scriptBusy() { const auto t = script::splash(); return t.empty() ? "Running " + scriptName : t; }
void App::pump(bool wait)
{
    for (int tries = 0; script::running() && tries < (wait ? 400 : 1); tries++)
    {
        std::string e;
        if (script::finished(e))
        {
            bool same = true; asked = false; if (e.empty()) e = s.settle(*before, same); else e = e == "Stopped." ? "The script was stopped." : e; const bool bank = s.bank.changed && !before->bank.changed;
            if (!e.empty()) { s.revert(*before); message = e + " Nothing was changed."; }
            else message = same && !bank ? "The script has finished. It changed nothing." : "The script has finished. Choose Save changes in the menu to keep what it did.";
            before.reset(); lines.clear(); loadBoxes(); return;
        }
        const Ask* q = script::asking(wait ? 50 : 0); if (!q) { if (asked) return; continue; }
        if (asked) // waiting for the person: gone from the screen without an answer means they backed out
        {
            if (!message.empty() || list || typing) return;
            Answer a; a.cancelled = q->kind != Ask::Warn; asked = false; script::answer(a); continue;
        }
        asked = true; const Ask a = *q; auto reply = [this](Answer r) { r.cancelled = false; asked = false; script::answer(std::move(r)); };
        auto options = [&](const std::vector<std::string>& v) { std::vector<std::pair<int, std::string>> o; for (size_t i = 0; i < v.size(); i++) o.push_back({int(i), v[i]}); return o; };
        std::string title = a.title; for (auto& c : title) if (c == '\n') c = ' ';
        if (a.kind == Ask::Warn) message = a.title;
        else if (a.kind == Ask::Choice || a.kind == Ask::Menu)
        {
            auto o = a.kind == Ask::Choice ? std::vector<std::pair<int, std::string>>{{1, "Yes"}, {0, "No"}} : options(a.options);
            choose(title, o, a.kind == Ask::Choice ? 1 : 0, [reply](int i) { Answer r; r.choice = i; reply(r); });
            if (g.width(title, 23, true) > (list->big ? 670 : 560)) message = title; // too long for the list's heading, so it comes first
        }
        else if (a.kind == Ask::Text || a.kind == Ask::Number) ask(title, "", a.max, a.kind == Ask::Number, [reply](std::string t) { Answer r; r.text = t; reply(r); });
        else if (a.kind == Ask::PickBank) choose(title, options(a.options), 0, [this, reply, a](int i) { if (auto e = s.openBank(a.options[i]); !e.empty()) message = e; reply({}); });
        else choose("Choose a Pokémon", {{0, "From the game"}, {1, "From the bank"}}, 0, [this, reply](int bank) {
            std::vector<std::pair<int, std::string>> o; for (int b = 0; b < (bank ? s.bank.boxes() : s.view->boxes); b++) o.push_back({b, boxName(bank ? 0 : 1, b)});
            choose("Which box?", o, 0, [this, reply, bank](int b) {
                std::vector<std::pair<int, std::string>> v; for (int i = 0; i < 30; i++) { const Mon m = s.mon({bank == 1, b, i}); v.push_back({i, std::to_string(i + 1) + ". " + (m.empty ? "Empty" : m.nickname + ", " + m.speciesName)}); }
                choose("Which slot?", v, 0, [reply, bank, b](int i) { Answer r; r.bank = bank; r.box = b; r.slot = i; reply(r); }); }); });
        if (!wait) return; // typing on the console may already have been answered; look again next frame
        if (!asked) continue;
        return;
    }
}
