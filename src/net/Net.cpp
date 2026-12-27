// The game-facing API: one Session (Protocol.cpp) over the radio (Link.cpp).
#include "Net.hpp"

#include <ctime>

#include "Link.hpp"
#include "Protocol.hpp"

namespace smw::net {
namespace {

struct Radio final : Transport {
    bool send(const void* data, unsigned len) override { return link::send(data, len); }
    unsigned recv(uint8_t mac[6], void* buffer, unsigned capacity) override {
        return link::recv(mac, buffer, capacity);
    }
    uint32_t frames() override { return link::frames(); }
};

Radio   gRadio;
Session gSession;
bool    gRadioError;

// Different on every console (MAC) and every start (clock, count).
uint32_t makeNonce() {
    static uint32_t starts;
    uint8_t mac[6];
    link::getMac(mac);
    uint32_t h = 0x811C9DC5u ^ (++starts * 0x9E3779B9u) ^ static_cast<uint32_t>(std::time(nullptr));
    h = h * 0x01000193u ^ link::frames();
    for (uint8_t b : mac) h = (h ^ b) * 0x01000193u;
    return h;
}

}  // namespace

bool start(bool asHost, uint32_t buildId) {
    stop();
    gRadioError = !link::start();
    if (gRadioError) return false;
    char name[11];
    link::getUserName(name);
    gSession.start(gRadio, asHost, buildId, makeNonce(), name);
    return true;
}

void stop() {
    // Broadcasts are not acknowledged on air: repeat, spread over 1/6 s.
    if (gSession.hasPeer()) {
        for (int i = 0; i < 10; i++) {
            gSession.goodbye();
            link::sleepFrame();
        }
    }
    gSession.off();
    gRadioError = false;
    link::stop();
}

void  poll() { gSession.poll(); }
State state() { return gRadioError ? State::RadioError : gSession.state(); }
const char* peerName() { return gSession.peerName(); }
int   localPlayer() { return gSession.localPlayer(); }
void  setLocalLobby(const uint8_t data[4]) { gSession.setLocalLobby(data); }
void  getPeerLobby(uint8_t data[4]) { gSession.getPeerLobby(data); }
bool  hostStart(const MatchSetup& setup) { return gSession.hostStart(setup); }
bool  matchStarted(MatchSetup& out) { return gSession.matchStarted(out); }
bool  exchange(uint32_t tick, uint16_t pad, uint16_t in[2]) { return gSession.exchange(tick, pad, in); }
void  report(uint32_t tick, uint32_t digest) { gSession.report(tick, digest); }
void  endMatch() { gSession.endMatch(); }

Stats stats() {
    const link::Stats l = link::stats();
    return { gSession.sent, gSession.received, gSession.stalls, gSession.longestStall,
             l.rxRingFull, l.txDropped + gSession.sendFailed };
}

}  // namespace smw::net
