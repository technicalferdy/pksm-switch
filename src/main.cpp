#include "app.hpp"
#include "builtin.hpp"
#include "crash.hpp"
#include "pictures.hpp"
#include "updates.hpp"
#include <SDL.h>
#ifdef __SWITCH__
#include <switch.h>
#endif

int main(int argc, char** argv)
{
    std::string error, shot, keys;
    for (int i = 1; i + 1 < argc; i += 2) { if (std::string(argv[i]) == "--shot") shot = argv[i + 1]; if (std::string(argv[i]) == "--keys") keys = argv[i + 1]; }
    std::deque<std::string> typed; for (int i = 1; i + 1 < argc; i += 2) if (std::string(argv[i]) == "--text") typed.push_back(argv[i + 1]);
    if (!platform::init(error)) { platform::exit(); return 1; }
    crash::start((std::string("PKSM-NX ") + VERSION).c_str());
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) { platform::exit(); return 1; }
    SDL_InitSubSystem(SDL_INIT_AUDIO); // without sound, PKSM just has no music
#ifdef __SWITCH__
    const int w = 1920, h = 1080; const Uint32 flags = SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC;
#else
    const int w = 1280, h = 720; const Uint32 flags = shot.empty() ? SDL_RENDERER_PRESENTVSYNC : SDL_RENDERER_SOFTWARE;
#endif
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_Window* win = SDL_CreateWindow("PKSM-NX", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, 0);
    SDL_Renderer* ren = win ? SDL_CreateRenderer(win, -1, flags) : nullptr;
    int code = 1; uint64_t game = 0;
    if (ren)
    {
        App a;
        if (a.g.init(ren, platform::resources() + "fonts/"))
        {
            a.art = a.g.openArt(platform::dataFolder() + "art.pak") || a.g.openArt(platform::resources() + "art.pak"); // a whole set, if someone made one. Otherwise PKSM downloads them
            i18n::init(pksm::Language::ENG);
            if (!a.art) pictures::open(a.g, platform::resources() + "pictures.txt", platform::dataFolder());
            a.loadSettings(); platform::playMusic(a.music); a.findSaves();
            updates::open(argc ? argv[0] : nullptr, VERSION);
            a.offerPictures(); if (a.lookForUpdates) updates::look(); a.tellUpdate = updates::state() == updates::Ready;
            if (argc > 1 && std::string(argv[1]) == "--updated") a.say("Updated to PKSM-NX " VERSION);
            code = 0;
            if (!shot.empty())
            {
                std::stringstream ss(keys); std::string k;
                const std::map<std::string, uint32_t> m = {{"A", BtnA}, {"B", BtnB}, {"L", BtnL}, {"R", BtnR}, {"UP", BtnUp}, {"DOWN", BtnDown}, {"LEFT", BtnLeft}, {"RIGHT", BtnRight}, {"+", BtnPlus}, {"X", BtnX}, {"Y", BtnY}, {"ZL", BtnZL}, {"ZR", BtnZR}};
                a.typed = typed; a.draw();
                while (std::getline(ss, k, ',')) { if (m.count(k)) a.press(m.at(k)); a.pump(true); if (a.later && k != "HOLD") { auto f = std::move(a.later); a.later = {}; f(); }
                    for (int i = 0; i < 1000 && k == "WAIT" && (updates::state() == updates::Looking || updates::state() == updates::Downloading); i++) SDL_Delay(10);
                    for (int i = 0; i < 600 && k == "RUN" && a.downloading(); i++) { SDL_Delay(20); pictures::pump(); a.pumpUpdates(); a.draw(); }
                    a.pumpUpdates(); a.draw(); }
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
                    if (a.typing) // the preview's stand-in for the console keyboard
                    {
                        auto& t = *a.typing;
                        if (e.type == SDL_TEXTINPUT && int(t.text.size()) < t.max * 3 && (!t.numbers || isdigit((unsigned char)e.text.text[0]))) t.text += e.text.text;
                        if (e.type != SDL_KEYDOWN) continue;
                        const auto k = e.key.keysym.sym;
                        if (k == SDLK_BACKSPACE && !t.text.empty()) { while (t.text.size() > 1 && (t.text.back() & 0xC0) == 0x80) t.text.pop_back(); t.text.pop_back(); }
                        if (k == SDLK_ESCAPE) a.typing.reset();
                        if (k == SDLK_RETURN) { auto d = std::move(t); a.typing.reset(); try { d.done(d.text); } catch (const std::exception& x) { a.message = x.what(); } }
                        continue;
                    }
                    if (e.type == SDL_KEYDOWN) switch (e.key.keysym.sym)
                    {
                        case SDLK_RETURN: case SDLK_a: a.press(BtnA); break; case SDLK_ESCAPE: case SDLK_b: a.press(BtnB); break;
                        case SDLK_q: case SDLK_l: a.press(BtnL); break; case SDLK_w: case SDLK_r: a.press(BtnR); break;
                        case SDLK_x: a.press(BtnX); break; case SDLK_y: a.press(BtnY); break; case SDLK_MINUS: a.press(BtnZL); break; case SDLK_EQUALS: a.press(BtnZR); break;
                        case SDLK_UP: a.press(BtnUp); break; case SDLK_DOWN: a.press(BtnDown); break; case SDLK_LEFT: a.press(BtnLeft); break; case SDLK_RIGHT: a.press(BtnRight); break;
                        default: break;
                    }
#endif
                }
#ifdef __SWITCH__
                if (!appletMainLoop()) break;
#endif
                if (uint32_t b = platform::buttons()) a.press(b);
                a.pump(); pictures::pump(); if (const auto n = pictures::news(); !n.empty()) a.say(n);
                a.pumpUpdates(); a.draw(); SDL_RenderPresent(ren);
                if (a.later) // the "Saving" message is on screen now
                {
                    auto f = std::move(a.later); platform::holdHome(true);
                    try { f(); } catch (const std::exception& e) { a.message = std::string("Something went wrong. ") + e.what(); }
                    a.later = {}; platform::holdHome(false);
                }
            }
        }
        game = a.startGame;
        crash::step("closing: music"); platform::stopMusic();
        crash::step("closing: pictures"); pictures::stop(); updates::stop(); a.g.close();
        crash::step("closing: save");
    }
    if (ren) { crash::step("closing: drawing"); SDL_DestroyRenderer(ren); }
    if (win) { crash::step("closing: window"); SDL_DestroyWindow(win); }
    crash::step("closing: SDL"); SDL_Quit();
    crash::step("closing: console services"); platform::exit();
    crash::step("closing: checker"); builtin::stop();
    if (game) { crash::step("starting the game"); platform::startGame(game); } // a waiting update goes in the next time PKSM closes by itself
    else updates::finish();
    crash::step("closed");
    return code;
}
