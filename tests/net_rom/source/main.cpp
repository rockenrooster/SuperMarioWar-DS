// Two-console wireless test: PLAYER1 hosts, PLAYER2 joins, nobody touches a
// button. tools/emu/net_test.py runs it and reads gR at the end.
//
//   1. MATCHES matches in one room, each MATCH_TICKS ticks of a toy sim fed by
//      both players' pseudo-random pads;
//   2. the guest leaves in the middle of another match: the host must see Lost;
//   3. both start again, find each other again, one more match;
//   4. both start with different build ids: both must see WrongVersion;
//   5. both stop: the radio off, the loader stub's bytes back in place;
//   6. when the test pokes gExit: the program exits with the radio on, and a
//      stand-in loader stub finds its bytes back in place.
#include <calico.h>
#include <nds.h>
#include <cstdio>
#include <cstring>

#include "Link.hpp"
#include "LinkShared.h"
#include "Net.hpp"

using namespace smw;

constexpr uint32_t MATCH_TICKS = 3600;
constexpr uint32_t MATCHES = 5;
constexpr uint32_t BUILD_ID = 0x20261226;

enum Phase : uint32_t { Boot, Room, Rematches, Leave, Relink, Version, Finished, Failed, Exited, ExitedBadStub };

struct MatchResult { uint32_t ticks, frames, stalls, longest, sim, seed; };
struct Results {
    uint32_t magic, phase, player, state, failLine;
    uint32_t matches, badPads, desyncs, ticks;
    uint32_t linkFrames, lostFrames, relinkFrames, versionFrames;  // how long each took
    uint32_t stubKept, radioOff, soundChannel, frame;
    uint32_t sent, received, rxRingFull, txDropped, rxForeign, rxResync;
    char peer[12];
    uint8_t peerLobby[4];
    MatchResult match[MATCHES + 2];
};
// The gdb stub reads and writes RAM behind the ARM9's data cache, so frame()
// writes gR back and drops gExit's cached copy.
extern "C" { alignas(32) volatile Results gR; alignas(32) volatile uint32_t gExit[8]; }

static int16_t gTone[64];
static uint32_t gSim, gTick, gSeed;

static uint32_t stubSum() {
    uint32_t h = 0;
    const volatile uint32_t* p = reinterpret_cast<const volatile uint32_t*>(NET_SHARED_ADDR);
    for (unsigned i = 0; i < NET_SHARED_SIZE / 4; i++) h = (h ^ p[i]) * 0x01000193u;
    return h;
}

// Where calico's exit lands on the ARM9 (caches off, interrupts off).
static uint32_t gStubBefore;
static void stubEntry9() {
    const bool kept = stubSum() == gStubBefore;
    REG_IME = 0;
    gR.radioOff = !net::link::running();
    gR.phase = kept ? Exited : ExitedBadStub;
    for (;;) {}
}

static uint16_t padFor(uint32_t seed, int player, uint32_t t) {
    uint32_t h = seed ^ (t * 0x9E3779B9u) ^ (player ? 0xABCD1234u : 0);
    h ^= h >> 13; h *= 0x85EBCA6Bu; h ^= h >> 16;
    return static_cast<uint16_t>(h);
}

static void frame() {
    swiWaitForVBlank();
    gR.frame = gR.frame + 1;
    gR.state = static_cast<uint32_t>(net::state());
    DC_FlushRange(const_cast<const Results*>(&gR), sizeof(gR));
    DC_InvalidateRange(const_cast<const uint32_t*>(gExit), sizeof(gExit));
    if (gR.frame % 15) return;
    const net::Stats s = net::stats();
    printf("\x1b[4;0Hphase %lu state %lu line %lu  \npeer  %-10s\nmatch %lu tick %lu     \nsim   %08lX\n",
           gR.phase, gR.state, gR.failLine, net::peerName(), gR.matches, gTick, gSim);
    printf("bad pads %lu desyncs %lu\nstalls %lu longest %lu   \nsent %lu got %lu   \nfull %lu drop %lu   \n",
           gR.badPads, gR.desyncs, s.stalls, s.longestStall, s.sent, s.received, s.rxRingFull, s.txDropped);
}

[[noreturn]] static void fail(int line) {
    gR.failLine = line;
    gR.phase = Failed;
    for (;;) frame();
}
#define NEED(c) do { if (!(c)) fail(__LINE__); } while (0)

static uint32_t waitFor(net::State want, uint32_t limit) {
    uint32_t n = 0;
    for (; net::state() != want; n++) {
        NEED(n < limit);
        net::poll();
        frame();
    }
    return n;
}

static void addStats() {  // before each stop(): the counters restart with a session
    const net::Stats s = net::stats();
    const net::link::Stats l = net::link::stats();
    gR.sent = gR.sent + s.sent;             gR.received = gR.received + s.received;
    gR.rxRingFull = gR.rxRingFull + s.rxRingFull; gR.txDropped = gR.txDropped + s.txDropped;
    gR.rxForeign = gR.rxForeign + l.rxForeign;    gR.rxResync = gR.rxResync + l.rxResync;
}

