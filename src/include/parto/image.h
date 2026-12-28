#pragma once

#include <cstdint>
#include <vector>

namespace Parto {

struct Image {
    std::uint32_t width{0};
    std::uint32_t height{0};
    std::vector<std::uint8_t> pixels;
};

struct HdrImage {
    std::uint32_t width{0};
    std::uint32_t height{0};
    std::vector<float> pixels;
};

}
