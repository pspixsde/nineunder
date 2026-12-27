#include "env_art.hpp"

#include "surface.hpp"

#include "nu/assets/gltf_loader.hpp"
#include "nu/assets/texture_loader.hpp"
#include "nu/core/log.hpp"
#include "nu/core/paths.hpp"

#include <algorithm>
#include <cmath>
#include <execution>
#include <future>
#include <numeric>
#include <optional>
#include <unordered_map>
#include <utility>

namespace nine {
namespace {

struct EnvSurface {
    const char* name;
    float tile; // metres
    nu::Vec3 tint{1.0f};
    float roughness = 1.0f;
    float metallic = 0.0f;
    const char* textures = nullptr; // another surface's maps
};

constexpr std::array<EnvSurface, kEnvMatCount> kSurfaces{{
    {"limestone", 2.0f},
    {"rubble", 3.77f},
    {"mud", 3.0f},
    {"slate", 2.0f},
    {"rock", 4.0f},
    {"wood", 1.0f},
    {"iron", 1.0f, nu::Vec3{1.0f}, 1.0f, 1.0f},
    {"plaster", 2.0f},
    {"bone", 2.0f, nu::Vec3{1.15f, 1.05f, 0.88f}, 0.75f, 0.0f, "limestone"},
    {"glow", 1.0f, nu::Vec3{0.02f}},
    {"clay", 1.0f, nu::Vec3{0.60f, 0.66f, 0.72f}},
    {"flesh", 3.0f}, // Velmora's Comb (kMapFlesh)
    {"ice", 2.0f, nu::Vec3{0.86f, 1.05f, 1.22f}, 0.14f, 0.0f, "limestone"},
}};

constexpr const char* kKitFiles[] = {"arena_columns", "arena_arches", "arena_ruins", "arena_iron", "arena_urns",
                                       "arena_husk",    "arena_tally",  "arena_wall",
                                       "arena_windows", "arena_piers", "arena_gate", "arena_den", "arena_crevice",
                                       "arena_ramparts", "arena_statues", "arena_scales", "arena_bridges", "arena_pylon", "arena_tolls",
                                       "arena_coffins", "arena_cart", "arena_lantern", "arena_ferry", "arena_ribs", "arena_snare",
                                       "arena_details", "arena_comb"};
constexpr const char* kMaps[] = {"albedo", "normal", "orm"};

[[nodiscard]] std::optional<EnvMat> matByName(std::string_view name) {
    for (size_t i = 0; i < kEnvMatCount; ++i) {
        if (name == kSurfaces[i].name) {
            return static_cast<EnvMat>(i);
        }
    }
    return std::nullopt;
}

/// The points of each connected part of `mesh` (a bar, a plate), around `middle`; rivets are left out.
[[nodiscard]] std::vector<std::vector<nu::Vec3>> convexParts(const nu::GltfMeshData& mesh, const nu::Vec3& middle) {
    std::map<std::array<int, 3>, uint32_t> known; // vertices are split at hard edges: join them by place
    std::vector<nu::Vec3> points;
    std::vector<uint32_t> of(mesh.vertices.size());
    for (size_t i = 0; i < mesh.vertices.size(); ++i) {
        const nu::Vec3& p = mesh.vertices[i].position;
        const std::array<int, 3> key{static_cast<int>(std::lround(p.x * 5000.0f)), static_cast<int>(std::lround(p.y * 5000.0f)),
                                     static_cast<int>(std::lround(p.z * 5000.0f))};
        const auto [it, fresh] = known.try_emplace(key, static_cast<uint32_t>(points.size()));
        if (fresh) {
            points.push_back(p - middle);
        }
        of[i] = it->second;
    }
    std::vector<uint32_t> parent(points.size());
    std::iota(parent.begin(), parent.end(), 0u);
    const auto root = [&](uint32_t i) {
        while (parent[i] != i) {
            i = parent[i] = parent[parent[i]];
        }
        return i;
    };
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const uint32_t a = root(of[mesh.indices[i]]);
        parent[root(of[mesh.indices[i + 1]])] = a;
        parent[root(of[mesh.indices[i + 2]])] = a;
    }
    std::map<uint32_t, std::vector<nu::Vec3>> parts;
    for (uint32_t i = 0; i < points.size(); ++i) {
        parts[root(i)].push_back(points[i]);
    }
    std::vector<std::vector<nu::Vec3>> out;
    for (auto& [first, part] : parts) {
        nu::Vec3 lo = part.front();
        nu::Vec3 hi = lo;
        for (const nu::Vec3& p : part) {
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
        if (parts.size() == 1 || glm::length(hi - lo) > 0.12f) {
            out.push_back(std::move(part));
        }
    }
    return out;
}

/// Tangents along texture u, averaged per vertex (the kit's files carry none).
void computeTangents(std::vector<nu::Vertex>& verts, const std::vector<uint32_t>& indices) {
    std::vector<nu::Vec3> acc(verts.size(), nu::Vec3{0.0f});
    for (size_t k = 0; k + 2 < indices.size(); k += 3) {
        const nu::Vertex& a = verts[indices[k]];
        const nu::Vertex& b = verts[indices[k + 1]];
        const nu::Vertex& c = verts[indices[k + 2]];
        const nu::Vec2 d1 = b.uv - a.uv;
        const nu::Vec2 d2 = c.uv - a.uv;
        const float det = d1.x * d2.y - d2.x * d1.y;
        if (std::abs(det) < 1.0e-10f) {
            continue;
        }
        const nu::Vec3 t = ((b.position - a.position) * d2.y - (c.position - a.position) * d1.y) / det;
        for (size_t i = k; i < k + 3; ++i) {
            acc[indices[i]] += t;
        }
    }
    for (size_t i = 0; i < verts.size(); ++i) {
        const nu::Vec3 t = acc[i] - verts[i].normal * glm::dot(acc[i], verts[i].normal);
        verts[i].tangent = {glm::dot(t, t) > 1.0e-12f ? glm::normalize(t) : faceTangent(verts[i].normal), 1.0f};
    }
}

[[nodiscard]] nu::CollisionMeshPtr collisionMesh(const std::vector<nu::Vertex>& verts, const std::vector<uint32_t>& indices) {
    std::vector<nu::Vec3> positions;
    positions.reserve(verts.size());
    for (const nu::Vertex& v : verts) {
        positions.push_back(v.position);
    }
    return nu::PhysicsWorld::buildMesh(positions, indices);
}

[[nodiscard]] Surface shotSurface(EnvMat mat) {
    switch (mat) {
    case EnvMat::Wood:
        return Surface::Wood;
    case EnvMat::Iron:
        return Surface::Iron;
    case EnvMat::Bone:
        return Surface::Bone;
    case EnvMat::Clay:
        return Surface::Clay;
    default:
        return Surface::Stone;
    }
}

/// Where "_shard_<k>" or "_ember_<k>" starts in a flying part's name (npos: not one).
[[nodiscard]] size_t shardMark(std::string_view name) {
    const size_t shard = name.find("_shard_");
    return shard != std::string_view::npos ? shard : name.find("_ember_");
}

struct KitScene {
    std::optional<nu::GltfSceneData> scene;
    std::vector<nu::CollisionMeshPtr> shotMeshes; ///< One per mesh of the scene.
};

} // namespace

float envTileSize(EnvMat mat) {
    return kSurfaces[static_cast<size_t>(mat)].tile;
}

SceneBuilder::SceneBuilder(float unit) {
    for (size_t i = 0; i < kEnvMatCount; ++i) {
        parts[i].tile = kSurfaces[i].tile;
        parts[i].unit = unit;
    }
}

const nu::GpuMesh* MeshPool::add(nu::MeshFactory& factory, const MeshBuilder& builder) {
    return &meshes.emplace_back(factory.create(builder.verts, builder.indices));
}

void MeshPool::destroy(nu::MeshFactory& factory) {
    for (nu::GpuMesh& m : meshes) {
        factory.destroy(m);
    }
    meshes.clear();
}

void EnvArt::load(nu::Renderer& renderer) {
    // Decoding is most of the cost, so all files decode at once; uploads stay on this thread.
    const auto decode = [](std::string file) {
        return std::async(std::launch::async, [path = nu::Paths::resolveData("textures/env/" + file)] { return nu::loadTextureCpu(path); });
    };
    std::array<std::array<std::future<std::optional<nu::CpuTexture>>, 3>, kEnvMatCount> maps;
    for (size_t i = 0; i < kEnvMatCount; ++i) {
        if (kSurfaces[i].textures == nullptr && static_cast<EnvMat>(i) != EnvMat::Glow) {
            for (size_t k = 0; k < 3; ++k) {
                maps[i][k] = decode(std::string(kSurfaces[i].name) + "_" + kMaps[k] + ".jpg");
            }
        }
    }
    std::vector<std::future<KitScene>> kits;
    for (const char* file : kKitFiles) {
        kits.push_back(std::async(std::launch::async, [path = nu::Paths::resolveData(std::string("models/env/") + file + ".glb")] {
            KitScene kit{nu::loadGltf(path), {}};
            if (kit.scene) {
                auto& meshes = kit.scene->meshes;
                kit.shotMeshes.resize(meshes.size());
                std::for_each(std::execution::par, meshes.begin(), meshes.end(), [&](nu::GltfMeshData& m) {
                    computeTangents(m.vertices, m.indices);
                    const bool passable = m.name.starts_with("grass") || m.name.ends_with(":glow") || m.name.find("_far:") != std::string::npos || shardMark(m.name) != std::string::npos;
                    kit.shotMeshes[static_cast<size_t>(&m - meshes.data())] = passable ? nullptr : collisionMesh(m.vertices, m.indices);
                });
            }
            return kit;
        }));
    }

    const auto view = [&](std::future<std::optional<nu::CpuTexture>>& f, bool srgb) -> VkImageView {
        const auto cpu = f.get();
        if (!cpu) {
            return VK_NULL_HANDLE; // loadTextureCpu logged it; the renderer's plain default stands in
        }
        images_.push_back(nu::uploadTexture(renderer.device(), *cpu, srgb));
        return images_.back().view;
    };
    for (size_t i = 0; i < kEnvMatCount; ++i) {
        if (maps[i][0].valid()) {
            const VkImageView albedo = view(maps[i][0], true);
            const VkImageView normal = view(maps[i][1], false);
            const VkImageView orm = view(maps[i][2], false);
            sets_[i] = renderer.createMaterialSet(albedo, normal, orm, VK_NULL_HANDLE);
        }
    }
    for (size_t i = 0; i < kEnvMatCount; ++i) {
        if (kSurfaces[i].textures != nullptr) {
            sets_[i] = sets_[static_cast<size_t>(*matByName(kSurfaces[i].textures))];
        }
    }

    size_t triangles = 0;
    for (size_t k = 0; k < kits.size(); ++k) {
        KitScene kit = kits[k].get();
        auto& scene = kit.scene;
        if (!scene) {
            NU_LOG_ERROR("Arena kit missing: models/env/{}.glb (build it with assets/source/env/kit.py)", kKitFiles[k]);
            continue;
        }
        std::vector<nu::MeshSource> sources;
        for (const nu::GltfMeshData& m : scene->meshes) {
            sources.push_back({m.vertices, m.indices});
        }
        std::vector<nu::GpuMesh> meshes = renderer.meshes().createAll(sources);
        for (size_t i = 0; i < scene->meshes.size(); ++i) { // "<piece>:<surface>"
            nu::GltfMeshData& m = scene->meshes[i];
            const bool scatter = std::string_view{kKitFiles[k]} == "arena_ruins" || m.name.starts_with("crag_") ||
                                 m.name.starts_with("ribs_") || m.name.starts_with("cart:"); // merged into the land (arena_dressing.cpp)
            const size_t colon = m.name.find(':');
            const auto mat = colon == std::string::npos ? std::nullopt : matByName(std::string_view{m.name}.substr(colon + 1));
            if (!mat) {
                NU_LOG_WARN("Arena kit mesh '{}' names no known surface", m.name);
                renderer.meshes().destroy(meshes[i]);
                continue;
            }
            Part part;
            part.mesh = std::move(meshes[i]);
            part.mat = *mat;
            part.shotMesh = kit.shotMeshes[i];
            triangles += m.indices.size() / 3;
            if (scatter) {
                part.verts = std::move(m.vertices);
                part.indices = std::move(m.indices);
            }
            const std::string piece = m.name.substr(0, colon);
            if (const size_t mark = shardMark(piece); mark != std::string::npos) {
                std::vector<Shard>& shards = shards_[piece.substr(0, mark)];
                nu::Vec3 lo{1.0e6f};
                nu::Vec3 hi{-1.0e6f};
                for (const nu::Vertex& v : m.vertices) {
                    lo = glm::min(lo, v.position);
                    hi = glm::max(hi, v.position);
                }
                if (shards.empty() || shards.back().name != piece) {
                    shards.push_back({piece, (lo + hi) * 0.5f, (hi - lo) * 0.5f, piece.compare(mark, 7, "_ember_") == 0, nullptr});
                    if (piece.starts_with("cage_")) {
                        shards.back().shape = nu::PhysicsWorld::buildDebris(convexParts(m, shards.back().center));
                    }
                } else { // another surface of the same part
                    Shard& s = shards.back();
                    lo = glm::min(lo, s.center - s.half);
                    hi = glm::max(hi, s.center + s.half);
                    s.center = (lo + hi) * 0.5f;
                    s.half = (hi - lo) * 0.5f;
                }
            }
            pieces_[piece].push_back(std::move(part));
        }
    }

    MeshBuilder quad;
    quad.quad({-0.5f, -0.5f, 0.0f}, {0.5f, -0.5f, 0.0f}, {0.5f, 0.5f, 0.0f}, {-0.5f, 0.5f, 0.0f}, nu::Vec3{1.0f});
    constexpr nu::Vec2 kUv[4] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
    for (size_t i = 0; i < 4; ++i) {
        quad.verts[i].uv = kUv[i];
    }
    sprite_ = renderer.meshes().create(quad.verts, quad.indices);
    MeshBuilder dome;
    constexpr int kSlices = 32;
    constexpr int kStacks = 16;
    const auto at = [](int stack, int slice) {
        const float a = 6.2831853f * static_cast<float>(slice) / kSlices;
        const float b = 3.1415927f * static_cast<float>(stack) / kStacks;
        return nu::Vec3{std::sin(b) * std::cos(a), std::cos(b), std::sin(b) * std::sin(a)};
    };
    for (int j = 0; j < kStacks; ++j) {
        for (int i = 0; i < kSlices; ++i) {
            dome.quad(at(j, i), at(j + 1, i), at(j + 1, i + 1), at(j, i + 1), nu::Vec3{1.0f});
        }
    }
    dome_ = renderer.meshes().create(dome.verts, dome.indices);
    NU_LOG_INFO("Arena art: {} kit pieces ({} triangles), {} textures", pieces_.size(), triangles, images_.size());
}

void EnvArt::destroy(nu::Renderer& renderer) {
    for (auto& [name, parts] : pieces_) {
        for (Part& p : parts) {
            renderer.meshes().destroy(p.mesh);
        }
    }
    pieces_.clear();
    shards_.clear();
    for (nu::GpuMesh* m : {&sprite_, &dome_}) {
        if (m->indexCount > 0) {
            renderer.meshes().destroy(*m);
        }
        *m = {};
    }
    for (size_t i = 0; i < kEnvMatCount; ++i) {
        if (sets_[i] && kSurfaces[i].textures == nullptr) {
            vkFreeDescriptorSets(renderer.device().device(), renderer.materialDescriptorPool(), 1, &sets_[i]);
        }
        sets_[i] = VK_NULL_HANDLE;
    }
    for (nu::AllocatedImage& img : images_) {
        renderer.device().destroyImage(img);
    }
    images_.clear();
}

void EnvArt::dress(nu::DrawItem& draw, EnvMat mat) const {
    const EnvSurface& s = kSurfaces[static_cast<size_t>(mat)];
    draw.materialSet = sets_[static_cast<size_t>(mat)];
    draw.material.baseColor = {s.tint, 1.0f};
    draw.material.roughness = s.roughness;
    draw.material.metallic = s.metallic;
    draw.material.mapFlags = (mat == EnvMat::Flesh ? nu::kMapFlesh : nu::kMapSurface) + (draw.materialSet ? (mat == EnvMat::Ice ? 0.0f : nu::kMapBaseColor + nu::kMapNormal) : 0.0f);
}

bool EnvArt::append(std::string_view piece, const nu::Mat4& transform, std::vector<nu::DrawItem>& out,
                    const nu::Vec4& highlight, bool castShadow) const {
    const auto it = pieces_.find(piece);
    if (it == pieces_.end()) {
        return false;
    }
    for (const Part& p : it->second) {
        nu::DrawItem d;
        d.mesh = &p.mesh;
        d.transform = transform;
        dress(d, p.mat);
        d.material.emissive = highlight;
        d.castShadow = castShadow;
        out.push_back(d);
    }
    return true;
}

bool EnvArt::merge(std::string_view piece, const nu::Mat4& transform, SceneBuilder& out, const nu::Vec3& tint, float wet) const {
    const auto it = pieces_.find(piece);
    if (it == pieces_.end()) {
        return false;
    }
    for (const Part& p : it->second) {
        out[p.mat].append(p.verts, p.indices, transform, tint, wet);
    }
    return true;
}

std::vector<MeshBuilder> inTiles(const MeshBuilder& mesh, float metres) {
    std::map<std::pair<int, int>, MeshBuilder> tiles;
    std::vector<std::pair<const MeshBuilder*, uint32_t>> home(mesh.verts.size()); // per vertex: its first tile, and where it is there
    std::map<std::pair<int, int>, std::unordered_map<uint32_t, uint32_t>> moved;
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const nu::Vec3 mid = (mesh.verts[mesh.indices[i]].position + mesh.verts[mesh.indices[i + 1]].position + mesh.verts[mesh.indices[i + 2]].position) *
                             (mesh.unit / 3.0f);
        const std::pair<int, int> key{static_cast<int>(std::floor(mid.x / metres)), static_cast<int>(std::floor(mid.z / metres))};
        MeshBuilder& tile = tiles[key];
        auto& known = moved[key];
        for (size_t k = i; k < i + 3; ++k) {
            const uint32_t v = mesh.indices[k];
            uint32_t index = static_cast<uint32_t>(tile.verts.size());
            if (home[v].first == &tile) {
                index = home[v].second;
            } else if (home[v].first == nullptr) {
                home[v] = {&tile, index};
            } else { // a second tile uses it too
                index = known.try_emplace(v, index).first->second;
            }
            if (index == tile.verts.size()) {
                tile.verts.push_back(mesh.verts[v]);
            }
            tile.indices.push_back(index);
        }
    }
    std::vector<MeshBuilder> out;
    for (auto& [key, tile] : tiles) {
        out.push_back(std::move(tile));
    }
    return out;
}

