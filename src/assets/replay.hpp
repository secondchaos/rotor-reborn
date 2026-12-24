#pragma once
// Demo replay ("VCR REPLAY" record, type 9876, in level3c.wad).
// Layout (docs/REPLAY_FORMAT.md):
//   0x000 u32 0x560 (size of the helicopter state snapshot)
//   0x004 0x560 byte snapshot of the helicopter object (position +0x148,
//         orientation +0x124, velocity +0x1EC, all 16.16)
//   0x560 8 byte input records: u32 buttons (not replayed), u8 RX, RY, LX, LY;
//         two records per 25 Hz tick (identical pairs).
#include <cstdint>
#include <vector>

#include "assets/wad_file.hpp"
#include "core/math.hpp"

namespace rcsc {

struct ReplayTick {
    std::uint8_t rightX = 128, rightY = 128, leftX = 128, leftY = 128;
};

struct Replay {
    Vec3 startPosition;
    Mat3 startOrientation;
    Vec3 startVelocity;
    std::vector<ReplayTick> ticks; ///< one per simulation step
};

Replay decodeReplay(const WadRecord& record);

} // namespace rcsc
