#include "ink_fx.hpp"

#include "skin_mesh.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

constexpr float kSwellFoot = 1.36f; // outer edge of the ring mesh, of its radius
constexpr size_t kMaxDrops = 620;
constexpr size_t kMaxCrowns = 10;
constexpr size_t kMaxFilms = 14;
constexpr size_t kMaxJets = 8;
constexpr size_t kMaxRings = 40;
constexpr size_t kMaxBlisters = 40;
constexpr size_t kMaxClots = 40;
constexpr size_t kMaxGlows = 12;
constexpr size_t kMaxSteam = 56;
constexpr size_t kMaxPrints = 14;
constexpr float kGravity = 13.0f;
constexpr float kFallSpeed = 8.0f;      ///< The ink fall, where he can hit it (m/s): inkFallen() in mesh.slang.
constexpr float kPrintSeconds = 6.0f;
constexpr float kCordReach = 0.62f;     ///< A cord longer than this tears.
constexpr nu::Vec3 kUp{0.0f, 1.0f, 0.0f};

/// Turns +Y to `up`, then by `turn` about it.
nu::Mat4 standing(const nu::Vec3& at, const nu::Vec3& up, float turn) {
    const nu::Vec3 ref = std::abs(up.y) < 0.95f ? kUp : nu::Vec3{std::cos(turn), 0.0f, std::sin(turn)};
    const nu::Vec3 z = glm::normalize(glm::cross(ref, up));
    const nu::Vec3 x = glm::cross(up, z);
    const nu::Mat4 m{nu::Vec4{x, 0.0f}, nu::Vec4{up, 0.0f}, nu::Vec4{z, 0.0f}, nu::Vec4{at, 1.0f}};
    return std::abs(up.y) < 0.95f ? m * glm::rotate(nu::Mat4{1.0f}, turn, kUp) : m;
}

/// `thin`: 0 deep ink .. 1 a film the sky shows in (InkBody in mesh.slang).
nu::DrawItem ink(const nu::GpuMesh& mesh, const nu::Mat4& transform, float thin = 0.0f) {
    nu::DrawItem d;
    d.mesh = &mesh;
    d.transform = transform;
    d.material.baseColor = {0.0f, 0.0f, 0.0f, 1.0f};
    d.material.mapFlags = nu::kMapSludge;
    d.material.rim = {thin, 0.0f, 0.0f, 0.0f};
    d.castShadow = false;
    return d;
}

nu::Mat4 sized(const nu::Mat4& at, const nu::Vec3& size) {
    return at * glm::scale(nu::Mat4{1.0f}, size);
}

template <typename T> void age(std::vector<T>& all, float dt) {
    for (T& p : all) {
        p.age += dt;
    }
    std::erase_if(all, [](const T& p) { return p.age >= p.lifetime; });
}

template <typename T> void room(std::vector<T>& all, size_t most) {
    if (all.size() >= most) {
        all.erase(all.begin());
    }
}

} // namespace

