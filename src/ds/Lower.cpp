// The lower screen: the menus (ui/Cells.h), the scores in a match, the wireless room, all to be
// touched too. 256 colours, drawn in memory and copied during the vertical blank.
#include "ds/Ds.hpp"
#include "smw/Camera.h"
#include "smw/GSGameplay.h"
#include "smw/GameState.h"
#include "GameMode.h"
#include "ui/Cells.h"
#include "GameValues.h"
#include "input.h"
#include "FileList.h"
#include "Score.h"
#include "player.h"
#include "plat/Pads.hpp"
#include <algorithm>
#include <stdio.h>
#include <string.h>

extern CGameValues game_values;
extern CScore* score[4];
extern short score_cnt;
extern std::vector<CPlayer*> players;
extern SkinList* skinlist;

namespace ds {
namespace {
// Colours of ui/lower.bin (tools/assets/pack.py): 0..127 the picture, 128..191 the icons, then these.
enum Colour : uint8_t { BLACK = 192, WHITE, GREY, NAVY, BLUE, YELLOW, GOLD, RED_DARK, GREEN_DARK, YELLOW_DARK, BLUE_DARK,
                        RED, GREEN, YELLOW_TEAM, BLUE_TEAM, SHADE, PORTRAITS = 208 };

alignas(32) uint8_t canvas[192][256];
std::vector<uint8_t> picture;                          // the background
int top = 192, bottom = -1;                            // lines to copy
int bg;
PrintConsole console;

struct Font { std::vector<uint8_t> data; int height = 0, count = 0; } small, large;
std::vector<uint8_t> icons;                            // where each group starts, then 16 x 16 pixels each

// What the pen can touch now: the pad's value (plat::Button), or keys on a message page.
struct Hit { int x, y, w, h; uint32_t value; };
std::vector<Hit> hits;
uint32_t held;                                         // the value under the pen since it went down
bool penDown;

void touch(int y0, int y1) { top = std::min(top, std::max(y0, 0)); bottom = std::max(bottom, std::min(y1, 191)); }
void fill(int x, int y, int w, int h, uint8_t c) {
    for (int r = y; r < y + h; ++r) memset(&canvas[r][x], c, w);
    touch(y, y + h - 1);
}
void restore(int x, int y, int w, int h) {             // the background again
    for (int r = y; r < y + h; ++r) memcpy(&canvas[r][x], &picture[512 + r * 256 + x], w);
    touch(y, y + h - 1);
}
void panel(int x, int y, int w, int h, uint8_t border, uint8_t inside) {
    for (int r = 0; r < h; ++r) {                      // every pixel once: this is most of what a page costs
        uint8_t* p = &canvas[y + r][x];
        const int in = std::min(r, h - 1 - r);
        if (in == 0) { memset(p + 1, BLACK, w - 2); continue; }
        p[0] = p[w - 1] = BLACK;
        if (in < 3) { memset(p + 1, border, w - 2); continue; }
        p[1] = p[2] = p[w - 3] = p[w - 2] = border;
        memset(p + 3, inside, w - 6);
    }
    touch(y, y + h - 1);
}

void loadFont(Font& f, const char* file) {             // height, letters, {offset, width} each, pixels
    f.data = plat::load(file);
    if (f.data.size() < 4) plat::fatal("The game's data is damaged.");
    f.height = f.data[0];
    f.count = f.data[1];
}
const uint8_t* letter(const Font& f, char c, int& width) {
    const int n = c - 33;
    if (n < 0 || n >= f.count) { width = n < 0 ? 6 : 1; return nullptr; }
    const uint8_t* e = &f.data[4 + n * 4];
    width = e[2];
    return &f.data[4 + f.count * 4 + (e[0] | e[1] << 8)];
}
int widthOf(const Font& f, const char* s) {
    int w = 0, x = 0;
    for (; *s; ++s) { letter(f, *s, w); x += w - 1; }     // neighbours share their outline
    return x + 1;
}
// The letters' own colours: 1 outline, 2..5 from light to dark. Cut off at `end`.
ITCM_CODE int text(const Font& f, int x, int y, const char* s, uint8_t light = WHITE, int end = 254) {
    const uint8_t map[6] = { 0, BLACK, light, light, static_cast<uint8_t>(light == WHITE ? GREY : GOLD), static_cast<uint8_t>(light == WHITE ? GREY : GOLD) };
    for (; *s; ++s) {
        int w;
        const uint8_t* p = letter(f, *s, w);
        if (x + w > end) break;
        if (p)
            for (int r = 0; r < f.height; ++r, p += w)
                for (int i = 0; i < w; ++i) if (p[i]) canvas[y + r][x + i] = map[p[i]];
        x += w - 1;
    }
    touch(y, y + f.height - 1);
    return x;
}
void centred(const Font& f, int middle, int y, const char* s, uint8_t light = WHITE) { text(f, std::max(2, middle - widthOf(f, s) / 2), y, s, light); }

void icon(int x, int y, int which) {
    const int at = reinterpret_cast<const uint16_t*>(icons.data())[which >> 8] + (which & 255);
    const uint8_t* p = &icons[16 + at * 256];
    if (16 + (at + 1) * 256 > static_cast<int>(icons.size())) return;
    for (int r = 0; r < 16; ++r)
        for (int i = 0; i < 16; ++i, ++p) if (*p) canvas[y + r][x + i] = *p;
    touch(y, y + 15);
}
void arrow(int x, int y, int direction, uint8_t c) {   // -1 left, 1 right, -2 up, 2 down; 7 x 13 or 13 x 7
    for (int k = 0; k < 7; ++k) {
        const int from = direction < 0 ? k : 6 - k;    // half the width at this step
        for (int i = -from; i <= from; ++i)
            if (direction == -1 || direction == 1) canvas[y + 6 + i][x + k] = c;
            else canvas[y + k][x + 6 + i] = c;
    }
    touch(y, y + 12);
}
void button(int x, int y, int w, int h, const char* label, bool selected, bool pressed) {
    panel(x, y, w, h, selected ? GOLD : BLUE_DARK, pressed ? BLUE : selected ? BLUE_DARK : NAVY);
    text(small, std::max(x + 4, x + (w - widthOf(small, label)) / 2), y + (h - 15) / 2, label, selected ? YELLOW : WHITE, x + w - 3);
}

// --- What is shown

enum class Page { None, Menu, Match, CloseMatch, Message } page = Page::None;
struct Panel { uint32_t shown; bool drawn; } panels[4];
char heading[48];
struct Message { std::string title, text; std::vector<MessageButton> buttons; int selected; Tone tone; } message;

// A character at its full size, 32 x 32.
void portrait(int slot, int skin, int colour, int x, int y) {
    if (skin < 0) return;
    uint16_t colours[16];
    alignas(4) uint8_t pixels[32 * 32];
    plat::read(plat::skinOffset(skin) + colour * 9 * 32, colours, sizeof colours);
    plat::read(plat::skinOffset(skin) + 36 * 32 + 64 * 26 / 2, pixels, sizeof pixels);
    const int base = PORTRAITS + slot * 12;            // 15 colours do not fit four times: the last ones share
    for (int c = 1; c <= 12; ++c) BG_PALETTE_SUB[base + c - 1] = colours[c];
    uint8_t map[16] = {};
    for (int c = 1; c < 16; ++c) {
        int best = 0, distance = 1 << 30;
        for (int k = 1; k <= 12; ++k) {
            const auto part = [&](int shift) { const int d = (colours[c] >> shift & 31) - (colours[k] >> shift & 31); return d * d; };
            const int d = part(0) + part(5) + part(10);
            if (d < distance) { distance = d; best = k; }
        }
        map[c] = base + best - 1;
    }
    for (int r = 0; r < 32; ++r)
        for (int i = 0; i < 32; ++i) {
            const uint8_t two = pixels[r * 32 + i / 2], c = i & 1 ? two >> 4 : two & 15;
            if (c) canvas[y + r][x + i] = map[c];
        }
    touch(y, y + 31);
}
void portraitOf(int player, int x, int y) {
    portrait(player, plat::skinNumber(skinlist->at(game_values.skinids[player]).path.string()), game_values.colorids[player], x, y);
}

// --- A match: a panel for each team; every frame at most one is brought up to date.

const CPlayer* playerOf(int id) {
    for (const CPlayer* p : players) if (p->getGlobalID() == id) return p;
    return nullptr;
}
// What a team's panel shows, as one number: that tells when to draw it again.
uint32_t stateOf(int t) {
    const CGameMode& mode = *game_values.gamemode;
    const CScore& s = *score[t];
    uint32_t now = s.score * 31 + 7;
    const auto add = [&](int v) { now = now * 1000003 + v; };
    for (int k = 0; k < std::min<int>(3, game_values.teamcounts[t]); ++k) {
        const int id = game_values.teamids[t][k];
        add(game_values.gamepowerups[id]);
        add(playerOf(id) != nullptr);
        add((GameplayState::instance().respawnSeconds(id) + 1) / 2);
        add(game_values.skinids[id] * 4 + game_values.colorids[id]);
    }
    for (const short v : s.subscore) add(v);
    add(mode.gameover && mode.winningteam == t);
    return now;
}
void member(int id, int x, int y, uint8_t behind) {    // the character, or the seconds until it is back
    const int wait = (GameplayState::instance().respawnSeconds(id) + 1) / 2;
    if (wait > 0 && !game_values.gamemode->gameover) {
        char line[8];
        snprintf(line, sizeof line, "%d", wait);
        text(large, x + 16 - widthOf(large, line) / 2, y + 3, line, WHITE);
        return;
    }
    portraitOf(id, x, y);
    if (!playerOf(id)) for (int r = y; r < y + 32; ++r) for (int i = r & 1; i < 32; i += 2) canvas[r][x + i] = behind;   // out
}
// Hearts, cards or coins, if the mode counts them.
bool extras(int t, int x, int y) {
    const CGameMode& mode = *game_values.gamemode;
    const CScore& s = *score[t];
    if (mode.gamemode == game_mode_health) {
        char line[24];
        icon(x, y, ICON_MODE + 17);
        snprintf(line, sizeof line, "%d%s of %d", s.subscore[0] / 2, s.subscore[0] & 1 ? ".5" : "", s.subscore[1] / 2);
        text(small, x + 19, y + 1, line);
    } else if (mode.gamemode == game_mode_collection) {
        for (int k = 0, v = s.subscore[1]; k < s.subscore[0] && k < 3; ++k, v >>= 2) icon(x + k * 19, y, ICON_CARD + (v & 3));
    } else if (mode.gamemode == game_mode_boxes_minigame) {
        for (int k = 0; k < 5; ++k) icon(x + k * 17, y, ICON_COIN + (k < s.subscore[0] ? 0 : 1));
    } else return false;
    return true;
}

// The closer view: the small map, the others beside it, this console's team below.
constexpr int MAP_W = 144, MAP_H = 108, MAP_X = 4, MAP_Y = 25;
int smallMap = -1;                                     // which one is loaded
std::vector<uint8_t> smallMapData;                     // 128 colours, pixels
const void* newColours;                                // for 0..127, in the vertical blank

void drawSmallMap() {
    static std::vector<MapMark> marks;
    marks.clear();
    mapMarks(marks);
    const uint8_t* pixels = &smallMapData[256];
    for (int y = 0; y < MAP_H; ++y) memcpy(&canvas[MAP_Y + y][MAP_X], pixels + y * MAP_W, MAP_W);
    for (const MapMark& m : marks) {
        if (m.color != -2) continue;                   // 7 x 7: they join into the platform's shape
        const int x = m.x * MAP_W / 640, y = m.y * MAP_H / 480, from = std::max(0, x - 3), to = std::min(MAP_W, x + 5);
        for (int r = std::max(0, y - 3); r < std::min(MAP_H, y + 4) && from < to; ++r) memset(&canvas[MAP_Y + r][MAP_X + from], GREY, to - from);
    }
    const int x0 = camera.iLeft * MAP_W / 640, y0 = camera.iTop * MAP_H / 480, x1 = x0 + Camera::WIDTH * MAP_W / 640, y1 = y0 + Camera::HEIGHT * MAP_H / 480;
    for (int x = x0; x < x1; ++x) canvas[MAP_Y + y0][MAP_X + x] = canvas[MAP_Y + y1 - 1][MAP_X + x] = WHITE;
    for (int y = y0; y < y1; ++y) canvas[MAP_Y + y][MAP_X + x0] = canvas[MAP_Y + y][MAP_X + x1 - 1] = WHITE;
    for (const MapMark& m : marks) {
        if (m.color == -2) continue;
        const int half = m.color < 0 ? 1 : 2, x = MAP_X + m.x * MAP_W / 640, y = MAP_Y + m.y * MAP_H / 480;
        for (int r = -half - 1; r <= half + 1; ++r)
            for (int i = -half - 1; i <= half + 1; ++i) {
                if (x + i < MAP_X || x + i >= MAP_X + MAP_W || y + r < MAP_Y || y + r >= MAP_Y + MAP_H) continue;
                const bool edge = std::abs(r) > half || std::abs(i) > half;
                canvas[y + r][x + i] = edge ? BLACK : m.color < 0 ? static_cast<uint8_t>(YELLOW) : static_cast<uint8_t>(RED + m.color);
            }
    }
    touch(MAP_Y, MAP_Y + MAP_H - 1);
}
void closeMatchPage(bool fresh) {
    static bool over;
    static int own;
    static uint32_t frames;
    const CGameMode& mode = *game_values.gamemode;
    char line[48];
    if (fresh || over != mode.gameover) {
        over = mode.gameover;
        if (fresh) {
            const int map = shownMap();
            if (map < 0) { page = Page::None; return; }
            if (map != smallMap) { smallMapData = unpack(plat::mapName(map), MINIMAP); smallMap = map; }
            newColours = smallMapData.data();
            fill(0, 0, 256, 192, NAVY);
            fill(MAP_X - 1, MAP_Y - 1, MAP_W + 2, MAP_H + 2, BLACK);
            for (Panel& p : panels) p.drawn = false;
            own = 0;
            for (int t = 0; t < score_cnt; ++t)
                for (int k = 0; k < game_values.teamcounts[t]; ++k)
                    if (game_values.teamids[t][k] == camera.Player()) own = t;
            if (mode.goal > 0) snprintf(line, sizeof line, "%s   %s: %d", mode.GetModeName().c_str(), mode.GetGoalName().c_str(), mode.goal);
            else snprintf(line, sizeof line, "%s", mode.GetModeName().c_str());
            centred(small, 128, 4, line, YELLOW);
        }
        hits.clear();
        fill(0, 172, 256, 20, NAVY);
        if (over) {
            button(68, 172, 120, 20, "Go On", true, false);
            hits.push_back({ 60, 168, 136, 24, plat::BTN_TOUCH_LEFT });
        } else {
            button(4, 172, 122, 20, "Pause", false, false);
            button(130, 172, 122, 20, "Leave", false, false);
            hits.push_back({ 0, 170, 127, 22, plat::BTN_TOUCH_LEFT });
            hits.push_back({ 129, 170, 127, 22, plat::BTN_TOUCH_RIGHT });
        }
    }
    if (++frames & 1) { drawSmallMap(); return; }
    int place = 0;                                     // beside the map
    for (int t = 0; t < score_cnt; ++t) {
        const int row = t == own ? 0 : place++;
        const uint32_t now = stateOf(t);
        Panel& p = panels[t];
        if (p.drawn && p.shown == now) continue;
        p = { now, true };
        const int count = std::min<int>(3, game_values.teamcounts[t]), colour = game_values.colorids[game_values.teamids[t][0]];
        const uint8_t inside = RED_DARK + colour, border = mode.gameover && mode.winningteam == t ? YELLOW : static_cast<uint8_t>(RED + colour);
        const int x = t == own ? 3 : 153, y = t == own ? 136 : 24 + row * 37, w = t == own ? 250 : 100;
        panel(x, y, w, 36, border, inside);
        const int step = t == own ? 34 : count > 1 ? 14 : 34;
        for (int k = count - 1; k >= 0; --k) member(game_values.teamids[t][k], x + 4 + k * step, y + 2, inside);
        snprintf(line, sizeof line, "%d", mode.gamemode == game_mode_boxes_minigame ? score[t]->subscore[0] : score[t]->score);
        const int left = x + w - 7 - widthOf(large, line);
        text(large, left, y + 5, line, YELLOW);
        int item = left - 4;
        for (int k = 0; k < count; ++k) {
            const int stored = game_values.gamepowerups[game_values.teamids[t][k]];
            if (stored < 0 || item - 19 < x + 6 + 34) continue;
            item -= 19;
            fill(item, y + 9, 18, 18, BLACK);
            icon(item + 1, y + 10, ICON_ITEM + stored);
        }
        if (t == own) {
            const int tx = x + 8 + count * 34;
            text(small, tx, y + 3, count == 1 ? skinlist->at(game_values.skinids[game_values.teamids[t][0]]).name.c_str() : "Your team", WHITE, item - 3);
            extras(t, tx, y + 18);
        }
        return;
    }
}

void matchPage(bool fresh) {
    static bool over;
    const CGameMode& mode = *game_values.gamemode;
    if (fresh || over != mode.gameover) {
        over = mode.gameover;
        if (fresh) {
            restore(0, 0, 256, 192);
            for (Panel& p : panels) p.drawn = false;
            heading[0] = 0;
        }
        hits.clear();
        restore(0, 172, 256, 20);
        if (over) {
            button(68, 172, 120, 20, "Go On", true, false);
            hits.push_back({ 60, 168, 136, 24, plat::BTN_TOUCH_LEFT });
        } else {
            button(4, 172, 122, 20, "Pause", false, false);
            button(130, 172, 122, 20, "Leave", false, false);
            hits.push_back({ 0, 170, 127, 22, plat::BTN_TOUCH_LEFT });
            hits.push_back({ 129, 170, 127, 22, plat::BTN_TOUCH_RIGHT });
        }
    }
    char line[48];
    if (mode.goal > 0) snprintf(line, sizeof line, "%s   %s: %d", mode.GetModeName().c_str(), mode.GetGoalName().c_str(), mode.goal);
    else snprintf(line, sizeof line, "%s", mode.GetModeName().c_str());
    if (strcmp(line, heading)) {
        strcpy(heading, line);
        restore(0, 0, 256, 22);
        centred(small, 128, 4, line, YELLOW);
        return;
    }
    for (int t = 0; t < score_cnt; ++t) {
        const CScore& s = *score[t];
        const int count = std::min<int>(3, game_values.teamcounts[t]), first = game_values.teamids[t][0];
        const uint32_t now = stateOf(t);
        const bool coins = mode.gamemode == game_mode_boxes_minigame;
        Panel& panel_ = panels[t];
        if (panel_.drawn && panel_.shown == now) continue;
        panel_ = { now, true };

        const int x = 4 + (t & 1) * 126, y = 23 + (t >> 1) * 74, colour = game_values.colorids[first];
        const bool winner = mode.gameover && mode.winningteam == t;
        panel(x, y, 122, 72, winner ? YELLOW : static_cast<uint8_t>(RED + colour), RED_DARK + colour);
        for (int k = 0; k < count; ++k) {
            member(game_values.teamids[t][k], x + 5 + k * (count > 2 ? 24 : 34), y + 5, RED_DARK + colour);
        }
        snprintf(line, sizeof line, "%d", coins ? s.subscore[0] : s.score);
        const Font& f = count > 2 ? small : large;
        text(f, x + 116 - widthOf(f, line), y + (count > 2 ? 38 : 9), line, YELLOW);
        // Below: the name, or what the mode counts; and the stored items
        const int left = x + 6, low = y + 53;
        const bool counted = extras(t, left, low - 1);
        int items = 0;
        for (int k = 0; k < count; ++k) {
            const int stored = game_values.gamepowerups[game_values.teamids[t][k]];
            if (stored < 0) continue;
            const int ix = x + 100 - items++ * 19;
            fill(ix - 1, y + 50, 18, 18, BLACK);
            icon(ix, y + 51, ICON_ITEM + stored);
        }
        if (!counted)
            text(small, left, low, count == 1 ? skinlist->at(game_values.skinids[first]).name.c_str() : "Team", WHITE, x + 117 - items * 19);
        return;
    }
}

// --- The menus

struct Shown { UI_Cell cell; int x, y, w, h; };
UI_Page current;
std::vector<Shown> shown;                              // the cells in view
size_t firstCell;                                      // of the first line in view
constexpr int LIST_TOP = 27, LIST_BOTTOM = 173;

int heightOf(UI_Cell::Kind k) {
    switch (k) {
    case UI_Cell::Info: case UI_Cell::Text: return 19;
    case UI_Cell::Small: return 16;
    case UI_Cell::Card: return 70;
    case UI_Cell::Item: return 36;
    default: return 24;
    }
}
bool same(const UI_Cell& a, const UI_Cell& b) {
    return a.kind == b.kind && a.selected == b.selected && a.on == b.on && a.left == b.left && a.right == b.right && a.icon == b.icon && a.level == b.level
        && a.label == b.label && a.value == b.value && a.owner == b.owner && a.player == b.player;
}

// A choice: "< value >" in the right half, the arrows always at the same place.
int valueStart(const Shown& s) {
    if (s.cell.level >= 0) return s.x + s.w - 106;
    return std::min(s.x + s.w - 112, s.x + s.w - 34 - widthOf(small, s.cell.value.c_str()));
}
void drawCell(const Shown& s, bool pressed) {
    const UI_Cell& c = s.cell;
    const int right = s.x + s.w;
    char number[8];
    switch (c.kind) {
    case UI_Cell::Button: case UI_Cell::Choice: case UI_Cell::Toggle: {
        panel(s.x, s.y, s.w, s.h - 1, c.selected ? GOLD : BLUE_DARK, pressed ? BLUE : c.selected ? BLUE_DARK : NAVY);
        const uint8_t light = c.selected ? YELLOW : WHITE;
        const int ty = s.y + 4;
        if (c.kind == UI_Cell::Button) {
            const int w = widthOf(small, c.label.c_str()) + (c.icon >= 0 ? 18 : 0);
            int x = std::max(s.x + 4, s.x + (s.w - w) / 2);
            if (c.icon >= 0) { icon(x, s.y + 3, c.icon); x += 18; }
            text(small, x, ty, c.label.c_str(), light, right - 3);
            return;
        }
        int x = s.x + 6;
        const int start = c.kind == UI_Cell::Toggle ? right - 34 : valueStart(s);
        const bool iconAtValue = c.icon >= ICON_MODE && c.icon < ICON_WORLD;
        if (c.icon >= 0 && !iconAtValue) { icon(x, s.y + 3, c.icon); x += 20; }
        text(small, x, ty, c.label.c_str(), light, start - 4);
        if (c.kind == UI_Cell::Toggle) { text(small, start, ty, c.on ? "On" : "Off", c.on ? GREEN : GREY, right - 3); return; }
        const uint8_t tip = c.selected ? GOLD : GREY;
        if (c.left) arrow(start, s.y + 5, -1, tip);
        if (c.right) arrow(right - 13, s.y + 5, 1, tip);
        if (c.level >= 0) {                            // a bar
            const int bx = start + 12, bw = 54, on = c.levels > 1 ? bw * c.level / (c.levels - 1) : 0;
            fill(bx, s.y + 7, bw + 2, 9, BLACK);
            if (on) fill(bx + 1, s.y + 8, on, 7, c.selected ? YELLOW : GREEN);
            snprintf(number, sizeof number, "%d", c.level);
            const char* v = c.value.empty() ? number : c.value.c_str();
            text(small, bx + bw + 15 - widthOf(small, v) / 2, ty, v, WHITE, right - 12);
            return;
        }
        const int room = right - 15 - (start + 10), w = widthOf(small, c.value.c_str()) + (iconAtValue ? 18 : 0);
        x = start + 10 + std::max(0, (room - w) / 2);
        if (iconAtValue) { icon(x, s.y + 3, c.icon); x += 18; }
        text(small, x, ty, c.value.c_str(), WHITE, right - 12);
        return;
    }
    case UI_Cell::Info: {
        restore(s.x, s.y, s.w, s.h);
        if (c.on) fill(s.x, s.y, s.w, s.h - 1, BLUE_DARK);
        int x = s.x + 6;
        if (c.icon >= 0) { icon(x, s.y + 1, c.icon); x += 20; }
        text(small, x, s.y + 2, c.label.c_str(), GOLD, right - 6);
        const int w = widthOf(small, c.value.c_str());
        text(small, std::max(x + widthOf(small, c.label.c_str()) + 6, right - 6 - w), s.y + 2, c.value.c_str(), WHITE, right - 3);
        return;
    }
    case UI_Cell::Text:
        restore(s.x, s.y, s.w, s.h);
        centred(small, s.x + s.w / 2, s.y + 2, c.label.c_str(), c.on ? YELLOW : WHITE);
        return;
    case UI_Cell::Small:
        restore(s.x, s.y, s.w, s.h);
        if (c.selected || pressed) fill(s.x, s.y, s.w, s.h, pressed ? BLUE : BLUE_DARK);
        if (c.on) fill(s.x + 4, s.y + 4, 8, 8, GREEN);
        text(small, s.x + 16, s.y, c.label.c_str(), c.selected ? YELLOW : WHITE, right - 4);
        return;
    case UI_Cell::Item:
        panel(s.x, s.y, s.w, s.h - 2, c.selected ? GOLD : BLUE_DARK, pressed ? BLUE : c.selected ? BLUE_DARK : NAVY);
        icon(s.x + 5, s.y + 9, c.icon);
        text(small, s.x + 24, s.y + 9, c.label.c_str(), c.selected ? YELLOW : WHITE, right - 3);
        return;
    case UI_Cell::Card: {
        const int colour = game_values.colorids[c.player];
        panel(s.x, s.y, s.w, s.h - 1, c.on ? YELLOW : static_cast<uint8_t>(RED + colour), RED_DARK + colour);
        if (game_values.randomskin[c.player]) text(large, s.x + 16, s.y + 9, "?", YELLOW);
        else portraitOf(c.player, s.x + 5, s.y + 5);
        icon(s.x + 41, s.y + 6, ICON_NUMBER + colour * 4 + c.player);
        text(small, s.x + 60, s.y + 6, c.owner.c_str(), YELLOW, right - 3);
        text(small, s.x + 41, s.y + 25, c.value.c_str(), c.on ? YELLOW : WHITE, right - 3);
        text(small, s.x + 6, s.y + 51, c.label.c_str(), WHITE, right - 3);
        return;
    }
    }
}
std::string hintFor(const UI_Page& p) {
    if (!p.hint.empty()) return p.hint;
    const char* back = p.back ? "     B  Back" : "";
    for (const UI_Cell& c : p.cells)
        if (c.selected) return std::string(c.kind != UI_Cell::Choice ? "A  Choose" : c.left || c.right ? "Left, Right  Change" : "A  Change") + back;
    return p.back ? "B  Back" : "";
}
uint16_t tapOf(size_t cell, unsigned action) { return plat::tap(cell, action); }

void menuPage(UI_Page& now, bool fresh) {
    // Lines, and which of them are in view: the selected one with its neighbours
    struct Line { size_t cell; int cells, height; };
    static std::vector<Line> lines;
    lines.clear();
    size_t selected = 0, first = 0;
    for (size_t i = 0; i < now.cells.size(); ++i) {
        if (now.cells[i].joined && !lines.empty()) ++lines.back().cells;
        else lines.push_back({ i, 1, heightOf(now.cells[i].kind) });
        if (now.cells[i].selected) selected = lines.size() - 1;
        if (lines.back().cell == firstCell) first = lines.size() - 1;
    }
    if (fresh) first = 0;
    const int room = LIST_BOTTOM - LIST_TOP;
    const auto height = [&](size_t a, size_t b) { int h = 0; for (; a <= b && a < lines.size(); ++a) h += lines[a].height; return h; };
    if (selected <= first) first = selected ? selected - 1 : 0;
    while (first < selected && height(first, std::min(selected + 1, lines.size() - 1)) > room) ++first;
    while (first > 0 && height(first - 1, lines.size() - 1) <= room) --first;
    size_t last = first;                               // one behind the last in view
    for (int h = 0; last < lines.size() && h + lines[last].height <= room; ++last) h += lines[last].height;
    const bool above = first > 0, below = last < lines.size();
    const int width = above || below ? 236 : 248;

    // The same picture as before, but for some cells?
    bool all = fresh || now.title != current.title || now.back != current.back || now.cells.size() != current.cells.size() || lines.empty() || lines[first].cell != firstCell;
    size_t n = 0;
    for (size_t l = first; l < last && !all; ++l)
        for (int k = 0; k < lines[l].cells; ++k, ++n)
            if (n >= shown.size() || shown[n].cell.kind != now.cells[lines[l].cell + k].kind || shown[n].cell.joined != now.cells[lines[l].cell + k].joined) { all = true; break; }
    if (!all && n != shown.size()) all = true;

    const std::string hint = now.notice.empty() ? hintFor(now) : now.notice;
    const uint8_t hintColour = now.notice.empty() ? 0 : now.alert ? RED_DARK : GREEN_DARK;
    static std::string hintShown;
    static uint8_t hintColourShown;
    static uint32_t heldShown;
    if (all) {
        firstCell = lines.empty() ? 0 : lines[first].cell;
        restore(0, 0, 256, 192);
        fill(0, 0, 256, 23, BLACK);
        fill(0, 0, 256, 22, NAVY);
        fill(0, 21, 256, 1, BLUE);
        centred(small, now.back ? 138 : 128, 3, now.title.c_str(), YELLOW);
        if (plat::linked)                        // linked: like the bars of a radio, on every page
            for (int k = 0; k < 4; ++k) { fill(234 + k * 5, 14 - k * 3, 4, 5 + k * 3, BLACK); fill(234 + k * 5, 14 - k * 3, 3, 4 + k * 3, GREEN); }
        hits.clear();
        if (now.back) {
            panel(2, 1, 34, 19, BLUE, BLUE_DARK);
            arrow(15, 4, -1, WHITE);
            hits.push_back({ 0, 0, 44, 24, tapOf(0, CPlayerInput::TAP_BACK) });
        }
        shown.clear();
        int y = LIST_TOP;
        for (size_t l = first; l < last; ++l) {
            const int cells = lines[l].cells;
            for (int k = 0; k < cells; ++k) {
                const size_t i = lines[l].cell + k;
                const int parts = now.cells[i].kind == UI_Cell::Card || now.cells[i].kind == UI_Cell::Item ? 2 : cells;
                const int x = 4 + width * k / parts, w = width * (k + 1) / parts + 4 - x - (k + 1 < parts ? 3 : 0);
                shown.push_back({ now.cells[i], x, y, w, lines[l].height });
            }
            y += lines[l].height;
        }
        if (above) {
            arrow(242, LIST_TOP + 6, -2, GOLD);
            hits.push_back({ 240, LIST_TOP, 16, 40, tapOf(lines[first > 4 ? first - 5 : 0].cell, CPlayerInput::TAP_FOCUS) });
        }
        if (below) {
            arrow(242, LIST_BOTTOM - 16, 2, GOLD);
            hits.push_back({ 240, LIST_BOTTOM - 40, 16, 40, tapOf(lines[std::min(last + 4, lines.size() - 1)].cell, CPlayerInput::TAP_FOCUS) });
        }
        hintShown.clear();
    }
    n = 0;
    std::erase_if(hits, [](const Hit& h) { return plat::isTap(h.value) && h.w > 44 - 0 && h.x < 240 && h.y >= LIST_TOP; });
    for (size_t l = first; l < last; ++l)
        for (int k = 0; k < lines[l].cells; ++k, ++n) {
            const size_t i = lines[l].cell + k;
            Shown& s = shown[n];
            const auto pressed = [&](uint32_t v) { return v && plat::isTap(v) && (plat::tapped(v) & 127) == i && plat::tapped(v) >> 7 <= CPlayerInput::TAP_RIGHT; };
            const bool changed = all || !same(s.cell, now.cells[i]) || pressed(held) != pressed(heldShown);
            s.cell = now.cells[i];
            if (changed) drawCell(s, pressed(held));
            if (s.cell.kind == UI_Cell::Info || s.cell.kind == UI_Cell::Text) continue;
            // the arrows of a choice first, then all of the cell
            if (s.cell.kind == UI_Cell::Choice) {
                const int start = valueStart(s);
                if (s.cell.right) hits.push_back({ s.x + s.w - 45, s.y, 45, s.h, tapOf(i, CPlayerInput::TAP_RIGHT) });
                if (s.cell.left) hits.push_back({ start - 6, s.y, 46, s.h, tapOf(i, CPlayerInput::TAP_LEFT) });
            }
            hits.push_back({ s.x, s.y, std::max(s.w, 45), s.h, tapOf(i, CPlayerInput::TAP_CELL) });
        }
    if (hint != hintShown || hintColour != hintColourShown || all) {
        hintShown = hint;
        hintColourShown = hintColour;
        if (hintColour) fill(0, 174, 256, 18, hintColour);
        else restore(0, 174, 256, 18);
        centred(small, 128, 175, hint.c_str(), WHITE);
    }
    heldShown = held;
    std::swap(current, now);
}

void messagePage() {
    restore(0, 0, 256, 192);
    panel(8, 8, 240, 176, BLUE, NAVY);
    if (message.tone != Tone::Plain) fill(11, 11, 234, 24, message.tone == Tone::Good ? GREEN_DARK : RED_DARK);
    centred(small, 128, 16, message.title.c_str(), message.tone == Tone::Plain ? YELLOW : WHITE);
    hits.clear();
    int y = 40;
    std::string line;
    for (size_t i = 0; i <= message.text.size(); ++i) {
        if (i == message.text.size() || message.text[i] == '\n') { centred(small, 128, y, line.c_str()); y += 18; line.clear(); }
        else line += message.text[i];
    }
    y = 176 - 30 * static_cast<int>(message.buttons.size());
    for (size_t i = 0; i < message.buttons.size(); ++i, y += 30) {
        button(28, y, 200, 26, message.buttons[i].label, static_cast<int>(i) == message.selected, false);
        hits.push_back({ 28, y, 200, 28, message.buttons[i].key });
    }
}
} // namespace

void initLower() {
    vramSetBankH(VRAM_H_SUB_BG);
    vramSetBankI(VRAM_I_SUB_BG_0x06208000);
    videoSetModeSub(MODE_5_2D);
    bg = bgInitSub(3, BgType_Bmp8, BgSize_B8_256x256, 0, 0);
    setBackdropColorSub(0);
}
void loadLower() {
    picture = plat::load("ui/lower.bin");
    icons = plat::load("ui/icons.bin");
    if (picture.size() != 512 + 256 * 192 || icons.size() < 16) plat::fatal("The game's data is damaged.");
    loadFont(small, "ui/small.fnt");
    loadFont(large, "ui/large.fnt");
    DC_FlushRange(picture.data(), 512);                 // DMA reads the memory, not the cache
    dmaCopyWords(3, picture.data(), BG_PALETTE_SUB, 512);
    lowerMessage("Super Mario War DS", "\n\nLoading...");
    lowerFrame();
    showLower();
}
void lowerMessage(const char* title, const char* words, std::initializer_list<MessageButton> buttons, int selected, Tone tone) {
    if (page == Page::CloseMatch) newColours = picture.data();
    message = { title, words, buttons, selected, tone };
    page = title[0] ? Page::Message : Page::None;
    held = 0;
    if (title[0]) messagePage();
}
void lowerWaiting(uint32_t frame) {
    if (page != Page::Message || frame % 16) return;
    for (int k = 0; k < 4; ++k) fill(102 + k * 14, 132, 10, 6, frame / 16 % 4 == static_cast<uint32_t>(k) ? YELLOW : BLUE_DARK);
}
uint32_t lowerTouch(bool down, int x, int y) {
    if (!down) { penDown = false; held = 0; return 0; }
    if (!penDown) {                                    // what the pen came down on counts until it is lifted
        penDown = true;
        for (const Hit& h : hits)
            if (x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h) { held = h.value; break; }
    }
    return page == Page::None ? 0 : held;
}
bool lowerHasMessage() { return page == Page::Message; }
void lowerFrame() {
    if (page == Page::Message) return;                 // until lowerMessage("", "")
    static UI_Page now;
    now.title.clear(); now.hint.clear(); now.cells.clear(); now.back = false;
    const Page kind = ui_page(now) ? Page::Menu : camera.fClose ? Page::CloseMatch : Page::Match;
    const bool fresh = kind != page || (kind == Page::CloseMatch && shownMap() != smallMap);
    if (page == Page::CloseMatch && kind != page) newColours = picture.data();
    page = kind;
    if (kind == Page::Match) matchPage(fresh);
    else if (kind == Page::CloseMatch) closeMatchPage(fresh);
    else menuPage(now, fresh);
}
void showLower() {
    if (newColours) {
        DC_FlushRange(newColours, 256);
        dmaCopyWords(3, newColours, BG_PALETTE_SUB, 256);
        newColours = nullptr;
    }
    if (bottom < top) return;
    DC_FlushRange(canvas[top], (bottom - top + 1) * 256);
    dmaCopyWords(3, canvas[top], bgGetGfxPtr(bg) + top * 128, (bottom - top + 1) * 256);
    top = 192; bottom = -1;
}
} // namespace ds

namespace plat {
[[noreturn]] void fatal(const char* message) {
    videoSetModeSub(MODE_0_2D);
    vramSetBankH(VRAM_H_SUB_BG);
    consoleInit(&ds::console, 1, BgType_Text4bpp, BgSize_T_256x256, 15, 0, false, true);
    setBrightness(2, 0);
    printf("\n Super Mario War DS\n\n%s\n", message);
    for (;;) threadWaitForVBlank();
}
}
