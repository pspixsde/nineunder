#pragma once

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>

namespace nu {

inline constexpr JPH::ObjectLayer kSolidLayer = 0;     ///< Also the characters' layer.
inline constexpr JPH::ObjectLayer kQueryLayer = 1;     ///< Found by raycasts, and debris lands on it.
inline constexpr JPH::ObjectLayer kDebrisLayer = 2;    ///< Loose pieces: they hit the world and each other.
inline constexpr JPH::ObjectLayer kCharacterLayer = 3; ///< What a character asks as: solid bodies only.

} // namespace nu
