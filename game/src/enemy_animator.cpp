#include "enemy_animator.hpp"

#include "clip_file.hpp"
#include "den_chains.hpp"
#include "encounter.hpp"
#include "snare.hpp"
#include "finisher.hpp"
#include "game_math.hpp"

#include "nu/core/log.hpp"
#include "nu/core/paths.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <numbers>

namespace nine {
namespace {

nu::Mat4 placement(const nu::Vec3& feet, float yaw, EnemyType type, float scale = 1.0f) {
    auto root = glm::translate(nu::Mat4{1.0f}, feet) *
                glm::rotate(nu::Mat4{1.0f}, yaw, nu::Vec3{0.0f, 1.0f, 0.0f});
    // Centre the hunter's chest on its cylinder, leaving the teeth near the bite test.
    return type == EnemyType::Hellhound ? glm::translate(root, nu::Vec3{0.0f, 0.0f, -0.17f}) : glm::scale(root, nu::Vec3{scale});
}

/// Seconds in which one clip melts into another; 0 cuts. (Loops blend among themselves: AnimationPlayer.)
float blendSeconds(std::string_view from, std::string_view to) {
    if (to == "kick") {
        return 0.06f;
    }
    if (to == "roar") {
        return 0.28f;
    }
    if (to == "guard_raise" || to == "chop_windup" || to == "sweep_windup" || to == "snare") {
        return 0.18f; // the axe comes round from behind him
    }
    if (to == "cling_strike" || to == "lash" || to == "claw") {
        return 0.0f; // the walking sludge's, as above
    }
    if (to == "chop" || to == "sweep" || to == "backhand" || to.ends_with("_recover")) {
        return 0.0f; // the axe clips share their boundary poses
    }
    if (to == "rise" || (from == "spit_windup" && to == "spit") || (from == "slam_windup" && to == "slam") ||
        (from == "slam" && to == "recover")) {
        return 0.0f; // out of the ground there is nothing to blend from; the release is one pose in both
    }
    if (from == "finished" || to == "finished") {
        return 0.13f;
    }
    if (to == "land" || (from == "dive" && to == "bite")) {
        return 0.05f;
    }
    if (from == "bite" || to == "rear" || (from == "emerge" && (to == "fly" || to == "dash"))) {
        return 0.16f; // a swarmer: out of these it only has to find its beat again
    }
    if (from == "scavenge" || (from.starts_with("shield") && from != "shield_lower" && !to.starts_with("shield"))) {
        return 0.24f; // he straightens up; the coffin has to come round from before him
    }
    return to == "stagger" || to == "hit" || to == "death" ? 0.07f : 0.12f; // blows land hard
}

/// Pale and a little warm, like its skin: a cold one would wash it back into the grey of the paving.
constexpr nu::Vec4 kImpRim{0.95f, 0.66f, 0.50f, 0.30f};
constexpr float kLeanMax = 0.24f; // radians
constexpr float kLookMax = 0.9f;
const nu::Quat kTurnedOver{0.0f, 0.0f, 1.0f, 0.0f}; ///< Half a turn about the coffin's length (its y).

/// Leaning, climbing, bending: what the way it moves does to a Hellhound's whole body.
void carryWeight(EnemyPoseState& s, const Enemy& e, float speed, float rise, float dt) {
    const auto ease = [dt](float& v, float to, float rate) { v += (to - v) * std::min(1.0f, dt * rate); };
    const bool up = e.alive && e.staggerTimer <= 0.0f && e.ai != EnemyAiState::Lunge && !e.leap.active() && !e.held();
    ease(s.pace, speed, 16.0f);
    ease(s.swing, up ? e.yawRate : 0.0f, 12.0f);
    ease(s.lean, up ? std::clamp(s.pace * s.swing * 0.014f, -kLeanMax, kLeanMax) : 0.0f, 9.0f);
    if (e.held()) {
        s.lean = s.swing = 0.0f; // he drags it about; that says nothing about the ground
    } else if (e.leap.active()) {
        ease(s.slope, 0.0f, 12.0f);
    } else if (speed > 0.6f && speed < 30.0f) {
        ease(s.slope, std::clamp(std::atan(rise / speed), -0.5f, 0.5f), 7.0f);
    }
}

/// The spine curls into the turn and the head gets there first.
void bendInto(nu::Pose& pose, const EnemyPoseState& s, const Enemy& e, std::span<const int> spine, std::span<const int> neck) {
    const auto yaw = [&pose](std::span<const int> joints, float angle) {
        for (const int j : joints) {
            auto& r = pose[static_cast<size_t>(j)].rotation;
            r = glm::angleAxis(angle / static_cast<float>(joints.size()), nu::Vec3{0.0f, 1.0f, 0.0f}) * r;
        }
    };
    const float bend = s.playing == "turn" ? 0.0f : std::clamp(s.swing * 0.13f, -0.55f, 0.55f);
    yaw(spine, bend);
    yaw(neck, std::clamp(e.lookYaw * 0.8f - bend * 0.6f, -kLookMax, kLookMax));
}

/// Is the coffin nearer to where it lay when the clip has it turned over? It is alike from both sides, and every slam
/// lays it on the other one: he goes on with it as it is.
bool coffinTurned(const nu::Mat4& lay, const nu::Skeleton& skeleton, const nu::AnimationClip& clip, float seconds, size_t coffin) {
    nu::Pose pose;
    std::vector<nu::Mat4> globals, palette;
    nu::sampleClip(skeleton, clip, seconds, false, pose);
    nu::computeSkinPalette(skeleton, pose, globals, palette);
    const nu::Quat was = glm::normalize(glm::quat_cast(nu::Mat3{lay}));
    const nu::Quat now = glm::normalize(glm::quat_cast(nu::Mat3{globals[coffin]}));
    return std::abs(glm::dot(was, now * kTurnedOver)) > std::abs(glm::dot(was, now));
}

/// The two ends of the great crescent's edge, from the joint in his grip: heel and toe.
std::array<nu::Vec4, 2> axeCorners(bool mirrored) {
    const float side = mirrored ? -1.0f : 1.0f;
    return {nu::Vec4{0.46f * side, 0.84f, 0.92f, 1.0f}, nu::Vec4{0.44f * side, 0.80f, 2.22f, 1.0f}};
}

/// Where a walking sludge stands or hangs; dead, it runs apart into a flat heap and sinks.
nu::Mat4 sludgePlacement(const Enemy& e, const EnemyArchetype& arch, float sink) {
    const float melt = e.alive ? 0.0f : sludgeMelt(e.deathTime);
    return sludgeFrame(e.sludge, arch.halfHeight) * glm::translate(nu::Mat4{1.0f}, nu::Vec3{0.0f, -0.55f * sink, 0.0f}) *
           glm::scale(nu::Mat4{1.0f}, nu::Vec3{1.0f + 0.22f * melt, 1.0f - 0.72f * melt, 1.0f + 0.22f * melt});
}

/// Nothing in it glows: what warns of a blow runs along its outline.
void tintSludge(std::span<nu::DrawItem> draws, const Enemy& e, const Tuning& tuning) {
    const auto& arch = tuning.enemies[static_cast<size_t>(e.type)];
    nu::Vec4 rim{0.86f, 0.62f, 0.34f, e.alive && e.aggroed ? 0.30f : 0.08f}; // hunting, it stands out from the comb
    if (e.alive && e.windingUp) {
        const float windup = std::clamp(1.0f - e.windupTimer / std::max(sludgeWindup(arch, e.sludge.blow), 0.001f), 0.0f, 1.0f);
        rim = {1.0f, 0.46f, 0.07f, 0.45f + 0.5f * windup};
    } else if (e.alive && (e.sludge.move == SludgeMove::LetGo || e.sludge.move == SludgeMove::Fall)) {
        rim = {1.0f, 0.13f, 0.03f, 0.85f};
    } else if (!e.burnStacks.empty()) {
        rim = {1.0f, 0.42f, 0.08f, 0.85f};
    }
    if (e.alive && e.hitFlashTimer > 0.0f) {
        rim = glm::mix(rim, nu::Vec4{1.0f, 0.72f, 0.42f, 1.0f}, std::clamp(e.hitFlashTimer / std::max(tuning.feel.hitFlash, 0.001f), 0.0f, 1.0f));
    }
    for (auto& draw : draws) {
        draw.material.rim = rim;
        draw.material.baseColor = {1.65f, 1.35f, 1.32f, 1.0f}; // paler and redder than the comb it hangs on
    }
}

void tint(std::span<nu::DrawItem> draws, const Enemy& e, const Tuning& tuning, float time) {
    const auto& feel = tuning.feel;
    const auto& arch = tuning.enemies[static_cast<size_t>(e.type)];
    if (e.type == EnemyType::Sludge) {
        tintSludge(draws, e, tuning);
        return;
    }
    if (e.type == EnemyType::Velmora) { // so much of her that a bright outline would drown her
        nu::Vec4 rim{0.80f, 0.62f, 0.66f, e.alive ? 0.16f : 0.05f};
        if (e.alive && e.windingUp) {
            const QueenClip clip = queenClip(e.queen.move, e.queen.part, e.queen.left);
            rim = glm::mix(rim, nu::Vec4{1.0f, 0.14f, 0.08f, 0.6f}, std::clamp(1.0f - e.windupTimer / clip.seconds, 0.0f, 1.0f));
        } else if (e.alive && e.hitFlashTimer > 0.0f) {
            rim = glm::mix(rim, nu::Vec4{1.0f, 0.72f, 0.56f, 0.45f}, std::clamp(e.hitFlashTimer / std::max(feel.hitFlash, 0.001f), 0.0f, 1.0f));
        }
        for (auto& draw : draws) {
            draw.material.rim = rim;
        }
        return;
    }
    const bool hound = e.type == EnemyType::Hellhound;
    const bool brute = e.type == EnemyType::Brute || e.type == EnemyType::Warden;
    if (e.type == EnemyType::Swarmer || e.type == EnemyType::Nest) { // nothing in them glows: the outline says it all
        nu::Vec4 rim{0.86f, 0.70f, 0.60f, 0.16f};
        const float flash = e.alive ? e.hitFlashTimer : feel.hitFlash - std::max(0.0f, e.deathTime); // no timer runs on in the dead
        if (e.alive && e.windingUp) {
            rim = {1.0f, 0.14f, 0.03f, 0.40f + 0.55f * std::clamp(1.0f - e.windupTimer / std::max(arch.windupDuration, 0.001f), 0.0f, 1.0f)};
        } else if (flash > 0.0f) {
            rim = glm::mix(rim, nu::Vec4{1.0f, 0.72f, 0.42f, 0.9f}, std::clamp(flash / std::max(feel.hitFlash, 0.001f), 0.0f, 1.0f));
        } else if (e.alive && !e.burnStacks.empty()) {
            rim = {1.0f, 0.42f, 0.08f, 0.8f};
        } else if (!e.alive) {
            rim.a = 0.05f;
        }
        for (auto& draw : draws) {
            draw.material.rim = rim;
        }
        return;
    }
    nu::Vec4 rim = hound ? nu::Vec4{0.55f, 0.62f, 0.7f, 0.28f} : kImpRim;
    nu::Vec3 glow{0.0f};
    float scale = 1.0f;
    if (hound) {
        rim = {0.62f, 0.34f, 0.28f, 0.16f}; // its red sinks into the arena's own: only a hint of an edge
        if (!e.alive) {
            scale = std::max(0.0f, 1.0f - e.deathTime / 0.9f); // the coals behind its eyes go out
        }
    } else if (brute) {
        rim = {0.80f, 0.62f, 0.50f, 0.18f}; // pale already
        if (e.alive && e.warden.enraged && e.warden.roarLeft <= kWardenRoar - kRoarBurst) {
            rim = {1.0f, 0.22f, 0.04f, 0.45f + 0.12f * std::sin(time * 5.0f)}; // he burns, and his eyes with him
            scale = 3.0f;
        }
    }
    if (e.alive && e.windingUp) {
        if (hound) {
            const float windup = std::clamp(1.0f - e.windupTimer / std::max(windupSeconds(e, arch), 0.001f), 0.0f, 1.0f);
            scale += 2.0f + 9.0f * windup;
            rim = {1.0f, 0.12f, 0.025f, 0.65f};
        } else if (brute) {
            const float windup = std::clamp(1.0f - e.windupTimer / std::max(windupSeconds(e, arch), 0.001f), 0.0f, 1.0f);
            scale += 3.0f * windup;
            rim = {1.0f, 0.12f, 0.025f, 0.25f + 0.5f * windup};
        } else {
            // The outline and the eyes carry the warning; a glow over the whole skin would paint the body flat.
            rim = {1.0f, 0.76f, 0.10f, 0.95f};
            const float flash = std::clamp(e.windupFlashTimer / std::max(arch.windupFlashDuration, 0.001f), 0.0f, 1.0f);
            glow = nu::Vec3{0.055f, 0.035f, 0.003f} * (0.15f + flash);
            scale += 0.4f + 1.0f * flash;
        }
    } else if (e.alive && e.hitFlashTimer > 0.0f) {
        const float flash = std::clamp(e.hitFlashTimer / std::max(feel.hitFlash, 0.001f), 0.0f, 1.0f);
        glow = nu::Vec3{2.6f, 0.9f, 0.35f} * flash * (hound ? 1.0f : 0.05f);
        if (!hound) { // mostly the outline: burning hits it all the time, and it would be a white cut-out
            rim = glm::mix(rim, nu::Vec4{1.0f, 0.72f, 0.42f, 1.0f}, flash);
            scale += 0.8f * flash;
        }
    } else if (!e.burnStacks.empty()) {
        glow = nu::Vec3{0.55f, 0.18f, 0.04f} * 0.035f;
        rim = {1.0f, 0.42f, 0.08f, 0.85f}; // the fire runs along its outline
    } else if (e.aggroed && !hound && !brute) {
        glow = {0.006f, 0.001f, 0.0f};
    }
    if (e.finisherTime >= 0.0f) {
        // What burns in it flares up in his grip and goes out once his claw is through.
        const FinisherMove& move = finisherMove(e.type);
        const float squeeze = std::clamp(e.finisherTime / move.blow, 0.0f, 1.0f);
        const float out = std::clamp((e.finisherTime - move.blow) / (move.letGo - 0.1f - move.blow), 0.0f, 1.0f);
        scale = (1.0f + 0.25f * squeeze) * (1.0f - out); // little: its emissive map covers the whole skin
        glow = nu::Vec3{0.02f, 0.004f, 0.0f} * squeeze * std::pow(1.0f - out, 3.0f);
    } else if (!e.windingUp && finisherWeak(e, tuning.finisher)) {
        // Ripe for the finisher: it gutters like a dying coal.
        const float beat = 0.5f + 0.5f * std::sin(time * 7.5f);
        scale += hound ? 1.5f + 2.0f * beat : 0.5f + 1.2f * beat;
        glow += nu::Vec3{0.018f, 0.004f, 0.0f} * beat;
        rim = {1.0f, 0.36f, 0.06f, 0.55f + 0.35f * beat};
    }
    if (!hound && !e.alive && e.finisherTime < 0.0f) {
        scale *= std::clamp(1.0f - (e.deathTime - 0.5f) / 1.2f, 0.0f, 1.0f); // eyes and skin go cold
    }
    for (auto& draw : draws) {
        draw.material.rim = rim;
        draw.material.emissive += nu::Vec4{glow, 0.0f};
        draw.material.emissiveMapScale *= scale;
    }
}

} // namespace

void EnemyAnimator::load(nu::Renderer& renderer, const EnemyArchetypes& types) {
    for (size_t i = 0; i < creatures_.size(); ++i) {
        Creature& c = creatures_[i];
        const bool twin = i == kTwin;
        const auto& arch = types[twin ? static_cast<size_t>(EnemyType::Warden) : i];
        const auto path = nu::Paths::resolveData(twin ? "models/character/chr_warden_twin.glb" : arch.model);
        if (std::filesystem::exists(path)) {
            c.model = nu::ModelAsset::load(renderer, path);
        }
        if (!c.model || !c.model->skinned() || !c.model->findAnimation("idle") || !c.model->findAnimation("death")) {
            NU_LOG_WARN("Missing or unusable enemy model {}. Drawing placeholder.", path.string());
            if (c.model) {
                c.model->destroy(renderer);
                c.model.reset();
            }
            continue;
        }
        const auto& skeleton = c.model->skeleton();
        if (arch.dropHeight > 0.0f || arch.attack == EnemyAttack::WardenAxe) {
            c.moves = loadClipFile(path, "moves", skeleton);
        }
        c.markerScale = enemyModelScale(arch);
        c.fall = c.model->findAnimation("death")->duration;
        for (const auto& joint : skeleton.joints) {
            const auto& n = joint.name;
            const bool upper = n.starts_with("spine") || n.starts_with("neck") || n == "chest" ||
                               n == "Head" || n == "head" || n == "jaw" || n.starts_with("ear_") ||
                               n.starts_with("clavicle") || n.starts_with("upperarm") || n.starts_with("lowerarm") ||
                               n.starts_with("hand_");
            const bool claw = n.starts_with("thumb_") || n.starts_with("index_") ||
                              n.starts_with("middle_") || n.starts_with("ring_");
            c.hitMask.push_back(upper || (arch.attack == EnemyAttack::RangedSpit && (claw || n == "drool")) ? 1.0f : 0.0f);
            const bool held = n.starts_with("spine") || n.ends_with("_r");
            c.slamMask.push_back(held ? 0.0f : c.hitMask.back());
            if (arch.turnRate > 0.0f) {
                const int index = static_cast<int>(c.hitMask.size()) - 1;
                if (n.starts_with("spine_") || n == "chest") {
                    c.spine.push_back(index);
                } else if (n.starts_with("neck_") || n == "head" || n == "Head") {
                    c.neck.push_back(index);
                }
            }
        }
        nu::Pose pose;
        std::vector<nu::Mat4> globals, palette;
        nu::sampleClip(skeleton, *c.model->findAnimation("idle"), 0.0f, false, pose);
        nu::computeSkinPalette(skeleton, pose, globals, c.idle);
        if (i == static_cast<size_t>(EnemyType::Nest)) {
            for (size_t k = 0; k < kNestHoles; ++k) {
                nestHoles_[k] = skeleton.find("hole_" + std::to_string(k));
            }
        }
        if (i == static_cast<size_t>(EnemyType::Brute)) {
            c.coffin = skeleton.find("coffin");
        }
        if (!twin && hasFinisher(static_cast<EnemyType>(i))) {
            c.anchor = skeleton.find(finisherMove(static_cast<EnemyType>(i)).anchorJoint);
        }

        if (i == static_cast<size_t>(EnemyType::Sludge)) {
            sludgeRig_.load(skeleton);
        }
        if (i == static_cast<size_t>(EnemyType::Velmora)) {
            velmoraRig_.load(skeleton, c.model->animations());
        }
        if (i == static_cast<size_t>(EnemyType::Warden)) {
            wardenLantern_ = skeleton.find("lantern");
            wardenAxe_ = skeleton.find("axe");
            wardenHand_ = skeleton.find("hand_r"); // of the twin, the joint in that place is his hand_l
            for (const char* n : {"head", "chest", "spine", "pelvis", "pauldron_l", "pauldron_r", "forearm_l", "forearm_r", "thigh_l", "thigh_r", "shin_l", "shin_r"}) {
                if (const int joint = skeleton.find(n); joint >= 0) {
                    wardenBody_.push_back(joint);
                }
            }
        }

        // The last wind-up key and the first recoil key are identical. Cache that exact
        // pose for both LOS prediction and release, even before this tick's render update.
        if (i == static_cast<size_t>(EnemyType::Imp)) {
            impWaist_ = skeleton.find("spine_01");
            const auto* spit = c.model->findAnimation("spit");
            const int jaw = impJaw_ = skeleton.find("jaw");
            if (spit && jaw >= 0) {
                nu::sampleClip(skeleton, *spit, 0.0f, false, pose);
                nu::computeSkinPalette(skeleton, pose, globals, palette);
                mouth_ = nu::Vec3{palette[static_cast<size_t>(jaw)] * kImpLip};
            }
        }
        NU_GAME_INFO("{} ready: {} joints, {} clips", twin ? "Warden twin" : arch.name, skeleton.joints.size(), c.model->animations().size() + c.moves.size());
    }
}

const nu::AnimationClip* EnemyAnimator::Creature::clip(std::string_view name) const {
    // The file beside the model is the newer one.
    const auto found = std::find_if(moves.begin(), moves.end(), [&](const nu::AnimationClip& c) { return c.name == name; });
    return found != moves.end() ? &*found : model->findAnimation(name);
}

void EnemyAnimator::destroy(nu::Renderer& renderer) {
    reset();
    for (auto& c : creatures_) {
        if (c.model) {
            c.model->destroy(renderer);
        }
        c = {};
    }
}

void EnemyAnimator::forget(size_t index) {
    if (index < poses_.size()) {
        poses_[index] = {};
    }
}

nu::Vec3 EnemyAnimator::spitOrigin(const nu::Vec3& feet, float yaw) const {
    return nu::Vec3{placement(feet, yaw, EnemyType::Imp) * nu::Vec4{mouth_, 1.0f}};
}

void EnemyAnimator::update(float dt, std::span<const Enemy> enemies, const Tuning& tuning) {
    time_ += dt;
    poses_.resize(enemies.size());
    for (size_t i = 0; i < enemies.size(); ++i) {
        const Enemy& e = enemies[i];
        const size_t type = static_cast<size_t>(e.type);
        const Creature& c = creatures_[e.warden.mirrored ? kTwin : type];
        if (!c.model) {
            continue;
        }
        auto& state = poses_[i];
        state.mirrored = e.warden.mirrored;
        if (e.alive && e.halted > 0.0f && !state.palette.empty()) {
            state.lastPosition = e.position;
            continue; // the Stopped Count: just as it stood
        }
        if (e.type == EnemyType::Velmora) {
            poseQueen(state, e, dt);
            continue;
        }
        const auto& feel = tuning.feel;
        const bool finishing = e.finisherTime >= 0.0f;
        const float fall = fallSeconds(e);
        const bool swarmer = e.type == EnemyType::Swarmer;
        const bool nest = e.type == EnemyType::Nest;
        state.sink = e.alive ? 0.0f : corpseSinkPhase(e.deathTime, fall, feel.corpseHold, feel.corpseSink);
        if (swarmer && e.deathTime >= 0.0f) { // it has to come down first
            state.sink = e.swarm.move == SwarmMove::Lie ? corpseSinkPhase(e.swarm.time, kSwarmLand, feel.corpseHold, feel.corpseSink) : 0.0f;
        } else if (nest && e.deathTime >= 0.0f) {
            state.sink = 0.0f; // the wreck stays
        }
        if (state.sink >= 1.0f) {
            continue;
        }
        state.move = &finisherMove(e.type);
        state.anchor = c.anchor;
        const auto& skeleton = c.model->skeleton();
        const auto& arch = tuning.enemies[type];
        state.yaw = e.yaw; // faceToward already smooths this, including the direction lock.
        const nu::Vec2 delta{e.position.x - state.lastPosition.x, e.position.z - state.lastPosition.z};
        const bool hound = e.type == EnemyType::Hellhound;
        const bool brute = e.type == EnemyType::Brute;
        float speed = !state.palette.empty() && dt > 0.0f ? glm::length(delta) / dt : 0.0f;
        if (hound || brute || e.type == EnemyType::Warden) {
            const float climb = speed > 0.0f ? (e.position.y - state.lastPosition.y) / dt : 0.0f;
            carryWeight(state, e, speed, climb, dt);
            speed = state.pace;
        }
        const nu::Vec2 ahead{std::sin(state.yaw), std::cos(state.yaw)};
        const bool retreat = glm::dot(delta, ahead) < 0.0f;
        const float sideSpeed = dt > 0.0f ? glm::dot(delta, nu::Vec2{ahead.y, -ahead.x}) / dt : 0.0f;
        state.lastPosition = e.position;
        nu::Vec3 feet = e.position;
        const float scale = enemyModelScale(arch);
        feet.y -= scale * state.sink * (brute ? 1.4f : swarmer ? 0.4f : 0.95f);
        if (finishing != state.finishing) {
            state.finishing = finishing;
            state.pin = nu::Vec3{0.0f};
        }
        state.root = glm::translate(nu::Mat4{1.0f}, state.pin) * placement(feet, state.yaw, e.type, scale);
        if (swarmer) {
            state.root *= swarmerLean(e.swarm);
        }
        if (hound) {
            const float flat = state.sink > 0.0f || !e.alive ? 0.35f : 1.0f; // a corpse already lies along the ground
            state.root *= glm::rotate(nu::Mat4{1.0f}, -state.slope * flat, nu::Vec3{1.0f, 0.0f, 0.0f}) *
                          glm::rotate(nu::Mat4{1.0f}, -state.lean, nu::Vec3{0.0f, 0.0f, 1.0f});
        }
        const bool sludge = e.type == EnemyType::Sludge;
        if (sludge) {
            state.root = sludgePlacement(e, arch, state.sink);
        }
        const auto choice = enemyClipPhase(e, arch, speed, retreat, c.fall, sideSpeed);
        const auto* clip = c.clip(choice.name);
        if (!clip) {
            state.palette = c.idle;
            continue;
        }
        const bool stepping = choice.loop && e.type == EnemyType::Imp && e.spitTimer > 0.0f;
        const bool firstStep = stepping && state.playing == "spit";
        if (choice.name != state.playing) {
            if (c.coffin >= 0 && !state.globals.empty()) {
                const float at = !choice.loop ? choice.phase : choice.name == "idle" ? 0.0f : state.stridePhase;
                state.coffinTurned = coffinTurned(state.globals[static_cast<size_t>(c.coffin)], skeleton, *clip, at * clip->duration, static_cast<size_t>(c.coffin));
            }
            if (!state.pose.empty() && !(choice.loop && state.looping)) {
                state.carryTime = state.carryLeft = firstStep ? 0.05f : blendSeconds(state.playing, choice.name);
                state.carry = state.pose;
            }
            state.playing = choice.name;
            state.looping = choice.loop;
        }
        if (choice.loop) {
            if (firstStep || state.movement.clip() != clip) {
                const float start = choice.name == "idle" ? 0.0f : state.stridePhase * clip->duration;
                // Between his gaits the Warden's axe has a long way to go: from his side to behind him.
                const float melt = e.type == EnemyType::Warden ? 0.32f : 0.12f;
                state.movement.play(clip, !firstStep && state.movement.clip() ? melt : 0.0f, true, choice.rate, start);
            }
            state.movement.setSpeed(choice.rate);
            state.movement.update(dt);
            state.movement.evaluate(skeleton, state.pose);
            if (stepping) {
                if (const auto* spit = c.model->findAnimation("spit")) {
                    const float phase = 1.0f - e.spitTimer / kSpitRecoil;
                    nu::sampleClip(skeleton, *spit, phase * spit->duration, false, state.layer);
                    nu::blendPoses(state.pose, state.layer, glm::smoothstep(0.0f, 0.10f, e.spitTimer), state.pose, c.hitMask);
                }
            }
            if (choice.name != "idle") {
                state.stridePhase = state.movement.normalizedTime();
            }
        } else {
            nu::sampleClip(skeleton, *clip, choice.phase * clip->duration, false, state.pose);
        }
        if (state.coffinTurned) {
            auto& coffin = state.pose[static_cast<size_t>(c.coffin)].rotation;
            coffin = coffin * kTurnedOver;
        }
        const bool coffinLeads = state.playing == "slam" || state.playing == "recover" || state.playing.starts_with("shield");
        if (brute && e.alive && !coffinLeads && state.playing != "scavenge") {
            bendInto(state.pose, state, e, c.spine, c.neck);
        }
        if (hound && !finishing) {
            if (state.playing == "lunge" || (state.playing == "recover" && choice.phase < 0.5f && e.recoverTimer > 0.0f)) {
                state.carryLeft = std::min(state.carryLeft, 0.03f); // growl, lunge and recover run on from pose to pose
            }
            if (e.alive) {
                bendInto(state.pose, state, e, c.spine, c.neck);
            }
        }
        if (nest) {
            for (size_t k = 0; k < kNestHoles; ++k) {
                if (nestHoles_[k] >= 0 && e.nest.gape[k] >= 0.0f) {
                    state.pose[static_cast<size_t>(nestHoles_[k])].scale *= holeGape(e.nest.gape[k]);
                }
            }
        }
        const bool committed = swarmer || nest || e.type == EnemyType::Warden &&
                               (e.ai != EnemyAiState::Chase || e.warden.roarLeft > 0.0f || e.warden.lantern != LanternMove::Down || e.warden.snareTime >= 0.0f || e.warden.emergeTime >= 0.0f);
        if (e.type == EnemyType::Warden && e.alive && !committed && !e.windingUp && e.staggerTimer <= 0.0f) {
            bendInto(state.pose, state, e, {}, c.neck); // working his way round him, he does not take his eyes off him
        }
        if (!committed && e.alive && e.hitFlashTimer > 0.0f && e.staggerTimer <= 0.0f && e.spitTimer <= 0.0f && !e.windingUp) {
            if (const auto* hit = c.model->findAnimation("hit")) {
                const float t = std::clamp(1.0f - e.hitFlashTimer / std::max(feel.hitFlash, 0.001f), 0.0f, 1.0f);
                nu::sampleClip(skeleton, *hit, hit->duration * t, false, state.layer);
                const bool slamming = brute && coffinLeads;
                nu::blendPoses(state.pose, state.layer, 0.8f * (1.0f - t), state.pose, slamming ? c.slamMask : c.hitMask);
            }
        }
        // Aim the chosen gait along the actual displacement (up to 45 degrees
        // either side of its axis), keeping the chest and spit facing the target.
        if (e.type == EnemyType::Imp && choice.loop && impWaist_ >= 0) {
            const auto waist = static_cast<size_t>(impWaist_);
            const int parent = skeleton.joints[waist].parent;
            if (parent >= 0) {
                const float angle = std::atan2(delta.x, delta.y) - state.yaw;
                const float target = choice.name == "idle" ? 0.0f : std::remainder(angle, std::numbers::pi_v<float> / 2.0f);
                state.stepYaw = glm::mix(state.stepYaw, target, std::min(dt * 20.0f, 1.0f));
                auto& hips = state.pose[static_cast<size_t>(parent)];
                const auto chest = hips.rotation * state.pose[waist].rotation;
                const auto turn = glm::angleAxis(state.stepYaw, nu::Vec3{0.0f, 1.0f, 0.0f});
                hips.rotation = turn * hips.rotation;
                hips.translation = turn * hips.translation;
                state.pose[waist].rotation = glm::inverse(hips.rotation) * chest;
            }
        } else {
            state.stepYaw = 0.0f;
        }
        if (state.carryLeft > 0.0f) {
            state.carryLeft = std::max(0.0f, state.carryLeft - dt);
            nu::blendPoses(state.pose, state.carry, glm::smoothstep(0.0f, 1.0f, state.carryLeft / state.carryTime), state.pose);
        }
        if (sludge) {
            sludgeRig_.bend(state.limbs, e, arch, state.pose, dt);
        }
        nu::computeSkinPalette(skeleton, state.pose, state.globals, state.palette);
        if (sludge) {
            sludgeRig_.hang(state.limbs, e, arch, skeleton, state.pose, state.root, state.globals, state.palette, dt);
        }
        if (e.type == EnemyType::Warden) {
            leaveAxe(state, e, skeleton, dt);
        }
    }
}

/// She has no gaits, and nothing moves her: a clip at a time, bent to where he is.
void EnemyAnimator::poseQueen(EnemyPoseState& state, const Enemy& e, float dt) const {
    constexpr float kMelt = 0.3f; // seconds; all her clips begin and end close to one pose
    const Creature& c = creatures_[static_cast<size_t>(EnemyType::Velmora)];
    const auto& skeleton = c.model->skeleton();
    const QueenState& q = e.queen;
    const QueenClip choice = queenClip(q.move, q.part, q.left);
    const nu::AnimationClip* clip = c.model->findAnimation(choice.name);
    state.root = placement(e.position, e.yaw, e.type);
    state.lastPosition = e.position;
    state.yaw = e.yaw;
    state.sink = 0.0f; // she is part of the wall
    if (clip == nullptr) {
        state.palette = c.idle;
        return;
    }
    if (choice.name != state.playing) {
        const bool runsOn = q.part != QueenPart::First; // its parts share the pose between them
        state.carryTime = state.carryLeft = runsOn || state.pose.empty() ? 0.0f : kMelt;
        state.carry = state.pose;
        state.playing = choice.name;
    }
    nu::sampleClip(skeleton, *clip, std::min(q.time, clip->duration), false, state.pose);
    velmoraRig_.bend(e, skeleton, state.root, state.gaze, dt, state.pose, state.layer);
    if (state.carryLeft > 0.0f) {
        state.carryLeft = std::max(0.0f, state.carryLeft - dt);
        nu::blendPoses(state.pose, state.carry, glm::smoothstep(0.0f, 1.0f, state.carryLeft / state.carryTime), state.pose);
    }
    nu::computeSkinPalette(skeleton, state.pose, state.globals, state.palette);
}

QueenBody EnemyAnimator::queenBody(size_t index) const {
    return index < poses_.size() ? velmoraRig_.body(poses_[index].root, poses_[index].globals) : QueenBody{};
}

nu::Vec3 EnemyAnimator::queenLands(QueenMove move, bool left, const nu::Vec3& want) const {
    return velmoraRig_.usable() ? velmoraRig_.lands(move, left, want) : want;
}

nu::Vec3 EnemyAnimator::queenSweep(bool left, const nu::Vec3& mark, float share) const {
    return velmoraRig_.usable() ? velmoraRig_.sweepAt(left, mark, share) : mark;
}

void EnemyAnimator::leaveAxe(EnemyPoseState& state, const Enemy& e, const nu::Skeleton& skeleton, float dt) const {
    constexpr float kHome = 0.22f; // seconds; if he is struck off it, it is back in his hand after so long
    const auto axe = static_cast<size_t>(wardenAxe_);
    if (wardenAxe_ < 0 || axe >= state.globals.size()) {
        return;
    }
    const nu::Mat4 held = state.root * state.globals[axe];
    if (e.alive && e.warden.snareTime >= kSnarePlant && e.warden.snareTime < kSnareTake) {
        if (state.axeAway < 1.0f) {
            state.axeAway = 1.0f;
            state.axeStands = held;
        }
    } else {
        state.axeAway = std::max(0.0f, state.axeAway - dt / kHome);
    }
    if (state.axeAway <= 0.0f) {
        return;
    }
    const float k = glm::smoothstep(0.0f, 1.0f, state.axeAway);
    const float scale = glm::length(nu::Vec3{held[0]});
    const auto turn = [scale](const nu::Mat4& m) { return glm::normalize(glm::quat_cast(nu::Mat3{m} / scale)); };
    const nu::Mat4 at = glm::translate(nu::Mat4{1.0f}, glm::mix(nu::Vec3{held[3]}, nu::Vec3{state.axeStands[3]}, k)) *
                        glm::mat4_cast(glm::slerp(turn(held), turn(state.axeStands), k)) * glm::scale(nu::Mat4{1.0f}, nu::Vec3{scale});
    state.globals[axe] = glm::inverse(state.root) * at;
    state.palette[axe] = state.globals[axe] * skeleton.joints[axe].inverseBind;
}

void EnemyAnimator::pinVictim(size_t index, const nu::Vec3& grip, const nu::Vec3& weight) {
    if (index >= poses_.size() || poses_[index].anchor < 0 || poses_[index].palette.empty()) {
        return;
    }
    EnemyPoseState& state = poses_[index];
    const nu::Vec3 held{state.root * state.palette[static_cast<size_t>(state.anchor)] * nu::Vec4{state.move->anchor, 1.0f}};
    const nu::Vec3 pin = (state.pin + grip - held) * weight;
    state.root[3] += nu::Vec4{pin - state.pin, 0.0f};
    state.pin = pin;
}

nu::Vec3 EnemyAnimator::core(size_t index) const {
    if (index >= poses_.size() || poses_[index].anchor < 0 || poses_[index].palette.empty()) {
        return index < poses_.size() ? nu::Vec3{poses_[index].root[3]} + nu::Vec3{0.0f, 1.0f, 0.0f} : nu::Vec3{0.0f};
    }
    const EnemyPoseState& state = poses_[index];
    return nu::Vec3{state.root * state.palette[static_cast<size_t>(state.anchor)] * nu::Vec4{state.move->core, 1.0f}};
}

std::optional<nu::Vec3> EnemyAnimator::lantern(size_t index) const {
    constexpr nu::Vec4 kGlass{0.0f, -0.323f, 0.0f, 1.0f}; // under the ring it hangs by
    if (wardenLantern_ < 0 || index >= poses_.size() || static_cast<size_t>(wardenLantern_) >= poses_[index].globals.size()) {
        return std::nullopt;
    }
    const EnemyPoseState& state = poses_[index];
    return nu::Vec3{state.root * state.globals[static_cast<size_t>(wardenLantern_)] * kGlass};
}

std::optional<nu::Mat4> EnemyAnimator::lanternFrame(size_t index) const {
    const auto joint = static_cast<size_t>(wardenLantern_);
    if (wardenLantern_ < 0 || index >= poses_.size() || joint >= poses_[index].renderPalette.size()) {
        return std::nullopt;
    }
    const EnemyPoseState& state = poses_[index];
    const Creature& c = creatures_[state.mirrored ? kTwin : static_cast<size_t>(EnemyType::Warden)];
    return state.renderRoot * state.renderPalette[joint] * glm::inverse(c.model->skeleton().joints[joint].inverseBind);
}

std::optional<std::array<nu::Vec3, 2>> EnemyAnimator::axeEdge(const Enemy& warden, std::string_view clip, float seconds, const nu::Vec3& feet,
                                               const EnemyArchetype& arch) const {
    const Creature& c = creatures_[warden.warden.mirrored ? kTwin : static_cast<size_t>(EnemyType::Warden)];
    const nu::AnimationClip* swing = c.model ? c.clip(clip) : nullptr;
    if (!swing || wardenAxe_ < 0) {
        return std::nullopt;
    }
    const auto [heel, toe] = axeCorners(warden.warden.mirrored);
    nu::Pose pose;
    std::vector<nu::Mat4> globals, palette;
    nu::sampleClip(c.model->skeleton(), *swing, seconds, false, pose);
    nu::computeSkinPalette(c.model->skeleton(), pose, globals, palette);
    const nu::Mat4 axe = placement(feet, warden.yaw, warden.type, enemyModelScale(arch)) * globals[static_cast<size_t>(wardenAxe_)];
    return std::array{nu::Vec3{axe * heel}, nu::Vec3{axe * toe}};
}

std::optional<nu::Vec3> EnemyAnimator::throwingHand(size_t index, bool drawn) const {
    const auto hand = static_cast<size_t>(wardenHand_);
    if (wardenHand_ < 0 || index >= poses_.size()) {
        return std::nullopt;
    }
    const EnemyPoseState& state = poses_[index];
    const auto& palette = drawn ? state.renderPalette : state.palette;
    if (hand >= palette.size()) {
        return std::nullopt;
    }
    // The middle of the fist: where the axe sits in it. The palette takes bind-pose points.
    const Creature& c = creatures_[state.mirrored ? kTwin : static_cast<size_t>(EnemyType::Warden)];
    const nu::Vec4 grip = glm::inverse(c.model->skeleton().joints[static_cast<size_t>(wardenAxe_)].inverseBind)[3];
    return nu::Vec3{(drawn ? state.renderRoot : state.root) * palette[hand] * grip};
}

std::optional<nu::Vec3> EnemyAnimator::axeBite(size_t index) const {
    if (wardenAxe_ < 0 || index >= poses_.size() || static_cast<size_t>(wardenAxe_) >= poses_[index].globals.size()) {
        return std::nullopt;
    }
    const EnemyPoseState& state = poses_[index];
    const nu::Mat4 axe = state.root * state.globals[static_cast<size_t>(wardenAxe_)];
    nu::Vec3 low{0.0f, 1.0e9f, 0.0f};
    for (const nu::Vec4& edge : axeCorners(state.mirrored)) {
        const nu::Vec3 at{axe * edge};
        low = at.y < low.y ? at : low;
    }
    return low;
}

std::optional<nu::Vec3> EnemyAnimator::axeNotch(size_t index) const {
    if (wardenAxe_ < 0 || index >= poses_.size() || static_cast<size_t>(wardenAxe_) >= poses_[index].globals.size()) {
        return std::nullopt;
    }
    const EnemyPoseState& state = poses_[index];
    return nu::Vec3{state.root * state.globals[static_cast<size_t>(wardenAxe_)] * nine::axeNotch(state.mirrored)};
}

float EnemyAnimator::fallSeconds(const Enemy& e) const {
    return e.finisherTime >= 0.0f ? finisherMove(e.type).seconds - finisherMove(e.type).blow
                                  : creatures_[e.warden.mirrored ? kTwin : static_cast<size_t>(e.type)].fall;
}

nu::Vec3 EnemyAnimator::bodyPoint(size_t index, EnemyType type, float pick) const {
    if (type == EnemyType::Warden) {
        if (const auto points = embers(index); !points.empty()) {
            return points[std::min(points.size() - 1, static_cast<size_t>(pick * static_cast<float>(points.size())))];
        }
    }
    if (index >= poses_.size() || poses_[index].globals.size() < 2) {
        return core(index);
    }
    const EnemyPoseState& state = poses_[index];
    const size_t joint = 1 + std::min(state.globals.size() - 2, static_cast<size_t>(pick * static_cast<float>(state.globals.size() - 1)));
    return static_cast<int>(joint) == creatures_[static_cast<size_t>(type)].coffin ? core(index) : nu::Vec3{state.root * state.globals[joint][3]};
}

std::vector<nu::Vec3> EnemyAnimator::embers(size_t index) const {
    std::vector<nu::Vec3> out;
    if (index < poses_.size()) {
        const EnemyPoseState& state = poses_[index];
        for (const int joint : wardenBody_) {
            if (static_cast<size_t>(joint) < state.globals.size()) {
                out.push_back(nu::Vec3{state.root * state.globals[static_cast<size_t>(joint)][3]});
            }
        }
    }
    return out;
}

nu::Vec3 EnemyAnimator::mouth(size_t index) const {
    if (index >= poses_.size() || impJaw_ < 0 || static_cast<size_t>(impJaw_) >= poses_[index].palette.size()) {
        return index < poses_.size() ? nu::Vec3{poses_[index].root[3]} + nu::Vec3{0.0f, 1.25f, 0.0f} : nu::Vec3{0.0f};
    }
    const EnemyPoseState& state = poses_[index];
    return nu::Vec3{state.root * state.palette[static_cast<size_t>(impJaw_)] * kImpLip};
}

void EnemyAnimator::holdPoses() {
    for (EnemyPoseState& state : poses_) {
        state.heldPalette = state.palette;
        state.heldRoot = state.root;
    }
}

void EnemyAnimator::setRenderAlpha(float alpha) {
    for (EnemyPoseState& state : poses_) {
        state.renderPalette = state.palette;
        state.renderRoot = state.root;
        if (alpha >= 1.0f || state.heldPalette.size() != state.palette.size() ||
            jumped(nu::Vec3{state.heldRoot[3]}, nu::Vec3{state.root[3]})) {
            continue;
        }
        state.renderRoot = mixTransform(state.heldRoot, state.root, alpha);
        for (size_t i = 0; i < state.palette.size(); ++i) {
            state.renderPalette[i] = mixTransform(state.heldPalette[i], state.palette[i], alpha);
        }
    }
}

nu::Vec3 EnemyAnimator::renderOffset(size_t index) const {
    return index < poses_.size() ? nu::Vec3{poses_[index].renderRoot[3]} - nu::Vec3{poses_[index].root[3]} : nu::Vec3{0.0f};
}

bool EnemyAnimator::appendDraws(std::vector<nu::DrawItem>& draws, size_t index, const Enemy& e,
                                const Tuning& tuning) const {
    const size_t type = static_cast<size_t>(e.type);
    const auto& c = creatures_[e.warden.mirrored ? kTwin : type];
    if (!c.model) {
        return false;
    }
    if (index >= poses_.size() || poses_[index].renderPalette.empty()) {
        return !e.alive || appendMarker(draws, e.type, e.position, e.yaw, false, e.warden.mirrored);
    }
    const auto& state = poses_[index];
    if (state.sink >= 1.0f || (!e.alive && e.deathTime < 0.0f)) {
        return true;
    }
    const size_t first = draws.size();
    c.model->appendDraws(draws, state.renderRoot, 0, state.renderPalette);
    tint(std::span{draws}.subspan(first), e, tuning, time_);
    if (e.type == EnemyType::Swarmer) { // its wings: swarmer_export.py puts them last
        nu::DrawItem& wings = draws.back();
        wings.blend = nu::BlendMode::Alpha;
        wings.castShadow = false;
    }
    constexpr size_t kGlassDraw = 3; // chr_warden/export.py: the glass of the lantern is the last of his parts
    if (e.type == EnemyType::Warden && draws.size() - first > kGlassDraw) {
        // Smoked glass, and nothing behind it until it has drunk. The fire inside: GameApp::drawWardenLights.
        nu::DrawItem& glass = draws[first + kGlassDraw];
        const float full = e.alive ? std::min(e.warden.glow, 1.4f) : 0.0f;
        glass.blend = nu::BlendMode::Alpha;
        glass.castShadow = false;
        glass.material.baseColor.a = 0.20f + 0.12f * std::min(full, 1.0f);
        glass.material.emissiveMapScale = 2.4f * full * full;
    }
    return true;
}

bool EnemyAnimator::appendMarker(std::vector<nu::DrawItem>& draws, EnemyType type, const nu::Vec3& feet,
                                 float yaw, bool selected, bool mirrored) const {
    const auto& c = creatures_[mirrored ? kTwin : static_cast<size_t>(type)];
    if (!c.model) {
        return false;
    }
    const size_t first = draws.size();
    c.model->appendDraws(draws, placement(feet, yaw, type, c.markerScale), 0, c.idle);
    for (size_t i = first; i < draws.size(); ++i) {
        draws[i].material.rim = type == EnemyType::Imp ? kImpRim : nu::Vec4{0.55f, 0.62f, 0.7f, 0.4f};
        if (selected) {
            draws[i].material.baseColor = {0.9f, 0.35f, 0.2f, 1.0f};
            draws[i].material.emissive = {0.5f, 0.15f, 0.05f, 1.0f};
        }
    }
    return true;
}

} // namespace nine
