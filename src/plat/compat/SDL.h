// The part of SDL 2 that the game code uses, implemented by src/plat for the DS
// and for the PC tests. There is no real SDL here.
#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>

typedef uint8_t Uint8;
typedef uint16_t Uint16;
typedef uint32_t Uint32;
typedef int16_t Sint16;
typedef int32_t Sint32;
typedef int SDL_Keycode;
enum SDL_bool { SDL_FALSE, SDL_TRUE };
#define SDLCALL

struct SDL_Rect { int x, y, w, h; };
struct SDL_PixelFormat { Uint8 BitsPerPixel; Uint32 format; };
struct SDL_Joystick;

namespace plat { struct Picture; }
// A picture of the data pack, the screen, or a list of things drawn into it.
using SDL_Surface = plat::Picture;

Uint32 SDL_MapRGB(const SDL_PixelFormat*, Uint8 r, Uint8 g, Uint8 b);
int SDL_FillRect(SDL_Surface* dst, const SDL_Rect* rect, Uint32 color);
int SDL_SetColorKey(SDL_Surface*, int, Uint32);
inline const char* SDL_GetError() { return ""; }
inline Uint32 SDL_GetTicks() { return 0; }
inline void SDL_Delay(Uint32) {}

enum { SDL_QUIT = 0x100, SDL_KEYDOWN = 0x300, SDL_KEYUP };
struct SDL_Keysym { SDL_Keycode sym; Uint16 mod; };
struct SDL_KeyboardEvent { SDL_Keysym keysym; };
struct SDL_Event { Uint32 type; SDL_KeyboardEvent key; };
inline int SDL_PollEvent(SDL_Event*) { return 0; }     // pads: CPlayerInput::Update
enum {
    SDLK_UNKNOWN = 0, SDLK_RETURN = 13, SDLK_ESCAPE = 27, SDLK_TAB = 9, SDLK_MINUS = '-', SDLK_EQUALS = '=',
    SDLK_LEFTBRACKET = '[', SDLK_RIGHTBRACKET = ']',
    SDLK_0 = '0', SDLK_1, SDLK_2, SDLK_3, SDLK_4, SDLK_5, SDLK_6, SDLK_7, SDLK_8, SDLK_9,
    SDLK_a = 'a', SDLK_c = 'c', SDLK_x = 'x', SDLK_z = 'z',
    SDLK_F1 = 1000, SDLK_F2, SDLK_F4 = 1003, SDLK_F5, SDLK_F8 = 1007, SDLK_INSERT, SDLK_HOME, SDLK_END, SDLK_PAGEUP, SDLK_PAGEDOWN,
};
enum { KMOD_LALT = 1, KMOD_RALT = 2, KMOD_LCTRL = 4, KMOD_RCTRL = 8, KMOD_LSHIFT = 16, KMOD_RSHIFT = 32 };
