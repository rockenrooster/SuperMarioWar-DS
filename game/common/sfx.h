#pragma once

#include <filesystem>


void sfx_stopallsounds();
void sfx_setmusicvolume(int volume);
void sfx_setsoundvolume(int volume);
bool sfx_canPlayAudio();


class sfxSound {
public:
    sfxSound() = default;
    sfxSound(const std::filesystem::path& path);

    bool play();
    void playLoop(int iLoop);
    void stop();

    bool isPlaying() const;

private:
    int m_id = -1;
};


class sfxMusic {
public:
    sfxMusic() = default;
    sfxMusic(const std::filesystem::path& path) : m_path(path) {}

    void play(bool fPlayonce, bool fResume);
    void stop();

    void togglePause();

    bool isPlaying() const;

private:
    std::filesystem::path m_path;
    bool m_paused = false;
};
