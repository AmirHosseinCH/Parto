#include "check.h"

#include <parto/modelloader.h>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include <stb_image.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

using PartoTest::check;
using PartoTest::checkThrows;

namespace {

const std::filesystem::path dataFolder = PARTO_TEST_DATA;
const std::filesystem::path modelFolder = PARTO_MODELS_DIR;
const std::filesystem::path scratchFolder = std::filesystem::temp_directory_path() / "parto-loader-test";

bool near(float a, float b) {
    return std::abs(a - b) < 1e-5f;
}

bool near(const Parto::Vec3& a, const Parto::Vec3& b) {
    return near(a.x, b.x) && near(a.y, b.y) && near(a.z, b.z);
}

std::array<std::uint8_t, 4> pixelAt(const Parto::Image& image, std::uint32_t x, std::uint32_t y) {
    const std::size_t i = 4 * (std::size_t{y} * image.width + x);
    return {image.pixels[i], image.pixels[i + 1], image.pixels[i + 2], image.pixels[i + 3]};
}

std::optional<Parto::Vec2> uvAt(const Parto::Mesh& mesh, const Parto::Vec3& position) {
    for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
        if (near(mesh.positions[i], position)) {
            return mesh.uvs[i];
        }
    }
    return std::nullopt;
}

bool isWellFormed(const Parto::Model& model) {
    for (const Parto::Image& texture : model.textures) {
        if (texture.width == 0 || texture.pixels.size() != 4 * std::size_t{texture.width} * texture.height) {
            return false;
        }
    }
    for (const Parto::Mesh& mesh : model.meshes) {
        if (mesh.positions.empty() || mesh.indices.empty() || mesh.indices.size() % 3 != 0
            || mesh.material >= model.materials.size()) {
            return false;
        }
        if ((!mesh.normals.empty() && mesh.normals.size() != mesh.positions.size())
            || (!mesh.uvs.empty() && mesh.uvs.size() != mesh.positions.size())) {
            return false;
        }
        for (const std::uint32_t index : mesh.indices) {
            if (index >= mesh.positions.size()) {
                return false;
            }
        }
    }
    return true;
}

void testExampleModels() {
    int count = 0;
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator{modelFolder}) {
        if (entry.path().extension() != ".glb") {
            continue;
        }
        ++count;
        const std::string name = entry.path().filename().string();
        Parto::Model model = Parto::loadModel(entry.path());
        check(model.warnings.empty(), name + " loads without warnings");
        check(!model.meshes.empty() && !model.materials.empty(), name + " has meshes and materials");
        check(isWellFormed(model), name + " has consistent meshes, materials and textures");

        Parto::Scene scene;
        const std::size_t meshCount = model.meshes.size();
        const Parto::Object object = Parto::addModel(scene, std::move(model));
        check(scene.getMeshes().size() == meshCount && object.meshes.size() == meshCount, name + " goes into a scene with addModel");
        check(scene.addObject(object) == 0, name + " can be placed with addObject");
    }
    check(count > 0, "examples/models has .glb files to test");
}

