#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>


class DirIterator {
public:
    std::optional<std::filesystem::path> next();

protected:
    std::filesystem::path m_dir;
    std::vector<std::string> m_names;
    size_t m_index = 0;
};


/// Iterates over the files inside a directory of the data pack, by name.
class FilesIterator : public DirIterator {
public:
    FilesIterator(const std::filesystem::path& path, std::vector<std::string> extensions = {});
};


/// Iterates over the subdirectories inside a directory of the data pack, by name.
class SubdirsIterator : public DirIterator  {
public:
    SubdirsIterator(const std::filesystem::path& path);
};
