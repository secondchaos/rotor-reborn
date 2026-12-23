#pragma once
#include <string>

#include "core/math.hpp"
#include "rendering/gl.hpp"

namespace rcsc {

/// A linked GLSL program. Uniform locations are looked up on demand.
class ShaderProgram {
public:
    ShaderProgram() = default;
    ShaderProgram(const ShaderProgram&) = delete;
    ShaderProgram& operator=(const ShaderProgram&) = delete;
    ~ShaderProgram();

    bool build(const char* vertexSource, const char* fragmentSource, std::string& errorLog);
    void use() const { glUseProgram(program_); }
    GLint uniform(const char* name) const { return glGetUniformLocation(program_, name); }

    void set(const char* name, const Mat4& m) const { glUniformMatrix4fv(uniform(name), 1, GL_FALSE, m.m); }
    void set(const char* name, const Vec3& v) const { glUniform3f(uniform(name), v.x, v.y, v.z); }
    void set(const char* name, float x, float y, float z, float w) const { glUniform4f(uniform(name), x, y, z, w); }
    void set(const char* name, float v) const { glUniform1f(uniform(name), v); }
    void set(const char* name, int v) const { glUniform1i(uniform(name), v); }

private:
    GLuint program_ = 0;
};

} // namespace rcsc
