// Desktop tests of the match simulation and the computer player.
#include "app/Ai.hpp"
#include "sim/Sim.hpp"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <new>
using namespace smw;

static int failures;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)
static double px(Fx v) { return v / 65536.0; }

// A match past its countdown with both players put where the test wants them.
static Sim placed(int x0, int y0, int x1, int y1) {
    Sim s;
    s.init({ 1234, 5 });
    s.countdown = 0;
    const int pos[2][2] = { { x0, y0 }, { x1, y1 } };
    for (int i = 0; i < 2; ++i) {
        Player& p = s.p[i];
        p.life = Life::Ready;
        p.shield = 0;
        p.lockjump = false;
        p.vely = 0;
        p.x = p.oldX = fx(pos[i][0]); p.y = p.oldY = fx(pos[i][1]);
        p.ix = pos[i][0]; p.iy = pos[i][1];
    }
    s.plant[0].timer = s.plant[1].timer = 30000;
    s.platform.phase = 0xC0000000u;                               // top of its circle, out of the way
    return s;
}
constexpr int FLOOR = 13 * 32 - PH;

static void walking() {
    Sim s = placed(100, FLOOR - 1, 560, FLOOR - 1);
    for (int i = 0; i < 20; ++i) s.step(0, 0);
    CHECK(!s.p[0].inair && s.p[0].iy == FLOOR - 1);
    for (int i = 0; i < 30; ++i) s.step(PAD_RIGHT, PAD_LEFT | PAD_TURBO);
    CHECK(s.p[0].velx == fx(4));                                  // VELMOVING
    CHECK(s.p[1].velx == -fxc(5.5));                              // VELTURBOMOVING
    CHECK((s.p[0].pose & 1) == 0 && (s.p[1].pose & 1) == 1);
    for (int i = 0; i < 40; ++i) s.step(0, 0);
    CHECK(s.p[0].velx == 0 && s.p[1].velx == 0);
}

static void jumping() {
    // Full jump: 9 + 8.6 + 8.2 ... = 106 px. A tap is cut to 5 px/tick after its first tick: 9 + 5 + 4.6 ... = 43.
    int height[3];
    for (int kind = 0; kind < 3; ++kind) {
        Sim s = placed(200, FLOOR - 1, 20, FLOOR - 1);
        for (int i = 0; i < 20; ++i) s.step(0, 0);
        if (kind == 2) for (int i = 0; i < 20; ++i) s.step(PAD_RIGHT | PAD_TURBO, 0);
        const int from = s.p[0].iy;
        int top = from;
        const uint16_t run = kind == 2 ? PAD_RIGHT | PAD_TURBO : 0;
        for (int i = 0; i < 70; ++i) {
            s.step((kind == 1 && i > 0 ? 0 : PAD_JUMP) | run, 0);
            if (i == 0) CHECK(s.events & EV_JUMP);
            if (s.p[0].iy < top) top = s.p[0].iy;
        }
        height[kind] = from - top;
        if (kind < 2) CHECK(!s.p[0].inair);                       // the long jump runs off a ledge again
    }
    std::printf("jump heights: full %d, tap %d, running %d px\n", height[0], height[1], height[2]);
    CHECK(height[0] >= 105 && height[0] <= 107);
    CHECK(height[1] >= 42 && height[1] <= 44);
    CHECK(height[2] > height[0] + 20);
}

static void ledges() {
    // The left ledge (row 10) can be jumped onto from below and dropped through.
    Sim s = placed(80, FLOOR - 1, 560, FLOOR - 1);
    for (int i = 0; i < 5; ++i) s.step(0, 0);
    for (int i = 0; i < 80; ++i) s.step(PAD_JUMP, 0);
    CHECK(s.p[0].iy == 10 * 32 - PH - 1 && !s.p[0].inair);
    for (int i = 0; i < 40; ++i) s.step(PAD_DOWN, 0);
    CHECK(s.p[0].iy == FLOOR - 1);
    for (int i = 0; i < 80; ++i) s.step(0, 0);
    for (int i = 0; i < 80; ++i) s.step(PAD_JUMP, 0);
    s.step(0, 0);
    for (int i = 0; i < 40; ++i) s.step(PAD_DOWN | PAD_JUMP, 0);  // same with down + jump
    CHECK(s.p[0].iy == FLOOR - 1);
}

