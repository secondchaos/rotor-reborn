#include "assets/psx_audio.hpp"

#include <algorithm>
#include <format>

namespace rcsc {
namespace {

// Prediction filters of the SPU ADPCM format (coefficients / 64).
constexpr int kFilterPositive[5] = {0, 60, 115, 98, 122};
constexpr int kFilterNegative[5] = {0, 0, -52, -55, -60};

constexpr std::uint8_t kFlagLoopEnd = 0x01;
constexpr std::uint8_t kFlagRepeat = 0x02;
constexpr std::uint8_t kFlagLoopStart = 0x04;

} // namespace

DecodedAdpcm decodePsxAdpcm(std::span<const std::uint8_t> data) {
    DecodedAdpcm out;
    out.samples.reserve(data.size() / 16 * 28);
    int previous1 = 0, previous2 = 0;
    for (size_t block = 0; block + 16 <= data.size(); block += 16) {
        int shift = data[block] & 0x0F;
        int filter = std::min((data[block] >> 4) & 0x0F, 4);
        std::uint8_t flags = data[block + 1];
        if (flags & kFlagLoopStart) out.loopStart = static_cast<int>(out.samples.size());
        if (shift > 12) shift = 9; // reserved values behave like 9 on hardware
        for (int i = 0; i < 28; ++i) {
            std::uint8_t byte = data[block + 2 + static_cast<size_t>(i / 2)];
            int nibble = (i & 1) ? (byte >> 4) : (byte & 0x0F);
            int value = static_cast<std::int16_t>(nibble << 12) >> shift; // sign extend 4 bit
            value += (previous1 * kFilterPositive[filter] + previous2 * kFilterNegative[filter] + 32) / 64;
            value = std::clamp(value, -32768, 32767);
            previous2 = previous1;
            previous1 = value;
            out.samples.push_back(static_cast<std::int16_t>(value));
        }
        if (flags & kFlagLoopEnd) {
            out.loops = (flags & kFlagRepeat) != 0;
            break;
        }
    }
    return out;
}

std::vector<BankSound> decodeSoundBank(const WadRecord& record) {
    auto body = record.body;
    if (body.size() < 0x1C || readFixedString(body, 0, 4) != "HBNS") throw FormatError("sound bank: missing HBNS header");
    std::uint32_t dataOffset = readU32(body, 0x08);
    std::uint32_t count = readU32(body, 0x10);
    std::uint32_t dataSize = readU32(body, 0x14);
    constexpr size_t kEntrySize = 0x30, kFirstEntry = 0x18;
    if (count > 1000 || dataOffset > body.size() || kFirstEntry + count * kEntrySize > dataOffset)
        throw FormatError("sound bank: bad header");
    // The sample data starts with its own 28 byte "DBNS" header; sound
    // offsets are relative to the end of that header.
    constexpr std::uint32_t kDataHeader = 0x1C;
    if (dataOffset + kDataHeader > body.size() || readFixedString(body, dataOffset, 4) != "DBNS")
        throw FormatError("sound bank: missing DBNS data header");
    dataOffset += kDataHeader;
    dataSize = std::min<std::uint32_t>(dataSize, static_cast<std::uint32_t>(body.size() - dataOffset));
    auto samples = body.subspan(dataOffset, dataSize);

    std::vector<BankSound> sounds;
    std::vector<std::uint32_t> offsets;
    for (std::uint32_t i = 0; i < count; ++i) offsets.push_back(readU32(body, kFirstEntry + i * kEntrySize + 0x04));
    for (std::uint32_t i = 0; i < offsets.size(); ++i) {
        size_t e = kFirstEntry + static_cast<size_t>(i) * kEntrySize;
        BankSound s;
        s.id = static_cast<int>(readU32(body, e));
        s.sampleRate = spuPitchToRate(readU16(body, e + 0x0C));
        s.name = readFixedString(body, e + 0x1C, 6);
        std::uint32_t start = offsets[i];
        if (start >= samples.size()) continue;
        // A sound ends at its loop-end block; limit the scan to the next sound.
        std::uint32_t end = static_cast<std::uint32_t>(samples.size());
        for (std::uint32_t o : offsets)
            if (o > start) end = std::min(end, o);
        s.audio = decodePsxAdpcm(samples.subspan(start, end - start));
        if (s.sampleRate <= 0) s.sampleRate = 22050;
        sounds.push_back(std::move(s));
    }
    return sounds;
}

MusicTrack decodeMusic(const WadRecord& record) {
    auto body = record.body;
    if (body.size() < 0x30) throw FormatError("music: too small");
    MusicTrack track;
    track.sampleRate = static_cast<int>(readU32(body, 0));
    std::uint32_t tableOffset = readU32(body, 0x08);
    std::uint32_t count = readU32(body, 0x18);
    if (track.sampleRate < 4000 || track.sampleRate > 48000 || count == 0 || count > 16)
        throw FormatError(std::format("music: implausible header (rate {}, {} segments)", track.sampleRate, count));
    for (std::uint32_t i = 0; i < count; ++i) {
        std::uint32_t descriptor = readU32(body, tableOffset + 4 * i);
        std::uint32_t offset = readU32(body, descriptor + 0x10);
        std::uint32_t size = readU32(body, descriptor + 0x14);
        if (offset >= body.size()) throw FormatError("music: segment outside the record");
        size = std::min<std::uint32_t>(size, static_cast<std::uint32_t>(body.size() - offset));
        track.segments.push_back(decodePsxAdpcm(body.subspan(offset, size)));
    }
    return track;
}

} // namespace rcsc
