// PC backend for the tests: files, a software screen, silent sound.
#pragma once
#include "plat/Draw.hpp"
#include <cstdint>
#include <set>
#include <vector>

namespace host {
void open(const char* folder);                         // data.pak and raw.bin
extern bool rendering;                                 // off: nothing is drawn (fast tests)
extern uint32_t screen[plat::SCREEN_W * plat::SCREEN_H];   // 0xAABBGGRR
void savePicture(const char* file, const uint32_t* px, int w, int h);  // .bmp
void clearScreen();

// Counters of the last frame, for the DS drawing budget.
struct Load { int quads, pixels, fills; };
extern Load load, worst;

// Where the pictures were cut, to find each sheet's cell size.
struct Cut { int16_t x, y, w, h; auto operator<=>(const Cut&) const = default; };
extern std::vector<std::set<Cut>> cuts;                // by picture number; filled if recording
extern bool recording;

// Heap.cpp: what is allocated now; and from where since heapTrace(), one block a line.
extern long long heapBytes, heapBlocks;
void heapTrace();
void heapReport(const char* file);
}
