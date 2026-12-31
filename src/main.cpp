// PKSM for Nintendo Switch: first read-only version. GPLv3, like PKSM and PKSM-Core.
#include "gfx.hpp"
#include "platform.hpp"
#include "save_view.hpp"
#include "utils/i18n.hpp"
#ifdef __SWITCH__
#include <switch.h>
#endif
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <sstream>

namespace
{
constexpr Col NAVY = hex(0x0f1659), INDIGO = hex(0x283593), WHITE = hex(0xffffff), BLACK = hex(0), MAROON = hex(0x4d1414), GOLD = hex(0xf3c243);

struct App
{
    enum Screen { Picker, Menu, Storage };
    Gfx g;
    Screen screen = Picker;
    bool quit = false;
    std::vector<SaveEntry> saves;
    int pick = 0, menu = 0, box = 0, slot = 0;
    std::unique_ptr<SaveView> save;
    std::vector<Mon> mons;
    std::string message;
    struct Hit { Rect r; std::function<void()> go; };
    std::vector<Hit> hits;

    void hit(Rect r, std::function<void()> f) { hits.push_back({r, std::move(f)}); }
    void loadBox() { mons.clear(); for (int i = 0; i < 30; i++) mons.push_back(save->mon(box, i)); }
    void turn(int d) { box = (box + d + save->boxes) % save->boxes; loadBox(); }
    void openSave()
    {
        if (saves.empty()) return;
        std::vector<uint8_t> f; std::string e;
        save.reset();
        if (platform::readSave(saves[pick], f, e)) save = SaveView::open(f, e);
        if (!save) { message = e; return; }
        if (save->game.empty()) save->game = saves[pick].title;
        box = save->currentBox; slot = 0; menu = 0; loadBox(); screen = Menu;
    }
    void choose(int m)
    {
        menu = m;
        if (m == 0) screen = Storage;
        else message = "This screen isn't built yet. Storage is the first one working.";
    }

    // ---- input
    void press(uint32_t b)
    {
        if (!message.empty()) { if (b & (BtnA | BtnB)) message.clear(); return; }
        const int dx = (b & BtnRight ? 1 : 0) - (b & BtnLeft ? 1 : 0), dy = (b & BtnDown ? 1 : 0) - (b & BtnUp ? 1 : 0);
        if (screen == Picker)
        {
            const int n = saves.size();
            if (n && (dx || dy)) { int t = pick + dx + dy * 4; if (t >= 0 && t < n) pick = t; }
            if (b & BtnA) openSave();
            if (b & BtnPlus) quit = true;
        }
        else if (screen == Menu)
        {
            int c = std::clamp(menu % 2 + dx, 0, 1), r = std::clamp(menu / 2 + dy, 0, 2); menu = r * 2 + c;
            if (b & BtnA) choose(menu);
            if (b & BtnB) { save.reset(); screen = Picker; }
        }
        else
        {
            int c = slot % 6 + dx, r = std::clamp(slot / 6 + dy, 0, 4);
            if (c < 0) { turn(-1); c = 5; } else if (c > 5) { turn(1); c = 0; }
            slot = r * 6 + c;
            if (b & BtnL) turn(-1);
            if (b & BtnR) turn(1);
            if (b & BtnB) screen = Menu;
        }
    }
    void tap(float x, float y)
    {
        if (!message.empty()) { message.clear(); return; }
        for (int i = int(hits.size()) - 1; i >= 0; i--) if (hits[i].r.has(x, y)) { auto f = hits[i].go; f(); return; }
    }

