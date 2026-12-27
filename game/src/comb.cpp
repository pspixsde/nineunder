// Arena II, Velmora's Comb: its files, its light, the storm in its hall and the weather in its branches (comb.hpp).
#include "comb.hpp"

#include "procgen.hpp"
#include "surface.hpp"

#include "nu/assets/gltf_loader.hpp"
#include "nu/core/log.hpp"
#include "nu/core/paths.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <execution>
#include <fstream>
#include <numeric>

namespace nine {
namespace {

using procgen::hash01;
using procgen::range;

constexpr float kTau = 6.2831853f;
constexpr float kAirCell = 2.0f;     ///< Of arena_ii.air (comb_shell.py).
constexpr float kSeen = 118.0f;      ///< Walls farther off than this are gone in the haze.
constexpr float kPropFar = 34.0f;    ///< From here a prop is its coarse twin (<piece>_far).
constexpr size_t kLamps = 38;        ///< Of the renderer's 64: the rest are his.
constexpr float kRimReach = 27.0f;   ///< Round the hall's middle nothing but the drop's rim is this near.
constexpr float kSealSeconds = 2.2f; ///< So long the way to Velmora takes to open...
constexpr float kStormSeconds = 7.0f; ///< ...and the storm to die.
constexpr float kStormFoot = -40.0f; ///< The storm reaches from down in the drop ...
constexpr float kStormTop = 35.5f;   ///< ... to the hall's ceiling.
constexpr const char* kZoneNames[kCombZones] = {"landing", "hall", "snow", "sand", "fire", "queen"};

[[nodiscard]] float smooth(float e0, float e1, float x) {
    const float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/// The air of one zone.
struct Mood {
    nu::Vec3 fog;
    float density;
    float low;          ///< Fog along the floor.
    nu::Vec3 key;       ///< Soft light from above; what stands there throws its shadow by it.
    nu::Vec3 ambient;
    nu::Vec3 ground;
    nu::Vec3 fill;
    float exposure;
    float saturation;
    float vignette;
    nu::Vec3 lift;
};

constexpr std::array<Mood, kCombZones> kMoods{{
    // Landing: a little stale light down the hole he fell through.
    {{0.050f, 0.053f, 0.042f}, 0.012f, 0.020f, {0.52f, 0.55f, 0.48f}, {0.100f, 0.102f, 0.082f}, {0.050f, 0.046f, 0.034f}, {0.10f, 0.10f, 0.08f}, 1.10f, 0.88f, 0.42f, {0.003f, 0.003f, 0.002f}},
    // Hall: brown dusk, and the storm's violet in it.
    {{0.050f, 0.042f, 0.046f}, 0.0085f, 0.012f, {0.50f, 0.43f, 0.40f}, {0.098f, 0.084f, 0.080f}, {0.050f, 0.040f, 0.036f}, {0.11f, 0.09f, 0.085f}, 1.12f, 0.82f, 0.36f, {0.003f, 0.002f, 0.004f}},
    // Snow: blue-grey, bright for this place.
    {{0.165f, 0.205f, 0.255f}, 0.0200f, 0.030f, {0.62f, 0.74f, 0.92f}, {0.170f, 0.205f, 0.260f}, {0.085f, 0.095f, 0.115f}, {0.13f, 0.16f, 0.21f}, 1.02f, 0.86f, 0.30f, {0.002f, 0.004f, 0.007f}},
    // Sand: ochre dust hangs everywhere.
    {{0.235f, 0.175f, 0.100f}, 0.0230f, 0.030f, {0.92f, 0.74f, 0.47f}, {0.200f, 0.158f, 0.105f}, {0.105f, 0.080f, 0.050f}, {0.17f, 0.13f, 0.08f}, 1.00f, 0.90f, 0.32f, {0.004f, 0.003f, 0.001f}},
    // Eruption: soot, and a dull red from below.
    {{0.050f, 0.040f, 0.038f}, 0.0170f, 0.026f, {0.50f, 0.43f, 0.41f}, {0.098f, 0.088f, 0.086f}, {0.062f, 0.036f, 0.031f}, {0.09f, 0.08f, 0.08f}, 1.14f, 0.90f, 0.42f, {0.003f, 0.001f, 0.001f}},
    // Before her door.
    {{0.024f, 0.018f, 0.024f}, 0.0230f, 0.030f, {0.22f, 0.17f, 0.20f}, {0.052f, 0.042f, 0.048f}, {0.026f, 0.018f, 0.020f}, {0.04f, 0.03f, 0.04f}, 1.08f, 0.84f, 0.50f, {0.002f, 0.001f, 0.003f}},
}};

/// One quad of haze: kMapMist takes the fog's colour, `tint` times it.
/// `soot`: how little of the lamps' light it takes.
void haze(const SpriteView& view, const nu::Vec3& at, float width, float height, const nu::Vec3& tint, float alpha, float seed, std::vector<nu::DrawItem>& out, float soot = 0.0f) {
    if (alpha < 0.01f) {
        return;
    }
    nu::DrawItem d = view.along(at, {0.0f, 1.0f, 0.0f}, width, height);
    d.material.baseColor = {tint, alpha};
    d.material.emissive = {soot, 0.0f, 0.0f, seed};
    d.material.mapFlags = nu::kMapMist;
    d.blend = nu::BlendMode::Alpha;
    out.push_back(d);
}

/// The storm's half-width at a height.
[[nodiscard]] float stormRadius(float y) {
    const float t = (y - kStormFoot) / (kStormTop - kStormFoot);
    return 3.0f + 2.6f * t + 3.6f * smooth(0.45f, 0.95f, t) + 19.0f * std::pow(std::max(0.0f, (t - 0.76f) / 0.24f), 2.0f);
}

/// Its middle: it leans, and the lean goes round.
[[nodiscard]] nu::Vec3 stormMiddle(float y, float time) {
    const float up = (y - kStormFoot) / (kStormTop - kStormFoot);
    const float bow = std::sin(up * 3.1f) * 2.1f;
    return {kCombAt.x + bow * std::cos(time * 0.33f + up * 2.2f), y, kCombAt.y + bow * std::sin(time * 0.29f + up * 2.2f)};
}

[[nodiscard]] nu::Vec3 vec3(const nlohmann::json& j) {
    return {j.at(0).get<float>(), j.at(1).get<float>(), j.at(2).get<float>()};
}

[[nodiscard]] nu::Vec3 placed(const nlohmann::json& j) {
    return vec3(j) + nu::Vec3{kCombAt.x, 0.0f, kCombAt.y};
}

[[nodiscard]] CombZone zoneByName(std::string_view name) {
    for (size_t i = 0; i < kCombZones; ++i) {
        if (name.starts_with(kZoneNames[i])) {
            return static_cast<CombZone>(i);
        }
    }
    return CombZone::Hall;
}

} // namespace

/// What needs neither the GPU nor the world's bodies.
struct Comb::Files {
    std::optional<nu::GltfSceneData> shell;
    std::vector<nu::CollisionMeshPtr> bodies; ///< One per mesh of the shell.
    std::shared_ptr<const GroundField> ground;
    std::vector<std::array<uint8_t, kCombZones>> air;
    nu::Vec2 airOrigin{0.0f};
    int airNx = 0;
    int airNz = 0;
    nlohmann::json placed;
};

void Comb::prepare() {
    files_ = std::async(std::launch::async, &Comb::read);
}

std::shared_ptr<Comb::Files> Comb::read() {
    auto files = std::make_shared<Files>();
    auto ground = std::async(std::launch::async, [] { return loadGroundField(nu::Paths::resolveData("maps/arena_ii.ground")); });
    files->shell = nu::loadGltf(nu::Paths::resolveData("models/env/comb_shell.glb"));
    if (files->shell) {
        const auto& meshes = files->shell->meshes;
        files->bodies.resize(meshes.size());
        std::vector<size_t> all(meshes.size());
        std::iota(all.begin(), all.end(), size_t{0});
        std::for_each(std::execution::par, all.begin(), all.end(), [&](size_t i) {
            std::vector<nu::Vec3> positions;
            positions.reserve(meshes[i].vertices.size());
            for (const nu::Vertex& v : meshes[i].vertices) {
                positions.push_back(v.position);
            }
            files->bodies[i] = nu::PhysicsWorld::buildMesh(positions, meshes[i].indices);
        });
    }
    if (std::ifstream in(nu::Paths::resolveData("maps/arena_ii.air"), std::ios::binary); in) {
        int32_t size[2]{};
        in.read(reinterpret_cast<char*>(size), sizeof(size));
        in.read(reinterpret_cast<char*>(&files->airOrigin), sizeof(files->airOrigin));
        if (in && size[0] > 0 && size[1] > 0 && size[0] < 4096 && size[1] < 4096) {
            files->airNx = size[0];
            files->airNz = size[1];
            files->air.resize(static_cast<size_t>(size[0]) * static_cast<size_t>(size[1]));
            in.read(reinterpret_cast<char*>(files->air.data()), static_cast<std::streamsize>(files->air.size() * kCombZones));
        }
    }
    if (std::ifstream in(nu::Paths::resolveData("maps/arena_ii.json")); in) {
        files->placed = nlohmann::json::parse(in, nullptr, false);
    }
    files->ground = ground.get();
    return files;
}

void Comb::build(nu::Renderer& renderer, nu::PhysicsWorld& physics, const EnvArt& art) {
    if (built()) {
        return;
    }
    const auto started = std::chrono::steady_clock::now();
    if (!files_.valid()) {
        prepare();
    }
    const std::shared_ptr<Files> files = files_.get();
    const auto read = std::chrono::steady_clock::now();
    if (!files->ground || !files->shell) {
        NU_LOG_ERROR("Arena II is missing its walls or its ground (build them with assets/source/env/comb_shell.py)");
        return;
    }
    const nu::Vec3 at{kCombAt.x, 0.0f, kCombAt.y};
    std::vector<nu::MeshSource> sources;
    for (const nu::GltfMeshData& m : files->shell->meshes) {
        sources.push_back({m.vertices, m.indices});
    }
    std::vector<nu::GpuMesh> meshes = renderer.meshes().createAll(sources);
    size_t triangles = 0;
    for (size_t i = 0; i < meshes.size(); ++i) {
        const nu::GltfMeshData& m = files->shell->meshes[i];
        triangles += m.indices.size() / 3;
        Tile tile;
        tile.zone = zoneByName(m.name);
        tile.lo = nu::Vec3{1.0e6f};
        tile.hi = nu::Vec3{-1.0e6f};
        for (const nu::Vertex& v : m.vertices) {
            tile.lo = glm::min(tile.lo, v.position + at);
            tile.hi = glm::max(tile.hi, v.position + at);
        }
        tile.draw.mesh = &meshes_.emplace_back(std::move(meshes[i]));
        tile.draw.transform = glm::translate(nu::Mat4{1.0f}, at);
        art.dress(tile.draw, EnvMat::Flesh);
        tile.draw.material.metallic = tile.zone == CombZone::Snow ? 1.0f : tile.zone == CombZone::Sand ? 2.0f : tile.zone == CombZone::Fire ? 3.0f : 0.0f;
        tile.draw.castShadow = false; // the light from above has to get in
        tiles_.push_back(tile);
        physics.setUserData(physics.addMesh(files->bodies[i], at, nu::Quat{1.0f, 0.0f, 0.0f, 0.0f}, 1.0f), surfaceUserData(Surface::Stone));
    }
    ground_ = files->ground;
    physics_ = &physics;
    fence(physics);
    air_ = std::move(files->air);
    airOrigin_ = files->airOrigin;
    airNx_ = files->airNx;
    airNz_ = files->airNz;

    const nlohmann::json& j = files->placed;
    const auto each = [&](const char* name, auto&& take) {
        if (j.is_object() && j.contains(name)) {
            for (const auto& item : j.at(name)) {
                take(item);
            }
        }
    };
    if (j.is_object() && j.contains("spawn")) {
        spawn_ = kCombAt + nu::Vec2{j["spawn"][0].get<float>(), j["spawn"][1].get<float>()};
        spawnYaw_ = j["spawn"][2].get<float>();
    }
    each("seal", [&](const nlohmann::json& p) {
        const nu::Vec3 where = placed(p.at("at"));
        const auto& r = p.at("turn");
        const nu::Quat turn{r[3].get<float>(), r[0].get<float>(), r[1].get<float>(), r[2].get<float>()};
        const float scale = p.value("scale", 1.0f);
        std::vector<nu::DrawItem> draws;
        static_cast<void>(art.append(p.at("piece").get<std::string>(), glm::translate(nu::Mat4{1.0f}, where) * glm::mat4_cast(turn) * glm::scale(nu::Mat4{1.0f}, nu::Vec3{scale}), draws));
        for (const nu::DrawItem& d : draws) {
            seal_.push_back({d, where});
        }
        for (const auto& b : p.at("box")) {
            sealBoxes_.push_back({vec3(b[1]) * scale, where + turn * (vec3(b[0]) * scale), turn});
        }
        sealAt_ = where;
    });
    setSeal(true);
    if (j.is_object() && j.contains("queen") && j["queen"].size() == 3) {
        queen_ = placed(j["queen"]);
    }
    each("creatures", [&](const nlohmann::json& c) {
        dwellers_.push_back({c.at("type").get<std::string>(), kCombAt + nu::Vec2{c["at"][0].get<float>(), c["at"][1].get<float>()}, glm::radians(c.value("yaw", 0.0f))});
    });
    size_t props = 0;
    each("props", [&](const nlohmann::json& p) {
        const std::string piece = p.at("piece");
        const nu::Vec3 where = placed(p.at("at"));
        const auto& r = p.at("turn");
        const nu::Quat turn{r[3].get<float>(), r[0].get<float>(), r[1].get<float>(), r[2].get<float>()};
        const float scale = p.value("scale", 1.0f);
        const nu::Mat4 pose = glm::translate(nu::Mat4{1.0f}, where) * glm::mat4_cast(turn) * glm::scale(nu::Mat4{1.0f}, nu::Vec3{scale});
        std::vector<nu::DrawItem> draws;
        if (!art.append(piece, pose, draws, nu::Vec4{0.0f}, p.value("shadow", true))) {
            NU_LOG_WARN("Arena II: no kit piece '{}'", piece);
            return;
        }
        ++props;
        const CombZone zone = zoneByName(p.value("zone", "hall"));
        const size_t fine = draws.size();
        const bool twin = art.append(piece + "_far", pose, draws, nu::Vec4{0.0f}, false);
        for (size_t i = 0; i < draws.size(); ++i) {
            nu::DrawItem& d = draws[i];
            if ((static_cast<uint32_t>(d.material.mapFlags) & static_cast<uint32_t>(nu::kMapFlesh)) == 0u) {
                if (!piece.starts_with("comb_")) {
                    d.material.baseColor = {1.55f, 1.36f, 1.14f, 1.0f}; // Arena I's stone is grey-blue; the hive has stained this
                }
            } else {
                d.material.metallic = zone == CombZone::Snow ? 1.0f : zone == CombZone::Sand ? 2.0f : zone == CombZone::Fire ? 3.0f : 0.0f;
            }
            tiles_.push_back({d, zone, where, where, i < fine ? 0.0f : kPropFar, i < fine && twin ? kPropFar : kSeen});
        }
        static_cast<void>(art.addShotBodies(piece, where, turn, scale, physics));
        if (p.contains("post")) { // a round post keeps him out of it: radius, height
            const float radius = p["post"][0].get<float>();
            const float half = p["post"][1].get<float>() * 0.5f;
            physics.setUserData(physics.addCylinder(half, radius, where + nu::Vec3{0.0f, half - 0.3f, 0.0f}), surfaceUserData(Surface::Stone, BodyUse::Movement));
        }
        if (p.contains("box")) { // or boxes: middle and half extents in the piece's own space
            for (const auto& b : p["box"]) {
                physics.setUserData(physics.addBox(vec3(b[1]) * scale, where + turn * (vec3(b[0]) * scale), turn, true), surfaceUserData(Surface::Stone, BodyUse::Movement));
            }
        }
    });
    each("lamps", [&](const nlohmann::json& l) {
        Lamp lamp;
        lamp.light = {placed(l.at("at")), l.at("radius").get<float>(), vec3(l.at("color")), l.at("power").get<float>()};
        lamp.zone = zoneByName(l.value("zone", "hall"));
        lamp.flicker = l.value("flicker", 0.0f);
        lamp.phase = static_cast<float>(lamps_.size()) * 1.7f;
        lamps_.push_back(lamp);
    });
    each("mouths", [&](const nlohmann::json& m) { mouths_.push_back({placed(m.at("at")), vec3(m.at("color")), m.at("size").get<float>(), zoneByName(m.value("zone", "hall"))}); });
    each("vents", [&](const nlohmann::json& v) { vents_.push_back({placed(v.at("at")), v.value("size", 1.0f)}); });
    each("drips", [&](const nlohmann::json& d) {
        drips_.push_back({placed(d.at("at")), d.at("floor").get<float>(), hash01(static_cast<int>(drips_.size()), 11), d.value("ink", false)});
    });

    buildStorm(renderer.meshes());
    for (int k = 0; k < 46; ++k) { // stones and scraps of the hive go round in it
        std::vector<nu::DrawItem> piece;
        const std::string name = k % 3 != 0 ? std::string("comb_scrap_") + "abc"[k % 9 / 3] : "rock_" + std::to_string(k % 4);
        if (art.append(name, nu::Mat4{1.0f}, piece, nu::Vec4{0.0f}, false)) {
            for (nu::DrawItem d : piece) {
                d.material.rim.x = static_cast<float>(k);
                debris_.push_back(d);
            }
        }
    }
    motes_.resize(520);
    std::uniform_real_distribution<float> u(0.0f, 1.0f);
    for (Mote& m : motes_) {
        m = {{u(rng_), u(rng_), u(rng_)}, 0.6f + 0.8f * u(rng_), kTau * u(rng_), 0.7f + 0.6f * u(rng_)};
    }
    const auto ms = [](auto a, auto b) { return std::chrono::duration_cast<std::chrono::milliseconds>(b - a).count(); };
    NU_LOG_INFO("Arena II ready: {} pieces of wall ({} triangles), {} props, {} lamps; waited {} ms for its files, {} ms to set it up", meshes.size(), triangles, props,
                lamps_.size(), ms(started, read), ms(read, std::chrono::steady_clock::now()));
}

/// The walls' foot and the rim of the drop: he is stopped where the ground ends.
void Comb::fence(nu::PhysicsWorld& physics) {
    IslandShape island;
    island.field = ground_;
    std::vector<nu::Vec3> walls;
    std::vector<uint32_t> wallIndices;
    for (const GroundEdge& e : island.walkEdges()) {
        const float floor = island.height((e.a + e.b) * 0.5f);
        const bool turned = (e.b.x - e.a.x) * e.out.y - (e.b.y - e.a.y) * e.out.x > 0.0f; // its face looks in at him
        const nu::Vec2& a = turned ? e.b : e.a;
        const nu::Vec2& b = turned ? e.a : e.b;
        const bool rim = glm::length(a - kCombAt) < kRimReach;
        auto& points = rim ? rim_ : walls;
        auto& indices = rim ? rimIndices_ : wallIndices;
        const auto first = static_cast<uint32_t>(points.size());
        points.insert(points.end(), {{a.x, floor - 1.5f, a.y}, {b.x, floor - 1.5f, b.y}, {b.x, floor + 5.0f, b.y}, {a.x, floor + 5.0f, a.y}});
        indices.insert(indices.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
    }
    physics.setUserData(physics.addMesh(walls, wallIndices), surfaceUserData(Surface::Invisible));
    rimFence();
}

void Comb::rimFence() {
    physics_->removeBody(rimBody_);
    if (!still_) {
        rimBody_ = physics_->addMesh(rim_, rimIndices_);
        physics_->setUserData(rimBody_, surfaceUserData(Surface::Invisible));
    }
}

void Comb::setSeal(bool shut) {
    sealed_ = shut;
    for (nu::PhysicsBodyId& id : sealBodies_) {
        physics_->removeBody(id);
    }
    sealBodies_.clear();
    if (!shut) {
        return;
    }
    for (const SealBox& b : sealBoxes_) {
        sealBodies_.push_back(physics_->addBox(b.half, b.at, b.turn, true));
        physics_->setUserData(sealBodies_.back(), surfaceUserData(Surface::Bone));
    }
}

void Comb::setStill(bool still) {
    if (still_ != still) {
        still_ = still;
        rimFence();
    }
    storm_ = still ? storm_ : 1.0f;
}

void Comb::destroy(nu::Renderer& renderer) {
    if (files_.valid()) {
        files_.wait();
        files_ = {};
    }
    for (nu::GpuMesh& m : meshes_) {
        renderer.meshes().destroy(m);
    }
    meshes_.clear();
    tiles_.clear();
    seal_.clear();
    funnel_ = nullptr;
    ground_.reset();
}

void Comb::buildStorm(nu::MeshFactory& meshes) {
    constexpr int kRound = 48;
    constexpr int kUp = 64;
    std::vector<nu::Vertex> verts;
    std::vector<uint32_t> indices;
    for (int j = 0; j <= kUp; ++j) {
        const float t = static_cast<float>(j) / kUp;
        const float y = glm::mix(kStormFoot, kStormTop, t);
        const float r = stormRadius(y);
        const float slope = (stormRadius(y + 0.2f) - stormRadius(y - 0.2f)) / 0.4f;
        for (int i = 0; i <= kRound; ++i) {
            const float a = kTau * static_cast<float>(i) / kRound;
            nu::Vertex v;
            v.position = {r * std::cos(a), y, r * std::sin(a)};
            v.normal = glm::normalize(nu::Vec3{std::cos(a), -slope, std::sin(a)});
            v.uv = {static_cast<float>(i) / kRound, t};
            v.color = nu::Vec4{1.0f};
            v.tangent = {-std::sin(a), 0.0f, std::cos(a), 1.0f};
            verts.push_back(v);
        }
    }
    for (uint32_t j = 0; j < kUp; ++j) {
        for (uint32_t i = 0; i < kRound; ++i) {
            const uint32_t a = j * (kRound + 1) + i;
            const uint32_t b = a + kRound + 1;
            indices.insert(indices.end(), {a, b, a + 1, a + 1, b, b + 1});
        }
    }
    funnel_ = &meshes_.emplace_back(meshes.create(verts, indices));
}

std::array<float, kCombZones> Comb::zonesAt(const nu::Vec3& at) const {
    std::array<float, kCombZones> out{};
    if (air_.empty()) {
        out[static_cast<size_t>(CombZone::Hall)] = 1.0f;
        return out;
    }
    const nu::Vec2 q = (nu::Vec2{at.x, at.z} - airOrigin_) / kAirCell;
    const float fx = std::clamp(q.x, 0.0f, static_cast<float>(airNx_) - 1.001f);
    const float fz = std::clamp(q.y, 0.0f, static_cast<float>(airNz_) - 1.001f);
    const int x = static_cast<int>(fx);
    const int z = static_cast<int>(fz);
    float sum = 0.0f;
    for (int c = 0; c < 4; ++c) {
        const float w = (c % 2 == 0 ? 1.0f - (fx - static_cast<float>(x)) : fx - static_cast<float>(x)) * (c < 2 ? 1.0f - (fz - static_cast<float>(z)) : fz - static_cast<float>(z));
        const auto& cell = air_[static_cast<size_t>((z + c / 2) * airNx_ + x + c % 2)];
        for (size_t k = 0; k < kCombZones; ++k) {
            out[k] += w * static_cast<float>(cell[k]);
            sum += w * static_cast<float>(cell[k]);
        }
    }
    for (float& v : out) {
        v /= std::max(sum, 1.0e-3f);
    }
    return out;
}

void Comb::reset(const nu::Vec3& at) {
    at_ = at;
    flash_ = 0.0f;
    nextFlash_ = 3.0f;
    setSeal(true);
    shut_ = 1.0f;
    setStill(false);
}

void Comb::update(float dt, const nu::Vec3& at) {
    time_ += dt;
    at_ = at;
    shut_ = sealed_ ? std::min(1.0f, shut_ + 1.6f * dt) : std::max(0.0f, shut_ - dt / kSealSeconds);
    storm_ = still_ ? std::max(0.0f, storm_ - dt / kStormSeconds) : 1.0f;
    flash_ = std::max(0.0f, flash_ - dt * (flash_ > 0.55f ? 6.0f : 2.2f));
    nextFlash_ -= dt;
    if (nextFlash_ <= 0.0f) {
        std::uniform_real_distribution<float> u(0.0f, 1.0f);
        const bool again = boltSeed_ % 3 != 0 && u(rng_) < 0.55f; // it seldom strikes only once
        nextFlash_ = again ? 0.09f + 0.16f * u(rng_) : 1.6f + 4.2f * u(rng_);
        flash_ = 0.65f + 0.35f * u(rng_);
        ++boltSeed_;
    }
}

void Comb::applyMood(nu::RenderScene& scene, const nu::Vec3& eye) const {
    Mood m{};
    const auto share = zonesAt(eye);
    const auto add = [](auto& to, const auto& from, float w) { to += from * w; };
    for (size_t i = 0; i < kCombZones; ++i) {
        const Mood& z = kMoods[i];
        const float w = share[i];
        add(m.fog, z.fog, w);
        add(m.density, z.density, w);
        add(m.low, z.low, w);
        add(m.key, z.key, w);
        add(m.ambient, z.ambient, w);
        add(m.ground, z.ground, w);
        add(m.fill, z.fill, w);
        add(m.exposure, z.exposure, w);
        add(m.saturation, z.saturation, w);
        add(m.vignette, z.vignette, w);
        add(m.lift, z.lift, w);
    }
    // Lightning reaches as far as the hall can be seen from.
    const float close = share[static_cast<size_t>(CombZone::Hall)] + 0.4f * share[static_cast<size_t>(CombZone::Queen)];
    const float lit = flash_ * close * storm_;
    scene.clearColor = {m.fog, 1.0f};
    scene.fogColor = m.fog * (1.0f + 0.9f * lit) + nu::Vec3{0.012f, 0.008f, 0.020f} * lit;
    scene.fogDensity = m.density;
    scene.fogHeightDensity = m.low;
    scene.fogHeightFalloff = 0.42f;
    scene.fogBaseHeight = std::min(ground_ ? ground_->sample(ground_->height, {eye.x, eye.z}) : 0.0f, eye.y);
    scene.fogMax = 1.0f;
    scene.drawDistance = kSeen + 30.0f;
    scene.lightDir = glm::normalize(nu::Vec3{-0.30f, -0.88f, 0.26f});
    scene.lightColor = m.key;
    scene.lightWrap = 0.55f;
    scene.ambientColor = m.ambient + nu::Vec3{0.035f, 0.025f, 0.055f} * lit;
    scene.ambientGroundColor = m.ground;
    scene.fillDir = glm::normalize(nu::Vec3{0.45f, -0.35f, -0.62f});
    scene.fillColor = m.fill;
    scene.skyGlow = nu::Vec3{0.0f};
    scene.shadow.strength = 0.80f;
    scene.post.aoIntensity = 1.15f;
    scene.post.exposure = m.exposure;
    scene.post.bloomIntensity = 0.70f;
    scene.post.bloomThreshold = 1.0f;
    scene.post.vignette = m.vignette;
    scene.post.grain = 0.032f;
    scene.post.saturation = m.saturation;
    scene.post.contrast = 1.06f;
    scene.post.lift = m.lift;
    scene.post.gain = nu::Vec3{1.0f};
}

bool Comb::seen(CombZone zone, const nu::Vec3& at, const nu::Vec3& eye, const std::array<float, kCombZones>& share) const {
    const bool byHall = glm::length(nu::Vec2{eye.x, eye.z} - kCombAt) < 62.0f;
    return zone == CombZone::Hall || share[static_cast<size_t>(zone)] > 0.01f || (byHall && glm::length(nu::Vec2{at.x, at.z} - kCombAt) < 78.0f);
}

bool Comb::shows(const nu::Vec3& at, const nu::Vec3& eye) const {
    if (glm::length(at - eye) > kSeen) {
        return false;
    }
    const auto here = zonesAt(at);
    return seen(static_cast<CombZone>(std::max_element(here.begin(), here.end()) - here.begin()), at, eye, zonesAt(eye));
}

void Comb::appendStatic(const nu::Vec3& eye, std::vector<nu::DrawItem>& out) const {
    const auto share = zonesAt(eye);
    for (const Tile& t : tiles_) {
        const nu::Vec3 close = glm::clamp(eye, t.lo, t.hi);
        const float d = glm::length(close - eye);
        if (d > kSeen || d < t.from || d >= t.to) {
            continue;
        }
        if (seen(t.zone, glm::clamp(nu::Vec3{kCombAt.x, 0.0f, kCombAt.y}, t.lo, t.hi), eye, share)) {
            out.push_back(t.draw);
        }
    }
    if (shut_ >= 1.0f && shows(sealAt_, eye)) {
        for (const Growth& g : seal_) {
            out.push_back(g.draw);
        }
    }
}

void Comb::appendFx(const SpriteView& view, nu::RenderScene& scene) const {
    const nu::Vec3 eye = view.eye();
    // Lamps: the nearest, each fading in before its turn comes, so none ever pops.
    std::vector<std::pair<float, nu::PointLight>> close;
    for (const Lamp& l : lamps_) {
        const float d = std::max(0.0f, glm::length(l.light.position - eye) - l.light.radius * 0.5f);
        const float shown = smooth(92.0f, 66.0f, d);
        if (shown <= 0.0f) {
            continue;
        }
        nu::PointLight light = l.light;
        const float restless = 0.5f + 0.5f * std::sin(time_ * 2.1f + l.phase) * std::sin(time_ * 3.7f + 2.0f * l.phase);
        light.intensity *= shown * (1.0f - l.flicker * 0.45f * restless);
        close.emplace_back(d, light);
    }
    std::sort(close.begin(), close.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (size_t i = 0; i < std::min(close.size(), kLamps); ++i) {
        const float last = close.size() > kLamps ? smooth(close[kLamps].first, close[kLamps].first * 0.85f, close[i].first) : 1.0f;
        close[i].second.intensity *= last;
        scene.pointLights.push_back(close[i].second);
    }
    if (shut_ > 0.0f && shut_ < 1.0f) { // it dries up and falls in on itself
        const float left = shut_ * shut_ * (3.0f - 2.0f * shut_);
        for (const Growth& g : seal_) {
            nu::DrawItem d = g.draw;
            d.transform = glm::translate(nu::Mat4{1.0f}, g.foot - nu::Vec3{0.0f, 0.6f * (1.0f - left), 0.0f}) *
                          glm::scale(nu::Mat4{1.0f}, nu::Vec3{0.35f + 0.65f * left, left, 0.35f + 0.65f * left}) * glm::translate(nu::Mat4{1.0f}, -g.foot) * d.transform;
            scene.draws.push_back(d);
        }
    }
    if (storm_ > 0.0f && glm::length(nu::Vec2{eye.x, eye.z} - kCombAt) < kSeen) {
        appendStorm(view, scene);
    }
    appendHaze(view, scene);
    appendWeather(view, scene);
}

void Comb::appendStorm(const SpriteView& view, nu::RenderScene& scene) const {
    constexpr nu::Vec3 kViolet{0.62f, 0.45f, 1.0f};
    // It glows a little all the time; when lightning strikes the whole hall sees it.
    const float beat = 0.8f + 0.2f * std::sin(time_ * 1.3f);
    const nu::Vec3 waist = stormMiddle(7.0f, time_);
    scene.pointLights.push_back({waist, 46.0f, kViolet, (30.0f * beat + 420.0f * flash_) * storm_});
    scene.pointLights.push_back({stormMiddle(-12.0f, time_), 34.0f, kViolet, (34.0f * beat + 300.0f * flash_) * storm_});
    scene.pointLights.push_back({stormMiddle(29.0f, time_), 36.0f, kViolet, (16.0f * beat + 320.0f * flash_) * storm_});

    // Three skins of it, one in the other. The mesh stands straight: a shear leans it.
    for (int k = 0; k < 3; ++k) {
        nu::DrawItem d;
        d.mesh = funnel_;
        const float wide = (0.62f + 0.24f * static_cast<float>(k)) * (0.25f + 0.75f * storm_); // it dies thin
        nu::Mat4 lean{1.0f};
        lean[0] = {wide, 0.0f, 0.0f, 0.0f};
        lean[2] = {0.0f, 0.0f, wide, 0.0f};
        const float a = time_ * 0.31f + static_cast<float>(k) * 0.5f;
        lean[1] = {0.045f * std::cos(a), 1.0f, 0.045f * std::sin(a), 0.0f};
        lean[3] = {kCombAt.x, 0.0f, kCombAt.y, 1.0f};
        d.transform = lean;
        const nu::Vec3 dark = k == 0 ? nu::Vec3{0.020f, 0.017f, 0.025f} : k == 1 ? nu::Vec3{0.030f, 0.026f, 0.033f} : nu::Vec3{0.044f, 0.037f, 0.041f};
        d.material.baseColor = {dark, (k == 0 ? 1.0f : k == 1 ? 0.92f : 0.62f) * storm_};
        d.material.emissive = {kViolet, 0.0f};
        d.material.rim = {0.62f - 0.11f * static_cast<float>(k), 0.4f * static_cast<float>(k), 7.3f * static_cast<float>(k), flash_};
        d.material.mapFlags = nu::kMapStorm;
        d.blend = nu::BlendMode::Alpha;
        d.castShadow = false;
        scene.draws.push_back(d);
    }

    for (const nu::DrawItem& piece : debris_) {
        const int k = static_cast<int>(piece.material.rim.x);
        const float fallen = 60.0f * (1.0f - storm_) * (1.0f - storm_); // nothing holds it up any more
        const float y = range(k, 21, -16.0f, 26.0f) + 1.4f * std::sin(time_ * range(k, 22, 0.3f, 0.7f) + static_cast<float>(k)) - fallen;
        const float r = stormRadius(y) + range(k, 23, 0.6f, 5.4f);
        const float a = range(k, 24, 0.0f, kTau) + time_ * range(k, 25, 1.1f, 2.0f) * (6.5f / r);
        nu::DrawItem d = piece;
        d.material.rim = nu::Vec4{0.0f};
        const nu::Vec3 at = stormMiddle(y, time_) + nu::Vec3{r * std::cos(a), 0.0f, r * std::sin(a)};
        const nu::Vec3 axis = glm::normalize(nu::Vec3{range(k, 26, -1.0f, 1.0f), range(k, 27, 0.2f, 1.0f), range(k, 28, -1.0f, 1.0f)});
        const float size = range(k, 29, 0.28f, 1.15f) * (hash01(k, 33) < 0.14f ? 1.9f : 1.0f);
        const nu::Vec3 stretch = k % 3 != 0 ? nu::Vec3{range(k, 34, 0.9f, 2.1f), 1.0f, range(k, 35, 0.6f, 1.2f)} : nu::Vec3{1.0f}; // the flesh is torn into strips
        d.transform = glm::translate(nu::Mat4{1.0f}, at) * glm::rotate(nu::Mat4{1.0f}, -a, nu::Vec3{0.0f, 1.0f, 0.0f}) *
                      glm::rotate(nu::Mat4{1.0f}, time_ * range(k, 31, 0.6f, 2.2f), axis) * glm::scale(nu::Mat4{1.0f}, stretch * size);
        scene.draws.push_back(d);
    }

    if (flash_ > 0.12f && storm_ > 0.6f) { // the bolts: down its side, forking
        const auto bolt = [&](int seed, float y0, float y1, float a0, float width, const auto& self, int depth) -> void {
            constexpr int kSteps = 15;
            nu::Vec3 last{0.0f};
            for (int i = 0; i <= kSteps; ++i) {
                const float t = static_cast<float>(i) / kSteps;
                const float y = glm::mix(y0, y1, t);
                const float a = a0 + 1.5f * t + range(seed + i, 41, -0.17f, 0.17f);
                const float r = stormRadius(y) * 0.95f + range(seed + i, 42, 0.1f, 1.5f);
                const nu::Vec3 p = stormMiddle(y, time_) + nu::Vec3{r * std::cos(a), range(seed + i, 43, -0.7f, 0.7f), r * std::sin(a)};
                if (i > 0) {
                    const float thin = width * (1.0f - 0.6f * t);
                    const nu::Vec3 way = p - last;
                    for (const auto& [wide, bright] : {std::pair{thin, 16.0f}, std::pair{thin * 6.0f, 1.1f}}) {
                        nu::DrawItem d = view.along((p + last) * 0.5f, way, wide, glm::length(way) * 1.5f);
                        d.material.baseColor = {0.0f, 0.0f, 0.0f, 1.0f};
                        d.material.emissive = {nu::Vec3{0.72f, 0.60f, 1.0f} * (bright * flash_ * flash_), 1.0f};
                        d.material.mapFlags = nu::kMapSoftSprite;
                        d.blend = nu::BlendMode::Additive;
                        scene.draws.push_back(d);
                    }
                    if (depth > 0 && hash01(seed + i, 44) < 0.22f) {
                        self(seed * 7 + i, y, y - range(seed + i, 45, 4.0f, 9.0f), a + range(seed + i, 46, 0.1f, 0.5f), thin * 0.6f, self, depth - 1);
                    }
                }
                last = p;
            }
        };
        const int seed = static_cast<int>(boltSeed_) * 101;
        const nu::Vec3 eye = view.eye();
        const float toward = std::atan2(eye.z - kCombAt.y, eye.x - kCombAt.x); // on the side he sees
        for (int k = 0; k < 2; ++k) {
            bolt(seed + 40 * k, range(seed + k, 47, 18.0f, 31.0f), range(seed + k, 48, -14.0f, 4.0f), toward + range(seed + k, 49, -1.5f, 0.6f), 0.30f, bolt, 1);
        }
    }
}

void Comb::appendHaze(const SpriteView& view, nu::RenderScene& scene) const {
    const nu::Vec3 eye = view.eye();
    std::vector<nu::DrawItem>& out = scene.draws;
    // Low banks over the ground, in a grid of their own; only those near the eye.
    constexpr float kEvery = 11.0f;
    constexpr int kAround = 5;
    const int cx = static_cast<int>(std::floor(eye.x / kEvery));
    const int cz = static_cast<int>(std::floor(eye.z / kEvery));
    for (int j = -kAround; j <= kAround; ++j) {
        for (int i = -kAround; i <= kAround; ++i) {
            const int k = 3000 + (cz + j) * 89 + cx + i;
            nu::Vec3 p{(static_cast<float>(cx + i) + hash01(k, 501)) * kEvery, 0.0f, (static_cast<float>(cz + j) + hash01(k, 506)) * kEvery};
            const float fade = std::clamp((kEvery * static_cast<float>(kAround) - glm::length(p - nu::Vec3{eye.x, 0.0f, eye.z})) / 16.0f, 0.0f, 1.0f);
            if (fade <= 0.0f || ground_->distance(ground_->walk, {p.x, p.z}) < 0.6f) {
                continue;
            }
            const auto z = zonesAt(p);
            const float snow = z[static_cast<size_t>(CombZone::Snow)];
            const float sand = z[static_cast<size_t>(CombZone::Sand)];
            const float fire = z[static_cast<size_t>(CombZone::Fire)];
            const float still = 1.0f - snow - sand - fire;
            p.x += std::sin(time_ * 0.06f + static_cast<float>(k)) * 1.6f + sand * 3.0f * std::sin(time_ * 0.35f + static_cast<float>(k));
            p.y = ground_->sample(ground_->height, {p.x, p.z}) + 0.7f + 0.9f * sand;
            const float alpha = (0.16f * still + 0.36f * snow + 0.46f * sand + 0.30f * fire) * fade;
            haze(view, p, range(k, 504, 9.0f, 15.0f), 2.0f + 2.6f * sand + 0.8f * snow, nu::Vec3{1.35f + 0.25f * snow}, alpha, static_cast<float>(k % 97) * 3.7f, out);
        }
    }
    // Out of the drop, dragged round by the storm.
    if (storm_ > 0.0f && glm::length(nu::Vec2{eye.x, eye.z} - kCombAt) < 80.0f) {
        for (int k = 0; k < 16; ++k) {
            const float a = kTau * static_cast<float>(k) / 16.0f + time_ * range(k, 61, 0.16f, 0.28f);
            const float r = range(k, 62, 7.0f, 14.5f);
            const float y = range(k, 63, -9.0f, 1.2f);
            haze(view, {kCombAt.x + r * std::cos(a), y, kCombAt.y + r * std::sin(a)}, range(k, 64, 9.0f, 14.0f), range(k, 65, 3.0f, 6.0f), {1.05f, 0.88f, 1.35f}, 0.34f * storm_,
                 static_cast<float>(k) * 5.1f, out);
        }
        for (int k = 0; k < 14; ++k) { // and up under the ceiling, where it spreads
            const float a = kTau * static_cast<float>(k) / 14.0f + time_ * range(k, 66, 0.10f, 0.17f);
            const float r = range(k, 67, 9.0f, 23.0f);
            haze(view, {kCombAt.x + r * std::cos(a), 29.5f - 0.10f * r + range(k, 68, -1.5f, 1.5f), kCombAt.y + r * std::sin(a)}, range(k, 69, 13.0f, 21.0f), range(k, 70, 4.0f, 7.0f),
                 nu::Vec3{0.44f, 0.38f, 0.52f} * (1.0f + 1.6f * flash_), 0.72f * storm_, static_cast<float>(k) * 4.3f, out);
        }
    }
    // The branches' own light stands in their mouths. Haze takes the fog's colour, so that is taken out again.
    const auto here = zonesAt(eye);
    const nu::Vec3 fog = glm::max(scene.fogColor, nu::Vec3{0.01f});
    for (const Mouth& m : mouths_) {
        const float d = glm::length(m.at - eye);
        const float shown = (1.0f - smooth(0.15f, 0.7f, here[static_cast<size_t>(m.zone)])) * smooth(9.0f, 20.0f, d) * smooth(kSeen, 80.0f, d);
        for (int k = 0; k < 5; ++k) {
            const int id = 700 + static_cast<int>(&m - mouths_.data()) * 7 + k;
            const float a = time_ * range(id, 81, 0.05f, 0.11f) + static_cast<float>(k) * 1.26f;
            const nu::Vec3 at = m.at + nu::Vec3{std::cos(a) * m.size * 0.22f, (static_cast<float>(k) - 2.0f) * m.size * 0.17f, std::sin(a) * m.size * 0.22f};
            haze(view, at, m.size * range(id, 82, 1.1f, 1.5f), m.size * range(id, 83, 0.6f, 0.95f), m.color / fog, 0.62f * shown, static_cast<float>(id) * 1.9f, out);
        }
    }
    // Smoke stands over the vents.
    for (size_t v = 0; v < vents_.size(); ++v) {
        const Vent& vent = vents_[v];
        const float d = glm::length(vent.at - eye);
        const float shown = smooth(64.0f, 48.0f, d);
        if (shown <= 0.0f) {
            continue;
        }
        for (int k = 0; k < 7; ++k) {
            const int id = static_cast<int>(v) * 13 + k;
            const float t = std::fmod(time_ * range(id, 71, 0.085f, 0.12f) + static_cast<float>(k) / 7.0f, 1.0f);
            const nu::Vec3 at = vent.at + nu::Vec3{std::sin(time_ * 0.5f + static_cast<float>(id)) * 1.1f * t, 0.4f + 8.5f * t * vent.size, std::cos(time_ * 0.41f + static_cast<float>(id)) * 1.1f * t};
            const float size = vent.size * (1.5f + 4.2f * t);
            haze(view, at, size, size * 1.25f, nu::Vec3{1.55f, 1.40f, 1.38f}, 0.90f * shown * smooth(0.0f, 0.12f, t) * smooth(1.0f, 0.55f, t), static_cast<float>(id) * 2.9f, out, 0.85f);
        }
        appendGlow(view, vent.at + nu::Vec3{0.0f, 0.25f, 0.0f}, 2.6f * vent.size, nu::Vec3{0.85f, 0.055f, 0.022f} * (0.55f * shown * (0.8f + 0.2f * std::sin(time_ * 1.7f + static_cast<float>(v)))), out);
    }
}

void Comb::appendWeather(const SpriteView& view, nu::RenderScene& scene) const {
    const nu::Vec3 eye = view.eye();
    std::vector<nu::DrawItem>& out = scene.draws;
    constexpr nu::Vec3 kBox{30.0f, 13.0f, 30.0f}; // round the eye: what is left behind comes in again ahead
    const auto wrap = [&](nu::Vec3 p) {
        for (int a = 0; a < 3; ++a) {
            const float lo = eye[a] - kBox[a] * 0.5f;
            p[a] = lo + kBox[a] * (((p[a] - lo) / kBox[a]) - std::floor((p[a] - lo) / kBox[a]));
        }
        return p;
    };
    const auto sprite = [&](const nu::DrawItem& base, const nu::Vec3& color, float alpha, bool glow) {
        nu::DrawItem d = base;
        d.material.baseColor = glow ? nu::Vec4{0.0f, 0.0f, 0.0f, alpha} : nu::Vec4{color, alpha};
        d.material.emissive = glow ? nu::Vec4{color, 1.0f} : nu::Vec4{0.0f};
        d.material.mapFlags = nu::kMapSoftSprite;
        d.blend = glow ? nu::BlendMode::Additive : nu::BlendMode::Alpha;
        out.push_back(d);
    };
    for (size_t i = 0; i < motes_.size(); ++i) {
        const Mote& m = motes_[i];
        // Which weather it belongs to is settled where it is: at a border both are in the air.
        nu::Vec3 p = wrap(m.at * kBox);
        const float pick = hash01(static_cast<int>(i), 91);
        const auto z = zonesAt(p);
        float sum = 0.0f;
        CombZone zone = CombZone::Hall;
        for (size_t k = 0; k < kCombZones; ++k) {
            sum += z[k];
            if (pick <= sum) {
                zone = static_cast<CombZone>(k);
                break;
            }
        }
        const float t = time_ * m.speed;
        const auto shown = [&](const nu::Vec3& q) {
            const nu::Vec3 r = glm::abs(q - eye) / (kBox * 0.5f);
            return smooth(1.0f, 0.75f, std::max(r.x, std::max(r.y, r.z)));
        };
        switch (zone) {
        case CombZone::Snow: {
            p = wrap(m.at * kBox + nu::Vec3{0.9f * t + 0.5f * std::sin(t * 0.8f + m.phase), -1.15f * t, 0.45f * t + 0.5f * std::cos(t * 0.7f + m.phase)});
            const float s = 0.055f * m.size;
            sprite(view.facing(p, s, s), {0.62f, 0.70f, 0.80f}, 0.85f * shown(p), false);
            break;
        }
        case CombZone::Sand: {
            const nu::Vec3 wind{5.2f, -0.25f, 3.4f};
            p = wrap(m.at * kBox + wind * t + nu::Vec3{0.0f, 0.4f * std::sin(t * 1.9f + m.phase), 0.0f});
            sprite(view.along(p, wind, 0.018f * m.size, 0.34f * m.size), {0.55f, 0.42f, 0.25f}, 0.55f * shown(p), false);
            break;
        }
        case CombZone::Fire: {
            if (i % 6 == 0) { // a spark, crimson, going up
                p = wrap(m.at * kBox + nu::Vec3{0.4f * std::sin(t + m.phase), 0.9f * t, 0.4f * std::cos(t * 0.8f + m.phase)});
                const float blink = 0.5f + 0.5f * std::sin(t * 3.1f + m.phase);
                sprite(view.facing(p, 0.05f * m.size, 0.05f * m.size), nu::Vec3{3.4f, 0.24f, 0.08f} * blink, shown(p), true);
            } else { // cinders, turning over as they come down
                p = wrap(m.at * kBox + nu::Vec3{0.35f * std::sin(t * 0.7f + m.phase), -0.55f * t, 0.35f * std::cos(t * 0.6f + m.phase)});
                const float s = 0.062f * m.size;
                sprite(view.facing(p, s, s * (0.35f + 0.65f * std::abs(std::sin(t * 1.7f + m.phase)))), {0.030f, 0.026f, 0.026f}, 0.9f * shown(p), false);
            }
            break;
        }
        default: { // dust and shed skin, drawn round toward the storm
            if (i % 3 != 0) {
                break;
            }
            p = wrap(m.at * kBox + nu::Vec3{0.25f * std::sin(t * 0.4f + m.phase), 0.10f * t, 0.25f * std::cos(t * 0.36f + m.phase)});
            sprite(view.facing(p, 0.032f * m.size, 0.032f * m.size), {0.34f, 0.29f, 0.25f}, 0.45f * shown(p), false);
            break;
        }
        }
    }
    // Drops off the lumps, and the last of the ink fall.
    for (const Drip& d : drips_) {
        if (glm::length(d.from - eye) > 46.0f) {
            continue;
        }
        const float high = d.from.y - d.floor;
        const float fall = std::sqrt(2.0f * high / 9.8f);
        const float every = d.ink ? 0.55f + 0.5f * d.phase : 3.2f + 4.0f * d.phase;
        const float t = std::fmod(time_ + d.phase * 17.0f, every + fall);
        if (t < fall) {
            const nu::Vec3 p{d.from.x, d.from.y - 4.9f * t * t, d.from.z};
            sprite(view.along(p, {0.0f, 1.0f, 0.0f}, d.ink ? 0.10f : 0.055f, 0.12f + 0.055f * t * 9.8f), d.ink ? nu::Vec3{0.012f, 0.014f, 0.018f} : nu::Vec3{0.30f, 0.26f, 0.07f}, 0.95f, false);
        } else if (t < fall + 0.22f) {
            const float s = (t - fall) / 0.22f;
            sprite(view.facing({d.from.x, d.floor + 0.08f + 0.16f * s, d.from.z}, 0.25f + 0.5f * s, 0.12f + 0.25f * s), d.ink ? nu::Vec3{0.05f, 0.055f, 0.065f} : nu::Vec3{0.30f, 0.26f, 0.08f}, 0.45f * (1.0f - s), false);
        }
    }
}

} // namespace nine
