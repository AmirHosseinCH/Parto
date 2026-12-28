#pragma once

#include <parto/math.h>

namespace Parto {

struct Camera {
    Vec3 position{0, 0, 0};
    Vec3 lookAt{0, 0, -1};
    Vec3 up{0, 1, 0};
    float verticalFov = 90.0f;

    Vec3 forward() const { return (lookAt - position).normalized(); }
    Vec3 right() const { return cross(forward(), up).normalized(); }
};

}
