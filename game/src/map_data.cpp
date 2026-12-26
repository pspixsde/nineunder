#include "map_data.hpp"

#include "nu/core/log.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <string>

namespace nine {
namespace {

void writeVec3(std::ostream& os, const nu::Vec3& v) {
    os << '[' << v.x << ", " << v.y << ", " << v.z << ']';
}

using Json = nlohmann::json;

void read(const Json& j, const char* key, float& out) {
    if (const auto it = j.find(key); it != j.end() && it->is_number()) {
        out = it->get<float>();
    }
}

void read(const Json& j, const char* key, int& out) {
    if (const auto it = j.find(key); it != j.end() && it->is_number()) {
        out = it->get<int>();
    }
}

void read(const Json& j, const char* key, bool& out) {
    if (const auto it = j.find(key); it != j.end() && it->is_boolean()) {
        out = it->get<bool>();
    }
}

void read(const Json& j, const char* key, std::string& out) {
    if (const auto it = j.find(key); it != j.end() && it->is_string()) {
        out = it->get<std::string>();
    }
}

void read(const Json& j, const char* key, nu::Vec3& out) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_array() || it->size() != 3) {
        return;
    }
    if ((*it)[0].is_number() && (*it)[1].is_number() && (*it)[2].is_number()) {
        out = {(*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>()};
    }
}

/// v4: [{"imp": 2, "hellhound": 1}, ...]; before: [3, 4] (Imps only).
[[nodiscard]] std::vector<WaveSpec> readWaves(const Json& list) {
    std::vector<WaveSpec> waves;
    for (const Json& j : list) {
        WaveSpec wave;
        if (j.is_number()) {
            wave.imps = j.get<int>();
        } else if (j.is_object()) {
            read(j, "imp", wave.imps);
            read(j, "hellhound", wave.hellhounds);
            read(j, "brute", wave.brutes);
        }
        wave.imps = std::max(0, wave.imps);
        wave.hellhounds = std::max(0, wave.hellhounds);
        wave.brutes = std::max(0, wave.brutes);
        waves.push_back(wave);
    }
    return waves;
}

void writeWaves(std::ostream& out, const std::vector<WaveSpec>& waves) {
    out << '[';
    for (size_t i = 0; i < waves.size(); ++i) {
        out << (i > 0 ? ", " : "") << "{\"imp\": " << waves[i].imps << ", \"hellhound\": " << waves[i].hellhounds
            << ", \"brute\": " << waves[i].brutes << '}';
    }
    out << ']';
}

constexpr const char* kGroundNames[] = {"room", "path", "bridge", "side", "sink"};

/// Enemies a map's arena does not have are left out, placed or in a wave.
void applyRoster(std::vector<WaveSpec>& waves, int arena) {
    for (WaveSpec& wave : waves) {
        if (arena > 7) {
            wave.hellhounds = 0;
        }
        if (arena != 1) {
            wave.brutes = 0;
        }
    }
    std::erase_if(waves, [](const WaveSpec& wave) { return wave.total() == 0; });
}

} // namespace

ArenaMap makeDefaultArenaMap() {
    // A bare fallback (authored in v1 units); the real layout is assets/maps/arena_i.json.
    ArenaMap map;
    map.spawnPoint = {0.0f, 2.0f, 27.7f};
    map.nextLevelPoint = {0.0f, 0.05f, -71.3f};
    map.objects = {
        {MapObjectKind::Imp, {18.0f, 0.0f, 14.0f}, 16.0f, 1.5f},
        {MapObjectKind::InkPool, {4.0f, 0.05f, 4.0f}, 16.0f, 1.5f},
        {MapObjectKind::InkPool, {-10.0f, 0.05f, 2.0f}, 16.0f, 1.5f},
        {MapObjectKind::InkPool, {8.0f, 0.05f, -8.0f}, 16.0f, 1.5f},
        {MapObjectKind::Ruin, {-8.0f, 0.5f, 6.0f}, 16.0f, 1.0f},
        {MapObjectKind::Ruin, {10.0f, 0.5f, -4.0f}, 16.0f, 1.0f},
        {MapObjectKind::Ruin, {-14.0f, 0.5f, -10.0f}, 16.0f, 1.0f},
        {MapObjectKind::Ruin, {6.0f, 0.5f, 12.0f}, 16.0f, 1.0f},
        {MapObjectKind::Ruin, {-3.0f, 0.5f, -16.0f}, 16.0f, 1.0f},
        {MapObjectKind::Ruin, {16.0f, 0.5f, 8.0f}, 16.0f, 1.0f},
    };
    for (int k = 0; k < 7; ++k) { // enough for its waves
        MapObject husk{MapObjectKind::Husk, {-9.0f + 3.0f * static_cast<float>(k), 0.0f, -6.0f}};
        husk.variant = kHuskFull;
        map.objects.push_back(husk);
    }
    scaleArenaMap(map, kArenaScaleV2); // authored in v1 units
    return map;
}

