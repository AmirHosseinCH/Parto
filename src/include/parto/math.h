#pragma once

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cmath>
#include <numbers>
#include <ostream>

namespace Parto {

struct Vec2 {
    float x{};
    float y{};

    constexpr Vec2() = default;

    constexpr Vec2(float x, float y) : x{x}, y{y} {}

    constexpr bool operator==(const Vec2&) const = default;

    bool isFinite() const {
        return std::isfinite(x) && std::isfinite(y);
    }
};

struct Vec3 {
    float x{};
    float y{};
    float z{};

    constexpr Vec3() = default;

    constexpr explicit Vec3(float value) : x{value}, y{value}, z{value} {}

    constexpr Vec3(float x, float y, float z) : x{x}, y{y}, z{z} {}

    constexpr float& operator[](std::size_t i) {
        assert(i < 3);
        return i == 0 ? x : (i == 1 ? y : z);
    }

    constexpr const float& operator[](std::size_t i) const {
        assert(i < 3);
        return i == 0 ? x : (i == 1 ? y : z);
    }

    constexpr Vec3 operator+() const { return *this; }

    constexpr Vec3 operator-() const { return {-x, -y, -z}; }

    constexpr Vec3& operator+=(const Vec3& v) {
        x += v.x;
        y += v.y;
        z += v.z;
        return *this;
    }

    constexpr Vec3& operator-=(const Vec3& v) {
        x -= v.x;
        y -= v.y;
        z -= v.z;
        return *this;
    }

    constexpr Vec3& operator*=(float s) {
        x *= s;
        y *= s;
        z *= s;
        return *this;
    }

    constexpr Vec3& operator/=(float s) {
        x /= s;
        y /= s;
        z /= s;
        return *this;
    }

    constexpr bool operator==(const Vec3&) const = default;

    constexpr float lengthSquared() const {
        return x * x + y * y + z * z;
    }

    float length() const {
        return std::sqrt(lengthSquared());
    }

    Vec3 normalized() const {
        const float len = length();

        if (len == 0.0f)
            return {};

        Vec3 result = *this;
        result /= len;
        return result;
    }

    void normalize() {
        *this = normalized();
    }

    constexpr bool isZero() const {
        return x == 0.0f && y == 0.0f && z == 0.0f;
    }

    bool isFinite() const {
        return std::isfinite(x) && std::isfinite(y) && std::isfinite(z);
    }
};

constexpr Vec3 operator+(Vec3 a, const Vec3& b) {
    return a += b;
}

constexpr Vec3 operator-(Vec3 a, const Vec3& b) {
    return a -= b;
}

constexpr Vec3 operator*(Vec3 v, float s) {
    return v *= s;
}

constexpr Vec3 operator*(float s, Vec3 v) {
    return v *= s;
}

constexpr Vec3 operator/(Vec3 v, float s) {
    return v /= s;
}

constexpr Vec3 operator*(const Vec3& a, const Vec3& b) {
    return {
        a.x * b.x,
        a.y * b.y,
        a.z * b.z
    };
}

constexpr Vec3 operator/(const Vec3& a, const Vec3& b) {
    return {
        a.x / b.x,
        a.y / b.y,
        a.z / b.z
    };
}

constexpr float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x +
           a.y * b.y +
           a.z * b.z;
}

constexpr Vec3 cross(const Vec3& a, const Vec3& b) {
    return {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    };
}

constexpr float distanceSquared(const Vec3& a, const Vec3& b) {
    return (a - b).lengthSquared();
}

inline float distance(const Vec3& a, const Vec3& b) {
    return std::sqrt(distanceSquared(a, b));
}

constexpr Vec3 min(const Vec3& a, const Vec3& b) {
    return {
        std::min(a.x, b.x),
        std::min(a.y, b.y),
        std::min(a.z, b.z)
    };
}

constexpr Vec3 max(const Vec3& a, const Vec3& b) {
    return {
        std::max(a.x, b.x),
        std::max(a.y, b.y),
        std::max(a.z, b.z)
    };
}

constexpr Vec3 clamp(const Vec3& v, float low, float high) {
    return {
        std::clamp(v.x, low, high),
        std::clamp(v.y, low, high),
        std::clamp(v.z, low, high)
    };
}

inline std::ostream& operator<<(std::ostream& os, const Vec3& v) {
    return os << '(' << v.x << ", " << v.y << ", " << v.z << ')';
}

constexpr float radians(float degrees) {
    return degrees * (std::numbers::pi_v<float> / 180.0f);
}

namespace Vec3Constants {

inline constexpr Vec3 Zero  {0.0f, 0.0f, 0.0f};
inline constexpr Vec3 One   {1.0f, 1.0f, 1.0f};

inline constexpr Vec3 UnitX {1.0f, 0.0f, 0.0f};
inline constexpr Vec3 UnitY {0.0f, 1.0f, 0.0f};
inline constexpr Vec3 UnitZ {0.0f, 0.0f, 1.0f};

}

}
