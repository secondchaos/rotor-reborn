#include "assets/texture.hpp"

#include <format>

namespace rcsc {

std::uint32_t psxColorToRgba(std::uint16_t c) {
    if (c == 0) return 0; // transparent
    auto expand = [](unsigned v5) { return (v5 << 3) | (v5 >> 2); };
    std::uint32_t r = expand(c & 31u);
    std::uint32_t g = expand((c >> 5) & 31u);
    std::uint32_t b = expand((c >> 10) & 31u);
    return 0xFF000000u | (b << 16) | (g << 8) | r;
}

Texture decodeTexture(const WadRecord& record) {
    ByteReader r(record.body);
    Texture t;
    t.name = record.name;
    t.width = t.height = static_cast<int>(r.u32());
    t.bitsPerPixel = static_cast<int>(r.u32());
    std::uint32_t paletteOffset = r.u32();
    std::uint32_t pixelOffset = r.u32();
    t.flagSolid = readU32(record.info, 4) != 0;
    if ((t.bitsPerPixel != 4 && t.bitsPerPixel != 8) || t.width <= 0 || t.width > 1024)
        throw FormatError(std::format("texture {}: unsupported format {}x{} {}bpp", t.name, t.width, t.height,
                                      t.bitsPerPixel));
    size_t colors = t.bitsPerPixel == 4 ? 16 : 256;
    r.seek(paletteOffset);
    t.palette.resize(colors);
    for (auto& c : t.palette) c = r.u16();

    r.seek(pixelOffset);
    size_t pixelCount = static_cast<size_t>(t.width) * static_cast<size_t>(t.height);
    t.indices.resize(pixelCount);
    if (t.bitsPerPixel == 8) {
        auto px = r.bytes(pixelCount);
        t.indices.assign(px.begin(), px.end());
    } else {
        auto px = r.bytes(pixelCount / 2);
        for (size_t i = 0; i < px.size(); ++i) {
            t.indices[2 * i] = px[i] & 0x0F;
            t.indices[2 * i + 1] = px[i] >> 4;
        }
    }
    return t;
}

std::vector<std::uint32_t> Texture::toRgba() const {
    std::vector<std::uint32_t> out(indices.size());
    for (size_t i = 0; i < indices.size(); ++i) out[i] = psxColorToRgba(palette[indices[i]]);
    return out;
}

bool Texture::hasTransparentPixels() const {
    for (auto c : palette)
        if (c == 0) return true;
    return false;
}

Picture decodePicture(const WadRecord& record) {
    ByteReader r(record.body);
    Picture p;
    p.width = static_cast<int>(r.u32());
    r.u32();
    r.u32();
    std::uint32_t pixelOffset = r.u32();
    if (p.width <= 0 || p.width > 1024) throw FormatError("picture: bad width");
    r.seek(pixelOffset);
    p.height = static_cast<int>(r.remaining() / (2 * static_cast<size_t>(p.width)));
    p.rgba.resize(static_cast<size_t>(p.width) * static_cast<size_t>(p.height));
    for (auto& px : p.rgba) {
        std::uint16_t c = r.u16();
        px = psxColorToRgba(c) | 0xFF000000u; // pictures are opaque
    }
    return p;
}

} // namespace rcsc
