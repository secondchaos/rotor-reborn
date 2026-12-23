#include "rendering/hud_renderer.hpp"

#include <algorithm>
#include <cstddef>

#include "assets/wad_file.hpp"

namespace rcsc {
namespace {

const char* kHudVertexShader = R"(#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec2 aTexCoord;
layout(location = 2) in vec4 aColor;
uniform mat4 uProjection;
out vec2 vTexCoord;
out vec4 vColor;
void main() {
    vTexCoord = aTexCoord;
    vColor = aColor;
    gl_Position = uProjection * vec4(aPosition, 1.0);
}
)";

const char* kHudFragmentShader = R"(#version 330 core
in vec2 vTexCoord;
in vec4 vColor;
uniform sampler2D uTexture;
out vec4 fragColor;
void main() {
    vec4 texel = texture(uTexture, vTexCoord);
    if (texel.a < 0.5) discard;
    fragColor = vec4(texel.rgb * vColor.rgb, vColor.a);
}
)";

} // namespace

Font decodeFont(const WadRecord& record) {
    ByteReader r(record.body);
    Font f;
    f.name = r.fixedString(32);
    f.texture = r.fixedString(32);
    std::uint32_t count = std::min<std::uint32_t>(r.u32(), 256);
    int maxHeight = 0;
    for (std::uint32_t i = 0; i < count && r.remaining() >= 8; ++i) {
        std::uint8_t ch = r.u8();
        Glyph g;
        g.u0 = r.u8();
        g.v0 = r.u8();
        g.u1 = r.u8();
        g.v1 = r.u8();
        r.u8();
        g.yOffset = static_cast<std::int8_t>(r.u8());
        g.advance = r.u8();
        g.present = ch != 0 || i == 0;
        if (ch == 0) continue;
        f.glyphs[ch] = g;
        maxHeight = std::max(maxHeight, g.v1 - g.v0);
    }
    f.lineHeight = std::max(maxHeight + 4, 8);
    return f;
}

bool HudRenderer::init(std::string& error) {
    if (!shader_.build(kHudVertexShader, kHudFragmentShader, error)) return false;
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex), reinterpret_cast<const void*>(offsetof(GpuVertex, x)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(GpuVertex), reinterpret_cast<const void*>(offsetof(GpuVertex, u)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(GpuVertex), reinterpret_cast<const void*>(offsetof(GpuVertex, r)));
    glBindVertexArray(0);
    return true;
}

void HudRenderer::loadFonts(const WadFile& fontWad) {
    for (const auto* rec : fontWad.recordsOfType(WadRecordType::Texture)) textures_.add(decodeTexture(*rec));
    for (const auto* rec : fontWad.recordsOfType(WadRecordType::FontDefinition)) {
        Font f = decodeFont(*rec);
        fonts_[f.name] = f;
    }
}

void HudRenderer::begin(int windowWidth, int windowHeight) {
    windowWidth_ = std::max(windowWidth, 1);
    windowHeight_ = std::max(windowHeight, 1);
    scale_ = std::min(static_cast<float>(windowWidth_) / kWidth, static_cast<float>(windowHeight_) / kHeight);
    offsetX_ = (static_cast<float>(windowWidth_) - kWidth * scale_) * 0.5f;
    offsetY_ = (static_cast<float>(windowHeight_) - kHeight * scale_) * 0.5f;
    glViewport(0, 0, windowWidth_, windowHeight_);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    shader_.use();
    // UI units -> window pixels -> clip space (y down).
    Mat4 toPixels = Mat4::translation({offsetX_, offsetY_, 0}) * Mat4::scale({scale_, scale_, 1});
    Mat4 ortho = Mat4::orthographic(0, static_cast<float>(windowWidth_), static_cast<float>(windowHeight_), 0, -1, 1);
    shader_.set("uProjection", ortho * toPixels);
    shader_.set("uTexture", 0);
}

void HudRenderer::end() {
    flush();
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}

void HudRenderer::windowToUi(float wx, float wy, float& ux, float& uy) const {
    ux = (wx - offsetX_) / scale_;
    uy = (wy - offsetY_) / scale_;
}

void HudRenderer::flush() {
    if (pending_.empty()) return;
    shader_.use();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, pendingTexture_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(pending_.size() * sizeof(GpuVertex)), pending_.data(),
                 GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(pending_.size()));
    glBindVertexArray(0);
    pending_.clear();
}