    // ---- shared pieces
    void hints(std::vector<std::pair<std::string, std::string>> h, bool dark)
    {
        float w = -30; for (auto& [k, t] : h) w += k.size() / 2 * 0 + (k == "LR" ? 60 : 28) + 6 + g.width(t, 17, false) + 30;
        float x = 640 - w / 2;
        for (auto& [k, t] : h)
        {
            for (char c : k) { g.round({x, 678, 28, 28}, 14, dark ? WHITE : NAVY); g.text(std::string(1, c), x + 14, 692, 15, dark ? NAVY : WHITE, Center, true); x += 32; }
            x += 2 + g.text(t, x + 2, 692, 17, dark ? WHITE : BLACK) + 30;
            const uint32_t b = k == "A" ? BtnA : k == "B" ? BtnB : k == "+" ? BtnPlus : 0;
            if (b) hit({x - 100, 664, 90, 56}, [this, b] { press(b); });
        }
    }
    void backdrop(Col tl, Col tr, Col bl, Col br, Col arc, Col shade)
    {
        g.quad({0, 0, 1280, 720}, tl, tr, bl, br);
        Col ln = hex(0xffffff, 60);
        for (int j = -2; j < 24; j++) for (int i = -4; i < 32; i++)
        {
            auto p = [&](float a, float b) { float x = i * 44 + a, y = j * 38 + b + 200; return SDL_FPoint{x * .978f + y * .208f - 40, y * .978f - x * .208f}; };
            auto a = p(0, 38), b = p(22, 0), c = p(44, 38), d = p(0, 0), e = p(44, 0);
            if (std::max(a.y, c.y) < 40 || std::min(b.y, e.y) > 690) continue;
            g.line(a.x, a.y, b.x, b.y, 1.2f, ln); g.line(b.x, b.y, c.x, c.y, 1.2f, ln); g.line(d.x, d.y, e.x, e.y, 1.2f, ln);
        }
        auto curve = [](float x) { float t = x / 1280; return 80 * t * (1 - t); };
        const int N = 64;
        for (int k = 0; k < 2; k++) for (int i = 0; i < N; i++)
        {
            float x0 = 1280.f * i / N, x1 = 1280.f * (i + 1) / N, o = k ? 0 : 5; Col c = k ? arc : shade;
            float a = 84 - curve(x0) + o, b = 84 - curve(x1) + o, A = 630 + curve(x0) - o, B = 630 + curve(x1) - o;
            column(x0, x1, 0, 0, a, b, c); column(x0, x1, A, B, 720, 720, c);
        }
    }
    void column(float x0, float x1, float t0, float t1, float b0, float b1, Col c) { g.strip(x0, x1, t0, t1, b0, b1, c); }
    void tag(const std::string& s, Col c)
    {
        float w = g.width(s, 20, true) + 60;
        g.round({1280 - w, 14, w + 10, 40}, 6, c); g.text(s, 1248, 34, 20, WHITE, Right, true);
    }
    void pill(Rect r, const std::string& t, bool gold, std::function<void()> f, bool on = true)
    {
        g.round({r.x, r.y + 3, r.w, r.h}, r.h / 2, hex(0x141946, 100)); g.round(r, r.h / 2, WHITE);
        g.round({r.x + 3, r.y + 3, r.w - 6, r.h - 6}, r.h / 2, gold ? hex(0xa87708) : hex(0x1c7fd0));
        g.round({r.x + 6, r.y + 6, r.w - 12, r.h - 12}, r.h / 2, gold ? hex(0xffe08a) : hex(0xe6fdff), gold ? GOLD : hex(0x9deefb));
        if (!on) g.round(r, r.h / 2, hex(0xdfe6dd, 170));
        g.text(t, r.x + r.w / 2, r.y + r.h / 2, 19, on ? BLACK : hex(0x4c584a), Center, true);
        hit(r, std::move(f));
    }
    static Col typeColour(const Mon& m)
    {
        static const std::map<std::string, uint32_t> c = {{"Normal", 0xc9c3b4}, {"Fighting", 0xd0603c}, {"Flying", 0x9db8ee}, {"Poison", 0xa565c0}, {"Ground", 0xd9b45c}, {"Rock", 0xbfa65a}, {"Bug", 0xa9bd38}, {"Ghost", 0x8273b5}, {"Steel", 0xb1bdc8}, {"Fire", 0xf08040}, {"Water", 0x5f9cec}, {"Grass", 0x76c266}, {"Electric", 0xf4cf3c}, {"Psychic", 0xf47fa3}, {"Ice", 0x8fdcdc}, {"Dragon", 0x7a74e6}, {"Dark", 0x8c7a6c}, {"Fairy", 0xf0a8d4}};
        if (!m.types.empty()) if (auto i = c.find(m.types[0]); i != c.end()) return hex(i->second);
        static const uint32_t f[] = {0x76c266, 0xf08040, 0x5f9cec, 0xf4cf3c, 0xb79ad8, 0xf0a8d4, 0x8fdcdc, 0xd9b45c};
        return hex(f[m.species % 8]);
    }
    // Picture names to try, best match first. The rules for forms and genders follow PKHeX's SpriteName.cs.
    static std::vector<std::string> pictures(const Mon& m, bool large)
    {
        if (m.egg) return {"egg"};
        static const int plain[] = {414, 664, 665, 744, 778, 854, 855, 892, 982, 1012, 1013}, byGender[] = {449, 450, 521, 592, 593, 668};
        auto in = [&](auto& list) { return std::find(std::begin(list), std::end(list), m.species) != std::end(list); };
        const int form = in(plain) ? 0 : m.form;
        const std::string id = std::to_string(m.species), sh = m.shiny ? "s" : "";
        std::vector<std::string> v;
        if (large && !form) { if (m.gender == 1) v.push_back("h" + id + "f" + sh); v.push_back("h" + id + sh); }
        auto name = [&](int f) {
            std::string n = id;
            if (f || m.species == 869) n += "-" + std::to_string(f);
            if ((m.species == 25 && f == 8) || (m.species == 133 && f == 1)) n += "p";
            if (m.species == 869) n += "-0"; // Alcremie: the sweet on top isn't read yet
            return n + (m.gender == 1 && in(byGender) ? "f" : "");
        };
        v.push_back(name(form) + sh);
        if (m.shiny) v.push_back(name(form));
        if (form) { v.push_back(name(0) + sh); v.push_back(name(0)); }
        return v;
    }
    // The Pokémon's picture, or a coloured disc with its first letters when there is no artwork.
    void token(const Mon& m, float cx, float cy, float s, bool large = false)
    {
        const Rect b = large ? Rect{cx - 80, cy - 78, 160, 156} : Rect{cx - 34, cy - 32, 68, 64};
        for (auto& n : pictures(m, large)) if (g.image(n, b, large ? 9 : 1.6f)) { if (m.shiny) star(b.x + b.w - (large ? 8 : 9), b.y + (large ? 16 : 11), large ? 14 : 8); return; }
        g.frame({cx - s / 2, cy - s / 2, s, s}, s * .42f, std::max(2.f, s / 26), hex(0x000000, 170), typeColour(m));
        std::string t; int n = 0;
        for (size_t i = 0; i < m.speciesName.size() && n < 3; n++) { size_t k = 1; while (i + k < m.speciesName.size() && (m.speciesName[i + k] & 0xC0) == 0x80) k++; t += m.speciesName.substr(i, k); i += k; }
        g.text(m.egg ? "Egg" : t, cx, cy, s * .32f, BLACK, Center, true);
        if (m.shiny) star(cx + s * .42f, cy - s * .4f, s * .17f);
    }
    void star(float x, float y, float r)
    {
        for (int i = 0; i < 5; i++) { float a = -1.5708f + i * 1.2566f; auto p = [&](float t, float q) { return SDL_FPoint{x + std::cos(t) * q, y + std::sin(t) * q}; }; g.poly({p(a, r), p(a + .6283f, r * .45f), {x, y}, p(a - .6283f, r * .45f)}, hex(0xd42a2a)); }
    }

