// Super Mario War DS: starts the console, then runs the original game's frames.
#include "ds/Ds.hpp"
#include "plat/Link.hpp"
#include "plat/Pads.hpp"
#include "plat/Sound.hpp"
#include "smw/main.h"
#include "net/Net.hpp"
#include <malloc.h>
#include <stdio.h>

extern "C" {
// Read and written by tools/emu over the debugger.
struct Probe {
    uint32_t magic, frames, ticks, digest;
    uint32_t state;                                    // AppState
    uint32_t work, worst, worstTick;                   // scanlines a tick took (263 a frame)
    uint32_t histogram[16];                            // ticks by work: 32 lines a step
    uint32_t quads, misses, heapUsed, heapFree;
    uint32_t linkTick, linkStep, linkStalls;           // wireless: see Room.cpp
    uint32_t noted;                                    // digest after that tick; 0: not there yet
};
alignas(32) volatile Probe gProbe;                     // whole cache lines: the debugger writes behind the cache
alignas(32) uint32_t gProbeEnd[8];
// Written by tests: 1 start a match, 2 clear the histogram, 3 back to the main menu; then mode,
// map, goal, control x 4, seed, tick to note. The first word goes back to 0 when it is done.
alignas(32) volatile int32_t gCommand[16];
alignas(32) volatile uint32_t gScript[264];                         // written by tests: place, length, then buttons << 16 | frames
alignas(32) uint32_t gTrace[1024];                                 // digest after every tick of a direct match
}

namespace {
// Scanlines since the last call's end of frame; counts whole frames too.
uint32_t lineClock() {
    const uint32_t b = ds::blanks, v = REG_VCOUNT;
    const uint32_t c = ds::blanks;
    const uint32_t line = v >= 192 ? v - 192 : v + 71;
    return (c != b ? c : b) * 263 + line;
}
// Buttons from a test instead of the player's. The last entry keeps the game standing still.
bool scripted, standing;
void readScript() {
    static uint32_t left;
    DC_InvalidateRange(const_cast<uint32_t*>(gScript), sizeof gScript);
    scripted = gScript[1] != 0;
    standing = false;
    if (!scripted) return;
    if (!left) {
        if (gScript[0] >= gScript[1]) { standing = true; return; }
        left = gScript[2 + gScript[0]] & 0xFFFF;
    }
    plat::pads[0] = gScript[2 + gScript[0]] >> 16;
    if (!--left) {
        gScript[0] = gScript[0] + 1;
        DC_FlushRange(const_cast<uint32_t*>(gScript), sizeof gScript);
    }
}
void runCommand() {
    DC_InvalidateRange(const_cast<int32_t*>(gCommand), sizeof gCommand);
    if (!gCommand[0]) return;
    if (gCommand[0] == 1) {
        DirectMatch m{};
        m.mode = gCommand[1]; m.map = gCommand[2]; m.goal = gCommand[3];
        for (int k = 0; k < 4; ++k) m.control[k] = gCommand[4 + k];
        m.seed = gCommand[8];
        game_direct(m);
    }
    if (gCommand[0] == 3) game_reset(nullptr, gCommand[8]);
    for (auto& h : gProbe.histogram) h = 0;
    gProbe.worst = gProbe.ticks = gProbe.noted = 0;
    DC_FlushRange(const_cast<Probe*>(&gProbe), sizeof(Probe));
    gCommand[0] = 0;
    DC_FlushRange(const_cast<int32_t*>(gCommand), sizeof gCommand);
}
}

uint16_t ds::padOf(uint32_t held, uint32_t touched) {
    const uint32_t buttons = held & 0xFFF;
    if (touched && !plat::isTap(touched)) return buttons | touched;      // pause, leave
    if (touched && !buttons) return touched;           // a cell: instead of the buttons
    return plat::isTap(buttons) ? buttons & ~plat::BTN_TAP : buttons;
}

