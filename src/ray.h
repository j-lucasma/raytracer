#pragma once
#include "vec3.h"
#include <cmath>

struct Ray {
    Vec3 origin{0, 0, 0};
    Vec3 dir{0, 0, 0};

    Ray() = default;

    // Mantem a direcao normalizada sem overflow em x*x + y*y + z*z.
    // Direcoes nulas ou nao finitas tornam o raio invalido (direcao zero).
    Ray(const Vec3& o, const Vec3& d) : origin(o) {
        const float length = std::hypot(d.x, d.y, d.z);
        if (std::isfinite(length) && length > 1e-8f) {
            dir = d / length;
        }
    }

    bool valid() const {
        return std::isfinite(origin.x) && std::isfinite(origin.y) &&
               std::isfinite(origin.z) && std::isfinite(dir.x) &&
               std::isfinite(dir.y) && std::isfinite(dir.z) &&
               std::hypot(dir.x, dir.y, dir.z) > 1e-8f;
    }

    Vec3 at(float t) const { return origin + dir * t; }
};
