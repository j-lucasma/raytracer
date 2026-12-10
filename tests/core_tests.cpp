#include "../src/camera.h"
#include "../src/mat4.h"
#include "../src/primitives.h"
#include "../src/renderer.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <limits>
#include "../src/scene.h"

static bool finiteVec(const Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
static bool near(float a, float b, float eps = 1e-4f) {
    return std::abs(a - b) <= eps;
}

int main() {
    // Raios com direcao nula, nao finita ou magnitude extrema.
    {
        Ray zeroDirection(Vec3(0, 0, 0), Vec3(0, 0, 0));
        Ray nanDirection(Vec3(0, 0, 0),
                         Vec3(std::numeric_limits<float>::quiet_NaN(), 1, 0));
        Ray hugeDirection(Vec3(0, 0, 0),
                          Vec3(std::numeric_limits<float>::max(),
                               std::numeric_limits<float>::max(), 0));
        assert(!zeroDirection.valid());
        assert(!nanDirection.valid());
        assert(hugeDirection.valid());
        assert(finiteVec(hugeDirection.dir));
        assert(near(hugeDirection.dir.length(), 1.0f));

        Primitive rayTarget;
        rayTarget.bake();
        HitRecord invalidRayHit;
        assert(!rayTarget.intersect(zeroDirection, invalidRayHit));
        assert(!rayTarget.intersect(nanDirection, invalidRayHit));
    }

    Camera camera;
    Vec3 u, v, w;
    camera.basis(u, v, w);
    assert(finiteVec(u) && finiteVec(v) && finiteVec(w));
    assert(near(u.length(), 1.0f));
    assert(near(v.length(), 1.0f));
    assert(near(w.length(), 1.0f));
    assert(std::abs(dot(u, v)) < 1e-4f);
    assert(std::abs(dot(u, w)) < 1e-4f);
    assert(std::abs(dot(v, w)) < 1e-4f);

    // Projecao de coordenadas do mundo deve ser finita nos tres modos.
    {
        Camera projection;
        projection.eye = Vec3(0, 0, 5);
        projection.at = Vec3(0, 0, 0);
        projection.up = Vec3(0, 1, 0);
        projection.xmin = projection.ymin = -1.0f;
        projection.xmax = projection.ymax = 1.0f;
        float px = -1.0f, py = -1.0f;
        for (ProjectionMode mode : {ProjectionMode::Perspective,
                                    ProjectionMode::Orthographic,
                                    ProjectionMode::Oblique}) {
            projection.mode = mode;
            assert(projection.projectWorldPoint(Vec3(0,0,0), px, py));
            assert(std::isfinite(px) && std::isfinite(py));
        }
        projection.mode = ProjectionMode::Perspective;
        assert(!projection.projectWorldPoint(Vec3(0,0,8), px, py)); // atras da camera
        projection.xmax = projection.xmin;
        assert(!projection.projectWorldPoint(Vec3(0,0,0), px, py)); // janela degenerada
    }

    for (ProjectionMode mode : {ProjectionMode::Perspective,
                                ProjectionMode::Orthographic,
                                ProjectionMode::Oblique}) {
        camera.mode = mode;
        Ray ray = camera.primaryRay(400, 400);
        assert(finiteVec(ray.origin) && finiteVec(ray.dir));
        assert(near(ray.dir.length(), 1.0f));
    }

    // Modos de perspectiva de 1, 2 e 3 pontos de fuga.
    {
        Camera vp;
        vp.at = Vec3(0, 0, 0);
        vp.eye = Vec3(0, 0, 5);
        vp.up = Vec3(0, 1, 0);
        Vec3 bu, bv, bw;
        assert(vp.setPerspectivePoints(1));
        vp.basis(bu, bv, bw);
        assert(std::abs(dot(Vec3(1,0,0), bw)) < 1e-4f);
        assert(std::abs(dot(Vec3(0,1,0), bw)) < 1e-4f);
        assert(std::abs(dot(Vec3(0,0,1), bw)) > 0.99f);
        assert(vp.mode == ProjectionMode::Perspective);

        assert(vp.setPerspectivePoints(2, 35.0f, 25.0f));
        vp.basis(bu, bv, bw);
        assert(std::abs(dot(Vec3(0,1,0), bw)) < 1e-4f);
        assert(std::abs(dot(Vec3(1,0,0), bw)) > 1e-3f);
        assert(std::abs(dot(Vec3(0,0,1), bw)) > 1e-3f);

        assert(vp.setPerspectivePoints(3, 35.0f, 25.0f));
        vp.basis(bu, bv, bw);
        assert(std::abs(dot(Vec3(1,0,0), bw)) > 1e-3f);
        assert(std::abs(dot(Vec3(0,1,0), bw)) > 1e-3f);
        assert(std::abs(dot(Vec3(0,0,1), bw)) > 1e-3f);
        Ray centerRay = vp.primaryRay(vp.W/2, vp.H/2);
        assert(finiteVec(centerRay.origin) && finiteVec(centerRay.dir));
        assert(!vp.setPerspectivePoints(4));
        Vec3 oldEye = vp.eye;
        assert(!vp.setPerspectivePoints(3, 90.0f, 20.0f));
        assert(near(vp.eye.x, oldEye.x) && near(vp.eye.y, oldEye.y) && near(vp.eye.z, oldEye.z));
    }

    // Casos degenerados devem continuar produzindo raios finitos.
    camera.eye = camera.at;
    camera.up = Vec3(0, 0, 1);
    camera.mode = ProjectionMode::Perspective;
    Ray degenerateRay = camera.primaryRay(10, 10);
    assert(finiteVec(degenerateRay.origin) && finiteVec(degenerateRay.dir));
    assert(near(degenerateRay.dir.length(), 1.0f));

    camera.eye = Vec3(0, 0, 5);
    camera.at = Vec3(0, 0, 0);
    camera.up = Vec3(0, 0, 1); // Up paralelo a direcao de visao
    camera.basis(u, v, w);
    assert(finiteVec(u) && finiteVec(v) && finiteVec(w));
    assert(near(u.length(), 1.0f) && near(v.length(), 1.0f));

    // Reflexao em plano arbitrario: pontos do plano permanecem invariantes.
    const Vec3 normal(0, 1, 1);
    const float d = -2.0f;
    Mat4 mirror = Mat4::mirrorPlane(normal, d);
    Vec3 pointOnPlane(1.0f, 1.0f, 1.0f); // y + z - 2 = 0
    Vec3 reflectedOnPlane = mirror.transformPoint(pointOnPlane);
    assert(near(reflectedOnPlane.x, pointOnPlane.x));
    assert(near(reflectedOnPlane.y, pointOnPlane.y));
    assert(near(reflectedOnPlane.z, pointOnPlane.z));

    // Uma reflexao aplicada duas vezes deve recuperar o ponto original.
    Vec3 point(0.5f, 0.2f, 0.7f);
    Vec3 twice = mirror.transformPoint(mirror.transformPoint(point));
    assert(near(twice.x, point.x));
    assert(near(twice.y, point.y));
    assert(near(twice.z, point.z));


    // Intersecoes analiticas e transformacoes de primitivas.
    {
        Primitive sphere;
        sphere.type = PrimType::Sphere;
        sphere.center = Vec3(0, 0, 0);
        sphere.radius = 1.0f;
        sphere.transform = Mat4::translation(Vec3(2, 2, 2));
        sphere.bake();

        Ray hitRay(Vec3(2, 2, 5), Vec3(0, 0, -1));
        HitRecord hit;
        assert(sphere.intersect(hitRay, hit));
        assert(near(hit.t, 2.0f));
        assert(near(hit.point.x, 2.0f) && near(hit.point.y, 2.0f));
        assert(near(hit.point.z, 3.0f));
        assert(finiteVec(hit.normal));

        Ray missRay(Vec3(5, 5, 5), Vec3(0, 0, -1));
        HitRecord miss;
        assert(!sphere.intersect(missRay, miss));

        // Transformacoes singulares ou nao finitas nao podem ser tratadas
        // como identidade pelo cache de inversao.
        Primitive collapsed;
        collapsed.type = PrimType::Sphere;
        collapsed.transform = Mat4::scale(Vec3(1.0f, 0.0f, 1.0f));
        collapsed.bake();
        HitRecord collapsedHit;
        assert(!collapsed.transformValid);
        assert(!collapsed.intersect(hitRay, collapsedHit));

        Primitive nonFiniteTransform;
        nonFiniteTransform.transform.m[0] = std::numeric_limits<float>::quiet_NaN();
        nonFiniteTransform.bake();
        HitRecord nonFiniteHit;
        assert(!nonFiniteTransform.transformValid);
        assert(!nonFiniteTransform.intersect(hitRay, nonFiniteHit));

        Vec3 mn, mx;
        sphere.computeAABB(mn, mx);
        assert(near(mn.x, 1.0f) && near(mx.x, 3.0f));
        assert(near(mn.y, 1.0f) && near(mx.y, 3.0f));
        assert(near(mn.z, 1.0f) && near(mx.z, 3.0f));
    }

    {
        Primitive cylinder;
        cylinder.type = PrimType::Cylinder;
        cylinder.center = Vec3(0, 0, 0);
        cylinder.radius = 1.0f;
        cylinder.height = 2.0f;
        cylinder.transform = Mat4::translation(Vec3(2, 1, 2));
        cylinder.bake();

        Ray ray(Vec3(4, 2, 2), Vec3(-1, 0, 0));
        HitRecord hit;
        assert(cylinder.intersect(ray, hit));
        assert(near(hit.point.x, 3.0f));
        assert(near(hit.point.y, 2.0f));
        assert(near(hit.point.z, 2.0f));
    }

    {
        Primitive cone;
        cone.type = PrimType::Cone;
        cone.center = Vec3(0, 0, 0);
        cone.radius = 1.0f;
        cone.height = 2.0f;
        cone.transform = Mat4::translation(Vec3(2, 1, 2));
        cone.bake();

        Ray ray(Vec3(2, 2, 5), Vec3(0, 0, -1));
        HitRecord hit;
        assert(cone.intersect(ray, hit));
        assert(finiteVec(hit.normal));
    }

    // Picking e sombras: os raios de selecao e oclusao devem respeitar intersecoes.
    {
        Scene pickScene;
        pickScene.materials.push_back(Material());
        Primitive target;
        target.type = PrimType::Sphere;
        target.center = Vec3(0, 0, 0);
        target.radius = 1.0f;
        target.materialId = 0;
        pickScene.addPrimitive(target);

        Camera pickCamera;
        pickCamera.W = 100; pickCamera.H = 100;
        pickCamera.eye = Vec3(0, 0, 5);
        pickCamera.at = Vec3(0, 0, 0);
        pickCamera.up = Vec3(0, 1, 0);
        pickCamera.xmin = -1; pickCamera.xmax = 1;
        pickCamera.ymin = -1; pickCamera.ymax = 1;
        Renderer pickRenderer(pickScene, pickCamera);
        assert(pickRenderer.pick(50, 50) == 0);
        assert(pickRenderer.pick(0, 0) == -1);

        // Referencia de material ausente deve ser ignorada sem acessar memoria invalida.
        Scene invalidMaterialScene;
        Primitive invalidMaterialTarget = target;
        invalidMaterialTarget.materialId = 7;
        invalidMaterialScene.addPrimitive(invalidMaterialTarget);
        Renderer safeRenderer(invalidMaterialScene, pickCamera);
        assert(safeRenderer.pick(50, 50) == -1);
        Vec3 background = safeRenderer.trace(pickCamera.primaryRay(50, 50), 0);
        assert(finiteVec(background));

        Scene shadowScene;
        Primitive blocker;
        blocker.type = PrimType::Sphere;
        blocker.center = Vec3(0, 0, 2);
        blocker.radius = 0.5f;
        shadowScene.addPrimitive(blocker);
        Renderer shadowRenderer(shadowScene, pickCamera);
        assert(shadowRenderer.inShadow(Vec3(0,0,0), Vec3(0,0,1), Vec3(0,0,4), 4.0f));
        assert(!shadowRenderer.inShadow(Vec3(0,0,0), Vec3(0,0,1), Vec3(0,0,4), 1.0f));
        assert(!shadowRenderer.inShadow(Vec3(3,0,0), Vec3(0,0,1), Vec3(3,0,4), 4.0f));

        Scene emptyScene;
        Renderer emptyRenderer(emptyScene, pickCamera);
        const std::vector<uint8_t> tinyImage = emptyRenderer.render(8, 8);
        assert(tinyImage.size() == 8u * 8u * 3u);

        // Dimensoes invalidas ou acima do limite seguro nao devem alocar
        // buffers nem provocar overflow no calculo do framebuffer.
        assert(emptyRenderer.render(0, 8).empty());
        assert(emptyRenderer.render(8, 0).empty());
        assert(emptyRenderer.render(-1, 8).empty());
        assert(emptyRenderer.render(50000, 50000).empty());

        // O limite de AA da API central deve ser aplicado mesmo sem GUI.
        Renderer boundedAA(emptyScene, pickCamera);
        boundedAA.aaSamples = 1000000;
        const std::vector<uint8_t> boundedImage = boundedAA.render(2, 2);
        assert(boundedImage.size() == 2u * 2u * 3u);
    }


    // Importacao OBJ: triangulacao, indices relativos e falha transacional.
    {
        Scene objScene;
        const std::string validPath = "core_test_valid.obj";
        const std::string invalidPath = "core_test_invalid.obj";
        const std::string malformedPath = "core_test_malformed.obj";
        const std::string nonFinitePath = "core_test_nonfinite.obj";

        {
            std::ofstream file(validPath);
            file << "v 0 0 0\nv 2 0 0\nv 2 2 0\nv 0 2 0\n";
            file << "vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\n";
            file << "f -4/-4 -3/-3 -2/-2 -1/-1\n";
        }
        std::vector<Triangle> mesh;
        Triangle sentinel;
        sentinel.v0 = Vec3(42, 43, 44);
        mesh.push_back(sentinel);
        assert(objScene.loadOBJ(validPath, mesh, 2.0f));
        assert(mesh.size() == 3); // sentinela + dois triangulos do quadrilatero
        assert(near(mesh[0].v0.x, 42.0f) && near(mesh[0].v0.y, 43.0f));
        assert(near(mesh[1].v0.z, 0.0f));
        assert(finiteVec(mesh[1].n0) && finiteVec(mesh[2].n2));

        {
            std::ofstream file(invalidPath);
            file << "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 99\n";
        }
        const size_t beforeInvalid = mesh.size();
        assert(!objScene.loadOBJ(invalidPath, mesh));
        assert(mesh.size() == beforeInvalid);
        assert(near(mesh[0].v0.x, 42.0f));

        {
            std::ofstream file(malformedPath);
            file << "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 nope 3\n";
        }
        assert(!objScene.loadOBJ(malformedPath, mesh));
        assert(mesh.size() == beforeInvalid);

        {
            std::ofstream file(nonFinitePath);
            file << "v nan 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
        }
        assert(!objScene.loadOBJ(nonFinitePath, mesh));
        assert(mesh.size() == beforeInvalid);
        assert(!objScene.loadOBJ(validPath, mesh,
                                 std::numeric_limits<float>::infinity()));

        std::remove(validPath.c_str());
        std::remove(invalidPath.c_str());
        std::remove(malformedPath.c_str());
        std::remove(nonFinitePath.c_str());
    }

    std::puts("Core tests passed: camera, projections, reflection, intersections, picking and shadows.");
    return 0;
}
