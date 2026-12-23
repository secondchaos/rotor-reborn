#pragma once
// High level view of a level WAD (e.g. "hov1.wad"): settings, object
// placements, terrain and the referenced textures/entities.
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "assets/model.hpp"
#include "assets/texture.hpp"
#include "assets/wad_file.hpp"
#include "core/math.hpp"

namespace rcsc {

/// One "CREATE OBJECT DATA" record (152 byte body, 38 words):
///   words 0-7   entity name (char[32], e.g. "ENT_HOVERPAD")
///   word  8     unknown (0)
///   words 9-11  scale x,y,z    (16.16 fixed point)
///   words 12-14 position x,y,z (16.16, original units, Y down)
///   words 15-17 rotation x,y,z (16.16, 4096 = full turn)
///   word  18    unknown
///   words 19-25 behaviour parameters (meaning depends on the script)
///   words 26-29 behaviour script name (char[16], e.g. "CODE_HOVER")
///   words 30-37 further parameters
struct ObjectPlacement {
    std::string entityName;
    Vec3 scale{1, 1, 1};
    Vec3 position;
    Vec3 rotation; ///< radians
    std::string script;
    std::array<std::int32_t, 7> params{};
    std::array<std::int32_t, 8> extra{};
    std::int32_t word8 = 0;
    std::int32_t word18 = 0;
};

ObjectPlacement decodeObjectPlacement(const WadRecord& record);

/// UI sprite: a rectangle inside a texture ("SPRITE DATA" records).
struct SpriteDef {
    std::string name;     ///< "SPR_*"
    std::string texture;  ///< texture record name
    int u0 = 0, v0 = 0, u1 = 0, v1 = 0; ///< texel rectangle (inclusive)
    int x = 0, y = 0;     ///< default screen position
    int width = 0, height = 0;
};

SpriteDef decodeSprite(const WadRecord& record);

/// Positioned UI text ("TEXT CHUNK DATA" records).
struct TextDef {
    std::string name;   ///< "TXT_*"
    std::string text;   ///< underscores mean spaces
    std::string font;
    int x = 0, y = 0;
    int r = 128, g = 128, b = 128;
    int centered = 0;
};

TextDef decodeTextChunk(const WadRecord& record);

/// Terrain height field: 33 x 33 samples, 512 units apart, centred on the
/// origin (covers -8192..+8192 on X and Z). Values are offsets from the base
/// floor height 800 (negative = higher, because Y points down).
struct HeightField {
    static constexpr int kSamples = 33;
    static constexpr float kCellSize = 512.0f;
    static constexpr float kOrigin = -8192.0f;
    static constexpr float kBaseHeight = 800.0f;
    std::vector<std::int16_t> samples; ///< row major, row = Z index
    bool present = false;

    /// Floor Y (down positive) at world position x/z, piecewise linear over
    /// two triangles per cell. Outside the grid the edge value is used.
    float heightAt(float x, float z) const;
    float sample(int ix, int iz) const;
};

HeightField decodeHeightField(const WadRecord& record);

struct LevelData {
    std::string fileName;
    std::map<std::string, int> variables;
    std::vector<ObjectPlacement> objects;
    std::map<std::string, Texture> textures;
    std::map<std::string, Entity> entities;
    std::vector<SpriteDef> sprites;
    std::vector<TextDef> texts;
    std::vector<std::string> scriptNames; ///< original behaviour scripts contained
    HeightField heightField;
    std::vector<std::uint32_t> colorMap; ///< raw terrain colors (0xCCBBGGRR)

    int var(const std::string& name, int fallback = 0) const;
    bool hasVar(const std::string& name) const { return variables.contains(name); }
};

/// Decodes everything we understand from a WAD. Unknown records are ignored.
LevelData decodeLevel(const WadFile& wad);

/// Adds the textures/entities/sprites/texts of `extra` that are not yet in `target`.
void mergeAssets(LevelData& target, const LevelData& extra);

} // namespace rcsc
