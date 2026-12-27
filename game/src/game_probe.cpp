// `--probe 1`, second half: spots he or an enemy can get into and not out of again. He is walked over the whole
// arena with his own body and controller, so everything that stops him in play stops him here.
#include "game_app.hpp"

#include "game_constants.hpp"
#include "player_body.hpp"
#include "surface.hpp"

#include "nu/core/log.hpp"
#include "nu/physics/character_controller.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <future>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace nine {
namespace {

constexpr float kTick = 1.0f / 60.0f;
constexpr int kWalkTicks = 7; ///< Of each step: 0.8 m, a cell further even across it.
constexpr int kFallTicks = 150;
constexpr float kCell = 0.5f;
constexpr float kLevel = 0.6f; ///< Two heights over one cell this far apart are two places.

struct Spot {
    nu::Vec3 at{};
    bool jammed = false; ///< He hangs between things and never lands.
};

/// Everything the search has seen, and from where each of it can be reached.
struct Search {
    std::vector<Spot> spots;
    std::vector<std::vector<uint32_t>> from;
    std::unordered_map<uint64_t, uint32_t> index;

    [[nodiscard]] static uint64_t key(const nu::Vec3& p) {
        const auto part = [](float v, float size) { return static_cast<uint64_t>(static_cast<int64_t>(std::floor(v / size)) + 4096); };
        return part(p.x, kCell) << 32u | part(p.z, kCell) << 16u | part(p.y, kLevel);
    }
    uint32_t add(const Spot& s) {
        const auto [it, fresh] = index.try_emplace(key(s.at), static_cast<uint32_t>(spots.size()));
        if (fresh) {
            spots.push_back(s);
            from.emplace_back();
        }
        return it->second;
    }
};

/// Spots that lie together, as one line each in the log.
template <typename Report>
void inClusters(std::vector<nu::Vec3> points, const Report& report) {
    while (!points.empty()) {
        std::vector<nu::Vec3> group{points.back()};
        points.pop_back();
        for (size_t i = 0; i < group.size(); ++i) {
            for (size_t k = points.size(); k-- > 0;) {
                if (glm::length(points[k] - group[i]) < 1.3f) {
                    group.push_back(points[k]);
                    points[k] = points.back();
                    points.pop_back();
                }
            }
        }
        nu::Vec3 mid{0.0f};
        for (const nu::Vec3& p : group) {
            mid += p / static_cast<float>(group.size());
        }
        report(mid, group.size());
    }
}

} // namespace

void GameApp::probeChains() {
    for (size_t i = 0; i < encounter_.tolls.size(); ++i) {
        const TollChain& chain = encounter_.tolls[i];
        const ChainFloor& floor = chainFloors_[i];
        const nu::Vec3 pylon = arenaMap_.objects[chain.pylon].position;
        float least = 1.0e6f;
        nu::Vec3 where{0.0f};
        for (size_t k = 0; k <= chain.body.links(); ++k) {
            const nu::Vec3 p = chain.body.joint(k);
            if (glm::distance(p, chain.shackle) < 2.5f || glm::length(nu::Vec2{p.x - pylon.x, p.z - pylon.z}) < 2.0f) {
                continue; // what it is fastened to
            }
            for (int s = 0; s < 9; ++s) {
                const nu::Vec2 at{p.x + 0.45f * static_cast<float>(s % 3 - 1), p.z + 0.45f * static_cast<float>(s / 3 - 1)};
                if (const float room = p.y - kTollHalfWidth - floor.at(floor.height, at); room < least) {
                    least = room;
                    where = p;
                }
            }
        }
        // Props that can be broken are not in that floor: they are measured as uprights, a brazier with its flame.
        for (size_t o = 0; o < arenaMap_.objects.size(); ++o) {
            const MapObject& object = arenaMap_.objects[o];
            if (o == chain.anchor || o == chain.pylon || hitsToBreak(object.kind, tuning_.breakables) <= 0) {
                continue;
            }
            const float tall = object.kind == MapObjectKind::Brazier ? 2.6f : 2.0f;
            for (size_t k = 0; k <= chain.body.links(); ++k) {
                const nu::Vec3 p = chain.body.joint(k);
                const nu::Vec3 upright{object.position.x, std::clamp(p.y, object.position.y, object.position.y + tall * object.scale), object.position.z};
                if (const float room = glm::distance(p, upright) - 0.6f * object.scale - kTollHalfWidth; room < least) {
                    least = room;
                    where = object.position;
                }
            }
        }
        if (least < 0.5f) {
            NU_LOG_WARN("probe: toll chain {} comes within {:.2f} m of something at ({:.1f}, {:.1f}, {:.1f})", i, least, where.x, where.y, where.z);
        } else {
            NU_GAME_INFO("probe: toll chain {} hangs free, {:.2f} m over the nearest thing ({:.1f}, {:.1f}, {:.1f})", i, least, where.x, where.y, where.z);
        }
    }
}

