#include "nu/audio/audio_engine.hpp"

#include "nu/core/log.hpp"

#if defined(_MSC_VER)
// Optimizer warnings (C4701/C4703) inside stb_vorbis are reported after the push/pop region ends.
#pragma warning(disable : 4701 4703)
#pragma warning(push, 0)
#endif
// stb_vorbis (from the vcpkg stb port) enables OGG Vorbis decoding in miniaudio.
#define STB_VORBIS_HEADER_ONLY
#include <stb_vorbis.c>
#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>
#undef STB_VORBIS_HEADER_ONLY
#include <stb_vorbis.c>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#include <algorithm>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace nu {
namespace {

constexpr int kBusCount = static_cast<int>(AudioBus::Count);
constexpr size_t kMaxOneShots = 96; // drop new one-shots beyond this instead of clipping the mix

std::string cacheKey(const std::filesystem::path& path) {
    return path.lexically_normal().generic_string();
}

ma_result initFromFile(ma_engine* engine, const std::filesystem::path& path, ma_uint32 flags, ma_sound_group* group,
                       ma_sound* out) {
#if defined(_WIN32)
    return ma_sound_init_from_file_w(engine, path.c_str(), flags, group, nullptr, out);
#else
    return ma_sound_init_from_file(engine, path.c_str(), flags, group, nullptr, out);
#endif
}

void applySpatial(ma_sound* sound, const SoundParams& params) {
    if (!params.spatial) {
        return;
    }
    ma_sound_set_position(sound, params.position.x, params.position.y, params.position.z);
    ma_sound_set_attenuation_model(sound, ma_attenuation_model_linear);
    ma_sound_set_min_distance(sound, std::max(0.01f, params.minDistance));
    ma_sound_set_max_distance(sound, std::max(params.minDistance + 0.01f, params.maxDistance));
    ma_sound_set_doppler_factor(sound, 0.0f);
}

} // namespace

struct AudioEngine::Impl {
    ma_engine engine{};
    bool started = false;
    ma_sound_group buses[kBusCount]{};
    bool busReady[kBusCount]{};
    std::unordered_map<std::string, std::unique_ptr<ma_sound>> cache; // decoded prototypes (never started)
    std::unordered_set<std::string> failed;                           // warned once
    std::vector<ma_sound*> oneShots;
    std::unordered_map<SoundHandle, ma_sound*> loops;
    std::vector<ma_sound*> fadingLoops;
    SoundHandle nextHandle = 1;

    ma_sound_group* bus(AudioBus b) {
        const int i = static_cast<int>(b);
        return i >= 0 && i < kBusCount && busReady[i] ? &buses[i] : nullptr;
    }

    static void release(ma_sound* sound) {
        if (sound != nullptr) {
            ma_sound_uninit(sound);
            delete sound;
        }
    }

    ma_sound* prototype(const std::filesystem::path& path) {
        const std::string key = cacheKey(path);
        if (const auto it = cache.find(key); it != cache.end()) {
            return it->second.get();
        }
        if (failed.contains(key)) {
            return nullptr;
        }
        if (!std::filesystem::exists(path)) {
            NU_LOG_WARN("Audio file missing: {}", path.string());
            failed.insert(key);
            return nullptr;
        }
        auto sound = std::make_unique<ma_sound>();
        const ma_result result = initFromFile(&engine, path, MA_SOUND_FLAG_DECODE, nullptr, sound.get());
        if (result != MA_SUCCESS) {
            NU_LOG_ERROR("Failed to decode sound {}: {}", path.string(), static_cast<int>(result));
            failed.insert(key);
            return nullptr;
        }
        ma_sound* raw = sound.get();
        cache.emplace(key, std::move(sound));
        return raw;
    }
};

AudioEngine::AudioEngine() = default;

AudioEngine::~AudioEngine() {
    shutdown();
}

void AudioEngine::init() {
    impl_ = new Impl();
    if (ma_engine_init(nullptr, &impl_->engine) != MA_SUCCESS) {
        NU_LOG_ERROR("miniaudio engine init failed");
        delete impl_;
        impl_ = nullptr;
        return;
    }
    impl_->started = true;
    for (int i = 0; i < kBusCount; ++i) {
        impl_->busReady[i] = ma_sound_group_init(&impl_->engine, 0, nullptr, &impl_->buses[i]) == MA_SUCCESS;
        if (impl_->busReady[i]) {
            ma_sound_group_set_volume(&impl_->buses[i], busVolumes_[i]);
        }
    }
    ma_engine_set_volume(&impl_->engine, masterVolume_);
    ready_ = true;
    NU_LOG_INFO("Audio engine ready");
}

