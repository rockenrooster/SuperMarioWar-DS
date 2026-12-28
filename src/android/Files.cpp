// The data pack lies uncompressed in the APK; the settings are a file of the app's own folder.
#include "android/Android.hpp"
#include <android/log.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <unistd.h>

namespace droid {
namespace {
int fd = -1;
int64_t start;
std::string folder;
}
void log(const char* format, ...) {
    va_list a;
    va_start(a, format);
    __android_log_vprint(ANDROID_LOG_INFO, "smw", format, a);
    va_end(a);
}
bool openPack(int file, int64_t offset, const char* where) {
    fd = file;
    start = offset;
    folder = where;
    return plat::openPack();
}
int packFd() { return fd; }
int64_t packStart() { return start; }
}

namespace plat {
using namespace droid;
bool read(uint32_t offset, void* to, uint32_t size) {
    auto* p = static_cast<char*>(to);
    int64_t at = start + offset;
    while (size) {
        const ssize_t n = pread64(fd, p, size, at);
        if (n <= 0) return false;
        p += n; at += n; size -= n;
    }
    return true;
}
bool loadSettings(std::vector<uint8_t>& out) {
    FILE* f = fopen((folder + "/settings.bin").c_str(), "rb");
    if (!f) return false;
    out.resize(65536);
    out.resize(fread(out.data(), 1, out.size(), f));
    fclose(f);
    return !out.empty();
}
bool saveSettings(const std::vector<uint8_t>& data) {
    // Into a second file first: the app may be stopped at any moment
    static std::vector<uint8_t> last;
    if (data == last) return true;
    const std::string to = folder + "/settings.bin", part = to + ".new";
    FILE* f = fopen(part.c_str(), "wb");
    if (!f) return false;
    const bool written = fwrite(data.data(), 1, data.size(), f) == data.size();
    if (fclose(f) || !written || rename(part.c_str(), to.c_str())) return false;
    last = data;
    return true;
}
void fatal(const char* message) {
    __android_log_print(ANDROID_LOG_FATAL, "smw", "%s", message);
    abort();
}
}
