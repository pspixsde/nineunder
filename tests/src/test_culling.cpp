#include "nu/render/culling.hpp"
#include "nu/render/draw_list.hpp"
#include "nu/render/light_clusters.hpp"
#include "nu/render/mesh.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <random>
#include <set>

using namespace nu;

namespace {

Mat4 testView() {
    return lookAt({3.0f, 4.0f, 12.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f});
}

Mat4 testProjection() {
    return perspectiveVk(glm::radians(60.0f), 1.6f, 0.1f, 500.0f);
}

bool onScreen(const Mat4& viewProj, const Vec3& p) {
    const Vec4 c = viewProj * Vec4{p, 1.0f};
    return c.w > 0.0f && std::abs(c.x) <= c.w && std::abs(c.y) <= c.w && c.z >= 0.0f && c.z <= c.w;
}

/// A grid of quads on the ground, `n` x `n` metres.
void makeGrid(int n, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
    for (int z = 0; z <= n; ++z) {
        for (int x = 0; x <= n; ++x) {
            Vertex v{};
            v.position = {static_cast<float>(x), 0.0f, static_cast<float>(z)};
            vertices.push_back(v);
        }
    }
    const auto row = static_cast<uint32_t>(n + 1);
    for (uint32_t z = 0; z < static_cast<uint32_t>(n); ++z) {
        for (uint32_t x = 0; x < static_cast<uint32_t>(n); ++x) {
            const uint32_t i = z * row + x;
            indices.insert(indices.end(), {i, i + row, i + 1, i + 1, i + row, i + row + 1});
        }
    }
}

/// Fakes just enough of an uploaded mesh for DrawList.
GpuMesh fakeMesh(uint32_t id) {
    GpuMesh mesh;
    mesh.id = id;
    mesh.indexCount = 36;
    mesh.bounds = {Vec3{-0.5f}, Vec3{0.5f}};
    mesh.chunks = {{0, 36, mesh.bounds}};
    return mesh;
}

DrawList::View testDrawView() {
    DrawList::View view;
    view.viewProj = testProjection() * testView();
    view.eye = {3.0f, 4.0f, 12.0f};
    view.lightViewProj = glm::ortho(-40.0f, 40.0f, -40.0f, 40.0f, 0.0f, 160.0f) *
                         glm::lookAt(Vec3{0.0f, 80.0f, 0.1f}, Vec3{0.0f}, Vec3{0.0f, 1.0f, 0.0f});
    view.shadowMapSize = 4096;
    return view;
}

DrawItem drawAt(const GpuMesh& mesh, const Vec3& at) {
    DrawItem item;
    item.mesh = &mesh;
    item.transform = glm::translate(Mat4{1.0f}, at);
    return item;
}

} // namespace

TEST_CASE("a frustum never drops a box that has a visible point") {
    const Mat4 viewProj = testProjection() * testView();
    const Frustum frustum(viewProj);
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> at(-60.0f, 60.0f);
    std::uniform_real_distribution<float> size(0.05f, 6.0f);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    int dropped = 0;
    for (int i = 0; i < 4000; ++i) {
        const Vec3 lo{at(rng), at(rng) * 0.2f, at(rng)};
        const Bounds box{lo, lo + Vec3{size(rng), size(rng), size(rng)}};
        if (frustum.intersects(box)) {
            continue;
        }
        ++dropped;
        for (int k = 0; k < 20; ++k) {
            const Vec3 p = box.min + (box.max - box.min) * Vec3{unit(rng), unit(rng), unit(rng)};
            REQUIRE_FALSE(onScreen(viewProj, p));
        }
    }
    CHECK(dropped > 2000); // it does cull
}

TEST_CASE("a transformed box holds the transformed corners") {
    const Bounds box{{-1.0f, 0.0f, -2.0f}, {2.0f, 3.0f, 1.0f}};
    const Mat4 m = glm::rotate(glm::translate(Mat4{1.0f}, Vec3{4.0f, 1.0f, -3.0f}), 0.9f, glm::normalize(Vec3{1.0f, 2.0f, 0.5f}));
    const Bounds out = transformed(box, m);
    for (int i = 0; i < 8; ++i) {
        const Vec3 corner{(i & 1) ? box.max.x : box.min.x, (i & 2) ? box.max.y : box.min.y, (i & 4) ? box.max.z : box.min.z};
        const Vec3 p = Vec3{m * Vec4{corner, 1.0f}};
        CHECK(glm::all(glm::greaterThanEqual(p, out.min - 1.0e-4f)));
        CHECK(glm::all(glm::lessThanEqual(p, out.max + 1.0e-4f)));
    }
}