static void arenaWrap() {
    Sim s = placed(600, FLOOR - 1, 300, FLOOR - 1);
    for (int i = 0; i < 40; ++i) s.step(PAD_RIGHT, 0);
    CHECK(s.p[0].ix < 200 && s.p[0].ix >= 0);
    for (int i = 0; i < 80; ++i) s.step(PAD_LEFT, 0);
    CHECK(s.p[0].ix > 400);
}

static void stomping() {
    Sim s = placed(400, FLOOR - 100, 400, FLOOR - 1);
    int at = -1;
    for (int i = 0; i < 60 && at < 0; ++i) { s.step(0, 0); if (s.events & EV_STOMP_KILL) at = i; }
    CHECK(at > 0);
    CHECK(s.p[1].lives == 4 && s.p[0].lives == 5 && s.p[0].kills == 1);
    CHECK(s.p[1].life == Life::Waiting && s.corpse[1].set && s.corpse[1].squished);
    CHECK(s.p[0].vely < 0);                                       // bounced
    int ticks = 0;
    while (s.p[1].life != Life::Ready && ticks < 400) { s.step(0, 0); ++ticks; }
    std::printf("back in play after %d ticks\n", ticks);
    CHECK(ticks > 100 && ticks < 130);                            // 2 half-seconds, then the swirl
    CHECK(s.p[1].shield > 50);

    // A shielded player cannot be stomped.
    Sim t = placed(400, FLOOR - 60, 400, FLOOR - 1);
    t.p[1].shield = 60;
    for (int i = 0; i < 40; ++i) t.step(0, 0);
    CHECK(t.p[1].lives == 5);
}

static void pushing() {
    Sim s = placed(100, FLOOR - 1, 180, FLOOR - 1);
    for (int i = 0; i < 20; ++i) s.step(PAD_RIGHT, PAD_LEFT);
    bool apart = true;
    for (int i = 0; i < 100; ++i) {
        s.step(PAD_RIGHT, PAD_LEFT);
        if (s.p[0].ix > s.p[1].ix && s.p[0].ix < s.p[1].ix + PW) apart = false;
    }
    CHECK(apart && s.p[0].lives == 5 && s.p[1].lives == 5);
    // Across the edge of the arena.
    Sim t = placed(616, FLOOR - 1, 30, FLOOR - 1);
    for (int i = 0; i < 60; ++i) {
        t.step(PAD_RIGHT, PAD_LEFT);
        CHECK(t.p[0].ix >= 0 && t.p[0].ix < 640 && t.p[1].ix >= 0 && t.p[1].ix < 640);
    }
}

static void pipes() {
    Sim s = placed(7 * 32 + 5, FLOOR - 1, 560, FLOOR - 1);
    for (int i = 0; i < 5; ++i) s.step(0, 0);
    s.step(PAD_DOWN, 0);
    CHECK(s.p[0].life == Life::EnterWarp && (s.events & EV_WARP));
    int ticks = 0;
    while (s.p[0].life != Life::Ready && ticks < 200) { s.step(0, 0); ++ticks; }
    for (int i = 0; i < 40; ++i) s.step(0, 0);
    CHECK(ticks < 80 && s.p[0].ix / 32 == 12 && s.p[0].iy == FLOOR - 1);
    s.step(PAD_DOWN, 0);
    CHECK(s.p[0].life == Life::Ready);                            // the exit is locked for 3 seconds
    for (int i = 0; i < 200; ++i) s.step(0, 0);
    s.step(PAD_DOWN, 0);
    CHECK(s.p[0].life == Life::EnterWarp);
}

static void plants() {
    Sim s = placed(7 * 32 + 5, FLOOR - 1, 560, FLOOR - 1);
    s.plant[0].timer = 10;
    int died = -1;
    for (int i = 0; i < 100 && died < 0; ++i) { s.step(0, 0); if (s.events & EV_DEATH) died = i; }
    CHECK(died > 0 && s.p[0].lives == 4 && s.p[1].kills == 0 && !s.corpse[0].squished);
    int highest = 480;
    for (int i = 0; i < 200; ++i) { s.step(0, 0); if (s.plant[0].y < highest) highest = s.plant[0].y; }
    CHECK(highest == 416 - 48 && s.plant[0].state == 0 && s.plant[0].y == 416);
}

