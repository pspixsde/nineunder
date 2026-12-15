#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nu {

namespace fs = std::filesystem;

[[nodiscard]] std::optional<std::vector<uint8_t>> readBinaryFile(const fs::path& path);
[[nodiscard]] std::optional<std::string> readTextFile(const fs::path& path);
[[nodiscard]] bool writeBinaryFile(const fs::path& path, const void* data, size_t size);

[[nodiscard]] uint64_t fileWriteTimeNanos(const fs::path& path);

/// Per-user writable folder for settings and saves (%APPDATA%/<org>/<app>/ on Windows), created
/// if missing. Falls back to the working directory if the OS gives none.
[[nodiscard]] fs::path userDataDir(const char* org, const char* app);

/// `key = value` lines, in file order. Blank lines and lines starting with '#' or ';' are
/// skipped; keys and values are trimmed. A later duplicate key wins on lookup.
using KeyValues = std::vector<std::pair<std::string, std::string>>;
[[nodiscard]] KeyValues parseKeyValues(std::string_view text);
[[nodiscard]] std::string formatKeyValues(const KeyValues& values);
/// Value of the last `key` in `values`, if present.
[[nodiscard]] std::optional<std::string> findValue(const KeyValues& values, std::string_view key);

} // namespace nu
