#pragma once
#include "imgui.h"
#include "app.h"
#include "quaternion.h"
#include <cstring>
#include <string>
#include <cstdlib>
#include <cstdio>
#include <sstream>
#include <cmath>
#include <vector>
#include <fstream>

// Wrapper de exportacao PNG implementado em main.cpp.
int savePNG(const char* filename, int w, int h, int comp, const void* data, int strideBytes);

// ---------- Helpers ----------
static bool DragVec3(const char* label, Vec3& v, float speed = 0.01f) {
    float arr[3] = { v.x, v.y, v.z };
    bool ch = ImGui::DragFloat3(label, arr, speed);
    if (ch) { v.x = arr[0]; v.y = arr[1]; v.z = arr[2]; }
    return ch;
}
static bool DragColor(const char* label, Vec3& c) {
    float arr[3] = { c.x, c.y, c.z };
    bool ch = ImGui::ColorEdit3(label, arr);
    if (ch) { c.x = arr[0]; c.y = arr[1]; c.z = arr[2]; }
    return ch;
}

// ---------- Presets de camera por pontos de fuga ----------
static bool applyVanishingPreset(AppState& app, int points, float yaw = 35.0f, float pitch = 25.0f) {
    if (!app.camera.setPerspectivePoints(points, yaw, pitch)) return false;
    app.vanishingPoints = points;
    app.camera.mode = ProjectionMode::Perspective;
    app.needsRedraw = true;
    return true;
}
static void applyPreset1Ponto(AppState& app) { applyVanishingPreset(app, 1); }
static void applyPreset2Pontos(AppState& app) { applyVanishingPreset(app, 2); }
static void applyPreset3Pontos(AppState& app) { applyVanishingPreset(app, 3); }
static void applyRenderQuality(AppState& app, const std::string& quality) {
    int resolution = app.camera.W;
    int samples = app.aaSamples;
    if (quality == "fast") { resolution = 500; samples = 1; }
    else if (quality == "balanced") { resolution = 800; samples = 2; }
    else if (quality == "high") { resolution = 1000; samples = 3; }
    else return;
    app.camera.W = app.camera.H = resolution;
    app.aaSamples = samples;
    app.pixels.assign((size_t)resolution * (size_t)resolution * 3u, 255);
    app.quickPreview = false;
    app.needsRedraw = true;
}
static void applyPresetPadrao(AppState& app) {
    app.camera.eye = Vec3(1.2f, 1.6f, 4.2f);
    app.camera.at = Vec3(2.0f, 1.2f, 2.0f);
    app.camera.up = Vec3(0, 1, 0);
    app.camera.d = 1.0f;
    app.camera.xmin=-0.5f; app.camera.xmax=0.5f;
    app.camera.ymin=-0.5f; app.camera.ymax=0.5f;
    app.camera.mode = ProjectionMode::Perspective;
    app.vanishingPoints = 0;
    app.needsRedraw = true;
}

static void applyDemoStep(AppState& app, int step) {
    // Cada etapa parte da mesma camera-base para permitir comparacao visual justa.
    applyPresetPadrao(app);
    switch (step) {
        case 0: break; // Perspectiva livre
        case 1: applyVanishingPreset(app, 1); break;
        case 2: applyVanishingPreset(app, 2); break;
        case 3: applyVanishingPreset(app, 3); break;
        case 4:
            app.camera.mode = ProjectionMode::Orthographic;
            app.vanishingPoints = 0;
            app.needsRedraw = true;
            break;
        case 5:
            app.camera.mode = ProjectionMode::Oblique;
            app.camera.obliqAngle = 45.0f * (float)M_PI / 180.0f;
            app.camera.obliqK = 0.5f;
            app.vanishingPoints = 0;
            app.needsRedraw = true;
            break;
    }
}

// Salva/restaura parametros editaveis sem duplicar geometria ou texturas.
// O arquivo e versionado e so e aplicado depois de validar todos os campos.
inline bool finiteColor(const Vec3& c) {
    return std::isfinite(c.x) && std::isfinite(c.y) && std::isfinite(c.z) &&
           c.x >= 0.0f && c.x <= 1.0f && c.y >= 0.0f && c.y <= 1.0f &&
           c.z >= 0.0f && c.z <= 1.0f;
}

inline bool saveRuntimeConfig(const AppState& app, const std::string& path, std::string& error) {
    const std::string tempPath = path + ".tmp";
    std::ofstream out(tempPath.c_str(), std::ios::out | std::ios::trunc);
    if (!out) { error = "Nao foi possivel criar " + tempPath; return false; }
    out.precision(9);
    out << "CG_RUNTIME_CONFIG 2\n";
    out << app.camera.W << ' ' << app.camera.H << ' ' << app.camera.d << ' '
        << app.camera.xmin << ' ' << app.camera.xmax << ' '
        << app.camera.ymin << ' ' << app.camera.ymax << ' '
        << (int)app.camera.mode << ' ' << app.aaSamples << ' ' << app.vanishingPoints << '\n';
    auto writeVec = [&](const Vec3& v) { out << v.x << ' ' << v.y << ' ' << v.z << '\n'; };
    writeVec(app.camera.eye); writeVec(app.camera.at); writeVec(app.camera.up);
    writeVec(app.skyTop); writeVec(app.skyBottom);
    out << app.scene.prims.size() << ' ' << app.scene.materials.size() << ' '
        << app.scene.lights.size() << '\n';
    for (const auto& p : app.scene.prims) {
        for (float v : p.transform.m) out << v << ' ';
        out << '\n';
    }
    for (const auto& m : app.scene.materials) {
        writeVec(m.ka); writeVec(m.kd); writeVec(m.ks);
        out << m.shininess << ' ' << m.reflectivity << ' ' << m.textureId << '\n';
    }
    for (const auto& l : app.scene.lights) {
        out << (int)l.type << '\n';
        writeVec(l.position); writeVec(l.direction); writeVec(l.color);
        out << l.intensity << ' ' << l.attA << ' ' << l.attB << ' ' << l.attC
            << ' ' << l.cosInner << ' ' << l.cosOuter << '\n';
    }
    out.close();
    if (!out) { std::remove(tempPath.c_str()); error = "Falha ao gravar configuracao."; return false; }
    if (std::rename(tempPath.c_str(), path.c_str()) != 0) {
        std::remove(tempPath.c_str()); error = "Nao foi possivel finalizar o arquivo de configuracao."; return false;
    }
    return true;
}

