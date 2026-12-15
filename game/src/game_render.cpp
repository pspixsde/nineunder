// Frame render: scene draws (map objects, auras, zones), scene mood, UI pass.
#include "game_app.hpp"

#include "game_constants.hpp"
#include "game_math.hpp"
#include "kit_math.hpp"
#include "arena_dressing.hpp"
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

void GameApp::drawBarrierAura(nu::RenderScene& scene) {
    if (!barrierActive()) {
        return;
    }
    nu::DrawItem shell;
    shell.mesh = &playerMesh_;
    shell.transform = glm::translate(nu::Mat4{1.0f}, character().position()) *
                      glm::scale(nu::Mat4{1.0f}, nu::Vec3{1.35f, 1.35f, 1.35f});
    const float pulse = 0.55f + 0.25f * std::sin(static_cast<float>(ImGui::GetTime()) * 8.0f);
    shell.material.baseColor = {0.95f, 0.45f, 0.12f, 0.35f};
    shell.material.emissive = {pulse * 1.4f, pulse * 0.45f, 0.08f, 1.0f};
    shell.material.roughness = 0.2f;
    shell.material.rim = {0.0f, 0.0f, 0.0f, 1.0f}; // edge-only glow (dome outline)
    shell.blend = nu::BlendMode::Additive;
    shell.castShadow = false;
    scene.draws.push_back(shell);
    scene.pointLights.push_back({character().position() + nu::Vec3{0.0f, 0.8f, 0.0f}, 5.0f,
                                 {1.0f, 0.5f, 0.15f}, 3.0f * pulse});
}

void GameApp::drawScorchZones(nu::RenderScene& scene) {
    int index = 0;
    for (const ScorchZone& z : scorchZones_) {
        const float t = std::clamp(z.remaining / std::max(0.01f, z.duration), 0.0f, 1.0f);
        nu::DrawItem patch;
        patch.mesh = &projectileMesh_;
        patch.transform = glm::translate(nu::Mat4{1.0f}, z.position) *
                          glm::scale(nu::Mat4{1.0f}, nu::Vec3{z.radius * 1.6f, 0.05f, z.radius * 1.6f});
        patch.material.baseColor = {0.35f, 0.08f, 0.04f, 1.0f};
        patch.material.emissive = {2.6f * t, 0.7f * t, 0.12f * t, 1.0f};
        if (z.molten) { // Molten Wake: deeper red than the dash's scorch, with a slow churn
            const float churn = 0.8f + 0.2f * std::sin(static_cast<float>(ImGui::GetTime()) * 4.0f + z.position.x * 1.7f);
            patch.material.baseColor = {0.30f, 0.06f, 0.03f, 1.0f};
            patch.material.emissive = {2.2f * t * churn, 0.42f * t * churn, 0.06f * t, 1.0f};
        }
        patch.castShadow = false;
        scene.draws.push_back(patch);
        // A dash leaves 9 patches, a molten wake ~20: light a few of them to save the light budget.
        if (index++ % (z.molten ? 6 : 3) == 0) {
            scene.pointLights.push_back({z.position + nu::Vec3{0.0f, 0.6f, 0.0f}, z.radius * 3.5f,
                                         {1.0f, 0.42f, 0.12f}, 3.5f * t});
        }
    }
}

