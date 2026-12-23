#pragma once

// Sun-Glint Vale as it seems (LORE.md): a plain of bright grass under a clear sky, behind the arena's wall.
// It is an illusion laid over what is really there, the causeway and the ink fall; nu::Veil decides per pixel
// which of the two is seen. Looks: shaders/vale.slang (grass), shaders/veil.slang (sky, dissolve).

#include "env_art.hpp"

#include "nu/render/camera.hpp"
#include "nu/render/renderer.hpp"

#include <array>
#include <vector>

namespace nine {

struct ArenaGreybox;

/// Shadows of what really stands there are cast once less of the vale than this is left (at a cut of the camera).
inline constexpr float kValeShadowsGone = 0.85f;

/// Height of the grass at a point (world metres). Flat where he walks: his feet stay on the causeway's collider.
[[nodiscard]] float valeHeight(float x, float z);

/// Share of the grass blades still standing `distance` metres from the camera. As grassDensity in shaders/vale.slang.
[[nodiscard]] float grassDensity(float distance);

class Vale {
public:
    void build(nu::MeshFactory& meshes, const ArenaGreybox& arena);
    void destroy(nu::MeshFactory& meshes);

    /// Raises the veil in `scene`: the plain, its grass, and the openings it is seen through.
    /// `left`: 1 whole .. 0 dissolved (then nothing is added). `feet`: who treads the grass down.
    void append(nu::RenderScene& scene, const nu::Camera& camera, float left, const nu::Vec3& feet) const;

    /// The world beyond the wall as it really is, `draws[first..]`: hidden, or drawn under the veil while it lifts.
    /// `shown`: false while nothing of it may be seen.
    static void veilTruth(std::vector<nu::DrawItem>& draws, size_t first, bool shown, bool castShadow);

private:
    /// Is any of a patch of grass seen from `eye` (through an opening, from the near side of the wall)?
    [[nodiscard]] bool visible(const nu::Vec3& eye, const nu::Vec3& at) const;

    static constexpr size_t kLods = 3;
    static constexpr size_t kVariants = 3;
    MeshPool pool_;
    nu::DrawItem ground_{};
    std::array<std::array<const nu::GpuMesh*, kLods>, kVariants> grass_{};
    std::vector<nu::Vec4> openings_;
    float planeZ_ = 0.0f;
    float edgeZ_ = 0.0f; ///< The grass begins here, behind the gate's slot.
};

} // namespace nine
