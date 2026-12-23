#pragma once

#include "nu/assets/gltf_loader.hpp"
#include "nu/render/mesh.hpp"
#include "nu/render/renderer.hpp"

#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace nu {

struct ModelLodMesh {
    GpuMesh mesh{};
    MaterialGpu material{};
    VkDescriptorSet materialSet = VK_NULL_HANDLE;
    int lod = 0;
    std::string name;
};

struct ModelCollision {
    GltfCollisionType type = GltfCollisionType::None;
    Vec3 translation{0.0f};
    Vec3 halfExtents{0.5f};
    float radius = 0.4f;
    float halfHeight = 0.5f;
    std::string name;
};

/// GPU-resident model loaded from glTF/GLB (static, or skinned with its skeleton and clips).
class ModelAsset {
public:
    ModelAsset() = default;
    ~ModelAsset();

    ModelAsset(const ModelAsset&) = delete;
    ModelAsset& operator=(const ModelAsset&) = delete;
    ModelAsset(ModelAsset&& other) noexcept;
    ModelAsset& operator=(ModelAsset&& other) noexcept;

    /// `inspect` sees the file's data (vertices and all) before only the GPU copy is kept.
    [[nodiscard]] static std::optional<ModelAsset> load(Renderer& renderer, const std::filesystem::path& path,
                                                        const std::function<void(const GltfSceneData&)>& inspect = {});

    void destroy(Renderer& renderer);

    [[nodiscard]] const std::vector<ModelLodMesh>& meshes() const { return meshes_; }
    [[nodiscard]] const std::vector<ModelCollision>& collisions() const { return collisions_; }
    [[nodiscard]] const std::vector<GltfPrefabNode>& prefabs() const { return prefabs_; }
    [[nodiscard]] const std::filesystem::path& sourcePath() const { return sourcePath_; }
    [[nodiscard]] bool valid() const { return !meshes_.empty(); }
    [[nodiscard]] bool skinned() const { return !skeleton_.joints.empty(); }
    [[nodiscard]] const Skeleton& skeleton() const { return skeleton_; }
    [[nodiscard]] const std::vector<AnimationClip>& animations() const { return animations_; }
    /// Clip by exact name, or null.
    [[nodiscard]] const AnimationClip* findAnimation(std::string_view name) const;

    /// Append draw items for LOD0 (or best available) at the given transform. Skinned meshes use
    /// `skinPalette` (one matrix per skeleton joint, alive until the frame is drawn); without it
    /// they draw in their bind pose.
    void appendDraws(std::vector<DrawItem>& draws, const Mat4& transform, int lod = 0,
                     std::span<const Mat4> skinPalette = {}) const;

private:
    std::vector<ModelLodMesh> meshes_;
    std::vector<AllocatedImage> images_;
    std::vector<ModelCollision> collisions_;
    std::vector<GltfPrefabNode> prefabs_;
    Skeleton skeleton_;
    std::vector<AnimationClip> animations_;
    std::filesystem::path sourcePath_;
    Renderer* renderer_ = nullptr;
};

} // namespace nu
