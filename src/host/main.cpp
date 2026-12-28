// Drives the game on the PC.  smw.exe <data folder> [commands]; each command is
//   press <buttons> [n]   hold the buttons for n frames (4), then let go for 4
//   tap <cell> <what>     touch a cell of the lower screen: 0 choose, 1 left arrow, 2 right arrow, 3 back
//   run <n>               n frames without buttons
//   shot <file.bmp>       save the screen as the last frame drew it
//   match <mode> <map> <control> [seed]   control: 4 digits, 0 nobody 1 player 2 computer
//   trace <n>             n frames, the digest after each
//   reset <seed>          back to the main menu, as if just started
//   state                 digest
//   page                  the lower screen's page as text
//   tile                  where the player on the world map stands
//   from <minor>          restart with the settings as version 2.<minor> would have written them
//   link                  back to the main menu as two linked consoles, the other one is Ann's
//   as <0 or 1>           whose buttons the next commands press; the page is that console's too
//   see <0 or 1>          only the page
//   sweep <first> <step> <frames>   four computer players on every <step>th map, modes in turn
//   monkey <frames> <seed>          random buttons and touches
//   record <file>         from now on note how the pictures are cut; written at the end
//   bake <first> <step>   pictures of every <step>th map to standard output
//   heap                  bytes and blocks the game has allocated
//   leaks <file>          twice: from the first time on, note who allocates; then write what is left
//   time                  milliseconds since the last one
// Buttons: A B X Y L R S(tart) E(select) u d l r, T U touch the lower screen left, right, for example "rA".
#include "host/Host.hpp"
#include "plat/Pads.hpp"
#include "smw/main.h"
#include "ui/Cells.h"
#include "world.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

static uint16_t buttons(const char* s) {
    static const char names[] = "ABESrludRLXYTU";
    uint16_t b = 0;
    for (; *s; ++s) if (const char* p = strchr(names, *s)) b |= 1 << (p - names);
    return b;
}
extern WorldMap g_worldmap;
static int presser;                                    // the console with the buttons

static void frames(int n, uint16_t held, bool drawLast) {
    plat::pads[0] = plat::pads[1] = 0;
    plat::pads[presser] = held;
    for (int i = 0; i < n; ++i) {
        host::rendering = drawLast && i == n - 1;
        if (host::rendering) host::clearScreen();
        game_frame();
        if (game_finished()) game_continue();
        plat::present();
    }
}

static std::string recordTo;

