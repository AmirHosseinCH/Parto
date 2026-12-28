#pragma once

#include <parto/math.h>

#include <cstdint>
#include <vector>

namespace Parto {

struct Mesh {
    std::vector<Vec3> positions;
    std::vector<Vec3> normals;
    std::vector<Vec2> uvs;
    std::vector<std::uint32_t> indices;
    std::uint32_t material{0};
};

}
