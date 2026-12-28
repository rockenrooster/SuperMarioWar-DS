// Effects are mixed here; music is an Ogg file that Android's own player streams from the pack.
#include "android/Android.hpp"
#include "plat/Sound.hpp"
#include <aaudio/AAudio.h>
#include <algorithm>
#include <atomic>
#include <ctime>
#include <mutex>
#include <zlib.h>

namespace droid {
namespace {
constexpr int RATE = 44100, VOICES = 24;
struct Sound { std::string path; uint32_t offset, size; std::vector<int16_t> pcm; };
std::vector<Sound> sounds;

struct Voice { int sound = -1; const int16_t* pcm = nullptr; size_t length = 0, at = 0; bool loop = false; int64_t started = 0; };
std::mutex lock;                                       // of the voices: held for some microseconds
Voice voices[VOICES];
std::atomic<int> effectVolume{ 100 };
AAudioStream* stream;
std::atomic<bool> broken;

int64_t milliseconds() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000ll + t.tv_nsec / 1000000;
}
aaudio_data_callback_result_t mix(AAudioStream*, void*, void* data, int32_t frames) {
    auto* out = static_cast<int16_t*>(data);
    const int volume = effectVolume * 256 / 100;
    int32_t sum[512];
    std::lock_guard hold(lock);
    while (frames > 0) {
        const int n = std::min(frames, 512);
        std::fill(sum, sum + n, 0);
        for (Voice& v : voices) {
            if (v.sound < 0) continue;
            for (int i = 0; i < n; ++i) {
                if (v.at >= v.length) {
                    if (!v.loop) { v.sound = -1; break; }
                    v.at = 0;
                }
                sum[i] += v.pcm[v.at++];
            }
        }
        for (int i = 0; i < n; ++i) *out++ = static_cast<int16_t>(std::clamp(sum[i] * volume >> 9, -32767, 32767));
        frames -= n;
    }
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}
void failed(AAudioStream*, void*, aaudio_result_t) { broken = true; }   // headphones were plugged in, for example

void openStream() {
    AAudioStreamBuilder* b;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return;
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setChannelCount(b, 1);
    AAudioStreamBuilder_setSampleRate(b, RATE);
    AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setDataCallback(b, mix, nullptr);
    AAudioStreamBuilder_setErrorCallback(b, failed, nullptr);
    if (AAudioStreamBuilder_openStream(b, &stream) != AAUDIO_OK) stream = nullptr;
    AAudioStreamBuilder_delete(b);
    if (!stream) { log("no sound output"); return; }
    AAudioStream_setBufferSizeInFrames(stream, AAudioStream_getFramesPerBurst(stream) * 2);
    AAudioStream_requestStart(stream);
}
void closeStream() {
    if (!stream) return;
    AAudioStream_requestStop(stream);
    AAudioStream_close(stream);
    stream = nullptr;
}

// --- Music: what is played now, as the game sees it
int serial, songVolume = 100;
bool playing;
std::atomic<int> doneSerial;

bool ready(Sound& s) {
    if (!s.pcm.empty()) return true;
    uint32_t bytes;
    if (s.size < 8 || !plat::read(s.offset, &bytes, 4)) return false;
    std::vector<uint8_t> packed(s.size - 4);
    std::vector<int16_t> pcm(bytes / 2 + 1);
    uLongf n = bytes;
    if (!plat::read(s.offset + 4, packed.data(), packed.size()) || uncompress(reinterpret_cast<Bytef*>(pcm.data()), &n, packed.data(), packed.size()) != Z_OK) return false;
    pcm.resize(std::max<size_t>(1, n / 2));
    s.pcm = std::move(pcm);
    return true;
}
} // namespace

void startAudio() { openStream(); }
void pauseAudio(bool pause) {
    if (pause) closeStream();
    else if (!stream) openStream();
    if (playing) javaMusicControl(pause ? 1 : 2, songVolume);
}
void musicDone(int which) { doneSerial = which; }
} // namespace droid

namespace plat {
using namespace droid;
int sound(std::string_view path) {
    for (size_t i = 0; i < sounds.size(); ++i) if (sounds[i].path == path) return static_cast<int>(i);
    FileInfo f;
    if (!find(path, f)) return -1;
    sounds.push_back({ std::string(path), f.offset, f.size, {} });
    return static_cast<int>(sounds.size()) - 1;
}
void preloadSounds() { for (Sound& s : sounds) ready(s); }
void playSound(int id, int repeats) {
    if (id < 0 || !ready(sounds[id])) return;
    if (broken.exchange(false)) { closeStream(); openStream(); }
    const Sound& s = sounds[id];
    const int64_t now = milliseconds();
    std::lock_guard hold(lock);
    // Like the original: the same sound does not start twice within 40 ms.
    Voice* to = &voices[0];
    for (Voice& v : voices) {
        if (v.sound == id && !v.loop && now - v.started < 40) return;
        if (to->sound >= 0 && (v.sound < 0 || v.started < to->started)) to = &v;
    }
    *to = { id, s.pcm.data(), s.pcm.size(), 0, repeats != 0, now };
}
void stopSound(int id) { std::lock_guard hold(lock); for (Voice& v : voices) if (v.sound == id) v.sound = -1; }
bool soundPlaying(int id) { std::lock_guard hold(lock); return std::any_of(voices, voices + VOICES, [&](const Voice& v) { return v.sound == id; }); }
void stopSounds() { std::lock_guard hold(lock); for (Voice& v : voices) v.sound = -1; }
void soundVolume(int percent) { effectVolume = percent; }

void playMusic(std::string_view path, bool loop) {
    FileInfo f;
    stopMusic();
    if (!find(path, f) || f.size < 64) return;
    playing = true;
    javaMusic(++serial, packStart() + f.offset, f.size, loop, songVolume);
}
void stopMusic() {
    if (playing) javaMusicControl(0, 0);
    playing = false;
}
void pauseMusic(bool pause) { if (playing) javaMusicControl(pause ? 1 : 2, songVolume); }
bool musicPlaying() { return playing && doneSerial != serial; }
void musicVolume(int percent) {
    songVolume = percent;
    javaMusicControl(3, percent);
}
bool musicEnded() {
    if (!playing || musicPlaying()) return false;
    playing = false;
    return true;
}
}
