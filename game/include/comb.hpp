#pragma once

// Arena II, Velmora's Comb (LORE.md): the hive as it is drawn, lit and stood on. Its shape comes from
// assets/source/env/comb_field.py; the walls are assets/models/env/comb_shell.glb, the ground
// assets/maps/arena_ii.ground, and what stands and hangs in it assets/maps/arena_ii.json.

#include "arena_fx.hpp"
#include "env_art.hpp"
#include "level_ground.hpp"

#include "nu/physics/physics_world.hpp"
#include "nu/render/renderer.hpp"

#include <array>
#include <deque>
#include <future>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace nine {

/// Where the Comb lies in the world (x, z): far enough from Arena I that neither ever sees the other. AT in comb_field.py.
inline constexpr nu::Vec2 kCombAt{1000.0f, 0.0f};

enum class CombZone : uint8_t { Landing, Hall, Snow, Sand, Fire, Queen, Count };
inline constexpr size_t kCombZones = static_cast<size_t>(CombZone::Count);

class Comb {
public:
    /// Starts reading the files on other threads. Safe once the physics world is up.
    void prepare();
    /// Puts it into the world, the first time only (waits for prepare()).
    void build(nu::Renderer& renderer, nu::PhysicsWorld& physics, const EnvArt& art);
    [[nodiscard]] bool built() const { return ground_ != nullptr; }
    void destroy(nu::Renderer& renderer);

    [[nodiscard]] const std::shared_ptr<const GroundField>& ground() const { return ground_; }
    [[nodiscard]] nu::Vec2 spawn() const { return spawn_; }
    [[nodiscard]] float spawnYaw() const { return spawnYaw_; }

    /// How much of each zone's air there is at a point; they add up to 1.
    [[nodiscard]] std::array<float, kCombZones> zonesAt(const nu::Vec3& at) const;
    /// The weather and the lightning move on. `at`: him.
    void update(float dt, const nu::Vec3& at);
    void reset(const nu::Vec3& at);

    /// What has grown over the way to Velmora: shut at the start of a run; opened, it shrivels.
    void setSeal(bool shut);
    [[nodiscard]] bool sealed() const { return sealed_; }
    /// She is dead: the storm dies down and its drop lies open. Back again with `false`.
    void setStill(bool still);
    [[nodiscard]] bool still() const { return still_; }
    /// 1 as it always stood .. 0 gone.
    [[nodiscard]] float storm() const { return storm_; }
    /// Lightning strikes in the hall now, not when it next would.
    void flash() { nextFlash_ = 0.0f; }
    /// Could something at `at` be seen from `eye`? The ways bend: a branch shows only from the hall's side of it, or from within.
    [[nodiscard]] bool shows(const nu::Vec3& at, const nu::Vec3& eye) const;

    /// One of those who live here, besides what comes out of husks.
    struct Dweller {
        std::string kind; ///< Its id in tuning.json.
        nu::Vec2 at{0.0f};
        float yaw = 0.0f; ///< Radians.
    };
    [[nodiscard]] const std::vector<Dweller>& dwellers() const { return dwellers_; }
    /// Where Velmora has grown into the wall of her chamber; she looks along +z.
    [[nodiscard]] const nu::Vec3& queen() const { return queen_; }
    /// Where he sees that her way is open.
    [[nodiscard]] const nu::Vec3& sealAt() const { return sealAt_; }

