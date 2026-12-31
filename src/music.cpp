// Plays the .mp3 files in the music folder, one after another in a random order.
#include "platform.hpp"
#define DR_MP3_IMPLEMENTATION
#include "dr_mp3/dr_mp3.h"
#include <SDL.h>
#include <algorithm>
#include <dirent.h>
#include <random>

namespace
{
std::vector<std::string> files; size_t at = 0; bool looked = false, open = false; drmp3 song; SDL_AudioDeviceID device = 0; std::vector<float> spare; double pos = 0;
constexpr int RATE = 48000;
bool next()
{
    for (size_t tries = 0; tries < files.size(); tries++)
    {
        if (open) { drmp3_uninit(&song); open = false; }
        const std::string f = files[at]; at = (at + 1) % files.size();
        if (drmp3_init_file(&song, f.c_str(), nullptr)) { open = song.channels == 1 || song.channels == 2; if (open) { spare.clear(); pos = 0; return true; } drmp3_uninit(&song); }
    }
    return false;
}
void SDLCALL fill(void*, Uint8* out, int bytes)
{
    float* o = reinterpret_cast<float*>(out); const int frames = bytes / 8;
    for (int i = 0; i < frames; i++)
    {
        const double step = open ? double(song.sampleRate) / RATE : 1; const size_t need = size_t(pos) * 2 + 4;
        if (open && spare.size() < need)
        {
            float raw[2048]; const auto n = drmp3_read_pcm_frames_f32(&song, 2048 / song.channels, raw);
            if (size_t(pos) * 2 < spare.size()) spare.erase(spare.begin(), spare.begin() + size_t(pos) * 2); else spare.clear();
            pos -= size_t(pos);
            for (drmp3_uint64 k = 0; k < n; k++) for (int c = 0; c < 2; c++) spare.push_back(raw[k * song.channels + (song.channels == 2 ? c : 0)]);
            if (!n) next();
        }
        const size_t p = size_t(pos) * 2; const bool ok = open && p + 3 < spare.size(); const float f = float(pos - size_t(pos));
        for (int c = 0; c < 2; c++) o[i * 2 + c] = ok ? (spare[p + c] * (1 - f) + spare[p + 2 + c] * f) * 0.6f : 0;
        if (ok) pos += step;
    }
}
}
int platform::songs()
{
    if (!looked)
    {
        looked = true; const std::string dir = dataFolder() + "music/";
        if (DIR* d = opendir(dir.c_str())) { while (dirent* e = readdir(d)) { std::string n = e->d_name, x = n.size() > 4 ? n.substr(n.size() - 4) : ""; for (auto& c : x) c = tolower((unsigned char)c); if (n[0] != '.' && x == ".mp3") files.push_back(dir + n); } closedir(d); }
        std::shuffle(files.begin(), files.end(), std::mt19937(std::random_device{}()));
    }
    return int(files.size());
}
void platform::stopMusic()
{
    if (device) { SDL_PauseAudioDevice(device, 1); SDL_CloseAudioDevice(device); device = 0; }
    if (open) { drmp3_uninit(&song); open = false; }
}
void platform::playMusic(bool on)
{
    if (!songs()) return;
    if (!device && on)
    {
        SDL_AudioSpec want{}; want.freq = RATE; want.format = AUDIO_F32SYS; want.channels = 2; want.samples = 4096; want.callback = fill;
        if (!next()) return;
        device = SDL_OpenAudioDevice(nullptr, 0, &want, nullptr, 0);
    }
    if (device) SDL_PauseAudioDevice(device, !on);
}
