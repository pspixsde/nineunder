#include "ability_fx.hpp"

#include "game_math.hpp"
#include "procgen.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

constexpr size_t kMaxFlames = 640;
constexpr size_t kMaxSparks = 1100;
constexpr size_t kMaxChunks = 260;
constexpr size_t kMaxSmoke = 60;
constexpr size_t kMaxTracks = 4;
constexpr size_t kMaxPits = 24;
constexpr float kPourSeconds = 0.75f; // the jets of the eruption

constexpr float kTrackStep = 0.55f;    // m between the points of a slide's track
constexpr float kTrackCharHold = 1.6f; // s the char lies there after the last glow ...
constexpr float kTrackCharFade = 1.8f; // ... and takes to go
constexpr nu::Vec3 kUp{0.0f, 1.0f, 0.0f};

/// A spark as it cools, `heat` 1..0: yellow-white, orange, dull red.
nu::Vec3 sparkColor(float heat) {
    const float h = std::clamp(heat, 0.0f, 1.0f);
    return nu::Vec3{1.0f, 0.05f + 0.50f * h * h, 0.004f + 0.18f * h * h * h * h} * (0.15f + 19.0f * h * h * h);
}

/// Two unit vectors square to `axis` and to each other.
void across(const nu::Vec3& axis, nu::Vec3& a, nu::Vec3& b) {
    a = glm::normalize(glm::cross(std::abs(axis.y) < 0.9f ? kUp : nu::Vec3{1.0f, 0.0f, 0.0f}, axis));
    b = glm::cross(axis, a);
}

/// A broken stone: a ball cut by random planes. Flat faces, unit size.
void buildRock(int seed, std::vector<nu::Vertex>& v, std::vector<uint32_t>& indices) {
    constexpr int kCuts = 13;
    std::array<nu::Vec4, kCuts> cuts{};
    for (int k = 0; k < kCuts; ++k) {
        const float y = 1.0f - 2.0f * (static_cast<float>(k) + 0.5f) / static_cast<float>(kCuts);
        const float a = 2.4f * static_cast<float>(k) + procgen::range(seed * 31 + k, 811, -0.5f, 0.5f);
        const float flat = std::sqrt(1.0f - y * y);
        const nu::Vec3 n = glm::normalize(nu::Vec3{flat * std::cos(a), y, flat * std::sin(a)});
        cuts[static_cast<size_t>(k)] = nu::Vec4{n, procgen::range(seed * 31 + k, 812, 0.52f, 0.92f)};
    }
    const auto surface = [&](const nu::Vec3& d) {
        float r = 1.0f;
        for (const nu::Vec4& c : cuts) {
            const float along = glm::dot(d, nu::Vec3{c});
            if (along > 1.0e-3f) {
                r = std::min(r, c.w / along);
            }
        }
        return d * r;
    };
    const auto triangle = [&](const nu::Vec3& a, const nu::Vec3& b, const nu::Vec3& c) {
        const nu::Vec3 cross = glm::cross(b - a, c - a);
        if (glm::length(cross) < 1.0e-7f) {
            return;
        }
        for (const nu::Vec3& p : {a, b, c}) {
            indices.push_back(static_cast<uint32_t>(v.size()));
            v.push_back({p, glm::normalize(cross), {0.0f, 0.0f}});
        }
    };
    // An octahedron's faces, each split into a grid.
    constexpr int kSplit = 5;
    for (int face = 0; face < 8; ++face) {
        const float sx = face & 1 ? -1.0f : 1.0f;
        const float sy = face & 2 ? -1.0f : 1.0f;
        const float sz = face & 4 ? -1.0f : 1.0f;
        const bool flip = sx * sy * sz < 0.0f;
        const auto at = [&](int i, int j) {
            const float a = static_cast<float>(i) / kSplit;
            const float b = static_cast<float>(j) / kSplit;
            return surface(glm::normalize(nu::Vec3{sx * a, sy * b, sz * (1.0f - a - b)}));
        };
        for (int i = 0; i < kSplit; ++i) {
            for (int j = 0; i + j < kSplit; ++j) {
                const auto add = [&](const nu::Vec3& a, const nu::Vec3& b, const nu::Vec3& c) {
                    flip ? triangle(a, c, b) : triangle(a, b, c);
                };
                add(at(i, j), at(i + 1, j), at(i, j + 1));
                if (i + j + 1 < kSplit) {
                    add(at(i + 1, j), at(i + 1, j + 1), at(i, j + 1));
                }
            }
        }
    }
}

/// The sheath of fire: a drop about Z, nose at +1, tail at -2.6, widest radius 1. uv.y = 0 nose .. 1 tail.
void buildSheath(std::vector<nu::Vertex>& v, std::vector<uint32_t>& indices) {
    constexpr int kRings = 18;
    constexpr int kSides = 24;
    const auto radius = [](float t) { return std::sqrt(t) * std::pow(1.0f - t, 0.9f) / 0.401f; };
    for (int i = 0; i <= kRings; ++i) {
        const float t = std::clamp(static_cast<float>(i) / kRings, 0.002f, 0.998f);
        const float slope = (radius(t + 0.001f) - radius(t - 0.001f)) / 0.0072f; // dr / d(-z)
        for (int j = 0; j <= kSides; ++j) {
            const float a = 6.2831853f * static_cast<float>(j) / kSides;
            const nu::Vec3 out{std::cos(a), std::sin(a), 0.0f};
            nu::Vertex p{};
            p.position = out * radius(t) + nu::Vec3{0.0f, 0.0f, 1.0f - 3.6f * t};
            p.normal = glm::normalize(out + nu::Vec3{0.0f, 0.0f, slope});
            p.uv = {static_cast<float>(j) / kSides, t};
            v.push_back(p);
        }
    }
    for (int i = 0; i < kRings; ++i) {
        for (int j = 0; j < kSides; ++j) {
            const auto a = static_cast<uint32_t>(i * (kSides + 1) + j);
            const uint32_t b = a + kSides + 1;
            indices.insert(indices.end(), {a, b, a + 1, a + 1, b, b + 1});
        }
    }
}