void EnvArt::upload(nu::MeshFactory& factory, const SceneBuilder& scene, MeshPool& pool, std::vector<nu::DrawItem>& out,
                    bool castShadow) const {
    std::array<std::vector<MeshBuilder>, kEnvMatCount> tiles;
    std::for_each(std::execution::par, tiles.begin(), tiles.end(), [&](std::vector<MeshBuilder>& own) {
        own = inTiles(scene.parts[static_cast<size_t>(&own - tiles.data())], kTileMetres);
    });
    std::vector<nu::MeshSource> sources;
    for (const std::vector<MeshBuilder>& own : tiles) {
        for (const MeshBuilder& tile : own) {
            sources.push_back({tile.verts, tile.indices});
        }
    }
    std::vector<nu::GpuMesh> meshes = factory.createAll(sources);
    auto mesh = meshes.begin();
    for (size_t i = 0; i < kEnvMatCount; ++i) {
        for (size_t k = 0; k < tiles[i].size(); ++k) {
            nu::DrawItem d;
            d.mesh = &pool.meshes.emplace_back(std::move(*mesh++));
            dress(d, static_cast<EnvMat>(i));
            d.castShadow = castShadow;
            out.push_back(d);
        }
    }
}

const std::vector<EnvArt::Shard>& EnvArt::shards(std::string_view piece) const {
    static const std::vector<Shard> kNone;
    const auto it = shards_.find(piece);
    return it != shards_.end() ? it->second : kNone;
}

