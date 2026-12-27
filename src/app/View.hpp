// Draws a match: camera, sprites, short-lived effects, score panels, sounds.
#pragma once
#include "sim/Sim.hpp"

namespace smw {
struct View {
    enum Follow : uint8_t { PLAYER1, PLAYER2, BOTH };

    void begin(const Sim& s, Follow follow, const char* name0, const char* name1);
    void ticked(const Sim& s);                         // after every Sim::step
    void draw(const Sim& s, bool map = true);          // once a frame, before video::present
    void redrawPanels() { panelLives[0] = panelLives[1] = 255; }
    bool saying() const { return goTimer > 0; }        // "Go!" is up
    void message(const char* big, const char* small = "");   // upper screen; "" clears it

private:
    struct Effect { enum Kind : uint8_t { NONE, SWIRL, DUST, SQUISHED, FALLING } kind; uint8_t player, age, life; Fx x, y, vy; };
    static constexpr int MAX_EFFECTS = 64;
    Effect effects[MAX_EFFECTS];
    int next;
    Follow follow;
    const char* names[2];
    int camX, camY;                                    // 1/16 DS pixels
    uint8_t panelLives[2], panelKills[2], panelState[2];
    uint8_t slide[2];
    bool skidding[2];
    char bigText[24], smallText[40];
    int goTimer;

    void add(Effect::Kind kind, int player, int life, Fx x, Fx y, Fx vy = 0);
    void aim(const Sim& s, int& x, int& y) const;
    void panels(const Sim& s);
};
}
