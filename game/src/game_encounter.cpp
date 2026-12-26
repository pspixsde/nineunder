// Arena encounter loop: the waves and where they come out of (husks, crevices, the den), the gate, and keeping bodies on the island.
#include "game_app.hpp"

#include "game_constants.hpp"
#include "game_math.hpp"
#include "props.hpp"
#include "procgen.hpp"
#include "nu/core/log.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace nine {
namespace {

constexpr float kGroundStep = 0.25f;     ///< groundReach sample spacing (m).
constexpr float kGroundMaxClimb = 0.5f; ///< groundReach climbs steps and ramps, not terrace walls.

constexpr float kElbowRoom = 5.0f;     ///< Nothing comes out closer to him than this if it has a choice.
constexpr float kFileGap = 1.1f;       ///< Seconds between two that leave by the same way.
constexpr float kDenInside = -5.0f;    ///< A Brute's way out of the den, along its facing (m): out of the dark ...
constexpr float kDenOutside = 4.5f;    ///< ... into the yard.
constexpr float kGrowlAhead = 1.0f;    ///< A Hellhound is heard this long before it is seen.
constexpr float kTwitchNear = 9.0f;    ///< Husks stir with him this near.

[[nodiscard]] nu::Vec3 heading(float yaw) {
    return {std::sin(yaw), 0.0f, std::cos(yaw)};
}

} // namespace

int GameApp::waveCount() const {
    return 1 + static_cast<int>(arenaMap_.waves.size());
}

bool GameApp::exitOpen() const {
    return encounter_.phase == EncounterPhase::Cleared && encounter_.gateOpen > kGateClear;
}

float GameApp::valeLeft() const {
    if (testEnemy_ || screen_ == AppScreen::MapEditor) {
        return 0.0f;
    }
    return devVale_ >= 0.0f ? devVale_ : encounter_.valeLeft;
}

float GameApp::gateShown() const {
    const float open = encounter_.gateOpen;
    return open < 1.0f ? std::max(0.0f, open - renderBack_ / tuning_.encounter.gateOpenSeconds) : 1.0f;
}

void GameApp::showBanner(const char* title, const char* sub, float seconds) {
    encounter_.banner = title;
    std::snprintf(encounter_.bannerSub, sizeof(encounter_.bannerSub), "%s", sub != nullptr ? sub : "");
    encounter_.bannerTimer = seconds;
    encounter_.bannerDuration = seconds;
}

void GameApp::resetEncounterState() {
    encounter_ = EncounterState{};
    if (testEnemy_) {
        NU_GAME_INFO("Testing ground: {}", archetype(*testEnemy_).name);
        return;
    }
    setGateClosed(true);
    resetJourney();
    showBanner("THE GREY THRESHOLD", arenaMap_.places.empty() ? "Clear the waves and defeat both Wardens." : "Find the way to the gate.", 3.5f);
}

void GameApp::setGateClosed(bool closed) {
    if (closed) {
        encounter_.gateOpen = 0.0f;
        if (!gateBody_.valid) {
            gateBody_ = physics().addBox(arena_.gateHalfExtents, arena_.gateCenter, true);
            physics().setUserData(gateBody_, surfaceUserData(Surface::Wood));
        }
    } else {
        physics().removeBody(gateBody_);
    }
}

