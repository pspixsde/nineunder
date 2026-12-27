#include "swarm.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

constexpr float kPi = 3.14159265f;
constexpr float kGravity = 9.81f;
constexpr float kFall = 17.0f;       // m/s2, dead
constexpr float kFar = 6.5f;         // m: farther off than this it streams to him instead of circling
constexpr float kLow = 0.42f;        // m: its middle keeps so far off the ground
constexpr float kPastHim = 1.05f;    // m: a dart does not go through him, but round
constexpr float kLock = 0.62f;       // of the wind-up; after it the dive is aimed
constexpr float kLead = 0.16f;       // s of his own movement it aims ahead
constexpr float kDiveGiveUp = 0.85f; // s
constexpr float kRingTurn = 0.30f;   // radians/s
const nu::Vec3 kUp{0.0f, 1.0f, 0.0f};
const nu::Vec3 kMiddle{0.0f, kSwarmBody, 0.0f};

float roll(std::mt19937& rng, float from, float to) {
    return std::uniform_real_distribution<float>(from, to)(rng);
}

float wrap(float a) {
    return std::remainder(a, 2.0f * kPi);
}

nu::Vec3 unit(const nu::Vec3& v, const nu::Vec3& otherwise) {
    const float l = glm::length(v);
    return l > 1.0e-4f ? v / l : otherwise;
}

nu::Vec3 shorter(const nu::Vec3& v, float most) {
    const float l = glm::length(v);
    return l > most ? v * (most / l) : v;
}

nu::Vec3 facing(float yaw) {
    return {std::sin(yaw), 0.0f, std::cos(yaw)};
}

/// Its wings pull it towards the speed it wants, only so hard.
void pullTo(SwarmerState& s, const nu::Vec3& wanted, float thrust, float dt) {
    const nu::Vec3 step = shorter(wanted - s.velocity, thrust * dt);
    s.velocity += step;
    s.pull = step / dt;
}

void turnTo(float& yaw, const nu::Vec3& dir, float rate, float dt) {
    if (dir.x * dir.x + dir.z * dir.z < 1.0e-6f) {
        return;
    }
    const float off = wrap(std::atan2(dir.x, dir.z) - yaw);
    yaw = wrap(yaw + std::clamp(off * 13.0f, -rate, rate) * dt);
}

/// It leans into what pulls it about, late and a little too far.
void lean(SwarmerState& s, float yaw, float pitch, float dt) {
    const nu::Vec3 ahead = facing(yaw);
    const nu::Vec3 left{ahead.z, 0.0f, -ahead.x};
    const float bank = std::clamp(-0.36f * glm::dot(s.pull, left) / kGravity, -0.95f, 0.95f);
    const float nose = std::clamp(pitch + 0.17f * glm::dot(s.pull, ahead) / kGravity, -1.2f, 1.2f);
    constexpr float w = 2.0f * kPi * 3.3f;
    constexpr float damping = 2.0f * 0.5f * w;
    s.bankRate += (w * w * (bank - s.bank) - damping * s.bankRate) * dt;
    s.pitchRate += (w * w * (nose - s.pitch) - damping * s.pitchRate) * dt;
    s.bank += s.bankRate * dt;
    s.pitch += s.pitchRate * dt;
}

void enter(SwarmerState& s, SwarmMove move) {
    s.move = move;
    s.time = 0.0f;
}

/// Its next dart: to its place in the ring, on its way round him rather than through him.
void nextDart(SwarmerState& s, const nu::Vec3& at, const SwarmSense& sense, const SwarmTuning& t, std::mt19937& rng) {
    const nu::Vec3 from = at - sense.prey;
    const float now = std::atan2(from.x, from.z);
    const float bearing = now + std::clamp(wrap(s.bearing - now), -1.15f, 1.15f) + roll(rng, -0.16f, 0.16f);
    const float radius = std::max(kPastHim + 0.35f, t.ring * s.reach + roll(rng, -0.45f, 0.45f));
    s.spot = sense.prey + facing(bearing) * radius + kUp * (s.height + roll(rng, -0.22f, 0.22f));
    s.spot.y = std::max(s.spot.y, sense.ground + kLow + 0.1f);
    s.darting = true;
    s.hang = 0.55f;
}