inline bool loadRuntimeConfig(AppState& app, const std::string& path, std::string& error) {
    std::ifstream in(path.c_str());
    if (!in) { error = "Nao foi possivel abrir " + path; return false; }
    std::string magic; int version = 0;
    if (!(in >> magic >> version) || magic != "CG_RUNTIME_CONFIG" || (version != 1 && version != 2)) {
        error = "Formato de configuracao desconhecido ou versao incompativel."; return false;
    }
    int width, height, mode, aa, vanishingPoints = 0;
    float focal, xmin, xmax, ymin, ymax;
    if (!(in >> width >> height >> focal >> xmin >> xmax >> ymin >> ymax >> mode >> aa) ||
        (version >= 2 && !(in >> vanishingPoints)) ||
        width < 500 || width > 1600 || height < 500 || height > 1600 ||
        !std::isfinite(focal) || focal <= 0 || !std::isfinite(xmin) ||
        !std::isfinite(xmax) || !std::isfinite(ymin) || !std::isfinite(ymax) ||
        xmin >= xmax || ymin >= ymax || mode < 0 || mode > 2 || aa < 1 || aa > 4 ||
        vanishingPoints < 0 || vanishingPoints > 3 ||
        (vanishingPoints > 0 && mode != (int)ProjectionMode::Perspective)) {
        error = "Parametros de camera/render invalidos."; return false;
    }
    auto readVec = [&](Vec3& v) {
        return (bool)(in >> v.x >> v.y >> v.z) &&
            std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
    };
    Vec3 eye, at, up, skyTop, skyBottom;
    if (!readVec(eye) || !readVec(at) || !readVec(up) ||
        !readVec(skyTop) || !readVec(skyBottom)) {
        error = "Vetores da configuracao invalidos."; return false;
    }
    size_t np, nm, nl;
    if (!(in >> np >> nm >> nl) || np != app.scene.prims.size() ||
        nm != app.scene.materials.size() || nl != app.scene.lights.size()) {
        error = "A configuracao pertence a uma cena com estrutura diferente."; return false;
    }
    std::vector<Mat4> transforms(np);
    for (auto& matrix : transforms) {
        for (float& value : matrix.m) {
            if (!(in >> value) || !std::isfinite(value)) {
                error = "Matriz de objeto invalida."; return false;
            }
        }
        // Somente matrizes afins sao aceitas pelo pipeline de primitivas.
        if (std::abs(matrix.m[3]) > 1e-5f || std::abs(matrix.m[7]) > 1e-5f ||
            std::abs(matrix.m[11]) > 1e-5f || std::abs(matrix.m[15] - 1.0f) > 1e-5f) {
            error = "Matriz nao afim encontrada na configuracao."; return false;
        }
    }
    std::vector<Material> materials = app.scene.materials;
    for (auto& m : materials) {
        if (!readVec(m.ka) || !readVec(m.kd) || !readVec(m.ks) ||
            !(in >> m.shininess >> m.reflectivity >> m.textureId) ||
            !std::isfinite(m.shininess) || m.shininess < 1 || m.shininess > 4096 ||
            !std::isfinite(m.reflectivity) || m.reflectivity < 0 || m.reflectivity > 1 ||
            !finiteColor(m.ka) || !finiteColor(m.kd) || !finiteColor(m.ks) ||
            m.textureId < -1 || m.textureId >= (int)app.scene.textures.textures.size()) {
            error = "Material invalido na configuracao."; return false;
        }
    }
    std::vector<Light> lights = app.scene.lights;
    for (auto& l : lights) {
        int type;
        if (!(in >> type) || type < 0 || type > 3 ||
            !readVec(l.position) || !readVec(l.direction) || !readVec(l.color) ||
            !(in >> l.intensity >> l.attA >> l.attB >> l.attC >> l.cosInner >> l.cosOuter) ||
            !std::isfinite(l.intensity) || l.intensity < 0 || l.intensity > 100 ||
            !std::isfinite(l.attA) || !std::isfinite(l.attB) || !std::isfinite(l.attC) ||
            l.attA < 0 || l.attB < 0 || l.attC < 0 ||
            !std::isfinite(l.cosInner) || !std::isfinite(l.cosOuter) ||
            l.cosInner < -1 || l.cosInner > 1 || l.cosOuter < -1 || l.cosOuter > 1 ||
            l.cosInner < l.cosOuter || !finiteColor(l.color) ||
            ((type == (int)LightType::Spot || type == (int)LightType::Directional) &&
             dot(l.direction, l.direction) < 1e-8f)) {
            error = "Luz invalida na configuracao."; return false;
        }
        l.type = (LightType)type;
    }
    std::string extra;
    if (in >> extra) { error = "Dados extras inesperados no arquivo."; return false; }

    // Aplicacao transacional: nada muda antes de todos os dados serem validados.
    app.camera.W = width; app.camera.H = height; app.camera.d = focal;
    app.camera.xmin = xmin; app.camera.xmax = xmax;
    app.camera.ymin = ymin; app.camera.ymax = ymax;
    app.camera.mode = (ProjectionMode)mode;
    app.camera.eye = eye; app.camera.at = at; app.camera.up = up;
    app.aaSamples = aa; app.vanishingPoints = vanishingPoints;
    app.skyTop = skyTop; app.skyBottom = skyBottom;
    for (size_t i = 0; i < np; ++i) {
        app.scene.prims[i].transform = transforms[i];
        app.scene.prims[i].bake();
    }
    app.scene.materials.swap(materials);
    app.scene.lights.swap(lights);
    app.pixels.assign((size_t)width * height * 3, 255);
    app.selectedId = -1;
    app.needsRedraw = true;
    return true;
}

