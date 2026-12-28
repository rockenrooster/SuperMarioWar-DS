// The data pack: data.pak in the ROM's file system. Calico finds the ROM through the
// loader's argv (flashcarts) or reads the card directly (emulators).
#include "ds/Ds.hpp"
#include <calico/nds/nitrorom.h>
#include <fat.h>
#include <stdio.h>
#include <string.h>

namespace ds {
namespace {
NitroRom* rom;
int pack = -1;
bool storage;                                          // a flashcart's memory card is there
constexpr const char* SETTINGS = "SuperMarioWar.sav";
}

void openCard() {
    storage = fatInitDefault();
    rom = nitroromGetSelf();
    if (rom) pack = nitroromResolvePath(rom, NITROROM_ROOT_DIR, "data.pak");
    if (pack < 0)
        plat::fatal("The game's data is missing.\n\nStart the ROM with a loader that\npasses its path (argv), such as\nhbmenu or TWiLight Menu++.");
    if (!plat::openPack()) plat::fatal("The game's data is damaged.");
}

namespace {
// LZ4 block format. Ends when the target is full: a few bytes of padding may follow.
void lz4(const uint8_t* s, uint8_t* d, const uint8_t* full) {
    while (d < full) {
        const unsigned token = *s++;
        unsigned n = token >> 4;
        if (n == 15) { unsigned b; do n += b = *s++; while (b == 255); }
        memcpy(d, s, n);
        d += n; s += n;
        if (d >= full) return;
        const unsigned back = s[0] | s[1] << 8;
        s += 2;
        n = token & 15;
        if (n == 15) { unsigned b; do n += b = *s++; while (b == 255); }
        n += 4;
        const uint8_t* from = d - back;
        if (back >= n) { memcpy(d, from, n); d += n; }
        else while (n--) *d++ = *from++;
    }
}
}

std::vector<uint8_t> unpack(const std::string& file, int part) {
    plat::FileInfo f;
    if (!plat::find(file + ".gfx", f)) plat::fatal("No pictures for " + file);
    uint32_t e[4] = {};
    plat::read(f.offset + part * 8, e, part == LAST_PART ? 8 : 16);
    std::vector<uint8_t> out(e[1]);
    if (!e[1]) return out;
    const uint32_t end = part == LAST_PART ? f.size : e[2];
    std::vector<uint8_t> packed(end - e[0]);
    plat::read(f.offset + e[0], packed.data(), packed.size());
    lz4(packed.data(), out.data(), out.data() + out.size());
    return out;
}
} // namespace ds

namespace plat {
bool read(uint32_t offset, void* to, uint32_t size) {
    return nitroromReadFile(ds::rom, ds::pack, offset, to, size);
}
bool loadSettings(std::vector<uint8_t>& out) {
    if (!ds::storage) return false;
    FILE* f = fopen(ds::SETTINGS, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    out.resize(n > 0 && n < 65536 ? n : 0);
    fseek(f, 0, SEEK_SET);
    const bool ok = !out.empty() && fread(out.data(), 1, out.size(), f) == out.size();
    fclose(f);
    return ok;
}
bool saveSettings(const std::vector<uint8_t>& data) {
    static std::vector<uint8_t> last;                  // the game saves before every match; write changes only
    if (!ds::storage) return false;
    if (data == last) return true;
    FILE* f = fopen(ds::SETTINGS, "wb");
    if (!f) return false;
    const bool written = fwrite(data.data(), 1, data.size(), f) == data.size();
    if (fclose(f) || !written) { last.clear(); return false; }
    last = data;
    return true;
}
}
