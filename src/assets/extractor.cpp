#include "assets/extractor.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <vector>

#include "assets/data_catalog.hpp"
#include "assets/disc_image.hpp"
#include "core/ini_file.hpp"

namespace rcsc {
namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool writeFile(const std::filesystem::path& path, const Bytes& data) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    return static_cast<bool>(out);
}

} // namespace

bool isGameDiscImage(const std::filesystem::path& image) {
    try {
        DiscImage disc;
        std::string error;
        return disc.open(image, error) && disc.findRootFile("DATA.CAT").has_value();
    } catch (...) {
        return false;
    }
}

std::filesystem::path findDiscImage(const std::filesystem::path& executableDir, const std::filesystem::path& dataDir) {
    namespace fs = std::filesystem;
    if (const char* env = std::getenv("RCSC_DISC_IMAGE"); env && *env && isGameDiscImage(env)) return env;
    std::vector<fs::path> dirs = {fs::current_path(), executableDir, executableDir.parent_path(), dataDir.parent_path()};
    if (const char* home = std::getenv("HOME")) {
        fs::path h(home);
        dirs.insert(dirs.end(), {h, h / "Downloads", h / "Games"});
    }
    for (const char* extension : {".cue", ".bin", ".iso"}) {
        for (const auto& dir : dirs) {
            std::error_code ec;
            if (dir.empty() || !fs::is_directory(dir, ec)) continue;
            for (const auto& entry : fs::directory_iterator(dir, ec)) {
                std::string ext = lower(entry.path().extension().string());
                if (ext == extension && entry.is_regular_file(ec) && isGameDiscImage(entry.path())) return entry.path();
            }
        }
    }
    return {};
}

bool hasExtractedGameData(const std::filesystem::path& dataDir) {
    return std::filesystem::exists(dataDir / kDataManifestName) && std::filesystem::exists(dataDir / "data");
}

ExtractResult extractGameData(const std::filesystem::path& discImage, const std::filesystem::path& outputDir,
                              const ExtractOptions& options, const ExtractProgress& progress) {
    ExtractResult result;
    try {
        DiscImage disc;
        if (!disc.open(discImage, result.message)) return result;
        auto catFile = disc.findRootFile("DATA.CAT");
        auto exeFile = disc.findRootFile("SLES_021.40");
        if (!catFile) {
            result.message = "DATA.CAT not found - this does not look like R/C Stunt Copter";
            return result;
        }
        if (!exeFile)
            result.message = "warning: expected executable SLES_021.40 not found (other region?)";

        DataCatalog catalog = DataCatalog::parse(disc.readData(catFile->firstSector, 2 * DiscImage::kUserDataSize));
        if (!catalog.find("menu_g.wad") || !catalog.find("chop01d.wad")) {
            result.message = "DATA.CAT does not contain the expected R/C Stunt Copter files";
            return result;
        }

        std::filesystem::create_directories(outputDir / "data");
        std::filesystem::create_directories(outputDir / "stream");
        const auto& entries = catalog.entries();
        int index = 0;
        for (const auto& entry : entries) {
            ++index;
            std::string name = lower(entry.name);
            std::uint32_t firstSector = catFile->firstSector + entry.offset / static_cast<std::uint32_t>(DiscImage::kUserDataSize);
            if (progress) progress(index, static_cast<int>(entries.size()), name);
            if (name == "data.dir") continue;
            if (isStreamedEntry(name)) {
                bool movie = name.ends_with(".str");
                if ((movie && !options.includeMovies) || (!movie && !options.includeXaAudio)) continue;
                if (!disc.isRaw()) continue; // cooked .iso images lose the form 2 sectors
                // Store complete 2336 byte sectors (subheader + payload).
                std::ofstream out(outputDir / "stream" / name, std::ios::binary);
                constexpr auto kSector = static_cast<std::uint32_t>(DiscImage::kUserDataSize);
                std::uint32_t sectors = (entry.size + kSector - 1) / kSector;
                for (std::uint32_t s = 0; s < sectors && firstSector + s < disc.sectorCount(); ++s) {
                    Bytes raw = disc.readSectorMode2Raw(firstSector + s);
                    out.write(reinterpret_cast<const char*>(raw.data()), static_cast<std::streamsize>(raw.size()));
                }
            } else {
                if (!writeFile(outputDir / "data" / name, disc.readData(firstSector, entry.size))) {
                    result.message = "cannot write " + (outputDir / "data" / name).string();
                    return result;
                }
            }
            ++result.filesWritten;
        }

        IniFile manifest;
        manifest.set("extraction", "source", discImage.filename().string());
        manifest.set("extraction", "files", std::to_string(result.filesWritten));
        manifest.set("extraction", "format_version", "1");
        manifest.save(outputDir / kDataManifestName);
        result.ok = true;
        if (result.message.empty()) result.message = "ok";
    } catch (const std::exception& e) {
        result.ok = false;
        result.message = e.what();
    }
    return result;
}

} // namespace rcsc
