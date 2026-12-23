#pragma once
// Application shell: window, OpenGL context, main loop with a fixed
// simulation rate, and a stack of screens (menus, gameplay, ...).
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

struct SDL_Window;

namespace rcsc {

class Renderer;
class HudRenderer;
class AudioSystem;
class UiAudio;
class InputSystem;
class GameData;
class Screen;
struct Settings;
struct PlayerProgress;

struct AppOptions {
    std::filesystem::path dataDir;
    std::filesystem::path extractImage;
    std::string startLevel;
    int windowWidth = 1280;
    int windowHeight = 960;
    bool fullscreen = false;
    bool debugOverlay = false;
    std::filesystem::path screenshotFile;
    int screenshotFrames = 3;
    std::string fixedCamera;
    std::string inputScript;
};

/// Services shared by all screens.
struct AppContext {
    Renderer* renderer = nullptr;
    HudRenderer* hud = nullptr;
    AudioSystem* audio = nullptr;
    UiAudio* uiAudio = nullptr; ///< menu sounds and music (null until game data exists)
    InputSystem* input = nullptr;
    GameData* data = nullptr;
    Settings* settings = nullptr;
    PlayerProgress* progress = nullptr;
    const AppOptions* options = nullptr;
    int screenWidth = 0;
    int screenHeight = 0;
    bool debugOverlay = false;
    int playerCount = 1; ///< 2 = players take turns on the same level (hot seat)
    float framesPerSecond = 0;
    /// Fraction (0..1) of the next simulation step that has already elapsed
    /// when a frame is drawn; screens blend between the last two states.
    float interpolation = 1.0f;
};

/// Fixed simulation rate. The original steps physics once per rendered
/// frame, which is 25 Hz for its full 3D scenes on PAL hardware
/// (see docs/CAMERA_AND_INPUT.md, section 1).
constexpr double kSimulationHz = 25.0;

class App {
public:
    explicit App(AppOptions options);
    ~App();
    int run();

    /// Screen stack manipulation (requests are applied between frames).
    void pushScreen(std::unique_ptr<Screen> screen);
    void replaceScreen(std::unique_ptr<Screen> screen);
    void popScreen();
    void quit() { running_ = false; }
    AppContext& context() { return context_; }

    void toggleFullscreen();
    void saveSettings();

private:
    bool initWindow();
    bool initGameData();
    void applyPendingScreenChanges();
    void handleEvents();
    void saveScreenshot(const std::filesystem::path& file);

    AppOptions options_;
    AppContext context_;
    SDL_Window* window_ = nullptr;
    void* glContext_ = nullptr;
    bool running_ = true;

    std::unique_ptr<Renderer> renderer_;
    std::unique_ptr<HudRenderer> hud_;
    std::unique_ptr<AudioSystem> audio_;
    std::unique_ptr<UiAudio> uiAudio_;
    std::unique_ptr<InputSystem> input_;
    std::unique_ptr<GameData> data_;
    std::unique_ptr<Settings> settings_;
    std::unique_ptr<PlayerProgress> progress_;

    std::vector<std::unique_ptr<Screen>> screens_;
    struct PendingChange {
        enum class Kind { Push, Replace, Pop } kind;
        std::unique_ptr<Screen> screen;
    };
    std::vector<PendingChange> pending_;
};

/// Base class of everything that can be shown full screen.
class Screen {
public:
    explicit Screen(App& app) : app_(app) {}
    virtual ~Screen() = default;

    /// One fixed simulation step (1 / kSimulationHz seconds).
    virtual void update() = 0;
    /// Draws the screen (see AppContext::interpolation for smoothing).
    virtual void render() = 0;
    /// Called when the screen becomes the top of the stack again.
    virtual void onResume() {}
    /// Screens below an overlay keep being drawn if this returns false.
    virtual bool isOpaque() const { return true; }

protected:
    App& app_;
    AppContext& ctx() { return app_.context(); }
};

} // namespace rcsc
