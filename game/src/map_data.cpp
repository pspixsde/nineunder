#include "map_data.hpp"

#include "nu/core/log.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace nine {
namespace {

void writeVec3(std::ostream& os, const nu::Vec3& v) {
    os << '[' << v.x << ", " << v.y << ", " << v.z << ']';
}

bool parseVec3(const std::string& s, size_t& i, nu::Vec3& out) {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t')) {
        ++i;
    }
    if (i >= s.size() || s[i] != '[') {
        return false;
    }
    ++i;
    float vals[3]{};
    for (int n = 0; n < 3; ++n) {
        while (i < s.size() && (s[i] == ' ' || s[i] == ',')) {
            ++i;
        }
        size_t end = i;
        while (end < s.size() && (s[end] == '-' || s[end] == '+' || s[end] == '.' || (s[end] >= '0' && s[end] <= '9') ||
                                  s[end] == 'e' || s[end] == 'E')) {
            ++end;
        }
        if (end == i) {
            return false;
        }
        vals[n] = std::strtof(s.c_str() + static_cast<long>(i), nullptr);
        i = end;
    }
    while (i < s.size() && s[i] != ']') {
        ++i;
    }
    if (i >= s.size() || s[i] != ']') {
        return false;
    }
    ++i;
    out = {vals[0], vals[1], vals[2]};
    return true;
}

} // namespace

ArenaMap makeDefaultArenaMap() {
    // A bare fallback (authored in v1 units); the real layout is assets/maps/arena_i.json.
    ArenaMap map;
    map.spawnPoint = {0.0f, 2.0f, 27.7f};
    map.nextLevelPoint = {0.0f, 0.05f, -49.3f};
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
    out << "  ],\n  \"waves\": [";
    for (size_t i = 0; i < map.waves.size(); ++i) {
        out << (i > 0 ? ", " : "") << "{\"imp\": " << map.waves[i].imps << ", \"hellhound\": " << map.waves[i].hellhounds
            << ", \"brute\": " << map.waves[i].brutes << '}';
    }
    out << "]\n}\n";
    NU_LOG_INFO("Saved arena map {}", path.string());
    return true;
}