    // ---- screens
    void drawPicker()
    {
        g.rect({0, 0, 1280, 720}, NAVY); g.rect({0, 0, 1280, 68}, INDIGO); g.rect({0, 652, 1280, 68}, INDIGO);
        g.text("Choose a save to open", 32, 34, 28, WHITE, Left, true); g.text("Version 0.3", 1248, 34, 17, hex(0xbbd0fe), Right);
        g.round({32, 92, 760, 536}, 10, INDIGO); g.round({816, 92, 432, 536}, 10, INDIGO);
        g.text("Saves found", 52, 126, 20, WHITE, Left, true);
        if (saves.empty()) { g.text("No supported saves found.", 412, 340, 22, WHITE, Center, true); g.text("Start a game once so it has a save, then reopen PKSM.", 412, 376, 17, hex(0xbbd0fe), Center); }
        const int page = pick / 8, from = page * 8;
        for (int i = from; i < std::min<int>(saves.size(), from + 8); i++)
        {
            int k = i - from; Rect r{52.f + k % 4 * 184, 154.f + k / 4 * 232, 168, 216};
            g.frame(r, 10, 4, i == pick ? hex(0x8fecfb) : NAVY, NAVY);
            static const uint32_t pal[] = {0x1d7fb8, 0xb3205e, 0x3f6d86, 0xb9301f, 0x6a35a5, 0x1f7a4d, 0xa8662e, 0x2b4fa3};
            uint32_t h = 7; for (char c : saves[i].title) h = h * 31 + uint8_t(c);
            g.round({r.x + 14, r.y + 14, 140, 118}, 6, hex(pal[h % 8]));
            g.text(saves[i].title.substr(0, 1), r.x + 84, r.y + 73, 54, WHITE, Center, true);
            g.text(saves[i].title, r.x + 84, r.y + 156, 16, WHITE, Center, true, 148);
            g.text(saves[i].locked ? "In use or locked" : saves[i].user, r.x + 84, r.y + 184, 15, saves[i].locked ? hex(0xffd27a) : hex(0xbbd0fe), Center, false, 148);
            hit(r, [this, i] { if (pick == i) openSave(); else pick = i; });
        }
        if (saves.size() > 8) g.text("Page " + std::to_string(page + 1) + " of " + std::to_string((saves.size() + 7) / 8), 772, 126, 17, WHITE, Right);
        if (!saves.empty())
        {
            auto& s = saves[pick];
            g.text(s.title, 836, 140, 24, WHITE, Left, true, 392); g.text("User: " + s.user, 836, 174, 17, hex(0xbbd0fe), Left, false, 392);
            g.round({836, 204, 392, 150}, 8, hex(0x1b257d));
            g.text("Read-only version", 856, 232, 18, WHITE, Left, true);
            g.text("You can look through your boxes.", 856, 264, 16, WHITE);
            g.text("Nothing in your save can be changed", 856, 290, 16, WHITE); g.text("or written back yet.", 856, 316, 16, WHITE);
            pill({836, 556, 392, 52}, "Load", true, [this] { openSave(); });
        }
        hints({{"A", "Load"}, {"+", "Exit"}}, true);
    }
    void icon(int i, float x, float y)
    {
        Col c = hex(0xc5cae9); auto L = [&](float a, float b, float d, float e) { g.line(x + a, y + b, x + d, y + e, 4, c); };
        if (i == 0) { L(0, 14, 26, 2); L(26, 2, 52, 14); L(0, 14, 26, 26); L(26, 26, 52, 14); L(0, 14, 0, 40); L(52, 14, 52, 40); L(26, 26, 26, 52); L(0, 40, 26, 52); L(52, 40, 26, 52); }
        else if (i == 1) { L(4, 8, 28, 8); L(4, 8, 4, 48); L(4, 48, 44, 48); L(44, 48, 44, 28); L(18, 36, 22, 24); L(22, 24, 44, 2); L(44, 2, 52, 10); L(52, 10, 30, 32); L(30, 32, 18, 36); }
        else if (i == 2) { L(2, 16, 50, 16); L(2, 16, 2, 26); L(50, 16, 50, 26); L(2, 26, 50, 26); L(6, 26, 6, 50); L(46, 26, 46, 50); L(6, 50, 46, 50); L(26, 16, 26, 50); L(26, 16, 14, 4); L(26, 16, 38, 4); }
        else if (i == 3) { L(8, 2, 34, 2); L(34, 2, 46, 14); L(46, 14, 46, 52); L(8, 2, 8, 52); L(8, 52, 46, 52); L(22, 24, 16, 32); L(16, 32, 22, 40); L(32, 24, 38, 32); L(38, 32, 32, 40); }
        else if (i == 4) { L(6, 18, 48, 18); L(6, 18, 6, 50); L(48, 18, 48, 50); L(6, 50, 48, 50); L(16, 18, 16, 6); L(16, 6, 38, 6); L(38, 6, 38, 18); L(6, 32, 48, 32); }
        else { for (int k = 0; k < 8; k++) { float a = k * .7854f; L(26 + std::cos(a) * 17, 26 + std::sin(a) * 17, 26 + std::cos(a) * 26, 26 + std::sin(a) * 26); } g.frame({x + 9, y + 9, 34, 34}, 17, 4, c, INDIGO); g.round({x + 21, y + 21, 10, 10}, 5, c); }
    }
    void drawMenu()
    {
        backdrop(hex(0x9ebae9), hex(0x8babdd), hex(0x8babdd), hex(0x6f97cf), hex(0xeefcff), hex(0x33496f, 90));
        g.text("PKSM", 32, 34, 28, BLACK, Left, true); tag("Read-only preview", hex(0x0f3050));
        g.round({32, 103, 420, 500}, 10, hex(0x141946, 77)); g.round({32, 100, 420, 500}, 10, hex(0xf0faff, 220));
        g.text(save->game, 56, 136, 24, BLACK, Left, true, 372); g.text(saves[pick].user, 56, 168, 17, BLACK, Left, false, 372);
        char id[24]; snprintf(id, sizeof id, "%06u", unsigned(save->tid));
        auto n = [](int v) { return v < 0 ? std::string("Not read yet") : std::to_string(v); };
        std::pair<const char*, std::string> rows[] = {{"Generation", save->generation}, {"Trainer Name", save->trainer}, {"Trainer ID", id}, {"Badges", n(save->badges)}, {"Money", std::to_string(save->money)}, {"Hours played", n(save->hours)}, {"Dex seen / caught", save->dexSeen < 0 ? "Not read yet" : n(save->dexSeen) + " / " + n(save->dexCaught)}};
        for (int i = 0; i < 7; i++) { float y = 198 + i * 54; if (i % 2 == 0) g.rect({32, y, 420, 54}, hex(0x5d86c1, 64)); g.text(rows[i].first, 56, y + 27, 19, BLACK); g.text(rows[i].second, 428, y + 27, 19, BLACK, Right, true, 200); }
        const char* names[] = {"Storage", "Editor", "Events", "Scripts", "Bag", "Settings"};
        for (int i = 0; i < 6; i++)
        {
            Rect r{476.f + i % 2 * 394, 100.f + i / 2 * 170, 378, 154};
            if (i == menu) g.round({r.x - 5, r.y - 5, r.w + 10, r.h + 14}, 12, WHITE);
            g.round({r.x, r.y + 4, r.w, r.h}, 8, hex(0x0f1659, 150)); g.round(r, 8, NAVY); g.round({r.x + 10, r.y, r.w - 10, r.h}, 8, INDIGO); g.rect({r.x + 10, r.y, 8, r.h}, INDIGO);
            icon(i, r.x + 44, r.y + 51); g.text(names[i], r.x + 126, r.y + (i ? 62 : 77), 26, WHITE, Left, true);
            if (i) g.text("Not built yet", r.x + 126, r.y + 98, 16, hex(0xc5cae9));
            hit(r, [this, i] { choose(i); });
        }
        hints({{"A", "Select"}, {"B", "Back"}}, false);
    }
    void boxBar(float x, const std::string& name, bool live)
    {
        g.rect({x, 95, 456, 48}, hex(0x144614, 100)); g.quad({x, 92, 456, 48}, hex(0xddd6cd), hex(0xddd6cd), WHITE, WHITE);
        for (int k = 0; k < 2; k++) { Rect r{x + k * 404, 92, 52, 48}; g.rect(r, GOLD); g.text(k ? "R" : "L", r.x + 26, 116, 20, BLACK, Center, true); if (live) hit(r, [this, k] { turn(k ? 1 : -1); }); }
        g.text(name, x + 228, 116, 22, BLACK, Center, true, 330);
        g.frame({x, 152, 456, 360}, 8, 2, WHITE, hex(0xa9e2a3));
    }
    void drawStorage()
    {
        backdrop(hex(0xa1e99e), hex(0x7dd177), hex(0x90dd8b), hex(0x65c15d), hex(0xf3ffe9), hex(0x3f7a3a, 90));
        g.text("Storage", 32, 34, 28, BLACK, Left, true); tag(save->game, MAROON);
        boxBar(32, "Bank", false);
        g.text("Your bank will go here", 260, 318, 20, BLACK, Center, true); g.text("It comes with moving Pokémon", 260, 350, 17, BLACK, Center);
        boxBar(792, save->boxName(box), true);
        for (int i = 0; i < 30; i++)
        {
            Rect r{792.f + i % 6 * 76, 152.f + i / 6 * 72, 76, 72};
            if (i == slot) g.round(r, 8, hex(0xffffff, 200));
            if (!mons[i].empty) token(mons[i], r.x + 38, r.y + 36, 54);
            hit(r, [this, i] { slot = i; });
        }
        float px = 792 + slot % 6 * 76 + 36, py = 152 + slot / 6 * 72 - 16 + std::sin(SDL_GetTicks() / 180.f) * 3;
        g.poly({{px, py + 42}, {px - 3, py + 11}, {px + 24, py - 1}, {px + 18, py + 22}}, WHITE); g.poly({{px + 2, py + 37}, {px, py + 13}, {px + 20, py + 3}, {px + 15, py + 20}}, hex(0xd42a2a));
        // details
        g.round({512, 95, 256, 420}, 10, hex(0x144614, 90)); g.round({512, 92, 256, 420}, 10, hex(0xf3fdef));
        const Mon& m = mons[slot];
        if (m.empty) g.text("Empty slot", 640, 300, 20, BLACK, Center, true);
        else
        {
            token(m, 640, 174, 136, true);
            g.image("ball" + std::to_string(m.ball), {522, 98, 34, 34});
            g.text(m.egg ? "Egg" : m.nickname, 528, 272, 21, BLACK, Left, true, 196);
            if (m.gender < 2) g.text(m.gender ? "♀" : "♂", 752, 272, 21, m.gender ? hex(0xb3205e) : hex(0x1d5fb8), Right, true);
            g.text("#" + std::to_string(m.species) + " " + m.speciesName, 528, 298, 16, BLACK, Left, false, 160); g.text("Lv. " + std::to_string(m.level), 752, 298, 16, BLACK, Right);
            for (size_t i = 0; i < m.types.size(); i++) { Rect r{528.f + i * 116, 314, m.types.size() == 1 ? 224.f : 108.f, 24}; Mon t; t.types = {m.types[i]}; g.round(r, 5, typeColour(t)); g.text(m.types[i], r.x + r.w / 2, r.y + 12, 15, BLACK, Center, true); }
            auto dash = [&](float y) { for (float x = 528; x < 752; x += 12) g.rect({x, y, 7, 2}, hex(0x4a8a44)); };
            char id[24]; snprintf(id, sizeof id, "ID %06u", unsigned(m.tid));
            dash(350); g.text(m.ot, 528, 374, 17, BLACK, Left, false, 116); g.text(id, 752, 374, 17, BLACK, Right); g.text("Nature", 528, 400, 17, BLACK); g.text(m.nature, 752, 400, 17, BLACK, Right); dash(420);
            const char* k[] = {"HP", "Atk", "Def", "SpA", "SpD", "Spe"};
            for (int i = 0; i < 6; i++) { float x = 547 + i * 37.3f; g.text(k[i], x, 446, 13, BLACK, Center); g.text(std::to_string(m.ivs[i]), x, 472, 17, BLACK, Center, true); }
        }
        const char* b[] = {"View", "Clear", "Release", "Dump", "Clone", "Swap boxes"};
        for (int i = 0; i < 6; i++) pill({32.f + i * 204.7f, 536, 192.6f, 56}, b[i], i == 5, [this] { message = "Editing is switched off in this read-only version."; }, false);
        hints({{"LR", "Change box"}, {"B", "Back"}}, false);
    }
    void draw()
    {
        hits.clear(); g.begin();
        if (screen == Picker) drawPicker(); else if (screen == Menu) drawMenu(); else drawStorage();
        if (!message.empty()) { g.rect({0, 0, 1280, 720}, hex(0, 190)); g.frame({260, 270, 760, 180}, 14, 4, WHITE, INDIGO); g.text(message, 640, 336, 20, WHITE, Center, true, 720); g.text("Press A or tap to continue", 640, 396, 17, hex(0xbbd0fe), Center); }
    }
};
}