// ---------- Console de comandos em tempo real ----------
// Comandos: help | camera eye x y z | camera at x y z | camera up x y z
// camera d valor | camera projection perspective|orthographic|oblique
// zoom in|out | render resolution 500..1600
// object move dx dy dz (exige objeto selecionado)
// light intensity indice valor
// object rotate x|y|z graus | object scale sx sy sz
// material diffuse indice r g b | material shininess indice valor
// light color indice r g b | light position indice x y z
inline void drawCommandConsole(AppState& app) {
    static char command[256] = "";
    static std::string output =
        "Console pronta. Digite 'help' para ver os comandos.\n";
    static bool focusInput = false;
    static std::vector<std::string> commandHistory;
    static int historyIndex = -1;

    auto report = [&](const std::string& message) {
        output += message + "\n";
        if (output.size() > 6000) output.erase(0, output.size() - 6000);
    };

    auto execute = [&]() {
        std::string line(command);
        if (line.empty()) return;
        if (commandHistory.empty() || commandHistory.back() != line) commandHistory.push_back(line);
        if (commandHistory.size() > 100) commandHistory.erase(commandHistory.begin());
        historyIndex = -1;
        report("> " + line);
        std::stringstream ss(line);
        std::string group, action;
        ss >> group >> action;
        if (group.empty()) return;

        if (group == "help") {
            report("camera eye|at|up x y z | camera d valor | camera bounds xmin xmax ymin ymax");
            report("camera projection perspective|orthographic|oblique");
            report("camera vanishing 1|2|3 [yaw_deg pitch_deg]");
            report("zoom in|out | render resolution 500..1600 | render aa 1..4");
            report("render quality fast|balanced|high");
            report("scene status | config save [arquivo.cfg] | config load [arquivo.cfg]");
            report("object move dx dy dz | object rotate x|y|z graus | object scale sx sy sz");
            report("material diffuse indice r g b | material shininess indice valor");
            report("light intensity indice valor | light color indice r g b | light position indice x y z");
            report("light direction indice x y z (spot/directional)");
            report("light preset neutral|warm|cool");
        } else if (group == "camera" &&
                   (action == "eye" || action == "at" || action == "up")) {
            Vec3 value;
            if (!(ss >> value.x >> value.y >> value.z) ||
                !std::isfinite(value.x) || !std::isfinite(value.y) || !std::isfinite(value.z)) {
                report("Uso: camera " + action + " x y z (valores finitos)");
            } else {
                if (action == "eye") app.camera.eye = value;
                if (action == "at")  app.camera.at = value;
                if (action == "up")  app.camera.up = value;
                app.needsRedraw = true;
                report("Camera " + action + " atualizada.");
            }
        } else if (group == "camera" && action == "d") {
            float value;
            if (!(ss >> value) || !std::isfinite(value) || value <= 0.0001f)
                report("Uso: camera d valor (valor > 0)");
            else {
                app.camera.d = value;
                app.needsRedraw = true;
                report("Distancia focal atualizada.");
            }
        } else if (group == "camera" && action == "bounds") {
            float xmin, xmax, ymin, ymax;
            if (!(ss >> xmin >> xmax >> ymin >> ymax) || !std::isfinite(xmin) || !std::isfinite(xmax) || !std::isfinite(ymin) || !std::isfinite(ymax) || xmin >= xmax || ymin >= ymax || (xmax-xmin) > 100.0f || (ymax-ymin) > 100.0f) {
                report("Uso: camera bounds xmin xmax ymin ymax (min < max; amplitude <= 100)");
            } else {
                app.camera.xmin=xmin; app.camera.xmax=xmax; app.camera.ymin=ymin; app.camera.ymax=ymax;
                app.needsRedraw = true; report("Limites do plano de projecao atualizados.");
            }
        } else if (group == "camera" && action == "vanishing") {
            int points = 0; float yaw = 35.0f, pitch = 25.0f;
            if (!(ss >> points) || points < 1 || points > 3) {
                report("Uso: camera vanishing 1|2|3 [yaw_deg pitch_deg]");
            } else {
                if (ss >> yaw) { if (!(ss >> pitch)) pitch = 25.0f; }
                if (!std::isfinite(yaw) || !std::isfinite(pitch) || std::abs(yaw) >= 89.0f || std::abs(pitch) >= 89.0f) {
                    report("Angulos devem ser finitos e estar entre -89 e 89 graus.");
                } else if (applyVanishingPreset(app, points, yaw, pitch)) {
                    report("Perspectiva configurada para " + std::to_string(points) + " ponto(s) de fuga.");
                    if (points == 1) report("Modo frontal: dois eixos permanecem paralelos ao plano da imagem.");
                    else if (points == 2) report("Modo angular: verticais permanecem paralelas; dois eixos convergem.");
                    else report("Modo inclinado: as tres familias de eixos convergem.");
                } else report("Nao foi possivel aplicar a configuracao de pontos de fuga.");
            }
        } else if (group == "camera" && action == "projection") {
            std::string mode; ss >> mode;
            if (mode == "perspective") app.camera.mode = ProjectionMode::Perspective;
            else if (mode == "orthographic") { app.camera.mode = ProjectionMode::Orthographic; app.vanishingPoints = 0; }
            else if (mode == "oblique") { app.camera.mode = ProjectionMode::Oblique; app.vanishingPoints = 0; }
            else { report("Projecao invalida: perspective, orthographic ou oblique."); return; }
            app.needsRedraw = true;
            report("Projecao atualizada.");
        } else if (group == "zoom" && (action == "in" || action == "out")) {
            if (action == "in") app.camera.zoomIn(0.8f);
            else app.camera.zoomOut(1.25f);
            app.needsRedraw = true;
            report("Zoom aplicado.");
        } else if (group == "config" && (action == "save" || action == "load")) {
            std::string path;
            if (!(ss >> path)) path = "raytracer_scene.cfg";
            std::string message;
            const bool ok = action == "save"
                ? saveRuntimeConfig(app, path, message)
                : loadRuntimeConfig(app, path, message);
            if (ok) report(std::string(action == "save" ? "Configuracao salva em " : "Configuracao carregada de ") + path + ".");
            else report("Falha na configuracao: " + message);
        } else if (group == "scene" && action == "status") {
            report("Cena: " + std::to_string(app.scene.prims.size()) + " objetos, " + std::to_string(app.scene.materials.size()) + " materiais, " + std::to_string(app.scene.lights.size()) + " luzes.");
            report("Render: " + std::to_string(app.camera.W) + "x" + std::to_string(app.camera.H) + ", AA=" + std::to_string(app.aaSamples) + ", projecao=" + std::to_string((int)app.camera.mode) + ".");
            report("Objeto selecionado: " + std::to_string(app.selectedId) + ".");
        } else if (group == "render" && action == "quality") {
            std::string quality; ss >> quality;
            if (quality != "fast" && quality != "balanced" && quality != "high") {
                report("Uso: render quality fast|balanced|high");
            } else {
                applyRenderQuality(app, quality);
                report("Qualidade " + quality + ": " + std::to_string(app.camera.W) + "x" + std::to_string(app.camera.H) + ", AA=" + std::to_string(app.aaSamples) + ".");
            }
        } else if (group == "render" && action == "aa") {
            int value;
            if (!(ss >> value) || value < 1 || value > 4) report("Uso: render aa 1..4");
            else { app.aaSamples = value; app.needsRedraw = true; report("Antialiasing configurado para " + std::to_string(value) + " amostras por eixo."); }
        } else if (group == "render" && action == "resolution") {
            int value;
            if (!(ss >> value) || value < 500 || value > 1600) {
                report("Resolucao deve estar entre 500 e 1600.");
            } else {
                app.camera.W = app.camera.H = value;
                app.pixels.assign((size_t)value * value * 3, 255);
                app.needsRedraw = true;
                report("Resolucao definida para " + std::to_string(value) + "x" + std::to_string(value) + ".");
            }
        } else if (group == "object" && action == "move") {
            Vec3 delta;
            if (app.selectedId < 0 || app.selectedId >= (int)app.scene.prims.size()) {
                report("Selecione um objeto na imagem ou na lista antes de mover.");
            } else if (!(ss >> delta.x >> delta.y >> delta.z) ||
                       !std::isfinite(delta.x) || !std::isfinite(delta.y) || !std::isfinite(delta.z)) {
                report("Uso: object move dx dy dz");
            } else {
                Primitive& p = app.scene.prims[app.selectedId];
                p.transform = Mat4::translation(delta) * p.transform;
                p.bake();
                app.needsRedraw = true;
                report("Translacao aplicada ao objeto selecionado.");
            }
        } else if (group == "object" && (action == "rotate" || action == "scale")) {
            if (app.selectedId < 0 || app.selectedId >= (int)app.scene.prims.size()) {
                report("Selecione um objeto antes de transforma-lo.");
            } else {
                Primitive& p = app.scene.prims[app.selectedId];
                if (action == "rotate") {
                    std::string axis; float degrees; ss >> axis >> degrees;
                    if (!ss || !std::isfinite(degrees) || (axis != "x" && axis != "y" && axis != "z")) {
                        report("Uso: object rotate x|y|z graus");
                    } else {
                        const float a = degrees * 3.14159265358979323846f / 180.0f;
                        Mat4 rotation = axis == "x" ? Mat4::rotateX(a) : axis == "y" ? Mat4::rotateY(a) : Mat4::rotateZ(a);
                        p.transform = Mat4::translation(p.center) * rotation * Mat4::translation(-p.center) * p.transform;
                        p.bake(); app.needsRedraw = true; report("Rotacao aplicada ao objeto selecionado.");
                    }
                } else {
                    Vec3 scale;
                    if (!(ss >> scale.x >> scale.y >> scale.z) || !std::isfinite(scale.x) || !std::isfinite(scale.y) || !std::isfinite(scale.z) || std::abs(scale.x) < 0.001f || std::abs(scale.y) < 0.001f || std::abs(scale.z) < 0.001f) {
                        report("Uso: object scale sx sy sz (modulo de cada escala >= 0.001)");
                    } else {
                        p.transform = Mat4::translation(p.center) * Mat4::scale(scale) * Mat4::translation(-p.center) * p.transform;
                        p.bake(); app.needsRedraw = true; report("Escala aplicada ao objeto selecionado.");
                    }
                }
            }
        } else if (group == "material" && (action == "diffuse" || action == "shininess")) {
            int index;
            if (!(ss >> index) || index < 0 || index >= (int)app.scene.materials.size()) report("Indice de material invalido.");
            else if (action == "diffuse") {
                Vec3 c;
                if (!(ss >> c.x >> c.y >> c.z) || !std::isfinite(c.x) || !std::isfinite(c.y) || !std::isfinite(c.z)) report("Uso: material diffuse indice r g b");
                else { app.scene.materials[index].kd = Vec3(std::max(0.0f,std::min(1.0f,c.x)),std::max(0.0f,std::min(1.0f,c.y)),std::max(0.0f,std::min(1.0f,c.z))); app.needsRedraw = true; report("Cor difusa atualizada (RGB 0..1)."); }
            } else {
                float value;
                if (!(ss >> value) || !std::isfinite(value) || value < 1.0f || value > 1024.0f) report("Uso: material shininess indice valor (1..1024)");
                else { app.scene.materials[index].shininess = value; app.needsRedraw = true; report("Brilho especular atualizado."); }
            }
        } else if (group == "light" && action == "preset") {
            std::string preset; ss >> preset;
            if (preset != "neutral" && preset != "warm" && preset != "cool") {
                report("Uso: light preset neutral|warm|cool");
            } else {
                for (auto& L : app.scene.lights) {
                    if (preset == "neutral") L.color = L.type == LightType::Ambient ? Vec3(0.22f,0.22f,0.24f) : Vec3(1.0f,0.96f,0.90f);
                    else if (preset == "warm") L.color = L.type == LightType::Ambient ? Vec3(0.28f,0.16f,0.08f) : Vec3(1.0f,0.62f,0.30f);
                    else L.color = L.type == LightType::Ambient ? Vec3(0.10f,0.16f,0.28f) : Vec3(0.48f,0.70f,1.0f);
                }
                app.needsRedraw = true;
                report("Preset de iluminacao aplicado: " + preset + ".");
            }
        } else if (group == "light" && (action == "color" || action == "position")) {
            int index;
            if (!(ss >> index) || index < 0 || index >= (int)app.scene.lights.size()) report("Indice de luz invalido.");
            else {
                Vec3 v;
                if (!(ss >> v.x >> v.y >> v.z) || !std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z)) report("Uso: light color|position indice x y z");
                else if (action == "color") { app.scene.lights[index].color = Vec3(std::max(0.0f,std::min(1.0f,v.x)),std::max(0.0f,std::min(1.0f,v.y)),std::max(0.0f,std::min(1.0f,v.z))); app.needsRedraw = true; report("Cor da luz atualizada (RGB 0..1)."); }
                else { app.scene.lights[index].position = v; app.needsRedraw = true; report("Posicao da luz atualizada."); }
            }
        } else if (group == "light" && action == "direction") {
            int index; Vec3 direction;
            if (!(ss >> index >> direction.x >> direction.y >> direction.z) || index < 0 || index >= (int)app.scene.lights.size() || !std::isfinite(direction.x) || !std::isfinite(direction.y) || !std::isfinite(direction.z) || dot(direction,direction) < 1e-8f) {
                report("Uso: light direction indice x y z (vetor nao nulo)");
            } else if (app.scene.lights[index].type != LightType::Spot && app.scene.lights[index].type != LightType::Directional) {
                report("Apenas luzes Spot e Directional possuem direcao.");
            } else { app.scene.lights[index].direction = normalize(direction); app.needsRedraw = true; report("Direcao da luz atualizada e normalizada."); }
        } else if (group == "light" && action == "intensity") {
            int index; float value;
            if (!(ss >> index >> value) || index < 0 ||
                index >= (int)app.scene.lights.size() ||
                !std::isfinite(value) || value < 0.0f || value > 20.0f) {
                report("Uso: light intensity indice valor (indice valido; valor 0..20)");
            } else {
                app.scene.lights[index].intensity = value;
                app.needsRedraw = true;
                report("Intensidade da luz atualizada.");
            }
        } else {
            report("Comando desconhecido ou argumentos invalidos. Digite 'help'.");
        }
        command[0] = '\0';
        focusInput = true;
    };

    ImGui::Begin("Console | Comandos em tempo real");
    ImGui::TextDisabled("Altere a cena sem reiniciar. Digite 'help' para consultar os comandos.");
    ImGui::Text("Objeto selecionado: %s",
        (app.selectedId >= 0 && app.selectedId < (int)app.scene.prims.size())
            ? ("#" + std::to_string(app.selectedId)).c_str() : "nenhum");
    ImGui::Separator();

    if (ImGui::CollapsingHeader("Ajuda rapida / Referencia", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::TreeNode("Camera e projecao")) {
            ImGui::BulletText("camera eye x y z | camera at x y z | camera up x y z");
            ImGui::BulletText("camera d valor | camera bounds xmin xmax ymin ymax");
            ImGui::BulletText("camera projection perspective|orthographic|oblique");
            ImGui::BulletText("camera vanishing 1|2|3 [yaw_deg pitch_deg]");
            ImGui::BulletText("zoom in | zoom out");
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Renderizacao")) {
            ImGui::BulletText("render resolution 500..1600 | render aa 1..4");
            ImGui::BulletText("scene status");
            ImGui::BulletText("config save [arquivo.cfg] | config load [arquivo.cfg]");
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Objetos (use a selecao no painel Objetos)")) {
            ImGui::BulletText("object move dx dy dz");
            ImGui::BulletText("object rotate x|y|z graus");
            ImGui::BulletText("object scale sx sy sz");
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Materiais (indice comeca em zero)")) {
            ImGui::BulletText("material diffuse indice r g b  (RGB entre 0 e 1)");
            ImGui::BulletText("material shininess indice valor  (1 a 1024)");
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Iluminacao (indice comeca em zero)")) {
            ImGui::BulletText("light intensity indice valor  (0 a 20)");
            ImGui::BulletText("light color indice r g b  (RGB entre 0 e 1)");
            ImGui::BulletText("light position indice x y z");
            ImGui::BulletText("light direction indice x y z (Spot/Directional)");
            ImGui::BulletText("light preset neutral|warm|cool");
            ImGui::BulletText("render quality fast|balanced|high");
            ImGui::TreePop();
        }
    }

    ImGui::Separator();
    ImGui::Text("Entrada de comando");
    const bool submitByEnter = ImGui::InputText("##runtime_command", command, sizeof(command),
        ImGuiInputTextFlags_EnterReturnsTrue);
    if (submitByEnter) execute();
    ImGui::SameLine();
    if (ImGui::Button("Executar") && command[0] != '\\0') execute();
    ImGui::SameLine();
    if (ImGui::Button("Anterior") && !commandHistory.empty()) {
        if (historyIndex < 0) historyIndex = (int)commandHistory.size()-1;
        else if (historyIndex > 0) --historyIndex;
        std::snprintf(command, sizeof(command), "%s", commandHistory[historyIndex].c_str()); focusInput = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Proximo") && historyIndex >= 0) {
        if (historyIndex+1 < (int)commandHistory.size()) { ++historyIndex; std::snprintf(command,sizeof(command),"%s",commandHistory[historyIndex].c_str()); }
        else { historyIndex=-1; command[0]=0; }
        focusInput = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Limpar historico")) output.clear();
    if (focusInput) {
        ImGui::SetKeyboardFocusHere(-1);
        focusInput = false;
    }

    ImGui::Separator();
    ImGui::Text("Historico e mensagens");
    ImGui::BeginChild("##runtime_console_log", ImVec2(0, 145), true);
    ImGui::TextUnformatted(output.c_str());
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4.0f)
        ImGui::SetScrollHereY(1.0f);
    ImGui::EndChild();
    ImGui::End();
}

