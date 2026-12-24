#include "ui/screens.hpp"

#include <atomic>
#include <cmath>
#include <thread>
#include <cstdio>
#include <sstream>

#include "assets/extractor.hpp"
#include "audio/audio_system.hpp"
#include "audio/ui_audio.hpp"
#include "core/settings.hpp"
#include "game/game_session.hpp"
#include "game/level_catalog.hpp"
#include "game/progress.hpp"
#include "ui/menu.hpp"
#include "assets/game_data.hpp"
#include "input/input_system.hpp"
#include "rendering/hud_renderer.hpp"
#include "rendering/renderer.hpp"

namespace rcsc {
namespace {

/// Shown when no extracted game data is available. Explains how to provide
/// the original disc image (drag & drop or rotorreborn-extract).
class MissingDataScreen : public Screen {
public:
    MissingDataScreen(App& app, std::string reason) : Screen(app), reason_(std::move(reason)) {}

    void update() override {
        if (ctx().input->state().wasPressed(ButtonAction::Back)) app_.quit();
    }

    void render() override {
        glViewport(0, 0, ctx().screenWidth, ctx().screenHeight);
        glClearColor(0.05f, 0.08f, 0.15f, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        // No original font is available without game data; draw simple
        // boxes and rely on the console/message box for the text.
        auto& hud = *ctx().hud;
        hud.begin(ctx().screenWidth, ctx().screenHeight);
        hud.fillRect(40, 40, 560, 400, {0.1f, 0.15f, 0.3f, 1});
        hud.fillRect(60, 220, 520, 8, {0.9f, 0.7f, 0.1f, 1});
        hud.end();
        if (!shown_) {
            shown_ = true;
            std::string text = reason_ +
                               "\n\nRotor Reborn needs the data of your original PlayStation disc."
                               "\n\nDrag & drop the .cue file of your disc image onto this window, or run:\n"
                               "  rotorreborn-extract \"R-C Stunt Copter.cue\"\n\nPress Escape to quit.";
            std::fprintf(stderr, "%s\n", text.c_str());
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Game data missing", text.c_str(), nullptr);
        }
    }

private:
    std::string reason_;
    bool shown_ = false;
};

/// Extracts the game data from a disc image in a background thread and
/// shows the progress; continues with the start screen afterwards.
class ExtractScreen : public Screen {
public:
    ExtractScreen(App& app, std::filesystem::path image) : Screen(app), image_(std::move(image)) {
        std::fprintf(stderr, "extracting game data from %s\n", image_.c_str());
        std::filesystem::path out = ctx().data->dataDir();
        worker_ = std::thread([this, out] {
            ExtractResult r = extractGameData(image_, out, {}, [this](int i, int n, const std::string&) {
                progress_ = static_cast<float>(i) / static_cast<float>(std::max(n, 1));
            });
            ok_ = r.ok;
            message_ = r.message;
            done_ = true;
        });
    }
    ~ExtractScreen() override {
        if (worker_.joinable()) worker_.join();
    }
    void update() override {
        if (!done_) return;
        if (worker_.joinable()) worker_.join();
        if (ok_) app_.replaceScreen(makeStartScreen(app_));
        else app_.replaceScreen(std::make_unique<MissingDataScreen>(app_, "Extraction failed: " + message_));
    }
    void render() override {
        glViewport(0, 0, ctx().screenWidth, ctx().screenHeight);
        glClearColor(0.05f, 0.08f, 0.15f, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        HudRenderer& hud = *ctx().hud;
        hud.begin(ctx().screenWidth, ctx().screenHeight);
        hud.fillRect(120, 230, 400, 24, {0.2f, 0.25f, 0.4f, 1});
        hud.fillRect(124, 234, 392 * progress_.load(), 16, {0.9f, 0.75f, 0.2f, 1});
        hud.end();
    }

private:
    std::filesystem::path image_;
    std::thread worker_;
    std::atomic<float> progress_{0};
    std::atomic<bool> done_{false};
    bool ok_ = false;
    std::string message_;
};

/// Draws an original full screen picture (e.g. the menu background) as backdrop.
void drawBackdrop(AppContext& ctx, const std::string& pictureWad) {
    HudRenderer& hud = *ctx.hud;
    const GpuTexture* tex = hud.textures().find("picture:" + pictureWad);
    if (!tex && ctx.data->hasFile(pictureWad)) {
        const WadFile& wad = ctx.data->wad(pictureWad);
        auto images = wad.recordsOfType(WadRecordType::GenericImage);
        if (!images.empty()) {
            Picture p = decodePicture(*images.front());
            tex = &hud.textures().addRgba("picture:" + pictureWad, p.width, p.height, p.rgba.data(), true);
        }
    }
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (tex) hud.drawImageUv(tex->id, 0, 0, HudRenderer::kWidth, HudRenderer::kHeight, 0, 0, 1, 1);
}

/// Sky gradient with the selected helicopter turning slowly (menu backdrop).
class MenuBackdrop {
public:
    void draw(AppContext& ctx) {
        ++frames_;
        const auto& files = selectableChoppers();
        const std::string& file = files[static_cast<size_t>(ctx.settings->chopperIndex) % files.size()];
        Renderer& r = *ctx.renderer;
        if (file != loadedFile_ || !r.textures().find(textureProbe_)) {
            chopper_ = decodeLevel(ctx.data->wad(file));
            r.clearLevelResources();
            for (const auto& [name, tex] : chopper_.textures) r.textures().add(tex);
            textureProbe_ = chopper_.textures.empty() ? std::string() : chopper_.textures.begin()->first;
            fuselage_ = rotor_ = nullptr;
            for (const auto& [name, e] : chopper_.entities)
                if (const Mesh* f = e.findMesh("MDL_FUSELAGE")) {
                    fuselage_ = f;
                    rotor_ = e.findMesh("MDL_MROTOR");
                }
            rotorY_ = static_cast<float>(chopper_.var("MAINROTOR_YOFFSET", -400)) / 8.0f;
            loadedFile_ = file;
        }
        r.setRetroResolution(false);
        r.beginFrame(ctx.screenWidth, ctx.screenHeight, {0.30f, 0.55f, 0.85f});
        HudRenderer& hud = *ctx.hud;
        hud.begin(ctx.screenWidth, ctx.screenHeight);
        for (int i = 0; i < 24; ++i) {
            float t = static_cast<float>(i) / 24.0f;
            hud.fillRect(-1000, static_cast<float>(i) * 20.0f, 2640, 21, {0.25f + 0.35f * t, 0.45f + 0.35f * t, 0.85f, 1});
        }
        hud.end();
        glClear(GL_DEPTH_BUFFER_BIT);
        float angle = static_cast<float>(frames_) * 0.012f;
        CameraView view;
        view.eye = {std::sin(angle) * 1300.0f, -200.0f + 60.0f * std::sin(angle * 0.7f), std::cos(angle) * 1300.0f};
        // Keep the helicopter in the upper part of the screen, above the menus.
        view.target = {0, 180, -60};
        r.setCamera(view);
        Vec3 scale{kModelScale, kModelScale, kModelScale};
        Vec3 bob{0, 10.0f * std::sin(static_cast<float>(frames_) * 0.05f), 0};
        if (fuselage_) r.drawMesh(*fuselage_, objectTransform(bob, Mat3::identity(), scale));
        if (rotor_) r.drawMesh(*rotor_, objectTransform(bob + Vec3{0, rotorY_, 0}, Mat3::rotationY(static_cast<float>(frames_)), scale));
    }

private:
    LevelData chopper_;
    std::string loadedFile_, textureProbe_;
    const Mesh* fuselage_ = nullptr;
    const Mesh* rotor_ = nullptr;
    float rotorY_ = -50;
    int frames_ = 0;
};

MenuBackdrop& menuBackdrop() {
    static MenuBackdrop backdrop;
    return backdrop;
}

/// Shows an original picture for a while (or until a button is pressed),
/// then continues with the next screen.
class PictureScreen : public Screen {
public:
    PictureScreen(App& app, std::string pictureWad, int frames, std::function<std::unique_ptr<Screen>()> next)
        : Screen(app), picture_(std::move(pictureWad)), frames_(frames), next_(std::move(next)) {}

