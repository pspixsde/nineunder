// Vestiges in play: where they lie, F, the keys of the two active ones, and what each of them does in a fight.
// What they are: LORE.md -> Items and artifacts. The rules of taking, fusing and burning: vestiges.hpp.
#include "game_app.hpp"

#include "game_constants.hpp"
#include "game_math.hpp"
#include "nu/core/log.hpp"
#include "nu/core/paths.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace nine {
namespace {

constexpr float kFall = 0.55f;          ///< Seconds a stone takes to the ground.
constexpr float kShownFrom = 45.0f;     ///< Metres: from here it is decided what lies in a bowl.
constexpr float kLevel = 1.9f;          ///< Metres up or down that F still reaches.
constexpr float kApart = 1.5f;          ///< Between two stones on the ground.
constexpr float kScalesFoot = 2.65f;    ///< Radius of the great scales' steps.
constexpr float kLinkDelay = 0.05f;
constexpr float kBreathDelay = 0.16f;   ///< So that one burst is seen to set off the next.
constexpr float kNoteSeconds = 3.2f;
constexpr float kInkHolds = 0.3f;       ///< Of the footing's 0..1: he stands in it.

[[nodiscard]] nu::Vec3 rankLight(int rank) {
    return rank >= 3 ? nu::Vec3{1.0f, 0.12f, 0.08f} : rank == 2 ? nu::Vec3{0.32f, 0.72f, 1.0f} : nu::Vec3{0.72f, 0.70f, 0.66f};
}

[[nodiscard]] size_t flashIndex(VestigeSlot slot) {
    return static_cast<size_t>(slot.active ? slot.index : kActiveVestiges + slot.index);
}

} // namespace

// --- Data ------------------------------------------------------------------------------------------

std::filesystem::path GameApp::vestigePath() const {
#if defined(NU_GAME_EDIT_SOURCE_ASSETS) && NU_GAME_EDIT_SOURCE_ASSETS
    const std::filesystem::path source = std::filesystem::path(NU_GAME_ASSET_SOURCE_DIR) / "data" / "vestiges.json";
    if (std::filesystem::exists(source)) {
        return source;
    }
#endif
    return nu::Paths::resolveData("data/vestiges.json");
}

void GameApp::loadVestigeFile(bool reload) {
    const auto path = vestigePath();
    std::vector<std::string> warnings;
    std::string error;
    if (!loadVestiges(path, vestigeBook_, warnings, error)) {
        NU_LOG_WARN("Vestiges not loaded ({}); keeping the {} ones", error, reload ? "previous" : "nameless");
        return;
    }
    for (const std::string& w : warnings) {
        NU_LOG_WARN("vestiges.json: {}", w);
    }
    NU_GAME_INFO("Vestiges {} from {}", reload ? "reloaded" : "loaded", path.string());
}

void GameApp::resetVestiges() {
    vestigePlay_ = VestigePlay{};
    if (const auto seed = argValue("--itemseed")) {
        vestigeRng_.seed(static_cast<uint32_t>(std::strtoul(seed->c_str(), nullptr, 10)));
    }
    if (!testEnemy_ && arenaMap_.arena == 1) {
        for (const VestigeSite& site : vestigeBook_.sites) {
            VestigeDrop drop;
            drop.ground = {site.at.x, terrain_.surfaceHeight(site.at), site.at.y};
            drop.from = drop.ground;
            drop.age = kFall;
            drop.seed = site.at.x * 0.37f;
            drop.id = vestigePlay_.nextId++;
            drop.bowl = true;
            drop.want = site.slot == "active" ? VestigeWant::Active : site.slot == "passive" ? VestigeWant::Passive : VestigeWant::Any;
            vestigePlay_.drops.push_back(std::move(drop));
        }
    }
    devVestiges();
}

void GameApp::devVestiges() {
    const auto items = argValue("--items");
    if (!items) {
        return;
    }
    size_t at = 0;
    while (at < items->size()) {
        const size_t comma = std::min(items->find(',', at), items->size());
        const std::string item = items->substr(at, comma - at);
        at = comma + 1;
        const size_t colon = std::min(item.find(':'), item.size());
        const HeldVestige stone{item.substr(0, colon), colon < item.size() ? std::clamp(std::atoi(item.c_str() + colon + 1), 1, kVestigeRanks) : 1, 0.0f};
        if (!vestigeFromId(stone.id) || vestigeDeal(stone, run_, tuning_).offer != VestigeOffer::Take) {
            NU_LOG_WARN("--items: \"{}\" is no vestige, or there is no room for it", item);
            continue;
        }
        takeVestige(stone, run_, tuning_);
    }
}