void testGltfConventions() {
    const Parto::Model model = Parto::loadModel(dataFolder / "textured-square.gltf");
    check(model.meshes.size() == 2 && model.materials.size() == 2, "the test file has two meshes and two materials");
    check(model.textures.size() == 3, "the three readable images become three textures");
    check(model.warnings.size() == 1 && model.warnings[0].find("missing.png") != std::string::npos,
          "the missing image gives one warning that names it");
    if (model.meshes.size() != 2 || model.materials.size() != 2) {
        return;
    }

    const Parto::Mesh& square = model.meshes[0].positions.size() == 4 ? model.meshes[0] : model.meshes[1];
    const Parto::Mesh& triangle = model.meshes[0].positions.size() == 4 ? model.meshes[1] : model.meshes[0];
    check(square.positions.size() == 4 && square.indices.size() == 6, "the square has 4 corners and 2 triangles");
    check(square.uvs.size() == 4 && square.normals.size() == 4, "the square has a uv and a normal per corner");
    if (square.uvs.size() == 4) {
        check(uvAt(square, {-1, -1, 0}) == Parto::Vec2{0, 0}, "uv (0, 0) is the bottom left of the image");
        check(uvAt(square, {1, -1, 0}) == Parto::Vec2{1, 0}, "uv (1, 0) is the bottom right of the image");
        check(uvAt(square, {1, 1, 0}) == Parto::Vec2{1, 1}, "uv (1, 1) is the top right of the image");
        check(uvAt(square, {-1, 1, 0}) == Parto::Vec2{0, 1}, "uv (0, 1) is the top left of the image");
    }
    check(!square.normals.empty() && near(square.normals[0], {0, 0, 1}), "normals are read");

    const Parto::Material& textured = model.materials[square.material];
    check(near(textured.baseColor, {0.9f, 0.8f, 0.7f}), "baseColorFactor becomes baseColor");
    check(near(textured.metallic, 0.25f) && near(textured.roughness, 0.6f), "metallic and roughness factors are read");
    check(near(textured.normalScale, 0.75f), "the normal texture's scale is read");
    check(textured.emission == Parto::Vec3{0.0f} && textured.emissionTexture == Parto::noTexture, "no emission unless asked for");
    check(textured.metallicTexture != Parto::noTexture && textured.metallicTexture == textured.roughnessTexture,
          "metallic and roughness share one texture");
    check(textured.baseColorTexture != Parto::noTexture && textured.normalTexture != Parto::noTexture
              && textured.baseColorTexture != textured.normalTexture && textured.baseColorTexture != textured.metallicTexture,
          "base color, metallic-roughness and normal textures are separate");

    if (textured.baseColorTexture < model.textures.size()) {
        const Parto::Image& base = model.textures[textured.baseColorTexture];
        check(base.width == 2 && base.height == 2, "the base color texture is 2 x 2");
        check(pixelAt(base, 0, 0) == std::array<std::uint8_t, 4>{255, 0, 0, 255}, "the first pixel is the image's top left (red)");
        check(pixelAt(base, 1, 0) == std::array<std::uint8_t, 4>{0, 255, 0, 255}, "the top right pixel is green");
        check(pixelAt(base, 0, 1) == std::array<std::uint8_t, 4>{0, 0, 255, 255}, "the bottom left pixel is blue");
    }
    if (textured.metallicTexture < model.textures.size()) {
        const std::array<std::uint8_t, 4> corner = pixelAt(model.textures[textured.metallicTexture], 0, 0);
        check(corner[1] == 64 && corner[2] == 255, "roughness is in the green channel and metallic in the blue one");
    }

    const Parto::Material& glowing = model.materials[triangle.material];
    check(glowing.baseColorTexture == Parto::noTexture, "a texture that can't be read is left out");
    check(near(glowing.baseColor, {0.2f, 0.2f, 0.2f}), "the factor stays when its texture is left out");
    check(near(glowing.emission, {3.0f, 1.5f, 0.75f}), "emission is emissiveFactor times emissiveStrength");
}

void testAddModel() {
    Parto::Scene scene;
    scene.addTexture({.width = 1, .height = 1, .pixels = {1, 2, 3, 4}});
    scene.addMaterial({});
    scene.addMaterial({});
    const std::uint32_t firstMesh = scene.addMesh({.positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}}, .normals = {}, .uvs = {}, .indices = {0, 1, 2}});

    const Parto::Model model = Parto::loadModel(dataFolder / "textured-square.gltf");
    const Parto::Object object = Parto::addModel(scene, model);
    check(scene.getTextures().size() == 4 && scene.getMaterials().size() == 4 && scene.getMeshes().size() == 3,
          "addModel adds every texture, material and mesh");
    check(object.meshes == std::vector<std::uint32_t>{firstMesh + 1, firstMesh + 2}, "addModel returns an object that holds the model's meshes");
    check(object.transform.position == Parto::Vec3{} && object.transform.rotation == Parto::Vec3{} && object.transform.scale == Parto::Vec3{1},
          "the object addModel returns is at the origin, unturned and at scale 1");
    check(scene.getObjects().empty(), "addModel doesn't place the model by itself");
    if (scene.getMaterials().size() != 4 || scene.getMeshes().size() != 3) {
        return;
    }
    for (std::size_t i = 0; i < model.materials.size(); ++i) {
        const std::uint32_t before = model.materials[i].baseColorTexture;
        const std::uint32_t after = scene.getMaterials()[2 + i].baseColorTexture;
        check(after == (before == Parto::noTexture ? Parto::noTexture : before + 1), "texture indices move past the scene's textures");
    }
    for (std::size_t i = 0; i < model.meshes.size(); ++i) {
        check(scene.getMeshes()[1 + i].material == model.meshes[i].material + 2, "material indices move past the scene's materials");
    }

    Parto::Model broken = model;
    broken.materials[0].normalTexture = 7;
    checkThrows<std::invalid_argument>([&] { return Parto::addModel(scene, broken); }, "addModel rejects a texture index past the model's textures");
    broken = model;
    broken.meshes[0].material = 5;
    checkThrows<std::invalid_argument>([&] { return Parto::addModel(scene, broken); }, "addModel rejects a material index past the model's materials");
    check(scene.getMaterials().size() == 4 && scene.getMeshes().size() == 3, "a rejected model adds nothing");
}

