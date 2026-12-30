#include <parto/renderengine.h>
#include <parto/scene.h>

#include "bvh.h"
#include "gl/objects.h"
#include "gl/program.h"

#include <embedded_shaders.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <limits>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
#include <numbers>
#include <cstddef>
#include <span>

#include <glad/glad.h>


namespace Parto {

namespace {

thread_local GLFunctionLoader activeLoader = nullptr;

void* loadWithActiveLoader(const char* name) {
    return reinterpret_cast<void*>(activeLoader(name));
}

void requireCurrentContext() {
    if (!glGetString(GL_VERSION)) {
        throw std::runtime_error{"RenderEngine: no OpenGL context is current on this thread."};
    }

    GLint major{}, minor{};
    glGetIntegerv(GL_MAJOR_VERSION, &major);
    glGetIntegerv(GL_MINOR_VERSION, &minor);

    if (major < 4 || (major == 4 && minor < 6)) {
        const auto* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));

        throw std::runtime_error{"RenderEngine: OpenGL 4.6 is required. Detected version: " + std::string{version}};
    }
}

std::once_flag gladLoaded;

void loadGlad(GLFunctionLoader loader) {
    activeLoader = loader;
    const bool loaded = gladLoadGLLoader(loadWithActiveLoader) != 0;
    activeLoader = nullptr;
    if (!loaded) {
        throw std::runtime_error{"RenderEngine: unable to load OpenGL functions. Is an OpenGL context current on this thread?"};
    }

    requireCurrentContext();
}

constexpr int localSize = 8;
constexpr std::size_t maxQueuedSamples = 2;
constexpr GLuint imageBinding = 0;
constexpr GLuint accumulationBinding = 1;
constexpr GLuint cameraBinding = 0;
constexpr GLuint sphereBinding = 0;
constexpr GLint sphereCountLocation = 0;
constexpr GLint sampleIndexLocation = 1;
constexpr GLint maxDepthLocation = 2;
constexpr GLuint materialBinding = 1;
constexpr GLuint triangleBinding = 2;
constexpr GLuint triangleShadingBinding = 3;
constexpr GLint instanceCountLocation = 3;
constexpr GLuint bvhBinding = 4;
constexpr GLuint triangleUvBinding = 5;
constexpr GLuint colorTextureUnit = 0;
constexpr GLuint dataTextureUnit = 1;
constexpr GLint scaleLocation = 0;
constexpr GLint toneMappingLocation = 1;
constexpr GLuint lightBinding = 6;
constexpr GLint lightCountLocation = 4;
constexpr GLint skyIntensityLocation = 5;
constexpr GLuint emitterBinding = 7;
constexpr GLint emitterCountLocation = 6;
constexpr GLint emitterPowerLocation = 7;
constexpr GLuint environmentTextureUnit = 2;
constexpr GLuint environmentRowBinding = 8;
constexpr GLuint environmentTexelBinding = 9;
constexpr GLint environmentSizeLocation = 8;
constexpr GLint fireflyClampLocation = 9;
constexpr GLuint instanceBinding = 10;
constexpr GLuint topBvhBinding = 11;

GLuint groupCount(int pixels) {
    return static_cast<GLuint>((pixels + localSize - 1) / localSize);
}

bool isToneMapping(ToneMapping toneMapping) {
    switch (toneMapping) {
    case ToneMapping::None:
    case ToneMapping::Agx:
    case ToneMapping::PbrNeutral:
        return true;
    }
    return false;
}

struct CameraUBO {
    Vec3 center;
    float pad0{};

    Vec3 pixel00;
    float pad1{};

    Vec3 pixelDeltaU;
    float pad2{};

    Vec3 pixelDeltaV;
    float pad3{};
};

static_assert(sizeof(CameraUBO) == 64);

template <typename T>
std::vector<T> reordered(const std::vector<T>& items, std::span<const std::uint32_t> order) {
    std::vector<T> result;
    result.reserve(order.size());
    for (const std::uint32_t i : order) {
        result.push_back(items[i]);
    }
    return result;
}

struct MaterialSSBO {
    Vec3 baseColor;
    float metallic;
    float roughness;
    std::uint32_t baseColorTexture;
    std::uint32_t metallicTexture;
    std::uint32_t roughnessTexture;
    std::uint32_t normalTexture;
    float normalScale;
    std::uint32_t emissionTexture;
    float pad0{};
    Vec3 emission;
    float pad1{};
};

static_assert(sizeof(MaterialSSBO) == 64);

struct LightSSBO {
    Vec3 position;
    std::uint32_t type;
    Vec3 direction;
    float spotScale;
    Vec3 intensity;
    float spotOffset;
};

static_assert(sizeof(LightSSBO) == 48);

LightSSBO lightSSBO(const Light& light) {
    const float cosInner = std::cos(radians(light.innerConeAngle));
    const float cosOuter = std::cos(radians(light.outerConeAngle));
    const float spotScale = 1.0f / std::max(cosInner - cosOuter, 1e-4f);
    return {
        .position = light.position,
        .type = static_cast<std::uint32_t>(light.type),
        .direction = light.direction.normalized(),
        .spotScale = spotScale,
        .intensity = light.color * light.intensity,
        .spotOffset = -cosOuter * spotScale,
    };
}

