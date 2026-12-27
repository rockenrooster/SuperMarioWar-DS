#include "FileIO.h"

#include "plat/Files.hpp"

#include <algorithm>
#include <cstring>

BinaryFile::BinaryFile(const std::filesystem::path& path, const char*)
{
    plat::FileInfo info;
    m_open = plat::find(path.string(), info);
    if (m_open)
        m_data = plat::load(path.string());
}

void BinaryFile::read_raw(void* target, size_t size)
{
    if (m_data.size() - m_pos < size) {
        std::memset(target, 0, size);
        m_pos = m_data.size();
        m_failed = true;
        return;
    }
    std::memcpy(target, m_data.data() + m_pos, size);
    m_pos += size;
}

// Uses 32 bits to store the length of the string, then the text data,
// including a terminating null byte
std::string BinaryFile::read_string_long(size_t maxlen)
{
    const int stored_len = read_i32();
    if (stored_len <= 0)
        return {};

    const size_t data_len = std::min<size_t>(stored_len, maxlen);
    if (data_len == 0)
        return {};

    std::string text(data_len, '\0');
    read_raw(text.data(), data_len);

    // NOTE: The stored text always includes a terminating null byte
    text.pop_back();

    return text;
}