void InkFx::create(nu::MeshFactory& factory) {
    const nu::Vec3 white{1.0f};
    plane_ = factory.createPlane(1.0f);
    for (size_t s = 0; s < gobbets_.size(); ++s) { // heavy, uneven lumps, 1 across
        const float seed = 1.7f + 2.9f * static_cast<float>(s);
        gobbets_[s] = skin(factory, 11, 14, white, [&](int i, float a) {
            const float b = static_cast<float>(i) / 10.0f * 3.14159265f;
            const nu::Vec3 n{std::sin(b) * std::cos(a), std::cos(b), std::sin(b) * std::sin(a)};
            const float lump = 0.15f * std::sin(n.x * 2.9f + seed) * std::cos(n.z * 2.4f + seed * 1.3f) + 0.05f * std::sin(n.y * 4.3f + seed * 2.0f);
            return n * (0.5f * (1.0f + lump));
        });
    }
    for (size_t s = 0; s < crowns_.size(); ++s) { // up the outside, over a blunt lip, down the inside; 1 high and about 1 in radius
        const float seed = 0.9f + 2.1f * static_cast<float>(s);
        const float lobes = 7.0f + static_cast<float>(s);
        constexpr int kSide = 9;
        crowns_[s] = skin(factory, 2 * kSide, 60, white, [&](int i, float a) {
            const bool inside = i >= kSide;
            const float t = static_cast<float>(inside ? 2 * kSide - 1 - i : i) / (kSide - 1);
            const float wave = 0.5f + 0.5f * std::cos(a * lobes + seed + 0.9f * std::sin(a * 2.0f + seed * 3.0f));
            const float finger = std::pow(wave, 1.4f) * (0.60f + 0.40f * std::sin(a * 3.0f + seed * 5.0f));
            const float tall = 0.52f + 0.14f * std::sin(a * 2.0f + seed) + 0.34f * std::max(0.0f, finger);
            const float thick = 0.17f * (1.0f - t) + 0.060f + 0.065f * finger * t * t;
            const float lean = 0.68f + 0.26f * std::pow(t, 1.5f) + 0.22f * t * t * t * finger;
            const float r = lean + (inside ? -thick : thick) * std::sqrt(std::max(0.0f, 1.0f - std::pow(t, 6.0f)));
            return nu::Vec3{r * std::cos(a), -0.22f + 1.22f * t * tall, r * std::sin(a)};
        });
    }
    film_ = skin(factory, 24, 72, white, [](int i, float a) { // a thin sheet, up its outside and down its inside; 1 high, its lip leaning out
        constexpr int kSide = 12;
        const bool inside = i >= kSide;
        const float t = static_cast<float>(inside ? 2 * kSide - 1 - i : i) / (kSide - 1);
        const float r = 0.66f + 0.12f * t + 0.30f * std::pow(t, 2.4f) - (inside ? 0.014f : 0.0f);
        const float wave = 1.0f + 0.05f * t * std::sin(a * 5.0f) + 0.03f * t * std::sin(a * 11.0f + 1.0f);
        return nu::Vec3{r * wave * std::cos(a), t, r * wave * std::sin(a)};
    });
    jet_ = skin(factory, 22, 12, white, [](int i, float a) { // a slim spout with a wide foot, thickening into beads toward its tip; 1 high
        const float t = static_cast<float>(i) / 21.0f;
        const float foot = 2.6f * std::pow(1.0f - t, 7.0f);
        const float beads = 0.12f * t * std::sin(t * 13.0f);
        const float r = i == 21 ? 0.02f : (0.42f + foot + beads) * std::sqrt(std::max(0.0f, 1.0f - std::pow(t, 9.0f)));
        return nu::Vec3{r * std::cos(a) + 0.30f * t * std::sin(t * 5.0f), t * 1.06f - 0.06f, r * std::sin(a)};
    });
    ring_ = skin(factory, 5, 48, white, [](int i, float a) { // a flat band, radius 1 out to kSwellFoot; the shader bends the mirror on it
        const float r = 1.0f + (kSwellFoot - 1.0f) * (0.5f * static_cast<float>(i) - 1.0f);
        return nu::Vec3{r * std::cos(a), 1.0f, r * std::sin(a)};
    });
    dome_ = skin(factory, 8, 16, white, [](int i, float a) {
        const float b = static_cast<float>(i) / 7.0f * 1.5707963f;
        return nu::Vec3{std::cos(b) * std::cos(a), std::sin(b), std::cos(b) * std::sin(a)};
    });
    cord_ = skin(factory, 16, 10, white, [](int i, float a) { // drawn thin in the middle; 1 long
        const float t = static_cast<float>(i) / 15.0f;
        const float r = 0.34f + 2.1f * std::pow(1.0f - t, 7.0f) + 0.9f * std::pow(t, 9.0f);
        const float end = i == 15 ? 0.1f : 1.0f;
        return nu::Vec3{r * end * std::cos(a) + 0.5f * std::sin(t * 3.14159f), t, r * end * std::sin(a)};
    });
    collar_ = skin(factory, 9, 24, white, [](int i, float a) { // the ink drawn up round a leg; radius 1 at the leg
        const float t = static_cast<float>(i) / 8.0f;
        const float r = 0.75f + 1.5f * t * t;
        const float up = std::pow(1.0f - t, 2.4f) * (1.0f + 0.30f * std::sin(a * 2.0f + 0.7f) + 0.18f * std::sin(a * 5.0f));
        return nu::Vec3{r * std::cos(a), up - 0.04f, r * std::sin(a)};
    });
}

void InkFx::destroy(nu::MeshFactory& factory) {
    for (nu::GpuMesh& m : gobbets_) {
        factory.destroy(m);
    }
    for (nu::GpuMesh& m : crowns_) {
        factory.destroy(m);
    }
    for (nu::GpuMesh* m : {&film_, &jet_, &ring_, &dome_, &cord_, &collar_, &plane_}) {
        factory.destroy(*m);
    }
}

void InkFx::reset() {
    drops_.clear();
    crownsUp_.clear();
    films_.clear();
    jets_.clear();
    rings_.clear();
    blisters_.clear();
    clots_.clear();
    glows_.clear();
    steam_.clear();
    flames_.clear();
    prints_.clear();
    cords_ = {};
    collars_ = heldCollars_ = {};
    bowDue_ = dripDue_ = 0.0f;
}

nu::Vec3 InkFx::anywhere() {
    const float y = spread();
    const float a = 6.2831853f * unit();
    const float flat = std::sqrt(1.0f - y * y);
    return {flat * std::cos(a), y, flat * std::sin(a)};
}

void InkFx::add(const Drop& drop) {
    if (drops_.size() < kMaxDrops) {
        drops_.push_back(drop);
        drops_.back().shape = static_cast<int>(unit() * 2.99f);
    }
}

void InkFx::add(const Ring& ring) {
    room(rings_, kMaxRings);
    rings_.push_back(ring);
}

void InkFx::add(const Steam& steam) {
    room(steam_, kMaxSteam);
    steam_.push_back(steam);
    steam_.back().seed = 61.0f * unit();
}

void InkFx::add(const Clot& clot) {
    room(clots_, kMaxClots);
    clots_.push_back(clot);
    clots_.back().axis = anywhere();
    clots_.back().turn = 6.28f * unit();
    clots_.back().shape = static_cast<int>(unit() * 2.99f);
}

void InkFx::swell(const nu::Vec3& at, float reach, float height, float seconds, float delay, const InkSheet& sheet) {
    // It dies inside the curb, foot and all: the ink stands higher than the paving behind it.
    const float edge = (sheet.radius - glm::length(nu::Vec2{at.x - sheet.centre.x, at.z - sheet.centre.z}) + 0.12f) / kSwellFoot;
    Ring r;
    r.position = {at.x, sheet.centre.y, at.z};
    r.to = std::min(reach, edge);
    r.from = 0.25f * r.to;
    r.height = height;
    r.lifetime = seconds;
    r.age = -delay;
    if (r.to > 0.08f) {
        add(r);
    }
}

