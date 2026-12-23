#pragma once
// Access to the extracted original game files.
#include <filesystem>
#include <map>
#include <memory>
#include <string>

#include "assets/level_data.hpp"
#include "assets/wad_file.hpp"

namespace rcsc {

class GameData {
public:
    explicit GameData(std::filesystem::path dataDir) : dataDir_(std::move(dataDir)) {}

    const std::filesystem::path& dataDir() const { return dataDir_; }
    bool hasFile(const std::string& name) const;
    std::filesystem::path filePath(const std::string& name) const;

    /// Loads (and caches) a WAD by its file name, e.g. "hov1.wad".
    const WadFile& wad(const std::string& name);
    /// Decodes (and caches) a WAD as level data.
    const LevelData& level(const std::string& name);

    /// Checks that the files needed to start the game exist. Returns an
    /// empty string if everything is fine, otherwise a user readable message.
    std::string verify() const;

private:
    std::filesystem::path dataDir_;
    std::map<std::string, std::unique_ptr<WadFile>> wads_;
    std::map<std::string, std::unique_ptr<LevelData>> levels_;
};

} // namespace rcsc
