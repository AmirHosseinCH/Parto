#include "bvh.h"

#include <algorithm>
#include <array>
#include <numeric>
#include <optional>

namespace Parto {

namespace {

constexpr int binCount = 16;
constexpr float traversalCost = 1.0f;

struct Binning {
    std::size_t axis;
    float low;
    float scale;

    int binOf(const Vec3& center) const {
        const float bin = (center[axis] - low) * scale;
        return bin < binCount - 1 ? static_cast<int>(bin) : binCount - 1;
    }
};

struct Split {
    Binning binning;
    int bin;
};

struct Bin {
    Bounds bounds;
    std::uint32_t count{0};
};

class Builder {
public:
    Builder(std::span<const Bounds> boxes, Bvh& bvh) : boxes{boxes}, bvh{bvh} {
        centers.reserve(boxes.size());
        for (const Bounds& box : boxes) {
            centers.push_back(box.center());
        }
    }

    void build(std::uint32_t nodeIndex, std::uint32_t first, std::uint32_t count, std::uint32_t depth) {
        Bounds bounds;
        Bounds centerBounds;
        for (std::uint32_t i = first; i < first + count; ++i) {
            bounds.grow(boxes[bvh.order[i]]);
            centerBounds.grow(centers[bvh.order[i]]);
        }

        const std::optional<Split> split = depth < maxBvhDepth ? findSplit(first, count, bounds, centerBounds)
                                                               : std::nullopt;
        if (!split) {
            bvh.nodes[nodeIndex] = {.boundsMin = bounds.min, .leftOrFirst = first, .boundsMax = bounds.max, .count = count};
            return;
        }

        const auto begin = bvh.order.begin() + first;
        const auto middle = std::partition(begin, begin + count, [&](std::uint32_t box) {
            return split->binning.binOf(centers[box]) < split->bin;
        });
        const auto leftCount = static_cast<std::uint32_t>(middle - begin);

        const auto left = static_cast<std::uint32_t>(bvh.nodes.size());
        bvh.nodes.resize(bvh.nodes.size() + 2);
        bvh.nodes[nodeIndex] = {.boundsMin = bounds.min, .leftOrFirst = left, .boundsMax = bounds.max, .count = 0};
        build(left, first, leftCount, depth + 1);
        build(left + 1, first + leftCount, count - leftCount, depth + 1);
    }

private:
    std::span<const Bounds> boxes;
    std::vector<Vec3> centers;
    Bvh& bvh;

    std::optional<Split> findSplit(std::uint32_t first, std::uint32_t count, const Bounds& bounds,
                                   const Bounds& centerBounds) const {
        float bestCost = static_cast<float>(count) * bounds.halfArea();
        std::optional<Split> best;

        for (std::size_t axis = 0; axis < 3; ++axis) {
            const float extent = centerBounds.max[axis] - centerBounds.min[axis];
            if (!(extent > 0.0f)) {
                continue;
            }
            const Binning binning{.axis = axis, .low = centerBounds.min[axis], .scale = binCount / extent};

            std::array<Bin, binCount> bins{};
            for (std::uint32_t i = first; i < first + count; ++i) {
                const std::uint32_t box = bvh.order[i];
                Bin& bin = bins[binning.binOf(centers[box])];
                bin.bounds.grow(boxes[box]);
                ++bin.count;
            }

            std::array<std::uint32_t, binCount - 1> leftCounts{};
            std::array<float, binCount - 1> leftAreas{};
            Bounds leftBounds;
            std::uint32_t leftCount = 0;
            for (int plane = 0; plane < binCount - 1; ++plane) {
                leftBounds.grow(bins[plane].bounds);
                leftCount += bins[plane].count;
                leftCounts[plane] = leftCount;
                leftAreas[plane] = leftBounds.halfArea();
            }

            Bounds rightBounds;
            std::uint32_t rightCount = 0;
            for (int plane = binCount - 2; plane >= 0; --plane) {
                rightBounds.grow(bins[plane + 1].bounds);
                rightCount += bins[plane + 1].count;
                if (leftCounts[plane] == 0 || rightCount == 0) {
                    continue;
                }
                const float cost = traversalCost * bounds.halfArea()
                                   + static_cast<float>(leftCounts[plane]) * leftAreas[plane]
                                   + static_cast<float>(rightCount) * rightBounds.halfArea();
                if (cost < bestCost) {
                    bestCost = cost;
                    best = Split{.binning = binning, .bin = plane + 1};
                }
            }
        }
        return best;
    }
};

}

Bvh buildBvh(std::span<const Bounds> boxes) {
    Bvh bvh;
    if (boxes.empty()) {
        return bvh;
    }

    const auto count = static_cast<std::uint32_t>(boxes.size());
    bvh.order.resize(count);
    std::iota(bvh.order.begin(), bvh.order.end(), 0u);
    bvh.nodes.reserve(2 * static_cast<std::size_t>(count) - 1);
    bvh.nodes.emplace_back();

    Builder{boxes, bvh}.build(0, 0, count, 0);
    return bvh;
}

}