    void update() override {
        const InputState& in = ctx().input->state();
        ++elapsed_;
        bool skip = in.wasPressed(ButtonAction::Confirm) || in.wasPressed(ButtonAction::Pause);
        // Build the next screen after the picture was shown at least once.
        if ((elapsed_ >= frames_ || skip) && elapsed_ > 1) app_.replaceScreen(next_());
    }
    void render() override {
        HudRenderer& hud = *ctx().hud;
        hud.begin(ctx().screenWidth, ctx().screenHeight);
        drawBackdrop(ctx(), picture_);
        hud.end();
    }

private:
    std::string picture_;
    int frames_;
    int elapsed_ = 0;
    std::function<std::unique_ptr<Screen>()> next_;
};

std::unique_ptr<Screen> makeLevelLoading(App& app, const std::string& levelId) {
    const LevelInfo* info = findLevel(levelId);
    std::string picture = info ? info->imageWad : std::string();
    return std::make_unique<PictureScreen>(app, picture, static_cast<int>(1.5 * kSimulationHz),
                                           [&app, levelId] { return makeGameplayScreen(app, levelId); });
}

const char* medalShort(Medal m) {
    switch (m) {
    case Medal::Gold: return "Gold";
    case Medal::Silver: return "Silber";
    case Medal::Bronze: return "Bronze";
    default: return "";
    }
}

class LevelSelectScreen : public Screen {
public:
    LevelSelectScreen(App& app, LevelGroup group) : Screen(app), menu_(levelGroupName(group)) {
        for (const auto& level : levelCatalog()) {
            if (level.group != group) continue;
            std::string label = std::string(missionKindName(level.kind)) + " " + std::to_string(level.number);
            std::string id = level.id;
            menu_.addAction(label, [this, id] {
                ctx().uiAudio->stopMusic();
                app_.pushScreen(makeLevelLoading(app_, id));
            }).value = [this, id] {
                const LevelRecord* r = ctx().progress->find(id);
                if (!r || !r->completed) return std::string();
                return std::string(medalShort(r->medal)).empty() ? std::string("geschafft") : medalShort(r->medal);
            };
        }
        menu_.addAction("Zurueck", [this] { app_.popScreen(); });
        menu_.setFooter("X: Level starten  Dreieck: zurueck");
    }
    void update() override {
        ctx().uiAudio->startMusic();
        const InputState& in = ctx().input->state();
        if (in.wasPressed(ButtonAction::Back)) {
            app_.popScreen();
            return;
        }
        menu_.update(in, ctx().uiAudio);
    }
    void render() override {
        HudRenderer& hud = *ctx().hud;
        menuBackdrop().draw(ctx());
        hud.begin(ctx().screenWidth, ctx().screenHeight);
        hud.fillRect(60, 10, 520, 460, {0, 0, 0.1f, 0.6f});
        menu_.render(hud, 20, 0.8f);
        hud.end();
    }

private:
    Menu menu_;
};

/// Helicopter selection with a rotating 3D preview.
class ChopperSelectScreen : public Screen {
public:
    explicit ChopperSelectScreen(App& app) : Screen(app) { load(); }