void hover(SwarmerState& s, const nu::Vec3& at, const SwarmSense& sense, const SwarmTuning& t, std::mt19937& rng, float dt) {
    s.hang -= dt;
    const nu::Vec3 to = s.spot - at;
    const float left = glm::length(to);
    if (s.darting) {
        if (left < 0.30f || s.hang <= 0.0f) {
            s.darting = false;
            s.hang = roll(rng, 0.14f, 0.60f);
        }
        const nu::Vec3 wanted = unit(to, kUp) * std::min(t.dartSpeed, std::sqrt(2.0f * 0.75f * t.thrust * left)) * sense.speed;
        pullTo(s, wanted + sense.crowd * 0.08f, t.thrust, dt);
        return;
    }
    if (s.hang <= 0.0f || left > 1.6f) {
        nextDart(s, at, sense, t, rng);
    }
    s.spot += sense.preyVelocity * (0.55f * dt);
    const nu::Vec3 bob{0.22f * std::sin(5.1f * s.time + s.phase), 0.34f * std::sin(7.3f * s.time + 2.0f * s.phase), 0.22f * std::cos(4.3f * s.time + s.phase)};
    pullTo(s, (to * 3.2f + bob + sense.crowd * 0.12f + sense.preyVelocity * 0.55f) * sense.speed, 0.42f * t.thrust, dt);
}

/// On its way to him, or home: weaving, never in a straight line.
void stream(SwarmerState& s, const nu::Vec3& at, const nu::Vec3& goal, const SwarmSense& sense, float speed, const SwarmTuning& t, float dt) {
    const nu::Vec3 dir = unit(goal - at, facing(s.phase));
    const nu::Vec3 side = unit(glm::cross(kUp, dir), nu::Vec3{1.0f, 0.0f, 0.0f});
    const float near = glm::smoothstep(1.0f, 4.0f, glm::length(goal - at));
    const nu::Vec3 weave = side * (0.55f * std::sin(5.7f * s.time + s.phase)) + kUp * (0.30f * std::sin(8.1f * s.time + 2.3f * s.phase));
    pullTo(s, unit(dir + weave * near, dir) * speed * sense.speed + sense.crowd * 0.10f, 0.6f * t.thrust, dt);
}

nu::Vec3 nearestOf(const SwarmSense& sense, const nu::Vec3& at) {
    return {sense.prey.x, std::clamp(at.y, sense.prey.y - sense.preyHalf, sense.prey.y + sense.preyHalf), sense.prey.z};
}

} // namespace

void startSwarmer(SwarmerState& s, nu::Vec3& feet, float& yaw, const nu::Vec3& mouth, const nu::Vec3& way, float crawl, std::mt19937& rng) {
    const int nest = s.nest, hole = s.hole;
    const bool pays = s.pays;
    s = {};
    s.nest = nest;
    s.hole = hole;
    s.pays = pays;
    s.move = crawl > 0.0f ? SwarmMove::Crawl : SwarmMove::Emerge;
    s.crawl = crawl;
    s.mouth = mouth;
    s.way = way;
    s.phase = roll(rng, 0.0f, 2.0f * kPi);
    s.reach = roll(rng, 0.78f, 1.35f);
    s.height = roll(rng, -0.05f, 0.92f);
    s.bearing = roll(rng, -kPi, kPi);
    s.cooldown = roll(rng, 0.9f, 2.8f);
    yaw = std::atan2(way.x, way.z);
    if (crawl > 0.0f) {
        feet = mouth;
        return;
    }
    s.pitch = -std::asin(std::clamp(way.y, -1.0f, 1.0f));
    feet = mouth - way * 0.45f - kMiddle;
}

void killSwarmer(SwarmerState& s, std::mt19937& rng) {
    if (s.move == SwarmMove::Fall || s.move == SwarmMove::Lie) {
        return;
    }
    const bool flew = s.airborne();
    enter(s, SwarmMove::Fall);
    s.velocity.y += flew ? 1.4f : 2.2f; // the blow lifts it once more
    s.spin = roll(rng, 5.0f, 10.0f) * (roll(rng, -1.0f, 1.0f) < 0.0f ? -1.0f : 1.0f);
}

void bounceSwarmer(SwarmerState& s, const nu::Vec3& normal) {
    const float into = glm::dot(s.velocity, normal);
    if (into < 0.0f) {
        s.velocity -= normal * (1.35f * into);
    }
    s.hang = std::min(s.hang, 0.05f); // it wants to be somewhere else
    if (s.move == SwarmMove::Dive) {
        enter(s, SwarmMove::Fly);
        s.spot = nu::Vec3{0.0f};
    }
}