// --- What lies about -------------------------------------------------------------------------------

void GameApp::dropVestige(HeldVestige stone, const nu::Vec3& from, const nu::Vec3& toward) {
    // Where he can walk, on his level if there is such a place, and not on top of another one.
    const auto open = [&](nu::Vec2 p) {
        return std::none_of(vestigePlay_.drops.begin(), vestigePlay_.drops.end(), [&](const VestigeDrop& d) {
            return !d.taken && glm::length(nu::Vec2{d.ground.x, d.ground.z} - p) < kApart;
        });
    };
    const nu::Vec2 middle{toward.x, toward.z};
    nu::Vec2 best = nav_.valid() ? nearestWalkable(nav_, middle, 5.0f).value_or(middle) : middle;
    for (int i = 1; i < 16 && !open(best); ++i) {
        const float a = 2.4f * static_cast<float>(i);
        const nu::Vec2 p = middle + nu::Vec2{std::cos(a), std::sin(a)} * (0.9f + 0.22f * static_cast<float>(i));
        const nu::Vec2 next = nav_.valid() ? nearestWalkable(nav_, p, 0.8f).value_or(best) : p;
        if (std::abs(terrain_.surfaceHeight(next) - toward.y) < 1.2f) {
            best = next;
        }
    }
    VestigeDrop drop;
    drop.stone = std::move(stone);
    drop.ground = {best.x, terrain_.surfaceHeight(best), best.y};
    drop.from = from;
    drop.seed = 1.7f * static_cast<float>(vestigePlay_.nextId);
    drop.id = vestigePlay_.nextId++;
    NU_GAME_INFO("Vestige on the ground: {} ({}) at ({:.1f}, {:.1f})", drop.stone.id, drop.stone.rank, best.x, best.y);
    vestigePlay_.drops.push_back(std::move(drop));
}

void GameApp::vestigeFrom(float chance, float luck, const nu::Vec3& at) {
    if (std::uniform_real_distribution<float>(0.0f, 1.0f)(vestigeRng_) >= chance) {
        return;
    }
    dropVestige(rollVestige(vestigeRng_, run_.vestiges, tuning_, VestigeWant::Any, luck), at + nu::Vec3{0.0f, 1.0f, 0.0f}, at);
    sounds_.playAt(Sfx::ReloadClash, at, 0.6f);
}

void GameApp::vestigeOnKill(const Enemy& enemy) {
    const VestigeTuning& t = tuning_.vestiges;
    switch (enemy.type) {
    case EnemyType::Brute:
        vestigeFrom(t.bruteChance, t.bruteLuck, enemy.position);
        break;
    case EnemyType::Hellhound:
        vestigeFrom(t.houndChance, 0.0f, enemy.position);
        break;
    case EnemyType::Imp:
        vestigeFrom(t.impChance, 0.0f, enemy.position);
        break;
    default:
        break;
    }
    if (const int rank = vestigeRank(Vestige::EndlessHunt); rank > 0) {
        vestigePlay_.hunt = std::min(vestigePlay_.hunt + 1, std::max(1, t.endlessHunt.stacks));
        vestigePlay_.huntLeft = t.endlessHunt.seconds;
        flashVestige(Vestige::EndlessHunt);
    }
    if (const int rank = vestigeRank(Vestige::HeldBreath); rank > 0) {
        VestigeStrike burst;
        burst.at = enemy.position + nu::Vec3{0.0f, archetype(enemy).halfHeight, 0.0f};
        burst.delay = kBreathDelay;
        burst.damage = tuning_.player.fireball.damage * t.heldBreath.damageMul(rank);
        burst.radius = t.heldBreath.radius;
        vestigePlay_.strikes.push_back(burst);
    }
}

void GameApp::vestigeOnBreak(MapObjectKind kind, const nu::Vec3& at, bool his) {
    if (screen_ != AppScreen::Playing) {
        return;
    }
    if (kind == MapObjectKind::Coffin) {
        vestigeFrom(tuning_.vestiges.coffinChance, 0.0f, at);
    }
    const int rank = vestigeRank(Vestige::CollectorsGrip);
    if (!his || rank <= 0) {
        return;
    }
    const float back = tuning_.vestiges.collectorsGrip.refund(rank);
    for (float* cooldown : {&player_.meleeCooldown, &player_.dashCooldown, &player_.barrierCooldown, &player_.ultCooldown,
                            &run_.vestiges.active[0].cooldown, &run_.vestiges.active[1].cooldown}) {
        *cooldown = *cooldown > 0.0f ? std::max(0.001f, *cooldown - back) : *cooldown; // the tick that ends it does the rest
    }
    flashVestige(Vestige::CollectorsGrip);
}