void GameApp::updateEncounter(float dt) {
    EncounterState& e = encounter_;
    e.bannerTimer = std::max(0.0f, e.bannerTimer - dt);

    if (testEnemy_) {
        return;
    }
    const auto readyForScene = [&] {
        e.phaseTimer -= dt;
        const bool busy = dashActive() || ultCasting() || player_.reloading || !player_.windups.empty() || !character().onGround();
        return e.phaseTimer <= 0.0f && screen_ == AppScreen::Playing && !player_.finisher.active() && (!busy || e.phaseTimer < -4.0f);
    };
    const auto openDen = [&] {
        e.phase = EncounterPhase::Den;
        e.phaseTimer = tuning_.encounter.waveBreather;
        showBanner("THE DEN OPENS", "East of the courtyard", e.phaseTimer);
    };
    updateHusks(dt);
    updateDenChains(dt);
    updateTolls(dt);
    if (bridgeWaits() && readyForScene()) {
        startCutscene(CutsceneKind::Bridge);
        return;
    }
    const bool placesDone = updatePlaces();
    switch (e.phase) {
    case EncounterPhase::Fighting: {
        const int alive = aliveIn(e.place);
        if (e.wave.remaining() > 0) {
            if (const int count = e.wave.nextGroup(alive, tuning_.encounter); count > 0) {
                scheduleArrivals(count);
                e.phase = EncounterPhase::Stirring;
            }
            break;
        }
        if (!arenaMap_.places.empty()) {
            if (placesDone) {
                openDen();
            }
            break;
        }
        if (alive > 0) {
            break;
        }
        if (run_.wave + 1 < waveCount()) {
            ++run_.wave;
            e.phase = EncounterPhase::Stirring;
            e.phaseTimer = tuning_.encounter.waveBreather;
            e.arriving.clear();
            char sub[80];
            WaveSpec wave = arenaMap_.waves[static_cast<size_t>(run_.wave - 1)];
            wave.imps = std::min(wave.imps, static_cast<int>(entrances(MapObjectKind::Husk, -1).size()));
            e.wave.start(wave);
            std::snprintf(sub, sizeof(sub), "Wave %d of %d  \xC2\xB7  %d %s", run_.wave + 1, waveCount(),
                          wave.total(), wave.total() == 1 ? "enemy" : "enemies");
            showBanner(run_.wave + 1 == waveCount() ? "FINAL WAVE" : waveTitle(wave), sub, 2.8f);
        } else if (arenaMap_.arena == 1) {
            openDen();
        } else {
            e.phase = EncounterPhase::Cleared;
            e.phaseTimer = kGateBreath;
        }
        break;
    }
    case EncounterPhase::Stirring:
        if (e.wave.sent == 0 && e.wave.remaining() > 0) {
            e.phaseTimer -= dt;
            if (e.phaseTimer > 0.0f) {
                break;
            }
            scheduleArrivals(e.wave.nextGroup(0, tuning_.encounter));
        }
        updateArrivals(dt);
        if (e.arriving.empty()) {
            e.phase = EncounterPhase::Fighting;
        }
        break;
    case EncounterPhase::Den:
        if (readyForScene()) {
            bringOutWardens();
        }
        break;
    case EncounterPhase::Wardens:
        if (wardensDefeated(enemies_)) {
            e.phase = EncounterPhase::Cleared;
            e.phaseTimer = kWardenFall;
            showBanner("WARDENS DEFEATED", "Return to the gate", kWardenFall);
            NU_GAME_INFO("Arena I cleared");
        }
        break;
    case EncounterPhase::Cleared: {
        if (!e.gateMoving) { // it waits for its scene, and the scene for his hands
            if (readyForScene()) {
                startCutscene(CutsceneKind::Gate);
            }
            break;
        }
        e.gateOpen = std::min(1.0f, e.gateOpen + dt / tuning_.encounter.gateOpenSeconds);
        if (gateBody_.valid && exitOpen()) {
            setGateClosed(false); // solid until it is down
        }
        const nu::Vec3 at = character().position();
        if (exitOpen() && e.valeLeft >= 1.0f && devVale_ < 0.0f && screen_ == AppScreen::Playing && at.z < arena_.gateCenter.z + 0.4f &&
            std::abs(at.x - arena_.gateCenter.x) < arena_.gateHalfExtents.x + 1.0f) {
            startCutscene(CutsceneKind::Vale); // he is stepping through
        }
        break;
    }
    }
}

