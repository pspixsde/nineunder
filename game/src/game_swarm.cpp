// Swarmers and their nest in the world: what they fly into, whom they bite, what comes out of the holes. How they fly and
// what the nest does is in swarm.hpp. To put a nest into an arena: spawnNest(), wherever its other enemies are placed.
#include "game_app.hpp"

#include "game_constants.hpp"
#include "game_math.hpp"
#include "player_body.hpp"
#include "surface.hpp"

#include "nu/core/log.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

const nu::Vec3 kMiddle{0.0f, kSwarmBody, 0.0f};
constexpr float kSightEvery = 0.2f;  // s between two looks at whether he is in sight
constexpr float kOverTheWay = 1.5f;  // m over the ground on a detour
constexpr float kThick = 0.30f;      // m it keeps off what it flies along
constexpr float kLostFall = 4.0f;    // s: it fell off the world
// Its collider stays inside its skin, so that shots find the body first.
const nu::Vec3 kNestHalf{0.80f, 1.40f, 0.72f};
const nu::Vec3 kRuinHalf{0.85f, 1.05f, 0.70f};

nu::Vec3 inWorld(const Enemy& nest, const nu::Vec3& v, bool point) {
    const float s = std::sin(nest.yaw), c = std::cos(nest.yaw);
    return nu::Vec3{c * v.x + s * v.z, v.y, -s * v.x + c * v.z} + (point ? nest.position : nu::Vec3{0.0f});
}

nu::Vec3 inNest(const Enemy& nest, const nu::Vec3& dir) {
    const float s = std::sin(nest.yaw), c = std::cos(nest.yaw);
    return {c * dir.x - s * dir.z, dir.y, s * dir.x + c * dir.z};
}

} // namespace

size_t GameApp::spawnNest(const nu::Vec3& position, float yaw, int place) {
    const EnemyArchetype& arch = archetype(EnemyType::Nest);
    Enemy nest{};
    nest.type = EnemyType::Nest;
    nest.position = nest.spawnPosition = nest.roamTarget = {position.x, terrain_.surfaceHeight(position), position.z};
    nest.yaw = yaw;
    nest.maxHp = nest.hp = arch.maxHp;
    nest.aggroRadius = arch.aggroRadius;
    nest.place = place;
    enemies_.push_back(nest);
    return enemies_.size() - 1;
}

size_t GameApp::spawnSwarmer(int nest, const nu::Vec3& mouth, const nu::Vec3& way, float crawl, bool pays) {
    // One that has sunk away makes room for the next: the list must not grow as long as the nest stands.
    size_t index = enemies_.size();
    for (size_t i = 0; i < enemies_.size(); ++i) {
        const Enemy& e = enemies_[i];
        const bool gone = e.type == EnemyType::Swarmer && !e.alive && enemyAnim_.gone(i);
        if (gone && std::none_of(xpSources_.begin(), xpSources_.end(), [i](const XpSource& s) { return s.enemy == static_cast<int>(i); })) {
            index = i;
            break;
        }
    }
    if (index == enemies_.size()) {
        enemies_.emplace_back();
    } else {
        enemies_[index] = Enemy{};
        enemyAnim_.forget(index);
        for (LavaWave& wave : lavaWaves_) { // a new one in its place can be hit
            std::erase(wave.hit, index);
        }
        std::erase(player_.dashHits, index);
    }
    const EnemyArchetype& arch = archetype(EnemyType::Swarmer);
    Enemy& e = enemies_[index];
    e.type = EnemyType::Swarmer;
    e.maxHp = e.hp = arch.maxHp;
    e.aggroRadius = arch.aggroRadius;
    e.aggroed = e.hunter = true;
    e.ai = EnemyAiState::Chase;
    e.place = nest >= 0 ? enemies_[static_cast<size_t>(nest)].place : -1;
    e.hasShot = true;
    e.swarm.nest = nest;
    e.swarm.pays = pays;
    startSwarmer(e.swarm, e.position, e.yaw, mouth, way, crawl, rng_);
    e.spawnPosition = e.roamTarget = e.position;
    e.riseTimer = crawl > 0.0f ? 0.0f : kSwarmAirborne; // in its hole nothing reaches it
    return index;
}

