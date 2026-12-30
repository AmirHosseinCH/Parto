#include "check.h"
#include "glcontext.h"

#include <parto/modelloader.h>
#include <parto/renderengine.h>
#include <parto/scene.h>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include <stb_image.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <iostream>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using PartoTest::check;

namespace {

const std::filesystem::path referenceFolder = PARTO_TEST_REFERENCES;
const std::filesystem::path dataFolder = PARTO_TEST_DATA;
const std::filesystem::path modelFolder = PARTO_MODELS_DIR;

constexpr std::uint32_t width = 160;
constexpr std::uint32_t height = 90;
constexpr double maxMeanDifference = 0.5;
constexpr int farOff = 16;
constexpr double maxFarOffShare = 0.001;

Parto::Mesh box(Parto::Vec3 center, float halfSize, float turnDegrees, std::uint32_t material) {
    const float c = std::cos(Parto::radians(turnDegrees));
    const float s = std::sin(Parto::radians(turnDegrees));
    Parto::Mesh mesh{.positions = {}, .normals = {}, .uvs = {}, .indices = {}, .material = material};
    for (int i = 0; i < 8; ++i) {
        const float x = i & 1 ? halfSize : -halfSize;
        const float y = i & 2 ? halfSize : -halfSize;
        const float z = i & 4 ? halfSize : -halfSize;
        mesh.positions.push_back(center + Parto::Vec3{c * x + s * z, y, -s * x + c * z});
    }
    mesh.indices = {0, 2, 3, 0, 3, 1, 4, 5, 7, 4, 7, 6, 0, 1, 5, 0, 5, 4, 2, 6, 7, 2, 7, 3, 0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5};
    return mesh;
}

Parto::Mesh rectangle(Parto::Vec3 corner, Parto::Vec3 across, Parto::Vec3 up, std::uint32_t material) {
    return {
        .positions = {corner, corner + across, corner + across + up, corner + up},
        .normals = {},
        .uvs = {},
        .indices = {0, 1, 2, 0, 2, 3},
        .material = material,
    };
}

void addGround(Parto::Scene& scene) {
    const std::uint32_t ground = scene.addMaterial({.baseColor = {0.6f, 0.6f, 0.6f}, .roughness = 0.9f});
    scene.addSphere({.center = {0, -1000, 0}, .radius = 1000, .material = ground});
}

Parto::Scene materials() {
    Parto::Scene scene;
    scene.setCamera({.position = {0, 1.2f, 6}, .lookAt = {0, 0.6f, 0}, .verticalFov = 40});
    addGround(scene);
    const std::uint32_t red = scene.addMaterial({.baseColor = {0.8f, 0.1f, 0.1f}, .roughness = 0.9f});
    const std::uint32_t gold = scene.addMaterial({.baseColor = {1, 0.71f, 0.29f}, .metallic = 1, .roughness = 0.35f});
    const std::uint32_t mirror = scene.addMaterial({.baseColor = {0.95f, 0.95f, 0.95f}, .metallic = 1, .roughness = 0.02f});
    const std::uint32_t plastic = scene.addMaterial({.baseColor = {0.1f, 0.2f, 0.8f}, .roughness = 0.2f});
    const std::uint32_t white = scene.addMaterial({.baseColor = {0.7f, 0.7f, 0.7f}});
    scene.addSphere({.center = {-2.1f, 0.6f, 0}, .radius = 0.6f, .material = red});
    scene.addSphere({.center = {-0.7f, 0.6f, 0}, .radius = 0.6f, .material = gold});
    scene.addSphere({.center = {0.7f, 0.6f, 0}, .radius = 0.6f, .material = mirror});
    scene.addSphere({.center = {2.1f, 0.6f, 0}, .radius = 0.6f, .material = plastic});
    scene.addObject({.meshes = {scene.addMesh(box({0, 0.35f, 1.6f}, 0.35f, 30, white))}});
    scene.addLight({.type = Parto::LightType::Directional, .color = {1, 0.95f, 0.85f}, .intensity = 3, .direction = {0.5f, -1, -0.4f}});
    scene.setSkyIntensity(0.6f);
    return scene;
}

Parto::Scene lights() {
    Parto::Scene scene;
    scene.setCamera({.position = {0, 2.5f, 7}, .lookAt = {0, 0.5f, 0}, .verticalFov = 40});
    addGround(scene);
    const std::uint32_t white = scene.addMaterial({.baseColor = {0.8f, 0.8f, 0.8f}, .roughness = 0.6f});
    scene.addSphere({.center = {-1.5f, 0.5f, 0}, .radius = 0.5f, .material = white});
    scene.addSphere({.center = {1.5f, 0.5f, 0}, .radius = 0.5f, .material = white});
    scene.addLight({.type = Parto::LightType::Point, .color = {1, 0.8f, 0.6f}, .intensity = 6, .position = {-1.5f, 1.6f, 1}});
    scene.addLight({
        .type = Parto::LightType::Spot,
        .color = {0.6f, 0.8f, 1},
        .intensity = 40,
        .position = {1.5f, 4, 0},
        .direction = {0, -1, 0},
        .innerConeAngle = 10,
        .outerConeAngle = 25,
    });
    scene.setSkyIntensity(0);
    return scene;
}

Parto::Scene emitters() {
    Parto::Scene scene;
    scene.setCamera({.position = {0, 1, 5}, .lookAt = {0, 0.7f, 0}, .verticalFov = 45});
    addGround(scene);
    const std::uint32_t white = scene.addMaterial({.baseColor = {0.8f, 0.8f, 0.8f}, .roughness = 0.8f});
    const std::uint32_t glossy = scene.addMaterial({.baseColor = {0.8f, 0.8f, 0.8f}, .metallic = 1, .roughness = 0.25f});
    const std::uint32_t warm = scene.addMaterial({.baseColor = {0, 0, 0}, .emission = {8, 6, 4}});
    const std::uint32_t cool = scene.addMaterial({.baseColor = {0, 0, 0}, .emission = {2, 3, 6}});
    scene.addSphere({.center = {-0.4f, 0.5f, 0}, .radius = 0.5f, .material = white});
    scene.addSphere({.center = {0.8f, 0.4f, 0.4f}, .radius = 0.4f, .material = glossy});
    scene.addSphere({.center = {-1.4f, 1.3f, -0.3f}, .radius = 0.25f, .material = warm});
    scene.addObject({.meshes = {scene.addMesh(rectangle({1.8f, 0, -0.8f}, {0, 0, 1.4f}, {0, 1.6f, 0}, cool))}});
    scene.setSkyIntensity(0);
    return scene;
}

Parto::HdrImage sunnySky() {
    constexpr float pi = std::numbers::pi_v<float>;
    const Parto::Vec3 sun = Parto::Vec3{std::sin(Parto::radians(60.0f)), std::tan(Parto::radians(35.0f)), -std::cos(Parto::radians(60.0f))}.normalized();
    Parto::HdrImage image{.width = 64, .height = 32, .pixels = {}};
    for (std::uint32_t y = 0; y < image.height; ++y) {
        const float elevation = (0.5f - (static_cast<float>(y) + 0.5f) / static_cast<float>(image.height)) * pi;
        for (std::uint32_t x = 0; x < image.width; ++x) {
            const float azimuth = ((static_cast<float>(x) + 0.5f) / static_cast<float>(image.width) - 0.5f) * 2.0f * pi;
            const Parto::Vec3 direction{std::cos(elevation) * std::sin(azimuth), std::sin(elevation), -std::cos(elevation) * std::cos(azimuth)};
            Parto::Vec3 color = elevation > 0 ? Parto::Vec3{0.25f, 0.45f, 0.9f} * (0.4f + 0.6f * std::sin(elevation)) : Parto::Vec3{0.12f, 0.1f, 0.08f};
            color += Parto::Vec3{1, 0.9f, 0.75f} * (300.0f * std::exp((Parto::dot(direction, sun) - 1.0f) / 0.002f));
            image.pixels.insert(image.pixels.end(), {color.x, color.y, color.z});
        }
    }
    return image;
}

Parto::Scene environment() {
    Parto::Scene scene;
    scene.setCamera({.position = {0, 1.5f, 6}, .lookAt = {0, 0.5f, 0}, .verticalFov = 40});
    addGround(scene);
    const std::uint32_t white = scene.addMaterial({.baseColor = {0.8f, 0.8f, 0.8f}, .roughness = 0.9f});
    const std::uint32_t chrome = scene.addMaterial({.baseColor = {0.9f, 0.9f, 0.9f}, .metallic = 1, .roughness = 0.1f});
    const std::uint32_t green = scene.addMaterial({.baseColor = {0.2f, 0.6f, 0.3f}, .roughness = 0.3f});
    scene.addSphere({.center = {-1.6f, 0.6f, 0}, .radius = 0.6f, .material = white});
    scene.addSphere({.center = {0, 0.6f, 0}, .radius = 0.6f, .material = chrome});
    scene.addSphere({.center = {1.6f, 0.6f, 0}, .radius = 0.6f, .material = green});
    scene.setEnvironment(sunnySky());
    return scene;
}

Parto::Scene textures() {
    Parto::Scene scene;
    scene.setCamera({.position = {0.6f, 0, 4.2f}, .lookAt = {0.6f, 0, 0}, .verticalFov = 45});
    scene.addObject(Parto::addModel(scene, Parto::loadModel(dataFolder / "textured-square.gltf")));
    scene.addLight({.type = Parto::LightType::Directional, .intensity = 3, .direction = {0.5f, -0.5f, -1}});
    scene.setSkyIntensity(0.3f);
    return scene;
}

Parto::Scene chess() {
    Parto::Scene scene;
    scene.setCamera({.position = {0, 0.55f, 5.6f}, .lookAt = {0, 0.5f, -0.3f}, .verticalFov = 30});
    scene.setSkyIntensity(0.05f);
    scene.addLight({
        .type = Parto::LightType::Spot,
        .color = {1, 0.16f, 0.18f},
        .intensity = 120,
        .position = {-1.9f, 6, 1.2f},
        .direction = {0.4f, -6, -0.7f},
        .innerConeAngle = 9,
        .outerConeAngle = 26,
    });
    scene.addLight({
        .type = Parto::LightType::Spot,
        .color = {0.85f, 0.92f, 1},
        .intensity = 150,
        .position = {1.9f, 6, 0.4f},
        .direction = {-0.4f, -6, -0.9f},
        .innerConeAngle = 9,
        .outerConeAngle = 26,
    });
    scene.addObject(Parto::addModel(scene, Parto::loadModel(modelFolder / "cracked-marble-chessboard.glb")));
    for (const auto& [file, square] : {std::pair{"white-marble-pawn.glb", Parto::Vec3{-1.5f, 0, 0.5f}},
                                       std::pair{"black-marble-king.glb", Parto::Vec3{1.5f, 0, -0.5f}}}) {
        Parto::Object piece = Parto::addModel(scene, Parto::loadModel(modelFolder / file));
        piece.transform.position = square;
        scene.addObject(std::move(piece));
    }
    return scene;
}

Parto::Scene fireflies() {
    Parto::Scene scene;
    scene.setCamera({.position = {0, 2, 6}, .lookAt = {0, 0.5f, 0}, .verticalFov = 40});
    addGround(scene);
    const std::uint32_t mirror = scene.addMaterial({.baseColor = {0.95f, 0.95f, 0.95f}, .metallic = 1, .roughness = 0.02f});
    const std::uint32_t gold = scene.addMaterial({.baseColor = {1, 0.71f, 0.29f}, .metallic = 1, .roughness = 0.15f});
    const std::uint32_t glow = scene.addMaterial({.baseColor = {0, 0, 0}, .emission = {50, 44, 34}});
    scene.addSphere({.center = {0, 0.7f, 0}, .radius = 0.7f, .material = mirror});
    scene.addSphere({.center = {-1.5f, 0.6f, 0.5f}, .radius = 0.6f, .material = gold});
    scene.addSphere({.center = {0.8f, 3, -1}, .radius = 0.3f, .material = glow});
    scene.setSkyIntensity(0.05f);
    return scene;
}

Parto::Scene brightnessSteps() {
    Parto::Scene scene;
    scene.setCamera({.position = {0, 0, 12}, .lookAt = {0, 0, 0}, .verticalFov = 22});
    const float brightness[] = {0.05f, 0.2f, 0.5f, 1, 2, 5, 20, 100};
    for (int i = 0; i < 8; ++i) {
        const std::uint32_t material = scene.addMaterial({.baseColor = {0, 0, 0}, .emission = Parto::Vec3{1, 0.5f, 0.2f} * brightness[i]});
        scene.addObject({.meshes = {scene.addMesh(rectangle({-3.95f + static_cast<float>(i), -1, 0}, {0.9f, 0, 0}, {0, 2, 0}, material))}});
    }
    scene.setSkyIntensity(0);
    return scene;
}

Parto::Mesh globe(std::uint32_t material) {
    constexpr std::uint32_t rings = 24;
    constexpr std::uint32_t segments = 48;
    constexpr float pi = std::numbers::pi_v<float>;
    Parto::Mesh mesh{.positions = {}, .normals = {}, .uvs = {}, .indices = {}, .material = material};
    for (std::uint32_t ring = 0; ring <= rings; ++ring) {
        const float polar = pi * static_cast<float>(ring) / rings;
        for (std::uint32_t segment = 0; segment <= segments; ++segment) {
            const float azimuth = 2.0f * pi * static_cast<float>(segment) / segments;
            const Parto::Vec3 point{std::sin(polar) * std::cos(azimuth), std::cos(polar), std::sin(polar) * std::sin(azimuth)};
            mesh.positions.push_back(point);
            mesh.normals.push_back(point);
            mesh.uvs.push_back({static_cast<float>(segment) / segments, 1.0f - static_cast<float>(ring) / rings});
        }
    }
    for (std::uint32_t ring = 0; ring < rings; ++ring) {
        for (std::uint32_t segment = 0; segment < segments; ++segment) {
            const std::uint32_t top = ring * (segments + 1) + segment;
            const std::uint32_t bottom = top + segments + 1;
            mesh.indices.insert(mesh.indices.end(), {top, bottom, top + 1, top + 1, bottom, bottom + 1});
        }
    }
    return mesh;
}

Parto::Scene objects() {
    Parto::Scene scene;
    scene.setCamera({.position = {0, 2.2f, 7}, .lookAt = {0, 0.8f, 0}, .verticalFov = 40});
    addGround(scene);
    scene.addLight({.type = Parto::LightType::Directional, .intensity = 1, .direction = {0.4f, -1, -0.5f}});
    scene.setSkyIntensity(0.2f);

    Parto::Model texturedSquare = Parto::loadModel(dataFolder / "textured-square.gltf");
    for (Parto::Material& material : texturedSquare.materials) {
        material.emission = {};
    }
    Parto::Object model = Parto::addModel(scene, std::move(texturedSquare));
    model.transform = {.position = {-1.6f, 1.1f, 0.3f}, .rotation = {-15, 30, 10}, .scale = {0.7f, 0.9f, 0.8f}};
    scene.addObject(model);
    scene.addObject({
        .meshes = {model.meshes[0]},
        .transform = {.position = {2.5f, 1.0f, 0.0f}, .rotation = {10, -35, 0}, .scale = {-0.6f, 0.6f, 0.6f}},
    });

    const std::uint32_t plastic = scene.addMaterial({.baseColor = {0.2f, 0.5f, 0.8f}, .roughness = 0.25f});
    scene.addObject({
        .meshes = {scene.addMesh(globe(plastic))},
        .transform = {.position = {0.9f, 0.55f, 1.2f}, .rotation = {0, 0, 30}, .scale = {0.9f, 0.45f, 0.6f}},
    });

    const std::uint32_t glow = scene.addMaterial({.baseColor = {0, 0, 0}, .emission = {6, 5, 4}});
    scene.addObject({
        .meshes = {scene.addMesh({.positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}}, .normals = {}, .uvs = {}, .indices = {0, 1, 2}, .material = glow})},
        .transform = {.position = {-1.5f, 3, -1.5f}, .rotation = {90, 0, 0}, .scale = {3, 2, 1}},
    });

    const std::uint32_t clay = scene.addMaterial({.baseColor = {0.8f, 0.5f, 0.3f}, .roughness = 0.7f});
    const std::uint32_t cube = scene.addMesh(box({0, 0, 0}, 0.3f, 0, clay));
    for (int i = 0; i < 9; ++i) {
        const auto step = static_cast<float>(i);
        scene.addObject({
            .meshes = {cube},
            .transform = {.position = {-2.4f + 0.6f * step, 0.35f + 0.05f * step, -1.5f},
                          .rotation = {10.0f * step, 25.0f * step, 0},
                          .scale = {1, 1 + 0.1f * step, 1}},
        });
    }
    return scene;
}

