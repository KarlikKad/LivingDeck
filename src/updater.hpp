#pragma once

#include <string>

struct UpdateCheckResult {
    bool success = false;
    bool updateAvailable = false;
    std::string latestVersion;
    std::string error;
};

UpdateCheckResult checkForUpdate(const std::string& currentVersion);
bool isNewerVersion(const std::string& candidate, const std::string& current);

constexpr const char* kLatestReleaseUrl =
    "https://github.com/KarlikKad/LivingDeck/releases/latest";
