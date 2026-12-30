#include <parto/modelloader.h>

#include <assimp/GltfMaterial.h>
#include <assimp/Importer.hpp>
#include <assimp/material.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>


#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <cctype>
#include <climits>
#include <expected>
#include <fstream>
#include <map>
#include <memory>
#include <optional>

#include <stb_image.h>
#include <stb_image_write.h>

namespace Parto {

namespace {

float unitOr(float value, float fallback) {
    return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : fallback;
}

float notNegativeOr(float value, float fallback) {
    return std::isfinite(value) ? std::max(value, 0.0f) : fallback;
}

std::filesystem::path fromUtf8(const std::string& text) {
    return std::filesystem::path{std::u8string{text.begin(), text.end()}};
}

std::string percentDecoded(const std::string& text) {
    std::string result;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '%' && i + 2 < text.size() && std::isxdigit(static_cast<unsigned char>(text[i + 1]))
            && std::isxdigit(static_cast<unsigned char>(text[i + 2]))) {
            result += static_cast<char>(std::stoi(text.substr(i + 1, 2), nullptr, 16));
            i += 2;
        }
        else {
            result += text[i];
        }
    }
    return result;
}

std::optional<std::vector<std::uint8_t>> readFile(const std::filesystem::path& path) {
    std::error_code error;
    const std::uintmax_t size = std::filesystem::file_size(path, error);
    if (error) {
        return std::nullopt;
    }
    std::vector<std::uint8_t> bytes(size);
    std::ifstream file{path, std::ios::binary};
    if (!file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) {
        return std::nullopt;
    }
    return bytes;
}

std::expected<Image, std::string> decodeImage(const std::uint8_t* data, std::size_t size) {
    if (size > INT_MAX) {
        return std::unexpected{"it's over 2 GB"};
    }
    int width = 0;
    int height = 0;
    int channels = 0;
    const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels{
                                                                      stbi_load_from_memory(data, static_cast<int>(size), &width, &height, &channels, 4), &stbi_image_free};
    if (!pixels) {
        return std::unexpected{std::string{"can't decode it: "} + stbi_failure_reason()};
    }
    if (width > static_cast<int>(maxTextureSize) || height > static_cast<int>(maxTextureSize)) {
        return std::unexpected{"it's " + std::to_string(width) + " x " + std::to_string(height)
            + ", over maxTextureSize"};
    }

    Image image;
    image.width = static_cast<std::uint32_t>(width);
    image.height = static_cast<std::uint32_t>(height);
    image.pixels.assign(pixels.get(), pixels.get() + 4 * std::size_t{image.width} * image.height);
    return image;
}

class TextureReader {
public:
    TextureReader(const aiScene& scene, std::filesystem::path folder, Model& model)
        : scene{scene}, folder{std::move(folder)}, model{model} {}

    std::uint32_t get(const aiMaterial& material, aiTextureType type) {
        aiString path;
        unsigned int uvSet = 0;
        if (material.GetTexture(type, 0, &path, nullptr, &uvSet) != aiReturn_SUCCESS) {
            return noTexture;
        }
        const std::string name = path.C_Str();
        if (uvSet != 0) {
            model.warnings.push_back("texture " + name + ": read with the first uv set, not set "
                                     + std::to_string(uvSet) + " as the file asks");
        }

        const auto [entry, added] = indices.try_emplace(name, noTexture);
        if (added) {
            std::expected<Image, std::string> image = read(name);
            if (image) {
                model.textures.push_back(std::move(*image));
                entry->second = static_cast<std::uint32_t>(model.textures.size() - 1);
            }
            else {
                model.warnings.push_back("texture " + name + ": " + image.error() + ", so it's left out");
            }
        }
        return entry->second;
    }

private:
    std::expected<Image, std::string> read(const std::string& name) const {
        if (const aiTexture* embedded = scene.GetEmbeddedTexture(name.c_str())) {
            if (embedded->mHeight != 0) {
                return std::unexpected{"it's embedded as raw texels, which aren't read"};
            }
            return decodeImage(reinterpret_cast<const std::uint8_t*>(embedded->pcData), embedded->mWidth);
        }

        const std::string decoded = percentDecoded(name);
        for (const std::string& candidate : {name, decoded, decoded.substr(decoded.find_last_of("/\\") + 1)}) {
            if (const std::optional<std::vector<std::uint8_t>> bytes = readFile(folder / fromUtf8(candidate))) {
                return decodeImage(bytes->data(), bytes->size());
            }
        }
        return std::unexpected{"can't open it"};
    }

