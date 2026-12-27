// The way through a level: its places and who belongs to them, the toll chains and the drawbridge they hold up
// (docs/LEVELS.md). Where the waves themselves come from: game_encounter.cpp.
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
#include <future>

namespace nine {
namespace {

// As modelled (assets/source/env/kit_journey.py).
constexpr float kBridgeSpan = 17.2f;
constexpr float kBridgeHalfWidth = 3.4f;
constexpr nu::Vec3 kBridgeRing{3.3f, 0.62f, 11.0f}; ///< Where the leaf hangs on its chains, on either side.

constexpr float kPlaceEdge = 14.0f;     ///< Enemies follow him this far out of their place ...
constexpr float kChaseOn = 16.0f;       ///< ... and farther while he is this near.
constexpr float kPackHears = 30.0f;     ///< A death is noticed this far off.

[[nodiscard]] std::string upper(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return text;
}

} // namespace

const MapObject* GameApp::drawbridge() const {
    const auto it = std::find_if(arenaMap_.objects.begin(), arenaMap_.objects.end(),
                                 [](const MapObject& o) { return o.kind == MapObjectKind::Bridge && o.variant == 0; });
    return it != arenaMap_.objects.end() ? &*it : nullptr;
}

nu::Mat4 GameApp::bridgePose(float down) const {
    const MapObject& b = *drawbridge();
    return procgen::trs(b.position, glm::radians(b.yaw), nu::Vec3{1.0f}) *
           glm::rotate(nu::Mat4{1.0f}, -kBridgeUpright * (1.0f - down), nu::Vec3{1.0f, 0.0f, 0.0f});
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
    const std::vector<TollLine> lines = tollLines(arenaMap_);
    if (chainFloors_.size() != lines.size()) { // what they can fall on does not change
        chainFloors_.clear();
        for (const TollLine& line : lines) {
            chainFloors_.push_back(floorUnder(line.chain));
        }
    }
    for (const TollLine& line : lines) {
        const MapObject& pylon = arenaMap_.objects[line.pylon];
        TollChain chain;
        chain.anchor = line.anchor;
        chain.pylon = line.pylon;
        chain.place = placeAt(arenaMap_, arenaMap_.objects[line.anchor].position);
        chain.shackle = line.chain.from;
        const nu::Vec3 local = glm::inverse(bridgePose(1.0f)) * nu::Vec4{pylon.position, 1.0f};
        chain.side = local.x < 0.0f ? -1.0f : 1.0f;
        chain.body.hang(chain.shackle, pylon.position, glm::radians(pylon.yaw), leafRing(chain, 0.0f), line.chain.sag);
        e.tolls.push_back(std::move(chain));
    }
    setBridge(e.tolls.empty());
}

nu::Vec3 GameApp::leafRing(const TollChain& chain, float down) const {
    return nu::Vec3{bridgePose(down) * nu::Vec4{chain.side * kBridgeRing.x, kBridgeRing.y, kBridgeRing.z, 1.0f}};
}

/// The land, and what stands on it for good, wherever a chain that hangs there can come down.
ChainFloor GameApp::floorUnder(const HangingChain& chain) {
    constexpr float kAside = 9.0f;
    constexpr float kBeyond = 22.0f; // on the bridge's side
    const nu::Vec2 a{chain.from.x, chain.from.z};
    const nu::Vec2 b{chain.to.x, chain.to.z};
    ChainFloor floor;
    floor.origin = glm::min(a - kAside, b - kBeyond);
    const nu::Vec2 size = (glm::max(a + kAside, b + kBeyond) - floor.origin) / ChainFloor::kCell;
    floor.nx = static_cast<int>(std::ceil(size.x)) + 1;
    floor.nz = static_cast<int>(std::ceil(size.y)) + 1;
    floor.height.resize(static_cast<size_t>(floor.nx * floor.nz));
    floor.ink.resize(floor.height.size());
    const float top = std::max(chain.from.y, chain.to.y) + 6.0f;
    const auto stays = [&](uint64_t body) { // not what the chains themselves hang on, nor what can be broken
        const int object = objectFromUserData(body);
        const bool passing = object >= 0 && object < static_cast<int>(arenaMap_.objects.size()) &&
                             (arenaMap_.objects[static_cast<size_t>(object)].kind == MapObjectKind::Pylon || hitsToBreak(arenaMap_.objects[static_cast<size_t>(object)].kind, tuning_.breakables) > 0);
        return blocksShots(body) && !passing;
    };
    for (int z = 0; z < floor.nz; ++z) {
        for (int x = 0; x < floor.nx; ++x) {
            const size_t i = static_cast<size_t>(z * floor.nx + x);
            const nu::Vec2 p = floor.origin + nu::Vec2{static_cast<float>(x), static_cast<float>(z)} * ChainFloor::kCell;
            const nu::Vec2 ab = b - a;
            const float t = std::clamp(glm::dot(p - a, ab) / glm::dot(ab, ab), 0.0f, 1.0f);
            const auto hit = glm::length(p - a - ab * t) < (t < 1.0f ? kAside : kBeyond) ? physics().raycast({p.x, top, p.y}, {0.0f, -1.0f, 0.0f}, top + 30.0f, stays) : std::nullopt;
            floor.height[i] = hit ? hit->position.y : -30.0f;
            floor.ink[i] = arena_.island.landDistance(p) > 0.0f ? -100.0f : inkLevel(p, arena_.island);
        }
    }
    return floor;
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
    return static_cast<int>(std::count_if(enemies_.begin(), enemies_.end(), [&](const Enemy& e) {
        const bool lastOnes = e.type == EnemyType::Nest && e.deathTime >= 0.0f && (e.nest.dead == 0.0f || e.nest.toCome > 0); // still to crawl out
        return (e.alive || lastOnes) && e.place == place;
    }));
}

bool GameApp::noticesHim(const Enemy& enemy, float distance) {
    return screen_ != AppScreen::Death && !neutral(enemy) && distance <= enemy.aggroRadius &&
           (enemy.place < 0 || (nearPlace(enemy.place, character().position(), 3.0f) &&
                                std::abs(character().position().y - enemy.position.y) < 7.0f));
}

bool GameApp::losesHim(const Enemy& enemy, float distance) {
    if (screen_ == AppScreen::Death) {
        // Nothing left to hunt: once its blow is done it goes home.
        return enemy.aggroed && !enemy.windingUp && enemy.ai != EnemyAiState::Lunge && enemy.ai != EnemyAiState::Recover;
    }
    return enemy.ai == EnemyAiState::Chase && enemy.place >= 0 && enemy.type != EnemyType::Warden && enemy.aggroed && enemy.grudge <= 0.0f && !enemy.windingUp && distance > kChaseOn &&
           !nearPlace(enemy.place, character().position(), kPlaceEdge);
}

void GameApp::alarmPack(const Enemy& fallen) {
    for (Enemy& other : enemies_) {
        const bool hears = fallen.place < 0 ? run_.wave == 0
                                            : other.place == fallen.place && flatDistance(other.position, fallen.position) < kPackHears;
        if (other.alive && !other.aggroed && hears && !neutral(other)) {
            other.aggroed = true;
            other.returning = false;
            other.ai = EnemyAiState::Chase;
        }
    }
}

/// Starts the next wave of a place. Whoever he left behind elsewhere stays there; what had not come out yet never does.
void GameApp::startPlaceWave(int place) {
    EncounterState& e = encounter_;
    const MapPlace& p = arenaMap_.places[static_cast<size_t>(place)];
    PlaceState& state = e.places[static_cast<size_t>(place)];
    WaveSpec wave = p.waves[static_cast<size_t>(state.wave)];
    wave.imps = std::min(wave.imps, static_cast<int>(entrances(MapObjectKind::Husk, place).size())); // the rest he has met already
    ++state.wave;
    ++run_.wave;
    e.place = place;
    e.wave.start(wave);
    e.arriving.clear();
    e.phase = EncounterPhase::Stirring;
    e.phaseTimer = tuning_.encounter.waveBreather;
    const bool final = p.last && state.wave == static_cast<int>(p.waves.size());
    char sub[64];
    std::snprintf(sub, sizeof(sub), "%d %s", wave.total(), wave.total() == 1 ? "enemy" : "enemies");
    if (wave.total() > 0) {
        showBanner(final ? "THE LAST OF THEM" : waveTitle(wave), sub, 2.4f);
    }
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
            chain.body.snap();
            const nu::Vec3 away = glm::normalize(chain.body.joint(6) - chain.shackle);
            abilityFx_.snap(chain.shackle, away, 1.6f, terrain_.surfaceHeight(chain.shackle));
            cameraFeel_.shake(tuning_.feel.shakeSlam);
            sounds_.playAt(Sfx::BreakIron, chain.shackle);
            sounds_.playAt(Sfx::SnareBreak, chain.shackle);
            if (bridgeWaits()) {
                e.phaseTimer = kGateBreath;
            } else {
                showBanner("A TOLL CHAIN BREAKS", "One more holds up the bridge", 3.0f);
            }
            NU_GAME_INFO("Toll chain at {} broken", chain.place >= 0 ? arenaMap_.places[static_cast<size_t>(chain.place)].id : "?");
        }
    }
}