// ---- What lands in it ----------------------------------------------------------------------------

void InkFx::sheet(const nu::Vec3& at, const nu::Vec3& axis, float radius, float height, float seconds, float sag) {
    Film film;
    film.position = at;
    film.axis = axis;
    film.turn = 6.28f * unit();
    film.radius = radius;
    film.height = height;
    film.lifetime = seconds;
    film.sag = sag;
    film.seed = 50.0f * unit();
    room(films_, kMaxFilms);
    films_.push_back(film);
}

void InkFx::plunge(const nu::Vec3& at, float power, bool hot, const InkSheet& pool) {
    const float big = std::sqrt(power);
    const float top = pool.centre.y;
    const nu::Vec3 on{at.x, top, at.z};
    const float quick = hot ? 1.0f : 0.78f; // a shot goes in faster than a body

    // A thin sheet jumps up round it, leans out and is gone; most of what flies is spray.
    sheet(on, kUp, (hot ? 0.36f : 0.32f) * big * (0.9f + 0.2f * unit()), (hot ? 0.46f : 0.30f) * big * (0.85f + 0.3f * unit()), (hot ? 0.40f : 0.36f) * std::sqrt(big), 0.0f);
    const int drops = static_cast<int>((hot ? 40.0f : 26.0f) * std::min(1.6f, 0.6f + 0.4f * power));
    for (int i = 0; i < drops; ++i) {
        const float a = 6.2831853f * (static_cast<float>(i) + unit()) / static_cast<float>(drops);
        const nu::Vec3 out{std::cos(a), 0.0f, std::sin(a)};
        const float fine = unit(); // the finest fly farthest
        Drop d;
        d.position = on + out * (0.24f * big) + kUp * 0.04f;
        d.velocity = (out * (0.5f + 2.3f * fine * unit()) + kUp * (1.5f + 3.4f * std::sqrt(unit()) * (0.55f + 0.45f * fine))) * (std::sqrt(big) * quick);
        d.size = (0.040f - 0.030f * fine) * (0.7f + 0.6f * unit()) * std::sqrt(big);
        d.floor = top;
        d.rings = true;
        add(d);
    }
    Jet jet; // the hollow falls shut and spits a thin spout back up
    jet.position = on;
    jet.age = -0.17f * std::sqrt(big);
    jet.height = (hot ? 0.62f : 0.36f) * big * (0.75f + 0.5f * unit());
    jet.width = (hot ? 0.055f : 0.045f) * big;
    jet.lifetime = (hot ? 0.46f : 0.38f) * std::sqrt(big);
    room(jets_, kMaxJets);
    jets_.push_back(jet);
    swell(on, 1.7f * big, 0.030f * big, 0.95f, 0.02f, pool);
    swell(on, 1.5f * big, 0.022f * big, 1.10f, 0.17f, pool);
    swell(on, 1.3f * big, 0.015f * big, 1.20f, 0.34f, pool);
    if (!hot) {
        return;
    }

    Clot mass; // most of it goes straight under, white-hot
    mass.position = on - kUp * 0.02f;
    mass.velocity = {0.0f, -0.55f, 0.0f};
    mass.size = 0.24f * big;
    mass.lifetime = 0.55f;
    mass.spin = 1.4f * spread();
    mass.surface = top;
    mass.under = true;
    add(mass);
    for (int i = 0; i < 4; ++i) { // the rest breaks up and falls back in round it, hissing
        const float a = 6.2831853f * (static_cast<float>(i) + unit()) / 4.0f;
        Clot c;
        c.position = on + kUp * 0.08f;
        c.velocity = (nu::Vec3{std::cos(a), 0.0f, std::sin(a)} * (0.6f + 1.2f * unit()) + kUp * (2.0f + 2.0f * unit())) * big;
        c.size = (0.035f + 0.055f * unit()) * big;
        c.lifetime = 1.4f;
        c.spin = 6.0f + 8.0f * unit();
        c.surface = top;
        add(c);
    }
    Glow glow;
    glow.position = on + kUp * 0.015f;
    glow.size = 1.5f * big;
    glow.lifetime = 0.75f;
    room(glows_, kMaxGlows);
    glows_.push_back(glow);
    for (int i = 0; i < 6; ++i) { // no more fire than it takes to go out
        Flame f;
        f.position = on + anywhere() * 0.12f + kUp * 0.15f;
        f.velocity = anywhere() * 1.6f + kUp * (1.5f + 2.0f * unit());
        f.lifetime = 0.10f + 0.10f * unit();
        f.size = (0.24f + 0.12f * unit()) * big;
        f.seed = 71.0f * unit();
        flames_.push_back(f);
    }
    for (int i = 0; i < 7; ++i) { // steam: a jet of it at once, then what the rock still boils off
        const bool first = i < 3;
        Steam s;
        s.position = on + nu::Vec3{0.22f * spread(), 0.15f, 0.22f * spread()} * big;
        s.velocity = nu::Vec3{0.45f * spread(), first ? 2.6f + 1.4f * unit() : 1.0f + 0.6f * unit(), 0.45f * spread()} * big;
        s.age = first ? -0.03f * static_cast<float>(i) : -0.16f * static_cast<float>(i - 2);
        s.lifetime = first ? 0.7f + 0.4f * unit() : 0.9f + 0.5f * unit();
        s.size = (first ? 0.72f : 0.60f) * big * (0.8f + 0.5f * unit());
        s.density = first ? 0.8f : 0.55f;
        add(s);
    }
    for (int i = 0; i < 6; ++i) { // it goes on boiling where it went down
        const float a = 6.2831853f * unit();
        const float r = 0.34f * big * std::sqrt(unit());
        Blister b;
        b.position = on + nu::Vec3{std::cos(a) * r, 0.0f, std::sin(a) * r};
        b.age = -(0.40f + 0.9f * unit());
        b.lifetime = 0.16f + 0.20f * unit();
        b.size = (0.025f + 0.040f * unit()) * big;
        room(blisters_, kMaxBlisters);
        blisters_.push_back(b);
    }
}

