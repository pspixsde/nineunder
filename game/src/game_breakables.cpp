// Props that shots break: striking them, their bodies as they lean and fail, the pieces flying off,
// and what a break changes in the world (paths, sound loops, fire). Rules: breakables.hpp.
#include "game_app.hpp"

#include "game_constants.hpp"
#include "procgen.hpp"

#include "nu/core/log.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace nine {
namespace {

constexpr float kEmberCool = 5.0f; ///< Seconds a brazier's spilt coals keep glowing.

[[nodiscard]] float propScale(const MapObject& obj) {
    return std::max(0.1f, obj.scale);
}

/// The kit piece whose shards the prop breaks into.
[[nodiscard]] std::string shardPiece(const MapObject& obj) {
    return propPieces(obj).front();
}

} // namespace

PropPose GameApp::propPose(size_t index) const {
    const MapObject& obj = arenaMap_.objects[index];
    PropPose pose;
    pose.at = procgen::trs(obj.position, glm::radians(obj.yaw), nu::Vec3{propScale(obj)});
    if (index >= breakables_.size()) {
        return pose; // just placed in the editor
    }
    const Breakable& b = breakables_[index];
    pose.stage = propStage(b, hitsToBreak(obj.kind, tuning_.breakables));
    if ((b.touched() || b.moving()) && !b.broken) {
        const LeanPose lean = leanPose(obj.kind, b.lean - b.leanVelocity * renderBack_, propScale(obj), b.hangs);
        pose.at = glm::translate(nu::Mat4{1.0f}, obj.position + lean.shift) * glm::mat4_cast(lean.turn) *
                  glm::translate(nu::Mat4{1.0f}, -obj.position) * pose.at;
        pose.moving = b.moving();
    }
    if (obj.kind == MapObjectKind::Anchor && b.broken && b.brokenAge < 0.6f) { // what is left of it lies there once the blast is over
        const float down = 1.0f - tollRamp(b.brokenAge - renderBack_, 0.10f, 0.55f);
        pose.at = glm::translate(nu::Mat4{1.0f}, nu::Vec3{0.0f, -1.0f * down, 0.0f}) * pose.at;
        pose.moving = true;
    }
    return pose;
}

void GameApp::addPropBodies(size_t index) {
    const MapObject& obj = arenaMap_.objects[index];
    std::vector<nu::PhysicsBodyId>& bodies = mapBodies_[index];
    for (nu::PhysicsBodyId& id : bodies) {
        physics().removeBody(id);
    }
    bodies.clear();
    const Breakable& b = breakables_[index];
    const PropStage stage = propStage(b, hitsToBreak(obj.kind, tuning_.breakables));
    const float scale = propScale(obj);
    // Shots hit the stone you see; the plain shapes stand in where there is no kit piece. They also
    // close cages and braziers: a fireball is too big for the gaps between bars and legs.
    bool exact = false;
    if (sceneryModels().overrides[static_cast<size_t>(obj.kind)] == nullptr) {
        const LeanPose lean = leanPose(obj.kind, b.leanRest, scale, b.hangs);
        const nu::Quat turn = lean.turn * procgen::yawQuat(glm::radians(obj.yaw));
        for (const std::string& piece : propPieces(obj, stage)) {
            exact |= envArt_.addShotBodies(piece, obj.position + lean.shift, turn, scale, physics(), &bodies, index);
        }
    }
    if (stage == PropStage::Broken) {
        return; // you walk over what is left
    }
    const bool gaps = obj.kind == MapObjectKind::Cage || obj.kind == MapObjectKind::Brazier;
    const BodyUse use = b.hangs ? BodyUse::Shots : exact && !gaps ? BodyUse::Movement : BodyUse::All;
    std::vector<PropCollider> colliders;
    appendPropColliders(obj, colliders);
    for (const PropCollider& c : colliders) {
        bodies.push_back(c.round ? physics().addCylinder(c.halfExtents.y, c.halfExtents.x, c.center)
                                 : physics().addBox(c.halfExtents, c.center, procgen::yawQuat(c.yaw), true));
        physics().setUserData(bodies.back(), surfaceUserData(propSurface(obj.kind), use, index));
    }
    if (obj.kind == MapObjectKind::Crevice) { // where it has gone black inside, a shot is swallowed (updateProjectiles)
        const bool low = obj.variant == 1;
        const nu::Vec3 half = nu::Vec3{low ? 1.7f : 1.3f, low ? 0.9f : 1.4f, 0.05f} * scale;
        const nu::Quat turn = procgen::yawQuat(glm::radians(obj.yaw));
        bodies.push_back(physics().addBox(half, obj.position + turn * nu::Vec3{0.0f, half.y - 0.1f, -1.7f * scale}, turn, true));
        physics().setUserData(bodies.back(), surfaceUserData(Surface::Dark, BodyUse::Shots));
    }
    if (obj.kind == MapObjectKind::InkPool) { // low enough to step over, so not a nav obstacle
        const nu::Mat4 pool = procgen::trs(obj.position, poolCurbYaw(obj), nu::Vec3{1.0f});
        for (const CurbBlock& block : poolCurbBlocks(obj.radius)) {
            const nu::Mat4 at = pool * block.at;
            bodies.push_back(physics().addBox(block.size * 0.5f, nu::Vec3{at[3]}, glm::quat_cast(nu::Mat3{at}), true));
            physics().setUserData(bodies.back(), surfaceUserData(Surface::Stone));
        }
    }
}

