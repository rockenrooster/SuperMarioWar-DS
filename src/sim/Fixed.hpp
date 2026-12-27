// Q16.16 fixed point for the simulation. No floating point runs in a match, so
// both consoles of a wireless game compute bit-identical states.
#pragma once
#include <cstdint>

namespace smw {
using Fx = int32_t;
constexpr Fx fx(int v) { return v * 65536; }
// Constants written as in upstream's sources, rounded to Q16.16 by the compiler.
consteval Fx fxc(double v) { return static_cast<Fx>(v * 65536.0 + (v < 0 ? -0.5 : 0.5)); }
// Upstream converts with (short)f: toward zero, which matters above the screen.
constexpr int toInt(Fx v) { return v / 65536; }
constexpr Fx fxAbs(Fx v) { return v < 0 ? -v : v; }
}
