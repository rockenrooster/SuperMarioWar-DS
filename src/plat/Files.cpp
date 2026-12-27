#include "plat/Files.hpp"
#include "filesystem"
#include <algorithm>
#include <cstring>

namespace plat {
namespace {
// Pack layout: "SMWP", entry count, name bytes; entries sorted by name; names.
struct Header { char magic[4]; uint32_t count, nameBytes, spare; };
struct Entry { uint32_t name, offset, size; };         // size ~0: directory
std::vector<Entry> entries;
std::vector<char> names;

std::string_view clean(std::string_view p) {
    while (p.starts_with("./")) p.remove_prefix(2);
    while (p.ends_with('/')) p.remove_suffix(1);
    return p;
}
const Entry* lookup(std::string_view path) {
    path = clean(path);
    auto it = std::lower_bound(entries.begin(), entries.end(), path,
        [](const Entry& e, std::string_view p) { return std::string_view(&names[e.name]) < p; });
    return it != entries.end() && std::string_view(&names[it->name]) == path ? &*it : nullptr;
}
} // namespace

bool openPack() {
    Header h;
    if (!read(0, &h, sizeof h) || memcmp(h.magic, "SMWP", 4)) return false;
    entries.resize(h.count);
    names.resize(h.nameBytes);
    return read(sizeof h, entries.data(), h.count * sizeof(Entry))
        && read(sizeof h + h.count * sizeof(Entry), names.data(), h.nameBytes);
}
bool find(std::string_view path, FileInfo& out) {
    const Entry* e = lookup(path);
    if (!e || e->size == ~0u) return false;
    out = { e->offset, e->size };
    return true;
}
bool isDirectory(std::string_view path) {
    const Entry* e = lookup(path);
    return e && e->size == ~0u;
}
std::vector<std::string> list(std::string_view directory, bool directories) {
    const std::string prefix = std::string(clean(directory)) + '/';
    std::vector<std::string> out;
    auto it = std::lower_bound(entries.begin(), entries.end(), prefix,
        [](const Entry& e, const std::string& p) { return std::string_view(&names[e.name]) < p; });
    for (; it != entries.end(); ++it) {
        std::string_view n(&names[it->name]);
        if (!n.starts_with(prefix)) break;
        n.remove_prefix(prefix.size());
        if (n.find('/') == n.npos && (it->size == ~0u) == directories) out.emplace_back(n);
    }
    return out;
}
std::vector<uint8_t> load(std::string_view path) {
    FileInfo f;
    std::vector<uint8_t> v;
    if (!find(path, f)) return v;
    v.resize(f.size);
    if (f.size && !read(f.offset, v.data(), f.size)) v.clear();
    return v;
}

TextFile::TextFile(std::string_view path) {
    FileInfo f;
    ok_ = find(path, f);
    if (ok_) data_ = load(path);
}
bool TextFile::line(std::string& out) {
    out.clear();
    if (at_ >= data_.size()) return false;
    while (at_ < data_.size()) {
        const char c = static_cast<char>(data_[at_++]);
        if (c == '\n') break;
        out += c;
    }
    return true;
}
char* TextFile::gets(char* buffer, int size) {
    if (at_ >= data_.size()) return nullptr;
    int n = 0;
    while (n < size - 1 && at_ < data_.size())
        if ((buffer[n++] = static_cast<char>(data_[at_++])) == '\n') break;
    buffer[n] = 0;
    return buffer;
}
void fatal(const std::string& message) { fatal(message.c_str()); }
}

namespace std::filesystem {
bool exists(const path& p) { plat::FileInfo f; return plat::find(p.string(), f) || plat::isDirectory(p.string()); }
bool is_directory(const path& p) { return plat::isDirectory(p.string()); }
}