nu::DrawItem rockDraw(const nu::GpuMesh& mesh, const nu::Mat4& transform, float heat) {
    nu::DrawItem d;
    d.mesh = &mesh;
    d.transform = transform;
    d.material.emissive = {0.0f, 0.0f, 0.0f, std::clamp(heat, 0.0f, 1.0f)};
    d.material.mapFlags = nu::kMapLava;
    d.material.roughness = 1.0f;
    d.castShadow = false;
    return d;
}

template <typename T> void age(std::vector<T>& all, float dt) {
    for (T& p : all) {
        p.age += dt;
    }
    std::erase_if(all, [](const T& p) { return p.age >= p.lifetime; });
}

} // namespace

void AbilityFx::create(nu::MeshFactory& factory) {
    std::vector<nu::Vertex> v;
    std::vector<uint32_t> indices;
    for (size_t i = 0; i < rocks_.size(); ++i) {
        v.clear();
        indices.clear();
        buildRock(static_cast<int>(i) + 1, v, indices);
        rocks_[i] = factory.create(v, indices);
    }
    v.clear();
    indices.clear();
    buildSheath(v, indices);
    sheath_ = factory.create(v, indices);
    createShell(factory);
}

void AbilityFx::destroy(nu::MeshFactory& factory) {
    for (nu::GpuMesh& rock : rocks_) {
        factory.destroy(rock);
    }
    factory.destroy(sheath_);
    for (nu::GpuMesh& shell : shells_) {
        factory.destroy(shell);
    }
    for (nu::GpuMesh& splinter : splinters_) {
        factory.destroy(splinter);
    }
}

void AbilityFx::reset() {
    barrier_ = Barrier{};
    flames_.clear();
    sparks_.clear();
    chunks_.clear();
    smoke_.clear();
    wakes_.clear();
    tracks_.clear();
    pits_.clear();
    pouring_ = 0.0f;
}

void AbilityFx::addFlame(const Flame& flame) {
    if (flames_.size() < kMaxFlames) {
        flames_.push_back(flame);
        flames_.back().seed = 71.0f * unit();
    }
}

void AbilityFx::addSpark(const Spark& spark) {
    if (sparks_.size() < kMaxSparks) {
        sparks_.push_back(spark);
    }
}

void AbilityFx::addChunk(const Chunk& chunk) {
    if (chunks_.size() < kMaxChunks) {
        chunks_.push_back(chunk);
        chunks_.back().mesh = static_cast<int>(unit() * 3.99f);
    }
}

void AbilityFx::addSmoke(const Smoke& smoke) {
    if (smoke_.size() < kMaxSmoke) {
        smoke_.push_back(smoke);
        smoke_.back().seed = 53.0f * unit();
    }
}

nu::Vec3 AbilityFx::anywhere() {
    const float y = spread();
    const float a = 6.2831853f * unit();
    const float flat = std::sqrt(1.0f - y * y);
    return {flat * std::cos(a), y, flat * std::sin(a)};
}

void AbilityFx::update(float dt) {
    age(flames_, dt);
    age(sparks_, dt);
    age(chunks_, dt);
    age(smoke_, dt);
    for (Flame& f : flames_) {
        f.velocity *= std::exp(-f.drag * dt);
        f.velocity.y += f.rise * dt;
        f.position += f.velocity * dt;
    }
    for (Spark& s : sparks_) {
        s.velocity *= std::exp(-1.6f * dt);
        s.velocity.y -= 9.0f * dt;
        s.position += s.velocity * dt;
        if (s.position.y < s.floor && s.velocity.y < 0.0f) { // skips once or twice, losing most of it
            s.position.y = s.floor;
            s.velocity = {s.velocity.x * 0.55f, -0.35f * s.velocity.y, s.velocity.z * 0.55f};
        }
    }
    for (Chunk& c : chunks_) {
        if (c.rooted) {
            continue;
        }
        c.velocity.y -= 17.0f * dt;
        c.position += c.velocity * dt;
        c.angle += c.spin * dt;
        if (c.position.y < c.floor + 0.35f * c.size && c.velocity.y < 0.0f) {
            c.position.y = c.floor + 0.35f * c.size;
            c.velocity = {c.velocity.x * 0.45f, c.velocity.y < -1.5f ? -0.3f * c.velocity.y : 0.0f, c.velocity.z * 0.45f};
            c.spin *= 0.4f;
        }
    }
    for (Smoke& s : smoke_) {
        s.velocity *= std::exp(-1.8f * dt);
        s.velocity.y += 0.9f * dt;
        s.position += s.velocity * dt;
    }
    for (Wake& w : wakes_) {
        for (Wake::Point& p : w.points) {
            p.age += dt;
            p.position += p.drift * dt;
        }
        std::erase_if(w.points, [&](const Wake::Point& p) { return p.age >= w.lifetime; });
    }
    std::erase_if(wakes_, [](const Wake& w) { return w.points.empty(); });
    burnTrack(dt);
    for (Pit& p : pits_) {
        p.age += dt;
    }
    std::erase_if(pits_, [](const Pit& p) { return p.age > p.seconds + kTrackCharHold + kTrackCharFade; });
}

// ---- Shots ---------------------------------------------------------------------------------------

