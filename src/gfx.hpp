// Small drawing layer over SDL2: rounded shapes with soft edges, gradients and text.
#pragma once
#include <SDL.h>
#include <cstdint>
#include <cstdio>
#include <list>
#include <map>
#include <string>
#include <vector>
#include "stb_truetype.h"

struct Col { uint8_t r, g, b, a = 255; };
constexpr Col hex(uint32_t v, uint8_t a = 255) { return {uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v), a}; }
struct Rect { float x, y, w, h; bool has(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; } };
enum Align { Left, Center, Right };

class Gfx
{
public:
    static constexpr int W = 1280, H = 720;
    bool init(SDL_Renderer*, const std::string& fonts);
    void close(); // gives back the pictures and closes the artwork file
    void begin(); // works out how big the real screen is
    void quad(Rect, Col tl, Col tr, Col bl, Col br);
    void rect(Rect r, Col c) { quad(r, c, c, c, c); }
    void round(Rect, float radius, Col top, Col bottom);
    void round(Rect r, float radius, Col c) { round(r, radius, c, c); }
    void frame(Rect r, float radius, float width, Col border, Col fill) { round(r, radius, border); round({r.x + width, r.y + width, r.w - 2 * width, r.h - 2 * width}, radius - width, fill); }
    void poly(const std::vector<SDL_FPoint>& convex, Col);
    void strip(float x0, float x1, float t0, float t1, float b0, float b1, Col); // slice of a curved band
    void line(float x1, float y1, float x2, float y2, float w, Col);
    float text(const std::string&, float x, float y, float size, Col, Align = Left, bool bold = false, float maxW = 0);
    // Artwork from art.pak. Fits it inside the box, centred; false if there is no such picture.
    bool image(const std::string& name, Rect box, float maxZoom = 9);
    bool openArt(const std::string& file);
    // The pictures PKSM downloaded itself: one file of pictures and one that says where each is, both only ever added to.
    void openStore(const std::string& path);
    bool has(const std::string& name) const { return index.count(name) || stored.count(name); }
    bool store(const std::vector<std::string>& names, const std::vector<uint8_t>& file, const std::string& prefix); // one picture, under every name
    bool settle(); // what was stored is really on the card
    bool add(const std::string& name, const std::vector<uint8_t>& file); // a picture from somewhere else, such as a game's icon. Kept until PKSM closes
    float width(const std::string&, float size, bool bold);

private:
    struct Tex { SDL_Texture* t; float w, h; std::list<std::string>::iterator use; };
    void fan(const std::vector<SDL_FPoint>&, Col top, Col bottom, float y0, float y1);
    struct Pic { SDL_Texture* t; int w, h; uint64_t used; };
    Pic picture(const std::vector<uint8_t>& file);
    std::map<std::string, Pic> added;
    FILE *art = nullptr, *store1 = nullptr, *store2 = nullptr; uint32_t storeEnd = 0, settled = 0; std::vector<char> lines;
    std::map<std::string, std::pair<uint32_t, uint32_t>> stored;
    std::map<std::string, std::pair<uint32_t, uint32_t>> index;
    std::map<std::string, Pic> pics;
    uint64_t tick = 0;
    SDL_Renderer* r = nullptr;
    float scale = 1;
    std::vector<uint8_t> data[2];
    stbtt_fontinfo font[2];
    std::map<std::string, Tex> cache;
    std::list<std::string> order;
};
