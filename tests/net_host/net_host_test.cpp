// Desktop soak of the real protocol (src/net/Protocol.cpp) over a simulated
// radio: loss, duplicates, reordering, silence, clock drift, restarts.
// Build and run: make -f tests/net_host/Makefile
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <vector>

#include "Protocol.hpp"

using namespace smw::net;

static int gFailures;
static const char* gCase = "";
#define CHECK(c, ...) do { if (!(c)) { gFailures++; \
    printf("  FAIL %s: %s (line %d) ", gCase, #c, __LINE__); printf(" " __VA_ARGS__); puts(""); } } while (0)

struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ull + 1) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return uint32_t(s >> 32); }
    double unit() { return next() / 4294967296.0; }
};

struct Conditions { double loss = 0, dup = 0; int delayMin = 1, delayMax = 1; };  // delays in 1/16 frame

constexpr int SUB = 16;  // simulation steps per frame

struct Air {
    struct Packet { int64_t at; int to; uint8_t mac[6]; std::vector<uint8_t> data; };
    int64_t now = 0;
    Rng rng{1};
    Conditions cond;
    std::vector<Packet> packets;
    std::function<bool(int from, const uint8_t*, unsigned)> drop;  // targeted loss
};

struct Console final : Transport {
    Air* air; int id; int count;
    uint8_t mac[6] = { 2, 0, 0, 0, 0, 0 };
    double phase, speed;      // when its frames fall, and how fast its clock is
    bool deaf = false, mute = false, on = true;
    Session s;
    // the game on top
    uint32_t tick = 0, sim = 0, matchTicks = 0, seed = 0;
    int matches = 0;
    uint32_t badPads = 0, framesPlayed = 0;
    std::vector<uint32_t> history;
    int64_t lastFrame = -1;

    Console(Air* a, int i, int n, double ph, double sp) : air(a), id(i), count(n), phase(ph), speed(sp) { mac[5] = uint8_t(i + 1); }
    bool send(const void* d, unsigned len) override {
        if (len > 232) { CHECK(len <= 232); return false; }
        if (mute || !on) return true;
        for (int to = 0; to < count; to++) {
            if (to == id) continue;
            if (air->drop && air->drop(id, static_cast<const uint8_t*>(d), len)) continue;
            const int copies = 1 + (air->rng.unit() < air->cond.dup);
            for (int c = 0; c < copies; c++) {
                if (air->rng.unit() < air->cond.loss) continue;
                Air::Packet p;
                p.at = air->now + air->cond.delayMin + air->rng.next() % (air->cond.delayMax - air->cond.delayMin + 1);
                p.to = to;
                memcpy(p.mac, mac, 6);
                p.data.assign(static_cast<const uint8_t*>(d), static_cast<const uint8_t*>(d) + len);
                air->packets.push_back(p);
            }
        }
        return true;
    }
    unsigned recv(uint8_t m[6], void* buf, unsigned cap) override {
        size_t best = SIZE_MAX;
        for (size_t i = 0; i < air->packets.size(); i++)
            if (air->packets[i].to == id && air->packets[i].at <= air->now &&
                (best == SIZE_MAX || air->packets[i].at < air->packets[best].at)) best = i;
        if (best == SIZE_MAX) return 0;
        Air::Packet p = air->packets[best];
        air->packets.erase(air->packets.begin() + long(best));
        if (deaf || !on) return recv(m, buf, cap);
        memcpy(m, p.mac, 6);
        memcpy(buf, p.data.data(), p.data.size() < cap ? p.data.size() : cap);
        return unsigned(p.data.size());
    }
    int64_t frameNo() const { return int64_t((double(air->now) / SUB) * speed + phase); }
    uint32_t frames() override { return uint32_t(frameNo()); }
};

static uint16_t padFor(uint32_t seed, int player, uint32_t sampledTick) {
    uint32_t h = seed ^ (sampledTick * 0x9E3779B9u) ^ (player ? 0xABCD1234u : 0);
    h ^= h >> 13; h *= 0x85EBCA6Bu; h ^= h >> 16;
    return uint16_t(h);
}

