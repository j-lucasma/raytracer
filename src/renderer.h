#pragma once
#include "scene.h"
#include "camera.h"
#include <vector>
#include <algorithm>
#include <cstdint>
#include <cmath>
#include <random>
#include <functional>

struct Renderer {
    const Scene& scene;
    const Camera& cam;
    int maxDepth = 3;
    int aaSamples = 4; // 2x2 — pode aumentar para 4x4 (bônus beleza)

    Renderer(const Scene& s, const Camera& c) : scene(s), cam(c) {}

    // ---- Interseção primária (com pick e devolução de id) ----
    bool traceClosest(const Ray& r, HitRecord& out, int& hitPrimId) const {
        bool any = false;
        float best = FLT_MAX;
        for (int i = 0; i < (int)scene.prims.size(); ++i) {
            HitRecord rec;
            if (scene.prims[i].intersect(r, rec) &&
                rec.materialId >= 0 &&
                rec.materialId < (int)scene.materials.size() &&
                std::isfinite(rec.t) && rec.t > 1e-4f && rec.t < best) {
                best = rec.t;
                out = rec;
                hitPrimId = i;
                any = true;
            }
        }
        return any;
    }

    // Sombra: dispara raio da luz para o ponto — requisito 4
    bool inShadow(const Vec3& P, const Vec3& N, const Vec3& L, float maxDist) const {
        Vec3 toLight = L - P;
        const float dist = toLight.length();
        if (dist < 1e-4f) return false;

        Ray shadowRay(P + N * 1e-3f, toLight / dist);
        const float limit = std::min(dist - 1e-3f, maxDist);
        if (limit <= 1e-4f) return false;

        for (const auto& primitive : scene.prims) {
            HitRecord hit;
            if (primitive.intersect(shadowRay, hit) && std::isfinite(hit.t) &&
                hit.t > 1e-4f && hit.t < limit) return true;
        }
        return false;
    }

    // Iluminação local — ambient + point + spot + directional
    Vec3 shade(const HitRecord& rec, const Vec3& viewDir) const {
        const Material& mat = scene.materials[rec.materialId];

        Vec3 baseColor = mat.kd;
        if (mat.textureId >= 0) {
            const Texture* tex = scene.textures.get(mat.textureId);
            if (tex) baseColor = baseColor * tex->sample(rec.u, rec.v);
        }

        Vec3 color(0);
        Vec3 N = rec.normal;
        if (dot(N, viewDir) < 0) N = -N; // normal sempre pro observador

        for (const auto& l : scene.lights) {
            if (l.type == LightType::Ambient) {
                color += mat.ka * l.color;
                continue;
            }

            Vec3 Ldir;
            float atten = 1.0f;
            float cosFactor = 1.0f;
            float maxDist = FLT_MAX;

            if (l.type == LightType::Directional) {
                Ldir = -l.direction;
            } else {
                Vec3 toL = l.position - rec.point;
                const float dist = toL.length();
                if (dist < 1e-5f) continue; // evita normalização por zero
                Ldir = toL / dist;
                maxDist = dist;

                const float attenuationDenom =
                    l.attA + l.attB * dist + l.attC * dist * dist;
                if (attenuationDenom <= 1e-6f) continue;
                atten = 1.0f / attenuationDenom;

                if (l.type == LightType::Spot) {
                    const float cosAngle = dot(-Ldir, normalize(l.direction));
                    const float inner = std::max(l.cosInner, l.cosOuter);
                    const float outer = std::min(l.cosInner, l.cosOuter);
                    if (cosAngle <= outer) continue;
                    const float cutoffRange = std::max(inner - outer, 1e-5f);
                    const float t = (cosAngle - outer) / cutoffRange;
                    cosFactor = std::min(1.0f, std::max(0.0f, t));
                }
            }

            if (inShadow(rec.point, N, l.type == LightType::Directional ? rec.point + Ldir * 1e6f : l.position, maxDist))
                continue;

            float ndotl = std::max(0.0f, dot(N, Ldir));
            if (ndotl <= 0) continue;

            Vec3 H = normalize(Ldir + viewDir);
            float spec = std::pow(std::max(0.0f, dot(N, H)), mat.shininess);

            Vec3 lightContrib = (baseColor * ndotl + mat.ks * spec) * l.color * (l.intensity * atten * cosFactor);
            color += lightContrib;
        }
        return color;
    }