void GameApp::drawLavaWaves(nu::RenderScene& scene) {
    // Graybox (PLAYTEST #16a; the real animation and look are v0.13 / #16b): two flows of
    // molten rock leave his hands and meet ~2.5 m ahead; from there a crest of rock humps rolls
    // across the full width, and the path behind it glows and cools.
    constexpr float kMeet = 2.5f;     // metres from the start where the two flows join
    constexpr float kHandSide = 0.9f; // each flow starts this far to the side
    constexpr float kSegment = 0.5f;
    const LavaWaveTuning& w = tuning_.abilities.lavaWave;
    const float time = static_cast<float>(ImGui::GetTime());

    const auto block = [&](const nu::Vec3& at, const nu::Vec3& dir, float width, float length, float height,
                           float heat, nu::GpuMesh* mesh, float alpha) {
        const nu::Vec3 side = glm::normalize(glm::cross(dir, nu::Vec3{0.0f, 1.0f, 0.0f}));
        nu::Mat4 basis{1.0f};
        basis[0] = nu::Vec4{side * width, 0.0f};
        basis[1] = nu::Vec4{0.0f, height, 0.0f, 0.0f};
        basis[2] = nu::Vec4{dir * length, 0.0f};
        nu::DrawItem d;
        d.mesh = mesh;
        d.transform = glm::translate(nu::Mat4{1.0f}, at + nu::Vec3{0.0f, height * 0.5f, 0.0f}) * basis;
        d.material.baseColor = {0.16f + 0.5f * heat, 0.05f + 0.12f * heat, 0.02f, alpha};
        d.material.emissive = {3.2f * heat, 0.9f * heat, 0.12f * heat, 1.0f};
        d.material.roughness = 0.9f;
        d.castShadow = false;
        if (alpha < 0.999f) {
            d.blend = nu::BlendMode::Alpha;
        }
        scene.draws.push_back(d);
    };

    for (const LavaWave& wave : lavaWaves_) {
        const float speed = std::max(0.1f, w.speed);
        const nu::Vec3 side = glm::cross(wave.dir, nu::Vec3{0.0f, 1.0f, 0.0f});
        const auto groundAt = [&](const nu::Vec3& p) { return nu::Vec3{p.x, terrain_.surfaceHeight(p), p.z}; };
        const auto halfAt = [&](float along) {
            return waveHalfWidth((along + kLavaWaveStart) / std::max(0.5f, w.range), w.startWidth, w.endWidth);
        };

        // The cooling path: each strip glows from when the crest passed it.
        for (float along = 0.0f; along < wave.front; along += kSegment) {
            const float passed = wave.age - along / speed;
            const float heat = std::clamp(1.0f - passed / (kLavaWaveCool + 0.4f), 0.0f, 1.0f);
            if (heat <= 0.02f) {
                continue;
            }
            const float mid = along + kSegment * 0.5f;
            if (mid < kMeet) { // two narrow flows closing in
                const float offset = kHandSide * (1.0f - mid / kMeet);
                for (float s : {-1.0f, 1.0f}) {
                    const nu::Vec3 at = groundAt(wave.origin + wave.dir * mid + side * (s * offset));
                    block(at, wave.dir, 0.75f, kSegment * 1.05f, 0.08f, heat, &cubeMesh_, 1.0f);
                }
            } else {
                const nu::Vec3 at = groundAt(wave.origin + wave.dir * mid);
                block(at, wave.dir, 2.0f * halfAt(mid) * 0.9f, kSegment * 1.05f, 0.07f, heat, &cubeMesh_, 1.0f);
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
                } else {
                    lateral = (k == 0 ? -1.0f : 1.0f) * kHandSide * (1.0f - wave.front / kMeet);
                }
                const float wobble = 0.5f + 0.5f * std::sin(time * 13.0f + static_cast<float>(k) * 1.7f + wave.origin.x);
                const float rise = std::min(1.0f, wave.age / 0.12f); // erupts out of the ground
                const float height = (joined ? 1.1f : 0.8f) * (0.75f + 0.45f * wobble) * rise * sink;
                const nu::Vec3 at = groundAt(wave.origin + wave.dir * wave.front + side * lateral) -
                                    nu::Vec3{0.0f, 0.15f, 0.0f};
                block(at, wave.dir, joined ? 1.1f : 0.9f, 0.9f, height, 0.75f + 0.25f * wobble, &taperMesh_, 1.0f);
            }
            const nu::Vec3 crest = groundAt(wave.origin + wave.dir * wave.front);
            scene.pointLights.insert(scene.pointLights.begin(),
                                     {crest + nu::Vec3{0.0f, 1.0f, 0.0f}, 7.0f, {1.0f, 0.42f, 0.1f}, 7.0f * sink});
        }
    }
}

