// Super Mario War DS: menus, match loop, wireless room.
#include "app/Ai.hpp"
#include "app/View.hpp"
#include "hw/Audio.hpp"
#include "hw/Video.hpp"
#include "net/Net.hpp"
#include "sim/Sim.hpp"
#include <nds.h>
#include <stdio.h>
#include <string.h>

using namespace smw;
using namespace smw::video;

namespace {
enum class Screen : uint8_t { Title, Menu, Help, Setup, Search, Room, Match, Result };
enum class Mode : uint8_t { Solo, Duel, Wireless };

// Read by tools/emu tests over gdb.
struct Probe { uint32_t screen, ticks, digest, frames, matches, winner, slowFrames, net, worstLines, worstTick; int32_t x[2], lives[2]; };

Screen screen = Screen::Title;
Mode mode = Mode::Solo;
Sim sim;
View view;
Ai ai;
int skin[2] = { 0, 1 };
int livesChoice = 1, levelChoice = 1;
constexpr int LIVES[4] = { 3, 5, 10, 20 };
constexpr const char* LEVELS[4] = { "Easy", "Normal", "Hard", "Expert" };
int cursor;                                            // selected row of the current list
bool paused, dirty;
int resultTimer;
bool ready;                                            // the guest's button in the room
uint32_t entropy = 0x1D872B41;

u32 down, repeat, heldKeys;
touchPosition touch;
bool tapped;

const char* playerName(int i) {
    if (mode == Mode::Solo) return i ? "Computer" : "You";
    if (mode == Mode::Duel) return i ? "Player 2" : "Player 1";
    return i == net::localPlayer() ? "You" : net::peerName();
}

uint16_t padSolo() {                                   // the whole console is one pad
    uint16_t p = 0;
    if (heldKeys & KEY_LEFT) p |= PAD_LEFT;
    if (heldKeys & KEY_RIGHT) p |= PAD_RIGHT;
    if (heldKeys & KEY_DOWN) p |= PAD_DOWN;
    if (heldKeys & (KEY_A | KEY_B)) p |= PAD_JUMP;
    if (heldKeys & (KEY_X | KEY_Y | KEY_L | KEY_R)) p |= PAD_TURBO;
    return p;
}
uint16_t padLeftHalf() {                               // two players on one console: a half each
    uint16_t p = 0;
    if (heldKeys & KEY_LEFT) p |= PAD_LEFT;
    if (heldKeys & KEY_RIGHT) p |= PAD_RIGHT;
    if (heldKeys & KEY_DOWN) p |= PAD_DOWN;
    if (heldKeys & KEY_UP) p |= PAD_JUMP;
    if (heldKeys & KEY_L) p |= PAD_TURBO;
    return p;
}
uint16_t padRightHalf() {
    uint16_t p = 0;
    if (heldKeys & KEY_Y) p |= PAD_LEFT;
    if (heldKeys & KEY_A) p |= PAD_RIGHT;
    if (heldKeys & KEY_B) p |= PAD_DOWN;
    if (heldKeys & KEY_X) p |= PAD_JUMP;
    if (heldKeys & KEY_R) p |= PAD_TURBO;
    return p;
}

// --- Lists on the lower screen -----------------------------------------------

struct Row { const char* label; const char* value; };  // value: changed with left/right
constexpr int ROW_H = 26;
int listTop, listCount;

void drawList(const char* title, const Row* rows, int n, const char* hint) {
    lower.clear();
    lower.centred(128, 4, title, GOLD, true);
    listCount = n;
    listTop = 34 + (5 - n) * ROW_H / 2;
    if (listTop > 48) listTop = 48;
    for (int i = 0; i < n; ++i) {
        const int y = listTop + i * ROW_H;
        const bool on = i == cursor;
        lower.panel(20, y, 216, ROW_H - 3, on ? UI_YELLOW : UI_BLUE, on ? UI_BLUE : UI_NAVY);
        const Scheme& c = on ? WHITE : SKY;
        if (rows[i].value) {
            lower.text(30, y + 4, rows[i].label, c);
            lower.centred(176, y + 4, rows[i].value, on ? GOLD : SKY);
            if (on) { lower.text(120, y + 4, "<", GOLD); lower.text(224, y + 4, ">", GOLD); }
        } else lower.centred(128, y + 4, rows[i].label, c);
    }
    lower.centred(128, 174, hint, GREY);
}

enum class Act : uint8_t { None, Left, Right, Choose, Back };
Act listInput() {                                      // moves the cursor; says what to do with its row
    if (down & (KEY_B | KEY_SELECT)) return Act::Back;
    const int before = cursor;
    if (repeat & KEY_DOWN) cursor = (cursor + 1) % listCount;
    if (repeat & KEY_UP) cursor = (cursor + listCount - 1) % listCount;
    if (tapped) {
        const int row = (touch.py - listTop) / ROW_H;
        if (touch.py >= listTop && row < listCount && touch.px >= 20 && touch.px < 236) {
            if (row != cursor) dirty = true;
            cursor = row;
            return touch.px < 146 && touch.px >= 110 ? Act::Left : touch.px >= 206 ? Act::Right : Act::Choose;
        }
    }
    if (cursor != before) { dirty = true; audio::play(SFX_KICK); }
    if (down & (KEY_A | KEY_START)) return Act::Choose;
    if (repeat & KEY_LEFT) return Act::Left;
    if (repeat & KEY_RIGHT) return Act::Right;
    return Act::None;
}

void go(Screen s) {
    screen = s;
    cursor = 0;
    dirty = true;
    ready = false;
    beginSprites();
    if (s < Screen::Match) audio::music(MUSIC_MENU);
}

void toMenuPictures() { upper.clear(); showMap(false); showTitle(); }

// --- Match ---------------------------------------------------------------------

void startMatch(const net::MatchSetup& m) {
    sim.init({ m.seed, m.options[0] });
    skin[0] = m.options[1] % SKIN_COUNT;
    skin[1] = m.options[2] % SKIN_COUNT;
    ai.init(m.seed ^ 0x9E3779B9u, static_cast<uint8_t>(levelChoice));
    loadSkins(skin[0], skin[1]);
    lower.clear();
    lower.centred(128, 174, mode == Mode::Wireless ? "START: leave" : "START: pause", GREY);
    showMap(true);
    showArena();
    view.begin(sim, mode == Mode::Duel ? View::BOTH : mode == Mode::Wireless && net::localPlayer() ? View::PLAYER2 : View::PLAYER1,
               playerName(0), playerName(1));
    audio::music(static_cast<SoundId>(MUSIC_BATTLE1 + m.seed % 4));
    paused = false;
    resultTimer = 0;
    screen = Screen::Match;
}

net::MatchSetup makeSetup() {
    net::MatchSetup m{};
    m.seed = entropy ^ frames * 0x9E3779B1u;
    m.options[0] = static_cast<uint8_t>(LIVES[livesChoice]);
    m.options[1] = static_cast<uint8_t>(skin[0]);
    m.options[2] = static_cast<uint8_t>(skin[1]);
    return m;
}

void leaveMatch(Screen to) {
    toMenuPictures();
    go(to);
}

void drawPause() {
    lower.fill(24, 72, 208, 100, UI_CLEAR);
    lower.panel(40, 80, 176, 84, UI_YELLOW, UI_NIGHT);
    lower.centred(128, 88, mode == Mode::Wireless ? "Leave the match?" : "Paused", GOLD);
    static const char* const rows[2][2] = { { "Continue", "End match" }, { "Keep playing", "Leave" } };
    for (int i = 0; i < 2; ++i) {
        lower.panel(56, 108 + i * 26, 144, 23, i == cursor ? UI_YELLOW : UI_BLUE, i == cursor ? UI_BLUE : UI_NAVY);
        lower.centred(128, 112 + i * 26, rows[mode == Mode::Wireless][i], i == cursor ? WHITE : SKY);
    }
}
void closePause() {
    paused = false;
    lower.fill(24, 72, 208, 100, UI_CLEAR);
}

void step(uint16_t a, uint16_t b) {
    sim.step(a, b);
    view.ticked(sim);
    if (sim.events & EV_GAMEOVER) audio::music(MUSIC_CLEAR, false);
}

void netFailed() {
    const net::State s = net::state();
    const char* why = s == net::State::Desync ? "Lost step with the other DS." : s == net::State::WrongVersion ? "The game versions differ."
                    : s == net::State::RadioError ? "Wireless could not start." : "The other player is gone.";
    net::stop();
    beginSprites();
    toMenuPictures();
    screen = Screen::Help;                             // the help screen doubles as a message box
    audio::music(MUSIC_MENU);
    lower.clear();
    lower.panel(12, 60, 232, 72, UI_YELLOW, UI_NIGHT);
    lower.centred(128, 74, why, WHITE);
    lower.centred(128, 104, "A: menu", GOLD);
    dirty = false;
}

void matchFrame() {
    const bool wireless = mode == Mode::Wireless;
    if (paused) {
        if (down & (KEY_UP | KEY_DOWN)) { cursor ^= 1; drawPause(); audio::play(SFX_KICK); }
        bool choose = down & KEY_A;
        if (tapped && touch.px >= 56 && touch.px < 200 && touch.py >= 108 && touch.py < 160) { cursor = (touch.py - 108) / 26; choose = true; }
        if (down & (KEY_START | KEY_B)) closePause();
        else if (choose) {
            if (cursor == 0) closePause();
            else {
                if (wireless) { net::stop(); mode = Mode::Solo; }
                leaveMatch(Screen::Menu);
                return;
            }
        }
    } else if ((down & KEY_START) && !sim.over) {
        paused = true;
        cursor = 0;
        drawPause();
        audio::play(SFX_PAUSE);
    }

    const bool steer = !paused && !sim.over;
    if (wireless) {
        uint16_t in[2];
        static int waiting;
        if (net::exchange(sim.tick, steer ? padSolo() : 0, in)) {
            waiting = 0;
            step(in[0], in[1]);
            net::report(sim.tick - 1, sim.digest());
        } else ++waiting;
        const net::State st = net::state();
        if (st == net::State::Linked) { leaveMatch(Screen::Room); return; }
        if (st != net::State::Playing) { netFailed(); return; }
        if (waiting > 20) view.message("", "Waiting for the other DS...");
        else if (sim.countdown == 0 && !sim.over && !view.saying()) view.message("");
    } else if (!paused) {
        if (mode == Mode::Solo) step(steer ? padSolo() : 0, ai.think(sim, 1));
        else step(steer ? padLeftHalf() : 0, steer ? padRightHalf() : 0);
        if (sim.countdown == 0 && !sim.over && !view.saying()) view.message("");
    }

    if (sim.over) {
        if (paused) closePause();
        char text[24];
        const char* who = playerName(sim.winner);
        snprintf(text, sizeof text, "%s %s!", who, strcmp(who, "You") ? "wins" : "win");
        view.message(text, resultTimer > 90 ? "Press A" : "");
        if (++resultTimer > 90 && ((down & (KEY_A | KEY_START)) || tapped)) {
            if (wireless) { net::endMatch(); leaveMatch(Screen::Room); }
            else leaveMatch(Screen::Result);
            return;
        }
    }
    beginSprites();
    view.draw(sim, !paused);
}

// --- Menus -----------------------------------------------------------------------

void changeSkin(int player, int by) {
    skin[player] = (skin[player] + by + SKIN_COUNT) % SKIN_COUNT;
    dirty = true;
    audio::play(SFX_COIN);
}
void titleFrame() {
    static bool lit;
    const bool on = !(frames & 32);
    if (dirty || on != lit) {
        lower.clear();
        lower.centred(128, 40, "Super Mario War", GOLD, true);
        lower.centred(128, 72, "for Nintendo DS", SKY);
        if (on) lower.centred(128, 118, "Press A or touch", WHITE);
        lit = on;
        dirty = false;
    }
    if ((down & (KEY_A | KEY_START)) || tapped) { entropy ^= frames * 2654435761u; audio::play(SFX_COIN); go(Screen::Menu); }
}

void menuFrame() {
    static const Row rows[5] = { { "1 Player", nullptr }, { "2 Players, one DS", nullptr }, { "Wireless: open a room", nullptr },
                                 { "Wireless: join a room", nullptr }, { "How to play", nullptr } };
    if (dirty) { drawList("Choose a game", rows, 5, "A: choose   B: back"); dirty = false; }
    const Act a = listInput();
    if (a == Act::Back) { go(Screen::Title); return; }
    if (a != Act::Choose && !(a != Act::None && tapped)) return;
    audio::play(SFX_COIN);
    switch (cursor) {
    case 0: mode = Mode::Solo; go(Screen::Setup); break;
    case 1: mode = Mode::Duel; go(Screen::Setup); break;
    case 2: case 3:
        mode = Mode::Wireless;
        lower.clear();
        lower.centred(128, 86, "Starting wireless...", WHITE);
        present();
        if (net::start(cursor == 2, BUILD_ID)) go(Screen::Search); else netFailed();
        break;
    default: go(Screen::Help); break;
    }
}

void helpFrame() {
    if (dirty) {
        lower.clear();
        lower.centred(128, 2, "How to play", GOLD, true);
        static const char* const lines[][2] = {
            { "Stomp the other player!", "" }, { "Move", "D-pad" }, { "Jump", "A or B" }, { "Run", "hold X, Y, L or R" },
            { "Down", "drop, enter a pipe" }, { "Two on one DS", "" }, { "Left", "D-pad, Up: jump" }, { "", "L: run" },
            { "Right", "Y B A, X: jump" }, { "", "R: run" } };
        int y = 26;
        for (auto& l : lines) {
            lower.text(12, y, l[0], *l[1] ? SKY : GOLD);
            lower.text(72, y, l[1], WHITE);
            y += 15;
        }
        lower.centred(128, 176, "A: back", GREY);
        dirty = false;
    }
    if ((down & (KEY_A | KEY_B | KEY_START | KEY_SELECT)) || tapped) { audio::play(SFX_COIN); go(Screen::Menu); }
}

void setupFrame() {
    const bool solo = mode == Mode::Solo;
    if (dirty) {
        char lives[8];
        snprintf(lives, sizeof lives, "%d", LIVES[livesChoice]);
        Row rows[5] = { { "Fight!", nullptr }, { solo ? "You" : "Player 1", SKIN_NAMES[skin[0]] },
                        { solo ? "Computer" : "Player 2", SKIN_NAMES[skin[1]] }, { "Lives", lives }, { "Level", LEVELS[levelChoice] } };
        drawList(solo ? "1 Player" : "2 Players", rows, solo ? 5 : 4, "< >: change   B: back");
        loadSkins(skin[0], skin[1]);
        dirty = false;
    }
    const Act a = listInput();
    if (a == Act::Back) { go(Screen::Menu); return; }
    if ((down & KEY_START) || (cursor == 0 && a != Act::None && a != Act::Back)) { audio::play(SFX_COIN); startMatch(makeSetup()); return; }
    if (a != Act::None) {
        const int by = a == Act::Left ? -1 : 1;
        if (cursor == 1 || cursor == 2) changeSkin(cursor - 1, by);
        else {
            int& v = cursor == 3 ? livesChoice : levelChoice;
            v = (v + by + 4) & 3;
            dirty = true;
            audio::play(SFX_COIN);
        }
    }
}

void drawMatchup() {                                   // upper screen: who fights whom
    if (screen != Screen::Setup && screen != Screen::Room) return;
    beginSprites();
    skinSprite(0, (frames >> 3) & 1, false, false, 88, 128, FRONT);
    skinSprite(1, (frames >> 3) & 1, true, false, 152, 128, FRONT);
}

void searchFrame() {
    net::poll();
    const net::State s = net::state();
    static uint32_t shown;
    if (dirty || frames - shown > 30) {
        shown = frames;
        lower.clear();
        lower.centred(128, 8, s == net::State::Hosting ? "Room open" : "Looking for a room", GOLD, true);
        lower.centred(128, 62, s == net::State::Hosting ? "On the other DS choose" : "On the other DS choose", WHITE);
        lower.centred(128, 80, s == net::State::Hosting ? "\"Wireless: join a room\"" : "\"Wireless: open a room\"", SKY);
        char dots[4] = "";
        for (unsigned i = 0; i < (frames >> 5 & 3); ++i) strcat(dots, ".");
        lower.text(116, 110, dots, GOLD, true);
        lower.centred(128, 174, "B: cancel", GREY);
        dirty = false;
    }
    if (s == net::State::Linked) { audio::play(SFX_ENTER); go(Screen::Room); return; }
    if (s != net::State::Hosting && s != net::State::Searching) { netFailed(); return; }
    if ((down & (KEY_B | KEY_SELECT)) || tapped) { net::stop(); go(Screen::Menu); }
}

void roomFrame() {
    static uint8_t peer[4];
    const int me = net::localPlayer(), other = me ^ 1;
    net::poll();
    const net::State s = net::state();
    net::MatchSetup m;
    if (net::matchStarted(m)) { ready = false; startMatch(m); return; }
    if (s != net::State::Linked) { ready = false; netFailed(); return; }

    uint8_t now[4];
    net::getPeerLobby(now);
    if (memcmp(now, peer, 4)) { memcpy(peer, now, 4); dirty = true; }
    const bool peerReady = peer[1] & 1;
    skin[other] = peer[0] % SKIN_COUNT;
    if (me == 1) livesChoice = peer[2] & 3;             // the host picks the lives

    if (dirty) {
        char lives[8], title[24], hint[40];
        snprintf(lives, sizeof lives, "%d", LIVES[livesChoice]);
        snprintf(title, sizeof title, "Room with %s", net::peerName());
        snprintf(hint, sizeof hint, "%s", me ? "The host starts the match" : peerReady ? "Player 2 is ready" : "Player 2 is choosing");
        const Row rows[4] = { { me == 0 ? (peerReady ? "Start the match" : "Waiting for player 2") : (ready ? "Ready! (waiting)" : "Ready"), nullptr },
                              { "You", SKIN_NAMES[skin[me]] }, { "Lives", lives }, { "Leave the room", nullptr } };
        drawList(title, rows, 4, hint);
        loadSkins(skin[0], skin[1]);
        dirty = false;
    }
    const Act a = listInput();
    if (a == Act::Back || (a != Act::None && cursor == 3)) { ready = false; net::stop(); go(Screen::Menu); return; }
    if (a != Act::None) {
        const int by = a == Act::Left ? -1 : 1;
        if (cursor == 0 && me == 1) { ready = !ready; dirty = true; audio::play(SFX_COIN); }
        if (cursor == 0 && me == 0 && peerReady) { audio::play(SFX_COIN); net::hostStart(makeSetup()); }
        if (cursor == 1) changeSkin(me, by);
        if (cursor == 2 && me == 0) { livesChoice = (livesChoice + by + 4) & 3; dirty = true; audio::play(SFX_COIN); }
    }
    const uint8_t mine[4] = { static_cast<uint8_t>(skin[me]), static_cast<uint8_t>(ready), static_cast<uint8_t>(livesChoice), 0 };
    net::setLocalLobby(mine);
}

void resultFrame() {
    static const Row rows[3] = { { "Play again", nullptr }, { "Change players", nullptr }, { "Main menu", nullptr } };
    if (dirty) {
        char title[24];
        const char* who = playerName(sim.winner);
        snprintf(title, sizeof title, "%s %s!", who, strcmp(who, "You") ? "wins" : "win");
        drawList(title, rows, 3, "A: choose");
        dirty = false;
    }
    const Act a = listInput();
    if (a == Act::Back) { go(Screen::Menu); return; }
    if (a == Act::None || (a != Act::Choose && !tapped)) return;
    audio::play(SFX_COIN);
    if (cursor == 0) startMatch(makeSetup()); else go(cursor == 1 ? Screen::Setup : Screen::Menu);
}
} // namespace

