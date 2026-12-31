// Read-only reader for Pokemon Brilliant Diamond / Shining Pearl saves.
// Layout translated from PKHeX (GPLv3): SAV8BS, BoxLayout8b, MyStatus8b, Party8b, PokeCrypto.
// Licensed GPLv3, to match PKSM-Core. Groundwork for SavBDSP / PB8.
#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace bdsp
{
    using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t;
    using Bytes = std::span<const u8>;

    inline u16 r16(Bytes d, size_t o) { return u16(d[o] | d[o + 1] << 8); }
    inline u32 r32(Bytes d, size_t o) { return r16(d, o) | u32(r16(d, o + 2)) << 16; }

    inline std::string utf8(Bytes d, size_t o, size_t bytes)
    {
        std::string s;
        for (size_t i = 0; i + 1 < bytes; i += 2)
        {
            u32 c = r16(d, o + i);
            if (!c) break;
            if (c >= 0xD800 && c < 0xDC00 && i + 3 < bytes)
            {
                u32 lo = r16(d, o + i + 2);
                if (lo >= 0xDC00 && lo < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00); i += 2; }
            }
            if (c < 0x80) s += char(c);
            else if (c < 0x800) { s += char(0xC0 | c >> 6); s += char(0x80 | (c & 63)); }
            else if (c < 0x10000) { s += char(0xE0 | c >> 12); s += char(0x80 | (c >> 6 & 63)); s += char(0x80 | (c & 63)); }
            else { s += char(0xF0 | c >> 18); s += char(0x80 | (c >> 12 & 63)); s += char(0x80 | (c >> 6 & 63)); s += char(0x80 | (c & 63)); }
        }
        return s;
    }

    // ---- MD5 (RFC 1321)
    inline std::array<u8, 16> md5(std::vector<u8> m)
    {
        static constexpr u32 K[64] = {
            0xd76aa478,0xe8c7b756,0x242070db,0xc1bdceee,0xf57c0faf,0x4787c62a,0xa8304613,0xfd469501,0x698098d8,0x8b44f7af,0xffff5bb1,0x895cd7be,0x6b901122,0xfd987193,0xa679438e,0x49b40821,
            0xf61e2562,0xc040b340,0x265e5a51,0xe9b6c7aa,0xd62f105d,0x02441453,0xd8a1e681,0xe7d3fbc8,0x21e1cde6,0xc33707d6,0xf4d50d87,0x455a14ed,0xa9e3e905,0xfcefa3f8,0x676f02d9,0x8d2a4c8a,
            0xfffa3942,0x8771f681,0x6d9d6122,0xfde5380c,0xa4beea44,0x4bdecfa9,0xf6bb4b60,0xbebfbc70,0x289b7ec6,0xeaa127fa,0xd4ef3085,0x04881d05,0xd9d4d039,0xe6db99e5,0x1fa27cf8,0xc4ac5665,
            0xf4292244,0x432aff97,0xab9423a7,0xfc93a039,0x655b59c3,0x8f0ccc92,0xffeff47d,0x85845dd1,0x6fa87e4f,0xfe2ce6e0,0xa3014314,0x4e0811a1,0xf7537e82,0xbd3af235,0x2ad7d2bb,0xeb86d391};
        static constexpr int S[4][4] = {{7,12,17,22},{5,9,14,20},{4,11,16,23},{6,10,15,21}};
        const uint64_t bits = uint64_t(m.size()) * 8;
        m.push_back(0x80);
        while (m.size() % 64 != 56) m.push_back(0);
        for (int i = 0; i < 8; i++) m.push_back(u8(bits >> (8 * i)));
        u32 h[4] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476};
        for (size_t p = 0; p < m.size(); p += 64)
        {
            u32 a = h[0], b = h[1], c = h[2], d = h[3];
            for (int i = 0; i < 64; i++)
            {
                u32 f; int g;
                if (i < 16) { f = (b & c) | (~b & d); g = i; }
                else if (i < 32) { f = (d & b) | (~d & c); g = (5 * i + 1) & 15; }
                else if (i < 48) { f = b ^ c ^ d; g = (3 * i + 5) & 15; }
                else { f = c ^ (b | ~d); g = (7 * i) & 15; }
                f += a + K[i] + r32(m, p + g * 4);
                a = d; d = c; c = b;
                int s = S[i / 16][i % 4];
                b += f << s | f >> (32 - s);
            }
            h[0] += a; h[1] += b; h[2] += c; h[3] += d;
        }
        std::array<u8, 16> out;
        for (int i = 0; i < 16; i++) out[i] = u8(h[i / 4] >> (8 * (i % 4)));
        return out;
    }

    // ---- PB8, the Pokemon format (always 0x158 bytes in these saves, boxes included)
    struct PB8
    {
        static constexpr size_t SIZE = 0x158, STORED = 0x148, BLOCK = 0x50;
        std::array<u8, SIZE> d{};

        static const u8* order(u32 ec)
        {
            static constexpr u8 P[24][4] = {{0,1,2,3},{0,1,3,2},{0,2,1,3},{0,3,1,2},{0,2,3,1},{0,3,2,1},{1,0,2,3},{1,0,3,2},
                {2,0,1,3},{3,0,1,2},{2,0,3,1},{3,0,2,1},{1,2,0,3},{1,3,0,2},{2,1,0,3},{3,1,0,2},
                {2,3,0,1},{3,2,0,1},{1,2,3,0},{1,3,2,0},{2,1,3,0},{3,1,2,0},{2,3,1,0},{3,2,1,0}};
            return P[((ec >> 13) & 31) % 24];
        }
        static void crypt(u8* p, size_t n, u32 seed)
        {
            for (size_t i = 0; i < n; i += 2)
            {
                seed = seed * 0x41C64E6D + 0x6073;
                p[i] ^= u8(seed >> 16); p[i + 1] ^= u8(seed >> 24);
            }
        }
        static PB8 decrypt(Bytes raw)
        {
            PB8 r; std::array<u8, SIZE> t;
            std::memcpy(t.data(), raw.data(), SIZE);
            const u32 ec = r32(raw, 0);
            crypt(t.data() + 8, STORED - 8, ec);
            crypt(t.data() + STORED, SIZE - STORED, ec);
            r.d = t;
            const u8* o = order(ec);
            for (int b = 0; b < 4; b++) std::memcpy(r.d.data() + 8 + b * BLOCK, t.data() + 8 + o[b] * BLOCK, BLOCK);
            return r;
        }
        [[nodiscard]] std::array<u8, SIZE> encrypt() const
        {
            auto t = d; const u32 ec = r32(d, 0); const u8* o = order(ec);
            for (int b = 0; b < 4; b++) std::memcpy(t.data() + 8 + o[b] * BLOCK, d.data() + 8 + b * BLOCK, BLOCK);
            crypt(t.data() + 8, STORED - 8, ec);
            crypt(t.data() + STORED, SIZE - STORED, ec);
            return t;
        }
        [[nodiscard]] u16 species() const { return r16(d, 0x08); }
        [[nodiscard]] u8 form() const { return d[0x24]; }
        [[nodiscard]] u8 level() const { return d[0x148]; }
        [[nodiscard]] bool egg() const { return r32(d, 0x8C) >> 30 & 1; }
        [[nodiscard]] std::string nickname() const { return utf8(d, 0x58, 26); }
        [[nodiscard]] std::string ot() const { return utf8(d, 0xF8, 26); }
        [[nodiscard]] bool checksumValid() const
        {
            u16 s = 0;
            for (size_t i = 8; i < STORED; i += 2) s = u16(s + r16(d, i));
            return s == r16(d, 6);
        }
    };

    // ---- The save file
    class Save
    {
        std::vector<u8> d;
        explicit Save(std::vector<u8> v) : d(std::move(v)) {}

    public:
        static constexpr int BOXES = 40, SLOTS = 30;
        static constexpr size_t HASH = 0xE9818, PARTY = 0x14098, LAYOUT = 0x148AA, BOX = 0x14EF4, STATUS = 0x79BB4, PLAYED = 0x79C04;

        // Size and the revision number at the start of the file must agree.
        static const char* revision(Bytes f)
        {
            if (f.size() < 4) return nullptr;
            const u32 v = r32(f, 0);
            switch (f.size())
            {
                case 0xE9828: return v == 0x25 ? "1.0" : nullptr;
                case 0xEDC20: return v == 0x2C ? "1.1" : nullptr;
                case 0xEED8C: return v == 0x32 ? "1.2" : nullptr;
                case 0xEF0A4: return v == 0x34 ? "1.3" : nullptr;
                default: return nullptr;
            }
        }
        static std::optional<Save> open(std::vector<u8> f)
        {
            if (!revision(f)) return std::nullopt;
            return Save(std::move(f));
        }
        [[nodiscard]] const char* revision() const { return revision(d); }
        // The hash covers the whole file, with the hash itself zeroed.
        [[nodiscard]] bool hashValid() const
        {
            auto t = d; std::memset(t.data() + HASH, 0, 16);
            auto h = md5(std::move(t));
            return std::memcmp(h.data(), d.data() + HASH, 16) == 0;
        }
        [[nodiscard]] std::string ot() const { return utf8(d, STATUS, 0x1A); }
        [[nodiscard]] u32 displayTID() const { return r32(d, STATUS + 0x1C) % 1000000; }
        [[nodiscard]] u32 money() const { return r32(d, STATUS + 0x20); }
        [[nodiscard]] u8 badges() const { return d[STATUS + 0x29]; }
        [[nodiscard]] const char* game() const { return d[STATUS + 0x2B] == 0 ? "Brilliant Diamond" : d[STATUS + 0x2B] == 1 ? "Shining Pearl" : "Unknown"; }
        [[nodiscard]] u16 hours() const { return r16(d, PLAYED); }
        [[nodiscard]] int partyCount() const { return d[PARTY + 6 * PB8::SIZE] > 6 ? 6 : d[PARTY + 6 * PB8::SIZE]; }
        [[nodiscard]] int boxesUnlocked() const { return d[LAYOUT + 0x61D]; }
        [[nodiscard]] int currentBox() const { return d[LAYOUT + 0x61E]; }
        [[nodiscard]] std::string boxName(int b) const
        {
            auto s = utf8(d, LAYOUT + 0x22 * b, 0x22);
            return s.empty() ? "Box " + std::to_string(b + 1) : s;
        }
        [[nodiscard]] Bytes partyRaw(int i) const { return Bytes(d).subspan(PARTY + i * PB8::SIZE, PB8::SIZE); }
        [[nodiscard]] Bytes boxRaw(int b, int s) const { return Bytes(d).subspan(BOX + (b * SLOTS + s) * PB8::SIZE, PB8::SIZE); }
    };
}