bool EnvArt::addShotBodies(std::string_view piece, const nu::Vec3& at, const nu::Quat& turn, float scale, nu::PhysicsWorld& physics,
                           std::vector<nu::PhysicsBodyId>* bodies, size_t object) const {
    const auto it = pieces_.find(piece);
    if (it == pieces_.end()) {
        return false;
    }
    for (const Part& p : it->second) {
        const nu::PhysicsBodyId body = physics.addMesh(p.shotMesh, at, turn, scale, false);
        physics.setUserData(body, surfaceUserData(shotSurface(p.mat), BodyUse::Shots, object));
        if (bodies != nullptr && body.valid) {
            bodies->push_back(body);
        }
    }
    return true;
}

void addShotBodies(const SceneBuilder& scene, float scale, nu::PhysicsWorld& physics, std::vector<nu::PhysicsBodyId>* bodies, BodyUse use) {
    // In tiles, so that the shapes of a big scene build side by side.
    std::array<std::vector<nu::CollisionMeshPtr>, kEnvMatCount> shapes;
    std::for_each(std::execution::par, shapes.begin(), shapes.end(), [&](std::vector<nu::CollisionMeshPtr>& own) {
        const MeshBuilder& part = scene.parts[static_cast<size_t>(&own - shapes.data())];
        if (part.empty()) {
            return;
        }
        const std::vector<MeshBuilder> tiles = inTiles(part, kTileMetres);
        own.resize(tiles.size());
        std::transform(std::execution::par, tiles.begin(), tiles.end(), own.begin(),
                       [](const MeshBuilder& tile) { return collisionMesh(tile.verts, tile.indices); });
    });
    for (size_t i = 0; i < kEnvMatCount; ++i) {
        for (const nu::CollisionMeshPtr& shape : shapes[i]) {
            const nu::PhysicsBodyId body = physics.addMesh(shape, nu::Vec3{0.0f}, nu::Quat{1.0f, 0.0f, 0.0f, 0.0f}, scale, false);
            physics.setUserData(body, surfaceUserData(shotSurface(static_cast<EnvMat>(i)), use));
            if (bodies != nullptr && body.valid) {
                bodies->push_back(body);
            }
        }
    }
}

} // namespace nine