const char* mapObjectKindName(MapObjectKind kind) {
    switch (kind) {
    case MapObjectKind::Imp:
        return "imp";
    case MapObjectKind::InkPool:
        return "inkPool";
    case MapObjectKind::Ruin:
        return "ruin";
    case MapObjectKind::Pillar:
        return "pillar";
    case MapObjectKind::Arch:
        return "arch";
    case MapObjectKind::Brazier:
        return "brazier";
    case MapObjectKind::Bones:
        return "bones";
    case MapObjectKind::Urn:
        return "urn";
    case MapObjectKind::Cage:
        return "cage";
    case MapObjectKind::Terrace:
        return "terrace";
    case MapObjectKind::Ramp:
        return "ramp";
    case MapObjectKind::Stairs:
        return "stairs";
    case MapObjectKind::Basin:
        return "basin";
    case MapObjectKind::Hellhound:
        return "hellhound";
    case MapObjectKind::Husk:
        return "husk";
    case MapObjectKind::Tally:
        return "tally";
    case MapObjectKind::Brute:
        return "brute";
    case MapObjectKind::Rampart:
        return "rampart";
    case MapObjectKind::Coffin:
        return "coffin";
    case MapObjectKind::Cart:
        return "cart";
    case MapObjectKind::Lantern:
        return "lantern";
    case MapObjectKind::Ferry:
        return "ferry";
    case MapObjectKind::Scales:
        return "scales";
    case MapObjectKind::Statue:
        return "statue";
    case MapObjectKind::Ribs:
        return "ribs";
    case MapObjectKind::Pylon:
        return "pylon";
    case MapObjectKind::Bridge:
        return "bridge";
    case MapObjectKind::Anchor:
        return "anchor";
    case MapObjectKind::Crevice:
        return "crevice";
    case MapObjectKind::Count:
        break;
    }
    return "imp";
}

bool mapObjectKindFromName(const std::string& name, MapObjectKind& out) {
    for (int k = 0; k < static_cast<int>(MapObjectKind::Count); ++k) {
        const auto kind = static_cast<MapObjectKind>(k);
        if (name == mapObjectKindName(kind)) {
            out = kind;
            return true;
        }
    }
    return false;
}

bool isPropKind(MapObjectKind kind) {
    return !isEnemyKind(kind) && kind != MapObjectKind::InkPool && kind != MapObjectKind::Count &&
           !isTerrainKind(kind);
}

bool isEnemyKind(MapObjectKind kind) {
    return kind == MapObjectKind::Imp || kind == MapObjectKind::Hellhound || kind == MapObjectKind::Brute;
}

bool isTerrainKind(MapObjectKind kind) {
    return kind == MapObjectKind::Terrace || kind == MapObjectKind::Ramp || kind == MapObjectKind::Stairs ||
           kind == MapObjectKind::Basin;
}

bool MapPlace::contains(const nu::Vec3& p) const {
    const float c = std::cos(glm::radians(yaw));
    const float s = std::sin(glm::radians(yaw));
    const nu::Vec2 d{p.x - position.x, p.z - position.z};
    return std::abs(d.x * c - d.y * s) <= size.x * 0.5f && std::abs(d.x * s + d.y * c) <= size.z * 0.5f;
}

