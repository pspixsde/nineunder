#include "cloth_sim.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace nine {
namespace {

constexpr int kSubsteps = 2;
constexpr int kIterations = 4;
constexpr float kGravity = -13.0f; // a little more than real: heavy, wet cloth
constexpr float kAir = 1.0f;       // 1/s: how hard still air holds it back as he runs
constexpr float kFriction = 2.6f;  // 1/s: how fast it settles against his hips
constexpr float kShape = 5.0f;     // 1/s^2: pull toward the shape it was cut in
constexpr float kMaxSpeed = 14.0f; // m/s relative to his hips: a dash must not fling it over his head
constexpr float kClearance = 0.02f;
constexpr int kWarmup = 40;        // ticks after a reset, so it already hangs on the first frame

nu::Vec3 normalizeOr(const nu::Vec3& v, const nu::Vec3& fallback) {
    const float length = glm::length(v);
    return length > 1.0e-5f ? v / length : fallback;
}

nu::Mat3 basis(const nu::Vec3& across, const nu::Vec3& down) {
    const nu::Vec3 y = normalizeOr(down, nu::Vec3{0.0f, -1.0f, 0.0f});
    const nu::Vec3 z = normalizeOr(glm::cross(across, y), nu::Vec3{0.0f, 0.0f, 1.0f});
    return nu::Mat3{glm::cross(y, z), y, z};
}

} // namespace

void ClothSim::load(const nu::Skeleton& skeleton) {
    points_.clear();
    sheets_.clear();
    links_.clear();
    probes_.clear();
    settled_ = false;

    const auto find = [&](char sheet, int column, int row) {
        return skeleton.find(std::string{"skirt_"} + sheet + std::to_string(column) + "_" + std::to_string(row));
    };
    for (const char name : {'f', 'b', 'l', 'r'}) {
        Sheet sheet;
        sheet.first = static_cast<int>(points_.size());
        while (find(name, sheet.columns, 0) >= 0) {
            ++sheet.columns;
        }
        while (find(name, 0, sheet.rows) >= 0) {
            ++sheet.rows;
        }
        if (sheet.columns < 2 || sheet.rows < 2) {
            continue;
        }
        for (int c = 0; c < sheet.columns; ++c) {
            for (int r = 0; r < sheet.rows; ++r) {
                Point p;
                p.joint = find(name, c, r);
                if (p.joint < 0) {
                    points_.clear();
                    sheets_.clear();
                    return;
                }
                p.row = r;
                p.rest = nu::Vec3{glm::inverse(skeleton.joints[static_cast<size_t>(p.joint)].inverseBind)[3]};
                p.anchor = sheet.at(c, 0);
                if (r > 0) {
                    p.reach = points_.back().reach + glm::length(p.rest - points_.back().rest);
                }
                points_.push_back(p);
            }
        }
        sheet.side = name == 'l' ? 1.0f : name == 'r' ? -1.0f : 0.0f;
        sheets_.push_back(sheet);
    }
    for (const Sheet& s : sheets_) {
        for (int c = 0; c < s.columns; ++c) {
            for (int r = 0; r < s.rows; ++r) {
                if (r + 1 < s.rows) {
                    link(s.at(c, r), s.at(c, r + 1), 1.0f);
                    probes_.push_back({{s.at(c, r), s.at(c, r + 1)}, 2, s.side});
                }
                if (r + 2 < s.rows) {
                    link(s.at(c, r), s.at(c, r + 2), 0.5f, true);
                }
                if (r > 0) {
                    probes_.push_back({{s.at(c, r)}, 1, s.side});
                }
                if (c + 1 < s.columns && r > 0) {
                    link(s.at(c, r), s.at(c + 1, r), 0.8f);
                    link(s.at(c, r - 1), s.at(c + 1, r), 0.3f);
                    link(s.at(c + 1, r - 1), s.at(c, r), 0.3f);
                    probes_.push_back({{s.at(c, r), s.at(c + 1, r)}, 2, s.side});
                    probes_.push_back({{s.at(c, r), s.at(c + 1, r), s.at(c, r - 1), s.at(c + 1, r - 1)}, 4, s.side});
                }
            }
        }
    }
    for (Point& p : points_) {
        p.position = p.rest;
    }
    for (const Sheet& s : sheets_) {
        for (int c = 0; c < s.columns; ++c) {
            for (int r = 0; r < s.rows; ++r) {
                const nu::Mat3 frame = frameAt(s, c, r);
                Point& p = points_[static_cast<size_t>(s.at(c, r))];
                p.across = frame[0];
                p.down = frame[1];
            }
        }
    }
    shape_.resize(points_.size());
}

