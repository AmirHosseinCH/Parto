#pragma once

#include <parto/math.h>

#include <cstdint>

namespace Parto {

struct Sphere {
    Vec3 center;
    float radius{0};
    std::uint32_t material{0};
};

}
