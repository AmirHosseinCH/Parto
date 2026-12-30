#include "check.h"

#include <parto/scene.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <vector>

using PartoTest::check;
using PartoTest::checkThrows;

namespace {

constexpr float nan = std::numeric_limits<float>::quiet_NaN();
constexpr float infinity = std::numeric_limits<float>::infinity();

struct Versions {
    std::uint64_t camera;
    std::uint64_t content;
    std::uint64_t light;
    std::uint64_t environment;
};

Versions versionsOf(const Parto::Scene& scene) {
    return {scene.getCameraVersion(), scene.getContentVersion(), scene.getLightVersion(), scene.getEnvironmentVersion()};
}

Parto::Image image(std::uint32_t width, std::uint32_t height) {
    return {.width = width, .height = height, .pixels = std::vector<std::uint8_t>(4 * std::size_t{width} * height, 255)};
}

Parto::Mesh triangle(std::uint32_t material) {
    return {
        .positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}},
        .normals = {},
        .uvs = {},
        .indices = {0, 1, 2},
        .material = material,
    };
}

void testDefaults() {
    const Parto::Scene scene;
    check(scene.getSkyIntensity() == 1.0f, "the sky intensity starts at 1");
    check(scene.getEnvironment().width == 0, "there is no environment map at first");
    check(scene.getMaterials().empty() && scene.getSpheres().empty() && scene.getMeshes().empty(), "a new scene is empty");
    check(scene.getLights().empty() && scene.getTextures().empty(), "a new scene has no lights or textures");
}

void testCamera() {
    Parto::Scene scene;
    const Parto::Camera camera{.position = {1, 2, 3}, .lookAt = {0, 0, 0}, .verticalFov = 40};
    scene.setCamera(camera);
    check(scene.getCamera().position == camera.position && scene.getCamera().verticalFov == 40, "setCamera stores the camera");

    checkThrows<std::invalid_argument>([&] { scene.setCamera({.position = {1, 1, 1}, .lookAt = {1, 1, 1}}); },
                                       "setCamera rejects lookAt equal to position");
    checkThrows<std::invalid_argument>([&] { scene.setCamera({.lookAt = {0, 1, 0}, .up = {0, 1, 0}}); },
                                       "setCamera rejects up parallel to the view direction");
    checkThrows<std::invalid_argument>([&] { scene.setCamera({.verticalFov = 0}); }, "setCamera rejects a field of view of 0");
    checkThrows<std::invalid_argument>([&] { scene.setCamera({.verticalFov = 180}); }, "setCamera rejects a field of view of 180");
    checkThrows<std::invalid_argument>([&] { scene.setCamera({.position = {nan, 0, 0}}); }, "setCamera rejects a NaN position");
    check(scene.getCamera().position == camera.position, "a rejected camera leaves the old one in place");
}

void testTexturesAndMaterials() {
    Parto::Scene scene;
    check(scene.addTexture(image(2, 2)) == 0 && scene.addTexture(image(1, 3)) == 1, "addTexture returns 0, 1, ...");
    checkThrows<std::invalid_argument>([&] { scene.addTexture(image(0, 4)); }, "addTexture rejects a width of 0");
    checkThrows<std::invalid_argument>([&] {
        Parto::Image wrong = image(2, 2);
        wrong.pixels.pop_back();
        scene.addTexture(wrong);
    }, "addTexture rejects the wrong number of bytes");

    check(scene.addMaterial({}) == 0 && scene.addMaterial({.baseColorTexture = 1}) == 1, "addMaterial returns 0, 1, ...");
    checkThrows<std::invalid_argument>([&] { scene.addMaterial({.baseColor = {1.5f, 0, 0}}); }, "addMaterial rejects baseColor above 1");
    checkThrows<std::invalid_argument>([&] { scene.addMaterial({.metallic = -0.1f}); }, "addMaterial rejects negative metallic");
    checkThrows<std::invalid_argument>([&] { scene.addMaterial({.roughness = nan}); }, "addMaterial rejects NaN roughness");
    checkThrows<std::invalid_argument>([&] { scene.addMaterial({.emission = {0, -1, 0}}); }, "addMaterial rejects negative emission");
    checkThrows<std::invalid_argument>([&] { scene.addMaterial({.emission = {infinity, 0, 0}}); }, "addMaterial rejects infinite emission");
    checkThrows<std::invalid_argument>([&] { scene.addMaterial({.normalTexture = 2}); }, "addMaterial rejects a texture that wasn't added");
    check(scene.getMaterials().size() == 2, "rejected materials aren't added");
}

void testSpheresAndMeshes() {
    Parto::Scene scene;
    const std::uint32_t material = scene.addMaterial({});
    scene.addSphere({.center = {0, 0, -5}, .radius = 1, .material = material});
    check(scene.getSpheres().size() == 1, "addSphere adds a sphere");
    checkThrows<std::invalid_argument>([&] { scene.addSphere({.center = {0, 0, -5}, .radius = 0}); }, "addSphere rejects radius 0");
    checkThrows<std::invalid_argument>([&] { scene.addSphere({.center = {0, 0, -5}, .radius = 1, .material = 1}); }, "addSphere rejects a material that wasn't added");

    scene.addMesh(triangle(material));
    check(scene.getMeshes().size() == 1, "addMesh adds a mesh");

    Parto::Mesh mesh = triangle(material);
    mesh.indices.pop_back();
    checkThrows<std::invalid_argument>([&] { scene.addMesh(mesh); }, "addMesh rejects indices that aren't whole triangles");
    mesh = triangle(material);
    mesh.indices[2] = 3;
    checkThrows<std::invalid_argument>([&] { scene.addMesh(mesh); }, "addMesh rejects an index past the positions");
    mesh = triangle(material);
    mesh.normals = {{0, 0, 1}};
    checkThrows<std::invalid_argument>([&] { scene.addMesh(mesh); }, "addMesh rejects a normal count that doesn't match");
    mesh.normals = {{0, 0, 1}, {0, 0, 1}, {0, 0, 0}};
    checkThrows<std::invalid_argument>([&] { scene.addMesh(mesh); }, "addMesh rejects a zero normal");
    mesh = triangle(material);
    mesh.uvs = {{0, 0}, {1, 0}};
    checkThrows<std::invalid_argument>([&] { scene.addMesh(mesh); }, "addMesh rejects a uv count that doesn't match");
    checkThrows<std::invalid_argument>([&] { scene.addMesh(triangle(1)); }, "addMesh rejects a material that wasn't added");
    check(scene.getMeshes().size() == 1, "rejected meshes aren't added");
}

