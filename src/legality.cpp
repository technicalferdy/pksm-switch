#include "legality.hpp"
#include "bank.hpp"
#include "builtin.hpp"
#include "platform.hpp"
#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sstream>
#include <sys/socket.h>
#include <unistd.h>
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

namespace
{
constexpr uint16_t PORT = 34587;
// The way to the checker: a connection to a computer, or PKHeX inside this program, which answers all at once.
struct Socket { int fd; bool inside = false; std::string got = {}, problem = {}; size_t at = 0; ~Socket() { if (fd >= 0) close(fd); } };
bool ready(int fd, short what, int ms) { pollfd p{fd, what, 0}; return poll(&p, 1, ms) == 1 && (p.revents & (what | POLLHUP | POLLERR)); }

bool find(sockaddr_in& out)
{
    Socket s{socket(AF_INET, SOCK_DGRAM, 0)}; if (s.fd < 0) return false;
    int yes = 1; setsockopt(s.fd, SOL_SOCKET, SO_BROADCAST, &yes, sizeof yes);
    fcntl(s.fd, F_SETFL, fcntl(s.fd, F_GETFL, 0) | O_NONBLOCK);
    for (int go = 0; go < 4; go++) // broadcasts can get lost, so ask a few times
    {
        for (uint32_t ip : platform::broadcasts())
        {
            sockaddr_in to{}; to.sin_family = AF_INET; to.sin_port = htons(PORT); to.sin_addr.s_addr = ip;
            sendto(s.fd, "PKSM-CHECK?", 11, 0, reinterpret_cast<sockaddr*>(&to), sizeof to);
        }
        if (!ready(s.fd, POLLIN, 500)) continue;
        char b[32]; sockaddr_in from{}; socklen_t n = sizeof from;
        if (recvfrom(s.fd, b, sizeof b, 0, reinterpret_cast<sockaddr*>(&from), &n) == 11 && !std::memcmp(b, "PKSM-CHECK1", 11)) { out = from; out.sin_port = htons(PORT); return true; }
    }
    return false;
}
bool sendAll(Socket& s, const std::string& d)
{
    if (s.inside) { s.problem = builtin::ask(d, s.got); return s.problem.empty(); }
    const int fd = s.fd;
    for (size_t i = 0; i < d.size();)
    {
        if (!ready(fd, POLLOUT, 5000)) return false;
        const ssize_t n = send(fd, d.data() + i, d.size() - i, MSG_NOSIGNAL);
        if (n > 0) i += n; else if (errno != EAGAIN && errno != EWOULDBLOCK) return false;
    }
    return true;
}
bool readAll(Socket& s, void* to, size_t size, int wait = 15000)
{
    if (s.inside) { if (size > s.got.size() - s.at) return false; std::memcpy(to, s.got.data() + s.at, size); s.at += size; return true; }
    const int fd = s.fd;
    for (size_t i = 0; i < size;)
    {
        if (!ready(fd, POLLIN, wait)) return false; // a full box can take a moment, and a rebuild longer
        const ssize_t n = recv(fd, static_cast<char*>(to) + i, size - i, 0);
        if (n > 0) i += n; else if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) return false;
    }
    return true;
}
void put(std::string& s, uint32_t v) { for (int i = 0; i < 4; i++) s += char(v >> (8 * i)); }
bool number(Socket& s, uint32_t& v, int wait = 15000) { uint8_t b[4]; if (!readAll(s, b, 4, wait)) return false; v = b[0] | b[1] << 8 | b[2] << 16 | uint32_t(b[3]) << 24; return true; }
}

