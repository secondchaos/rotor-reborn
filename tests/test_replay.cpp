#include "assets/game_data.hpp"
#include "assets/replay.hpp"
#include "test_framework.hpp"

using namespace rcsc;

TEST_CASE("replay: original demo decodes (needs game data)") {
    std::string dir = testing::gameDataDir();
    if (dir.empty()) return;
    GameData data(dir);
    const WadRecord* rec = data.wad("level3c.wad").find(WadRecordType::Replay, "VCR REPLAY");
    CHECK(rec != nullptr);
    if (!rec) return;
    Replay r = decodeReplay(*rec);
    CHECK(r.ticks.size() > 1300 && r.ticks.size() < 1400);
    CHECK_NEAR(r.startPosition.x, -370, 1);
    CHECK_NEAR(r.startPosition.z, 2028, 1);
}