int AbilityFx::launch(const nu::Vec3& at, const nu::Vec3& direction, const nu::Vec3& carried, float power) {
    Wake wake;
    wake.id = nextWake_++;
    wake.width = 0.34f * std::sqrt(power);
    wake.lifetime = 0.34f + 0.12f * power;
    wake.points.push_back({at, direction * 1.6f + carried * 0.5f, 0.0f, 0.0f});
    wakes_.push_back(wake);

    // It is torn out of his claw: a spout of fire along the shot, sparks flung after it.
    for (int i = 0; i < 9; ++i) {
        const float ahead = unit();
        Flame f;
        f.position = at + direction * (0.55f * ahead) + anywhere() * 0.07f;
        f.velocity = carried + direction * (3.0f + 9.0f * ahead) + anywhere() * 1.1f;
        f.axis = glm::normalize(direction + anywhere() * 0.35f);
        f.lifetime = 0.09f + 0.11f * unit();
        f.size = (0.20f - 0.08f * ahead) * std::sqrt(power);
        f.stretch = 1.9f + 0.8f * unit();
        f.drag = 7.0f;
        f.brightness = 1.35f;
        addFlame(f);
    }
    for (int i = 0; i < 16; ++i) {
        Spark s;
        s.position = at;
        s.velocity = carried + direction * (5.0f + 9.0f * unit()) + anywhere() * (1.2f + 2.6f * unit());
        s.lifetime = 0.16f + 0.30f * unit();
        s.size = 0.005f + 0.007f * unit();
        addSpark(s);
    }
    return wake.id;
}

void AbilityFx::extendWake(int id, const nu::Vec3& at) {
    const auto wake = std::find_if(wakes_.begin(), wakes_.end(), [id](const Wake& w) { return w.id == id; });
    if (wake == wakes_.end() || wake->points.empty()) {
        return;
    }
    const Wake::Point last = wake->points.back();
    const nu::Vec3 step = at - last.position;
    const float length = glm::length(step);
    if (length < 0.05f) {
        return;
    }
    const nu::Vec3 direction = step / length;
    nu::Vec3 a;
    nu::Vec3 b;
    across(direction, a, b);
    // The wake is stirred: each stretch drifts its own way, so it never hangs there as a ruled line.
    const nu::Vec3 drift = glm::mix(last.drift, (a * spread() + b * spread()) * 1.1f + kUp * 0.35f + direction * 1.6f, 0.35f);
    wake->points.push_back({at, drift, 0.0f, last.along + length});
    for (int i = 0; i < 2; ++i) { // it sheds sparks sideways
        const float turn = 6.2831853f * unit();
        Spark s;
        s.position = glm::mix(last.position, at, unit());
        s.velocity = direction * (4.0f + 9.0f * unit()) + (a * std::cos(turn) + b * std::sin(turn)) * (0.8f + 2.4f * unit());
        s.lifetime = 0.20f + 0.45f * unit() * unit();
        s.size = 0.005f + 0.007f * unit();
        addSpark(s);
    }
}

int AbilityFx::beginStreak(const nu::Vec3& at, float width, float seconds) {
    Wake wake;
    wake.id = nextWake_++;
    wake.width = width;
    wake.lifetime = seconds;
    wake.streak = true;
    wake.points.push_back({at, nu::Vec3{0.0f}, 0.0f, 0.0f});
    wakes_.push_back(wake);
    return wake.id;
}

void AbilityFx::extendStreak(int id, const nu::Vec3& at, float age) {
    const auto wake = std::find_if(wakes_.begin(), wakes_.end(), [id](const Wake& w) { return w.id == id; });
    if (wake == wakes_.end() || wake->points.empty()) {
        return;
    }
    const Wake::Point last = wake->points.back();
    const nu::Vec3 step = at - last.position;
    const float length = glm::length(step);
    if (length < 0.15f) { // the blade has all but stopped: a stub would stand across the arc
        return;
    }
    wake->points.push_back({at, nu::Vec3{0.0f}, age, last.along + length});
    Spark s; // flung off the edge
    s.position = glm::mix(last.position, at, unit());
    s.velocity = step / length * (6.0f + 12.0f * unit()) + anywhere() * 1.6f;
    s.lifetime = 0.18f + 0.35f * unit() * unit();
    s.size = 0.006f + 0.008f * unit();
    addSpark(s);
}

void AbilityFx::shedFire(const nu::Vec3& at, const nu::Vec3& velocity, float dt) {
    const nu::Vec3 direction = glm::normalize(velocity);
    constexpr int kPuffs = 3;
    for (int i = 0; i < kPuffs; ++i) {
        Flame f;
        f.position = at - velocity * (dt * static_cast<float>(i) / kPuffs) - direction * 0.18f + anywhere() * 0.05f;
        f.velocity = direction * 2.2f + anywhere() * 0.7f;
        f.axis = glm::normalize(anywhere() * 0.35f - direction);
        f.lifetime = 0.26f + 0.24f * unit();
        f.size = 0.17f + 0.07f * unit();
        f.stretch = 1.5f + 0.5f * unit();
        f.drag = 4.0f;
        f.rise = 2.0f;
        f.brightness = 0.95f;
        addFlame(f);
    }
    if (unit() < 0.5f) {
        Spark s;
        s.position = at;
        s.velocity = direction * 3.0f + anywhere() * 2.2f;
        s.lifetime = 0.25f + 0.45f * unit();
        s.size = 0.005f + 0.007f * unit();
        addSpark(s);
    }
}

