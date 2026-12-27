// Breaking a toll stone by hand: the prompt, the walk up to it, the beats of the clip, how the stone glows and comes
// apart, the burst and its camera. The rules without the game around them are in toll_break.hpp.
#include "game_app.hpp"

#include "game_constants.hpp"
#include "game_math.hpp"
#include "kit_math.hpp"
#include "procgen.hpp"
#include "ui/theme.hpp"
#include "nu/core/log.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string>

namespace nine {
namespace {

// The picture while it lasts: from beside him, low, so that his hands, the cracks and his face are all in it.
constexpr float kViewTurn = 66.0f; // degrees off his back
constexpr float kViewPitch = -5.0f;
constexpr float kViewDistance = 5.4f;
constexpr float kViewNear = 4.3f;  // it creeps in while the heat rises...
constexpr float kViewFar = 6.6f;   // ...and is thrown back by the burst
constexpr float kViewShoulder = 0.10f;
constexpr float kViewClear = 3.6f; // metres that must be free there, or the camera stays where it is

constexpr float kChestHigh = 1.15f;  // his hands, from the ground
constexpr float kHeatCool = 3.2f;    // seconds the broken faces keep glowing
constexpr float kMeltFine = 4.5f;    // how fine the melt on them is
constexpr nu::Vec3 kGlow{3.4f, 0.80f, 0.10f};
constexpr nu::Vec3 kLight{1.0f, 0.42f, 0.12f};

/// The draws from `first` on are melt: 1 white hot, 0 bare crust.
void makeMelt(std::vector<nu::DrawItem>& draws, size_t first, float heat) {
    for (size_t i = first; i < draws.size(); ++i) {
        draws[i].material.mapFlags = nu::kMapLava;
        draws[i].material.emissive = {kMeltFine, 0.0f, 0.0f, heat};
        draws[i].material.roughness = 1.0f;
    }
}

/// The broken faces that go with a flying piece.
std::string heatOf(const std::string& shard) {
    constexpr std::string_view kShard = "anchor_shard_";
    return shard.starts_with(kShard) ? "anchor_heat_" + shard.substr(kShard.size()) : std::string{};
}

} // namespace

int GameApp::tollTarget() {
    if (screen_ != AppScreen::Playing || freeCameraMode_ || player_.toll.active() || player_.finisher.active() || helpless() || dashActive() ||
        ultCasting() || !player_.windups.empty() || player_.braceTimer > 0.0f || !character().onGround()) {
        return -1;
    }
    const nu::Vec3 feet = playerFeet();
    for (const TollChain& chain : encounter_.tolls) {
        if (chain.broken >= 0.0f || chain.anchor >= breakables_.size() || breakables_[chain.anchor].broken) {
            continue;
        }
        const nu::Vec3 at = arenaMap_.objects[chain.anchor].position;
        const float dist = flatDistance(feet, at);
        if (dist > kTollFace + kTollHalf + kTollReach || std::abs(at.y - feet.y) > 1.2f) {
            continue;
        }
        const CurseDrop* drop = curseNear(); // the same key: what lies closer has it
        if (drop != nullptr && flatDistance(feet, drop->ground) < dist - kTollHalf) {
            continue;
        }
        return static_cast<int>(chain.anchor);
    }
    return -1;
}

void GameApp::startTollBreak(int object) {
    const MapObject& obj = arenaMap_.objects[static_cast<size_t>(object)];
    const nu::Vec3 feet = playerFeet();
    TollBreak t;
    t.object = object;
    // The side he is nearest to, unless there is no room to stand at it.
    float best = std::numeric_limits<float>::max();
    for (int side = 0; side < 4; ++side) {
        const nu::Vec3 out = tollSide(side, glm::radians(obj.yaw));
        const nu::Vec3 stand = obj.position + out * (kTollFace + kTollHalf);
        const float ground = terrain_.surfaceHeight(stand);
        const float way = flatDistance(feet, stand);
        const bool room = std::abs(ground - obj.position.y) < 0.45f && (!nav_.valid() || nav_.isWalkable({stand.x, stand.z}));
        const bool open = way < 0.3f || (groundReach(feet, flatDir(feet, stand), way) >= way - 0.3f &&
                                         !physics().raycast(feet + nu::Vec3{0.0f, 0.7f, 0.0f}, flatDir(feet, stand), way, blocksShots));
        const float cost = way + (room ? 0.0f : 100.0f) + (open ? 0.0f : 10.0f);
        if (cost < best) {
            best = cost;
            t.side = side;
            t.stand = {stand.x, ground, stand.z};
            t.dir = -out;
        }
    }

    // The picture goes round to the side of him that has room for it, with no prop in the way; to the nearer one, if both have.
    tollViewRoom_ = false;
    const nu::Vec3 eye = t.stand + nu::Vec3{0.0f, kChestHigh + 0.4f, 0.0f} + t.dir * 0.6f;
    const float facing = glm::degrees(std::atan2(t.dir.z, t.dir.x));
    float least = std::numeric_limits<float>::max();
    for (const float turn : {-kViewTurn, kViewTurn, -kViewTurn + 24.0f, kViewTurn - 24.0f, -kViewTurn - 22.0f, kViewTurn + 22.0f}) {
        const float yaw = glm::radians(facing + turn);
        const nu::Vec3 back = -nu::Vec3{std::cos(yaw), 0.0f, std::sin(yaw)};
        const auto hit = physics().raycast(eye, back, kViewFar, blocksCamera);
        if (hit && hit->distance < kViewClear) {
            continue;
        }
        const float off = std::remainder(facing + turn - camera().yaw, 360.0f);
        float cost = 0.4f * std::abs(off) + 1.2f * std::abs(std::abs(turn) - kViewTurn) + (hit ? 15.0f * (kViewFar - hit->distance) : 0.0f);
        for (size_t i = 0; i < arenaMap_.objects.size(); ++i) {
            const MapObject& prop = arenaMap_.objects[i];
            if (static_cast<int>(i) == object || !isPropKind(prop.kind) || i >= breakables_.size() || breakables_[i].broken) {
                continue;
            }
            const nu::Vec3 to{prop.position.x - eye.x, 0.0f, prop.position.z - eye.z};
            const float along = std::clamp(glm::dot(to, back), 0.0f, kViewFar + 0.6f);
            if (glm::length(to - back * along) < 0.9f && prop.position.y > eye.y - 4.0f) {
                cost += 60.0f + 10.0f * along; // the closer to the lens, the more of the picture it takes
            }
        }
        if (cost < least) {
            least = cost;
            tollViewRoom_ = true;
            tollViewYaw_ = facing + turn;
            tollViewTurn_ = off;
        }
    }

    player_.toll = t;
    player_.tollPrompt = -1;
    player_.finisherPress = 0.0f;
    NU_GAME_INFO("Toll stone {}: he goes to side {}, {:.1f} m{}", object, t.side, flatDistance(feet, t.stand), best >= 100.0f ? " (no room there)" : "");
}

void GameApp::driveTollBreak() {
    TollBreak& t = player_.toll;
    if (!t.active()) {
        return;
    }
    nu::Vec3 wish{0.0f};
    t.speed = 0.0f;
    const nu::Vec3 pos = character().position();
    const float left = flatDistance(pos, t.stand);
    // Whatever the walk has left over he takes with the step into it.
    if (hitstopTimer_ <= 0.0f && t.time < 0.8f * kTollPlant && left > 0.02f) {
        wish = flatDir(pos, t.stand);
        t.speed = t.time < 0.0f ? std::min(kTollWalk, left / nu::kFixedDt) : std::min(kTollWalk, left / std::max(0.8f * kTollPlant - t.time, nu::kFixedDt));
    }
    moveOverride_ = wish;
}

void GameApp::updateTollBreak(float dt) {
    TollBreak& t = player_.toll;
    if (!t.active()) {
        player_.tollPrompt = tollTarget();
        if (player_.tollPrompt >= 0 && consumeActionPressed(Action::Interact)) {
            startTollBreak(player_.tollPrompt);
        }
        return;
    }
    if (t.time < 0.0f) {
        t.walked += dt;
        if (flatDistance(character().position(), t.stand) < 0.12f || t.walked >= kTollWalkMost) {
            t.time = 0.0f;
            playerAnim_.triggerFinisher("toll_break");
        }
        return;
    }
    const float before = t.time;
    t.time += dt;
    const auto index = static_cast<size_t>(t.object);
    const MapObject& obj = arenaMap_.objects[index];
    const auto on = [&](float mark) { return crossed(mark, before, t.time); };
    const auto palms = playerAnim_.palms();
    const std::array hands{nu::Vec3{palms[0][3]}, nu::Vec3{palms[1][3]}};
    const float ground = t.stand.y;
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);

