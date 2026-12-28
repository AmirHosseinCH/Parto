#pragma once

#include <string_view>

#include <glad/glad.h>

namespace Parto {

class Program {
public:
    static Program compute(std::string_view source, std::string_view name);

    Program() = default;
    ~Program();

    Program(Program&& other) noexcept;
    Program& operator=(Program&& other) noexcept;

    GLuint id() const { return handle; }

private:
    explicit Program(GLuint id) : handle{id} {}

    GLuint handle{0};
};

}
