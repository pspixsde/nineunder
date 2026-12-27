#include "nu/assets/gltf_loader.hpp"

#include "nu/core/log.hpp"

#include <fastgltf/core.hpp>
#include <fastgltf/tools.hpp>
#include <fastgltf/types.hpp>

#include <stb_image.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <string_view>
#include <unordered_map>

namespace nu {
namespace {

int parseLodSuffix(std::string_view name) {
    const auto pos = name.rfind("_LOD");
    if (pos == std::string_view::npos || pos + 4 >= name.size()) {
        return 0;
    }
    int lod = 0;
    for (size_t i = pos + 4; i < name.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(name[i]))) {
            return 0;
        }
        lod = lod * 10 + (name[i] - '0');
    }
    return lod;
}

int imageIndexFromTexture(const fastgltf::Asset& asset, std::size_t textureIndex) {
    if (textureIndex >= asset.textures.size()) {
        return -1;
    }
    const auto& tex = asset.textures[textureIndex];
    if (!tex.imageIndex.has_value()) {
        return -1;
    }
    return static_cast<int>(*tex.imageIndex);
}

bool decodeImage(const std::byte* bytes, std::size_t size, GltfTextureData& out) {
    int w = 0;
    int h = 0;
    int c = 0;
    stbi_uc* data =
        stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(bytes), static_cast<int>(size), &w, &h, &c, 4);
    if (!data) {
        return false;
    }
    out.width = w;
    out.height = h;
    out.channels = 4;
    out.pixels.resize(static_cast<size_t>(w * h * 4));
    std::memcpy(out.pixels.data(), data, out.pixels.size());
    stbi_image_free(data);
    return true;
}

bool loadImagePixels(fastgltf::Asset& asset, std::size_t imageIndex, GltfTextureData& out) {
    if (imageIndex >= asset.images.size()) {
        return false;
    }
    const fastgltf::Image& image = asset.images[imageIndex];
    out.name = image.name.empty() ? ("tex_" + std::to_string(imageIndex)) : std::string(image.name);

    return std::visit(
        fastgltf::visitor{
            [&](const fastgltf::sources::Array& arr) {
                return decodeImage(arr.bytes.data(), arr.bytes.size(), out);
            },
            [&](const fastgltf::sources::Vector& vec) {
                return decodeImage(vec.bytes.data(), vec.bytes.size(), out);
            },
            [&](const fastgltf::sources::ByteView& view) {
                return decodeImage(view.bytes.data(), view.bytes.size(), out);
            },
            [&](const fastgltf::sources::BufferView& view) {
                if (view.bufferViewIndex >= asset.bufferViews.size()) {
                    return false;
                }
                const fastgltf::BufferView& bv = asset.bufferViews[view.bufferViewIndex];
                if (bv.bufferIndex >= asset.buffers.size()) {
                    return false;
                }
                const fastgltf::Buffer& buffer = asset.buffers[bv.bufferIndex];
                return std::visit(fastgltf::visitor{
                                      [&](const fastgltf::sources::Array& arr) {
                                          if (bv.byteOffset + bv.byteLength > arr.bytes.size()) {
                                              return false;
                                          }
                                          return decodeImage(arr.bytes.data() + bv.byteOffset, bv.byteLength, out);
                                      },
                                      [&](const fastgltf::sources::Vector& vec) {
                                          if (bv.byteOffset + bv.byteLength > vec.bytes.size()) {
                                              return false;
                                          }
                                          return decodeImage(vec.bytes.data() + bv.byteOffset, bv.byteLength, out);
                                      },
                                      [&](const fastgltf::sources::ByteView& byteView) {
                                          if (bv.byteOffset + bv.byteLength > byteView.bytes.size()) {
                                              return false;
                                          }
                                          return decodeImage(byteView.bytes.data() + bv.byteOffset, bv.byteLength, out);
                                      },
                                      [](const auto&) { return false; },
                                  },
                                  buffer.data);
            },
            [&](const fastgltf::sources::URI&) {
                NU_LOG_WARN("glTF image URI without embedded bytes: {}", out.name);
                return false;
            },
            [](const auto&) { return false; },
        },
        image.data);
}