int GameApp::swarmOf(int nest) const {
    return static_cast<int>(std::count_if(enemies_.begin(), enemies_.end(), [nest](const Enemy& e) {
        return e.type == EnemyType::Swarmer && e.alive && e.swarm.nest == nest;
    }));
}

void GameApp::updateSwarm(float dt) {
    // By index: what comes out may move the list.
    for (size_t i = 0; i < enemies_.size(); ++i) {
        if (enemies_[i].type == EnemyType::Nest) {
            updateNest(i, dt);
        }
    }

    // Everyone's place round him, and room between them.
    swarmRing_.clear();
    swarmAt_.clear();
    swarmDivers_ = 0;
    for (Enemy& e : enemies_) {
        if (e.type != EnemyType::Swarmer || !e.alive || !e.swarm.airborne()) {
            continue;
        }
        swarmAt_.push_back(e.position + kMiddle);
        swarmDivers_ += e.swarm.attacking() ? 1 : 0;
        if (e.swarm.move == SwarmMove::Fly) {
            swarmRing_.push_back(&e.swarm);
        }
    }
    spreadRing(swarmRing_, dt);
}

void GameApp::updateNest(size_t index, float dt) {
    const EnemyArchetype& arch = archetype(EnemyType::Nest);
    {
        Enemy& nest = enemies_[index];
        if (nest.deathTime < 0.0f && index < nestBodies_.size()) {
            physics().removeBody(nestBodies_[index]); // a dev command took it away
        }
        // Stood in place, whole or burst, he cannot walk or dash through it.
        const int want = nest.alive || nest.nest.dead < kNestBurst ? 1 : 2;
        if (nest.nest.body != want && nest.deathTime >= 0.0f) {
            nest.nest.body = want;
            if (nestBodies_.size() <= index) {
                nestBodies_.resize(index + 1);
            }
            physics().removeBody(nestBodies_[index]);
            const nu::Vec3 half = want == 1 ? kNestHalf : kRuinHalf;
            nestBodies_[index] = physics().addCylinder(half.y, half.x, nest.position + nu::Vec3{0.0f, half.y + (want == 1 ? 0.15f : 0.0f), 0.0f});
            physics().setUserData(nestBodies_[index], surfaceUserData(Surface::Bone));
        }
        if (nest.halted > 0.0f || nest.deathTime < 0.0f) {
            return;
        }
    }
    Enemy& nest = enemies_[index];
    NestSense sense;
    sense.alive = nest.alive;
    sense.wakes = nest.aggroRadius;
    sense.distance = glm::distance(nest.position + nu::Vec3{0.0f, arch.halfHeight, 0.0f}, character().position());
    sense.hurt = nest.grudge > 0.0f;
    sense.out = swarmOf(static_cast<int>(index));
    if (nest.alive && screen_ == AppScreen::Death) { // nothing left to hunt: no more come, and it settles
        sense.distance = 1.0e3f;
        sense.hurt = false;
        nest.nest.next = std::max(nest.nest.next, 1.0f);
    }
    const float before = nest.nest.dead;
    const NestStep step = stepNest(nest.nest, sense, tuning_.swarm, rng_, dt);
    nest.aggroed = nest.alive && nest.nest.mood != NestMood::Asleep;
    nest.grudge = std::max(0.0f, nest.grudge - dt);

    const nu::Vec3 middle = nest.position + nu::Vec3{0.0f, 1.9f, 0.0f};
    if (step.woke) {
        sounds_.playAt(Sfx::NestWake, middle);
        NU_GAME_INFO("A nest wakes ({:.1f} m)", sense.distance);
    }
    if (step.tore) { // bile bursts out of every hole
        for (const NestHole& h : kNestHoleTable) {
            hiveFx_.spray(inWorld(nest, h.at, true), inWorld(nest, h.out, false), 4.5f, 5, 0.15f, 0.05f);
        }
        cameraFeel_.shake(0.35f * (1.0f - glm::smoothstep(4.0f, 14.0f, sense.distance)));
    }
    if (step.slept) {
        NU_GAME_INFO("A nest sleeps again");
    }
    if (!nest.alive && before < kNestBurst && nest.nest.dead >= kNestBurst) {
        burstNest(nest);
    }
    if (!step.sends) {
        return;
    }
    if (step.crawls) { // out from between the halves, over the ground
        const float turn = nest.yaw + std::uniform_real_distribution<float>(-0.75f, 0.75f)(rng_) + (nest.nest.toCome % 2 == 0 ? 0.0f : 3.14159265f);
        const nu::Vec3 way{std::sin(turn), 0.0f, std::cos(turn)};
        const nu::Vec3 from = nest.position + way * 0.62f;
        const size_t made = spawnSwarmer(static_cast<int>(index), groundUnder(from), way, std::uniform_real_distribution<float>(1.5f, 2.2f)(rng_), false);
        sounds_.playAt(Sfx::SwarmerEmerge, enemies_[made].position, 0.8f);
        return;
    }
    const int hole = pickHole(nest.nest, inNest(nest, character().position() - nest.position), rng_);
    if (hole < 0) {
        ++nest.nest.toCome; // all of them are busy
        nest.nest.next = 0.08f;
        return;
    }
    nest.nest.gape[static_cast<size_t>(hole)] = 0.0f;
    const NestHole& h = kNestHoleTable[static_cast<size_t>(hole)];
    const nu::Vec3 at = inWorld(nest, h.at, true);
    const nu::Vec3 out = inWorld(nest, h.out, false);
    hiveFx_.spray(at, out, 2.6f, 4, 0.1f, 0.035f);
    sounds_.playAt(Sfx::SwarmerEmerge, at);
    const size_t made = spawnSwarmer(static_cast<int>(index), at, out, 0.0f, step.pays); // `nest` may be gone from here on
    enemies_[made].swarm.hole = hole;
}