TEST_CASE("chunks keep every triangle and hold their own vertices") {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    makeGrid(40, vertices, indices);
    std::vector<uint32_t> ordered = indices;
    const std::vector<MeshChunk> chunks = splitIntoChunks(vertices, ordered, 200);

    CHECK(chunks.size() >= 16);
    uint32_t next = 0;
    for (const MeshChunk& chunk : chunks) {
        CHECK(chunk.firstIndex == next);
        CHECK(chunk.indexCount <= 600);
        next += chunk.indexCount;
        CHECK(glm::length(chunk.bounds.halfExtents()) < 12.0f); // compact, not strips across the arena
        for (uint32_t i = chunk.firstIndex; i < next; ++i) {
            CHECK(chunk.bounds.distance2(vertices[ordered[i]].position) == 0.0f);
        }
    }
    CHECK(next == indices.size());

    const auto triangles = [](const std::vector<uint32_t>& list) {
        std::vector<std::array<uint32_t, 3>> result;
        for (size_t i = 0; i + 2 < list.size(); i += 3) {
            result.push_back({list[i], list[i + 1], list[i + 2]});
        }
        std::sort(result.begin(), result.end());
        return result;
    };
    CHECK(triangles(ordered) == triangles(indices));
}

TEST_CASE("a small mesh stays one chunk in its own order") {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    makeGrid(4, vertices, indices);
    std::vector<uint32_t> ordered = indices;
    CHECK(splitIntoChunks(vertices, ordered, 200).size() == 1);
    CHECK(ordered == indices);
}

TEST_CASE("coarser levels stay close to the full mesh and keep their rims") {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    makeGrid(60, vertices, indices);
    for (Vertex& v : vertices) {
        v.position.y = 0.4f * std::sin(v.position.x * 0.7f) * std::cos(v.position.z * 0.5f);
    }
    std::vector<uint32_t> ordered = indices;
    std::vector<MeshChunk> chunks = splitIntoChunks(vertices, ordered, 1000);
    const size_t full = ordered.size();
    const std::vector<MeshLod> whole = appendLods(vertices, ordered, chunks);

    // Edges with a triangle on one side only.
    const auto rim = [&](uint32_t firstIndex, uint32_t count) {
        std::set<std::pair<uint32_t, uint32_t>> open;
        for (uint32_t i = firstIndex; i < firstIndex + count; ++i) {
            const uint32_t a = ordered[i];
            const uint32_t b = ordered[i % 3 == 2 ? i - 2 : i + 1];
            if (open.erase({b, a}) == 0) {
                open.insert({a, b});
            }
        }
        return open;
    };
    REQUIRE_FALSE(whole.empty());
    uint32_t next = static_cast<uint32_t>(full);
    for (const MeshChunk& chunk : chunks) {
        REQUIRE_FALSE(chunk.lods.empty());
        uint32_t before = chunk.indexCount;
        for (const MeshLod& lod : chunk.lods) {
            CHECK(lod.firstIndex == next);
            CHECK(lod.indexCount < before);
            CHECK(rim(lod.firstIndex, lod.indexCount) == rim(chunk.firstIndex, chunk.indexCount));
            before = lod.indexCount;
            next += lod.indexCount;
        }
    }
    float error = 0.0f;
    for (const MeshLod& lod : whole) {
        CHECK(lod.firstIndex == next);
        CHECK(lod.error >= error);
        CHECK(rim(lod.firstIndex, lod.indexCount) == rim(0, static_cast<uint32_t>(full))); // bigger than kTile
        error = lod.error;
        next += lod.indexCount;
    }
    CHECK(next == ordered.size());
}

