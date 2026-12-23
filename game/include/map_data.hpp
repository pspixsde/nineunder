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
    // Set dressing (all solid except bones; breakables.hpp says which ones break).
    Pillar,
    Arch,
    Brazier,
    Bones,
    Urn,
    Cage,
    // Terrain pieces (terrain.hpp): raised and sunken ground, placed in the editor.
    Terrace, ///< Raised platform; `size` = width, height, depth.
    Ramp,    ///< Slope rising toward local +Z; `size` = width, rise, run.
    Stairs,  ///< Broken flight of steps, like a ramp.
    Basin,   ///< Sunken court cut into the ground; `size.y` = depth.
    Hellhound, ///< A placed Hellhound (PLAYTEST #7); Imps are `Imp` above.
    Husk,      ///< Set dressing: the shell a soul left when it became an Imp (LORE.md).
    Tally,     ///< Set dressing: a Warden's tally slab (LORE.md).
    Brute,     ///< A placed Scavenger Brute.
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
    /// Terrain pieces: width (local x), height / rise / depth (y), length (local z).
    /// Their `position.y` is the height they stand on.
    nu::Vec3 size{6.0f, 1.8f, 6.0f};
};

/// Map file version. v2: Arena I footprint scaled x1.3 around Scoriath's 2.3 m body
/// (docs/LEVELS.md); v1 files are migrated on load and saved back as v2. v3: terrain pieces
/// (`size`) and heights: every object's `pos` y is the surface it stands on. v4: waves name
/// how many of each enemy rise (`{"imp": 2, "hellhound": 2, "brute": 1}`); a plain number is Imps only.
inline constexpr int kArenaMapVersion = 4;
inline constexpr float kArenaScaleV2 = 1.3f;

/// Enemies rising from the ink pools in one wave.
struct WaveSpec {
    int imps = 0;
    int hellhounds = 0;
    int brutes = 0;

    [[nodiscard]] int total() const { return imps + hellhounds + brutes; }
    bool operator==(const WaveSpec&) const = default;
};

struct ArenaMap {
    int arena = 1; ///< One-based. Older maps were all Arena I.
    nu::Vec3 spawnPoint{0.0f, 2.0f, 0.0f};
    nu::Vec3 nextLevelPoint{0.0f, 0.05f, -36.0f};
    std::vector<MapObject> objects{};
    /// Enemies rising from the ink pools in each wave after the placed ones (wave 1) are dead.
    std::vector<WaveSpec> waves{{3, 0}, {4, 0}};
};

/// True for kinds that are pure set dressing (not enemies, ink pools or terrain).
[[nodiscard]] bool isPropKind(MapObjectKind kind);
/// Imps, Hellhounds and Brutes placed in the map.
[[nodiscard]] bool isEnemyKind(MapObjectKind kind);
/// Terraces, ramps, stairs and basins.
[[nodiscard]] bool isTerrainKind(MapObjectKind kind);
[[nodiscard]] bool mapObjectKindFromName(const std::string& name, MapObjectKind& out);

[[nodiscard]] ArenaMap makeDefaultArenaMap();
/// Scales every position (x, z) and every ink pool radius by `factor` about the origin.
void scaleArenaMap(ArenaMap& map, float factor);
[[nodiscard]] bool loadArenaMap(const std::filesystem::path& path, ArenaMap& outMap);
[[nodiscard]] bool saveArenaMap(const std::filesystem::path& path, const ArenaMap& map);
[[nodiscard]] const char* mapObjectKindName(MapObjectKind kind);

} // namespace nine
