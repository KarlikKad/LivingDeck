#pragma once

#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <string>

namespace json_recovery {

inline bool sameContents(const std::filesystem::path& first,
                         const std::filesystem::path& second) {
    std::ifstream a(first, std::ios::binary);
    std::ifstream b(second, std::ios::binary);
    if (!a || !b) return false;
    const std::string firstContents(std::istreambuf_iterator<char>(a), {});
    const std::string secondContents(std::istreambuf_iterator<char>(b), {});
    return firstContents == secondContents;
}

// Keep the original untouched and create a unique sibling copy for repair.
inline std::filesystem::path backupInvalidFile(const std::filesystem::path& path,
                                               std::string& error) {
    namespace fs = std::filesystem;
    const auto now = std::chrono::system_clock::now();
    const auto seconds = std::chrono::system_clock::to_time_t(now);
    const auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()).count() % 1000;
    std::tm local{};
    localtime_r(&seconds, &local);

    std::ostringstream stamp;
    stamp << std::put_time(&local, "%Y%m%d-%H%M%S") << '-'
          << std::setw(3) << std::setfill('0') << millis;
    const std::string base = path.filename().string() + ".invalid-" + stamp.str();

    // Avoid accumulating identical backups every time the same broken file is opened.
    std::error_code scanError;
    for (const auto& entry : fs::directory_iterator(path.parent_path(), scanError)) {
        const std::string name = entry.path().filename().string();
        if (name.find(path.filename().string() + ".invalid-") == 0 &&
            sameContents(path, entry.path())) return entry.path();
    }

    for (unsigned int attempt = 0; attempt < 1000; ++attempt) {
        fs::path backup = path.parent_path() / (base + (attempt ? "-" + std::to_string(attempt) : ""));
        std::error_code ec;
        if (fs::copy_file(path, backup, fs::copy_options::none, ec)) return backup;
        if (ec != std::errc::file_exists) {
            error = "could not back up invalid file: " + ec.message();
            return {};
        }
    }

    error = "could not create a unique backup filename";
    return {};
}

}  // namespace json_recovery
