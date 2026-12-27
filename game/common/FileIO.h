#pragma once

#include <stdint.h>
#include <string>
#include <filesystem>
#include <vector>


/// Reads a file of the data pack, or writes and reads a block of settings in memory.
class BinaryFile {
public:
    BinaryFile(const std::filesystem::path& path, const char* options);
    explicit BinaryFile(std::vector<uint8_t> data) : m_data(std::move(data)), m_open(true) {}

    bool is_open() const { return m_open; }
    void rewind() { m_pos = 0; }
    long pos() const { return m_pos; }
    bool failed() const { return m_failed; }
    const std::vector<uint8_t>& data() const { return m_data; }

    void write_u8(uint8_t v) { m_data.push_back(v); }
    void write_i16(int16_t v) { write_raw(&v, sizeof v); }
    void write_i32(int32_t v) { write_raw(&v, sizeof v); }
    void write_bool(bool v) { write_u8(v); }
    void write_raw(const void* p, size_t n) {
        const auto* b = static_cast<const uint8_t*>(p);
        m_data.insert(m_data.end(), b, b + n);
    }

    int8_t read_i8() { return static_cast<int8_t>(read_u8()); }
    uint8_t read_u8() { uint8_t v = 0; read_raw(&v, 1); return v; }
    int16_t read_i16() { int16_t v = 0; read_raw(&v, sizeof v); return v; }
    int32_t read_i32() { int32_t v = 0; read_raw(&v, sizeof v); return v; }
    bool read_bool() { return read_u8() != 0; }
    float read_float() { float v = 0; read_raw(&v, sizeof v); return v; }
    void read_i16_array(int16_t* p, size_t n) { read_raw(p, n * sizeof *p); }
    void read_i32_array(int32_t* p, size_t n) { read_raw(p, n * sizeof *p); }
    std::string read_string_long(size_t max_len);
    void read_raw(void* p, size_t n);

private:
    std::vector<uint8_t> m_data;
    size_t m_pos = 0;
    bool m_open = false;
    bool m_failed = false;
};