void InkFx::puddle(const nu::Vec3& at, float power) {
    const float big = std::sqrt(power);
    for (int i = 0; i < 14; ++i) {
        const float a = 6.2831853f * unit();
        const nu::Vec3 out{std::cos(a), 0.0f, std::sin(a)};
        Drop d;
        d.position = at + out * 0.10f + kUp * 0.04f;
        d.velocity = (out * (1.8f + 2.6f * unit()) + kUp * (1.0f + 2.2f * unit())) * big;
        d.size = 0.018f + 0.032f * unit() * unit();
        d.floor = at.y;
        add(d);
    }
    for (int i = 0; i < 5; ++i) {
        Steam s;
        s.position = at + nu::Vec3{0.35f * spread(), 0.15f, 0.35f * spread()} * big;
        s.velocity = nu::Vec3{0.5f * spread(), 1.2f + 1.0f * unit(), 0.5f * spread()} * big;
        s.age = -0.10f * static_cast<float>(i);
        s.lifetime = 0.8f + 0.6f * unit();
        s.size = (0.55f + 0.35f * unit()) * big;
        s.density = 0.75f;
        add(s);
    }
}

void InkFx::intoFall(const nu::Vec3& at, const nu::Vec3& normal, float power, bool hot) {
    const float big = std::sqrt(power) * (hot ? 1.0f : 0.7f);
    const nu::Vec3 n = glm::normalize(normal);
    const nu::Vec3 side = glm::normalize(glm::cross(kUp, n));
    sheet(at, glm::normalize(n + kUp * 0.15f), 0.46f * big, 0.55f * big, 0.34f, 0.45f * kFallSpeed); // torn down as it opens
    for (int i = 0; i < 46; ++i) {
        const float a = 6.2831853f * unit();
        const nu::Vec3 out = side * std::cos(a) + kUp * std::sin(a);
        const float fine = unit();
        Drop d;
        d.position = at + n * 0.10f + out * (0.22f * big);
        d.velocity = (n * (1.2f + 3.2f * fine) + out * (0.6f + 2.4f * unit()) - kUp * (0.15f * kFallSpeed * unit())) * big;
        d.size = (0.042f - 0.030f * fine) * (0.7f + 0.6f * unit()) * big;
        d.lifetime = 0.8f + 0.5f * unit();
        add(d);
    }
    if (!hot) {
        return;
    }
    Glow glow;
    glow.position = at + n * 0.05f;
    glow.velocity = -kUp * (0.55f * kFallSpeed);
    glow.normal = n;
    glow.size = 2.4f * big;
    glow.lifetime = 0.60f;
    room(glows_, kMaxGlows);
    glows_.push_back(glow);
    for (int i = 0; i < 6; ++i) { // the clots ride down in it
        Clot c;
        c.position = at + n * (0.06f + 0.10f * unit()) + side * (0.25f * spread() * big);
        c.velocity = n * (0.9f * unit()) + side * (0.5f * spread()) - kUp * (kFallSpeed * (0.20f + 0.25f * unit()));
        c.size = (i == 0 ? 0.20f : 0.04f + 0.06f * unit()) * big;
        c.lifetime = 0.55f + 0.35f * unit();
        c.spin = 5.0f + 6.0f * unit();
        add(c);
    }
    for (int i = 0; i < 5; ++i) {
        Flame f;
        f.position = at + n * 0.2f + anywhere() * 0.15f;
        f.velocity = n * 2.0f + anywhere() * 1.5f - kUp;
        f.lifetime = 0.10f + 0.08f * unit();
        f.size = (0.26f + 0.12f * unit()) * big;
        f.seed = 71.0f * unit();
        flames_.push_back(f);
    }
    for (int i = 0; i < 10; ++i) { // blown out by the falling air, then up
        Steam s;
        s.position = at + n * 0.3f + side * (0.3f * spread()) - kUp * (0.35f * unit());
        s.velocity = n * (1.8f + 1.6f * unit()) + side * (0.9f * spread()) - kUp * (0.4f + 1.0f * unit());
        s.age = -0.05f * static_cast<float>(i);
        s.lifetime = 0.9f + 0.7f * unit();
        s.size = (0.70f + 0.45f * unit()) * big;
        s.density = 0.95f;
        add(s);
    }
}

// ---- Whoever stands in it ------------------------------------------------------------------------

void InkFx::letGo(Cord& cord) {
    const nu::Vec3 along = cord.tip - cord.root;
    for (int i = 0; i < 4; ++i) { // it snaps back in beads
        const float t = 0.25f + 0.2f * static_cast<float>(i);
        Drop d;
        d.position = cord.root + along * t;
        d.velocity = -along * (1.5f + unit()) + anywhere() * 0.5f + kUp * 0.7f;
        d.size = cord.width * (0.55f + 0.7f * unit());
        d.floor = cord.root.y;
        d.rings = i == 0;
        add(d);
    }
    cord.grown = 0.0f;
    cord.rest = 0.08f + 0.30f * unit();
}

