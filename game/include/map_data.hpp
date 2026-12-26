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
    Husk,      ///< The shell a soul left when it became an Imp (LORE.md), or one that still holds it (kHuskFull). Breaks.
    Tally,     ///< Set dressing: a Warden's tally slab (LORE.md).
    Brute,     ///< A placed Scavenger Brute.
    // Structures of the way through Arena I (docs/LEVELS.md).
    Rampart, ///< Ruined wall: long, low, with a pier.
    Coffin,  ///< A Collector's coffin: shut, standing open. Breaks.
    Cart,    ///< The hand cart they came on.
    Lantern, ///< A lamp post: pale light along the way.
    Ferry,   ///< An old ferry that went down at the landing.
    Scales,  ///< The great scales in the Weighing Court.
    Statue,  ///< A hooded clerk: whole, broken.
    Ribs,    ///< Bones of something vast, arching over a path: whole, broken; its skull.
    Pylon,   ///< Tower beside the drawbridge, with the sheave its chain runs over.
    Bridge,  ///< 0 the drawbridge (its foot; falls toward local +Z), 1 a stone bridge (its middle).
    Anchor,  ///< Holds one of the drawbridge's chains. Breaks.
    Crevice, ///< A split in the rock that Hellhounds come out of, toward local +Z.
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

/// What a stretch of ground is (level_ground.hpp).
enum class GroundKind {
    Room,   ///< A floor around `position`, `size` x and z across, corners rounded by `round`.
    Path,   ///< From `position` to `to`, `size.x` wide; its floor climbs evenly between them.
    Bridge, ///< As a path, with straight sides and nothing under it but what a Bridge object puts there.
    Side,   ///< Not ground: within it the land beside the ground stands as `side` says.
    Sink    ///< Not ground: a hole beside it, broken off in ledges, with ink at `position.y`.
};

struct GroundShape {
    GroundKind kind = GroundKind::Room;
    nu::Vec3 position{}; ///< y: the floor's height.
    nu::Vec3 to{};
    nu::Vec3 size{10.0f, 0.0f, 10.0f};
    float yaw = 0.0f; ///< Degrees.
    float round = 6.0f;
    float rough = 1.0f; ///< Metres its edge wanders.
    float side = 7.0f;  ///< How high the land stands beside it; below 0 it falls away into Inkin.
    float paved = 1.0f; ///< Share of the paving that is left, 0..1.

    bool operator==(const GroundShape&) const = default;
};

/// Map file version. v2: Arena I footprint scaled x1.3 around Scoriath's 2.3 m body
/// (docs/LEVELS.md); v1 files are migrated on load and saved back as v2. v3: terrain pieces
/// (`size`) and heights: every object's `pos` y is the surface it stands on. v4: waves name
/// how many of each enemy come (`{"imp": 2, "hellhound": 2, "brute": 1}`); a plain number is Imps only.
/// v5: `ground` (what he walks on) and `places` (the stops along the way, each with its own waves).
inline constexpr int kArenaMapVersion = 5;
inline constexpr float kArenaScaleV2 = 1.3f;

/// Variant of a Husk with an Imp still in it: it comes out with a wave, or when the husk is broken.
inline constexpr int kHuskFull = 1;

/// One wave: Imps out of the place's full husks, Hellhounds out of its crevices, Brutes out of the Wardens' den.
struct WaveSpec {
    int imps = 0;
    int hellhounds = 0;
    int brutes = 0;

    [[nodiscard]] int total() const { return imps + hellhounds + brutes; }
    bool operator==(const WaveSpec&) const = default;
};

/// One stop on the way through a level. The enemies standing in it belong to it: they hunt together,
/// and once they are dead its waves come out of the husks and crevices inside it.
struct MapPlace {
    std::string id;
    std::string name; ///< Title shown when he first comes here (LORE.md names the places).
    std::string line; ///< And the line under it.
    nu::Vec3 position{}; ///< Middle of a box, `size` x and z across.
    nu::Vec3 size{};
    float yaw = 0.0f; ///< Degrees.
    bool onAnchor = false; ///< Its waves wait until the chain anchor in it breaks.
    bool last = false;     ///< The Wardens come once its waves are dead.
    std::vector<WaveSpec> waves;

    [[nodiscard]] bool contains(const nu::Vec3& p) const;
};

struct ArenaMap {
    int arena = 1; ///< One-based. Older maps were all Arena I.
    nu::Vec3 spawnPoint{0.0f, 2.0f, 0.0f};
    nu::Vec3 nextLevelPoint{0.0f, 0.05f, -36.0f};
    std::vector<MapObject> objects{};
    std::vector<GroundShape> ground; ///< Empty: Arena I's court alone (level_ground.hpp).
    std::vector<MapPlace> places;    ///< In the order he comes to them; a map without any is one place.
    /// Of a map without places: enemies that come in each wave after the placed ones are dead.
    std::vector<WaveSpec> waves{{3, 0}, {4, 0}};
};

/// True for kinds that are pure set dressing (not enemies, ink pools or terrain).
[[nodiscard]] bool isPropKind(MapObjectKind kind);
/// A cage on a chain: it keeps the height the map gives it, and nobody walks into it.
[[nodiscard]] inline bool hangs(const MapObject& obj) {
    return obj.kind == MapObjectKind::Cage && obj.variant == 2;
}
/// Imps, Hellhounds and Brutes placed in the map.
[[nodiscard]] bool isEnemyKind(MapObjectKind kind);
/// Terraces, ramps, stairs and basins.
[[nodiscard]] bool isTerrainKind(MapObjectKind kind);
[[nodiscard]] bool mapObjectKindFromName(const std::string& name, MapObjectKind& out);

/// The place `p` belongs to; -1 between places.
[[nodiscard]] int placeAt(const ArenaMap& map, const nu::Vec3& p);

[[nodiscard]] ArenaMap makeDefaultArenaMap();
/// Scales every object's position (x, z) and every ink pool radius by `factor` about the origin.
void scaleArenaMap(ArenaMap& map, float factor);
[[nodiscard]] bool loadArenaMap(const std::filesystem::path& path, ArenaMap& outMap);
[[nodiscard]] bool saveArenaMap(const std::filesystem::path& path, const ArenaMap& map);
[[nodiscard]] const char* mapObjectKindName(MapObjectKind kind);

} // namespace nine