void GameApp::burstNest(const Enemy& nest) {
    const nu::Vec3 middle = nest.position + nu::Vec3{0.0f, 2.0f, 0.0f};
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
    for (int i = 0; i < 16; ++i) { // along the groove between its halves
        const float a = 0.39f * static_cast<float>(i);
        const nu::Vec3 out = inWorld(nest, glm::normalize(nu::Vec3{0.45f * unit(rng_), std::sin(a) + 0.25f, std::cos(a)}), false);
        hiveFx_.spray(middle + out * 0.85f, out, 7.5f, 11, 0.5f, 0.085f);
    }
    motes_.puffAsh(nest.position + nu::Vec3{0.0f, 0.2f, 0.0f}, 14);
    const float close = 1.0f - glm::smoothstep(5.0f, 20.0f, flatDistance(nest.position, character().position()));
    cameraFeel_.shake(0.85f * close);
    sounds_.playAt(Sfx::NestBurst, middle);
}

void GameApp::updateSwarmer(Enemy& e, float dt) {
    SwarmerState& s = e.swarm;
    if (s.move == SwarmMove::Gone) {
        return;
    }
    const EnemyArchetype& arch = archetype(e);
    const auto index = static_cast<int>(&e - enemies_.data());
    e.riseTimer = std::max(0.0f, e.riseTimer - dt);
    e.repathTimer -= dt;
    e.losTimer -= dt;

    SwarmSense sense;
    sense.prey = quarry(e);
    sense.preyVelocity = fooled(e) ? nu::Vec3{0.0f} : character().velocity();
    sense.ground = terrain_.surfaceHeight(e.position);
    sense.speed = enemyMoveMultiplier(e);
    const nu::Vec3 at = e.position + kMiddle;
    if (!e.alive) { // it comes down on whatever is under it
        if (const auto under = physics().raycast(at + nu::Vec3{0.0f, 0.15f, 0.0f}, {0.0f, -1.0f, 0.0f}, 2.0f, blocksShots)) {
            sense.ground = std::max(sense.ground, under->position.y);
        }
    }
    if (e.alive) {
        sense.crowd = crowdPush(at, swarmAt_);
        const bool homeless = s.nest < 0 || !enemies_[static_cast<size_t>(s.nest)].alive;
        const bool over = screen_ == AppScreen::Death; // a dive that has begun still ends
        sense.leave = !homeless && s.hole >= 0 && (over || enemies_[static_cast<size_t>(s.nest)].nest.mood == NestMood::Asleep);
        const nu::Vec3 goal = s.move == SwarmMove::Home ? s.mouth + s.way * 0.9f : sense.prey;
        if ((s.move == SwarmMove::Fly || s.move == SwarmMove::Home) && e.losTimer <= 0.0f) {
            e.losTimer = kSightEvery * std::uniform_real_distribution<float>(0.8f, 1.2f)(rng_);
            const nu::Vec3 to = goal - at;
            const float away = glm::length(to);
            e.hasShot = away < 0.5f || !physics().raycast(at, to / away, away - 0.4f, blocksShots);
        }
        if (!e.hasShot && (s.move == SwarmMove::Fly || s.move == SwarmMove::Home)) { // round what is in between, as those on foot go
            steerTo(e, goal);
            while (e.pathIndex + 1 < e.path.size() && glm::distance(e.path[e.pathIndex], nu::Vec2{at.x, at.z}) < 1.1f) {
                ++e.pathIndex;
            }
            if (e.pathIndex < e.path.size()) {
                const nu::Vec2 next = e.path[e.pathIndex];
                sense.detour = nu::Vec3{next.x, terrain_.surfaceHeight(next) + kOverTheWay, next.y};
            }
        }
        sense.mayDive = swarmDivers_ < tuning_.swarm.divers && e.hasShot && !over && !helpless();
    }
    const SwarmBody body{arch.windupDuration, arch.attackRange, arch.attackInterval, arch.biteRadius, arch.chaseSpeed};

    const bool inside = s.move == SwarmMove::Emerge || s.move == SwarmMove::Enter || (s.move == SwarmMove::Crawl);
    const SwarmMove was = s.move;
    const SwarmStep step = stepSwarmer(s, e.position, e.yaw, e.staggerTimer > 0.0f, sense, body, tuning_.swarm, rng_, dt);

    // What it flew into stops it.
    if (!inside && s.move != SwarmMove::Lie && s.move != SwarmMove::Gone) {
        const nu::Vec3 way = e.position + kMiddle - at;
        const float away = glm::length(way);
        if (away > 1.0e-4f) {
            const nu::Vec3 dir = way / away;
            if (const auto hit = physics().raycast(at, dir, away + kThick, blocksShots); hit && glm::dot(hit->normal, dir) < 0.0f && (e.alive || hit->normal.y < 0.6f)) {
                const float open = std::max(0.0f, hit->distance - kThick);
                nu::Vec3 along = way - dir * std::min(open, away);
                along -= hit->normal * glm::dot(along, hit->normal);
                e.position = at + dir * std::min(open, away) + along * 0.6f - kMiddle;
                bounceSwarmer(s, hit->normal);
            }
        }
        if (e.alive) { // it stays over the island
            const nu::Vec3 in = arena_.island.clampInside(e.position, 0.5f);
            e.position.x = in.x;
            e.position.z = in.z;
        }
    }

    // The rest of the game asks for a wind-up, a lunge.
    e.windingUp = s.move == SwarmMove::Rear;
    e.windupTimer = e.windingUp ? std::max(0.0f, arch.windupDuration - s.time) : 0.0f;
    e.windupFlashTimer = e.windupTimer;
    if (e.alive) {
        e.ai = s.move == SwarmMove::Dive || s.move == SwarmMove::Bite ? EnemyAiState::Lunge : EnemyAiState::Chase;
    }
    swarmDivers_ += s.attacking() && !(was == SwarmMove::Rear || was == SwarmMove::Dive || was == SwarmMove::Bite) ? 1 : 0;

    if (step.tookOff) {
        sounds_.playAt(Sfx::SwarmerDart, at, 0.9f);
    } else if (step.reared) {
        sounds_.playAt(arch.windupSfx, at);
    } else if (step.dived) {
        sounds_.playAt(arch.attackSfx, at);
    } else if (step.bit) {
        const nu::Vec3 jaws = at + s.aim * 0.3f;
        if (fooled(e)) {
            strikeDecoy(jaws);
        } else {
            if (barrierActive()) {
                abilityFx_.strikeBarrier(at);
            }
            hitPlayer(arch.attackDamage, jaws, index);
        }
        sounds_.playAt(Sfx::SwarmerBite, jaws);
        if (aiDebug_) {
            NU_GAME_INFO("{} {} bit him (HP {:.0f})", arch.name, index, run_.hp);
        }
    } else if (step.left) {
        e.alive = false; // back in its hole: nobody killed it
        e.deathTime = -1.0f;
        e.hp = 0.0f;
    } else if (step.landed) {
        const nu::Vec3 on = e.position;
        hiveFx_.spray(on + nu::Vec3{0.0f, 0.06f, 0.0f}, nu::Vec3{0.0f, 1.0f, 0.0f}, 1.6f, 6, 0.3f, 0.035f);
        motes_.puffAsh(on + nu::Vec3{0.0f, 0.05f, 0.0f}, 3);
        sounds_.playAt(Sfx::SwarmerLand, on, std::clamp(0.4f + 0.08f * step.impact, 0.4f, 1.0f));
    }
    if (s.move == SwarmMove::Fall && s.time > kLostFall) {
        s.move = SwarmMove::Gone; // into the ink, or off the edge
        e.deathTime = -1.0f;
    }
}

