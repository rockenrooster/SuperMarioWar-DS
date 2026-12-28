// Everything around the game's picture: the menus as lists to touch (ui/Cells.h), the scores and
// the touch controls of a match, the messages of the wireless room.
//
// All of it is drawn anew every frame, and while drawing it notes what can be touched. Touches
// arrive on Android's thread, so both sides hold `lock`.
#include "android/Android.hpp"
#include "FileList.h"
#include "GameMode.h"
#include "GameValues.h"
#include "Score.h"
#include "input.h"
#include "player.h"
#include "room/Room.hpp"
#include "smw/GSGameplay.h"
#include "smw/main.h"
#include "ui/Cells.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>
#include <mutex>

extern CGameValues game_values;
extern CScore* score[4];
extern short score_cnt;
extern std::vector<CPlayer*> players;
extern SkinList* skinlist;

namespace droid {
namespace {
constexpr Colour BLACK = 0xFF000000, WHITE = 0xFFFFFFFF, GREY = 0xFFB0B8C8, NAVY = 0xFF182058, BLUE = 0xFF4890F0, YELLOW = 0xFFFFF060, GOLD = 0xFFE89820,
                 BLUE_DARK = 0xFF102880, GREEN = 0xFF48C848, GREEN_DARK = 0xFF106024, RED_DARK = 0xFF8C1818;
constexpr Colour TEAM[4] = { 0xFFF04038, 0xFF48C848, 0xFFF8D028, 0xFF4080F8 }, TEAM_DARK[4] = { 0xFF781010, 0xFF105818, 0xFF805808, 0xFF102880 };
constexpr Colour faded(Colour c, unsigned alpha) { return (c & 0xFFFFFF) | alpha << 24; }

std::mutex lock;
int pixelsW = 1, pixelsH = 1;
float unit = 3;                                        // pixels of a unit; a letter is 15 units high
float W = 1, H = 1;                                    // the window in units
Rect safe;                                             // without camera holes and rounded corners
bool controller;

// --- What can be touched
struct Hit {
    Rect at;
    uint32_t value;                                    // plat::Button, a tap, or a message's button
    bool repeats = false;                              // an arrow: at once, and again while it is held
    bool scrolls = false;                              // inside the list
};
std::vector<Hit> hits, drawing;                        // of the last frame; being collected
Rect listArea, walkArea;                               // where a drag scrolls; the menus' direction pad
float listHeight;                                      // of all its lines

struct Finger {
    int id;
    float x, y, startX, startY;
    uint32_t value = 0;                                // of the hit it came down on
    Rect hit;
    bool scrolling = false, repeats = false, steers = false, moved = false;
    int age = 0;                                       // ticks
};
std::vector<Finger> fingers;
constexpr int LIFTED = -1;
std::deque<uint32_t> waiting;                          // finished taps: each is held for some ticks
uint32_t current;
int currentTicks;
float scroll, speed;                                   // of the list
bool follow;                                           // bring the selected line into view

struct Message {
    std::string title, text;
    std::vector<room::MessageButton> buttons;
    int selected = 0;
    room::Tone tone = room::Tone::Plain;
    uint32_t frame = ~0u;                              // showWaiting
} message;

UI_Page page;
bool menu;                                             // a page is shown, else a match
bool inMatch;                                          // the match controls work

bool pressed(const Rect& r) {
    for (const Finger& f : fingers) if (!f.scrolling && f.value && f.hit.x == r.x && f.hit.y == r.y && f.hit.w == r.w && r.grown(12).has(f.x, f.y)) return true;
    return false;
}
void hit(const Rect& at, uint32_t value, bool repeats = false, bool scrolls = false) { drawing.push_back({ at, value, repeats, scrolls }); }

// --- Pieces
void panel(const Rect& r, Colour border, Colour inside) {
    fill(r, BLACK);
    fill(r.grown(-1), border);
    fill(r.grown(-3), inside);
}
void centred(Font f, const Rect& r, std::string_view s, Colour c, float size = 1) {
    const float w = textWidth(f, s, size), h = textHeight(f, size);
    text(f, r.x + std::max(2.f, (r.w - w) / 2), r.y + (r.h - h) / 2, s, c, size, r.x + r.w - 1);
}
void button(const Rect& r, std::string_view label, uint32_t value, bool selected = false, int picture = -1, bool scrolls = false) {
    const bool down = pressed(r);
    panel(r, down ? YELLOW : selected && controller ? GOLD : BLUE, down ? BLUE : selected && controller ? BLUE_DARK : NAVY);
    const float w = textWidth(Font::Small, label) + (picture >= 0 ? 24 : 0);
    float x = r.x + std::max(4.f, (r.w - w) / 2);
    if (picture >= 0) { icon(x, r.y + (r.h - 20) / 2, 20, picture); x += 24; }
    text(Font::Small, x, r.y + (r.h - 15) / 2, label, selected && controller ? YELLOW : WHITE, 1, r.x + r.w - 3);
    if (value) hit(r, value, false, scrolls);
}
void arrow(float x, float y, float size, int direction, Colour c) {   // its middle; -1 left, 1 right, -2 up, 2 down
    const int steps = std::max(3, static_cast<int>(size));
    for (int k = 0; k < steps; ++k) {
        const float half = size * static_cast<float>(direction < 0 ? k + 1 : steps - k) / static_cast<float>(steps), at = -size / 2 + size * static_cast<float>(k) / static_cast<float>(steps), thick = size / static_cast<float>(steps) + 0.2f;
        if (direction == -1 || direction == 1) fill({ x + at, y - half, thick, 2 * half }, c);
        else fill({ x - half, y + at, 2 * half, thick }, c);
    }
}

int skinOf(int player) { return plat::skinNumber(skinlist->at(game_values.skinids[player]).path.string()); }

// --- The menus

float heightOf(const UI_Cell& c) {
    switch (c.kind) {
    case UI_Cell::Info: case UI_Cell::Text: return 22;
    case UI_Cell::Small: return 34;
    case UI_Cell::Card: return 116;
    case UI_Cell::Item: return 44;
    default: return 42;
    }
}
uint32_t tapOf(size_t cell, unsigned action) { return plat::tap(static_cast<unsigned>(cell), action); }

void drawCell(const UI_Cell& c, size_t number, const Rect& whole) {
    const Rect r{ whole.x, whole.y, whole.w, whole.h - 3 };
    const float middle = r.y + (r.h - 15) / 2, right = r.x + r.w;
    const bool marked = c.selected && controller;
    switch (c.kind) {
    case UI_Cell::Button:
        button(r, c.label, tapOf(number, CPlayerInput::TAP_CELL), c.selected, c.icon, true);
        return;
    case UI_Cell::Toggle: {
        const bool down = pressed(r);
        panel(r, down ? YELLOW : marked ? GOLD : BLUE_DARK, down ? BLUE : NAVY);
        float x = r.x + 9;
        if (c.icon >= 0) { icon(x, r.y + (r.h - 20) / 2, 20, c.icon); x += 26; }
        const Rect track{ right - 58, r.y + (r.h - 20) / 2, 48, 20 };
        text(Font::Small, x, middle, c.label, WHITE, 1, track.x - 4);
        fill(track, BLACK);
        fill(track.grown(-1), c.on ? GREEN_DARK : 0xFF303848);
        fill({ c.on ? track.x + 28 : track.x + 2, track.y + 2, 18, 16 }, c.on ? GREEN : GREY);
        centred(Font::Small, { c.on ? track.x : track.x + 20, track.y, 28, 20 }, c.on ? "On" : "Off", WHITE);
        hit(r, tapOf(number, CPlayerInput::TAP_CELL), false, true);
        return;
    }
    case UI_Cell::Choice: {
        panel(r, marked ? GOLD : BLUE_DARK, NAVY);
        const bool pictured = c.icon >= ICON_MODE && c.icon < ICON_WORLD;
        const float value = std::min(right - 130, right - 88 - textWidth(Font::Small, c.value) - (pictured ? 24 : 0));
        const Rect less{ value, r.y, 40, r.h }, more{ right - 40, r.y, 40, r.h };
        const bool inFront = c.icon >= 0 && !pictured;
        float x = r.x + 9;
        if (inFront) { icon(x, r.y + (r.h - 20) / 2, 20, c.icon); x += 26; }
        hit(r, tapOf(number, CPlayerInput::TAP_CELL), false, true);
        if (pressed(r)) fill(r.grown(-3), BLUE);
        text(Font::Small, x, middle, c.label, GOLD, 1, less.x - 2);
        for (const auto& [side, there, direction, action] : { std::tuple{ less, c.left, -1, CPlayerInput::TAP_LEFT }, std::tuple{ more, c.right, 1, CPlayerInput::TAP_RIGHT } }) {
            if (!there) continue;
            const bool down = pressed(side);
            fill({ side.x + 4, side.y + 5, side.w - 8, side.h - 10 }, down ? YELLOW : BLUE_DARK);
            arrow(side.x + side.w / 2, side.y + side.h / 2, 11, direction, down ? BLACK : WHITE);
            hit(side, tapOf(number, action), true, true);
        }
        const Rect between{ less.x + less.w, r.y, more.x - less.x - less.w, r.h };
        if (c.level >= 0) {
            const Rect bar{ between.x + 2, r.y + 23, between.w - 4, 8 };
            centred(Font::Small, { between.x, r.y + 3, between.w, 18 }, c.value.empty() ? std::to_string(c.level) : c.value, WHITE);
            fill(bar, BLACK);
            if (c.levels > 1) fill({ bar.x + 1, bar.y + 1, (bar.w - 2) * static_cast<float>(c.level) / static_cast<float>(c.levels - 1), bar.h - 2 }, GREEN);
            return;
        }
        if (pictured) {
            const float w = textWidth(Font::Small, c.value) + 24;
            x = between.x + std::max(0.f, (between.w - w) / 2);
            icon(x, r.y + (r.h - 20) / 2, 20, c.icon);
            text(Font::Small, x + 24, middle, c.value, WHITE, 1, more.x + 4);
        } else centred(Font::Small, between, c.value, WHITE);
        return;
    }
    case UI_Cell::Info: {
        if (c.on) fill(r, BLUE_DARK);
        float x = r.x + 6;
        if (c.icon >= 0) { icon(x, r.y, 19, c.icon); x += 24; }
        text(Font::Small, x, middle, c.label, GOLD, 1, right - 6);
        const float w = textWidth(Font::Small, c.value);
        text(Font::Small, std::max(x + textWidth(Font::Small, c.label) + 8, right - 6 - w), middle, c.value, WHITE, 1, right - 2);
        return;
    }
    case UI_Cell::Text:
        centred(Font::Small, r, c.label, c.on ? YELLOW : WHITE);
        return;
    case UI_Cell::Small: {
        const bool down = pressed(r);
        fill(r, down ? BLUE : c.selected ? BLUE_DARK : faded(NAVY, 0xC0));
        if (c.on) { fill({ r.x + 7, r.y + 9, 14, 14 }, BLACK); fill({ r.x + 8, r.y + 10, 12, 12 }, GREEN); }
        text(Font::Small, r.x + 28, middle, c.label, c.selected ? YELLOW : WHITE, 1, right - 4);
        hit(r, tapOf(number, CPlayerInput::TAP_CELL), false, true);
        return;
    }
    case UI_Cell::Item: {
        const bool down = pressed(r);
        panel(r, down ? YELLOW : c.selected ? GOLD : BLUE_DARK, down ? BLUE : NAVY);
        icon(r.x + 7, r.y + (r.h - 28) / 2, 28, c.icon);
        text(Font::Small, r.x + 40, middle, c.label, WHITE, 1, right - 3);
        hit(r, tapOf(number, CPlayerInput::TAP_CELL), false, true);
        return;
    }
    case UI_Cell::Card: {
        const int colour = game_values.colorids[c.player];
        const bool mine = ui_here(c.player), chooses = mine && !c.on;
        panel(r, c.on ? YELLOW : TEAM[colour], TEAM_DARK[colour]);
        icon(r.x + 6, r.y + 6, 20, ICON_NUMBER + colour * 4 + c.player);
        text(Font::Small, r.x + 30, r.y + 8, !c.owner.empty() ? c.owner : c.value == "Computer" ? c.value : c.on ? "Ready!" : "", c.on ? YELLOW : WHITE, 1, right - 4);
        const Rect face{ r.x + r.w / 2 - 20, r.y + 24, 40, 40 };
        if (game_values.randomskin[c.player]) centred(Font::Large, face, "?", YELLOW);
        else character(face, skinOf(c.player), colour, 0);
        centred(Font::Small, { r.x + 4, r.y + 64, r.w - 8, 18 }, c.label, WHITE);
        if (chooses)
            for (const auto& [side, direction, action] : { std::tuple{ Rect{ r.x + 4, r.y + 28, 40, 36 }, -1, CPlayerInput::TAP_LEFT }, std::tuple{ Rect{ right - 44, r.y + 28, 40, 36 }, 1, CPlayerInput::TAP_RIGHT } }) {
                const bool down = pressed(side);
                fill(side, down ? YELLOW : 0x60000000);
                arrow(side.x + side.w / 2, side.y + side.h / 2, 11, direction, down ? BLACK : WHITE);
                hit(side, tapOf(number, action), true, true);
            }
        const float low = r.y + 83;
        if (chooses) {
            const float half = (r.w - 14) / 2;
            button({ r.x + 5, low, half, 26 }, "Team", tapOf(number, CPlayerInput::TAP_FOCUS), false, -1, true);
            button({ r.x + 9 + half, low, half, 26 }, "Ready", tapOf(number, CPlayerInput::TAP_CELL), false, -1, true);
        } else if (mine) button({ r.x + 5, low, r.w - 10, 26 }, "Change", tapOf(number, CPlayerInput::TAP_CELL), false, -1, true);
        else if (c.value != "Computer") centred(Font::Small, { r.x, low, r.w, 26 }, c.value, c.on ? YELLOW : WHITE);
        return;
    }
    }
}

// "A  Choose     B  Back": the buttons a hint speaks of, and what they do
struct Hinted { std::string key, does; };
std::vector<Hinted> hinted(const std::string& hint) {
    std::vector<Hinted> out;
    size_t at = 0;
    while (at < hint.size()) {
        size_t end = hint.find("   ", at);             // three spaces separate them
        if (end == std::string::npos) end = hint.size();
        std::string one = hint.substr(at, end - at);
        at = hint.find_first_not_of(' ', end);
        const size_t space = one.find("  "), colon = one.find(": "), split = std::min(space, colon);
        if (split != std::string::npos) out.push_back({ one.substr(0, split), one.substr(split + 2) });
        if (at == std::string::npos) break;
    }
    return out;
}

void walkPad(const Rect& area) {                       // up, down, left, right for the world map
    const float size = std::min(area.w, area.h), x = area.x + area.w / 2, y = area.y + area.h / 2, arm = size / 3;
    walkArea = area;
    const uint16_t held = [] { for (const Finger& f : fingers) if (f.steers) return static_cast<uint16_t>(f.value); return static_cast<uint16_t>(0); }();
    fill({ x - size / 2, y - arm / 2, size, arm }, faded(NAVY, 0xE0));
    fill({ x - arm / 2, y - size / 2, arm, size }, faded(NAVY, 0xE0));
    for (const auto& [dx, dy, direction, key] : { std::tuple{ -1.f, 0.f, -1, plat::BTN_LEFT }, std::tuple{ 1.f, 0.f, 1, plat::BTN_RIGHT }, std::tuple{ 0.f, -1.f, -2, plat::BTN_UP }, std::tuple{ 0.f, 1.f, 2, plat::BTN_DOWN } }) {
        if (held & key) fill({ x + dx * arm - arm / 2, y + dy * arm - arm / 2, arm, arm }, BLUE);
        arrow(x + dx * arm, y + dy * arm, arm * 0.36f, direction, held & key ? YELLOW : WHITE);
    }
}

void drawMenu(const Rect& area) {
    static std::string lastTitle;
    if (page.title != lastTitle) { lastTitle = page.title; scroll = speed = 0; follow = true; }
    fill({ area.x - 4, area.y, area.w + 8, area.h }, faded(BLACK, 0x90));

    // The title, with the way back
    const Rect head{ area.x - 4, area.y, area.w + 8, 38 };
    fill(head, NAVY);
    fill({ head.x, head.y + head.h - 2, head.w, 2 }, BLUE);
    float left = area.x + 4;
    if (page.back) {
        const Rect back{ area.x, area.y + 2, 54, 32 };
        const bool down = pressed(back);
        panel(back, down ? YELLOW : BLUE, down ? BLUE : BLUE_DARK);
        arrow(back.x + back.w / 2, back.y + back.h / 2, 13, -1, WHITE);
        hit({ back.x - 8, back.y - 8, back.w + 14, back.h + 12 }, tapOf(0, CPlayerInput::TAP_BACK));
        left = back.x + back.w + 4;
    }
    const float right = area.x + area.w - (plat::linked ? 26 : 4);
    if (plat::linked) for (int k = 0; k < 4; ++k) fill({ right + 4 + static_cast<float>(k) * 5, area.y + 21 - static_cast<float>(k) * 4, 4, 5 + static_cast<float>(k) * 4 }, GREEN);
    centred(Font::Small, { left, area.y, right - left, 36 }, page.title, YELLOW);

    // Below the list: what just happened, or the buttons that a touch would otherwise not reach
    float bottom = area.y + area.h;
    std::vector<Hinted> keys = hinted(page.hint);
    if (!page.notice.empty() || (keys.empty() && !page.hint.empty()) || controller) {
        const Rect line{ area.x - 4, bottom - 24, area.w + 8, 24 };
        if (!page.notice.empty()) fill(line, page.alert ? RED_DARK : GREEN_DARK);
        centred(Font::Small, line, !page.notice.empty() ? page.notice : !page.hint.empty() ? page.hint : page.back ? "A  Choose     B  Back" : "A  Choose", WHITE);
        bottom -= 26;
    }
    if (!controller) {
        std::erase_if(keys, [](const Hinted& k) { return !(k.key == "X" || (k.key == "A" && page.buttons)); });
        const float w = keys.empty() ? 0 : area.w / static_cast<float>(keys.size());
        for (size_t i = 0; i < keys.size(); ++i) {
            std::string does = keys[i].does;
            if (!does.empty() && does[0] >= 'a' && does[0] <= 'z') does[0] = static_cast<char>(does[0] - 32);
            button({ area.x + w * static_cast<float>(i) + 1, bottom - 40, w - 2, 38 }, does, keys[i].key == "X" ? plat::BTN_X : plat::BTN_A);
        }
        if (!keys.empty()) bottom -= 42;
        if (page.turns) {                              // pages, in both directions
            const float half = area.w / 2;
            for (const auto& [x, label, direction, action] : { std::tuple{ area.x, "Previous", -1, CPlayerInput::TAP_LEFT }, std::tuple{ area.x + half, "Next", 1, CPlayerInput::TAP_RIGHT } }) {
                const Rect r{ x + 1, bottom - 40, half - 2, 38 };
                button(r, label, 0);
                arrow(direction < 0 ? r.x + 16 : r.x + r.w - 16, r.y + r.h / 2, 11, direction, WHITE);
                hit(r, tapOf(0, action), true);
            }
            bottom -= 42;
        }
        if (page.walks) {
            const float size = std::min({ 170.f, area.w, bottom - area.y - 110 });
            bottom -= size + 4;
            walkPad({ area.x, bottom + 2, area.w, size });
        }
    }

    // The list
    listArea = { area.x, area.y + 40, area.w, bottom - area.y - 42 };
    struct Line { size_t cell; int cells; float at, height; };
    static std::vector<Line> lines;
    lines.clear();
    float at = 0, selectedAt = 0, selectedHeight = 0;
    for (size_t i = 0; i < page.cells.size(); ++i) {
        const UI_Cell& c = page.cells[i];
        if (c.joined && !lines.empty()) ++lines.back().cells;
        else { lines.push_back({ i, 1, at, heightOf(c) }); at += lines.back().height; }
        if (c.selected) { selectedAt = lines.back().at; selectedHeight = lines.back().height; }
    }
    listHeight = at;
    if (follow || controller) {
        if (selectedAt - 42 < scroll) scroll = selectedAt - 42;
        if (selectedAt + selectedHeight + 42 > scroll + listArea.h) scroll = selectedAt + selectedHeight + 42 - listArea.h;
        follow = false;
    }
    const float most = std::max(0.f, listHeight - listArea.h);
    scroll = std::clamp(scroll, 0.f, most);
    const size_t firstHit = drawing.size();
    clip(&listArea);
    for (const Line& l : lines) {
        const float y = listArea.y + l.at - scroll;
        if (y + l.height <= listArea.y || y >= listArea.y + listArea.h) continue;
        for (int k = 0; k < l.cells; ++k) {
            const UI_Cell& c = page.cells[l.cell + static_cast<size_t>(k)];
            const float parts = static_cast<float>(c.kind == UI_Cell::Card || c.kind == UI_Cell::Item ? 2 : l.cells), w = listArea.w - (most > 0 ? 6 : 0);
            drawCell(c, l.cell + static_cast<size_t>(k), { listArea.x + w * static_cast<float>(k) / parts, y, w / parts - (k + 1 < parts ? 3 : 0), l.height });
        }
    }
    clip(nullptr);
    // Lines that are cut off: the list ends at its area
    for (size_t i = firstHit; i < drawing.size(); ++i) {
        Rect& r = drawing[i].at;
        const float top = std::max(r.y, listArea.y), end = std::min(r.y + r.h, listArea.y + listArea.h);
        if (end - top < 8) r.w = 0;
    }
    if (most > 0) {
        const float h = std::max(20.f, listArea.h * listArea.h / listHeight);
        fill({ listArea.x + listArea.w - 4, listArea.y, 4, listArea.h }, faded(BLACK, 0x80));
        fill({ listArea.x + listArea.w - 4, listArea.y + (listArea.h - h) * scroll / most, 4, h }, GOLD);
    }
}

// --- A match

const CPlayer* playerOf(int id) {
    for (const CPlayer* p : players) if (p->getGlobalID() == id) return p;
    return nullptr;
}
// A team: its characters (or the seconds until they are back), the score, stored items, and what the mode counts.
void teamPanel(int t, const Rect& r) {
    const CGameMode& mode = *game_values.gamemode;
    const CScore& s = *score[t];
    const int count = std::min<int>(3, game_values.teamcounts[t]), colour = game_values.colorids[game_values.teamids[t][0]];
    panel(r, mode.gameover && mode.winningteam == t ? YELLOW : TEAM[colour], TEAM_DARK[colour]);
    const float size = std::min(32.f, r.h - 8), step = count > 1 ? std::min(size + 2, (r.w - 50 - size) / static_cast<float>(count - 1)) : 0;
    float itemX = r.x + 5 + size + step * static_cast<float>(count - 1) + 4;
    for (int k = count - 1; k >= 0; --k) {
        const int id = game_values.teamids[t][k], wait = (GameplayState::instance().respawnSeconds(id) + 1) / 2;
        const Rect face{ r.x + 5 + step * static_cast<float>(k), r.y + 4, size, size };
        if (wait > 0 && !mode.gameover) centred(Font::Large, face, std::to_string(wait), WHITE);
        else character(face, skinOf(id), game_values.colorids[id], 0, playerOf(id) ? 255 : 90);
    }
    const std::string points = std::to_string(mode.gamemode == game_mode_boxes_minigame ? s.subscore[0] : s.score);
    const float w = textWidth(Font::Large, points);
    text(Font::Large, r.x + r.w - 7 - w, r.y + 6, points, YELLOW);
    for (int k = 0; k < count; ++k) {
        const int stored = game_values.gamepowerups[game_values.teamids[t][k]];
        if (stored < 0 || itemX + 20 > r.x + r.w - 5) continue;
        const bool low = itemX + 20 > r.x + r.w - 10 - w;
        const float y = low ? r.y + r.h - 24 : r.y + 6;
        fill({ itemX, y, 20, 20 }, BLACK);
        icon(itemX + 1, y + 1, 18, ICON_ITEM + stored);
        itemX += 21;
    }
    if (r.h < 56) return;
    const float x = r.x + 6, y = r.y + r.h - 20;       // the low line
    if (mode.gamemode == game_mode_health) {
        char line[24];
        icon(x, y - 1, 16, ICON_MODE + 17);
        snprintf(line, sizeof line, "%d%s of %d", s.subscore[0] / 2, s.subscore[0] & 1 ? ".5" : "", s.subscore[1] / 2);
        text(Font::Small, x + 19, y, line, WHITE, 1, r.x + r.w - 3);
    } else if (mode.gamemode == game_mode_collection) {
        for (int k = 0, v = s.subscore[1]; k < s.subscore[0] && k < 3; ++k, v >>= 2) icon(x + static_cast<float>(k) * 19, y - 1, 16, ICON_CARD + (v & 3));
    } else if (mode.gamemode == game_mode_boxes_minigame) {
        for (int k = 0; k < 5; ++k) icon(x + static_cast<float>(k) * 17, y - 1, 16, ICON_COIN + (k < s.subscore[0] ? 0 : 1));
    } else text(Font::Small, x, y, count > 1 ? "Team" : plat::linked && game_values.playercontrol[game_values.teamids[t][0]] == 1 ? ui_who(game_values.teamids[t][0]) : skinlist->at(game_values.skinids[game_values.teamids[t][0]]).name, WHITE, 1, r.x + r.w - 4);
}

// The controls: a direction pad for the left thumb; jump, run and the stored item for the right one.
struct Round { float x, y, r; int key; const char* label; } rounds[3];
struct { float x, y, w, h; } steer;                    // the direction pad's middle and size

int keyBit(int key) {                                  // the button the game wants for it
    const int bits = game_values.inputConfiguration[0][0].inputGameControls[0].keys[key] & 0xFFF;
    return bits & -bits;
}
uint16_t steering(float x, float y) {
    const float dx = x - steer.x, dy = y - steer.y;
    if (dy > steer.h * 0.28f && dy > std::abs(dx)) return static_cast<uint16_t>(keyBit(3));
    return std::abs(dx) < 5 ? 0 : static_cast<uint16_t>(keyBit(dx < 0 ? 0 : 1));
}
bool leftThumb(const Finger& f) { return std::abs(f.startX - steer.x) < steer.w * 0.5f + 34 && std::abs(f.startY - steer.y) < steer.h * 0.5f + 34; }
uint16_t matchButtons() {
    uint16_t out = 0;
    for (const Finger& f : fingers) {
        if (f.value) out |= static_cast<uint16_t>(f.value);     // pause
        else if (leftThumb(f)) out |= steering(f.x, f.y);
        else {
            // Run and jump lie close together: a thumb between them presses both
            const Round* nearest = nullptr;
            float best = 1e9f;
            for (const Round& b : rounds) {
                const float d = std::hypot(f.x - b.x, f.y - b.y) - b.r;
                if (d < 7) out |= static_cast<uint16_t>(keyBit(b.key));
                if (d < best) { best = d; nearest = &b; }
            }
            if (best >= 7 && best < 34) out |= static_cast<uint16_t>(keyBit(nearest->key));
        }
    }
    return out;
}
void drawControls(const Rect& left, const Rect& right, unsigned alpha) {   // the lower corners
    const uint16_t held = matchButtons();
    const float w = std::min(150.f, left.w - 4);
    steer = { left.x + left.w / 2, left.y + left.h - 58, w, 104 };
    const float arm = w / 2 - 14, top = steer.y - 46;
    const Rect l{ steer.x - w / 2, top, arm + 12, 60 }, r{ steer.x + 2, top, arm + 12, 60 }, d{ steer.x - 38, top + 64, 76, 38 };
    for (const auto& [at, key, direction] : { std::tuple{ l, 0, -1 }, std::tuple{ r, 1, 1 }, std::tuple{ d, 3, 2 } }) {
        const bool down = held & keyBit(key);
        fill(at, faded(BLACK, alpha));
        fill(at.grown(-1), down ? faded(YELLOW, 0xE0) : faded(BLUE, alpha));
        fill(at.grown(-3), down ? faded(BLUE, 0xE0) : faded(NAVY, alpha));
        arrow(at.x + at.w / 2, at.y + at.h / 2, 15, direction, faded(WHITE, down ? 255 : std::min(255u, alpha + 60)));
    }
    const float x = right.x + right.w, y = right.y + right.h;
    rounds[0] = { x - 44, y - 48, 39, 2, "Jump" };
    rounds[1] = { x - 118, y - 40, 31, 4, "Run" };
    rounds[2] = { x - 98, y - 104, 24, 5, "Item" };
    for (const Round& b : rounds) {
        const bool down = held & keyBit(b.key);
        circle(b.x, b.y, b.r, down ? faded(YELLOW, 0xF0) : faded(b.key == 2 ? 0xFFD03830 : b.key == 4 ? 0xFF2F9E46 : 0xFFC08010, std::min(255u, alpha + 30)));
        circle(b.x, b.y, b.r - 3, down ? faded(BLUE, 0xF0) : faded(b.key == 2 ? 0xFF8C1818 : b.key == 4 ? 0xFF105818 : 0xFF705008, alpha));
        centred(Font::Small, { b.x - b.r, b.y - b.r, 2 * b.r, 2 * b.r }, b.label, faded(WHITE, std::min(255u, alpha + 80)));
    }
}

void background(const Rect& covered);
void arena(const Rect& r) { background(r); drawGame(r); }

void drawMatch() {
    const CGameMode& mode = *game_values.gamemode;
    std::string title = mode.GetModeName(), goal;
    if (mode.goal > 0) goal = mode.GetGoalName() + ": " + std::to_string(mode.goal);
    const auto pause = [&](const Rect& r) { button(r, mode.gameover ? "Go On" : "Pause", plat::BTN_TOUCH_LEFT); };
    if (W < H) {                                       // a narrow window beside another app: the picture, the scores, the controls
        const float h = std::min(W * 0.75f, H * 0.5f);
        arena({ (W - h * 4 / 3) / 2, safe.y, h * 4 / 3, h });
        float y = safe.y + h + 4;
        text(Font::Small, safe.x + 6, y + 10, title, YELLOW);
        text(Font::Small, safe.x + 14 + textWidth(Font::Small, title), y + 10, goal, WHITE, 1, safe.x + safe.w - 96);
        pause({ safe.x + safe.w - 92, y, 88, 36 });
        y += 40;
        const float w = (safe.w - 8) / 2;
        for (int t = 0; t < score_cnt; ++t) teamPanel(t, { safe.x + 3 + static_cast<float>(t & 1) * (w + 2), y + static_cast<float>(t >> 1) * 64, w, 62 });
        y += score_cnt > 2 ? 130 : 66;
        for (const UI_Cell& c : page.cells) { centred(Font::Small, { safe.x, y, safe.w, 18 }, c.label, WHITE); y += 18; }
        const Rect rest{ safe.x + 6, y, safe.w - 12, safe.y + safe.h - y - 14 };
        if (!controller) drawControls({ rest.x, rest.y, rest.w * 0.46f, rest.h }, rest, 0xC0);
    } else if (safe.w / H > 1.55f) {                   // a phone: the picture between two columns
        const float side = std::max(112.f, (safe.w - H * 4 / 3) / 2), w = safe.w - 2 * side, h = w * 0.75f;
        const Rect left{ safe.x, safe.y, side - 4, safe.h }, right{ safe.x + safe.w - side + 4, safe.y, side - 4, safe.h };
        arena({ safe.x + side, (H - h) / 2, w, h });
        centred(Font::Small, { left.x, left.y + 4, left.w, 18 }, title, YELLOW);
        centred(Font::Small, { left.x, left.y + 22, left.w, 18 }, goal, WHITE);
        pause({ right.x + 8, right.y + 5, right.w - 12, 36 });
        const float high = score_cnt > 2 ? 60 : 62;
        for (int t = 0; t < score_cnt; ++t) teamPanel(t, { (t & 1 ? right.x + 2 : left.x + 4), left.y + 46 + static_cast<float>(t >> 1) * (high + 3), side - 10, high });
        const float y = left.y + 46 + 2 * (high + 3);
        float line = (H - h) / 2 + 8;                  // what Toad says in a bonus house
        for (const UI_Cell& c : page.cells) {
            fill({ safe.x + side + 40, line, w - 80, 18 }, 0xA0000000);
            centred(Font::Small, { safe.x + side, line, w, 18 }, c.label, WHITE);
            line += 18;
        }
        if (!controller) drawControls({ left.x + 6, y, std::max(left.w, 150.f), safe.y + safe.h - y - 8 }, { right.x + right.w - 154, y, 150, safe.y + safe.h - y - 8 }, side > 140 ? 0xC0 : 0x90);
    } else {                                           // a tablet: a strip above, the controls over the picture
        const float strip = 46, h = std::min(safe.h - strip, safe.w * 0.75f), w = h * 4 / 3;
        arena({ safe.x + (safe.w - w) / 2, safe.y + strip, w, h });
        const float each = std::min(130.f, (safe.w - 190) / static_cast<float>(std::max<int>(1, score_cnt)));
        for (int t = 0; t < score_cnt; ++t) teamPanel(t, { safe.x + 4 + static_cast<float>(t) * (each + 2), safe.y + 2, each, 42 });
        pause({ safe.x + safe.w - 84, safe.y + 3, 80, 38 });
        const float middle = safe.x + 8 + static_cast<float>(score_cnt) * (each + 2);
        text(Font::Small, middle, safe.y + 6, title, YELLOW, 1, safe.x + safe.w - 88);
        text(Font::Small, middle, safe.y + 24, goal, WHITE, 1, safe.x + safe.w - 88);
        if (!controller) drawControls({ safe.x + 14, safe.y + safe.h - 160, 150, 146 }, { safe.x + safe.w - 170, safe.y + safe.h - 160, 156, 146 }, 0x70);
    }
}

void drawMessage() {
    const Rect all{ 0, 0, W, H };
    fill(all, 0xB0000000);
    int lines = 1;
    for (const char c : message.text) lines += c == '\n';
    const float buttonsH = static_cast<float>(message.buttons.size()) * 46, h = 44 + static_cast<float>(lines) * 20 + 26 + buttonsH + 8, w = std::min(330.f, safe.w - 12);
    const Rect r{ safe.x + (safe.w - w) / 2, safe.y + std::max(0.f, (safe.h - h) / 2), w, h };
    panel(r, BLUE, NAVY);
    if (message.tone != room::Tone::Plain) fill({ r.x + 3, r.y + 3, r.w - 6, 32 }, message.tone == room::Tone::Good ? GREEN_DARK : RED_DARK);
    centred(Font::Small, { r.x, r.y + 3, r.w, 32 }, message.title, message.tone == room::Tone::Plain ? YELLOW : WHITE);
    float y = r.y + 42;
    size_t from = 0;
    while (from <= message.text.size()) {
        const size_t end = std::min(message.text.find('\n', from), message.text.size());
        centred(Font::Small, { r.x + 6, y, r.w - 12, 18 }, std::string_view(message.text).substr(from, end - from), WHITE);
        y += 20;
        from = end + 1;
    }
    if (message.frame != ~0u)
        for (unsigned k = 0; k < 4; ++k) fill({ r.x + r.w / 2 - 27 + static_cast<float>(k) * 14, y + 6, 10, 8 }, message.frame / 16 % 4 == k ? YELLOW : BLUE_DARK);
    y = r.y + r.h - buttonsH - 6;
    for (size_t i = 0; i < message.buttons.size(); ++i, y += 46)
        button({ r.x + 16, y, r.w - 32, 42 }, message.buttons[i].label, message.buttons[i].key, static_cast<int>(i) == message.selected);
}

// The menu's picture, dark, around the game's picture: what that covers is not drawn.
void background(const Rect& covered) {
    static const plat::Image* im;
    if (!im) im = plat::image("gfx/packs/Classic/menu/menu_background.png");
    if (!im) return;
    const float scale = std::max(W / im->w, H / im->h);
    // In whole pixels of that picture, so that the strips fit together
    const int l = std::clamp(static_cast<int>(std::ceil(covered.x / scale)), 0, static_cast<int>(im->w)), r = std::clamp(static_cast<int>((covered.x + covered.w) / scale), l, static_cast<int>(im->w));
    const int t = std::clamp(static_cast<int>(std::ceil(covered.y / scale)), 0, static_cast<int>(im->h)), b = std::clamp(static_cast<int>((covered.y + covered.h) / scale), t, static_cast<int>(im->h));
    const auto strip = [&](int x0, int y0, int x1, int y1) {
        if (x1 <= x0 || y1 <= y0) return;
        const Rect part{ static_cast<float>(x0), static_cast<float>(y0), static_cast<float>(x1 - x0), static_cast<float>(y1 - y0) };
        shade(*im, part, { part.x * scale, part.y * scale, part.w * scale, part.h * scale }, 0xFF606060);
    };
    strip(0, 0, l, im->h);
    strip(r, 0, im->w, im->h);
    strip(l, 0, r, t);
    strip(l, b, r, im->h);
}
} // namespace

// --- The other side

void uiResize(int width, int height, float density, const float insets[4]) {
    std::lock_guard hold(lock);
    pixelsW = width; pixelsH = height;
    unit = std::max(1.f, std::round(density * 1.1f));
    // Small windows: the lists need 300 units beside or below the picture
    while (unit > 1 && (static_cast<float>(std::min(width, height)) / unit < 300 || static_cast<float>(std::max(width, height)) / unit < 560)) unit -= 1;
    W = static_cast<float>(width) / unit; H = static_cast<float>(height) / unit;
    safe = { insets[0] / unit, insets[1] / unit, W - (insets[0] + insets[2]) / unit, H - (insets[1] + insets[3]) / unit };
    follow = true;
    fingers.clear();
}
void uiTouch(int action, int id, float x, float y) {
    std::lock_guard hold(lock);
    x /= unit; y /= unit;
    if (action == 3) { fingers.clear(); return; }
    const auto at = std::find_if(fingers.begin(), fingers.end(), [&](const Finger& f) { return f.id == id; });
    if (action == 0) {
        controller = false;
        if (at != fingers.end()) fingers.erase(at);
        Finger f{ id, x, y, x, y };
        // The last one drawn lies on top; near misses count, but less than hits
        const Hit* best = nullptr;
        for (const float near : { 0.f, 6.f }) {
            for (const Hit& h : hits) if (h.at.w > 0 && h.at.grown(near).has(x, y) && (!h.scrolls || listArea.has(x, y))) best = &h;
            if (best) break;
        }
        if (best) { f.value = best->value; f.hit = best->at; f.repeats = best->repeats; }
        else if (menu && walkArea.w > 0 && walkArea.has(x, y)) f.steers = true;
        if (best && best->repeats && message.title.empty()) waiting.push_back(best->value);
        fingers.push_back(f);
        speed = 0;
        return;
    }
    if (at == fingers.end()) return;
    Finger& f = *at;
    if (action == 1) {
        if (menu && message.title.empty() && !f.steers && !f.scrolling && listHeight > listArea.h && listArea.has(f.startX, f.startY) && std::abs(y - f.startY) > 9) { f.scrolling = true; f.value = 0; }
        if (f.scrolling) { scroll -= y - f.y; speed = speed * 0.4f - (y - f.y) * 0.6f; }
        f.x = x; f.y = y;
        return;
    }
    // Lifted: a tap counts if it still is where it began
    const bool menuTap = (menu && !inMatch) || !message.title.empty();
    if (menuTap && f.value && !f.repeats && !f.steers && f.hit.grown(14).has(x, y)) waiting.push_back(f.value);
    if (inMatch && !f.age) f.id = LIFTED;              // so short that no tick has seen it: it still counts
    else fingers.erase(at);
}
void uiBack() {
    std::lock_guard hold(lock);
    if (!message.title.empty()) {
        for (const auto& b : message.buttons) if (b.key == plat::BTN_B || message.buttons.size() == 1) waiting.push_back(b.key);
    } else if (inMatch) waiting.push_back(plat::BTN_TOUCH_LEFT);
    else if (menu && (page.back || page.title.find("ause") != std::string::npos || page.title.ends_with('?'))) waiting.push_back(page.back ? tapOf(0, CPlayerInput::TAP_BACK) : static_cast<uint32_t>(plat::BTN_B));
}
void uiController(bool used) { std::lock_guard hold(lock); controller = used; }

bool uiHasMessage() { std::lock_guard hold(lock); return !message.title.empty(); }
uint32_t uiMessageKeys() { std::lock_guard hold(lock); return message.title.empty() || !currentTicks ? 0 : current; }

uint16_t uiPad() {
    std::lock_guard hold(lock);
    if (!message.title.empty()) return 0;
    if (currentTicks > 0 && current) return static_cast<uint16_t>(current);
    if (inMatch) return matchButtons();
    for (Finger& f : fingers) {
        if (!f.steers) continue;
        const float dx = f.x - walkArea.x - walkArea.w / 2, dy = f.y - walkArea.y - walkArea.h / 2;
        f.value = std::hypot(dx, dy) < 8 ? 0 : std::abs(dx) > std::abs(dy) ? (dx < 0 ? plat::BTN_LEFT : plat::BTN_RIGHT) : (dy < 0 ? plat::BTN_UP : plat::BTN_DOWN);
        return static_cast<uint16_t>(f.value);
    }
    return 0;
}
void uiTick() {
    UI_Page now;
    const bool shown = ui_page(now);
    std::lock_guard hold(lock);
    // The bonus house shows a page while one plays
    const bool playing = game_state() == static_cast<int>(AppState::Game) && !game_values.flags.pausegame && !game_values.flags.exitinggame;
    if (playing != inMatch || now.title != page.title) { fingers.clear(); if (!message.title.empty() || playing != inMatch) waiting.clear(); }
    page = std::move(now);
    menu = shown && !playing;
    inMatch = playing;
    // Taps one after the other: held for three ticks, then nothing for two
    if (currentTicks > 0) { if (--currentTicks <= 2) current = 0; }
    else if (!waiting.empty()) { current = waiting.front(); waiting.pop_front(); currentTicks = 5; }
    std::erase_if(fingers, [](const Finger& f) { return f.id == LIFTED && f.age > 1; });
    for (Finger& f : fingers) {
        ++f.age;
        if (f.repeats && f.age > 24 && f.age % 7 == 0 && waiting.empty() && f.hit.grown(14).has(f.x, f.y)) waiting.push_back(f.value);
    }
    const bool dragged = std::any_of(fingers.begin(), fingers.end(), [](const Finger& f) { return f.scrolling; });
    if (!dragged && std::abs(speed) > 0.2f) { scroll += speed; speed *= 0.93f; }
}
void uiDraw() {
    std::lock_guard hold(lock);
    showScreen(pixelsW, pixelsH, unit);
    drawing.clear();
    walkArea = {};
    if (menu) {
        Rect picture, list;
        if (W < H) {
            const float h = std::min(W * 0.75f, H * 0.42f);
            picture = { (W - h * 4 / 3) / 2, safe.y, h * 4 / 3, h };
            list = { safe.x + 6, safe.y + h + 4, safe.w - 12, safe.h - h - 8 };
        } else {
            const float w = std::clamp(safe.w * 0.41f, 296.f, 400.f), free = safe.w - w - 18, pw = std::min(free, safe.h * 4 / 3), ph = pw * 0.75f;
            picture = { safe.x + (free - pw) / 2, safe.y + (safe.h - ph) / 2, pw, ph };
            list = { safe.x + safe.w - w - 6, safe.y, w, safe.h };
        }
        background(picture);
        for (const Rect& edge : { Rect{ picture.x - 2, picture.y - 2, picture.w + 4, 2 }, Rect{ picture.x - 2, picture.y + picture.h, picture.w + 4, 2 }, Rect{ picture.x - 2, picture.y, 2, picture.h }, Rect{ picture.x + picture.w, picture.y, 2, picture.h } }) fill(edge, BLACK);
        drawGame(picture);
        drawMenu(list);
        // The map browser: its nine pictures can be touched too
        if (page.cells.size() <= 9 && !page.cells.empty() && page.cells[0].kind == UI_Cell::Small)
            for (size_t i = 0; i < page.cells.size(); ++i) {
                const float k = picture.w / 640;
                hit({ picture.x + (static_cast<float>(i % 3) * 200 + 30) * k, picture.y + (static_cast<float>(i / 3) * 150 + 20) * k, 180 * k, 140 * k }, tapOf(i, CPlayerInput::TAP_CELL));
            }
        // The title: anywhere
        if (std::none_of(page.cells.begin(), page.cells.end(), [](const UI_Cell& c) { return c.kind != UI_Cell::Text; }))
            drawing.insert(drawing.begin(), { { 0, 0, W, H }, tapOf(0, CPlayerInput::TAP_CELL) });
    } else drawMatch();
    if (!message.title.empty()) {
        drawing.clear();
        drawMessage();
    }
    flush();
    hits.swap(drawing);
}
void uiPlaces() {
    std::lock_guard hold(lock);
    const auto place = [](const std::string& name, float x, float y) { log("place %s %d %d", name.c_str(), static_cast<int>(x * unit), static_cast<int>(y * unit)); };
    for (const Hit& h : hits) {
        if (h.at.w <= 0) continue;
        const float x = h.at.x + h.at.w / 2, y = h.at.y + h.at.h / 2;
        if (!message.title.empty()) { place("m" + std::to_string(h.value), x, y); continue; }
        if (!plat::isTap(static_cast<uint16_t>(h.value))) { place(h.value == plat::BTN_X ? "X" : h.value == plat::BTN_A ? "A" : h.value == plat::BTN_B ? "B" : h.value == plat::BTN_TOUCH_LEFT ? "pause" : "other", x, y); continue; }
        const unsigned v = plat::tapped(static_cast<uint16_t>(h.value));
        place(std::string(1, "clrbf"[std::min(4u, v >> 7)]) + std::to_string(v & 127), h.scrolls && !h.repeats && h.at.w > 200 ? h.at.x + 60 : x, y);   // c0: cell 0, l and r: its arrows, b: back
    }
    if (!inMatch) return;
    place("left", steer.x - steer.w / 4, steer.y - 16);
    place("right", steer.x + steer.w / 4, steer.y - 16);
    place("down", steer.x, steer.y + 37);
    place("jump", rounds[0].x, rounds[0].y);
    place("run", rounds[1].x, rounds[1].y);
    place("item", rounds[2].x, rounds[2].y);
}
} // namespace droid

namespace room {
void showMessage(const char* title, const char* words, std::initializer_list<MessageButton> buttons, int selected, Tone tone) {
    std::lock_guard hold(droid::lock);
    droid::message = { title, words, buttons, selected, tone };
    droid::fingers.clear();
    droid::waiting.clear();
    droid::current = 0;                                // a tap that is still held was for what was there before
    droid::hits.clear();
}
void showWaiting(uint32_t frame) { std::lock_guard hold(droid::lock); droid::message.frame = frame; }
}
