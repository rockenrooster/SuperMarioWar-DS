#include "hw/Audio.hpp"
#include <nds.h>

namespace smw::audio {
namespace {
constexpr int MUSIC_CHANNEL = 0;
int current = -1;

void start(int channel, const Sound& s, unsigned volume, bool loop) {
    // The first word is the ADPCM decoder's start state; a loop returns to the word after it.
    soundPreparePcm(channel | SOUND_START, volume, 64, soundTimerFromHz(s.rate), loop ? SoundMode_Repeat : SoundMode_OneShot,
                    SoundFmt_ImaAdpcm, s.data, 1, s.bytes / 4 - 1);
}
} // namespace

void init() { soundInit(); soundPowerOn(); soundSetMixerVolume(127); }

// One channel an effect, so a repeat restarts itself and never cuts another off.
void play(SoundId effect) {
    const int channel = 1 + effect;
    soundStop(1u << channel);
    start(channel, SOUNDS[effect], 1500, false);
}

void music(SoundId track, bool loop) {
    if (current == track && loop) return;
    soundStop(1u << MUSIC_CHANNEL);
    start(MUSIC_CHANNEL, SOUNDS[track], 1000, loop);
    current = track;
}
void stopMusic() { soundStop(1u << MUSIC_CHANNEL); current = -1; }
}