void GameApp::strikeSwarm(Enemy& enemy, float damage, const nu::Vec3& at, const nu::Vec3& dir) {
    if (enemy.type == EnemyType::Nest) {
        if (damage > 12.0f) { // not what burning does to it all the time
            shakeNest(enemy.nest);
            hiveFx_.spray(at, -dir, 2.8f, 7, 0.35f, 0.045f);
            sounds_.playAt(Sfx::NestHit, at);
        }
    } else if (enemy.type == EnemyType::Swarmer) {
        enemy.swarm.velocity += dir * (enemy.alive ? 4.5f : 7.0f);
        hiveFx_.spray(at, dir * 0.6f + nu::Vec3{0.0f, 0.5f, 0.0f}, 3.2f, enemy.alive ? 4 : 9, 0.4f, 0.04f);
    }
}

void GameApp::clearSwarm() {
    for (nu::PhysicsBodyId& id : nestBodies_) {
        physics().removeBody(id);
    }
    nestBodies_.clear();
    hiveFx_.reset();
    swarmRing_.clear();
    swarmAt_.clear();
    audio().stopLoop(swarmLoop_, 0.2f);
}

void GameApp::updateSwarmSound() {
    const bool heard = screen_ == AppScreen::Playing || screen_ == AppScreen::Paused || screen_ == AppScreen::Death;
    if (!heard || swarmAt_.empty()) {
        if (swarmLoop_ != 0) {
            audio().stopLoop(swarmLoop_, 0.5f);
        }
        return;
    }
    // One bed for all of them, from where most of them are; the nearest counts most.
    const nu::Vec3 ears = camera().position();
    nu::Vec3 from{0.0f};
    float sum = 0.0f;
    for (const nu::Vec3& at : swarmAt_) {
        const float w = 1.0f / (1.0f + glm::distance(at, ears));
        from += at * w;
        sum += w;
    }
    from /= sum;
    if (swarmLoop_ == 0) {
        swarmLoop_ = sounds_.startLoop(Loop::Swarm, 0.25f, &from);
    }
    audio().setLoopPosition(swarmLoop_, from);
    sounds_.setLoopVolume(Loop::Swarm, swarmLoop_, std::min(1.0f, 0.34f + 0.066f * static_cast<float>(swarmAt_.size())));
}

} // namespace nine