    if (on(0.12f)) {
        sounds_.play(Sfx::Dash, 0.35f);
    }
    if (on(kTollPlant)) {
        sounds_.playAt(Sfx::FinisherSlam, hands[0], 0.9f);
        sounds_.playAt(Sfx::ImpactStone, hands[1]);
        cameraFeel_.shake(tuning_.feel.shakeSlam);
        for (const nu::Vec3& hand : hands) {
            abilityFx_.burst(hand, -t.dir, 0.22f, true, ground);
        }
        motes_.puffAsh(obj.position - t.dir * (kTollHalf + 0.2f) + nu::Vec3{0.0f, 0.4f, 0.0f}, 16);
        crumbleToll(index, 5, 0.3f);
    }
    for (const auto& [mark, hand] : {std::pair{kTollLeft - 0.06f, hands[0]}, std::pair{kTollRight - 0.06f, hands[1]}}) {
        if (on(mark)) { // and in
            sounds_.playAt(Sfx::BreakStone, hand, 0.55f);
            cameraFeel_.shake(0.45f * tuning_.feel.shakeSlam);
            abilityFx_.burst(hand, -t.dir, 0.30f, true, ground);
            crumbleToll(index, 6, 0.4f);
        }
    }
    if (on(kTollSunk + 0.1f)) {
        sounds_.playAt(Sfx::UltStart, obj.position, 0.45f);
    }
    // It works in there: grit falls, melt spits from the cracks, faster and faster.
    if (t.time > kTollSunk && t.time < kTollBurst) {
        const float heat = tollHeat(t.time);
        cameraFeel_.shake(0.05f + 0.16f * tollSwell(t.time));
        if (0.5f + 0.5f * unit(rng_) < dt * (4.0f + 16.0f * heat)) {
            crumbleToll(index, 1, 0.5f + 0.9f * heat);
        }
        if (0.5f + 0.5f * unit(rng_) < dt * (10.0f + 60.0f * heat * heat) && impactParticles_.size() < 380) {
            const nu::Vec3 out = tollSide((t.side + (unit(rng_) > 0.2f ? 1 : unit(rng_) > 0.0f ? 3 : 0)) % 4, glm::radians(obj.yaw));
            const nu::Vec3 along{-out.z, 0.0f, out.x};
            ImpactParticle p;
            p.position = obj.position + out * (kTollHalf + 0.04f) + along * (0.6f * unit(rng_)) + nu::Vec3{0.0f, 1.1f + 0.65f * unit(rng_), 0.0f};
            p.velocity = out * (1.6f + 2.4f * heat + unit(rng_)) + along * (1.2f * unit(rng_)) + nu::Vec3{0.0f, 1.6f + 1.2f * unit(rng_), 0.0f};
            p.lava = unit(rng_) > -0.3f;
            p.scale = 0.05f + 0.025f * unit(rng_);
            p.lifetime = 0.45f + 0.2f * unit(rng_);
            impactParticles_.push_back(p);
        }
    }
    for (const float mark : {1.62f, 1.96f, 2.18f, 2.33f}) {
        if (on(mark)) { // it cracks, each time nearer to the last
            sounds_.playAt(Sfx::BreakStone, obj.position, 0.25f + 0.25f * tollHeat(mark));
            crumbleToll(index, 4, 1.0f);
        }
    }
    if (on(kTollBurst)) {
        breakAnchor(index, -t.dir, true);
        hitstopTimer_ = std::max(hitstopTimer_, tuning_.feel.hitstopFinisher);
        blast_ = std::max(blast_, 0.55f);
    }
    if (t.time >= kTollFree) {
        t = TollBreak{};
    }
}

