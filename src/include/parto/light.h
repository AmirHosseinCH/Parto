#pragma once

#include <parto/math.h>

#include <cstdint>

namespace Parto {

enum class LightType : std::uint32_t {
    Directional,
    Point,
    Spot,
};

struct Light {
    LightType type{LightType::Point};

    Vec3 color{1.0f};

    float intensity{1.0f};

    Vec3 position{0.0f};

    Vec3 direction{0.0f, -1.0f, 0.0f};

    float innerConeAngle{0.0f};
    float outerConeAngle{45.0f};
};

}
