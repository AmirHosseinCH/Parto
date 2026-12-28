#include "program.h"

#include <stdexcept>
#include <string>
#include <utility>

namespace Parto {

namespace {

struct ShaderObject {
    GLuint handle;

    ~ShaderObject() {
        if (handle) {
            glDeleteShader(handle);
        }
    }
};

std::string shaderLog(GLuint shader) {
    GLint length = 0;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
    std::string log(static_cast<std::size_t>(length), '\0');
    GLsizei written = 0;
    glGetShaderInfoLog(shader, length, &written, log.data());
    log.resize(static_cast<std::size_t>(written));
    return log;
}

std::string programLog(GLuint program) {
    GLint length = 0;
    glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
    std::string log(static_cast<std::size_t>(length), '\0');
    GLsizei written = 0;
    glGetProgramInfoLog(program, length, &written, log.data());
    log.resize(static_cast<std::size_t>(written));
    return log;
}

}

Program Program::compute(std::string_view source, std::string_view name) {
    const ShaderObject shader{glCreateShader(GL_COMPUTE_SHADER)};
    const char* text = source.data();
    const auto length = static_cast<GLint>(source.size());
    glShaderSource(shader.handle, 1, &text, &length);
    glCompileShader(shader.handle);

    GLint ok = GL_FALSE;
    glGetShaderiv(shader.handle, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        throw std::runtime_error{"Parto: unable to compile shader " + std::string{name} + ":\n" + shaderLog(shader.handle)};
    }

    Program program{glCreateProgram()};
    glAttachShader(program.handle, shader.handle);
    glLinkProgram(program.handle);
    glDetachShader(program.handle, shader.handle);

    glGetProgramiv(program.handle, GL_LINK_STATUS, &ok);
    if (!ok) {
        throw std::runtime_error{"Parto: unable to link shader " + std::string{name} + ":\n" + programLog(program.handle)};
    }

    return program;
}

Program::~Program() {
    if (handle) {
        glDeleteProgram(handle);
    }
}

Program::Program(Program&& other) noexcept
    : handle{std::exchange(other.handle, 0)} {
}

Program& Program::operator=(Program&& other) noexcept {
    if (this != &other) {
        if (handle) {
            glDeleteProgram(handle);
        }
        handle = std::exchange(other.handle, 0);
    }
    return *this;
}

}