/// Chips that fall from its sides while he is at it.
void GameApp::crumbleToll(size_t index, int count, float force) {
    const std::vector<EnvArt::Shard>& bits = envArt_.shards("anchor_bit");
    if (bits.empty()) {
        return;
    }
    const MapObject& obj = arenaMap_.objects[index];
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
    for (int i = 0; i < count; ++i) {
        const EnvArt::Shard& bit = bits[rng_() % bits.size()];
        const nu::Vec3 out = tollSide(static_cast<int>(rng_() % 4), glm::radians(obj.yaw));
        const nu::Vec3 along{-out.z, 0.0f, out.x};
        const nu::Vec3 at = obj.position + out * (kTollHalf + 0.05f) + along * (0.7f * unit(rng_)) + nu::Vec3{0.0f, 1.2f + 0.7f * unit(rng_), 0.0f};
        throwTollPiece(bit, at, nu::Quat{1.0f, 0.0f, 0.0f, 0.0f}, 0.45f + 0.2f * unit(rng_),
                       (out * (1.3f + 0.6f * unit(rng_)) + along * unit(rng_) + nu::Vec3{0.0f, 0.8f + 0.8f * unit(rng_), 0.0f}) * force);
    }
}

void GameApp::throwTollPiece(const EnvArt::Shard& piece, const nu::Vec3& at, const nu::Quat& turn, float scale, const nu::Vec3& velocity) {
    if (shards_.size() >= kMaxShards) {
        physics().removeBody(shards_.front().rigid);
        shards_.erase(shards_.begin());
    }
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
    PropShard s;
    s.piece = &piece;
    s.scale = scale;
    s.body.position = s.wasAt = at;
    s.body.rotation = s.wasTurned = turn;
    s.body.half = glm::max(piece.half * scale, nu::Vec3{0.01f});
    s.body.velocity = velocity;
    s.body.spin = nu::Vec3{unit(rng_), unit(rng_), unit(rng_)} * std::clamp(2.6f / std::max(glm::length(s.body.half), 0.05f), 3.0f, 15.0f);
    s.body.lifetime = tuning_.breakables.shardSeconds + 2.5f * unit(rng_);
    shards_.push_back(s);
}