extern "C" { volatile Probe gProbe; }

int main() {
    video::init();
    audio::init();
    keysSetRepeat(20, 6);
    loadSkins(skin[0], skin[1]);
    go(Screen::Title);

    uint32_t last = frames;
    while (pmMainLoop()) {
        scanKeys();
        down = keysDown();
        repeat = keysDownRepeat();
        heldKeys = keysHeld();
        tapped = down & KEY_TOUCH;
        if (heldKeys & KEY_TOUCH) touchRead(&touch);
        entropy = entropy * 1664525u + 1013904223u + heldKeys;

        const Screen shown = screen;
        switch (screen) {
        case Screen::Title: titleFrame(); break;
        case Screen::Menu: menuFrame(); break;
        case Screen::Help: helpFrame(); break;
        case Screen::Setup: setupFrame(); break;
        case Screen::Search: searchFrame(); break;
        case Screen::Room: roomFrame(); break;
        case Screen::Match: matchFrame(); break;
        case Screen::Result: resultFrame(); break;
        }
        drawMatchup();

        gProbe.screen = static_cast<uint32_t>(screen);
        gProbe.ticks = sim.tick;
        gProbe.digest = sim.digest();
        gProbe.winner = static_cast<uint32_t>(sim.winner);
        for (int i = 0; i < 2; ++i) { gProbe.x[i] = sim.p[i].ix; gProbe.lives[i] = sim.p[i].lives; }
        gProbe.net = static_cast<uint32_t>(net::state());
        if (shown == Screen::Match && screen != Screen::Match) gProbe.matches = gProbe.matches + 1;
        // How far into the frame the work went, in screen lines of 263.
        const uint32_t lines = frames != last ? 263 : (REG_VCOUNT + 263 - 192) % 263;
        if (screen == Screen::Match && shown == screen && lines > gProbe.worstLines) { gProbe.worstLines = lines; gProbe.worstTick = sim.tick; }
        DC_FlushRange(const_cast<Probe*>(&gProbe), sizeof(Probe));     // the debugger reads RAM, not the cache
        present();
        const uint32_t n = frames;
        if (n - last > 1 && shown == Screen::Match && screen == shown) gProbe.slowFrames = gProbe.slowFrames + (n - last - 1);
        gProbe.frames = last = n;
    }
    return 0;
}
