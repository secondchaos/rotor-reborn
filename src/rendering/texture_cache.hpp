#pragma once
// Uploads decoded original textures to OpenGL, addressed by record name.
#include <map>
#include <string>

#include "assets/texture.hpp"
#include "rendering/gl.hpp"

namespace rcsc {

struct GpuTexture {
    GLuint id = 0;
    int width = 0;
    int height = 0;
};

class TextureCache {
public:
    TextureCache() = default;
    TextureCache(const TextureCache&) = delete;
    TextureCache& operator=(const TextureCache&) = delete;
    ~TextureCache() { clear(); }

    /// Uploads `texture` unless a texture with the same name already exists
    /// (the first registered source wins, like the original's lookup order).
    void add(const Texture& texture);
    /// Uploads (or replaces) an RGBA image under `name`.
    const GpuTexture& addRgba(const std::string& name, int width, int height, const std::uint32_t* pixels,
                              bool smooth = false);
    const GpuTexture* find(const std::string& name) const;
    /// 1x1 white texture used for untextured faces.
    GLuint white();
    void clear();

private:
    std::map<std::string, GpuTexture> textures_;
    GLuint white_ = 0;
};

} // namespace rcsc