int main(int argc, char** argv)
{
    std::string error, shot, keys;
    for (int i = 1; i + 1 < argc; i += 2) { if (std::string(argv[i]) == "--shot") shot = argv[i + 1]; if (std::string(argv[i]) == "--keys") keys = argv[i + 1]; }
    if (!platform::init(error)) { platform::exit(); return 1; }
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) { platform::exit(); return 1; }
#ifdef __SWITCH__
    const int w = 1920, h = 1080; const Uint32 flags = SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC;
#else
    const int w = 1280, h = 720; const Uint32 flags = shot.empty() ? SDL_RENDERER_PRESENTVSYNC : SDL_RENDERER_SOFTWARE;
#endif
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_Window* win = SDL_CreateWindow("PKSM Switch preview", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, 0);
    SDL_Renderer* ren = win ? SDL_CreateRenderer(win, -1, flags) : nullptr;
    int code = 1;
    if (ren)
    {
        App a;
        if (a.g.init(ren, platform::resources() + "fonts/"))
        {
            a.g.openArt(platform::resources() + "art.pak");
            i18n::init(pksm::Language::ENG);
            a.saves = platform::listSaves();
            code = 0;
            if (!shot.empty())
            {
                std::stringstream ss(keys); std::string k;
                const std::map<std::string, uint32_t> m = {{"A", BtnA}, {"B", BtnB}, {"L", BtnL}, {"R", BtnR}, {"UP", BtnUp}, {"DOWN", BtnDown}, {"LEFT", BtnLeft}, {"RIGHT", BtnRight}, {"+", BtnPlus}};
                a.draw();
                while (std::getline(ss, k, ',')) { if (m.count(k)) a.press(m.at(k)); a.draw(); }
                SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
                SDL_RenderReadPixels(ren, nullptr, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch); SDL_SaveBMP(s, shot.c_str()); SDL_FreeSurface(s);
            }
            else while (!a.quit)
            {
                for (SDL_Event e; SDL_PollEvent(&e);)
                {
                    if (e.type == SDL_QUIT) a.quit = true;
                    if (e.type == SDL_FINGERDOWN) a.tap(e.tfinger.x * Gfx::W, e.tfinger.y * Gfx::H);
#ifndef __SWITCH__
                    if (e.type == SDL_MOUSEBUTTONDOWN) a.tap(e.button.x, e.button.y);
                    if (e.type == SDL_KEYDOWN) switch (e.key.keysym.sym)
                    {
                        case SDLK_RETURN: case SDLK_a: a.press(BtnA); break; case SDLK_ESCAPE: case SDLK_b: a.press(BtnB); break;
                        case SDLK_q: case SDLK_l: a.press(BtnL); break; case SDLK_w: case SDLK_r: a.press(BtnR); break;
                        case SDLK_UP: a.press(BtnUp); break; case SDLK_DOWN: a.press(BtnDown); break; case SDLK_LEFT: a.press(BtnLeft); break; case SDLK_RIGHT: a.press(BtnRight); break;
                        default: break;
                    }
#endif
                }
#ifdef __SWITCH__
                if (!appletMainLoop()) break;
#endif
                if (uint32_t b = platform::buttons()) a.press(b);
                a.draw(); SDL_RenderPresent(ren);
            }
        }
        SDL_DestroyRenderer(ren);
    }
    if (win) SDL_DestroyWindow(win);
    SDL_Quit(); platform::exit();
    return code;
}