Parto::Vec3 rotated(Parto::Vec3 v, Parto::Vec3 degrees) {
    const auto turn = [](float& a, float& b, float angle) {
        const float c = std::cos(Parto::radians(angle));
        const float s = std::sin(Parto::radians(angle));
        const float turnedA = c * a - s * b;
        b = s * a + c * b;
        a = turnedA;
    };
    turn(v.y, v.z, degrees.x);
    turn(v.z, v.x, degrees.y);
    turn(v.x, v.y, degrees.z);
    return v;
}

Parto::Scene movedByHand(const Parto::Scene& scene) {
    Parto::Scene moved;
    moved.setCamera(scene.getCamera());
    for (const Parto::Image& texture : scene.getTextures()) {
        moved.addTexture(texture);
    }
    for (const Parto::Material& material : scene.getMaterials()) {
        moved.addMaterial(material);
    }
    for (const Parto::Sphere& sphere : scene.getSpheres()) {
        moved.addSphere(sphere);
    }
    for (const Parto::Light& light : scene.getLights()) {
        moved.addLight(light);
    }
    moved.setSkyIntensity(scene.getSkyIntensity());
    for (const Parto::Object& object : scene.getObjects()) {
        const Parto::Transform& transform = object.transform;
        for (const std::uint32_t index : object.meshes) {
            Parto::Mesh mesh = scene.getMeshes()[index];
            for (Parto::Vec3& position : mesh.positions) {
                position = transform.position + rotated(position * transform.scale, transform.rotation);
            }
            for (Parto::Vec3& normal : mesh.normals) {
                normal = rotated(normal / transform.scale, transform.rotation);
            }
            moved.addObject({.meshes = {moved.addMesh(std::move(mesh))}});
        }
    }
    return moved;
}