void InkFx::wade(const std::array<InkLeg, 2>& legs, const nu::Vec3& velocity, float depth, const InkSheet& sheet, float dt) {
    const float top = sheet.centre.y;
    const nu::Vec3 flat{velocity.x, 0.0f, velocity.z};
    const float speed = glm::length(flat);
    heldCollars_ = collars_;
    for (size_t l = 0; l < legs.size(); ++l) {
        const InkLeg& leg = legs[l];
        const bool in = leg.foot.y < top && leg.knee.y > top;
        const nu::Vec3 at = in ? glm::mix(leg.foot, leg.knee, (top - leg.foot.y) / std::max(leg.knee.y - leg.foot.y, 1.0e-3f))
                               : nu::Vec3{leg.foot.x, top, leg.foot.z};
        const bool inside = glm::length(nu::Vec2{at.x - sheet.centre.x, at.z - sheet.centre.z}) < sheet.radius - 0.08f;
        // The ink stands up round the leg as far as it can hold it.
        const float want = in && inside ? 0.10f + 0.10f * depth : 0.0f;
        const float before = collars_[l].w;
        collars_[l] = {at.x, top, at.z, before + (want - before) * std::min(1.0f, 14.0f * dt)};
        if (before < 1.0e-3f) {
            heldCollars_[l] = collars_[l];
        }
        for (Cord& c : cords_[l]) {
            c.heldTip = c.tip;
            if (c.rest > 0.0f || !inside) {
                if (c.grown > 0.0f) {
                    letGo(c);
                }
                c.rest = std::max(0.0f, c.rest - dt);
                continue;
            }
            if (c.grown <= 0.0f) { // it reaches for him again, from beside the leg
                c.side = 6.2831853f * unit();
                c.hold = std::clamp((top + 0.10f + 0.24f * unit() * (0.4f + 0.6f * depth) - leg.foot.y) / std::max(leg.knee.y - leg.foot.y, 0.1f), 0.15f, 0.95f);
                c.width = 0.036f + 0.040f * unit() * (0.5f + 0.5f * depth);
                const float r = 0.20f + 0.14f * unit();
                c.root = {at.x + std::cos(c.side) * r, top, at.z + std::sin(c.side) * r};
            }
            const nu::Vec3 grip = glm::mix(leg.foot, leg.knee, c.hold) + nu::Vec3{std::cos(c.side), 0.0f, std::sin(c.side)} * 0.075f;
            const bool fresh = c.grown <= 0.0f;
            c.grown = std::min(1.0f, c.grown + dt * 4.5f);
            c.hold = std::min(0.95f, c.hold + 0.10f * depth * dt); // it climbs
            c.root += flat * (0.12f * dt);
            c.tip = glm::mix(c.root, grip, c.grown * c.grown * (3.0f - 2.0f * c.grown));
            if (fresh) {
                c.heldTip = c.tip;
            }
            if (glm::length(grip - c.root) > kCordReach || grip.y < top) {
                letGo(c);
            }
        }
        if (unit() < dt * (speed > 0.5f ? 5.0f : 1.6f) * (0.4f + depth) && inside) { // it works round his legs, moving or not
            const float a = 6.2831853f * unit();
            Blister b;
            b.position = {at.x + 0.28f * std::cos(a), top, at.z + 0.28f * std::sin(a)};
            b.lifetime = 0.35f + 0.35f * unit();
            b.size = 0.030f + 0.040f * unit();
            room(blisters_, kMaxBlisters);
            blisters_.push_back(b);
        }
    }
    bowDue_ -= speed * dt;
    if (bowDue_ <= 0.0f) { // pushed up in front of his shins
        bowDue_ = 0.85f;
        const nu::Vec3 mid = (legs[0].foot + legs[1].foot) * 0.5f + (speed > 0.1f ? flat / speed * 0.25f : nu::Vec3{0.0f});
        swell(mid, 0.75f, 0.035f + 0.020f * depth, 1.1f, 0.0f, sheet);
    }
}

void InkFx::dripOff(const std::array<InkLeg, 2>& legs, float wet, float dt) {
    heldCollars_ = collars_;
    for (size_t l = 0; l < legs.size(); ++l) {
        collars_[l].w = std::max(0.0f, collars_[l].w - dt * 0.6f);
        for (Cord& c : cords_[l]) {
            if (c.grown > 0.0f) {
                letGo(c);
            }
        }
    }
    dripDue_ += dt * 26.0f * wet * wet;
    while (dripDue_ >= 1.0f) {
        dripDue_ -= 1.0f;
        const InkLeg& leg = legs[unit() < 0.5f ? 0 : 1];
        Drop d;
        d.position = glm::mix(leg.foot, leg.knee, unit()) + anywhere() * 0.07f;
        d.velocity = anywhere() * 0.25f;
        d.size = 0.014f + 0.022f * unit();
        d.floor = std::min(leg.foot.y, leg.knee.y) - 0.10f;
        add(d);
    }
}

