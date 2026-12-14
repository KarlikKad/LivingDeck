#pragma once

#include <string>

struct UpdateCheckResult {
    bool success = false;
    bool updateAvailable = false;
    bool installSupported = false;
    std::string latestVersion;
    std::string downloadUrl;
    std::string error;
};

struct UpdateDownloadResult {
    bool success = false;
    std::string filePath;
    std::string error;
};

UpdateCheckResult checkForUpdate(const std::string& currentVersion, bool appImageInstall = false);
UpdateDownloadResult downloadUpdate(const std::string& url);
bool isNewerVersion(const std::string& candidate, const std::string& current);