struct World {
    Air air;
    std::vector<Console*> c;
    std::function<void(Console&)> onFrame;  // replaces the default game for one console

    World(uint64_t seed, Conditions cond, int n = 2) {
        air.rng = Rng(seed);
        air.cond = cond;
        for (int i = 0; i < n; i++)
            c.push_back(new Console(&air, i, n, air.rng.unit(), 1.0 + (air.rng.unit() - 0.5) * 0.0004));
    }
    ~World() { for (auto* x : c) delete x; }

    void startMatch(Console& x) {
        MatchSetup m;
        if (!x.s.matchStarted(m)) return;
        CHECK(x.s.state() == State::Playing);
        x.seed = m.seed;
        x.matchTicks = m.options[0] * 100u;
        CHECK(m.options[7] == 0x5A);
        x.tick = 0;
        x.sim = m.seed;
        x.history.clear();
    }
    // One frame of a console running the ordinary game loop.
    void gameFrame(Console& x) {
        if (x.s.state() != State::Playing) { x.s.poll(); startMatch(x); return; }
        startMatch(x);
        x.framesPlayed++;
        uint16_t in[2];
        if (x.s.exchange(x.tick, padFor(x.seed, x.s.localPlayer(), x.tick), in)) {
            for (int p = 0; p < 2; p++) {
                const uint16_t want = x.tick < uint32_t(INPUT_DELAY) ? 0 : padFor(x.seed, p, x.tick - INPUT_DELAY);
                if (in[p] != want) x.badPads++;
            }
            x.sim = (x.sim ^ in[0]) * 0x01000193u + in[1];
            x.history.push_back(x.sim);
            x.s.report(x.tick, x.sim);
            x.tick++;
            if (x.tick >= x.matchTicks && x.s.state() == State::Playing) { x.matches++; x.s.endMatch(); }
        }
    }
    void run(double frames, const std::function<bool()>& until = nullptr) {
        const int64_t end = air.now + int64_t(frames * SUB);
        while (air.now < end) {
            air.now++;
            for (auto* x : c) {
                const int64_t f = x->frameNo();
                if (f == x->lastFrame) continue;
                x->lastFrame = f;
                if (!x->on) continue;
                if (onFrame) onFrame(*x); else gameFrame(*x);
            }
            if (until && until()) return;
        }
    }
    bool open(uint32_t buildA = 7, uint32_t buildB = 7) {
        const uint8_t l0[4] = { 1, 2, 3, 4 }, l1[4] = { 5, 6, 7, 8 };
        c[0]->s.setLocalLobby(l0); c[1]->s.setLocalLobby(l1);
        c[0]->s.start(*c[0], true, buildA, air.rng.next() | 1, "HOSTNAME10");
        c[1]->s.start(*c[1], false, buildB, air.rng.next() | 1, "GUEST");
        run(1200, [&] { return linked(); });
        return linked();
    }
    bool linked() { return c[0]->s.state() == State::Linked && c[1]->s.state() == State::Linked; }
    bool both(State s) { return c[0]->s.state() == s && c[1]->s.state() == s; }
    MatchSetup setup(uint32_t seed, int hundreds) { return { seed, { uint8_t(hundreds), 0, 0, 0, 0, 0, 0, 0x5A } }; }
    void checkSame() {
        CHECK(c[0]->history.size() == c[0]->matchTicks, "%zu of %u", c[0]->history.size(), c[0]->matchTicks);
        CHECK(c[0]->history == c[1]->history);
        CHECK(c[0]->badPads == 0 && c[1]->badPads == 0, "bad pads %u %u", c[0]->badPads, c[1]->badPads);
    }
};

struct Named { const char* name; Conditions cond; };
static const Named kNets[] = {
    { "clean",                 { 0, 0, 1, 4 } },
    { "loss 10%",              { .10, 0, 1, 4 } },
    { "loss 30%",              { .30, 0, 1, 4 } },
    { "loss 30% dup reorder",  { .30, .25, 1, 60 } },
    { "loss 60%",              { .60, .10, 1, 20 } },
};

