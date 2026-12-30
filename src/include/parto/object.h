#pragma once

#include <parto/math.h>

#include <cstdint>
#include <vector>

namespace Parto {

struct Transform {
    Vec3 position{};
    Vec3 rotation{};
    Vec3 scale{1.0f};
};

struct Object {
    std::vector<std::uint32_t> meshes{};
    Transform transform{};
};

}