/// Every tick, also while a scene plays or he is dead: a chain that has begun to fall comes down.
void GameApp::updateBridgeChains(float dt) {
    EncounterState& e = encounter_;
    const bool plays = screen_ == AppScreen::Cutscene && cutscene_.kind == CutsceneKind::Bridge;
    const float down = e.bridgeTime < 0.0f ? 0.0f : bridgeDown(e.bridgeTime);
    for (size_t i = 0; i < e.tolls.size(); ++i) {
        TollChain& chain = e.tolls[i];
        chain.quiet = std::max(0.0f, chain.quiet - dt);
        const auto landings = chain.body.step(dt, leafRing(chain, down), plays && bridgeDrumsRun(e.bridgeTime), &chainFloors_[i]);
        for (const BridgeChain::Landing& l : landings) {
            if (l.ink) {
                inkFx_.plunge(l.at, 0.9f, false, InkSheet{l.at});
            } else if (l.speed > 3.5f) {
                motes_.puffAsh(l.at, std::min(3 + static_cast<int>(l.speed * 0.5f), 9));
            }
        }
        if (!landings.empty() && chain.quiet <= 0.0f) { // iron on stone, link after link, but not every link a sound of its own
            const auto hardest = std::max_element(landings.begin(), landings.end(), [](const auto& a, const auto& b) { return a.speed < b.speed; });
            sounds_.playAt(hardest->ink ? Sfx::InkSplat : hardest->speed > 6.0f ? Sfx::SnareFall : Sfx::ImpactIron, hardest->at);
            chain.quiet = 0.09f;
        }
    }
}

