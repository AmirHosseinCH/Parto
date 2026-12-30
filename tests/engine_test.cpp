#include "check.h"
#include "glcontext.h"

#include <parto/renderengine.h>
#include <parto/scene.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

using PartoTest::check;
using PartoTest::checkThrows;

namespace {

constexpr float nan = std::numeric_limits<float>::quiet_NaN();

Parto::Mesh square(std::uint32_t material) {
    return {
        .positions = {{-1, -1, 0}, {1, -1, 0}, {1, 1, 0}, {-1, 1, 0}},
        .normals = {},
        .uvs = {},
        .indices = {0, 1, 2, 0, 2, 3},
        .material = material,
    };
}

Parto::Scene litScene() {
    Parto::Scene scene;
    scene.setCamera({.position = {0, 1, 5}, .lookAt = {0, 0.5f, 0}, .verticalFov = 40});
    const std::uint32_t ground = scene.addMaterial({.baseColor = {0.6f, 0.6f, 0.6f}, .roughness = 0.9f});
    const std::uint32_t gold = scene.addMaterial({.baseColor = {1, 0.71f, 0.29f}, .metallic = 1, .roughness = 0.3f});
    scene.addSphere({.center = {0, -1000, 0}, .radius = 1000, .material = ground});
    scene.addSphere({.center = {0, 0.6f, 0}, .radius = 0.6f, .material = gold});
    const std::uint32_t wall = scene.addMesh(square(ground));
    scene.addObject({.meshes = {wall}, .transform = {.position = {0, 1, -2}, .scale = Parto::Vec3{2}}});
    scene.addLight({.type = Parto::LightType::Directional, .intensity = 3, .direction = {0.5f, -1, -0.4f}});
    scene.setSkyIntensity(0.5f);
    return scene;
}

Parto::Scene glowingSphere(Parto::Vec3 center, float radius, Parto::Vec3 emission) {
    Parto::Scene scene;
    scene.setCamera({.position = {0, 0, 0}, .lookAt = {0, 0, -1}, .verticalFov = 30});
    const std::uint32_t glow = scene.addMaterial({.baseColor = {0, 0, 0}, .emission = emission});
    scene.addSphere({.center = center, .radius = radius, .material = glow});
    scene.setSkyIntensity(0);
    return scene;
}

void renderSamples(Parto::RenderEngine& engine, std::uint32_t samples) {
    for (std::uint32_t i = 0; i < samples; ++i) {
        engine.render();
    }
}

Parto::Image renderImage(Parto::RenderEngine& engine, std::uint32_t samples) {
    engine.setMaxSamples(samples);
    while (!engine.isFinished()) {
        engine.render();
    }
    return engine.readImage();
}

std::uint8_t channelAt(const Parto::Image& image, std::uint32_t x, std::uint32_t y, std::uint32_t channel) {
    return image.pixels[4 * (std::size_t{y} * image.width + x) + channel];
}

bool everyPixel(const Parto::Image& image, const std::function<bool(const std::uint8_t*)>& test) {
    for (std::size_t i = 0; i < image.pixels.size(); i += 4) {
        if (!test(&image.pixels[i])) {
            return false;
        }
    }
    return !image.pixels.empty();
}

bool everyPixelIs(const Parto::Image& image, int red, int green, int blue) {
    return everyPixel(image, [&](const std::uint8_t* pixel) {
        return std::abs(pixel[0] - red) <= 1 && std::abs(pixel[1] - green) <= 1 && std::abs(pixel[2] - blue) <= 1 && pixel[3] == 255;
    });
}

int srgbByte(float linear) {
    const float clamped = std::clamp(linear, 0.0f, 1.0f);
    const float encoded = clamped <= 0.0031308f ? 12.92f * clamped : 1.055f * std::pow(clamped, 1.0f / 2.4f) - 0.055f;
    return static_cast<int>(std::lround(255.0f * encoded));
}

void testStartup() {
    checkThrows<std::invalid_argument>([] { Parto::RenderEngine engine{nullptr}; }, "the engine rejects a null function loader");

    Parto::RenderEngine engine{glfwGetProcAddress};
    const Parto::Scene scene = litScene();
    engine.setScene(&scene);
    engine.render();
    check(engine.getSampleCount() == 0 && engine.readImage().width == 0, "nothing is rendered before the first resize");

    checkThrows<std::invalid_argument>([&] { engine.resize(0, 4); }, "resize rejects a width of 0");
    engine.resize(8, 4);
    const Parto::Image image = engine.readImage();
    check(image.width == 8 && image.height == 4 && image.pixels.size() == 8 * 4 * 4, "readImage has the size given to resize");
    check(everyPixelIs(image, 0, 0, 0), "after resize and before render the image is black, with alpha 255");
}

void testSettings() {
    Parto::RenderEngine engine{glfwGetProcAddress};
    check(engine.getMaxSamples() == Parto::defaultMaxSamples && engine.getMaxDepth() == Parto::defaultMaxDepth,
          "max samples and max depth start at their defaults");
    check(engine.getExposure() == 0 && engine.getToneMapping() == Parto::ToneMapping::PbrNeutral,
          "exposure starts at 0 and tone mapping at PBR Neutral");
    check(!engine.getTimeLimit() && !engine.getFireflyClamp(), "there is no time limit or firefly clamp at first");

    engine.setExposure(Parto::maxExposure);
    engine.setExposure(-Parto::maxExposure);
    check(engine.getExposure() == -Parto::maxExposure, "exposure accepts the ends of its range");
    engine.setFireflyClamp(10.0f);
    check(engine.getFireflyClamp() == 10.0f, "getFireflyClamp returns the clamp");

    checkThrows<std::invalid_argument>([&] { engine.setMaxSamples(0); }, "setMaxSamples rejects 0");
    checkThrows<std::invalid_argument>([&] { engine.setMaxDepth(0); }, "setMaxDepth rejects 0");
    checkThrows<std::invalid_argument>([&] { engine.setExposure(Parto::maxExposure + 1); }, "setExposure rejects too many stops");
    checkThrows<std::invalid_argument>([&] { engine.setExposure(nan); }, "setExposure rejects NaN");
    checkThrows<std::invalid_argument>([&] { engine.setToneMapping(static_cast<Parto::ToneMapping>(9)); }, "setToneMapping rejects an unknown mode");
    checkThrows<std::invalid_argument>([&] { engine.setTimeLimit(Parto::Seconds{0}); }, "setTimeLimit rejects 0 seconds");
    checkThrows<std::invalid_argument>([&] { engine.setTimeLimit(Parto::Seconds{-1}); }, "setTimeLimit rejects a negative time");
    checkThrows<std::invalid_argument>([&] { engine.setFireflyClamp(0.0f); }, "setFireflyClamp rejects 0");
    checkThrows<std::invalid_argument>([&] { engine.setFireflyClamp(nan); }, "setFireflyClamp rejects NaN");
    checkThrows<std::invalid_argument>([&] { engine.setFireflyClamp(std::numeric_limits<float>::infinity()); }, "setFireflyClamp rejects infinity");
}

void testSampleCounting() {
    Parto::RenderEngine engine{glfwGetProcAddress};
    const Parto::Scene scene = litScene();
    engine.setScene(&scene);
    engine.resize(32, 18);

    renderSamples(engine, 5);
    check(engine.getSampleCount() == 5 && !engine.isFinished(), "each render() adds one sample");

    engine.setMaxSamples(3);
    check(engine.isFinished(), "a render with more samples than the limit is finished");
    engine.setMaxSamples(8);
    check(!engine.isFinished(), "raising the limit carries on");
    renderSamples(engine, 10);
    check(engine.getSampleCount() == 8 && engine.isFinished(), "render() stops adding samples at the limit");

    Parto::Scene changing = litScene();
    engine.setScene(&changing);
    check(!engine.isFinished(), "a new scene isn't finished, even before the next render()");
    renderSamples(engine, 10);
    changing.setCamera({.position = {0, 1, 6}, .lookAt = {0, 0.5f, 0}, .verticalFov = 40});
    check(!engine.isFinished(), "a scene change makes isFinished() false right away");
    renderSamples(engine, 10);
    changing.setObjectTransform(0, {.position = {0, 1, -3}});
    check(!engine.isFinished(), "moving an object makes isFinished() false right away");
    renderSamples(engine, 10);
    engine.resize(30, 18);
    check(!engine.isFinished(), "a new size makes isFinished() false right away");
}

void testRestarts() {
    Parto::Scene scene = litScene();
    Parto::Scene otherScene = litScene();
    Parto::RenderEngine engine{glfwGetProcAddress};
    engine.setScene(&scene);
    engine.resize(32, 18);

    const auto afterChange = [&](const std::function<void()>& change) {
        engine.setMaxSamples(Parto::defaultMaxSamples);
        renderSamples(engine, 4);
        const std::uint32_t before = engine.getSampleCount();
        change();
        engine.render();
        return std::pair{before, engine.getSampleCount()};
    };
    const auto expectRestart = [&](const std::function<void()>& change, const std::string& what) {
        const auto [before, after] = afterChange(change);
        check(before >= 4 && after == 1, what + " starts the picture over");
    };
    const auto expectCarryOn = [&](const std::function<void()>& change, const std::string& what) {
        const auto [before, after] = afterChange(change);
        check(after == before + 1, what + " doesn't start the picture over");
    };

    expectRestart([&] { scene.setCamera({.position = {0, 1, 6}, .lookAt = {0, 0.5f, 0}, .verticalFov = 40}); }, "moving the camera");
    expectRestart([&] { scene.addMaterial({}); }, "adding a material");
    expectRestart([&] { scene.setSkyIntensity(0.4f); }, "changing the sky");
    expectRestart([&] { scene.setLight(0, {.type = Parto::LightType::Directional, .intensity = 2}); }, "changing a light");
    expectRestart([&] { scene.setEnvironment({.width = 2, .height = 1, .pixels = {1, 1, 1, 1, 1, 1}}); }, "setting an environment map");
    expectRestart([&] { scene.setObjectTransform(0, {.position = {0.5f, 1, -2}}); }, "moving an object");
    expectRestart([&] { scene.addObject({.meshes = {0}}); }, "placing a mesh again");
    expectRestart([&] { engine.resize(30, 18); }, "a new size");
    expectRestart([&] { engine.setMaxDepth(4); }, "a new max depth");
    expectRestart([&] { engine.setFireflyClamp(5.0f); }, "a new firefly clamp");
    expectRestart([&] { engine.setScene(&otherScene); }, "another scene");

    expectCarryOn([&] { engine.setExposure(1); }, "exposure");
    expectCarryOn([&] { engine.setToneMapping(Parto::ToneMapping::Agx); }, "tone mapping");
    expectCarryOn([&] { engine.setTimeLimit(Parto::Seconds{100}); }, "a time limit");
    expectCarryOn([&] { engine.resize(30, 18); }, "the same size again");
    expectCarryOn([&] { engine.setMaxDepth(4); }, "the same max depth again");
    expectCarryOn([&] { engine.setFireflyClamp(5.0f); }, "the same firefly clamp again");
}

void testTimeLimit() {
    Parto::RenderEngine engine{glfwGetProcAddress};
    const Parto::Scene scene = litScene();
    engine.setScene(&scene);
    engine.resize(160, 90);
    engine.setTimeLimit(Parto::Seconds{0.2});

    const auto start = std::chrono::steady_clock::now();
    const auto elapsed = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(); };
    while (!engine.isFinished() && elapsed() < 30) {
        engine.render();
    }
    check(engine.isFinished() && elapsed() >= 0.2, "a render finishes once its time limit has passed");
    check(engine.getSampleCount() < Parto::defaultMaxSamples, "the time limit, not the sample limit, stopped it");