/// Reads one primitive's vertex attributes and indices. Returns false without POSITION.
bool readPrimitive(const fastgltf::Asset& asset, const fastgltf::Primitive& prim, GltfMeshData& out) {
    const auto positionIt = prim.findAttribute("POSITION");
    if (positionIt == prim.attributes.cend()) {
        return false;
    }

    const fastgltf::Accessor& posAccessor = asset.accessors[positionIt->accessorIndex];
    out.vertices.resize(posAccessor.count);
    fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec3>(
        asset, posAccessor, [&](const fastgltf::math::fvec3& v, std::size_t idx) {
            out.vertices[idx].position = {v.x(), v.y(), v.z()};
            out.vertices[idx].normal = {0.0f, 1.0f, 0.0f};
            out.vertices[idx].uv = {0.0f, 0.0f};
            out.vertices[idx].color = {1.0f, 1.0f, 1.0f, 1.0f};
            out.vertices[idx].tangent = {1.0f, 0.0f, 0.0f, 1.0f};
        });

    if (const auto normalIt = prim.findAttribute("NORMAL"); normalIt != prim.attributes.cend()) {
        const fastgltf::Accessor& nAcc = asset.accessors[normalIt->accessorIndex];
        fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec3>(
            asset, nAcc, [&](const fastgltf::math::fvec3& v, std::size_t idx) {
                out.vertices[idx].normal = {v.x(), v.y(), v.z()};
            });
    }

    if (const auto uvIt = prim.findAttribute("TEXCOORD_0"); uvIt != prim.attributes.cend()) {
        const fastgltf::Accessor& uvAcc = asset.accessors[uvIt->accessorIndex];
        fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec2>(
            asset, uvAcc, [&](const fastgltf::math::fvec2& v, std::size_t idx) {
                out.vertices[idx].uv = {v.x(), v.y()};
            });
    }

    if (const auto colIt = prim.findAttribute("COLOR_0"); colIt != prim.attributes.cend()) {
        const fastgltf::Accessor& cAcc = asset.accessors[colIt->accessorIndex];
        if (cAcc.type == fastgltf::AccessorType::Vec4) {
            fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec4>(
                asset, cAcc, [&](const fastgltf::math::fvec4& v, std::size_t idx) {
                    out.vertices[idx].color = {v.x(), v.y(), v.z(), v.w()};
                });
        }
    }

    if (const auto tanIt = prim.findAttribute("TANGENT"); tanIt != prim.attributes.cend()) {
        const fastgltf::Accessor& tAcc = asset.accessors[tanIt->accessorIndex];
        fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec4>(
            asset, tAcc, [&](const fastgltf::math::fvec4& v, std::size_t idx) {
                out.vertices[idx].tangent = {v.x(), v.y(), v.z(), v.w()};
            });
    }

    if (prim.indicesAccessor.has_value()) {
        const fastgltf::Accessor& iAcc = asset.accessors[*prim.indicesAccessor];
        out.indices.reserve(iAcc.count);
        fastgltf::iterateAccessor<std::uint32_t>(asset, iAcc, [&](std::uint32_t idx) { out.indices.push_back(idx); });
    } else {
        out.indices.resize(out.vertices.size());
        for (uint32_t i = 0; i < static_cast<uint32_t>(out.indices.size()); ++i) {
            out.indices[i] = i;
        }
    }

    if (prim.materialIndex.has_value()) {
        out.materialIndex = static_cast<int>(*prim.materialIndex);
    }
    return true;
}

/// Reads JOINTS_0 / WEIGHTS_0. Weights are renormalised; joints outside the skin are dropped.
bool readSkinAttributes(const fastgltf::Asset& asset, const fastgltf::Primitive& prim, size_t jointCount,
                        GltfMeshData& out) {
    const auto jointsIt = prim.findAttribute("JOINTS_0");
    const auto weightsIt = prim.findAttribute("WEIGHTS_0");
    if (jointsIt == prim.attributes.cend() || weightsIt == prim.attributes.cend()) {
        return false;
    }
    out.skin.assign(out.vertices.size(), VertexSkin{});
    fastgltf::iterateAccessorWithIndex<fastgltf::math::u16vec4>(
        asset, asset.accessors[jointsIt->accessorIndex], [&](const fastgltf::math::u16vec4& j, std::size_t idx) {
            if (idx < out.skin.size()) {
                for (int k = 0; k < 4; ++k) {
                    out.skin[idx].joints[k] = j[static_cast<size_t>(k)];
                }
            }
        });
    fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec4>(
        asset, asset.accessors[weightsIt->accessorIndex], [&](const fastgltf::math::fvec4& w, std::size_t idx) {
            if (idx < out.skin.size()) {
                out.skin[idx].weights = {w.x(), w.y(), w.z(), w.w()};
            }
        });
    for (VertexSkin& s : out.skin) {
        for (int k = 0; k < 4; ++k) {
            if (s.joints[k] >= jointCount) {
                s.joints[k] = 0;
                s.weights[k] = 0.0f;
            }
        }
        const float sum = s.weights.x + s.weights.y + s.weights.z + s.weights.w;
        s.weights = sum > 1.0e-6f ? s.weights / sum : Vec4{1.0f, 0.0f, 0.0f, 0.0f};
    }
    return true;
}

