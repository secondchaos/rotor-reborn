#pragma once
// WAD container used by all game files (levels, helicopters, menus, sound).
//
// A WAD is a flat sequence of records:
//   +0x00 u32  length L of the record after this field (record spans L+4 bytes)
//   +0x04 u32  record type (see WadRecordType)
//   +0x08 u8[32] "info" block; meaning depends on the type (e.g. the value of
//                a variable, texture flags, AI chunk ids)
//   +0x28 char[32] record name, zero padded
//   +0x48 ...  record body (L + 4 - 0x48 bytes)
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "assets/byte_reader.hpp"

namespace rcsc {

enum class WadRecordType : std::uint32_t {
    GenericImage = 666,      ///< full screen 16 bit picture (loading screens)
    Texture = 1000,          ///< 4/8 bit paletted square texture
    SoundBank = 2524,        ///< VAB sound effect bank
    Music = 2600,            ///< music (sequence + instrument bank)
    Entity = 3000,           ///< object type: meshes + animation ("ENT_*")
    ColorMap = 4321,         ///< terrain vertex colors
    HeightMap = 4322,        ///< terrain heights
    Variable = 6000,         ///< named integer setting
    FontDefinition = 6969,   ///< text font metrics
    AiFixups = 8000,         ///< original MIPS code relocation table (ignored)
    AiCode = 8010,           ///< original MIPS code (ignored, never executed)
    AiCodeName = 8020,       ///< name of an original behaviour script ("CODE_*")
    Replay = 9876,           ///< recorded demo flight ("VCR REPLAY")
    Frame = 9900,            ///< UI frame/screen layout ("FRM_*")
    LineData = 9969,         ///< UI line drawing data
    TextChunk = 9979,        ///< positioned UI text ("TXT_*")
    SpriteData = 9999,       ///< UI sprite (sub rectangle of a texture, "SPR_*")
    CreateObject = 10000,    ///< object placement in a level
};

struct WadRecord {
    std::uint32_t type = 0;
    std::string name;
    std::span<const std::uint8_t> info; ///< 32 bytes
    std::span<const std::uint8_t> body;
    size_t fileOffset = 0;

    bool is(WadRecordType t) const { return type == static_cast<std::uint32_t>(t); }
};

class WadFile {
public:
    WadFile() = default;
    /// Takes ownership of the bytes and indexes the records.
    explicit WadFile(Bytes data, std::string fileName = {});
    static WadFile load(const std::filesystem::path& path);

    const std::string& fileName() const { return fileName_; }
    const std::vector<WadRecord>& records() const { return records_; }
    std::vector<const WadRecord*> recordsOfType(WadRecordType type) const;
    const WadRecord* find(WadRecordType type, const std::string& name) const;

    /// Value of a "Variable" record, if present.
    std::optional<int> variable(const std::string& name) const;
    int variableOr(const std::string& name, int fallback) const { return variable(name).value_or(fallback); }

private:
    Bytes data_;
    std::string fileName_;
    std::vector<WadRecord> records_;
};

} // namespace rcsc