struct SphereSSBO {
    Vec3 center;
    float radius;
    std::uint32_t material;
    std::uint32_t pad[3]{};
};

static_assert(sizeof(SphereSSBO) == 32);

struct TriangleSSBO {
    Vec3 v0;
    float pad0{};
    Vec3 edge1;
    float pad1{};
    Vec3 edge2;
    float pad2{};
};

static_assert(sizeof(TriangleSSBO) == 48);

struct TriangleShadingSSBO {
    Vec3 n0;
    std::uint32_t material;
    Vec3 n1;
    float pad1{};
    Vec3 n2;
    float pad2{};
};

static_assert(sizeof(TriangleShadingSSBO) == 48);
static_assert(offsetof(TriangleShadingSSBO, n1) == 16);
static_assert(offsetof(TriangleShadingSSBO, n2) == 32);

struct TriangleUvSSBO {
    Vec2 uv0;
    Vec2 uv1;
    Vec2 uv2;
};

static_assert(sizeof(TriangleUvSSBO) == 24);

constexpr std::uint32_t sphereEmitter = 0x80000000u;

struct EmitterSSBO {
    std::uint32_t primitive;
    std::uint32_t instance;
    float cdf;
};

static_assert(sizeof(EmitterSSBO) == 12);

float luminance(const Vec3& color) {
    return 0.2126f * color.x + 0.7152f * color.y + 0.0722f * color.z;
}

struct Emitters {
    std::vector<EmitterSSBO> list;
    float totalPower = 0.0f;
};

class EmitterList {
public:
    void add(std::uint32_t primitive, std::uint32_t instance, double power) {
        if (power > 0.0) {
            total += power;
            emitters.list.push_back({.primitive = primitive, .instance = instance, .cdf = 0.0f});
            runningPower.push_back(total);
        }
    }

    Emitters finish() {
        for (std::size_t i = 0; i < emitters.list.size(); ++i) {
            emitters.list[i].cdf = static_cast<float>(runningPower[i] / total);
        }
        if (!emitters.list.empty()) {
            emitters.list.back().cdf = 1.0f;
        }
        emitters.totalPower = static_cast<float>(total);
        return std::move(emitters);
    }

private:
    Emitters emitters;
    std::vector<double> runningPower;
    double total = 0.0;
};

struct Matrix3 {
    std::array<Vec3, 3> rows;

    Vec3 operator*(const Vec3& v) const {
        return {dot(rows[0], v), dot(rows[1], v), dot(rows[2], v)};
    }

    Vec3 column(std::size_t i) const {
        return {rows[0][i], rows[1][i], rows[2][i]};
    }
};

Matrix3 operator*(const Matrix3& a, const Matrix3& b) {
    Matrix3 product;
    for (std::size_t row = 0; row < 3; ++row) {
        for (std::size_t column = 0; column < 3; ++column) {
            product.rows[row][column] = dot(a.rows[row], b.column(column));
        }
    }
    return product;
}

Matrix3 rotation(const Vec3& degrees) {
    const float cx = std::cos(radians(degrees.x));
    const float sx = std::sin(radians(degrees.x));
    const float cy = std::cos(radians(degrees.y));
    const float sy = std::sin(radians(degrees.y));
    const float cz = std::cos(radians(degrees.z));
    const float sz = std::sin(radians(degrees.z));
    const Matrix3 aroundX{{Vec3{1, 0, 0}, Vec3{0, cx, -sx}, Vec3{0, sx, cx}}};
    const Matrix3 aroundY{{Vec3{cy, 0, sy}, Vec3{0, 1, 0}, Vec3{-sy, 0, cy}}};
    const Matrix3 aroundZ{{Vec3{cz, -sz, 0}, Vec3{sz, cz, 0}, Vec3{0, 0, 1}}};
    return aroundZ * aroundY * aroundX;
}

struct Affine {
    Matrix3 linear;
    Vec3 translation;

    Vec3 point(const Vec3& p) const {
        return linear * p + translation;
    }
};

Affine objectToWorld(const Transform& transform) {
    Matrix3 linear = rotation(transform.rotation);
    for (Vec3& row : linear.rows) {
        row = row * transform.scale;
    }
    return {.linear = linear, .translation = transform.position};
}

Affine worldToObject(const Transform& transform) {
    const Matrix3 turn = rotation(transform.rotation);
    Matrix3 linear;
    for (std::size_t row = 0; row < 3; ++row) {
        linear.rows[row] = turn.column(row) / transform.scale[row];
    }
    return {.linear = linear, .translation = -(linear * transform.position)};
}

Bounds transformed(const Bounds& bounds, const Affine& affine) {
    Bounds result;
    for (int corner = 0; corner < 8; ++corner) {
        result.grow(affine.point({
            corner & 1 ? bounds.max.x : bounds.min.x,
            corner & 2 ? bounds.max.y : bounds.min.y,
            corner & 4 ? bounds.max.z : bounds.min.z,
        }));
    }
    return result;
}

struct AffineSSBO {
    Vec3 row0;
    float translation0;
    Vec3 row1;
    float translation1;
    Vec3 row2;
    float translation2;
};

static_assert(sizeof(AffineSSBO) == 48);

