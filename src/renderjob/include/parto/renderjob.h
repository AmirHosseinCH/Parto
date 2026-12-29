#pragma once

#include <parto/renderengine.h>
#include <parto/renderjob_export.h>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <memory>

struct GLFWwindow;

namespace Parto {

struct RenderJobSettings {
    int width{1280}, height{720};
    std::string title{};
    bool allowCameraControl{true};
    float moveSpeed{5.0f};
    float lookSpeed{0.15f};
    std::uint32_t maxSamples{defaultMaxSamples};
    std::optional<Seconds> timeLimit{};
    std::uint32_t maxDepth{defaultMaxDepth};
    std::optional<float> fireflyClamp{};
    float exposure{0.0f};
    ToneMapping toneMapping{ToneMapping::PbrNeutral};
};

class PARTO_RENDERJOB_EXPORT RenderJob {
public:
    explicit RenderJob(const RenderJobSettings&);
    ~RenderJob();

    RenderJob(const RenderJob&) = delete;
    RenderJob& operator=(const RenderJob&) = delete;

    void run();
    void setScene(Scene* scene);
    void onFinished(std::function<void(const Image&)> callback);

private:
    void updateCamera(float seconds);
    void updateTitle();

    static void keyCallback(GLFWwindow* window, int key, int scancode, int action, int mods);

    struct GlfwUser {
        GlfwUser();
        ~GlfwUser();
        GlfwUser(const GlfwUser&) = delete;
        GlfwUser& operator=(const GlfwUser&) = delete;
    };

    struct WindowDeleter {
        void operator()(GLFWwindow*) const;
    };

    GlfwUser glfw;
    std::unique_ptr<GLFWwindow, WindowDeleter> window;
    RenderEngine engine;
    Scene* scene{nullptr};
    bool allowCameraControl;
    float moveSpeed;
    float lookSpeed;
    std::string title;
    std::string shownTitle;
    bool dragging{false};
    double cursorX{0.0};
    double cursorY{0.0};
    std::function<void(const Image&)> finishedCallback;
    bool wasFinished{false};
};

}
