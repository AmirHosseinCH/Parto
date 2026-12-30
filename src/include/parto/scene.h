#pragma once

#include <parto/export.h>
#include <parto/camera.h>
#include <parto/material.h>
#include <parto/mesh.h>
#include <parto/object.h>
#include <parto/sphere.h>
#include <parto/image.h>
#include <parto/light.h>

#include <cstdint>
#include <span>
#include <vector>

namespace Parto {

inline constexpr std::uint32_t maxTextureCount = 2048;
inline constexpr std::uint32_t maxTextureSize = 16384;

class PARTO_EXPORT Scene {
public:
    Scene();

    void setCamera(const Camera& newCamera);
    const Camera& getCamera() const;

    std::uint32_t addTexture(Image image);
    std::span<const Image> getTextures() const;

    std::uint32_t addMaterial(const Material& material);
    std::span<const Material> getMaterials() const;

    void addSphere(const Sphere& sphere);
    std::span<const Sphere> getSpheres() const;

    [[nodiscard]] std::uint32_t addMesh(Mesh mesh);
    std::span<const Mesh> getMeshes() const;

    std::uint32_t addObject(Object object);
    void setObjectTransform(std::uint32_t index, const Transform& transform);
    std::span<const Object> getObjects() const;

    std::uint32_t addLight(const Light& light);
    void setLight(std::uint32_t index, const Light& light);
    std::span<const Light> getLights() const;

    void setSkyIntensity(float intensity);
    float getSkyIntensity() const;

    void setEnvironment(HdrImage image);
    void clearEnvironment();
    const HdrImage& getEnvironment() const;

    std::uint64_t getCameraVersion() const;
    std::uint64_t getContentVersion() const;
    std::uint64_t getLightVersion() const;
    std::uint64_t getEnvironmentVersion() const;
    std::uint64_t getObjectVersion() const;

private:
    Camera camera;
    std::vector<Image> textures;
    std::vector<Material> materials;
    std::vector<Sphere> spheres;
    std::vector<Mesh> meshes;
    std::vector<Object> objects;
    std::vector<Light> lights;
    float skyIntensity{1.0f};
    HdrImage environment;
    std::uint64_t cameraVersion;
    std::uint64_t contentVersion;
    std::uint64_t lightVersion;
    std::uint64_t environmentVersion;
    std::uint64_t objectVersion;
};

}
