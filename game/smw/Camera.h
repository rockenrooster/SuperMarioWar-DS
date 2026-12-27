#pragma once

// DS port: one person on this console sees 512 x 384 of the arena, at 16 pixels a tile, and
// the camera follows that player; the small map on the lower screen shows the rest. Two people
// on one console, or nobody, see all of the arena. Only for the eye: nothing here has an
// effect on the match, so linked consoles may look at different places.

#include <vector>

struct Camera {
    static constexpr int WIDTH = 512, HEIGHT = 384;

    bool fClose = false;
    int iLeft = 0, iTop = 0;  ///< corner of what is seen

    int Player() const { return iPlayer; }
    void Reset();  ///< a match begins
    void Update();  ///< once a frame of the match
    void Begin() const;  ///< what is drawn now belongs to the arena ...
    void End() const;  ///< ... and now to the screen
    void DrawOthers() const;  ///< the numbers of the players out of sight, at the edges

private:
    int iPlayer = -1;  ///< followed
    int iExactLeft = 0, iExactTop = 0;  ///< 1/16
    bool fSnap = false;
};

extern Camera camera;

struct MapMark {
    short x, y;  ///< middle, in the arena
    short color;  ///< of a player, 0..3; -1: what the mode is about; -2: a tile of a moving platform
};
/// What the small map shows.
void mapMarks(std::vector<MapMark>& marks);