AffineSSBO affineSSBO(const Affine& affine) {
    return {
        .row0 = affine.linear.rows[0],
        .translation0 = affine.translation.x,
        .row1 = affine.linear.rows[1],
        .translation1 = affine.translation.y,
        .row2 = affine.linear.rows[2],
        .translation2 = affine.translation.z,
    };
}

struct InstanceSSBO {
    AffineSSBO worldToObject;
    AffineSSBO objectToWorld;
    std::uint32_t root;
    std::uint32_t pad[3]{};
};

static_assert(sizeof(InstanceSSBO) == 112);

struct MeshBvh {
    std::uint32_t root = 0;
    std::uint32_t firstTriangle = 0;
    std::uint32_t triangleCount = 0;
    Bounds bounds{};
    float emission = 0.0f;
    std::vector<TriangleSSBO> emittingTriangles{};
};

struct EnvironmentTexelSSBO {
    float cdf;
    float pdf;
};

static_assert(sizeof(EnvironmentTexelSSBO) == 8);

struct EnvironmentSampling {
    std::vector<float> rowCdf;
    std::vector<EnvironmentTexelSSBO> texels;
};

EnvironmentSampling environmentSampling(const HdrImage& image) {
    const std::size_t width = image.width;
    const std::size_t height = image.height;

    std::vector<float> texelLuminance(width * height);
    for (std::size_t i = 0; i < texelLuminance.size(); ++i) {
        texelLuminance[i] = luminance({image.pixels[3 * i], image.pixels[3 * i + 1], image.pixels[3 * i + 2]});
    }

    std::vector<double> weight(width * height);
    for (std::size_t y = 0; y < height; ++y) {
        const std::size_t top = y > 0 ? y - 1 : y;
        const std::size_t bottom = std::min(y + 1, height - 1);
        for (std::size_t x = 0; x < width; ++x) {
            const std::size_t left = (x + width - 1) % width;
            const std::size_t right = (x + 1) % width;
            float brightest = 0.0f;
            for (std::size_t row = top; row <= bottom; ++row) {
                for (const std::size_t column : {left, x, right}) {
                    brightest = std::max(brightest, texelLuminance[row * width + column]);
                }
            }
            weight[y * width + x] = brightest;
        }
    }
    if (std::ranges::max(weight) <= 0.0) {
        std::ranges::fill(weight, 1.0);
    }

    const auto texelSolidAngle = [&](std::size_t y) {
        const double pi = std::numbers::pi;
        return 2.0 * pi / static_cast<double>(width)
               * (std::cos(pi * static_cast<double>(y) / static_cast<double>(height))
                  - std::cos(pi * static_cast<double>(y + 1) / static_cast<double>(height)));
    };
    std::vector<double> rowWeight(height, 0.0);
    double total = 0.0;
    for (std::size_t y = 0; y < height; ++y) {
        for (std::size_t x = 0; x < width; ++x) {
            rowWeight[y] += weight[y * width + x];
        }
        total += rowWeight[y] * texelSolidAngle(y);
    }

    EnvironmentSampling sampling;
    sampling.rowCdf.resize(height);
    sampling.texels.resize(width * height);
    double rowsSoFar = 0.0;
    for (std::size_t y = 0; y < height; ++y) {
        double columnsSoFar = 0.0;
        for (std::size_t x = 0; x < width; ++x) {
            const std::size_t i = y * width + x;
            columnsSoFar += weight[i];
            const double cdf = rowWeight[y] > 0.0 ? columnsSoFar / rowWeight[y] : 0.0;
            sampling.texels[i] = {.cdf = static_cast<float>(cdf), .pdf = static_cast<float>(weight[i] / total)};
        }
        sampling.texels[y * width + width - 1].cdf = 1.0f;
        rowsSoFar += rowWeight[y] * texelSolidAngle(y);
        sampling.rowCdf[y] = static_cast<float>(rowsSoFar / total);
    }
    sampling.rowCdf.back() = 1.0f;
    return sampling;
}

class StorageBuffer {
public:
    template <typename T>
    void upload(const std::vector<T>& data) {
        const auto bytes = static_cast<GLsizeiptr>(data.size() * sizeof(T));
        if (bytes > capacity) {
            capacity = std::max(bytes, 2 * capacity);
            buffer = createBuffer(capacity, GL_DYNAMIC_STORAGE_BIT);
        }
        if (bytes > 0) {
            glNamedBufferSubData(buffer.id(), 0, bytes, data.data());
        }
    }

    void bind(GLuint binding) const {
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, binding, buffer.id());
    }

private:
    GLsizeiptr capacity = 256;
    Buffer buffer = createBuffer(capacity, GL_DYNAMIC_STORAGE_BIT);
};