void GameApp::probeTraps() {
    setBridge(true); // the whole way open, as it is once the tolls are paid
    // ---- He himself ---------------------------------------------------------------------------
    nu::CharacterDesc desc;
    configureCharacter(desc);
    std::vector<nu::CharacterController> walkers(std::clamp(std::thread::hardware_concurrency(), 2u, 16u) - 1u); // he, many times over
    for (nu::CharacterController& w : walkers) {
        w.init(physics(), desc);
        w.setFoothold(isFoothold);
    }
    const auto step = [&](nu::CharacterController& body, const nu::Vec3& start, const nu::Vec3& dir, float speed, int ticks) {
        body.setPosition(start);
        body.update(kTick, nu::Vec3{0.0f}, false); // what he stands on
        body.setMoveSpeedMultiplier(speed);
        for (int i = 0; i < ticks; ++i) {
            body.update(kTick, dir, false);
        }
        body.setMoveSpeedMultiplier(1.0f);
        int fall = 0;
        while (!body.onGround() && fall < kFallTicks) {
            body.update(kTick, nu::Vec3{0.0f}, false);
            ++fall;
        }
        return Spot{body.position(), fall == kFallTicks};
    };
    constexpr int kWays = 8;
    const auto way = [](int k) {
        const float a = 6.2831853f * static_cast<float>(k) / static_cast<float>(kWays);
        return nu::Vec3{std::cos(a), 0.0f, std::sin(a)};
    };

    Search search;
    std::vector<uint32_t> open;
    for (const MapPlace& place : arenaMap_.places) {
        if (const auto at = nearestWalkable(nav_, {place.position.x, place.position.z}, 8.0f)) {
            open.push_back(search.add(step(walkers[0], {at->x, terrain_.surfaceHeight(*at) + kPlayerFootOffset + 0.05f, at->y}, nu::Vec3{0.0f}, 1.0f, 1)));
        }
    }
    if (open.empty()) { // no places (Arena II): from where he starts
        open.push_back(search.add(step(walkers[0], spawnPosition(), nu::Vec3{0.0f}, 1.0f, 1)));
    }
    const size_t hubs = search.spots.size();
    while (!open.empty()) {
        std::vector<std::vector<Spot>> reached(open.size()); // from each open spot
        std::vector<std::future<void>> jobs;
        for (size_t w = 0; w < walkers.size(); ++w) {
            jobs.push_back(std::async(std::launch::async, [&, w] {
                for (size_t i = w; i < open.size(); i += walkers.size()) {
                    const nu::Vec3 here = search.spots[open[i]].at;
                    for (int k = 0; k < kWays; ++k) {
                        reached[i].push_back(step(walkers[w], here, way(k), 1.0f, kWalkTicks));
                        if (reached[i].back().at.y < here.y - 0.6f) { // off a ledge: he can dash off it too, and lands further out
                            for (const int ticks : {9, 18}) {
                                reached[i].push_back(step(walkers[w], here, way(k), tuning_.abilities.dash.speed / desc.moveSpeed, ticks));
                            }
                        }
                    }
                }
            }));
        }
        for (std::future<void>& job : jobs) {
            job.get();
        }
        std::vector<uint32_t> next;
        for (size_t i = 0; i < open.size(); ++i) {
            for (const Spot& s : reached[i]) {
                const size_t known = search.spots.size();
                const uint32_t to = search.add(s);
                if (search.from[to].empty() || search.from[to].back() != open[i]) {
                    search.from[to].push_back(open[i]);
                }
                if (search.spots.size() > known) {
                    next.push_back(to);
                }
            }
        }
        open = std::move(next);
    }
    std::vector<uint8_t> free(search.spots.size(), 0); // from here he can walk back to one of the places
    std::vector<uint32_t> back;
    const auto spread = [&](uint32_t from) {
        free[from] = 1;
        back.push_back(from);
        while (!back.empty()) {
            const uint32_t at = back.back();
            back.pop_back();
            for (const uint32_t p : search.from[at]) {
                if (free[p] == 0) {
                    free[p] = 1;
                    back.push_back(p);
                }
            }
        }
    };
    for (uint32_t i = 0; i < hubs; ++i) {
        spread(i);
    }
    // The search knows one point of each cell. Whoever looks stuck tries harder before it counts.
    std::vector<nu::Vec3> traps;
    for (uint32_t i = 0; i < search.spots.size(); ++i) {
        for (int k = 0; k < 24 && free[i] == 0; ++k) {
            const float a = 6.2831853f * static_cast<float>(k) / 24.0f;
            for (const int ticks : {4, 12, 40}) {
                const auto to = search.index.find(Search::key(step(walkers[0], search.spots[i].at, {std::cos(a), 0.0f, std::sin(a)}, 1.0f, ticks).at));
                if (to != search.index.end() && free[to->second] != 0) {
                    spread(i);
                    break;
                }
            }
        }
    }
    for (uint32_t i = 0; i < search.spots.size(); ++i) {
        if (free[i] == 0) {
            traps.push_back(search.spots[i].at - nu::Vec3{0.0f, kPlayerFootOffset, 0.0f});
        }
    }
    walkers.clear();
    const size_t stuck = traps.size();
    inClusters(std::move(traps), [](const nu::Vec3& mid, size_t count) {
        NU_LOG_WARN("probe: he can't get out around ({:.1f}, {:.1f}, {:.1f}), {} spots", mid.x, mid.y, mid.z, count);
    });
    NU_GAME_INFO("probe: he can stand on {} spots and gets stuck on {}", search.spots.size(), stuck);

    // ---- Enemies: cells they can walk or jump down to, and never leave ---------------------------
    const float maxDrop = EnemyArchetype{}.dropHeight;
    const auto cells = static_cast<size_t>(nav_.width * nav_.depth);
    const auto cell = [&](int x, int z) { return static_cast<size_t>(z * nav_.width + x); };
    std::vector<std::vector<uint32_t>> into(cells);
    std::vector<uint8_t> reached(cells, 0);
    std::vector<uint8_t> leaves(cells, 0);
    std::vector<uint32_t> seeds;
    for (const MapPlace& place : arenaMap_.places) {
        int x = 0;
        int z = 0;
        if (const auto at = nearestWalkable(nav_, {place.position.x, place.position.z}, 8.0f); at && nav_.cellOf(*at, x, z)) {
            seeds.push_back(static_cast<uint32_t>(cell(x, z)));
        }
    }
    if (int x = 0, z = 0; seeds.empty() && nav_.cellOf({spawnPosition().x, spawnPosition().z}, x, z)) {
        seeds.push_back(static_cast<uint32_t>(cell(x, z)));
    }
    std::vector<uint32_t> queue = seeds;
    for (const uint32_t s : seeds) {
        reached[s] = 1;
    }
    while (!queue.empty()) {
        const uint32_t at = queue.back();
        queue.pop_back();
        const int x = static_cast<int>(at) % nav_.width;
        const int z = static_cast<int>(at) / nav_.width;
        for (int k = 0; k < 9; ++k) {
            const int dx = k % 3 - 1;
            const int dz = k / 3 - 1;
            if (k == 4) {
                continue;
            }
            const int cellsOn = navCanStep(nav_, x, z, x + dx, z + dz) ? 1 : navDrop(nav_, x, z, dx, dz, maxDrop);
            if (cellsOn == 0) {
                continue;
            }
            const size_t to = cell(x + dx * cellsOn, z + dz * cellsOn);
            into[to].push_back(at);
            if (reached[to] == 0) {
                reached[to] = 1;
                queue.push_back(static_cast<uint32_t>(to));
            }
        }
    }
    queue = seeds;
    for (const uint32_t s : seeds) {
        leaves[s] = 1;
    }
    while (!queue.empty()) {
        const uint32_t at = queue.back();
        queue.pop_back();
        for (const uint32_t p : into[at]) {
            if (leaves[p] == 0) {
                leaves[p] = 1;
                queue.push_back(p);
            }
        }
    }
    std::vector<nu::Vec3> pits;
    std::vector<nu::Vec3> pockets;
    std::vector<nu::Vec3> refuges;
    for (int z = 0; z < nav_.depth; ++z) {
        for (int x = 0; x < nav_.width; ++x) {
            const size_t i = cell(x, z);
            if (!nav_.walkableCell(x, z) || (reached[i] != 0 && leaves[i] != 0)) {
                continue;
            }
            const nu::Vec2 c = nav_.cellCenter(x, z);
            const nu::Vec3 at{c.x, nav_.cellHeight(x, z), c.y};
            (reached[i] != 0 ? pits : pockets).push_back(at);
            if (reached[i] == 0 && std::any_of(search.spots.begin(), search.spots.end(), [&](const auto& s) {
                    return glm::length(s.at - nu::Vec3{0.0f, kPlayerFootOffset, 0.0f} - at) < 0.6f;
                })) {
                refuges.push_back(at);
            }
        }
    }
    const size_t pitCells = pits.size();
    const size_t pocketCells = pockets.size();
    inClusters(std::move(pits), [](const nu::Vec3& mid, size_t count) {
        NU_LOG_WARN("probe: enemies can't get out around ({:.1f}, {:.1f}, {:.1f}), {} cells", mid.x, mid.y, mid.z, count);
    });
    inClusters(std::move(pockets), [](const nu::Vec3& mid, size_t count) {
        NU_LOG_WARN("probe: shut off from enemies around ({:.1f}, {:.1f}, {:.1f}), {} cells", mid.x, mid.y, mid.z, count);
    });

    inClusters(std::move(refuges), [](const nu::Vec3& mid, size_t count) {
        NU_LOG_WARN("probe: he can stand where no enemy follows around ({:.1f}, {:.1f}, {:.1f}), {} cells", mid.x, mid.y, mid.z, count);
    });

    // An enemy's body is pushed off props: that may never take it off the ground its paths use.
    std::vector<nu::Vec3> shoved;
    for (int z = 0; z < nav_.depth; ++z) {
        for (int x = 0; x < nav_.width; ++x) {
            if (!nav_.walkableCell(x, z)) {
                continue;
            }
            const nu::Vec2 c = nav_.cellCenter(x, z);
            Enemy walker;
            walker.type = EnemyType::Imp;
            walker.position = {c.x, nav_.cellHeight(x, z), c.y};
            keepEnemyOnGround(walker);
            if (glm::length(nu::Vec2{walker.position.x, walker.position.z} - c) > 0.35f) {
                shoved.push_back({c.x, nav_.cellHeight(x, z), c.y});
            }
        }
    }
    const size_t shovedCells = shoved.size();
    inClusters(std::move(shoved), [](const nu::Vec3& mid, size_t count) {
        NU_LOG_WARN("probe: props push enemies off their way around ({:.1f}, {:.1f}, {:.1f}), {} cells", mid.x, mid.y, mid.z, count);
    });
    NU_GAME_INFO("probe: enemies: {} cells they can't leave, {} shut off, {} where props push them away", pitCells, pocketCells, shovedCells);
    setBridge(encounter_.tolls.empty());
}

} // namespace nine
