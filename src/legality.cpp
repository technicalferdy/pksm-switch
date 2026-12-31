#include "legality.hpp"
#include "bank.hpp"
#include "platform.hpp"
#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

namespace
{
constexpr uint16_t PORT = 34587;
struct Socket { int fd; ~Socket() { if (fd >= 0) close(fd); } };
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
bool sendAll(int fd, const std::string& d)
{
    for (size_t i = 0; i < d.size();)
    {
        if (!ready(fd, POLLOUT, 5000)) return false;
        const ssize_t n = send(fd, d.data() + i, d.size() - i, MSG_NOSIGNAL);
        if (n > 0) i += n; else if (errno != EAGAIN && errno != EWOULDBLOCK) return false;
    }
    return true;
}
bool readAll(int fd, void* to, size_t size)
{
    for (size_t i = 0; i < size;)
    {
        if (!ready(fd, POLLIN, 15000)) return false; // a full box can take a moment
        const ssize_t n = recv(fd, static_cast<char*>(to) + i, size - i, 0);
        if (n > 0) i += n; else if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) return false;
    }
    return true;
}
void put(std::string& s, uint32_t v) { for (int i = 0; i < 4; i++) s += char(v >> (8 * i)); }
bool number(int fd, uint32_t& v) { uint8_t b[4]; if (!readAll(fd, b, 4)) return false; v = b[0] | b[1] << 8 | b[2] << 16 | uint32_t(b[3]) << 24; return true; }
}

std::string legality::check(const std::vector<std::unique_ptr<pksm::PKX>>& all, const std::string& address, std::vector<Answer>& out)
{
    static const char* LOST = "The checker stopped answering. Look at its window on your computer, then try again.";
    out.clear(); if (all.empty() || all.size() > 30) return "There's nothing to check.";
    if (!platform::network()) return "Wi-Fi isn't available. Connect the console to the same network as your computer.";
    sockaddr_in to{}; to.sin_family = AF_INET; to.sin_port = htons(PORT);
    if (address.empty()) { if (!find(to)) return "PKSM couldn't find the checker. Open Legality Checker on your computer, and make sure both are on the same Wi-Fi. If it's open, type its address in Settings."; }
    else if (inet_pton(AF_INET, address.c_str(), &to.sin_addr) != 1) return "The checker address in Settings isn't right. It should look like 192.168.1.20.";

    Socket s{socket(AF_INET, SOCK_STREAM, 0)}; if (s.fd < 0) return "Wi-Fi isn't available.";
    fcntl(s.fd, F_SETFL, fcntl(s.fd, F_GETFL, 0) | O_NONBLOCK);
    int err = 0; socklen_t n = sizeof err;
    if (connect(s.fd, reinterpret_cast<sockaddr*>(&to), sizeof to) != 0 && (errno != EINPROGRESS || !ready(s.fd, POLLOUT, 4000) || getsockopt(s.fd, SOL_SOCKET, SO_ERROR, &err, &n) != 0 || err != 0))
        return "PKSM couldn't reach the checker. Is Legality Checker open on your computer?";
    std::string ask = "PKLG"; put(ask, all.size());
    for (auto& p : all)
    {
        auto c = p->clone(); if (c->isEncrypted()) c->decrypt();
        std::string k = Bank::kind(*c); k.resize(4, '\0'); auto d = c->rawData();
        ask += k; put(ask, d.size()); ask.append(reinterpret_cast<const char*>(d.data()), d.size());
    }
    if (!sendAll(s.fd, ask)) return LOST;
    uint32_t count; if (!number(s.fd, count) || count != all.size()) return LOST;
    for (uint32_t i = 0; i < count; i++)
    {
        uint32_t status, size; if (!number(s.fd, status) || !number(s.fd, size) || status > 2 || size > 20000) { out.clear(); return LOST; }
        Answer a; a.status = status; a.text.resize(size); if (size && !readAll(s.fd, a.text.data(), size)) { out.clear(); return LOST; }
        out.push_back(std::move(a));
    }
    return "";
}
