#include "assets/byte_reader.hpp"

#include <format>

namespace rcsc {

void ByteReader::require(size_t count) const {
    if (pos_ > data_.size() || data_.size() - pos_ < count)
        throw FormatError(std::format("read of {} bytes at offset {} exceeds buffer of {} bytes", count, pos_,
                                      data_.size()));
}

void ByteReader::seek(size_t offset) {
    if (offset > data_.size()) throw FormatError(std::format("seek to {} beyond end ({})", offset, data_.size()));
    pos_ = offset;
}

std::uint8_t ByteReader::u8() {
    require(1);
    return data_[pos_++];
}

std::uint16_t ByteReader::u16() {
    require(2);
    std::uint16_t v = readU16(data_, pos_);
    pos_ += 2;
    return v;
}

std::uint32_t ByteReader::u32() {
    require(4);
    std::uint32_t v = readU32(data_, pos_);
    pos_ += 4;
    return v;
}

std::string ByteReader::fixedString(size_t length) {
    require(length);
    std::string s = readFixedString(data_, pos_, length);
    pos_ += length;
    return s;
}

std::span<const std::uint8_t> ByteReader::bytes(size_t count) {
    require(count);
    auto s = data_.subspan(pos_, count);
    pos_ += count;
    return s;
}

std::uint32_t readU32(std::span<const std::uint8_t> d, size_t o) {
    if (o + 4 > d.size()) throw FormatError("readU32 out of range");
    return static_cast<std::uint32_t>(d[o]) | (static_cast<std::uint32_t>(d[o + 1]) << 8) |
           (static_cast<std::uint32_t>(d[o + 2]) << 16) | (static_cast<std::uint32_t>(d[o + 3]) << 24);
}

std::uint16_t readU16(std::span<const std::uint8_t> d, size_t o) {
    if (o + 2 > d.size()) throw FormatError("readU16 out of range");
    return static_cast<std::uint16_t>(d[o] | (d[o + 1] << 8));
}

std::string readFixedString(std::span<const std::uint8_t> d, size_t o, size_t length) {
    if (o + length > d.size()) throw FormatError("string field out of range");
    std::string s;
    for (size_t i = 0; i < length && d[o + i] != 0; ++i) s.push_back(static_cast<char>(d[o + i]));
    return s;
}

} // namespace rcsc