    void update() override {
        ctx().uiAudio->startMusic();
        const InputState& in = ctx().input->state();
        ++frames_;
        int count = static_cast<int>(selectableChoppers().size());
        int& index = ctx().settings->chopperIndex;
        if (in.wasPressed(ButtonAction::MenuLeft) || in.wasPressed(ButtonAction::MenuRight)) {
            index = (index + (in.wasPressed(ButtonAction::MenuRight) ? 1 : -1) + count) % count;
            ctx().uiAudio->move();
            load();
        }
        if (in.wasPressed(ButtonAction::Confirm) || in.wasPressed(ButtonAction::Back)) {
            ctx().uiAudio->confirm();
            app_.saveSettings();
            ctx().renderer->clearLevelResources();
            app_.popScreen();
        }
    }

    void render() override {
        Renderer& r = *ctx().renderer;
        r.setRetroResolution(false);
        r.beginFrame(ctx().screenWidth, ctx().screenHeight, {0.08f, 0.12f, 0.25f});
        CameraView view;
        float angle = static_cast<float>(frames_) * 0.03f;
        view.eye = {std::sin(angle) * 900.0f, -250.0f, std::cos(angle) * 900.0f};
        view.target = {0, 0, -60};
        r.setCamera(view);
        if (fuselage_) {
            Mat4 m = objectTransform({}, Mat3::identity(), {kModelScale, kModelScale, kModelScale});
            r.drawMesh(*fuselage_, m);
            if (rotor_) r.drawMesh(*rotor_, objectTransform({0, rotorY_, 0}, Mat3::rotationY(angle * 3), {kModelScale, kModelScale, kModelScale}));
        }
        HudRenderer& hud = *ctx().hud;
        hud.begin(ctx().screenWidth, ctx().screenHeight);
        hud.drawText("HUBSCHRAUBER", 320, 30, {1, 0.85f, 0.25f, 1}, Align::Center, 1.2f);
        char line[64];
        std::snprintf(line, sizeof line, "<  Modell %d von %zu  >", ctx().settings->chopperIndex + 1, selectableChoppers().size());
        hud.drawText(line, 320, 400, {1, 1, 1, 1}, Align::Center, 0.9f);
        hud.drawText("Links/Rechts: waehlen   X: uebernehmen", 320, 445, {0.7f, 0.7f, 0.8f, 1}, Align::Center, 0.6f);
        hud.end();
    }

private:
    void load() {
        const auto& files = selectableChoppers();
        const std::string& file = files[static_cast<size_t>(ctx().settings->chopperIndex) % files.size()];
        chopper_ = decodeLevel(ctx().data->wad(file));
        Renderer& r = *ctx().renderer;
        r.clearLevelResources();
        for (const auto& [name, tex] : chopper_.textures) r.textures().add(tex);
        fuselage_ = rotor_ = nullptr;
        for (const auto& [name, e] : chopper_.entities)
            if (const Mesh* f = e.findMesh("MDL_FUSELAGE")) {
                fuselage_ = f;
                rotor_ = e.findMesh("MDL_MROTOR1");
            }
        rotorY_ = static_cast<float>(chopper_.var("MAINROTOR_YOFFSET", -400)) / 8.0f;
    }