void GameApp::breakAnchor(size_t index, const nu::Vec3& him, bool his) {
    if (index >= breakables_.size() || breakables_[index].broken) {
        return;
    }
    const MapObject& obj = arenaMap_.objects[index];
    const nu::Mat4 at = propPose(index).at; // the pieces start where he last saw them
    const float scale = std::max(0.1f, obj.scale);
    Breakable& b = breakables_[index];
    b.hits = 1;
    b.broken = true;
    b.brokenAge = 0.0f;
    clearProp(index);

    const nu::Vec3 middle{at * nu::Vec4{0.0f, 1.0f, 0.0f, 1.0f}};
    const float ground = terrain_.surfaceHeight(obj.position);
    const nu::Quat turn = glm::normalize(glm::quat_cast(nu::Mat3{at} / scale));
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
    const auto chance = [&] { return nu::Vec3{unit(rng_), unit(rng_), unit(rng_)}; };
    for (const EnvArt::Shard& piece : envArt_.shards("anchor")) {
        const nu::Vec3 from{at * nu::Vec4{piece.center + tollShift(piece.center, 1.0f), 1.0f}};
        throwTollPiece(piece, from, turn, scale, tollBurst(from - middle, scale * std::max({piece.half.x, piece.half.y, piece.half.z}), him, chance()));
    }
    // What the pieces do not show it is made of: a cloud of chips and burning crumbs, from all through it.
    const std::vector<EnvArt::Shard>& bits = envArt_.shards("anchor_bit");
    for (int i = 0; i < 96 && !bits.empty(); ++i) {
        const EnvArt::Shard& bit = bits[static_cast<size_t>(i) % bits.size()];
        const nu::Vec3 c = chance();
        const nu::Vec3 from = middle + nu::Vec3{c.x * 0.6f, 0.1f + 0.7f * c.y, c.z * 0.6f};
        const float size = (0.75f + 0.55f * unit(rng_)) * scale;
        throwTollPiece(bit, from, glm::normalize(nu::Quat{0.3f + unit(rng_), unit(rng_), unit(rng_), unit(rng_)}), size,
                       tollBurst(from - middle, 0.05f, him, chance()) * (0.75f + 0.45f * unit(rng_)));
    }
    for (int i = 0; i < 70 && impactParticles_.size() < 400; ++i) { // melt and glowing crust among them
        const nu::Vec3 c = chance();
        ImpactParticle p;
        p.position = middle + c * 0.4f;
        p.velocity = tollBurst(c, 0.05f, him, chance()) * (0.8f + 0.5f * unit(rng_));
        p.rock = i % 3 == 0;
        p.lava = !p.rock;
        p.scale = p.rock ? 0.07f + 0.035f * unit(rng_) : 0.09f + 0.045f * unit(rng_);
        p.lifetime = p.rock ? 1.1f + 0.4f * unit(rng_) : 0.6f + 0.3f * unit(rng_);
        impactParticles_.push_back(p);
    }
    abilityFx_.burst(middle, {0.0f, 1.0f, 0.0f}, 3.2f, false, ground);
    abilityFx_.burst(middle - him * 0.5f, -him, 1.8f, false, ground);
    abilityFx_.scorch({obj.position.x, ground, obj.position.z}, 1.7f, 9.0f);
    impactFlashes_.push_back({middle, {1.0f, 0.50f, 0.15f}, 15.0f, 26.0f, 0.0f, 0.42f});
    for (int i = 0; i < 10; ++i) { // the dust rolls out along the ground
        const float a = 0.6283185f * static_cast<float>(i);
        const nu::Vec3 out{std::cos(a), 0.0f, std::sin(a)};
        motes_.puffAsh(groundUnder(obj.position + out * 1.3f), 8);
    }
    cameraFeel_.shake(1.0f);
    sounds_.playAt(Sfx::BreakStone, middle);
    sounds_.playAt(Sfx::BruteSlam, middle, 0.9f);
    sounds_.playAt(Sfx::FireballHit, middle);
    if (his) {
        angerScavengers(obj.position);
    }
    curseOnBreak(obj.kind, obj.position, his);
    NU_GAME_INFO("Toll stone {} bursts", index);
}