SwarmStep stepSwarmer(SwarmerState& s, nu::Vec3& feet, float& yaw, bool struck, const SwarmSense& sense, const SwarmBody& body,
                      const SwarmTuning& t, std::mt19937& rng, float dt) {
    SwarmStep out;
    s.time += dt;
    s.cooldown = std::max(0.0f, s.cooldown - dt * sense.speed);
    nu::Vec3 at = feet + kMiddle;
    const nu::Vec3 toHim = sense.prey - at;
    const float distance = glm::length(toHim);
    float nose = 0.0f;

    if (struck && s.airborne() && s.move != SwarmMove::Fall && s.move != SwarmMove::Emerge) { // batted away: it only has what the blow gave it
        if (s.move != SwarmMove::Home) {
            s.move = SwarmMove::Fly;
        }
        s.velocity.y -= 5.0f * dt;
        s.velocity *= std::exp(-2.6f * dt);
        s.pull = nu::Vec3{0.0f};
        s.darting = false;
        s.hang = 0.0f;
        s.spot = at;
    } else {
        switch (s.move) {
        case SwarmMove::Emerge: {
            if (s.time < kSwarmAirborne) { // squeezing out, in three shoves
                const float k = s.time / kSwarmAirborne;
                const float shove = k + 0.055f * std::sin(6.0f * kPi * k);
                const bool ground = s.crawl < 0.0f;
                at = ground ? s.mouth + kMiddle : s.mouth + s.way * glm::mix(-0.45f, 0.10f, shove);
                s.velocity = nu::Vec3{0.0f};
                feet = at - kMiddle;
                return out;
            }
            if (s.velocity == nu::Vec3{0.0f}) {
                s.velocity = s.way * roll(rng, 6.0f, 8.0f) + nu::Vec3{roll(rng, -1.0f, 1.0f), roll(rng, 0.4f, 1.8f), roll(rng, -1.0f, 1.0f)};
                out.tookOff = true;
                const nu::Vec3 from = at - sense.prey;
                s.bearing = std::atan2(from.x, from.z) + roll(rng, -1.4f, 1.4f);
            }
            pullTo(s, s.velocity * 0.75f + kUp * 0.8f, 0.35f * t.thrust, dt);
            if (s.time >= kSwarmEmerge) {
                enter(s, SwarmMove::Fly);
                s.spot = at + s.velocity * 0.2f;
                s.hang = 0.0f;
            }
            break;
        }
        case SwarmMove::Crawl:
            s.velocity = nu::Vec3{s.way.x, 0.0f, s.way.z} * (s.time < s.crawl ? kSwarmCrawlSpeed : 0.0f);
            at.x += s.velocity.x * dt;
            at.z += s.velocity.z * dt;
            at.y = sense.ground + kSwarmBody;
            feet = at - kMiddle;
            if (s.time > s.crawl + 0.35f) { // it sat there a moment
                enter(s, SwarmMove::Emerge);
                s.crawl = -1.0f; // off the ground
                s.mouth = feet;
                s.way = unit(s.way * 0.5f + kUp, kUp);
            }
            return out;
        case SwarmMove::Fly:
            if (sense.leave) {
                enter(s, SwarmMove::Home);
                break;
            }
            if (sense.detour) {
                stream(s, at, *sense.detour, sense, body.speed, t, dt);
                break;
            }
            if (distance > kFar) {
                const nu::Vec3 place = sense.prey + facing(s.bearing) * (t.ring * s.reach) + kUp * s.height;
                stream(s, at, place, sense, body.speed, t, dt);
                s.spot = at;
                s.hang = 0.0f;
                break;
            }
            if (sense.mayDive && s.cooldown <= 0.0f && distance < body.range && distance > 1.4f && at.y > sense.ground + 0.6f) {
                enter(s, SwarmMove::Rear);
                s.cooldown = body.interval * roll(rng, 0.8f, 1.25f);
                out.reared = true;
                break;
            }
            hover(s, at, sense, t, rng, dt);
            break;
        case SwarmMove::Rear: {
            const float k = s.time / body.windup;
            if (k < kLock) {
                s.aim = unit(nearestOf(sense, at) + sense.preyVelocity * kLead - at, facing(yaw));
            }
            const float back = 1.0f - glm::smoothstep(0.15f, 0.85f, k); // stops dead, hangs back, holds
            pullTo(s, (-s.aim * 2.4f + kUp * 1.5f) * back, 0.75f * t.thrust, dt);
            nose = 0.0f;
            if (k >= 1.0f) {
                enter(s, SwarmMove::Dive);
                s.velocity = s.aim * (0.45f * t.diveSpeed);
                out.dived = true;
            }
            break;
        }
        case SwarmMove::Dive: {
            const nu::Vec3 him = nearestOf(sense, at);
            const nu::Vec3 to = him - at;
            // It corrects a little, not enough to follow a sidestep.
            const float ahead = glm::dot(to, s.aim);
            if (ahead > 1.2f) {
                s.aim = unit(s.aim + (unit(to, s.aim) - s.aim) * std::min(1.0f, 1.6f * dt), s.aim);
            }
            pullTo(s, s.aim * t.diveSpeed * sense.speed, 1.7f * t.thrust, dt);
            nose = -0.85f * std::asin(std::clamp(s.aim.y, -1.0f, 1.0f));
            if (glm::length(to) - body.bite < glm::length(s.velocity) * kSwarmJaws) {
                enter(s, SwarmMove::Bite);
            } else if (ahead < -0.25f || s.time > kDiveGiveUp || at.y < sense.ground + kLow) { // past him: it swings out and climbs
                enter(s, SwarmMove::Fly);
                s.spot = at + s.velocity * 0.22f + kUp * 1.3f;
                s.darting = true;
                s.hang = 0.4f;
            }
            break;
        }
        case SwarmMove::Bite: {
            const float before = s.time - dt;
            const nu::Vec3 him = nearestOf(sense, at);
            if (before < kSwarmJaws && s.time >= kSwarmJaws) {
                out.bit = glm::distance(him, at) < body.bite + 0.28f;
                if (!out.bit) { // it bites air and flies on
                    enter(s, SwarmMove::Fly);
                    s.spot = at + s.velocity * 0.22f + kUp * 1.2f;
                    s.darting = true;
                    s.hang = 0.4f;
                    break;
                }
            }
            if (s.time < kSwarmJaws) {
                s.pull = nu::Vec3{0.0f};
            } else if (s.time < kSwarmLetGo) { // it hangs on him
                const nu::Vec3 hold = him - s.aim * (0.72f * body.bite) - at;
                s.velocity = sense.preyVelocity + hold * 14.0f;
                s.pull = nu::Vec3{0.0f};
            } else {
                if (before < kSwarmLetGo) { // kicks itself off
                    const nu::Vec3 side = unit(glm::cross(kUp, s.aim), nu::Vec3{1.0f, 0.0f, 0.0f});
                    s.velocity = -s.aim * 4.2f + kUp * 3.0f + side * (2.0f * std::sin(s.phase * 5.0f + 9.0f * s.cooldown));
                }
                pullTo(s, s.velocity * 0.4f, 0.22f * t.thrust, dt);
            }
            if (s.time >= kSwarmBite) {
                enter(s, SwarmMove::Fly);
                s.spot = at;
                s.hang = 0.0f;
            }
            break;
        }
        case SwarmMove::Home: {
            if (!sense.leave) {
                enter(s, SwarmMove::Fly);
                break;
            }
            const nu::Vec3 door = s.mouth + s.way * 0.9f;
            stream(s, at, sense.detour.value_or(door), sense, body.speed * 0.8f, t, dt);
            if (glm::distance(at, door) < 0.6f) {
                enter(s, SwarmMove::Enter);
                s.velocity = at;  // from here...
            }
            break;
        }
        case SwarmMove::Enter: {
            const float k = std::min(s.time / kSwarmEmerge, 1.0f);
            const nu::Vec3 from = s.velocity;
            const float slow = k * k * (3.0f - 2.0f * k);
            at = glm::mix(from, s.mouth - s.way * 0.45f, slow);
            turnTo(yaw, -s.way, 9.0f, dt);
            s.bank *= std::exp(-8.0f * dt);
            s.pitch += (std::asin(std::clamp(s.way.y, -1.0f, 1.0f)) - s.pitch) * std::min(1.0f, 8.0f * dt);
            feet = at - kMiddle;
            if (k >= 1.0f) {
                s.velocity = nu::Vec3{0.0f};
                enter(s, SwarmMove::Gone);
                out.left = true;
            }
            return out;
        }
        case SwarmMove::Fall: {
            s.velocity.y -= kFall * dt;
            s.velocity *= std::exp(-0.35f * dt);
            s.pull = nu::Vec3{0.0f};
            yaw = wrap(yaw + s.spin * dt);
            s.bank *= std::exp(-3.0f * dt);
            s.pitch *= std::exp(-3.0f * dt);
            at += s.velocity * dt;
            if (at.y - kSwarmBody <= sense.ground) {
                out.landed = true;
                out.impact = -s.velocity.y;
                at.y = sense.ground + kSwarmBody;
                s.velocity.y = 0.0f;
                enter(s, SwarmMove::Lie);
            }
            feet = at - kMiddle;
            return out;
        }
        case SwarmMove::Lie:
            s.velocity *= std::exp(-7.0f * dt); // it slides a little
            s.spin *= std::exp(-7.0f * dt);
            yaw = wrap(yaw + s.spin * dt);
            s.bank *= std::exp(-14.0f * dt);
            s.pitch *= std::exp(-14.0f * dt);
            at += nu::Vec3{s.velocity.x, 0.0f, s.velocity.z} * dt;
            at.y = sense.ground + kSwarmBody;
            feet = at - kMiddle;
            return out;
        case SwarmMove::Gone:
            return out;
        }
    }

    at += s.velocity * dt;
    if (at.y < sense.ground + kLow) {
        at.y = std::max(at.y, sense.ground + kSwarmBody);
        s.velocity.y = std::max(s.velocity.y, s.velocity.y < -2.5f ? -0.45f * s.velocity.y : 0.9f);
    }
    feet = at - kMiddle;

    const bool watches = s.attacking() || (s.move == SwarmMove::Fly && distance < kFar + 1.0f && !sense.detour);
    turnTo(yaw, watches ? (s.move == SwarmMove::Dive || s.move == SwarmMove::Bite ? s.aim : toHim) : s.velocity, s.attacking() ? 14.0f : 9.5f, dt);
    lean(s, yaw, nose, dt);
    return out;
}

