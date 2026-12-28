// Super Mario War for Android: MainActivity.java calls these from its drawing thread, touches and
// controllers come from its main thread. One tick is one frame of the original's code.
#include "android/Android.hpp"
#include "GameValues.h"
#include "player.h"
#include "net/Link.hpp"
#include "net/Net.hpp"
#include "plat/Link.hpp"
#include "plat/Sound.hpp"
#include "room/Room.hpp"
#include "smw/main.h"
#include "ui/Cells.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <ctime>
#include <jni.h>
#include <mutex>
#include <sstream>

extern CGameValues game_values;
extern std::vector<CPlayer*> players;

namespace droid {
namespace {
JavaVM* vm;
jclass activity;
jmethodID musicPlay, musicControl;
bool started;
std::atomic<bool> wantsPause, link_;
std::atomic<uint32_t> controllers[4];
std::atomic<int> controllerCount;
std::mutex commandLock;
std::string command;                                   // tests
struct { uint32_t tick, digest; } linkedStates[32];    // every half second while linked

JNIEnv* env() {
    JNIEnv* e = nullptr;
    if (vm->GetEnv(reinterpret_cast<void**>(&e), JNI_VERSION_1_6) != JNI_OK) vm->AttachCurrentThread(&e, nullptr);
    return e;
}

// The controllers' buttons and the touches, as the pads of the players. The touch screen is the first
// player's, and a controller too, if there are not more people than controllers.
uint32_t readPads() {
    const int count = controllerCount;
    plat::extraPads = count;
    if (plat::linked) {
        uint32_t all = 0;
        for (int i = 0; i < count; ++i) all |= controllers[i];
        return all;
    }
    const int people = static_cast<int>(std::count(game_values.playercontrol, game_values.playercontrol + 4, 1));
    const int first = people <= count || count == 0 ? 0 : 1;
    plat::consoles = std::clamp(count + first, 1, plat::MAX_CONSOLES);
    // When a controller gets another player, what is held on it does not count for that one
    static int was = -1;
    static uint32_t old[4];
    uint32_t held[4];
    for (int i = 0; i < 4; ++i) {
        const uint32_t b = controllers[i];
        old[i] = was != count * 2 + first ? b : old[i] & b;
        held[i] = b & ~old[i];
    }
    was = count * 2 + first;
    for (int k = 1; k < plat::MAX_CONSOLES; ++k) {
        const int from = k - first;
        const uint32_t b = from < count ? held[from] : 0;
        plat::pads[k] = plat::isTap(static_cast<uint16_t>(b)) ? b & ~plat::BTN_TAP : b;
    }
    return first ? 0 : held[0];
}

// How much of the processor the frames took, without waiting for the screen: a histogram, a millisecond a step.
uint32_t took[64];
int64_t nanoseconds() { timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return t.tv_sec * 1000000000ll + t.tv_nsec; }

// True while the game goes on; false: "Exit".
bool tick(bool shown) {
    static uint32_t before;
    if (wantsPause.exchange(false) && game_state() == static_cast<int>(AppState::Game) && !game_values.flags.pausegame && !game_values.flags.exitinggame && !plat::linked) uiBack();
    uiTick();
    uint32_t held = readPads(), touched = 0;
    if (uiHasMessage()) held |= uiMessageKeys();
    else touched = uiPad();
    const uint32_t down = held & ~before;
    before = held;
    plat::pads[0] = room::padOf(held, touched);
    if (!room::roomFrame(down, held, touched)) return true;
    skipping = !shown;
    showGame();
    game_frame();
    if (game_finished()) { game_continue(); return false; }
    room::roomTicked(game_digest());
    if (const uint32_t t = room::roomTick(); t % 30 == 0 && t) linkedStates[t / 30 % 32] = { t, game_digest() };
    plat::present();
    return true;
}

// Commands of tests, as in src/host/main.cpp: the answers go to the log.
void frames(int n, uint16_t held, bool drawLast) {
    for (int i = 0; i < n; ++i) {
        std::fill(plat::pads, plat::pads + plat::MAX_CONSOLES, 0);
        plat::pads[0] = held;
        skipping = !(drawLast && i == n - 1);
        showGame();
        game_frame();
        if (game_finished()) game_continue();
        plat::linkRequested();
        plat::present();
    }
}
uint16_t buttons(const std::string& s) {
    static const char names[] = "ABESrludRLXYTU";
    uint16_t b = 0;
    for (const char c : s) if (const char* p = strchr(names, c)) b |= static_cast<uint16_t>(1 << (p - names));
    return b;
}
void run(const std::string& words) {
    std::istringstream in(words);
    std::string c;
    const auto number = [&](int otherwise) { const auto at = in.tellg(); int n; if (in >> n) return n; in.clear(); in.seekg(at); return otherwise; };
    while (in >> c) {
        std::string w;
        if (c == "press") { in >> w; const int n = number(4); frames(n, buttons(w), false); frames(4, 0, false); }
        else if (c == "tap") { const int cell = number(0); frames(4, plat::tap(cell, number(0)), false); frames(4, 0, false); }
        else if (c == "run") frames(number(1), 0, false);
        else if (c == "reset") game_reset(nullptr, number(1));
        else if (c == "match") {
            DirectMatch m{};
            m.mode = number(0); m.map = number(0);
            in >> w;
            for (int k = 0; k < 4; ++k) m.control[k] = w[k] - '0';
            m.seed = number(1);
            game_direct(m);
        } else if (c == "where") { for (const CPlayer* p : players) log("player %d %d %d", p->getGlobalID(), static_cast<int>(p->centerX()), static_cast<int>(p->centerY())); }
        else if (c == "speed") {                       // since the last time
            uint32_t n = 0, sum = 0;
            for (const uint32_t k : took) n += k;
            for (int ms = 0; ms < 64; ++ms) { if (sum < n / 2 && sum + took[ms] >= n / 2) log("speed %u frames, half under %d ms", n, ms + 1); if (sum < n * 95 / 100 && sum + took[ms] >= n * 95 / 100) log("speed 95 %% under %d ms", ms + 1); sum += took[ms]; }
            for (int ms = 24; ms < 64; ++ms) if (took[ms]) log("speed %d ms: %u", ms, took[ms]);
            static unsigned calls, quads, loads;
            if (n) log("speed %u draw calls and %u rectangles a frame, %u pictures loaded", (drawCalls - calls) / n, (quadsDrawn - quads) / n, uploads - loads);
            calls = drawCalls; quads = quadsDrawn; loads = uploads;
            std::fill(std::begin(took), std::end(took), 0u);
        } else if (c == "room") {
            log("room %d %u stalls %u", room::roomStep(), room::roomTick(), smw::net::stats().stalls);
            for (const auto& l : linkedStates) if (l.tick) log("tick %u %08x", l.tick, l.digest);
        } else if (c == "places") uiPlaces();
        else if (c == "state") log("digest %08x", game_digest());
        else if (c == "sweep") {                       // <first> <step> <frames> <maps from there>: as in src/host/main.cpp
            const int first = number(0), step = number(1), n = number(400), end = first + number(9999);
            for (int m = first; m < std::min(end, game_mapCount()); m += step) {
                DirectMatch d{ (m * 5 + m / 28) % 28, m, 0, { 2, 2, 2, 2 }, static_cast<unsigned>(m + 1) };
                game_direct(d);
                frames(n, 0, false);
                log("sweep %d %d %08x", m, d.mode, game_digest());
            }
        } else if (c == "game") { in >> w; frames(1, 0, true); savePicture(w.c_str(), true); }
        else if (c == "page") {
            UI_Page p;
            if (!ui_page(p)) { log("page none"); continue; }
            std::string all = "page [" + p.title + "]";
            for (const UI_Cell& k : p.cells) all += " " + (k.selected ? std::string(">") : "") + k.owner + k.label + (k.value.empty() ? "" : "=" + k.value);
            log("%s (%s) {%s}", all.c_str(), p.hint.c_str(), p.notice.c_str());
        } else log("unknown command %s", c.c_str());
    }
    log("done");
}
} // namespace

void javaMusic(int serial, int64_t offset, int64_t length, bool loop, int volume) { env()->CallStaticVoidMethod(activity, musicPlay, serial, static_cast<jlong>(offset), static_cast<jlong>(length), static_cast<jboolean>(loop), volume); }
void javaMusicControl(int what, int volume) { env()->CallStaticVoidMethod(activity, musicControl, what, volume); }
} // namespace droid

