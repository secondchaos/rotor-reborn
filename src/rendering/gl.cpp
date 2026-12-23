#include "rendering/gl.hpp"

#include "core/log.hpp"

namespace rcsc::gl {

bool checkErrors(const char* where) {
    bool ok = true;
    for (GLenum e = glGetError(); e != GL_NO_ERROR; e = glGetError()) {
        log::error("OpenGL error {:#x} at {}", e, where);
        ok = false;
    }
    return ok;
}

} // namespace rcsc::gl