void GameApp::rebuildObstacles() {
    obstacles_.clear();
    navObstacles_.clear();
    for (size_t i = 0; i < arenaMap_.objects.size(); ++i) {
        if (breakables_[i].broken || breakables_[i].hangs) {
            continue;
        }
        std::vector<PropCollider> colliders;
        appendPropColliders(arenaMap_.objects[i], colliders);
        for (const PropCollider& c : colliders) {
            const float bottom = c.center.y - c.halfExtents.y;
            const float top = c.center.y + c.halfExtents.y;
            obstacles_.push_back({{c.center.x, c.center.z}, {c.halfExtents.x, c.halfExtents.z}, c.yaw, c.round, bottom, top});
            navObstacles_.push_back({{c.center.x, c.center.z}, {c.halfExtents.x, c.halfExtents.z}, c.yaw, bottom, top});
        }
    }
}

void GameApp::clearShards() {
    for (PropShard& s : shards_) {
        physics().removeBody(s.rigid);
    }
    shards_.clear();
}

void GameApp::restoreProps() {
    clearShards();
    if (std::none_of(breakables_.begin(), breakables_.end(), [](const Breakable& b) { return b.touched(); })) {
        return;
    }
    rebuildMapCollisions();
    bakeNavGrid();
    restartWorldLoops(); // broken braziers burn again
}

