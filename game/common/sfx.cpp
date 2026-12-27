// DS port: the sound channels and the music stream are in src/plat.
#include "sfx.h"

#include "plat/Sound.hpp"

bool fResumeMusic = false;

void sfx_stopallsounds() { plat::stopSounds(); }
void sfx_setmusicvolume(int volume) { plat::musicVolume(volume * 100 / 128); }
void sfx_setsoundvolume(int volume) { plat::soundVolume(volume * 100 / 128); }
bool sfx_canPlayAudio() { return true; }


sfxSound::sfxSound(const std::filesystem::path& path)
    : m_id(plat::sound(path.string()))
{}

bool sfxSound::play()
{
    if (m_id < 0)
        return false;
    plat::playSound(m_id, 0);
    return true;
}

void sfxSound::playLoop(int iLoop)
{
    if (m_id >= 0)
        plat::playSound(m_id, iLoop);
}

void sfxSound::stop()
{
    if (m_id >= 0)
        plat::stopSound(m_id);
}

bool sfxSound::isPlaying() const { return m_id >= 0 && plat::soundPlaying(m_id); }


void sfxMusic::play(bool fPlayonce, bool fResume)
{
    m_paused = false;
    fResumeMusic = fResume;
    if (!m_path.empty())
        plat::playMusic(m_path.string(), !fPlayonce);
}

void sfxMusic::stop()
{
    m_paused = false;
    plat::stopMusic();
}

void sfxMusic::togglePause()
{
    m_paused = !m_paused;
    plat::pauseMusic(m_paused);
}

bool sfxMusic::isPlaying() const { return plat::musicPlaying(); }
