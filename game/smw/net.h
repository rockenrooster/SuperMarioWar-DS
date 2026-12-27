// DS port: the original's internet play is gone. Wireless play runs the whole game
// in lockstep on every console (src/plat/Link.hpp), so no game code needs to know
// about it. This stand-in keeps the original's `if (netplay.active)` lines
// compiling; the compiler drops them.
#pragma once

#include "input.h"

struct Networking {
    struct Client {
        struct GameHost {
            template <class... T> void sendP2PCollisionEvent(T&&...) {}
            template <class... T> void prepareMapCollisionEvent(T&&...) {}
            void sendMapCollisionEvent() {}
            void sendPowerupStartByGH() {}
        } local_gamehost;
        void sendPowerupRequest() {}
        void sendLeaveGameMessage() {}
    } client;

    static constexpr bool active = false;
    static constexpr bool theHostIsMe = false;
    static constexpr bool allowMapCollisionEvent = false;
    static constexpr int remotePlayerNumber = 0;
    static constexpr bool player_disconnected[4] = {};
    CPlayerInput& netPlayerInput;
};

extern Networking netplay;
