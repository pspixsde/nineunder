#pragma once

// Arena I's atmosphere (presentation only): the cloud dome, mist over the ground, light through
// the wall's windows, brazier flames, ink welling up, and the marker at the end of the causeway.
// Everything is a camera-facing quad shaded procedurally (kMapFlame, kMapMist, kMapSoftSprite).

#include "env_art.hpp"

#include "nu/render/camera.hpp"
#include "nu/render/renderer.hpp"

#include <vector>

namespace nine {

struct ArenaGreybox;

/// Builds camera-facing quads for one frame.
class SpriteView {
public:
    SpriteView(const nu::Camera& camera, const nu::GpuMesh* quad);

    /// Faces the camera squarely.
    [[nodiscard]] nu::DrawItem facing(const nu::Vec3& at, float width, float height) const;
    /// Turns about `axis` (its height runs along it) to show the camera its face.
    [[nodiscard]] nu::DrawItem along(const nu::Vec3& at, const nu::Vec3& axis, float width, float height) const;
    [[nodiscard]] const nu::Vec3& eye() const { return eye_; }
    /// How a flame streaming along `axis` stands on the screen. `side` = 1 seen from the side .. 0 streaming at the lens.
    [[nodiscard]] nu::Vec3 flameAxis(const nu::Vec3& at, const nu::Vec3& axis, float& side) const;
    /// How far a sprite from `base` to `tip` stays off the crosshair: 0 on it, 1 well clear.
    [[nodiscard]] float aimClearance(const nu::Vec3& base, const nu::Vec3& tip) const;

private:
    nu::DrawItem quad(const nu::Vec3& at, const nu::Vec3& x, const nu::Vec3& y) const;

    const nu::GpuMesh* quad_;
    nu::Vec3 eye_;
    nu::Vec3 forward_;
    nu::Vec3 right_;
    nu::Vec3 up_;
};

/// A soft round glow (additive).
void appendGlow(const SpriteView& view, const nu::Vec3& at, float size, const nu::Vec3& color, std::vector<nu::DrawItem>& out);

/// The same glow drawn out along `travel` (a spark's motion), at least `size` long.
void appendStreak(const SpriteView& view, const nu::Vec3& at, const nu::Vec3& travel, float size, const nu::Vec3& color,
                  std::vector<nu::DrawItem>& out);
/// The same glow lying flat on the ground.
void appendPool(const SpriteView& view, const nu::Vec3& at, float size, const nu::Vec3& color, std::vector<nu::DrawItem>& out);

/// Molten ground: a ragged pool, `x` and `y` its half-axes on the surface. `heat` 1 fresh .. 0 crust.
void appendLavaPool(const SpriteView& view, const nu::Vec3& at, const nu::Vec3& x, const nu::Vec3& y, float heat,
                    float alpha, std::vector<nu::DrawItem>& out);

/// One puff of a body of fire (many must overlap), `age` 0..1 through its life, rising along `axis`.
/// With `clearAim` it fades out where it would cover the crosshair.
void appendFire(const SpriteView& view, const nu::Vec3& at, const nu::Vec3& axis, float width, float height,
                float brightness, float alpha, float age, float seed, std::vector<nu::DrawItem>& out, bool clearAim = true);

/// One flame burning from its `root` (a crack in something) along `axis`: it shoots up, tears off and is gone as
/// `life` goes 0..1. `width`: share of its height. It fades out where it would cover the crosshair.
void appendLick(const SpriteView& view, const nu::Vec3& root, const nu::Vec3& axis, float height, float width,
                float brightness, float alpha, float life, float seed, std::vector<nu::DrawItem>& out);

/// A glowing speck: a hard bright point `size` across, smeared along `travel`. It never gets thinner than
/// a pixel or so: further off it dims instead, so it neither flickers nor swells into a blob.
void appendSpark(const SpriteView& view, const nu::Vec3& at, const nu::Vec3& travel, float size, const nu::Vec3& color,
                 std::vector<nu::DrawItem>& out);

/// One flame tongue centred on `at`, burning along `axis`; `seed` keeps neighbours from matching.
void appendTongue(const SpriteView& view, const nu::Vec3& at, const nu::Vec3& axis, float width, float height,
                  const nu::Vec3& color, float seed, std::vector<nu::DrawItem>& out);

/// The overcast sky; draw it last of the opaque scene, so covered sky costs nothing.
void appendSky(const EnvArt& art, const nu::Vec3& eye, std::vector<nu::DrawItem>& out);

/// Drifting mist beside the way and over the ink around `eye`, at the wall's foot and the den.
void appendMist(const SpriteView& view, const ArenaGreybox& arena, const nu::Vec3& eye, float time, std::vector<nu::DrawItem>& out);

/// Where the ink fall lands: spray boiling up and drops thrown out of it.
void appendFallSpray(const SpriteView& view, const ArenaGreybox& arena, float time, std::vector<nu::DrawItem>& out);

/// Dust shaken out of the threshold while the gate grinds down (`strength` 0..1).
void appendGateDust(const SpriteView& view, const ArenaGreybox& arena, float time, float strength, std::vector<nu::DrawItem>& out);

/// Daylight from the vale: shafts slanting down from the windows, and through the gate as it opens
/// (`gateOpen` 0..1). `sunDir`: where the light travels.
void appendValeLight(const SpriteView& view, const ArenaGreybox& arena, const nu::Vec3& sunDir, float strength, float gateOpen,
                     std::vector<nu::DrawItem>& out, std::vector<nu::PointLight>& lights);

/// A brazier's fire, standing on its coals at `base`.
void appendFlames(const SpriteView& view, const nu::Vec3& base, float scale, float flicker, int seed, std::vector<nu::DrawItem>& out);

/// Two eyes (`t` 0..1) in the dark of a crevice, looking out along `facing`.
void appendCreviceEyes(const SpriteView& view, const nu::Vec3& at, const nu::Vec3& facing, float t, float time, std::vector<nu::DrawItem>& out);

/// The way on: sigils burning in the paving and motes drifting up toward the fall.
void appendExitMarker(const SpriteView& view, const EnvArt& art, const nu::Vec3& at, float time, float strength,
                      std::vector<nu::DrawItem>& out);

} // namespace nine