void bakeMaps(int first, int step);                    // Bake.cpp

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) return 2;
    host::open(argv[1]);
    game_start();
    auto t = std::chrono::steady_clock::now();
    for (int i = 2; i < argc; ++i) {
        const std::string c = argv[i];
        const auto next = [&] { return i + 1 < argc ? argv[++i] : ""; };
        if (c == "press") {
            const uint16_t b = buttons(next());
            const int n = i + 1 < argc && isdigit(argv[i + 1][0]) ? atoi(next()) : 4;
            frames(n, b, false);
            frames(4, 0, false);
        } else if (c == "tap") {
            const int cell = atoi(next());
            frames(4, plat::tap(cell, atoi(next())), false);
            frames(4, 0, false);
        } else if (c == "run") frames(atoi(next()), 0, false);
        else if (c == "shot") { frames(1, 0, true); host::savePicture(next(), host::screen, plat::SCREEN_W, plat::SCREEN_H); }
        else if (c == "match") {
            DirectMatch m{};
            m.mode = atoi(next()); m.map = atoi(next());
            const char* who = next();
            for (int k = 0; k < 4; ++k) m.control[k] = who[k] - '0';
            m.seed = i + 1 < argc && isdigit(argv[i + 1][0]) ? atoi(next()) : 1;
            game_direct(m);
        } else if (c == "maps") for (int m = 0; m < game_mapCount(); ++m) printf("%d %s\n", m, game_mapName(m));
        else if (c == "reset") game_reset(nullptr, atoi(next()));
        else if (c == "state") printf("digest %08x\n", game_digest());
        else if (c == "page") {
            UI_Page p;
            if (!ui_page(p)) { printf("page none\n"); continue; }
            printf("page [%s]", p.title.c_str());
            for (const UI_Cell& k : p.cells) printf(" %s%s%s%s%s", k.selected ? ">" : "", k.owner.c_str(), k.label.c_str(), k.value.empty() ? "" : "=", k.value.c_str());
            printf(" (%s) %s{%s}\n", p.hint.c_str(), p.alert ? "!" : "", p.notice.c_str());
        } else if (c == "tile") { const auto at = g_worldmap.GetPlayerCurrentTile(); printf("tile %d %d\n", at.x, at.y); }
        else if (c == "link") { plat::consoles = 2; plat::linked = true; strcpy(plat::otherName, "Ann"); game_reset(nullptr, 1); }
        else if (c == "from") {
            std::vector<uint8_t> s = game_settings();
            s[s[0] == 2 ? 4 : 7] = atoi(next());       // the second number of the version
            game_reset(&s, 1);
        } else if (c == "as") plat::thisConsole = presser = atoi(next());
        else if (c == "see") plat::thisConsole = atoi(next());
        else if (c == "heap") printf("heap %lld %lld\n", host::heapBytes, host::heapBlocks);
        else if (c == "leaks") { static bool on; on ? host::heapReport(next()) : (next(), host::heapTrace()); on = true; }
        else if (c == "sweep") {
            const int first = atoi(next()), step = atoi(next()), n = atoi(next());
            for (int m = first; m < game_mapCount(); m += step) {
                DirectMatch d{ (m * 5 + m / 28) % 28, m, 0, { 2, 2, 2, 2 }, static_cast<unsigned>(m + 1) };
                fprintf(stderr, "\rmap %d mode %d %-60s", m, d.mode, game_mapName(m));
                game_direct(d);
                frames(n, 0, false);
                printf("%d %d %08x %d\n", m, d.mode, game_digest(), host::worst.quads);
                host::worst = {};
            }
            fprintf(stderr, "\r%80s\r", "");
        } else if (c == "monkey") {
            const int n = atoi(next());
            unsigned r = atoi(next()) * 2654435761u + 1;
            int in[16] = {}, still = 0, longest = 0, played = 0;       // frames in each AppState; most frames without any change
            unsigned last = 0;
            for (int f = 0; f < n; f += 8) {
                r = r * 1664525 + 1013904223;
                const unsigned pick = r >> 20 & 15;
                // mostly directions and A; now and then the others
                static const uint16_t keys[16] = { 64, 128, 128, 16, 32, 1, 1, 1, 1, 128, 16, 2, 1024, 512, 256, 8 };
                // one in eight is a touch: some cell, chosen, changed or only selected
                frames(4, (r >> 24 & 7) ? keys[pick] : plat::tap(r >> 8 & 15, pick % 5 == 3 ? 0 : pick % 5), false);
                frames(4, 0, false);
                if (game_state() == 5 && (played += 8) > 1500) {   // a long match: leave it, there is more to see
                    for (const uint16_t b : { 4, 32, 1 }) { frames(4, b, false); frames(12, 0, false); }
                    played = 0;
                }
                const int s = game_state();
                if (s >= 0 && s < 16) in[s] += 8;
                const unsigned now = game_digest();
                still = now == last ? still + 8 : 0;
                if (still > longest) longest = still;
                last = now;
            }
            printf("monkey %d", longest);
            for (const int s : in) printf(" %d", s);
            printf("\n");
        } else if (c == "record") { host::recording = true; recordTo = next(); }
        else if (c == "summary") game_mapSummary();
        else if (c == "bake") { const int first = atoi(next()); bakeMaps(first, atoi(next())); }
        else if (c == "trace") for (int n = atoi(next()); n--;) { frames(1, 0, false); printf("%08x\n", game_digest()); }
        else if (c == "time") {
            const auto now = std::chrono::steady_clock::now();
            printf("%lld ms, most quads %d\n", static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(now - t).count()), host::worst.quads);
            t = now;
        } else { fprintf(stderr, "unknown command %s\n", c.c_str()); return 2; }
    }
    if (!recordTo.empty()) {
        FILE* f = fopen(recordTo.c_str(), "w");
        for (size_t i = 0; i < host::cuts.size(); ++i)
            for (const host::Cut& k : host::cuts[i]) fprintf(f, "%zu %d %d %d %d\n", i, k.x, k.y, k.w, k.h);
        fclose(f);
    }
}
