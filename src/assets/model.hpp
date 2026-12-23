#pragma once
// Entity records (type 3000): an object type made of one or more meshes
// plus optional animation data.
//
// The body is a list of chunks { u32 chunkType, u32 byteLength, data }:
//   1000 mesh header : char name[32], u32 vertexCount, u32 faceCount, u32, u32
//   2000 vertices    : u32 n, n x { s32 index, s32 x, s32 y, s32 z }
//   4000 bounds      : s32 minX, maxX, minY, maxY, minZ, maxZ
//   2010 tex coords  : u32 n, n x { s32 index, s32 u, s32 v }   (0..255)
//   3000 faces       : u32 n, n x { s32 index, s32 a, s32 b, s32 c, s32 d }
//                      (all faces are triangles, d == c)
//   3010 face texture: u32 n, n x { s32 index, char textureName[32] }
//   3020 face shading: u32 n, n x { s32 index, s32 flags[3], s32 material[9],
//                                   s32 vertexColor[3][3] }  (128 = neutral)
//   5000/6xxx        : animation (kept raw, see docs/REVERSE_ENGINEERING.md)
//   6999             : end of entity
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "assets/wad_file.hpp"
#include "core/math.hpp"

namespace rcsc {

/// Original models are stored at 8x the world scale (the game shifts model
/// coordinates right by 3 before transforming them).
constexpr float kModelScale = 1.0f / 8.0f;

/// How a face is combined with what is already on screen.
///   0       opaque
///   2       subtractive (shadows: background minus texture)
///   other   additive; the value scales the added color, 127 = 1.0
///           (rotor blur discs, water, mist, glows)
using BlendValue = int;

struct MeshFace {
    std::array<int, 3> vertex{};
    std::string texture;
    bool doubleSided = false;          ///< shading word 1 (not used for culling, kept for reference)
    bool gouraud = true;               ///< shading word 2: per corner colors, else flat material color
    BlendValue blend = 0;              ///< shading word 3
    std::array<std::array<std::uint8_t, 3>, 3> vertexColor{}; ///< RGB per corner, 128 = 1.0
    std::array<std::uint8_t, 3> flatColor{128, 128, 128};    ///< used when not gouraud
};

struct Mesh {
    std::string name;            ///< e.g. "MDL_FUSELAGE"
    std::vector<Vec3> vertices;  ///< original units, Y down
    std::vector<Vec2> uvs;       ///< per vertex, 0..1
    Vec3 boundsMin, boundsMax;
    std::vector<MeshFace> faces;
};

struct EntityChunk {
    std::uint32_t type = 0;
    std::vector<std::int32_t> words;
};

struct Entity {
    std::string name;            ///< e.g. "ENT_TREE"
    std::vector<Mesh> meshes;
    std::vector<EntityChunk> animationChunks;

    const Mesh* findMesh(const std::string& meshName) const;
};

Entity decodeEntity(const WadRecord& record);

} // namespace rcsc
