#pragma once
// DATA.CAT: the single big archive on the original disc that contains all
// game files. Layout (reverse engineered, see docs/REVERSE_ENGINEERING.md):
//
//   0x00  u8[4]  magic 01 02 04 08
//   0x04  u16    version? (1)      0x06 u16 (5)
//   0x08  u32    unknown           0x0C u32 header block size (0x800)
//   0x10  u32    entry count N     0x14 u32 size of the name table
//   0x18  N x { u32 byteOffset (sector aligned, relative to DATA.CAT), u32 size }
//   ....  zero terminated names; the first one names the catalog itself
//         ("data.dir"), name k+1 belongs to entry k.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "assets/byte_reader.hpp"

namespace rcsc {

struct CatalogEntry {
    std::string name;
    std::uint32_t offset = 0; ///< bytes from start of DATA.CAT (multiple of 2048)
    std::uint32_t size = 0;   ///< bytes
};

class DataCatalog {
public:
    /// Parses the catalog header (at least the first two sectors of DATA.CAT).
    static DataCatalog parse(const Bytes& header);

    const std::vector<CatalogEntry>& entries() const { return entries_; }
    std::optional<CatalogEntry> find(const std::string& name) const; ///< case insensitive

private:
    std::vector<CatalogEntry> entries_;
};

/// Returns true for entries that are stored as streamed mode 2 form 2 data
/// (movies .STR and XA audio .CAT) and therefore need raw sector access.
bool isStreamedEntry(const std::string& name);

} // namespace rcsc