void GameApp::drawImpacts(nu::RenderScene& scene) {
    // Marks first (they sit on surfaces), then the burst, then the flash lights. Flashes go to
    // the front of the light list so a busy frame never drops them past kMaxPointLights.
    for (const ImpactDecal& d : impactDecals_) {
        const float t = d.age / d.lifetime;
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
        const float size = d.radius * 2.0f * (d.ink ? 1.0f : 0.85f + 0.15f * std::min(1.0f, d.age * 8.0f));
        nu::Mat4 basis{1.0f};
        basis[0] = nu::Vec4{rx * size, 0.0f};
        basis[1] = nu::Vec4{n * 0.02f, 0.0f};
        basis[2] = nu::Vec4{rz * size * (d.ink ? 0.8f : 1.0f), 0.0f};
        basis[3] = nu::Vec4{d.position, 1.0f};
        nu::DrawItem mark;
        mark.mesh = &cylinderMesh_;
        mark.transform = basis;
        if (d.ink) {
            mark.material.baseColor = {0.03f, 0.07f, 0.04f, 0.85f * fade};
            mark.material.emissive = {0.08f * glow, 0.45f * glow, 0.1f * glow, 1.0f};
            mark.material.roughness = 0.15f; // wet
        } else {
            mark.material.baseColor = {0.03f, 0.022f, 0.018f, 0.8f * fade};
            mark.material.emissive = {1.3f * glow, 0.35f * glow, 0.05f * glow, 1.0f};
            mark.material.roughness = 0.95f;
        }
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
        nu::DrawItem bit;
        bit.mesh = &projectileMesh_;
        bit.transform = glm::translate(nu::Mat4{1.0f}, p.position) *
                        glm::scale(nu::Mat4{1.0f}, nu::Vec3{p.scale * (1.0f - t * 0.6f)});
        if (p.ink) {
            bit.material.baseColor = {0.04f, 0.1f, 0.05f, 1.0f - t * t};
            bit.material.emissive = {0.05f, 0.35f * (1.0f - t), 0.08f, 1.0f};
            bit.material.roughness = 0.2f;
            bit.blend = nu::BlendMode::Alpha;
        } else {
            bit.material.baseColor = {1.0f, 0.5f + 0.35f * (1.0f - t), 0.1f, 1.0f - t};
            bit.material.emissive = {(1.0f - t) * 4.5f, (1.0f - t) * 1.6f, 0.15f, 1.0f};
            bit.blend = nu::BlendMode::Additive;
        }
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

void GameApp::drawMapObjects(nu::RenderScene& scene, bool editorView) {
    const SceneryMeshes scenery = sceneryMeshes();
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
            const int seed = procgen::seedFrom(obj.position);
            const float curbRadius = obj.radius + 0.22f;
            const int blocks = std::max(10, static_cast<int>(curbRadius * 6.2831853f / 0.9f));
            for (int b = 0; b < blocks; ++b) {
                if (procgen::hash01(seed + b, 71) < 0.1f) {
                    continue; // a block has gone
                }
                const float a = (static_cast<float>(b) + 0.5f) / static_cast<float>(blocks) * 6.2831853f;
                const float chord = 2.0f * curbRadius * std::sin(3.14159265f / static_cast<float>(blocks));
                const float height = procgen::range(seed + b, 72, 0.22f, 0.32f);
                nu::DrawItem curb;
                curb.mesh = &cubeMesh_;
                curb.transform = glm::translate(nu::Mat4{1.0f}, nu::Vec3{obj.position.x + std::cos(a) * curbRadius,
                                                                         obj.position.y + height * 0.5f - 0.02f,
                                                                         obj.position.z + std::sin(a) * curbRadius}) *
                                 glm::rotate(nu::Mat4{1.0f}, -a + procgen::range(seed + b, 73, -0.06f, 0.06f),
                                             nu::Vec3{0.0f, 1.0f, 0.0f}) *
                                 glm::rotate(nu::Mat4{1.0f}, procgen::range(seed + b, 74, -0.05f, 0.05f),
                                             nu::Vec3{0.0f, 0.0f, 1.0f}) *
                                 glm::scale(nu::Mat4{1.0f}, nu::Vec3{0.42f, height, chord * 1.02f});
                const float tone = procgen::range(seed + b, 75, 0.16f, 0.23f);
                curb.material.baseColor = {tone, tone * 0.98f, tone * 0.96f, 1.0f};
                curb.material.roughness = 0.75f;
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
            appendPropDraws(obj, scenery, time, selected, scene.draws, scene.pointLights);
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
        nu::DrawItem next;
        next.mesh = &cubeMesh_;
        next.transform = glm::translate(nu::Mat4{1.0f}, arenaMap_.nextLevelPoint) *
                         glm::scale(nu::Mat4{1.0f}, nu::Vec3{2.2f, 0.15f, 2.2f});
        const bool sel = editorView && editorSelection_ == -1;
        const float pulse = 0.75f + 0.25f * std::sin(time * 3.0f);
        next.material.baseColor = {0.3f, 0.2f, 0.6f, 1.0f};
        next.material.emissive = sel ? nu::Vec4{0.6f, 1.1f, 2.4f, 1.0f}
                                     : nu::Vec4{0.9f * pulse, 0.45f * pulse, 2.2f * pulse, 1.0f};
        next.castShadow = false;
        scene.draws.push_back(next);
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

    scene.post.exposure = 1.05f;
    scene.post.bloomIntensity = 0.7f;
    scene.post.bloomThreshold = 1.0f;
    scene.post.vignette = 0.3f;
    scene.post.grain = 0.03f;
    scene.post.saturation = 0.82f;
    scene.post.contrast = 1.06f;
    scene.post.lift = {0.004f, 0.006f, 0.009f}; // cold shadows
    scene.post.gain = {1.0f, 1.0f, 1.02f};

    // Static lights: vale windows, gate runes, the ink shore and the ink fall.
    scene.pointLights.insert(scene.pointLights.end(), arena_.lights.begin(), arena_.lights.end());
}

void GameApp::drawEnemy(nu::RenderScene& scene, const Enemy& enemy) {
    const EnemyArchetype& arch = archetype(enemy);
    if (enemy.type == EnemyType::Hellhound) {
        // Placeholder until the reference image is modelled (docs/PROMPTS.md): a long, low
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

void GameApp::onRender(float) {
    nu::RenderScene scene;
    applySceneMood(scene);
    scene.draws = arena_.draws;
    scene.draws.insert(scene.draws.end(), ground_.draws.begin(), ground_.draws.end());
    {
        // The gate sinks into the ground once the arena is cleared; its runes flare as it goes.
        const float t = encounter_.gateOpen;
        const float eased = t * t * (3.0f - 2.0f * t);
        const nu::Mat4 sink = glm::translate(nu::Mat4{1.0f}, nu::Vec3{0.0f, -(arena_.gateHalfExtents.y * 2.0f + 0.2f) * eased, 0.0f});
        nu::DrawItem gate = arena_.gate;
        gate.transform = sink * gate.transform;
        scene.draws.push_back(gate);
        nu::DrawItem runes = arena_.gateRunes;
        runes.transform = sink * runes.transform;
        const float flare = 1.0f + 2.5f * std::sin(3.14159265f * t);
        runes.material.emissive = runes.material.emissive * flare;
        scene.draws.push_back(runes);
    }

    const bool editorView = screen_ == AppScreen::MapEditor;
    drawMapObjects(scene, editorView || screen_ == AppScreen::MainMenu);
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
        for (const Enemy& enemy : enemies_) {
            if (enemy.alive) {
                drawEnemy(scene, enemy);
            }
        }

        for (const Projectile& proj : projectiles_) {
            nu::DrawItem shot;
            shot.mesh = &projectileMesh_;
            float scale = proj.owner == ProjectileOwner::Player ? 0.22f : 0.26f;
            if (proj.heavy) {
                scale = 0.42f; // Pyroclasm: the last shot of the clip
            }
            shot.transform =
                glm::translate(nu::Mat4{1.0f}, proj.position) * glm::scale(nu::Mat4{1.0f}, nu::Vec3{scale});
            if (proj.heavy) {
                shot.material.baseColor = {1.0f, 0.75f, 0.35f, 1.0f};
                shot.material.emissive = {11.0f, 4.5f, 0.9f, 1.0f};
                scene.pointLights.push_back({proj.position, 10.0f, {1.0f, 0.6f, 0.2f}, 9.0f});
            } else if (proj.owner == ProjectileOwner::Player) {
                shot.material.baseColor = {1.0f, 0.55f, 0.15f, 1.0f};
                shot.material.emissive = {6.0f, 2.2f, 0.4f, 1.0f};
                scene.pointLights.push_back({proj.position, 7.0f, {1.0f, 0.5f, 0.15f}, 5.0f});
            } else {
                shot.material.baseColor = {0.35f, 0.85f, 0.28f, 1.0f};
                shot.material.emissive = {0.8f, 3.5f, 0.6f, 1.0f};
                scene.pointLights.push_back({proj.position, 5.0f, {0.35f, 1.0f, 0.3f}, 3.0f});
            }
            shot.castShadow = false;
            scene.draws.push_back(shot);
        }

        for (const TrailParticle& p : trailParticles_) {
            const float t = std::clamp(p.age / p.lifetime, 0.0f, 1.0f);
            const float sc = p.scale * (1.0f - t * 0.7f);
            nu::DrawItem spark;
            spark.mesh = &projectileMesh_;
            spark.transform = glm::translate(nu::Mat4{1.0f}, p.position) * glm::scale(nu::Mat4{1.0f}, nu::Vec3{sc});
            spark.material.baseColor = {1.0f, 0.45f + 0.3f * (1.0f - t), 0.08f, 1.0f - t};
            spark.material.emissive = {(1.0f - t) * 3.5f, (1.0f - t) * 1.0f, 0.1f, 1.0f};
            spark.blend = nu::BlendMode::Additive;
            spark.castShadow = false;
            scene.draws.push_back(spark);
        }

        drawLavaWaves(scene);
    }

    motes_.appendDraws(projectileMesh_, scene.draws);

    if (screen_ == AppScreen::Playing || screen_ == AppScreen::Paused || screen_ == AppScreen::Death ||
        screen_ == AppScreen::Intro || (screen_ == AppScreen::Settings && settingsReturn_ == AppScreen::Paused)) {
        drawPlayer(scene);
        if (ultActive()) {
            scene.pointLights.push_back({character().position() + nu::Vec3{0.0f, 1.0f, 0.0f}, 8.0f,
                                         {1.0f, 0.45f, 0.12f}, 6.0f});
        }
        drawBarrierAura(scene);
    }

    renderer().beginFrame();
    renderer().drawScene(camera(), scene);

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

    renderer().endFrame([this](VkCommandBuffer cmd) { imgui().endFrame(cmd); });
}

} // namespace nine