int GameApp::propAt(const nu::Vec3& position, uint64_t userData) const {
    if (const int index = objectFromUserData(userData); index >= 0) {
        return index;
    }
    // Bone piles are full of gaps: a shot into the ground between them counts too.
    for (size_t i = 0; i < arenaMap_.objects.size(); ++i) {
        const MapObject& obj = arenaMap_.objects[i];
        if (obj.kind == MapObjectKind::Bones && std::abs(position.y - obj.position.y) < 0.5f &&
            glm::length(nu::Vec2{position.x - obj.position.x, position.z - obj.position.z}) <= breakableRadius(obj.kind) * propScale(obj)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void GameApp::strikeProp(size_t index, int power, const nu::Vec3& dir, bool his) {
    if (index >= breakables_.size() || breakables_[index].broken) {
        return;
    }
    const MapObject& obj = arenaMap_.objects[index];
    Breakable& b = breakables_[index];
    const int needed = hitsToBreak(obj.kind, tuning_.breakables);
    if (needed <= 0 || obj.kind == MapObjectKind::Anchor) { // a toll stone takes his bare hands (game_toll_break.cpp)
        return;
    }
    const nu::Mat4 before = propPose(index).at; // the pieces start where he last saw them
    const nu::Vec2 swing = b.leanVelocity;
    if (strikeBreakable(b, obj.kind, needed, power, dir)) {
        breakProp(index, before, dir, swing);
        if (his) {
            angerScavengers(obj.position);
            payForBreaking(obj);
        }
        vestigeOnBreak(obj.kind, obj.position, his);
    } else {
        addPropBodies(index);
        motes_.puffAsh(obj.position + nu::Vec3{0.0f, 0.2f, 0.0f}, 4);
    }
    NU_GAME_INFO("Hit {} {} ({} of {}){}", mapObjectKindName(obj.kind), index, std::min(b.hits, needed), needed,
                 b.broken ? ": broken" : "");
}

/// A little of what clung to it goes over to him.
void GameApp::payForBreaking(const MapObject& obj) {
    const int xp = screen_ == AppScreen::Playing ? breakableXp(obj.kind, obj.variant, tuning_.breakables) : 0;
    if (xp <= 0) {
        return;
    }
    emitDrainEmbers(obj.position + nu::Vec3{0.0f, 0.5f * propScale(obj), 0.0f}, 2 + 2 * xp, 0.7f);
    const ProgressionGain gain = addXp(run_, xp, tuning_.economy);
    NU_GAME_INFO("+{} XP for a {}: level {}, {}/{} XP", xp, mapObjectKindName(obj.kind), run_.level, run_.xp, xpToNextLevel(run_.level, tuning_.economy));
    if (gain.levels > 0) {
        onLevelUp(gain);
    }
}

void GameApp::strikeUrnsAhead(const nu::Vec3& feet, const nu::Vec3& dir, float reach) {
    for (size_t i = 0; i < breakables_.size(); ++i) {
        const MapObject& obj = arenaMap_.objects[i];
        if (obj.kind != MapObjectKind::Urn || breakables_[i].broken || std::abs(obj.position.y - feet.y) > kReachHeight) {
            continue;
        }
        const nu::Vec3 to{obj.position.x - feet.x, 0.0f, obj.position.z - feet.z};
        if (glm::dot(to, dir) > 0.0f && glm::length(to) < reach + breakableRadius(obj.kind) * propScale(obj)) {
            strikeProp(i, tuning_.breakables.urnHits, dir);
        }
    }
}

void GameApp::strikePropsAround(const nu::Vec3& center, float radius, float height, int power) {
    for (size_t i = 0; i < breakables_.size(); ++i) {
        const MapObject& obj = arenaMap_.objects[i];
        const float reach = breakableRadius(obj.kind) * propScale(obj);
        const nu::Vec3 away = obj.position - center;
        if (reach > 0.0f && glm::length(nu::Vec2{away.x, away.z}) <= radius + reach && std::abs(away.y) <= height) {
            strikeProp(i, power, away);
        }
    }
}

void GameApp::clearProp(size_t index) {
    const MapObject& obj = arenaMap_.objects[index];
    addPropBodies(index);
    rebuildObstacles();
    const nu::Vec2 at{obj.position.x, obj.position.z};
    const nu::Vec2 reach{2.5f * propScale(obj)};
    updateNavGrid(nav_, terrain_, navObstacles_, at - reach, at + reach, [this](nu::Vec2 p) { return arena_.island.walkable(p, 0.8f, false); });
    for (WorldLoop& loop : worldLoops_) {
        if (loop.object == index) {
            audio().stopLoop(loop.handle, 0.6f);
        }
    }
}

void GameApp::breakProp(size_t index, const nu::Mat4& at, const nu::Vec3& dir, const nu::Vec2& swing) {
    const MapObject& obj = arenaMap_.objects[index];
    const float scale = propScale(obj);
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
    nu::Vec3 push{dir.x, 0.0f, dir.z};
    push = glm::length(push) > 1.0e-4f ? glm::normalize(push) : nu::Vec3{0.0f};

    clearProp(index);

    // Its pieces, from where they sat: along the blow, and outward from its middle.
    const nu::Quat turn = glm::normalize(glm::quat_cast(nu::Mat3{at} / scale));
    const nu::Vec3 middle = nu::Vec3{at * nu::Vec4{0.0f, 0.4f, 0.0f, 1.0f}};
    const bool iron = propSurface(obj.kind) == Surface::Iron;
    const bool hung = hangs(obj);
    std::vector<const EnvArt::Shard*> pieces;
    for (const std::string& name : hung ? propPieces(obj) : std::vector<std::string>{shardPiece(obj)}) {
        for (const EnvArt::Shard& piece : envArt_.shards(name)) {
            pieces.push_back(&piece);
        }
    }
    for (const EnvArt::Shard* next : pieces) {
        const EnvArt::Shard& piece = *next;
        if (shards_.size() >= kMaxShards) {
            physics().removeBody(shards_.front().rigid);
            shards_.erase(shards_.begin());
        }
        PropShard s;
        s.piece = &piece;
        s.scale = scale;
        s.body.position = nu::Vec3{at * nu::Vec4{piece.center, 1.0f}};
        s.body.rotation = turn;
        s.body.half = glm::max(piece.half * scale, nu::Vec3{0.01f});
        s.wasAt = s.body.position;
        s.wasTurned = s.body.rotation;
        if (piece.shape) {
            CagePiece part{s.body.position, s.body.half};
            const nu::Vec3 chance{unit(rng_), unit(rng_), unit(rng_)};
            if (hung) { // its ring gives: all of it drops as it swung, and the ground takes it apart
                const nu::Vec3 ring{at * nu::Vec4{kCageRing, 1.0f}};
                part.spin = -glm::cross(nu::Vec3{0.0f, 1.0f, 0.0f}, nu::Vec3{swing.x, 0.0f, swing.y}) + chance * 0.15f;
                part.velocity = glm::cross(part.spin, part.at - ring) + push * 0.8f;
            } else {
                toppleCagePiece(part, nu::Vec3{at[3]}, push, chance);
            }
            s.body.velocity = part.velocity;
            s.rigid = physics().addDebris(piece.shape, s.body.position, turn, scale, part.velocity, part.spin);
            if (s.rigid.valid) {
                s.body.lifetime = std::numeric_limits<float>::max(); // a heap of iron stays
                shards_.push_back(s);
                continue;
            }
        }
        const float size = glm::length(s.body.half);
        const float ease = std::clamp(0.45f / std::max(size, 0.05f), 0.3f, 1.0f) * (iron ? 0.75f : 1.0f); // big and iron parts are heavy
        nu::Vec3 out = s.body.position - middle;
        out.y = 0.0f;
        out = glm::length(out) > 0.02f ? glm::normalize(out) : nu::Vec3{unit(rng_), 0.0f, unit(rng_)};
        s.body.velocity = (push * (2.6f + 1.2f * unit(rng_)) + out * (1.7f + 0.8f * unit(rng_)) +
                           nu::Vec3{0.0f, 2.3f + 1.3f * unit(rng_), 0.0f}) * ease;
        s.body.spin = nu::Vec3{unit(rng_), unit(rng_), unit(rng_)} * (9.0f * ease);
        s.body.lifetime = tuning_.breakables.shardSeconds + 1.5f * unit(rng_);
        shards_.push_back(s);
    }

    motes_.puffAsh(obj.position + nu::Vec3{0.0f, 0.2f, 0.0f}, iron ? 5 : 9);
    const auto droplets = [&](int count, bool ink) {
        for (int i = 0; i < count && impactParticles_.size() < 400; ++i) {
            ImpactParticle p;
            p.position = middle + nu::Vec3{unit(rng_), unit(rng_), unit(rng_)} * 0.15f;
            p.velocity = push * (1.8f + unit(rng_)) + nu::Vec3{unit(rng_) * 2.4f, 2.6f + 1.8f * unit(rng_), unit(rng_) * 2.4f};
            p.ink = ink;
            p.lifetime = ink ? 1.0f + 0.3f * unit(rng_) : 0.7f + 0.3f * unit(rng_);
            p.scale = (ink ? 0.055f : 0.06f) + 0.03f * unit(rng_);
            impactParticles_.push_back(p);
        }
    };
    switch (obj.kind) {
    case MapObjectKind::Urn:
        droplets(26, true);
        sounds_.playAt(Sfx::BreakClay, middle);
        sounds_.playAt(Sfx::InkSplat, obj.position, 0.8f);
        break;
    case MapObjectKind::Husk:
        if (obj.variant == kHuskFull && (encounter_.phase == EncounterPhase::Fighting || encounter_.phase == EncounterPhase::Stirring)) {
            encounter_.hatched.push_back(index); // what was in it comes out at the next safe moment (updateHusks)
        }
        droplets(10, true);
        sounds_.playAt(Sfx::BreakBone, middle);
        sounds_.playAt(Sfx::InkSplat, obj.position, 0.5f);
        break;
    case MapObjectKind::Bones:
    case MapObjectKind::Coffin: // dry boards
        sounds_.playAt(Sfx::BreakBone, middle);
        break;
    case MapObjectKind::Brazier: {
        droplets(34, false);
        ImpactFlash flash;
        flash.position = middle + nu::Vec3{0.0f, 0.6f, 0.0f};
        flash.color = {1.0f, 0.5f, 0.15f};
        flash.radius = 9.0f;
        flash.intensity = 10.0f;
        flash.lifetime = 0.3f;
        impactFlashes_.push_back(flash);
        sounds_.playAt(Sfx::BreakIron, middle);
        break;
    }
    case MapObjectKind::Cage:
        sounds_.playAt(Sfx::BreakIron, middle);
        break;
    default:
        sounds_.playAt(Sfx::BreakStone, middle);
        break;
    }
}

void GameApp::updateBreakables(float dt) {
    for (size_t i = 0; i < breakables_.size(); ++i) {
        if (breakables_[i].touched() || breakables_[i].moving()) {
            updateBreakable(breakables_[i], dt);
        }
    }
    clatterWait_ -= dt;
    for (PropShard& s : shards_) {
        s.wasAt = s.body.position;
        s.wasTurned = s.body.rotation;
        if (s.rigid.valid) {
            const nu::DebrisPose pose = physics().debrisPose(s.rigid);
            const float struck = pose.velocity.y - s.body.velocity.y;
            if (struck > 2.6f && clatterWait_ <= 0.0f && glm::length(s.body.half) > 0.5f) {
                sounds_.playAt(Sfx::ImpactIron, pose.position, std::min(1.0f, struck * 0.13f));
                clatterWait_ = 0.075f;
            }
            s.body.position = pose.position;
            s.body.rotation = pose.rotation;
            s.body.velocity = pose.velocity;
            if (!pose.awake) { // it lies where it lies
                physics().removeBody(s.rigid);
                s.body.velocity = nu::Vec3{0.0f};
                s.body.resting = true;
            }
        } else if (!s.piece->shape) {
            updateShard(s.body, terrain_.surfaceHeight(s.body.position), dt);
        }
    }
    std::erase_if(shards_, [](const PropShard& s) { return s.body.age > s.body.lifetime + kShardSink; });

    if (devSmashHits_ > 0 && isSimulating()) { // --smash
        devSmashTimer_ -= dt;
        if (devSmashTimer_ <= 0.0f) {
            for (size_t i = 0; i < breakables_.size(); ++i) {
                const nu::Vec3 at = arenaMap_.objects[i].position;
                if (devView_.size() < 3 || glm::length(at - nu::Vec3{devView_[0], devView_[1], devView_[2]}) < 9.0f) {
                    strikeProp(i, devSmashHits_, {0.35f, 0.0f, -1.0f});
                }
            }
            devSmashTimer_ = devSmashAgain_;
            devSmashHits_ = devSmashAgain_ > 0.0f ? devSmashHits_ : 0;
        }
    }
}

void GameApp::drawShards(nu::RenderScene& scene) {
    for (const PropShard& s : shards_) {
        const Shard& b = s.body;
        const float sink = std::clamp((b.age - b.lifetime) / kShardSink, 0.0f, 1.0f);
        const float back = renderBack_ / nu::kFixedDt; // 1: a whole tick ago
        nu::Vec3 at = glm::mix(b.position, s.wasAt, back);
        at.y -= sink * sink * (0.1f + 2.0f * std::min({b.half.x, b.half.y, b.half.z}));
        const nu::Mat4 world = glm::translate(nu::Mat4{1.0f}, at) * glm::mat4_cast(glm::slerp(b.rotation, s.wasTurned, back)) *
                               glm::scale(nu::Mat4{1.0f}, nu::Vec3{s.scale}) * glm::translate(nu::Mat4{1.0f}, -s.piece->center);
        const float heat = s.piece->ember ? std::max(0.0f, 1.0f - b.age / kEmberCool) : 0.0f;
        const size_t first = scene.draws.size();
        envArt_.append(s.piece->name, world, scene.draws, {2.6f * heat * heat, 0.62f * heat * heat, 0.09f * heat * heat, 1.0f});
        if (s.piece->ember) {
            for (size_t i = first; i < scene.draws.size(); ++i) {
                scene.draws[i].material.baseColor = {0.5f, 0.3f, 0.25f, 1.0f};
            }
        }
        drawTollFaces(scene, s.piece->name, world, b.age);
    }
    for (size_t i = 0; i < breakables_.size(); ++i) { // spilt coals light the ground until they are cold
        const Breakable& b = breakables_[i];
        if (b.broken && b.brokenAge < kEmberCool && arenaMap_.objects[i].kind == MapObjectKind::Brazier) {
            const float heat = 1.0f - b.brokenAge / kEmberCool;
            scene.pointLights.push_back({arenaMap_.objects[i].position + nu::Vec3{0.0f, 0.5f, 0.0f}, 6.0f, {1.0f, 0.42f, 0.12f}, 4.0f * heat * heat});
        }
    }
}

} // namespace nine
