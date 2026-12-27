// Two-player local wireless: rooms, start handshake and input-delay lockstep.
// No access point. See docs/netcode/wireless.md.
#pragma once
#include <cstdint>

namespace smw::net {

enum class State : uint8_t {
    Off,
    Hosting,      // room open, waiting
    Searching,    // looking for a room
    Linked,       // both consoles in the room
    Playing,
    Lost,         // no peer for 10 s, or the peer left
    Desync,       // the consoles' digests differ (both consoles report it)
    WrongVersion, // a console with another build id answered
    RadioError
};

struct MatchSetup { uint32_t seed; uint8_t options[8]; };  // options are opaque here

constexpr int INPUT_DELAY = 3;  // ticks

bool  start(bool asHost, uint32_t buildId);  // radio up; Hosting or Searching. false -> RadioError
void  stop();                                // tells the peer (several times), radio off, State::Off
void  poll();                                // once per frame in the lobby: hellos, keepalives, timeouts
State state();
const char* peerName();                      // firmware user name, "" before Linked
int   localPlayer();                         // 0 host, 1 guest
void  setLocalLobby(const uint8_t data[4]);  // opaque per-player lobby bytes, kept in sync
void  getPeerLobby(uint8_t data[4]);
bool  hostStart(const MatchSetup&);          // host, Linked only: begins the start handshake
bool  matchStarted(MatchSetup& out);         // both consoles: true exactly once when GO is agreed

// Lockstep, once per frame while Playing. `pad` is this console's current pad mask.
// Returns true when in[0], in[1] hold both players' pads for `tick` and the sim may
// step it; the caller increments tick only then. Ticks 0..INPUT_DELAY-1 have pad 0.
// May be called again in the same frame with the next tick (catch-up); `pad` is
// sampled only for ticks not yet recorded. If the peer left the match for the lobby,
// this returns false and state() goes back to Linked.
bool  exchange(uint32_t tick, uint16_t pad, uint16_t in[2]);
void  report(uint32_t tick, uint32_t digest);  // after stepping `tick`; a difference -> Desync
void  endMatch();                              // Playing or Desync -> Linked (rematch without rejoining)

struct Stats { uint32_t sent, received, stalls, longestStall, rxRingFull, txDropped; };
Stats stats();

}  // namespace smw::net