struct Picture {
    const char* name;
    Parto::Scene (*build)();
    std::uint32_t samples = 64;
    Parto::ToneMapping toneMapping = Parto::ToneMapping::PbrNeutral;
    std::optional<float> fireflyClamp = std::nullopt;
};

const Picture pictures[] = {
    {.name = "materials", .build = materials},
    {.name = "lights", .build = lights},
    {.name = "emitters", .build = emitters},
    {.name = "environment", .build = environment},
    {.name = "textures", .build = textures},
    {.name = "chess", .build = chess},
    {.name = "firefly-clamp", .build = fireflies, .fireflyClamp = 10.0f},
    {.name = "tone-mapping-none", .build = brightnessSteps, .samples = 4, .toneMapping = Parto::ToneMapping::None},
    {.name = "tone-mapping-agx", .build = brightnessSteps, .samples = 4, .toneMapping = Parto::ToneMapping::Agx},
    {.name = "tone-mapping-pbr-neutral", .build = brightnessSteps, .samples = 4},
};

Parto::Image render(const Parto::Scene& scene, const Picture& settings) {
    Parto::RenderEngine engine{glfwGetProcAddress};
    engine.setScene(&scene);
    engine.resize(width, height);
    engine.setToneMapping(settings.toneMapping);
    engine.setFireflyClamp(settings.fireflyClamp);
    engine.setMaxSamples(settings.samples);
    while (!engine.isFinished()) {
        engine.render();
    }
    return engine.readImage();
}

