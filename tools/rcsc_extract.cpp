// rotorreborn-extract: copies the game files from your own R/C Stunt Copter disc
// image (.cue/.bin) into the data directory used by the game.
//
//   rotorreborn-extract <image.cue|image.bin> [output-dir] [--movies] [--no-xa]
#include <cstdio>
#include <string>

#include "assets/extractor.hpp"
#include "core/paths.hpp"

int main(int argc, char** argv) {
    std::filesystem::path image, output = rcsc::paths::defaultGameDataDir();
    rcsc::ExtractOptions options;
    bool haveOutput = false;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--movies") options.includeMovies = true;
        else if (arg == "--no-xa") options.includeXaAudio = false;
        else if (arg == "-h" || arg == "--help") image.clear(), argc = 0;
        else if (image.empty()) image = arg;
        else if (!haveOutput) output = arg, haveOutput = true;
    }
    if (image.empty()) {
        std::printf("usage: rotorreborn-extract <image.cue|image.bin> [output-dir] [--movies] [--no-xa]\n"
                    "default output directory: %s\n",
                    rcsc::paths::defaultGameDataDir().c_str());
        return 2;
    }
    std::printf("extracting %s -> %s\n", image.c_str(), output.c_str());
    auto result = rcsc::extractGameData(image, output, options, [](int i, int n, const std::string& name) {
        std::printf("\r[%3d/%3d] %-24s", i, n, name.c_str());
        std::fflush(stdout);
    });
    std::printf("\n%s (%d files)\n", result.message.c_str(), result.filesWritten);
    return result.ok ? 0 : 1;
}