    const aiScene& scene;
    std::filesystem::path folder;
    Model& model;
    std::map<std::string, std::uint32_t> indices;
};

Material toMaterial(const aiMaterial& source, TextureReader& textures) {
    Material material;

    const bool hasBaseColorTexture = source.GetTextureCount(aiTextureType_BASE_COLOR) > 0;
    material.baseColorTexture = textures.get(source, hasBaseColorTexture ? aiTextureType_BASE_COLOR : aiTextureType_DIFFUSE);
    material.metallicTexture = textures.get(source, aiTextureType_METALNESS);
    material.roughnessTexture = textures.get(source, aiTextureType_DIFFUSE_ROUGHNESS);
    material.normalTexture = textures.get(source, aiTextureType_NORMALS);
    material.emissionTexture = textures.get(source, aiTextureType_EMISSIVE);

    aiColor4D color;
    if (source.Get(AI_MATKEY_BASE_COLOR, color) == aiReturn_SUCCESS
        || (material.baseColorTexture == noTexture && source.Get(AI_MATKEY_COLOR_DIFFUSE, color) == aiReturn_SUCCESS)) {
        material.baseColor = {unitOr(color.r, 0.8f), unitOr(color.g, 0.8f), unitOr(color.b, 0.8f)};
    }
    else if (material.baseColorTexture != noTexture) {
        material.baseColor = Vec3Constants::One;
    }

    float value = 0.0f;
    if (source.Get(AI_MATKEY_METALLIC_FACTOR, value) == aiReturn_SUCCESS) {
        material.metallic = unitOr(value, 0.0f);
    }
    else {
        material.metallic = material.metallicTexture != noTexture ? 1.0f : 0.0f;
    }

    if (source.Get(AI_MATKEY_ROUGHNESS_FACTOR, value) == aiReturn_SUCCESS) {
        material.roughness = unitOr(value, 1.0f);
    }
    else if (material.roughnessTexture != noTexture) {
        material.roughness = 1.0f;
    }
    else if (source.Get(AI_MATKEY_SHININESS, value) == aiReturn_SUCCESS && value > 0.0f) {
        material.roughness = unitOr(std::pow(2.0f / (value + 2.0f), 0.25f), 1.0f);
    }
    else {
        material.roughness = 1.0f;
    }

    if (source.Get(AI_MATKEY_GLTF_TEXTURE_SCALE(aiTextureType_NORMALS, 0), value) == aiReturn_SUCCESS && std::isfinite(value)) {
        material.normalScale = value;
    }

    aiColor3D emissive;
    if (source.Get(AI_MATKEY_COLOR_EMISSIVE, emissive) == aiReturn_SUCCESS) {
        material.emission = {notNegativeOr(emissive.r, 0.0f), notNegativeOr(emissive.g, 0.0f),
                             notNegativeOr(emissive.b, 0.0f)};
    }
    else if (material.emissionTexture != noTexture) {
        material.emission = Vec3Constants::One;
    }
    if (source.Get(AI_MATKEY_EMISSIVE_INTENSITY, value) == aiReturn_SUCCESS) {
        material.emission *= notNegativeOr(value, 1.0f);
    }

    return material;
}

void repairNormals(Mesh& mesh) {
    std::vector<bool> broken(mesh.normals.size());
    bool anyBroken = false;
    for (std::size_t i = 0; i < mesh.normals.size(); ++i) {
        broken[i] = !mesh.normals[i].isFinite() || mesh.normals[i].isZero();
        anyBroken = anyBroken || broken[i];
    }
    if (!anyBroken) {
        return;
    }

    for (std::size_t i = 0; i < mesh.normals.size(); ++i) {
        if (broken[i]) {
            mesh.normals[i] = {};
        }
    }
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const std::uint32_t corners[3] = {mesh.indices[i], mesh.indices[i + 1], mesh.indices[i + 2]};
        const Vec3 p0 = mesh.positions[corners[0]];
        const Vec3 face = cross(mesh.positions[corners[1]] - p0, mesh.positions[corners[2]] - p0);
        if (!face.isFinite()) {
            continue;
        }
        for (const std::uint32_t corner : corners) {
            if (broken[corner]) {
                mesh.normals[corner] += face;
            }
        }
    }
    for (std::size_t i = 0; i < mesh.normals.size(); ++i) {
        if (broken[i] && (!mesh.normals[i].isFinite() || mesh.normals[i].isZero())) {
            mesh.normals[i] = Vec3Constants::UnitY;
        }
    }
}