bool loadArenaMap(const std::filesystem::path& path, ArenaMap& outMap) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    const std::string text = ss.str();

    ArenaMap map = makeDefaultArenaMap();
    map.objects.clear();

    auto findKey = [&](const char* key) -> size_t {
        const std::string needle = std::string("\"") + key + "\"";
        const size_t at = text.find(needle);
        if (at == std::string::npos) {
            return std::string::npos;
        }
        size_t i = at + needle.size();
        while (i < text.size() && text[i] != ':') {
            ++i;
        }
        return i < text.size() ? i + 1 : std::string::npos;
    };

    if (size_t i = findKey("arena"); i != std::string::npos) {
        map.arena = std::clamp(std::atoi(text.c_str() + i), 1, 9);
    }
    if (size_t i = findKey("spawn"); i != std::string::npos) {
        parseVec3(text, i, map.spawnPoint);
    }
    if (size_t i = findKey("nextLevel"); i != std::string::npos) {
        parseVec3(text, i, map.nextLevelPoint);
    }

    const size_t objectsKey = text.find("\"objects\"");
    if (objectsKey != std::string::npos) {
        size_t i = text.find('[', objectsKey);
        if (i != std::string::npos) {
            ++i;
            while (i < text.size()) {
                while (i < text.size() && text[i] != '{' && text[i] != ']') {
                    ++i;
                }
                if (i >= text.size() || text[i] == ']') {
                    break;
                }
                const size_t objEnd = text.find('}', i);
                if (objEnd == std::string::npos) {
                    break;
                }
                const std::string chunk = text.substr(i, objEnd - i + 1);
                MapObject obj{};
                obj.kind = MapObjectKind::Imp;
                if (const size_t typeKey = chunk.find("\"type\""); typeKey != std::string::npos) {
                    const size_t q0 = chunk.find('"', chunk.find(':', typeKey));
                    const size_t q1 = q0 == std::string::npos ? q0 : chunk.find('"', q0 + 1);
                    if (q1 != std::string::npos && !mapObjectKindFromName(chunk.substr(q0 + 1, q1 - q0 - 1), obj.kind)) {
                        NU_LOG_WARN("Unknown map object type in {}", path.string());
                        obj.kind = MapObjectKind::Imp;
                    }
                }
                size_t local = 0;
                const size_t posKey = chunk.find("\"pos\"");
                if (posKey != std::string::npos) {
                    local = posKey;
                    while (local < chunk.size() && chunk[local] != '[') {
                        ++local;
                    }
                    parseVec3(chunk, local, obj.position);
                }
                auto readFloatAfter = [&](const char* key, float& dst) {
                    const size_t k = chunk.find(key);
                    if (k == std::string::npos) {
                        return;
                    }
                    size_t p = k;
                    while (p < chunk.size() && chunk[p] != ':') {
                        ++p;
                    }
                    if (p < chunk.size()) {
                        dst = std::strtof(chunk.c_str() + static_cast<long>(p + 1), nullptr);
                    }
                };
                if (const size_t sizeKey = chunk.find("\"size\""); sizeKey != std::string::npos) {
                    size_t at = sizeKey;
                    while (at < chunk.size() && chunk[at] != '[') {
                        ++at;
                    }
                    parseVec3(chunk, at, obj.size);
                }
                readFloatAfter("\"aggroRadius\"", obj.aggroRadius);
                readFloatAfter("\"radius\"", obj.radius);
                readFloatAfter("\"yaw\"", obj.yaw);
                readFloatAfter("\"scale\"", obj.scale);
                float variant = 0.0f;
                readFloatAfter("\"variant\"", variant);
                obj.variant = static_cast<int>(variant);
                map.objects.push_back(obj);
                i = objEnd + 1;
            }
        }
    }

    // Optional wave list; older maps keep the default. v4: [{"imp": 2, "hellhound": 1}, ...];
    // before: [3, 4] (Imps only).
    if (size_t i = findKey("waves"); i != std::string::npos) {
        const size_t open = text.find('[', i);
        const size_t close = open == std::string::npos ? open : text.find(']', open);
        if (close != std::string::npos) {
            map.waves.clear();
            const std::string list = text.substr(open + 1, close - open - 1);
            const auto countAfter = [](const std::string& chunk, const char* key) {
                const size_t k = chunk.find(key);
                const size_t colon = k == std::string::npos ? k : chunk.find(':', k);
                return colon == std::string::npos ? 0 : std::max(0, std::atoi(chunk.c_str() + colon + 1));
            };
            if (list.find('{') != std::string::npos) {
                for (size_t at = list.find('{'); at != std::string::npos; at = list.find('{', at + 1)) {
                    const size_t end = list.find('}', at);
                    const std::string chunk = list.substr(at, end == std::string::npos ? std::string::npos : end - at);
                    const WaveSpec wave{countAfter(chunk, "\"imp\""), countAfter(chunk, "\"hellhound\""),
                                        countAfter(chunk, "\"brute\"")};
                    if (wave.total() > 0) {
                        map.waves.push_back(wave);
                    }
                }
            } else {
                std::istringstream items(list);
                std::string item;
                while (std::getline(items, item, ',')) {
                    const int count = std::atoi(item.c_str());
                    if (count > 0) {
                        map.waves.push_back({count, 0});
                    }
                }
            }
        }
    }

    int version = 1;
    if (size_t i = findKey("version"); i != std::string::npos) {
        version = std::atoi(text.c_str() + static_cast<long>(i));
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
    for (WaveSpec& wave : map.waves) {
        if (map.arena > 7) {
            wave.hellhounds = 0;
        }
        if (map.arena != 1) {
            wave.brutes = 0;
        }
    }
    std::erase_if(map.waves, [](const WaveSpec& wave) { return wave.total() == 0; });
    outMap = std::move(map);
    NU_LOG_INFO("Loaded arena map {} ({} objects)", path.string(), outMap.objects.size());
    return true;
}

} // namespace nine
