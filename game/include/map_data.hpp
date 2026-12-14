#pragma once

#include "nu/math/math.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace nine {

enum class MapObjectKind {
    Imp,
    InkPool,
    Ruin,
    // Set dressing (all solid except bones).
    Pillar,
    Arch,
    Brazier,
    Bones,
    Urn,
    Cage,
    Count
};

struct MapObject {
    MapObjectKind kind = MapObjectKind::Imp;
    nu::Vec3 position{};
    float aggroRadius = 16.0f;
    float radius = 1.5f;
    float yaw = 0.0f;   ///< Degrees about +Y (set dressing).
    float scale = 1.0f; ///< Uniform scale (set dressing).
    int variant = 0;    ///< Shape variant (e.g. whole / broken pillar).
};

/// Map file version. v2: Arena I footprint scaled x1.3 around Scoriath's 2.3 m body
/// (docs/LEVELS.md); v1 files are migrated on load and saved back as v2.
inline constexpr int kArenaMapVersion = 2;
inline constexpr float kArenaScaleV2 = 1.3f;

struct ArenaMap {
    nu::Vec3 spawnPoint{0.0f, 2.0f, 0.0f};
    nu::Vec3 nextLevelPoint{0.0f, 0.05f, -36.0f};
    std::vector<MapObject> objects{};
    /// Imps rising from the ink pools in each wave after the placed Imps (wave 1) are dead.
    std::vector<int> waves{3, 4};
};

/// True for kinds that are pure set dressing (not Imps or ink pools).
[[nodiscard]] bool isPropKind(MapObjectKind kind);
[[nodiscard]] bool mapObjectKindFromName(const std::string& name, MapObjectKind& out);

[[nodiscard]] ArenaMap makeDefaultArenaMap();
/// Scales every position (x, z) and every ink pool radius by `factor` about the origin.
void scaleArenaMap(ArenaMap& map, float factor);
[[nodiscard]] bool loadArenaMap(const std::filesystem::path& path, ArenaMap& outMap);
[[nodiscard]] bool saveArenaMap(const std::filesystem::path& path, const ArenaMap& map);
[[nodiscard]] const char* mapObjectKindName(MapObjectKind kind);

} // namespace nine