VestigeDrop* GameApp::vestigeNear() {
    for (VestigeDrop& d : vestigePlay_.drops) {
        if (d.id == vestigePlay_.closest && !d.taken) {
            return &d;
        }
    }
    return nullptr;
}

const MapObject* GameApp::greatScales() const {
    const auto found = std::find_if(arenaMap_.objects.begin(), arenaMap_.objects.end(),
                                    [](const MapObject& o) { return o.kind == MapObjectKind::Scales; });
    return found != arenaMap_.objects.end() ? &*found : nullptr;
}

int GameApp::weighingsLeft() const {
    const auto whole = std::count_if(encounter_.tolls.begin(), encounter_.tolls.end(), [](const TollChain& c) { return c.broken < 0.0f; });
    return std::max(0, tuning_.vestiges.weighings - static_cast<int>(whole) - run_.vestiges.weighed);
}

void GameApp::updateVestigeDrops(float dt) {
    const nu::Vec3 feet = playerFeet();
    const VestigeTuning& t = tuning_.vestiges;
    int closest = -1;
    float nearest = t.reach;
    for (VestigeDrop& d : vestigePlay_.drops) {
        const float before = d.age;
        d.age += dt;
        if (before < kFall && d.age >= kFall) {
            sounds_.playAt(Sfx::ImpactStone, d.ground, 0.7f);
            motes_.puffAsh(d.ground + nu::Vec3{0.0f, 0.1f, 0.0f}, 5);
        }
        if (d.taken) {
            continue;
        }
        const float away = flatDistance(feet, d.ground);
        if (d.stone.empty() && away < kShownFrom) {
            d.stone = rollVestige(vestigeRng_, run_.vestiges, tuning_, d.want);
        }
        if (!d.stone.empty() && d.age >= kFall && away < nearest && std::abs(d.ground.y - feet.y) < kLevel) {
            closest = d.id;
            nearest = away;
        }
    }
    std::erase_if(vestigePlay_.drops, [](const VestigeDrop& d) { return d.taken && !d.bowl; });
    if (closest != vestigePlay_.closest) {
        vestigePlay_.closest = closest;
        vestigePlay_.hold = -1.0f; // F was meant for another one
    }
    const MapObject* scales = greatScales();
    vestigePlay_.atScales = closest < 0 && scales != nullptr && flatDistance(feet, scales->position) < kScalesFoot * scales->scale + t.reach &&
                            std::abs(scales->position.y - feet.y) < kLevel;
}

void GameApp::takeNearVestige() {
    VestigeDrop* drop = vestigeNear();
    if (drop == nullptr) {
        return;
    }
    const VestigeDeal deal = vestigeDeal(drop->stone, run_, tuning_);
    const auto kind = vestigeFromId(drop->stone.id);
    if (!kind || deal.offer == VestigeOffer::Whole || deal.offer == VestigeOffer::FusePoor) {
        playUiBack();
        return;
    }
    if (deal.offer == VestigeOffer::Full) {
        openVestigeScreen(VestigeScreen::Choose);
        return;
    }
    const nu::Vec3 at = drop->ground;
    const HeldVestige found = drop->stone;
    drop->taken = true;
    const std::optional<HeldVestige> out = takeVestige(found, run_, tuning_); // `drop` is gone with the next one that falls
    if (out) {
        dropVestige(*out, character().position(), at);
    }
    const bool fused = deal.offer == VestigeOffer::Fuse;
    sounds_.play(fused ? Sfx::SkillUnlock : Sfx::FinisherHeal);
    if (fused) {
        sounds_.play(Sfx::BarrierNova, 0.4f);
    }
    vestigePlay_.rings.push_back({at, fused ? 3.0f : 1.6f, 0.0f, 0.5f, rankLight(deal.rank)});
    emitDrainEmbers(at + nu::Vec3{0.0f, 0.8f, 0.0f}, fused ? 26 : 14);
    flashVestige(*kind);
    noteVestige(vestigeBook_[*kind].name + (fused ? " is " + vestigeBook_.ranks[static_cast<size_t>(deal.rank - 1)] + " now" : ""));
    NU_GAME_INFO("Vestige {}: {} (rank {}), {} Nox left", fused ? "fused" : "taken", found.id, vestigeRank(*kind), run_.nox);
}