static void playMatch(bool host, uint32_t index, uint32_t leaveAt) {
    net::MatchSetup m = { 0xC0DE0000u + index * 7919u, { static_cast<uint8_t>(index), 1, 2, 3, 4, 5, 6, 7 } };
    net::MatchSetup got = {};
    for (uint32_t n = 0; !net::matchStarted(got); n++) {
        NEED(n < 1200);
        if (host && net::state() == net::State::Linked) NEED(net::hostStart(m));
        net::poll();
        frame();
    }
    NEED(got.seed == m.seed && std::memcmp(got.options, m.options, 8) == 0);
    NEED(net::state() == net::State::Playing);
    if (soundPlaySample(gTone, SoundFormat_16Bit, sizeof(gTone), 32 * 262, 20, 64, false, 0) >= 0)
        gR.soundChannel = gR.soundChannel + 1;

    gSeed = gSim = m.seed;
    gTick = 0;
    const net::Stats before = net::stats();
    const uint32_t t0 = net::link::frames();
    const int me = net::localPlayer();
    while (gTick < MATCH_TICKS) {
        uint16_t in[2];
        if (leaveAt && !host && gTick >= leaveAt) return;
        if (net::exchange(gTick, padFor(gSeed, me, gTick), in)) {
            for (int p = 0; p < 2; p++) {
                const uint16_t want = gTick < net::INPUT_DELAY ? 0 : padFor(gSeed, p, gTick - net::INPUT_DELAY);
                if (in[p] != want) gR.badPads = gR.badPads + 1;
            }
            gSim = (gSim ^ in[0]) * 0x01000193u + in[1];
            net::report(gTick, gSim);
            gTick++;
            gR.ticks = gR.ticks + 1;
        }
        if (net::state() == net::State::Desync) gR.desyncs = gR.desyncs + 1;
        if (leaveAt && host && net::state() == net::State::Lost) return;
        NEED(net::state() == net::State::Playing);
        frame();
    }
    const net::Stats after = net::stats();
    volatile MatchResult& r = gR.match[index];
    r.ticks = gTick;
    r.frames = net::link::frames() - t0;
    r.stalls = after.stalls - before.stalls;
    r.longest = after.longestStall;
    r.sim = gSim;
    r.seed = m.seed;
    net::endMatch();
    gR.matches = gR.matches + 1;
}

int main() {
    consoleDemoInit();
    soundEnable();
    for (int i = 0; i < 64; i++) gTone[i] = (i & 32) ? 12000 : -12000;
    DC_FlushRange(gTone, sizeof(gTone));

    // Stand-in for a loader's return stub, to see it survive the sessions.
    volatile uint32_t* stub = reinterpret_cast<volatile uint32_t*>(NET_SHARED_ADDR);
    for (unsigned i = 0; i < NET_SHARED_SIZE / 4; i++) stub[i] = i * 0x9E3779B9u;
    gStubBefore = stubSum();

    char name[11];
    net::link::getUserName(name);
    const bool host = std::strcmp(name, "PLAYER2") != 0;
    gR.player = host ? 1 : 2;
    printf("SMW net test\n%s: %s\n", name, host ? "HOST" : "GUEST");
    gR.magic = 0x54455354;

    gR.phase = Room;
    const uint8_t lobby[4] = { static_cast<uint8_t>(host ? 11 : 22), 33, 44, 55 };
    net::setLocalLobby(lobby);
    NEED(net::start(host, BUILD_ID));
    gR.linkFrames = waitFor(net::State::Linked, 3600);
    uint8_t theirs[4];
    net::getPeerLobby(theirs);
    for (int i = 0; i < 4; i++) gR.peerLobby[i] = theirs[i];
    for (int i = 0; i < 11; i++) gR.peer[i] = net::peerName()[i];
    NEED(theirs[0] == (host ? 22 : 11) && theirs[3] == 55);
    NEED(net::localPlayer() == (host ? 0 : 1));

    gR.phase = Rematches;
    for (uint32_t i = 0; i < MATCHES; i++) playMatch(host, i, 0);

    gR.phase = Leave;
    playMatch(host, MATCHES, 600);
    if (host) gR.lostFrames = waitFor(net::State::Lost, 900);
    addStats();
    net::stop();
    NEED(net::state() == net::State::Off);

    gR.phase = Relink;
    NEED(net::start(host, BUILD_ID));
    gR.relinkFrames = waitFor(net::State::Linked, 3600);
    playMatch(host, MATCHES + 1, 0);
    for (int i = 0; i < 120; i++) { net::poll(); frame(); }
    NEED(net::state() == net::State::Linked);
    addStats();
    net::stop();

    // The peer's stop() must not be taken for part of the next room.
    for (int i = 0; i < 60; i++) frame();
    gR.phase = Version;
    NEED(net::start(host, BUILD_ID + (host ? 0 : 1)));
    gR.versionFrames = waitFor(net::State::WrongVersion, 3600);
    for (int i = 0; i < 120; i++) { net::poll(); frame(); }
    addStats();
    net::stop();
    gR.radioOff = !net::link::running();
    gR.stubKept = stubSum() == gStubBefore;

    // Leave a looped note playing for the test to find in the ARM7's registers.
    soundPlaySample(gTone, SoundFormat_16Bit, sizeof(gTone), 32 * 262, 20, 64, true, 0);
    gR.phase = Finished;
    printf("\x1b[20;0HFINISHED");
    while (!gExit[0]) frame();

    // A loader stub as calico sees one: magic, ARM9 entry, ARM7 entry. The
    // ARM7's is one instruction, "branch to self".
    volatile uint32_t* boot = reinterpret_cast<volatile uint32_t*>(MM_ENV_HB_BOOTSTUB);
    boot[4] = 0xEAFFFFFE;
    boot[2] = reinterpret_cast<uint32_t>(&stubEntry9);
    boot[3] = MM_ENV_HB_BOOTSTUB + 16;
    boot[0] = 0x746F6F62;
    boot[1] = 0x62757473;
    NEED(net::start(host, BUILD_ID));
    gR.phase = Room;
    waitFor(net::State::Linked, 3600);
    return 0;
}
