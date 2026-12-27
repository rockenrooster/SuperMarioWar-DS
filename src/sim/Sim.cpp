#include "sim/Sim.hpp"
#include "level.hpp"                   // generated: LEVEL_TILES, warp pipes, plants, platform path, SIN_TABLE

namespace smw {
namespace {
// src/common/GlobalConstants.h
constexpr Fx VELMOVING = fxc(4.0), VELTURBOMOVING = fxc(5.5), VELMOVINGADD = fxc(0.5);
constexpr Fx VELJUMP = fxc(9.0), VELTURBOJUMP = fxc(10.2), VELSTOPJUMP = fxc(5.0);
constexpr Fx FRICTION = fxc(0.2), AIRFRICTION = fxc(0.06), GRAVITY = fxc(0.40);
constexpr Fx MAXVELY = fxc(20.0), MAXSIDEVEL = fxc(10.0);
constexpr Fx EDGE = fxc(0.2), TINY = fxc(0.01);
constexpr int SHIELD_TICKS = 62, RESPAWN_HALF_SECONDS = 2, WARP_LOCK_TICKS = 186, SWIRL_TICKS = 50;

Fx capFall(Fx v) { return v > MAXVELY ? MAXVELY : v; }
Fx capSide(Fx v) { return v < -MAXSIDEVEL ? -MAXSIDEVEL : v > MAXSIDEVEL ? MAXSIDEVEL : v; }

void setX(Player& p, Fx v) { p.x = v; p.ix = toInt(v); }
void setY(Player& p, Fx v) { p.y = v; p.iy = toInt(v); }

void wrapSides(Player& p) {
    if (p.x < 0) { setX(p, p.x + fx(WORLD_W)); p.oldX += fx(WORLD_W); }
    else if (p.x >= fx(WORLD_W)) { setX(p, p.x - fx(WORLD_W)); p.oldX -= fx(WORLD_W); }
}

int wrapCol(int px) {
    if (px < 0) px += WORLD_W; else if (px >= WORLD_W) px -= WORLD_W;
    return px / TILE;
}
bool solid(int tx, int ty) { return tileAt(tx, ty) == 1; }
bool held(const Player& p, uint16_t k) { return p.pad & k; }

// Angle in 1/2^32 turns, result Q16.16; linear interpolation in a 1024-step table.
Fx sine(uint32_t a) {
    const uint32_t i = a >> 22, f = (a >> 6) & 0xFFFF;
    const Fx s0 = SIN_TABLE[i], s1 = SIN_TABLE[(i + 1) & 1023];
    return s0 + static_cast<Fx>((static_cast<int64_t>(s1 - s0) * f) >> 16);
}

void platformAt(uint32_t phase, Fx& x, Fx& y) {
    x = PLATFORM_RADIUS_X * sine(phase + 0x40000000u) + fx(PLATFORM_CENTRE_X);
    y = PLATFORM_RADIUS_Y * sine(phase) + fx(PLATFORM_CENTRE_Y);
}

// --- Life and death -------------------------------------------------------

void setupNewPlayer(Player& p) {
    p.velx = 0;
    p.vely = -VELJUMP / 2;
    p.oldX = p.x; p.oldY = p.y;
    p.inair = p.lockjump = true;
    p.lockfall = p.fallthrough = p.onPlatform = false;
    p.hitH = p.hitV = -1;
    p.slideTimer = p.spawnTimer = p.waitTimer = 0;
    p.respawn = RESPAWN_HALF_SECONDS;
    p.life = Life::Waiting;
    p.shield = SHIELD_TICKS;
}

void loseLife(Sim& s, int victim, bool squished) {
    Player& p = s.p[victim];
    const int killer = victim ^ 1;
    s.corpse[victim] = { true, squished, p.ix, p.iy };
    s.events |= squished ? EV_STOMP_KILL : EV_DEATH;
    if (!s.over) {
        if (squished) ++s.p[killer].kills;
        if (p.lives > 0) --p.lives;
        // One sound when the players to beat are down to their last two lives.
        if (!s.warned && p.lives <= 2) { s.warned = true; s.events |= EV_WARNING; }
        if (p.lives == 0) {
            setupNewPlayer(p);
            p.life = Life::Dead;
            s.over = true;
            s.winner = static_cast<int8_t>(killer);
            s.events |= EV_GAMEOVER;
            return;
        }
    }
    setupNewPlayer(p);
}

void killByMap(Sim& s, int i) { if (s.p[i].life == Life::Ready) loseLife(s, i, false); }

bool insidePlatform(const Sim& s, int x, int y) {      // MovingPlatform::IsInNoSpawnZone
    const int top = toInt(s.platform.y) - PLATFORM_H / 2, left = toInt(s.platform.x) - PLATFORM_W / 2;
    if (y + PH < top || y >= top + PLATFORM_H) return false;
    if (x + PW < left) x += WORLD_W; else if (x >= left + PLATFORM_W) x -= WORLD_W;
    return x + PW >= left && x < left + PLATFORM_W;
}

void pushOutOfTiles(Player& p) {                       // PlayerCollisions::checksides
    const int l = p.ix >> 5, r = wrapCol(p.ix + PW), t = p.iy >> 5, b = (p.iy + PH) >> 5;
    const bool tl = p.iy >= 0 && solid(l, t), tr = p.iy >= 0 && solid(r, t);
    const bool bl = solid(l, b), br = solid(r, b);
    if (tl || tr) setY(p, fx(t * TILE + TILE) + EDGE);
    else if (bl || br) setY(p, fx(b * TILE - PH) - EDGE);
}

bool findSpawn(Sim& s, Player& p) {
    const int w = SPAWN_W * TILE, h = SPAWN_H * TILE;
    const int x = SPAWN_X * TILE + 1 + static_cast<int>(s.random(w - PW - 2));
    const int y = SPAWN_Y * TILE + 1 + static_cast<int>(s.random(h - PH - 2));
    setX(p, fx(x)); setY(p, fx(y));
    return !insidePlatform(s, x, y);
}

void updateWaiting(Sim& s, Player& p) {
    if (p.respawn > 0 && ++p.waitTimer >= 31) { p.waitTimer = 0; --p.respawn; }
    if (p.respawn == 0 && findSpawn(s, p)) {
        pushOutOfTiles(p);
        p.oldX = p.x; p.oldY = p.y;
        p.life = Life::Spawning;
        p.spawnTimer = 0;
        s.events |= EV_SPAWN;
    }
}

// --- Pipes ------------------------------------------------------------------

int warpAt(int tx, int ty) {
    for (int i = 0; i < 2; ++i) if (WARPS[i].tx == tx && WARPS[i].ty == ty) return i;
    return -1;
}

void enterWarp(Sim& s, Player& p, int warp) {
    p.life = Life::EnterWarp;
    p.velx = p.vely = 0;
    p.warpExit = static_cast<int8_t>(warp ^ 1);        // one pair: the exit is always the other pipe
    p.warpCount = 0;
    s.events |= EV_WARP;
}

void updateWarp(Sim& s, Player& p) {
    p.oldX = p.x; p.oldY = p.y;
    if (p.life == Life::EnterWarp) {
        setY(p, fx(p.iy + 1));
        if (++p.warpCount > PH + PH_OFFSET) {
            const Warp& w = WARPS[p.warpExit];
            setX(p, fx(w.x)); setY(p, fx(w.y));
            p.oldX = p.x; p.oldY = p.y;
            p.lockjump = false;
            p.life = Life::LeaveWarp;
            p.velx = 0; p.vely = fxc(-4.0);
            p.warpCount = PH + PH_OFFSET;
            if (p.shield < SHIELD_TICKS) p.shield = SHIELD_TICKS;
            s.warpLock[p.warpExit] = WARP_LOCK_TICKS;
        }
    } else {
        setY(p, fx(p.iy - 1));
        if (p.warpCount == 0) p.life = Life::Ready; else --p.warpCount;
    }
}

// --- Moving platform (MovingPlatform::collide, solid tiles only) -------------

enum Overlap { NONE, NORMAL, OVER_LEFT, OVER_RIGHT };
Overlap platformOverlap(const Sim& s, const Player& p) {
    const Fx hw = fx(PLATFORM_W / 2), hh = fx(PLATFORM_H / 2), W = fx(WORLD_W);
    const Fx px = s.platform.x, py = s.platform.y;
    const bool apart = p.preY >= py + hh || p.preY + fx(PH) < py - hh;
    if (p.x + fx(PW) < px - hw)
        return (p.x + W >= px + hw || p.x + fx(PW) + W < px - hw || apart) ? NONE : OVER_RIGHT;
    if (px + hw < p.x)
        return (p.x >= px + hw + W || p.x + fx(PW) < px - hw + W || apart) ? NONE : OVER_LEFT;
    return (p.x >= px + hw || apart) ? NONE : NORMAL;
}
Fx wrapShift(Overlap o) { return o == OVER_LEFT ? -fx(WORLD_W) : o == OVER_RIGHT ? fx(WORLD_W) : 0; }

void collidePlatform(Sim& s, int i) {
    Player& p = s.p[i];
    const Platform& pl = s.platform;
    const Fx hw = fx(PLATFORM_W / 2), hh = fx(PLATFORM_H / 2), w = fx(PLATFORM_W), h = fx(PLATFORM_H);
    Overlap o = platformOverlap(s, p);
    if (o == NONE) { p.onPlatform = false; return; }

    Fx colX = p.velx - pl.oldVx, colY = p.vely - pl.oldVy;
    if (p.onPlatform) {
        colY += pl.oldVy - GRAVITY;
        if (fxAbs(p.velx) > fxc(0.6)) colX += pl.oldVx;
    } else if (!p.inair) colY -= GRAVITY;

    const Fx refY = p.onPlatform ? pl.y : pl.oldY;
    const Fx y1 = p.y - refY + hh, y2 = y1 + fx(PH);
    const bool beside = (y1 >= 0 && y1 < h) || (y2 >= 0 && y2 < h);

    if (colX > TINY || p.hitH == 3) {
        const Fx rx = p.x + fx(PW) - pl.x + hw + wrapShift(o);
        if (rx >= 0 && rx < w && beside) {
            if (p.hitH == 3) { killByMap(s, i); return; }
            setX(p, fx((toInt(rx) / TILE) * TILE - PW) - EDGE + pl.x - hw);
            wrapSides(p);
            const int tx = wrapCol(toInt(p.x) + PW);
            if (p.y + fx(PH) >= 0 && (solid(tx, (toInt(p.y) + PH) / TILE) || (p.y >= 0 && solid(tx, toInt(p.y) / TILE)))) {
                setX(p, fx(tx * TILE - PW) - EDGE); wrapSides(p);
            }
            p.oldX = pl.x + (pl.oldVx < 0 ? fx(10) : -fx(10));
            p.hitH = 1;
            if (p.velx > 0) p.velx = 0;
        }
    } else if (colX < -TINY || p.hitH == 1) {
        const Fx rx = p.x - pl.x + hw + wrapShift(o);
        if (rx >= 0 && rx < w && beside) {
            if (p.hitH == 1) { killByMap(s, i); return; }
            setX(p, fx((toInt(rx) / TILE) * TILE + TILE) + EDGE + pl.x - hw);
            wrapSides(p);
            const int tx = wrapCol(toInt(p.x));
            if (p.y + fx(PH) >= 0 && (solid(tx, (toInt(p.y) + PH) / TILE) || (p.y >= 0 && solid(tx, toInt(p.y) / TILE)))) {
                setX(p, fx(tx * TILE + TILE) + EDGE); wrapSides(p);
            }
            p.oldX = pl.x + (pl.oldVx < 0 ? fx(10) : -fx(10));
            p.hitH = 3;
            if (p.velx < 0) p.velx = 0;
        }
    }

    // The player may be on the other side of the arena now.
    o = platformOverlap(s, p);
    if (o == NONE) { p.onPlatform = false; return; }
    const Fx x1 = p.x - pl.x + hw + wrapShift(o), x2 = x1 + fx(PW);
    const bool above = (x1 >= 0 && x1 < w) || (x2 >= 0 && x2 < w);

    if (colY < 0) {
        const Fx ry = ((p.inair || p.onPlatform) ? p.preY : p.y) - pl.y + hh;
        if (ry >= 0 && ry < h && above) {
            if (p.hitV == 2) { killByMap(s, i); return; }
            p.preY = fx((toInt(ry) / TILE) * TILE + TILE) + EDGE + pl.y - hh;
            p.oldY = p.preY - pl.vy - GRAVITY;
            if (p.vely < 0 && pl.vy > 0) p.preY += pl.vy;
            if (p.vely < 0) p.vely = capFall(-p.vely / 2 + pl.vy);
            p.hitV = 0;
        }
    } else {
        const Fx ry = p.preY + fx(PH) - pl.y + hh;
        if (ry >= 0 && ry < h) {
            if (above) {
                if (p.hitV == 0) { killByMap(s, i); return; }
                p.onPlatform = true;
                p.hitV = 2;
                p.preY = fx((toInt(ry) / TILE) * TILE - PH) - EDGE + pl.y - hh;
                p.oldY = p.preY - pl.vy;
                p.vely = GRAVITY;
                p.inair = p.fallthrough = false;
            } else p.onPlatform = false;
        }
    }
}

// --- Map --------------------------------------------------------------------

void moveSideways(Sim& s, int i, int dir) {            // 1 left, 3 right
    Player& p = s.p[i];
    const int t = toInt(p.y) / TILE, b = (toInt(p.y) + PH) / TILE;
    int tx;
    if (dir == 1) tx = toInt(p.x) / TILE;
    else {
        if (p.x + fx(PW) >= fx(WORLD_W)) p.oldX -= fx(WORLD_W);
        tx = wrapCol(toInt(p.x) + PW);
    }
    if (!solid(tx, t) && !solid(tx, b)) return;
    if (p.hitH == dir) { killByMap(s, i); return; }
    setX(p, dir == 1 ? fx(tx * TILE + TILE) + EDGE : fx(tx * TILE - PW) - EDGE);
    p.oldX = p.x;
    p.velx = 0;
    wrapSides(p);
}

void moveUp(Sim& s, int i, int aligned, int other, Fx otherX) {
    Player& p = s.p[i];
    p.fallthrough = false;
    const int ty = toInt(p.preY) / TILE;
    if (solid(aligned, ty)) {
        setY(p, fx(ty * TILE + TILE) + EDGE);
        p.oldY = p.y - fx(1);
        if (p.vely < 0) p.vely = -p.vely / 2;
        if (p.hitV == 2) killByMap(s, i);
        return;
    }
    if (solid(other, ty)) { setX(p, otherX); p.oldX = p.x; }   // squeezed around the corner
    setY(p, p.preY);
    p.vely += GRAVITY;
    if (!p.onPlatform) p.inair = true;
}

void moveDown(Sim& s, int i, int txl, int txr) {
    Player& p = s.p[i];
    const int ty = (toInt(p.preY) + PH) / TILE;

    const int warp = warpAt(txl, ty);
    if (held(p, PAD_DOWN) && warp >= 0 && warp == warpAt(txr, ty) && s.warpLock[warp] == 0) {
        setY(p, fx(ty * TILE - PH) - EDGE);
        enterWarp(s, p, warp);
        p.fallthrough = p.onPlatform = false;
        if (p.ix - PW_OFFSET < txl * TILE + 1) setX(p, fx(txl * TILE + PH_OFFSET + 1));
        else if (p.ix + PW + PW_OFFSET > txr * TILE + TILE) setX(p, fx(txr * TILE + TILE - PW - PW_OFFSET));
        return;
    }

    const int l = tileAt(txl, ty), r = tileAt(txr, ty);
    const bool under = l == 1 || r == 1;
    if ((l == 2 || r == 2) && p.oldY + fx(PH) <= fx(ty * TILE)) {
        if (p.fallthrough && !under) {
            setY(p, fx(ty * TILE - PH) + EDGE);
            if (!p.onPlatform) p.inair = true;
        } else {
            setY(p, fx(ty * TILE - PH) - EDGE);
            p.vely = GRAVITY;
            if (!p.onPlatform) p.inair = false;
        }
        p.oldY = p.y - GRAVITY;
        p.onPlatform = false;
        if (p.hitV == 0) killByMap(s, i);
        return;
    }
    if (under) {
        setY(p, fx(ty * TILE - PH) - EDGE);
        p.vely = GRAVITY;
        if (!p.onPlatform) p.inair = false;
        p.onPlatform = false;
        if (p.hitV == 0) killByMap(s, i);
        return;
    }
    setY(p, p.preY);
    p.vely = capFall(GRAVITY + p.vely);
    if (!p.onPlatform) p.inair = true;
}

void collideMap(Sim& s, int i) {
    Player& p = s.p[i];
    setX(p, p.x + p.velx);
    wrapSides(p);
    p.preY = p.y + p.vely;
    const Fx keepY = p.y;
    Fx platX = 0, platY = 0;
    if (p.onPlatform) {
        platX = s.platform.vx;
        setX(p, p.x + platX);
        wrapSides(p);
        platY = s.platform.vy;
        if (s.platform.oldVy < 0) p.y += s.platform.oldVy;
        p.preY += s.platform.oldVy;
    }
    p.hitH = p.hitV = -1;
    collidePlatform(s, i);
    if (p.life != Life::Ready) return;
    p.y = keepY;

    if (p.preY + fx(PH) < 0) {                         // above the arena
        setY(p, p.preY);
        p.vely = capFall(GRAVITY + p.vely);
        if (!p.onPlatform) { p.inair = true; p.fallthrough = false; }
        return;
    }
    if (p.preY + fx(PH) >= fx(WORLD_H)) {              // fell out: back in from the top
        setY(p, fx(-PH));
        p.oldY = fx(-PH - 1);
        p.fallthrough = p.onPlatform = false;
        return;
    }

    if (p.y + fx(PH) >= 0) {
        if (p.velx + platX > TINY || p.hitH == 3) moveSideways(s, i, 3);
        else if (p.velx + platX < -TINY || p.hitH == 1) moveSideways(s, i, 1);
        if (p.life != Life::Ready) return;
    }

    const int txl = wrapCol(p.ix), txr = wrapCol(p.ix + PW);
    int aligned, other;
    Fx otherX;
    if (p.ix + HALF_PW < txl * TILE + TILE + 1) { aligned = txl; other = txr; otherX = fx(txr * TILE - PW) - EDGE; }
    else { aligned = txr; other = txl; otherX = fx(txl * TILE + TILE) + EDGE; }

    const Fx up = p.onPlatform ? p.vely + platY - GRAVITY : p.vely;
    if (up < -TINY) moveUp(s, i, aligned, other, otherX);
    else moveDown(s, i, txl, txr);
    if (!p.onPlatform) p.fallthrough = false;
}

// --- Control ----------------------------------------------------------------

void jump(Sim& s, Player& p, int dir) {
    p.vely = (fxAbs(p.velx) > VELMOVING && dir != 0 && held(p, PAD_TURBO)) ? -VELTURBOJUMP : -VELJUMP;
    p.inair = true;
    p.onPlatform = false;
    s.events |= EV_JUMP;
}

// Down + jump on a one-way platform drops through it instead of jumping.
bool canDrop(const Player& p) {
    const int ty = (toInt(p.y + p.vely) + PH) / TILE;
    const int l = tileAt(wrapCol(p.ix), ty), r = tileAt(wrapCol(p.ix + PW), ty);
    return (l == 2 && r != 1) || (r == 2 && l != 1);
}

bool facingRight(const Player& p) {
    const bool l = held(p, PAD_LEFT), r = held(p, PAD_RIGHT);
    if (p.life == Life::Ready) {
        if (l && r && p.velx != 0) return p.velx > 0;
        if (l) return false;
        if (r) return true;
    }
    if ((p.pose & ~1) == POSE_SKID) return p.pose & 1;
    return !(p.pose & 1);
}

void updatePose(Player& p) {
    if (p.warping()) p.inair = false;
    if (p.life == Life::Spawning) { p.pose = POSE_JUMP | (p.pose & 1); return; }
    if (p.inair) { p.slideTimer = 0; p.pose = POSE_JUMP | (facingRight(p) ? 0 : 1); return; }
    const bool l = held(p, PAD_LEFT), r = held(p, PAD_RIGHT);
    if (p.velx != 0) {
        const int side = p.velx > 0 ? 0 : 1;
        const bool against = side == 0 ? (l && !r) : (r && !l);
        if (against && p.life == Life::Ready) {
            p.pose = POSE_SKID | side;
            if (++p.slideTimer > 3) p.slideTimer = 0;
            return;
        }
        if (p.runTimer <= 1) {
            p.pose = (p.pose == (POSE_STAND | side) ? POSE_RUN : POSE_STAND) | side;
            p.runTimer = 4;
        } else {
            --p.runTimer;
            if ((p.pose & 1) != side) p.pose = POSE_STAND | side;
        }
    } else p.pose = POSE_STAND | (l ? 1 : r ? 0 : (p.pose & 1));
}

void movePlayer(Sim& s, int i) {
    Player& p = s.p[i];
    switch (p.life) {
    case Life::Dead: return;
    case Life::Waiting: updateWaiting(s, p); return;
    case Life::Spawning: if (++p.spawnTimer >= SWIRL_TICKS) p.life = Life::Ready; break;
    case Life::EnterWarp: case Life::LeaveWarp: updateWarp(s, p); break;
    default: break;
    }
    if (p.life == Life::Ready) {
        if (p.shield) --p.shield;
        int dir = 0;
        if (held(p, PAD_RIGHT)) dir = 1;
        if (held(p, PAD_LEFT)) dir = -1;

        if (held(p, PAD_JUMP)) {
            if (!p.lockjump && !p.inair) {
                if (held(p, PAD_DOWN) && canDrop(p)) p.lockfall = p.fallthrough = true;
                else jump(s, p, dir);
                p.lockjump = true;
            }
        } else {
            p.lockjump = false;
            if (p.vely < -VELSTOPJUMP) p.vely = -VELSTOPJUMP;
        }
        if (held(p, PAD_DOWN)) {
            if (!p.lockfall && !p.inair) p.lockfall = p.fallthrough = true;
        } else p.lockfall = false;

        if (dir) {
            const Fx max = held(p, PAD_TURBO) ? VELTURBOMOVING : VELMOVING;
            p.velx += dir * VELMOVINGADD;
            if (p.velx * dir > max) p.velx = max * dir;
        } else {
            const Fx f = p.inair ? AIRFRICTION : FRICTION;
            p.velx = p.velx > f ? p.velx - f : p.velx < -f ? p.velx + f : 0;
        }
        p.oldX = p.x; p.oldY = p.y;
        collideMap(s, i);
    }
    if (p.life != Life::Waiting && p.life != Life::Dead) updatePose(p);
}

// --- Player against player (PlayerCollisions::handle_p2p) ---------------------

bool touching(const Player& a, const Player& b) {
    int ax = a.ix;
    if (a.ix + PW < b.ix) ax += WORLD_W; else if (b.ix + PW < a.ix) ax -= WORLD_W;
    return ax < b.ix + PW && ax + PW >= b.ix && a.iy <= b.iy + PH && a.iy + PH >= b.iy;
}

bool stomp(Sim& s, int by, int on) {
    Player& a = s.p[by];
    Player& b = s.p[on];
    if (b.shield || !(a.oldY + fx(PH) <= b.oldY && a.iy + PH >= b.iy)) return false;
    if (a.life == Life::Ready) {
        setY(a, fx(b.iy - PH));
        if (a.iy >= 0 && (solid(wrapCol(a.ix), a.iy / TILE) || solid(wrapCol(a.ix + PW), a.iy / TILE)))
            setY(a, fx(a.iy / TILE * TILE + TILE) + EDGE);
        a.onPlatform = false;
    }
    const bool kill = a.vely > fx(1);
    if (held(a, PAD_JUMP)) { a.lockjump = true; a.vely = -VELJUMP; } else a.vely = -VELJUMP / 2;
    if (kill && b.life == Life::Ready) loseLife(s, on, true);
    return true;
}

void keepOut(Player& p, bool leftSide) {               // checkleft / checkright
    if (p.y < 0) return;
    const int t = toInt(p.y) / TILE, b = (toInt(p.y) + PH) / TILE;
    const int tx = leftSide ? wrapCol(p.ix) : wrapCol(p.ix + PW);
    if (solid(tx, t) || solid(tx, b)) {
        setX(p, leftSide ? fx(tx * TILE + TILE) + EDGE : fx(tx * TILE - PW) - EDGE);
        wrapSides(p);
    }
}

void pushApart(Player& l, Player& r) {                 // l.ix < r.ix
    const bool across = l.ix + PW < 320 && r.ix > 320; // touching around the edge of the arena
    if (l.warping()) {
        setX(r, fx(across ? l.ix - PW + WORLD_W - 1 : l.ix + PW + 1));
        wrapSides(r); keepOut(r, across);
        return;
    }
    if (r.warping()) {
        setX(l, fx(across ? r.ix + PW - WORLD_W + 1 : r.ix - PW - 1));
        wrapSides(l); keepOut(l, !across);
        return;
    }
    if (across) {
        const int middle = l.ix + (r.ix - WORLD_W + PW - l.ix) / 2;
        setX(l, fx(middle + 1)); setX(r, fx(middle - PW - 1 + WORLD_W));
        wrapSides(l); wrapSides(r);
        keepOut(l, false); keepOut(r, true);
    } else {
        const int middle = r.ix + (l.ix + PW - r.ix) / 2;
        setX(l, fx(middle - PW - 1)); setX(r, fx(middle + 1));
        wrapSides(l); wrapSides(r);
        keepOut(l, true); keepOut(r, false);
    }
    Fx vl, vr;
    if (across) { vl = l.velx < 0 ? l.velx : -fx(1); vr = r.velx > 0 ? r.velx : fx(1); }
    else { vl = l.velx > 0 ? l.velx : fx(1); vr = r.velx < 0 ? r.velx : -fx(1); }
    if (l.life == Life::Ready) l.velx = capSide(vr + vr / 2);
    if (r.life == Life::Ready) r.velx = capSide(vl + vl / 2);
}

void collidePlayers(Sim& s) {
    Player& a = s.p[0];
    Player& b = s.p[1];
    if (!a.alive() || !b.alive() || !touching(a, b) || (a.warping() && b.warping())) return;
    if (stomp(s, 0, 1) || stomp(s, 1, 0)) return;
    if (a.shield || b.shield) return;                  // just spawned: walk through each other
    if (a.ix < b.ix) pushApart(a, b); else pushApart(b, a);
}

// --- Scenery ----------------------------------------------------------------

void movePlatform(Platform& pl) {
    pl.oldX = pl.x; pl.oldY = pl.y; pl.oldVx = pl.vx; pl.oldVy = pl.vy;
    pl.phase += PLATFORM_SPEED;
    platformAt(pl.phase, pl.x, pl.y);
    pl.vx = pl.x - pl.oldX; pl.vy = pl.y - pl.oldY;
}

constexpr int PLANT_HEIGHT = 48;
void updatePlant(Sim& s, Plant& h) {
    h.oldY = h.y;
    switch (h.state) {
    case 0: if (--h.timer <= 0) { h.timer = 0; h.state = 1; } break;
    case 1: h.height += 2; h.y -= 2; if (h.height >= PLANT_HEIGHT) h.state = 2; break;
    case 2: if (++h.timer > 60) { h.timer = 0; h.state = 3; } break;
    case 3:
        h.height -= 2; h.y += 2;
        if (h.height <= 0) { h.state = 0; h.timer = static_cast<int16_t>(PLANT_FREQ + s.random(PLANT_FREQ)); }
        break;
    }
    if (++h.anim >= 8) { h.anim = 0; h.frame ^= 1; }
}

void collidePlants(Sim& s) {
    for (int i = 0; i < 2; ++i)
        for (const Plant& h : s.plant) {
            const Player& p = s.p[i];
            if (p.life != Life::Ready || p.shield || h.state == 0) continue;
            if (p.ix < h.x + TILE && p.ix + PW >= h.x && p.iy < h.y + h.height && p.iy + PH >= h.y) loseLife(s, i, false);
        }
}
} // namespace

int tileAt(int tx, int ty) {
    return (tx < 0 || tx >= MAP_W || ty < 0 || ty >= MAP_H) ? 0 : LEVEL_TILES[ty][tx];
}

uint32_t Sim::random(uint32_t n) {
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return static_cast<uint32_t>((static_cast<uint64_t>(rng) * n) >> 32);
}

void Sim::init(const Setup& s) {
    *this = Sim{};
    rng = s.seed ? s.seed : 0x5EED1234u;
    for (int i = 0; i < 8; ++i) random(2);
    winner = -1;
    countdown = COUNTDOWN_TICKS;
    platform.phase = 0;
    platformAt(0, platform.x, platform.y);
    platform.oldX = platform.x; platform.oldY = platform.y;
    for (int i = 0; i < 2; ++i) {
        plant[i].x = PLANTS[i].x;
        plant[i].y = static_cast<int16_t>(PLANTS[i].y + TILE);
        plant[i].timer = static_cast<int16_t>(PLANT_FREQ + random(PLANT_FREQ));
        setX(p[i], fx(i ? 480 : 140)); setY(p[i], fx(200));
        setupNewPlayer(p[i]);
        p[i].respawn = 0;
        p[i].lives = s.lives;
        p[i].pose = static_cast<uint8_t>(POSE_JUMP | i);
    }
}

void Sim::step(uint16_t pad0, uint16_t pad1) {
    ++tick;
    events = 0;
    corpse[0].set = corpse[1].set = false;
    const uint16_t pads[2] = { pad0, pad1 };
    for (int i = 0; i < 2; ++i) { p[i].padOld = p[i].pad; p[i].pad = pads[i]; }

    const bool running = countdown == 0;
    if (!running) {
        if (countdown % 60 == 0) events |= EV_COUNT;
        if (--countdown == 0) events |= EV_GO;
    }
    if (running) collidePlayers(*this);
    movePlatform(platform);
    if (running) for (int i = 0; i < 2; ++i) movePlayer(*this, i);
    for (Plant& h : plant) updatePlant(*this, h);
    if (running) collidePlants(*this);
    for (uint8_t& w : warpLock) if (w) --w;
}

uint32_t Sim::digest() const {
    uint32_t h = 0x811C9DC5u;
    auto add = [&](uint32_t v) { h = (h ^ v) * 0x01000193u; h ^= h >> 15; };
    add(tick); add(rng); add(platform.phase); add(static_cast<uint32_t>(countdown)); add(over); add(static_cast<uint8_t>(winner));
    for (const Player& q : p) {
        add(q.x); add(q.y); add(q.velx); add(q.vely); add(q.oldX); add(q.oldY); add(q.pad);
        add(static_cast<uint32_t>(q.life) | q.lives << 8 | q.kills << 16 | q.pose << 24);
        add(q.shield | q.respawn << 8 | q.waitTimer << 16 | q.spawnTimer << 24);
        add(q.warpCount | static_cast<uint8_t>(q.warpExit) << 8 | q.runTimer << 16);
        add(q.inair | q.lockjump << 1 | q.lockfall << 2 | q.fallthrough << 3 | q.onPlatform << 4);
    }
    for (const Plant& q : plant) { add(static_cast<uint16_t>(q.y) | static_cast<uint32_t>(q.timer) << 16); add(q.state | q.frame << 8 | q.anim << 16); }
    add(warpLock[0] | warpLock[1] << 8);
    return h;
}
} // namespace smw