std::optional<Parto::Image> loadPng(const std::filesystem::path& file) {
    int pngWidth = 0;
    int pngHeight = 0;
    int channels = 0;
    const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels{
        stbi_load(file.string().c_str(), &pngWidth, &pngHeight, &channels, 4), &stbi_image_free};
    if (!pixels) {
        return std::nullopt;
    }
    Parto::Image image{.width = static_cast<std::uint32_t>(pngWidth), .height = static_cast<std::uint32_t>(pngHeight), .pixels = {}};
    image.pixels.assign(pixels.get(), pixels.get() + 4 * std::size_t{image.width} * image.height);
    return image;
}

bool matches(const std::string& name, const Parto::Image& expected, const Parto::Image& actual, bool saveExpected) {
    Parto::Image difference{.width = actual.width, .height = actual.height, .pixels = std::vector<std::uint8_t>(actual.pixels.size(), 255)};
    double total = 0;
    std::size_t farOffPixels = 0;
    for (std::size_t i = 0; i < actual.pixels.size(); i += 4) {
        int largest = 0;
        for (std::size_t channel = 0; channel < 3; ++channel) {
            const int change = std::abs(actual.pixels[i + channel] - expected.pixels[i + channel]);
            total += change;
            largest = std::max(largest, change);
            difference.pixels[i + channel] = static_cast<std::uint8_t>(std::min(255, 8 * change));
        }
        farOffPixels += largest > farOff ? 1 : 0;
    }
    const std::size_t pixelCount = actual.pixels.size() / 4;
    const double mean = total / static_cast<double>(3 * pixelCount);
    std::cout << std::format("{}: mean difference {:.3f}, {} pixels far off\n", name, mean, farOffPixels);

    const bool close = mean <= maxMeanDifference && static_cast<double>(farOffPixels) <= maxFarOffShare * static_cast<double>(pixelCount);
    if (!close) {
        if (saveExpected) {
            Parto::saveImage(name + "-expected.png", expected);
        }
        Parto::saveImage(name + "-actual.png", actual);
        Parto::saveImage(name + "-difference.png", difference);
        std::cout << "  saved the pictures as " << name << "-*.png in " << std::filesystem::current_path().string() << '\n';
    }
    return close;
}

