#include "app/Ai.hpp"
namespace smw {
namespace {
struct Near { int distance = 1 << 30; int dx = 0, x = 0, y = 0; };   // dx: shorter way around the arena

Near toward(int fromX, int fromY, int x, int y) {
    Near n;
    int dx = x - fromX;
    if (dx > WORLD_W / 2) dx -= WORLD_W; else if (dx < -WORLD_W / 2) dx += WORLD_W;
    n.dx = dx; n.x = x; n.y = y;
    n.distance = dx * dx + (y - fromY) * (y - fromY);
    return n;
}
} // namespace

uint16_t Ai::think(const Sim& s, int me) {
    static constexpr uint8_t ACTS[4] = { 35, 50, 75, 100 };       // percent of its turns the player acts
    auto roll = [&](uint32_t n) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return static_cast<uint32_t>((static_cast<uint64_t>(rng) * n) >> 32); };
    const Player& p = s.p[me];
    const Player& foe = s.p[me ^ 1];

    if ((s.tick & 3) == 0) {                                      // one turn every four ticks
        pad &= ~(PAD_LEFT | PAD_RIGHT);
        if (p.life == Life::Ready && roll(100) >= ACTS[level]) return pad;
        pad = 0;
        if (p.life < Life::Ready) return pad;

        Near threat;
        for (const Plant& h : s.plant) {
            if (h.state == 0) continue;
            const Near n = toward(p.ix + HALF_PW, p.iy + HALF_PH, h.x + 16, h.y + h.height / 2);
            if (n.distance < threat.distance) { threat = n; threat.y = h.y; }
        }
        if (threat.distance < 14400) {
            pad |= PAD_TURBO | (threat.dx < 0 ? PAD_RIGHT : PAD_LEFT);
            if (threat.dx > -60 && threat.dx < 60) {
                if (threat.y > p.iy) pad |= PAD_JUMP; else if (!p.inair) pad |= PAD_DOWN;
            }
        } else if (foe.alive()) {
            if (roll(20)) pad |= PAD_TURBO;
            const Near n = toward(p.ix, p.iy, foe.ix, foe.iy);
            const uint16_t to = n.dx < 0 ? PAD_LEFT : PAD_RIGHT, away = to ^ (PAD_LEFT | PAD_RIGHT);
            // Run from a player who is close and higher; otherwise go for them.
            pad |= (foe.iy >= p.iy || n.distance >= 8100) ? to : away;
            if (n.dx > -45 && n.dx < 45) {
                if (foe.iy <= p.iy) pad |= PAD_JUMP;
                else if (!p.inair && roll(2) == 0) pad |= PAD_DOWN;
            }
        }
    }
    if (p.inair && p.vely > 0) pad &= ~PAD_JUMP;                  // let go, to jump again after landing
    return pad;
}
}
