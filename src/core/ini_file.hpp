#pragma once
// Tiny INI style key/value file ("[section]" + "key = value" lines).
// Used for the controller configuration and general settings.
#include <filesystem>
#include <map>
#include <optional>
#include <string>

namespace rcsc {

class IniFile {
public:
    bool load(const std::filesystem::path& file);
    bool save(const std::filesystem::path& file) const;

    void set(const std::string& section, const std::string& key, const std::string& value);
    std::optional<std::string> get(const std::string& section, const std::string& key) const;
    std::string getString(const std::string& section, const std::string& key, const std::string& fallback) const;
    float getFloat(const std::string& section, const std::string& key, float fallback) const;
    int getInt(const std::string& section, const std::string& key, int fallback) const;

    const std::map<std::string, std::map<std::string, std::string>>& sections() const { return sections_; }

    /// Parses INI text (exposed for tests).
    void parse(const std::string& text);
    std::string serialize() const;

private:
    std::map<std::string, std::map<std::string, std::string>> sections_;
};

} // namespace rcsc
