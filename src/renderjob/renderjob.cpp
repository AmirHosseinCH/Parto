#include <parto/renderjob.h>
#include <parto/scene.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <format>
#include <utility>

#include <GLFW/glfw3.h>

namespace Parto {

namespace {

int liveJobs = 0;

constexpr double maxFrameSeconds = 0.1;

constexpr float maxPitchDegrees = 89.0f;

std::string lastGlfwError() {
    const char* description = nullptr;
    glfwGetError(&description);
    return description ? description : "no details from GLFW";
}

constexpr float exposureStep = 0.5f;

const char* toneMappingName(ToneMapping toneMapping) {
    switch (toneMapping) {
    case ToneMapping::None:
        return "no tone mapping";
    case ToneMapping::Agx:
        return "AgX";
    case ToneMapping::PbrNeutral:
        return "PBR Neutral";
    }
    return "?";
}

Camera turned(const Camera& camera, float yawDegrees, float pitchDegrees) {
    const Vec3 u = camera.up.normalized();
    const Vec3 f = camera.forward();

    const float pitch = std::asin(std::clamp(dot(f, u), -1.0f, 1.0f));
    const Vec3 h = (f - dot(f, u) * u).normalized();
    if (h.isZero()) {
        return camera;
    }

    const float yaw = radians(yawDegrees);
    const Vec3 newH = h * std::cos(yaw) + cross(u, h) * std::sin(yaw);

    const float limit = radians(maxPitchDegrees);
    const float newPitch = std::clamp(pitch + radians(pitchDegrees), -limit, limit);
    const Vec3 newF = newH * std::cos(newPitch) + u * std::sin(newPitch);

    Camera result = camera;
    result.lookAt = camera.position + newF * distance(camera.lookAt, camera.position);
    return result;
}

GLFWwindow* createWindow(const RenderJobSettings& settings) {
    if (settings.width < 1 || settings.height < 1) {
        throw std::invalid_argument{"RenderJob: width and height must be at least 1."};
    }

    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);

    GLFWwindow* window = glfwCreateWindow(settings.width, settings.height, settings.title.c_str(), nullptr, nullptr);
    if (!window) {
        throw std::runtime_error{"RenderJob: unable to create an OpenGL 4.6 window: " + lastGlfwError()};
    }

    if (glfwRawMouseMotionSupported()) {
        glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
    }

    glfwMakeContextCurrent(window);

    glfwSwapInterval(1);

    return window;
}

}

RenderJob::GlfwUser::GlfwUser() {
    if (liveJobs == 0 && !glfwInit()) {
        throw std::runtime_error{
            "RenderJob: unable to initialise GLFW: " + lastGlfwError()
        };
    }

    ++liveJobs;
}

RenderJob::GlfwUser::~GlfwUser() {
    if (--liveJobs == 0) {
        glfwTerminate();
    }
}

void RenderJob::WindowDeleter::operator()(GLFWwindow* window) const {
    glfwDestroyWindow(window);
}

RenderJob::RenderJob(const RenderJobSettings& settings)
    : window{createWindow(settings)}
    , engine{glfwGetProcAddress}
    , allowCameraControl{settings.allowCameraControl}
    , moveSpeed{settings.moveSpeed}
    , lookSpeed{settings.lookSpeed}
    , title{settings.title} {

    if (!(moveSpeed >= 0.0f && std::isfinite(moveSpeed))) {
        throw std::invalid_argument{"RenderJob: moveSpeed must be finite and not negative."};
    }

    if (!(lookSpeed >= 0.0f && std::isfinite(lookSpeed))) {
        throw std::invalid_argument{"RenderJob: lookSpeed must be finite and not negative."};
    }

    engine.setMaxSamples(settings.maxSamples);
    engine.setTimeLimit(settings.timeLimit);
    engine.setMaxDepth(settings.maxDepth);
    engine.setFireflyClamp(settings.fireflyClamp);
    engine.setExposure(settings.exposure);
    engine.setToneMapping(settings.toneMapping);

    glfwSetWindowUserPointer(window.get(), this);
    glfwSetKeyCallback(window.get(), keyCallback);
}

RenderJob::~RenderJob() = default;

