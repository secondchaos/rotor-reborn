#pragma once
// Copies the game files out of the user's original disc image into a local
// data directory. Nothing is converted here: the game reads the original file
// formats directly. Used by the stand-alone `rotorreborn-extract` tool and by the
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

/// Searches typical places for a disc image of the game (.cue preferred,
/// then .bin/.iso) and returns the first one that really contains the game:
/// $RCSC_DISC_IMAGE, the working directory, the directory of the executable
/// and its parent, the data directory's parent, ~, ~/Downloads, ~/Games.
std::filesystem::path findDiscImage(const std::filesystem::path& executableDir,
                                    const std::filesystem::path& dataDir);

/// True if `image` is a readable disc image containing DATA.CAT.
bool isGameDiscImage(const std::filesystem::path& image);

/// Name of the marker file written after a successful extraction.
inline constexpr const char* kDataManifestName = "rcsc_manifest.ini";

/// True if `dataDir` contains a complete extraction.
bool hasExtractedGameData(const std::filesystem::path& dataDir);

} // namespace rcsc
