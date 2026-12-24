#pragma once

#include "nu/render/mesh.hpp"

#include <cstdint>
#include <utility>
#include <vector>

namespace nine {

/// A closed surface from a grid of `rings` x `sides` points; the first and last ring are the ends.
template <typename Point>
nu::GpuMesh skin(nu::MeshFactory& factory, int rings, int sides, const nu::Vec3& color, Point&& point) {
    std::vector<nu::Vertex> v;
    std::vector<uint32_t> indices;
    for (int i = 0; i < rings; ++i) {
        for (int j = 0; j < sides; ++j) {
            nu::Vertex p{};
            p.position = point(i, static_cast<float>(j) / static_cast<float>(sides) * 6.2831853f);
            p.color = nu::Vec4{color, 1.0f};
            v.push_back(p);
        }
    }
    for (int i = 0; i + 1 < rings; ++i) {
        for (int j = 0; j < sides; ++j) {
            const auto a = static_cast<uint32_t>(i * sides + j);
            const auto b = static_cast<uint32_t>(i * sides + (j + 1) % sides);
            const auto n = static_cast<uint32_t>(sides);
            for (const uint32_t k : {a, b, a + n, b, b + n, a + n}) {
                indices.push_back(k);
            }
        }
    }
    // Outward normals, whichever way round the grid runs.
    nu::Vec3 middle{0.0f};
    float volume = 0.0f;
    for (size_t t = 0; t < indices.size(); t += 3) {
        const nu::Vec3 a = v[indices[t]].position, b = v[indices[t + 1]].position, c = v[indices[t + 2]].position;
        volume += glm::dot(a - middle, glm::cross(b - middle, c - middle));
    }
    if (volume < 0.0f) {
        for (size_t t = 0; t < indices.size(); t += 3) {
            std::swap(indices[t + 1], indices[t + 2]);
        }
    }
    for (size_t t = 0; t < indices.size(); t += 3) {
        const nu::Vec3 a = v[indices[t]].position, b = v[indices[t + 1]].position, c = v[indices[t + 2]].position;
        const nu::Vec3 n = glm::cross(b - a, c - a);
        for (int k = 0; k < 3; ++k) {
            v[indices[t + static_cast<size_t>(k)]].normal += n;
        }
    }
    for (nu::Vertex& p : v) {
        p.normal = glm::length(p.normal) > 1.0e-9f ? glm::normalize(p.normal) : nu::Vec3{0.0f, 1.0f, 0.0f};
    }
    return factory.create(v, indices);
}

} // namespace nine
