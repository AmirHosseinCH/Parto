#pragma once

#include <parto/math.h>

#include <cstdint>
#include <limits>
#include <span>
#include <vector>

namespace Parto {

struct Bounds {
    Vec3 min{std::numeric_limits<float>::infinity()};
    Vec3 max{-std::numeric_limits<float>::infinity()};

    void grow(const Vec3& point) {
        min = Parto::min(min, point);
        max = Parto::max(max, point);
    }

    void grow(const Bounds& other) {
        min = Parto::min(min, other.min);
        max = Parto::max(max, other.max);
    }

    Vec3 center() const {
        return (min + max) * 0.5f;
    }

    float halfArea() const {
        const Vec3 size = max - min;
        return size.x * size.y + size.y * size.z + size.z * size.x;
    }
};

struct BvhNode {
    Vec3 boundsMin;
    std::uint32_t leftOrFirst{0};
    Vec3 boundsMax;
    std::uint32_t count{0};
};

static_assert(sizeof(BvhNode) == 32);

struct Bvh {
    std::vector<BvhNode> nodes;
    std::vector<std::uint32_t> order;
};

inline constexpr std::uint32_t maxBvhDepth = 64;

Bvh buildBvh(std::span<const Bounds> boxes);

}
