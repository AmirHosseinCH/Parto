#pragma once

#include <parto/export.h>
#include <parto/image.h>

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>

namespace Parto {

class Scene;

enum class ToneMapping : std::uint32_t {
    None,
    Agx,
    PbrNeutral,
};

inline constexpr float maxExposure = 20.0f;

inline constexpr std::uint32_t defaultMaxSamples = 10'000;

inline constexpr std::uint32_t defaultMaxDepth = 8;

using Seconds = std::chrono::duration<double>;

using GLFunction = void (*)();

using GLFunctionLoader = GLFunction (*)(const char* name);

class PARTO_EXPORT RenderEngine {
public:
    explicit RenderEngine(GLFunctionLoader);
    ~RenderEngine();

    RenderEngine(const RenderEngine&) = delete;
    RenderEngine& operator=(const RenderEngine&) = delete;

    void setScene(const Scene* scene);

    void resize(int width, int height);
    void render();
    void present(unsigned int framebuffer, int width, int height);
    Image readImage() const;

    std::uint32_t getSampleCount() const;
    bool isFinished() const;

    void setMaxSamples(std::uint32_t maxSamples);
    std::uint32_t getMaxSamples() const;

    void setTimeLimit(std::optional<Seconds> timeLimit);
    std::optional<Seconds> getTimeLimit() const;

    void setMaxDepth(std::uint32_t maxDepth);
    std::uint32_t getMaxDepth() const;

    void setFireflyClamp(std::optional<float> maxBrightness);
    std::optional<float> getFireflyClamp() const;

    void setExposure(float stops);
    float getExposure() const;

    void setToneMapping(ToneMapping toneMapping);
    ToneMapping getToneMapping() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

}
