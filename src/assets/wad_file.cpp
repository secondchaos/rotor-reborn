#include "assets/wad_file.hpp"

#include <format>
#include <fstream>

namespace rcsc {

WadFile::WadFile(Bytes data, std::string fileName) : data_(std::move(data)), fileName_(std::move(fileName)) {
    std::span<const std::uint8_t> all(data_);
    size_t pos = 0;
    while (pos + 0x48 <= data_.size()) {
        std::uint32_t length = readU32(all, pos);
        if (length + 4 < 0x48 || pos + 4 + length > data_.size())
            throw FormatError(std::format("{}: corrupt record at offset {:#x}", fileName_, pos));
        WadRecord rec;
        rec.type = readU32(all, pos + 4);
        rec.info = all.subspan(pos + 8, 32);
        rec.name = readFixedString(all, pos + 0x28, 32);
        rec.body = all.subspan(pos + 0x48, length + 4 - 0x48);
        rec.fileOffset = pos;
        records_.push_back(rec);
        pos += length + 4;
    }
}

WadFile WadFile::load(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw FormatError("cannot open " + path.string());
    Bytes data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return WadFile(std::move(data), path.filename().string());
}

std::vector<const WadRecord*> WadFile::recordsOfType(WadRecordType type) const {
    std::vector<const WadRecord*> out;
    for (const auto& r : records_)
        if (r.is(type)) out.push_back(&r);
    return out;
}

const WadRecord* WadFile::find(WadRecordType type, const std::string& name) const {
    for (const auto& r : records_)
        if (r.is(type) && r.name == name) return &r;
    return nullptr;
}

std::optional<int> WadFile::variable(const std::string& name) const {
    const WadRecord* r = find(WadRecordType::Variable, name);
    if (!r) return std::nullopt;
    return static_cast<int>(readU32(r->info, 0));
}

} // namespace rcsc
