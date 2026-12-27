#include "app/View.hpp"
#include "hw/Audio.hpp"
#include "hw/Video.hpp"
#include <stdio.h>
#include <string.h>
#include "level.hpp"

namespace smw {
using namespace video;
namespace {
constexpr int ARENA_W = 320, ARENA_H = 240, VIEW_W = 256, VIEW_H = 192;
constexpr Fx GRAVITY = fxc(0.4);
int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
int sine(int turn256) { return SIN_TABLE[(turn256 & 255) * 4]; }

// The arena joins left to right: a sprite over one edge also shows at the other.
template <class Draw> void both(int x, int w, Draw draw) {
    draw(x);
    if (x < 0) draw(x + ARENA_W);
    if (x + w > ARENA_W) draw(x - ARENA_W);
}
} // namespace

void View::add(Effect::Kind kind, int player, int life, Fx x, Fx y, Fx vy) {
    effects[next] = { kind, static_cast<uint8_t>(player), 0, static_cast<uint8_t>(life), x, y, vy };
    next = (next + 1) % MAX_EFFECTS;
}

void View::aim(const Sim& s, int& x, int& y) const {
    int px, py;
    if (follow == BOTH) {
        px = (s.p[0].ix + s.p[1].ix) / 2;
        py = (s.p[0].iy + s.p[1].iy) / 2;
        if (!s.p[0].alive() && s.p[1].alive()) { px = s.p[1].ix; py = s.p[1].iy; }
        if (!s.p[1].alive() && s.p[0].alive()) { px = s.p[0].ix; py = s.p[0].iy; }
    } else { px = s.p[follow].ix; py = s.p[follow].iy; }
    x = clamp((px + HALF_PW) / 2 - VIEW_W / 2, 0, ARENA_W - VIEW_W) * 16;
    y = clamp((py + HALF_PH) / 2 - VIEW_H / 2, 0, ARENA_H - VIEW_H) * 16;
}

void View::begin(const Sim& s, Follow f, const char* name0, const char* name1) {
    memset(effects, 0, sizeof effects);
    next = goTimer = 0;
    follow = f;
    names[0] = name0; names[1] = name1;
    skidding[0] = skidding[1] = false;
    slide[0] = slide[1] = 0;
    aim(s, camX, camY);
    redrawPanels();
    bigText[0] = 1;                                    // differs from any message: forces a draw
    message("");
}

void View::message(const char* big, const char* small) {
    if (!strcmp(big, bigText) && !strcmp(small, smallText)) return;
    snprintf(bigText, sizeof bigText, "%s", big);
    snprintf(smallText, sizeof smallText, "%s", small);
    upper.fill(0, 56, 256, 52, UI_CLEAR);
    if (*big) upper.centred(128, 58, big, GOLD, true);
    if (*small) upper.centred(128, 88, small, WHITE);
}

void View::ticked(const Sim& s) {
    if (s.events & EV_JUMP) audio::play(SFX_JUMP);
    if (s.events & EV_STOMP_KILL) audio::play(SFX_STOMP);
    if (s.events & EV_DEATH) audio::play(SFX_DEATH);
    if (s.events & EV_WARP) audio::play(SFX_WARP);
    if (s.events & EV_COUNT) audio::play(SFX_PICKUP);
    if (s.events & EV_GO) { audio::play(SFX_ENTER); goTimer = 45; }
    if ((s.events & EV_WARNING) && !(s.events & EV_GAMEOVER)) audio::play(SFX_WARNING);

    for (int i = 0; i < 2; ++i) {
        const Player& p = s.p[i];
        if (s.corpse[i].set) {
            const Corpse& c = s.corpse[i];
            if (c.squished) add(Effect::SQUISHED, i, 200, fx(c.x - PW_OFFSET), fx(c.y + PH - 32), GRAVITY);
            else add(Effect::FALLING, i, 255, fx(c.x + HALF_PW - 16), fx(c.y + PH - 32), -fxc(10.2));
        }
        if (p.life == Life::Spawning && (p.spawnTimer & 1)) {
            // Four puffs spiral in on the player (init_spawnlocations in upstream's main.cpp).
            const int k = p.spawnTimer >> 1, radius = 100 - 4 * k, turn = k * 4;   // 0.1 radian a step
            for (int q = 0; q < 4; ++q)
                add(Effect::SWIRL, i, 16, fx(p.ix - PW_OFFSET) + radius * sine(turn + q * 64 + 64),
                    fx(p.iy - PH_OFFSET) + radius * sine(turn + q * 64));
        }
        const bool skid = p.life == Life::Ready && !p.inair && (p.pose & ~1) == POSE_SKID;
        if (skid && !skidding[i]) audio::play(SFX_SKID);
        if (skid && ++slide[i] > 3) {
            slide[i] = 0;
            add(Effect::DUST, i, 16, fx(p.pose & 1 ? p.ix + PW - 16 : p.ix), fx(p.iy + PH - 12));
        }
        skidding[i] = skid;
    }
    for (Effect& e : effects) {
        if (e.kind == Effect::NONE) continue;
        if (++e.age >= e.life) { e.kind = Effect::NONE; continue; }
        if (e.kind == Effect::FALLING) {
            e.y += e.vy; e.vy += GRAVITY;
            if (e.y > fx(WORLD_H)) e.kind = Effect::NONE;
        } else if (e.kind == Effect::SQUISHED && e.vy) {
            const int col = clamp(toInt(e.x) + 16, 0, WORLD_W - 1) / TILE;
            const int before = (toInt(e.y) + 31) / TILE;
            e.y += e.vy; e.vy += GRAVITY;
            const int row = (toInt(e.y) + 32) / TILE, tile = tileAt(col, row);
            if (tile == 1 || (tile == 2 && row > before)) { e.y = fx(row * TILE - 32); e.vy = 0; }
        }
    }
    if (goTimer) --goTimer;
}

void View::panels(const Sim& s) {
    for (int i = 0; i < 2; ++i) {
        const Player& p = s.p[i];
        const uint8_t st = p.life == Life::Waiting && s.countdown == 0 ? 1 : p.life == Life::Dead ? 2 : 0;
        const bool all = panelLives[i] == 255;         // the frame and name too
        if (!all && panelLives[i] == p.lives && panelKills[i] == p.kills && panelState[i] == st) continue;
        const int x = 4 + i * 126;
        const uint8_t inside = i ? UI_DARKGREEN : UI_DARKRED;
        if (all) {
            lower.panel(x, 4, 122, 64, i ? UI_GREEN : UI_RED, inside);
            lower.text(x + 8, 8, names[i], WHITE);
        }
        char t[16];
        if (all || panelLives[i] != p.lives) {
            snprintf(t, sizeof t, "x %d", p.lives);
            lower.fill(x + 44, 24, 72, 26, inside);
            lower.text(x + 48, 24, t, GOLD, true);
        }
        lower.fill(x + 6, 50, 110, 15, inside);
        snprintf(t, sizeof t, "Stomps %d", p.kills);
        lower.text(x + 8, 50, st == 2 ? "Out!" : st ? "Get ready..." : t, st ? GREY : SKY);
        panelLives[i] = p.lives; panelKills[i] = p.kills; panelState[i] = st;
        return;                                        // at most one a frame
    }
}

void View::draw(const Sim& s, bool map) {
    int tx, ty;
    aim(s, tx, ty);
    camX += (tx - camX) / 8; camY += (ty - camY) / 8;
    const int cx = (camX + 8) >> 4, cy = (camY + 8) >> 4;
    setCamera(cx, cy);

    // Listed first = drawn on top.
    for (const Effect& e : effects) {
        const int x = toInt(e.x) >> 1, y = toInt(e.y) >> 1;
        switch (e.kind) {
        case Effect::SWIRL: both(x, 16, [&](int sx) { swirlSprite(e.player, e.age >> 2, sx - cx, y - cy); }); break;
        case Effect::DUST: both(x, 8, [&](int sx) { dustSprite(e.age >> 2, sx - cx, y - cy); }); break;
        case Effect::FALLING: both(x, 16, [&](int sx) { skinSprite(e.player, 4, false, false, sx - cx, y - cy, FRONT); }); break;
        default: break;
        }
    }
    for (int i = 0; i < 2; ++i) {
        const Player& p = s.p[i];
        if (!p.alive()) continue;
        const int x = (p.ix - PW_OFFSET) >> 1, y = (p.iy - PH_OFFSET) >> 1;
        const bool blink = p.shield && (s.tick >> 2 & 1);
        both(x, 16, [&](int sx) { skinSprite(i, p.pose >> 1, p.pose & 1, blink, sx - cx, y - cy, p.warping() ? IN_PIPE : FRONT); });
        // An arrow at the edge of the screen points to a player outside it.
        if (x + 16 <= cx) arrowSprite(i, false, 0, clamp(y - cy, 0, 176));
        else if (x >= cx + VIEW_W) arrowSprite(i, true, 240, clamp(y - cy, 0, 176));
    }
    for (const Effect& e : effects)
        if (e.kind == Effect::SQUISHED && (e.life - e.age > 40 || (e.age & 2)))
            both(toInt(e.x) >> 1, 16, [&](int sx) { skinSprite(e.player, 5, false, false, sx - cx, (toInt(e.y) >> 1) - cy, FRONT); });
    platformSprite(((toInt(s.platform.x) - PLATFORM_W / 2) >> 1) - cx, ((toInt(s.platform.y) - PLATFORM_H / 2) >> 1) - cy);
    for (const Plant& h : s.plant)
        if (h.state) plantSprite(h.frame, (h.x >> 1) - cx, (h.y >> 1) - cy);

    for (int i = 0; i < 2; ++i) {
        const Player& p = s.p[i];
        portrait(i, 12 + i * 126, 22, p.life != Life::Dead || (s.tick & 16));
        if (map && p.alive()) mapDot(i, (p.ix + HALF_PW) / 5, (p.iy + HALF_PH) / 5);
    }
    if (map) mapPlatform(toInt(s.platform.x) / 5, toInt(s.platform.y) / 5);
    panels(s);

    if (s.countdown > 0) {
        const char n[2] = { static_cast<char>('0' + (s.countdown + 59) / 60), 0 };
        message(n);
    } else if (goTimer) message("Go!");
}
}
