// The wireless room over Wi-Fi: net/Link.hpp with UDP in place of the DS's radio.
// Looking for each other is broadcast; as soon as a session's address is known, packets go
// straight to it, because access points hold broadcasts back for up to a third of a second.
#include "android/Android.hpp"
#include "net/Link.hpp"
#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

namespace {
constexpr uint16_t PORT = 24893;
int sock = -1;
char owner[11] = "PLAYER";
sockaddr_in fixed{};
uint16_t listenPort = PORT;
std::vector<sockaddr_in> everybody;                    // the broadcast addresses of our networks
uint32_t own;                                          // our session: broadcasts come back to their sender
struct Known { uint32_t session; sockaddr_in at; } known[8];
unsigned nextKnown;
smw::net::link::Stats now{};

// Where Protocol.cpp's header has the sessions
constexpr unsigned SOURCE_AT = 12, TARGET_AT = 16;
uint32_t word(const void* packet, unsigned at) { uint32_t v; memcpy(&v, static_cast<const char*>(packet) + at, 4); return v; }

void findNetworks() {
    everybody.clear();
    ifaddrs* all;
    if (getifaddrs(&all)) return;
    for (const ifaddrs* i = all; i; i = i->ifa_next) {
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || !(i->ifa_flags & IFF_UP) || !(i->ifa_flags & IFF_BROADCAST) || !i->ifa_broadaddr) continue;
        if (!strncmp(i->ifa_name, "rmnet", 5) || !strncmp(i->ifa_name, "ccmni", 5)) continue;   // the mobile network
        sockaddr_in a = *reinterpret_cast<const sockaddr_in*>(i->ifa_broadaddr);
        a.sin_port = htons(PORT);
        everybody.push_back(a);
    }
    freeifaddrs(all);
}
}

namespace droid {
void lanName(const char* name) {
    int n = 0;
    for (; *name && n < 10; ++name) if (*name >= 0x20 && *name < 0x7F) owner[n++] = *name;
    owner[n] = 0;
    if (!n) strcpy(owner, "PLAYER");
}
void lanPeer(const char* address, int port, int listen) {
    fixed.sin_family = AF_INET;
    fixed.sin_port = htons(static_cast<uint16_t>(port));
    inet_pton(AF_INET, address, &fixed.sin_addr);
    listenPort = static_cast<uint16_t>(listen);
}
}

namespace smw::net::link {
bool start(unsigned) {
    stop();
    findNetworks();
    if (everybody.empty() && !fixed.sin_port) return false;
    sock = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (sock < 0) return false;
    const int on = 1;
    setsockopt(sock, SOL_SOCKET, SO_BROADCAST, &on, sizeof on);
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    const int urgent = 0xB8;                           // voice class: less waiting in the access point
    setsockopt(sock, IPPROTO_IP, IP_TOS, &urgent, sizeof urgent);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(listenPort);
    a.sin_addr.s_addr = INADDR_ANY;
    if (bind(sock, reinterpret_cast<sockaddr*>(&a), sizeof a)) { stop(); return false; }
    memset(known, 0, sizeof known);
    now = {};
    return true;
}
void stop() { if (sock >= 0) close(sock); sock = -1; }
bool running() { return sock >= 0; }

bool send(const void* data, unsigned len) {
    if (sock < 0 || len < TARGET_AT + 4) return false;
    own = word(data, SOURCE_AT);
    const auto to = [&](const sockaddr_in& a) { return sendto(sock, data, len, 0, reinterpret_cast<const sockaddr*>(&a), sizeof a) == static_cast<ssize_t>(len); };
    bool sent = false;
    if (fixed.sin_port) sent = to(fixed);
    else {
        const uint32_t target = word(data, TARGET_AT);
        for (const Known& k : known) if (target && k.session == target) sent = to(k.at);
        if (!sent) for (const sockaddr_in& a : everybody) sent |= to(a);
    }
    sent ? ++now.txSent : ++now.txDropped;
    return sent;
}
unsigned recv(uint8_t mac[6], void* buffer, unsigned capacity) {
    if (sock < 0) return 0;
    for (;;) {
        sockaddr_in from{};
        socklen_t size = sizeof from;
        const ssize_t n = recvfrom(sock, buffer, capacity, 0, reinterpret_cast<sockaddr*>(&from), &size);
        if (n < 0) return 0;
        if (n < static_cast<ssize_t>(TARGET_AT + 4)) { ++now.rxForeign; continue; }
        const uint32_t session = word(buffer, SOURCE_AT);
        if (session == own) continue;
        ++now.rxFrames;
        Known* place = nullptr;
        for (Known& k : known) if (k.session == session) place = &k;
        if (!place) place = &known[nextKnown++ % 8];
        *place = { session, from };
        memcpy(mac, &from.sin_addr, 4);
        memcpy(mac + 4, &from.sin_port, 2);
        return static_cast<unsigned>(n);
    }
}
void getMac(uint8_t mac[6]) {                          // only has to differ from the other phone's
    memset(mac, 0, 6);
    if (!everybody.empty()) memcpy(mac, &everybody[0].sin_addr, 4);
    timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    mac[4] = static_cast<uint8_t>(t.tv_nsec >> 10);
    mac[5] = static_cast<uint8_t>(t.tv_nsec >> 18);
}
void getUserName(char out[11]) { memcpy(out, owner, 11); }
uint32_t frames() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return static_cast<uint32_t>((t.tv_sec * 1000000000ll + t.tv_nsec) * 60 / 1000000000ll);
}
void sleepFrame() { usleep(16700); }
Stats stats() { return now; }
}