void AbilityFx::appendShot(const SpriteView& view, const nu::Vec3& at, const nu::Vec3& direction, float power, int id, float time,
                           std::vector<nu::DrawItem>& out) const {
    const float size = 0.17f * std::pow(power, 0.6f);
    const float seed = 7.31f * static_cast<float>(id % 97);
    nu::Vec3 a;
    nu::Vec3 b;
    across(direction, a, b);
    const nu::Mat4 flight{nu::Vec4{a, 0.0f}, nu::Vec4{b, 0.0f}, nu::Vec4{direction, 0.0f}, nu::Vec4{at, 1.0f}};

    const nu::Vec3 tumble = glm::normalize(nu::Vec3{std::sin(seed), 0.6f, std::cos(seed)});
    out.push_back(rockDraw(rocks_[static_cast<size_t>(id % 4)],
                           flight * glm::rotate(nu::Mat4{1.0f}, time * 17.0f + seed, tumble) * glm::scale(nu::Mat4{1.0f}, nu::Vec3{size, size * 0.85f, size * 1.15f}),
                           1.0f));
    const auto sheath = [&](float radius, float length, float brightness, float alpha, float swirl, float torn, float s) {
        nu::DrawItem d;
        d.mesh = &sheath_;
        d.transform = flight * glm::scale(nu::Mat4{1.0f}, nu::Vec3{radius, radius, length});
        d.material.baseColor = {0.0f, 0.0f, 0.0f, alpha};
        d.material.emissive = {brightness, brightness, brightness, s};
        d.material.rim = {swirl, torn, 0.0f, 0.0f};
        d.material.mapFlags = nu::kMapFireSheath;
        d.blend = nu::BlendMode::Alpha;
        d.castShadow = false;
        out.push_back(d);
    };
    sheath(size * 1.70f, size * 2.3f, 0.9f, 0.80f, 0.7f, 1.0f, seed);
    sheath(size * 1.22f, size * 1.45f, 1.5f, 0.90f, -0.9f, 0.7f, seed + 19.0f);
    // Tongues licking out all round and torn back: seen from behind they break up its outline.
    constexpr int kTongues = 8;
    for (int k = 0; k < kTongues; ++k) {
        const float turn = time * (6.0f + 1.3f * static_cast<float>(k % 3)) + seed + static_cast<float>(k) * 0.37f;
        const float t = turn - std::floor(turn);
        const int each = id * 13 + k + 29 * static_cast<int>(std::floor(turn));
        const float angle = 6.2831853f * (static_cast<float>(k) / kTongues + 0.35f * procgen::hash01(each, 821));
        const nu::Vec3 side = a * std::cos(angle) + b * std::sin(angle);
        const float reach = procgen::range(each, 822, 0.7f, 1.35f);
        const nu::Vec3 lies = glm::normalize(side * 1.15f - direction * 0.9f);
        appendFire(view, at + side * (size * (0.95f + 1.3f * t) * reach) - direction * (size * 2.4f * t), lies, size * 1.7f,
                   size * 3.6f * reach, 1.15f, 0.85f * std::min(1.0f, t * 6.0f), t, seed + 3.7f * static_cast<float>(each % 50), out, false);
    }
}

void AbilityFx::burst(const nu::Vec3& at, const nu::Vec3& normal, float power, bool body, float floor) {
    const nu::Vec3 n = glm::normalize(normal);
    const float big = std::sqrt(power);
    const auto away = [&](float narrow) { return glm::normalize(anywhere() + n * narrow); };
    const int flames = body ? 11 : 16;
    for (int i = 0; i < flames; ++i) { // it splashes: quick fire thrown out across and off what it hit
        const nu::Vec3 d = away(0.9f);
        Flame f;
        f.position = at + n * 0.08f + d * (0.12f * big);
        f.velocity = d * ((4.5f + 7.0f * unit()) * big);
        f.axis = glm::normalize(d + kUp * 0.25f);
        f.lifetime = (body ? 0.14f : 0.20f) + 0.17f * unit();
        f.size = (0.24f + 0.20f * unit()) * big * (body ? 0.85f : 1.0f);
        f.clearAim = false; // it lands right under the crosshair; it is gone before it hides anything
        f.stretch = 1.35f + 0.7f * unit();
        f.drag = 8.5f;
        f.rise = 7.0f;
        f.brightness = 1.35f;
        addFlame(f);
    }
    for (int i = 0; i < (body ? 34 : 38); ++i) {
        Spark s;
        s.position = at + n * 0.05f;
        const float quick = unit();
        s.velocity = away(0.7f) * ((3.0f + 11.0f * quick * quick) * big) + kUp * 1.5f;
        s.lifetime = 0.22f + 0.75f * unit() * unit();
        s.size = 0.005f + 0.011f * unit() * unit();
        s.floor = floor;
        addSpark(s);
    }
    for (int i = 0; i < (body ? 4 : 7); ++i) { // what is left of the clot
        Chunk c;
        c.position = at + n * 0.08f;
        c.velocity = away(1.0f) * ((2.2f + 3.6f * unit()) * big) + kUp * 1.8f;
        c.axis = anywhere();
        c.spin = 9.0f + 12.0f * unit();
        c.lifetime = 0.55f + 0.75f * unit();
        c.cooling = c.lifetime * 0.9f;
        c.size = (0.022f + 0.045f * unit() * unit()) * big;
        c.floor = floor;
        addChunk(c);
    }
    for (int i = 0; i < (body ? 1 : 3); ++i) {
        Smoke s;
        s.position = at + n * (0.15f + 0.2f * unit());
        s.velocity = n * (0.7f + 0.7f * unit()) + anywhere() * 0.4f + kUp * 0.4f;
        s.lifetime = 0.8f + 0.7f * unit();
        s.size = (0.55f + 0.35f * unit()) * big;
        s.density = 0.40f;
        addSmoke(s);
    }
}

// ---- The slide's track ---------------------------------------------------------------------------

float AbilityFx::heatAt(float seconds, float age) {
    // Open melt at first, then crust over glowing cracks for as long as it still burns whoever stands in it.
    const float t = age / std::max(seconds, 0.1f);
    const float fresh = std::exp(-age / 0.55f);
    return std::max(0.0f, (0.62f - 0.34f * t) * (1.0f - glm::smoothstep(0.86f, 1.06f, t)) + 0.45f * fresh);
}

float AbilityFx::charAt(float seconds, float age) {
    const float over = age - seconds - kTrackCharHold;
    return std::min(1.0f, age / 0.07f) * (1.0f - std::clamp(over / kTrackCharFade, 0.0f, 1.0f));
}

