#pragma once
// Read-only access to a PlayStation CD image (raw 2352 byte sectors as found
// in .bin/.cue dumps, or 2048 byte "cooked" .iso images) including a minimal
// ISO-9660 directory lookup.
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#include "assets/byte_reader.hpp"

namespace rcsc {

struct DiscFileEntry {
    std::string name; ///< upper case, without ";1" version suffix
    std::uint32_t firstSector = 0;
    std::uint32_t sizeBytes = 0;
    bool isDirectory = false;
};

class DiscImage {
public:
    static constexpr size_t kRawSectorSize = 2352;
    static constexpr size_t kUserDataSize = 2048;
    /// Mode 2 form 2 sectors (XA audio, video) carry this much payload incl. subheader.
    static constexpr size_t kMode2RawPayload = 2336;

    /// Opens a .cue (the referenced .bin is used), .bin or .iso file.
    bool open(const std::filesystem::path& path, std::string& errorMessage);

    /// 2048 byte user data of a mode 2 form 1 (or mode 1) sector.
    Bytes readSectorData(std::uint32_t sector);
    /// 2336 bytes following the sync+header (subheader + payload); raw images only.
    Bytes readSectorMode2Raw(std::uint32_t sector);
    /// Reads `byteCount` bytes of consecutive form 1 sectors.
    Bytes readData(std::uint32_t firstSector, size_t byteCount);

    std::uint32_t sectorCount() const { return sectorCount_; }
    bool isRaw() const { return sectorSize_ == kRawSectorSize; }

    /// Lists the root directory of the ISO-9660 file system.
    std::vector<DiscFileEntry> rootDirectory();
    std::optional<DiscFileEntry> findRootFile(const std::string& name);

private:
    std::ifstream file_;
    size_t sectorSize_ = kRawSectorSize;
    std::uint32_t sectorCount_ = 0;
};

/// Extracts the referenced data file from the contents of a .cue sheet.
std::optional<std::string> parseCueDataFile(const std::string& cueText);

} // namespace rcsc