/// What is heard and seen of the leaf and its drums as it comes down, `before` .. now seconds into the scene.
void GameApp::bridgeBeats(float before, float now) {
    const auto crossed = [&](float at) { return before < at && now >= at; };
    const MapObject& b = *drawbridge();
    const auto atDrums = [&](Sfx sound, float power) {
        for (const TollChain& chain : encounter_.tolls) {
            const nu::Vec3 pylon = arenaMap_.objects[chain.pylon].position;
            const nu::Vec3 teeth = pylon + nu::Vec3{0.0f, kPylonTop + 0.6f, 0.0f};
            const nu::Vec3 out = glm::normalize(nu::Vec3{b.position.x - pylon.x, 0.0f, b.position.z - pylon.z});
            sounds_.playAt(sound, teeth);
            abilityFx_.snap(teeth + out * 0.9f, out, power, pylon.y);
        }
    };
    if (crossed(kBridgeSlips)) { // the pawls slip a tooth ...
        atDrums(Sfx::BreakIron, 0.5f);
        cameraFeel_.shake(0.35f);
    }
    if (crossed(kBridgeSlips + kBridgeSlipSeconds)) { // ... bite once more ...
        atDrums(Sfx::SnareCatch, 0.8f);
        sounds_.playAt(Sfx::SnareStrain, b.position);
        cameraFeel_.shake(0.6f);
    }
    if (crossed(kBridgeLetsGo)) { // ... and shear off
        atDrums(Sfx::SnareBreak, 1.5f);
        sounds_.play(Sfx::GateOpen);
        for (int k = 0; k < 5; ++k) { // years of ash come off the planks
            motes_.puffAsh(nu::Vec3{bridgePose(0.0f) * nu::Vec4{-2.6f + 1.3f * static_cast<float>(k), 0.3f, 4.0f + 2.6f * static_cast<float>(k), 1.0f}}, 8);
        }
    }
    if (crossed(kBridgeLandsAt)) {
        bridgeLands();
    }
}