void AudioEngine::shutdown() {
    if (impl_) {
        for (ma_sound* sound : impl_->oneShots) {
            Impl::release(sound);
        }
        impl_->oneShots.clear();
        for (auto& [handle, sound] : impl_->loops) {
            Impl::release(sound);
        }
        impl_->loops.clear();
        for (ma_sound* sound : impl_->fadingLoops) {
            Impl::release(sound);
        }
        impl_->fadingLoops.clear();
        for (auto& [key, sound] : impl_->cache) {
            ma_sound_uninit(sound.get());
        }
        impl_->cache.clear();
        for (int i = 0; i < kBusCount; ++i) {
            if (impl_->busReady[i]) {
                ma_sound_group_uninit(&impl_->buses[i]);
            }
        }
        if (impl_->started) {
            ma_engine_uninit(&impl_->engine);
        }
        delete impl_;
        impl_ = nullptr;
    }
    ready_ = false;
}

void AudioEngine::update() {
    if (!impl_) {
        return;
    }
    const auto sweep = [](std::vector<ma_sound*>& list) {
        for (size_t i = 0; i < list.size();) {
            ma_sound* sound = list[i];
            if (sound == nullptr || !ma_sound_is_playing(sound)) {
                Impl::release(sound);
                list[i] = list.back();
                list.pop_back();
                continue;
            }
            ++i;
        }
    };
    sweep(impl_->oneShots);
    sweep(impl_->fadingLoops);
}

bool AudioEngine::preload(const std::filesystem::path& path) {
    return ready_ && impl_ && impl_->prototype(path) != nullptr;
}

void AudioEngine::playSound(const std::filesystem::path& path, float pitch) {
    SoundParams params;
    params.pitch = pitch;
    playSound(path, params);
}

void AudioEngine::playSound(const std::filesystem::path& path, const SoundParams& params) {
    if (!ready_ || !impl_) {
        return;
    }
    update();
    if (impl_->oneShots.size() >= kMaxOneShots) {
        return;
    }
    ma_sound* proto = impl_->prototype(path);
    if (proto == nullptr) {
        return;
    }

    auto* sound = new ma_sound();
    const ma_uint32 flags = params.spatial ? 0u : static_cast<ma_uint32>(MA_SOUND_FLAG_NO_SPATIALIZATION);
    if (ma_sound_init_copy(&impl_->engine, proto, flags, impl_->bus(params.bus), sound) != MA_SUCCESS) {
        NU_LOG_ERROR("Failed to instance sound {}", path.string());
        delete sound;
        return;
    }
    ma_sound_set_pitch(sound, params.pitch > 0.01f ? params.pitch : 1.0f);
    ma_sound_set_volume(sound, std::max(0.0f, params.volume));
    applySpatial(sound, params);
    if (ma_sound_start(sound) != MA_SUCCESS) {
        NU_LOG_ERROR("Failed to start sound {}", path.string());
        Impl::release(sound);
        return;
    }
    impl_->oneShots.push_back(sound);
}

