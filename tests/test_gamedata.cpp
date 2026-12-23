// Integration tests with the user's extracted original data. They are
// skipped automatically when no data is installed (e.g. on CI).
#include "assets/game_data.hpp"
#include "game/level_catalog.hpp"
#include "game/world.hpp"
#include "test_framework.hpp"

using namespace rcsc;

TEST_CASE("gamedata: every level and helicopter decodes") {
    std::string dir = testing::gameDataDir();
    if (dir.empty()) {
        std::printf("  (skipped: no extracted game data)\n");
        return;
    }
    GameData data(dir);
    CHECK(data.verify().empty());
    for (const auto& info : levelCatalog()) {
        CHECK(data.hasFile(info.levelWad));
        try {
            World world(data, info, info.chopperWad);
            CHECK(world.heliModel().fuselage != nullptr);
            CHECK(!world.objects().empty());
            CHECK(world.level().heightField.present);
        } catch (const std::exception& e) {
            testing::reportFailure(__FILE__, __LINE__, info.id + ": " + e.what());
        }
    }
    for (const auto& chopper : chopperFiles()) CHECK(data.hasFile(chopper));
}

TEST_CASE("gamedata: hover level matches known values") {
    std::string dir = testing::gameDataDir();
    if (dir.empty()) return;
    GameData data(dir);
    const LevelData& hov1 = data.level("hov1.wad");
    CHECK(hov1.var("MAX_CHOP_HEIGHT") == -1300);
    CHECK(hov1.var("EXTENT_XMAX") == 2200);
    int pads = 0;
    for (const auto& o : hov1.objects) pads += o.script == "CODE_HOVER" ? 1 : 0;
    CHECK(pads == 5);
}
