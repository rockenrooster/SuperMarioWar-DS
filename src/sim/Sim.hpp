// The match simulation: a fixed-point port of upstream SuperMarioWar's
// "Classic" mode (src/smw/player.cpp, PlayerCollisions, PlayerWarpStatus,
// movingplatform.cpp, MO_PirhanaPlant.cpp, gamemodes/Classic.cpp) for two
// players on Mr. Island. World units are upstream's: 640x480, 32-pixel tiles.
//
// step() is a pure function of the state and both pads. The state is plain
// data: copy it to save it, hash it with digest() to compare two consoles.
#pragma once
#include "sim/Fixed.hpp"
#include <cstdint>

namespace smw {

enum Pad : uint16_t { PAD_LEFT = 1, PAD_RIGHT = 2, PAD_DOWN = 4, PAD_JUMP = 8, PAD_TURBO = 16, PAD_START = 32 };

constexpr int WORLD_W = 640, WORLD_H = 480, TILE = 32, MAP_W = 20, MAP_H = 15;
constexpr int PW = 22, PH = 25, HALF_PW = 11, HALF_PH = 12, PW_OFFSET = 5, PH_OFFSET = 4;

enum class Life : uint8_t { Waiting, Spawning, Dead, Ready, EnterWarp, LeaveWarp };
// Sprite frames, upstream PGFX_*; bit 0 set = facing left.
enum Pose : uint8_t { POSE_STAND = 0, POSE_RUN = 2, POSE_JUMP = 4, POSE_SKID = 6 };

// What happened in a tick, for sound and effects. Never read by the simulation.
enum Event : uint32_t {
    EV_JUMP = 1, EV_STOMP_KILL = 2, EV_DEATH = 4, EV_WARP = 8, EV_SPAWN = 16, EV_WARNING = 32,
    EV_GAMEOVER = 64, EV_COUNT = 128, EV_GO = 256,
};

struct Corpse { bool set; bool squished; int16_t x, y; };

struct Player {
    Fx x, y, velx, vely, oldX, oldY, preY;
    int16_t ix, iy;
    uint16_t pad, padOld;
    Life life;
    bool inair, lockjump, lockfall, fallthrough, onPlatform;
    int8_t hitH, hitV;                 // platform pushed us this tick (1 left, 3 right / 0 top, 2 below), -1 none
    uint8_t pose, runTimer, slideTimer;
    uint8_t lives, kills;
    uint8_t respawn, waitTimer, spawnTimer, shield;
    uint8_t warpCount;                 // ticks left in the pipe animation
    int8_t warpExit;                   // index of the pipe we entered or leave
    bool left() const { return pose & 1; }
    bool alive() const { return life >= Life::Ready; }
    bool warping() const { return life > Life::Ready; }
};

struct Plant { int16_t x, y, height, timer; uint8_t state, frame, anim; int16_t oldY; };

struct Platform { uint32_t phase; Fx x, y, vx, vy, oldX, oldY, oldVx, oldVy; };   // centre position

struct Setup { uint32_t seed; uint8_t lives; };

struct Sim {
    uint32_t tick, rng;
    Player p[2];
    Platform platform;
    Plant plant[2];
    uint8_t warpLock[2];
    int16_t countdown;                 // >0: players are held, the scenery already moves
    bool warned, over;
    int8_t winner;                     // -1 none

    uint32_t events;                   // this tick
    Corpse corpse[2];                  // set on the tick a player dies

    void init(const Setup& s);
    void step(uint16_t pad0, uint16_t pad1);
    uint32_t digest() const;
    uint32_t random(uint32_t n);       // 0..n-1
};

constexpr int COUNTDOWN_TICKS = 180;
constexpr int PLATFORM_W = 64, PLATFORM_H = 32;

int tileAt(int tx, int ty);            // 0 open, 1 solid, 2 solid on top; outside the map: open
}