Mesh toMesh(const aiMesh& source, const std::string& file) {
    Mesh mesh;
    mesh.material = source.mMaterialIndex;

    mesh.positions.reserve(source.mNumVertices);
    for (unsigned int i = 0; i < source.mNumVertices; ++i) {
        const Vec3 position{source.mVertices[i].x, source.mVertices[i].y, source.mVertices[i].z};
        if (!position.isFinite()) {
            throw std::runtime_error{"loadModel: " + file + " has a vertex position that isn't a number."};
        }
        mesh.positions.push_back(position);
    }

    if (source.HasNormals()) {
        mesh.normals.reserve(source.mNumVertices);
        for (unsigned int i = 0; i < source.mNumVertices; ++i) {
            mesh.normals.push_back({source.mNormals[i].x, source.mNormals[i].y, source.mNormals[i].z});
        }
    }

    if (source.HasTextureCoords(0)) {
        mesh.uvs.reserve(source.mNumVertices);
        for (unsigned int i = 0; i < source.mNumVertices; ++i) {
            const Vec2 uv{source.mTextureCoords[0][i].x, source.mTextureCoords[0][i].y};
            mesh.uvs.push_back(uv.isFinite() ? uv : Vec2{});
        }
    }

    mesh.indices.reserve(3 * static_cast<std::size_t>(source.mNumFaces));
    for (unsigned int i = 0; i < source.mNumFaces; ++i) {
        const aiFace& face = source.mFaces[i];
        if (face.mNumIndices == 3) {
            mesh.indices.insert(mesh.indices.end(), face.mIndices, face.mIndices + 3);
        }
    }

    repairNormals(mesh);
    return mesh;
}

}

Model loadModel(const std::filesystem::path& path) {
    const std::u8string utf8 = path.u8string();
    const std::string file{utf8.begin(), utf8.end()};

    Assimp::Importer importer;
    importer.SetPropertyInteger(AI_CONFIG_PP_SBP_REMOVE, aiPrimitiveType_POINT | aiPrimitiveType_LINE);
    const aiScene* scene = importer.ReadFile(file,
                                             aiProcess_Triangulate
                                                 | aiProcess_SortByPType
                                                 | aiProcess_PreTransformVertices
                                                 | aiProcess_JoinIdenticalVertices
                                                 | aiProcess_RemoveRedundantMaterials
                                                 | aiProcess_ValidateDataStructure);
    if (!scene) {
        throw std::runtime_error{"loadModel: can't read " + file + ": " + importer.GetErrorString()};
    }

    Model model;
    TextureReader textures{*scene, path.parent_path(), model};
    model.materials.reserve(scene->mNumMaterials);
    for (unsigned int i = 0; i < scene->mNumMaterials; ++i) {
        model.materials.push_back(toMaterial(*scene->mMaterials[i], textures));
    }
    for (unsigned int i = 0; i < scene->mNumMeshes; ++i) {
        Mesh mesh = toMesh(*scene->mMeshes[i], file);
        if (!mesh.indices.empty()) {
            model.meshes.push_back(std::move(mesh));
        }
    }
    if (model.meshes.empty()) {
        throw std::runtime_error{"loadModel: " + file + " has no triangles."};
    }
    return model;
}