void GameApp::bringOutWardens() {
    encounter_.phase = EncounterPhase::Wardens;
    encounter_.bannerTimer = 0.0f;
    const auto& den = arena_.den;
    const auto& arch = archetype(EnemyType::Warden);
    for (size_t i = 0; i < den.inside.size(); ++i) {
        Enemy enemy{};
        enemy.type = EnemyType::Warden;
        enemy.warden.mirrored = enemy.warden.sweepNext = i == 1;
        enemy.position = den.inside[i];
        enemy.spawnPosition = den.outside[i];
        enemy.yaw = den.yaw;
        enemy.hp = enemy.maxHp = arch.maxHp;
        enemy.ai = EnemyAiState::Chase;
        enemy.aggroed = true;
        enemy.attackCooldown = arch.firstAttackDelay;
        enemy.riseTimer = kDenLength + kSceneFade; // untouchable until the camera returns
        enemies_.push_back(enemy);
    }
    startCutscene(CutsceneKind::Wardens);
}

bool GameApp::huskHolds(size_t object) const {
    const MapObject& obj = arenaMap_.objects[object];
    return obj.kind == MapObjectKind::Husk && obj.variant == kHuskFull && object < breakables_.size() && !breakables_[object].broken;
}

std::vector<size_t> GameApp::entrances(MapObjectKind kind, int place) {
    std::vector<size_t> found;
    for (size_t i = 0; i < arenaMap_.objects.size(); ++i) {
        const MapObject& obj = arenaMap_.objects[i];
        if (obj.kind == kind && (kind != MapObjectKind::Husk || huskHolds(i)) && (place < 0 || placeAt(arenaMap_, obj.position) == place)) {
            found.push_back(i);
        }
    }
    const nu::Vec3 player = character().position();
    const auto farness = [&](size_t i) { // what he stands right next to comes last
        const float d = glm::distance(arenaMap_.objects[i].position, player);
        return d < kElbowRoom ? d + 1000.0f : d;
    };
    std::sort(found.begin(), found.end(), [&](size_t a, size_t b) { return farness(a) < farness(b); });
    return found;
}

void GameApp::scheduleArrivals(int count) {
    EncounterState& e = encounter_;
    const std::vector<size_t> husks = entrances(MapObjectKind::Husk, e.place);
    const std::vector<size_t> crevices = entrances(MapObjectKind::Crevice, e.place);
    size_t imps = 0;
    size_t hounds = 0;
    for (int i = 0; i < count; ++i) {
        Arrival a;
        a.type = e.wave.order[static_cast<size_t>(e.wave.sent++)];
        a.delay = tuning_.encounter.riseTelegraph + static_cast<float>(e.arriving.size()) * tuning_.encounter.riseStagger;
        if (a.type == EnemyType::Imp) {
            if (imps >= husks.size()) {
                continue; // he has broken it out of its husk already
            }
            a.from = static_cast<int>(husks[imps++]);
        } else if (a.type == EnemyType::Hellhound && !crevices.empty()) {
            a.from = static_cast<int>(crevices[hounds++ % crevices.size()]);
        } else {
            a.delay = tuning_.encounter.riseTelegraph; // the long way round to him: at once
        }
        for (const Arrival& other : e.arriving) { // one after the other through the same hole
            if (other.from == a.from) {
                a.delay = std::max(a.delay, other.delay + kFileGap);
            }
        }
        a.total = a.delay;
        e.arriving.push_back(a);
    }
    if (!e.arriving.empty()) {
        sounds_.play(Sfx::WaveStir);
    }
}