void GameApp::burnVestige(const HeldVestige& stone, const nu::Vec3& at) {
    const int worth = burnWorth(stone.rank, tuning_);
    run_.nox += worth;
    sounds_.play(Sfx::FinisherHeal);
    sounds_.playAt(Sfx::InkQuench, at, 0.7f);
    burstSparks(at + nu::Vec3{0.0f, 0.6f, 0.0f});
    emitDrainEmbers(at + nu::Vec3{0.0f, 0.6f, 0.0f}, 18);
    noteVestige("Burnt for " + std::to_string(worth) + " Nox");
    NU_GAME_INFO("Vestige burnt: {} (rank {}) for {} Nox, {} now", stone.id, stone.rank, worth, run_.nox);
}

// --- Keys ------------------------------------------------------------------------------------------

void GameApp::useVestigeKeys(float dt) {
    if (player_.finisher.active() || helpless()) { // as for his own abilities: nothing pressed meanwhile counts
        for (const Action a : {Action::Interact, Action::Vestige1, Action::Vestige2}) {
            (void)consumeActionPressed(a);
        }
        vestigePlay_.hold = -1.0f;
        return;
    }
    if (ultCasting()) {
        return;
    }
    if (consumeActionPressed(Action::Vestige1)) {
        useVestige(0);
    }
    if (consumeActionPressed(Action::Vestige2)) {
        useVestige(1);
    }

    // F: let go of early, it takes; held, it burns.
    VestigeDrop* closest = vestigeNear();
    if (consumeActionPressed(Action::Interact)) {
        if (closest != nullptr) {
            vestigePlay_.hold = 0.0f;
        } else if (vestigePlay_.atScales) {
            openVestigeScreen(VestigeScreen::Weigh);
            return;
        }
    }
    if (vestigePlay_.hold < 0.0f || closest == nullptr) {
        return;
    }
    if (!actionDown(Action::Interact)) {
        vestigePlay_.hold = -1.0f;
        takeNearVestige();
        return;
    }
    vestigePlay_.hold += dt;
    if (vestigePlay_.hold >= tuning_.vestiges.burnSeconds) {
        vestigePlay_.hold = -1.0f;
        closest->taken = true;
        burnVestige(closest->stone, closest->ground);
    }
}