void AbilityFx::beginTrack(float halfWidth, float seconds) {
    endTrack();
    if (tracks_.size() >= kMaxTracks) {
        tracks_.erase(tracks_.begin());
    }
    Track track;
    track.halfWidth = halfWidth;
    track.seconds = seconds;
    track.seed = 40.0f * unit();
    tracks_.push_back(track);
}

void AbilityFx::endTrack() {
    if (tracks_.empty() || !tracks_.back().open) {
        return;
    }
    Track& track = tracks_.back();
    track.open = false;
    if (!track.points.empty() && glm::length(track.tip - track.points.back().position) > 0.1f) {
        track.points.push_back({track.tip, 0.0f});
    }
}

void AbilityFx::extendTrack(const nu::Vec3& feet, const nu::Vec3& direction) {
    if (tracks_.empty() || !tracks_.back().open) {
        return;
    }
    Track& track = tracks_.back();
    track.tip = feet;
    if (track.points.empty()) {
        track.points.push_back({feet, 0.0f});
        return;
    }
    nu::Vec3 last = track.points.back().position;
    while (glm::length(feet - last) >= kTrackStep) {
        last += glm::normalize(feet - last) * kTrackStep;
        track.points.push_back({last, 0.0f});
        heave(last, direction, track.halfWidth, track.seconds);
    }
    // His claw and his heels cut the stone: a spray of melt and sparks thrown up behind him.
    const nu::Vec3 side = glm::normalize(glm::cross(direction, kUp));
    for (int i = 0; i < 7; ++i) {
        const float edge = spread();
        Spark s;
        s.position = feet + side * (0.5f * edge * track.halfWidth) + kUp * 0.05f;
        s.velocity = -direction * (1.0f + 5.0f * unit()) + side * (edge * 3.6f + spread()) + kUp * (1.8f + 5.2f * unit());
        s.lifetime = 0.35f + 0.7f * unit() * unit();
        s.size = 0.006f + 0.012f * unit() * unit();
        s.floor = feet.y;
        addSpark(s);
    }
    for (int i = 0; i < 2; ++i) { // the fire stands along the edges: down the middle one sees the melt
        const float edge = (unit() < 0.5f ? -1.0f : 1.0f) * std::sqrt(unit());
        Flame f;
        f.position = feet + side * (0.85f * edge * track.halfWidth) + kUp * 0.10f;
        f.velocity = direction * (2.5f * unit()) + side * (edge * 1.8f) + kUp * (0.8f + 1.6f * unit());
        f.axis = glm::normalize(kUp + side * (0.7f * edge) - direction * 0.5f);
        f.lifetime = 0.22f + 0.22f * unit();
        f.size = 0.16f + 0.14f * unit();
        f.stretch = 1.5f + 0.6f * unit();
        f.brightness = 1.15f;
        addFlame(f);
    }
    if (unit() < 0.45f) {
        Chunk c;
        c.position = feet + side * (spread() * 0.5f * track.halfWidth) + kUp * 0.08f;
        c.velocity = -direction * (0.5f + 2.0f * unit()) + side * (spread() * 2.4f) + kUp * (2.5f + 2.6f * unit());
        c.axis = anywhere();
        c.spin = 8.0f + 9.0f * unit();
        c.lifetime = 1.0f + 0.8f * unit();
        c.cooling = 0.9f;
        c.size = 0.03f + 0.07f * unit() * unit();
        c.floor = feet.y;
        addChunk(c);
    }
}

void AbilityFx::heave(const nu::Vec3& at, const nu::Vec3& direction, float halfWidth, float seconds) {
    const nu::Vec3 side = glm::normalize(glm::cross(direction, kUp));
    for (const float edge : {-1.0f, 1.0f}) {
        const int pieces = 1 + static_cast<int>(unit() * 2.6f);
        for (int i = 0; i < pieces; ++i) { // broken ground pushed up along both lips of the furrow
            const float grand = unit() * unit() * unit(); // rubble, and now and then a slab
            Chunk c;
            c.rooted = true;
            c.position = at + direction * (spread() * 0.28f) + side * (edge * halfWidth * (0.62f + 0.36f * unit()));
            c.axis = glm::normalize(direction * (edge * 1.0f) + side * (0.5f * spread()) + kUp * (0.5f * spread()));
            c.angle = 0.25f + 0.75f * unit(); // tipped outward
            c.spin = 6.2831853f * unit();     // which way round it lies
            c.shape = {0.9f + 0.5f * unit(), 0.45f + 0.35f * unit(), 0.8f + 0.6f * unit()};
            c.size = 0.07f + 0.08f * unit() + 0.30f * grand;
            c.lifetime = seconds + kTrackCharHold + kTrackCharFade * (0.2f + 0.5f * unit());
            c.cooling = seconds * (0.5f + 0.4f * unit());
            c.heat = 0.75f;
            c.floor = at.y;
            addChunk(c);
        }
    }
}

void AbilityFx::burnTrack(float dt) {
    for (Track& track : tracks_) {
        for (Track::Point& p : track.points) {
            p.age += dt;
            const float heat = heatAt(track.seconds, p.age);
            if (heat <= 0.02f) {
                continue;
            }
            // Low fire feeds on it while it is hot, thinning out to a flicker here and there.
            const float fresh = std::exp(-p.age / 0.8f);
            const nu::Vec3 somewhere{0.8f * track.halfWidth * spread(), 0.0f, 0.8f * track.halfWidth * spread()};
            if (unit() < dt * (2.0f * heat + 5.5f * fresh)) {
                Flame f;
                f.position = p.position + somewhere * 0.75f + kUp * 0.10f;
                f.velocity = kUp * (0.35f + 0.5f * unit());
                f.axis = glm::normalize(kUp + anywhere() * 0.25f);
                f.lifetime = 0.35f + 0.35f * unit();
                f.size = (0.11f + 0.10f * unit()) * (0.8f + 0.9f * fresh);
                f.stretch = 1.5f + 0.9f * unit();
                f.rise = 1.6f;
                f.drag = 1.5f;
                addFlame(f);
            }
            if (unit() < dt * (1.4f * heat + 2.5f * fresh)) {
                Spark s;
                s.position = p.position + somewhere + kUp * 0.05f;
                s.velocity = anywhere() * 0.5f + kUp * (1.8f + 2.8f * unit());
                s.lifetime = 0.5f + 0.7f * unit();
                s.size = 0.004f + 0.006f * unit();
                s.floor = p.position.y;
                addSpark(s);
            }
            if (unit() < dt * 0.55f) {
                Smoke s;
                s.position = p.position + somewhere + kUp * 0.3f;
                s.velocity = kUp * 0.45f + anywhere() * 0.12f;
                s.lifetime = 1.4f + 1.2f * unit();
                s.size = 0.75f + 0.5f * unit();
                s.density = 0.30f;
                addSmoke(s);
            }
        }
    }
    std::erase_if(tracks_, [](const Track& track) {
        return !track.open && (track.points.empty() || track.points.back().age > track.seconds + kTrackCharHold + kTrackCharFade);
    });
}

