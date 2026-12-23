// ADPCM decoder and multi-mesh classification.
#include "assets/psx_audio.hpp"
#include "game/object_visuals.hpp"
#include "test_framework.hpp"

using namespace rcsc;

TEST_CASE("audio: ADPCM block decoding with filter 0 and loop flags") {
    Bytes data(32, 0);
    // block 0: shift 12, filter 0, flag "loop start"; nibbles 1 and -1 (0xF)
    data[0] = 0x0C;
    data[1] = 0x04;
    data[2] = 0xF1; // first sample nibble 1, second nibble -1
    // block 1: end of sound with repeat
    data[16] = 0x0C;
    data[17] = 0x03;
    DecodedAdpcm d = decodePsxAdpcm(data);
    CHECK(d.samples.size() == 56);
    CHECK(d.samples[0] == 1);   // (1 << 12) >> 12
    CHECK(d.samples[1] == -1);
    CHECK(d.loopStart == 0);
    CHECK(d.loops);
}

TEST_CASE("audio: ADPCM prediction filter 1 accumulates") {
    Bytes data(16, 0);
    data[0] = 0x10 | 0x08; // filter 1, shift 8
    data[1] = 0x01;        // end
    data[2] = 0x07;        // first sample nibble 7 -> (7<<12)>>8 = 112
    DecodedAdpcm d = decodePsxAdpcm(data);
    CHECK(d.samples[0] == 112);
    // next samples are predicted: s = prev * 60/64
    CHECK(d.samples[1] == (112 * 60 + 32) / 64);
    CHECK(!d.loops);
}

TEST_CASE("audio: SPU pitch to sample rate") {
    CHECK(spuPitchToRate(0x1000) == 44100);
    CHECK(spuPitchToRate(0x0800) == 22050);
}

namespace {
Mesh named(const char* name) {
    Mesh m;
    m.name = name;
    return m;
}
} // namespace

TEST_CASE("visuals: flip book frames, markers and parts") {
    Entity e;
    e.meshes = {named("MDL_AWATERB"), named("MDL_BWATERB"), named("MDL_CWATERB"), named("MDL_HPADARRW"),
                named("MDL_BASKET")};
    EntityVisual v = classifyEntityMeshes(e);
    CHECK(v.frameGroupCount == 1);
    CHECK(v.meshes[3].role == MeshRole::TargetMarker);
    CHECK(v.meshes[4].role == MeshRole::Part);
    VisualState s;
    s.time = 0;
    auto shown = visibleMeshes(v, s);
    CHECK(shown.size() == 2); // frame A + basket
    CHECK(shown[0]->name == "MDL_AWATERB");
    s.time = 0.13f; // next frame at 8 fps
    s.isTarget = true;
    shown = visibleMeshes(v, s);
    CHECK(shown.size() == 3);
    CHECK(shown[0]->name == "MDL_BWATERB");
}

TEST_CASE("visuals: a single A-prefixed mesh is a normal part") {
    Entity e;
    e.meshes = {named("MDL_AANDSML"), named("MDL_HPADARRW")};
    EntityVisual v = classifyEntityMeshes(e);
    CHECK(v.meshes[0].role == MeshRole::Part);
    CHECK(visibleMeshes(v, {}).size() == 1);
}