    // Ray casting recursivo com reflexão (bônus beleza — metal/espelho)
    Vec3 trace(const Ray& r, int depth) const {
        HitRecord rec;
        int pid;
        if (!traceClosest(r, rec, pid)) {
            // Background: gradiente vertical (bônus beleza)
            float t = 0.5f * (r.dir.y + 1.0f);
            return lerp(Vec3(0.95f, 0.95f, 0.98f), Vec3(0.55f, 0.7f, 0.95f), t);
        }

        Vec3 color = shade(rec, -r.dir);

        // Reflexão
        const Material& mat = scene.materials[rec.materialId];
        if (mat.reflectivity > 0 && depth < maxDepth) {
            Vec3 refDir = reflect(r.dir, rec.normal);
            Ray refRay(rec.point + rec.normal * 1e-3f, refDir);
            Vec3 refColor = trace(refRay, depth + 1);
            color = lerp(color, refColor, mat.reflectivity);
        }
        return color;
    }

    // Renderiza a imagem inteira (>= 500x500) com AA — requisitos 6 e 7
    std::vector<uint8_t> render(int W, int H, const std::function<void(int)>& progress = {}) const {
        // Protege a API central contra dimensoes invalidas, overflow e alocacoes
        // acidentais gigantes. A GUI trabalha normalmente ate 1600x1600.
        constexpr size_t maxPixels = 16u * 1024u * 1024u;
        if (W <= 0 || H <= 0) return {};
        const size_t width = static_cast<size_t>(W);
        const size_t height = static_cast<size_t>(H);
        if (width > maxPixels / height || width * height > maxPixels) return {};

        std::vector<uint8_t> pixels(width * height * 3u);
        // O pipeline oferece ate 4x4 amostras por pixel; limitar aqui evita
        // custo quadratico inesperado em chamadas fora da interface.
        int aa = std::clamp(aaSamples, 1, 4);
        for (int j = 0; j < H; ++j) {
            for (int i = 0; i < W; ++i) {
                Vec3 acc(0);
                for (int sy = 0; sy < aa; ++sy) {
                    for (int sx = 0; sx < aa; ++sx) {
                        // Sub-pixel jitter — bônus AA
                        float jx = (sx + 0.5f) / aa;
                        float jy = (sy + 0.5f) / aa;
                        Ray r = cam.rayAt((i + jx) * (float)cam.W / (float)W,
                                             (j + jy) * (float)cam.H / (float)H);
                        acc += trace(r, 0);
                    }
                }
                acc = acc / (float)(aa*aa);
                acc = clampColor(acc);
                // Gamma 2.2 — bônus beleza
                auto g = [](float c){ return std::pow(c, 1.0f/2.2f); };
                size_t idx = ((size_t)j * W + i) * 3;
                pixels[idx+0] = (uint8_t)(255.0f * g(acc.x));
                pixels[idx+1] = (uint8_t)(255.0f * g(acc.y));
                pixels[idx+2] = (uint8_t)(255.0f * g(acc.z));
            }
            if (progress) progress(j);
        }
        return pixels;
    }

    // Pick — requisito 5.1
    int pick(int pixelX, int pixelY, int viewportW = -1, int viewportH = -1) const {
        const int sampleW = viewportW > 0 ? viewportW : cam.W;
        const int sampleH = viewportH > 0 ? viewportH : cam.H;
        const float cameraX = (pixelX + 0.5f) * (float)cam.W / (float)sampleW;
        const float cameraY = (pixelY + 0.5f) * (float)cam.H / (float)sampleH;
        Ray r = cam.rayAt(cameraX, cameraY);
        HitRecord rec; int pid = -1;
        if (traceClosest(r, rec, pid)) return pid;
        return -1;
    }
};