Object addModel(Scene& scene, Model model) {
    const auto isTexture = [&](std::uint32_t texture) {
        return texture == noTexture || texture < model.textures.size();
    };
    for (const Material& material : model.materials) {
        if (!isTexture(material.baseColorTexture) || !isTexture(material.metallicTexture)
            || !isTexture(material.roughnessTexture) || !isTexture(material.normalTexture)
            || !isTexture(material.emissionTexture)) {
            throw std::invalid_argument{"addModel: a material's textures must be noTexture or indices into model.textures."};
        }
    }
    for (const Mesh& mesh : model.meshes) {
        if (mesh.material >= model.materials.size()) {
            throw std::invalid_argument{"addModel: a mesh's material must be an index into model.materials."};
        }
    }
    if (model.textures.size() > maxTextureCount - scene.getTextures().size()) {
        throw std::invalid_argument{"addModel: the scene has no room for the model's textures."};
    }

    std::vector<std::uint32_t> sceneTextures;
    sceneTextures.reserve(model.textures.size());
    for (Image& image : model.textures) {
        sceneTextures.push_back(scene.addTexture(std::move(image)));
    }
    const auto toScene = [&](std::uint32_t texture) {
        return texture == noTexture ? noTexture : sceneTextures[texture];
    };

    std::vector<std::uint32_t> sceneMaterials;
    sceneMaterials.reserve(model.materials.size());
    for (Material& material : model.materials) {
        material.baseColorTexture = toScene(material.baseColorTexture);
        material.metallicTexture = toScene(material.metallicTexture);
        material.roughnessTexture = toScene(material.roughnessTexture);
        material.normalTexture = toScene(material.normalTexture);
        material.emissionTexture = toScene(material.emissionTexture);
        sceneMaterials.push_back(scene.addMaterial(material));
    }
    Object object;
    object.meshes.reserve(model.meshes.size());
    for (Mesh& mesh : model.meshes) {
        mesh.material = sceneMaterials[mesh.material];
        object.meshes.push_back(scene.addMesh(std::move(mesh)));
    }
    return object;
}

HdrImage loadHdrImage(const std::filesystem::path& path) {
    const std::u8string utf8 = path.u8string();
    const std::string file{utf8.begin(), utf8.end()};

    const std::optional<std::vector<std::uint8_t>> bytes = readFile(path);
    if (!bytes) {
        throw std::runtime_error{"loadHdrImage: can't read " + file + "."};
    }
    if (bytes->size() > INT_MAX) {
        throw std::runtime_error{"loadHdrImage: " + file + " is over 2 GB."};
    }
    int width = 0;
    int height = 0;
    int channels = 0;
    const std::unique_ptr<float, decltype(&stbi_image_free)> pixels{
                                                                    stbi_loadf_from_memory(bytes->data(), static_cast<int>(bytes->size()), &width, &height, &channels, 3),
                                                                    &stbi_image_free};
    if (!pixels) {
        throw std::runtime_error{"loadHdrImage: can't decode " + file + ": " + stbi_failure_reason()};
    }

    HdrImage image;
    image.width = static_cast<std::uint32_t>(width);
    image.height = static_cast<std::uint32_t>(height);
    image.pixels.assign(pixels.get(), pixels.get() + 3 * std::size_t{image.width} * image.height);
    return image;
}

void saveImage(const std::filesystem::path& path, const Image& image) {
    const std::u8string utf8 = path.u8string();
    const std::string file{utf8.begin(), utf8.end()};

    std::string extension = path.extension().string();
    std::ranges::transform(extension, extension.begin(), [](unsigned char c) { return std::tolower(c); });
    if (extension != ".png") {
        throw std::invalid_argument{"saveImage: only .png files can be written, not " + file + "."};
    }
    if (image.width < 1 || image.height < 1 || image.width > INT_MAX / 4 || image.height > INT_MAX
        || image.pixels.size() != 4 * std::size_t{image.width} * image.height) {
        throw std::invalid_argument{"saveImage: the image must be at least 1 x 1, with 4 bytes (RGBA) per pixel."};
    }

    std::vector<std::uint8_t> png;
    const auto append = [](void* context, void* data, int size) {
        auto& out = *static_cast<std::vector<std::uint8_t>*>(context);
        const auto* bytes = static_cast<const std::uint8_t*>(data);
        out.insert(out.end(), bytes, bytes + size);
    };
    const int width = static_cast<int>(image.width);
    const int height = static_cast<int>(image.height);
    if (!stbi_write_png_to_func(append, &png, width, height, 4, image.pixels.data(), 4 * width)) {
        throw std::runtime_error{"saveImage: can't encode " + file + "."};
    }

    if (path.has_parent_path()) {
        std::error_code error;
        std::filesystem::create_directories(path.parent_path(), error);
        if (error) {
            throw std::runtime_error{"saveImage: can't create the folder for " + file + ": " + error.message() + "."};
        }
    }

    std::ofstream out{path, std::ios::binary};
    out.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    out.close();
    if (!out) {
        throw std::runtime_error{"saveImage: can't write " + file + "."};
    }
}

}