void compareWithReference(const Picture& picture, const Parto::Image& actual) {
    const std::string name = picture.name;
    const std::optional<Parto::Image> reference = loadPng(referenceFolder / (name + ".png"));
    if (!reference || reference->width != actual.width || reference->height != actual.height) {
        check(false, name + " has no reference picture of the right size; run PartoRenderTest --update to make one");
        return;
    }
    check(matches(name, *reference, actual, false), name + " matches its reference picture");
}

void testObjectsMatchMeshesMovedByHand() {
    const Parto::Scene scene = objects();
    const Picture settings{.name = "objects", .build = objects};
    check(matches("objects", render(movedByHand(scene), settings), render(scene, settings), true),
          "objects look the same as their meshes moved by hand");
}

}

int main(int argc, char* argv[]) {
    const bool update = argc > 1 && std::string_view{argv[1]} == "--update";
    const PartoTest::GLContext context;
    for (const Picture& picture : pictures) {
        PartoTest::run(picture.name, [&] {
            const Parto::Image image = render(picture.build(), picture);
            if (update) {
                Parto::saveImage(referenceFolder / (std::string{picture.name} + ".png"), image);
                std::cout << "updated " << picture.name << ".png\n";
            }
            else {
                compareWithReference(picture, image);
            }
        });
    }
    PartoTest::run("objects", testObjectsMatchMeshesMovedByHand);
    return PartoTest::finish();
}
