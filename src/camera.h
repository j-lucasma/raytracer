#pragma once
#include "ray.h"
#include "vec3.h"
#include <algorithm>
#include <cmath>

enum class ProjectionMode { Perspective, Orthographic, Oblique };

// Camera com eye / at / up / d / janela [xmin,xmax,ymin,ymax].
struct Camera {
    Vec3 eye{0, 1.5f, 4.0f};
    Vec3 at{0, 1.0f, 0.0f};
    Vec3 up{0, 1.0f, 0.0f};
    float d = 1.0f;
    float xmin = -0.5f, xmax = 0.5f, ymin = -0.5f, ymax = 0.5f;

    ProjectionMode mode = ProjectionMode::Perspective;
    float obliqAngle = 45.0f * (float)M_PI / 180.0f;
    float obliqK = 0.5f;
    int W = 800, H = 800;

    void zoomIn(float factor = 0.8f) {
        if (!std::isfinite(factor) || factor <= 0.0f) return;
        xmin *= factor; xmax *= factor;
        ymin *= factor; ymax *= factor;
    }
    void zoomOut(float factor = 1.25f) {
        if (!std::isfinite(factor) || factor <= 0.0f) return;
        xmin *= factor; xmax *= factor;
        ymin *= factor; ymax *= factor;
    }

    // Base ortonormal robusta: evita NaN quando Eye=At ou Up e visao sao paralelos.
    void basis(Vec3& u, Vec3& v, Vec3& w) const {
        w = normalize(eye - at);
        if (w.length() < 1e-8f) w = Vec3(0.0f, 0.0f, 1.0f);

        Vec3 upCandidate = up;
        if (upCandidate.length() < 1e-8f ||
            cross(upCandidate, w).length() < 1e-8f) {
            upCandidate = std::abs(w.y) < 0.9f
                ? Vec3(0.0f, 1.0f, 0.0f)
                : Vec3(1.0f, 0.0f, 0.0f);
        }

        u = normalize(cross(upCandidate, w));
        v = normalize(cross(w, u));
    }

    // Presets de perspectiva por pontos de fuga, alinhados aos eixos do mundo.
    // 1VP: frontal; 2VP: yaw; 3VP: yaw + pitch.
    bool setPerspectivePoints(int points, float yawDegrees = 35.0f, float pitchDegrees = 25.0f) {
        if (points < 1 || points > 3 || !std::isfinite(yawDegrees) || !std::isfinite(pitchDegrees) ||
            std::abs(yawDegrees) >= 89.0f || std::abs(pitchDegrees) >= 89.0f) return false;
        Vec3 view = at - eye;
        float distance = view.length();
        if (!std::isfinite(distance) || distance < 1e-4f) distance = 5.0f;
        const float yaw = (points == 1 ? 0.0f : yawDegrees) * (float)M_PI / 180.0f;
        const float pitch = (points == 3 ? pitchDegrees : 0.0f) * (float)M_PI / 180.0f;
        const float cp = std::cos(pitch);
        Vec3 fromTarget(std::sin(yaw) * cp, std::sin(pitch), std::cos(yaw) * cp);
        eye = at - fromTarget * distance;
        up = Vec3(0.0f, 1.0f, 0.0f);
        return true;
    }

    // Projeta um ponto do mundo para coordenadas normalizadas da imagem.
    // Compartilhado pela sobreposicao de eixos e por futuras ferramentas de gizmo.
    bool projectWorldPoint(const Vec3& point, float& px, float& py) const {
        Vec3 u, v, w;
        basis(u, v, w);
        const Vec3 rel = point - eye;
        float x = dot(rel, u), y = dot(rel, v);
        const float depth = dot(rel, -w);
        if (mode == ProjectionMode::Perspective) {
            if (!std::isfinite(depth) || depth <= 1e-4f) return false;
            const float focal = (std::isfinite(d) && d > 1e-5f) ? d : 1.0f;
            x *= focal / depth;
            y *= focal / depth;
        } else if (mode == ProjectionMode::Oblique) {
            const float angle = std::isfinite(obliqAngle) ? obliqAngle : (float)M_PI / 4.0f;
            const float k = std::isfinite(obliqK) ? obliqK : 0.5f;
            x += k * std::cos(angle) * depth;
            y += k * std::sin(angle) * depth;
        }
        const float width = xmax - xmin;
        const float height = ymax - ymin;
        if (!std::isfinite(x) || !std::isfinite(y) ||
            !std::isfinite(width) || !std::isfinite(height) ||
            width <= 1e-8f || height <= 1e-8f) return false;
        px = (x - xmin) / width;
        py = (y - ymin) / height;
        return std::isfinite(px) && std::isfinite(py);
    }

    // Mesmo construtor de raios para renderizacao e picking.
    Ray rayAt(float pixelX, float pixelY) const {
        Vec3 u, v, w;
        basis(u, v, w);

        const float safeW = (W > 0) ? (float)W : 1.0f;
        const float safeH = (H > 0) ? (float)H : 1.0f;
        const bool validWindow =
            std::isfinite(xmin) && std::isfinite(xmax) &&
            std::isfinite(ymin) && std::isfinite(ymax) &&
            xmax > xmin && ymax > ymin;
        const float left = validWindow ? xmin : -0.5f;
        const float right = validWindow ? xmax : 0.5f;
        const float bottom = validWindow ? ymin : -0.5f;
        const float top = validWindow ? ymax : 0.5f;
        const float uc = left + (right - left) * pixelX / safeW;
        const float vc = bottom + (top - bottom) * pixelY / safeH;
        const float focal = (std::isfinite(d) && d > 1e-5f) ? d : 1.0f;

        if (mode == ProjectionMode::Perspective) {
            return Ray(eye, normalize(-focal * w + uc * u + vc * v));
        }

        if (mode == ProjectionMode::Orthographic) {
            return Ray(eye + uc * u + vc * v, -w);
        }

        const float angle = std::isfinite(obliqAngle) ? obliqAngle : (float)M_PI / 4.0f;
        const float k = std::isfinite(obliqK) ? obliqK : 0.5f;
        const float dx = k * std::cos(angle);
        const float dy = k * std::sin(angle);
        const Vec3 direction = normalize(-w - dx * u - dy * v);
        return Ray(eye + uc * u + vc * v, direction);
    }

    Ray primaryRay(int i, int j) const {
        return rayAt(i + 0.5f, j + 0.5f);
    }
};