void GameApp::useVestige(int slot) {
    HeldVestige& held = run_.vestiges.active.at(static_cast<size_t>(slot));
    const auto kind = vestigeFromId(held.id);
    if (!kind || held.cooldown > 0.0f) {
        if (kind) {
            sounds_.play(Sfx::EmptyClick, 0.6f);
        }
        return;
    }
    const VestigeTuning& t = tuning_.vestiges;
    const nu::Vec3 at = character().position();
    const nu::Vec3 feet = groundUnder(at);
    switch (*kind) {
    case Vestige::StoppedCount: {
        const float seconds = t.stoppedCount.seconds(held.rank);
        for (Enemy& e : enemies_) {
            if (e.alive && !e.held() && e.riseTimer <= 0.0f) {
                e.halted = std::max(e.halted, seconds * (e.type == EnemyType::Warden ? t.stoppedCount.wardenShare : 1.0f));
            }
        }
        vestigePlay_.halt = vestigePlay_.haltTotal = seconds;
        vestigePlay_.haltInterest = t.stoppedCount.interest(held.rank);
        held.cooldown = t.stoppedCount.cooldown;
        vestigePlay_.rings.push_back({feet, 26.0f, 0.0f, 0.7f, {0.55f, 0.75f, 1.0f}});
        sounds_.play(Sfx::WaveStir);
        sounds_.play(Sfx::BarrierUp, 0.7f);
        break;
    }
    case Vestige::Undertow: {
        nu::Vec3 to = crosshairAimPoint() - feet;
        to.y = 0.0f;
        const float len = glm::length(to);
        const nu::Vec3 aim = feet + (len > t.undertow.range ? to * (t.undertow.range / len) : to);
        const nu::Vec2 p = nav_.valid() ? nearestWalkable(nav_, {aim.x, aim.z}, 3.0f).value_or(nu::Vec2{aim.x, aim.z}) : nu::Vec2{aim.x, aim.z};
        vestigePlay_.whirl = InkWhirl{{p.x, terrain_.surfaceHeight(p), p.y}, 0.0f, held.rank};
        held.cooldown = t.undertow.cooldown;
        sounds_.playAt(Sfx::InkPull, vestigePlay_.whirl->at);
        sounds_.playAt(Sfx::InkSplat, vestigePlay_.whirl->at);
        break;
    }
    case Vestige::EmptyHusk: {
        const nu::Vec3 ahead = playerFlatForward();
        vestigePlay_.decoy = Decoy{feet, std::atan2(ahead.x, ahead.z), t.emptyHusk.seconds(held.rank), 1.0f, held.rank};
        for (Enemy& e : enemies_) {
            if (e.alive && fooled(e)) {
                e.hasVantage = false;
                e.repathTimer = 0.0f;
                e.losTimer = 0.0f;
            }
        }
        held.cooldown = t.emptyHusk.cooldown;
        motes_.puffAsh(feet + nu::Vec3{0.0f, 0.3f, 0.0f}, 12);
        sounds_.playAt(Sfx::HuskHatch, feet);
        break;
    }
    case Vestige::SunkPan: {
        const float loss = sunkLoss();
        if (loss < 1.0f) {
            sounds_.play(Sfx::EmptyClick, 0.6f);
            noteVestige("Nothing to weigh: he is unhurt");
            return;
        }
        const float heal = loss * t.sunkPan.healShare(held.rank);
        player_.regen.left += heal;
        player_.regen.rate = std::max(player_.regen.rate, player_.regen.left / 0.5f);
        player_.regen.glow = 1.0f;
        vestigePlay_.losses.clear();
        vestigeBlast(feet + nu::Vec3{0.0f, 1.0f, 0.0f}, t.sunkPan.radius, loss * t.sunkPan.damageShare(held.rank), -1);
        held.cooldown = t.sunkPan.cooldown;
        NU_GAME_INFO("Sunk Pan: {:.0f} HP lost, {:.0f} back, {:.0f} to each", loss, heal, loss * t.sunkPan.damageShare(held.rank));
        break;
    }
    default:
        return;
    }
    playerAnim_.trigger(PlayerAction::Barrier);
    flashVestige(*kind);
    NU_GAME_INFO("Vestige used: {} (rank {})", held.id, held.rank);
}

// --- What they do ----------------------------------------------------------------------------------

void GameApp::flashVestige(Vestige v) {
    if (const auto slot = slotOf(run_.vestiges, v)) {
        vestigePlay_.flash.at(flashIndex(*slot)) = 1.0f;
    }
}

void GameApp::noteVestige(std::string text) {
    vestigePlay_.note = std::move(text);
    vestigePlay_.noteLeft = kNoteSeconds;
}

float GameApp::huntPace() const {
    const int rank = vestigeRank(Vestige::EndlessHunt);
    return rank > 0 ? 1.0f + tuning_.vestiges.endlessHunt.speed(rank) * static_cast<float>(vestigePlay_.hunt) : 1.0f;
}

float GameApp::thirstPower() const {
    const int rank = vestigeRank(Vestige::SinnersThirst);
    return rank > 0 && vestigePlay_.thirst > 0.0f ? 1.0f + tuning_.vestiges.sinnersThirst.damage(rank) : 1.0f;
}

float GameApp::sunkLoss() const {
    float sum = 0.0f;
    for (const VestigePlay::Loss& loss : vestigePlay_.losses) {
        sum += loss.hp;
    }
    return sum;
}

float GameApp::strokeDamage(float damage, bool& fifth) {
    const int rank = vestigeRank(Vestige::FifthStroke);
    fifth = rank > 0 && ++vestigePlay_.strokes >= std::max(2, tuning_.vestiges.fifthStroke.strokes);
    if (!fifth) {
        return damage;
    }
    vestigePlay_.strokes = 0;
    flashVestige(Vestige::FifthStroke);
    sounds_.play(Sfx::SlashHit);
    return damage * tuning_.vestiges.fifthStroke.damageMul(rank);
}

