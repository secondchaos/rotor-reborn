#include "assets/data_catalog.hpp"

#include <algorithm>
#include <cctype>

namespace rcsc {
namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
    return s;
}

} // namespace

DataCatalog DataCatalog::parse(const Bytes& header) {
    if (header.size() < 0x18 || header[0] != 1 || header[1] != 2 || header[2] != 4 || header[3] != 8)
        throw FormatError("DATA.CAT: bad magic");
    ByteReader r(header, 0x10);
    std::uint32_t count = r.u32();
    r.u32(); // name table size
    if (count == 0 || count > 10000) throw FormatError("DATA.CAT: implausible entry count");

    DataCatalog catalog;
    catalog.entries_.resize(count);
    for (auto& e : catalog.entries_) {
        e.offset = r.u32();
        e.size = r.u32();
    }
    // Name table: first name is the catalog itself.
    std::vector<std::string> names;
    while (r.remaining() > 0 && names.size() < count + 1) {
        std::string name;
        for (std::uint8_t c = r.u8(); c != 0; c = r.remaining() ? r.u8() : 0) name.push_back(static_cast<char>(c));
        names.push_back(name);
    }
    for (std::uint32_t i = 0; i < count; ++i)
        catalog.entries_[i].name = (i + 1 < names.size() && !names[i + 1].empty()) ? names[i + 1]
                                                                                  : "entry" + std::to_string(i);
    return catalog;
}

std::optional<CatalogEntry> DataCatalog::find(const std::string& name) const {
    std::string wanted = lower(name);
    for (const auto& e : entries_)
        if (lower(e.name) == wanted) return e;
    return std::nullopt;
}

bool isStreamedEntry(const std::string& name) {
    std::string n = lower(name);
    return n.ends_with(".str") || n.ends_with(".cat");
}

} // namespace rcsc
