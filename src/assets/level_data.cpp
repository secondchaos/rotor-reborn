#include "assets/level_data.hpp"

#include <algorithm>
#include <cmath>

#include "core/log.hpp"

namespace rcsc {

ObjectPlacement decodeObjectPlacement(const WadRecord& record) {
    ByteReader r(record.body);
    ObjectPlacement o;
    o.entityName = r.fixedString(32);
    o.word8 = r.s32();
    auto readVec = [&r]() {
        float x = fixed16ToFloat(r.s32());
        float y = fixed16ToFloat(r.s32());
        float z = fixed16ToFloat(r.s32());
        return Vec3{x, y, z};
    };
    o.scale = readVec();
    o.position = readVec();
    Vec3 rot = readVec();
    o.rotation = {psxAngleToRadians(rot.x), psxAngleToRadians(rot.y), psxAngleToRadians(rot.z)};
    o.word18 = r.s32();
    for (auto& p : o.params) p = r.s32();
    o.script = r.fixedString(16);
    for (auto& e : o.extra) e = r.remaining() >= 4 ? r.s32() : 0;
    return o;
}

SpriteDef decodeSprite(const WadRecord& record) {
    ByteReader r(record.body);
    SpriteDef s;
    s.u0 = r.s32();
    s.v0 = r.s32();
    s.u1 = r.s32();
    s.v1 = r.s32();
    r.s32();
    s.x = r.s32();
    s.y = r.s32();
    s.width = r.s32();
    s.height = r.s32();
    s.name = r.fixedString(32);
    s.texture = r.fixedString(32);
    return s;
}

TextDef decodeTextChunk(const WadRecord& record) {
    ByteReader r(record.body);
    TextDef t;
    t.x = r.s32();
    t.y = r.s32();
    t.centered = r.s32();
    t.r = r.s32();
    t.g = r.s32();
    t.b = r.s32();
    r.s32();
    r.s32();
    t.text = r.fixedString(32);
    t.name = r.fixedString(32);
    t.font = r.fixedString(32);
    std::replace(t.text.begin(), t.text.end(), '_', ' ');
    return t;
}

float HeightField::sample(int ix, int iz) const {
    if (!present) return kBaseHeight;
    ix = std::clamp(ix, 0, kSamples - 1);
    iz = std::clamp(iz, 0, kSamples - 1);
    return kBaseHeight + samples[static_cast<size_t>(iz * kSamples + ix)];
}

float HeightField::heightAt(float x, float z) const {
    if (!present) return kBaseHeight;
    float gx = (x - kOrigin) / kCellSize;
    float gz = (z - kOrigin) / kCellSize;
    int ix = static_cast<int>(std::floor(gx));
    int iz = static_cast<int>(std::floor(gz));
    float fx = gx - static_cast<float>(ix);
    float fz = gz - static_cast<float>(iz);
    float h00 = sample(ix, iz), h10 = sample(ix + 1, iz);
    float h01 = sample(ix, iz + 1), h11 = sample(ix + 1, iz + 1);
    // Each cell is split along the diagonal from (1,0) to (0,1).
    if (fx + fz <= 1.0f) return h00 + (h10 - h00) * fx + (h01 - h00) * fz;
    return h11 + (h01 - h11) * (1.0f - fx) + (h10 - h11) * (1.0f - fz);
}

HeightField decodeHeightField(const WadRecord& record) {
    // The body starts with per-tile data (16 tiles x 9 x 9 samples + 16
    // words, 2624 bytes) followed by the shared 33 x 33 grid that is used for
    // collision.
    constexpr size_t kGridOffset = 2624;
    HeightField h;
    size_t count = static_cast<size_t>(HeightField::kSamples * HeightField::kSamples);
    if (record.body.size() < kGridOffset + count * 2) throw FormatError("height map too small");
    ByteReader r(record.body, kGridOffset);
    h.samples.resize(count);
    for (auto& s : h.samples) s = r.s16();
    h.present = true;
    return h;
}

int LevelData::var(const std::string& name, int fallback) const {
    auto it = variables.find(name);
    return it == variables.end() ? fallback : it->second;
}

LevelData decodeLevel(const WadFile& wad) {
    LevelData level;
    level.fileName = wad.fileName();
    for (const auto& rec : wad.records()) {
        try {
            switch (static_cast<WadRecordType>(rec.type)) {
            case WadRecordType::Variable: level.variables[rec.name] = static_cast<int>(readU32(rec.info, 0)); break;
            case WadRecordType::CreateObject: level.objects.push_back(decodeObjectPlacement(rec)); break;
            case WadRecordType::Texture: level.textures.emplace(rec.name, decodeTexture(rec)); break;
            case WadRecordType::Entity: level.entities.emplace(rec.name, decodeEntity(rec)); break;
            case WadRecordType::SpriteData: level.sprites.push_back(decodeSprite(rec)); break;
            case WadRecordType::TextChunk: level.texts.push_back(decodeTextChunk(rec)); break;
            case WadRecordType::AiCodeName: level.scriptNames.push_back(rec.name); break;
            case WadRecordType::HeightMap: level.heightField = decodeHeightField(rec); break;
            case WadRecordType::ColorMap: {
                ByteReader r(rec.body);
                while (r.remaining() >= 4) level.colorMap.push_back(r.u32());
                break;
            }
            default: break;
            }
        } catch (const FormatError& e) {
            log::warn("{}: record '{}' (type {}) skipped: {}", wad.fileName(), rec.name, rec.type, e.what());
        }
    }
    return level;
}

void mergeAssets(LevelData& target, const LevelData& extra) {
    for (const auto& [name, tex] : extra.textures) target.textures.emplace(name, tex);
    for (const auto& [name, ent] : extra.entities) target.entities.emplace(name, ent);
    for (const auto& s : extra.sprites) target.sprites.push_back(s);
    for (const auto& t : extra.texts) target.texts.push_back(t);
}

} // namespace rcsc