void testLightsAndSky() {
    Parto::Scene scene;
    check(scene.addLight({}) == 0 && scene.addLight({.type = Parto::LightType::Directional}) == 1, "addLight returns 0, 1, ...");
    scene.setLight(0, {.intensity = 7});
    check(scene.getLights()[0].intensity == 7, "setLight replaces a light");

    checkThrows<std::invalid_argument>([&] { scene.setLight(2, {}); }, "setLight rejects a light that wasn't added");
    checkThrows<std::invalid_argument>([&] { scene.addLight({.intensity = -1}); }, "addLight rejects negative intensity");
    checkThrows<std::invalid_argument>([&] { scene.addLight({.direction = {0, 0, 0}}); }, "addLight rejects a zero direction");
    checkThrows<std::invalid_argument>([&] {
        scene.addLight({.type = Parto::LightType::Spot, .innerConeAngle = 30, .outerConeAngle = 20});
    }, "addLight rejects a spot light whose inner cone is wider than its outer cone");
    checkThrows<std::invalid_argument>([&] { scene.addLight({.type = static_cast<Parto::LightType>(9)}); }, "addLight rejects an unknown type");

    scene.setSkyIntensity(0.25f);
    check(scene.getSkyIntensity() == 0.25f, "setSkyIntensity stores the intensity");
    checkThrows<std::invalid_argument>([&] { scene.setSkyIntensity(-1); }, "setSkyIntensity rejects a negative intensity");

    scene.setEnvironment({.width = 2, .height = 1, .pixels = {1, 1, 1, 0, 0, 0}});
    check(scene.getEnvironment().width == 2, "setEnvironment stores the image");
    checkThrows<std::invalid_argument>([&] { scene.setEnvironment({.width = 2, .height = 1, .pixels = {1, 1, 1}}); },
                                       "setEnvironment rejects the wrong number of floats");
    checkThrows<std::invalid_argument>([&] { scene.setEnvironment({.width = 1, .height = 1, .pixels = {1, -1, 1}}); },
                                       "setEnvironment rejects a negative pixel");
    scene.clearEnvironment();
    check(scene.getEnvironment().width == 0, "clearEnvironment removes the image");
}

void testVersions() {
    Parto::Scene scene;
    const Parto::Scene other;
    Versions before = versionsOf(scene);
    const Versions otherVersions = versionsOf(other);
    check(before.camera != otherVersions.camera && before.content != otherVersions.content, "two scenes never share versions");

    const auto expectChanged = [&](bool camera, bool content, bool light, bool environment, const char* what) {
        const Versions after = versionsOf(scene);
        check((after.camera != before.camera) == camera && (after.content != before.content) == content
                  && (after.light != before.light) == light && (after.environment != before.environment) == environment,
              what);
        before = after;
    };

    scene.setCamera({.position = {0, 0, 1}});
    expectChanged(true, false, false, false, "setCamera changes only the camera version");
    const std::uint32_t material = scene.addMaterial({});
    expectChanged(false, true, false, false, "addMaterial changes only the content version");
    scene.addTexture(image(1, 1));
    expectChanged(false, true, false, false, "addTexture changes only the content version");
    scene.addSphere({.center = {0, 0, -5}, .radius = 1, .material = material});
    expectChanged(false, true, false, false, "addSphere changes only the content version");
    scene.addMesh(triangle(material));
    expectChanged(false, true, false, false, "addMesh changes only the content version");
    scene.addLight({});
    expectChanged(false, false, true, false, "addLight changes only the light version");
    scene.setLight(0, {.intensity = 2});
    expectChanged(false, false, true, false, "setLight changes only the light version");
    scene.setSkyIntensity(0.5f);
    expectChanged(false, false, true, false, "setSkyIntensity changes only the light version");
    scene.setEnvironment({.width = 1, .height = 1, .pixels = {1, 1, 1}});
    expectChanged(false, false, false, true, "setEnvironment changes only the environment version");
    scene.clearEnvironment();
    expectChanged(false, false, false, true, "clearEnvironment changes only the environment version");

    try {
        scene.addSphere({.center = {0, 0, -5}, .radius = -1});
    }
    catch (const std::invalid_argument&) {
    }
    expectChanged(false, false, false, false, "a rejected change leaves every version alone");
}

}

int main() {
    PartoTest::run("defaults", testDefaults);
    PartoTest::run("camera", testCamera);
    PartoTest::run("textures and materials", testTexturesAndMaterials);
    PartoTest::run("spheres and meshes", testSpheresAndMeshes);
    PartoTest::run("lights and sky", testLightsAndSky);
    PartoTest::run("versions", testVersions);
    return PartoTest::finish();
}
