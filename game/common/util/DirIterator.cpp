#include "DirIterator.h"

#include "plat/Files.hpp"

#include <algorithm>

std::optional<std::filesystem::path> DirIterator::next()
{
    if (m_index >= m_names.size())
        return std::nullopt;
    return m_dir / m_names[m_index++];
}

FilesIterator::FilesIterator(const std::filesystem::path& path, std::vector<std::string> extensions)
{
    m_dir = path;
    m_names = plat::list(path.string(), false);
    if (!extensions.empty()) {
        std::erase_if(m_names, [&](const std::string& name) {
            return std::none_of(extensions.cbegin(), extensions.cend(),
                [&](const std::string& ext) { return name.ends_with(ext); });
        });
    }
}

SubdirsIterator::SubdirsIterator(const std::filesystem::path& path)
{
    m_dir = path;
    m_names = plat::list(path.string(), true);
}
