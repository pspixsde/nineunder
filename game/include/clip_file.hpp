#pragma once

#include "nu/assets/skinning.hpp"

#include <filesystem>
#include <string_view>
#include <vector>

namespace nine {

/// The clips of `<model>_<file>.glb`, which holds clips on the bare skeleton of `<model>.glb`: a new clip then does
/// not cost another copy of the model in git. Joints are matched by name. Empty (with a warning) without the file.
[[nodiscard]] std::vector<nu::AnimationClip> loadClipFile(const std::filesystem::path& model, std::string_view file,
                                                          const nu::Skeleton& skeleton);

} // namespace nine