void GameApp::updateArrivals(float dt) {
    std::vector<Arrival>& arriving = encounter_.arriving;
    for (Arrival& a : arriving) {
        const float before = a.delay;
        a.delay -= dt;
        const bool now = a.delay <= 0.0f;
        if (a.type == EnemyType::Imp) {
            const size_t husk = static_cast<size_t>(a.from);
            if (now) {
                strikeProp(husk, 99, {0.0f, 1.0f, 0.0f}, false); // from inside: its pieces fly off all round
                continue;
            }
            Breakable& b = breakables_[husk];
            if (const int needed = hitsToBreak(MapObjectKind::Husk, tuning_.breakables); b.hits * 2 < needed) {
                b.hits = (needed + 1) / 2; // it cracks
                addPropBodies(husk);
            }
            a.rattle -= dt;
            if (a.rattle <= 0.0f) {
                const float close = 1.0f - std::clamp(a.delay / std::max(a.total, 0.01f), 0.0f, 1.0f);
                rattleHusk(husk, 0.5f + 1.1f * close);
                a.rattle = glm::mix(0.55f, 0.16f, close);
            }
            continue;
        }
        const EnemyArchetype& arch = archetype(a.type);
        nu::Vec3 from = arena_.den.mouth + arena_.den.facing * kDenInside;
        nu::Vec3 to = arena_.den.mouth + arena_.den.facing * kDenOutside;
        if (a.from >= 0) {
            const MapObject& crevice = arenaMap_.objects[static_cast<size_t>(a.from)];
            const nu::Vec3 out = heading(glm::radians(crevice.yaw)) * crevice.scale;
            from = crevice.position - out * kCreviceDepth;
            to = crevice.position + out * kCreviceOut;
            if (before > kGrowlAhead && a.delay <= kGrowlAhead) {
                sounds_.playAt(Sfx::HellhoundGrowl, from + nu::Vec3{0.0f, 0.7f, 0.0f});
                motes_.puffAsh(crevice.position + nu::Vec3{0.0f, 0.9f, 0.0f}, 6); // grit runs down
            }
        }
        if (now) {
            const nu::Vec3 way = to - from;
            Enemy& enemy = spawnHunter(a.type, from, std::atan2(way.x, way.z), encounter_.place);
            enemy.riseTimer = glm::length(way) / arch.chaseSpeed;
            enemy.wayOut = way / enemy.riseTimer;
            enemy.spawnPosition = to;
            enemy.pace = arch.chaseSpeed;
            motes_.puffAsh(glm::mix(from, to, 0.6f) + nu::Vec3{0.0f, 0.1f, 0.0f}, 8);
        }
    }
    std::erase_if(arriving, [](const Arrival& a) { return a.delay <= 0.0f; });
}

/// The first Brute out of the den goes through its lower chains.
void GameApp::updateDenChains(float dt) {
    float& torn = encounter_.denTorn;
    if (torn >= 0.0f) {
        torn += dt;
        return;
    }
    for (const Enemy& enemy : enemies_) {
        if (enemy.alive && enemy.type == EnemyType::Brute && enemy.riseTimer > 0.0f && flatDistance(enemy.position, arena_.den.mouth) < 1.0f) {
            torn = 0.0f;
            sounds_.playAt(Sfx::BreakIron, enemy.position + nu::Vec3{0.0f, 1.5f, 0.0f});
            cameraFeel_.shake(tuning_.feel.shakeSlam * std::clamp(1.2f - flatDistance(enemy.position, character().position()) / 40.0f, 0.0f, 0.6f));
            return;
        }
    }
}

/// Imps out of the husks that broke, by his hand or by theirs; and those still in one stir a little, for whoever looks closely.
void GameApp::updateHusks(float dt) {
    EncounterState& e = encounter_;
    for (const size_t husk : e.hatched) {
        std::erase_if(e.arriving, [&](const Arrival& a) { return a.from == static_cast<int>(husk); });
        const MapObject& obj = arenaMap_.objects[husk];
        const nu::Vec3 to = flatDir(obj.position, character().position());
        Enemy& imp = spawnHunter(EnemyType::Imp, obj.position, std::atan2(to.x, to.z), placeAt(arenaMap_, obj.position));
        imp.riseTimer = archetype(imp).riseDuration;
        sounds_.playAt(Sfx::HuskHatch, obj.position + nu::Vec3{0.0f, 0.6f, 0.0f});
        NU_GAME_INFO("An Imp comes out of husk {}", husk);
    }
    e.hatched.clear();

    e.twitch -= dt;
    if (e.twitch <= 0.0f && (e.phase == EncounterPhase::Fighting || e.phase == EncounterPhase::Stirring)) {
        std::vector<size_t> close = entrances(MapObjectKind::Husk, -1);
        std::erase_if(close, [&](size_t i) { return glm::distance(arenaMap_.objects[i].position, character().position()) > kTwitchNear; });
        if (!close.empty()) {
            rattleHusk(close[std::uniform_int_distribution<size_t>(0, close.size() - 1)(rng_)], 0.16f);
        }
        e.twitch = std::uniform_real_distribution<float>(3.5f, 8.0f)(rng_);
    }
}