void GameApp::drawTollStone(nu::RenderScene& scene, const nu::Mat4& at) const {
    const TollBreak& t = player_.toll;
    const float time = t.time - renderBack_;
    const float swell = tollSwell(time);
    if (swell <= 0.0f) {
        envArt_.append("anchor", at, scene.draws);
    } else {
        envArt_.append("anchor_stand", at, scene.draws);
        // What he has poured into it shows through every gap.
        nu::DrawItem core;
        core.mesh = &cubeMesh_;
        core.transform = at * glm::translate(nu::Mat4{1.0f}, nu::Vec3{0.0f, 1.02f, 0.0f}) * glm::scale(nu::Mat4{1.0f}, nu::Vec3{1.40f, 1.20f, 1.40f});
        core.material.baseColor = {0.0f, 0.0f, 0.0f, 1.0f};
        core.material.emissive = {kGlow * (1.1f + 2.6f * swell), 1.0f};
        core.castShadow = false;
        scene.draws.push_back(core);
        int k = 0;
        for (const EnvArt::Shard& piece : envArt_.shards("anchor")) {
            const float n = static_cast<float>(++k);
            const nu::Vec3 shake = nu::Vec3{std::sin(61.0f * time + 1.7f * n), std::sin(53.0f * time + 2.9f * n), std::sin(67.0f * time + 4.1f * n)} * (0.007f * swell);
            const nu::Mat4 moved = at * glm::translate(nu::Mat4{1.0f}, tollShift(piece.center, swell) + shake);
            const std::string faces = heatOf(piece.name);
            // The stone itself is hot by the end, most where his hands are in it; the iron on it is not.
            const float close = std::clamp(1.0f - 0.7f * glm::length(piece.center - (tollSide(t.side, 0.0f) * 0.6f + nu::Vec3{0.0f, 1.1f, 0.0f})), 0.0f, 1.0f);
            const float glow = faces.empty() ? 0.0f : 0.16f * swell * swell * close;
            envArt_.append(piece.name, moved, scene.draws, {glow, 0.20f * glow, 0.03f * glow, 1.0f});
            const size_t first = scene.draws.size();
            if (!faces.empty() && envArt_.append(faces, moved, scene.draws, nu::Vec4{0.0f}, false)) {
                makeMelt(scene.draws, first, 0.55f + 0.45f * swell);
            }
        }
    }
    const float flicker = 1.0f + 0.10f * std::sin(31.0f * time) + 0.06f * std::sin(47.0f * time + 1.0f);
    for (int side = 0; side < 4; ++side) {
        const int off = (side - t.side + 4) % 4;
        const nu::Mat4 moved = at * glm::translate(nu::Mat4{1.0f}, tollSide(side, 0.0f) * (1.02f * kTollSpread * swell));
        for (int ring = 0; ring < 3; ++ring) {
            if (const float heat = tollCrack(time, off == 3 ? 1 : off, ring) * flicker; heat > 0.01f) {
                const nu::Vec3 glow = kGlow * (heat * (1.5f + 2.2f * swell));
                envArt_.append("anchor_crack_" + std::to_string(side) + std::to_string(ring), moved, scene.draws, {glow, 1.0f}, false);
            }
        }
    }
    const nu::Vec3 middle{at * nu::Vec4{0.0f, 1.1f, 0.0f, 1.0f}};
    const float heat = tollHeat(time) * flicker;
    scene.pointLights.push_back({middle - t.dir * (kTollHalf + 0.35f), 5.5f, kLight, 7.0f * heat});
    const nu::Vec3 along{-t.dir.z, 0.0f, t.dir.x}; // what comes out of the cracks lights the ground round it
    for (const float s : {-1.0f, 1.0f}) {
        scene.pointLights.push_back({middle + along * (s * (kTollHalf + 0.55f)) - nu::Vec3{0.0f, 0.3f, 0.0f}, 6.0f, kLight, 6.5f * swell * flicker});
    }
}

