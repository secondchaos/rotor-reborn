#pragma once
// Bounds checked little endian reader over an in-memory byte buffer.
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace rcsc {

using Bytes = std::vector<std::uint8_t>;

/// Thrown whenever a file does not match the expected layout.
class FormatError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class ByteReader {
public:
    explicit ByteReader(std::span<const std::uint8_t> data, size_t offset = 0) : data_(data), pos_(offset) {}

    size_t position() const { return pos_; }
    size_t size() const { return data_.size(); }
    size_t remaining() const { return pos_ <= data_.size() ? data_.size() - pos_ : 0; }
    void seek(size_t offset);
    void skip(size_t count) { seek(pos_ + count); }

    std::uint8_t u8();
    std::uint16_t u16();
    std::int16_t s16() { return static_cast<std::int16_t>(u16()); }
    std::uint32_t u32();
    std::int32_t s32() { return static_cast<std::int32_t>(u32()); }
    /// Reads a fixed size, zero padded string field.
    std::string fixedString(size_t length);
    std::span<const std::uint8_t> bytes(size_t count);

private:
    void require(size_t count) const;

    std::span<const std::uint8_t> data_;
    size_t pos_;
};

/// Little endian helpers for raw buffers.
std::uint32_t readU32(std::span<const std::uint8_t> data, size_t offset);
std::uint16_t readU16(std::span<const std::uint8_t> data, size_t offset);
/// Interprets a zero terminated string inside a fixed size field.
std::string readFixedString(std::span<const std::uint8_t> data, size_t offset, size_t length);

} // namespace rcsc