void HudRenderer::drawImageUv(GLuint texture, float x, float y, float w, float h, float u0, float v0, float u1,
                              float v1, const Color& c) {
    if (texture != pendingTexture_) {
        flush();
        pendingTexture_ = texture;
    }
    GpuVertex a{x, y, 0, u0, v0, c.r, c.g, c.b, c.a};
    GpuVertex b{x + w, y, 0, u1, v0, c.r, c.g, c.b, c.a};
    GpuVertex d{x, y + h, 0, u0, v1, c.r, c.g, c.b, c.a};
    GpuVertex e{x + w, y + h, 0, u1, v1, c.r, c.g, c.b, c.a};
    pending_.insert(pending_.end(), {a, b, d, b, e, d});
}

void HudRenderer::fillRect(float x, float y, float w, float h, const Color& color) {
    drawImageUv(textures_.white(), x, y, w, h, 0, 0, 1, 1, color);
}

void HudRenderer::drawImage(const std::string& texture, float x, float y, float w, float h, const Color& color) {
    const GpuTexture* t = textures_.find(texture);
    if (!t) return;
    drawImageUv(t->id, x, y, w, h, 0, 0, 1, 1, color);
}

void HudRenderer::drawSprite(const SpriteDef& s, float x, float y, float scale, const Color& color) {
    const GpuTexture* t = textures_.find(s.texture);
    if (!t) return;
    float tw = static_cast<float>(t->width), th = static_cast<float>(t->height);
    float w = static_cast<float>(s.u1 - s.u0 + 1), h = static_cast<float>(s.v1 - s.v0 + 1);
    drawImageUv(t->id, x, y, w * scale, h * scale, static_cast<float>(s.u0) / tw, static_cast<float>(s.v0) / th,
                static_cast<float>(s.u1 + 1) / tw, static_cast<float>(s.v1 + 1) / th, color);
}

const Font* HudRenderer::font(const std::string& name) const {
    auto it = fonts_.find(name);
    if (it != fonts_.end()) return &it->second;
    return fonts_.empty() ? nullptr : &fonts_.begin()->second;
}

float HudRenderer::textWidth(const std::string& text, float scale, const std::string& fontName) const {
    const Font* f = font(fontName);
    if (!f) return 0;
    float w = 0;
    for (unsigned char ch : text) {
        const Glyph& g = f->glyphs[ch];
        w += static_cast<float>(g.present ? g.advance : f->glyphs[' '].advance);
    }
    return w * scale;
}

float HudRenderer::lineHeight(float scale, const std::string& fontName) const {
    const Font* f = font(fontName);
    return f ? static_cast<float>(f->lineHeight) * scale : 16 * scale;
}

float HudRenderer::drawText(const std::string& text, float x, float y, const Color& color, Align align, float scale,
                            const std::string& fontName) {
    const Font* f = font(fontName);
    if (!f) return 0;
    const GpuTexture* tex = textures_.find(f->texture);
    if (!tex) return 0;
    float width = textWidth(text, scale, fontName);
    if (align == Align::Center) x -= width * 0.5f;
    else if (align == Align::Right) x -= width;
    // `y` is the top of the text line; glyph offsets are relative to a
    // baseline roughly one line height below.
    float baseline = y + static_cast<float>(f->lineHeight - 4) * scale;
    float tw = static_cast<float>(tex->width), th = static_cast<float>(tex->height);
    for (unsigned char ch : text) {
        const Glyph* g = &f->glyphs[ch];
        if (!g->present) {
            // fonts like LUCINDA only contain upper case letters
            unsigned char upper = static_cast<unsigned char>(std::toupper(ch));
            g = f->glyphs[upper].present ? &f->glyphs[upper] : &f->glyphs[' '];
        }
        float gw = static_cast<float>(g->u1 - g->u0), gh = static_cast<float>(g->v1 - g->v0);
        if (ch != ' ' && gw > 0 && gh > 0)
            drawImageUv(tex->id, x, baseline + static_cast<float>(g->yOffset) * scale, gw * scale, gh * scale,
                        static_cast<float>(g->u0) / tw, static_cast<float>(g->v0) / th, static_cast<float>(g->u1) / tw,
                        static_cast<float>(g->v1) / th, color);
        x += static_cast<float>(g->advance) * scale;
    }
    return width;
}

} // namespace rcsc
