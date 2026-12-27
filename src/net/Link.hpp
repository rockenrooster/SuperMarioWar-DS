// ARM9 side of the radio link: starts and stops the ARM7's radio and moves
// packets through the shared rings (LinkShared.h). No protocol knowledge.
#pragma once
#include <cstdint>

namespace smw::net::link {

constexpr unsigned MAX_PACKET = 232;  // NET_MAX_PAYLOAD
constexpr unsigned CHANNEL = 13;      // proven by Smash64DS on real consoles

bool     start(unsigned channel = CHANNEL);  // blocks until the radio runs (tens of ms; 2 s bound)
void     stop();                             // blocks until it is off (1 s bound)
bool     running();
bool     send(const void* data, unsigned len);  // false: ring full or radio off
unsigned recv(uint8_t mac[6], void* buffer, unsigned capacity);  // 0: nothing waiting
void     getMac(uint8_t mac[6]);
void     getUserName(char out[11]);  // firmware user name, ASCII
uint32_t frames();                   // a 59.83 Hz clock that needs no VBlank handler
void     sleepFrame();

struct Stats { uint32_t txSent, txDropped, rxFrames, rxRingFull, rxForeign, rxResync; };
Stats stats();  // of the current session, or of the last one

}  // namespace smw::net::link
