#include "bank.hpp"
#include "pkx/PA8.hpp"
#include "pkx/PA9.hpp"
#include "pkx/PB7.hpp"
#include "pkx/PK3.hpp"
#include "pkx/PK8.hpp"
#include "pkx/PK9.hpp"
#include "utils/crypto.hpp"
#include <cstdio>
#include <cstring>

bool readFile(const std::string& path, std::vector<uint8_t>& out)
{
    FILE* f = fopen(path.c_str(), "rb"); if (!f) return false;
    fseek(f, 0, SEEK_END); const long n = ftell(f); rewind(f);
    bool ok = n >= 0 && n < 0x4000000;
    if (ok) { out.resize(n); ok = fread(out.data(), 1, n, f) == size_t(n); }
    fclose(f); return ok;
}
bool writeFile(const std::string& path, const std::vector<uint8_t>& d)
{
    FILE* f = fopen(path.c_str(), "wb"); if (!f) return false;
    bool ok = fwrite(d.data(), 1, d.size(), f) == d.size();
    ok = fclose(f) == 0 && ok;
    std::vector<uint8_t> back;
    return ok && readFile(path, back) && back == d;
}

// File: "PKSMNXB1", boxes, then per slot: 4 letters of format name, size, 0x178 bytes. Ends with a SHA-256 of the rest.
static constexpr size_t DATA = 0x178, SLOT = DATA + 8, HEAD = 12;
std::vector<uint8_t> Bank::pack() const
{
    std::vector<uint8_t> o(HEAD + all.size() * SLOT);
    std::memcpy(o.data(), "PKSMNXB1", 8); const uint32_t boxes = BOXES; std::memcpy(&o[8], &boxes, 4);
    for (size_t i = 0; i < all.size(); i++)
    {
        uint8_t* p = &o[HEAD + i * SLOT]; const uint32_t n = all[i].data.size();
        std::memcpy(p, all[i].kind.data(), std::min<size_t>(4, all[i].kind.size())); std::memcpy(p + 4, &n, 4);
        if (n) std::memcpy(p + 8, all[i].data.data(), n);
    }
    auto h = pksm::crypto::sha256(o); o.insert(o.end(), h.begin(), h.end());
    return o;
}
bool Bank::unpack(const std::vector<uint8_t>& f, std::vector<Entry>& out)
{
    if (f.size() != HEAD + size_t(BOXES * SLOTS) * SLOT + 32 || std::memcmp(f.data(), "PKSMNXB1", 8)) return false;
    auto h = pksm::crypto::sha256(std::span<const uint8_t>(f.data(), f.size() - 32));
    if (std::memcmp(h.data(), &f[f.size() - 32], 32)) return false;
    out.assign(BOXES * SLOTS, {});
    for (size_t i = 0; i < out.size(); i++)
    {
        const uint8_t* p = &f[HEAD + i * SLOT]; uint32_t n; std::memcpy(&n, p + 4, 4);
        if (n > DATA) return false;
        if (n) out[i] = {std::string((const char*)p, strnlen((const char*)p, 4)), {p + 8, p + 8 + n}};
    }
    return true;
}
void Bank::load(const std::string& file)
{
    path = file; error.clear(); changed = false; all.assign(BOXES * SLOTS, {});
    if (FILE* f = fopen(path.c_str(), "rb")) fclose(f);
    else if (FILE* b = fopen((path + ".bak").c_str(), "rb"))
    {
        fclose(b); error = "The bank file is missing, but its backup, bank.pknx.bak, is still there. Rename that to bank.pknx to get your Pokémon back."; return;
    }
    else return; // no bank yet
    std::vector<uint8_t> d;
    if (!readFile(path, d) || !unpack(d, all))
    {
        all.assign(BOXES * SLOTS, {});
        error = "The bank file is damaged, so PKSM has left it alone. The copy before it is bank.pknx.bak.";
    }
}
bool Bank::save(std::string& e)
{
    if (!changed) return true;
    const std::string next = path + ".new", old = path + ".bak";
    if (!writeFile(next, pack())) { remove(next.c_str()); e = "The bank could not be written. Is the SD card full?"; return false; }
    std::vector<uint8_t> was;
    if (readFile(path, was)) { remove(old.c_str()); if (rename(path.c_str(), old.c_str()) != 0) { e = "The old bank could not be moved aside."; return false; } }
    if (rename(next.c_str(), path.c_str()) != 0) { rename(old.c_str(), path.c_str()); e = "The new bank could not be put in place."; return false; }
    changed = false; return true;
}
std::unique_ptr<pksm::PKX> Bank::make(const std::string& k, const uint8_t* data, size_t size)
{
    using namespace pksm;
    uint8_t* d = const_cast<uint8_t*>(data); // getPKM copies out of it
    if (k == "pk3") return PKX::getPKM<PK3>(d, size);
    if (k == "pb7") return PKX::getPKM<PB7>(d, size);
    if (k == "pk8") return PKX::getPKM<PK8>(d, size);
    if (k == "pa8") return PKX::getPKM<PA8>(d, size);
    if (k == "pk9") return PKX::getPKM<PK9>(d, size);
    if (k == "pa9") return PKX::getPKM<PA9>(d, size);
    return nullptr;
}
std::unique_ptr<pksm::PKX> Bank::get(int b, int s) const
{
    auto& e = all[b * SLOTS + s];
    return e.data.empty() ? nullptr : make(e.kind, e.data.data(), e.data.size());
}
void Bank::put(int b, int s, const pksm::PKX* pk)
{
    auto& e = all[b * SLOTS + s]; changed = true;
    if (!pk || pk->species() == pksm::Species::None) { e = {}; return; }
    auto c = pk->clone(); if (c->isEncrypted()) c->decrypt();
    auto r = c->rawData(); e = {kind(*c), {r.begin(), r.end()}};
}