static void testMatches() {  // 20 rematches in one room, every network
    for (const Named& n : kNets) {
        gCase = n.name;
        for (uint64_t seed = 1; seed <= 10; seed++) {
            World w(seed, n.cond);
            CHECK(w.open());
            CHECK(strcmp(w.c[0]->s.peerName(), "GUEST") == 0 && strcmp(w.c[1]->s.peerName(), "HOSTNAME10") == 0);
            CHECK(w.c[0]->s.localPlayer() == 0 && w.c[1]->s.localPlayer() == 1);
            uint8_t l[4];
            w.c[0]->s.getPeerLobby(l); CHECK(l[0] == 5 && l[3] == 8);
            w.c[1]->s.getPeerLobby(l); CHECK(l[0] == 1 && l[3] == 4);
            CHECK(!w.c[1]->s.hostStart(w.setup(1, 1)));
            for (int m = 1; m <= 20; m++) {
                const uint32_t ms = w.air.rng.next();
                // the host may press START while the guest is still a few ticks behind
                w.run(2000, [&] { return w.c[0]->s.state() == State::Linked; });
                CHECK(w.c[0]->s.hostStart(w.setup(ms, 6)));
                w.run(6000, [&] { return w.c[0]->matches == m && w.c[1]->matches == m; });
                CHECK(w.c[0]->matches == m && w.c[1]->matches == m, "match %d: %d %d states %d %d", m,
                      w.c[0]->matches, w.c[1]->matches, int(w.c[0]->s.state()), int(w.c[1]->s.state()));
                CHECK(w.c[0]->seed == ms && w.c[1]->seed == ms);
                w.checkSame();
                if (gFailures) return;
            }
            if (seed == 1) {
                const Session& h = w.c[0]->s; const Session& g = w.c[1]->s;
                printf("  %-22s 20 matches, 12000 ticks: host %u stalls (longest %u) in %u frames, guest %u (%u) in %u\n",
                       n.name, h.stalls, h.longestStall, w.c[0]->framesPlayed, g.stalls, g.longestStall, w.c[1]->framesPlayed);
            }
        }
    }
}

static void testInstantRematch() {  // the host starts again in the very frame it ends a match
    for (const Named& n : kNets) {
        gCase = n.name;
        for (uint64_t seed = 1; seed <= 20; seed++) {
            World w(100 + seed, n.cond);
            CHECK(w.open());
            Console& h = *w.c[0];
            w.onFrame = [&](Console& x) {
                w.gameFrame(x);
                if (&x == &h && x.s.state() == State::Linked && x.matches < 20) x.s.hostStart(w.setup(x.matches + 1, 2));
            };
            w.run(20000, [&] { return h.matches == 20 && w.c[1]->matches == 20; });
            CHECK(h.matches == 20 && w.c[1]->matches == 20, "seed %d: %d %d", int(seed), h.matches, w.c[1]->matches);
            w.checkSame();
            // back in the lobby the radio must calm down: a Lobby packet every 3 frames
            const uint32_t s = h.s.sent;
            w.run(600);
            CHECK(h.s.sent - s < 260, "%u packets in 600 idle frames", h.s.sent - s);
            if (gFailures) return;
        }
    }
}

static void testLongMatch() {  // one hour, clocks 200 ppm apart
    gCase = "long match";
    World w(5, { .05, .02, 1, 8 });
    w.c[0]->speed = 1.0001; w.c[1]->speed = 0.9999;
    CHECK(w.open());
    CHECK(w.c[0]->s.hostStart(w.setup(99, 1)));
    w.run(100, [&] { return w.both(State::Playing); });
    w.run(2);
    w.c[0]->matchTicks = w.c[1]->matchTicks = 216000;
    w.run(230000, [&] { return w.c[0]->matches && w.c[1]->matches; });
    w.checkSame();
    const Session& a = w.c[0]->s; const Session& b = w.c[1]->s;
    printf("  long match: 216000 ticks, stalls %u and %u, longest %u and %u, paced frames %u and %u\n",
           a.stalls, b.stalls, a.longestStall, b.longestStall, a.holds, b.holds);
    // The clocks drift 43 frames apart: the faster console must pace that away. Three
    // packets lost in a row (5% each) still stall about 27 times per console and hour;
    // without pacing this run has 77 stalls.
    CHECK(a.holds >= 20 && b.holds < a.holds && a.stalls + b.stalls < 60);
}

