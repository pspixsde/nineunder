#include "nu/render/draw_list.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <tuple>

namespace nu {

namespace {

[[nodiscard]] bool isSkinned(std::span<const int32_t> skinOffsets, size_t item) {
    return item < skinOffsets.size() && skinOffsets[item] >= 0;
}

/// World box of a whole draw. Skinned: a vertex is a weighted mean of its joints' transforms of it, so it
/// stays inside the union of the boxes those joints move.
[[nodiscard]] Bounds worldBounds(const DrawItem& item, bool skinned) {
    if (!skinned) {
        return transformed(item.mesh->bounds, item.transform);
    }
    Bounds posed;
    const size_t joints = std::min(item.skinPalette.size(), item.mesh->jointBounds.size());
    for (size_t j = 0; j < joints; ++j) {
        if (!item.mesh->jointBounds[j].empty()) {
            posed.add(transformed(item.mesh->jointBounds[j], item.skinPalette[j]));
        }
    }
    const Vec3 slack = posed.halfExtents() * 0.02f + 0.01f; // weights may not sum to exactly 1
    posed.min -= slack;
    posed.max += slack;
    return transformed(posed, item.transform);
}

/// `size` is a multiple of four.
void hashBytes(uint64_t& h, const void* bytes, size_t size) {
    const auto* p = static_cast<const unsigned char*>(bytes);
    for (size_t i = 0; i < size; i += 4) {
        uint32_t word = 0;
        std::memcpy(&word, p + i, 4);
        h = (h ^ word) * 1099511628211ull;
        h ^= h >> 29;
    }
}

/// The coarsest level that strays less than `allowed` metres.
[[nodiscard]] MeshLod pickLod(const std::vector<MeshLod>& lods, const MeshLod& full, float allowed) {
    for (auto it = lods.rbegin(); it != lods.rend(); ++it) {
        if (it->error <= allowed) {
            return *it;
        }
    }
    return full;
}

[[nodiscard]] float largestScale(const Mat4& m) {
    return std::sqrt(std::max({glm::dot(Vec3{m[0]}, Vec3{m[0]}), glm::dot(Vec3{m[1]}, Vec3{m[1]}), glm::dot(Vec3{m[2]}, Vec3{m[2]}), 1.0e-12f}));
}

[[nodiscard]] ShadowRect shadowRect(const Bounds& world, const Mat4& lightViewProj, uint32_t size) {
    const Bounds ndc = transformed(world, lightViewProj); // orthographic: affine
    const float s = static_cast<float>(size);
    const auto pixel = [s](float v, float pad) {
        return static_cast<int32_t>(std::clamp((v * 0.5f + 0.5f) * s + pad, 0.0f, s));
    };
    return {pixel(ndc.min.x, -2.0f), pixel(ndc.min.y, -2.0f), pixel(ndc.max.x, 3.0f), pixel(ndc.max.y, 3.0f)};
}

/// Copies between images may not write a pixel twice, so touching rectangles are merged.
void addRect(std::vector<ShadowRect>& rects, ShadowRect r) {
    if (r.x0 >= r.x1 || r.y0 >= r.y1) {
        return;
    }
    for (size_t i = 0; i < rects.size();) {
        if (rects[i].overlaps(r)) {
            r = {std::min(r.x0, rects[i].x0), std::min(r.y0, rects[i].y0), std::max(r.x1, rects[i].x1),
                 std::max(r.y1, rects[i].y1)};
            rects[i] = rects.back();
            rects.pop_back();
            i = 0; // the grown rectangle may reach others now
        } else {
            ++i;
        }
    }
    rects.push_back(r);
}

/// Writes depth and covers what is behind it.
[[nodiscard]] bool solid(BlendMode blend) { return blend == BlendMode::Opaque || blend == BlendMode::Masked; }

/// Solid draws come in this order: opaque, masked, sky.
[[nodiscard]] int layer(const DrawItem& item) {
    return item.blend == BlendMode::Masked                                              ? 1
           : DrawList::classify(item.material, BlendMode::Opaque) == ShaderClass::Sky ? 2
                                                                                        : 0;
}

} // namespace

ShaderClass DrawList::classify(const MaterialGpu& material, BlendMode blend) {
    constexpr auto bit = [](float flag) { return static_cast<uint32_t>(flag); };
    const uint32_t special = static_cast<uint32_t>(material.mapFlags + 0.5f) & ~(bit(kMapBaseColor) | bit(kMapNormal));
    if (blend == BlendMode::Alpha && special == bit(kMapMist)) {
        return ShaderClass::Mist;
    }
    if (blend == BlendMode::Masked && special == bit(kMapVale)) {
        return ShaderClass::Vale;
    }
    if (blend != BlendMode::Opaque && blend != BlendMode::Masked) {
        return ShaderClass::Any;
    }
    if (special == 0u) {
        return ShaderClass::Plain;
    }
    if (special == bit(kMapSurface)) {
        return ShaderClass::Surface;
    }
    if (special == bit(kMapFlesh)) {
        return ShaderClass::Flesh;
    }
    if (special == bit(kMapMolten)) {
        return ShaderClass::Molten;
    }
    if (special == bit(kMapSky)) {
        return ShaderClass::Sky;
    }
    return ShaderClass::Any;
}

void DrawList::build(const RenderScene& scene, std::span<const int32_t> skinOffsets, const View& view) {
    data_.clear();
    opaqueParts_.clear();
    blendedParts_.clear();
    staticParts_.clear();
    movingParts_.clear();
    movingRects_.clear();
    staticSignature_ = 14695981039346656037ull;
    hashBytes(staticSignature_, &view.lightViewProj, sizeof(Mat4));

    // Metres across per metre away: under this, a static thing is a few pixels in the haze.
    constexpr float kTiny = 0.008f;
    // A level's worst spot may stray this far on screen (95 % of it stays within half), and as much again for every
    // kLodHaze metres of haze before it.
    constexpr float kLodPixels = 0.8f;
    constexpr float kLodHaze = 40.0f;
    const float far2 = scene.drawDistance > 0.0f ? scene.drawDistance * scene.drawDistance : 0.0f;
    const Frustum camera(view.viewProj);
    const Frustum light(view.lightViewProj);
    for (size_t i = 0; i < scene.draws.size(); ++i) {
        const DrawItem& item = scene.draws[i];
        if (!item.mesh || item.mesh->indexCount == 0) {
            continue;
        }
        const bool skinned = isSkinned(skinOffsets, i);
        const Bounds bounds = worldBounds(item, skinned);
        const auto index = static_cast<uint32_t>(i);
        const MeshLod full{0, item.mesh->indexCount, 0.0f};
        const Part whole{index, 0, item.mesh->indexCount, bounds.distance2(view.eye)};
        const float scale = largestScale(item.transform);
        // Metres of the mesh that nobody can see at a distance.
        const auto unseen = [&](float distance2) {
            const float distance = std::sqrt(distance2);
            return kLodPixels * (1.0f + distance / kLodHaze) * distance / (view.pixelsPerMetre * scale);
        };
        const bool lod = view.lod && item.blend == BlendMode::Opaque && view.pixelsPerMetre > 0.0f;

        const bool lost = view.cull && far2 > 0.0f && item.isStatic && !skinned && solid(item.blend) && layer(item) == 0 &&
                          (whole.distance > far2 || glm::dot(bounds.max - bounds.min, bounds.max - bounds.min) < kTiny * kTiny * whole.distance);
        if (!lost && (!view.cull || camera.intersects(bounds))) {
            if (!solid(item.blend)) {
                const Vec3 d = Vec3{item.transform[3]} - view.eye;
                blendedParts_.push_back({index, 0, item.mesh->indexCount, glm::dot(d, d)});
            } else if (const MeshLod level = lod ? pickLod(item.mesh->lods, full, unseen(whole.distance)) : full;
                       level.firstIndex > 0 || !view.cull || skinned || item.mesh->chunks.size() < 2) {
                opaqueParts_.push_back({index, level.firstIndex, level.indexCount, whole.distance});
            } else {
                for (const MeshChunk& chunk : item.mesh->chunks) {
                    const Bounds box = transformed(chunk.bounds, item.transform);
                    const float distance = box.distance2(view.eye);
                    if (camera.intersects(box) && (far2 <= 0.0f || !item.isStatic || distance < far2)) {
                        const MeshLod own{chunk.firstIndex, chunk.indexCount, 0.0f};
                        const MeshLod part = lod ? pickLod(chunk.lods, own, unseen(distance)) : own;
                        opaqueParts_.push_back({index, part.firstIndex, part.indexCount, distance});
                    }
                }
            }
        }

        // Casters are culled against the light only: one behind the camera still throws its shadow into view.
        if (!scene.shadow.enabled || !solid(item.blend) || !item.castShadow ||
            (view.cull && !light.intersects(bounds))) {
            continue;
        }
        // One texel, wherever the camera is: the kept map must not depend on it.
        const MeshLod shadow = lod ? pickLod(item.mesh->lods, full, view.shadowTexel / scale) : full;
        const Part caster{index, shadow.firstIndex, shadow.indexCount, whole.distance};
        if (item.isStatic && !skinned) {
            staticParts_.push_back(caster);
            hashBytes(staticSignature_, &item.mesh->id, sizeof(item.mesh->id));
            hashBytes(staticSignature_, &item.transform, sizeof(Mat4));
        } else {
            movingParts_.push_back(caster);
            addRect(movingRects_, shadowRect(bounds, view.lightViewProj, view.shadowMapSize));
        }
    }

    opaque_.clear();
    blended_.clear();
    staticShadows_.clear();
    movingShadows_.clear();
    depth_.clear();
    group(scene, view, Order::NearToFar, opaqueParts_);
    if (view.prepass) {
        // Masked draws lose pixels only while shading. The sky covers what is left over: it hides nothing.
        const auto rest = std::find_if(opaqueParts_.begin(), opaqueParts_.end(), [&](const Part& p) {
            return layer(scene.draws[p.item]) > 0;
        });
        addBatches(scene, skinOffsets, {opaqueParts_.begin(), rest}, view, depth_);
        group(scene, view, Order::LastToFirst, opaqueParts_);
    }
    addBatches(scene, skinOffsets, opaqueParts_, view, opaque_);
    std::stable_sort(blendedParts_.begin(), blendedParts_.end(),
                     [](const Part& a, const Part& b) { return a.distance > b.distance; });
    addBatches(scene, skinOffsets, blendedParts_, view, blended_);
    group(scene, view, Order::NearToFar, movingParts_);
    addBatches(scene, skinOffsets, movingParts_, view, movingShadows_);
    addBatches(scene, skinOffsets, staticParts_, view, staticShadows_);
}

void DrawList::group(const RenderScene& scene, const View& view, Order order, std::vector<Part>& parts) {
    const bool nearFirst = order == Order::NearToFar;
    for (Part& p : parts) {
        const DrawItem& d = scene.draws[p.item];
        // What a part is placed by; smaller goes first.
        p.order = nearFirst || d.blend == BlendMode::Masked ? p.distance : -static_cast<float>(p.item);
        p.layer = layer(d);
        p.state = 14695981039346656037ull; // two that clash by chance only cost a draw call: addBatches() compares
        hashBytes(p.state, &d.mesh->id, sizeof(d.mesh->id));
        hashBytes(p.state, &p.firstIndex, sizeof(p.firstIndex));
        hashBytes(p.state, &d.materialSet, sizeof(d.materialSet));
        hashBytes(p.state, &d.material.mapFlags, sizeof(d.material.mapFlags));
        const auto blend = static_cast<uint32_t>(d.blend);
        hashBytes(p.state, &blend, sizeof(blend));
    }
    if (view.batch) {
        std::sort(parts.begin(), parts.end(), [](const Part& a, const Part& b) {
            return std::tie(a.state, a.order, a.item) < std::tie(b.state, b.order, b.item);
        });
        // Each group moves as one, placed by its first member.
        for (size_t i = 1; i < parts.size(); ++i) {
            if (parts[i].state == parts[i - 1].state) {
                parts[i].order = parts[i - 1].order;
            }
        }
    }
    std::stable_sort(parts.begin(), parts.end(),
                     [](const Part& a, const Part& b) { return std::tie(a.layer, a.order) < std::tie(b.layer, b.order); });
}

void DrawList::addBatches(const RenderScene& scene, std::span<const int32_t> skinOffsets,
                          const std::vector<Part>& parts, const View& view, std::vector<DrawBatch>& out) {
    for (const Part& part : parts) {
        const DrawItem& item = scene.draws[part.item];
        DrawData data{item.transform, item.material};
        const bool skinned = isSkinned(skinOffsets, part.item);
        if (skinned) {
            data.material.emissive.w = static_cast<float>(skinOffsets[part.item]);
        }
        const auto instance = static_cast<uint32_t>(data_.size());
        data_.push_back(data);

        const ShaderClass shader =
            view.specialize ? classify(item.material, item.blend)
            : classify(item.material, item.blend) == ShaderClass::Sky  ? ShaderClass::Sky // drawn last, by itself
            : classify(item.material, item.blend) == ShaderClass::Vale ? ShaderClass::Vale // has its own shaders
                                                                       : ShaderClass::Any;
        if (view.batch && !out.empty()) {
            DrawBatch& last = out.back();
            if (last.mesh == item.mesh && last.materialSet == item.materialSet && last.blend == item.blend &&
                last.shader == shader && last.skinned == skinned && last.firstIndex == part.firstIndex &&
                last.indexCount == part.indexCount) {
                ++last.instanceCount;
                continue;
            }
        }
        out.push_back({item.mesh, item.materialSet, item.blend, shader, skinned, part.firstIndex, part.indexCount,
                       instance, 1});
    }
}

} // namespace nu
