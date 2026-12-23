#include "assets/model.hpp"

#include <algorithm>
#include <format>

namespace rcsc {
namespace {

enum ChunkType : std::uint32_t {
    kMeshHeader = 1000,
    kVertices = 2000,
    kTexCoords = 2010,
    kFaces = 3000,
    kFaceTextures = 3010,
    kFaceShading = 3020,
    kBounds = 4000,
    kEnd = 6999,
};

std::uint8_t toByte(std::int32_t v) { return static_cast<std::uint8_t>(std::clamp(v, 0, 255)); }

/// Index fields are stored explicitly; validate them so that corrupt data
/// cannot cause out of range access later.
int checkedIndex(std::int32_t index, size_t count, const char* what) {
    if (index < 0 || static_cast<size_t>(index) >= count)
        throw FormatError(std::format("mesh {} index {} out of range ({})", what, index, count));
    return index;
}

void readVertices(ByteReader& r, Mesh& mesh) {
    std::uint32_t n = r.u32();
    mesh.vertices.assign(n, {});
    for (std::uint32_t i = 0; i < n; ++i) {
        int idx = checkedIndex(r.s32(), n, "vertex");
        float x = static_cast<float>(r.s32());
        float y = static_cast<float>(r.s32());
        float z = static_cast<float>(r.s32());
        mesh.vertices[static_cast<size_t>(idx)] = {x, y, z};
    }
}

void readTexCoords(ByteReader& r, Mesh& mesh) {
    std::uint32_t n = r.u32();
    mesh.uvs.assign(std::max<size_t>(n, mesh.vertices.size()), {});
    for (std::uint32_t i = 0; i < n; ++i) {
        int idx = checkedIndex(r.s32(), mesh.uvs.size(), "uv");
        float u = static_cast<float>(r.s32());
        float v = static_cast<float>(r.s32());
        // Texture coordinates are stored 0..255 across the texture with the
        // U axis mirrored (verified with asymmetric textures, e.g. the drain
        // quarters of the hover pads and the chalk board drawings).
        mesh.uvs[static_cast<size_t>(idx)] = {(255.0f - u) / 255.0f, v / 255.0f};
    }
}

void readFaces(ByteReader& r, Mesh& mesh) {
    std::uint32_t n = r.u32();
    mesh.faces.assign(n, {});
    for (std::uint32_t i = 0; i < n; ++i) {
        int idx = checkedIndex(r.s32(), n, "face");
        auto& f = mesh.faces[static_cast<size_t>(idx)];
        for (int k = 0; k < 3; ++k) f.vertex[static_cast<size_t>(k)] = checkedIndex(r.s32(), mesh.vertices.size(), "face vertex");
        r.s32(); // fourth corner, always equal to the third (triangles only)
    }
}

void readFaceTextures(ByteReader& r, Mesh& mesh) {
    std::uint32_t n = r.u32();
    for (std::uint32_t i = 0; i < n; ++i) {
        int idx = checkedIndex(r.s32(), mesh.faces.size(), "face texture");
        mesh.faces[static_cast<size_t>(idx)].texture = r.fixedString(32);
    }
}

void readFaceShading(ByteReader& r, Mesh& mesh) {
    std::uint32_t n = r.u32();
    for (std::uint32_t i = 0; i < n; ++i) {
        int idx = checkedIndex(r.s32(), mesh.faces.size(), "face shading");
        auto& f = mesh.faces[static_cast<size_t>(idx)];
        f.doubleSided = r.s32() != 0;
        f.gouraud = r.s32() != 0;
        f.blend = std::clamp(r.s32(), 0, 255);
        std::int32_t material[9];
        for (auto& m : material) m = r.s32();
        f.flatColor = {toByte(material[0]), toByte(material[1]), toByte(material[2])};
        for (auto& corner : f.vertexColor)
            for (auto& channel : corner) channel = toByte(r.s32());
    }
}

} // namespace

const Mesh* Entity::findMesh(const std::string& meshName) const {
    for (const auto& m : meshes)
        if (m.name == meshName) return &m;
    return nullptr;
}

Entity decodeEntity(const WadRecord& record) {
    Entity entity;
    entity.name = record.name;
    ByteReader r(record.body);
    Mesh* mesh = nullptr;
    while (r.remaining() >= 8) {
        std::uint32_t type = r.u32();
        std::uint32_t length = r.u32();
        size_t end = r.position() + length;
        if (end > r.size()) throw FormatError(std::format("{}: chunk {} exceeds record", entity.name, type));
        ByteReader chunk(r.bytes(length));
        switch (type) {
        case kMeshHeader:
            entity.meshes.emplace_back();
            mesh = &entity.meshes.back();
            mesh->name = chunk.fixedString(32);
            break;
        case kVertices: if (mesh) readVertices(chunk, *mesh); break;
        case kTexCoords: if (mesh) readTexCoords(chunk, *mesh); break;
        case kFaces: if (mesh) readFaces(chunk, *mesh); break;
        case kFaceTextures: if (mesh) readFaceTextures(chunk, *mesh); break;
        case kFaceShading: if (mesh) readFaceShading(chunk, *mesh); break;
        case kBounds:
            if (mesh) {
                float v[6];
                for (float& x : v) x = static_cast<float>(chunk.s32());
                mesh->boundsMin = {v[0], v[2], v[4]};
                mesh->boundsMax = {v[1], v[3], v[5]};
            }
            break;
        case kEnd: return entity;
        default: {
            EntityChunk c;
            c.type = type;
            while (chunk.remaining() >= 4) c.words.push_back(chunk.s32());
            entity.animationChunks.push_back(std::move(c));
            break;
        }
        }
    }
    return entity;
}

} // namespace rcsc