void packTriangles(const Mesh& mesh, std::vector<TriangleSSBO>& triangles,
                   std::vector<TriangleShadingSSBO>& shading, std::vector<TriangleUvSSBO>& uvs) {
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const std::uint32_t i0 = mesh.indices[i];
        const std::uint32_t i1 = mesh.indices[i + 1];
        const std::uint32_t i2 = mesh.indices[i + 2];
        const Vec3 v0 = mesh.positions[i0];
        const Vec3 edge1 = mesh.positions[i1] - v0;
        const Vec3 edge2 = mesh.positions[i2] - v0;
        const Vec3 face = cross(edge1, edge2);
        if (face.isZero()) {
            continue;
        }

        triangles.push_back({.v0 = v0, .edge1 = edge1, .edge2 = edge2});

        if (mesh.normals.empty()) {
            const Vec3 n = face.normalized();
            shading.push_back({.n0 = n, .material = mesh.material, .n1 = n, .n2 = n});
        }
        else {
            shading.push_back({
                .n0 = mesh.normals[i0].normalized(),
                .material = mesh.material,
                .n1 = mesh.normals[i1].normalized(),
                .n2 = mesh.normals[i2].normalized(),
            });
        }

        if (mesh.uvs.empty()) {
            uvs.push_back({});
        }
        else {
            uvs.push_back({.uv0 = mesh.uvs[i0], .uv1 = mesh.uvs[i1], .uv2 = mesh.uvs[i2]});
        }
    }
}

MeshBvh packMesh(const Mesh& mesh, float emission, std::vector<TriangleSSBO>& triangles,
                 std::vector<TriangleShadingSSBO>& shading, std::vector<TriangleUvSSBO>& uvs, std::vector<BvhNode>& nodes) {
    std::vector<TriangleSSBO> meshTriangles;
    std::vector<TriangleShadingSSBO> meshShading;
    std::vector<TriangleUvSSBO> meshUvs;
    packTriangles(mesh, meshTriangles, meshShading, meshUvs);

    MeshBvh result{.firstTriangle = static_cast<std::uint32_t>(triangles.size()), .emission = emission};
    if (meshTriangles.empty()) {
        return result;
    }

    std::vector<Bounds> triangleBounds;
    triangleBounds.reserve(meshTriangles.size());
    for (const TriangleSSBO& triangle : meshTriangles) {
        Bounds bounds;
        bounds.grow(triangle.v0);
        bounds.grow(triangle.v0 + triangle.edge1);
        bounds.grow(triangle.v0 + triangle.edge2);
        triangleBounds.push_back(bounds);
    }
    const Bvh bvh = buildBvh(triangleBounds);

    result.root = static_cast<std::uint32_t>(nodes.size());
    result.triangleCount = static_cast<std::uint32_t>(meshTriangles.size());
    result.bounds = {.min = bvh.nodes[0].boundsMin, .max = bvh.nodes[0].boundsMax};
    for (BvhNode node : bvh.nodes) {
        node.leftOrFirst += node.count > 0 ? result.firstTriangle : result.root;
        nodes.push_back(node);
    }

    std::vector<TriangleSSBO> orderedTriangles = reordered(meshTriangles, bvh.order);
    const std::vector<TriangleShadingSSBO> orderedShading = reordered(meshShading, bvh.order);
    const std::vector<TriangleUvSSBO> orderedUvs = reordered(meshUvs, bvh.order);
    triangles.insert(triangles.end(), orderedTriangles.begin(), orderedTriangles.end());
    shading.insert(shading.end(), orderedShading.begin(), orderedShading.end());
    uvs.insert(uvs.end(), orderedUvs.begin(), orderedUvs.end());
    if (emission > 0.0f) {
        result.emittingTriangles = std::move(orderedTriangles);
    }
    return result;
}

std::vector<std::uint8_t> resized(const Image& image, std::uint32_t width, std::uint32_t height) {
    struct Taps {
        std::uint32_t first;
        std::uint32_t second;
        float weight;
    };

    const auto taps = [](std::uint32_t from, std::uint32_t to) {
        std::vector<Taps> result(to);
        for (std::uint32_t i = 0; i < to; ++i) {
            const float x = (static_cast<float>(i) + 0.5f) * static_cast<float>(from) / static_cast<float>(to) - 0.5f;
            const float floorX = std::floor(x);
            const auto first = static_cast<std::int64_t>(floorX);
            result[i] = {
                .first = static_cast<std::uint32_t>((first + from) % from),
                .second = static_cast<std::uint32_t>((first + 1) % from),
                .weight = x - floorX,
            };
        }
        return result;
    };

    const std::vector<Taps> columns = taps(image.width, width);
    const std::vector<Taps> rows = taps(image.height, height);

    std::vector<std::uint8_t> pixels(4 * std::size_t{width} * height);
    for (std::uint32_t y = 0; y < height; ++y) {
        const Taps& row = rows[y];
        for (std::uint32_t x = 0; x < width; ++x) {
            const Taps& column = columns[x];
            for (std::size_t channel = 0; channel < 4; ++channel) {
                const auto at = [&](std::uint32_t sourceX, std::uint32_t sourceY) {
                    return static_cast<float>(image.pixels[4 * (std::size_t{sourceY} * image.width + sourceX) + channel]);
                };
                const float top = std::lerp(at(column.first, row.first), at(column.second, row.first), column.weight);
                const float bottom = std::lerp(at(column.first, row.second), at(column.second, row.second), column.weight);
                pixels[4 * (std::size_t{y} * width + x) + channel] = static_cast<std::uint8_t>(std::lerp(top, bottom, row.weight) + 0.5f);
            }
        }
    }
    return pixels;
}