static void platformRide() {
    Sim s;
    s.init({ 9, 5 });
    s = placed(0, 0, 560, FLOOR - 1);
    s.platform.phase = 0x80000000u;                               // left end, about to rise
    s.step(0, 0);
    Player& p = s.p[0];
    p.x = p.oldX = s.platform.x - fx(HALF_PW); p.y = p.oldY = s.platform.y - fx(16 + PH + 6);
    p.ix = toInt(p.x); p.iy = toInt(p.y); p.vely = 0; p.velx = 0;
    int riding = 0;
    double worst = 0;
    for (int i = 0; i < 1200; ++i) {
        s.step(0, 0);
        if (p.onPlatform) {
            ++riding;
            if (i > 20) { const double d = px(p.y) + PH - (px(s.platform.y) - 16); if (d > worst) worst = d; if (-d > worst) worst = -d; }
        }
        CHECK(p.life == Life::Ready);
        if (p.life != Life::Ready) break;
    }
    std::printf("rode the platform for %d of 1200 ticks, feet within %.2f px\n", riding, worst);
    CHECK(riding > 1190 && worst < 3);
}

static void wholeMatches() {
    int longest = 0, stomps = 0, deaths = 0, wins[2] = {};
    for (uint32_t seed = 1; seed <= 200; ++seed) {
        Sim s;
        Ai a, b;
        s.init({ seed * 7919, 5 });
        a.init(seed * 31, 2); b.init(seed * 17, 2);
        int t = 0;
        while (!s.over && t < 60 * 60 * 20) {
            s.step(a.think(s, 0), b.think(s, 1));
            ++t;
            if (s.events & EV_STOMP_KILL) ++stomps;
            if (s.events & EV_DEATH) ++deaths;
            for (const Player& p : s.p) {
                if (p.ix < 0 || p.ix >= 640 || p.iy < -200 || p.iy > 480 || p.lives > 5) { CHECK(!"player out of the world"); return; }
                // Never inside the ground.
                if (p.life == Life::Ready && p.iy + PH > 13 * 32) { CHECK(!"player in the ground"); return; }
            }
        }
        CHECK(s.over && s.winner >= 0 && s.p[s.winner ^ 1].lives == 0 && s.p[int(s.winner)].lives > 0);
        ++wins[int(s.winner)];
        if (t > longest) longest = t;
    }
    std::printf("200 computer matches: longest %d s, %d stomps, %d other deaths, wins %d/%d\n", longest / 60, stomps, deaths, wins[0], wins[1]);
    CHECK(wins[0] > 60 && wins[1] > 60);
}

static void determinism() {
    // Same inputs, same digests; padding bytes in the state must not matter.
    alignas(Sim) unsigned char m1[sizeof(Sim)], m2[sizeof(Sim)];
    std::memset(m1, 0xAA, sizeof m1); std::memset(m2, 0x55, sizeof m2);
    Sim& a = *new (m1) Sim; Sim& b = *new (m2) Sim;
    a.init({ 77, 10 }); b.init({ 77, 10 });
    std::srand(5);
    uint32_t h = 0;
    for (int i = 0; i < 100000; ++i) {
        const uint16_t p0 = std::rand() & 31, p1 = std::rand() & 31;
        a.step(p0, p1); b.step(p0, p1);
        if (a.digest() != b.digest()) { CHECK(!"diverged"); return; }
        h = h * 31 + a.digest();
        if (a.over) { a.init({ h, 10 }); b.init({ h, 10 }); }
    }
    std::printf("determinism digest %08X\n", h);
}

int main() {
    walking(); jumping(); ledges(); arenaWrap(); stomping(); pushing(); pipes(); plants(); platformRide(); wholeMatches(); determinism();
    std::printf(failures ? "%d FAILED\n" : "all simulation tests passed\n", failures);
    return failures != 0;
}
