#include "assets/game_data.hpp"

#include <algorithm>
#include <array>

namespace rcsc {
namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

} // namespace

std::filesystem::path GameData::filePath(const std::string& name) const { return dataDir_ / "data" / lower(name); }

bool GameData::hasFile(const std::string& name) const { return std::filesystem::exists(filePath(name)); }

const WadFile& GameData::wad(const std::string& name) {
    std::string key = lower(name);
    auto it = wads_.find(key);
    if (it != wads_.end()) return *it->second;
    auto loaded = std::make_unique<WadFile>(WadFile::load(filePath(key)));
    const WadFile& ref = *loaded;
    wads_[key] = std::move(loaded);
    return ref;
}

const LevelData& GameData::level(const std::string& name) {
    std::string key = lower(name);
    auto it = levels_.find(key);
    if (it != levels_.end()) return *it->second;
    auto decoded = std::make_unique<LevelData>(decodeLevel(wad(key)));
    const LevelData& ref = *decoded;
    levels_[key] = std::move(decoded);
    return ref;
}

std::string GameData::verify() const {
    static const std::array<const char*, 6> required = {"menu_g.wad", "generalg.wad", "chop01d.wad",
                                                        "font.wad",   "hov1.wad",     "trn1.wad"};
    std::string missing;
    for (const char* f : required)
        if (!hasFile(f)) missing += std::string(missing.empty() ? "" : ", ") + f;
    if (missing.empty()) return {};
    return "Game data missing in " + (dataDir_ / "data").string() + " (" + missing + ").";
}

} // namespace rcsc