// ---- The ultimate --------------------------------------------------------------------------------

void AbilityFx::scorch(const nu::Vec3& at, float halfWidth, float seconds) {
    if (pits_.size() >= kMaxPits) {
        // The great scorch of the eruption outlives the footprints that follow it.
        pits_.erase(std::min_element(pits_.begin(), pits_.end(), [](const Pit& a, const Pit& b) { return a.halfWidth < b.halfWidth; }));
    }
    pits_.push_back({at, halfWidth, seconds, 40.0f * unit(), 0.0f});
}

void AbilityFx::gather(const nu::Vec3& core, float t, float dt) {
    for (int i = 0; i < 5; ++i) {
        const nu::Vec3 from = anywhere() * (1.4f + 1.5f * unit());
        Spark s;
        s.position = core + from;
        s.lifetime = 0.16f + 0.12f * unit();
        s.velocity = -from / s.lifetime * 0.95f + kUp * (4.5f * s.lifetime);
        s.age = 0.35f * s.lifetime; // already past its brightest
        s.size = 0.006f + 0.006f * unit();
        addSpark(s);
    }
    if (unit() < dt * 60.0f * t) { // it is getting too much for him
        const nu::Vec3 d = anywhere();
        Flame f;
        f.position = core + d * 0.45f;
        f.velocity = d * (1.5f + 2.5f * unit());
        f.axis = glm::normalize(d + kUp * 0.7f);
        f.lifetime = 0.16f + 0.16f * unit();
        f.size = 0.12f + 0.16f * t;
        f.stretch = 1.6f;
        addFlame(f);
    }
}

void AbilityFx::erupt(std::span<const nu::Vec3> body, const nu::Vec3& feet) {
    const auto somewhere = [&] { return body[static_cast<size_t>(unit() * 0.999f * static_cast<float>(body.size()))]; };
    for (int i = 0; i < 70; ++i) { // the first blast
        const nu::Vec3 d = anywhere();
        Flame f;
        f.position = somewhere() + d * 0.2f;
        f.velocity = d * (5.0f + 12.0f * unit()) + kUp * 1.5f;
        f.axis = d;
        f.lifetime = 0.22f + 0.32f * unit();
        f.size = 0.26f + 0.26f * unit();
        f.stretch = 1.6f + 0.9f * unit();
        f.drag = 5.0f;
        f.brightness = 1.45f;
        f.clearAim = false;
        addFlame(f);
    }
    for (int i = 0; i < 44; ++i) { // rolling out over the ground
        const float a = 6.2831853f * (static_cast<float>(i) + unit()) / 44.0f;
        const nu::Vec3 d{std::cos(a), 0.0f, std::sin(a)};
        Flame f;
        f.position = feet + d * 0.6f + kUp * 0.2f;
        f.velocity = d * (13.0f + 9.0f * unit()) + kUp * 0.4f;
        f.axis = glm::normalize(kUp + d * 0.7f);
        f.lifetime = 0.34f + 0.26f * unit();
        f.size = 0.26f + 0.2f * unit();
        f.stretch = 1.4f + 0.6f * unit();
        f.drag = 3.6f;
        f.rise = 2.5f;
        f.brightness = 1.2f;
        addFlame(f);
    }
    for (int i = 0; i < 330; ++i) {
        const nu::Vec3 d = anywhere();
        const float quick = unit();
        Spark s;
        s.position = somewhere();
        s.velocity = d * (4.0f + 17.0f * quick) + kUp * 3.0f;
        s.lifetime = 0.5f + 1.3f * unit() * unit();
        s.size = 0.006f + 0.014f * unit() * unit();
        s.floor = feet.y;
        addSpark(s);
    }
    for (int i = 0; i < 46; ++i) { // his own rock, and the ground's
        nu::Vec3 d = anywhere();
        d.y = std::abs(d.y);
        Chunk c;
        c.position = i % 2 == 0 ? somewhere() : feet + nu::Vec3{d.x, 0.1f, d.z};
        c.velocity = d * (3.5f + 6.5f * unit()) + kUp * (2.0f + 3.0f * unit());
        c.axis = anywhere();
        c.spin = 6.0f + 12.0f * unit();
        c.lifetime = 1.1f + 0.9f * unit();
        c.cooling = c.lifetime;
        c.size = 0.03f + 0.10f * unit() * unit();
        c.floor = feet.y;
        addChunk(c);
    }
    for (int i = 0; i < 26; ++i) { // slabs heaved up round him, tipped outward
        const float a = 6.2831853f * (static_cast<float>(i) + unit()) / 26.0f;
        const nu::Vec3 d{std::cos(a), 0.0f, std::sin(a)};
        const float grand = unit() * unit();
        Chunk c;
        c.rooted = true;
        c.position = feet + d * (1.25f + 0.9f * unit());
        c.axis = glm::normalize(glm::cross(kUp, d) + anywhere() * 0.25f);
        c.angle = 0.35f + 0.6f * unit();
        c.spin = 6.2831853f * unit();
        c.shape = {0.9f + 0.5f * unit(), 0.5f + 0.4f * unit(), 0.8f + 0.6f * unit()};
        c.size = 0.09f + 0.10f * unit() + 0.24f * grand;
        c.lifetime = 4.6f + 1.2f * unit();
        c.cooling = 2.2f + 1.5f * unit();
        c.heat = 0.85f;
        c.floor = feet.y;
        addChunk(c);
    }
    for (int i = 0; i < 14; ++i) {
        const nu::Vec3 d = anywhere();
        Smoke s;
        s.position = feet + nu::Vec3{d.x * 1.6f, 0.5f + unit(), d.z * 1.6f};
        s.velocity = nu::Vec3{d.x, 0.6f, d.z} * 2.4f;
        s.lifetime = 1.4f + 1.0f * unit();
        s.size = 1.3f + 0.8f * unit();
        s.density = 0.34f;
        addSmoke(s);
    }
    scorch(feet, 1.75f, 3.6f);

    jets_.clear();
    constexpr int kJets = 16;
    for (int i = 0; i < kJets; ++i) { // evenly round the sphere, then shaken up
        const float y = 0.98f - 1.45f * (static_cast<float>(i) + 0.5f) / kJets; // few of them into the ground
        const float a = 2.39996f * static_cast<float>(i) + 0.6f * unit();
        const float flat = std::sqrt(1.0f - y * y);
        jets_.push_back({static_cast<size_t>(unit() * 0.999f * static_cast<float>(body.size())),
                         glm::normalize(nu::Vec3{flat * std::cos(a), y, flat * std::sin(a)} + anywhere() * 0.2f), 0.65f + 0.7f * unit()});
    }
    pouring_ = kPourSeconds;
}

