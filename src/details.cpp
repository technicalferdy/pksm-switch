#include "details.hpp"
#include "pkx/PKX.hpp"
#include "utils/DateTime.hpp"
#include "utils/utils.hpp"
#include <cstring>
#include <ctime>
#include <random>
using namespace pksm;
namespace details
{
std::string holder(const PKX& p)
{
    const auto& w = where(p); if (!w.holderName) return "";
    return StringUtils::getString(p.rawData().data(), w.holderName, 13);
}
void holder(PKX& p, const std::string& name)
{
    const auto& w = where(p); if (!w.holderName) return;
    auto d = p.rawData(); std::memset(d.data() + w.holderName, 0, 26);
    StringUtils::setString(d.data(), name, w.holderName, 13);
}
int marks(const PKX& p) { const auto& w = where(p); return !w.mark ? 0 : p.generation() == Generation::THREE ? 4 : 6; }
const char* markName(int i) { static const char* n[] = {"Circle", "Triangle", "Square", "Heart", "Star", "Diamond"}; return n[i % 6]; }
static int bitOf(const PKX& p, int i) { return p.generation() == Generation::THREE && (i == 1 || i == 2) ? 3 - i : i; } // the oldest games have these two the other way round
int markColours(const PKX& p) { return where(p).markWide ? 3 : 2; }
int mark(const PKX& p, int i)
{
    const auto& w = where(p); if (i < 0 || i >= marks(p)) return 0;
    auto d = p.rawData(); return w.markWide ? ((d[w.mark] | d[w.mark + 1] << 8) >> (2 * i)) & 3 : d[w.mark] >> bitOf(p, i) & 1;
}
void nextMark(PKX& p, int i)
{
    const auto& w = where(p); if (i < 0 || i >= marks(p)) return;
    auto d = p.rawData(); const int to = (mark(p, i) + 1) % markColours(p);
    if (!w.markWide) { const int b = 1 << bitOf(p, i); d[w.mark] = u8((d[w.mark] & ~b) | (to ? b : 0)); return; }
    unsigned v = d[w.mark] | d[w.mark + 1] << 8; v = (v & ~(3u << (2 * i))) | unsigned(to) << (2 * i); d[w.mark] = u8(v); d[w.mark + 1] = u8(v >> 8);
}
void arrive(PKX& p, const Trainer& t)
{
    const auto& w = where(p); const std::string k = w.kind; if (!w.holderName || (p.egg() && k != "pb8")) return;
    auto d = p.rawData();
    const bool untraded = d[w.holderName] == 0 && d[w.holderName + 1] == 0;
    bool own = p.TID() == t.tid && p.SID() == t.sid && p.otGender() == t.gender && p.otName() == t.name;
    if (own && p.version() != t.version) own = k == "pb7" && u8(p.version()) == 34 && untraded; // caught in GO, brought over by its own trainer
    if (own && (k == "pk9" || k == "pa9") && p.language() != t.language) own = false;
    if (!own && p.egg() && p.metLocation() != 30001) { p.metLocation(30001); p.metDate(Date::today()); } // Brilliant Diamond and Shining Pearl count eggs as traded too
    const auto place = [&] { std::memmove(d.data() + 0x96, d.data() + 0x94, 8); d[0x94] = t.region; d[0x95] = t.country; }; // the last five places it has been, newest first
    const auto received = [&] { const time_t now = time(nullptr); if (const tm* n = localtime(&now); n && n->tm_year >= 118) { const int v[] = {n->tm_year - 100, n->tm_mon + 1, n->tm_mday, n->tm_hour, n->tm_min, n->tm_sec}; for (int i = 0; i < 6; i++) d[0xCB + i] = u8(v[i]); } };
    if (own) { if (k == "pb7" && d[w.holderIsNow]) received(); d[w.holderIsNow] = 0; if (k == "pk6" && !untraded && (d[0x94] != t.region || d[0x95] != t.country)) place(); return; }
    const bool sameName = holder(p) == t.name, sameGender = d[w.holderGender] == u8(t.gender);
    if (k == "pk6")
    {
        const bool noPlace = d[0x94] == 0 && d[0x95] == 0, event = noPlace && p.metLocation() / 10000 == 4 && u8(p.version()) >= 24 && u8(p.version()) <= 27;
        if (!sameName || !sameGender || (noPlace && !event))
        {
            holder(p, t.name); d[w.holderFriend] = p.baseFriendship(); d[0xA3] = 0; place();
        }
        if (d[0xA5] == 0) { static const u8 feels[] = {0, 2, 3, 4, 5, 6, 7, 8, 9, 11, 14, 15, 18, 19}; d[0xA4] = 1; d[0xA5] = 4; d[0xA6] = feels[std::random_device{}() % sizeof feels]; d[0xA8] = 9; d[0xA9] = 0; } // "was traded at a Pokémon Centre"
    }
    else if (k == "pk7") { if (!sameName) { holder(p, t.name); d[w.holderFriend] = p.baseFriendship(); d[0xA3] = 0; } }
    else if (k == "pb7") { if (!sameName)
        {
            const u8 f = p.currentFriendship(); holder(p, t.name); d[w.holderFriend] = f;
            received(); // when it was received
        } } // friendship changes its CP, so it stays
    else if (!sameName || !sameGender)
    {
        std::memset(d.data() + w.memory, 0, 3); d[w.memory + 3] = d[w.memory + 4] = 0;
        holder(p, t.name); d[w.holderLanguage] = u8(t.language); d[w.holderFriend] = p.baseFriendship();
    }
    d[w.holderIsNow] = 1; d[w.holderGender] = u8(t.gender);
}
}