void ClothSim::link(int a, int b, float stiffness, bool pushOnly) {
    const float length = glm::length(points_[static_cast<size_t>(a)].rest - points_[static_cast<size_t>(b)].rest);
    links_.push_back({a, b, pushOnly ? length * 0.75f : length, stiffness, pushOnly});
}

nu::Mat3 ClothSim::frameAt(const Sheet& sheet, int column, int row) const {
    const auto at = [&](int c, int r) {
        return points_[static_cast<size_t>(sheet.at(std::clamp(c, 0, sheet.columns - 1), std::clamp(r, 0, sheet.rows - 1)))].position;
    };
    return basis(at(column + 1, row) - at(column - 1, row), at(column, row + 1) - at(column, row - (row + 1 < sheet.rows ? 0 : 1)));
}

void ClothSim::constrain(std::span<const ClothCapsule> body, const nu::Vec3& left, float floor) {
    const auto weight = [&](int i) { return points_[static_cast<size_t>(i)].row == 0 ? 0.0f : 1.0f; };
    for (int iteration = 0; iteration < kIterations; ++iteration) {
        for (const Link& l : links_) {
            Point& a = points_[static_cast<size_t>(l.a)];
            Point& b = points_[static_cast<size_t>(l.b)];
            const float wa = weight(l.a);
            const float wb = weight(l.b);
            const nu::Vec3 d = b.position - a.position;
            const float length = glm::length(d);
            if (wa + wb <= 0.0f || length < 1.0e-5f || (l.pushOnly && length >= l.length)) {
                continue;
            }
            const nu::Vec3 fix = d * (l.stiffness * (length - l.length) / (length * (wa + wb)));
            a.position += fix * wa;
            b.position -= fix * wb;
        }
        // His legs win over the cloth's shape, so they come last.
        for (const Probe& probe : probes_) {
            nu::Vec3 at{0.0f};
            float loose = 0.0f;
            for (int i = 0; i < probe.count; ++i) {
                at += points_[static_cast<size_t>(probe.points[i])].position;
                loose += weight(probe.points[i]);
            }
            if (loose <= 0.0f) {
                continue;
            }
            at /= static_cast<float>(probe.count);
            for (const ClothCapsule& c : body) {
                if (probe.side * c.side < 0.0f) {
                    continue;
                }
                const nu::Vec3 ab = c.b - c.a;
                const float t = std::clamp(glm::dot(at - c.a, ab) / std::max(glm::dot(ab, ab), 1.0e-6f), 0.0f, 1.0f);
                const nu::Vec3 out = at - (c.a + ab * t);
                const float radius = c.radiusA + (c.radiusB - c.radiusA) * t + kClearance;
                const float distance2 = glm::dot(out, out);
                if (distance2 >= radius * radius || distance2 < 1.0e-8f) {
                    continue;
                }
                nu::Vec3 push{0.0f};
                if (probe.side != 0.0f) { // a raised thigh lifts the cloth away from his hip, not up over it
                    const float along = glm::dot(out, left) * probe.side;
                    push = left * (probe.side * (std::sqrt(radius * radius - distance2 + along * along) - along));
                } else {
                    const float distance = std::sqrt(distance2);
                    push = out * ((radius - distance) / distance);
                }
                at += push;
                for (int i = 0; i < probe.count; ++i) {
                    points_[static_cast<size_t>(probe.points[i])].position +=
                        push * (weight(probe.points[i]) * static_cast<float>(probe.count) / loose);
                }
            }
        }
        for (Point& p : points_) {
            if (p.row == 0) {
                continue;
            }
            // Never further from the belt than there is cloth.
            const nu::Vec3 anchor = points_[static_cast<size_t>(p.anchor)].position;
            const nu::Vec3 d = p.position - anchor;
            if (const float length = glm::length(d); length > p.reach * 1.02f) {
                p.position = anchor + d * (p.reach * 1.02f / length);
            }
            p.position.y = std::max(std::min(p.position.y, anchor.y), floor + 0.04f);
        }
    }
}

