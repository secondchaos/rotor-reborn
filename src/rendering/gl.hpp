#pragma once
// OpenGL 3.3 core entry points. On Linux libGL exports all core functions, so
// no loader library is needed (GL_GLEXT_PROTOTYPES is defined by CMake).
#include <GL/gl.h>
#include <GL/glext.h>

#include <string>

namespace rcsc::gl {

/// Logs and clears pending OpenGL errors; returns false if there were any.
bool checkErrors(const char* where);

} // namespace rcsc::gl