void RenderJob::run() {
    glfwMakeContextCurrent(window.get());
    glfwShowWindow(window.get());

    double lastTime = glfwGetTime();
    while (!glfwWindowShouldClose(window.get())) {
        const double now = glfwGetTime();
        const auto seconds = static_cast<float>(std::min(now - lastTime, maxFrameSeconds));
        lastTime = now;

        int width = 0, height = 0;
        glfwGetFramebufferSize(window.get(), &width, &height);

        if (width == 0 || height == 0) {
            glfwWaitEvents();
            continue;
        }

        if (allowCameraControl) {
            updateCamera(seconds);
        }

        engine.resize(width, height);
        engine.render();

        const bool finished = engine.isFinished();
        if (finished && !wasFinished && finishedCallback) {
            finishedCallback(engine.readImage());
        }
        wasFinished = finished;

        updateTitle();
        engine.present(0, width, height);

        glfwSwapBuffers(window.get());
        glfwPollEvents();
    }
}

void RenderJob::setScene(Scene* newScene) {
    scene = newScene;
    engine.setScene(scene);
}

void RenderJob::onFinished(std::function<void(const Image&)> callback) {
    finishedCallback = std::move(callback);
}

void RenderJob::updateCamera(float seconds) {
    GLFWwindow* w = window.get();

    double dx = 0.0, dy = 0.0;
    const bool dragNow = glfwGetMouseButton(w, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
    if (dragNow != dragging) {
        glfwSetInputMode(w, GLFW_CURSOR, dragNow ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
        dragging = dragNow;
        glfwGetCursorPos(w, &cursorX, &cursorY);
    }
    else if (dragging) {
        double x = 0.0, y = 0.0;
        glfwGetCursorPos(w, &x, &y);
        dx = x - cursorX;
        dy = y - cursorY;
        cursorX = x;
        cursorY = y;
    }

    if (!scene) {
        return;
    }

    Camera camera = scene->getCamera();

    const bool turning = dx != 0.0 || dy != 0.0;
    if (turning) {
        camera = turned(camera, static_cast<float>(-dx) * lookSpeed, static_cast<float>(-dy) * lookSpeed);
    }

    const auto held = [w](int key) { return glfwGetKey(w, key) == GLFW_PRESS ? 1.0f : 0.0f; };

    const Vec3 direction = (held(GLFW_KEY_W) - held(GLFW_KEY_S)) * camera.forward()
                           + (held(GLFW_KEY_D) - held(GLFW_KEY_A)) * camera.right()
                           + (held(GLFW_KEY_E) - held(GLFW_KEY_Q)) * camera.up.normalized();

    if (!turning && direction.isZero()) {
        return;
    }

    if (!direction.isZero()) {
        const Vec3 offset = direction.normalized() * (moveSpeed * seconds);

        camera.position += offset;
        camera.lookAt += offset;
    }

    scene->setCamera(camera);
}

void RenderJob::updateTitle() {
    const std::string text = std::format("{} - {}/{} samples{} - {}, exposure {:+.1f}", title, engine.getSampleCount(),
                                         engine.getMaxSamples(), engine.isFinished() ? ", finished" : "",
                                         toneMappingName(engine.getToneMapping()), engine.getExposure());
    if (text == shownTitle) {
        return;
    }
    shownTitle = text;
    glfwSetWindowTitle(window.get(), text.c_str());
}

void RenderJob::keyCallback(GLFWwindow* window, int key, int /*scancode*/, int action, int /*mods*/) {
    if (action == GLFW_RELEASE) {
        return;
    }

    RenderEngine& engine = static_cast<RenderJob*>(glfwGetWindowUserPointer(window))->engine;

    switch (key) {
    case GLFW_KEY_ESCAPE:
        glfwSetWindowShouldClose(window, GLFW_TRUE);
        break;
    case GLFW_KEY_EQUAL:
    case GLFW_KEY_KP_ADD:
        engine.setExposure(std::min(engine.getExposure() + exposureStep, maxExposure));
        break;
    case GLFW_KEY_MINUS:
    case GLFW_KEY_KP_SUBTRACT:
        engine.setExposure(std::max(engine.getExposure() - exposureStep, -maxExposure));
        break;
    case GLFW_KEY_0:
        engine.setExposure(0.0f);
        break;
    case GLFW_KEY_1:
        engine.setToneMapping(ToneMapping::None);
        break;
    case GLFW_KEY_2:
        engine.setToneMapping(ToneMapping::Agx);
        break;
    case GLFW_KEY_3:
        engine.setToneMapping(ToneMapping::PbrNeutral);
        break;
    default:
        break;
    }
}

}