void spreadRing(std::span<SwarmerState*> ring, float dt) {
    const size_t n = ring.size();
    const float room = 2.0f * kPi / static_cast<float>(std::max<size_t>(n, 1));
    for (size_t i = 0; i < n; ++i) {
        float push = 0.0f;
        for (size_t j = 0; j < n; ++j) {
            if (i == j) {
                continue;
            }
            const float off = wrap(ring[i]->bearing - ring[j]->bearing);
            if (std::abs(off) < room) {
                push += (off > 0.0f || (off == 0.0f && i > j) ? 1.0f : -1.0f) * (1.0f - std::abs(off) / room);
            }
        }
        ring[i]->drift = 1.6f * push * room * dt;
    }
    for (SwarmerState* s : ring) {
        s->bearing = wrap(s->bearing + s->drift + kRingTurn * dt);
    }
}

nu::Vec3 crowdPush(const nu::Vec3& at, std::span<const nu::Vec3> others) {
    constexpr float kRoom = 0.95f; // two spans' halves, nearly
    nu::Vec3 push{0.0f};
    for (const nu::Vec3& o : others) {
        const nu::Vec3 off = at - o;
        const float d = glm::length(off);
        if (d > 1.0e-3f && d < kRoom) {
            push += off / d * (34.0f * (1.0f - d / kRoom));
        }
    }
    return shorter(push, 60.0f);
}

