#pragma once
// Texture records (type 1000) and full screen pictures (type 666).
//
// Texture body layout:
//   u32 size        width = height in pixels (4..256)
//   u32 bitsPerPixel 4 or 8
//   u32 headerSize  always 16 (offset of the palette)
//   u32 pixelOffset offset of the pixel data (16 + palette bytes)
//   u16 palette[16 or 256]   PSX 15 bit colors (see psxColorToRgba)
//   pixels, row major, 4 bit pixels packed low nibble first
//
// Picture body layout: u32 width, u32 16, u32 0, u32 16, then width*h u16.
#include <cstdint>
#include <string>
#include <vector>

#include "assets/wad_file.hpp"

namespace rcsc {

/// Converts a PSX 15 bit color (bit 0-4 red, 5-9 green, 10-14 blue,
/// bit 15 = semi transparency flag) into 0xAABBGGRR (little endian RGBA8).
/// Color 0x0000 is the hardware's "fully transparent" value.
std::uint32_t psxColorToRgba(std::uint16_t color);

struct Texture {
    std::string name;
    int width = 0;
    int height = 0;
    int bitsPerPixel = 0;
    bool flagSolid = false;              ///< info flag (tiny single color textures)
    std::vector<std::uint16_t> palette;  ///< raw PSX colors
    std::vector<std::uint8_t> indices;   ///< one palette index per pixel

    /// Decoded RGBA8 pixels (transparent where the PSX color is 0x0000).
    std::vector<std::uint32_t> toRgba() const;
    /// True if the palette contains semi transparent or transparent entries.
    bool hasTransparentPixels() const;
};

Texture decodeTexture(const WadRecord& record);

struct Picture {
    int width = 0;
    int height = 0;
    std::vector<std::uint32_t> rgba;
};

Picture decodePicture(const WadRecord& record);

} // namespace rcsc