void GameApp::linkShot(const Enemy& target, float damage, const nu::Vec3& at) {
    const int rank = vestigeRank(Vestige::TollLink);
    if (rank <= 0) {
        return;
    }
    const Enemy* other = nullptr;
    float nearest = tuning_.vestiges.tollLink.reach;
    for (const Enemy& e : enemies_) {
        const float away = flatDistance(e.position, target.position);
        if (&e != &target && e.alive && e.riseTimer <= 0.0f && !e.held() && away <= nearest && std::abs(e.position.y - target.position.y) < 3.0f) {
            other = &e;
            nearest = away;
        }
    }
    if (other == nullptr) {
        return;
    }
    const nu::Vec3 to = other->position + nu::Vec3{0.0f, archetype(*other).halfHeight, 0.0f};
    VestigeStrike pull;
    pull.at = to;
    pull.delay = kLinkDelay;
    pull.damage = damage * tuning_.vestiges.tollLink.share(rank);
    pull.target = static_cast<int>(other - enemies_.data());
    vestigePlay_.strikes.push_back(pull);
    vestigePlay_.links.push_back({at, to, 0.0f});
    sounds_.playAt(Sfx::SnareFall, to, 0.35f);
    flashVestige(Vestige::TollLink);
}

float GameApp::crustDamage(float amount) {
    vestigePlay_.unhurt = 0.0f;
    const int rank = vestigeRank(Vestige::RiversCrust);
    if (rank <= 0 || !vestigePlay_.crust) {
        return amount;
    }
    vestigePlay_.crust = false;
    const nu::Vec3 at = character().position();
    sounds_.play(Sfx::BreakStone);
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
    for (int i = 0; i < 16 && impactParticles_.size() < 400; ++i) { // it flies off him in pieces
        ImpactParticle p;
        const nu::Vec3 out = glm::normalize(nu::Vec3{unit(rng_), 0.3f * unit(rng_), unit(rng_)} + nu::Vec3{0.001f});
        p.position = at + out * 0.45f + nu::Vec3{0.0f, 0.7f * unit(rng_), 0.0f};
        p.velocity = out * (3.0f + unit(rng_)) + nu::Vec3{0.0f, 2.0f + unit(rng_), 0.0f};
        p.rock = true;
        p.lifetime = 0.8f + 0.2f * unit(rng_);
        p.scale = 0.12f + 0.04f * unit(rng_);
        impactParticles_.push_back(p);
    }
    flashVestige(Vestige::RiversCrust);
    NU_GAME_INFO("River's Crust: {:.0f} of {:.0f} taken", amount * tuning_.vestiges.riversCrust.share(rank), amount);
    return amount * (1.0f - tuning_.vestiges.riversCrust.share(rank));
}

bool GameApp::sentenceSpares() {
    const auto slot = slotOf(run_.vestiges, Vestige::UnfinishedSentence);
    if (!slot) {
        return false;
    }
    const UnfinishedSentenceTuning& t = tuning_.vestiges.unfinishedSentence;
    HeldVestige& held = heldIn(run_.vestiges, *slot);
    run_.hp = std::max(1.0f, run_.maxHp * t.hp(held.rank));
    player_.spared = std::max(player_.spared, t.spared);
    vestigePlay_.losses.clear();
    flashVestige(Vestige::UnfinishedSentence);
    const nu::Vec3 at = character().position();
    for (Enemy& e : enemies_) {
        if (e.alive && e.riseTimer <= 0.0f && flatDistance(at, e.position) <= t.radius && std::abs(e.position.y - playerFeet().y) < kReachHeight) {
            staggerEnemy(e, 0.9f);
            moveEnemy(e, flatDir(at, e.position) * (3.0f * archetype(e).knockback));
        }
    }
    vestigePlay_.rings.push_back({groundUnder(at), t.radius, 0.0f, 0.6f, rankLight(held.rank)});
    burstSparks(at);
    cameraFeel_.shake(0.8f);
    sounds_.play(Sfx::BarrierNova);
    sounds_.play(Sfx::SnareBreak);
    NU_GAME_INFO("Unfinished Sentence: he goes on with {:.0f} HP, the stone was rank {}", run_.hp, held.rank);
    if (--held.rank <= 0) {
        held = {};
        noteVestige("The sentence is served: the stone is gone");
    } else {
        noteVestige("The sentence goes on, the stone is " + vestigeBook_.ranks[static_cast<size_t>(held.rank - 1)]);
    }
    return true;
}

bool GameApp::fooled(const Enemy& enemy) {
    return vestigePlay_.decoy && enemy.type != EnemyType::Warden && !neutral(enemy) &&
           flatDistance(enemy.position, vestigePlay_.decoy->feet) <= tuning_.vestiges.emptyHusk.notice;
}

nu::Vec3 GameApp::quarry(const Enemy& enemy) {
    return fooled(enemy) ? vestigePlay_.decoy->feet + nu::Vec3{0.0f, kPlayerFootOffset, 0.0f} : character().position();
}