void testLoadErrors() {
    const std::filesystem::path missing = dataFolder / "no-such-model.glb";
    bool named = false;
    try {
        Parto::loadModel(missing);
    }
    catch (const std::runtime_error& error) {
        named = std::string{error.what()}.find("no-such-model.glb") != std::string::npos;
    }
    check(named, "loadModel throws for a missing file and names it");
}

void testHdrImages() {
    const std::filesystem::path file = scratchFolder / "tiny.hdr";
    {
        std::ofstream out{file, std::ios::binary};
        out << "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 2 +X 2\n";
        const std::uint8_t pixels[] = {128, 64, 32, 129, 128, 128, 128, 130, 0, 0, 0, 0, 128, 0, 0, 128};
        out.write(reinterpret_cast<const char*>(pixels), sizeof pixels);
    }
    const Parto::HdrImage image = Parto::loadHdrImage(file);
    check(image.width == 2 && image.height == 2 && image.pixels.size() == 12, "loadHdrImage reads the size");
    if (image.pixels.size() == 12) {
        check(near(image.pixels[0], 1.0f) && near(image.pixels[1], 0.5f) && near(image.pixels[2], 0.25f),
              "the first pixel is the top left one, decoded exactly");
        check(near(image.pixels[3], 2.0f) && near(image.pixels[9], 0.5f) && near(image.pixels[11], 0.0f),
              "the other pixels are decoded in order");
    }

    checkThrows<std::runtime_error>([] { Parto::loadHdrImage(scratchFolder / "no-such-sky.hdr"); }, "loadHdrImage throws for a missing file");
    {
        std::ofstream out{scratchFolder / "not-an-image.hdr"};
        out << "hello";
    }
    checkThrows<std::runtime_error>([] { Parto::loadHdrImage(scratchFolder / "not-an-image.hdr"); }, "loadHdrImage throws for a file it can't decode");
}

void testSaveImage() {
    const Parto::Image image{
        .width = 3,
        .height = 2,
        .pixels = {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120},
    };
    const std::filesystem::path file = scratchFolder / "new folder" / "inside" / "picture.png";
    Parto::saveImage(file, image);
    check(std::filesystem::exists(file), "saveImage creates missing folders and writes the file");

    int width = 0;
    int height = 0;
    int channels = 0;
    const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> read{
        stbi_load(file.string().c_str(), &width, &height, &channels, 4), &stbi_image_free};
    check(read && width == 3 && height == 2, "the PNG has the image's size");
    if (read && width == 3 && height == 2) {
        check(std::vector<std::uint8_t>(read.get(), read.get() + image.pixels.size()) == image.pixels,
              "the PNG has exactly the image's pixels, alpha included");
    }

    Parto::saveImage(scratchFolder / "UPPER.PNG", image);
    check(std::filesystem::exists(scratchFolder / "UPPER.PNG"), "saveImage accepts .PNG in capitals");
    checkThrows<std::invalid_argument>([&] { Parto::saveImage(scratchFolder / "picture.jpg", image); }, "saveImage rejects other formats");
    Parto::Image wrong = image;
    wrong.pixels.pop_back();
    checkThrows<std::invalid_argument>([&] { Parto::saveImage(scratchFolder / "wrong.png", wrong); }, "saveImage rejects the wrong number of bytes");
}

}

int main() {
    std::filesystem::remove_all(scratchFolder);
    std::filesystem::create_directories(scratchFolder);

    PartoTest::run("example models", testExampleModels);
    PartoTest::run("glTF conventions", testGltfConventions);
    PartoTest::run("addModel", testAddModel);
    PartoTest::run("load errors", testLoadErrors);
    PartoTest::run("hdr images", testHdrImages);
    PartoTest::run("saveImage", testSaveImage);

    std::filesystem::remove_all(scratchFolder);
    return PartoTest::finish();
}