    void applyMood(nu::RenderScene& scene, const nu::Vec3& eye) const;
    /// Everything that never moves; the caller marks it static.
    void appendStatic(const nu::Vec3& eye, std::vector<nu::DrawItem>& out) const;
    /// The storm, the weather, haze and lights.
    void appendFx(const SpriteView& view, nu::RenderScene& scene) const;
    /// Where the storm stands (for its sound).
    [[nodiscard]] static nu::Vec3 stormAt() { return {kCombAt.x, 4.0f, kCombAt.y}; }

private:
    struct Tile {
        nu::DrawItem draw;
        CombZone zone = CombZone::Hall;
        nu::Vec3 lo{0.0f};
        nu::Vec3 hi{0.0f};
        float from = 0.0f;     ///< Drawn between these distances: a prop has a coarse twin for afar.
        float to = 1.0e6f;
    };
    struct Mouth { ///< Bright haze that fills the mouth of a branch, seen from outside it.
        nu::Vec3 at{0.0f};
        nu::Vec3 color{0.0f};
        float size = 8.0f;
        CombZone zone = CombZone::Hall;
    };
    struct Lamp {
        nu::PointLight light;
        CombZone zone = CombZone::Hall;
        float flicker = 0.0f; ///< 0 steady .. 1 restless.
        float phase = 0.0f;
    };
    struct Vent { ///< Smoke and cinders come out of it.
        nu::Vec3 at{0.0f};
        float size = 1.0f;
    };
    struct Drip { ///< Something falls from here now and then.
        nu::Vec3 from{0.0f};
        float floor = 0.0f;
        float phase = 0.0f;
        bool ink = false;
    };
    struct Files;
    struct Mote {
        nu::Vec3 at{0.0f};
        float size = 0.03f;
        float phase = 0.0f;
        float speed = 1.0f;
    };

    [[nodiscard]] static std::shared_ptr<Files> read();
    void fence(nu::PhysicsWorld& physics);
    void rimFence();
    [[nodiscard]] bool seen(CombZone zone, const nu::Vec3& at, const nu::Vec3& eye, const std::array<float, kCombZones>& share) const;
    void buildStorm(nu::MeshFactory& meshes);
    void appendStorm(const SpriteView& view, nu::RenderScene& scene) const;
    void appendWeather(const SpriteView& view, nu::RenderScene& scene) const;
    void appendHaze(const SpriteView& view, nu::RenderScene& scene) const;

    std::future<std::shared_ptr<Files>> files_;
    std::shared_ptr<const GroundField> ground_;
    std::vector<std::array<uint8_t, kCombZones>> air_; ///< Zone shares on a grid of kAirCell metres.
    nu::Vec2 airOrigin_{0.0f};
    int airNx_ = 0;
    int airNz_ = 0;
    nu::Vec2 spawn_{kCombAt};
    float spawnYaw_ = -90.0f;

    std::deque<nu::GpuMesh> meshes_;
    std::vector<Tile> tiles_;
    std::vector<Lamp> lamps_;
    std::vector<Mouth> mouths_;
    std::vector<Vent> vents_;
    std::vector<Drip> drips_;
    const nu::GpuMesh* funnel_ = nullptr;
    std::vector<nu::DrawItem> debris_; ///< What goes round in the storm, as built; appendStorm moves it.

    struct Growth { ///< A piece of the seal.
        nu::DrawItem draw;
        nu::Vec3 foot{0.0f};
    };
    struct SealBox {
        nu::Vec3 half{1.0f};
        nu::Vec3 at{0.0f};
        nu::Quat turn{1.0f, 0.0f, 0.0f, 0.0f};
    };
    nu::PhysicsWorld* physics_ = nullptr; ///< Since build().
    std::vector<Growth> seal_;
    std::vector<SealBox> sealBoxes_;
    std::vector<nu::PhysicsBodyId> sealBodies_;
    nu::Vec3 sealAt_{0.0f};
    float shut_ = 1.0f; ///< 1 grown shut .. 0 gone.
    bool sealed_ = true;
    std::vector<nu::Vec3> rim_; ///< The fence round the drop.
    std::vector<uint32_t> rimIndices_;
    nu::PhysicsBodyId rimBody_{};
    bool still_ = false;
    float storm_ = 1.0f;
    std::vector<Dweller> dwellers_;
    nu::Vec3 queen_{0.0f};

    std::vector<Mote> motes_;
    float time_ = 0.0f;
    float flash_ = 0.0f;     ///< 1 as lightning strikes, gone in a moment.
    float nextFlash_ = 2.0f;
    uint32_t boltSeed_ = 1;
    nu::Vec3 at_{0.0f};
    std::mt19937 rng_{4711u}; ///< Its own: nothing here may change how a fight goes.
};

} // namespace nine
