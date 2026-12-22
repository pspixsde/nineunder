#include "mesh_builder.hpp"

#include "procgen.hpp"

#include <glm/gtc/matrix_inverse.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace nine {

using procgen::hash01;
using procgen::range;

nu::Vec3 faceTangent(const nu::Vec3& n) {
    const nu::Vec3 a = glm::abs(n);
    if (a.y >= a.x && a.y >= a.z) { // floors: x, straightened onto the face
        const nu::Vec3 t = nu::Vec3{1.0f, 0.0f, 0.0f} - n * n.x;
        return glm::normalize(t);
    }
    return glm::normalize(nu::Vec3{n.z, 0.0f, -n.x}); // walls: level, so "up" stays up
}

uint32_t MeshBuilder::vertex(const nu::Vec3& p, const nu::Vec3& n, const nu::Vec3& face, const nu::Vec3& t,
                             nu::Vec2 shift, const nu::Vec4& color) {
    nu::Vertex v{};
    v.position = p;
    v.normal = n;
    const float k = unit / tile;
    v.uv = nu::Vec2{glm::dot(p, t) * k, -glm::dot(p, glm::cross(face, t)) * k} + shift;
    v.color = color;
    v.tangent = {t, 1.0f};
    verts.push_back(v);
    return static_cast<uint32_t>(verts.size() - 1);
}

