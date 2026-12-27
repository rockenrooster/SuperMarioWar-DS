// Music on one hardware channel, effects on the others, all IMA ADPCM in RAM.
#pragma once
#include "assets.hpp"
namespace smw::audio {
void init();
void play(SoundId effect);
void music(SoundId track, bool loop = true);           // keeps playing if it is already the current track
void stopMusic();
}