nu::Mat4 swarmerLean(const SwarmerState& s) {
    return glm::translate(nu::Mat4{1.0f}, kMiddle) * glm::rotate(nu::Mat4{1.0f}, s.pitch, nu::Vec3{1.0f, 0.0f, 0.0f}) *
           glm::rotate(nu::Mat4{1.0f}, s.bank, nu::Vec3{0.0f, 0.0f, 1.0f}) * glm::translate(nu::Mat4{1.0f}, -kMiddle);
}

// ---- the nest

NestStep stepNest(NestState& n, const NestSense& sense, const SwarmTuning& t, std::mt19937& rng, float dt) {
    NestStep out;
    n.time += dt;
    n.next -= dt;
    if (n.shudder >= 0.0f && (n.shudder += dt) >= kNestShudder) {
        n.shudder = -1.0f;
    }
    for (float& g : n.gape) {
        if (g >= 0.0f && (g += dt) > 1.3f) {
            g = -1.0f;
        }
    }
    const auto some = [&](int most) { return std::max(1, std::uniform_int_distribution<int>(std::max(1, most - 1), std::max(1, most))(rng)); };
    if (!sense.alive) {
        const float before = n.dead;
        n.dead += dt;
        constexpr float kStill = 1.9f; // s after it burst: nothing moves any more, so he thinks
        if (before == 0.0f) {
            n.toCome = t.last > 0 ? some(t.last) : 0;
            n.next = kStill;
        } else if (n.toCome > 0 && n.next <= 0.0f) {
            --n.toCome;
            n.next = roll(rng, 0.35f, 0.8f);
            out.sends = out.crawls = true;
        }
        return out;
    }
    const bool near = sense.distance < sense.wakes || sense.hurt;
    switch (n.mood) {
    case NestMood::Asleep:
        if (near) {
            n.mood = NestMood::Waking;
            n.time = 0.0f;
            n.shudder = -1.0f;
            n.toCome = std::max(1, t.burst - sense.out);
            n.next = kNestTear;
            n.pours = true;
            out.woke = true;
        }
        return out;
    case NestMood::Waking:
        out.tore = n.time - dt < kNestTear && n.time >= kNestTear;
        if (n.time >= kNestWake) {
            n.mood = NestMood::Awake;
            n.time = 0.0f;
        }
        break;
    case NestMood::Awake:
        n.away = sense.distance > t.leash && !sense.hurt ? n.away + dt : 0.0f;
        if (n.away > t.forget) {
            n = {};
            n.first = false;
            n.body = 1;
            out.slept = true;
            return out;
        }
        break;
    }
    if (n.next > 0.0f) {
        return out;
    }
    if (n.toCome <= 0) { // the next few
        n.toCome = some(t.follow);
        n.first = n.pours = false;
    }
    if (sense.out >= t.alive) {
        n.next = 0.6f;
        return out;
    }
    out.sends = true;
    out.pays = n.first;
    --n.toCome;
    n.next = n.toCome > 0 ? (n.pours ? t.burstSeconds / static_cast<float>(std::max(1, t.burst)) * roll(rng, 0.6f, 1.4f) : roll(rng, 0.18f, 0.45f))
                          : t.followEvery * roll(rng, 0.8f, 1.2f);
    return out;
}

