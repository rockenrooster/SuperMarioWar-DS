// The wireless room, and the lockstep of the linked consoles.
//
// Once two consoles have found each other, both restart the game with the host's settings
// and one random seed. From then on a console only runs a frame when it has the buttons of
// both for it, so menus and matches stay the same on both. See docs/netcode/wireless.md.
#include "room/Room.hpp"
#include <string>
#include <vector>
#include "net/Net.hpp"
#include "plat/Link.hpp"
#include "plat/Pads.hpp"
#include "smw/main.h"
#include "ui/Cells.h"
#include <stdio.h>
#include <string.h>

#ifndef BUILD_ID
#define BUILD_ID 0
#endif

namespace room {
using namespace smw;
using namespace plat;                                  // the buttons
namespace {
enum class Step { Off, Choose, Host, Join, Settings, Playing, Ended, Connected } step = Step::Off;
bool choice;                                           // Choose: false open a room, true join
uint32_t tick;                                         // of the lockstep
uint32_t waiting;                                      // frames without the other console's buttons
bool waitShown;
uint32_t searching;                                    // frames in Host or Join
uint16_t lastPads[2], pressed[2];                      // of the lockstep: held, and new in the last tick
bool ready[2];                                         // Connected: "Go On" was chosen
uint32_t seed;
std::vector<uint8_t> mine;                             // this console's settings, for afterwards

// The host's settings travel as the first "buttons" of the lockstep: a length, then the
// bytes that differ from the original's settings, as place and value.
std::vector<uint16_t> outgoing, incoming;

std::string other() { return plat::otherName; }

void message() {
    const bool wrong = net::state() == net::State::WrongVersion;
    switch (step) {
    case Step::Choose:
        showMessage("Wireless Play", PHONE ? "Two phones on the same Wi-Fi,\nwith the same version of the game." : "Two consoles with the\nsame version of this game.", { { "Open a Room", BTN_L }, { "Join a Room", BTN_R }, { "Back", BTN_B } }, choice);
        break;
    case Step::Host:
        if (wrong) showMessage("Your room is open", "Somebody tried to join with\nanother version of this game.\nBoth need the same one.", { { "Back", BTN_B } }, 0, Tone::Bad);
        else showMessage("Your room is open", PHONE ? "Waiting for the other player.\nOn the other phone, choose\nWireless Play, Join a Room." : "Waiting for the other player.\nOn the other console, choose\nWireless Play, Join a Room.", { { "Back", BTN_B } });
        break;
    case Step::Join:
        if (wrong) showMessage("Join a Room", PHONE ? "The other phone has another\nversion of this game.\nBoth need the same one." : "The other console has another\nversion of this game.\nBoth need the same one.", { { "Back", BTN_B } }, 0, Tone::Bad);
        else if (searching < 600) showMessage("Join a Room", "\nLooking for a room...", { { "Back", BTN_B } });
        else showMessage("Join a Room", PHONE ? "No room found yet, still looking.\nAre both on the same Wi-Fi? There,\nchoose Wireless Play, Open a Room." : "No room found yet, still looking.\nOn the other console, choose\nWireless Play, Open a Room.", { { "Back", BTN_B } });
        break;
    case Step::Connected: {
        // Both have to see this: afterwards the main menu looks almost as before
        std::string text = net::localPlayer() == 0 ? other() + " joined your room.\n" : "You joined the room of " + other() + ".\n";
        for (int here = 1; here >= 0; --here)
            for (int k = 0; k < 4; ++k)
                if (ui_here(k) == here && (here || ui_who(k) == other())) { text += ui_who(k) + (here ? " are" : " is") + " Player " + std::to_string(k + 1) + ".\n"; break; }
        if (ready[net::localPlayer()]) showMessage("Connected!", (text + "Waiting for " + other() + "...").c_str(), { { "Leave the Room", BTN_B } }, 1, Tone::Good);
        else showMessage("Connected!", (text + "You both use the menus.").c_str(), { { "Go On", BTN_A }, { "Leave the Room", BTN_B } }, 0, Tone::Good);
        break;
    }
    case Step::Settings: showMessage("Connected!", ("\n" + other() + " is here.\nStarting together...").c_str(), {}, 0, Tone::Good); break;
    case Step::Ended: case Step::Playing: break;
    default: showMessage("", "");
    }
}
void go(Step s) { step = s; searching = 0; message(); }

// The upper screen would keep its picture from before: one frame of the new main menu. Linked
// consoles both do it, so they stay the same.
void showMenu() {
    plat::pads[0] = plat::pads[1] = 0;
    showFrame();
}

void end(const std::string& why, Tone tone = Tone::Bad) {
    showMessage("Room closed", why.c_str(), { { "Go On", BTN_A } }, 0, tone);
    showNow();                                         // the rest takes a moment
    net::stop();
    plat::consoles = 1;
    plat::linked = false;
    plat::thisConsole = 0;
    step = Step::Ended;
    game_reset(&mine, seed ^ clock());
    showMenu();
    game_chime(false);
}
// One of the two chose to leave: whose button was it?
void left() {
    const int me = net::localPlayer();
    if (pressed[me]) end("\nYou left the room.\nYour own settings are back.", Tone::Plain);
    else end("\n" + other() + " left the room.\nYour own settings are back.", Tone::Plain);
}

void linked() {
    strcpy(plat::otherName, net::peerName());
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
    waitShown = false;                                 // the last room may have ended with it
    plat::consoles = 2;
    plat::linked = true;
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
    go(Step::Settings);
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
    showMenu();
    game_chime(true);
    lastPads[0] = lastPads[1] = 0xFFFF;                // what is held now does not count
    ready[0] = ready[1] = false;
    go(Step::Connected);
    return true;
}
// Until both have gone on. Then the game starts, once no button is held: it would get it too.
void connectedTick(const uint16_t in[2]) {
    for (int k = 0; k < 2; ++k) {
        if (pressed[k] & plat::BTN_B) { left(); return; }
        if (!(pressed[k] & (plat::BTN_A | plat::BTN_START)) || ready[k]) continue;
        ready[k] = true;
        if (k == net::localPlayer()) message();
    }
    if (!ready[0] || !ready[1] || in[0] || in[1]) return;
    showMessage("", "");
    step = Step::Playing;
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
        if (down & (BTN_A | BTN_B | BTN_START)) pressed = true;
        if (!pressed || held) return false;            // let go first, or the menu gets the button too
        pressed = false;
        showMessage("", "");
        step = Step::Off;
        return false;
    }
    if (step == Step::Choose) {
        if (down & (BTN_UP | BTN_DOWN)) { choice = !choice; message(); }
        if (down & BTN_B) go(Step::Off);
        if (down & (BTN_L | BTN_R)) choice = down & BTN_R;   // the buttons on the screen
        if (down & (BTN_A | BTN_L | BTN_R)) {
            mine = game_settings();
            seed = clock() * 2654435761u;
            if (!net::start(!choice, BUILD_ID)) { step = Step::Ended; showMessage("Wireless", PHONE ? "\nThere is no network.\nTurn on Wi-Fi first." : "\nThe radio of this console\ndoes not start.", { { "Go On", BTN_A } }); }
            else go(choice ? Step::Join : Step::Host);
        }
        return false;
    }
    if (step == Step::Host || step == Step::Join) {
        static net::State shown;
        net::poll();
        if (net::state() != shown || ++searching == 600) { shown = net::state(); message(); }
        showWaiting(searching);
        if (net::state() == net::State::Linked || net::state() == net::State::Playing) linked();
        else if (net::state() == net::State::Lost) {
            net::stop();
            step = Step::Ended;
            showMessage("Wireless", "\nThe other player left before\nthe game could start.", { { "Go On", BTN_A } }, 0, Tone::Bad);
        }
        else if (down & BTN_B) { net::stop(); go(Step::Off); }
        return false;
    }

