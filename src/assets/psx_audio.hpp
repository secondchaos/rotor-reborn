#pragma once
// Original audio formats:
//  * PSX SPU ADPCM (16 byte blocks of 28 samples, documented in psx-spx)
//  * sound effect banks (WAD record type 2524, "HBNS" header)
//  * music (WAD record type 2600): one or more long ADPCM segments
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "assets/wad_file.hpp"

namespace rcsc {

struct DecodedAdpcm {
    std::vector<std::int16_t> samples;
    int loopStart = -1; ///< sample index of the block with the "loop start" flag
    bool loops = false; ///< the last block requests a jump back to the loop start
};

/// Decodes PSX SPU ADPCM until the end of the data or a block with the
/// "loop end" flag.
DecodedAdpcm decodePsxAdpcm(std::span<const std::uint8_t> data);

/// Converts an SPU pitch value (0x1000 = 44100 Hz) to a sample rate.
inline int spuPitchToRate(int pitch) { return pitch * 44100 / 4096; }

struct BankSound {
    std::string name;     ///< e.g. "CLICK", "CRASHC1"
    int id = 0;           ///< number used by the game logic
    int sampleRate = 22050;
    DecodedAdpcm audio;
};

/// HBNS sound bank layout (offsets relative to the record body):
///   0x00 char[4] "HBNS", u16 1, u16 100
///   0x08 u32 offset of the sample data (starts with a 28 byte "DBNS" header)
///   0x0C u32 unknown, 0x10 u32 entry count N, 0x14 u32 sample data size
///   0x18 N entries of 48 bytes:
///        +0x00 u32 sound id (number used by the game logic)
///        +0x04 u32 sample offset (relative to the sample data)
///        +0x08 u32 unknown (3)
///        +0x0C u16 SPU pitch, u16 volume left, u16 volume right, u16 ADSR1, u16 ADSR2
///        +0x1C char[6] name, u16 unknown
///        +0x24 3 x u32 unknown (envelope parameters)
std::vector<BankSound> decodeSoundBank(const WadRecord& record);

struct MusicTrack {
    int sampleRate = 12000;
    std::vector<DecodedAdpcm> segments; ///< first = intro, last one loops
};

/// Music layout (offsets relative to the record body):
///   0x00 u32 sample rate, 0x04 u32 offset of the play order list,
///   0x08 u32 offset of the segment table (list of descriptor offsets),
///   0x18 u32 segment count; descriptor = 4 x u32 0, u32 data offset, u32 data size.
MusicTrack decodeMusic(const WadRecord& record);

} // namespace rcsc