void ClothSim::step(float dt, const nu::Mat4& hips, std::span<const ClothCapsule> body, float floor) {
    if (empty()) {
        return;
    }
    const auto place = [&](const nu::Vec3& rest) { return nu::Vec3{hips * nu::Vec4{rest, 1.0f}}; };
    // A teleport carries the cloth along.
    if (settled_ && glm::length(place(points_[0].rest) - points_[0].position) > 1.5f) {
        settled_ = false;
    }
    int ticks = dt > 0.0f ? 1 : 0;
    if (!settled_) {
        for (Point& p : points_) {
            p.position = p.last = place(p.rest);
        }
        settled_ = true;
        ticks = kWarmup;
        dt = 1.0f / 60.0f;
    }
    const nu::Vec3 left = normalizeOr(nu::Vec3{hips[0]}, nu::Vec3{1.0f, 0.0f, 0.0f});
    std::vector<nu::Vec3>& from = shape_; // belt points glide from where they were
    for (int tick = 0; tick < ticks; ++tick) {
        const float h = dt / static_cast<float>(kSubsteps);
        for (size_t i = 0; i < points_.size(); ++i) {
            from[i] = points_[i].position;
        }
        for (int s = 1; s <= kSubsteps; ++s) {
            const float t = static_cast<float>(s) / static_cast<float>(kSubsteps);
            for (size_t i = 0; i < points_.size(); ++i) {
                Point& p = points_[i];
                const nu::Vec3 goal = place(p.rest);
                if (p.row == 0) {
                    p.last = p.position;
                    p.position = glm::mix(from[i], goal, t);
                    continue;
                }
                const Point& belt = points_[static_cast<size_t>(p.anchor)];
                const nu::Vec3 carried = (place(belt.rest) - from[static_cast<size_t>(p.anchor)]) / dt;
                nu::Vec3 v = (p.position - p.last) / h;
                v += (nu::Vec3{0.0f, kGravity, 0.0f} + (goal - p.position) * kShape) * h;
                v *= std::exp(-kAir * h);
                nu::Vec3 swing = (v - carried) * std::exp(-kFriction * h);
                if (const float speed = glm::length(swing); speed > kMaxSpeed) {
                    swing *= kMaxSpeed / speed;
                }
                p.last = p.position;
                p.position += (carried + swing) * h;
            }
            constrain(body, left, floor);
        }
    }
}

void ClothSim::writeJoints(const nu::Mat4& toModel, std::vector<nu::Mat4>& globals) const {
    const nu::Mat3 turn{toModel};
    for (const Sheet& s : sheets_) {
        for (int c = 0; c < s.columns; ++c) {
            for (int r = 0; r < s.rows; ++r) {
                const Point& p = points_[static_cast<size_t>(s.at(c, r))];
                const nu::Mat3 now = turn * frameAt(s, c, r);
                const nu::Mat3 bind = basis(p.across, p.down);
                nu::Mat4 m{now * glm::transpose(bind)};
                m[3] = toModel * nu::Vec4{p.position, 1.0f};
                globals[static_cast<size_t>(p.joint)] = m;
            }
        }
    }
}

} // namespace nine