Mat4 toMat4(const fastgltf::math::fmat4x4& m) {
    Mat4 r{1.0f};
    for (int c = 0; c < 4; ++c) {
        for (int row = 0; row < 4; ++row) {
            r[c][row] = m[static_cast<size_t>(c)][static_cast<size_t>(row)];
        }
    }
    return r;
}

JointPose nodeRestPose(const fastgltf::Node& node) {
    JointPose pose;
    if (const auto* trs = std::get_if<fastgltf::TRS>(&node.transform)) {
        pose.translation = {trs->translation.x(), trs->translation.y(), trs->translation.z()};
        pose.rotation = Quat{trs->rotation[3], trs->rotation[0], trs->rotation[1], trs->rotation[2]};
        pose.scale = {trs->scale.x(), trs->scale.y(), trs->scale.z()};
    }
    return pose;
}

Mat4 poseMatrix(const JointPose& p) {
    return glm::translate(Mat4{1.0f}, p.translation) * glm::mat4_cast(p.rotation) * glm::scale(Mat4{1.0f}, p.scale);
}

/// Skeleton, clips and node-tree meshes for a file with at least one skin (only the first is used).
void loadSkinnedContent(const fastgltf::Asset& asset, GltfSceneData& scene) {
    const fastgltf::Skin& skin = asset.skins.front();
    if (asset.skins.size() > 1) {
        NU_LOG_WARN("glTF has {} skins; only the first is used", asset.skins.size());
    }

    const size_t nodeCount = asset.nodes.size();
    std::vector<int> nodeParent(nodeCount, -1);
    for (size_t ni = 0; ni < nodeCount; ++ni) {
        for (std::size_t child : asset.nodes[ni].children) {
            if (child < nodeCount) {
                nodeParent[child] = static_cast<int>(ni);
            }
        }
    }
    // Rest-pose global transforms, parents first (walk up and memoise).
    std::vector<Mat4> nodeGlobal(nodeCount, Mat4{1.0f});
    std::vector<char> nodeDone(nodeCount, 0);
    const auto globalOf = [&](size_t start) -> const Mat4& {
        std::vector<size_t> chain;
        for (int n = static_cast<int>(start); n >= 0 && !nodeDone[static_cast<size_t>(n)];
             n = nodeParent[static_cast<size_t>(n)]) {
            chain.push_back(static_cast<size_t>(n));
            if (chain.size() > nodeCount) {
                break; // malformed cycle
            }
        }
        for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
            const int parent = nodeParent[*it];
            const Mat4 base = parent >= 0 ? nodeGlobal[static_cast<size_t>(parent)] : Mat4{1.0f};
            nodeGlobal[*it] = base * poseMatrix(nodeRestPose(asset.nodes[*it]));
            nodeDone[*it] = 1;
        }
        return nodeGlobal[start];
    };

    std::unordered_map<size_t, int> nodeToJoint;
    for (size_t j = 0; j < skin.joints.size(); ++j) {
        nodeToJoint[skin.joints[j]] = static_cast<int>(j);
    }
    const auto nearestJointAbove = [&](size_t node) {
        for (int n = nodeParent[node]; n >= 0; n = nodeParent[static_cast<size_t>(n)]) {
            if (const auto it = nodeToJoint.find(static_cast<size_t>(n)); it != nodeToJoint.end()) {
                return it->second;
            }
        }
        return -1;
    };

    Skeleton& skeleton = scene.skeleton;
    skeleton.joints.resize(skin.joints.size());
    for (size_t j = 0; j < skin.joints.size(); ++j) {
        const size_t node = skin.joints[j];
        SkeletonJoint& joint = skeleton.joints[j];
        joint.name = asset.nodes[node].name.empty() ? ("joint_" + std::to_string(j)) : std::string(asset.nodes[node].name);
        joint.rest = nodeRestPose(asset.nodes[node]);
        joint.parent = nearestJointAbove(node);
        if (joint.parent < 0 && nodeParent[node] >= 0) {
            skeleton.rootTransform = globalOf(static_cast<size_t>(nodeParent[node]));
        }
    }
    if (skin.inverseBindMatrices.has_value()) {
        fastgltf::iterateAccessorWithIndex<fastgltf::math::fmat4x4>(
            asset, asset.accessors[*skin.inverseBindMatrices], [&](const fastgltf::math::fmat4x4& m, std::size_t idx) {
                if (idx < skeleton.joints.size()) {
                    skeleton.joints[idx].inverseBind = toMat4(m);
                }
            });
    }
    skeleton.finalize();

    for (size_t ai = 0; ai < asset.animations.size(); ++ai) {
        const fastgltf::Animation& anim = asset.animations[ai];
        AnimationClip clip;
        clip.name = anim.name.empty() ? ("anim_" + std::to_string(ai)) : std::string(anim.name);
        for (const fastgltf::AnimationChannel& ch : anim.channels) {
            if (!ch.nodeIndex.has_value() || ch.samplerIndex >= anim.samplers.size()) {
                continue;
            }
            const auto jointIt = nodeToJoint.find(*ch.nodeIndex);
            if (jointIt == nodeToJoint.end()) {
                continue;
            }
            AnimationChannel out;
            out.jointIndex = jointIt->second;
            if (ch.path == fastgltf::AnimationPath::Translation) {
                out.path = AnimationChannel::Path::Translation;
            } else if (ch.path == fastgltf::AnimationPath::Rotation) {
                out.path = AnimationChannel::Path::Rotation;
            } else if (ch.path == fastgltf::AnimationPath::Scale) {
                out.path = AnimationChannel::Path::Scale;
            } else {
                continue; // morph weights are not supported
            }
            const fastgltf::AnimationSampler& sampler = anim.samplers[ch.samplerIndex];
            out.interpolation = sampler.interpolation == fastgltf::AnimationInterpolation::Step
                                    ? AnimationChannel::Interpolation::Step
                                : sampler.interpolation == fastgltf::AnimationInterpolation::CubicSpline
                                    ? AnimationChannel::Interpolation::CubicSpline
                                    : AnimationChannel::Interpolation::Linear;
            fastgltf::iterateAccessor<float>(asset, asset.accessors[sampler.inputAccessor],
                                             [&](float t) { out.times.push_back(t); });
            const fastgltf::Accessor& outAcc = asset.accessors[sampler.outputAccessor];
            if (out.path == AnimationChannel::Path::Rotation) {
                fastgltf::iterateAccessor<fastgltf::math::fvec4>(asset, outAcc, [&](const fastgltf::math::fvec4& v) {
                    out.values.insert(out.values.end(), {v.x(), v.y(), v.z(), v.w()});
                });
            } else {
                fastgltf::iterateAccessor<fastgltf::math::fvec3>(asset, outAcc, [&](const fastgltf::math::fvec3& v) {
                    out.values.insert(out.values.end(), {v.x(), v.y(), v.z()});
                });
            }
            if (!out.times.empty()) {
                clip.duration = std::max(clip.duration, out.times.back());
            }
            clip.channels.push_back(std::move(out));
        }
        scene.animations.push_back(std::move(clip));
    }

    for (size_t ni = 0; ni < nodeCount; ++ni) {
        const fastgltf::Node& node = asset.nodes[ni];
        if (!node.meshIndex.has_value() || *node.meshIndex >= asset.meshes.size()) {
            continue;
        }
        const std::string nodeName = node.name.empty() ? ("node_" + std::to_string(ni)) : std::string(node.name);
        if (nodeName.rfind("COL_", 0) == 0) {
            continue;
        }
        const fastgltf::Mesh& mesh = asset.meshes[*node.meshIndex];
        const int attachJoint = nearestJointAbove(ni);
        for (const fastgltf::Primitive& prim : mesh.primitives) {
            GltfMeshData out;
            out.name = nodeName;
            out.lod = parseLodSuffix(nodeName);
            if (!readPrimitive(asset, prim, out)) {
                continue;
            }
            const bool skinned = node.skinIndex.has_value() && *node.skinIndex == 0 &&
                                 readSkinAttributes(asset, prim, skeleton.joints.size(), out);
            if (!skinned) {
                // Rigid part under a joint: bake it so palette[j] = global(j) * invBind(j) carries it:
                // v' = inverse(invBind(j)) * relative(joint -> node) * v.
                Mat4 bake = globalOf(ni);
                if (attachJoint >= 0) {
                    const Mat4 jointGlobal = globalOf(skin.joints[static_cast<size_t>(attachJoint)]);
                    bake = glm::inverse(skeleton.joints[static_cast<size_t>(attachJoint)].inverseBind) *
                           glm::inverse(jointGlobal) * globalOf(ni);
                }
                const Mat3 normalBake = glm::transpose(glm::inverse(Mat3{bake}));
                for (Vertex& v : out.vertices) {
                    v.position = Vec3{bake * Vec4{v.position, 1.0f}};
                    v.normal = glm::normalize(normalBake * v.normal);
                    const Vec3 t = Mat3{bake} * Vec3{v.tangent};
                    const float tl = glm::length(t);
                    v.tangent = Vec4{tl > 1.0e-6f ? t / tl : Vec3{1.0f, 0.0f, 0.0f}, v.tangent.w};
                }
                if (attachJoint >= 0) {
                    VertexSkin rigid{};
                    rigid.joints[0] = static_cast<uint16_t>(attachJoint);
                    out.skin.assign(out.vertices.size(), rigid);
                }
            }
            scene.meshes.push_back(std::move(out));
        }
    }
}

} // namespace