void InkFx::step(const nu::Vec3& at, float strength, const InkSheet& sheet) {
    const nu::Vec3 on{at.x, sheet.centre.y, at.z};
    if (glm::length(nu::Vec2{at.x - sheet.centre.x, at.z - sheet.centre.z}) > sheet.radius - 0.05f) {
        return;
    }
    Crown crown;
    crown.position = on;
    crown.turn = 6.28f * unit();
    crown.radius = 0.24f + 0.10f * strength;
    crown.height = 0.17f + 0.20f * strength;
    crown.lifetime = 0.40f;
    crown.shape = static_cast<int>(unit() * 2.99f);
    room(crownsUp_, kMaxCrowns);
    crownsUp_.push_back(crown);
    swell(on, 0.95f, 0.05f, 1.3f, 0.05f, sheet);
    const int drops = 5 + static_cast<int>(9.0f * strength);
    for (int i = 0; i < drops; ++i) {
        const float a = 6.2831853f * unit();
        Drop d;
        d.position = on + nu::Vec3{std::cos(a), 0.0f, std::sin(a)} * 0.18f;
        d.velocity = nu::Vec3{std::cos(a), 0.0f, std::sin(a)} * (0.5f + 1.3f * unit()) + kUp * (1.0f + 1.8f * unit() * (0.5f + strength));
        d.size = 0.020f + 0.045f * unit() * unit();
        d.floor = on.y;
        d.rings = true;
        add(d);
    }
}

void InkFx::print(const nu::Vec3& at, float wet) {
    room(prints_, kMaxPrints);
    prints_.push_back({at, 6.28f * unit(), 40.0f * unit(), 0.14f + 0.16f * wet, 0.0f});
}

// ---- Every tick ----------------------------------------------------------------------------------

void InkFx::update(float dt) {
    age(drops_, dt);
    age(crownsUp_, dt);
    age(films_, dt);
    age(jets_, dt);
    age(rings_, dt);
    age(clots_, dt);
    age(glows_, dt);
    age(steam_, dt);
    age(flames_, dt);
    for (Print& p : prints_) {
        p.age += dt;
    }
    std::erase_if(prints_, [](const Print& p) { return p.age >= kPrintSeconds; });

    const auto plop = [&](const nu::Vec3& at, float size, float floor) { // something small falls back in
        Ring r;
        r.position = {at.x, floor, at.z};
        r.from = size;
        r.to = 0.10f + 3.0f * size;
        r.height = 0.30f * size;
        r.lifetime = 0.55f + 3.0f * size;
        add(r);
    };
    for (Drop& d : drops_) {
        d.velocity.y -= kGravity * dt;
        d.velocity *= 1.0f - 0.35f * dt;
        d.position += d.velocity * dt;
        if (d.position.y < d.floor && d.velocity.y < 0.0f) {
            if (d.rings && d.size > 0.030f) {
                plop(d.position, d.size, d.floor);
            }
            d.age = d.lifetime;
        }
    }
    std::erase_if(drops_, [](const Drop& d) { return d.age >= d.lifetime; });
    for (Film& f : films_) {
        f.position.y -= f.sag * dt;
    }
    for (Jet& j : jets_) {
        if (!j.pinched && j.age > 0.42f * j.lifetime) { // its tip comes off in beads
            j.pinched = true;
            for (int i = 0; i < 4; ++i) {
                const float k = static_cast<float>(i);
                Drop d;
                d.position = j.position + kUp * (j.height * (0.82f + 0.11f * k));
                d.velocity = kUp * (0.5f + 0.55f * k) + nu::Vec3{0.30f * spread(), 0.0f, 0.30f * spread()};
                d.size = j.width * (0.95f - 0.17f * k);
                d.floor = j.position.y;
                d.rings = true;
                add(d);
            }
        }
    }
    for (Clot& c : clots_) {
        c.turn += c.spin * dt;
        if (c.under) { // it goes down slowly: the ink carries almost as much as the rock weighs
            c.velocity *= 1.0f - 1.5f * dt;
            c.position += c.velocity * dt;
            continue;
        }
        const bool falls = c.surface < -1.0e5f; // in the ink fall: nothing to land in
        c.velocity.y -= (falls ? 7.0f : kGravity) * dt;
        c.position += c.velocity * dt;
        if (!falls && c.position.y < c.surface && c.velocity.y < 0.0f) {
            c.position.y = c.surface;
            c.under = true;
            c.velocity = {0.15f * c.velocity.x, -0.30f, 0.15f * c.velocity.z};
            c.spin *= 0.1f;
            c.lifetime = std::min(c.lifetime, c.age + 0.75f);
            plop(c.position, c.size * 0.9f, c.surface);
            Steam s;
            s.position = c.position + kUp * 0.1f;
            s.velocity = kUp * (1.0f + 0.6f * unit());
            s.lifetime = 0.6f + 0.4f * unit();
            s.size = 0.22f + 1.6f * c.size;
            s.density = 0.75f;
            add(s);
        }
    }
    for (Glow& g : glows_) {
        g.position += g.velocity * dt;
    }
    for (Steam& s : steam_) {
        if (s.age > 0.0f) {
            s.velocity *= std::exp(-2.0f * dt);
            s.velocity.y += 1.1f * dt;
            s.position += s.velocity * dt;
        }
    }
    for (Flame& f : flames_) {
        f.position += f.velocity * dt;
    }
    std::vector<Blister> burst;
    for (Blister& b : blisters_) {
        b.age += dt;
        if (b.age >= b.lifetime) {
            burst.push_back(b);
        }
    }
    std::erase_if(blisters_, [](const Blister& b) { return b.age >= b.lifetime; });
    for (const Blister& b : burst) {
        plop(b.position, b.size, b.position.y);
        for (int i = 0; i < 3 && b.size > 0.05f; ++i) {
            Drop d;
            d.position = b.position + kUp * b.size;
            d.velocity = anywhere() * 0.6f + kUp * (0.8f + unit());
            d.size = 0.012f + 0.020f * unit();
            d.floor = b.position.y;
            add(d);
        }
    }
}

