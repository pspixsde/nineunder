#pragma once

// The loose cloth round Scoriath's hips: sheets of points hung from his belt that gravity, wind and
// his legs push about. Plain geometry in world space, no GPU code: shared with nu_tests.

#include "nu/assets/skinning.hpp"
#include "nu/math/math.hpp"

#include <span>
#include <vector>

namespace nine {

/// A limb the cloth cannot enter: a round cone from `a` to `b`.
struct ClothCapsule {
    nu::Vec3 a{0.0f};
    nu::Vec3 b{0.0f};
    float radiusA = 0.0f;
    float radiusB = 0.0f;
    float side = 0.0f; ///< +1 his left leg, -1 his right, 0 neither.
};

/// Every joint `skirt_<sheet><column>_<row>` of the skeleton is one point. Row 0 is sewn to the belt.
class ClothSim {
public:
    /// Finds the sheets and measures them in the bind pose. Without any, empty() is true.
    void load(const nu::Skeleton& skeleton);
    [[nodiscard]] bool empty() const { return points_.empty(); }
    /// Next step starts from the shape he was modelled in.
    void reset() { settled_ = false; }

    /// `hips` takes bind-pose model space to the world with the belt; `floor` is the ground's height.
    void step(float dt, const nu::Mat4& hips, std::span<const ClothCapsule> body, float floor);
    /// Writes the model-space matrix of every cloth joint. `toModel` undoes the model's transform.
    void writeJoints(const nu::Mat4& toModel, std::vector<nu::Mat4>& globals) const;

    struct Point {
        int joint = -1;
        int row = 0;
        nu::Vec3 rest{0.0f};     ///< Bind pose, model space.
        nu::Vec3 position{0.0f}; ///< World.
        nu::Vec3 last{0.0f};
        nu::Vec3 across{0.0f};   ///< Bind pose: along the belt at this point ...
        nu::Vec3 down{0.0f};     ///< ... and down the cloth.
        float reach = 0.0f;      ///< Length of cloth between it and the belt.
        int anchor = 0;          ///< The belt point above it.
    };
    [[nodiscard]] std::span<const Point> points() const { return points_; }

private:
    struct Sheet {
        int first = 0; ///< Index of column 0, row 0; points run down each column in turn.
        int columns = 0;
        int rows = 0; ///< Including the belt's.
        float side = 0.0f; ///< See Probe.
        [[nodiscard]] int at(int column, int row) const { return first + column * rows + row; }
    };
    struct Link {
        int a = 0;
        int b = 0;
        float length = 0.0f;
        float stiffness = 1.0f;
        bool pushOnly = false; ///< Only keeps them apart: cloth folds, but not flat onto itself.
    };
    /// A spot on the cloth held clear of his legs: the average of up to four points.
    struct Probe {
        int points[4]{};
        int count = 0;
        float side = 0.0f; ///< +1 / -1 on the sheets over his left / right hip: pushed outward only.
    };

    void link(int a, int b, float stiffness, bool pushOnly = false);
    /// `left`: his left in the world, unit length.
    void constrain(std::span<const ClothCapsule> body, const nu::Vec3& left, float floor);
    [[nodiscard]] nu::Mat3 frameAt(const Sheet& sheet, int column, int row) const;

    std::vector<Point> points_;
    std::vector<Sheet> sheets_;
    std::vector<Link> links_;
    std::vector<Probe> probes_;
    std::vector<nu::Vec3> shape_; ///< Where each point would be if the cloth were stiff (world).
    bool settled_ = false;
};

} // namespace nine
