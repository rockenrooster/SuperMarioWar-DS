// The wireless room, and the lockstep of the linked consoles.
//
// Once two consoles have found each other, both restart the game with the host's settings
// and one random seed. From then on a console only runs a frame when it has the buttons of
// both for it, so menus and matches stay the same on both. See docs/netcode/wireless.md.
#include "ds/Ds.hpp"
#include "net/Net.hpp"
#include "plat/Link.hpp"
#include "plat/Pads.hpp"
#include "smw/main.h"
#include <stdio.h>
#include <string.h>

#ifndef BUILD_ID
#define BUILD_ID 0
#endif

namespace ds {
using namespace smw;
namespace {
enum class Step { Off, Choose, Host, Join, Settings, Playing, Ended } step = Step::Off;
bool choice;                                           // Choose: false open a room, true join
uint32_t tick;                                         // of the lockstep
uint32_t waiting;                                      // frames without the other console's buttons
bool waitShown;
uint32_t seed;
std::vector<uint8_t> mine;                             // this console's settings, for afterwards

// The host's settings travel as the first "buttons" of the lockstep: a length, then the
// bytes that differ from the original's settings, as place and value.
std::vector<uint16_t> outgoing, incoming;

void message() {
    switch (step) {
    case Step::Choose:
        lowerMessage("Wireless Play", "Two consoles with the\nsame version of this game.", { { "Open a Room", KEY_L }, { "Join a Room", KEY_R }, { "Back", KEY_B } }, choice);
        break;
    case Step::Host: lowerMessage("Room open", "\nWaiting for the other\nplayer to join...", { { "Back", KEY_B } }); break;
    case Step::Join: lowerMessage("Join a room", net::state() == net::State::WrongVersion
        ? "\nThe other console has another\nversion of this game." : "\nLooking for a room...", { { "Back", KEY_B } }); break;
    case Step::Ended: break;
    default: lowerMessage("", "");
    }
}
void go(Step s) { step = s; message(); }

void end(const char* why) {
    net::stop();
    plat::consoles = 1;
    plat::thisConsole = 0;
    step = Step::Ended;
    lowerMessage("Wireless", why, { { "Go On", KEY_A } });
    game_reset(&mine, seed ^ blanks);
}

void linked() {
    // Both know each other. The host starts the "match": it lasts until one leaves.
    net::MatchSetup m;
    if (net::localPlayer() == 0) {
        m = {};
        m.seed = seed;
        net::hostStart(m);
    }
    if (!net::matchStarted(m)) return;
    seed = m.seed;
    tick = 0;
    waiting = 0;
    plat::consoles = 2;
    plat::thisConsole = net::localPlayer();
    outgoing.clear();
    incoming.clear();
    if (net::localPlayer() == 0) {
        const std::vector<uint8_t>& standard = game_originalSettings();
        for (size_t i = 0; i < mine.size() && i < standard.size(); ++i)
            if (mine[i] != standard[i] && outgoing.size() < 600) {
                outgoing.push_back(i);
                outgoing.push_back(mine[i]);
            }
        outgoing.insert(outgoing.begin(), outgoing.size() + 1);   // never 0: the first ticks are empty
    }
    lowerMessage("Wireless", "\nStarting...");
    step = Step::Settings;
}

// The first ticks carry the settings. True when all have arrived: the game may start.
bool settingsTick(const uint16_t in[2]) {
    if (tick <= net::INPUT_DELAY) return false;
    incoming.push_back(in[0]);
    if (incoming.size() < incoming[0]) return false;
    std::vector<uint8_t> settings = game_originalSettings();
    for (size_t i = 1; i + 1 < incoming.size(); i += 2)
        if (incoming[i] < settings.size()) settings[incoming[i]] = incoming[i + 1];
    game_reset(&settings, seed);
    lowerMessage("", "");
    step = Step::Playing;
    return true;
}
} // namespace

bool roomFrame(uint32_t down, uint32_t held, uint32_t touched) {
    if (step == Step::Off) {
        if (!plat::linkRequested()) return true;
        choice = false;
        go(Step::Choose);
        return false;
    }
    if (step == Step::Ended) {                         // the message stays until a button
        static bool pressed;
        if (down & (KEY_A | KEY_B | KEY_START)) pressed = true;
        if (!pressed || held) return false;            // let go first, or the menu gets the button too
        pressed = false;
        lowerMessage("", "");
        step = Step::Off;
        return false;
    }
    if (step == Step::Choose) {
        if (down & (KEY_UP | KEY_DOWN)) { choice = !choice; message(); }
        if (down & KEY_B) go(Step::Off);
        if (down & (KEY_L | KEY_R)) choice = down & KEY_R;   // the buttons on the screen
        if (down & (KEY_A | KEY_L | KEY_R)) {
            mine = game_settings();
            seed = blanks * 2654435761u ^ REG_VCOUNT;
            if (!net::start(!choice, BUILD_ID)) { step = Step::Ended; lowerMessage("Wireless", "\nThe radio of this console\ndoes not start.", { { "Go On", KEY_A } }); }
            else go(choice ? Step::Join : Step::Host);
        }
        return false;
    }
    if (step == Step::Host || step == Step::Join) {
        static net::State shown;
        net::poll();
        if (net::state() != shown) { shown = net::state(); message(); }
        if (net::state() == net::State::Linked || net::state() == net::State::Playing) linked();
        else if (net::state() == net::State::Lost) { net::stop(); go(Step::Choose); }
        else if (down & KEY_B) { net::stop(); go(Step::Off); }
        return false;
    }

    // Settings, Playing
    if (plat::linkRequested()) {                       // "Multiplayer" again: both leave together
        end("\nThe wireless game has ended.");
        return false;
    }
    uint16_t in[2];
    const uint16_t pad = step == Step::Settings
        ? (net::localPlayer() == 0 && tick < outgoing.size() ? outgoing[tick] : 0)
        : padOf(held, touched);
    if (!net::exchange(tick, pad, in)) {
        switch (net::state()) {
        case net::State::Lost: case net::State::Linked: case net::State::Hosting: case net::State::Searching:
            end("\nThe other player is gone."); return false;
        case net::State::Desync: end("\nThe consoles got out of step.\nThis should not happen."); return false;
        default: break;
        }
        if (++waiting == 45 && step == Step::Playing) { waitShown = true; lowerMessage("Wireless", "\nWaiting for the\nother console..."); }
        return false;
    }
    waiting = 0;
    if (waitShown) { waitShown = false; lowerMessage("", ""); }
    ++tick;
    if (step == Step::Settings) {
        if (settingsTick(in)) plat::pads[0] = plat::pads[1] = 0;
        net::report(tick - 1, 0);
        return false;
    }
    plat::pads[0] = in[0];
    plat::pads[1] = in[1];
    return true;
}
void roomTicked(uint32_t digest) {
    if (step == Step::Playing) net::report(tick - 1, digest);
}
uint32_t roomTick() { return step == Step::Playing ? tick : 0; }
int roomStep() { return static_cast<int>(step); }
} // namespace ds
