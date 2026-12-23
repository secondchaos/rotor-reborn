// R/C Stunt Copter Reborn - native Linux reimplementation.
// Entry point: parses the command line and runs the application.
#include <cstdio>
#include <string>

#include "core/app.hpp"

namespace {

void printUsage() {
    std::printf(
        "usage: rcstuntcopter [options]\n"
        "  --data <dir>          extracted game data (default ~/.local/share/rcstuntcopter/gamedata)\n"
        "  --extract <image.cue> extract the game data from your disc image first\n"
        "  --level <name>        start a level directly, e.g. hov1, trn1, ff3\n"
        "  --window WxH          window size (default 1280x960)\n"
        "  --fullscreen          start in fullscreen mode\n"
        "  --debug               show the debug overlay\n"
        "  --screenshot <file>   render a few frames, save a BMP and quit (testing aid)\n"
        "  --frames <n>          number of simulated frames before the screenshot\n"
        "  --camera x,y,z,tx,ty,tz  fixed camera for screenshots\n"
        "  --script <keys>       scripted input for testing, e.g. \"up:50,left:20\"\n");
}

} // namespace

int main(int argc, char** argv) {
    rcsc::AppOptions options;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
        if (arg == "--data") options.dataDir = next();
        else if (arg == "--extract") options.extractImage = next();
        else if (arg == "--level") options.startLevel = next();
        else if (arg == "--fullscreen") options.fullscreen = true;
        else if (arg == "--debug") options.debugOverlay = true;
        else if (arg == "--screenshot") options.screenshotFile = next();
        else if (arg == "--frames") options.screenshotFrames = std::stoi(next());
        else if (arg == "--camera") options.fixedCamera = next();
        else if (arg == "--script") options.inputScript = next();
        else if (arg == "--window") {
            std::string size = next();
            size_t x = size.find('x');
            if (x != std::string::npos) {
                options.windowWidth = std::stoi(size.substr(0, x));
                options.windowHeight = std::stoi(size.substr(x + 1));
            }
        } else if (arg == "-h" || arg == "--help") {
            printUsage();
            return 0;
        } else {
            std::fprintf(stderr, "unknown option %s\n", arg.c_str());
            printUsage();
            return 2;
        }
    }
    rcsc::App app(options);
    return app.run();
}
