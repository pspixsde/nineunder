#include "breakables.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

/// Looks, not balance: how far a prop leans just before it breaks, and how far its foot's edge is
/// from its middle (the point it tips over).
struct BreakLook {
    float lean;   // radians
    float foot;   // metres
    float radius; // metres
};

[[nodiscard]] BreakLook lookOf(MapObjectKind kind) {
    switch (kind) {
    case MapObjectKind::Urn:
        return {0.25f, 0.14f, 0.32f};
    case MapObjectKind::Husk:
        return {0.17f, 0.28f, 0.52f};
    case MapObjectKind::Tally:
        return {0.20f, 0.12f, 0.5f};
    case MapObjectKind::Brazier:
        return {0.15f, 0.50f, 0.6f};
    case MapObjectKind::Cage:
        return {0.09f, 0.80f, 0.95f};
    case MapObjectKind::Bones:
        return {0.0f, 0.0f, 0.9f};
    case MapObjectKind::Coffin:
        return {0.05f, 0.42f, 0.9f};
    case MapObjectKind::Anchor:
        return {0.03f, 1.0f, 1.1f};
    default:
        return {0.0f, 0.0f, 0.0f};
    }
}

} // namespace

bool Breakable::moving() const {
    return glm::length(leanVelocity) > 1.0e-3f || glm::length(lean - leanRest) > 1.0e-4f;
}

int hitsToBreak(MapObjectKind kind, const BreakableTuning& tuning) {
    switch (kind) {
    case MapObjectKind::Urn:
        return std::max(1, tuning.urnHits);
    case MapObjectKind::Husk:
        return std::max(1, tuning.huskHits);
    case MapObjectKind::Tally:
        return std::max(1, tuning.tallyHits);
    case MapObjectKind::Brazier:
        return std::max(1, tuning.brazierHits);
    case MapObjectKind::Cage:
        return std::max(1, tuning.cageHits);
    case MapObjectKind::Bones:
        return std::max(1, tuning.bonesHits);
    case MapObjectKind::Coffin:
        return std::max(1, tuning.coffinHits);
    case MapObjectKind::Anchor:
        return std::max(1, tuning.anchorHits);
    default:
        return 0;
    }
}

int breakableXp(MapObjectKind kind, int variant, const BreakableTuning& tuning) {
    switch (kind) {
    case MapObjectKind::Urn:
        return tuning.urnXp;
    case MapObjectKind::Husk:
        return variant == kHuskFull ? 0 : tuning.huskXp;
    case MapObjectKind::Tally:
        return tuning.tallyXp;
    case MapObjectKind::Brazier:
        return tuning.brazierXp;
    case MapObjectKind::Cage:
        return tuning.cageXp;
    case MapObjectKind::Bones:
        return tuning.bonesXp;
    case MapObjectKind::Coffin:
        return tuning.coffinXp;
    default:
        return 0;
    }
}

float breakableRadius(MapObjectKind kind) {
    return lookOf(kind).radius;
}

PropStage propStage(const Breakable& state, int needed) {
    if (state.broken) {
        return PropStage::Broken;
    }
    return state.hits > 0 && state.hits * 2 >= needed ? PropStage::Hurt : PropStage::Whole;
}

bool strikeBreakable(Breakable& state, MapObjectKind kind, int needed, int power, const nu::Vec3& dir) {
    if (state.broken || needed <= 0 || power <= 0) {
        return false;
    }
    state.hits += power;
    if (state.hits >= needed) {
        state.broken = true;
        state.brokenAge = 0.0f;
        state.lean = state.leanRest = state.leanVelocity = nu::Vec2{0.0f};
        return true;
    }
    nu::Vec2 push{dir.x, dir.z};
    const float len = glm::length(push);
    push = len > 1.0e-4f ? push / len : nu::Vec2{0.0f, 1.0f};
    if (state.hangs) {
        state.leanVelocity += push * (0.42f * static_cast<float>(std::min(power, 3)));
        return false;
    }
    const float most = lookOf(kind).lean;
    const float step = most / static_cast<float>(std::max(1, needed - 1));
    state.leanRest += push * (step * static_cast<float>(power));
    if (const float rest = glm::length(state.leanRest); rest > most) {
        state.leanRest *= most / rest;
    }
    state.leanVelocity += push * (most * 9.0f); // rocks past its rest and back
    return false;
}

void updateBreakable(Breakable& state, float dt) {
    if (state.broken) {
        state.brokenAge += dt;
        return;
    }
    if (!state.moving()) {
        state.lean = state.leanRest;
        state.leanVelocity = nu::Vec2{0.0f};
        return;
    }
    const float stiffness = state.hangs ? 6.5f : 190.0f; // a pendulum on a ring that grates
    const float damping = state.hangs ? 0.8f : 7.0f;
    state.leanVelocity += ((state.leanRest - state.lean) * stiffness - state.leanVelocity * damping) * dt;
    state.lean += state.leanVelocity * dt;
}

