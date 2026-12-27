#include "tuning.hpp"

#include "nu/platform/filesystem.hpp"

#include <nlohmann/json.hpp>

#include <charconv>
#include <cstdlib>
#include <set>
#include <system_error>
#include <utility>

namespace nine {
namespace {

using Json = nlohmann::json;
using OrderedJson = nlohmann::ordered_json;

std::vector<std::string> splitKey(const std::string& key) {
    std::vector<std::string> parts;
    size_t start = 0;
    while (start <= key.size()) {
        const size_t dot = key.find('.', start);
        const size_t end = dot == std::string::npos ? key.size() : dot;
        parts.push_back(key.substr(start, end - start));
        if (dot == std::string::npos) {
            break;
        }
        start = dot + 1;
    }
    return parts;
}

const Json* find(const Json& root, const std::string& key) {
    const Json* node = &root;
    for (const std::string& part : splitKey(key)) {
        if (!node->is_object()) {
            return nullptr;
        }
        const auto it = node->find(part);
        if (it == node->end()) {
            return nullptr;
        }
        node = &*it;
    }
    return node;
}

/// Leaf keys in the file ("a.b.c"); objects are walked, keys starting with '_' are comments.
void collectLeaves(const Json& node, const std::string& prefix, std::vector<std::string>& out) {
    for (const auto& [name, value] : node.items()) {
        if (!name.empty() && name.front() == '_') {
            continue;
        }
        const std::string key = prefix.empty() ? name : prefix + "." + name;
        if (value.is_object()) {
            collectLeaves(value, key, out);
        } else {
            out.push_back(key);
        }
    }
}

/// The double whose shortest decimal form is the float's, so 0.35f is written "0.35", not
/// "0.3499999940395355".
double shortestDouble(float v) {
    char buf[32];
    const auto [end, ec] = std::to_chars(buf, buf + sizeof(buf), v);
    if (ec != std::errc{}) {
        return static_cast<double>(v);
    }
    return std::strtod(std::string(buf, end).c_str(), nullptr);
}

} // namespace

std::vector<TuningField> tuningFields(Tuning& t) {
    std::vector<TuningField> f;
    const auto add = [&f](std::string key, float& v) { f.push_back({std::move(key), &v, nullptr}); };
    const auto addInt = [&f](std::string key, int& v) { f.push_back({std::move(key), nullptr, &v}); };

    PlayerTuning& p = t.player;
    add("player.maxHp", p.maxHp);
    addInt("player.clipSize", p.clipSize);
    add("player.reloadDuration", p.reloadDuration);
    add("player.inkPoolSlow", p.inkPoolSlow);
    add("player.inkSunkSlow", p.inkSunkSlow);
    add("player.inkSinkSeconds", p.inkSinkSeconds);
    add("player.landSlow", p.landSlow);
    add("player.landSlowSeconds", p.landSlowSeconds);
    add("player.fireball.damage", p.fireball.damage);
    add("player.fireball.interval", p.fireball.interval);
    add("player.fireball.speed", p.fireball.speed);
    add("player.fireball.lifetime", p.fireball.lifetime);

    AbilityTuning& a = t.abilities;
    add("abilities.lavaWave.damage", a.lavaWave.damage);
    add("abilities.lavaWave.cooldown", a.lavaWave.cooldown);
    add("abilities.lavaWave.range", a.lavaWave.range);
    add("abilities.lavaWave.speed", a.lavaWave.speed);
    add("abilities.lavaWave.startWidth", a.lavaWave.startWidth);
    add("abilities.lavaWave.endWidth", a.lavaWave.endWidth);
    add("abilities.lavaWave.knockback", a.lavaWave.knockback);
    add("abilities.lavaWave.stagger", a.lavaWave.stagger);
    add("abilities.lavaWave.windup", a.lavaWave.windup);
    add("abilities.lavaWave.brace", a.lavaWave.brace);
    add("abilities.dash.cooldown", a.dash.cooldown);
    add("abilities.dash.speed", a.dash.speed);
    add("abilities.dash.duration", a.dash.duration);
    add("abilities.dash.turnRate", a.dash.turnRate);
    add("abilities.dash.speedBuffDuration", a.dash.speedBuffDuration);
    add("abilities.dash.speedBuffMul", a.dash.speedBuffMul);
    add("abilities.scorch.duration", a.scorch.duration);
    add("abilities.scorch.radius", a.scorch.radius);
    add("abilities.scorch.dps", a.scorch.dps);
    add("abilities.scorch.tickInterval", a.scorch.tickInterval);
    add("abilities.scorch.enemySlow", a.scorch.enemySlow);
    add("abilities.barrier.cooldown", a.barrier.cooldown);
    add("abilities.barrier.duration", a.barrier.duration);
    add("abilities.barrier.absorbFraction", a.barrier.absorbFraction);
    add("abilities.barrier.novaDamage", a.barrier.novaDamage);
    add("abilities.barrier.novaRadius", a.barrier.novaRadius);
    add("abilities.barrier.novaKnockback", a.barrier.novaKnockback);
    add("abilities.ultimate.cooldown", a.ultimate.cooldown);
    add("abilities.ultimate.duration", a.ultimate.duration);
    add("abilities.ultimate.windup", a.ultimate.windup);
    add("abilities.ultimate.brace", a.ultimate.brace);
    add("abilities.ultimate.fireInterval", a.ultimate.fireInterval);
    add("abilities.ultimate.reloadDuration", a.ultimate.reloadDuration);
    add("abilities.ultimate.fireballDamage", a.ultimate.fireballDamage);
    add("abilities.burn.duration", a.burn.duration);
    add("abilities.burn.dps", a.burn.dps);
    add("abilities.burn.tickInterval", a.burn.tickInterval);

    SkillTuning& s = t.skills;
    add("skills.pyroclasm.damageMul", s.pyroclasm.damageMul);
    add("skills.pyroclasm.blastMul", s.pyroclasm.blastMul);
    add("skills.pyroclasm.blastRadius", s.pyroclasm.blastRadius);
    add("skills.moltenWake.duration", s.moltenWake.duration);
    addInt("skills.twinFlow.charges", s.twinFlow.charges);
    add("skills.cinderRush.damageMul", s.cinderRush.damageMul);
    add("skills.cinderRush.stagger", s.cinderRush.stagger);
    add("skills.cinderRush.reach", s.cinderRush.reach);
    add("skills.cinderRush.refund", s.cinderRush.refund);
    add("skills.returningFire.damageMul", s.returningFire.damageMul);
    add("skills.returningFire.stagger", s.returningFire.stagger);
    add("skills.returningFire.refund", s.returningFire.refund);

    CurseTuning& v = t.curses;
    const auto addRanked = [&add](const std::string& key, Ranked& r) {
        add(key + ".faded", r.at[0]);
        add(key + ".restless", r.at[1]);
        add(key + ".unbroken", r.at[2]);
    };
    addInt("curses.passiveSlots", v.passiveSlots);
    addInt("curses.fuseRestless", v.fuseRestless);
    addInt("curses.fuseUnbroken", v.fuseUnbroken);
    addInt("curses.burnFaded", v.burnFaded);
    addInt("curses.burnRestless", v.burnRestless);
    addInt("curses.burnUnbroken", v.burnUnbroken);
    add("curses.burnSeconds", v.burnSeconds);
    add("curses.reach", v.reach);
    add("curses.chanceRestless", v.chanceRestless);
    add("curses.chanceUnbroken", v.chanceUnbroken);
    add("curses.twinWeight", v.twinWeight);
    add("curses.bruteChance", v.bruteChance);
    add("curses.bruteLuck", v.bruteLuck);
    add("curses.coffinChance", v.coffinChance);
    add("curses.houndChance", v.houndChance);
    add("curses.impChance", v.impChance);
    add("curses.stoppedCount.cooldown", v.stoppedCount.cooldown);
    addRanked("curses.stoppedCount.seconds", v.stoppedCount.seconds);
    addRanked("curses.stoppedCount.interest", v.stoppedCount.interest);
    add("curses.stoppedCount.wardenShare", v.stoppedCount.wardenShare);
    add("curses.undertow.cooldown", v.undertow.cooldown);
    add("curses.undertow.range", v.undertow.range);
    add("curses.undertow.seconds", v.undertow.seconds);
    add("curses.undertow.pull", v.undertow.pull);
    add("curses.undertow.burst", v.undertow.burst);
    addRanked("curses.undertow.radius", v.undertow.radius);
    addRanked("curses.undertow.damageMul", v.undertow.damageMul);
    add("curses.emptyHusk.cooldown", v.emptyHusk.cooldown);
    add("curses.emptyHusk.notice", v.emptyHusk.notice);
    add("curses.emptyHusk.blastRadius", v.emptyHusk.blastRadius);
    addRanked("curses.emptyHusk.seconds", v.emptyHusk.seconds);
    addRanked("curses.emptyHusk.damageMul", v.emptyHusk.damageMul);
    add("curses.sunkPan.cooldown", v.sunkPan.cooldown);
    add("curses.sunkPan.window", v.sunkPan.window);
    add("curses.sunkPan.radius", v.sunkPan.radius);
    addRanked("curses.sunkPan.healShare", v.sunkPan.healShare);
    addRanked("curses.sunkPan.damageShare", v.sunkPan.damageShare);
    add("curses.tollLink.reach", v.tollLink.reach);
    addRanked("curses.tollLink.share", v.tollLink.share);
    addInt("curses.endlessHunt.stacks", v.endlessHunt.stacks);
    add("curses.endlessHunt.seconds", v.endlessHunt.seconds);
    addRanked("curses.endlessHunt.speed", v.endlessHunt.speed);
    add("curses.heldBreath.radius", v.heldBreath.radius);
    addRanked("curses.heldBreath.damageMul", v.heldBreath.damageMul);
    addInt("curses.fifthStroke.strokes", v.fifthStroke.strokes);
    addRanked("curses.fifthStroke.damageMul", v.fifthStroke.damageMul);
    addRanked("curses.riversCrust.seconds", v.riversCrust.seconds);
    addRanked("curses.riversCrust.share", v.riversCrust.share);
    add("curses.unfinishedSentence.spared", v.unfinishedSentence.spared);
    add("curses.unfinishedSentence.radius", v.unfinishedSentence.radius);
    addRanked("curses.unfinishedSentence.hp", v.unfinishedSentence.hp);
    add("curses.sinnersThirst.seconds", v.sinnersThirst.seconds);
    addRanked("curses.sinnersThirst.damage", v.sinnersThirst.damage);
    addRanked("curses.collectorsGrip.refund", v.collectorsGrip.refund);

    FinisherTuning& fi = t.finisher;
    add("finisher.healthFraction", fi.healthFraction);
    add("finisher.reach", fi.reach);
    add("finisher.healFraction", fi.healFraction);
    add("finisher.houndHealFraction", fi.houndHealFraction);
    add("finisher.healSeconds", fi.healSeconds);

    for (EnemyArchetype& e : t.enemies) {
        const std::string k = std::string("enemies.") + e.id + ".";
        if (e.attack == EnemyAttack::AirDive || e.attack == EnemyAttack::None) {
            add(k + "maxHp", e.maxHp);
            add(k + "bodyRadius", e.bodyRadius);
            add(k + "halfHeight", e.halfHeight);
            addInt(k + "xp", e.xp);
            if (e.attack == EnemyAttack::None) {
                add(k + "aggroRadius", e.aggroRadius);
                if (&e == &t.enemies[static_cast<size_t>(EnemyType::Velmora)]) {
                    add(k + "attackInterval", e.attackInterval);
                    add(k + "attackDamage", e.attackDamage);
                }
                continue;
            }
            add(k + "chaseSpeed", e.chaseSpeed);
            add(k + "attackRange", e.attackRange);
            add(k + "attackInterval", e.attackInterval);
            add(k + "windupDuration", e.windupDuration);
            add(k + "attackDamage", e.attackDamage);
            add(k + "biteRadius", e.biteRadius);
            continue;
        }
        add(k + "maxHp", e.maxHp);
        add(k + "bodyRadius", e.bodyRadius);
        add(k + "halfHeight", e.halfHeight);
        if (e.attack != EnemyAttack::WardenAxe) {
            add(k + "aggroRadius", e.aggroRadius);
            add(k + "roamSpeed", e.roamSpeed);
        }
        add(k + "chaseSpeed", e.chaseSpeed);
        if (e.attack == EnemyAttack::RangedSpit) {
            add(k + "retreatSpeed", e.retreatSpeed);
            add(k + "desiredRange", e.desiredRange);
        }
        add(k + "attackRange", e.attackRange);
        if (e.attack == EnemyAttack::RangedSpit) {
            add(k + "repositionDelay", e.repositionDelay);
        }
        add(k + "attackInterval", e.attackInterval);
        add(k + "windupDuration", e.windupDuration);
        add(k + "firstAttackDelay", e.firstAttackDelay);
        if (e.attack == EnemyAttack::WardenAxe) {
            add(k + "slamReach", e.slamReach);
            add(k + "slamRadius", e.slamRadius);
            add(k + "sweepRange", e.sweepRange);
            add(k + "sweepWindup", e.sweepWindup);
            add(k + "sweepDamage", e.sweepDamage);
            add(k + "sweepReach", e.sweepReach);
            add(k + "sweepLunge", e.sweepLunge);
            add(k + "kickRange", e.kickRange);
            add(k + "kickDamage", e.kickDamage);
            add(k + "kickShove", e.kickShove);
            add(k + "kickInterval", e.kickInterval);
            add(k + "ringRadius", e.ringRadius);
            add(k + "strikeGap", e.strikeGap);
            add(k + "snareNear", e.snareNear);
            add(k + "snareFar", e.snareFar);
            add(k + "snareSpeed", e.snareSpeed);
            add(k + "snareRadius", e.snareRadius);
            add(k + "snareDamage", e.snareDamage);
            add(k + "snareInterval", e.snareInterval);
            add(k + "guardRange", e.guardRange);
            add(k + "guardFar", e.guardFar);
            add(k + "guardChance", e.guardChance);
            add(k + "guardSpeed", e.guardSpeed);
            add(k + "guardSeconds", e.guardSeconds);
            add(k + "guardAlone", e.guardAlone);
            add(k + "guardInterval", e.guardInterval);
            add(k + "lanternReach", e.lanternReach);
            addInt(k + "lanternCharges", e.lanternCharges);
            add(k + "flameDamage", e.flameDamage);
            add(k + "flameSpeed", e.flameSpeed);
            add(k + "flameTurn", e.flameTurn);
            add(k + "flameHunt", e.flameHunt);
            add(k + "enrageSpeed", e.enrageSpeed);
            add(k + "enrageWindup", e.enrageWindup);
            add(k + "enrageRest", e.enrageRest);
            add(k + "enrageHeal", e.enrageHeal);
            add(k + "enrageRefill", e.enrageRefill);
            add(k + "knockback", e.knockback);
            add(k + "turnRate", e.turnRate);
        } else {
            add(k + "windupFlashDuration", e.windupFlashDuration);
            add(k + "dropHeight", e.dropHeight);
            add(k + "risenAttackDelay", e.risenAttackDelay);
            add(k + "roamRadius", e.roamRadius);
            if (e.attack == EnemyAttack::RangedSpit) {
                add(k + "riseDuration", e.riseDuration);
            }
        }
        add(k + "attackDamage", e.attackDamage);
        addInt(k + "xp", e.xp);
        if (e.attack == EnemyAttack::RangedSpit) {
            add(k + "projectileSpeed", e.projectileSpeed);
            add(k + "projectileGravity", e.projectileGravity);
            add(k + "projectileRadius", e.projectileRadius);
        }
        if (e.attack == EnemyAttack::MeleeLunge) {
            add(k + "lungeDistance", e.lungeDistance);
            add(k + "lungeDuration", e.lungeDuration);
            add(k + "lungeRecover", e.lungeRecover);
            add(k + "biteRadius", e.biteRadius);
            add(k + "turnRate", e.turnRate);
        }
        if (e.attack == EnemyAttack::Tentacle) {
            add(k + "strikeReach", e.strikeReach);
            add(k + "strikeRadius", e.strikeRadius);
            add(k + "fleeShare", e.fleeShare);
            add(k + "fleeSpeed", e.fleeSpeed);
            add(k + "fleeSeconds", e.fleeSeconds);
            add(k + "dropShare", e.dropShare);
            add(k + "dropRange", e.dropRange);
            add(k + "dropPush", e.dropPush);
            add(k + "dropRadius", e.dropRadius);
            add(k + "dropDamage", e.dropDamage);
            add(k + "lashRange", e.lashRange);
            add(k + "lashRadius", e.lashRadius);
            add(k + "lashDamage", e.lashDamage);
            add(k + "lashWindup", e.lashWindup);
            add(k + "sweepReach", e.sweepReach);
            add(k + "sweepDamage", e.sweepDamage);
            add(k + "sweepWindup", e.sweepWindup);
            add(k + "clawRange", e.clawRange);
            add(k + "clawDamage", e.clawDamage);
            add(k + "clawWindup", e.clawWindup);
            add(k + "knockback", e.knockback);
            add(k + "turnRate", e.turnRate);
        }
        if (e.attack == EnemyAttack::MeleeSlam) {
            add(k + "lungeDistance", e.lungeDistance);
            add(k + "lungeDuration", e.lungeDuration);
            add(k + "lungeRecover", e.lungeRecover);
            add(k + "slamReach", e.slamReach);
            add(k + "slamRadius", e.slamRadius);
            add(k + "slamStand", e.slamStand);
            add(k + "knockback", e.knockback);
            add(k + "turnRate", e.turnRate);
            add(k + "propHearing", e.propHearing);
            add(k + "shieldRange", e.shieldRange);
            add(k + "shieldDrop", e.shieldDrop);
            add(k + "shieldSeconds", e.shieldSeconds);
            add(k + "shieldDamage", e.shieldDamage);
            add(k + "shieldSpeed", e.shieldSpeed);
        }
    }

    SwarmTuning& sw = t.swarm;
    addInt("swarm.burst", sw.burst);
    add("swarm.burstSeconds", sw.burstSeconds);
    addInt("swarm.follow", sw.follow);
    add("swarm.followEvery", sw.followEvery);
    addInt("swarm.alive", sw.alive);
    addInt("swarm.last", sw.last);
    add("swarm.leash", sw.leash);
    add("swarm.forget", sw.forget);
    addInt("swarm.divers", sw.divers);
    add("swarm.ring", sw.ring);
    add("swarm.dartSpeed", sw.dartSpeed);
    add("swarm.diveSpeed", sw.diveSpeed);
    add("swarm.thrust", sw.thrust);

    VelmoraTuning& queen = t.velmora;
    add("velmora.eyeHp", queen.eyeHp);
    add("velmora.smallEyeHp", queen.smallEyeHp);
    add("velmora.eyeDamage", queen.eyeDamage);
    add("velmora.bodyDamage", queen.bodyDamage);
    add("velmora.openDamage", queen.openDamage);
    add("velmora.blowRadius", queen.blowRadius);
    add("velmora.crushRadius", queen.crushRadius);
    add("velmora.crushDamage", queen.crushDamage);
    add("velmora.sweepDamage", queen.sweepDamage);
    add("velmora.sweepShove", queen.sweepShove);
    add("velmora.pierceDamage", queen.pierceDamage);
    add("velmora.stompDamage", queen.stompDamage);
    add("velmora.snapDamage", queen.snapDamage);
    add("velmora.boltDamage", queen.boltDamage);
    add("velmora.boltRadius", queen.boltRadius);
    add("velmora.boltDelay", queen.boltDelay);
    add("velmora.boltEvery", queen.boltEvery);
    add("velmora.wind", queen.wind);
    add("velmora.stormEvery", queen.stormEvery);
    add("velmora.drainEvery", queen.drainEvery);
    add("velmora.soulHeal", queen.soulHeal);
    add("velmora.rageShare", queen.rageShare);
    add("velmora.ragePace", queen.ragePace);

    BodyTuning& body = t.bodies;
    add("bodies.heavyKnockback", body.heavyKnockback);
    add("bodies.touch", body.touch);
    add("bodies.heavySlow", body.heavySlow);
    add("bodies.lightSlow", body.lightSlow);
    add("bodies.shoveSpeed", body.shoveSpeed);
    add("bodies.easeSpeed", body.easeSpeed);
    add("bodies.yieldSpeed", body.yieldSpeed);

    EncounterTuning& w = t.encounter;
    add("encounter.waveBreather", w.waveBreather);
    add("encounter.riseTelegraph", w.riseTelegraph);
    add("encounter.riseStagger", w.riseStagger);
    addInt("encounter.waveCapacity", w.waveCapacity);
    addInt("encounter.reinforceAt", w.reinforceAt);
    add("encounter.gateOpenSeconds", w.gateOpenSeconds);

    BreakableTuning& b = t.breakables;
    addInt("breakables.urnHits", b.urnHits);
    addInt("breakables.bonesHits", b.bonesHits);
    addInt("breakables.huskHits", b.huskHits);
    addInt("breakables.tallyHits", b.tallyHits);
    addInt("breakables.brazierHits", b.brazierHits);
    addInt("breakables.cageHits", b.cageHits);
    addInt("breakables.coffinHits", b.coffinHits);
    addInt("breakables.waveHits", b.waveHits);
    addInt("breakables.blastHits", b.blastHits);
    addInt("breakables.novaHits", b.novaHits);
    add("breakables.shardSeconds", b.shardSeconds);
    addInt("breakables.urnXp", b.urnXp);
    addInt("breakables.bonesXp", b.bonesXp);
    addInt("breakables.huskXp", b.huskXp);
    addInt("breakables.tallyXp", b.tallyXp);
    addInt("breakables.brazierXp", b.brazierXp);
    addInt("breakables.cageXp", b.cageXp);
    addInt("breakables.coffinXp", b.coffinXp);

    EconomyTuning& e = t.economy;
    addInt("economy.xpFirstLevel", e.xpFirstLevel);
    addInt("economy.xpLevelStep", e.xpLevelStep);
    addInt("economy.noxPerLevel", e.noxPerLevel);
    addInt("economy.pureNoxEveryLevels", e.pureNoxEveryLevels);

    FeelTuning& fe = t.feel;
    add("feel.hitstopLight", fe.hitstopLight);
    add("feel.hitstopHeavy", fe.hitstopHeavy);
    add("feel.cameraKickLight", fe.cameraKickLight);
    add("feel.cameraKickHeavy", fe.cameraKickHeavy);
    add("feel.hitGap", fe.hitGap);
    add("feel.hitFlash", fe.hitFlash);
    add("feel.corpseHold", fe.corpseHold);
    add("feel.corpseSink", fe.corpseSink);
    add("feel.footfallKick", fe.footfallKick);
    addInt("feel.footfallAsh", fe.footfallAsh);
    add("feel.shakeDegrees", fe.shakeDegrees);
    add("feel.shakeFade", fe.shakeFade);
    add("feel.shakeSlam", fe.shakeSlam);
    add("feel.shakeWave", fe.shakeWave);
    add("feel.hitstopFinisher", fe.hitstopFinisher);
    add("feel.shakeFinisher", fe.shakeFinisher);
    return f;
}

bool parseTuning(std::string_view text, Tuning& tuning, std::vector<std::string>& warnings, std::string& error) {
    const Json root = Json::parse(text, nullptr, false, true); // no exceptions, allow comments
    if (root.is_discarded() || !root.is_object()) {
        error = "not a valid JSON object";
        return false;
    }

    Tuning next = tuning;
    std::set<std::string> known;
    for (const TuningField& field : tuningFields(next)) {
        known.insert(field.key);
        const Json* value = find(root, field.key);
        if (value == nullptr) {
            continue;
        }
        if (field.f != nullptr) {
            if (value->is_number()) {
                *field.f = value->get<float>();
            } else {
                warnings.push_back(field.key + ": expected a number");
            }
        } else if (value->is_number_integer()) {
            *field.i = value->get<int>();
        } else {
            warnings.push_back(field.key + ": expected a whole number");
        }
    }

    std::vector<std::string> leaves;
    collectLeaves(root, "", leaves);
    for (const std::string& key : leaves) {
        if (!known.contains(key)) {
            warnings.push_back(key + ": unknown key (ignored)");
        }
    }

    tuning = std::move(next);
    return true;
}

bool loadTuning(const std::filesystem::path& path, Tuning& tuning, std::vector<std::string>& warnings,
                std::string& error) {
    const auto text = nu::readTextFile(path);
    if (!text) {
        error = "cannot read " + path.string();
        return false;
    }
    return parseTuning(*text, tuning, warnings, error);
}

std::string formatTuning(const Tuning& tuning) {
    Tuning copy = tuning;
    OrderedJson root = OrderedJson::object();
    for (const TuningField& field : tuningFields(copy)) {
        OrderedJson* node = &root;
        const std::vector<std::string> parts = splitKey(field.key);
        for (size_t i = 0; i + 1 < parts.size(); ++i) {
            node = &(*node)[parts[i]];
        }
        if (field.f != nullptr) {
            (*node)[parts.back()] = shortestDouble(*field.f);
        } else {
            (*node)[parts.back()] = *field.i;
        }
    }
    return root.dump(2) + "\n";
}

} // namespace nine