    engine.setTimeLimit(std::nullopt);
    check(!engine.isFinished(), "lifting the time limit carries on");
}

void testDisplayValues() {
    Parto::RenderEngine engine{glfwGetProcAddress};
    Parto::Scene scene = glowingSphere({0, 0, -5}, 4, Parto::Vec3{0.2f});
    engine.setScene(&scene);
    engine.resize(16, 16);
    engine.setToneMapping(Parto::ToneMapping::None);

    const int expected = srgbByte(0.2f);
    check(everyPixelIs(renderImage(engine, 4), expected, expected, expected), "linear 0.2 shows as its sRGB value with no tone mapping");

    const std::uint32_t samples = engine.getSampleCount();
    engine.setExposure(1);
    engine.render();
    check(everyPixelIs(engine.readImage(), srgbByte(0.4f), srgbByte(0.4f), srgbByte(0.4f)), "+1 stop doubles the light");
    engine.setExposure(-1);
    engine.render();
    check(everyPixelIs(engine.readImage(), srgbByte(0.1f), srgbByte(0.1f), srgbByte(0.1f)), "-1 stop halves the light");
    check(engine.getSampleCount() == samples, "exposure changes add no samples to a finished render");

    engine.setExposure(0);
    engine.setToneMapping(Parto::ToneMapping::PbrNeutral);
    engine.render();
    check(everyPixelIs(engine.readImage(), srgbByte(0.16f), srgbByte(0.16f), srgbByte(0.16f)), "PBR Neutral takes 0.04 off dim light");

    Parto::Scene bright = glowingSphere({0, 0, -5}, 4, {3.0f, 0.5f, 0.0f});
    engine.setScene(&bright);
    engine.setToneMapping(Parto::ToneMapping::None);
    check(everyPixelIs(renderImage(engine, 4), 255, srgbByte(0.5f), 0), "with no tone mapping, light above 1 is cut off");
}

