#include "updater.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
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

UpdateCheckResult checkForUpdate(const std::string& currentVersion) {
    UpdateCheckResult result;
#ifdef _WIN32
    const char* command =
        "curl.exe --fail --silent --show-error --max-time 8 "
        "-H \"Accept: application/vnd.github+json\" -H \"User-Agent: LivingDeck\" "
        "https://api.github.com/repos/KarlikKad/LivingDeck/releases/latest 2>NUL";
#else
    const char* command =
        "curl --fail --silent --show-error --max-time 8 "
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
    } catch (const std::exception&) {
        result.error = "Could not read the GitHub release information";
        return result;
    }

    result.success = true;
    result.updateAvailable = isNewerVersion(result.latestVersion, currentVersion);
    if (!result.updateAvailable) result.latestVersion.clear();
    return result;
}
