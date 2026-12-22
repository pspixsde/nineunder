#pragma once

#include "nu/math/math.hpp"

#include <cstdint>
#include <filesystem>
#include <string>

namespace nu {

/// Mix buses; each has its own volume under the master volume.
enum class AudioBus : std::uint8_t {
    Sfx,
    Ambience,
    Music,
    Ui,
    Count
};

struct SoundParams {
    float volume = 1.0f;
    float pitch = 1.0f; ///< 1.0 = normal (e.g. 0.9–1.1 for variety)
    AudioBus bus = AudioBus::Sfx;
    bool spatial = false;  ///< false: plays "in the head" (player / UI sounds)
    Vec3 position{0.0f};   ///< world position when spatial
    float minDistance = 4.0f;  ///< full volume inside this distance
    float maxDistance = 40.0f; ///< silent beyond this distance (linear falloff)
    float startAtSeconds = 0.0f; ///< loops only: start this far in (wraps around the length)
};

/// 0 is never a valid handle.
using SoundHandle = std::uint32_t;

/// miniaudio wrapper: cached one-shots, positional sound, looping handles and mix buses.
/// Supports WAV, FLAC, MP3 and OGG Vorbis.
class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();
    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    void init();
    void shutdown();

    /// Decode a file once and keep it in memory so later plays start instantly.
    /// Returns false (and warns once) if the file is missing or cannot be decoded.
    bool preload(const std::filesystem::path& path);

    /// One-shot from disk (decoded and cached on first use).
    void playSound(const std::filesystem::path& path, float pitch = 1.0f);
    void playSound(const std::filesystem::path& path, const SoundParams& params);

    /// Looping sound; returns 0 on failure. Fades in over `fadeInSeconds`. Streamed from disk, unless the file
    /// was preloaded: opening a stream takes 4-16 ms, so preload what starts in the middle of play.
    SoundHandle playLoop(const std::filesystem::path& path, const SoundParams& params, float fadeInSeconds = 0.0f);
    /// Fades out and releases the loop; `handle` is reset to 0. Safe on 0.
    void stopLoop(SoundHandle& handle, float fadeOutSeconds = 0.0f);
    void setLoopVolume(SoundHandle handle, float volume);
    void setLoopPosition(SoundHandle handle, const Vec3& position);
    void stopAllLoops(float fadeOutSeconds = 0.0f);

    /// Listener used for spatial sounds (usually the camera).
    void setListener(const Vec3& position, const Vec3& forward, const Vec3& up = Vec3{0.0f, 1.0f, 0.0f});

    /// Release finished one-shots and faded loops (call once per frame).
    void update();

    void setMasterVolume(float volume);
    [[nodiscard]] float masterVolume() const { return masterVolume_; }
    void setBusVolume(AudioBus bus, float volume);
    [[nodiscard]] float busVolume(AudioBus bus) const;

    [[nodiscard]] bool ready() const { return ready_; }

private:
    struct Impl;
    Impl* impl_ = nullptr;
    bool ready_ = false;
    float masterVolume_ = 1.0f;
    float busVolumes_[static_cast<int>(AudioBus::Count)]{1.0f, 1.0f, 1.0f, 1.0f};
};

} // namespace nu