void GameApp::bridgeLands() {
    setBridge(true);
    const nu::Mat4 leaf = bridgePose(1.0f);
    const auto on = [&](float x, float z) { return nu::Vec3{leaf * nu::Vec4{x, 0.1f, z, 1.0f}}; };
    impactFx_.slam(on(0.0f, 1.0f), on(0.0f, kBridgeSpan + 0.6f), kBridgeHalfWidth, terrain_);
    for (int k = 0; k < 7; ++k) {
        const float z = kBridgeSpan * static_cast<float>(k) / 6.0f;
        motes_.puffAsh(on(-kBridgeHalfWidth, z), 10);
        motes_.puffAsh(on(kBridgeHalfWidth, z), 10);
    }
    const nu::Vec3 end = on(0.0f, kBridgeSpan + 0.4f);
    cameraFeel_.shake(1.0f);
    sounds_.playAt(Sfx::BruteSlam, end);
    sounds_.playAt(Sfx::BreakStone, end);
    sounds_.playAt(Sfx::ImpactWood, on(0.0f, 0.5f * kBridgeSpan));
}

/// The bridge is down and the chains lie where they fell, without having been seen to.
void GameApp::settleBridgeChains() {
    std::vector<std::future<void>> jobs;
    for (size_t i = 0; i < encounter_.tolls.size(); ++i) {
        TollChain& chain = encounter_.tolls[i];
        if (chain.broken < 0.0f) {
            continue;
        }
        const bool down = encounter_.bridgeTime >= 0.0f;
        const nu::Vec3 ring = leafRing(chain, down ? 1.0f : 0.0f);
        chain.body.snap();
        jobs.push_back(std::async(std::launch::async, [&chain, ring, down, floor = &chainFloors_[i]] {
            const bool fallen = glm::distance(chain.body.joint(chain.body.links()), ring) < 0.5f;
            chain.body.settle(ring, down && !fallen, floor);
        }));
    }
    for (std::future<void>& job : jobs) {
        job.get();
    }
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
                breakAnchor(chain.anchor, {0.0f, 0.0f, 1.0f}, false);
            }
        }
    }
    if (bridgeWaits()) {
        setBridge(true);
    }
    settleBridgeChains();
}

const char* GameApp::journeyGoal() const {
    const EncounterState& e = encounter_;
    if (e.phase == EncounterPhase::Den) {
        return "THE DEN OPENS";
    }
    static char goal[48];
    if (inComb()) {
        if (comb_.still()) {
            return "JUMP WHERE THE STORM STOOD";
        }
        if (const Enemy* her = velmora(); her != nullptr && !her->alive) {
            return ""; // let her die
        }
        if (e.comb.open) {
            return "GO TO VELMORA";
        }
        std::snprintf(goal, sizeof(goal), "DESTROY THE NESTS  %d / %d", e.comb.down, std::max(e.comb.nests, 1));
        return goal;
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

    for (const TollChain& chain : e.tolls) {
        const bool still = chain.body.still();
        for (size_t i = 0; i < chain.body.links(); ++i) {
            draw("toll_link", chain.body.link(i, renderBack_), still);
        }
        draw("pylon_drum", propPose(chain.pylon).at * glm::rotate(nu::Mat4{1.0f}, chain.body.drumTurn(renderBack_), nu::Vec3{0.0f, 1.0f, 0.0f}), still);
        if (chain.broken < 0.0f) { // what to break: the binding glows in the stone
            const float pulse = (0.7f + 0.3f * std::sin(static_cast<float>(ImGui::GetTime()) * 2.2f)) * tollRunes(chain.anchor);
            envArt_.append("anchor_runes", propPose(chain.anchor).at, scene.draws, {3.0f * pulse, 0.72f * pulse, 0.10f * pulse, 1.0f}, false);
            scene.pointLights.push_back({chain.shackle - nu::Vec3{0.0f, 0.9f, 0.0f}, 7.0f, {1.0f, 0.42f, 0.12f}, 3.2f * pulse});
        }
    }
}

} // namespace nine
