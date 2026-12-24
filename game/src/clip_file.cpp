#include "clip_file.hpp"

#include "nu/assets/gltf_loader.hpp"
#include "nu/core/log.hpp"

#include <string>
#include <utility>

namespace nine {

std::vector<nu::AnimationClip> loadClipFile(const std::filesystem::path& model, std::string_view file,
                                            const nu::Skeleton& skeleton) {
    const std::filesystem::path from = model.parent_path() / (model.stem().string() + "_" + std::string{file} + ".glb");
    auto scene = std::filesystem::exists(from) ? nu::loadGltf(from) : std::nullopt;
    if (!scene || scene->animations.empty()) {
        NU_LOG_WARN("No clips in {}; what they show is left out", from.string());
        return {};
    }
    for (nu::AnimationClip& clip : scene->animations) {
        for (nu::AnimationChannel& channel : clip.channels) {
            channel.jointIndex = skeleton.find(scene->skeleton.joints[static_cast<size_t>(channel.jointIndex)].name);
        }
        std::erase_if(clip.channels, [](const nu::AnimationChannel& channel) { return channel.jointIndex < 0; });
    }
    return std::move(scene->animations);
}

} // namespace nine