CameraUBO cameraUBO(const Camera& camera, int width, int height) {
    const Vec3 forward = camera.forward();
    const Vec3 right = camera.right();
    const Vec3 up = cross(right, forward);

    const float viewportHeight = 2.0f * std::tan(radians(camera.verticalFov) / 2.0f);
    const float viewportWidth = viewportHeight * static_cast<float>(width) / static_cast<float>(height);
    const Vec3 viewportU = viewportWidth * right;
    const Vec3 viewportV = viewportHeight * up;

    const Vec3 pixelDeltaU = viewportU / static_cast<float>(width);
    const Vec3 pixelDeltaV = viewportV / static_cast<float>(height);
    const Vec3 bottomLeft = camera.position + forward - viewportU / 2.0f - viewportV / 2.0f;

    return {
        .center = camera.position,
        .pixel00 = bottomLeft + (pixelDeltaU + pixelDeltaV) / 2.0f,
        .pixelDeltaU = pixelDeltaU,
        .pixelDeltaV = pixelDeltaV,
    };
}

}

struct RenderEngine::Impl {
    Program pathtrace = Program::compute(Shaders::pathtrace_comp, "pathtrace.comp");
    Program display = Program::compute(Shaders::display_comp, "display.comp");
    Texture image;
    Texture accumulation;
    Framebuffer imageReader = createFramebuffer();
    Buffer cameraBuffer = createBuffer(sizeof(CameraUBO), GL_DYNAMIC_STORAGE_BIT);
    StorageBuffer materialBuffer;
    StorageBuffer sphereBuffer;
    StorageBuffer triangleBuffer;
    StorageBuffer triangleShadingBuffer;
    StorageBuffer bvhBuffer;
    StorageBuffer triangleUvBuffer;
    StorageBuffer lightBuffer;
    StorageBuffer emitterBuffer;
    StorageBuffer instanceBuffer;
    StorageBuffer topBvhBuffer;
    Texture environment;
    StorageBuffer environmentRowBuffer;
    StorageBuffer environmentTexelBuffer;
    Texture textures;
    Texture srgbTextures;
    const Scene* scene = nullptr;
    std::optional<std::uint64_t> uploadedCameraVersion;
    std::optional<std::uint64_t> uploadedContentVersion;
    std::optional<std::uint64_t> uploadedLightVersion;
    std::optional<std::uint64_t> uploadedEnvironmentVersion;
    std::optional<std::uint64_t> uploadedObjectVersion;
    std::vector<MeshBvh> meshBvhs;
    int width = 0;
    int height = 0;
    std::uint32_t sampleCount = 0;
    std::uint32_t maxSamples = defaultMaxSamples;
    std::optional<Seconds> timeLimit;
    std::chrono::steady_clock::time_point startTime;
    std::uint32_t maxDepth = defaultMaxDepth;
    std::optional<float> fireflyClamp;
    float exposure = 0.0f;
    ToneMapping toneMapping = ToneMapping::PbrNeutral;
    bool imageCurrent = false;
    std::deque<Fence> queuedSamples;

    void uploadCamera(const Scene& scene) {
        const CameraUBO cameraData = cameraUBO(scene.getCamera(), width, height);
        glNamedBufferSubData(cameraBuffer.id(), 0, sizeof(cameraData), &cameraData);
        uploadedCameraVersion = scene.getCameraVersion();
    }

    void uploadLights(const Scene& scene) {
        std::vector<LightSSBO> lightData;
        lightData.reserve(scene.getLights().size());
        for (const Light& light : scene.getLights()) {
            lightData.push_back(lightSSBO(light));
        }
        lightBuffer.upload(lightData);

        glProgramUniform1ui(pathtrace.id(), lightCountLocation, static_cast<GLuint>(lightData.size()));
        glProgramUniform1f(pathtrace.id(), skyIntensityLocation, scene.getSkyIntensity());
        uploadedLightVersion = scene.getLightVersion();
    }

