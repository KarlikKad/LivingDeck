#include "updater.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include <sstream>
#include <vector>

#ifdef _WIN32
#define popen _popen
#define pclose _pclose
#else
#include <sys/wait.h>
#endif

namespace {

bool versionParts(const std::string& version, std::vector<unsigned long>& parts) {
    std::string value = version;
    if (!value.empty() && (value.front() == 'v' || value.front() == 'V'))
        value.erase(value.begin());
    if (value.empty()) return false;

    std::istringstream input(value);
    std::string part;
    while (std::getline(input, part, '.')) {
        if (part.empty()) return false;
        size_t used = 0;
        try {
            const unsigned long number = std::stoul(part, &used);
            if (used != part.size()) return false;
            parts.push_back(number);
        } catch (...) {
            return false;
        }
    }
    return !parts.empty();
}

bool curlSucceeded(int status) {
#ifdef _WIN32
    return status == 0;
#else
    return status != -1 && WIFEXITED(status) && WEXITSTATUS(status) == 0;
#endif
}

std::string shellQuote(const std::string& value) {
#ifdef _WIN32
    std::string quoted = "\"";
    for (char c : value) {
        if (c == '"') quoted += "\\\"";
        else quoted += c;
    }
    return quoted + "\"";
#else
    std::string quoted = "'";
    for (char c : value) {
        if (c == '\'') quoted += "'\\''";
        else quoted += c;
    }
    return quoted + "'";
#endif
}

}  // namespace

bool isNewerVersion(const std::string& candidate, const std::string& current) {
    std::vector<unsigned long> candidateParts, currentParts;
    if (!versionParts(candidate, candidateParts) || !versionParts(current, currentParts))
        return false;
    const size_t count = std::max(candidateParts.size(), currentParts.size());
    candidateParts.resize(count, 0);
    currentParts.resize(count, 0);
    return candidateParts > currentParts;
}

UpdateCheckResult checkForUpdate(const std::string& currentVersion, bool appImageInstall) {
    UpdateCheckResult result;
#ifdef _WIN32
    (void)appImageInstall;
#endif
#ifdef _WIN32
    const char* command =
        "curl.exe --fail --silent --show-error --location --max-time 12 "
        "-H \"Accept: application/vnd.github+json\" -H \"User-Agent: LivingDeck\" "
        "https://api.github.com/repos/KarlikKad/LivingDeck/releases/latest 2>NUL";
#else
    const char* command =
        "curl --fail --silent --show-error --location --max-time 12 "
        "-H 'Accept: application/vnd.github+json' -H 'User-Agent: LivingDeck' "
        "https://api.github.com/repos/KarlikKad/LivingDeck/releases/latest 2>/dev/null";
#endif
    FILE* pipe = popen(command, "r");
    if (!pipe) {
        result.error = "Could not start curl";
        return result;
    }

    std::string response;
    char buffer[4096];
    while (true) {
        const size_t count = std::fread(buffer, 1, sizeof(buffer), pipe);
        if (count == 0) break;
        const size_t maxSize = 1024 * 1024;
        const size_t remaining = maxSize - std::min(response.size(), maxSize);
        response.append(buffer, std::min(count, remaining));
    }
    const int status = pclose(pipe);
    if (!curlSucceeded(status)) {
        result.error = "Could not reach GitHub";
        return result;
    }

    try {
        const auto release = nlohmann::json::parse(response);
        if (!release.contains("tag_name") || !release["tag_name"].is_string()) {
            result.error = "GitHub response did not contain a release version";
            return result;
        }
        result.latestVersion = release["tag_name"].get<std::string>();
        if (release.contains("assets") && release["assets"].is_array()) {
            for (const auto& asset : release["assets"]) {
                if (!asset.is_object() || !asset.contains("name") || !asset["name"].is_string() ||
                    !asset.contains("browser_download_url") || !asset["browser_download_url"].is_string())
                    continue;
                const std::string name = asset["name"].get<std::string>();
#ifdef _WIN32
                const bool matches = name == "LivingDeck-Setup-x64.exe";
#else
                const std::string suffix = "-x86_64.AppImage";
                const bool matches = appImageInstall && name.size() > suffix.size() &&
                    name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0;
#endif
                if (matches) {
                    result.downloadUrl = asset["browser_download_url"].get<std::string>();
                    result.installSupported = true;
                    break;
                }
            }
        }
    } catch (const std::exception&) {
        result.error = "Could not read the GitHub release information";
        return result;
    }

    result.success = true;
    result.updateAvailable = isNewerVersion(result.latestVersion, currentVersion);
    if (!result.updateAvailable) result.latestVersion.clear();
    return result;
}

UpdateDownloadResult downloadUpdate(const std::string& url) {
    UpdateDownloadResult result;
    if (url.rfind("https://github.com/KarlikKad/LivingDeck/releases/download/", 0) != 0) {
        result.error = "The release download URL was not trusted";
        return result;
    }

    std::error_code ec;
    const std::filesystem::path tempDir = std::filesystem::temp_directory_path(ec);
    if (ec) {
        result.error = "Could not locate a temporary folder";
        return result;
    }
#ifdef _WIN32
    const std::filesystem::path destination = tempDir / "LivingDeck-update-setup.exe";
#else
    const std::filesystem::path destination = tempDir / "LivingDeck-update.AppImage";
#endif
    const std::string file = destination.string();
#ifdef _WIN32
    const std::string command = "curl.exe --fail --silent --show-error --location --max-time 300 "
        "-H \"User-Agent: LivingDeck\" -o " + shellQuote(file) + " " + shellQuote(url) + " 2>NUL";
#else
    const std::string command = "curl --fail --silent --show-error --location --max-time 300 "
        "-H 'User-Agent: LivingDeck' -o " + shellQuote(file) + " " + shellQuote(url) + " 2>/dev/null";
#endif
    const int status = std::system(command.c_str());
    if (!curlSucceeded(status)) {
        std::filesystem::remove(destination, ec);
        result.error = "Could not download the update";
        return result;
    }
    const auto size = std::filesystem::file_size(destination, ec);
    if (ec || size == 0) {
        std::filesystem::remove(destination, ec);
        result.error = "The downloaded update was empty";
        return result;
    }
    result.success = true;
    result.filePath = file;
    return result;
}