int pickHole(const NestState& n, const nu::Vec3& toHim, std::mt19937& rng) {
    std::array<float, kNestHoles> odds{};
    float sum = 0.0f;
    const nu::Vec3 dir = unit(nu::Vec3{toHim.x, 0.0f, toHim.z}, nu::Vec3{0.0f, 0.0f, 1.0f});
    for (size_t k = 0; k < kNestHoles; ++k) {
        const NestHole& h = kNestHoleTable[k];
        if (h.wide < 0.14f || (n.gape[k] >= 0.0f && n.gape[k] < kSwarmEmerge)) {
            continue; // too narrow for one, or one is in it
        }
        odds[k] = 0.35f + std::max(0.0f, glm::dot(h.out, dir));
        sum += odds[k];
    }
    float at = roll(rng, 0.0f, 1.0f) * sum;
    for (size_t k = 0; k < kNestHoles; ++k) {
        if (odds[k] > 0.0f && (at -= odds[k]) <= 0.0f) {
            return static_cast<int>(k);
        }
    }
    return -1;
}

float holeGape(float seconds) {
    if (seconds < 0.0f) {
        return 1.0f;
    }
    if (seconds < kSwarmAirborne) { // it strains, in the same three shoves
        const float k = seconds / kSwarmAirborne;
        return 1.0f + 0.30f * k * k + 0.05f * std::sin(6.0f * kPi * k) * k;
    }
    const float t = seconds - kSwarmAirborne; // and snaps to behind it
    return 1.0f + 0.30f * std::exp(-t / 0.13f) * std::cos(2.0f * kPi * 3.1f * t);
}

void shakeNest(NestState& n) {
    if (n.mood == NestMood::Awake && (n.shudder < 0.0f || n.shudder > 0.42f)) { // by then the last one has died down
        n.shudder = 0.0f;
    }
}

} // namespace nine