void GameApp::drawTollFoot(nu::RenderScene& scene, const MapObject& obj, float age) const {
    const nu::Vec3 down{0.0f, 0.8f * tollRamp(age, 0.08f, 0.30f), 0.0f};
    envArt_.append("anchor_stand", procgen::trs(obj.position - down, glm::radians(obj.yaw), nu::Vec3{std::max(0.1f, obj.scale)}), scene.draws);
    // The flash is out on every side of it from the first instant: a light inside would leave the pieces' outsides dark.
    const float flash = 1.0f - tollRamp(age, 0.0f, 0.30f);
    for (int side = 0; side < 4; ++side) {
        const nu::Vec3 at = obj.position + tollSide(side, glm::radians(obj.yaw)) * (kTollHalf + 0.9f) + nu::Vec3{0.0f, 1.0f, 0.0f};
        scene.pointLights.push_back({at, 7.0f, {1.0f, 0.50f, 0.16f}, 15.0f * flash});
    }
}

float GameApp::tollRunes(size_t anchor) const {
    const TollBreak& t = player_.toll;
    if (!t.working() || t.object != static_cast<int>(anchor)) {
        return 1.0f;
    }
    // The binding flares up against him, and gives out.
    return (1.0f + 1.8f * tollRamp(t.time, kTollPlant, kTollSunk)) * (1.0f - tollRamp(t.time, kTollSunk + 0.1f, kTollSwell + 0.35f));
}