// ---- Drawing -------------------------------------------------------------------------------------

void InkFx::appendLights(std::vector<nu::PointLight>& out) const {
    for (const Glow& g : glows_) {
        const float t = g.age / g.lifetime;
        const float flash = std::exp(-g.age / 0.09f);
        const float ember = (1.0f - t) * (1.0f - t);
        out.push_back({g.position + g.normal * 0.45f, 2.2f + 1.7f * g.size, {1.0f, 0.36f + 0.16f * flash, 0.07f + 0.08f * flash}, 6.0f * flash + 3.2f * ember});
    }
}

void InkFx::appendDraws(const SpriteView& view, float back, std::vector<nu::DrawItem>& out) const {
    const auto near_ = [&](const nu::Vec3& at) { return glm::length(at - view.eye()) < 1.6f; }; // in the lens it would fill the screen
    for (const Drop& d : drops_) {
        const nu::Vec3 at = d.position - d.velocity * back;
        if (near_(at)) {
            continue;
        }
        const float speed = glm::length(d.velocity);
        const nu::Vec3 along = speed > 0.1f ? d.velocity / speed : kUp;
        const float left = std::min(1.0f, (d.lifetime - d.age) * 6.0f);
        const float drawn = 1.0f + 0.20f * speed;
        out.push_back(ink(gobbets_[static_cast<size_t>(d.shape)],
                          sized(standing(at, along, 0.0f), nu::Vec3{1.0f / std::sqrt(drawn), drawn, 1.0f / std::sqrt(drawn)} * (d.size * left)),
                          0.30f));
    }
    for (const Crown& c : crownsUp_) {
        const float t = std::clamp((c.age - back) / c.lifetime, 0.0f, 1.0f);
        const float out_ = 1.0f - (1.0f - t) * (1.0f - t);
        const float up = std::sin(3.14159265f * std::pow(t, 0.62f)); // up at once, down under its own weight
        const float wide = c.radius * (0.55f + 0.60f * out_);
        out.push_back(ink(crowns_[static_cast<size_t>(c.shape)],
                          sized(standing(c.position - c.axis * (0.10f * t * c.height), c.axis, c.turn), {wide, std::max(0.02f, c.height * up), wide})));
    }
    for (const Film& f : films_) {
        const float t = std::clamp((f.age - back) / f.lifetime, 0.0f, 1.0f);
        if (near_(f.position)) {
            continue;
        }
        const float up = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t); // up at once; it tears before it can fall far
        const float wide = f.radius * (0.55f + 0.95f * std::sqrt(t));
        const float tall = std::max(0.02f, f.height * (up - 0.45f * t * t));
        nu::DrawItem d = ink(film_, sized(standing(f.position + kUp * (f.sag * back) - f.axis * 0.015f, f.axis, f.turn), {wide, tall, wide}));
        d.material.metallic = 3.0f; // a film
        d.material.rim = {0.0f, t, f.seed, 0.0f};
        d.blend = nu::BlendMode::Alpha;
        out.push_back(d);
    }
    for (const Jet& j : jets_) {
        const float t = std::clamp((j.age - back) / j.lifetime, 0.0f, 1.0f);
        if (j.age <= back) {
            continue;
        }
        const float up = std::sin(3.14159265f * std::pow(t, 0.70f));
        const float wide = j.width * (1.0f - 0.35f * t);
        out.push_back(ink(jet_, sized(standing(j.position - kUp * 0.02f, kUp, j.height * 9.0f), {wide, std::max(0.02f, j.height * up), wide}), 0.25f));
    }
    for (const Ring& r : rings_) {
        const float t = std::clamp((r.age - back) / r.lifetime, 0.0f, 1.0f);
        if (r.age <= back) {
            continue;
        }
        const float wide = glm::mix(r.from, r.to, 1.0f - (1.0f - t) * (1.0f - t));
        const float tall = r.height * std::min(1.0f, t * 8.0f) * (1.0f - t) * (1.0f - t);
        if (tall > 0.0025f) {
            constexpr float kUnder = 0.3f; // hung from below, so it is drawn before whatever stands in it
            nu::DrawItem d = ink(ring_, sized(standing(r.position - kUp * (kUnder - 0.012f), kUp, 0.0f), {wide, kUnder, wide}));
            d.material.metallic = 4.0f; // a ripple
            d.material.rim = {0.0f, std::min(0.18f, 8.0f * tall / wide), 0.0f, 0.0f};
            d.blend = nu::BlendMode::Alpha;
            out.push_back(d);
        }
    }
    for (const Blister& b : blisters_) {
        if (b.age <= back) {
            continue;
        }
        const float size = b.size * std::sqrt(std::clamp((b.age - back) / b.lifetime, 0.0f, 1.0f));
        out.push_back(ink(dome_, sized(standing(b.position - kUp * 0.004f, kUp, 0.0f), {size, 0.8f * size, size})));
    }
    for (const Clot& c : clots_) {
        const nu::Vec3 at = c.position - c.velocity * back;
        if (near_(at)) {
            continue;
        }
        const float t = std::clamp((c.age - back) / c.lifetime, 0.0f, 1.0f);
        nu::DrawItem d = ink(gobbets_[static_cast<size_t>(c.shape)],
                             glm::translate(nu::Mat4{1.0f}, at) * glm::rotate(nu::Mat4{1.0f}, c.turn - c.spin * back, c.axis) *
                                 glm::scale(nu::Mat4{1.0f}, nu::Vec3{1.15f, 0.8f, 1.0f} * (c.size * std::min(1.0f, (1.0f - t) * 5.0f))));
        d.material.mapFlags = nu::kMapLava;
        d.material.emissive = {0.0f, 0.0f, 0.0f, std::pow(1.0f - t, c.under ? 1.1f : 0.6f)};
        d.material.roughness = 1.0f;
        out.push_back(d);
    }
    for (const Print& p : prints_) {
        const float t = std::max(0.0f, p.age - back) / kPrintSeconds;
        const float size = 2.0f * p.radius;
        nu::DrawItem d = ink(plane_, sized(standing(p.position + kUp * 0.022f, kUp, p.turn), {size, 1.0f, size}));
        d.material.metallic = 2.0f; // a splat
        d.material.rim = {p.seed, std::min(1.0f, 0.5f + 4.0f * t), glm::smoothstep(0.35f, 1.0f, t), 0.0f};
        d.blend = nu::BlendMode::Alpha;
        out.push_back(d);
    }
    for (size_t l = 0; l < cords_.size(); ++l) {
        const nu::Vec4 collar = glm::mix(heldCollars_[l], collars_[l], 1.0f - std::clamp(back * 60.0f, 0.0f, 1.0f));
        if (collar.w > 0.01f) {
            out.push_back(ink(collar_, sized(standing(nu::Vec3{collar} - kUp * 0.01f, kUp, 1.3f * static_cast<float>(l)), {0.15f, collar.w, 0.15f})));
        }
        for (const Cord& c : cords_[l]) {
            if (c.grown <= 0.0f) {
                continue;
            }
            const nu::Vec3 tip = glm::mix(c.tip, c.heldTip, std::clamp(back * 60.0f, 0.0f, 1.0f));
            const float length = glm::length(tip - c.root);
            if (length < 0.02f) {
                continue;
            }
            const float thin = c.width * std::clamp(0.24f / length, 0.35f, 1.3f); // the longer it is drawn, the thinner
            out.push_back(ink(cord_, sized(standing(c.root - kUp * 0.01f, (tip - c.root) / length, c.side), {thin, length, thin})));
        }
    }
    for (const Glow& g : glows_) {
        const float t = std::clamp((g.age - back) / g.lifetime, 0.0f, 1.0f);
        const float heat = (1.0f - t) * (1.0f - t) * g.power;
        const nu::Vec3 at = g.position - g.velocity * back;
        const nu::Vec3 color = nu::Vec3{1.0f, 0.10f + 0.28f * heat * heat, 0.01f + 0.05f * heat * heat} * (3.4f * heat);
        const float size = g.size * (0.6f + 0.5f * std::sqrt(t));
        if (g.normal.y > 0.7f) { // a raft of melt on the ink, crusting over as it goes down, and its light in the swell
            const float turn = 5.0f * (at.x + at.z);
            const nu::Vec3 x{std::cos(turn), 0.0f, std::sin(turn)};
            const float half = 0.36f * g.size * (0.55f + 0.45f * std::min(1.0f, t * 6.0f)) * (1.0f - 0.45f * t);
            appendLavaPool(view, at + kUp * 0.03f, x * half, nu::Vec3{x.z, 0.0f, -x.x} * (-0.8f * half), std::pow(1.0f - t, 1.6f), 1.0f - glm::smoothstep(0.55f, 1.0f, t), out);
            appendPool(view, at + kUp * 0.06f, size, color * 0.09f, out);
        } else {
            const nu::Vec3 side = glm::normalize(glm::cross(kUp, g.normal));
            for (int k = 0; k < 6; ++k) { // the melt goes down inside the sheet, drawn out into ribbons
                const float own = std::sin(12.9f * static_cast<float>(k) + 7.0f * g.position.x); // -1..1, its own for each
                const float thin = (0.07f + 0.05f * own * own) * g.size * (1.0f - 0.5f * t);
                const nu::Vec3 p = at + side * ((static_cast<float>(k) - 2.5f) * 0.085f * g.size) - kUp * (0.9f * own * t);
                appendStreak(view, p, kUp * ((0.18f + 0.95f * t) * (0.75f + 0.35f * own) * g.size * 0.55f), thin, color * (0.42f + 0.22f * own), out);
            }
        }
    }
    for (const Flame& f : flames_) {
        const float t = std::clamp((f.age - back) / f.lifetime, 0.0f, 1.0f);
        const float size = f.size * (0.7f + 0.6f * t);
        appendFire(view, f.position - f.velocity * back, kUp, size * 1.4f, size * 2.0f, 1.2f, 0.85f * (1.0f - 0.5f * t), t, f.seed, out, false);
    }
    for (const Steam& s : steam_) {
        if (s.age <= back) {
            continue;
        }
        const float t = std::clamp((s.age - back) / s.lifetime, 0.0f, 1.0f);
        const float size = s.size * (0.7f + 1.5f * std::sqrt(t));
        const nu::Vec3 at = s.position - s.velocity * back;
        nu::DrawItem d = view.facing(at, size, size * 1.15f);
        const float clear = glm::mix(0.45f, 1.0f, view.aimClearance(at - kUp * (0.4f * size), at + kUp * (0.4f * size)));
        d.material.baseColor = {2.6f, 2.5f, 2.45f, s.density * clear * std::min(1.0f, t * 10.0f) * (1.0f - t)};
        d.material.emissive = {0.0f, 0.0f, 0.0f, s.seed};
        d.material.mapFlags = nu::kMapMist;
        d.blend = nu::BlendMode::Alpha;
        out.push_back(d);
    }
}

} // namespace nine