LeanPose leanPose(MapObjectKind kind, const nu::Vec2& lean, float scale, bool hangs) {
    LeanPose pose;
    const float angle = glm::length(lean);
    if (angle < 1.0e-5f) {
        return pose;
    }
    const nu::Vec3 dir{lean.x / angle, 0.0f, lean.y / angle};
    pose.turn = glm::angleAxis(hangs ? -angle : angle, glm::cross(nu::Vec3{0.0f, 1.0f, 0.0f}, dir));
    if (hangs) {
        const nu::Vec3 ring = kCageRing * scale;
        pose.shift = ring - pose.turn * ring;
        return pose;
    }
    const nu::Vec3 edge = dir * (lookOf(kind).foot * scale);
    pose.shift = edge - pose.turn * edge;
    return pose;
}

void toppleCagePiece(CagePiece& piece, const nu::Vec3& middle, const nu::Vec3& push, const nu::Vec3& chance) {
    nu::Vec3 out{piece.at.x - middle.x, 0.0f, piece.at.z - middle.z};
    const float reach = glm::length(out);
    out = reach > 0.05f ? out / reach : nu::Vec3{0.0f};
    const nu::Vec3 up{0.0f, 1.0f, 0.0f};
    if (piece.half.y > std::max(piece.half.x, piece.half.z) * 2.0f) { // a bar or a post
        nu::Vec3 way = push * 0.8f + out * 0.75f + nu::Vec3{chance.x, 0.0f, chance.y} * 0.45f;
        way = glm::length(way) > 0.05f ? glm::normalize(way) : nu::Vec3{1.0f, 0.0f, 0.0f};
        const float struck = std::max(0.0f, -glm::dot(out, push)); // the side that took the blow
        piece.spin = glm::cross(up, way) * (2.2f + 0.8f * chance.z + 1.3f * struck);
        piece.velocity = glm::cross(piece.spin, up * piece.half.y);
        return;
    }
    const bool roof = reach < 0.4f;
    piece.velocity = push * (roof ? 0.9f : 1.3f) + out * (roof ? 0.0f : 0.8f + 0.4f * chance.z);
    piece.spin = glm::cross(up, push) * (roof ? 0.5f : 1.2f) + chance * (roof ? 0.25f : 1.2f);
}

void updateShard(Shard& shard, float ground, float dt) {
    shard.age += dt;
    if (shard.resting) {
        return;
    }
    constexpr float kGravity = 15.0f;
    shard.velocity.y -= kGravity * dt;
    const bool sideways = glm::length(nu::Vec2{shard.velocity.x, shard.velocity.z}) > 0.3f;
    if (sideways && shard.position.y < ground - 0.35f) { // flew into a terrace: back out, along the way it came
        shard.velocity.x *= -0.3f;
        shard.velocity.z *= -0.3f;
        shard.position += nu::Vec3{shard.velocity.x, 0.0f, shard.velocity.z} * (4.0f * dt);
        return;
    }
    shard.position += shard.velocity * dt;
    if (const float turn = glm::length(shard.spin); turn > 1.0e-4f) {
        shard.rotation = glm::normalize(glm::angleAxis(turn * dt, shard.spin / turn) * shard.rotation);
    }

    // How far the box reaches below its middle, the way it is turned now.
    const nu::Mat3 r = glm::mat3_cast(shard.rotation);
    const float reach = std::abs(r[0].y) * shard.half.x + std::abs(r[1].y) * shard.half.y + std::abs(r[2].y) * shard.half.z;
    if (shard.position.y - reach > ground) {
        return;
    }
    shard.position.y = ground + reach;
    const float fall = -shard.velocity.y;
    shard.velocity.y = fall > 1.2f ? fall * 0.26f : 0.0f;
    const float grip = fall > 1.2f ? 0.62f : std::max(0.0f, 1.0f - 7.0f * dt);
    shard.velocity.x *= grip;
    shard.velocity.z *= grip;
    shard.spin *= fall > 1.2f ? 0.55f : std::max(0.0f, 1.0f - 9.0f * dt);

    // It falls over onto its broadest side: the thinnest axis ends up pointing at the sky.
    const int thin = shard.half.x <= shard.half.y && shard.half.x <= shard.half.z ? 0 : (shard.half.y <= shard.half.z ? 1 : 2);
    const nu::Vec3 axis = r[thin];
    const nu::Vec3 up{0.0f, axis.y >= 0.0f ? 1.0f : -1.0f, 0.0f};
    const float angle = std::acos(std::clamp(glm::dot(axis, up), -1.0f, 1.0f));
    if (angle > 1.0e-3f) {
        nu::Vec3 hinge = glm::cross(axis, up);
        hinge = glm::length(hinge) > 1.0e-4f ? glm::normalize(hinge) : nu::Vec3{1.0f, 0.0f, 0.0f};
        const float step = std::min(angle, (1.5f + 5.0f * (1.0f - angle / 1.5708f)) * dt * 1.6f);
        shard.rotation = glm::normalize(glm::angleAxis(step, hinge) * shard.rotation);
    }
    if (shard.velocity.y == 0.0f && angle < 0.02f && glm::length(shard.velocity) < 0.08f) {
        shard.resting = true;
        shard.velocity = shard.spin = nu::Vec3{0.0f};
    }
}

} // namespace nine