void GameApp::drawTollFaces(nu::RenderScene& scene, const std::string& shard, const nu::Mat4& world, float age) const {
    const std::string faces = heatOf(shard);
    const size_t first = scene.draws.size();
    if (!faces.empty() && envArt_.append(faces, world, scene.draws, nu::Vec4{0.0f}, false)) {
        const float heat = std::max(0.0f, 1.0f - age / kHeatCool);
        makeMelt(scene.draws, first, heat * heat);
    }
}

void GameApp::updateTollView(float dt) {
    heldTollView_ = tollView_;
    tollView_ = player_.toll.working() ? tollView(player_.toll.time) : std::max(0.0f, tollView_ - dt / 0.35f);
}

void GameApp::applyTollView(float alpha) {
    const float w = glm::mix(heldTollView_, tollView_, alpha);
    if (w <= 0.0f || !tollViewRoom_) {
        return;
    }
    // Only the picture: the simulation keeps aiming from its own camera.
    nu::Camera& cam = camera();
    const TollBreak& t = player_.toll;
    const float reach = std::min(cameraReach_.reach(), cam.distance());
    // The mouse still turns the aim under it: the picture holds its place, and goes the same way round all the time.
    const float turn = std::remainder(tollViewYaw_ - cam.yaw, 360.0f);
    tollViewTurn_ = turn + 360.0f * std::round((tollViewTurn_ - turn) / 360.0f);
    cam.yaw += tollViewTurn_ * w;
    cam.pitch += (kViewPitch - cam.pitch) * w;
    cam.setPivot(kPlayerShoulderAboveCenter + glm::mix(0.25f, -0.35f, w), glm::mix(kCameraShoulder, kViewShoulder, w), 0.15f);
    cam.setTarget(cameraTarget() + t.dir * (0.85f * w));
    float distance = glm::mix(kViewDistance, kViewNear, tollRamp(t.time, kTollSunk, kTollBurst));
    distance = glm::mix(reach, glm::mix(distance, kViewFar, tollRamp(t.time, kTollBurst, kTollBurst + 0.22f)), w);
    if (const auto hit = physics().raycast(cam.pivot(), -cam.forward(), distance + 0.35f, blocksCamera)) {
        distance = std::min(distance, std::max(0.6f, hit->distance - 0.35f));
    }
    cam.setMaxDistance(distance);
}

void GameApp::drawTollPrompt() {
    if (player_.tollPrompt < 0 || screen_ != AppScreen::Playing || skillTreeOpen_) {
        return;
    }
    const float s = gui();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const char* key = actionKeyLabels_[static_cast<size_t>(Action::Interact)].c_str();
    constexpr const char* kWhat = "Break the toll stone";
    const float cap = ui::keyCapWidth(key, 13.0f * s);
    const float width = cap + 9.0f * s + ui::textSize(ui::fonts().semibold, 15.0f * s, kWhat).x;
    const float y = std::min(0.70f * vp->WorkSize.y, vp->WorkSize.y - 184.0f * s); // clear of the curses (drawCurseHud)
    const ImVec2 at{vp->WorkPos.x + 0.5f * (vp->WorkSize.x - width), vp->WorkPos.y + y};
    ui::keyCap(dl, {at.x + 0.5f * cap, at.y + 8.0f * s}, key, 13.0f * s, s, ui::col::kGold, ui::col::kBone);
    ui::text(dl, ui::fonts().semibold, 15.0f * s, {at.x + cap + 9.0f * s, at.y - 1.0f * s}, ui::col::kBone, kWhat);
}

} // namespace nine
