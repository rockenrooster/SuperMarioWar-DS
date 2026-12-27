// The lower screen: scores and names in a match, help in the menus, the wireless room.
// 256 colours, drawn in memory and copied during the vertical blank.
#include "ds/Ds.hpp"
#include "smw/GSGameplay.h"
#include "smw/GameState.h"
#include "GameMode.h"
#include "GameValues.h"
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
// Colours of ui/lower.bin (tools/assets/pack.py): 0..191 the picture, then these.
enum Colour : uint8_t { BLACK = 192, WHITE, GREY, NAVY, BLUE, YELLOW, GOLD, RED_DARK, GREEN_DARK, YELLOW_DARK, BLUE_DARK,
                        RED, GREEN, YELLOW_TEAM, BLUE_TEAM, SHADE, PORTRAITS = 208 };

alignas(32) uint8_t canvas[192][256];
std::vector<uint8_t> picture;                          // the background
int top = 192, bottom = -1;                            // lines to copy
int bg;
PrintConsole console;

struct Font { std::vector<uint8_t> data; int height = 0, count = 0; } small, large;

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
    fill(x + 1, y, w - 2, h, BLACK);
    fill(x, y + 1, w, h - 2, BLACK);
    fill(x + 1, y + 1, w - 2, h - 2, border);
    fill(x + 3, y + 3, w - 6, h - 6, inside);
}

void loadFont(Font& f, const char* file) {             // height, letters, {offset, width} each, pixels
    f.data = plat::load(file);
    if (f.data.size() < 4) plat::fatal("The game's data is damaged.");
    f.height = f.data[0];
    f.count = f.data[1];
}
const uint8_t* letter(const Font& f, char c, int& width) {
    const int n = c - 33;
    if (n < 0 || n >= f.count) { width = n < 0 ? f.data[3] : 0; return nullptr; }
    const uint8_t* e = &f.data[4 + n * 4];
    width = e[2];
    return &f.data[4 + f.count * 4 + (e[0] | e[1] << 8)];
}
int widthOf(const Font& f, const char* s) {
    int w = 0, x = 0;
    for (; *s; ++s) { letter(f, *s, w); x += w; }
    return x;
}
// The letters' own colours: 1 outline, 2..5 from light to dark. Cut off at `end`.
int text(const Font& f, int x, int y, const char* s, uint8_t light = WHITE, int end = 254) {
    const uint8_t map[6] = { 0, BLACK, light, light, static_cast<uint8_t>(light == WHITE ? GREY : GOLD), static_cast<uint8_t>(light == WHITE ? GREY : GOLD) };
    for (; *s; ++s) {
        int w;
        const uint8_t* p = letter(f, *s, w);
        if (x + w > end) break;
        if (p)
            for (int r = 0; r < f.height; ++r, p += w)
                for (int i = 0; i < w; ++i) if (p[i]) canvas[y + r][x + i] = map[p[i]];
        x += w;
    }
    touch(y, y + f.height - 1);
    return x;
}
void centred(const Font& f, int middle, int y, const char* s, uint8_t light = WHITE) { text(f, std::max(2, middle - widthOf(f, s) / 2), y, s, light); }

// --- What is shown

enum class Page { None, Menu, TeamSelect, Match, Message } page = Page::None;
struct Panel { int score, skin, state, x, y; bool drawn; } panels[4];
char heading[48];
std::string messageTitle, messageText;

void portrait(int player, int x, int y) {              // the player's character, twice its size
    const CPlayer* p = nullptr;
    for (const CPlayer* q : players) if (q->getGlobalID() == player) p = q;
    if (!p) return;
    const int skin = plat::skinNumber(skinlist->at(game_values.skinids[player]).path.string());
    if (skin < 0) return;
    uint16_t colours[16];
    uint8_t pixels[13 * 32];
    plat::read(plat::skinOffset(skin) + game_values.colorids[player] * 9 * 32, colours, sizeof colours);
    plat::read(plat::skinOffset(skin) + 36 * 32, pixels, sizeof pixels);
    const int base = PORTRAITS + player * 12;          // 15 colours do not fit four times: the last ones share
    for (int c = 1; c < 16; ++c) if (c <= 12) BG_PALETTE_SUB[base + c - 1] = colours[c];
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
    for (int r = 0; r < 26; ++r)
        for (int i = 0; i < 26; ++i) {
            const uint8_t two = pixels[(r / 2) * 32 + i / 4], c = i / 2 & 1 ? two >> 4 : two & 15;
            if (c) canvas[y + r][x + i] = map[c];
        }
    touch(y, y + 25);
}

bool shared() {                                        // two players on one console
    int humans = 0;
    for (short c : game_values.playercontrol) humans += c == 1;
    return humans > plat::consoles;
}