    // Settings, Playing
    if (plat::linkRequested()) {                       // "Leave the Room": both leave together
        left();
        return false;
    }
    uint16_t in[2];
    const uint16_t pad = step == Step::Settings
        ? (net::localPlayer() == 0 && tick < outgoing.size() ? outgoing[tick] : 0)
        : padOf(held, touched);
    if (!net::exchange(tick, pad, in)) {
        switch (net::state()) {
        case net::State::Lost: case net::State::Linked: case net::State::Hosting: case net::State::Searching:
            end("The connection to " + other() + "\nhas ended: switched off,\nleft, or too far away.\nYour own settings are back."); return false;
        case net::State::Desync: end("\nThe consoles got out of step.\nThis should not happen."); return false;
        default: break;
        }
        if (++waiting == 45 && step == Step::Playing) { waitShown = true; showMessage("Wireless", ("\nWaiting for " + other() + "...").c_str()); }
        if (waitShown) showWaiting(waiting);
        return false;
    }
    waiting = 0;
    if (waitShown) { waitShown = false; showMessage("", ""); }
    ++tick;
    for (int k = 0; k < 2; ++k) { pressed[k] = in[k] & ~lastPads[k]; lastPads[k] = in[k]; }
    if (step == Step::Connected) {
        const uint32_t now = tick - 1;
        if (ready[net::localPlayer()]) showWaiting(now);
        connectedTick(in);
        if (step != Step::Ended) net::report(now, 0);
        return false;
    }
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
} // namespace room