static void testSilence() {  // 2 s bursts in the middle of a match: resume in step
    gCase = "2 s silence";
    for (uint64_t seed = 1; seed <= 20; seed++) {
        World w(seed, { .05, 0, 1, 6 });
        CHECK(w.open());
        w.c[0]->s.hostStart(w.setup(uint32_t(seed), 10));
        for (int i = 0; i < 4; i++) {
            w.run(150 + seed);
            Console* x = w.c[(seed + i) & 1];
            if (i & 1) x->mute = true; else x->mute = x->deaf = true;
            w.run(120);
            x->mute = x->deaf = false;
        }
        w.run(3000, [&] { return w.c[0]->matches && w.c[1]->matches; });
        w.checkSame();
        CHECK(w.c[0]->s.longestStall > 80 || w.c[1]->s.longestStall > 80);
    }
}

static void testFreeze() {  // a console stops for 15 s (its own load): the peer gives up, it is told
    gCase = "freeze";
    for (int frames : { 300, 900 }) {
        World w(3, { 0, 0, 1, 3 });
        CHECK(w.open());
        w.c[0]->s.hostStart(w.setup(3, 20));
        w.run(200);
        w.c[1]->on = false;
        const size_t before = w.air.packets.size(); (void)before;
        w.run(frames);
        w.c[1]->on = true;
        w.run(3000, [&] { return w.c[1]->matches || w.c[1]->s.state() == State::Lost; });
        w.run(60);
        if (frames == 300) { w.checkSame(); CHECK(w.c[0]->matches == 1 && w.c[1]->matches == 1); }
        else CHECK(w.both(State::Lost), "%d %d", int(w.c[0]->s.state()), int(w.c[1]->s.state()));
    }
}

static void testQuit() {
    for (int who = 0; who < 2; who++)
        for (int how = 0; how < 3; how++) {   // goodbye, power off, power off in the lobby
            gCase = how == 0 ? "peer stops" : how == 1 ? "peer power off" : "lobby power off";
            World w(uint64_t(10 + who), { .30, 0, 1, 4 });
            CHECK(w.open());
            if (how != 2) { w.c[0]->s.hostStart(w.setup(1, 50)); w.run(400); CHECK(w.both(State::Playing)); }
            Console& q = *w.c[who]; Console& o = *w.c[1 - who];
            if (how == 0) for (int i = 0; i < 10; i++) q.s.goodbye();
            q.s.off(); q.on = false;
            const int64_t t0 = w.air.now;
            w.run(800, [&] { return o.s.state() == State::Lost; });
            const double took = double(w.air.now - t0) / SUB;
            CHECK(o.s.state() == State::Lost, "state %d", int(o.s.state()));
            CHECK(how == 0 ? took < 10 : (took > 550 && took < 640), "took %.0f frames", took);
        }
}

static void testRestart() {  // the peer reboots and searches again: Lost soon, then a new room
    gCase = "peer restarts";
    for (int who = 0; who < 2; who++) {
        World w(20 + who, { .10, 0, 1, 4 });
        CHECK(w.open());
        w.c[0]->s.hostStart(w.setup(1, 50));
        w.run(300);
        Console& q = *w.c[who]; Console& o = *w.c[1 - who];
        q.s.off();
        q.s.start(q, who == 0, 7, w.air.rng.next() | 1, "AGAIN");
        const int64_t t0 = w.air.now;
        w.run(700, [&] { return o.s.state() == State::Lost; });
        CHECK(o.s.state() == State::Lost && double(w.air.now - t0) / SUB < 200, "%.0f", double(w.air.now - t0) / SUB);
        o.s.start(o, who == 1, 7, w.air.rng.next() | 1, "OTHER");
        w.run(600, [&] { return w.linked(); });
        CHECK(w.linked());
        w.c[0]->matches = w.c[1]->matches = 0;
        w.c[0]->s.hostStart(w.setup(77, 3));
        w.run(2000, [&] { return w.c[0]->matches && w.c[1]->matches; });
        w.checkSame();
    }
}