SoundHandle AudioEngine::playLoop(const std::filesystem::path& path, const SoundParams& params, float fadeInSeconds) {
    if (!ready_ || !impl_) {
        return 0;
    }
    const std::string key = cacheKey(path);
    if (impl_->failed.contains(key)) {
        return 0;
    }
    if (!std::filesystem::exists(path)) {
        NU_LOG_WARN("Audio file missing: {}", path.string());
        impl_->failed.insert(key);
        return 0;
    }
    const ma_uint32 flags = params.spatial ? 0u : static_cast<ma_uint32>(MA_SOUND_FLAG_NO_SPATIALIZATION);
    auto* sound = new ma_sound();
    const auto preloaded = impl_->cache.find(key);
    const ma_result opened =
        preloaded != impl_->cache.end()
            ? ma_sound_init_copy(&impl_->engine, preloaded->second.get(), flags, impl_->bus(params.bus), sound)
            : initFromFile(&impl_->engine, path, flags | MA_SOUND_FLAG_STREAM, impl_->bus(params.bus), sound);
    if (opened != MA_SUCCESS) {
        NU_LOG_ERROR("Failed to open loop {}", path.string());
        impl_->failed.insert(key);
        delete sound;
        return 0;
    }
    ma_sound_set_looping(sound, MA_TRUE);
    ma_sound_set_pitch(sound, params.pitch > 0.01f ? params.pitch : 1.0f);
    ma_sound_set_volume(sound, std::max(0.0f, params.volume));
    applySpatial(sound, params);
    if (params.startAtSeconds > 0.0f) {
        ma_uint32 sampleRate = 0;
        ma_uint64 length = 0;
        if (ma_sound_get_data_format(sound, nullptr, nullptr, &sampleRate, nullptr, 0) == MA_SUCCESS &&
            ma_sound_get_length_in_pcm_frames(sound, &length) == MA_SUCCESS && length > 0 && sampleRate > 0) {
            const auto frame = static_cast<ma_uint64>(static_cast<double>(params.startAtSeconds) * sampleRate);
            ma_sound_seek_to_pcm_frame(sound, frame % length);
        }
    }
    if (fadeInSeconds > 0.0f) {
        ma_sound_set_fade_in_milliseconds(sound, 0.0f, 1.0f, static_cast<ma_uint64>(fadeInSeconds * 1000.0f));
    }
    if (ma_sound_start(sound) != MA_SUCCESS) {
        NU_LOG_ERROR("Failed to start loop {}", path.string());
        Impl::release(sound);
        return 0;
    }
    const SoundHandle handle = impl_->nextHandle++;
    if (impl_->nextHandle == 0) {
        impl_->nextHandle = 1;
    }
    impl_->loops.emplace(handle, sound);
    return handle;
}

void AudioEngine::stopLoop(SoundHandle& handle, float fadeOutSeconds) {
    if (handle == 0 || !impl_) {
        handle = 0;
        return;
    }
    const auto it = impl_->loops.find(handle);
    handle = 0;
    if (it == impl_->loops.end()) {
        return;
    }
    ma_sound* sound = it->second;
    impl_->loops.erase(it);
    if (fadeOutSeconds > 0.0f) {
        ma_sound_stop_with_fade_in_milliseconds(sound, static_cast<ma_uint64>(fadeOutSeconds * 1000.0f));
        impl_->fadingLoops.push_back(sound); // released by update() once silent
    } else {
        Impl::release(sound);
    }
}

void AudioEngine::stopAllLoops(float fadeOutSeconds) {
    if (!impl_) {
        return;
    }
    std::vector<SoundHandle> handles;
    handles.reserve(impl_->loops.size());
    for (const auto& [handle, sound] : impl_->loops) {
        handles.push_back(handle);
    }
    for (SoundHandle h : handles) {
        stopLoop(h, fadeOutSeconds);
    }
}

void AudioEngine::setLoopVolume(SoundHandle handle, float volume) {
    if (!impl_) {
        return;
    }
    if (const auto it = impl_->loops.find(handle); it != impl_->loops.end()) {
        ma_sound_set_volume(it->second, std::max(0.0f, volume));
    }
}

void AudioEngine::setLoopPosition(SoundHandle handle, const Vec3& position) {
    if (!impl_) {
        return;
    }
    if (const auto it = impl_->loops.find(handle); it != impl_->loops.end()) {
        ma_sound_set_position(it->second, position.x, position.y, position.z);
    }
}

void AudioEngine::setListener(const Vec3& position, const Vec3& forward, const Vec3& up) {
    if (!ready_ || !impl_) {
        return;
    }
    ma_engine_listener_set_position(&impl_->engine, 0, position.x, position.y, position.z);
    ma_engine_listener_set_direction(&impl_->engine, 0, forward.x, forward.y, forward.z);
    ma_engine_listener_set_world_up(&impl_->engine, 0, up.x, up.y, up.z);
}

void AudioEngine::setMasterVolume(float volume) {
    masterVolume_ = std::clamp(volume, 0.0f, 1.0f);
    if (ready_ && impl_) {
        ma_engine_set_volume(&impl_->engine, masterVolume_);
    }
}

void AudioEngine::setBusVolume(AudioBus bus, float volume) {
    const int i = static_cast<int>(bus);
    if (i < 0 || i >= kBusCount) {
        return;
    }
    busVolumes_[i] = std::clamp(volume, 0.0f, 1.0f);
    if (impl_ && impl_->busReady[i]) {
        ma_sound_group_set_volume(&impl_->buses[i], busVolumes_[i]);
    }
}

float AudioEngine::busVolume(AudioBus bus) const {
    const int i = static_cast<int>(bus);
    return i >= 0 && i < kBusCount ? busVolumes_[i] : 0.0f;
}

} // namespace nu