std::optional<GltfSceneData> loadGltf(const std::filesystem::path& path) {
    if (!std::filesystem::exists(path)) {
        NU_LOG_ERROR("glTF not found: {}", path.string());
        return std::nullopt;
    }

    auto dataResult = fastgltf::GltfDataBuffer::FromPath(path);
    if (!dataResult) {
        NU_LOG_ERROR("Failed to read glTF buffer: {}", path.string());
        return std::nullopt;
    }
    fastgltf::Parser parser(fastgltf::Extensions::KHR_materials_emissive_strength | fastgltf::Extensions::KHR_mesh_quantization);
    constexpr auto gltfOptions = fastgltf::Options::LoadExternalBuffers | fastgltf::Options::LoadExternalImages |
                                 fastgltf::Options::GenerateMeshIndices | fastgltf::Options::DecomposeNodeMatrices;

    auto assetExpected = parser.loadGltf(dataResult.get(), path.parent_path(), gltfOptions);
    if (!assetExpected) {
        NU_LOG_ERROR("fastgltf parse failed for {}", path.string());
        return std::nullopt;
    }

    fastgltf::Asset& asset = assetExpected.get();
    GltfSceneData scene;

    scene.textures.resize(asset.images.size());
    for (size_t i = 0; i < asset.images.size(); ++i) {
        GltfTextureData tex;
        if (!loadImagePixels(asset, i, tex)) {
            tex.width = 1;
            tex.height = 1;
            tex.channels = 4;
            tex.pixels = {255, 0, 255, 255};
            NU_LOG_WARN("Failed to decode image {} — using placeholder", i);
        }
        scene.textures[i] = std::move(tex);
    }

    for (size_t mi = 0; mi < asset.materials.size(); ++mi) {
        const fastgltf::Material& mat = asset.materials[mi];
        GltfMaterialData out;
        out.name = mat.name.empty() ? ("mat_" + std::to_string(mi)) : std::string(mat.name);
        const auto& base = mat.pbrData.baseColorFactor;
        out.gpu.baseColor = {base[0], base[1], base[2], base[3]};
        out.gpu.metallic = mat.pbrData.metallicFactor;
        out.gpu.roughness = mat.pbrData.roughnessFactor;
        out.gpu.emissive = {mat.emissiveFactor[0], mat.emissiveFactor[1], mat.emissiveFactor[2], 1.0f};

        if (mat.pbrData.baseColorTexture.has_value()) {
            out.baseColorTexture = imageIndexFromTexture(asset, mat.pbrData.baseColorTexture->textureIndex);
        }
        if (mat.normalTexture.has_value()) {
            out.normalTexture = imageIndexFromTexture(asset, mat.normalTexture->textureIndex);
        }
        if (mat.pbrData.metallicRoughnessTexture.has_value()) {
            out.ormTexture = imageIndexFromTexture(asset, mat.pbrData.metallicRoughnessTexture->textureIndex);
        }
        if (mat.emissiveTexture.has_value()) {
            out.emissiveTexture = imageIndexFromTexture(asset, mat.emissiveTexture->textureIndex);
        }

        if (out.emissiveTexture >= 0) {
            // mesh.slang adds the emissive texture and the push-constant emissive; with a texture the
            // glTF factor is a multiplier (usually 1), so drop it rather than glow the whole mesh,
            // and carry its brightness (with KHR_materials_emissive_strength) as the map scale.
            out.gpu.emissive = {0.0f, 0.0f, 0.0f, 0.0f};
            out.gpu.emissiveMapScale =
                std::max({mat.emissiveFactor[0], mat.emissiveFactor[1], mat.emissiveFactor[2]}) * mat.emissiveStrength;
        }
        out.gpu.mapFlags = (out.baseColorTexture >= 0 ? kMapBaseColor : 0.0f) +
                           (out.normalTexture >= 0 ? kMapNormal : 0.0f);
        if (out.ormTexture >= 0) {
            scene.textures[static_cast<size_t>(out.ormTexture)].srgb = false;
        }
        if (out.normalTexture >= 0) {
            scene.textures[static_cast<size_t>(out.normalTexture)].srgb = false;
        }
        scene.materials.push_back(std::move(out));
    }

    if (!asset.skins.empty()) {
        loadSkinnedContent(asset, scene);
    } else {
        for (size_t meshIndex = 0; meshIndex < asset.meshes.size(); ++meshIndex) {
            const fastgltf::Mesh& mesh = asset.meshes[meshIndex];
            const std::string meshName =
                mesh.name.empty() ? ("mesh_" + std::to_string(meshIndex)) : std::string(mesh.name);
            for (const fastgltf::Primitive& prim : mesh.primitives) {
                GltfMeshData out;
                out.name = meshName;
                out.lod = parseLodSuffix(meshName);
                if (readPrimitive(asset, prim, out)) {
                    scene.meshes.push_back(std::move(out));
                }
            }
        }
    }

    for (size_t ni = 0; ni < asset.nodes.size(); ++ni) {
        const fastgltf::Node& node = asset.nodes[ni];
        const std::string nodeName = node.name.empty() ? ("node_" + std::to_string(ni)) : std::string(node.name);

        Vec3 translation{0.0f};
        Vec3 scale{1.0f};
        if (auto* trs = std::get_if<fastgltf::TRS>(&node.transform)) {
            translation = {trs->translation.x(), trs->translation.y(), trs->translation.z()};
            scale = {trs->scale.x(), trs->scale.y(), trs->scale.z()};
        }

        if (nodeName.rfind("COL_", 0) == 0) {
            GltfCollisionNode col;
            col.name = nodeName;
            col.translation = translation;
            if (nodeName.find("capsule") != std::string::npos) {
                col.type = GltfCollisionType::Capsule;
                col.radius = std::max(std::abs(scale.x), std::abs(scale.z)) * 0.5f;
                col.halfHeight = std::max(std::abs(scale.y) * 0.5f - col.radius, 0.01f);
            } else if (nodeName.find("mesh") != std::string::npos) {
                col.type = GltfCollisionType::Mesh;
            } else {
                col.type = GltfCollisionType::Box;
                col.halfExtents = {std::abs(scale.x) * 0.5f, std::abs(scale.y) * 0.5f, std::abs(scale.z) * 0.5f};
                if (col.halfExtents.x < 1e-4f && col.halfExtents.y < 1e-4f && col.halfExtents.z < 1e-4f) {
                    col.halfExtents = {0.5f, 0.5f, 0.5f};
                }
            }
            // Empty COL_box nodes often use identity scale; prefer half-extent from translation-sized default
            if (col.type == GltfCollisionType::Box && scale.x == 1.0f && scale.y == 1.0f && scale.z == 1.0f) {
                col.halfExtents = {0.5f, 0.5f, 0.5f};
            }
            scene.collisions.push_back(col);
        }

        if (nodeName.rfind("SPAWN_", 0) == 0) {
            GltfPrefabNode prefab;
            prefab.name = nodeName;
            prefab.nuAsset = nodeName.substr(6);
            prefab.translation = translation;
            prefab.scale = scale;
            scene.prefabs.push_back(prefab);
        }
    }

    NU_LOG_INFO("Loaded glTF {} ({} prims, {} mats, {} tex, {} col, {} joints, {} clips)", path.string(),
                scene.meshes.size(), scene.materials.size(), scene.textures.size(), scene.collisions.size(),
                scene.skeleton.joints.size(), scene.animations.size());
    return scene;
}

} // namespace nu