namespace room {
void showNow() {}                                      // drawn with the next frame
void showFrame() {
    droid::skipping = false;
    droid::showGame();
    game_frame();
    plat::present();
}
uint32_t clock() { return smw::net::link::frames() * 40503u ^ static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&droid::vm)); }
uint16_t padOf(uint32_t held, uint32_t touched) {
    const uint32_t b = held & 0xFFF;
    if (touched && !plat::isTap(static_cast<uint16_t>(touched))) return static_cast<uint16_t>(plat::isTap(static_cast<uint16_t>(b | touched)) ? touched : b | touched);
    if (touched && !b) return static_cast<uint16_t>(touched);
    return static_cast<uint16_t>(plat::isTap(static_cast<uint16_t>(b)) ? b & ~plat::BTN_TAP : b);
}
}
namespace plat {
void requestLink() { droid::link_ = true; }
bool linkRequested() { return droid::link_.exchange(false); }
}

using namespace droid;
#define JAVA(type, name) extern "C" JNIEXPORT type JNICALL Java_dev_supermariowar_game_MainActivity_##name

JAVA(void, nativeInit)(JNIEnv* e, jclass c, jint fd, jlong offset, jstring folder, jstring name) {
    if (started) return;                               // the activity is new, the game goes on
    e->GetJavaVM(&vm);
    activity = static_cast<jclass>(e->NewGlobalRef(c));
    musicPlay = e->GetStaticMethodID(c, "musicPlay", "(IJJZI)V");
    musicControl = e->GetStaticMethodID(c, "musicControl", "(II)V");
    const char* f = e->GetStringUTFChars(folder, nullptr);
    const char* n = e->GetStringUTFChars(name, nullptr);
    if (!openPack(fd, offset, f)) plat::fatal("The game's data is missing.");
    lanName(n);
    e->ReleaseStringUTFChars(folder, f);
    e->ReleaseStringUTFChars(name, n);
}
JAVA(void, nativeSurface)(JNIEnv*, jclass) {
    newSurface();
    if (started) return;
    started = true;
    startAudio();
    game_start();
    plat::preloadSounds();
}
JAVA(void, nativeResize)(JNIEnv*, jclass, jint w, jint h, jfloat density, jint left, jint top, jint right, jint bottom) {
    const float insets[4] = { static_cast<float>(left), static_cast<float>(top), static_cast<float>(right), static_cast<float>(bottom) };
    uiResize(w, h, density, insets);
}
// The screen is about to show a frame at this time. False: the game was left with "Exit".
JAVA(jboolean, nativeFrame)(JNIEnv*, jclass, jlong nanos) {
    constexpr int64_t TICK = 1000000000ll / 60;
    static int64_t last, due;
    {
        std::string words;
        { std::lock_guard hold(commandLock); words.swap(command); }
        if (!words.empty()) { run(words); last = 0; }
    }
    const int64_t began = nanoseconds();
    int64_t passed = last ? nanos - last : TICK;
    last = nanos;
    if (passed > TICK - 1500000 && passed < TICK + 1500000) passed = TICK;   // a 60 Hz screen sets the pace
    due = std::min(due + passed, 3 * TICK);            // after a long frame: catch up a little, not all
    bool goesOn = true;
    while (due >= TICK - 1000 && goesOn) {
        due -= TICK;
        goesOn = tick(due < TICK - 1000);
    }
    uiDraw();
    ++took[std::min<int64_t>(63, (nanoseconds() - began) / 1000000)];
    return goesOn;
}
JAVA(void, nativeTouch)(JNIEnv*, jclass, jint action, jint id, jfloat x, jfloat y) { uiTouch(action, id, x, y); }
JAVA(void, nativeBack)(JNIEnv*, jclass) { uiBack(); }
JAVA(void, nativeControllers)(JNIEnv*, jclass, jint count) {
    if (count < controllerCount) wantsPause = true;    // one is gone: its player should not just stand there
    controllerCount = std::clamp(count, 0, 3);
    if (!count) uiController(false);
}
JAVA(void, nativeController)(JNIEnv*, jclass, jint which, jint held) {
    if (which < 0 || which > 3) return;
    controllers[which] = static_cast<uint32_t>(held);
    if (held) uiController(true);
}
JAVA(void, nativeActive)(JNIEnv*, jclass, jboolean active) {   // on the drawing thread
    if (!started) return;
    pauseAudio(!active);
    if (!active) wantsPause = true;
}
JAVA(void, nativeMusicDone)(JNIEnv*, jclass, jint serial) { musicDone(serial); }
JAVA(void, nativeCommand)(JNIEnv* e, jclass, jstring words) {
    const char* w = e->GetStringUTFChars(words, nullptr);
    { std::lock_guard hold(commandLock); command = w; }
    e->ReleaseStringUTFChars(words, w);
}
JAVA(void, nativePeer)(JNIEnv* e, jclass, jstring address, jint port, jint listen) {
    const char* a = e->GetStringUTFChars(address, nullptr);
    lanPeer(a, port, listen);
    e->ReleaseStringUTFChars(address, a);
}