void testFireflyClamp() {
    Parto::Scene scene;
    scene.setCamera({.position = {0, 0, 0}, .lookAt = {0, 0, -1}, .verticalFov = 30});
    const std::uint32_t mirror = scene.addMaterial({.baseColor = {0.9f, 0.9f, 0.9f}, .metallic = 1, .roughness = 0.05f});
    scene.addSphere({.center = {0, 0, -1005}, .radius = 1000, .material = mirror});
    scene.setSkyIntensity(20);

    const auto render = [&](std::optional<float> fireflyClamp) {
        Parto::RenderEngine engine{glfwGetProcAddress};
        engine.setScene(&scene);
        engine.resize(16, 16);
        engine.setToneMapping(Parto::ToneMapping::None);
        engine.setExposure(-5);
        engine.setFireflyClamp(fireflyClamp);
        return renderImage(engine, 4);
    };
    const Parto::Image unclamped = render(std::nullopt);
    check(channelAt(unclamped, 8, 8, 0) > 150, "a mirror shows the bright sky");
    check(render(1.0f).pixels == unclamped.pixels, "the firefly clamp leaves light that reflected only once alone");
}

void testObjects() {
    Parto::Scene scene;
    scene.setCamera({.position = {0, 0, 0}, .lookAt = {0, 0, -1}, .verticalFov = 30});
    scene.setSkyIntensity(0);
    const std::uint32_t glow = scene.addMaterial({.baseColor = {0, 0, 0}, .emission = Parto::Vec3{1}});
    const std::uint32_t wall = scene.addMesh(square(glow));
    const std::uint32_t flat = scene.addMesh({
        .positions = {{0, 0, -5}, {1, 0, -5}, {2, 0, -5}},
        .normals = {},
        .uvs = {},
        .indices = {0, 1, 2},
        .material = glow,
    });

    Parto::RenderEngine engine{glfwGetProcAddress};
    engine.setScene(&scene);
    engine.resize(16, 16);
    engine.setToneMapping(Parto::ToneMapping::None);
    check(everyPixelIs(renderImage(engine, 2), 0, 0, 0), "a mesh that no object uses isn't drawn");

    scene.addObject({});
    scene.addObject({.meshes = {flat}, .transform = {.position = {0, 0, -5}, .scale = Parto::Vec3{10}}});
    check(everyPixelIs(renderImage(engine, 2), 0, 0, 0), "objects with no meshes, or with only flat triangles, draw nothing");

    const std::uint32_t object = scene.addObject({.meshes = {wall}, .transform = {.position = {0, 0, -5}, .scale = Parto::Vec3{10}}});
    check(everyPixelIs(renderImage(engine, 2), 255, 255, 255), "placing the mesh draws it");

    scene.setObjectTransform(object, {.position = {0, 0, 5}, .scale = Parto::Vec3{10}});
    check(everyPixelIs(renderImage(engine, 2), 0, 0, 0), "moving the object behind the camera takes it out of the picture");
}