// Four panels, one a team; every frame at most one is brought up to date.
void matchPage(bool fresh) {
    if (fresh) {
        restore(0, 0, 256, 192);
        for (Panel& p : panels) p.drawn = false;
        heading[0] = 0;
        centred(small, 128, 174, shared() ? "Touch:  Pause  |  Exit  " : "START Pause  SELECT Exit", WHITE);
    }
    char line[48];
    if (game_values.gamemode->goal > 0) snprintf(line, sizeof line, "%s   %s: %d", game_values.gamemode->GetModeName().c_str(), game_values.gamemode->GetGoalName().c_str(), game_values.gamemode->goal);
    else snprintf(line, sizeof line, "%s", game_values.gamemode->GetModeName().c_str());
    if (strcmp(line, heading)) {
        strcpy(heading, line);
        restore(0, 0, 256, 22);
        centred(small, 128, 4, line, YELLOW);
        return;
    }
    for (int t = 0; t < score_cnt; ++t) {
        Panel& p = panels[t];
        const int first = game_values.teamids[t][0];
        if (p.drawn && p.score == score[t]->score) continue;
        const int x = 4 + (t & 1) * 126, y = 24 + (t >> 1) * 74;
        const int colour = game_values.colorids[first];
        if (!p.drawn) {
            panel(x, y, 122, 70, RED + colour, RED_DARK + colour);
            for (int k = 0; k < std::min<int>(3, game_values.teamcounts[t]); ++k) portrait(game_values.teamids[t][k], x + 6 + k * 24, y + 6);
            text(small, x + 6, y + 50, skinlist->at(game_values.skinids[first]).name.c_str(), WHITE, x + 116);
        } else fill(x + 80 - 34, y + 32, 72, 18, RED_DARK + colour);
        if (game_values.teamcounts[t] == 1) fill(x + 40, y + 8, 78, 28, RED_DARK + colour);
        snprintf(line, sizeof line, "%d", score[t]->score);
        if (game_values.teamcounts[t] == 1) text(large, x + 116 - widthOf(large, line), y + 9, line, YELLOW);
        else text(small, x + 116 - widthOf(small, line), y + 33, line, YELLOW);
        p.score = score[t]->score;
        p.drawn = true;
        return;
    }
}

void lines(int y, std::initializer_list<const char*> what) {
    for (const char* s : what) { if (*s == '*') centred(small, 128, y, s + 1, YELLOW); else centred(small, 128, y, s, WHITE); y += 19; }
}
void menuPage(bool split) {
    restore(0, 0, 256, 192);
    panel(8, 10, 240, 172, BLUE, NAVY);
    if (split) lines(18, { "*Two players on this DS", "", "*Left side", "D-Pad  Team, skin", "L  Ready    SELECT  Back", "*Right side", "Y A  Team   X B  Skin", "R  Ready    START  Back" });
    else lines(18, { "*Super Mario War DS", "", "D-Pad  Move, change", "A  Choose    B  Back", "L R  Hold: faster", "X  Random, or items", "", "*Multiplayer: wireless" });
}
void messagePage() {
    restore(0, 0, 256, 192);
    panel(8, 10, 240, 172, BLUE, NAVY);
    centred(small, 128, 20, messageTitle.c_str(), YELLOW);
    int y = 50;
    std::string line;
    for (size_t i = 0; i <= messageText.size(); ++i) {
        if (i == messageText.size() || messageText[i] == '\n') { centred(small, 128, y, line.c_str()); y += 19; line.clear(); }
        else line += messageText[i];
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
    if (picture.size() != 512 + 256 * 192) plat::fatal("The game's data is damaged.");
    loadFont(small, "ui/small.fnt");
    loadFont(large, "ui/large.fnt");
    dmaCopyWords(3, picture.data(), BG_PALETTE_SUB, 512);
    lowerMessage("Super Mario War DS", "\n\nLoading...");
    lowerFrame();
    showLower();
}
void lowerMessage(const char* title, const char* words) {
    messageTitle = title;
    messageText = words;
    page = title[0] ? Page::Message : Page::None;
    if (title[0]) messagePage();
}
void lowerFrame() {
    if (page == Page::Message) return;                 // until lowerMessage("", "")
    Page now = Page::Menu;
    if (game_values.appstate == AppState::Splash) return;
    if (GameStateManager::instance().currentState == &GameplayState::instance()) now = Page::Match;
    else if (game_values.playerInput.fSplitMenu && shared()) now = Page::TeamSelect;
    const bool fresh = now != page;
    page = now;
    if (now == Page::Match) matchPage(fresh);
    else if (fresh) menuPage(now == Page::TeamSelect);
}
void showLower() {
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