TEST_CASE("sheets drawn from both sides are never simplified away") {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    for (uint32_t blade = 0; blade < 400; ++blade) {
        const Vec3 at{static_cast<float>(blade % 20) * 0.2f, 0.0f, static_cast<float>(blade / 20) * 0.2f};
        for (const Vec3 corner : {Vec3{0.0f}, Vec3{0.01f, 0.0f, 0.0f}, Vec3{0.0f, 0.3f, 0.0f}}) {
            Vertex v{};
            v.position = at + corner;
            vertices.push_back(v);
        }
        const uint32_t i = blade * 3;
        indices.insert(indices.end(), {i, i + 1, i + 2, i, i + 2, i + 1});
    }
    std::vector<MeshChunk> chunks = splitIntoChunks(vertices, indices, 4096);
    CHECK(appendLods(vertices, indices, chunks).empty());
}

TEST_CASE("light clusters keep every light that reaches a visible point") {
    std::mt19937 rng(11);
    std::uniform_real_distribution<float> at(-30.0f, 30.0f);
    std::uniform_real_distribution<float> radius(0.5f, 14.0f);
    std::vector<PointLightGpu> lights(kMaxPointLights);
    for (PointLightGpu& light : lights) {
        light.posRadius = {at(rng), at(rng) * 0.2f, at(rng), radius(rng)};
    }
    const Mat4 view = testView();
    const Mat4 projection = testProjection();
    LightClusters clusters;
    clusters.build(lights, view, projection);

    size_t kept = 0;
    size_t points = 0;
    for (int i = 0; i < 20000; ++i) {
        const Vec3 p{at(rng) * 2.0f, at(rng) * 0.4f, at(rng) * 2.0f};
        if (!onScreen(projection * view, p)) {
            continue;
        }
        const Vec4 clip = projection * view * Vec4{p, 1.0f};
        const LightClusters::Mask& mask =
            clusters.masks()[LightClusters::index(Vec2{clip} / clip.w * 0.5f + 0.5f, clip.w)];
        ++points;
        for (size_t l = 0; l < lights.size(); ++l) {
            const bool has = (mask[l / 32] >> (l % 32)) & 1u;
            kept += has ? 1 : 0;
            if (glm::length(Vec3{lights[l].posRadius} - p) < lights[l].posRadius.w) {
                REQUIRE(has);
            }
        }
    }
    CHECK(points > 1000);
    CHECK(kept < points * lights.size() / 3); // and leaves most of the others out
}

TEST_CASE("draw list: culls for the camera, but keeps shadows from behind it") {
    const GpuMesh mesh = fakeMesh(1);
    RenderScene scene;
    scene.draws = {drawAt(mesh, {0.0f, 1.0f, 0.0f}), drawAt(mesh, {6.0f, 1.0f, 30.0f})}; // in view, behind the eye
    DrawList list;
    list.build(scene, {}, testDrawView());
    REQUIRE(list.opaque().size() == 1);
    CHECK(list.opaque()[0].instanceCount == 1);
    REQUIRE(list.movingShadows().size() == 1);
    CHECK(list.movingShadows()[0].instanceCount == 2);
}

TEST_CASE("draw list: equal meshes share a draw call, blended draws stay far to near") {
    const GpuMesh a = fakeMesh(1);
    const GpuMesh b = fakeMesh(2);
    RenderScene scene;
    scene.draws = {drawAt(a, {0.0f, 1.0f, 0.0f}), drawAt(b, {1.0f, 1.0f, 0.0f}), drawAt(a, {-1.0f, 1.0f, 2.0f})};
    DrawList list;
    list.build(scene, {}, testDrawView());
    CHECK(list.opaque().size() == 2);

    for (DrawItem& item : scene.draws) {
        item.blend = BlendMode::Additive;
    }
    scene.draws[1].transform = glm::translate(Mat4{1.0f}, Vec3{0.0f, 1.0f, 1.0f}); // between the two others
    list.build(scene, {}, testDrawView());
    REQUIRE(list.blended().size() == 3); // merging them would change the order
    CHECK(list.blended()[0].mesh == &a);
    CHECK(list.blended()[1].mesh == &b);
    CHECK(list.blended()[2].mesh == &a);
    CHECK(list.movingShadows().empty());
}