void GameApp::rattleHusk(size_t object, float strength) {
    const nu::Vec3 at = arenaMap_.objects[object].position;
    const nu::Vec3 way = heading(std::uniform_real_distribution<float>(-3.14f, 3.14f)(rng_));
    breakables_[object].leanVelocity += nu::Vec2{way.x, way.z} * strength;
    motes_.puffAsh(at + nu::Vec3{0.0f, 0.1f, 0.0f}, strength > 0.4f ? 4 : 1);
    sounds_.playAt(Sfx::ImpactBone, at + nu::Vec3{0.0f, 0.5f, 0.0f}, std::min(1.0f, 0.1f + 0.5f * strength));
}

Enemy& GameApp::spawnHunter(EnemyType type, const nu::Vec3& position, float yaw, int place) {
    const EnemyArchetype& arch = archetype(type);
    Enemy enemy{};
    enemy.type = type;
    enemy.spawnPosition = position;
    enemy.position = position;
    enemy.roamTarget = position;
    enemy.yaw = yaw;
    enemy.maxHp = arch.maxHp;
    enemy.hp = enemy.maxHp;
    enemy.aggroRadius = 40.0f;
    enemy.place = place;
    enemy.aggroed = !arch.neutral;
    enemy.ai = arch.neutral ? EnemyAiState::Roam : EnemyAiState::Chase;
    enemy.attackCooldown = arch.risenAttackDelay;
    enemies_.push_back(enemy);
    return enemies_.back();
}

void GameApp::moveEnemy(Enemy& enemy, const nu::Vec3& delta) {
    if (enemy.held() || enemy.leap.active()) {
        return;
    }
    // Walk in short steps so a big shove (knockback) cannot hop a wall or a basin rim.
    const float length = glm::length(nu::Vec2{delta.x, delta.z});
    const int steps = std::max(1, static_cast<int>(std::ceil(length / 0.25f)));
    const nu::Vec3 step{delta.x / static_cast<float>(steps), 0.0f, delta.z / static_cast<float>(steps)};
    for (int i = 0; i < steps; ++i) {
        const nu::Vec3 from = enemy.position;
        const nu::Vec2 fromXZ{from.x, from.z};
        const bool fromWalkable = !nav_.valid() || nav_.isWalkable(fromXZ);
        const float fromHeight = terrain_.surfaceHeight(fromXZ);
        // From a walkable cell, only onto walkable cells; from anywhere, never up or down a wall.
        const auto allowed = [&](const nu::Vec3& p) {
            const nu::Vec2 xz{p.x, p.z};
            if (fromWalkable && nav_.valid() && !nav_.isWalkable(xz)) {
                return false;
            }
            return std::abs(terrain_.surfaceHeight(xz) - fromHeight) <= kNavMaxStep;
        };
        nu::Vec3 to = from + step;
        if (!allowed(to)) { // slide along a wall on whichever axis is still open
            const nu::Vec3 alongX = from + nu::Vec3{step.x, 0.0f, 0.0f};
            const nu::Vec3 alongZ = from + nu::Vec3{0.0f, 0.0f, step.z};
            if (std::abs(step.x) > 1.0e-5f && allowed(alongX)) {
                to = alongX;
            } else if (std::abs(step.z) > 1.0e-5f && allowed(alongZ)) {
                to = alongZ;
            } else {
                to = from;
            }
        }
        enemy.position = to;
        keepEnemyOnGround(enemy);
    }
}

