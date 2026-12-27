// The fight with Velmora in the world: whom she hits and where, what hurts her, the lightning, the souls she drinks. What she
// does next and how her arms reach is in velmora.hpp, her pose in velmora_rig.cpp.
#include "game_app.hpp"

#include "arena_fx.hpp"
#include "game_constants.hpp"
#include "game_math.hpp"
#include "surface.hpp"

#include "nu/core/log.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <random>
#include <utility>

namespace nine {
namespace {

constexpr float kBetween = 0.3f;       // of a recovery that her next blow may cut short
constexpr float kLeadHim = 0.28f;      // seconds of his run she allows for
constexpr float kInRoom = 29.0f;       // metres out from the wall: nearer than this he is past what closes behind him
constexpr float kForgets = 58.0f;     // metres from her, and out of her chamber: she sleeps again
constexpr float kReachSlack = 1.8f;    // metres off his feet that a scythe may land and still be worth it
constexpr float kPierceWidth = 1.25f;  // to either side of the blade
constexpr float kPierceLength = 6.0f;  // of floor it goes along
constexpr float kBladeWidth = 0.55f;
constexpr float kBoltShown = 0.26f;    // seconds
constexpr float kStray = 1.15f;        // seconds between two strokes of lightning at one she cannot reach
constexpr float kStrayRaging = 3.4f;
constexpr int kStormRounds = 2;
constexpr float kChamberWidth = 17.0f; // lightning strikes this far to either side of her
constexpr float kSoundUp = 9.0f;       // how high her voice is
const nu::Vec3 kUp{0.0f, 1.0f, 0.0f};
const nu::Vec3 kWarning{1.0f, 0.10f, 0.14f};
const nu::Vec3 kStorm{0.72f, 0.60f, 1.0f};

float unitRandom(std::mt19937& rng) {
    return std::uniform_real_distribution<float>{0.0f, 1.0f}(rng);
}

/// Something quick and repeatable between 0 and 1.
float hash(float n) {
    const float s = std::sin(n * 127.1f) * 43758.547f;
    return s - std::floor(s);
}

} // namespace

Enemy GameApp::restingVelmora() const {
    const EnemyArchetype& arch = archetype(EnemyType::Velmora);
    Enemy her{};
    her.type = EnemyType::Velmora;
    her.position = her.spawnPosition = her.roamTarget = comb_.queen();
    her.maxHp = her.hp = arch.maxHp;
    her.aggroRadius = arch.aggroRadius;
    her.attackCooldown = arch.firstAttackDelay;
    for (size_t k = 0; k < kQueenEyes; ++k) {
        her.queen.eyeHp[k] = bigEye(k) ? tuning_.velmora.eyeHp : tuning_.velmora.smallEyeHp;
    }
    her.queen.sinceStorm = 0.5f * tuning_.velmora.stormEvery;
    her.queen.sinceDrain = 0.5f * tuning_.velmora.drainEvery;
    return her;
}

void GameApp::spawnVelmora() {
    const Enemy& her = enemies_.emplace_back(restingVelmora());
    // What she stands on and in: he does not run through it. Shots meet her as she is posed.
    const auto solid = [&](nu::PhysicsBodyId id) {
        physics().setUserData(id, surfaceUserData(Surface::Bone, BodyUse::Movement));
        queenBodies_.push_back(id);
    };
    solid(physics().addBox({9.0f, 4.0f, 6.0f}, her.position + nu::Vec3{0.0f, 4.0f, 3.0f}, true));
    for (const float side : {1.0f, -1.0f}) {
        solid(physics().addCylinder(3.0f, 1.0f, her.position + nu::Vec3{side * 6.2f, 3.0f, 9.6f}));
    }
}

void GameApp::clearVelmora() {
    for (nu::PhysicsBodyId& id : queenBodies_) {
        physics().removeBody(id);
    }
    queenBodies_.clear();
    bolts_.clear();
    queenWind_ = nu::Vec3{0.0f};
    strayBolt_ = 0.0f;
    struckEye_ = -1;
}

const Enemy* GameApp::velmora() const {
    const auto it = std::find_if(enemies_.begin(), enemies_.end(), [](const Enemy& e) { return e.type == EnemyType::Velmora; });
    return it == enemies_.end() || it->deathTime < 0.0f ? nullptr : &*it;
}

// ---- What hurts her ----------------------------------------------------------------------------

std::optional<GameApp::QueenHit> GameApp::shotAtVelmora(const Enemy& her, const nu::Vec3& from, const nu::Vec3& dir, float radius) const {
    const QueenBody body = enemyAnim_.queenBody(static_cast<size_t>(&her - enemies_.data()));
    std::optional<QueenHit> best;
    for (const QueenBody::Part& p : body.parts) {
        if (const auto t = rayHitsRod(from, dir, p.a, p.b, p.radius + radius); t && (!best || *t < best->t)) {
            best = QueenHit{*t, -1};
        }
    }
    for (size_t k = 0; k < kQueenEyes; ++k) { // they lie in her shell: whatever comes this ripe is meant for them
        if (her.queen.eyeOut[k] >= 0.0f) {
            continue;
        }
        constexpr float kProud = 0.9f;
        if (const auto t = rayHitsRod(from, dir, body.eyes[k], body.eyes[k], kQueenEyeReach[k] + radius); t && (!best || *t < best->t + (best->eye < 0 ? kProud : 0.0f))) {
            best = QueenHit{*t, static_cast<int>(k)};
        }
    }
    return best;
}

float GameApp::hurtVelmora(Enemy& her, float amount, nu::Vec3& at) {
    QueenState& q = her.queen;
    const VelmoraTuning& t = tuning_.velmora;
    if (!encounter_.comb.open) { // through what still blocks the way: she does not feel it
        struckEye_ = -1;
        return 0.0f;
    }
    if (flatDistance(at, her.position) < 1.0f) { // not a shot: it washed against her
        const nu::Vec3 him = character().position();
        const float x = std::clamp(him.x - her.position.x, -6.0f, 6.0f);
        at = her.position + nu::Vec3{x, 2.6f, 9.0f};
    }
    const int eye = std::exchange(struckEye_, -1);
    if (eye < 0 || q.eyeOut[static_cast<size_t>(eye)] >= 0.0f) {
        return amount * (q.open() ? t.openDamage : t.bodyDamage);
    }
    float& left = q.eyeHp[static_cast<size_t>(eye)];
    left -= amount;
    if (left <= 0.0f) {
        burstEye(her, static_cast<size_t>(eye), at);
    }
    return amount * t.eyeDamage;
}

void GameApp::burstEye(Enemy& her, size_t eye, const nu::Vec3& at) {
    QueenState& q = her.queen;
    q.eyeOut[eye] = 0.0f;
    const float size = bigEye(eye) ? 1.0f : 0.6f;
    hiveFx_.spray(at, glm::normalize(nu::Vec3{0.0f, 0.35f, 1.0f}), 7.0f, static_cast<int>(26.0f * size), 0.7f, 0.12f * size);
    bile_.splash(at, {0.0f, 0.0f, 1.0f}, size, false);
    sounds_.playAt(Sfx::NestBurst, at, size);
    sounds_.playAt(Sfx::SwarmerDeath, at);
    cameraFeel_.shake(tuning_.feel.shakeSlam * 0.5f * size);
    triggerHitFeel(true);
    NU_GAME_INFO("Velmora loses the eye {}: {} left (HP {:.0f})", kQueenEyeNames[eye], q.eyes(), her.hp);
    if (q.move == QueenMove::Die || !q.awake()) {
        return;
    }
    if (q.blind()) {
        showBanner("SHE IS BLIND", "Nothing guards her any more", 3.2f);
        beginQueenMove(her, QueenMove::Panic);
    } else if (eye < 2) {
        beginQueenMove(her, QueenMove::Stagger);
    } else if (q.move != QueenMove::Stagger && q.move != QueenMove::Panic && !(isBlow(q.move) && q.part == QueenPart::Middle)) {
        q.left = kQueenEyeNames[eye].ends_with("_l");
        beginQueenMove(her, QueenMove::Flinch);
    }
}

// ---- What she does -----------------------------------------------------------------------------

void GameApp::beginQueenMove(Enemy& her, QueenMove move) {
    QueenState& q = her.queen;
    if (isBlow(q.move) || q.move == QueenMove::Storm || q.move == QueenMove::Drain) {
        q.last = q.move;
    }
    if (q.move == QueenMove::Storm) {
        q.sinceStorm = 0.0f;
    } else if (q.move == QueenMove::Drain) {
        q.sinceDrain = 0.0f;
    } else if (q.move == QueenMove::Panic) {
        q.sincePanic = 0.0f;
    }
    q.move = move;
    q.part = QueenPart::First;
    q.time = 0.0f;
    q.struck = false;
    q.rounds = move == QueenMove::Storm ? kStormRounds : move == QueenMove::Drain ? std::clamp((soulsLeft() + 1) / 2, 1, 3) : 1;
    if (move == QueenMove::Idle) {
        q.rest = archetype(her).attackInterval / (q.raging ? tuning_.velmora.ragePace : 1.0f);
    }
    if (aiDebug_ && move != QueenMove::Idle) {
        NU_GAME_INFO("Velmora: {} (HP {:.0f}, {} eyes)", queenClip(move, QueenPart::First, q.left).name, her.hp, q.eyes());
    }
}

int GameApp::soulsLeft() const {
    int souls = 0;
    const int place = velmoraPlace();
    for (size_t i = 0; i < arenaMap_.objects.size(); ++i) {
        const MapObject& o = arenaMap_.objects[i];
        souls += o.kind == MapObjectKind::Husk && !breakables_[i].broken && placeAt(arenaMap_, o.position) == place ? 1 : 0;
    }
    return souls;
}

int GameApp::velmoraPlace() const {
    return placeAt(arenaMap_, comb_.queen() + nu::Vec3{0.0f, 0.0f, 12.0f});
}

void GameApp::drinkSoul(Enemy& her) {
    const int place = velmoraPlace();
    int best = -1;
    float nearest = 1.0e6f;
    for (size_t i = 0; i < arenaMap_.objects.size(); ++i) {
        const MapObject& o = arenaMap_.objects[i];
        if (o.kind == MapObjectKind::Husk && !breakables_[i].broken && placeAt(arenaMap_, o.position) == place && flatDistance(o.position, her.position) < nearest) {
            nearest = flatDistance(o.position, her.position);
            best = static_cast<int>(i);
        }
    }
    sounds_.playAt(Sfx::InkPull, her.position + nu::Vec3{0.0f, 5.0f, 8.0f});
    if (best < 0) {
        return;
    }
    strikeProp(static_cast<size_t>(best), 99, kUp, false);
    her.hp = std::min(her.maxHp, her.hp + tuning_.velmora.soulHeal * her.maxHp);
    NU_GAME_INFO("Velmora empties a soul (HP {:.0f}, {} left)", her.hp, soulsLeft());
}

void GameApp::chooseQueenMove(Enemy& her) {
    QueenState& q = her.queen;
    const VelmoraTuning& t = tuning_.velmora;
    const nu::Vec3 him = quarry(her) - nu::Vec3{0.0f, kPlayerFootOffset, 0.0f} - her.position;
    if (!q.raging && her.hp <= t.rageShare * her.maxHp) {
        q.raging = true;
        beginQueenMove(her, QueenMove::Roar);
        return;
    }
    QueenSense sense;
    sense.him = {him.x, him.z};
    sense.hp = her.hp / her.maxHp;
    sense.souls = soulsLeft();
    sense.scythes = scytheReaches(QueenMove::Slam, him) || scytheReaches(QueenMove::Pierce, him);
    QueenMove move = nextQueenMove(q, sense, t, unitRandom(rng_));
    if (isAimed(move) && move != QueenMove::Sweep && !scytheReaches(move, him)) {
        move = move == QueenMove::Pierce ? QueenMove::Slam : QueenMove::Pierce;
    }
    if (devQueenMove_ >= 0) {
        move = static_cast<QueenMove>(std::exchange(devQueenMove_, -1));
    }
    if (move == QueenMove::Idle) {
        q.rest = 0.3f;
        return;
    }
    q.left = queenSide(move, sense.him, unitRandom(rng_));
    if (isAimed(move) && move != QueenMove::Sweep && move != QueenMove::Crush) { // the arm that gets nearer to him
        const auto off = [&](bool left) { return flatDistance(enemyAnim_.queenLands(move, left, him), him); };
        q.left = off(q.left) > off(!q.left) + 0.5f ? !q.left : q.left;
    }
    beginQueenMove(her, move);
}

bool GameApp::scytheReaches(QueenMove move, const nu::Vec3& at) const {
    return flatDistance(enemyAnim_.queenLands(move, true, at), at) < kReachSlack || flatDistance(enemyAnim_.queenLands(move, false, at), at) < kReachSlack;
}

/// Where her scythes will come down: with him until she is committed.
void GameApp::markHim(Enemy& her) {
    QueenState& q = her.queen;
    const nu::Vec3 v = fooled(her) ? nu::Vec3{0.0f} : character().velocity();
    nu::Vec3 want = quarry(her) - nu::Vec3{0.0f, kPlayerFootOffset, 0.0f} + nu::Vec3{v.x, 0.0f, v.z} * kLeadHim - her.position;
    if (q.move == QueenMove::Sweep) { // the point goes by behind him, the blade through him
        const nu::Vec3 off = flatDir({q.left ? 2.6f : -2.6f, 0.0f, 7.5f}, want);
        want += off * 1.3f + nu::Vec3{0.0f, 0.8f, 0.0f};
        q.mark[q.left ? 0 : 1] = her.position + want;
        return;
    }
    want.y = -0.45f; // the point goes in
    if (q.move == QueenMove::Crush) {
        q.mark[0] = her.position + enemyAnim_.queenLands(q.move, true, want + nu::Vec3{1.6f, 0.0f, 0.0f});
        q.mark[1] = her.position + enemyAnim_.queenLands(q.move, false, want - nu::Vec3{1.6f, 0.0f, 0.0f});
        return;
    }
    q.mark[q.left ? 0 : 1] = her.position + enemyAnim_.queenLands(q.move, q.left, want);
}

void GameApp::queenHits(Enemy& her, float damage, const nu::Vec3& from, float shove) {
    her.queen.struck = true;
    const nu::Vec3 him = character().position();
    const bool guarded = barrierActive();
    hitPlayer(damage, him, static_cast<int>(&her - enemies_.data()));
    if (shove > 0.0f && !guarded && canBeThrown() && isSimulating() && run_.hp > 0.0f) {
        knockPlayerDown(openWay(flatDir(from, him), shove), shove);
    }
}

/// A blow comes down at `at`; whoever is within `radius` of it is struck.
void GameApp::queenStrikes(Enemy& her, const nu::Vec3& at, float radius, float damage) {
    const nu::Vec3 ground = groundUnder(at + kUp);
    const nu::Vec3 him = character().position();
    const float felt = std::clamp(1.4f - flatDistance(ground, him) / 22.0f, 0.2f, 1.0f);
    impactFx_.slam(ground - flatDir(her.position, ground) * 1.6f, ground, 0.5f * radius, terrain_);
    for (int i = 0; i < 6; ++i) {
        const float a = 1.0472f * static_cast<float>(i);
        motes_.puffAsh(ground + nu::Vec3{std::cos(a), 0.05f, std::sin(a)} * (0.6f * radius), tuning_.feel.footfallAsh);
    }
    sounds_.playAt(Sfx::BruteSlam, ground);
    cameraFeel_.shake(tuning_.feel.shakeSlam * 1.4f * felt);
    if (!her.queen.struck && flatDistance(ground, him) <= radius + 0.5f * kPlayerCapsuleRadius) {
        queenHits(her, damage, her.position, 0.0f);
    }
    strikePropsAround(ground, 0.7f * radius, kReachHeight, tuning_.breakables.blastHits);
}

void GameApp::updateQueenBlow(Enemy& her, float before) {
    QueenState& q = her.queen;
    const VelmoraTuning& t = tuning_.velmora;
    const EnemyArchetype& arch = archetype(her);
    const QueenClip clip = queenClip(q.move, q.part, q.left);
    her.windingUp = q.part == QueenPart::First;
    her.windupTimer = her.windingUp ? clip.seconds - q.time : 0.0f;
    if (q.part == QueenPart::First) {
        if (before <= 0.0f) {
            sounds_.playAt(Sfx::BruteWindup, her.position + kUp * kSoundUp);
        }
        if (isAimed(q.move) && q.time <= kQueenLock * clip.seconds) {
            markHim(her);
        }
        return;
    }
    if (q.part != QueenPart::Middle) {
        if (before <= 0.0f && aiDebug_ && isAimed(q.move) && q.move != QueenMove::Sweep) {
            const size_t arm = q.left ? 0 : 1;
            NU_GAME_INFO("The point of her scythe is {:.2f} m off its mark", glm::length(enemyAnim_.queenBody(static_cast<size_t>(&her - enemies_.data())).scythes[arm][1] - q.mark[arm]));
        }
        return;
    }
    if (before <= 0.0f) {
        sounds_.playAt(Sfx::BruteSwing, her.position + nu::Vec3{0.0f, 6.0f, 8.0f});
    }
    const nu::Vec3 him = character().position();
    if (q.move == QueenMove::Sweep) {
        const auto blade = enemyAnim_.queenBody(static_cast<size_t>(&her - enemies_.data())).scythes[q.left ? 0 : 1];
        if (q.time > clip.hit && !q.struck) {
            const nu::Vec3 feet = him - nu::Vec3{0.0f, kPlayerFootOffset, 0.0f};
            for (int i = 1; i <= 3; ++i) { // its point does 60 m/s
                const float k = static_cast<float>(i) / 3.0f;
                if (rodGap(feet, feet + kUp * 2.2f, glm::mix(queenBlade_[0], blade[0], k), glm::mix(queenBlade_[1], blade[1], k)) < kBladeWidth + kPlayerCapsuleRadius) {
                    queenHits(her, t.sweepDamage, glm::mix(queenBlade_[1], blade[1], k) - (blade[1] - queenBlade_[1]), t.sweepShove);
                    break;
                }
            }
        }
        queenBlade_ = blade;
        return;
    }
    if (q.time < clip.seconds) {
        return;
    }
    const nu::Vec3 mark = q.mark[q.left ? 0 : 1];
    switch (q.move) {
    case QueenMove::Slam: queenStrikes(her, mark, t.blowRadius, arch.attackDamage); break;
    case QueenMove::Crush:
        queenStrikes(her, q.mark[0], t.crushRadius, t.crushDamage);
        queenStrikes(her, q.mark[1], t.crushRadius, t.crushDamage);
        break;
    case QueenMove::Pierce: {
        const nu::Vec3 along = flatDir(her.position + nu::Vec3{q.left ? 2.3f : -2.3f, 0.0f, 8.0f}, mark);
        queenStrikes(her, mark, kPierceWidth + 0.4f, t.pierceDamage);
        const float back = std::clamp(glm::dot(mark - him, along), 0.0f, kPierceLength);
        if (!q.struck && flatDistance(mark - along * back, him) < kPierceWidth + 0.5f * kPlayerCapsuleRadius) {
            queenHits(her, t.pierceDamage, her.position, 0.0f);
        }
        break;
    }
    case QueenMove::Stomp: queenStrikes(her, her.position + nu::Vec3{q.left ? kQueenStomp.x : -kQueenStomp.x, 0.0f, kQueenStomp.y}, kQueenNear, t.stompDamage); break;
    case QueenMove::Snap: queenStrikes(her, her.position + nu::Vec3{kQueenSnap.x, 0.0f, kQueenSnap.y}, kQueenNear, t.snapDamage); break;
    default: break;
    }
    if (aiDebug_) {
        NU_GAME_INFO("Velmora's {} lands{}", clip.name, q.struck ? " on him" : "");
    }
}

void GameApp::callBolt(const nu::Vec3& at) {
    if (bolts_.size() < 24 && arena_.island.walkable({at.x, at.z}, 0.0f, true)) {
        bolts_.push_back({{at.x, terrain_.surfaceHeight(at), at.z}, 0.0f, tuning_.velmora.boltDelay, unitRandom(rng_) * 100.0f});
    }
}

void GameApp::updateBolts(float dt) {
    if (cursePlay_.halt > 0.0f) {
        return;
    }
    for (QueenBolt& b : bolts_) {
        const float before = b.time;
        b.time += dt;
        if (before >= b.delay || b.time < b.delay) {
            continue;
        }
        const nu::Vec3 him = character().position();
        const float off = flatDistance(b.at, him);
        sounds_.playAt(Sfx::BarrierNova, b.at, 0.8f);
        sounds_.playAt(Sfx::ImpactStone, b.at);
        motes_.puffAsh(b.at + kUp * 0.1f, 6);
        cameraFeel_.shake(tuning_.feel.shakeSlam * 0.7f * std::clamp(1.2f - off / 12.0f, 0.0f, 1.0f));
        if (off <= tuning_.velmora.boltRadius) {
            hitPlayer(tuning_.velmora.boltDamage, him, -1);
        }
    }
    std::erase_if(bolts_, [](const QueenBolt& b) { return b.time > b.delay + kBoltShown; });
}

void GameApp::updateVelmora(Enemy& her, float dt) {
    QueenState& q = her.queen;
    const VelmoraTuning& t = tuning_.velmora;
    const nu::Vec3 him = character().position();
    const float out = him.z - her.position.z;
    queenWind_ = nu::Vec3{0.0f};
    for (float& eye : q.eyeOut) {
        eye += eye >= 0.0f ? dt : 0.0f;
    }
    const float before = q.time;
    const auto crossed = [&](float at) { return before < at && q.time >= at; };

    if (!her.alive) {
        if (q.move != QueenMove::Die) {
            q.move = QueenMove::Die;
            q.time = 0.0f;
            bolts_.clear();
            comb_.flash();
        }
        q.time = her.deathTime = her.deathTime + dt;
        if (crossed(0.45f)) {
            sounds_.playAt(Sfx::BruteDeath, her.position + kUp * kSoundUp);
        }
        if (crossed(kQueenFalls)) {
            const nu::Vec3 at = her.position + nu::Vec3{0.0f, 0.0f, 11.0f};
            impactFx_.slam(her.position + nu::Vec3{0.0f, 0.0f, 8.0f}, at, 3.0f, terrain_);
            sounds_.playAt(Sfx::BruteSlam, at);
            sounds_.playAt(Sfx::SludgeSlam, at);
            cameraFeel_.shake(tuning_.feel.shakeSlam * 2.5f);
        }
        if (crossed(kQueenGone)) {
            comb_.setStill(true);
            comb_.setSeal(false);
            sounds_.play(Sfx::GateOpen);
            showBanner("THE STORM IS GONE", "Look down where it stood", 5.0f);
            NU_GAME_INFO("The storm dies down: the drop is open");
        }
        return;
    }

    updateBolts(dt);
    q.look += ((quarry(her)) - q.look) * std::min(1.0f, 6.0f * dt);
    if (q.move != QueenMove::Sleep && !comb_.sealed() && out < kInRoom && std::abs(him.x - her.position.x) < 21.0f && out > 0.0f) {
        comb_.setSeal(true); // nobody leaves her
        sounds_.playAt(Sfx::NestWake, comb_.sealAt());
        NU_GAME_INFO("The way out grows shut behind him");
    }
    if (q.awake() && flatDistance(her.position, him) > kForgets) { // he woke her and went away
        her = restingVelmora();
        comb_.setSeal(false);
        bolts_.clear();
        NU_GAME_INFO("Velmora sleeps again");
        return;
    }
    if (q.move == QueenMove::Sleep && screen_ == AppScreen::Playing && encounter_.comb.open && (her.hp < her.maxHp || (out > 0.0f && flatDistance(her.position, him) < her.aggroRadius))) {
        beginQueenMove(her, QueenMove::Wake);
        her.aggroed = true;
        her.ai = EnemyAiState::Chase;
        sounds_.playAt(Sfx::NestWake, her.position + kUp * kSoundUp);
        NU_GAME_INFO("Velmora wakes");
        return;
    }
    if (q.awake()) {
        q.sinceStorm += dt;
        q.sinceDrain += dt;
        q.sincePanic += dt;
    }

    const QueenClip clip = queenClip(q.move, q.part, q.left);
    q.time += dt * (q.raging && isBlow(q.move) && q.part != QueenPart::Middle ? t.ragePace : 1.0f);
    her.windingUp = false;
    if (isBlow(q.move)) {
        updateQueenBlow(her, before);
    }
    const auto screams = [&](float at) {
        if (crossed(at)) {
            sounds_.playAt(Sfx::BruteDeath, her.position + kUp * kSoundUp);
            sounds_.playAt(Sfx::WaveStir, her.position + kUp * kSoundUp);
            cameraFeel_.shake(tuning_.feel.shakeSlam * 1.6f);
            comb_.flash();
        }
    };
    if (q.move == QueenMove::Wake) {
        screams(kQueenWakeRoar);
    } else if (q.move == QueenMove::Roar) {
        screams(kQueenRoarFrom);
    } else if (q.move == QueenMove::Storm && q.part == QueenPart::First) {
        screams(1.0f);
    } else if (q.move == QueenMove::Panic && q.part == QueenPart::First) {
        screams(0.5f);
    } else if (q.move == QueenMove::Storm && q.part == QueenPart::Middle) {
        queenWind_ = flatDir(him, her.position + nu::Vec3{0.0f, 0.0f, 8.0f}) * t.wind;
    } else if (q.move == QueenMove::Drain && q.part == QueenPart::Middle) {
        for (const float gulp : kQueenGulps) {
            if (crossed(gulp)) {
                drinkSoul(her);
            }
        }
    }

    // Lightning: all over the room while she rides the storm; else for those who hide from her, or once she rages.
    strayBolt_ -= dt;
    const bool hunting = screen_ == AppScreen::Playing && q.awake();
    if (hunting && strayBolt_ <= 0.0f) {
        const nu::Vec3 v = character().velocity();
        const nu::Vec3 ahead = him + nu::Vec3{v.x, 0.0f, v.z} * (0.75f * t.boltDelay * unitRandom(rng_));
        const nu::Vec3 local = him - nu::Vec3{0.0f, kPlayerFootOffset, 0.0f} - her.position;
        if (q.move == QueenMove::Storm && q.part == QueenPart::Middle) {
            strayBolt_ = t.boltEvery;
            callBolt(ahead);
            callBolt(her.position + nu::Vec3{(2.0f * unitRandom(rng_) - 1.0f) * kChamberWidth, 0.0f, 9.0f + 16.0f * unitRandom(rng_)});
        } else if (!scytheReaches(QueenMove::Slam, local) && !scytheReaches(QueenMove::Pierce, local)) {
            strayBolt_ = kStray;
            callBolt(ahead);
        } else if (q.raging) {
            strayBolt_ = kStrayRaging;
            callBolt(ahead);
        } else {
            strayBolt_ = 0.3f; // looks again
        }
    }

    if (q.move == QueenMove::Idle) {
        q.time = std::fmod(q.time, clip.seconds);
        q.rest -= dt;
        if (q.rest <= 0.0f && hunting) {
            chooseQueenMove(her);
        }
        return;
    }
    if (isBlow(q.move) && q.part == QueenPart::Last && q.time >= (1.0f - kBetween) * clip.seconds) {
        beginQueenMove(her, QueenMove::Idle);
        return;
    }
    if (q.time < clip.seconds) {
        return;
    }
    q.time -= clip.seconds;
    if (q.move == QueenMove::Sleep) {
        return;
    }
    const bool parts = isBlow(q.move) || hasLoop(q.move);
    if (parts && q.part == QueenPart::Middle && hasLoop(q.move) && --q.rounds > 0) {
        return;
    }
    if (parts && q.part != QueenPart::Last) {
        q.part = q.part == QueenPart::First ? QueenPart::Middle : QueenPart::Last;
        if (q.move == QueenMove::Sweep && q.part == QueenPart::Middle) {
            queenBlade_ = enemyAnim_.queenBody(static_cast<size_t>(&her - enemies_.data())).scythes[q.left ? 0 : 1];
        }
        q.time = 0.0f;
        return;
    }
    beginQueenMove(her, QueenMove::Idle);
}

// ---- What is seen of it ------------------------------------------------------------------------

void GameApp::drawVelmora(nu::RenderScene& scene, const SpriteView& sprites) {
    const Enemy* her = velmora();
    if (her == nullptr || !comb_.shows(her->position, camera().position())) {
        return;
    }
    const QueenState& q = her->queen;
    const float time = scene.time;
    // Pale light from above, so that she is seen before she is felt.
    const float awake = q.move == QueenMove::Sleep ? 0.45f : her->alive ? 1.0f : std::max(0.35f, 1.0f - her->deathTime / 7.0f);
    scene.pointLights.push_back({her->position + nu::Vec3{0.0f, 17.0f, 15.0f}, 27.0f, {0.86f, 0.74f, 0.72f}, 34.0f * awake});
    scene.pointLights.push_back({her->position + nu::Vec3{0.0f, 4.5f, 16.0f}, 16.0f, {0.62f, 0.44f, 0.56f}, 7.0f * awake});

    if (her->alive && isBlow(q.move) && q.part != QueenPart::Last) {
        const QueenClip clip = queenClip(q.move, q.part, q.left);
        const float ripe = q.part == QueenPart::Middle ? 1.0f : q.time / clip.seconds;
        const float beat = ripe < kQueenLock ? 0.8f + 0.2f * std::sin(time * 14.0f) : 1.5f; // it holds still, and so does the mark
        const float power = (0.12f + 0.55f * ripe) * beat;
        const auto pool = [&](nu::Vec3 at, float radius, float k) {
            at.y = terrain_.surfaceHeight(at) + 0.07f;
            appendPool(sprites, at, 2.7f * radius, kWarning * (power * k), scene.draws);
            appendPool(sprites, at, 1.2f * radius, kWarning * (0.8f * power * k), scene.draws);
        };
        const VelmoraTuning& t = tuning_.velmora;
        const nu::Vec3 mark = q.mark[q.left ? 0 : 1];
        switch (q.move) {
        case QueenMove::Slam: pool(mark, t.blowRadius, 1.0f); break;
        case QueenMove::Crush:
            pool(q.mark[0], t.crushRadius, 0.8f);
            pool(q.mark[1], t.crushRadius, 0.8f);
            break;
        case QueenMove::Pierce: {
            const nu::Vec3 along = flatDir(her->position + nu::Vec3{q.left ? 2.3f : -2.3f, 0.0f, 8.0f}, mark);
            for (int i = 0; i < 6; ++i) {
                pool(mark - along * (kPierceLength * static_cast<float>(i) / 5.0f), kPierceWidth, 0.7f);
            }
            break;
        }
        case QueenMove::Sweep:
            for (int i = 0; i < 14; ++i) {
                pool(her->position + enemyAnim_.queenSweep(q.left, mark - her->position, static_cast<float>(i) / 13.0f), 1.3f, 0.6f);
            }
            break;
        case QueenMove::Stomp: pool(her->position + nu::Vec3{q.left ? kQueenStomp.x : -kQueenStomp.x, 0.0f, kQueenStomp.y}, kQueenNear, 1.0f); break;
        case QueenMove::Snap: pool(her->position + nu::Vec3{kQueenSnap.x, 0.0f, kQueenSnap.y}, kQueenNear, 1.0f); break;
        default: break;
        }
    }

    if (her->alive && q.move == QueenMove::Drain && q.part != QueenPart::Last) { // what is left of them goes over to her
        const nu::Vec3 mouth = enemyAnim_.queenBody(static_cast<size_t>(her - enemies_.data())).mouth;
        const int place = velmoraPlace();
        for (size_t i = 0; i < arenaMap_.objects.size(); ++i) {
            const MapObject& o = arenaMap_.objects[i];
            if (o.kind != MapObjectKind::Husk || breakables_[i].broken || placeAt(arenaMap_, o.position) != place) {
                continue;
            }
            for (int k = 0; k < 16; ++k) {
                const float s = std::fmod(time * 0.55f + static_cast<float>(k) / 16.0f, 1.0f);
                const nu::Vec3 at = glm::mix(o.position + kUp * 1.0f, mouth, s) + kUp * (3.0f * s * (1.0f - s)) +
                                    nu::Vec3{std::sin(time * 3.0f + static_cast<float>(k) * 2.1f), 0.0f, std::cos(time * 2.6f + static_cast<float>(k))} * (0.35f * (1.0f - s));
                appendGlow(sprites, at, 0.20f - 0.08f * s, nu::Vec3{0.62f, 0.72f, 0.80f} * (0.8f * std::sin(3.1416f * s)), scene.draws);
            }
        }
    }

    for (const QueenBolt& b : bolts_) {
        const nu::Vec3 at = b.at + kUp * 0.08f;
        const float radius = tuning_.velmora.boltRadius;
        if (b.time < b.delay) {
            const float k = b.time / b.delay;
            appendPool(sprites, at, 2.8f * radius, kStorm * (0.10f + 0.5f * k * k), scene.draws);
            appendPool(sprites, at, 2.8f * radius * (1.0f - 0.8f * k), kStorm * (0.7f * k), scene.draws);
            continue;
        }
        const float left = 1.0f - (b.time - b.delay) / kBoltShown;
        const float power = left * (0.65f + 0.35f * std::sin(b.time * 190.0f));
        nu::Vec3 last = b.at + nu::Vec3{4.0f * hash(b.seed) - 2.0f, 24.0f, 4.0f * hash(b.seed + 1.0f) - 2.0f};
        const nu::Vec3 top = last;
        constexpr int kSteps = 12;
        for (int i = 1; i <= kSteps; ++i) {
            const float k = static_cast<float>(i) / kSteps;
            nu::Vec3 p = glm::mix(top, b.at, k);
            if (i < kSteps) {
                p += nu::Vec3{hash(b.seed + 3.1f * static_cast<float>(i)) - 0.5f, 0.0f, hash(b.seed + 7.7f * static_cast<float>(i)) - 0.5f} * 1.9f;
            }
            const nu::Vec3 way = p - last;
            for (const auto& [wide, bright] : {std::pair{0.22f, 15.0f}, std::pair{1.3f, 1.2f}}) {
                nu::DrawItem d = sprites.along((p + last) * 0.5f, way, wide, glm::length(way) * 1.5f);
                d.material.baseColor = {0.0f, 0.0f, 0.0f, 1.0f};
                d.material.emissive = {kStorm * (bright * power), 1.0f};
                d.material.mapFlags = nu::kMapSoftSprite;
                d.blend = nu::BlendMode::Additive;
                scene.draws.push_back(d);
            }
            last = p;
        }
        appendPool(sprites, at, 3.4f * radius, kStorm * (2.2f * power), scene.draws);
        if (scene.pointLights.size() < nu::kMaxPointLights) {
            scene.pointLights.push_back({b.at + kUp * 2.0f, 17.0f, kStorm, 60.0f * power});
        }
    }
}

} // namespace nine
