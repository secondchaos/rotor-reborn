#include "ui/screens.hpp"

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
/// the original disc image (drag & drop or rcsc-extract).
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
                               "\n\nR/C Stunt Copter Reborn needs the data of your original PlayStation disc."
                               "\n\nDrag & drop the .cue file of your disc image onto this window, or run:\n"
                               "  rcsc-extract \"R-C Stunt Copter.cue\"\n\nPress Escape to quit.";
            std::fprintf(stderr, "%s\n", text.c_str());
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Game data missing", text.c_str(), nullptr);
        }
    }

private:
    std::string reason_;
    bool shown_ = false;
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
            menu_.addAction(label, [this, id] { app_.pushScreen(makeGameplayScreen(app_, id)); }).value = [this, id] {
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
        hud.begin(ctx().screenWidth, ctx().screenHeight);
        drawBackdrop(ctx(), "gi_menu.wad");
        hud.fillRect(60, 10, 520, 460, {0, 0, 0.1f, 0.6f});
        float scale = menu_.items().size() > 12 ? 0.6f : 0.8f;
        menu_.render(hud, 20, scale);
        hud.end();
    }

private:
    Menu menu_;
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
        menu_.addValue("Musik", [&s] { return std::to_string(static_cast<int>(s.musicVolume * 10 + 0.5f)); }, [this, &s](int d) {
            s.musicVolume = std::clamp(s.musicVolume + 0.1f * static_cast<float>(d), 0.0f, 1.0f);
            ctx().audio->setMasterVolumes(s.musicVolume, s.effectsVolume);
        });
        menu_.addValue("Effekte", [&s] { return std::to_string(static_cast<int>(s.effectsVolume * 10 + 0.5f)); }, [this, &s](int d) {
            s.effectsVolume = std::clamp(s.effectsVolume + 0.1f * static_cast<float>(d), 0.0f, 1.0f);
            ctx().audio->setMasterVolumes(s.musicVolume, s.effectsVolume);
        });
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
        hud.begin(ctx().screenWidth, ctx().screenHeight);
        drawBackdrop(ctx(), "gi_menu.wad");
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
        menu_.addAction("Optionen", [this] { app_.pushScreen(makeOptionsMenu(app_)); });
        menu_.addAction("Steuerung", [this] { app_.pushScreen(makeControlsMenu(app_)); });
        menu_.addAction("Beenden", [this] { app_.quit(); });
        menu_.setFooter("Inoffizielle Fan-Neuimplementierung");
    }
    void update() override {
        ctx().uiAudio->startMusic();
        menu_.update(ctx().input->state(), ctx().uiAudio);
    }
    void render() override {
        HudRenderer& hud = *ctx().hud;
        hud.begin(ctx().screenWidth, ctx().screenHeight);
        drawBackdrop(ctx(), "gi_menu.wad");
        hud.fillRect(140, 140, 360, 290, {0, 0, 0.1f, 0.55f});
        menu_.render(hud, 150);
        hud.end();
    }

private:
    Menu menu_;
};

} // namespace

std::unique_ptr<Screen> makeTitleScreen(App& app) { return std::make_unique<TitleScreen>(app); }
std::unique_ptr<Screen> makeOptionsMenu(App& app) { return std::make_unique<OptionsMenu>(app); }

std::unique_ptr<Screen> makeStartScreen(App& app) {
    GameData& data = *app.context().data;
    std::string problem = hasExtractedGameData(data.dataDir()) ? data.verify() : "No extracted game data found.";
    if (!problem.empty()) return std::make_unique<MissingDataScreen>(app, problem);
    static bool fontsLoaded = false;
    if (!fontsLoaded) {
        app.context().hud->loadFonts(data.wad("font.wad"));
        fontsLoaded = true;
    }
    if (!app.context().options->startLevel.empty()) return makeGameplayScreen(app, app.context().options->startLevel);
    return makeTitleScreen(app);
}

} // namespace rcsc