static void testVersion() {
    gCase = "version mismatch";
    for (const Named& n : kNets) {
        World w(4, n.cond);
        CHECK(!w.open(7, 8));
        CHECK(w.both(State::WrongVersion), "%d %d", int(w.c[0]->s.state()), int(w.c[1]->s.state()));
        // the guest leaves, the right build arrives: the room still works
        w.c[1]->s.start(*w.c[1], false, 7, 12345, "RIGHT");
        w.run(600, [&] { return w.linked(); });
        CHECK(w.linked());
    }
    // a guest that stops as soon as it sees the mismatch still tells the host
    World w(6, { .30, 0, 1, 4 });
    w.c[0]->s.start(*w.c[0], true, 7, 1, "H");
    w.c[1]->s.start(*w.c[1], false, 9, 2, "G");
    w.run(600, [&] { return w.c[1]->s.state() == State::WrongVersion; });
    for (int i = 0; i < 10; i++) w.c[1]->s.goodbye();
    w.c[1]->s.off();
    w.run(20);
    CHECK(w.c[0]->s.state() == State::WrongVersion);
}

// Packet fields the targeted drops look at.
static uint8_t typeOf(const uint8_t* d) { return d[5]; }            // 1 beacon 2 join 3 lobby 4 input 5 bye
static uint8_t phaseOf(const uint8_t* d) { return d[24 + 11]; }     // lobby: 1 offer 2 go

static void testStartLoss() {
    struct { const char* name; std::function<bool(int, const uint8_t*, unsigned)> hit; } cases[] = {
        { "offers lost 3 s", [](int from, const uint8_t* d, unsigned) { return from == 0 && typeOf(d) == 3 && phaseOf(d) == 1; } },
        { "acks lost 3 s",   [](int from, const uint8_t* d, unsigned) { return from == 1 && typeOf(d) == 3; } },
        { "GO lost 3 s",     [](int from, const uint8_t* d, unsigned) { return from == 0 && typeOf(d) == 3 && phaseOf(d) == 2; } },
        { "GO and inputs lost 3 s", [](int from, const uint8_t* d, unsigned) { return from == 0 && (typeOf(d) == 4 || (typeOf(d) == 3 && phaseOf(d) == 2)); } },
        { "guest silent 3 s", [](int from, const uint8_t*, unsigned) { return from == 1; } },
    };
    for (auto& k : cases) {
        gCase = k.name;
        World w(8, { .10, 0, 1, 4 });
        CHECK(w.open());
        w.air.drop = k.hit;
        CHECK(w.c[0]->s.hostStart(w.setup(4, 5)));
        w.run(180);
        w.air.drop = nullptr;
        w.run(2000, [&] { return w.c[0]->matches && w.c[1]->matches; });
        CHECK(w.c[0]->matches == 1 && w.c[1]->matches == 1, "states %d %d", int(w.c[0]->s.state()), int(w.c[1]->s.state()));
        w.checkSame();
    }
}

static void testDesync() {
    gCase = "desync";
    for (int who = 0; who < 2; who++) {
        World w(9, { .30, 0, 1, 4 });
        CHECK(w.open());
        w.c[0]->s.hostStart(w.setup(4, 20));
        w.run(300);
        w.c[who]->sim ^= 1;
        const int64_t t0 = w.air.now;
        w.run(200, [&] { return w.both(State::Desync); });
        CHECK(w.both(State::Desync) && double(w.air.now - t0) / SUB < 40, "%d %d", int(w.c[0]->s.state()), int(w.c[1]->s.state()));
        w.c[0]->s.endMatch(); w.run(30); w.c[1]->s.endMatch(); w.run(30);
        CHECK(w.linked());
        w.c[0]->s.hostStart(w.setup(5, 5));
        w.run(2000, [&] { return w.c[0]->matches && w.c[1]->matches; });
        w.checkSame();
    }
}

