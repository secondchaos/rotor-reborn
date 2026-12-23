#include "rendering/texture_cache.hpp"

namespace rcsc {
namespace {

GLuint upload(int width, int height, const std::uint32_t* pixels, bool smooth) {
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    // The PSX samples textures without filtering; keep the crisp look.
    GLint filter = smooth ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    return id;
}

} // namespace

void TextureCache::add(const Texture& texture) {
    if (textures_.contains(texture.name)) return;
    auto rgba = texture.toRgba();
    textures_[texture.name] = {upload(texture.width, texture.height, rgba.data(), false), texture.width,
                               texture.height};
}

const GpuTexture& TextureCache::addRgba(const std::string& name, int width, int height,
                                        const std::uint32_t* pixels, bool smooth) {
    auto it = textures_.find(name);
    if (it != textures_.end()) glDeleteTextures(1, &it->second.id);
    textures_[name] = {upload(width, height, pixels, smooth), width, height};
    return textures_[name];
}

const GpuTexture* TextureCache::find(const std::string& name) const {
    auto it = textures_.find(name);
    return it == textures_.end() ? nullptr : &it->second;
}

GLuint TextureCache::white() {
    if (!white_) {
        std::uint32_t px = 0xFFFFFFFFu;
        white_ = upload(1, 1, &px, false);
    }
    return white_;
}

void TextureCache::clear() {
    for (auto& [name, t] : textures_) glDeleteTextures(1, &t.id);
    textures_.clear();
    if (white_) glDeleteTextures(1, &white_);
    white_ = 0;
}

} // namespace rcsc
