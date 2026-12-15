#include "nu/platform/filesystem.hpp"

#include "nu/core/log.hpp"

#include <SDL3/SDL.h>

#include <fstream>

namespace nu {

std::optional<std::vector<uint8_t>> readBinaryFile(const fs::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        NU_LOG_ERROR("Failed to open file: {}", path.string());
        return std::nullopt;
    }
    const auto size = file.tellg();
    if (size < 0) {
        return std::nullopt;
    }
    std::vector<uint8_t> buffer(static_cast<size_t>(size));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(buffer.data()), size);
    return buffer;
}

std::optional<std::string> readTextFile(const fs::path& path) {
    auto bytes = readBinaryFile(path);
    if (!bytes) {
        return std::nullopt;
    }
    return std::string(bytes->begin(), bytes->end());
}

bool writeBinaryFile(const fs::path& path, const void* data, size_t size) {
    std::ofstream file(path, std::ios::binary);
    if (!file) {
        NU_LOG_ERROR("Failed to write file: {}", path.string());
        return false;
    }
    file.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
    return static_cast<bool>(file);
}

uint64_t fileWriteTimeNanos(const fs::path& path) {
    std::error_code ec;
    const auto ftime = fs::last_write_time(path, ec);
    if (ec) {
        return 0;
    }
    const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(ftime.time_since_epoch());
    return static_cast<uint64_t>(ns.count());
}

} // namespace nu

namespace nu {

fs::path userDataDir(const char* org, const char* app) {
    fs::path dir;
    if (char* pref = SDL_GetPrefPath(org, app)) {
        const std::string_view utf8{pref};
        dir = fs::path(std::u8string(utf8.begin(), utf8.end()));
        SDL_free(pref);
    } else {
        NU_LOG_WARN("SDL_GetPrefPath failed ({}); using the working directory", SDL_GetError());
        dir = fs::current_path();
    }
    std::error_code ec;
    fs::create_directories(dir, ec);
    return dir;
}

namespace {

std::string_view trim(std::string_view s) {
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) {
        return {};
    }
    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

} // namespace

KeyValues parseKeyValues(std::string_view text) {
    KeyValues out;
    while (!text.empty()) {
        const auto eol = text.find('\n');
        std::string_view line = trim(text.substr(0, eol));
        text = eol == std::string_view::npos ? std::string_view{} : text.substr(eol + 1);
        if (line.empty() || line.front() == '#' || line.front() == ';') {
            continue;
        }
        const auto eq = line.find('=');
        if (eq == std::string_view::npos) {
            continue;
        }
        const std::string_view key = trim(line.substr(0, eq));
        if (!key.empty()) {
            out.emplace_back(std::string(key), std::string(trim(line.substr(eq + 1))));
        }
    }
    return out;
}

std::string formatKeyValues(const KeyValues& values) {
    std::string out;
    for (const auto& [key, value] : values) {
        out += key;
        out += " = ";
        out += value;
        out += '\n';
    }
    return out;
}

std::optional<std::string> findValue(const KeyValues& values, std::string_view key) {
    for (auto it = values.rbegin(); it != values.rend(); ++it) {
        if (it->first == key) {
            return it->second;
        }
    }
    return std::nullopt;
}

} // namespace nu