void GameApp::strikeDecoy(const nu::Vec3& from) {
    if (!vestigePlay_.decoy) {
        return;
    }
    vestigePlay_.decoy->shaken = 1.0f;
    motes_.puffAsh(vestigePlay_.decoy->feet + nu::Vec3{0.0f, 0.6f, 0.0f}, 5);
    sounds_.playAt(Sfx::ImpactBone, from);
}

void GameApp::endDecoy() {
    const Decoy decoy = *vestigePlay_.decoy;
    vestigePlay_.decoy.reset();
    const EmptyHuskTuning& t = tuning_.vestiges.emptyHusk;
    const nu::Vec3 middle = decoy.feet + nu::Vec3{0.0f, 0.7f, 0.0f};
    vestigeBlast(middle, t.blastRadius, tuning_.player.fireball.damage * t.damageMul(decoy.rank), -1);
    strikePropsAround(decoy.feet, t.blastRadius * 0.8f, kReachHeight, tuning_.breakables.blastHits);
    sounds_.playAt(Sfx::BreakBone, middle);
}

void GameApp::vestigeBlast(const nu::Vec3& center, float radius, float damage, int spared) {
    int hits = 0;
    for (size_t i = 0; i < enemies_.size(); ++i) {
        Enemy& e = enemies_[i];
        const EnemyArchetype& arch = archetype(e);
        if (!e.alive || e.riseTimer > 0.0f || static_cast<int>(i) == spared || flatDistance(center, e.position) > radius + arch.bodyRadius ||
            std::abs(center.y - (e.position.y + arch.halfHeight)) > kReachHeight + arch.halfHeight) {
            continue;
        }
        damageEnemy(e, damage, e.position + nu::Vec3{0.0f, 2.0f * arch.halfHeight - 0.2f, 0.0f});
        ++hits;
    }
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
    for (int i = 0; i < 26 && impactParticles_.size() < 400; ++i) { // ink with a little fire in it
        const float a = 0.2417f * static_cast<float>(i) + 0.1f * unit(rng_);
        ImpactParticle p;
        p.position = center;
        p.velocity = nu::Vec3{std::cos(a), 0.0f, std::sin(a)} * (radius * (1.3f + 0.5f * unit(rng_))) + nu::Vec3{0.0f, 2.4f + 1.4f * unit(rng_), 0.0f};
        p.ink = i % 3 != 0;
        p.lifetime = 0.6f + 0.15f * unit(rng_);
        p.scale = 0.09f + 0.03f * unit(rng_);
        impactParticles_.push_back(p);
    }
    vestigePlay_.rings.push_back({groundUnder(center), radius, 0.0f, 0.42f, {0.5f, 0.68f, 1.0f}});
    if (impactFlashes_.size() >= 6) {
        impactFlashes_.erase(impactFlashes_.begin());
    }
    impactFlashes_.push_back({center + nu::Vec3{0.0f, 0.4f, 0.0f}, {0.55f, 0.72f, 1.0f}, 2.5f * radius, 9.0f, 0.0f, 0.2f});
    sounds_.playAt(Sfx::InkSplat, center);
    sounds_.playAt(Sfx::BarrierNova, center, 0.45f);
    if (hits > 0) {
        triggerHitFeel(false);
    }
}