void AbilityFx::pour(std::span<const nu::Vec3> body, float dt) {
    if (pouring_ <= 0.0f) {
        return;
    }
    pouring_ -= dt;
    const float left = std::clamp(pouring_ / (0.6f * kPourSeconds), 0.0f, 1.0f);
    for (const Jet& jet : jets_) {
        const nu::Vec3 from = body[std::min(jet.point, body.size() - 1)];
        if (unit() < 0.30f + 0.55f * left) {
            Flame f;
            f.position = from + jet.direction * (0.2f + 0.3f * unit()) + anywhere() * 0.05f;
            f.velocity = jet.direction * ((9.0f + 7.0f * unit()) * jet.force * (0.35f + 0.65f * left)) + anywhere() * 0.7f;
            f.axis = glm::normalize(jet.direction + anywhere() * 0.12f);
            f.lifetime = 0.15f + 0.16f * unit();
            f.size = (0.13f + 0.10f * unit()) * (0.5f + 0.5f * left);
            f.stretch = 2.3f + 0.8f * unit();
            f.drag = 3.0f;
            f.brightness = 1.4f;
            f.clearAim = false;
            addFlame(f);
        }
        for (int i = 0; i < 2; ++i) {
            Spark s;
            s.position = from + jet.direction * 0.2f;
            s.velocity = jet.direction * ((7.0f + 13.0f * unit()) * jet.force) + anywhere() * 1.6f;
            s.lifetime = 0.3f + 0.7f * unit() * unit();
            s.size = 0.005f + 0.010f * unit() * unit();
            addSpark(s);
        }
    }
}

// ---- Drawing -------------------------------------------------------------------------------------

void AbilityFx::appendBurns(std::vector<nu::BurnMark>& out) const {
    for (const Pit& p : pits_) {
        nu::BurnMark mark;
        mark.from = mark.to = p.position;
        mark.halfWidth = p.halfWidth;
        mark.seed = p.seed;
        mark.heat = nu::Vec2{heatAt(p.seconds, p.age)};
        mark.charring = nu::Vec2{charAt(p.seconds, p.age)};
        out.push_back(mark);
    }
    for (const Track& track : tracks_) {
        for (size_t i = 0; i < track.points.size(); ++i) {
            const Track::Point& from = track.points[i];
            const bool last = i + 1 == track.points.size();
            if (last && !track.open) {
                break;
            }
            const Track::Point to = last ? Track::Point{track.tip, 0.0f} : track.points[i + 1];
            nu::BurnMark mark;
            mark.from = from.position;
            mark.to = to.position + nu::Vec3{0.02f, 0.0f, 0.0f}; // never quite a point: that would be a round mark
            mark.halfWidth = track.halfWidth;
            mark.seed = track.seed;
            mark.heat = {heatAt(track.seconds, from.age), heatAt(track.seconds, to.age)};
            mark.charring = {charAt(track.seconds, from.age), charAt(track.seconds, to.age)};
            if (mark.charring.x > 0.0f || mark.charring.y > 0.0f) {
                out.push_back(mark);
            }
        }
    }
}

void AbilityFx::appendLights(std::vector<nu::PointLight>& out) const {
    for (const Pit& p : pits_) {
        const float heat = heatAt(p.seconds, p.age);
        if (p.halfWidth > 1.0f && heat > 0.03f) {
            out.push_back({p.position + kUp * 0.5f, 5.0f * p.halfWidth, {1.0f, 0.34f, 0.07f}, 5.0f * heat});
        }
    }
    for (const Track& track : tracks_) {
        for (size_t i = 2; i < track.points.size(); i += 5) { // one about every 3 m
            const float heat = heatAt(track.seconds, track.points[i].age);
            if (heat > 0.03f) {
                out.push_back({track.points[i].position + kUp * 0.55f, 4.2f, {1.0f, 0.34f, 0.07f}, 4.5f * heat});
            }
        }
    }
}

