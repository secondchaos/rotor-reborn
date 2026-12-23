#include "core/app.hpp"

#include <SDL.h>

#include <chrono>
#include <cmath>

#include "assets/extractor.hpp"
#include "assets/game_data.hpp"
#include "audio/audio_system.hpp"
#include "audio/ui_audio.hpp"
#include "core/log.hpp"
#include "core/paths.hpp"
#include "core/settings.hpp"
#include "game/progress.hpp"
#include "input/input_system.hpp"
#include "rendering/gl.hpp"
#include "rendering/hud_renderer.hpp"
#include "rendering/renderer.hpp"
#include "ui/screens.hpp"

namespace rcsc {

App::App(AppOptions options) : options_(std::move(options)) {}

App::~App() {
    screens_.clear();
    pending_.clear();
    uiAudio_.reset();
    hud_.reset();
    renderer_.reset();
    input_.reset();
    audio_.reset();
    if (glContext_) SDL_GL_DeleteContext(glContext_);
    if (window_) SDL_DestroyWindow(window_);
    SDL_Quit();
}

bool App::initWindow() {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        log::error("SDL_Init failed: {}", SDL_GetError());
        return false;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    bool fullscreen = options_.fullscreen || settings_->fullscreen;
    int width = options_.windowWidth, height = options_.windowHeight;
    Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
    if (fullscreen) flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    if (!options_.screenshotFile.empty()) flags |= SDL_WINDOW_HIDDEN;
    window_ = SDL_CreateWindow("R/C Stunt Copter Reborn", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, width, height,
                               flags);
    if (!window_) {
        log::error("cannot create window: {}", SDL_GetError());
        return false;
    }
    glContext_ = SDL_GL_CreateContext(window_);
    if (!glContext_) {
        log::error("cannot create OpenGL 3.3 context: {}", SDL_GetError());
        return false;
    }
    SDL_GL_SetSwapInterval(settings_->vsync && options_.screenshotFile.empty() ? 1 : 0);
    return true;
}

bool App::initGameData() {
    std::filesystem::path dataDir = options_.dataDir.empty() ? paths::defaultGameDataDir() : options_.dataDir;
    if (!options_.extractImage.empty()) {
        log::info("extracting game data from {}", options_.extractImage.string());
        auto result = extractGameData(options_.extractImage, dataDir, {});
        log::info("extraction: {}", result.message);
        if (!result.ok) return false;
    }
    data_ = std::make_unique<GameData>(dataDir);
    return true;
}

void App::pushScreen(std::unique_ptr<Screen> screen) {
    pending_.push_back({PendingChange::Kind::Push, std::move(screen)});
}
void App::replaceScreen(std::unique_ptr<Screen> screen) {
    pending_.push_back({PendingChange::Kind::Replace, std::move(screen)});
}
void App::popScreen() { pending_.push_back({PendingChange::Kind::Pop, nullptr}); }

void App::applyPendingScreenChanges() {
    bool resumed = false;
    for (auto& change : pending_) {
        switch (change.kind) {
        case PendingChange::Kind::Push: screens_.push_back(std::move(change.screen)); break;
        case PendingChange::Kind::Replace:
            if (!screens_.empty()) screens_.pop_back();
            screens_.push_back(std::move(change.screen));
            break;
        case PendingChange::Kind::Pop:
            if (!screens_.empty()) screens_.pop_back();
            resumed = true;
            break;
        }
    }
    pending_.clear();
    if (resumed && !screens_.empty()) screens_.back()->onResume();
    if (screens_.empty()) running_ = false;
}

void App::toggleFullscreen() {
    settings_->fullscreen = !(SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN_DESKTOP);
    SDL_SetWindowFullscreen(window_, settings_->fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    saveSettings();
}

void App::saveSettings() {
    if (!settings_->save(Settings::defaultFile())) log::warn("could not save settings");
}

void App::handleEvents() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        input_->handleEvent(e);
        if (e.type == SDL_QUIT) running_ = false;
        if (e.type == SDL_KEYDOWN && !e.key.repeat) {
            bool alt = (e.key.keysym.mod & KMOD_ALT) != 0;
            if (e.key.keysym.scancode == SDL_SCANCODE_F11 || (alt && e.key.keysym.scancode == SDL_SCANCODE_RETURN))
                toggleFullscreen();
        }
        if (e.type == SDL_DROPFILE) {
            // Dropping a .cue/.bin on the window extracts the game data.
            std::filesystem::path dropped = e.drop.file;
            SDL_free(e.drop.file);
            if (!hasExtractedGameData(data_->dataDir())) {
                auto result = extractGameData(dropped, data_->dataDir(), {});
                log::info("extraction: {}", result.message);
                if (result.ok) replaceScreen(makeStartScreen(*this));
            }
        }
    }
}

