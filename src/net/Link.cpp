// From the owner's Smash64DS_Port (src/nds/net/nds_net_link.c), adapted: the
// ARM7 code is resident, and the loader stub under the rings is given back.
#include "Link.hpp"

#include <calico.h>
#include <cstring>

#include "LinkShared.h"

namespace smw::net::link {
namespace {

static_assert(MAX_PACKET == NET_MAX_PAYLOAD);

uint32_t gStubCopy[NET_SHARED_SIZE / 4];  // the loader stub's bytes under the rings
bool gStubSaved;
bool gSleepWas;
Stats gLast;
PmEventCookie gPmCookie;

inline void barrier() { __asm__ volatile("" ::: "memory"); }

void command(uint32_t cmd, uint32_t arg) {
    pxiSend(static_cast<PxiChannel>(NET_PXI_CHANNEL), NET_CMD(cmd, arg));
}

bool waitState(uint32_t want, unsigned ms) {
    for (; ms != 0; --ms) {
        const uint32_t s = gNetShared->state;
        if (s == want) return true;
        if (s == NET_LINK_ERROR) return false;
        threadSleep(1000);
    }
    return gNetShared->state == want;
}

Stats readStats() {
    const volatile uint32_t* s = gNetShared->stats;
    return { s[NET_STAT_TX_SENT], s[NET_STAT_TX_DROPPED] + s[NET_STAT_TX_ERRORS],
             s[NET_STAT_RX_FRAMES], s[NET_STAT_RX_RING_FULL],
             s[NET_STAT_RX_FOREIGN], s[NET_STAT_RX_RESYNC] };
}

// Program exit: the radio off and the loader stub back before calico jumps to it.
void onPmEvent(void*, PmEvent event) {
    if (event == PmEvent_OnReset) stop();
}

}  // namespace

bool running() { return gStubSaved && gNetShared->state == NET_LINK_RUNNING; }

bool start(unsigned channel) {
    static bool ready;

    if (running()) return true;
    if (!ready) {
        tickInit();
        pmAddEventHandler(&gPmCookie, onPmEvent, nullptr);
        pxiWaitRemote(static_cast<PxiChannel>(NET_PXI_CHANNEL));
        ready = true;
    }
    if (!gStubSaved) {
        std::memcpy(gStubCopy, reinterpret_cast<const void*>(NET_SHARED_ADDR), NET_SHARED_SIZE);
        gStubSaved = true;
        gSleepWas = pmIsSleepAllowed();
        pmSetSleepAllowed(false);  // a sleeping console would drop out of the room
    }
    std::memset(reinterpret_cast<void*>(NET_SHARED_ADDR), 0, sizeof(NetShared));
    gNetShared->magic = NET_SHARED_MAGIC;
    barrier();
    command(NET_CMD_ATTACH, 0);
    bool ok = waitState(NET_LINK_ATTACHED, 500);
    if (ok) {
        command(NET_CMD_START, channel);
        ok = waitState(NET_LINK_RUNNING, 2000);
    }
    if (!ok) stop();
    return ok;
}

void stop() {
    if (!gStubSaved) return;
    if (gNetShared->state == NET_LINK_RUNNING) {
        command(NET_CMD_STOP, 0);
        waitState(NET_LINK_ATTACHED, 1000);
    }
    gLast = readStats();
    // An ARM7 that never answered may still write to the rings: leave them be.
    if (gNetShared->state != NET_LINK_RUNNING)
        std::memcpy(reinterpret_cast<void*>(NET_SHARED_ADDR), gStubCopy, NET_SHARED_SIZE);
    gStubSaved = false;
    pmSetSleepAllowed(gSleepWas);
}

bool send(const void* data, unsigned len) {
    NetShared* sh = gNetShared;
    const uint32_t size = NET_TX_RING_SIZE;
    const uint32_t need = (NET_TX_HDR_BYTES + len + 3u) & ~3u;

    if (!running() || len == 0 || len > NET_MAX_PAYLOAD) return false;
    const uint32_t head = sh->tx_head, tail = sh->tx_tail;
    uint32_t at = head;
    if (head >= tail) {
        if (!((size - head) > need || ((size - head) == need && tail != 0))) {
            if (tail <= need) return false;
            *reinterpret_cast<volatile uint16_t*>(&sh->tx_ring[head]) = NET_RING_WRAP;
            at = 0;
        }
    } else if ((tail - head) <= need) {
        return false;
    }
    const uint32_t word = len;
    std::memcpy(&sh->tx_ring[at], &word, 4);
    std::memcpy(&sh->tx_ring[at + NET_TX_HDR_BYTES], data, len);
    barrier();
    sh->tx_head = (at + need == size) ? 0 : at + need;
    command(NET_CMD_KICK, 0);
    return true;
}

unsigned recv(uint8_t mac[6], void* buffer, unsigned capacity) {
    NetShared* sh = gNetShared;

    if (!running()) return 0;
    for (;;) {
        uint32_t tail = sh->rx_tail;
        if (tail == sh->rx_head) return 0;
        const uint8_t* rec = &sh->rx_ring[tail];
        const uint32_t len = rec[0] | (rec[1] << 8);
        if (len == NET_RING_WRAP) {
            sh->rx_tail = 0;
            continue;
        }
        if (len > NET_MAX_PAYLOAD) {  // corrupt: drop everything queued
            sh->rx_tail = sh->rx_head;
            return 0;
        }
        const bool fits = len <= capacity;
        if (fits) {
            std::memcpy(mac, rec + 4, 6);
            std::memcpy(buffer, rec + NET_RX_HDR_BYTES, len);
        }
        tail += (NET_RX_HDR_BYTES + len + 3u) & ~3u;
        barrier();
        sh->rx_tail = (tail >= NET_RX_RING_SIZE) ? 0 : tail;
        if (fits) return len;
    }
}

void getMac(uint8_t mac[6]) {
    for (int i = 0; i < 6; i++) mac[i] = running() ? gNetShared->mac[i] : 0;
}

void getUserName(char out[11]) {
    unsigned len = g_envUserSettings->user.name_len;
    if (len > 10) len = 10;
    for (unsigned i = 0; i < len; i++) {
        const uint16_t c = g_envUserSettings->user.name_ucs2[i];
        out[i] = (c >= 0x20 && c < 0x7F) ? static_cast<char>(c) : '?';
    }
    out[len] = 0;
    if (len == 0) std::memcpy(out, "PLAYER", 7);
}

// One frame is 355 dots * 263 lines * 6 system clocks; ticks are clock / 64.
uint32_t frames() {
    return static_cast<uint32_t>(tickGetCount() * 64 / (355 * 263 * 6));
}

void sleepFrame() { threadSleep(16715); }

Stats stats() { return running() ? readStats() : gLast; }

}  // namespace smw::net::link
