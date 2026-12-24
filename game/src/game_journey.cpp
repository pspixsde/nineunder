// The way through a level: its places and who belongs to them, the toll chains and the drawbridge they hold up
// (docs/LEVELS.md). The waves themselves rise in game_encounter.cpp.
#include "game_app.hpp"

#include "arena_dressing.hpp"
#include "game_constants.hpp"
#include "game_math.hpp"
#include "procgen.hpp"

#include "nu/core/log.hpp"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cmath>

namespace nine {
namespace {

// As modelled (assets/source/env/kit_journey.py).
constexpr float kBridgeSpan = 17.2f;
constexpr float kBridgeHalfWidth = 3.4f;
constexpr float kBridgeRing = 11.0f;    ///< How far out on the leaf its chains hold it.
constexpr float kWheelHeight = 12.2f;   ///< Top of the wheel in a pylon's head.
constexpr float kShackleHeight = 2.8f;  ///< Of an anchor.
constexpr float kLinkSpacing = 0.94f;

constexpr float kPlaceEdge = 14.0f;     ///< Enemies follow him this far out of their place ...
constexpr float kChaseOn = 16.0f;       ///< ... and farther while he is this near.
constexpr float kPackHears = 30.0f;     ///< A death is noticed this far off.

[[nodiscard]] std::string upper(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return text;
}

/// The links of a chain hung from `a` to `b`, `sag` metres below the straight line.
void hangChain(const nu::Vec3& a, const nu::Vec3& b, float sag, std::vector<nu::Mat4>& out) {
    const int n = std::max(1, static_cast<int>(std::lround(std::sqrt(glm::dot(b - a, b - a) + 5.3f * sag * sag) / kLinkSpacing)));
    const auto at = [&](float t) { return glm::mix(a, b, t) - nu::Vec3{0.0f, 4.0f * sag * t * (1.0f - t), 0.0f}; };
    for (int k = 0; k < n; ++k) {
        const float t = (static_cast<float>(k) + 0.5f) / static_cast<float>(n);
        const nu::Vec3 along = glm::normalize(at(t + 0.01f) - at(t - 0.01f));
        const nu::Vec3 side = glm::normalize(glm::cross(along, std::abs(along.y) < 0.95f ? nu::Vec3{0.0f, 1.0f, 0.0f} : nu::Vec3{1.0f, 0.0f, 0.0f}));
        nu::Mat4 m{1.0f};
        m[0] = nu::Vec4{along, 0.0f};
        m[1] = nu::Vec4{side, 0.0f};
        m[2] = nu::Vec4{glm::cross(along, side), 0.0f};
        m[3] = nu::Vec4{at(t), 1.0f};
        out.push_back(m * glm::rotate(nu::Mat4{1.0f}, static_cast<float>(k % 2) * 1.5708f + 0.2f * std::sin(static_cast<float>(k) * 2.7f), nu::Vec3{1.0f, 0.0f, 0.0f}));
    }
}

} // namespace

const MapObject* GameApp::drawbridge() const {
    const auto it = std::find_if(arenaMap_.objects.begin(), arenaMap_.objects.end(),
                                 [](const MapObject& o) { return o.kind == MapObjectKind::Bridge && o.variant == 0; });
    return it != arenaMap_.objects.end() ? &*it : nullptr;
}

nu::Mat4 GameApp::bridgePose(float down) const {
    const MapObject& b = *drawbridge();
    constexpr float kUpright = 1.52f; // it leans on its chains a little
    return procgen::trs(b.position, glm::radians(b.yaw), nu::Vec3{1.0f}) *
           glm::rotate(nu::Mat4{1.0f}, -kUpright * (1.0f - down), nu::Vec3{1.0f, 0.0f, 0.0f});
}

void GameApp::resetJourney() {
    EncounterState& e = encounter_;
    e.places.resize(arenaMap_.places.size());
    for (size_t i = 0; i < e.places.size(); ++i) {
        e.places[i].title = upper(arenaMap_.places[i].name);
        e.places[i].entered = arenaMap_.places[i].contains(arenaMap_.spawnPoint);
    }
    arena_.island.bars.clear();
    for (nu::PhysicsBodyId& id : bridgeBodies_) {
        physics().removeBody(id);
    }
    bridgeBodies_.clear();
    const MapObject* bridge = drawbridge();
    if (bridge == nullptr) {
        e.bridgeTime = kBridgeLength;
        return;
    }
    for (size_t i = 0; i < arenaMap_.objects.size(); ++i) {
        const MapObject& anchor = arenaMap_.objects[i];
        if (anchor.kind != MapObjectKind::Anchor) {
            continue;
        }
        const MapObject* pylon = nullptr;
        for (const MapObject& o : arenaMap_.objects) {
            if (o.kind == MapObjectKind::Pylon && (pylon == nullptr || glm::distance(o.position, anchor.position) < glm::distance(pylon->position, anchor.position))) {
                pylon = &o;
            }
        }
        if (pylon != nullptr) {
            TollChain chain;
            chain.anchor = i;
            chain.place = placeAt(arenaMap_, anchor.position);
            chain.shackle = anchor.position + nu::Vec3{0.0f, kShackleHeight * anchor.scale, 0.0f};
            chain.wheel = pylon->position + nu::Vec3{0.0f, kWheelHeight, 0.0f};
            const nu::Vec3 local = glm::inverse(bridgePose(1.0f)) * nu::Vec4{pylon->position, 1.0f};
            chain.side = local.x < 0.0f ? -1.0f : 1.0f;
            e.tolls.push_back(chain);
        }
    }
    setBridge(e.tolls.empty());
}

void GameApp::setBridge(bool down) {
    const MapObject* bridge = drawbridge();
    if (bridge == nullptr) {
        return;
    }
    const float yaw = glm::radians(bridge->yaw);
    const nu::Vec3 along{std::sin(yaw), 0.0f, std::cos(yaw)};
    encounter_.bridgeTime = down ? kBridgeLength : -1.0f;
    const nu::Vec3 middle = bridge->position + along * (kBridgeSpan * 0.5f);
    arena_.island.bars = {{{middle.x, middle.z}, {kBridgeHalfWidth, kBridgeSpan * 0.5f}, yaw, !down}};
    for (nu::PhysicsBodyId& id : bridgeBodies_) {
        physics().removeBody(id);
    }
    bridgeBodies_.clear();
    if (down) {
        envArt_.addShotBodies("bridge_leaf", bridge->position, procgen::yawQuat(yaw), 1.0f, physics(), &bridgeBodies_);
    } else {
        bridgeBodies_.push_back(physics().addBox({kBridgeHalfWidth + 0.4f, kBridgeSpan * 0.5f, 0.35f},
                                                 bridge->position + along * 0.35f + nu::Vec3{0.0f, kBridgeSpan * 0.5f, 0.0f}, procgen::yawQuat(yaw), true));
        physics().setUserData(bridgeBodies_.back(), surfaceUserData(Surface::Wood));
    }
}

int GameApp::placeHere() {
    return placeAt(arenaMap_, character().position());
}

bool GameApp::nearPlace(int place, const nu::Vec3& p, float margin) const {
    if (place < 0 || place >= static_cast<int>(arenaMap_.places.size())) {
        return true;
    }
    MapPlace wide = arenaMap_.places[static_cast<size_t>(place)];
    wide.size += nu::Vec3{2.0f * margin, 0.0f, 2.0f * margin};
    return wide.contains(p);
}

int GameApp::aliveIn(int place) const {
    return static_cast<int>(std::count_if(enemies_.begin(), enemies_.end(), [&](const Enemy& e) { return e.alive && e.place == place; }));
}

bool GameApp::noticesHim(const Enemy& enemy, float distance) {
    return distance <= enemy.aggroRadius &&
           (enemy.place < 0 || (nearPlace(enemy.place, character().position(), 3.0f) &&
                                std::abs(character().position().y - enemy.position.y) < 7.0f));
}

bool GameApp::losesHim(const Enemy& enemy, float distance) {
    return enemy.place >= 0 && enemy.type != EnemyType::Warden && enemy.aggroed && !enemy.windingUp && distance > kChaseOn &&
           !nearPlace(enemy.place, character().position(), kPlaceEdge);
}

void GameApp::alarmPack(const Enemy& fallen) {
    for (Enemy& other : enemies_) {
        const bool hears = fallen.place < 0 ? run_.wave == 0
                                            : other.place == fallen.place && flatDistance(other.position, fallen.position) < kPackHears;
        if (other.alive && !other.aggroed && hears) {
            other.aggroed = true;
            other.returning = false;
            other.ai = EnemyAiState::Chase;
        }
    }
}

/// Starts the next wave of a place. The last place's first one brings along whoever he left behind on the way.
void GameApp::startPlaceWave(int place) {
    EncounterState& e = encounter_;
    const MapPlace& p = arenaMap_.places[static_cast<size_t>(place)];
    PlaceState& state = e.places[static_cast<size_t>(place)];
    const auto stray = [&e](EnemyType type) {
        ++(type == EnemyType::Imp ? e.strays.imps : type == EnemyType::Hellhound ? e.strays.hellhounds : e.strays.brutes);
    };
    while (e.wave.remaining() > 0) { // he outran the rest of another place's wave
        stray(e.wave.order[static_cast<size_t>(e.wave.sent++)]);
    }
    WaveSpec wave = p.waves[static_cast<size_t>(state.wave)];
    if (p.last && state.wave == 0) {
        for (Enemy& enemy : enemies_) {
            if (enemy.alive && enemy.place != place) {
                enemy.place = place;
                if (flatDistance(enemy.position, character().position()) > 40.0f) {
                    stray(enemy.type);
                    enemy.alive = false;
                    enemy.deathTime = -1.0f;
                }
            }
        }
        for (size_t i = 0; i < e.places.size(); ++i) {
            for (size_t w = static_cast<size_t>(e.places[i].wave); static_cast<int>(i) != place && w < arenaMap_.places[i].waves.size(); ++w) {
                const WaveSpec& missed = arenaMap_.places[i].waves[w];
                e.strays.imps += missed.imps;
                e.strays.hellhounds += missed.hellhounds;
                e.strays.brutes += missed.brutes;
                ++e.places[i].wave;
            }
        }
        wave.imps += e.strays.imps;
        wave.hellhounds += e.strays.hellhounds;
        wave.brutes += e.strays.brutes;
        e.strays = {};
    }
    ++state.wave;
    ++run_.wave;
    e.place = place;
    e.wave.start(wave);
    e.rising.clear();
    e.phase = EncounterPhase::InkStirring;
    e.phaseTimer = tuning_.encounter.waveBreather;
    const bool final = p.last && state.wave == static_cast<int>(p.waves.size());
    char sub[64];
    std::snprintf(sub, sizeof(sub), "%d %s", wave.total(), wave.total() == 1 ? "enemy" : "enemies");
    showBanner(final ? "THE LAST OF THEM" : wave.brutes > 0 ? "SCAVENGER BRUTE" : "THE INK STIRS", sub, 2.4f);
    NU_GAME_INFO("{}: wave {} of {} ({} imps, {} hellhounds, {} brutes)", p.id, state.wave, p.waves.size(), wave.imps, wave.hellhounds, wave.brutes);
}

bool GameApp::updatePlaces() {
    EncounterState& e = encounter_;
    const int here = placeHere();
    if (here >= 0 && !e.places[static_cast<size_t>(here)].entered && screen_ == AppScreen::Playing) {
        PlaceState& state = e.places[static_cast<size_t>(here)];
        state.entered = true;
        showBanner(state.title.c_str(), arenaMap_.places[static_cast<size_t>(here)].line.c_str(), 3.6f);
        NU_GAME_INFO("Reached {}", arenaMap_.places[static_cast<size_t>(here)].id);
    }
    if (e.phase != EncounterPhase::Fighting || screen_ != AppScreen::Playing || bridgeWaits()) {
        return false;
    }
    bool done = true;
    for (int i = 0; i < static_cast<int>(e.places.size()); ++i) {
        const MapPlace& p = arenaMap_.places[static_cast<size_t>(i)];
        const PlaceState& state = e.places[static_cast<size_t>(i)];
        const bool left = state.wave < static_cast<int>(p.waves.size());
        done &= !p.last || (!left && aliveIn(i) == 0 && e.wave.remaining() == 0);
        if (!left) {
            continue;
        }
        const bool sprung = std::any_of(e.tolls.begin(), e.tolls.end(), [i](const TollChain& c) { return c.place == i && c.broken >= 0.0f; });
        const bool quiet = aliveIn(i) == 0 && (e.place != i || e.wave.remaining() == 0);
        if (p.onAnchor && state.wave == 0 ? sprung : quiet && (here == i || state.wave > 0)) {
            startPlaceWave(i);
            return false;
        }
    }
    return done;
}

bool GameApp::bridgeWaits() const {
    const EncounterState& e = encounter_;
    return e.bridgeTime < 0.0f && !e.tolls.empty() && std::all_of(e.tolls.begin(), e.tolls.end(), [](const TollChain& c) { return c.broken >= 0.0f; });
}

void GameApp::updateTolls(float dt) {
    EncounterState& e = encounter_;
    for (TollChain& chain : e.tolls) {
        if (chain.broken >= 0.0f) {
            chain.broken += dt;
        } else if (chain.anchor < breakables_.size() && breakables_[chain.anchor].broken) {
            chain.broken = 0.0f;
            shakeCamera(tuning_.feel.shakeSlam);
            sounds_.playAt(Sfx::BreakIron, chain.shackle);
            if (bridgeWaits()) {
                e.phaseTimer = kGateBreath;
            } else {
                showBanner("A TOLL CHAIN BREAKS", "One more holds up the bridge", 3.0f);
            }
            NU_GAME_INFO("Toll chain at {} broken", chain.place >= 0 ? arenaMap_.places[static_cast<size_t>(chain.place)].id : "?");
        }
    }
}

void GameApp::bridgeLands() {
    setBridge(true);
    const MapObject& b = *drawbridge();
    const nu::Vec3 along{std::sin(glm::radians(b.yaw)), 0.0f, std::cos(glm::radians(b.yaw))};
    for (int k = 0; k < 6; ++k) {
        motes_.puffAsh(b.position + along * (kBridgeSpan * static_cast<float>(k) / 5.0f), 14);
    }
    shakeCamera(1.0f);
    sounds_.playAt(Sfx::BruteSlam, b.position + along * kBridgeSpan);
    sounds_.playAt(Sfx::BreakStone, b.position + along * kBridgeSpan);
}

void GameApp::finishPlaces(int before) {
    EncounterState& e = encounter_;
    for (int i = 0; i < std::min(before, static_cast<int>(e.places.size())); ++i) {
        e.places[static_cast<size_t>(i)].entered = true;
        e.places[static_cast<size_t>(i)].wave = static_cast<int>(arenaMap_.places[static_cast<size_t>(i)].waves.size());
        for (Enemy& enemy : enemies_) {
            if (enemy.place == i) {
                enemy.alive = false;
                enemy.deathTime = -1.0f;
            }
        }
        for (TollChain& chain : e.tolls) {
            if (chain.place == i && chain.broken < 0.0f) {
                chain.broken = 10.0f;
                strikeProp(chain.anchor, 99, {0.0f, 0.0f, 1.0f});
            }
        }
    }
    if (bridgeWaits()) {
        setBridge(true);
    }
}

const char* GameApp::journeyGoal() const {
    const EncounterState& e = encounter_;
    if (e.phase == EncounterPhase::Den) {
        return "THE DEN OPENS";
    }
    const auto entered = [&](MapObjectKind mark) { // he has been where this stands
        return std::any_of(arenaMap_.objects.begin(), arenaMap_.objects.end(), [&](const MapObject& o) {
            const int place = o.kind == mark ? placeAt(arenaMap_, o.position) : -1;
            return place >= 0 && e.places[static_cast<size_t>(place)].entered;
        });
    };
    if (e.bridgeTime < 0.0f) {
        const auto broken = std::count_if(e.tolls.begin(), e.tolls.end(), [](const TollChain& c) { return c.broken >= 0.0f; });
        if (broken == 0 && !entered(MapObjectKind::Pylon)) {
            return "FIND THE WAY TO THE GATE";
        }
        static char goal[48];
        std::snprintf(goal, sizeof(goal), "BREAK THE TOLL CHAINS  %d / %d", static_cast<int>(broken), static_cast<int>(e.tolls.size()));
        return goal;
    }
    const MapObject* bridge = drawbridge();
    const int beyond = bridge == nullptr ? -1 : placeAt(arenaMap_, nu::Vec3{bridgePose(1.0f) * nu::Vec4{0.0f, 0.0f, kBridgeSpan + 3.0f, 1.0f}});
    return beyond >= 0 && !e.places[static_cast<size_t>(beyond)].entered ? "CROSS THE BRIDGE" : "GO DOWN TO THE GATE";
}

void GameApp::drawJourney(nu::RenderScene& scene) {
    if (drawbridge() == nullptr) {
        return;
    }
    const EncounterState& e = encounter_;
    const bool falls = e.bridgeTime >= 0.0f && e.bridgeTime < kBridgeLength;
    const nu::Mat4 leaf = bridgePose(e.bridgeTime < 0.0f ? 0.0f : bridgeDown(e.bridgeTime - (falls ? renderBack_ : 0.0f)));
    const auto draw = [&](std::string_view piece, const nu::Mat4& at, bool still) {
        const size_t first = scene.draws.size();
        envArt_.append(piece, at, scene.draws);
        for (size_t i = first; i < scene.draws.size(); ++i) {
            scene.draws[i].isStatic = still;
        }
    };
    draw("bridge_leaf", leaf, !falls);

    std::vector<nu::Mat4> links;
    for (const TollChain& chain : e.tolls) {
        links.clear();
        const nu::Vec3 ring{leaf * nu::Vec4{chain.side * 3.3f, 0.3f, kBridgeRing, 1.0f}};
        hangChain(chain.wheel, ring, 0.6f, links);
        for (const nu::Mat4& m : links) {
            draw("toll_link", m, !falls);
        }
        links.clear();
        hangChain(chain.shackle, chain.wheel, 3.2f, links);
        const float age = chain.broken < 0.0f ? -1.0f : std::max(0.0f, chain.broken - renderBack_);
        const IslandShape land = age >= 0.0f ? arena_.island.scaled(1.0f / kArenaScaleV2) : IslandShape{};
        for (size_t k = 0; k < links.size(); ++k) {
            nu::Mat4& m = links[k];
            // It goes slack from the anchor on, link after link, and lies where it falls.
            if (const float t = age - static_cast<float>(k) / 55.0f; age >= 0.0f && t > 0.0f) {
                const nu::Vec2 at{m[3].x, m[3].z};
                const float floor = (land.landDistance(at / kArenaScaleV2) > 0.0f ? terrain_.surfaceHeight(at)
                                                                                  : std::max(outskirtsHeight(at / kArenaScaleV2, land), kInkWaterLevel) * kArenaScaleV2) + 0.1f;
                const float drop = std::min(6.5f * t * t, std::max(0.0f, m[3].y - floor));
                const float lie = std::clamp(drop / std::max(0.5f, m[3].y - floor), 0.0f, 1.0f);
                const nu::Vec4 to = m[3] - nu::Vec4{0.0f, drop, 0.0f, 0.0f};
                m = glm::rotate(nu::Mat4{1.0f}, 0.7f * lie * std::sin(static_cast<float>(k) * 1.9f), nu::Vec3{0.0f, 1.0f, 0.0f}) * nu::Mat4{m[0], m[1], m[2], nu::Vec4{0.0f, 0.0f, 0.0f, 1.0f}};
                m[3] = to;
            }
            draw("toll_link", m, age < 0.0f || age > 6.0f);
        }
        if (chain.broken < 0.0f) { // what to strike: the binding glows in the stone
            const float pulse = 0.7f + 0.3f * std::sin(static_cast<float>(ImGui::GetTime()) * 2.2f);
            envArt_.append("anchor_runes", propPose(chain.anchor).at, scene.draws, {3.0f * pulse, 0.72f * pulse, 0.10f * pulse, 1.0f}, false);
            scene.pointLights.push_back({chain.shackle - nu::Vec3{0.0f, 0.9f, 0.0f}, 7.0f, {1.0f, 0.42f, 0.12f}, 3.2f * pulse});
        }
    }
}

} // namespace nine
