#include "rendering/shader.hpp"

#include <vector>

namespace rcsc {
namespace {

GLuint compile(GLenum type, const char* source, std::string& errorLog) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint length = 0;
        glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
        std::vector<char> text(static_cast<size_t>(length) + 1);
        glGetShaderInfoLog(shader, length, nullptr, text.data());
        errorLog += text.data();
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

} // namespace

ShaderProgram::~ShaderProgram() {
    if (program_) glDeleteProgram(program_);
}

bool ShaderProgram::build(const char* vertexSource, const char* fragmentSource, std::string& errorLog) {
    GLuint vs = compile(GL_VERTEX_SHADER, vertexSource, errorLog);
    GLuint fs = compile(GL_FRAGMENT_SHADER, fragmentSource, errorLog);
    if (!vs || !fs) return false;
    program_ = glCreateProgram();
    glAttachShader(program_, vs);
    glAttachShader(program_, fs);
    glLinkProgram(program_);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(program_, GL_LINK_STATUS, &ok);
    if (!ok) {
        char text[2048];
        glGetProgramInfoLog(program_, sizeof text, nullptr, text);
        errorLog += text;
        return false;
    }
    return true;
}

} // namespace rcsc
