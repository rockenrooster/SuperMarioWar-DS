// Effects as ADPCM on 15 hardware channels; music as a stream that the ARM9 unpacks into
// a ring of 16-bit samples (the hardware cannot loop through ADPCM in pieces).
#include "ds/Ds.hpp"
#include "plat/Sound.hpp"
#include <string.h>

namespace ds {
namespace {
constexpr int MUSIC_CHANNEL = 0, CHANNELS = 16;
constexpr uint32_t CLOCK_PER_FRAME = 280095;           // ticks of the channel timers in one screen refresh

struct Sound { uint32_t offset, samples; uint16_t rate; std::vector<uint8_t> data; std::string path; };
std::vector<Sound> sounds;
struct Channel { int sound = -1; uint32_t started = 0, until = 0, age = 0; bool loop = false; } channels[CHANNELS];
int effectVolume = 100, songVolume = 100;

// --- Music
constexpr uint32_t RING = 16384;                       // samples: half a second
alignas(32) int16_t ring[RING];
struct Song {
    uint32_t offset, samples, timer;                   // offset of the ADPCM header
    uint32_t at;                                       // next sample to unpack
    int value, index;                                  // decoder
    int startValue, startIndex;
    bool on = false, loop = false, paused = false, ended = false;
    uint32_t written;                                  // samples put into the ring since the start
    uint32_t startBlank;                               // when sample 0 was played
    uint32_t silentFrom;                               // written count where the track ended
} song;
uint8_t packed[1024];
uint32_t packedFrom = ~0u;                             // byte position of packed[0]

const uint16_t STEPS[89] = { 7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107,
    118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282,
    1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442,
    11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767 };
const int8_t MOVES[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

// count is even, and so is song.at
ITCM_CODE void decode(const uint8_t* s, int16_t* d, uint32_t count) {
    int value = song.value, index = song.index;
    for (uint32_t i = 0; i < count; ++i) {
        const unsigned n = i & 1 ? *s++ >> 4 : *s & 15;
        const int step = STEPS[index];
        int diff = step >> 3;
        if (n & 4) diff += step;
        if (n & 2) diff += step >> 1;
        if (n & 1) diff += step >> 2;
        value += n & 8 ? -diff : diff;
        if (value > 32767) value = 32767; else if (value < -32767) value = -32767;
        index += MOVES[n & 7];
        if (index < 0) index = 0; else if (index > 88) index = 88;
        *d++ = value;
    }
    song.value = value;
    song.index = index;
}

uint32_t played() { return static_cast<uint64_t>(blanks - song.startBlank) * CLOCK_PER_FRAME / song.timer; }

void fill(uint32_t upTo) {                             // samples in the ring up to this count
    while (song.written < upTo) {
        const uint32_t place = song.written % RING;
        uint32_t n = std::min(upTo - song.written, RING - place) & ~7u;
        if (!n) break;
        if (song.at >= song.samples) {
            if (song.loop) { song.at = 0; song.value = song.startValue; song.index = song.startIndex; }
            else {
                if (!song.ended) { song.ended = true; song.silentFrom = song.written; }
                memset(ring + place, 0, n * 2);
                DC_FlushRange(ring + place, n * 2);
                song.written += n;
                continue;
            }
        }
        n = std::min(n, song.samples - song.at);
        const uint32_t byte = song.at / 2;
        if (byte < packedFrom || byte >= packedFrom + sizeof packed) {
            packedFrom = byte & ~511u;
            plat::read(song.offset + 4 + packedFrom, packed, std::min<uint32_t>(sizeof packed, song.samples / 2 - packedFrom + 3));
        }
        n = std::min<uint32_t>(n, (packedFrom + sizeof packed - byte) * 2);
        decode(packed + (byte - packedFrom), ring + place, n);
        DC_FlushRange(ring + place, n * 2);
        song.at += n;
        song.written += n;
    }
}
void startSong() {
    song.written = 0;
    song.ended = false;
    fill(RING - 512);
    song.startBlank = blanks;
    soundPreparePcm(MUSIC_CHANNEL | SOUND_START, songVolume * 13, 64, song.timer, SoundMode_Repeat, SoundFmt_Pcm16, ring, 0, RING / 2);
}
void silence(int channel) {
    soundStop(1u << channel);
    channels[channel].sound = -1;
}
} // namespace

void initAudio() { soundInit(); soundPowerOn(); soundSetMixerVolume(127); }

void audioFrame() {
    if (!song.on || song.paused) return;
    const uint32_t p = played();
    if (p > song.written) song.written = (p + 1024) & ~7u;   // the console was busy for too long: go on from here
    fill((p + RING - 512) & ~7u);
}
} // namespace ds

namespace plat {
using namespace ds;

int sound(std::string_view path) {
    for (size_t i = 0; i < sounds.size(); ++i) if (sounds[i].path == path) return i;
    FileInfo f;
    uint32_t h[2];
    if (!find(path, f) || f.size < 12 || !read(f.offset, h, 8)) return -1;
    sounds.push_back({ f.offset + 8, h[1], static_cast<uint16_t>(h[0]), {}, std::string(path) });
    return sounds.size() - 1;
}
static bool haveData(Sound& s) {
    if (!s.data.empty()) return true;
    s.data.resize((s.samples / 2 + 4 + 3) & ~3u);
    if (!read(s.offset, s.data.data(), s.samples / 2 + 4)) { s.data.clear(); return false; }
    DC_FlushRange(s.data.data(), s.data.size());
    return true;
}
void preloadSounds() { for (Sound& s : sounds) { haveData(s); audioFrame(); } }

void playSound(int id, int repeats) {
    Sound& s = sounds[id];
    // Like the original: the same sound does not start twice within 40 ms.
    int channel = 0, oldest = 1;
    for (int c = 1; c < CHANNELS; ++c) {
        const Channel& k = channels[c];
        if (k.sound == id && !k.loop && blanks - k.started < 3) return;
        const bool idle = k.sound < 0 || (!k.loop && static_cast<int32_t>(blanks - k.until) >= 0);
        if (idle && !channel) channel = c;
        if (static_cast<int32_t>(k.started - channels[oldest].started) < 0) oldest = c;
    }
    if (!haveData(s)) return;
    if (!channel) { channel = oldest; soundStop(1u << channel); }
    const uint32_t frames = static_cast<uint64_t>(s.samples) * 59826 / 1000 / s.rate + 1;
    channels[channel] = { id, blanks, blanks + frames, 0, repeats != 0 };
    soundPreparePcm(channel | SOUND_START, effectVolume * 15, 64, soundTimerFromHz(s.rate), repeats ? SoundMode_Repeat : SoundMode_OneShot,
                    SoundFmt_ImaAdpcm, s.data.data(), 1, s.samples / 8);
}
void stopSound(int id) { for (int c = 1; c < CHANNELS; ++c) if (channels[c].sound == id) silence(c); }
bool soundPlaying(int id) {
    for (int c = 1; c < CHANNELS; ++c) {
        const Channel& k = channels[c];
        if (k.sound == id && (k.loop || static_cast<int32_t>(blanks - k.until) < 0)) return true;
    }
    return false;
}
void stopSounds() { for (int c = 1; c < CHANNELS; ++c) if (channels[c].sound >= 0) silence(c); }
void soundVolume(int percent) { effectVolume = percent; }

void playMusic(std::string_view path, bool loop) {
    FileInfo f;
    uint32_t h[3];
    stopMusic();
    if (!find(path, f) || f.size < 12 || !read(f.offset, h, 12)) return;
    song.offset = f.offset + 8;
    song.samples = h[1] & ~7u;
    song.timer = soundTimerFromHz(h[0]);
    song.startValue = song.value = static_cast<int16_t>(h[2]);
    song.startIndex = song.index = h[2] >> 16;
    song.at = 0;
    song.loop = loop;
    song.on = true;
    song.paused = false;
    packedFrom = ~0u;
    startSong();
}
void stopMusic() { soundStop(1u << MUSIC_CHANNEL); song.on = false; }
void pauseMusic(bool pause) {
    if (!song.on || pause == song.paused) return;
    song.paused = pause;
    if (pause) {
        soundStop(1u << MUSIC_CHANNEL);
        // Go back to what was heard last: the decoder can only restart at the beginning of
        // the ring's unplayed part, so that part is kept and played first.
        const uint32_t p = std::min(played(), song.written);
        const uint32_t left = song.written - p;
        std::vector<int16_t> rest(left);
        for (uint32_t i = 0; i < left; ++i) rest[i] = ring[(p + i) % RING];
        memcpy(ring, rest.data(), left * 2);
        DC_FlushRange(ring, left * 2);
        song.written = left & ~7u;
        if (song.ended) song.silentFrom = song.silentFrom > p ? song.silentFrom - p : 0;
    } else {
        fill(RING - 512);
        song.startBlank = blanks;
        soundPreparePcm(MUSIC_CHANNEL | SOUND_START, songVolume * 13, 64, song.timer, SoundMode_Repeat, SoundFmt_Pcm16, ring, 0, RING / 2);
    }
}
bool musicPlaying() { return song.on && !(song.ended && !song.paused && played() >= song.silentFrom); }
void musicVolume(int percent) {
    songVolume = percent;
    if (song.on && !song.paused) soundChSetVolume(MUSIC_CHANNEL, songVolume * 13);
}
bool musicEnded() {
    if (!song.on || musicPlaying()) return false;
    stopMusic();
    return true;
}
}