void testMovingObjects() {
    const Parto::Transform moved{.position = {0.5f, 1.2f, -2.5f}, .rotation = {0, 20, 5}, .scale = {1.5f, 1, 1}};
    Parto::Scene scene = litScene();
    Parto::RenderEngine engine{glfwGetProcAddress};
    engine.setScene(&scene);
    engine.resize(32, 18);
    renderSamples(engine, 4);
    scene.setObjectTransform(0, moved);
    const Parto::Image afterMove = renderImage(engine, 8);

    Parto::Scene placed = litScene();
    placed.setObjectTransform(0, moved);
    Parto::RenderEngine fresh{glfwGetProcAddress};
    fresh.setScene(&placed);
    fresh.resize(32, 18);
    check(renderImage(fresh, 8).pixels == afterMove.pixels, "moving an object gives exactly the picture of one placed there from the start");
}

void testChangingContent() {
    const auto addLamp = [](Parto::Scene& scene) {
        const std::uint32_t glow = scene.addMaterial({.baseColor = {0, 0, 0}, .emission = {20, 15, 10}});
        scene.addSphere({.center = {-1, 1.5f, 0.5f}, .radius = 0.2f, .material = glow});
    };
    Parto::Scene scene = litScene();
    Parto::RenderEngine engine{glfwGetProcAddress};
    engine.setScene(&scene);
    engine.resize(32, 18);
    renderSamples(engine, 4);
    addLamp(scene);
    const Parto::Image afterChange = renderImage(engine, 8);

    Parto::Scene built = litScene();
    addLamp(built);
    Parto::RenderEngine fresh{glfwGetProcAddress};
    fresh.setScene(&built);
    fresh.resize(32, 18);
    check(renderImage(fresh, 8).pixels == afterChange.pixels, "adding a lamp gives exactly the picture of a scene built with it");
}