void AbilityFx::appendDraws(const SpriteView& view, float back, std::vector<nu::DrawItem>& out) const {
    for (const Chunk& c : chunks_) {
        const float t = std::clamp((c.age - back) / c.lifetime, 0.0f, 1.0f);
        const float heat = c.heat * std::pow(std::max(0.0f, 1.0f - (c.age - back) / c.cooling), 1.3f);
        nu::Mat4 m;
        if (c.rooted) {
            const float up = glm::smoothstep(0.0f, 0.09f, c.age - back) * (1.0f - glm::smoothstep(0.86f, 1.0f, t));
            m = glm::translate(nu::Mat4{1.0f}, c.position + kUp * (c.size * (0.45f * up - 0.75f + 0.3f * up))) *
                glm::rotate(nu::Mat4{1.0f}, c.angle * up, c.axis) * glm::rotate(nu::Mat4{1.0f}, c.spin, kUp) *
                glm::scale(nu::Mat4{1.0f}, c.shape * c.size);
        } else {
            m = glm::translate(nu::Mat4{1.0f}, c.position - c.velocity * back) * glm::rotate(nu::Mat4{1.0f}, c.angle - c.spin * back, c.axis) *
                glm::scale(nu::Mat4{1.0f}, c.shape * (c.size * std::min(1.0f, (1.0f - t) * 5.0f)));
        }
        if (!c.rooted && glm::length(nu::Vec3{m[3]} - view.eye()) < 2.5f) {
            continue; // a stone in the lens would fill the screen
        }
        out.push_back(rockDraw((c.splinter ? splinters_ : rocks_)[static_cast<size_t>(c.mesh)], m, heat));
    }
    for (const Wake& w : wakes_) {
        for (size_t i = 0; i + 1 < w.points.size(); ++i) {
            const Wake::Point& old = w.points[i];
            const Wake::Point& young = w.points[i + 1];
            const nu::Vec3 a = old.position - old.drift * back;
            // The newest stretch grows out behind the shot as it is drawn, not a tick ahead of it.
            const float grown = i + 2 == w.points.size() ? std::clamp((young.age - back) * 60.0f, 0.0f, 1.0f) : 1.0f;
            const nu::Vec3 b = glm::mix(a, young.position - young.drift * back, grown);
            const float length = glm::length(b - a);
            if (length < 1.0e-3f) {
                continue;
            }
            float over = 0.0f;
            float side = 1.0f;
            if (w.streak) {
                const nu::Vec3 dir = (b - a) / length;
                const nu::Vec3 mid = (a + b) * 0.5f;
                side = glm::smoothstep(0.20f, 0.70f, glm::length(glm::cross(dir, glm::normalize(view.eye() - mid))));
                if (i > 0) {
                    over = std::min(0.5f * length, 0.5f * w.width * glm::length(glm::cross(dir, glm::normalize(old.position - w.points[i - 1].position))));
                }
            }
            const auto ageOf = [&](const Wake::Point& p) { return std::clamp((p.age - back) / w.lifetime, 0.0f, 1.0f); };
            const auto widthOf = [&](const Wake::Point& p) {
                // A streak runs out to a point at either end.
                const float end = w.streak ? std::min(p.along / 1.4f, (w.points.back().along - p.along) / 0.7f) : 1.0f;
                return (0.55f + 0.95f * std::sqrt(ageOf(p))) * std::clamp(end, 0.03f, 1.0f);
            };
            const float wide = std::max(widthOf(old), widthOf(young));
            nu::DrawItem d = view.along((a + b) * 0.5f, b - a, w.width * wide, length + 2.0f * over);
            // Thinner where he aims, but it never vanishes: this is what shows where the shot went.
            const float clear = glm::mix(0.40f, 1.0f, view.aimClearance(a, b));
            d.material.baseColor = {0.0f, 0.0f, 0.0f, 0.9f * clear * side};
            d.material.emissive = {1.0f, 1.0f, 1.0f, 3.1f * static_cast<float>(w.id % 41)};
            d.material.metallic = ageOf(young);
            d.material.roughness = ageOf(old);
            d.material.rim = {young.along + over, old.along - over, widthOf(young) / wide, widthOf(old) / wide};
            d.material.mapFlags = nu::kMapFireTrail;
            d.blend = nu::BlendMode::Alpha;
            out.push_back(d);
        }
    }
    for (const Flame& f : flames_) {
        const float t = std::clamp((f.age - back) / f.lifetime, 0.0f, 1.0f);
        const float size = f.size * (0.60f + 0.85f * std::sqrt(t));
        const nu::Vec3 at = f.position - f.velocity * back;
        const float lens = glm::smoothstep(1.2f, 2.8f, glm::length(at - view.eye())); // across the lens it is only a smear
        if (lens > 0.02f) {
            appendFire(view, at, f.axis, size * 1.6f, size * 1.7f * f.stretch, f.brightness,
                       0.85f * lens * std::min(1.0f, t * 9.0f + 0.35f), t, f.seed, out, f.clearAim);
        }
    }
    for (const Spark& s : sparks_) {
        const float life = s.age / s.lifetime;
        appendSpark(view, s.position - s.velocity * back, s.velocity * 0.020f, s.size,
                    sparkColor(1.0f - 0.80f * life) * std::min(1.0f, (1.0f - life) * 4.0f), out);
    }
    for (const Smoke& s : smoke_) {
        const float t = std::clamp((s.age - back) / s.lifetime, 0.0f, 1.0f);
        const float size = s.size * (0.6f + 1.1f * std::sqrt(t));
        nu::DrawItem d = view.facing(s.position - s.velocity * back, size, size);
        d.material.baseColor = {0.16f, 0.14f, 0.13f, s.density * std::min(1.0f, t * 6.0f) * (1.0f - t)};
        d.material.emissive = {0.0f, 0.0f, 0.0f, s.seed};
        d.material.mapFlags = nu::kMapMist;
        d.blend = nu::BlendMode::Alpha;
        out.push_back(d);
    }
}

} // namespace nine
