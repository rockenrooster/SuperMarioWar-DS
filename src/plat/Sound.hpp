// Sound for the game code: effects by number, one music stream.
#pragma once
#include <string_view>

namespace plat {
int  sound(std::string_view path);                     // number of an effect file; -1: missing
void preloadSounds();                                  // once, after the pack is open
void playSound(int id, int repeats);                   // 0: once; -1: until stopped
void stopSound(int id);
bool soundPlaying(int id);
void stopSounds();
void soundVolume(int percent);

void playMusic(std::string_view path, bool loop);
void stopMusic();
void pauseMusic(bool pause);
bool musicPlaying();
void musicVolume(int percent);
bool musicEnded();                                     // true once when a track ended by itself
}