void GameApp::keepEnemyOnGround(Enemy& imp) {
    const nu::Vec3 before = imp.position;
    const float beforeHeight = terrain_.surfaceHeight(before);
    // Paths keep kNavAgentRadius clear of props: a wider body lets its shoulders pass over them, or it would jam.
    const float bodyRadius = std::min(archetype(imp).bodyRadius, kNavAgentRadius + 0.1f);
    for (const Obstacle& o : obstacles_) {
        if (o.top < beforeHeight + 0.1f || o.bottom > beforeHeight + 1.8f) {
            continue; // a prop on a terrace above, or below a ledge
        }
        const nu::Vec2 d{imp.position.x - o.center.x, imp.position.z - o.center.y};
        const float dist = glm::length(d);
        const float minDist = o.radius + bodyRadius;
        if (dist < minDist) {
            const nu::Vec2 push = dist > 1.0e-4f ? d / dist : nu::Vec2{1.0f, 0.0f};
            imp.position.x = o.center.x + push.x * minDist;
            imp.position.z = o.center.y + push.y * minDist;
        }
    }
    imp.position = arena_.island.clampInside(imp.position, 0.8f);
    if (std::abs(terrain_.surfaceHeight(imp.position) - beforeHeight) > kNavMaxStep) {
        imp.position = before; // pushed off an edge: stay
    }
    imp.position.y = terrain_.surfaceHeight(imp.position);
}

float GameApp::groundReach(const nu::Vec3& start, const nu::Vec3& dir, float maxDistance) const {
    // Walk along the ground in short steps: up steps and ramps, down any drop; stop at a wall
    // (a rise of more than kGroundMaxClimb) or where the island (or the open path) ends.
    const bool pathOpen = exitOpen();
    float ground = terrain_.surfaceHeight(start);
    float reached = 0.0f;
    for (float along = kGroundStep; along <= maxDistance + 1.0e-3f; along += kGroundStep) {
        const nu::Vec3 p = start + dir * along;
        if (!arena_.island.walkable({p.x, p.z}, 0.3f, pathOpen)) {
            break;
        }
        const float next = terrain_.surfaceHeight(p);
        if (next > ground + kGroundMaxClimb) {
            break; // a wall
        }
        ground = next;
        reached = along;
    }
    return reached;
}

void GameApp::devClearArena() {
    for (Enemy& imp : enemies_) {
        imp.alive = false;
        imp.deathTime = -1.0f;
        imp.hp = 0.0f;
    }
    encounter_.wave = {};
    encounter_.arriving.clear();
    finishPlaces(static_cast<int>(arenaMap_.places.size()));
    if (!arenaMap_.places.empty()) { // he is where it matters: the near end of the last place
        const MapPlace& last = arenaMap_.places.back();
        const nu::Vec2 at{last.position.x, last.position.z + 0.5f * last.size.z - 6.0f};
        character().setPosition({at.x, terrain_.surfaceHeight(at) + kPlayerFootOffset + 0.05f, at.y});
    }
    run_.wave = waveCount() - 1;
    encounter_.phase = EncounterPhase::Cleared;
    encounter_.phaseTimer = kGateBreath;
}

void GameApp::devOpenGate(bool open) {
    devClearArena();
    encounter_.phase = EncounterPhase::Cleared;
    encounter_.gateMoving = true;
    encounter_.gateOpen = open ? 1.0f : 0.0f;
}

void GameApp::drawEncounterFx(nu::RenderScene& scene) {
    // Eyes in the crevices the next Hellhounds are about to come out of.
    const float time = static_cast<float>(ImGui::GetTime());
    const SpriteView view(camera(), envArt_.sprite());
    std::vector<int> seen;
    for (const Arrival& a : encounter_.arriving) {
        if (a.type != EnemyType::Hellhound || a.from < 0 || std::find(seen.begin(), seen.end(), a.from) != seen.end()) {
            continue; // the one behind the first is not seen yet
        }
        seen.push_back(a.from);
        const MapObject& crevice = arenaMap_.objects[static_cast<size_t>(a.from)];
        const nu::Vec3 facing = heading(glm::radians(crevice.yaw));
        const float t = 1.0f - std::clamp(a.delay / std::max(a.total, 0.01f), 0.0f, 1.0f);
        const nu::Vec3 at = crevice.position + facing * (crevice.scale * glm::mix(-1.5f, -0.7f, t)) + nu::Vec3{0.0f, 0.62f * crevice.scale, 0.0f};
        appendCreviceEyes(view, at, facing, t, time + crevice.position.x, scene.draws);
        scene.pointLights.push_back({at + facing * 0.5f, 3.0f, {1.0f, 0.32f, 0.08f}, 0.9f * t});
    }
}

} // namespace nine