// Rasteriza os eixos do mundo em uma copia do framebuffer para exportacao PNG.
// O buffer do ray tracer usa origem no canto inferior esquerdo, como a camera.
inline void setExportPixel(std::vector<uint8_t>& pixels, int w, int h, int x, int y,
                           uint8_t r, uint8_t g, uint8_t b) {
    if (x < 0 || x >= w || y < 0 || y >= h) return;
    const size_t i = (static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 3u;
    if (i + 2 >= pixels.size()) return;
    pixels[i] = r; pixels[i+1] = g; pixels[i+2] = b;
}

inline void drawExportLine(std::vector<uint8_t>& pixels, int w, int h,
                            int x0, int y0, int x1, int y1,
                            uint8_t r, uint8_t g, uint8_t b) {
    // Limita os extremos antes do Bresenham para evitar percursos excessivos.
    x0 = std::max(0, std::min(w - 1, x0)); x1 = std::max(0, std::min(w - 1, x1));
    y0 = std::max(0, std::min(h - 1, y0)); y1 = std::max(0, std::min(h - 1, y1));
    const int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    const int dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        setExportPixel(pixels, w, h, x0, y0, r, g, b);
        if (x0 == x1 && y0 == y1) break;
        const int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

inline std::vector<uint8_t> makePNGExportPixels(const AppState& app) {
    std::vector<uint8_t> output = app.pixels;
    const int w = app.camera.W, h = app.camera.H;
    if (!app.exportWorldAxes || w <= 0 || h <= 0 ||
        output.size() != static_cast<size_t>(w) * static_cast<size_t>(h) * 3u) return output;
    auto project = [&](const Vec3& p, int& x, int& y) {
        float nx, ny;
        if (!app.camera.projectWorldPoint(p, nx, ny) || nx < 0.0f || nx > 1.0f || ny < 0.0f || ny > 1.0f) return false;
        x = static_cast<int>(std::lround(nx * (w - 1)));
        y = static_cast<int>(std::lround(ny * (h - 1)));
        return true;
    };
    int ox, oy;
    const Vec3 origin(0,0,0);
    if (!project(origin, ox, oy)) return output;
    const Vec3 directions[3] = {Vec3(1,0,0), Vec3(0,1,0), Vec3(0,0,1)};
    const uint8_t colors[3][3] = {{245,75,75},{80,225,115},{80,160,255}};
    for (int axis = 0; axis < 3; ++axis) {
        int ex, ey;
        if (!project(origin + directions[axis] * 2.5f, ex, ey)) continue;
        drawExportLine(output, w, h, ox, oy, ex, ey,
                       colors[axis][0], colors[axis][1], colors[axis][2]);
        for (int yy = -2; yy <= 2; ++yy)
            for (int xx = -2; xx <= 2; ++xx)
                if (xx*xx + yy*yy <= 4)
                    setExportPixel(output, w, h, ex+xx, ey+yy,
                                   colors[axis][0], colors[axis][1], colors[axis][2]);
    }
    for (int yy = -3; yy <= 3; ++yy)
        for (int xx = -3; xx <= 3; ++xx)
            if (xx*xx + yy*yy <= 9)
                setExportPixel(output, w, h, ox+xx, oy+yy, 255,235,90);
    return output;
}

// ---------- Painel principal (chamado a cada frame) ----------
inline void drawGUI(AppState& app) {
    static char exportStatus[128] = "Nenhuma imagem exportada nesta sessão.";
    // -------- Painel 1: Câmera --------
    ImGui::Begin("Camera (req 2.1, 2.2, 3.1)");

    if (ImGui::CollapsingHeader("Parametros de visao", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (DragVec3("Eye",   app.camera.eye, 0.05f)) app.needsRedraw = true;
        if (ImGui::IsItemActive()) app.quickPreview = true;
        if (DragVec3("At",    app.camera.at,  0.05f)) app.needsRedraw = true;
        if (ImGui::IsItemActive()) app.quickPreview = true;
        if (DragVec3("Up",    app.camera.up,  0.05f)) app.needsRedraw = true;
        if (ImGui::IsItemActive()) app.quickPreview = true;
    }
    if (ImGui::CollapsingHeader("Parametros adicionais", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::DragFloat("d (dist. focal)", &app.camera.d, 0.01f, 0.05f, 10.0f))
            app.needsRedraw = true;

        float w = app.camera.xmax - app.camera.xmin;
        float h = app.camera.ymax - app.camera.ymin;
        if (ImGui::DragFloat("largura janela", &w, 0.005f, 0.05f, 5.0f)) {
            float cx = 0.5f*(app.camera.xmin + app.camera.xmax);
            app.camera.xmin = cx - w*0.5f;
            app.camera.xmax = cx + w*0.5f;
            app.needsRedraw = true;
        }
        if (ImGui::DragFloat("altura janela", &h, 0.005f, 0.05f, 5.0f)) {
            float cy = 0.5f*(app.camera.ymin + app.camera.ymax);
            app.camera.ymin = cy - h*0.5f;
            app.camera.ymax = cy + h*0.5f;
            app.needsRedraw = true;
        }
        ImGui::Text("janela = [%.2f,%.2f] x [%.2f,%.2f]",
            app.camera.xmin, app.camera.xmax, app.camera.ymin, app.camera.ymax);
        float bounds[4] = {app.camera.xmin, app.camera.xmax, app.camera.ymin, app.camera.ymax};
        if (ImGui::DragFloat4("xmin / xmax / ymin / ymax", bounds, 0.005f, -5.0f, 5.0f, "%.3f")) {
            if (bounds[0] < bounds[1] && bounds[2] < bounds[3]) {
                app.camera.xmin = bounds[0]; app.camera.xmax = bounds[1];
                app.camera.ymin = bounds[2]; app.camera.ymax = bounds[3];
                app.needsRedraw = true;
            }
        }
    }

    if (ImGui::CollapsingHeader("Zoom (req 3.1.1)", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::Button("Zoom In"))  { app.camera.zoomIn(0.8f);  app.needsRedraw = true; }
        ImGui::SameLine();
        if (ImGui::Button("Zoom Out")) { app.camera.zoomOut(1.25f); app.needsRedraw = true; }
    }

    if (ImGui::CollapsingHeader("Modo de projecao (req 3.1/3.2/3.3)",
                                 ImGuiTreeNodeFlags_DefaultOpen)) {
        int mode = (int)app.camera.mode;
        if (ImGui::RadioButton("Perspectiva",  &mode, 0)) { app.camera.mode = (ProjectionMode)mode; app.vanishingPoints = 0; app.needsRedraw = true; }
        if (ImGui::RadioButton("Ortografica",  &mode, 1)) { app.camera.mode = (ProjectionMode)mode; app.vanishingPoints = 0; app.needsRedraw = true; }
        if (ImGui::RadioButton("Obliqua",      &mode, 2)) { app.camera.mode = (ProjectionMode)mode; app.vanishingPoints = 0; app.needsRedraw = true; }

        if (app.camera.mode == ProjectionMode::Oblique) {
            float ang = app.camera.obliqAngle * 180.0f / (float)M_PI;
            if (ImGui::SliderFloat("angulo obliqua (graus)", &ang, 0.0f, 90.0f)) {
                app.camera.obliqAngle = ang * (float)M_PI / 180.0f;
                app.needsRedraw = true;
            }
            if (ImGui::SliderFloat("fator k (obliqua)", &app.camera.obliqK, 0.0f, 1.5f))
                app.needsRedraw = true;
        }
    }

    if (ImGui::CollapsingHeader("Presets de pontos de fuga (req 3.1.2)", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Text("Modo atual: %s", app.vanishingPoints == 1 ? "1 ponto" : app.vanishingPoints == 2 ? "2 pontos" : app.vanishingPoints == 3 ? "3 pontos" : "Livre / padrao");
        if (ImGui::Button("1 ponto de fuga")) applyPreset1Ponto(app);
        ImGui::SameLine();
        if (ImGui::Button("2 pontos de fuga")) applyPreset2Pontos(app);
        ImGui::SameLine();
        if (ImGui::Button("3 pontos de fuga")) applyPreset3Pontos(app);
        if (ImGui::Button("Camera padrao")) applyPresetPadrao(app);
        ImGui::TextWrapped("1 ponto: frontal; 2 pontos: camera angular; 3 pontos: camera inclinada.");
        ImGui::TextDisabled("Os botoes e camera vanishing usam os mesmos presets.");
    }

    ImGui::End();

    // -------- Painel de demonstracao guiada --------
    {
        static int demoStep = 0;
        static const char* titles[] = {
            "Perspectiva livre",
            "Perspectiva com 1 ponto de fuga",
            "Perspectiva com 2 pontos de fuga",
            "Perspectiva com 3 pontos de fuga",
            "Projecao ortografica",
            "Projecao obliqua"
        };
        static const char* explanations[] = {
            "Camera livre: a orientacao e definida por Eye, At e Up.",
            "Vista frontal: duas familias de arestas paralelas ao plano da imagem nao convergem; a profundidade converge para um ponto.",
            "Vista angular: as direcoes horizontais do mundo convergem para dois pontos; as verticais permanecem paralelas.",
            "Vista inclinada: as tres direcoes principais do mundo possuem componentes de profundidade e podem convergir.",
            "Projecao paralela: raios de visao paralelos; o tamanho aparente nao diminui com a distancia.",
            "Projecao obliqua: profundidade e projetada inclinada no plano da imagem."
        };
        ImGui::Begin("Demonstracao guiada");
        ImGui::Text("Etapa %d de %d", demoStep + 1, 6);
        ImGui::Separator();
        ImGui::TextWrapped("%s", titles[demoStep]);
        ImGui::TextWrapped("%s", explanations[demoStep]);
        if (ImGui::Button("Anterior") && demoStep > 0) {
            --demoStep;
            applyDemoStep(app, demoStep);
        }
        ImGui::SameLine();
        if (ImGui::Button("Proxima") && demoStep < 5) {
            ++demoStep;
            applyDemoStep(app, demoStep);
        }
        ImGui::SameLine();
        if (ImGui::Button("Reiniciar demonstracao")) {
            demoStep = 0;
            applyDemoStep(app, demoStep);
        }
        ImGui::TextDisabled("A demonstracao altera somente a camera, nao modifica objetos, materiais ou luzes.");
        ImGui::End();
    }

    // -------- Painel 2: Render --------
    ImGui::Begin("Render (req 6, 7)");
    ImGui::Text("Visualizacao de coordenadas");
    ImGui::Checkbox("Mostrar origem e eixos X/Y/Z", &app.showWorldAxes);
    ImGui::Checkbox("Mostrar grade do plano XZ", &app.showWorldGrid);
    ImGui::TextDisabled("Grade no plano Y=0, com espacamento de 1 unidade; apenas referencia visual.");
    ImGui::TextDisabled("As sobreposicoes nao alteram a geometria, o ray casting ou a selecao.");
    ImGui::Separator();
    ImGui::Text("Presets de qualidade");
    if (ImGui::Button("Rapido")) applyRenderQuality(app, "fast");
    ImGui::SameLine();
    if (ImGui::Button("Equilibrado")) applyRenderQuality(app, "balanced");
    ImGui::SameLine();
    if (ImGui::Button("Alta qualidade")) applyRenderQuality(app, "high");
    ImGui::TextDisabled("Rapido: 500/AA1 | Equilibrado: 800/AA2 | Alto: 1000/AA3");
    ImGui::Separator();
    ImGui::Text("Resolucao: %d x %d", app.camera.W, app.camera.H);
    int res = app.camera.W;
    if (ImGui::SliderInt("Resolucao", &res, 500, 1600, "%d px")) {
        app.camera.W = app.camera.H = res;
        app.pixels.assign(res*res*3, 255);
        app.needsRedraw = true;
    }
    if (ImGui::IsItemActive()) app.quickPreview = true;
    if (ImGui::SliderInt("AA (amostras/axis)", &app.aaSamples, 1, 4))
        app.needsRedraw = true;
    if (ImGui::IsItemActive()) app.quickPreview = true;

    ImGui::Checkbox("Auto redraw", &app.autoRedraw);
    ImGui::SameLine();
    if (ImGui::Button("Redesenhar agora")) app.needsRedraw = true;
    ImGui::Separator();
    ImGui::Checkbox("Incluir eixos do mundo no PNG", &app.exportWorldAxes);
    ImGui::TextDisabled("A exportacao usa uma copia; a imagem renderizada permanece limpa.");
    if (ImGui::Button("Salvar imagem PNG (raycast_render.png)")) {
        const std::vector<uint8_t> exportPixels = makePNGExportPixels(app);
        const int saved = savePNG("raycast_render.png",
            app.camera.W, app.camera.H, 3, exportPixels.data(), app.camera.W * 3);
        if (saved) {
            std::snprintf(exportStatus, sizeof(exportStatus), "Imagem PNG salva com sucesso.");
        } else {
            std::snprintf(exportStatus, sizeof(exportStatus), "Falha ao salvar PNG.");
        }
    }
    ImGui::TextWrapped("%s", exportStatus);

    ImGui::Text("Ultimo render: %.1f ms", app.lastRenderMs);
    if (!app.renderError.empty()) ImGui::TextWrapped("Renderizacao: %s", app.renderError.c_str());
    ImGui::End();

    // -------- Painel 3: Luzes --------
    ImGui::Begin("Luzes (req 1.5)");
    // Presets alteram cor/intensidade e preservam tipo, posicao e direcao.
    if (ImGui::Button("Luz neutra")) {
        for (auto& L : app.scene.lights) {
            if (L.type == LightType::Ambient) L.color = Vec3(0.22f, 0.22f, 0.24f);
            else { L.color = Vec3(1.0f, 0.96f, 0.90f); L.intensity = std::min(5.0f, std::max(0.1f, L.intensity)); }
        }
        app.needsRedraw = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Luz quente")) {
        for (auto& L : app.scene.lights) {
            if (L.type == LightType::Ambient) L.color = Vec3(0.28f, 0.16f, 0.08f);
            else { L.color = Vec3(1.0f, 0.62f, 0.30f); L.intensity = std::min(5.0f, std::max(0.1f, L.intensity * 1.15f)); }
        }
        app.needsRedraw = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Luz fria")) {
        for (auto& L : app.scene.lights) {
            if (L.type == LightType::Ambient) L.color = Vec3(0.10f, 0.16f, 0.28f);
            else { L.color = Vec3(0.48f, 0.70f, 1.0f); L.intensity = std::min(5.0f, std::max(0.1f, L.intensity)); }
        }
        app.needsRedraw = true;
    }
    ImGui::TextDisabled("Presets preservam tipo, posicao, direcao e atenuacao das luzes.");
    ImGui::Separator();
    for (int i = 0; i < (int)app.scene.lights.size(); ++i) {
        auto& L = app.scene.lights[i];
        ImGui::PushID(i);
        const char* tname = "?";
        switch (L.type) {
            case LightType::Point:       tname = "Point";       break;
            case LightType::Spot:        tname = "Spot";        break;
            case LightType::Directional: tname = "Directional"; break;
            case LightType::Ambient:     tname = "Ambient";     break;
        }
        if (ImGui::TreeNode(tname)) {
            bool lightChanged = DragColor("cor", L.color);
            if (L.type != LightType::Ambient) {
                lightChanged |= ImGui::DragFloat("intensidade", &L.intensity, 0.01f, 0.0f, 5.0f);
                if (L.type != LightType::Directional) {
                    lightChanged |= DragVec3("posicao", L.position, 0.02f);
                    lightChanged |= ImGui::DragFloat("att a", &L.attA, 0.01f, 0.0f, 2.0f);
                    lightChanged |= ImGui::DragFloat("att b", &L.attB, 0.001f, 0.0f, 0.5f);
                    lightChanged |= ImGui::DragFloat("att c", &L.attC, 0.0001f, 0.0f, 0.01f);
                }
                if (L.type == LightType::Spot || L.type == LightType::Directional) {
                    lightChanged |= DragVec3("direcao", L.direction, 0.02f);
                }
                if (L.type == LightType::Spot) {
                    lightChanged |= ImGui::SliderFloat("cosInner", &L.cosInner, 0.0f, 1.0f);
                    lightChanged |= ImGui::SliderFloat("cosOuter", &L.cosOuter, 0.0f, 1.0f);
                }
            }
            ImGui::TreePop();
            if (lightChanged) app.needsRedraw = true;
        }
        ImGui::PopID();
    }
    ImGui::End();

    // -------- Painel 4: Objetos + Pick + Materiais --------
    ImGui::Begin("Objetos (req 1.3, 1.4, 5.1)");
    ImGui::Text("Clique na imagem para selecionar (pick)");
    if (app.selectedId >= 0) {
        ImGui::TextColored(ImVec4(1,1,0,1), "Selecionado: primitiva %d", app.selectedId);
        ImGui::SameLine();
        if (ImGui::SmallButton("limpar")) app.selectedId = -1;
    } else {
        ImGui::TextDisabled("Nada selecionado");
    }
    if (ImGui::Checkbox("Destacar selecionado", &app.showHighlight)) app.needsRedraw = true;
    ImGui::Text("Ultimo pick: (%d,%d) em %.2f ms", app.pickX, app.pickY, app.lastPickMs);

    ImGui::Separator();
    for (int i = 0; i < (int)app.scene.prims.size(); ++i) {
        auto& P = app.scene.prims[i];
        ImGui::PushID(1000 + i);
        const char* pname = "?";
        switch (P.type) {
            case PrimType::Sphere:   pname = "Esfera";   break;
            case PrimType::Cylinder: pname = "Cilindro"; break;
            case PrimType::Cone:     pname = "Cone";     break;
            case PrimType::Mesh:     pname = "Malha";    break;
            case PrimType::Plane:    pname = "Plano";    break;
        }
        bool sel = (app.selectedId == i);
        char label[128];
        std::snprintf(label, sizeof(label), "[%d] %s", i, pname);
        if (ImGui::Selectable(label, sel))
            app.selectedId = i;
        ImGui::PopID();
    }

    if (app.selectedId >= 0 && app.selectedId < (int)app.scene.prims.size()) {
        auto& P = app.scene.prims[app.selectedId];
        ImGui::Separator();
        
        // Controles de Posicao Absoluta (Gizmo de translação manual)
        static Vec3 pos(2.0f, 0.0f, 2.0f);
        static int lastPositionPrim = -1;
        if (lastPositionPrim != app.selectedId) {
            // Carrega a translação do objeto recém-selecionado.
            pos = Vec3(P.transform.m[12], P.transform.m[13], P.transform.m[14]);
            lastPositionPrim = app.selectedId;
        }
        if (ImGui::CollapsingHeader("Posicao Absoluta (Mover Objeto)", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (DragVec3("Posicao XYZ", pos, 0.05f)) {
                // Altera somente a translação, preservando rotação e escala.
                P.transform.m[12] = pos.x;
                P.transform.m[13] = pos.y;
                P.transform.m[14] = pos.z;
                P.bake();
                app.needsRedraw = true;
            }
        }

        if (ImGui::TreeNode("Diagnostico de coordenadas do mundo")) {
            ImGui::Text("Translacao mundial: X %.3f | Y %.3f | Z %.3f",
                        P.transform.m[12], P.transform.m[13], P.transform.m[14]);
            if (!P.transformValid) {
                ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.30f, 1.0f),
                                   "Transformacao invalida ou singular.");
            } else if (P.type == PrimType::Plane) {
                ImGui::TextDisabled("Plano: AABB nao representa uma extensao finita.");
            } else {
                Vec3 boundsMin, boundsMax;
                P.computeAABB(boundsMin, boundsMax);
                const bool finiteBounds =
                    std::isfinite(boundsMin.x) && std::isfinite(boundsMin.y) && std::isfinite(boundsMin.z) &&
                    std::isfinite(boundsMax.x) && std::isfinite(boundsMax.y) && std::isfinite(boundsMax.z) &&
                    boundsMin.x <= boundsMax.x && boundsMin.y <= boundsMax.y && boundsMin.z <= boundsMax.z;
                if (finiteBounds) {
                    ImGui::Text("AABB minimo: (%.3f, %.3f, %.3f)", boundsMin.x, boundsMin.y, boundsMin.z);
                    ImGui::Text("AABB maximo: (%.3f, %.3f, %.3f)", boundsMax.x, boundsMax.y, boundsMax.z);
                    const bool firstOctant = boundsMin.x >= -1e-5f &&
                                             boundsMin.y >= -1e-5f &&
                                             boundsMin.z >= -1e-5f;
                    if (firstOctant)
                        ImGui::TextColored(ImVec4(0.35f, 0.90f, 0.45f, 1.0f),
                                           "Dentro do primeiro octante (AABB).");
                    else
                        ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.30f, 1.0f),
                                           "AABB cruza ou ultrapassa um eixo negativo.");
                } else {
                    ImGui::TextDisabled("Limites indisponiveis para esta geometria.");
                }
            }
            ImGui::TextDisabled("AABB = caixa alinhada aos eixos que envolve a geometria transformada.");
            ImGui::TreePop();
        }
        
        ImGui::Separator();
        ImGui::Text("Material da primitiva:");
        for (int m = 0; m < (int)app.scene.materials.size(); ++m) {
            const auto& M = app.scene.materials[m];
            ImGui::PushID(2000 + m);
            char mlbl[128];
            std::snprintf(mlbl, sizeof(mlbl), "mat %d  kd=(%.2f,%.2f,%.2f) refl=%.2f tex=%d",
                m, M.kd.x, M.kd.y, M.kd.z, M.reflectivity, M.textureId);
            if (ImGui::RadioButton(mlbl, P.materialId == m)) {
                P.materialId = m;
                app.needsRedraw = true;
            }
            ImGui::PopID();
        }

        ImGui::Separator();
        if (P.materialId >= 0 && P.materialId < (int)app.scene.materials.size()) {
            Material& selectedMaterial = app.scene.materials[P.materialId];
            if (ImGui::TreeNode("Editar material selecionado")) {
                ImGui::Text("Material %d aplicado ao objeto %d", P.materialId, app.selectedId);
                bool materialChanged = false;
                materialChanged |= DragColor("Ambiente (Ka)", selectedMaterial.ka);
                materialChanged |= DragColor("Difuso (Kd)", selectedMaterial.kd);
                materialChanged |= DragColor("Especular (Ks)", selectedMaterial.ks);
                materialChanged |= ImGui::SliderFloat("Brilho (shininess)", &selectedMaterial.shininess, 1.0f, 1024.0f, "%.0f");
                materialChanged |= ImGui::SliderFloat("Reflexao", &selectedMaterial.reflectivity, 0.0f, 1.0f, "%.2f");
                ImGui::Text("Textura: %s", selectedMaterial.textureId >= 0 ? "aplicada" : "nenhuma");
                if (materialChanged) app.needsRedraw = true;
                ImGui::TreePop();
            }
        } else {
            ImGui::TextDisabled("O objeto selecionado nao possui um material valido.");
        }

        ImGui::Separator();
        ImGui::Text("Transformacoes (req 1.4)");
        // Botões para empilhar transformações sobre a primitiva selecionada
        static float tx=0.1f, ty=0.0f, tz=0.0f;
        static float ang=15.0f;
        static Vec3  axis {0.0f, 1.0f, 0.0f};
        static float sx=1.05f, sy=1.05f, sz=1.05f;
        static float shearK = 0.1f;
        static Vec3  mirN {0.0f, 1.0f, 1.0f};
        static float mirD = -1.0f;

        if (ImGui::TreeNode("Transladar")) {
            ImGui::DragFloat("x##t", &tx, 0.01f, -1.0f, 1.0f);
            ImGui::DragFloat("y##t", &ty, 0.01f, -1.0f, 1.0f);
            ImGui::DragFloat("z##t", &tz, 0.01f, -1.0f, 1.0f);
            if (ImGui::Button("aplicar translacao")) {
                P.transform = Mat4::translation(Vec3(tx,ty,tz)) * P.transform;
                P.bake(); app.needsRedraw = true;
            }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Rotacionar")) {
            ImGui::DragFloat("ang (graus)", &ang, 0.5f, -180.0f, 180.0f);
            DragVec3("eixo", axis, 0.01f);
            if (ImGui::Button("aplicar rotacao arbitraria (quaternion)")) {
                P.transform = rotateArbitrary(axis, ang * (float)M_PI/180.0f) * P.transform;
                P.bake(); app.needsRedraw = true;
            }
            ImGui::SameLine();
            if (ImGui::Button("rot X")) { P.transform = Mat4::rotateX(ang*(float)M_PI/180.0f)*P.transform; P.bake(); app.needsRedraw=true; }
            ImGui::SameLine();
            if (ImGui::Button("rot Y")) { P.transform = Mat4::rotateY(ang*(float)M_PI/180.0f)*P.transform; P.bake(); app.needsRedraw=true; }
            ImGui::SameLine();
            if (ImGui::Button("rot Z")) { P.transform = Mat4::rotateZ(ang*(float)M_PI/180.0f)*P.transform; P.bake(); app.needsRedraw=true; }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Escalar")) {
            ImGui::DragFloat("sx", &sx, 0.01f, 0.05f, 3.0f);
            ImGui::DragFloat("sy", &sy, 0.01f, 0.05f, 3.0f);
            ImGui::DragFloat("sz", &sz, 0.01f, 0.05f, 3.0f);
            if (ImGui::Button("aplicar escala")) {
                P.transform = Mat4::scale(Vec3(sx,sy,sz)) * P.transform;
                P.bake(); app.needsRedraw = true;
            }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Cisalhamento (+0.5)")) {
            ImGui::DragFloat("k (x+=k*y)", &shearK, 0.01f, -1.0f, 1.0f);
            if (ImGui::Button("aplicar cisalhamento")) {
                P.transform = Mat4::shear(shearK, 0, 0, 0, 0, 0) * P.transform;
                P.bake(); app.needsRedraw = true;
            }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Espelho em plano (+0.5)")) {
            DragVec3("normal do plano", mirN, 0.01f);
            ImGui::DragFloat("d (n.p + d = 0)", &mirD, 0.05f, -10.0f, 10.0f);
            if (ImGui::Button("aplicar espelho")) {
                P.transform = Mat4::mirrorPlane(mirN, mirD) * P.transform;
                P.bake(); app.needsRedraw = true;
            }
            ImGui::TreePop();
        }
        if (ImGui::Button("resetar transformacao (identidade)")) {
            P.transform = Mat4();
            P.bake(); app.needsRedraw = true;
        }
    }
    ImGui::End();

    // -------- Painel 5: Sobre / Debug --------
    ImGui::Begin("Sobre / Debug");
    ImGui::Text("Computacao Grafica — Trabalho Final");
    ImGui::Separator();
    ImGui::Text("Primitivas: %zu", app.scene.prims.size());
    ImGui::Text("Materiais:  %zu", app.scene.materials.size());
    ImGui::Text("Luzes:      %zu", app.scene.lights.size());
    ImGui::Text("Texturas:   %zu", app.scene.textures.textures.size());
    ImGui::Separator();
    ImGui::Text("Picking: objeto %d", app.selectedId);
    ImGui::Text("Pixel selecionado: (%d, %d)", app.pickX, app.pickY);
    ImGui::Text("Tempo do picking: %.3f ms", app.lastPickMs);
    ImGui::Separator();
    ImGui::Text("Controles:");
    ImGui::BulletText("Clique na imagem para pick");
    ImGui::BulletText("Arraste com botao direito para orbitar a camera");
    ImGui::BulletText("Scroll do mouse: zoom in/out");
    ImGui::End();

    drawCommandConsole(app);
}