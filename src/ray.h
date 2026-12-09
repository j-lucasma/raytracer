#pragma once
#include "vec3.h"
#include <algorithm>
#include <cmath>

struct Ray {
    Vec3 origin{0, 0, 0};
    Vec3 dir{0, 0, 0};

    Ray() = default;

    // Escala primeiro pelo maior componente para normalizar mesmo vetores
    // finitos cuja magnitude matematica excede o maior float representavel.
    Ray(const Vec3& o, const Vec3& d) : origin(o) {
        if (!std::isfinite(d.x) || !std::isfinite(d.y) || !std::isfinite(d.z))
            return;
        const float scale = std::max({std::abs(d.x), std::abs(d.y), std::abs(d.z)});
        if (!(scale > 1e-8f)) return;
        const Vec3 scaled = d / scale;
        const float length = std::hypot(scaled.x, scaled.y, scaled.z);
        if (std::isfinite(length) && length > 1e-8f)
            dir = scaled / length;
    }

    bool valid() const {
        return std::isfinite(origin.x) && std::isfinite(origin.y) &&
               std::isfinite(origin.z) && std::isfinite(dir.x) &&
               std::isfinite(dir.y) && std::isfinite(dir.z) &&
               std::hypot(dir.x, dir.y, dir.z) > 1e-8f;
    }

    Vec3 at(float t) const { return origin + dir * t; }
};
