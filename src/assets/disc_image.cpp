#include "assets/disc_image.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace rcsc {

std::optional<std::string> parseCueDataFile(const std::string& cueText) {
    std::istringstream in(cueText);
    std::string line;
    while (std::getline(in, line)) {
        size_t pos = line.find("FILE");
        if (pos == std::string::npos) continue;
        size_t q1 = line.find('"', pos);
        size_t q2 = q1 == std::string::npos ? q1 : line.find('"', q1 + 1);
        if (q1 != std::string::npos && q2 != std::string::npos) return line.substr(q1 + 1, q2 - q1 - 1);
        // unquoted file name: FILE name.bin BINARY
        std::istringstream words(line.substr(pos + 4));
        std::string name;
        if (words >> name) return name;
    }
    return std::nullopt;
}

bool DiscImage::open(const std::filesystem::path& path, std::string& errorMessage) {
    std::filesystem::path dataPath = path;
    std::string ext = path.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return std::tolower(c); });
    if (ext == ".cue") {
        std::ifstream cue(path);
        if (!cue) {
            errorMessage = "cannot open cue sheet " + path.string();
            return false;
        }
        std::stringstream text;
        text << cue.rdbuf();
        auto binName = parseCueDataFile(text.str());
        if (!binName) {
            errorMessage = "cue sheet does not reference a data file";
            return false;
        }
        dataPath = path.parent_path() / *binName;
    }
    file_.open(dataPath, std::ios::binary);
    if (!file_) {
        errorMessage = "cannot open disc image " + dataPath.string();
        return false;
    }
    file_.seekg(0, std::ios::end);
    auto fileSize = static_cast<std::uint64_t>(file_.tellg());

    // Raw images start with the 12 byte CD sync pattern 00 FF*10 00.
    std::uint8_t sync[12] = {};
    file_.seekg(0);
    file_.read(reinterpret_cast<char*>(sync), sizeof sync);
    bool raw = sync[0] == 0 && sync[11] == 0 && std::all_of(sync + 1, sync + 11, [](std::uint8_t b) { return b == 0xFF; });
    sectorSize_ = raw ? kRawSectorSize : kUserDataSize;
    sectorCount_ = static_cast<std::uint32_t>(fileSize / sectorSize_);

    Bytes pvd = readSectorData(16);
    if (pvd.size() < 2048 || pvd[0] != 1 || std::string(pvd.begin() + 1, pvd.begin() + 6) != "CD001") {
        errorMessage = "not an ISO-9660 disc image (no primary volume descriptor)";
        return false;
    }
    return true;
}

Bytes DiscImage::readSectorData(std::uint32_t sector) {
    Bytes out(kUserDataSize);
    // Raw mode 2 sector: 12 sync + 4 header + 8 subheader, then 2048 data.
    std::uint64_t offset = static_cast<std::uint64_t>(sector) * sectorSize_ + (isRaw() ? 24 : 0);
    file_.clear();
    file_.seekg(static_cast<std::streamoff>(offset));
    file_.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()));
    if (file_.gcount() != static_cast<std::streamsize>(out.size())) throw FormatError("disc read past end");
    return out;
}

Bytes DiscImage::readSectorMode2Raw(std::uint32_t sector) {
    if (!isRaw()) throw FormatError("raw sector access requires a .bin image with 2352 byte sectors");
    Bytes out(kMode2RawPayload);
    std::uint64_t offset = static_cast<std::uint64_t>(sector) * sectorSize_ + 16;
    file_.clear();
    file_.seekg(static_cast<std::streamoff>(offset));
    file_.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()));
    if (file_.gcount() != static_cast<std::streamsize>(out.size())) throw FormatError("disc read past end");
    return out;
}

Bytes DiscImage::readData(std::uint32_t firstSector, size_t byteCount) {
    Bytes out;
    out.reserve(byteCount + kUserDataSize);
    for (std::uint32_t s = firstSector; out.size() < byteCount; ++s) {
        Bytes sector = readSectorData(s);
        out.insert(out.end(), sector.begin(), sector.end());
    }
    out.resize(byteCount);
    return out;
}

std::vector<DiscFileEntry> DiscImage::rootDirectory() {
    Bytes pvd = readSectorData(16);
    // Root directory record lives at offset 156 of the primary volume descriptor.
    std::uint32_t rootSector = readU32(pvd, 156 + 2);
    std::uint32_t rootSize = readU32(pvd, 156 + 10);
    Bytes dir = readData(rootSector, rootSize);

    std::vector<DiscFileEntry> entries;
    size_t pos = 0;
    while (pos < dir.size()) {
        std::uint8_t recordLength = dir[pos];
        if (recordLength == 0) { // records never span sectors: skip to next sector
            pos = (pos / kUserDataSize + 1) * kUserDataSize;
            continue;
        }
        if (pos + 33 > dir.size()) break;
        DiscFileEntry e;
        e.firstSector = readU32(dir, pos + 2);
        e.sizeBytes = readU32(dir, pos + 10);
        e.isDirectory = (dir[pos + 25] & 2) != 0;
        std::uint8_t nameLength = dir[pos + 32];
        std::string name(dir.begin() + static_cast<long>(pos) + 33,
                         dir.begin() + static_cast<long>(pos) + 33 + nameLength);
        if (auto semicolon = name.find(';'); semicolon != std::string::npos) name.resize(semicolon);
        e.name = name;
        if (nameLength == 1 && (name[0] == 0 || name[0] == 1)) e.name.clear(); // "." and ".."
        if (!e.name.empty()) entries.push_back(e);
        pos += recordLength;
    }
    return entries;
}

std::optional<DiscFileEntry> DiscImage::findRootFile(const std::string& name) {
    for (const auto& e : rootDirectory())
        if (e.name == name) return e;
    return std::nullopt;
}

} // namespace rcsc