TEST_CASE("draw list: masked draws are shaded after the opaque ones, near to far") {
    const GpuMesh solid = fakeMesh(1);
    const GpuMesh distant = fakeMesh(2);
    const GpuMesh close = fakeMesh(3);
    RenderScene scene;
    scene.draws = {drawAt(distant, {0.0f, 1.0f, -4.0f}), drawAt(solid, {0.0f, 1.0f, 0.0f}), drawAt(close, {0.0f, 1.0f, 2.0f})};
    scene.draws[0].blend = BlendMode::Masked;
    scene.draws[2].blend = BlendMode::Masked;
    DrawList list;
    list.build(scene, {}, testDrawView());
    REQUIRE(list.opaque().size() == 3);
    CHECK(list.opaque()[0].mesh == &solid);
    CHECK(list.opaque()[1].mesh == &close);
    CHECK(list.opaque()[2].mesh == &distant);
    REQUIRE(list.depth().size() == 1); // which pixels a masked draw keeps, only its shader knows
    CHECK(list.depth()[0].mesh == &solid);
}

TEST_CASE("draw list: the static shadow signature follows static casters only") {
    const GpuMesh mesh = fakeMesh(1);
    RenderScene scene;
    scene.draws = {drawAt(mesh, {0.0f, 1.0f, 0.0f}), drawAt(mesh, {4.0f, 1.0f, 0.0f})};
    scene.draws[0].isStatic = true;
    DrawList list;
    list.build(scene, {}, testDrawView());
    const uint64_t before = list.staticSignature();
    CHECK(list.staticShadows().size() == 1);
    CHECK(list.movingRects().size() == 1);

    scene.draws[1].transform = glm::translate(Mat4{1.0f}, Vec3{5.0f, 1.0f, 0.0f});
    list.build(scene, {}, testDrawView());
    CHECK(list.staticSignature() == before);

    scene.draws[0].transform = glm::translate(Mat4{1.0f}, Vec3{0.1f, 1.0f, 0.0f});
    list.build(scene, {}, testDrawView());
    CHECK(list.staticSignature() != before);
}

TEST_CASE("draw list: overlapping shadow patches are merged") {
    const GpuMesh mesh = fakeMesh(1);
    RenderScene scene;
    for (int i = 0; i < 12; ++i) {
        scene.draws.push_back(drawAt(mesh, {static_cast<float>(i % 6) * 0.9f, 1.0f, static_cast<float>(i / 6) * 9.0f}));
    }
    DrawList list;
    list.build(scene, {}, testDrawView());
    const std::vector<ShadowRect>& rects = list.movingRects();
    CHECK(rects.size() == 2);
    for (size_t i = 0; i < rects.size(); ++i) {
        for (size_t k = i + 1; k < rects.size(); ++k) {
            CHECK_FALSE(rects[i].overlaps(rects[k]));
        }
    }
}

TEST_CASE("skinned draws are culled by where their joints carry them") {
    std::vector<Vertex> vertices(2);
    vertices[0].position = {0.0f, 0.0f, 0.0f};
    vertices[1].position = {0.0f, 1.0f, 0.0f};
    std::vector<VertexSkin> skin(2);
    skin[1].joints[0] = 2;
    const std::vector<Bounds> joints = jointBounds(vertices, skin);
    REQUIRE(joints.size() == 3);
    CHECK(joints[1].empty());
    CHECK(joints[2].min.y == 1.0f);

    GpuMesh mesh = fakeMesh(1);
    mesh.jointBounds = joints;
    std::vector<Mat4> palette(3, glm::translate(Mat4{1.0f}, Vec3{0.0f, 0.0f, 60.0f})); // posed behind the eye
    RenderScene scene;
    scene.draws = {drawAt(mesh, Vec3{0.0f})};
    scene.draws[0].skinPalette = palette;
    const std::array<int32_t, 1> offsets{0};
    DrawList list;
    list.build(scene, offsets, testDrawView());
    CHECK(list.opaque().empty());
    palette[2] = Mat4{1.0f}; // one limb reaches back into view
    list.build(scene, offsets, testDrawView());
    CHECK(list.opaque().size() == 1);
}