int placeAt(const ArenaMap& map, const nu::Vec3& p) {
    for (size_t i = 0; i < map.places.size(); ++i) {
        if (map.places[i].contains(p)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void scaleArenaMap(ArenaMap& map, float factor) {
    const auto scaleXZ = [factor](nu::Vec3& p) {
        p.x *= factor;
        p.z *= factor;
    };
    scaleXZ(map.spawnPoint);
    scaleXZ(map.nextLevelPoint);
    for (MapObject& o : map.objects) {
        scaleXZ(o.position);
        if (o.kind == MapObjectKind::InkPool) {
            o.radius *= factor;
        }
    }
}

bool saveArenaMap(const std::filesystem::path& path, const ArenaMap& map) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);

    std::ofstream out(path, std::ios::binary);
    if (!out) {
        NU_LOG_WARN("Failed to save map {}", path.string());
        return false;
    }

    out << "{\n  \"version\": " << kArenaMapVersion << ",\n  \"arena\": " << map.arena << ",\n  \"spawn\": ";
    writeVec3(out, map.spawnPoint);
    out << ",\n  \"nextLevel\": ";
    writeVec3(out, map.nextLevelPoint);
    if (!map.ground.empty()) {
        out << ",\n  \"ground\": [\n";
        for (size_t i = 0; i < map.ground.size(); ++i) {
            const GroundShape& g = map.ground[i];
            out << "    {\"type\": \"" << kGroundNames[static_cast<size_t>(g.kind)] << "\", \"pos\": ";
            writeVec3(out, g.position);
            if (g.kind == GroundKind::Path || g.kind == GroundKind::Bridge) {
                out << ", \"to\": ";
                writeVec3(out, g.to);
            }
            out << ", \"size\": ";
            writeVec3(out, g.size);
            out << ", \"yaw\": " << g.yaw << ", \"round\": " << g.round << ", \"rough\": " << g.rough << ", \"side\": " << g.side
                << ", \"paved\": " << g.paved << '}' << (i + 1 < map.ground.size() ? ",\n" : "\n");
        }
        out << "  ]";
    }
    if (!map.places.empty()) {
        out << ",\n  \"places\": [\n";
        for (size_t i = 0; i < map.places.size(); ++i) {
            const MapPlace& p = map.places[i];
            out << "    {\"id\": " << Json(p.id).dump() << ", \"name\": " << Json(p.name).dump() << ", \"line\": " << Json(p.line).dump()
                << ", \"pos\": ";
            writeVec3(out, p.position);
            out << ", \"size\": ";
            writeVec3(out, p.size);
            out << ", \"yaw\": " << p.yaw << ", \"onAnchor\": " << (p.onAnchor ? "true" : "false") << ", \"last\": " << (p.last ? "true" : "false")
                << ", \"waves\": ";
            writeWaves(out, p.waves);
            out << '}' << (i + 1 < map.places.size() ? ",\n" : "\n");
        }
        out << "  ]";
    }
    out << ",\n  \"objects\": [\n";
    for (size_t i = 0; i < map.objects.size(); ++i) {
        const MapObject& o = map.objects[i];
        out << "    {\"type\": \"" << mapObjectKindName(o.kind) << "\", \"pos\": ";
        writeVec3(out, o.position);
        out << ", \"aggroRadius\": " << o.aggroRadius << ", \"radius\": " << o.radius;
        if (isPropKind(o.kind)) {
            out << ", \"yaw\": " << o.yaw << ", \"scale\": " << o.scale << ", \"variant\": " << o.variant;
        } else if (isTerrainKind(o.kind)) {
            out << ", \"yaw\": " << o.yaw << ", \"variant\": " << o.variant << ", \"size\": ";
            writeVec3(out, o.size);
        }
        out << '}';
        if (i + 1 < map.objects.size()) {
            out << ',';
        }
        out << '\n';
    }
    out << "  ]";
    if (map.places.empty()) {
        out << ",\n  \"waves\": ";
        writeWaves(out, map.waves);
    }
    out << "\n}\n";
    NU_LOG_INFO("Saved arena map {}", path.string());
    return true;
}

bool loadArenaMap(const std::filesystem::path& path, ArenaMap& outMap) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    const Json root = Json::parse(in, nullptr, false);
    if (!root.is_object()) {
        NU_LOG_WARN("Map {} is not valid JSON", path.string());
        return false;
    }

    ArenaMap map = makeDefaultArenaMap();
    map.objects.clear();
    int version = 1;
    read(root, "version", version);
    read(root, "arena", map.arena);
    map.arena = std::clamp(map.arena, 1, 9);
    read(root, "spawn", map.spawnPoint);
    read(root, "nextLevel", map.nextLevelPoint);

    static const Json kNone = Json::array();
    const auto list = [&root](const char* key) -> const Json& {
        const auto it = root.find(key);
        return it != root.end() && it->is_array() ? *it : kNone;
    };
    for (const Json& j : list("ground")) {
        GroundShape g;
        std::string type;
        read(j, "type", type);
        for (size_t k = 0; k < std::size(kGroundNames); ++k) {
            if (type == kGroundNames[k]) {
                g.kind = static_cast<GroundKind>(k);
            }
        }
        read(j, "pos", g.position);
        read(j, "to", g.to);
        read(j, "size", g.size);
        read(j, "yaw", g.yaw);
        read(j, "round", g.round);
        read(j, "rough", g.rough);
        read(j, "side", g.side);
        read(j, "paved", g.paved);
        map.ground.push_back(g);
    }
    for (const Json& j : list("places")) {
        MapPlace p;
        read(j, "id", p.id);
        read(j, "name", p.name);
        read(j, "line", p.line);
        read(j, "pos", p.position);
        read(j, "size", p.size);
        read(j, "yaw", p.yaw);
        read(j, "onAnchor", p.onAnchor);
        read(j, "last", p.last);
        if (const auto it = j.find("waves"); it != j.end() && it->is_array()) {
            p.waves = readWaves(*it);
        }
        map.places.push_back(std::move(p));
    }
    for (const Json& j : list("objects")) {
        MapObject obj{};
        std::string type = mapObjectKindName(MapObjectKind::Imp);
        read(j, "type", type);
        if (!mapObjectKindFromName(type, obj.kind)) {
            NU_LOG_WARN("Unknown map object type \"{}\" in {}", type, path.string());
            obj.kind = MapObjectKind::Imp;
        }
        read(j, "pos", obj.position);
        read(j, "aggroRadius", obj.aggroRadius);
        read(j, "radius", obj.radius);
        read(j, "yaw", obj.yaw);
        read(j, "scale", obj.scale);
        read(j, "variant", obj.variant);
        read(j, "size", obj.size);
        map.objects.push_back(obj);
    }
    if (!map.places.empty()) {
        map.waves.clear(); // each place has its own
    } else if (root.contains("waves")) { // older maps keep the default
        map.waves = readWaves(list("waves"));
    }

    if (version < 2) {
        scaleArenaMap(map, kArenaScaleV2);
        NU_LOG_INFO("Arena map {} is v{}: scaled x{} to v2 (save to keep)", path.string(), version, kArenaScaleV2);
    }

    // Keep the roster consistent for placed enemies and ink reinforcements alike.
    std::erase_if(map.objects, [&](const MapObject& o) {
        return (map.arena > 7 && o.kind == MapObjectKind::Hellhound) ||
               (map.arena != 1 && o.kind == MapObjectKind::Brute);
    });
    applyRoster(map.waves, map.arena);
    for (MapPlace& p : map.places) {
        applyRoster(p.waves, map.arena);
    }
    outMap = std::move(map);
    NU_LOG_INFO("Loaded arena map {} ({} objects)", path.string(), outMap.objects.size());
    return true;
}

} // namespace nine
