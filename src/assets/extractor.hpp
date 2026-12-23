#pragma once
// Copies the game files out of the user's original disc image into a local
// data directory. Nothing is converted here: the game reads the original file
// formats directly. Used by the stand-alone `rcsc-extract` tool and by the
// game itself (first start / drag & drop of a .cue file).
#include <filesystem>
#include <functional>
#include <string>

namespace rcsc {

struct ExtractOptions {
    bool includeMovies = false;   ///< .STR video files (~300 MB, not used yet)
    bool includeXaAudio = true;   ///< xaG.cat streamed speech/music (~450 MB)
};

struct ExtractResult {
    bool ok = false;
    std::string message;
    int filesWritten = 0;
};

/// Progress callback: (current file index, total files, file name).
using ExtractProgress = std::function<void(int, int, const std::string&)>;

ExtractResult extractGameData(const std::filesystem::path& discImage, const std::filesystem::path& outputDir,
                              const ExtractOptions& options, const ExtractProgress& progress = {});

/// Name of the marker file written after a successful extraction.
inline constexpr const char* kDataManifestName = "rcsc_manifest.ini";

/// True if `dataDir` contains a complete extraction.
bool hasExtractedGameData(const std::filesystem::path& dataDir);

} // namespace rcsc
