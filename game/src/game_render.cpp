// Frame render: scene draws (map objects, auras, zones), scene mood, UI pass.
#include "game_app.hpp"

#include "game_constants.hpp"
#include "game_math.hpp"
#include "kit_math.hpp"
#include "arena_dressing.hpp"
#include "arena_fx.hpp"
#include "arena_greybox.hpp"
#include "procgen.hpp"
#include "props.hpp"
#include "ui/menus.hpp"
#include "ui/theme.hpp"
#include "nu/assets/texture_loader.hpp"
#include "nu/core/log.hpp"
#include "nu/core/paths.hpp"

#include <imgui.h>
#include <imgui_impl_vulkan.h>
#include <imgui_internal.h> // ImGui::GetHoveredID (menu hover sound)

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <iterator>
#include <limits>
#include <optional>

namespace nine {

// A chipped six-sided rock and a tapered arc on the unit sphere. Build once per arena.
void GameApp::createLavaMeshes(nu::MeshFactory& factory) {
    std::vector<nu::Vertex> v;
    std::vector<uint32_t> indices;
    auto triangle = [&](nu::Vec3 a, nu::Vec3 b, nu::Vec3 c) {
        const auto n = glm::normalize(glm::cross(b - a, c - a));
        for (auto point : {a, b, c}) {
            indices.push_back(static_cast<uint32_t>(v.size()));
            v.push_back({point, n, {0.0f, 0.0f}});
        }
    };
    constexpr nu::Vec3 edge[] = {{.53f, .08f, .1f}, {.21f, -.1f, .44f}, {-.34f, .03f, .35f},
                                 {-.48f, -.12f, -.07f}, {-.25f, .1f, -.47f}, {.3f, .02f, -.39f}};
    for (int i = 0; i < 6; ++i) {
        triangle(edge[(i + 1) % 6], edge[i], {.14f, .52f, -.09f});
        triangle(edge[i], edge[(i + 1) % 6], {-.12f, -.5f, .12f});
    }
    basaltMesh_ = factory.create(v, indices);
    v.clear();
    indices.clear();
    const auto ring = [](int i, int j) {
        const float t = static_cast<float>(i) / 32.0f;
        const float a = t * 2.72f;
        const float b = static_cast<float>(j) * 1.5707963f;
        const float width = .002f + .035f * std::sin(t * 3.14159f) * (.8f + .2f * std::sin(a * 13.0f));
        const float r = 1.0f + width * std::cos(b);
        return nu::Vec3{r * std::cos(a), r * std::sin(a), .04f * std::sin(a * 5.0f) + width * std::sin(b)};
    };
    for (int i = 0; i < 32; ++i) {
        for (int j = 0; j < 4; ++j) {
            triangle(ring(i, j), ring(i + 1, j), ring(i + 1, j + 1));
            triangle(ring(i, j), ring(i + 1, j + 1), ring(i, j + 1));
        }
    }
    currentMesh_ = factory.create(v, indices);
}

void GameApp::drawBarrierAura(nu::RenderScene& scene) {
    const bool active = barrierActive();
    if (!active && player_.barrierFade <= 0.0f) {
        return;
    }
    const auto centre = active ? playerRenderPosition() : player_.barrierEndPos;
    const float fade = active ? 1.0f : player_.barrierFade / 0.35f;
    const float age = tuning_.abilities.barrier.duration - player_.barrierTimer + (1.0f - fade) * .35f;
    const float shatter = player_.barrierShattered ? 1.0f - fade : 0.0f;
    const float radius = 1.48f * glm::smoothstep(-.05f, .26f, age);
    const float heat = fade * (1.0f + .7f * std::exp(-std::abs(age - .24f) * 24.0f));
    const auto base = glm::scale(glm::translate(nu::Mat4{1.0f}, centre), nu::Vec3{radius});
    const auto facing = playerFlatForward();
    const float yaw = std::atan2(facing.x, facing.z);
    for (int band = 0; band < 3; ++band) {
        const float b = static_cast<float>(band);
        auto orbit = glm::rotate(base, yaw + .65f * std::sin(age + b * 2.1f), nu::Vec3{0, 1, 0});
        orbit = glm::rotate(orbit, .64f * std::cos(age + b * 2.1f), nu::Vec3{1, 0, 0});
        for (int arc = 0; arc < 2; ++arc) {
            const float angle = b * 2.3f + age * (1.3f + b * .27f) + static_cast<float>(arc) * 3.14159f;
            const auto frame = glm::rotate(orbit, angle, nu::Vec3{0, 0, 1});
            nu::DrawItem flow;
            flow.mesh = &currentMesh_;
            flow.transform = frame;
            flow.material.baseColor = {1.0f, .26f, .02f, .64f * fade};
            flow.material.emissive = {3.2f * heat, .48f * heat, .025f * heat, 1.0f};
            flow.blend = nu::BlendMode::Additive;
            flow.castShadow = false;
            scene.draws.push_back(flow);
            for (int i = 0; i < 5; ++i) {
                const float f = static_cast<float>(i);
                auto local = glm::rotate(frame, .44f + f * .46f, nu::Vec3{0, 0, 1});
                local = glm::translate(local, nu::Vec3{1.0f + shatter * (.5f + .17f * f), 0, .065f * std::sin(f * 4 + b)});
                local = glm::rotate(local, 1.57f, nu::Vec3{0, 0, 1});
                local = glm::rotate(local, .55f * std::sin(f + age) + shatter * 6, nu::Vec3{0, 1, 0});
                nu::DrawItem shard;
                shard.mesh = &basaltMesh_;
                shard.transform = glm::scale(local, nu::Vec3{.47f, .16f, .28f} * (1.0f - .15f * std::abs(f - 2)));
                shard.material.baseColor = {.035f, .021f, .018f, .96f * fade};
                shard.material.emissive.w = std::min(1.0f, .42f * heat);
                shard.material.mapFlags = nu::kMapLava;
                shard.blend = nu::BlendMode::Alpha;
                shard.castShadow = false;
                scene.draws.push_back(shard);
            }
        }
    }
    scene.pointLights.push_back({centre + nu::Vec3{0, .6f, 0}, 4.0f, {1, .38f, .08f}, 2.0f * heat});
}

void GameApp::drawScorchZones(nu::RenderScene& scene) {
    const SpriteView sprites(camera(), envArt_.sprite());
    int index = 0;
    for (const ScorchZone& z : scorchZones_) {
        if (!z.molten) {
            continue; // the dash's track: AbilityFx
        }
        const float t = std::clamp(z.remaining / std::max(0.01f, z.duration), 0.0f, 1.0f);
        const float churn = 0.8f + 0.2f * std::sin(static_cast<float>(ImGui::GetTime()) * 4.0f + z.position.x * 1.7f);
        const float r = z.radius * 1.35f;
        appendLavaPool(sprites, z.position + nu::Vec3{0.0f, 0.03f, 0.0f}, {r, 0.0f, 0.0f}, {0.0f, 0.0f, -r},
                       (0.25f + 0.6f * t) * churn, std::min(1.0f, t * 5.0f), scene.draws);
        // A molten wake leaves ~20 patches: light a few of them to save the light budget.
        if (index++ % 6 == 0) {
            scene.pointLights.push_back({z.position + nu::Vec3{0.0f, 0.6f, 0.0f}, z.radius * 3.5f,
                                         {1.0f, 0.42f, 0.12f}, 3.5f * t});
        }
    }
}

void GameApp::drawLavaWaves(nu::RenderScene& scene) {
    // The two vents are fixed at release even if the player turns or runs away.
    constexpr float kMeet = 2.5f;     // metres from the start where the two flows join
    constexpr float kSegment = 0.5f;
    const SpriteView sprites(camera(), envArt_.sprite());
    const LavaWaveTuning& w = tuning_.abilities.lavaWave;
    const auto rock = [&](const nu::Vec3& at, const nu::Vec3& dir, float width, float length, float height,
                           float heat, float alpha, const nu::Vec3& lean = nu::Vec3{0.0f}) {
        const nu::Vec3 side = glm::normalize(glm::cross(nu::Vec3{0, 1, 0}, dir));
        nu::Mat4 basis{1.0f};
        basis[0] = nu::Vec4{side * width, 0.0f};
        basis[1] = nu::Vec4{glm::normalize(nu::Vec3{0.0f, 1.0f, 0.0f} + lean) * height, 0.0f};
        basis[2] = nu::Vec4{dir * length, 0.0f};
        nu::DrawItem d;
        d.mesh = &basaltMesh_;
        d.transform = glm::translate(nu::Mat4{1.0f}, at + nu::Vec3{0.0f, height * 0.5f, 0.0f}) * basis;
        d.material.baseColor.a = alpha;
        d.material.emissive = {0.0f, 0.0f, 0.0f, heat};
        d.material.mapFlags = nu::kMapLava;
        d.material.roughness = 1.0f;
        d.castShadow = false;
        if (alpha < 0.999f) {
            d.blend = nu::BlendMode::Alpha;
        }
        scene.draws.push_back(d);
    };

    for (LavaWave wave : lavaWaves_) {
        const float speed = std::max(0.1f, w.speed);
        wave.age = std::max(0.0f, wave.age - renderBack_);
        if (wave.settled <= 0.0f) {
            wave.front = std::max(0.0f, wave.front - speed * renderBack_);
        }
        const nu::Vec3 side = glm::cross(wave.dir, nu::Vec3{0.0f, 1.0f, 0.0f});
        const auto groundAt = [&](const nu::Vec3& p) { return nu::Vec3{p.x, terrain_.surfaceHeight(p), p.z}; };
        const auto halfAt = [&](float along) {
            return waveHalfWidth((along + kLavaWaveStart) / std::max(0.5f, w.range), w.startWidth, w.endWidth);
        };

        const auto stream = [&](int i, float along) {
            return groundAt(glm::mix(wave.vents[i], wave.origin + wave.dir * kMeet, along / kMeet));
        };
        // The cooling path: each strip glows from when the crest passed it.
        for (float along = 0.0f; along < wave.front; along += kSegment) {
            const float passed = wave.age - along / speed;
            const float heat = std::clamp(1.0f - passed / (kLavaWaveCool + 0.4f), 0.0f, 1.0f);
            if (heat <= 0.02f) {
                continue;
            }
            const float mid = (along + std::min(along + kSegment, wave.front)) * .5f;
            const float glow = heat * heat * heat;
            const float fade = std::min(1.0f, heat * 4);
            if (mid < kMeet) { // two narrow flows closing in
                for (int i = 0; i < 2; ++i) {
                    const auto a = stream(i, along);
                    const auto b = stream(i, std::min(along + kSegment, wave.front));
                    const nu::Vec3 delta{b.x - a.x, 0.0f, b.z - a.z};
                    const float length = glm::length(delta);
                    const auto dir = length > .001f ? delta / length : wave.dir;
                    const float waviness = std::sin(mid * 9 + static_cast<float>(i));
                    const nu::Vec3 at = (a + b) * .5f + side * (.09f * waviness) + nu::Vec3{0.0f, .05f, 0.0f};
                    appendLavaPool(sprites, at, side * (.62f + .12f * waviness), dir * (length * .5f + .5f), .3f + .7f * glow, fade, scene.draws);
                }
            } else {
                for (int j = -1; j <= 1; ++j) {
                    const float f = static_cast<float>(j);
                    const float jitter = std::sin(mid * 16 + f * 43);
                    const auto at = groundAt(wave.origin + wave.dir * mid + side * (halfAt(mid) * (f * .58f + jitter * .06f)));
                    appendLavaPool(sprites, at + nu::Vec3{0.0f, .05f + .008f * f, 0.0f}, side * (halfAt(mid) * .62f), wave.dir * .85f,
                                   .25f + .75f * glow, fade, scene.draws);
                    // Slabs of crust riding the flow.
                    rock(at + side * (jitter * .4f) - nu::Vec3{0.0f, .04f, 0.0f}, glm::normalize(wave.dir + side * jitter),
                         .5f + .2f * jitter, .55f, .16f + .08f * jitter, .35f * glow, fade);
                }
            }
            // The ground breaks open: slabs heave up along both edges, stand a while and sink back.
            const int step = static_cast<int>(std::lround(along / kSegment));
            const float up = glm::smoothstep(0.0f, 0.10f, passed) * (1.0f - glm::smoothstep(0.9f, 2.4f, passed));
            if (up > 0.02f) {
                for (int j = 0; j < 4; ++j) {
                    const int id = step * 4 + j;
                    if (procgen::hash01(id, 701) < 0.35f) {
                        continue; // gaps: broken ground, not a fence
                    }
                    const float edge = j < 2 ? -1.0f : 1.0f;
                    const float size = procgen::hash01(id, 702) * procgen::hash01(id, 703); // mostly rubble, a few big ones
                    const float low = std::min(1.0f, 0.45f + 0.35f * mid);                 // low beside him: he stays in view
                    const nu::Vec3 at = groundAt(wave.origin + wave.dir * (mid + procgen::range(id, 704, -0.3f, 0.3f)) +
                                                 side * (edge * halfAt(mid) * procgen::range(id, 705, 0.82f, 1.22f)));
                    const nu::Vec3 lean = side * (edge * procgen::range(id, 706, 0.1f, 0.9f)) + wave.dir * procgen::range(id, 707, -0.3f, 0.7f);
                    rock(at - nu::Vec3{0.0f, 0.1f, 0.0f}, glm::normalize(wave.dir + side * procgen::range(id, 708, -1.6f, 1.6f)),
                         0.22f + 0.45f * size, 0.28f + 0.5f * size, (0.35f + 1.5f * size) * low * up, 0.10f + 0.45f * glow, 1.0f, lean);
                }
            }
            // Fire stands on the fresh melt.
            const float burn = 1.0f - passed / 1.1f;
            if (burn > 0.0f && passed > 0.03f) {
                for (int j = 0; j < 3; ++j) {
                    const float seed = static_cast<float>(step * 3 + j);
                    const float across = std::sin(seed * 7.7f) * 0.8f;
                    const float height = (1.5f + 0.7f * std::sin(seed * 3.1f)) * std::sqrt(burn);
                    const nu::Vec3 at = groundAt(wave.origin + wave.dir * mid + side * (halfAt(mid) * across));
                    appendTongue(sprites, at + nu::Vec3{0.0f, height * 0.45f, 0.0f}, glm::normalize(nu::Vec3{0.0f, 1.0f, 0.0f} - wave.dir * 0.25f),
                                 height * 0.6f, height, nu::Vec3{2.4f * burn}, seed, scene.draws);
                }
            }
        }

        // The crest: humps of molten rock across the front; it sinks once the wave stops.
        const float sink = std::clamp(1.0f - wave.settled / 0.35f, 0.0f, 1.0f);
        if (sink > 0.0f) {
            const float half = halfAt(wave.front);
            const bool joined = wave.front >= kMeet;
            const int humps = joined ? 7 : 2;
            for (int k = 0; k < humps; ++k) {
                float lateral = 0.0f;
                if (joined) {
                    lateral = (static_cast<float>(k) / static_cast<float>(humps - 1) * 2.0f - 1.0f) * half * 0.85f;
                }
                const float phase = wave.age * 13.0f + static_cast<float>(k) * 1.7f + wave.origin.x;
                const float wobble = 0.5f + 0.5f * std::sin(phase);
                const float rise = std::min(1.0f, wave.age / 0.12f); // erupts out of the ground
                const float height = (joined ? 1.75f : 1.15f) * (0.75f + 0.45f * wobble) * rise * sink;
                const auto at = joined ? groundAt(wave.origin + wave.dir * wave.front + side * lateral)
                                       : stream(k, wave.front);
                rock(at, wave.dir, joined ? 1.23f : .92f, 1.15f, height, 1.0f, 1.0f);
                const auto tilt = glm::normalize(wave.dir + side * (wobble - .5f));
                rock(at + nu::Vec3{0, height * .25f, 0} - wave.dir * .12f, tilt,
                     .96f, .96f, height * .93f, .45f, 1.0f);
                // Broken slabs ride its face, tipped the way it rolls.
                rock(at + wave.dir * (.35f + .2f * wobble), tilt, .42f, .30f, height * (.75f + .5f * wobble), .22f, 1.0f, wave.dir * .8f);
                appendTongue(sprites, at + nu::Vec3{0.0f, height * 1.05f, 0.0f}, glm::normalize(nu::Vec3{0.0f, 1.0f, 0.0f} - wave.dir * .5f),
                             1.3f * sink, 2.1f * rise * sink, nu::Vec3{2.8f * sink}, static_cast<float>(k) * 9.7f, scene.draws);
            }
            const nu::Vec3 crest = groundAt(wave.origin + wave.dir * wave.front);
            scene.pointLights.insert(scene.pointLights.begin(),
                                     {crest + nu::Vec3{0.0f, 1.2f, 0.0f}, 10.0f, {1.0f, 0.42f, 0.1f}, 16.0f * sink});
        }
        // The path lights the ruins round it as it cools.
        const float ember = std::clamp(1.0f - wave.settled / kLavaWaveCool, 0.0f, 1.0f);
        for (const float part : {0.3f, 0.75f}) {
            scene.pointLights.push_back({groundAt(wave.origin + wave.dir * (wave.front * part)) + nu::Vec3{0.0f, 0.7f, 0.0f}, 5.5f,
                                         {1.0f, 0.34f, 0.06f}, 6.0f * ember * ember});
        }
    }
}

void GameApp::drawImpacts(nu::RenderScene& scene) {
    // Marks first (they sit on surfaces), then the burst, then the flash lights. Flashes go to
    // the front of the light list so a busy frame never drops them past kMaxPointLights.
    const SpriteView sprites(camera(), envArt_.sprite());
    for (const ImpactDecal& d : impactDecals_) {
        const float t = d.age / d.lifetime;
        if (!d.ink) { // burnt into the stone itself
            nu::BurnMark burn;
            burn.from = burn.to = d.position;
            burn.halfWidth = d.radius;
            burn.seed = d.spin * 6.0f;
            burn.heat = nu::Vec2{std::pow(std::max(0.0f, 1.0f - d.age / (0.45f * d.lifetime)), 1.5f)};
            burn.charring = nu::Vec2{std::min(1.0f, 2.2f * (1.0f - t))};
            scene.burns.push_back(burn);
            continue;
        }
        const float fade = 1.0f - std::clamp((t - 0.6f) / 0.4f, 0.0f, 1.0f);
        const float glow = std::pow(std::max(0.0f, 1.0f - d.age / (d.ink ? 0.5f : 0.9f)), 2.0f);
        const nu::Vec3 n = d.normal;
        const nu::Vec3 ref = std::abs(n.y) < 0.9f ? nu::Vec3{0.0f, 1.0f, 0.0f} : nu::Vec3{1.0f, 0.0f, 0.0f};
        nu::Vec3 tx = glm::normalize(glm::cross(ref, n));
        nu::Vec3 tz = glm::cross(tx, n);
        const float c = std::cos(d.spin);
        const float sn = std::sin(d.spin);
        const nu::Vec3 rx = tx * c + tz * sn;
        const nu::Vec3 rz = glm::cross(rx, n);
        const float size = d.radius * 2.0f;
        nu::Mat4 basis{1.0f};
        basis[0] = nu::Vec4{rx * size, 0.0f};
        basis[1] = nu::Vec4{n * 0.02f, 0.0f};
        basis[2] = nu::Vec4{rz * size * 0.8f, 0.0f};
        basis[3] = nu::Vec4{d.position, 1.0f};
        nu::DrawItem mark;
        mark.mesh = &cylinderMesh_;
        mark.transform = basis;
        mark.material.baseColor = {0.03f, 0.07f, 0.04f, 0.85f * fade};
        mark.material.emissive = {0.08f * glow, 0.45f * glow, 0.1f * glow, 1.0f};
        mark.material.roughness = 0.15f; // wet
        mark.blend = nu::BlendMode::Alpha;
        mark.castShadow = false;
        // A wider, fainter halo just behind the core softens the edge of the disc.
        nu::DrawItem halo = mark;
        halo.transform[0] *= 1.6f;
        halo.transform[2] *= 1.6f;
        halo.transform[3] = nu::Vec4{d.position - n * 0.006f, 1.0f};
        halo.material.baseColor.a *= 0.35f;
        halo.material.emissive = {mark.material.emissive.x * 0.3f, mark.material.emissive.y * 0.3f,
                                  mark.material.emissive.z * 0.3f, 1.0f};
        scene.draws.push_back(halo);
        scene.draws.push_back(mark);
    }

    for (const ImpactParticle& p : impactParticles_) {
        const float t = std::clamp(p.age / p.lifetime, 0.0f, 1.0f);
        if (p.rock) { // a chunk of crust, tumbling and going dark
            const nu::Vec3 axis = glm::normalize(nu::Vec3{p.velocity.z, 0.4f, -p.velocity.x} + nu::Vec3{0.01f});
            nu::DrawItem chunk;
            chunk.mesh = &basaltMesh_;
            chunk.transform = glm::translate(nu::Mat4{1.0f}, p.position - p.velocity * renderBack_) *
                              glm::rotate(nu::Mat4{1.0f}, (p.age - renderBack_) * 9.0f + p.lifetime * 40.0f, axis) *
                              glm::scale(nu::Mat4{1.0f}, nu::Vec3{p.scale * 1.3f, p.scale * 0.8f, p.scale} * std::min(1.0f, (1.0f - t) * 4.0f));
            chunk.material.emissive = {0.0f, 0.0f, 0.0f, 0.75f * (1.0f - t)};
            chunk.material.mapFlags = nu::kMapLava;
            chunk.material.roughness = 1.0f;
            chunk.castShadow = false;
            scene.draws.push_back(chunk);
            continue;
        }
        if (!p.ink) { // sparks and gobbets of melt, drawn out along their flight
            const float cool = 1.0f - t;
            const nu::Vec3 at = p.position - p.velocity * renderBack_;
            if (p.lava) {
                appendStreak(sprites, at, p.velocity * 0.024f, p.scale * 0.45f, nu::Vec3{8.0f, 1.9f, 0.14f} * cool, scene.draws);
            } else {
                appendSpark(sprites, at, p.velocity * 0.020f, p.scale * 0.13f, nu::Vec3{15.0f, 4.6f, 0.6f} * (cool * cool), scene.draws);
            }
            continue;
        }
        if (p.black) { // a gobbet of ink, drawn out along its flight
            const float speed = glm::length(p.velocity);
            const nu::Vec3 along = speed > 0.1f ? p.velocity / speed : nu::Vec3{0.0f, 1.0f, 0.0f};
            const nu::Vec3 hinge = glm::cross(nu::Vec3{0.0f, 1.0f, 0.0f}, along);
            const nu::Quat turn = glm::length(hinge) > 1.0e-3f
                                      ? glm::angleAxis(std::acos(std::clamp(along.y, -1.0f, 1.0f)), glm::normalize(hinge))
                                      : nu::Quat{1.0f, 0.0f, 0.0f, 0.0f};
            nu::DrawItem drop;
            drop.mesh = &basaltMesh_;
            drop.transform = glm::translate(nu::Mat4{1.0f}, p.position - p.velocity * renderBack_) *
                             glm::mat4_cast(turn) *
                             glm::scale(nu::Mat4{1.0f}, nu::Vec3{1.0f, 1.0f + 0.3f * speed, 1.0f} * (p.scale * std::min(1.0f, (1.0f - t) * 3.0f)));
            drop.material.baseColor = {0.010f, 0.009f, 0.014f, 1.0f};
            drop.material.roughness = 0.08f;
            scene.draws.push_back(drop);
            continue;
        }
        nu::DrawItem bit;
        bit.mesh = &projectileMesh_;
        bit.transform = glm::translate(nu::Mat4{1.0f}, p.position - p.velocity * renderBack_) *
                        glm::scale(nu::Mat4{1.0f}, nu::Vec3{p.scale * (1.0f - t * 0.6f)});
        bit.material.baseColor = {0.04f, 0.1f, 0.05f, 1.0f - t * t};
        bit.material.emissive = {0.05f, 0.35f * (1.0f - t), 0.08f, 1.0f};
        bit.material.roughness = 0.2f;
        bit.blend = nu::BlendMode::Alpha;
        bit.castShadow = false;
        scene.draws.push_back(bit);
    }

    std::vector<nu::PointLight> flashes;
    for (const ImpactFlash& f : impactFlashes_) {
        const float t = std::clamp(f.age / f.lifetime, 0.0f, 1.0f);
        flashes.push_back({f.position, f.radius, f.color, f.intensity * (1.0f - t) * (1.0f - t)});
    }
    scene.pointLights.insert(scene.pointLights.begin(), flashes.begin(), flashes.end());
}

const std::vector<nu::DrawItem>& GameApp::poolCurb(float radius) {
    // One mesh per radius (the editor's slider moves in small steps), turned differently per pool.
    const int key = static_cast<int>(std::lround(radius * 20.0f));
    auto [it, fresh] = poolCurbs_.try_emplace(key);
    if (!fresh) {
        return it->second;
    }
    SceneBuilder scene;
    for (const CurbBlock& block : poolCurbBlocks(radius)) {
        BlockStyle style;
        style.seed = block.id;
        style.bevel = 0.045f;
        style.jitter = 0.015f;
        style.wet = 0.3f;
        scene[EnvMat::Limestone].block(block.at, block.size, nu::Vec3{procgen::range(block.id, 75, 0.7f, 0.95f)}, style);
    }
    envArt_.upload(renderer().meshes(), scene, curbMeshes_, it->second);
    return it->second;
}

void GameApp::drawMapObjects(nu::RenderScene& scene, bool editorView) {
    const SceneryModels scenery = sceneryModels();
    const SpriteView sprites(camera(), envArt_.sprite());
    const float time = static_cast<float>(ImGui::GetTime());
    for (size_t i = 0; i < arenaMap_.objects.size(); ++i) {
        const MapObject& obj = arenaMap_.objects[i];
        const bool selected = editorView && editorSelection_ == static_cast<int>(i);
        if (obj.kind == MapObjectKind::InkPool) {
            // A sunken stone basin (as in the Arena I reference): a broken curb of dressed blocks
            // around still ink that sits above the paving.
            nu::DrawItem pool;
            pool.mesh = &cylinderMesh_;
            pool.transform = glm::translate(nu::Mat4{1.0f}, obj.position + nu::Vec3{0.0f, 0.1f, 0.0f}) *
                             glm::scale(nu::Mat4{1.0f}, nu::Vec3{obj.radius * 2.0f, 0.1f, obj.radius * 2.0f});
            const nu::Mat4 at = procgen::trs(obj.position, poolCurbYaw(obj), nu::Vec3{1.0f});
            for (nu::DrawItem curb : poolCurb(obj.radius)) {
                curb.transform = at;
                if (selected) {
                    curb.material.emissive = {0.55f, 0.42f, 0.15f, 1.0f};
                }
                scene.draws.push_back(curb);
            }
            const float glow = 0.8f + 0.2f * std::sin(static_cast<float>(ImGui::GetTime()) * 1.3f +
                                                       static_cast<float>(i));
            // Ink: still, near-black, with a cold oily sheen; no light of its own.
            pool.material.baseColor = {0.006f, 0.007f, 0.009f, 1.0f};
            pool.material.roughness = 0.06f;
            pool.material.metallic = 0.6f;
            pool.material.mapFlags = nu::kMapWater;
            pool.material.emissive = selected ? nu::Vec4{0.6f, 0.4f, 0.2f, 1.0f}
                                              : nu::Vec4{0.004f * glow, 0.006f * glow, 0.009f * glow, 1.0f};
            pool.castShadow = false;
            scene.draws.push_back(pool);
        } else if (isPropKind(obj.kind)) {
            const PropPose pose = propPose(i);
            const size_t first = scene.draws.size();
            appendPropDraws(obj, pose, scenery, time, selected, scene.draws, scene.pointLights);
            for (size_t d = first; d < scene.draws.size(); ++d) {
                scene.draws[d].isStatic = !pose.moving;
            }
            if (obj.kind == MapObjectKind::Brazier && pose.stage != PropStage::Broken) {
                appendFlames(sprites, brazierFirePosition(pose.at), std::max(0.1f, obj.scale),
                             brazierFlicker(time, procgen::seedFrom(obj.position)), procgen::seedFrom(obj.position), scene.draws);
            }
        } else if (editorView && isEnemyKind(obj.kind) &&
                   enemyAnim_.appendMarker(scene.draws, obj.kind == MapObjectKind::Imp ? EnemyType::Imp : EnemyType::Hellhound,
                                           obj.position, glm::radians(obj.yaw), selected)) {
            continue;
        } else if (obj.kind == MapObjectKind::Hellhound && editorView) {
            nu::DrawItem enemy; // a low, long block
            enemy.mesh = &cubeMesh_;
            enemy.transform = glm::translate(nu::Mat4{1.0f}, obj.position + nu::Vec3{0.0f, 0.55f, 0.0f}) *
                              glm::scale(nu::Mat4{1.0f}, nu::Vec3{0.55f, 1.1f, 1.8f});
            enemy.material.baseColor = selected ? nu::Vec4{0.9f, 0.35f, 0.2f, 1.0f} : nu::Vec4{0.12f, 0.07f, 0.06f, 1.0f};
            enemy.material.emissive = selected ? nu::Vec4{0.5f, 0.15f, 0.05f, 1.0f} : nu::Vec4{0.3f, 0.06f, 0.02f, 1.0f};
            scene.draws.push_back(enemy);
        } else if (obj.kind == MapObjectKind::Imp && editorView) {
            nu::DrawItem enemy;
            enemy.mesh = &impMesh_;
            enemy.transform = glm::translate(nu::Mat4{1.0f}, obj.position + nu::Vec3{0.0f, 0.9f, 0.0f});
            enemy.material.baseColor = selected ? nu::Vec4{0.9f, 0.35f, 0.2f, 1.0f} : nu::Vec4{0.55f, 0.18f, 0.22f, 1.0f};
            enemy.material.emissive = selected ? nu::Vec4{0.5f, 0.15f, 0.05f, 1.0f} : nu::Vec4{0.0f};
            scene.draws.push_back(enemy);
        }
    }

    // Compulsory markers (the spawn capsule is an editor aid; hidden in play)
    if (editorView) {
        nu::DrawItem spawn;
        spawn.mesh = &playerMesh_;
        spawn.transform = glm::translate(nu::Mat4{1.0f}, arenaMap_.spawnPoint) *
                          glm::scale(nu::Mat4{1.0f}, nu::Vec3{0.85f, 0.85f, 0.85f});
        const bool sel = editorView && editorSelection_ == -2;
        spawn.material.baseColor = {0.25f, 0.75f, 0.35f, 1.0f};
        spawn.material.emissive = sel ? nu::Vec4{0.2f, 0.8f, 0.3f, 1.0f} : nu::Vec4{0.05f, 0.25f, 0.08f, 1.0f};
        scene.draws.push_back(spawn);
    }
    // Exit: always shown in the editor; in play only once the gate has opened.
    if (editorView || exitOpen()) {
        const bool sel = editorView && editorSelection_ == -1;
        const float pulse = 0.75f + 0.25f * std::sin(time * 1.9f);
        appendExitMarker(sprites, envArt_, arenaMap_.nextLevelPoint, time, sel ? 2.2f : 1.0f, scene.draws);
        if (!editorView) {
            scene.pointLights.push_back({arenaMap_.nextLevelPoint + nu::Vec3{0.0f, 1.0f, 0.0f}, 6.0f,
                                         {0.55f, 0.3f, 1.0f}, 3.0f * pulse});
        }
    }
}

void GameApp::drawAggroRadii(nu::RenderScene& scene) {
    for (size_t i = 0; i < arenaMap_.objects.size(); ++i) {
        const MapObject& obj = arenaMap_.objects[i];
        if (!isEnemyKind(obj.kind)) {
            continue;
        }
        const bool selected = editorSelection_ == static_cast<int>(i);
        constexpr int kSeg = 24;
        for (int s = 0; s < kSeg; ++s) {
            const float a0 = (static_cast<float>(s) / static_cast<float>(kSeg)) * 6.2831853f;
            const float a1 = (static_cast<float>(s + 1) / static_cast<float>(kSeg)) * 6.2831853f;
            const nu::Vec3 p0{obj.position.x + std::cos(a0) * obj.aggroRadius, 0.0f,
                              obj.position.z + std::sin(a0) * obj.aggroRadius};
            nu::Vec3 mid = (p0 + nu::Vec3{obj.position.x + std::cos(a1) * obj.aggroRadius, 0.0f,
                                          obj.position.z + std::sin(a1) * obj.aggroRadius}) *
                           0.5f;
            mid.y = terrain_.surfaceHeight(mid) + 0.16f;
            nu::DrawItem seg;
            seg.mesh = &projectileMesh_;
            seg.transform = glm::translate(nu::Mat4{1.0f}, mid) *
                            glm::scale(nu::Mat4{1.0f}, nu::Vec3{0.35f, 0.05f, 0.35f});
            seg.material.baseColor = {0.9f, 0.25f, 0.2f, 1.0f};
            seg.material.emissive = selected ? nu::Vec4{1.0f, 0.3f, 0.15f, 1.0f} : nu::Vec4{0.4f, 0.08f, 0.05f, 1.0f};
            scene.draws.push_back(seg);
        }
    }
}

void GameApp::applySceneMood(nu::RenderScene& scene) const {
    // Arena I, after the reference: a stagnant blue-grey dawn. The low sun never clears the wall
    // (it backlights it from the vale side), mist swallows every edge of the world; warmth comes
    // only from fire, embers and Scoriath himself.
    scene.time = static_cast<float>(ImGui::GetTime());
    constexpr nu::Vec3 kMist{0.085f, 0.1f, 0.118f};
    scene.clearColor = {kMist, 1.0f};
    scene.lightDir = {-0.38f, -0.42f, 0.82f};
    scene.lightColor = {0.78f, 0.74f, 0.66f};
    scene.lightWrap = 0.25f;
    scene.ambientColor = {0.12f, 0.14f, 0.17f};
    scene.ambientGroundColor = {0.05f, 0.05f, 0.055f};
    scene.fogColor = kMist;
    scene.fogDensity = 0.011f;
    scene.fogHeightDensity = 0.035f;
    scene.fogHeightFalloff = 0.5f;
    scene.fogBaseHeight = 0.0f;
    scene.fogMax = 1.0f;

    scene.shadow.center = {0.0f, 0.0f, 2.0f};
    scene.shadow.radius = 46.0f;
    scene.shadow.strength = 0.85f;

    scene.fillDir = {-0.45f, -0.62f, -0.64f}; // from behind the shore: what he sees of the ruins is lit
    scene.fillColor = {0.30f, 0.335f, 0.37f};
    scene.skyGlow = {0.20f, 0.19f, 0.13f};
    scene.post.aoIntensity = 1.0f;
    scene.post.exposure = 1.05f;
    scene.post.bloomIntensity = 0.7f;
    scene.post.bloomThreshold = 1.0f;
    scene.post.vignette = 0.3f;
    scene.post.grain = 0.03f;
    scene.post.saturation = 0.82f;
    scene.post.contrast = 1.06f;
    scene.post.lift = {0.004f, 0.006f, 0.009f}; // cold shadows
    scene.post.gain = {1.0f, 1.0f, 1.02f};

    // The ultimate: the light goes out of everything while he gathers it, and comes back all at once.
    const float gathered = std::clamp(-widen_ / 7.0f, 0.0f, 1.0f);
    scene.post.exposure *= (1.0f - 0.35f * gathered) * (1.0f + 0.45f * blast_ * blast_);
    scene.post.bloomIntensity += 0.45f * blast_ * blast_;

    // The nearer he comes to the ink fall, the more it takes: light, colour, the edges of his sight.
    if (screen_ == AppScreen::Playing || screen_ == AppScreen::Paused || screen_ == AppScreen::Cutscene) {
        const float from = arena_.island.wallZ - 12.0f;
        const float t = std::clamp((from - viewZ_) / (from - arenaMap_.nextLevelPoint.z), 0.0f, 1.0f);
        const float dread = t * t * (3.0f - 2.0f * t);
        scene.fogColor = scene.fogColor * glm::mix(nu::Vec3{1.0f}, nu::Vec3{0.50f, 0.47f, 0.56f}, dread);
        scene.fogDensity += 0.006f * dread;
        scene.post.exposure *= 1.0f - 0.14f * dread;
        scene.post.saturation -= 0.22f * dread;
        scene.post.vignette += 0.30f * dread;
        scene.post.grain += 0.03f * dread;
    }

    // Static lights: vale windows, gate runes, the ink shore and the ink fall.
    scene.pointLights.insert(scene.pointLights.end(), arena_.lights.begin(), arena_.lights.end());
    const float vale = valeLeft();
    for (const auto& [lights, share] : {std::pair{&arena_.valeLights, vale}, std::pair{&arena_.beyondLights, 1.0f - vale}}) {
        for (nu::PointLight light : *lights) {
            light.intensity *= share;
            scene.pointLights.push_back(light);
        }
    }

    // Out in the vale: a clear morning, on him and on the wall behind him. It goes as the vale goes.
    const float door = arena_.gateCenter.z;
    const float out = std::clamp((door + 2.0f - viewZ_) / 6.0f, 0.0f, 1.0f);
    const float day = out * out * (3.0f - 2.0f * out) * vale;
    if (day > 0.0f) {
        const auto toward = [day](auto& value, const auto& clear) { value = glm::mix(value, clear, day); };
        toward(scene.lightColor, nu::Vec3{2.05f, 1.86f, 1.50f});
        toward(scene.ambientColor, nu::Vec3{0.42f, 0.54f, 0.72f});
        toward(scene.ambientGroundColor, nu::Vec3{0.12f, 0.17f, 0.06f});
        toward(scene.fillColor, nu::Vec3{0.42f, 0.50f, 0.60f});
        toward(scene.fogDensity, 0.004f);
        toward(scene.fogHeightDensity, 0.006f);
        toward(scene.post.exposure, 1.0f);
        toward(scene.post.saturation, 1.02f);
        toward(scene.post.contrast, 1.02f);
        toward(scene.post.vignette, 0.12f);
        toward(scene.post.grain, 0.012f);
        toward(scene.post.lift, nu::Vec3{0.0f});
        toward(scene.post.gain, nu::Vec3{1.0f});
    }
}

void GameApp::drawEnemy(nu::RenderScene& scene, size_t index) {
    const Enemy& enemy = enemies_[index];
    if (enemyAnim_.appendDraws(scene.draws, index, enemy, tuning_) || !enemy.alive) {
        return;
    }
    // A missing model must still leave a readable, playable opponent.
    const EnemyArchetype& arch = archetype(enemy);
    if (enemy.type == EnemyType::Hellhound) {
        // Fallback: a long, low
        // charred body on four thin legs, head low and forward. Its embers stay dimmer than
        // Scoriath's. Crouches and glows red in the wind-up, stretches in the leap.
        const float rising = enemy.riseTimer > 0.0f ? std::pow(enemy.riseTimer / arch.riseDuration, 1.5f) : 0.0f;
        const float windup = enemy.windingUp ? 1.0f - enemy.windupTimer / std::max(0.01f, arch.windupDuration) : 0.0f;
        const bool leaping = enemy.ai == EnemyAiState::Lunge;
        const float crouch = 1.0f - 0.25f * windup;
        const float stretch = leaping ? 1.25f : 1.0f;
        const float lift = leaping ? 0.25f : 0.0f;
        const nu::Mat4 root = glm::translate(nu::Mat4{1.0f}, enemy.position + nu::Vec3{0.0f, lift - 1.3f * rising, 0.0f}) *
                              glm::rotate(nu::Mat4{1.0f}, enemy.yaw, nu::Vec3{0.0f, 1.0f, 0.0f});

        nu::Vec4 base{0.012f, 0.01f, 0.01f, 1.0f};
        nu::Vec4 glow{0.1f, 0.018f, 0.004f, 1.0f};
        if (enemy.windingUp) {
            glow = {0.15f + 2.6f * windup, 0.03f + 0.3f * windup, 0.01f, 1.0f};
        } else if (enemy.hitFlashTimer > 0.0f) {
            const float flash = enemy.hitFlashTimer / tuning_.feel.hitFlash;
            base = {0.6f, 0.35f + 0.25f * flash, 0.3f, 1.0f};
            glow = {2.0f * flash, 0.7f * flash, 0.3f * flash, 1.0f};
        } else if (!enemy.burnStacks.empty()) {
            base = {0.4f, 0.12f, 0.06f, 1.0f};
            glow = {0.6f, 0.18f, 0.04f, 1.0f};
        }
        const auto part = [&](const nu::Vec3& at, const nu::Vec3& size, float pitch, bool emissive) {
            nu::DrawItem d;
            d.mesh = &cubeMesh_;
            d.transform = root * glm::translate(nu::Mat4{1.0f}, at) *
                          glm::rotate(nu::Mat4{1.0f}, pitch, nu::Vec3{1.0f, 0.0f, 0.0f}) * glm::scale(nu::Mat4{1.0f}, size);
            d.material.baseColor = base;
            d.material.emissive = emissive ? glow : nu::Vec4{glow.x * 0.15f, glow.y * 0.15f, glow.z * 0.15f, 1.0f};
            d.material.roughness = 0.9f;
            d.material.rim = {0.45f, 0.5f, 0.58f, 0.2f}; // just enough to read against dark stone
            scene.draws.push_back(d);
        };
        const float bodyY = 0.78f * crouch;
        part({0.0f, bodyY, -0.05f}, {0.42f, 0.38f, 1.35f * stretch}, 0.0f, true);               // ribcage and flank
        part({0.0f, bodyY + 0.1f, 0.45f * stretch}, {0.5f, 0.46f, 0.5f}, 0.0f, false);           // deep chest
        part({0.0f, bodyY + 0.05f, 0.95f * stretch}, {0.26f, 0.26f, 0.42f}, -0.5f * (1.0f - windup), false); // neck
        part({0.0f, bodyY - 0.05f - 0.15f * windup, 1.25f * stretch}, {0.28f, 0.26f, 0.55f}, 0.15f, true);   // long skull
        part({0.0f, bodyY + 0.1f, -0.95f * stretch}, {0.07f, 0.07f, 0.7f}, 0.5f, false);         // whip tail
        const float stride = leaping ? 0.0f : std::sin(static_cast<float>(ImGui::GetTime()) * 11.0f + enemy.position.x) *
                                                  (enemy.windingUp || enemy.ai == EnemyAiState::Recover ? 0.0f : 0.35f);
        for (int leg = 0; leg < 4; ++leg) {
            const float x = (leg % 2 == 0) ? -0.17f : 0.17f;
            const float z = (leg < 2 ? 0.45f : -0.5f) * stretch;
            const float swing = ((leg == 0 || leg == 3) ? stride : -stride) + (leaping ? (leg < 2 ? -0.9f : 0.9f) : 0.0f);
            part({x, bodyY * 0.5f, z}, {0.09f, bodyY, 0.1f}, swing, false);
        }
        return;
    }

    nu::DrawItem impDraw;
    impDraw.mesh = &impMesh_;
    const float rising = enemy.riseTimer > 0.0f ? std::pow(enemy.riseTimer / archetype(enemy).riseDuration, 1.5f) : 0.0f;
    impDraw.transform =
        glm::translate(nu::Mat4{1.0f}, enemy.position + nu::Vec3{0.0f, 0.9f - 1.9f * rising, 0.0f});
    if (enemy.windupFlashTimer > 0.0f) {
        const float flash = enemy.windupFlashTimer / archetype(enemy).windupFlashDuration;
        impDraw.material.baseColor = {0.95f, 0.88f, 0.20f + 0.15f * flash, 1.0f};
        impDraw.material.emissive = {4.0f * flash, 3.4f * flash, 0.4f * flash, 1.0f};
    } else if (enemy.hitFlashTimer > 0.0f) {
        const float flash = enemy.hitFlashTimer / tuning_.feel.hitFlash;
        impDraw.material.baseColor = {0.95f, 0.55f + 0.35f * flash, 0.45f, 1.0f};
        impDraw.material.emissive = {3.0f * flash, 1.0f * flash, 0.4f * flash, 1.0f};
    } else if (!enemy.burnStacks.empty()) {
        impDraw.material.baseColor = {0.7f, 0.22f, 0.12f, 1.0f};
        impDraw.material.emissive = {0.55f, 0.18f, 0.04f, 1.0f};
    } else if (enemy.aggroed) {
        impDraw.material.baseColor = {0.42f, 0.08f, 0.12f, 1.0f};
        impDraw.material.emissive = {0.3f, 0.03f, 0.05f, 1.0f};
    } else {
        impDraw.material.baseColor = {0.34f, 0.09f, 0.14f, 1.0f};
    }
    impDraw.material.roughness = 0.65f;
    impDraw.material.rim = {0.55f, 0.62f, 0.7f, 0.45f}; // cold ink-wet silhouette
    scene.draws.push_back(impDraw);
}

void GameApp::onRender(float alpha) {
    const nu::Camera tickCamera = camera();
    beginInterpolatedView(alpha);
    const bool menu = screen_ == AppScreen::MainMenu || (screen_ == AppScreen::Settings && settingsReturn_ == AppScreen::MainMenu);
    viewZ_ = devView_.empty() && !menu ? playerRenderPosition().z : camera().position().z;
    nu::RenderScene scene;
    applySceneMood(scene);
    if (!menu && exitOpen() && character().position().z < kLeavingZ) {
        scene.shadow.center.z = -34.0f; // the causeway and the ground behind him, instead of the whole arena
    }
    scene.draws = arena_.draws;
    scene.draws.insert(scene.draws.end(), ground_.draws.begin(), ground_.draws.end());
    const auto markStatic = [&scene](size_t first) {
        std::for_each(scene.draws.begin() + static_cast<std::ptrdiff_t>(first), scene.draws.end(),
                      [](nu::DrawItem& d) { d.isStatic = true; });
    };
    markStatic(0);
    {
        // The gate goes down into its slot once the arena is cleared; its runes flare as it goes.
        const float t = encounter_.gateOpen;
        const float eased = t * t * (3.0f - 2.0f * t);
        const nu::Mat4 sink = glm::translate(nu::Mat4{1.0f}, nu::Vec3{0.0f, -kGateTravel * eased, 0.0f});
        for (nu::DrawItem gate : arena_.gate) {
            gate.transform = sink * gate.transform;
            scene.draws.push_back(gate);
        }
        const float flare = 1.0f + 2.5f * std::sin(3.14159265f * t);
        for (nu::DrawItem runes : arena_.gateRunes) {
            runes.transform = sink * runes.transform;
            runes.material.emissive = runes.material.emissive * flare;
            scene.draws.push_back(runes);
        }
    }

    const bool editorView = screen_ == AppScreen::MapEditor;
    const SpriteView sprites(camera(), envArt_.sprite());
    // Behind the wall stands Sun-Glint Vale until it dissolves. What is really there goes under its veil; the
    // menu's camera looks over the wall, where there is no illusion.
    const float vale = valeLeft();
    const bool truthShown = vale < 1.0f || menu;
    const bool truthCasts = vale < kValeShadowsGone;
    const auto underVeil = [&](size_t first, bool shown) {
        if (vale > 0.0f) {
            Vale::veilTruth(scene.draws, first, shown, truthCasts);
        }
    };
    const size_t land = scene.draws.size();
    scene.draws.insert(scene.draws.end(), arena_.land.begin(), arena_.land.end());
    markStatic(land);
    underVeil(land, true);
    const size_t beyond = scene.draws.size();
    scene.draws.insert(scene.draws.end(), arena_.beyond.begin(), arena_.beyond.end());
    markStatic(beyond);
    underVeil(beyond, truthShown);

    const size_t dressing = scene.draws.size();
    const size_t dressingLights = scene.pointLights.size();
    drawMapObjects(scene, editorView || menu);
    drawShards(scene);
    appendMist(sprites, arena_, scene.time, scene.draws);
    const float gate = encounter_.gateOpen;
    if (gate > 0.0f || editorView) { // the closed gate hides it
        appendFallSpray(sprites, arena_, scene.time, scene.draws);
    }
    if (vale > 0.0f) {
        const float wall = arena_.gateCenter.z - 0.5f;
        const auto behind = std::stable_partition(scene.draws.begin() + static_cast<std::ptrdiff_t>(dressing), scene.draws.end(),
                                                  [&](const nu::DrawItem& d) { return d.transform[3].z > wall; });
        underVeil(static_cast<size_t>(behind - scene.draws.begin()), truthShown);
        for (size_t i = dressingLights; i < scene.pointLights.size(); ++i) {
            if (scene.pointLights[i].position.z < wall) {
                scene.pointLights[i].intensity *= 1.0f - vale;
            }
        }
        vale_.append(scene, camera(), vale, playerRenderPosition() - nu::Vec3{0.0f, kPlayerFootOffset, 0.0f});
        appendValeLight(sprites, arena_, scene.lightDir, vale, gate, scene.draws, scene.pointLights);
    }
    if (gate > 0.0f && gate < 1.0f) {
        appendGateDust(sprites, arena_, scene.time, std::min(1.0f, 6.0f * std::min(gate, 1.0f - gate)), scene.draws);
    }
    if (editorView) {
        drawAggroRadii(scene);
        drawEditorTerrainHighlight(scene);
        if (editorShowNav_ && navOverlayMesh_.indexCount > 0) {
            nu::DrawItem nav;
            nav.mesh = &navOverlayMesh_;
            nav.material.baseColor = {1.0f, 1.0f, 1.0f, 0.45f};
            nav.material.emissive = {0.25f, 0.25f, 0.25f, 1.0f};
            nav.blend = nu::BlendMode::Alpha;
            nav.castShadow = false;
            scene.draws.push_back(nav);
        }
    }

    if (!editorView) {
        drawScorchZones(scene);
        drawImpacts(scene);
        drawEncounterFx(scene);
        if (aiDebug_) {
            drawAiDebug(scene);
        }
        if (!menu) {
            for (size_t i = 0; i < enemies_.size(); ++i) {
                drawEnemy(scene, i);
            }
        }

        for (const Projectile& proj : projectiles_) {
            const bool ours = proj.owner == ProjectileOwner::Player;
            const nu::Vec3 at = proj.position + proj.muzzle - proj.velocity * renderBack_;
            const nu::Vec3 dir = proj.velocity / std::max(glm::length(proj.velocity), 1.0e-3f);
            if (ours) {
                abilityFx_.appendShot(sprites, at, dir, shotPower(proj), proj.wake, scene.time, scene.draws);
            } else { // the enemies' burning ink
                constexpr float kSize = 0.5f;
                appendStreak(sprites, at - dir * (kSize * 0.9f), dir * (kSize * 1.5f), kSize * 1.5f, {0.25f, 1.6f, 0.25f}, scene.draws);
                appendStreak(sprites, at, dir * (kSize * 0.35f), kSize * 0.8f, {1.0f, 5.0f, 0.8f}, scene.draws);
            }
            if (proj.heavy) {
                scene.pointLights.push_back({at, 10.0f, {1.0f, 0.6f, 0.2f}, 9.0f});
            } else if (ours) {
                scene.pointLights.push_back({at, 7.0f, {1.0f, 0.5f, 0.15f}, 5.0f});
            } else {
                scene.pointLights.push_back({at, 5.0f, {0.35f, 1.0f, 0.3f}, 3.0f});
            }
        }

        for (const TrailParticle& p : trailParticles_) {
            const float t = std::clamp(p.age / p.lifetime, 0.0f, 1.0f);
            // Licks of flame off the scorched ground.
            appendFire(sprites, p.position + nu::Vec3{0.0f, 0.5f * t, 0.0f}, p.axis, p.scale * 2.6f, p.scale * 2.6f * p.stretch,
                       1.0f, 0.8f, t, 7.0f * (p.position.x + p.position.z), scene.draws, p.clearAim);
        }

        drawLavaWaves(scene);
        abilityFx_.appendDraws(sprites, renderBack_, scene.draws);
        abilityFx_.appendBurns(scene.burns);
        abilityFx_.appendLights(scene.pointLights);
        drawFinisherFx(scene);
    }

    motes_.appendDraws(sprites, scene.draws);
    appendSky(envArt_, camera().position(), scene.draws);

    if (screen_ == AppScreen::Playing || screen_ == AppScreen::Paused || screen_ == AppScreen::Death ||
        screen_ == AppScreen::Intro || (screen_ == AppScreen::Cutscene && !cutsceneHidesHim_) ||
        (screen_ == AppScreen::Settings && settingsReturn_ == AppScreen::Paused)) {
        drawPlayer(scene);
        if (fury_ > 0.0f) { // he lights up the place
            const float flicker = 0.85f + 0.15f * std::sin(scene.time * 13.0f) * std::sin(scene.time * 7.3f + 1.0f);
            scene.pointLights.push_back({playerRenderPosition() + nu::Vec3{0.0f, 1.0f, 0.0f}, 11.0f,
                                         {1.0f, 0.42f, 0.10f}, 6.5f * fury_ * flicker});
        }
        drawBarrierAura(scene);
    }

    renderer().beginFrame();
    renderer().drawScene(camera(), scene);
    viewCamera_ = camera();
    camera() = tickCamera; // the simulation aims from its own

    imgui().beginFrame();
    updateScreenTransition();
    switch (screen_) {
    case AppScreen::MainMenu:
        drawMainMenu();
        break;
    case AppScreen::Intro:
        drawIntroOverlay();
        break;
    case AppScreen::Playing:
        drawGameplayHud();
        break;
    case AppScreen::Cutscene:
        drawGameplayHud();
        drawCutsceneOverlay();
        break;
    case AppScreen::Paused:
        drawGameplayHud();
        drawPauseMenu();
        break;
    case AppScreen::Death:
        drawGameplayHud();
        drawDeathMenu();
        break;
    case AppScreen::Settings:
        if (settingsReturn_ == AppScreen::Paused) {
            drawGameplayHud();
        }
        drawSettingsMenu();
        break;
    case AppScreen::MapEditor:
        drawMapEditorUi();
        break;
    }
    updateUiSounds();
    ui::drawScreenFade(screenFade_);

    renderer().endFrame([this](VkCommandBuffer cmd) { imgui().endFrame(cmd); },
                        [this](VkCommandBuffer cmd) { imgui().draw(cmd); });
}

} // namespace nine