static const char* GONE = "The checker stopped answering. Look at its window on your computer. If it's from before this version of PKSM, close it and open it again.";
static std::string lost(const Socket& s) { return s.inside ? s.problem.empty() ? "The built-in checker gave an answer PKSM didn't understand." : s.problem : GONE; }
bool legality::computer = false;
// Connects, and gives back a reason when that didn't work.
static std::string reach(const std::string& address, Socket& s)
{
    if (!legality::computer && builtin::there()) { s.inside = true; return ""; }
    if (!platform::network()) return "Wi-Fi isn't available. Connect the console to the same network as your computer.";
    sockaddr_in to{}; to.sin_family = AF_INET; to.sin_port = htons(PORT);
    if (address.empty()) { if (!find(to)) return "PKSM couldn't find the checker. Open Legality Checker on your computer, and make sure both are on the same Wi-Fi. If it's open, type its address in Settings."; }
    else if (inet_pton(AF_INET, address.c_str(), &to.sin_addr) != 1) return "The checker address in Settings isn't right. It should look like 192.168.1.20.";
    s.fd = socket(AF_INET, SOCK_STREAM, 0); if (s.fd < 0) return "Wi-Fi isn't available.";
    fcntl(s.fd, F_SETFL, fcntl(s.fd, F_GETFL, 0) | O_NONBLOCK);
    int err = 0; socklen_t n = sizeof err;
    if (connect(s.fd, reinterpret_cast<sockaddr*>(&to), sizeof to) != 0 && (errno != EINPROGRESS || !ready(s.fd, POLLOUT, 4000) || getsockopt(s.fd, SOL_SOCKET, SO_ERROR, &err, &n) != 0 || err != 0))
        return "PKSM couldn't reach the checker. Is Legality Checker open on your computer?";
    return "";
}
static void add(std::string& ask, const pksm::PKX& p)
{
    auto c = p.clone(); if (c->isEncrypted()) c->decrypt();
    std::string k = Bank::kind(*c); k.resize(4, '\0'); auto d = c->rawData();
    ask += k; put(ask, d.size()); ask.append(reinterpret_cast<const char*>(d.data()), d.size());
}
static bool text(Socket& s, std::string& t, uint32_t most, int wait = 15000)
{
    uint32_t n; if (!number(s, n, wait) || n > most) return false;
    t.resize(n); return !n || readAll(s, t.data(), n);
}

std::string legality::check(const std::vector<std::unique_ptr<pksm::PKX>>& all, const std::string& address, std::vector<Answer>& out)
{
    out.clear(); if (all.empty() || all.size() > 30) return "There's nothing to check.";
    Socket s{-1}; if (auto e = reach(address, s); !e.empty()) return e;
    std::string ask = "PKLG"; put(ask, all.size()); for (auto& p : all) add(ask, *p);
    uint32_t count; if (!sendAll(s, ask) || !number(s, count) || count != all.size()) return lost(s);
    for (uint32_t i = 0; i < count; i++)
    {
        uint32_t status; Answer a; if (!number(s, status) || status > 2 || !text(s, a.text, 20000)) { out.clear(); return lost(s); }
        a.status = status; out.push_back(std::move(a));
    }
    return "";
}
std::string legality::fix(const pksm::PKX& pk, const std::string& address, Answer& a, std::unique_ptr<pksm::PKX>& made)
{
    made.reset(); Socket s{-1}; if (auto e = reach(address, s); !e.empty()) return e;
    std::string ask = "PKFX", data; add(ask, pk); uint32_t status;
    if (!sendAll(s, ask) || !number(s, status, 200000) || status > 2 || !text(s, a.text, 20000) || !text(s, data, 0x178)) return lost(s);
    a.status = status; if (status != 1) return "";
    made = Bank::make(Bank::kind(pk), reinterpret_cast<const uint8_t*>(data.data()), data.size());
    if (!made || data.size() != pk.rawData().size() || made->species() != pk.species()) { made.reset(); return "The checker sent back something else, so PKSM ignored it."; }
    return "";
}

static std::string eventAsk(std::string kind, uint32_t which, const legality::Trainer& t)
{
    kind.resize(4, '\0'); std::string a = "PKEV" + kind; put(a, which); put(a, t.id); put(a, t.gender); put(a, t.language); put(a, t.version); put(a, t.name.size()); return a + t.name;
}
std::string legality::events(const std::string& kind, const std::string& address, std::vector<std::pair<int, std::string>>& out)
{
    out.clear(); Socket s{-1}; if (auto e = reach(address, s); !e.empty()) return e;
    uint32_t status; std::string t; if (!sendAll(s, eventAsk(kind, 0xFFFFFFFF, {"", 0, 0, 2, 0})) || !number(s, status) || !text(s, t, 2000000)) return lost(s);
    std::stringstream in(t); std::string l; while (std::getline(in, l)) if (const auto p = l.find('\t'); p != std::string::npos && p < 8 && l.find_first_not_of("0123456789") == p) out.push_back({std::stoi(l), l.substr(p + 1)});
    return "";
}
std::string legality::event(const std::string& kind, int which, const Trainer& t, const std::string& address, Answer& a, std::unique_ptr<pksm::PKX>& made)
{
    made.reset(); Socket s{-1}; if (auto e = reach(address, s); !e.empty()) return e;
    uint32_t status; std::string data; if (!sendAll(s, eventAsk(kind, which, t)) || !number(s, status) || !text(s, a.text, 20000) || !text(s, data, 0x178)) return lost(s);
    a.status = status; if (status == 1) { made = Bank::make(kind, reinterpret_cast<const uint8_t*>(data.data()), data.size()); if (!made || int(made->species()) == 0) { made.reset(); return "The checker sent back something else, so PKSM ignored it."; } }
    return "";
}