void testImageOrientation() {
    Parto::RenderEngine engine{glfwGetProcAddress};
    const Parto::Scene scene = glowingSphere({2.5f, 2.5f, -6}, 2, Parto::Vec3{1.0f});
    engine.setScene(&scene);
    engine.resize(32, 32);
    const Parto::Image image = renderImage(engine, 4);
    check(channelAt(image, 31, 0, 0) > 200, "the first row of readImage is the top of the picture, and x grows to the right");
    check(channelAt(image, 0, 31, 0) == 0, "the last row is the bottom");
}

void testPresent() {
    using CreateTextures = void(APIENTRY*)(GLenum, GLsizei, GLuint*);
    using TextureStorage2D = void(APIENTRY*)(GLuint, GLsizei, GLenum, GLsizei, GLsizei);
    using CreateFramebuffers = void(APIENTRY*)(GLsizei, GLuint*);
    using NamedFramebufferTexture = void(APIENTRY*)(GLuint, GLenum, GLuint, GLint);
    using GetTextureImage = void(APIENTRY*)(GLuint, GLint, GLenum, GLenum, GLsizei, void*);
    using DeleteObjects = void(APIENTRY*)(GLsizei, const GLuint*);
    constexpr GLenum colorAttachment0 = 0x8CE0;

    const auto createTextures = reinterpret_cast<CreateTextures>(glfwGetProcAddress("glCreateTextures"));
    const auto textureStorage2D = reinterpret_cast<TextureStorage2D>(glfwGetProcAddress("glTextureStorage2D"));
    const auto createFramebuffers = reinterpret_cast<CreateFramebuffers>(glfwGetProcAddress("glCreateFramebuffers"));
    const auto namedFramebufferTexture = reinterpret_cast<NamedFramebufferTexture>(glfwGetProcAddress("glNamedFramebufferTexture"));
    const auto getTextureImage = reinterpret_cast<GetTextureImage>(glfwGetProcAddress("glGetTextureImage"));
    const auto deleteFramebuffers = reinterpret_cast<DeleteObjects>(glfwGetProcAddress("glDeleteFramebuffers"));
    const auto deleteTextures = reinterpret_cast<DeleteObjects>(glfwGetProcAddress("glDeleteTextures"));

    Parto::RenderEngine engine{glfwGetProcAddress};
    const Parto::Scene scene = litScene();
    engine.setScene(&scene);
    engine.resize(32, 18);
    const Parto::Image image = renderImage(engine, 8);

    GLuint texture = 0;
    GLuint framebuffer = 0;
    createTextures(GL_TEXTURE_2D, 1, &texture);
    textureStorage2D(texture, 1, GL_RGBA8, 32, 18);
    createFramebuffers(1, &framebuffer);
    namedFramebufferTexture(framebuffer, colorAttachment0, texture, 0);

    engine.present(framebuffer, 32, 18);
    std::vector<std::uint8_t> bottomUp(image.pixels.size());
    getTextureImage(texture, 0, GL_RGBA, GL_UNSIGNED_BYTE, static_cast<GLsizei>(bottomUp.size()), bottomUp.data());
    deleteFramebuffers(1, &framebuffer);
    deleteTextures(1, &texture);

    std::vector<std::uint8_t> topDown;
    for (int row = 17; row >= 0; --row) {
        topDown.insert(topDown.end(), bottomUp.begin() + row * 32 * 4, bottomUp.begin() + (row + 1) * 32 * 4);
    }
    check(topDown == image.pixels, "present() draws exactly the picture readImage() returns, right way up");
}

