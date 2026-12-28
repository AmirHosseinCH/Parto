#pragma once

#include <parto/math.h>

#include <cstdint>

namespace Parto {

inline constexpr std::uint32_t noTexture = 0xFFFFFFFF;

struct Material {
    Vec3 baseColor{0.8f};

    float metallic{0.0f};

    float roughness{0.5f};

    std::uint32_t baseColorTexture{noTexture};
    std::uint32_t metallicTexture{noTexture};
    std::uint32_t roughnessTexture{noTexture};
    std::uint32_t normalTexture{noTexture};

    float normalScale{1.0f};

    Vec3 emission{0.0f};
    std::uint32_t emissionTexture{noTexture};
};

}
