#include "core/ini_file.hpp"

#include <fstream>
#include <sstream>

namespace rcsc {
namespace {

std::string trim(const std::string& s) {
    size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return {};
    size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

} // namespace

void IniFile::parse(const std::string& text) {
    std::istringstream in(text);
    std::string line, section;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        if (line.front() == '[' && line.back() == ']') {
            section = trim(line.substr(1, line.size() - 2));
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        sections_[section][trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
    }
}

std::string IniFile::serialize() const {
    std::ostringstream out;
    for (const auto& [name, values] : sections_) {
        out << '[' << name << "]\n";
        for (const auto& [key, value] : values) out << key << " = " << value << '\n';
        out << '\n';
    }
    return out.str();
}

bool IniFile::load(const std::filesystem::path& file) {
    std::ifstream in(file);
    if (!in) return false;
    std::stringstream buffer;
    buffer << in.rdbuf();
    parse(buffer.str());
    return true;
}

bool IniFile::save(const std::filesystem::path& file) const {
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    std::ofstream out(file);
    if (!out) return false;
    out << serialize();
    return static_cast<bool>(out);
}

void IniFile::set(const std::string& section, const std::string& key, const std::string& value) {
    sections_[section][key] = value;
}

std::optional<std::string> IniFile::get(const std::string& section, const std::string& key) const {
    auto s = sections_.find(section);
    if (s == sections_.end()) return std::nullopt;
    auto k = s->second.find(key);
    if (k == s->second.end()) return std::nullopt;
    return k->second;
}

std::string IniFile::getString(const std::string& section, const std::string& key,
                               const std::string& fallback) const {
    return get(section, key).value_or(fallback);
}

float IniFile::getFloat(const std::string& section, const std::string& key, float fallback) const {
    auto v = get(section, key);
    if (!v) return fallback;
    try {
        return std::stof(*v);
    } catch (...) {
        return fallback;
    }
}

int IniFile::getInt(const std::string& section, const std::string& key, int fallback) const {
    auto v = get(section, key);
    if (!v) return fallback;
    try {
        return std::stoi(*v);
    } catch (...) {
        return fallback;
    }
}

} // namespace rcsc
