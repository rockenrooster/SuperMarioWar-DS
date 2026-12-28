// The game's data pack: one read-only archive with every file of the original
// that the port uses, in converted or original form.
// DS: data.pak inside the ROM. PC tests: the same file on disk.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace plat {
struct FileInfo { uint32_t offset, size; };

bool openPack();                                       // once, at start
bool find(std::string_view path, FileInfo& out);
bool isDirectory(std::string_view path);
// Names (not paths) of the files or subdirectories of a directory, sorted.
std::vector<std::string> list(std::string_view directory, bool directories);
bool read(uint32_t offset, void* to, uint32_t size);   // raw pack read (implemented by the platform)
std::vector<uint8_t> load(std::string_view path);      // empty if missing

// Line reader with the semantics of fgets and std::getline.
class TextFile {
public:
    TextFile() = default;
    explicit TextFile(std::string_view path);
    explicit operator bool() const { return ok_; }
    bool line(std::string& out);                       // without the '\n'
    char* gets(char* buffer, int size);                // like fgets
private:
    std::vector<uint8_t> data_;
    size_t at_ = 0;
    bool ok_ = false;
};

// Settings: the only thing the game writes.
bool loadSettings(std::vector<uint8_t>& out);
bool saveSettings(const std::vector<uint8_t>& data);   // false: they could not be written

[[noreturn]] void fatal(const char* message);          // shows the text and stops
[[noreturn]] void fatal(const std::string& message);
}