static void testLeaveMatch() {  // one console goes back to the lobby in mid-match
    gCase = "leave match";
    for (int who = 0; who < 2; who++) {
        World w(11, { .30, 0, 1, 4 });
        CHECK(w.open());
        w.c[0]->s.hostStart(w.setup(4, 50));
        w.run(500);
        w.c[who]->s.endMatch();
        w.run(120);
        CHECK(w.linked());
        w.c[0]->s.hostStart(w.setup(5, 5));
        w.run(2000, [&] { return w.c[0]->matches && w.c[1]->matches; });
        w.checkSame();
    }
}

static void testCatchUp() {  // the caller steps up to 3 ticks a frame after a stall
    gCase = "catch-up";
    World w(12, { .20, 0, 1, 6 });
    CHECK(w.open());
    w.onFrame = [&](Console& x) { for (int i = 0; i < 3; i++) w.gameFrame(x); };
    w.c[0]->s.hostStart(w.setup(4, 40));
    w.run(9000, [&] { return w.c[0]->matches && w.c[1]->matches; });
    w.checkSame();
}

static void testLobbyOrder() {  // lobby bytes never go back to an older value
    gCase = "lobby order";
    World w(14, { .20, .25, 1, 80 });
    CHECK(w.open());
    uint32_t seen = 0;
    for (uint32_t v = 1; v <= 2000; v++) {
        const uint8_t l[4] = { uint8_t(v), uint8_t(v >> 8), 0, 0 };
        w.c[0]->s.setLocalLobby(l);
        w.run(1);
        uint8_t g[4];
        w.c[1]->s.getPeerLobby(g);
        const uint32_t now = g[0] | (g[1] << 8);
        if (v > 60) { CHECK(now >= seen && now + 40 > v, "%u after %u (sent %u)", now, seen, v); seen = now; }
        if (gFailures) return;
    }
}

static void testThird() {  // two guests, one room; a second host elsewhere
    gCase = "third console";
    World w(13, { .10, 0, 1, 4 }, 4);
    w.c[2]->s.start(*w.c[2], false, 7, 333, "LATE");
    w.c[3]->s.start(*w.c[3], true, 8, 444, "OTHERBUILD");
    w.run(60);
    CHECK(w.c[2]->s.state() == State::WrongVersion);
    CHECK(w.c[3]->s.state() == State::WrongVersion);
    w.c[0]->s.start(*w.c[0], true, 7, 111, "HOST");
    w.c[1]->s.start(*w.c[1], false, 7, 222, "GUEST");
    w.run(900);
    CHECK(w.c[0]->s.state() == State::Linked);
    int in = 0;
    for (int i = 1; i <= 2; i++) in += w.c[i]->s.state() == State::Linked;
    CHECK(in == 1, "%d guests in the room", in);
    // garbage and foreign packets are ignored
    Rng r(1);
    for (int i = 0; i < 5000; i++) {
        uint8_t junk[232];
        const unsigned len = r.next() % 233;
        for (unsigned k = 0; k < len; k++) junk[k] = uint8_t(r.next());
        if (len >= 6 && (i & 1)) { const uint32_t m = 0x504E5753; memcpy(junk, &m, 4); junk[4] = 1; junk[5] = uint8_t(1 + i % 5); }
        w.c[3]->send(junk, len);
        if (i % 50 == 0) w.run(1);
    }
    w.run(60);
    CHECK(w.c[0]->s.state() == State::Linked);
}

int main() {
    const struct { const char* name; void (*fn)(); } tests[] = {
        { "matches", testMatches }, { "instant rematch", testInstantRematch }, { "long match", testLongMatch }, { "silence", testSilence },
        { "freeze", testFreeze }, { "quit", testQuit }, { "restart", testRestart },
        { "version", testVersion }, { "start loss", testStartLoss }, { "desync", testDesync },
        { "leave match", testLeaveMatch }, { "catch-up", testCatchUp }, { "lobby order", testLobbyOrder },
        { "third console", testThird },
    };
    for (auto& t : tests) {
        const int before = gFailures;
        t.fn();
        printf("%s %s\n", gFailures == before ? "ok  " : "FAIL", t.name);
    }
    printf(gFailures ? "NET HOST TEST FAILED: %d\n" : "NET HOST OK\n", gFailures);
    return gFailures != 0;
}