int main() {
    defaultExceptionHandler();                         // a crash shows registers instead of a frozen picture
    ds::initVideo();
    ds::initLower();
    ds::initAudio();
    ds::openCard();
    ds::loadLower();
    gProbe.magic = 0x534D5744;
    game_start();
    plat::preloadSounds();
    ds::lowerMessage("", "");

    int behind = 0;
    while (pmMainLoop()) {
        scanKeys();
        uint32_t held = keysHeld(), down = keysDown();
        touchPosition at{};
        if (held & KEY_TOUCH) touchRead(&at);
        uint32_t touched = ds::lowerTouch(held & KEY_TOUCH, at.px, at.py);
        if (ds::lowerHasMessage()) {                   // its buttons are keys
            held |= touched;
            if (down & KEY_TOUCH) down |= touched;
            touched = 0;
        }
        plat::pads[0] = ds::padOf(held, touched);
        runCommand();
        readScript();
        if (standing) { ds::audioFrame(); ds::waitBlank(); continue; }
        if (scripted) plat::linkRequested();           // random test buttons may choose "Multiplayer" and "Exit"
        else if (!room::roomFrame(down, held, touched)) {        // the wireless room, or waiting for the other console
            behind = 0;
            gProbe.frames = ds::blanks;
            gProbe.linkStep = room::roomStep();
            DC_FlushRange(const_cast<Probe*>(&gProbe), sizeof(Probe));
            ds::audioFrame();
            ds::waitBlank();
            continue;
        }

        const uint32_t start = lineClock(), blank = ds::blanks;
        // Late by a frame: this tick runs without a picture, so that the game keeps its speed.
        ds::skipDrawing = behind > 0;
        game_frame();
        if (game_finished()) {                         // "Exit"
            if (!scripted) {
                ds::lowerMessage("Goodbye", "\nYou can switch\nthe console off.");
                ds::waitBlank();
                break;
            }
            game_continue();
        }
        room::roomTicked(game_digest());
        ds::lowerFrame();
        const uint32_t work = lineClock() - start;

        gProbe.work = work;
        gProbe.histogram[work / 32 < 15 ? work / 32 : 15] = gProbe.histogram[work / 32 < 15 ? work / 32 : 15] + 1;
        if (work > gProbe.worst) { gProbe.worst = work; gProbe.worstTick = gProbe.ticks; }
        gProbe.ticks = gProbe.ticks + 1;
        gProbe.frames = ds::blanks;
        gProbe.digest = game_digest();
        gProbe.state = game_state();
        gProbe.linkTick = room::roomTick();
        gProbe.linkStep = room::roomStep();
        gProbe.linkStalls = smw::net::stats().stalls;
        if (gProbe.linkTick) { gTrace[gProbe.linkTick & 1023] = gProbe.digest; DC_FlushRange(&gTrace[gProbe.linkTick & 1023], 4); }
        if (!gProbe.linkTick && gProbe.ticks <= 1024) gTrace[gProbe.ticks - 1] = gProbe.digest;
        if (gProbe.ticks == static_cast<uint32_t>(gCommand[9])) { DC_FlushRange(gTrace, sizeof gTrace); gProbe.noted = gProbe.digest; }
        gProbe.quads = ds::stats.quads;
        gProbe.misses = ds::stats.misses | ds::stats.leftOut << 16;
        ds::stats.quads = 0;
        if (gProbe.ticks % 64 == 1) {
            const struct mallinfo mi = mallinfo();
            gProbe.heapUsed = mi.uordblks;
            gProbe.heapFree = mi.fordblks;
        }
        DC_FlushRange(const_cast<Probe*>(&gProbe), sizeof(Probe));

        const uint32_t passed = ds::blanks - blank;
        behind = behind > 0 ? 0 : passed > 0 && passed < 4 ? 1 : 0;
        if (ds::skipDrawing && passed == 0) { ds::audioFrame(); continue; }   // caught up within the same frame
        plat::present();
    }
}

namespace plat {
static bool link;
void requestLink() { link = true; }
bool linkRequested() { const bool l = link; link = false; return l; }
}
