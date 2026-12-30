#include <parto/modelloader.h>
#include <parto/renderjob.h>
#include <parto/scene.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <exception>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <cctype>
#include <filesystem>

namespace {

Parto::Mesh makeCube(Parto::Vec3 center, float halfSize, float turnDegrees, std::uint32_t material) {
    const float c = std::cos(Parto::radians(turnDegrees));
    const float s = std::sin(Parto::radians(turnDegrees));

    Parto::Mesh cube{.material = material};

    for (int i = 0; i < 8; ++i) {
        const float x = (i & 1 ? halfSize : -halfSize);
        const float y = (i & 2 ? halfSize : -halfSize);
        const float z = (i & 4 ? halfSize : -halfSize);
        cube.positions.push_back(center + Parto::Vec3{c * x + s * z, y, -s * x + c * z});
    }

    cube.indices = {
        0, 2, 3, 0, 3, 1,
        4, 5, 7, 4, 7, 6,
        0, 1, 5, 0, 5, 4,
        2, 6, 7, 2, 7, 3,
        0, 4, 6, 0, 6, 2,
        1, 3, 7, 1, 7, 5,
    };

    return cube;
}

Parto::Transform placement(const Parto::Model& model, Parto::Vec3 bottomCenter, float size) {
    Parto::Vec3 low{std::numeric_limits<float>::infinity()};
    Parto::Vec3 high{-std::numeric_limits<float>::infinity()};
    for (const Parto::Mesh& mesh : model.meshes) {
        for (const Parto::Vec3& position : mesh.positions) {
            low = Parto::min(low, position);
            high = Parto::max(high, position);
        }
    }

    const Parto::Vec3 extent = high - low;
    const float widest = std::max({extent.x, extent.y, extent.z});
    const float scale = widest > 0.0f ? size / widest : 1.0f;
    const Parto::Vec3 anchor{(low.x + high.x) / 2.0f, low.y, (low.z + high.z) / 2.0f};
    return {.position = bottomCenter - anchor * scale, .scale = Parto::Vec3{scale}};
}

bool hasExtension(const std::filesystem::path& path, std::string_view wanted) {
    std::string extension = path.extension().string();
    std::ranges::transform(extension, extension.begin(), [](unsigned char c) { return std::tolower(c); });
    return extension == wanted;
}

template <typename Number>
bool parseNumber(std::string_view text, Number& value) {
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    return error == std::errc{} && end == text.data() + text.size();
}

constexpr const char* usage =
    "usage: PartoViewer [model] [surroundings.hdr] [--samples N] [--time SECONDS] [--clamp BRIGHTNESS] [--output render.png]\n";

}

int main(int argc, char* argv[]) {
    Parto::Scene scene;
    scene.setCamera({
                     .position = {0, 0, 0},
                     .lookAt = {0, 0, -1},
                     .up = {0, 1, 0},
                     .verticalFov = 60,
                     });

    const auto gold = scene.addMaterial({.baseColor = {1.0f, 0.71f, 0.29f}, .metallic = 1, .roughness = 0.35f});
    const auto mirror = scene.addMaterial({.baseColor = {0.95f, 0.95f, 0.95f}, .metallic = 1, .roughness = 0.02f});
    const auto grass = scene.addMaterial({.baseColor = {0.2f, 0.6f, 0.2f}, .metallic = 0, .roughness = 0.9f});

    scene.addSphere({ .center = {-10, -2, -17}, .radius = 3, .material = gold });
    scene.addSphere({ .center = {10, -2, -17}, .radius = 3, .material = mirror });
    scene.addSphere({ .center = {0, -1005, -20}, .radius = 1000, .material = grass });

    Parto::RenderJobSettings settings{.width = 1280, .height = 720, .title = "viewer"};
    std::filesystem::path outputFile;
    const char* modelFile = nullptr;
    const char* environmentFile = nullptr;
    for (int i = 1; i < argc; ++i) {
        const std::string_view argument = argv[i];
        const std::string_view value = i + 1 < argc ? argv[i + 1] : "";
        double seconds = 0;
        float brightness = 0;
        if (argument == "--samples" && parseNumber(value, settings.maxSamples) && settings.maxSamples > 0) {
            ++i;
        }
        else if (argument == "--time" && parseNumber(value, seconds) && seconds > 0) {
            settings.timeLimit = Parto::Seconds{seconds};
            ++i;
        }
        else if (argument == "--clamp" && parseNumber(value, brightness) && brightness > 0 && std::isfinite(brightness)) {
            settings.fireflyClamp = brightness;
            ++i;
        }
        else if (argument == "--output" && hasExtension(value, ".png")) {
            outputFile = value;
            ++i;
        }
        else if (argument.starts_with("--")) {
            std::cerr << "Can't use " << argument << ' ' << value << '\n' << usage;
            return 2;
        }
        else {
            (hasExtension(argument, ".hdr") ? environmentFile : modelFile) = argv[i];
        }
    }

    try {
        if (environmentFile) {
            scene.setEnvironment(Parto::loadHdrImage(environmentFile));
        }
        else {
            scene.addLight({
                            .type = Parto::LightType::Directional,
                            .color = {1.0f, 0.95f, 0.85f},
                            .intensity = 3,
                            .direction = {0.5f, -0.6f, -0.6f},
                            });
            scene.setSkyIntensity(0.5f);
        }
        if (modelFile) {
            Parto::Model model = Parto::loadModel(modelFile);
            for (const std::string& warning : model.warnings) {
                std::cerr << warning << '\n';
            }
            const Parto::Transform transform = placement(model, {0, -5, -20}, 10);
            Parto::Object object = Parto::addModel(scene, std::move(model));
            object.transform = transform;
            scene.addObject(std::move(object));
        }
    }
    catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }

    if (!modelFile) {
        const auto redPlastic = scene.addMaterial({.baseColor = {0.8f, 0.05f, 0.05f}, .metallic = 0, .roughness = 0.3f});
        const auto bluePlastic = scene.addMaterial({.baseColor = {0.1f, 0.2f, 0.8f}, .metallic = 0, .roughness = 0.5f});
        scene.addSphere({ .center = {0, 0, -20}, .radius = 5, .material = redPlastic });
        scene.addObject({.meshes = {scene.addMesh(makeCube({5, -3.55f, -12}, 1.5f, 30, bluePlastic))}});
        const auto glow = scene.addMaterial({.baseColor = {0, 0, 0}, .emission = {6.0f, 3.0f, 1.0f}});
        scene.addSphere({ .center = {-4, -4.05f, -11}, .radius = 1, .material = glow });
    }

    try {
        Parto::RenderJob job{settings};
        job.setScene(&scene);
        if (!outputFile.empty()) {
            job.onFinished([&outputFile](const Parto::Image& image) {
                try {
                    Parto::saveImage(outputFile, image);
                    std::cout << "Saved " << outputFile.string() << '\n';
                }
                catch (const std::exception& error) {
                    std::cerr << error.what() << '\n';
                }
            });
        }
        job.run();
    }
    catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