void testDeterminism() {
    const Parto::Scene scene = litScene();
    const auto render = [&] {
        Parto::RenderEngine engine{glfwGetProcAddress};
        engine.setScene(&scene);
        engine.resize(32, 18);
        return renderImage(engine, 16);
    };
    check(render().pixels == render().pixels, "the same scene renders to exactly the same picture every time");
}

void testNoScene() {
    Parto::RenderEngine engine{glfwGetProcAddress};
    const Parto::Scene scene = litScene();
    engine.setScene(&scene);
    engine.resize(16, 16);
    renderSamples(engine, 3);
    engine.setScene(nullptr);
    engine.render();
    check(everyPixelIs(engine.readImage(), 0, 0, 0), "with no scene the picture is black");
}

}

int main() {
    const PartoTest::GLContext context;
    PartoTest::run("startup", testStartup);
    PartoTest::run("settings", testSettings);
    PartoTest::run("sample counting", testSampleCounting);
    PartoTest::run("restarts", testRestarts);
    PartoTest::run("time limit", testTimeLimit);
    PartoTest::run("display values", testDisplayValues);
    PartoTest::run("firefly clamp", testFireflyClamp);
    PartoTest::run("objects", testObjects);
    PartoTest::run("moving objects", testMovingObjects);
    PartoTest::run("changing content", testChangingContent);
    PartoTest::run("image orientation", testImageOrientation);
    PartoTest::run("present", testPresent);
    PartoTest::run("determinism", testDeterminism);
    PartoTest::run("no scene", testNoScene);
    return PartoTest::finish();
}