void MeshBuilder::box(const nu::Mat4& m, const nu::Vec3& color) {
    const nu::Mat3 nm = glm::inverseTranspose(nu::Mat3{m});
    const auto face = [&](nu::Vec3 n, nu::Vec3 a, nu::Vec3 b, nu::Vec3 c, nu::Vec3 d) {
        const nu::Vec3 wn = glm::normalize(nm * n);
        const nu::Vec3 t = faceTangent(wn);
        const uint32_t base = static_cast<uint32_t>(verts.size());
        for (const nu::Vec3& p : {a, b, c, d}) {
            vertex(nu::Vec3{m * nu::Vec4{p, 1.0f}}, wn, wn, t, {}, {color, 1.0f});
        }
        indices.insert(indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    };
    constexpr float h = 0.5f;
    face({0, 0, 1}, {-h, -h, h}, {h, -h, h}, {h, h, h}, {-h, h, h});
    face({0, 0, -1}, {h, -h, -h}, {-h, -h, -h}, {-h, h, -h}, {h, h, -h});
    face({0, 1, 0}, {-h, h, h}, {h, h, h}, {h, h, -h}, {-h, h, -h});
    face({0, -1, 0}, {-h, -h, -h}, {h, -h, -h}, {h, -h, h}, {-h, -h, h});
    face({1, 0, 0}, {h, -h, h}, {h, -h, -h}, {h, h, -h}, {h, h, h});
    face({-1, 0, 0}, {-h, -h, -h}, {-h, -h, h}, {-h, h, h}, {-h, h, -h});
}

void MeshBuilder::quad(const nu::Vec3& a, const nu::Vec3& b, const nu::Vec3& c, const nu::Vec3& d,
                       const nu::Vec3& color, float wet) {
    nu::Vec3 n = glm::cross(b - a, c - a);
    if (glm::dot(n, n) < 1.0e-12f) {
        n = glm::cross(c - a, d - a);
    }
    n = glm::dot(n, n) > 1.0e-12f ? glm::normalize(n) : nu::Vec3{0.0f, 1.0f, 0.0f};
    const nu::Vec3 t = faceTangent(n);
    const uint32_t base = static_cast<uint32_t>(verts.size());
    for (const nu::Vec3& p : {a, b, c, d}) {
        vertex(p, n, n, t, {}, {color, 1.0f - wet});
    }
    indices.insert(indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}

void MeshBuilder::block(const nu::Mat4& m, const nu::Vec3& size, const nu::Vec3& color, const BlockStyle& style) {
    const nu::Vec3 half = size * 0.5f;
    const float most = std::min({size.x, size.y, size.z}) * 0.3f;
    std::array<nu::Vec3, 8> corner{};
    std::array<float, 8> bevel{};
    for (int c = 0; c < 8; ++c) {
        const nu::Vec3 s{c & 1 ? 1.0f : -1.0f, c & 2 ? 1.0f : -1.0f, c & 4 ? 1.0f : -1.0f};
        const int id = style.seed * 8 + c;
        corner[static_cast<size_t>(c)] =
            s * half + nu::Vec3{range(id, 201, -1.0f, 1.0f), range(id, 202, -1.0f, 1.0f), range(id, 203, -1.0f, 1.0f)} *
                           style.jitter;
        const float r = hash01(id, 204);
        bevel[static_cast<size_t>(c)] = std::min(most, style.bevel * (0.7f + 0.6f * r + 3.0f * style.chip * r * r * r * r * r));
    }
    const nu::Vec2 shift{hash01(style.seed, 205), hash01(style.seed, 206)};
    const nu::Mat3 turn{m};
    const float tone = range(style.seed, 207, 0.9f, 1.08f);
    for (int f = 0; f < 6; ++f) {
        nu::Vec3 n{0.0f};
        n[f / 2] = f % 2 == 0 ? 1.0f : -1.0f;
        if (f == 3 && !style.bottom) {
            continue;
        }
        const nu::Vec3 t = f / 2 == 1 ? nu::Vec3{1.0f, 0.0f, 0.0f} : nu::Vec3{n.z, 0.0f, -n.x};
        const nu::Vec3 up = glm::cross(n, t);
        const uint32_t base = static_cast<uint32_t>(verts.size());
        for (int j = 0; j < 4; ++j) {
            for (int i = 0; i < 4; ++i) {
                const nu::Vec3 st = t * (i < 2 ? -1.0f : 1.0f);
                const nu::Vec3 su = up * (j < 2 ? -1.0f : 1.0f);
                const nu::Vec3 s = n + st + su;
                const size_t c = static_cast<size_t>((s.x > 0.0f ? 1 : 0) | (s.y > 0.0f ? 2 : 0) | (s.z > 0.0f ? 4 : 0));
                const float b = bevel[c];
                const bool eu = i == 0 || i == 3;
                const bool ev = j == 0 || j == 3;
                nu::Vec3 p = corner[c];
                nu::Vec3 normal = n;
                if (eu && ev) {
                    p -= s * (0.42f * b);
                    normal = s;
                } else if (eu) {
                    p -= su * b + (st + n) * (0.3f * b);
                    normal = n + st;
                } else if (ev) {
                    p -= st * b + (su + n) * (0.3f * b);
                    normal = n + su;
                } else {
                    p -= (st + su) * b;
                }
                // Texture in block space, so grain and stains turn with the stone. Arrises are rubbed pale.
                nu::Vertex v{};
                v.position = nu::Vec3{m * nu::Vec4{p, 1.0f}};
                v.normal = glm::normalize(turn * normal);
                v.uv = nu::Vec2{glm::dot(p, t), -glm::dot(p, up)} * (unit / tile) + shift;
                v.tangent = {glm::normalize(turn * t), 1.0f};
                const float grime = 0.8f + 0.2f * std::clamp((p.y + half.y) / std::max(size.y, 0.05f) * 1.6f, 0.0f, 1.0f);
                v.color = {color * tone * grime * ((eu || ev) ? 1.12f : 1.0f), 1.0f - style.wet};
                verts.push_back(v);
            }
        }
        for (uint32_t j = 0; j < 3; ++j) {
            for (uint32_t i = 0; i < 3; ++i) {
                const uint32_t q = base + j * 4 + i;
                indices.insert(indices.end(), {q, q + 1, q + 5, q, q + 5, q + 4});
            }
        }
    }
}

void MeshBuilder::slab(std::span<const nu::Vec2> outline, float top, nu::Vec2 tilt, float thickness,
                       const nu::Vec3& color, const BlockStyle& style) {
    const int n = static_cast<int>(outline.size());
    if (n < 3) {
        return;
    }
    nu::Vec2 centre{0.0f};
    float area = 0.0f;
    for (int i = 0; i < n; ++i) {
        const nu::Vec2 a = outline[static_cast<size_t>(i)];
        const nu::Vec2 b = outline[static_cast<size_t>((i + 1) % n)];
        centre += a;
        area += a.x * b.y - a.y * b.x;
    }
    centre /= static_cast<float>(n);
    const auto at = [&](int i) { // counter-clockwise seen from above
        const int k = area < 0.0f ? i % n : (n - 1) - (i % n);
        return outline[static_cast<size_t>(k)];
    };
    const float turn = hash01(style.seed, 208) * 6.2831853f;
    const nu::Vec3 up{0.0f, 1.0f, 0.0f};
    const nu::Vec3 t{std::cos(turn), 0.0f, std::sin(turn)};
    const nu::Vec2 shift{hash01(style.seed, 209), hash01(style.seed, 210)};
    const nu::Vec4 face{color, 1.0f - style.wet};
    const nu::Vec4 rim{color * 1.1f, 1.0f - style.wet};
    const nu::Vec4 foot{color * 0.6f, 1.0f - style.wet};
    const auto height = [&](nu::Vec2 p) { return top + glm::dot(p - centre, tilt); };
    const uint32_t base = static_cast<uint32_t>(verts.size());
    vertex({centre.x, height(centre), centre.y}, up, up, t, shift, face);
    for (int i = 0; i < n; ++i) {
        const nu::Vec2 p = at(i);
        const nu::Vec2 in = centre - p;
        const float len = std::max(glm::length(in), 1.0e-4f);
        const float worn = std::min(style.bevel * (0.6f + 2.2f * style.chip * std::pow(hash01(style.seed * 13 + i, 211), 3.0f)), len * 0.4f);
        const nu::Vec2 q = p + in / len * worn;
        const nu::Vec3 outward{-in.x / len, 0.0f, -in.y / len};
        const nu::Vec3 edge = glm::normalize(up + outward * 0.35f);
        vertex({q.x, height(q) - range(style.seed * 13 + i, 212, 0.0f, 0.006f), q.y}, edge, up, t, shift, rim);
        vertex({p.x, height(p) - worn * 0.75f, p.y}, glm::normalize(outward + up * 0.6f), up, t, shift, rim);
        const nu::Vec3 side = faceTangent(outward);
        vertex({p.x, height(p) - thickness, p.y}, outward, outward, side, shift, foot);
    }
    for (int i = 0; i < n; ++i) {
        const uint32_t a = base + 1 + static_cast<uint32_t>(i) * 3;
        const uint32_t b = base + 1 + static_cast<uint32_t>((i + 1) % n) * 3;
        indices.insert(indices.end(), {base, a, b, a, a + 1, b + 1, a, b + 1, b, a + 1, a + 2, b + 2, a + 1, b + 2, b + 1});
    }
}

void MeshBuilder::stone(const nu::Mat4& m, const nu::Vec3& color, int seed, float wet) {
    constexpr float g = 0.8506508f;
    constexpr float h = 0.5257311f;
    constexpr nu::Vec3 kP[12] = {{-h, g, 0}, {h, g, 0}, {-h, -g, 0}, {h, -g, 0}, {0, -h, g}, {0, h, g},
                                 {0, -h, -g}, {0, h, -g}, {g, 0, -h}, {g, 0, h}, {-g, 0, -h}, {-g, 0, h}};
    constexpr uint8_t kF[20][3] = {{0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4},
                                   {11, 10, 2}, {10, 7, 6}, {7, 1, 8}, {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8},
                                   {3, 8, 9}, {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1}};
    std::array<nu::Vec3, 12> p{};
    nu::Vec3 centre{0.0f};
    for (int i = 0; i < 12; ++i) {
        const int id = seed * 12 + i;
        const nu::Vec3 wob{range(id, 221, -0.22f, 0.22f), range(id, 222, -0.22f, 0.22f), range(id, 223, -0.22f, 0.22f)};
        p[static_cast<size_t>(i)] = nu::Vec3{m * nu::Vec4{(kP[i] + wob) * 0.52f, 1.0f}};
        centre += p[static_cast<size_t>(i)] / 12.0f;
    }
    const nu::Vec2 shift{hash01(seed, 224), hash01(seed, 225)};
    for (const auto& f : kF) {
        const nu::Vec3 a = p[f[0]];
        const nu::Vec3 b = p[f[1]];
        const nu::Vec3 c = p[f[2]];
        const nu::Vec3 cr = glm::cross(b - a, c - a);
        if (glm::dot(cr, cr) < 1.0e-12f) {
            continue;
        }
        const nu::Vec3 n = glm::normalize(cr);
        const nu::Vec3 t = faceTangent(n);
        const uint32_t base = static_cast<uint32_t>(verts.size());
        for (const nu::Vec3& q : {a, b, c}) { // half way to smooth: facets without razor edges
            const nu::Vec3 soft = glm::normalize(n + glm::normalize(q - centre) * 0.5f);
            vertex(q, soft, n, t, shift, {color * (n.y < -0.2f ? 0.6f : 1.0f), 1.0f - wet});
        }
        indices.insert(indices.end(), {base, base + 1, base + 2});
    }
}

void MeshBuilder::append(const std::vector<nu::Vertex>& v, const std::vector<uint32_t>& i, const nu::Mat4& m,
                         const nu::Vec3& tint, float wet) {
    const uint32_t base = static_cast<uint32_t>(verts.size());
    const nu::Mat3 nm = glm::inverseTranspose(nu::Mat3{m});
    const nu::Mat3 tm{m};
    // A scaled copy keeps the texel density of its size: a boulder twice as big shows twice the rock.
    const float grow = glm::length(tm[0]) * unit;
    verts.reserve(verts.size() + v.size());
    for (nu::Vertex q : v) {
        q.position = nu::Vec3{m * nu::Vec4{q.position, 1.0f}};
        q.normal = glm::normalize(nm * q.normal);
        q.tangent = {glm::normalize(tm * nu::Vec3{q.tangent}), q.tangent.w};
        q.uv *= grow;
        q.color = {nu::Vec3{q.color} * tint, q.color.w * (1.0f - wet)};
        verts.push_back(q);
    }
    indices.reserve(indices.size() + i.size());
    for (uint32_t k : i) {
        indices.push_back(base + k);
    }
}

} // namespace nine
