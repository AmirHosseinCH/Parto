#include "check.h"
#include "glcontext.h"

#include <parto/renderjob.h>

#include <GLFW/glfw3.h>

#include <limits>
#include <memory>
#include <stdexcept>
#include <string>

using PartoTest::check;
using PartoTest::checkThrows;

namespace {

constexpr float nan = std::numeric_limits<float>::quiet_NaN();

void testBadSettings() {
    const auto expectRejected = [](const Parto::RenderJobSettings& settings, const std::string& what) {
        checkThrows<std::invalid_argument>([&] { Parto::RenderJob job{settings}; }, "RenderJob rejects " + what);
    };
    expectRejected({.width = 0}, "a width of 0");
    expectRejected({.height = -5}, "a negative height");
    expectRejected({.moveSpeed = -1}, "a negative moveSpeed");
    expectRejected({.lookSpeed = nan}, "a NaN lookSpeed");
    expectRejected({.maxSamples = 0}, "maxSamples 0");
    expectRejected({.timeLimit = Parto::Seconds{0}}, "a time limit of 0");
    expectRejected({.maxDepth = 0}, "maxDepth 0");
    expectRejected({.fireflyClamp = 0.0f}, "a firefly clamp of 0");
    expectRejected({.exposure = Parto::maxExposure + 1}, "too much exposure");
    expectRejected({.toneMapping = static_cast<Parto::ToneMapping>(9)}, "an unknown tone mapping");
}

void testHiddenUntilRun() {
    const Parto::RenderJob job{{.width = 320, .height = 200, .title = "hidden"}};
    GLFWwindow* window = glfwGetCurrentContext();
    check(window != nullptr, "the job's window and its OpenGL context exist after the constructor");
    if (window) {
        check(glfwGetWindowAttrib(window, GLFW_VISIBLE) == GLFW_FALSE, "the window stays hidden until run()");
    }
}

}

int main() {
    std::unique_ptr<Parto::RenderJob> firstJob;
    try {
        firstJob = std::make_unique<Parto::RenderJob>(Parto::RenderJobSettings{.width = 64, .height = 64});
    }
    catch (const std::runtime_error& error) {
        PartoTest::skip(error.what());
    }
    PartoTest::run("bad settings", testBadSettings);
    PartoTest::run("hidden until run", testHiddenUntilRun);
    return PartoTest::finish();
}
