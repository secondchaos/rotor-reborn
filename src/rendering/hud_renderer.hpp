#pragma once
// 2D drawing for menus and the in-game HUD.
//
// All coordinates are in the original's 640 x 480 UI space (the data files
// position texts like that, e.g. x = 320 for centred text). The space is
// scaled uniformly into the window and centred (pillar boxes on wide screens).
#include <array>
#include <map>
#include <string>
#include <vector>

#include "assets/level_data.hpp"
#include "rendering/mesh_cache.hpp"
#include "rendering/shader.hpp"
#include "rendering/texture_cache.hpp"

namespace rcsc {

class WadFile;

struct Color {
    float r = 1, g = 1, b = 1, a = 1;
};

/// One glyph of an original font ("METTLER", "LUCINDA", ...).
struct Glyph {
    int u0 = 0, v0 = 0, u1 = 0, v1 = 0;
    int yOffset = 0; ///< signed offset of the glyph top relative to the baseline
    int advance = 0;
    bool present = false;
};

struct Font {
    std::string name;
    std::string texture;
    std::array<Glyph, 256> glyphs{};
    int lineHeight = 24;
};

/// Decodes a font definition record (type 6969): name[32], texture[32],
/// u32 count (256), then 256 x { u8 char, u8 u0, u8 v0, u8 u1, u8 v1, u8 0,
/// s8 yOffset, u8 advance }.
Font decodeFont(const WadRecord& record);

enum class Align { Left, Center, Right };

class HudRenderer {
public:
    static constexpr float kWidth = 640.0f;
    static constexpr float kHeight = 480.0f;

    bool init(std::string& error);
    /// Loads fonts and their textures from font.wad.
    void loadFonts(const WadFile& fontWad);
    /// Registers a texture for sprites (persistent UI textures).
    void addTexture(const Texture& texture) { textures_.add(texture); }
    TextureCache& textures() { return textures_; }

    void begin(int windowWidth, int windowHeight);
    void end();

    void fillRect(float x, float y, float w, float h, const Color& color);
    void drawImage(const std::string& texture, float x, float y, float w, float h, const Color& color = {});
    void drawImageUv(GLuint texture, float x, float y, float w, float h, float u0, float v0, float u1, float v1,
                     const Color& color = {});
    void drawSprite(const SpriteDef& sprite, float x, float y, float scale = 1.0f, const Color& color = {});

    /// Draws text with an original font (falls back to the first loaded font).
    /// Returns the width in UI units.
    float drawText(const std::string& text, float x, float y, const Color& color = {}, Align align = Align::Left,
                   float scale = 1.0f, const std::string& fontName = "METTLER");
    float textWidth(const std::string& text, float scale = 1.0f, const std::string& fontName = "METTLER") const;
    float lineHeight(float scale = 1.0f, const std::string& fontName = "METTLER") const;

    /// Converts window pixel coordinates to UI coordinates.
    void windowToUi(float wx, float wy, float& ux, float& uy) const;

private:
    const Font* font(const std::string& name) const;
    void flush();

    ShaderProgram shader_;
    TextureCache textures_;
    std::map<std::string, Font> fonts_;
    GLuint vao_ = 0, vbo_ = 0;
    std::vector<GpuVertex> pending_;
    GLuint pendingTexture_ = 0;
    float scale_ = 1, offsetX_ = 0, offsetY_ = 0;
    int windowWidth_ = 1, windowHeight_ = 1;
};

} // namespace rcsc