    LevelData chopper_;
    const Mesh* fuselage_ = nullptr;
    const Mesh* rotor_ = nullptr;
    float rotorY_ = -50;
    int frames_ = 0;
};

class OptionsMenu : public Screen {
public:
    explicit OptionsMenu(App& app) : Screen(app), menu_("OPTIONEN") {
        Settings& s = *ctx().settings;
        menu_.addValue("Vollbild", [&s] { return s.fullscreen ? "An" : "Aus"; }, [this](int) { app_.toggleFullscreen(); });
        menu_.addValue("VSync", [&s] { return s.vsync ? "An" : "Aus"; }, [&s](int) {
            s.vsync = !s.vsync;
            SDL_GL_SetSwapInterval(s.vsync ? 1 : 0);
        });
        menu_.addValue("Retro-Aufloesung (320x240)", [&s] { return s.retroResolution ? "An" : "Aus"; },
                       [&s](int) { s.retroResolution = !s.retroResolution; });
        menu_.addValue("Musik", [&s] { return std::to_string(static_cast<int>(s.musicVolume * 10 + 0.5f)); }, [this, &s](int d) {
            s.musicVolume = std::clamp(s.musicVolume + 0.1f * static_cast<float>(d), 0.0f, 1.0f);
            ctx().audio->setMasterVolumes(s.musicVolume, s.effectsVolume);
        });
        menu_.addValue("Effekte", [&s] { return std::to_string(static_cast<int>(s.effectsVolume * 10 + 0.5f)); }, [this, &s](int d) {
            s.effectsVolume = std::clamp(s.effectsVolume + 0.1f * static_cast<float>(d), 0.0f, 1.0f);
            ctx().audio->setMasterVolumes(s.musicVolume, s.effectsVolume);
        });
        menu_.addAction("Hubschrauber", [this] { app_.pushScreen(std::make_unique<ChopperSelectScreen>(app_)); }).value = [&s] {
            return "Modell " + std::to_string(s.chopperIndex + 1);
        };
        menu_.addAction("Steuerung", [this] { app_.pushScreen(makeControlsMenu(app_)); });
        menu_.addAction("Zurueck", [this] {
            app_.saveSettings();
            app_.popScreen();
        });
    }
    void update() override {
        ctx().uiAudio->startMusic();
        const InputState& in = ctx().input->state();
        if (in.wasPressed(ButtonAction::Back)) {
            app_.saveSettings();
            app_.popScreen();
            return;
        }
        menu_.update(in, ctx().uiAudio);
    }
    void render() override {
        HudRenderer& hud = *ctx().hud;
        menuBackdrop().draw(ctx());
        hud.begin(ctx().screenWidth, ctx().screenHeight);
        hud.fillRect(60, 40, 520, 380, {0, 0, 0.1f, 0.6f});
        menu_.render(hud, 60);
        hud.end();
    }

private:
    Menu menu_;
};

class TitleScreen : public Screen {
public:
    explicit TitleScreen(App& app) : Screen(app), menu_("R/C STUNT COPTER") {
        menu_.addAction("Flugschule", [this] { app_.pushScreen(std::make_unique<LevelSelectScreen>(app_, LevelGroup::Training)); });
        menu_.addAction("Missionen", [this] { app_.pushScreen(std::make_unique<LevelSelectScreen>(app_, LevelGroup::Challenge)); });
        menu_.addAction("Freiflug", [this] { app_.pushScreen(std::make_unique<LevelSelectScreen>(app_, LevelGroup::FunFlight)); });
        menu_.addValue("Spieler", [this] { return std::to_string(ctx().playerCount); },
                       [this](int) { ctx().playerCount = ctx().playerCount == 1 ? 2 : 1; });
        menu_.addAction("Optionen", [this] { app_.pushScreen(makeOptionsMenu(app_)); });
        menu_.addAction("Steuerung", [this] { app_.pushScreen(makeControlsMenu(app_)); });
        menu_.addAction("Beenden", [this] { app_.quit(); });
        menu_.setFooter("Inoffizielle Fan-Neuimplementierung");
    }
    void update() override {
        ctx().uiAudio->startMusic();
        const InputState& in = ctx().input->state();
        bool any = false;
        for (bool b : in.pressed) any |= b;
        idleFrames_ = any ? 0 : idleFrames_ + 1;
        // Attract mode after DEMO_TIMEOUT (600 frames) without input.
        if (idleFrames_ > 600) {
            idleFrames_ = 0;
            ctx().uiAudio->stopMusic();
            app_.pushScreen(makeDemoScreen(app_));
            return;
        }
        menu_.update(in, ctx().uiAudio);
    }
    void render() override {
        HudRenderer& hud = *ctx().hud;
        menuBackdrop().draw(ctx());
        hud.begin(ctx().screenWidth, ctx().screenHeight);
        hud.fillRect(140, 140, 360, 290, {0, 0, 0.1f, 0.55f});
        menu_.render(hud, 150);
        hud.end();
    }

private:
    Menu menu_;
    int idleFrames_ = 0;
};

} // namespace

std::unique_ptr<Screen> makeTitleScreen(App& app) { return std::make_unique<TitleScreen>(app); }
std::unique_ptr<Screen> makeOptionsMenu(App& app) { return std::make_unique<OptionsMenu>(app); }

std::unique_ptr<Screen> makeStartScreen(App& app) {
    GameData& data = *app.context().data;
    std::string problem = hasExtractedGameData(data.dataDir()) ? data.verify() : "No extracted game data found.";
    if (!problem.empty()) {
        // First start: look for the user's disc image and extract it.
        char* base = SDL_GetBasePath();
        std::filesystem::path exeDir = base ? base : "";
        SDL_free(base);
        std::filesystem::path image = findDiscImage(exeDir, data.dataDir());
        if (!image.empty()) return std::make_unique<ExtractScreen>(app, image);
        return std::make_unique<MissingDataScreen>(app, problem);
    }
    static bool fontsLoaded = false;
    if (!fontsLoaded) {
        app.context().hud->loadFonts(data.wad("font.wad"));
        fontsLoaded = true;
    }
    if (!app.context().options->startLevel.empty()) return makeGameplayScreen(app, app.context().options->startLevel);
    // Copyright notice of the original, then the title menu.
    return std::make_unique<PictureScreen>(app, "gi_legal.wad", static_cast<int>(3 * kSimulationHz),
                                           [&app] { return makeTitleScreen(app); });
}

} // namespace rcsc
