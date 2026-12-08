#pragma once
#include "primitives.h"
#include "light.h"
#include "material.h"
#include "texture.h"
#include <vector>
#include <string>
#include <fstream>
#include <sstream>
#include <cstdio>
#include <algorithm>
#include <cmath>
#include <limits>

struct Scene {
    std::vector<Primitive> prims;
    std::vector<Material>  materials;
    std::vector<Light>     lights;
    TextureManager         textures;

    int addMaterial(const Material& m) {
        materials.push_back(m);
        return (int)materials.size() - 1;
    }

    int addPrimitive(Primitive p) {
        p.bake();
        prims.push_back(std::move(p));
        return (int)prims.size() - 1;
    }

    // Loader OBJ robusto: aceita indices positivos e relativos negativos.
    // A saida so e alterada quando o arquivo inteiro e validado com sucesso.
    bool loadOBJ(const std::string& path,
                 std::vector<Triangle>& out,
                 float scaleToUnit = 1.0f) {
        if (!std::isfinite(scaleToUnit) || scaleToUnit < 0.0f) {
            std::fprintf(stderr, "[obj] Escala invalida: %g\n", scaleToUnit);
            return false;
        }

        std::ifstream in(path);
        if (!in) {
            std::fprintf(stderr, "[obj] Nao abriu %s\n", path.c_str());
            return false;
        }

        std::vector<Vec3> vertices, normals, texcoords;
        std::vector<Triangle> loaded;
        std::string line;
        size_t lineNumber = 0;

        auto finite3 = [](const Vec3& p) {
            return std::isfinite(p.x) && std::isfinite(p.y) &&
                   std::isfinite(p.z);
        };
        auto parseFloat = [](const std::istringstream& stream, float& value) {
            return static_cast<bool>(stream >> value) && std::isfinite(value);
        };
        auto resolveIndex = [](const std::string& text, size_t count, int& result) {
            if (text.empty()) return false;
            try {
                size_t consumed = 0;
                const long long raw = std::stoll(text, &consumed);
                if (consumed != text.size() || raw == 0) return false;
                const long long index = raw > 0
                    ? raw - 1
                    : static_cast<long long>(count) + raw;
                if (index < 0 || index >= static_cast<long long>(count) ||
                    index > std::numeric_limits<int>::max()) return false;
                result = static_cast<int>(index);
                return true;
            } catch (...) {
                return false;
            }
        };
        auto parseFaceVertex = [&](const std::string& token,
                                   int& vertexIndex, int& texcoordIndex,
                                   int& normalIndex) {
            const size_t first = token.find('/');
            const size_t second = first == std::string::npos
                ? std::string::npos : token.find('/', first + 1);
            const std::string v = token.substr(0, first);
            if (!resolveIndex(v, vertices.size(), vertexIndex)) return false;

            texcoordIndex = -1;
            normalIndex = -1;
            if (first == std::string::npos) return true;

            const std::string vt = token.substr(
                first + 1,
                second == std::string::npos ? std::string::npos : second - first - 1);
            if (!vt.empty() &&
                !resolveIndex(vt, texcoords.size(), texcoordIndex)) return false;

            if (second != std::string::npos) {
                const std::string vn = token.substr(second + 1);
                if (!vn.empty() &&
                    !resolveIndex(vn, normals.size(), normalIndex)) return false;
                if (token.find('/', second + 1) != std::string::npos) return false;
            }
            return true;
        };

        while (std::getline(in, line)) {
            ++lineNumber;
            std::istringstream ss(line);
            std::string tag;
            if (!(ss >> tag) || tag[0] == '#') continue;

            if (tag == "v" || tag == "vn") {
                float x, y, z;
                if (!parseFloat(ss, x) || !parseFloat(ss, y) ||
                    !parseFloat(ss, z)) {
                    std::fprintf(stderr, "[obj] Vertice/n normal invalida na linha %zu\n",
                                 lineNumber);
                    return false;
                }
                const Vec3 value(x, y, z);
                if (tag == "v") vertices.push_back(value);
                else normals.push_back(value);
            } else if (tag == "vt") {
                float u, v;
                if (!parseFloat(ss, u) || !parseFloat(ss, v)) {
                    std::fprintf(stderr, "[obj] Coordenada UV invalida na linha %zu\n",
                                 lineNumber);
                    return false;
                }
                texcoords.emplace_back(u, v, 0.0f);
            } else if (tag == "f") {
                std::vector<int> faceV, faceT, faceN;
                std::string token;
                while (ss >> token) {
                    if (!token.empty() && token[0] == '#') break;
                    int vi = -1, ti = -1, ni = -1;
                    if (!parseFaceVertex(token, vi, ti, ni)) {
                        std::fprintf(stderr, "[obj] Indice de face invalido na linha %zu\n",
                                     lineNumber);
                        return false;
                    }
                    faceV.push_back(vi);
                    faceT.push_back(ti);
                    faceN.push_back(ni);
                }
                if (faceV.size() < 3) {
                    std::fprintf(stderr, "[obj] Face com menos de 3 vertices na linha %zu\n",
                                 lineNumber);
                    return false;
                }

                // Triangulacao em leque para poligonos convexos.
                for (size_t k = 1; k + 1 < faceV.size(); ++k) {
                    const int indices[3] = {faceV[0], faceV[k], faceV[k + 1]};
                    const int uvIndices[3] = {faceT[0], faceT[k], faceT[k + 1]};
                    const int normalIndices[3] = {faceN[0], faceN[k], faceN[k + 1]};
                    Vec3 points[3] = {
                        vertices[indices[0]], vertices[indices[1]], vertices[indices[2]]
                    };
                    Triangle tri;
                    const Vec3 crossNormal = cross(points[1] - points[0],
                                                   points[2] - points[0]);
                    const float normalLength = crossNormal.length();
                    const Vec3 faceNormal = normalLength > 1e-12f
                        ? crossNormal / normalLength : Vec3(0, 1, 0);

                    for (int j = 0; j < 3; ++j) {
                        float u = 0.0f, v = 0.0f;
                        if (uvIndices[j] >= 0) {
                            u = texcoords[uvIndices[j]].x;
                            v = texcoords[uvIndices[j]].y;
                        }
                        Vec3 normal = faceNormal;
                        if (normalIndices[j] >= 0) {
                            normal = normals[normalIndices[j]];
                            const float len = normal.length();
                            normal = len > 1e-12f ? normal / len : faceNormal;
                        }

                        if (j == 0) {
                            tri.v0 = points[j]; tri.n0 = normal;
                            tri.u0 = u; tri.v0u = v;
                        } else if (j == 1) {
                            tri.v1 = points[j]; tri.n1 = normal;
                            tri.u1 = u; tri.v1u = v;
                        } else {
                            tri.v2 = points[j]; tri.n2 = normal;
                            tri.u2 = u; tri.v2u = v;
                        }
                    }
                    loaded.push_back(tri);
                }
            }
        }

        if (!in.eof() && in.fail()) {
            std::fprintf(stderr, "[obj] Erro de leitura em %s\n", path.c_str());
            return false;
        }
        if (loaded.empty()) {
            std::fprintf(stderr, "[obj] Nenhum triangulo valido em %s\n", path.c_str());
            return false;
        }

        // Normaliza somente a malha recem-carregada, nunca dados anteriores de out.
        if (scaleToUnit > 0.0f) {
            Vec3 mn(std::numeric_limits<float>::max());
            Vec3 mx(-std::numeric_limits<float>::max());
            for (const Triangle& tri : loaded) {
                const Vec3 points[] = {tri.v0, tri.v1, tri.v2};
                for (const Vec3& p : points) {
                    mn.x = std::min(mn.x, p.x); mn.y = std::min(mn.y, p.y);
                    mn.z = std::min(mn.z, p.z);
                    mx.x = std::max(mx.x, p.x); mx.y = std::max(mx.y, p.y);
                    mx.z = std::max(mx.z, p.z);
                }
            }
            const Vec3 center = (mn + mx) * 0.5f;
            const Vec3 size = mx - mn;
            const float largest = std::max({size.x, size.y, size.z});
            if (!std::isfinite(largest)) return false;
            const float factor = scaleToUnit / std::max(largest, 1e-6f);
            for (Triangle& tri : loaded) {
                tri.v0 = (tri.v0 - center) * factor;
                tri.v1 = (tri.v1 - center) * factor;
                tri.v2 = (tri.v2 - center) * factor;
            }
        }

        out.insert(out.end(), loaded.begin(), loaded.end());
        return true;
    }
};