// The computer player: upstream's CPlayerAI::Think for a match without items
// (chase from above, run from below, avoid piranha plants).
#pragma once
#include "sim/Sim.hpp"
namespace smw {
struct Ai {
    uint32_t rng;
    uint16_t pad;
    uint8_t level;                                     // 0 easy .. 3 expert
    void init(uint32_t seed, uint8_t lvl) { rng = seed | 1; pad = 0; level = lvl; }
    uint16_t think(const Sim& s, int me);              // call once a tick, before Sim::step
};
}