void GameApp::updateVestiges(float dt) {
    VestigePlay& v = vestigePlay_;
    const VestigeTuning& t = tuning_.vestiges;

    for (HeldVestige& held : run_.vestiges.active) {
        held.cooldown = std::max(0.0f, held.cooldown - dt);
    }
    for (float& flash : v.flash) {
        flash = std::max(0.0f, flash - 2.5f * dt);
    }
    v.noteLeft = std::max(0.0f, v.noteLeft - dt);
    v.weighedAge += dt;

    // What they are worth from one moment to the next.
    for (VestigePlay::Loss& loss : v.losses) {
        loss.age += dt;
    }
    std::erase_if(v.losses, [&](const VestigePlay::Loss& loss) { return loss.age > t.sunkPan.window; });
    v.huntLeft = std::max(0.0f, v.huntLeft - dt);
    if (v.huntLeft <= 0.0f || vestigeRank(Vestige::EndlessHunt) == 0) {
        v.hunt = 0;
    }
    if (const int rank = vestigeRank(Vestige::RiversCrust); rank > 0) {
        v.unhurt += dt;
        if (!v.crust && v.unhurt >= t.riversCrust.seconds(rank)) {
            v.crust = true;
            sounds_.play(Sfx::ReloadClash, 0.5f);
            flashVestige(Vestige::RiversCrust);
        }
    } else {
        v.crust = false;
        v.unhurt = 0.0f;
    }
    if (vestigeRank(Vestige::SinnersThirst) > 0 && footing_.inInk() > kInkHolds) {
        if (v.thirst <= 0.0f) {
            flashVestige(Vestige::SinnersThirst);
            sounds_.play(Sfx::FinisherHeal, 0.5f);
        }
        v.thirst = t.sinnersThirst.seconds;
    } else {
        v.thirst = std::max(0.0f, v.thirst - dt);
    }

    // The Stopped Count: whoever comes back into time gets all of it at once.
    v.halt = std::max(0.0f, v.halt - dt);
    bool landed = false;
    for (Enemy& e : enemies_) {
        if (e.halted <= 0.0f) {
            continue;
        }
        e.halted = e.held() || !e.alive ? 0.0f : std::max(0.0f, e.halted - dt);
        if (e.halted <= 0.0f && e.owed > 0.0f) {
            const float owed = std::exchange(e.owed, 0.0f) * (1.0f + v.haltInterest);
            const nu::Vec3 at = e.position + nu::Vec3{0.0f, 2.0f * archetype(e).halfHeight - 0.2f, 0.0f};
            NU_GAME_INFO("Stopped Count: {:.0f} land on {} at once", owed, archetype(e).name);
            damageEnemy(e, owed, at);
            burstSparks(at - nu::Vec3{0.0f, 0.5f, 0.0f});
            landed = true;
        }
    }
    if (landed) {
        sounds_.play(Sfx::SlashHit);
        sounds_.play(Sfx::BarrierNova, 0.6f);
        triggerHitFeel(true);
    }

    if (v.whirl) {
        InkWhirl& w = *v.whirl;
        w.age += dt;
        const float radius = t.undertow.radius(w.rank);
        for (Enemy& e : enemies_) {
            const float away = flatDistance(w.at, e.position);
            if (e.alive && e.riseTimer <= 0.0f && e.halted <= 0.0f && away <= radius && away > 0.7f && std::abs(e.position.y - w.at.y) < 2.5f) {
                const float step = t.undertow.pull * archetype(e).knockback * dt;
                moveEnemy(e, flatDir(e.position, w.at) * std::min(step, away - 0.6f));
            }
        }
        if (w.age >= t.undertow.seconds) {
            const InkWhirl shut = w;
            v.whirl.reset();
            vestigeBlast(shut.at + nu::Vec3{0.0f, 0.8f, 0.0f}, t.undertow.burst, tuning_.player.fireball.damage * t.undertow.damageMul(shut.rank), -1);
            inkFx_.plunge(shut.at + nu::Vec3{0.0f, 0.12f, 0.0f}, 2.4f, false, InkSheet{shut.at + nu::Vec3{0.0f, 0.12f, 0.0f}, t.undertow.burst});
        }
    }

    if (v.decoy) {
        v.decoy->shaken = std::max(0.0f, v.decoy->shaken - 3.0f * dt);
        v.decoy->left -= dt;
        if (v.decoy->left <= 0.0f) {
            endDecoy();
        }
    }

    // Whatever these kill may add more: those wait for a later tick.
    std::vector<VestigeStrike> due;
    for (VestigeStrike& s : v.strikes) {
        s.delay -= dt;
        if (s.delay <= 0.0f) {
            due.push_back(s);
        }
    }
    std::erase_if(v.strikes, [](const VestigeStrike& s) { return s.delay <= 0.0f; });
    for (const VestigeStrike& s : due) {
        if (s.radius > 0.0f) {
            vestigeBlast(s.at, s.radius, s.damage, s.target);
            flashVestige(Vestige::HeldBreath);
        } else if (s.target >= 0 && static_cast<size_t>(s.target) < enemies_.size()) {
            damageEnemy(enemies_[static_cast<size_t>(s.target)], s.damage, s.at);
        }
    }

    for (VestigeRing& r : v.rings) {
        r.age += dt;
    }
    std::erase_if(v.rings, [](const VestigeRing& r) { return r.age >= r.life; });
    for (VestigeLink& l : v.links) {
        l.age += dt;
    }
    std::erase_if(v.links, [](const VestigeLink& l) { return l.age > 0.22f; });

    updateVestigeDrops(dt);
    useVestigeKeys(dt);
}

} // namespace nine