    void uploadEnvironment(const Scene& scene) {
        const HdrImage& image = scene.getEnvironment();
        if (image.width == 0) {
            environment = Texture{};
        }
        else {
            const auto width = static_cast<int>(image.width);
            const auto height = static_cast<int>(image.height);
            environment = createTexture2D(GL_RGB32F, width, height);
            glTextureParameteri(environment.id(), GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTextureParameteri(environment.id(), GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTextureSubImage2D(environment.id(), 0, 0, 0, width, height, GL_RGB, GL_FLOAT, image.pixels.data());

            const EnvironmentSampling sampling = environmentSampling(image);
            environmentRowBuffer.upload(sampling.rowCdf);
            environmentTexelBuffer.upload(sampling.texels);
        }
        glProgramUniform2ui(pathtrace.id(), environmentSizeLocation, image.width, image.height);
        uploadedEnvironmentVersion = scene.getEnvironmentVersion();
    }

    void uploadTextures(std::span<const Image> images) {
        std::uint32_t width = 1;
        std::uint32_t height = 1;
        for (const Image& image : images) {
            width = std::max(width, image.width);
            height = std::max(height, image.height);
        }
        const auto layers = static_cast<int>(std::max<std::size_t>(images.size(), 1));

        textures = createTexture2DArray(GL_RGBA8, static_cast<int>(width), static_cast<int>(height), layers);
        for (std::size_t i = 0; i < images.size(); ++i) {
            const Image& image = images[i];
            std::vector<std::uint8_t> scaled;
            if (image.width != width || image.height != height) {
                scaled = resized(image, width, height);
            }
            glTextureSubImage3D(textures.id(), 0, 0, 0, static_cast<GLint>(i),
                                static_cast<GLsizei>(width), static_cast<GLsizei>(height), 1,
                                GL_RGBA, GL_UNSIGNED_BYTE, scaled.empty() ? image.pixels.data() : scaled.data());
        }

        srgbTextures = createTextureView(textures, GL_TEXTURE_2D_ARRAY, GL_SRGB8_ALPHA8, layers);
    }

    void uploadContent(const Scene& scene) {
        uploadTextures(scene.getTextures());

        std::vector<MaterialSSBO> materialData;
        materialData.reserve(scene.getMaterials().size());
        for (const Material& material : scene.getMaterials()) {
            materialData.push_back({
                .baseColor = material.baseColor,
                .metallic = material.metallic,
                .roughness = material.roughness,
                .baseColorTexture = material.baseColorTexture,
                .metallicTexture = material.metallicTexture,
                .roughnessTexture = material.roughnessTexture,
                .normalTexture = material.normalTexture,
                .normalScale = material.normalScale,
                .emissionTexture = material.emissionTexture,
                .emission = material.emission
            });
        }
        materialBuffer.upload(materialData);

        std::vector<SphereSSBO> sphereData;
        sphereData.reserve(scene.getSpheres().size());
        for (const Sphere& sphere : scene.getSpheres()) {
            sphereData.push_back({.center = sphere.center, .radius = sphere.radius, .material = sphere.material});
        }
        sphereBuffer.upload(sphereData);

        std::vector<TriangleSSBO> triangleData;
        std::vector<TriangleShadingSSBO> shadingData;
        std::vector<TriangleUvSSBO> uvData;
        std::vector<BvhNode> nodeData;
        meshBvhs.clear();
        meshBvhs.reserve(scene.getMeshes().size());
        for (const Mesh& mesh : scene.getMeshes()) {
            const float emission = luminance(scene.getMaterials()[mesh.material].emission);
            meshBvhs.push_back(packMesh(mesh, emission, triangleData, shadingData, uvData, nodeData));
        }
        triangleBuffer.upload(triangleData);
        triangleShadingBuffer.upload(shadingData);
        triangleUvBuffer.upload(uvData);
        bvhBuffer.upload(nodeData);

        glProgramUniform1ui(pathtrace.id(), sphereCountLocation, static_cast<GLuint>(sphereData.size()));
        uploadedContentVersion = scene.getContentVersion();
    }

    void uploadObjects(const Scene& scene) {
        std::vector<InstanceSSBO> instanceData;
        std::vector<Bounds> instanceBounds;
        std::vector<std::uint32_t> instanceMeshes;
        std::vector<Matrix3> instanceLinear;
        for (const Object& object : scene.getObjects()) {
            const Affine toWorld = objectToWorld(object.transform);
            const Affine toObject = worldToObject(object.transform);
            for (const std::uint32_t mesh : object.meshes) {
                const MeshBvh& meshBvh = meshBvhs[mesh];
                if (meshBvh.triangleCount == 0) {
                    continue;
                }
                instanceData.push_back({
                    .worldToObject = affineSSBO(toObject),
                    .objectToWorld = affineSSBO(toWorld),
                    .root = meshBvh.root,
                });
                instanceBounds.push_back(transformed(meshBvh.bounds, toWorld));
                instanceMeshes.push_back(mesh);
                instanceLinear.push_back(toWorld.linear);
            }
        }

        const Bvh topBvh = buildBvh(instanceBounds);
        instanceBuffer.upload(reordered(instanceData, topBvh.order));
        topBvhBuffer.upload(topBvh.nodes);
        glProgramUniform1ui(pathtrace.id(), instanceCountLocation, static_cast<GLuint>(instanceData.size()));

        EmitterList emitters;
        const std::span<const Material> materials = scene.getMaterials();
        const std::span<const Sphere> spheres = scene.getSpheres();
        for (std::size_t i = 0; i < spheres.size(); ++i) {
            const double radius = spheres[i].radius;
            emitters.add(static_cast<std::uint32_t>(i) | sphereEmitter, 0,
                         luminance(materials[spheres[i].material].emission) * 4.0 * std::numbers::pi * radius * radius);
        }
        for (std::size_t instance = 0; instance < topBvh.order.size(); ++instance) {
            const std::uint32_t original = topBvh.order[instance];
            const MeshBvh& meshBvh = meshBvhs[instanceMeshes[original]];
            const Matrix3& linear = instanceLinear[original];
            for (std::size_t i = 0; i < meshBvh.emittingTriangles.size(); ++i) {
                const TriangleSSBO& triangle = meshBvh.emittingTriangles[i];
                const double area = 0.5 * cross(linear * triangle.edge1, linear * triangle.edge2).length();
                emitters.add(meshBvh.firstTriangle + static_cast<std::uint32_t>(i), static_cast<std::uint32_t>(instance),
                             meshBvh.emission * area);
            }
        }

        const Emitters emitterData = emitters.finish();
        emitterBuffer.upload(emitterData.list);
        glProgramUniform1ui(pathtrace.id(), emitterCountLocation, static_cast<GLuint>(emitterData.list.size()));
        glProgramUniform1f(pathtrace.id(), emitterPowerLocation, emitterData.totalPower);
        uploadedObjectVersion = scene.getObjectVersion();
    }

    bool hasSceneChanges() const {
        return scene
               && (uploadedCameraVersion != scene->getCameraVersion() || uploadedContentVersion != scene->getContentVersion()
                   || uploadedLightVersion != scene->getLightVersion()
                   || uploadedEnvironmentVersion != scene->getEnvironmentVersion()
                   || uploadedObjectVersion != scene->getObjectVersion());
    }

    bool finished() const {
        if (hasSceneChanges()) {
            return false;
        }
        if (sampleCount >= maxSamples) {
            return true;
        }
        return timeLimit && sampleCount > 0 && std::chrono::steady_clock::now() - startTime >= *timeLimit;
    }

    void clearImage() {
        const GLubyte black[4] = {0, 0, 0, 255};
        glClearTexImage(image.id(), 0, GL_RGBA, GL_UNSIGNED_BYTE, black);
    }

    void addSample() {
        if (sampleCount == 0) {
            startTime = std::chrono::steady_clock::now();
        }

        glUseProgram(pathtrace.id());

        glUniform1ui(sampleIndexLocation, sampleCount);
        glUniform1ui(maxDepthLocation, maxDepth);
        glUniform1f(fireflyClampLocation, fireflyClamp.value_or(std::numeric_limits<float>::max()));

        glBindBufferBase(GL_UNIFORM_BUFFER, cameraBinding, cameraBuffer.id());
        sphereBuffer.bind(sphereBinding);
        materialBuffer.bind(materialBinding);
        triangleBuffer.bind(triangleBinding);
        triangleShadingBuffer.bind(triangleShadingBinding);
        bvhBuffer.bind(bvhBinding);
        triangleUvBuffer.bind(triangleUvBinding);
        lightBuffer.bind(lightBinding);
        emitterBuffer.bind(emitterBinding);
        instanceBuffer.bind(instanceBinding);
        topBvhBuffer.bind(topBvhBinding);
        environmentRowBuffer.bind(environmentRowBinding);
        environmentTexelBuffer.bind(environmentTexelBinding);
        glBindTextureUnit(colorTextureUnit, srgbTextures.id());
        glBindTextureUnit(dataTextureUnit, textures.id());
        glBindTextureUnit(environmentTextureUnit, environment.id());

        glBindImageTexture(accumulationBinding, accumulation.id(), 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA32F);
        glDispatchCompute(groupCount(width), groupCount(height), 1);

        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
        ++sampleCount;
        imageCurrent = false;
        throttle();
    }

    void throttle() {
        queuedSamples.push_back(createFence());
        glFlush();
        if (queuedSamples.size() > maxQueuedSamples) {
            glClientWaitSync(queuedSamples.front().get(), GL_SYNC_FLUSH_COMMANDS_BIT, std::numeric_limits<GLuint64>::max());
            queuedSamples.pop_front();
        }
    }

    void updateImage() {
        glUseProgram(display.id());

        glUniform1f(scaleLocation, std::exp2(exposure) / static_cast<float>(sampleCount));
        glUniform1ui(toneMappingLocation, static_cast<GLuint>(toneMapping));

        glBindImageTexture(imageBinding, image.id(), 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA8);
        glBindImageTexture(accumulationBinding, accumulation.id(), 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA32F);
        glDispatchCompute(groupCount(width), groupCount(height), 1);

        glMemoryBarrier(GL_FRAMEBUFFER_BARRIER_BIT | GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
        imageCurrent = true;
    }
};

RenderEngine::RenderEngine(GLFunctionLoader loader) {
    if (!loader) {
        throw std::invalid_argument{"RenderEngine: the OpenGL function loader is null."};
    }

    std::call_once(gladLoaded, loadGlad, loader);

    requireCurrentContext();

    impl = std::make_unique<Impl>();
}

RenderEngine::~RenderEngine() = default;

void RenderEngine::setScene(const Scene* scene) {
    impl->scene = scene;

    impl->uploadedCameraVersion.reset();
    impl->uploadedContentVersion.reset();
    impl->uploadedLightVersion.reset();
    impl->uploadedEnvironmentVersion.reset();
    impl->uploadedObjectVersion.reset();
}

void RenderEngine::resize(int width, int height) {
    if (width < 1 || height < 1) {
        throw std::invalid_argument{"RenderEngine::resize: width and height must be at least 1."};
    }
    if (width == impl->width && height == impl->height) {
        return;
    }

    impl->image = createTexture2D(GL_RGBA8, width, height);
    impl->accumulation = createTexture2D(GL_RGBA32F, width, height);
    glNamedFramebufferTexture(impl->imageReader.id(), GL_COLOR_ATTACHMENT0, impl->image.id(), 0);
    impl->clearImage();
    impl->width = width;
    impl->height = height;

    impl->uploadedCameraVersion.reset();
    impl->imageCurrent = false;
}

void RenderEngine::render() {
    if (!impl->image.id()) {
        return;
    }

    if (!impl->scene) {
        impl->clearImage();
        return;
    }

    const Scene& scene = *impl->scene;
    bool changed = false;
    if (impl->uploadedCameraVersion != scene.getCameraVersion()) {
        impl->uploadCamera(scene);
        changed = true;
    }
    if (impl->uploadedContentVersion != scene.getContentVersion()) {
        impl->uploadContent(scene);
        impl->uploadedObjectVersion.reset();
        changed = true;
    }
    if (impl->uploadedObjectVersion != scene.getObjectVersion()) {
        impl->uploadObjects(scene);
        changed = true;
    }
    if (impl->uploadedLightVersion != scene.getLightVersion()) {
        impl->uploadLights(scene);
        changed = true;
    }
    if (impl->uploadedEnvironmentVersion != scene.getEnvironmentVersion()) {
        impl->uploadEnvironment(scene);
        changed = true;
    }

    if (changed) {
        impl->sampleCount = 0;
    }

    if (!impl->finished()) {
        impl->addSample();
    }

    if (!impl->imageCurrent) {
        impl->updateImage();
    }
}

std::uint32_t RenderEngine::getSampleCount() const {
    return impl->sampleCount;
}

bool RenderEngine::isFinished() const {
    return impl->finished();
}

void RenderEngine::setMaxSamples(std::uint32_t maxSamples) {
    if (maxSamples == 0) {
        throw std::invalid_argument{"RenderEngine::setMaxSamples: maxSamples must be at least 1."};
    }
    impl->maxSamples = maxSamples;
}

std::uint32_t RenderEngine::getMaxSamples() const {
    return impl->maxSamples;
}

void RenderEngine::setTimeLimit(std::optional<Seconds> timeLimit) {
    if (timeLimit && !(timeLimit->count() > 0.0)) {
        throw std::invalid_argument{"RenderEngine::setTimeLimit: the time limit must be more than 0 seconds."};
    }
    impl->timeLimit = timeLimit;
}

std::optional<Seconds> RenderEngine::getTimeLimit() const {
    return impl->timeLimit;
}

void RenderEngine::setMaxDepth(std::uint32_t maxDepth) {
    if (maxDepth == 0) {
        throw std::invalid_argument{"RenderEngine::setMaxDepth: maxDepth must be at least 1."};
    }
    if (maxDepth != impl->maxDepth) {
        impl->maxDepth = maxDepth;
        impl->sampleCount = 0;
    }
}

std::uint32_t RenderEngine::getMaxDepth() const {
    return impl->maxDepth;
}

void RenderEngine::setFireflyClamp(std::optional<float> maxBrightness) {
    if (maxBrightness && !(*maxBrightness > 0.0f && std::isfinite(*maxBrightness))) {
        throw std::invalid_argument{"RenderEngine::setFireflyClamp: maxBrightness must be finite and more than 0."};
    }
    if (maxBrightness != impl->fireflyClamp) {
        impl->fireflyClamp = maxBrightness;
        impl->sampleCount = 0;
    }
}

std::optional<float> RenderEngine::getFireflyClamp() const {
    return impl->fireflyClamp;
}

void RenderEngine::setExposure(float stops) {
    if (!(std::abs(stops) <= maxExposure)) {
        throw std::invalid_argument{"RenderEngine::setExposure: stops must be between -maxExposure and maxExposure."};
    }
    if (stops != impl->exposure) {
        impl->exposure = stops;
        impl->imageCurrent = false;
    }
}

float RenderEngine::getExposure() const {
    return impl->exposure;
}

void RenderEngine::setToneMapping(ToneMapping toneMapping) {
    if (!isToneMapping(toneMapping)) {
        throw std::invalid_argument{"RenderEngine::setToneMapping: toneMapping must be one of ToneMapping's values."};
    }
    if (toneMapping != impl->toneMapping) {
        impl->toneMapping = toneMapping;
        impl->imageCurrent = false;
    }
}

ToneMapping RenderEngine::getToneMapping() const {
    return impl->toneMapping;
}

void RenderEngine::present(unsigned int framebuffer, int width, int height) {
    if (!impl->image.id()) {
        return;
    }

    glBlitNamedFramebuffer(impl->imageReader.id(), framebuffer,
                           0, 0, impl->width, impl->height,
                           0, 0, width, height,
                           GL_COLOR_BUFFER_BIT, GL_LINEAR);
}

Image RenderEngine::readImage() const {
    Image result;
    if (!impl->image.id()) {
        return result;
    }

    result.width = static_cast<std::uint32_t>(impl->width);
    result.height = static_cast<std::uint32_t>(impl->height);
    const std::size_t rowBytes = 4 * std::size_t{result.width};

    std::vector<std::uint8_t> bottomUp(rowBytes * result.height);
    glGetTextureImage(impl->image.id(), 0, GL_RGBA, GL_UNSIGNED_BYTE,
                      static_cast<GLsizei>(bottomUp.size()), bottomUp.data());

    result.pixels.resize(bottomUp.size());
    for (std::uint32_t row = 0; row < result.height; ++row) {
        std::copy_n(bottomUp.data() + (result.height - 1 - row) * rowBytes, rowBytes, result.pixels.data() + row * rowBytes);
    }
    return result;
}

}
