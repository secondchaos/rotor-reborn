// Tests of the file format decoders with small synthetic buffers (no
// original data needed).
#include <cstring>

#include "assets/data_catalog.hpp"
#include "assets/disc_image.hpp"
#include "assets/level_data.hpp"
#include "assets/texture.hpp"
#include "assets/wad_file.hpp"
#include "test_framework.hpp"

using namespace rcsc;

namespace {

void put32(Bytes& b, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) b.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}
void put16(Bytes& b, std::uint16_t v) {
    b.push_back(static_cast<std::uint8_t>(v));
    b.push_back(static_cast<std::uint8_t>(v >> 8));
}
void putName(Bytes& b, const char* name, size_t size) {
    size_t start = b.size();
    b.resize(start + size, 0);
    std::memcpy(b.data() + start, name, std::min(size, std::strlen(name)));
}

/// Builds one WAD record with the given info word and body.
Bytes record(std::uint32_t type, const char* name, std::uint32_t info0, const Bytes& body) {
    Bytes r;
    put32(r, static_cast<std::uint32_t>(0x48 + body.size() - 4));
    put32(r, type);
    put32(r, info0);
    r.resize(0x28, 0);
    putName(r, name, 32);
    r.insert(r.end(), body.begin(), body.end());
    return r;
}

} // namespace

TEST_CASE("formats: WAD records and variables") {
    Bytes wad = record(6000, "CHOPPER_Y_POS", static_cast<std::uint32_t>(-800), {});
    Bytes tex;
    put32(tex, 4);
    put32(tex, 4);
    put32(tex, 16);
    put32(tex, 48);
    for (int i = 0; i < 16; ++i) put16(tex, i == 0 ? 0 : 0x7FFF);
    for (int i = 0; i < 8; ++i) tex.push_back(0x10); // pixels: 0,1,0,1,...
    Bytes texRecord = record(1000, "TEST", 0xFFFFFFFF, tex);
    wad.insert(wad.end(), texRecord.begin(), texRecord.end());

    WadFile file(wad, "test.wad");
    CHECK(file.records().size() == 2);
    CHECK(file.variable("CHOPPER_Y_POS").value_or(0) == -800);
    CHECK(!file.variable("MISSING"));
    const WadRecord* r = file.find(WadRecordType::Texture, "TEST");
    CHECK(r != nullptr);
    if (r) {
        Texture t = decodeTexture(*r);
        CHECK(t.width == 4 && t.height == 4 && t.bitsPerPixel == 4);
        auto rgba = t.toRgba();
        CHECK(rgba[0] == 0);           // color 0x0000 is transparent
        CHECK(rgba[1] == 0xFFFFFFFFu); // white, opaque
    }
}

TEST_CASE("formats: corrupt WAD is rejected") {
    Bytes bad = record(6000, "X", 1, {});
    bad[0] = 0xFF; // length beyond the buffer
    bool threw = false;
    try {
        WadFile f(bad, "bad.wad");
    } catch (const FormatError&) {
        threw = true;
    }
    CHECK(threw);
}

TEST_CASE("formats: PSX color conversion") {
    CHECK(psxColorToRgba(0) == 0);
    CHECK(psxColorToRgba(0x001F) == 0xFF0000FFu); // pure red
    CHECK(psxColorToRgba(0x7C00) == 0xFFFF0000u); // pure blue
}

TEST_CASE("formats: DATA.CAT header") {
    Bytes h = {1, 2, 4, 8, 1, 0, 5, 0};
    put32(h, 0);
    put32(h, 0x800);
    put32(h, 2);
    put32(h, 0);
    put32(h, 0x1000);
    put32(h, 100);
    put32(h, 0x1800);
    put32(h, 5000);
    for (const char* n : {"data.dir", "a.wad", "b.str"}) {
        h.insert(h.end(), n, n + std::strlen(n));
        h.push_back(0);
    }
    DataCatalog c = DataCatalog::parse(h);
    CHECK(c.entries().size() == 2);
    CHECK(c.entries()[0].name == "a.wad" && c.entries()[0].offset == 0x1000 && c.entries()[0].size == 100);
    CHECK(c.find("B.STR").has_value());
    CHECK(isStreamedEntry("b.str") && !isStreamedEntry("a.wad"));
}

TEST_CASE("formats: cue sheet parsing") {
    CHECK(parseCueDataFile("FILE \"My Game.bin\" BINARY\n  TRACK 01 MODE2/2352\n").value_or("") == "My Game.bin");
    CHECK(parseCueDataFile("FILE game.bin BINARY\n").value_or("") == "game.bin");
    CHECK(!parseCueDataFile("TRACK 01 AUDIO\n"));
}

TEST_CASE("formats: height field interpolation") {
    HeightField h;
    h.present = true;
    h.samples.assign(HeightField::kSamples * HeightField::kSamples, 0);
    // raise one sample at grid (17, 16) = world x 512, z 0 by 100 units
    h.samples[16 * HeightField::kSamples + 17] = -100;
    CHECK_NEAR(h.heightAt(0, 0), 800, 1e-4);
    CHECK_NEAR(h.heightAt(512, 0), 700, 1e-4);
    CHECK_NEAR(h.heightAt(256, 0), 750, 1e-4);
    CHECK_NEAR(h.heightAt(-5000, 3000), 800, 1e-4);
    CHECK_NEAR(h.heightAt(100000, 0), 800, 1e-4); // clamped outside the grid
}
