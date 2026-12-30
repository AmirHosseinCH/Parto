#pragma once

#include <GLFW/glfw3.h>

#include <cstdlib>
#include <iostream>
#include <string_view>

namespace PartoTest {

inline constexpr int skipped = 77;

[[noreturn]] inline void skip(std::string_view reason) {
    if (std::getenv("PARTO_TEST_REQUIRE_OPENGL")) {
        std::cout << "FAILED: " << reason << ", and PARTO_TEST_REQUIRE_OPENGL is set\n";
        std::exit(1);
    }
    std::cout << "Skipped: " << reason << '\n';
    std::exit(skipped);
}

class GLContext {
public:
    GLContext() {
        if (!glfwInit()) {
            skip("GLFW can't start, so there is probably no display");
        }
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        window = glfwCreateWindow(16, 16, "", nullptr, nullptr);
        if (!window) {
            glfwTerminate();
            skip("no OpenGL 4.6 context");
        }
        glfwMakeContextCurrent(window);
    }

    ~GLContext() {
        glfwDestroyWindow(window);
        glfwTerminate();
    }

    GLContext(const GLContext&) = delete;
    GLContext& operator=(const GLContext&) = delete;

private:
    GLFWwindow* window = nullptr;
};

}
