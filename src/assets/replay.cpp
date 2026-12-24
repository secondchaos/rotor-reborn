#include "assets/replay.hpp"

namespace rcsc {

Replay decodeReplay(const WadRecord& record) {
    auto body = record.body;
    std::uint32_t snapshotSize = readU32(body, 0);
    if (snapshotSize != 0x560 || body.size() < 0x560 + 8) throw FormatError("replay: unexpected snapshot size");
    auto word = [&](size_t offset) { return fixed16ToFloat(static_cast<std::int32_t>(readU32(body, 4 + offset))); };
    Replay r;
    r.startPosition = {word(0x148), word(0x14C), word(0x150)};
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 3; ++col) r.startOrientation.m[row][col] = word(0x124 + static_cast<size_t>(row * 12 + col * 4));
    r.startOrientation.orthonormalize();
    r.startVelocity = {word(0x1EC), word(0x1F0), word(0x1F4)};
    // Records start at 0x560; the playback uses every second one.
    for (size_t offset = 0x560; offset + 8 <= body.size(); offset += 16) {
        ReplayTick t{body[offset + 4], body[offset + 5], body[offset + 6], body[offset + 7]};
        r.ticks.push_back(t);
    }
    return r;
}

} // namespace rcsc
