#pragma once

#include "nu/render/culling.hpp"
#include "nu/render/render_scene.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace nu {

/// One entry of the per-frame draw buffer. Must match DrawData in shaders/mesh.slang (std430).
struct DrawData {
    Mat4 model;
    MaterialGpu material;
};
static_assert(sizeof(DrawData) == 128);

/// Which part of the uber shader a material needs; each gets its own pipeline without the rest.
enum class ShaderClass : uint8_t { Any, Plain, Surface, Molten, Sky, Mist, Vale, Flesh, Count };

/// Instances of one mesh part that share every piece of GPU state: one draw call.
struct DrawBatch {
    const GpuMesh* mesh = nullptr;
    VkDescriptorSet materialSet = VK_NULL_HANDLE;
    BlendMode blend = BlendMode::Opaque;
    ShaderClass shader = ShaderClass::Any;
    bool skinned = false;
    uint32_t firstIndex = 0;
    uint32_t indexCount = 0;
    uint32_t firstInstance = 0; ///< Into DrawList::data().
    uint32_t instanceCount = 0;
};

/// Pixels of the shadow map.
struct ShadowRect {
    int32_t x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    [[nodiscard]] bool overlaps(const ShadowRect& o) const { return x0 < o.x1 && o.x0 < x1 && y0 < o.y1 && o.y0 < y1; }
};

/// Turns a scene into the draw calls of one frame: culled, batched and ordered.
class DrawList {
public:
    struct View {
        Mat4 viewProj{1.0f};
        Vec3 eye{0.0f};
        Mat4 lightViewProj{1.0f};
        uint32_t shadowMapSize = 0;
        float pixelsPerMetre = 0.0f; ///< How tall something 1 m tall is, 1 m away.
        float shadowTexel = 0.0f;    ///< Metres.
        bool cull = true;
        bool batch = true;
        bool specialize = true;
        bool prepass = true;
        bool lod = true;
    };

    /// `skinOffsets`: per draw, its first joint in the palette buffer, or -1 for a static draw.
    void build(const RenderScene& scene, std::span<const int32_t> skinOffsets, const View& view);

    [[nodiscard]] const std::vector<DrawData>& data() const { return data_; }
    [[nodiscard]] const std::vector<DrawBatch>& depth() const { return depth_; }   ///< Opaque, near to far, no sky.
    /// Opaque draws for shading, then the masked ones near to far, sky last. After a depth pass only equal depths are shaded, so nearness is no
    /// help and the order is the scene's own, reversed: where surfaces coincide the first one submitted still
    /// ends up on top. (A group of equal parts sorts as one, by its last visible member.) Without a depth pass:
    /// near to far.
    [[nodiscard]] const std::vector<DrawBatch>& opaque() const { return opaque_; }
    [[nodiscard]] const std::vector<DrawBatch>& blended() const { return blended_; }           ///< Far to near.
    [[nodiscard]] const std::vector<DrawBatch>& staticShadows() const { return staticShadows_; }
    [[nodiscard]] const std::vector<DrawBatch>& movingShadows() const { return movingShadows_; }
    /// Changes when any static shadow caster does.
    [[nodiscard]] uint64_t staticSignature() const { return staticSignature_; }
    /// Where the moving casters land in the shadow map; the rectangles never overlap.
    [[nodiscard]] const std::vector<ShadowRect>& movingRects() const { return movingRects_; }

    [[nodiscard]] static ShaderClass classify(const MaterialGpu& material, BlendMode blend);

private:
    /// A visible part of one scene draw.
    struct Part {
        uint32_t item = 0;
        uint32_t firstIndex = 0;
        uint32_t indexCount = 0;
        float distance = 0.0f; ///< Squared, from the eye.
        float order = 0.0f;    ///< What it is sorted by: see group().
        uint64_t state = 0;    ///< Equal for parts that can share a draw call.
        int layer = 0;
    };

    void addBatches(const RenderScene& scene, std::span<const int32_t> skinOffsets, const std::vector<Part>& parts,
                    const View& view, std::vector<DrawBatch>& out);
    enum class Order : uint8_t { NearToFar, LastToFirst };
    /// Puts parts that can share a draw call next to each other, then orders those groups.
    void group(const RenderScene& scene, const View& view, Order order, std::vector<Part>& parts);

    std::vector<DrawData> data_;
    std::vector<DrawBatch> depth_, opaque_, blended_, staticShadows_, movingShadows_;
    std::vector<ShadowRect> movingRects_;
    uint64_t staticSignature_ = 0;
    std::vector<Part> opaqueParts_, blendedParts_, staticParts_, movingParts_;
};

} // namespace nu