void App::saveScreenshot(const std::filesystem::path& file) {
    int w = 0, h = 0;
    SDL_GL_GetDrawableSize(window_, &w, &h);
    std::vector<std::uint8_t> pixels(static_cast<size_t>(w * h * 4));
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    // flip vertically (OpenGL origin is bottom left)
    std::vector<std::uint8_t> flipped(pixels.size());
    for (int y = 0; y < h; ++y)
        std::copy_n(&pixels[static_cast<size_t>((h - 1 - y) * w * 4)], w * 4, &flipped[static_cast<size_t>(y * w * 4)]);
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormatFrom(flipped.data(), w, h, 32, w * 4, SDL_PIXELFORMAT_ABGR8888);
    if (surface) {
        SDL_SaveBMP(surface, file.string().c_str());
        SDL_FreeSurface(surface);
        log::info("screenshot saved to {}", file.string());
    }
}

int App::run() {
    settings_ = std::make_unique<Settings>(Settings::load(Settings::defaultFile()));
    progress_ = std::make_unique<PlayerProgress>(PlayerProgress::load(PlayerProgress::defaultFile()));
    if (!initGameData()) return 1;
    if (!initWindow()) return 1;

    renderer_ = std::make_unique<Renderer>();
    hud_ = std::make_unique<HudRenderer>();
    std::string error;
    if (!renderer_->init(error) || !hud_->init(error)) {
        log::error("renderer initialisation failed: {}", error);
        return 1;
    }
    audio_ = std::make_unique<AudioSystem>();
    audio_->setMasterVolumes(settings_->musicVolume, settings_->effectsVolume);
    input_ = std::make_unique<InputSystem>();
    input_->selectGamepad(settings_->gamepadIndex);
    if (!options_.inputScript.empty()) input_->setScript(options_.inputScript);

    context_.renderer = renderer_.get();
    context_.hud = hud_.get();
    context_.audio = audio_.get();
    uiAudio_ = std::make_unique<UiAudio>(*audio_, *data_);
    context_.uiAudio = uiAudio_.get();
    context_.input = input_.get();
    context_.data = data_.get();
    context_.settings = settings_.get();
    context_.progress = progress_.get();
    context_.options = &options_;
    context_.debugOverlay = options_.debugOverlay;

    screens_.push_back(makeStartScreen(*this));

    using Clock = std::chrono::steady_clock;
    const double step = 1.0 / kSimulationHz;
    double accumulator = step; // simulate one step before the first frame
    auto previous = Clock::now();
    int simulatedFrames = 0;
    double fpsTimer = 0;
    int fpsFrames = 0;
    bool screenshotMode = !options_.screenshotFile.empty();

    while (running_) {
        auto now = Clock::now();
        double elapsed = std::chrono::duration<double>(now - previous).count();
        previous = now;
        if (screenshotMode) elapsed = step; // deterministic: one step per frame
        accumulator += std::min(elapsed, 0.25);
        fpsTimer += elapsed;
        ++fpsFrames;
        if (fpsTimer >= 0.5) {
            context_.framesPerSecond = static_cast<float>(fpsFrames / fpsTimer);
            fpsTimer = 0;
            fpsFrames = 0;
        }

        handleEvents();
        SDL_GL_GetDrawableSize(window_, &context_.screenWidth, &context_.screenHeight);

        while (accumulator >= step && running_) {
            input_->update(settings_->bindings, static_cast<float>(step));
            if (input_->state().wasPressed(ButtonAction::DebugOverlay)) context_.debugOverlay = !context_.debugOverlay;
            if (!screens_.empty()) screens_.back()->update();
            uiAudio_->update();
            applyPendingScreenChanges();
            accumulator -= step;
            ++simulatedFrames;
        }
        if (screens_.empty()) break;
        context_.interpolation = screenshotMode ? 1.0f : static_cast<float>(accumulator / step);

        // Draw from the topmost opaque screen upwards (overlays on top).
        size_t first = screens_.size() - 1;
        while (first > 0 && !screens_[first]->isOpaque()) --first;
        for (size_t i = first; i < screens_.size(); ++i) screens_[i]->render();

        if (screenshotMode && simulatedFrames >= options_.screenshotFrames) {
            saveScreenshot(options_.screenshotFile);
            running_ = false;
        }
        SDL_GL_SwapWindow(window_);
    }
    settings_->save(Settings::defaultFile());
    return 0;
}

} // namespace rcsc
