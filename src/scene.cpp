#include <parto/scene.h>

#include <string>
#include <atomic>
#include <cmath>
#include <stdexcept>
#include <utility>
#include <algorithm>

namespace Parto {

namespace {

std::atomic<std::uint64_t> lastVersion{0};

std::uint64_t nextVersion() {
    return ++lastVersion;
}

bool isBetween0And1(float value) {
    return value >= 0.0f && value <= 1.0f;
}

bool isFiniteAndNotNegative(float value) {
    return value >= 0.0f && std::isfinite(value);
}

bool isTextureIndex(std::uint32_t index, std::size_t textureCount) {
    return index == noTexture || index < textureCount;
}

void checkTransform(const Transform& transform, const char* where) {
    if (!transform.position.isFinite() || !transform.rotation.isFinite()) {
        throw std::invalid_argument{std::string{where} + ": transform.position and transform.rotation must be finite."};
    }
    const Vec3& scale = transform.scale;
    if (!scale.isFinite() || scale.x == 0.0f || scale.y == 0.0f || scale.z == 0.0f) {
        throw std::invalid_argument{std::string{where} + ": transform.scale must be finite and not 0 on any axis."};
    }
}

void checkMaterial(const Material& material, std::size_t textureCount, const char* where) {
    const Vec3& color = material.baseColor;

    if (!isBetween0And1(color.x) || !isBetween0And1(color.y) || !isBetween0And1(color.z)) {
        throw std::invalid_argument{std::string{where} + ": material.baseColor must be between 0 and 1."};
    }
    if (!isBetween0And1(material.metallic)) {
        throw std::invalid_argument{std::string{where} + ": material.metallic must be between 0 and 1."};
    }
    if (!isBetween0And1(material.roughness)) {
        throw std::invalid_argument{std::string{where} + ": material.roughness must be between 0 and 1."};
    }

    const Vec3& emission = material.emission;
    if (!isFiniteAndNotNegative(emission.x) || !isFiniteAndNotNegative(emission.y)
        || !isFiniteAndNotNegative(emission.z)) {
        throw std::invalid_argument{std::string{where} + ": material.emission must be finite and not negative."};
    }

    if (!isTextureIndex(material.baseColorTexture, textureCount) || !isTextureIndex(material.metallicTexture, textureCount)
        || !isTextureIndex(material.roughnessTexture, textureCount) || !isTextureIndex(material.normalTexture, textureCount)
        || !isTextureIndex(material.emissionTexture, textureCount)) {
        throw std::invalid_argument{std::string{where} + ": a material's textures must be noTexture or indices returned by addTexture."};
    }
    if (!std::isfinite(material.normalScale)) {
        throw std::invalid_argument{std::string{where} + ": material.normalScale must be finite."};
    }
}

bool isLightType(LightType type) {
    switch (type) {
    case LightType::Directional:
    case LightType::Point:
    case LightType::Spot:
        return true;
    }
    return false;
}

void checkLight(const Light& light, const char* where) {
    if (!isLightType(light.type)) {
        throw std::invalid_argument{std::string{where} + ": light.type must be one of LightType's values."};
    }
    if (!isFiniteAndNotNegative(light.color.x) || !isFiniteAndNotNegative(light.color.y)
        || !isFiniteAndNotNegative(light.color.z) || !isFiniteAndNotNegative(light.intensity)) {
        throw std::invalid_argument{std::string{where}
                                    + ": light.color and light.intensity must be finite and not negative."};
    }
    if (!light.position.isFinite()) {
        throw std::invalid_argument{std::string{where} + ": light.position must be finite."};
    }
    if (!light.direction.isFinite() || light.direction.isZero()) {
        throw std::invalid_argument{std::string{where} + ": light.direction must be finite and not zero."};
    }
    const bool coneOk = light.innerConeAngle >= 0.0f && light.innerConeAngle < light.outerConeAngle
                        && light.outerConeAngle <= 90.0f;
    if (light.type == LightType::Spot && !coneOk) {
        throw std::invalid_argument{std::string{where}
                                    + ": a spot light needs 0 <= innerConeAngle < outerConeAngle <= 90."};
    }
}

}

Scene::Scene() : cameraVersion{nextVersion()}, contentVersion{nextVersion()},
    lightVersion{nextVersion()}, environmentVersion{nextVersion()}, objectVersion{nextVersion()} {}

void Scene::setCamera(const Camera& newCamera) {
    if (!newCamera.position.isFinite() || !newCamera.lookAt.isFinite() || !newCamera.up.isFinite()) {
        throw std::invalid_argument{"Scene::setCamera: position, lookAt and up must be finite."};
    }

    const Vec3 forward = newCamera.lookAt - newCamera.position;
    if (forward.isZero()) {
        throw std::invalid_argument{"Scene::setCamera: lookAt must differ from position."};
    }
    if (cross(forward, newCamera.up).isZero()) {
        throw std::invalid_argument{"Scene::setCamera: up must not be zero or parallel to the view direction."};
    }
    if (!(newCamera.verticalFov > 0.0f && newCamera.verticalFov < 180.0f)) {
        throw std::invalid_argument{"Scene::setCamera: verticalFov must be between 0 and 180 degrees."};
    }

    camera = newCamera;
    cameraVersion = nextVersion();
}

const Camera& Scene::getCamera() const {
    return camera;
}

std::uint32_t Scene::addTexture(Image image) {
    if (image.width < 1 || image.height < 1 || image.width > maxTextureSize || image.height > maxTextureSize) {
        throw std::invalid_argument{"Scene::addTexture: width and height must be between 1 and maxTextureSize."};
    }
    if (image.pixels.size() != 4 * std::size_t{image.width} * image.height) {
        throw std::invalid_argument{"Scene::addTexture: pixels must hold 4 bytes for each pixel."};
    }
    if (textures.size() >= maxTextureCount) {
        throw std::invalid_argument{"Scene::addTexture: the scene already has maxTextureCount textures."};
    }

    textures.push_back(std::move(image));
    contentVersion = nextVersion();
    return static_cast<std::uint32_t>(textures.size() - 1);
}

std::span<const Image> Scene::getTextures() const {
    return textures;
}

std::uint32_t Scene::addMaterial(const Material& material) {
    checkMaterial(material, textures.size(), "Scene::addMaterial");

    materials.push_back(material);
    contentVersion = nextVersion();
    return static_cast<std::uint32_t>(materials.size() - 1);
}

std::span<const Material> Scene::getMaterials() const {
    return materials;
}

void Scene::addSphere(const Sphere& sphere) {
    if (!sphere.center.isFinite()) {
        throw std::invalid_argument{"Scene::addSphere: center must be finite."};
    }
    if (!(sphere.radius > 0.0f && std::isfinite(sphere.radius))) {
        throw std::invalid_argument{"Scene::addSphere: radius must be finite and above 0."};
    }
    if (sphere.material >= materials.size()) {
        throw std::invalid_argument{"Scene::addSphere: material must be an index returned by addMaterial."};
    }

    spheres.push_back(sphere);
    contentVersion = nextVersion();
}

std::span<const Sphere> Scene::getSpheres() const {
    return spheres;
}

std::uint32_t Scene::addMesh(Mesh mesh) {
    if (mesh.indices.size() % 3 != 0) {
        throw std::invalid_argument{"Scene::addMesh: indices must hold three per triangle."};
    }
    if (!mesh.normals.empty() && mesh.normals.size() != mesh.positions.size()) {
        throw std::invalid_argument{"Scene::addMesh: normals must be empty or one per position."};
    }
    if (!mesh.uvs.empty() && mesh.uvs.size() != mesh.positions.size()) {
        throw std::invalid_argument{"Scene::addMesh: uvs must be empty or one per position."};
    }

    for (const Vec3& position : mesh.positions) {
        if (!position.isFinite()) {
            throw std::invalid_argument{"Scene::addMesh: positions must be finite."};
        }
    }
    for (const Vec3& normal : mesh.normals) {
        if (!normal.isFinite() || normal.isZero()) {
            throw std::invalid_argument{"Scene::addMesh: normals must be finite and not zero."};
        }
    }
    for (const Vec2& uv : mesh.uvs) {
        if (!uv.isFinite()) {
            throw std::invalid_argument{"Scene::addMesh: uvs must be finite."};
        }
    }
    for (const std::uint32_t index : mesh.indices) {
        if (index >= mesh.positions.size()) {
            throw std::invalid_argument{"Scene::addMesh: every index must be less than the number of positions."};
        }
    }
    if (mesh.material >= materials.size()) {
        throw std::invalid_argument{"Scene::addMesh: material must be an index returned by addMaterial."};
    }

    meshes.push_back(std::move(mesh));
    contentVersion = nextVersion();
    return static_cast<std::uint32_t>(meshes.size() - 1);
}

std::span<const Mesh> Scene::getMeshes() const {
    return meshes;
}

std::uint32_t Scene::addObject(Object object) {
    for (const std::uint32_t mesh : object.meshes) {
        if (mesh >= meshes.size()) {
            throw std::invalid_argument{"Scene::addObject: every mesh must be an index returned by addMesh."};
        }
    }
    checkTransform(object.transform, "Scene::addObject");

    objects.push_back(std::move(object));
    objectVersion = nextVersion();
    return static_cast<std::uint32_t>(objects.size() - 1);
}

void Scene::setObjectTransform(std::uint32_t index, const Transform& transform) {
    if (index >= objects.size()) {
        throw std::invalid_argument{"Scene::setObjectTransform: index must be one returned by addObject."};
    }
    checkTransform(transform, "Scene::setObjectTransform");

    objects[index].transform = transform;
    objectVersion = nextVersion();
}

std::span<const Object> Scene::getObjects() const {
    return objects;
}

std::uint32_t Scene::addLight(const Light& light) {
    checkLight(light, "Scene::addLight");

    lights.push_back(light);
    lightVersion = nextVersion();
    return static_cast<std::uint32_t>(lights.size() - 1);
}

void Scene::setLight(std::uint32_t index, const Light& light) {
    if (index >= lights.size()) {
        throw std::invalid_argument{"Scene::setLight: index must be one returned by addLight."};
    }
    checkLight(light, "Scene::setLight");

    lights[index] = light;
    lightVersion = nextVersion();
}

std::span<const Light> Scene::getLights() const {
    return lights;
}

void Scene::setSkyIntensity(float intensity) {
    if (!isFiniteAndNotNegative(intensity)) {
        throw std::invalid_argument{"Scene::setSkyIntensity: intensity must be finite and not negative."};
    }

    skyIntensity = intensity;
    lightVersion = nextVersion();
}

float Scene::getSkyIntensity() const {
    return skyIntensity;
}

void Scene::setEnvironment(HdrImage image) {
    if (image.width < 1 || image.height < 1 || image.width > maxTextureSize || image.height > maxTextureSize) {
        throw std::invalid_argument{"Scene::setEnvironment: width and height must be between 1 and maxTextureSize."};
    }
    if (image.pixels.size() != 3 * std::size_t{image.width} * image.height) {
        throw std::invalid_argument{"Scene::setEnvironment: pixels must hold 3 floats for each pixel."};
    }
    if (!std::ranges::all_of(image.pixels, isFiniteAndNotNegative)) {
        throw std::invalid_argument{"Scene::setEnvironment: pixels must be finite and not negative."};
    }

    environment = std::move(image);
    environmentVersion = nextVersion();
}

void Scene::clearEnvironment() {
    environment = {};
    environmentVersion = nextVersion();
}

const HdrImage& Scene::getEnvironment() const {
    return environment;
}

std::uint64_t Scene::getCameraVersion() const {
    return cameraVersion;
}

std::uint64_t Scene::getContentVersion() const {
    return contentVersion;
}

std::uint64_t Scene::getLightVersion() const {
    return lightVersion;
}

std::uint64_t Scene::getEnvironmentVersion() const {
    return environmentVersion;
}

std::uint64_t Scene::getObjectVersion() const {
    return objectVersion;
}

}
