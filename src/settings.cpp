#include "settings.hpp"
#include "json_recovery.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace {
const char* kLayoutNames[] = {"qwerty", "qwertz", "abcd"};
}

bool loadUserSettings(const fs::path& path, UserSettings& settings, std::string& error) {
    std::ifstream in(path);
    if (!in) {
        std::error_code ec;
        if (!fs::exists(path, ec) && !ec) {
            settings = UserSettings{};
            return true;
        }
        error = "cannot read settings file " + path.string();
        return false;
    }

    std::stringstream buf;
    buf << in.rdbuf();
    const std::string text = buf.str();
    auto reject = [&](const std::string& reason) {
        std::string backupError;
        const fs::path backup = json_recovery::backupInvalidFile(path, backupError);
        error = "settings error in " + path.string() + ": " + reason;
        if (!backup.empty()) error += "; backup saved as " + backup.string();
        else error += "; " + backupError + " (original file was left untouched)";
        return false;
    };
    try {
        const auto first = text.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) {
            return reject("file is empty");
        }

        if (text[first] != '{') {
            // Legacy format: "<theme index>\n<keyboard layout>\n".
            std::istringstream old(text);
            UserSettings legacy;
            std::string extra;
            if (!(old >> legacy.legacyThemeIndex >> legacy.keyboardLayout) ||
                (old >> extra)) {
                return reject("expected a JSON object or the legacy two-number format");
            }
            legacy.keyboardLayout = std::clamp(legacy.keyboardLayout, 0, 2);
            settings = std::move(legacy);
            return true;
        }

        const nlohmann::json j = nlohmann::json::parse(text);
        if (!j.is_object()) {
            return reject("expected a JSON object");
        }

        UserSettings parsed;
        auto stringField = [&](const char* key, std::string& out) {
            if (!j.contains(key)) return true;
            if (!j[key].is_string()) {
                return reject("'" + std::string(key) + "' must be a string");
            }
            out = j[key].get<std::string>();
            return true;
        };
        if (!stringField("theme", parsed.theme) ||
            !stringField("language", parsed.language) ||
            !stringField("wallpaper", parsed.wallpaper) ||
            !stringField("wallpaperSlideshow", parsed.wallpaperSlideshow) ||
            !stringField("wallpaperMode", parsed.wallpaperMode) ||
            !stringField("animations", parsed.animations) ||
            !stringField("tileLayout", parsed.tileLayout)) return false;
        if (!parsed.language.empty() && parsed.language != "en" && parsed.language != "cs")
            return reject("'language' must be en or cs");

        if (j.contains("keyboardLayout")) {
            const auto& k = j["keyboardLayout"];
            if (k.is_string()) {
                const std::string name = k.get<std::string>();
                int layout = -1;
                for (int i = 0; i < 3; ++i) if (name == kLayoutNames[i]) layout = i;
                if (layout < 0) {
                    return reject("'keyboardLayout' must be qwerty, qwertz, or abcd");
                }
                parsed.keyboardLayout = layout;
            } else if (k.is_number_integer()) {
                parsed.keyboardLayout = std::clamp(k.get<int>(), 0, 2);
            } else {
                return reject("'keyboardLayout' must be a string or integer");
            }
        }
        if (j.contains("wallpaperDim")) {
            if (!j["wallpaperDim"].is_number_integer()) {
                return reject("'wallpaperDim' must be an integer");
            }
            parsed.wallpaperDim = std::clamp(j["wallpaperDim"].get<int>(), 0, 80);
        }
        if (j.contains("showIcons")) {
            if (!j["showIcons"].is_boolean()) {
                return reject("'showIcons' must be a boolean");
            }
            parsed.showIcons = j["showIcons"].get<bool>();
        }
        if (j.contains("showInputHints")) {
            if (!j["showInputHints"].is_boolean()) {
                return reject("'showInputHints' must be a boolean");
            }
            parsed.showInputHints = j["showInputHints"].get<bool>();
        }
        if (j.contains("tileOpacity")) {
            if (!j["tileOpacity"].is_number_integer()) {
                return reject("'tileOpacity' must be an integer");
            }
            parsed.tileOpacity = std::clamp(j["tileOpacity"].get<int>(), 30, 100);
        }
        if (parsed.wallpaperMode != "fill" && parsed.wallpaperMode != "fit" &&
            parsed.wallpaperMode != "stretch") {
            return reject("'wallpaperMode' must be fill, fit, or stretch");
        }
        if (parsed.tileLayout != "rows" && parsed.tileLayout != "grid") {
            return reject("'tileLayout' must be rows or grid");
        }
        if (parsed.animations != "off" && parsed.animations != "fast" &&
            parsed.animations != "normal" && parsed.animations != "slow") {
            return reject("'animations' must be off, fast, normal, or slow");
        }
        settings = std::move(parsed);
        return true;
    } catch (const std::exception& e) {
        return reject(e.what());
    }
}

bool saveUserSettings(const fs::path& path, const UserSettings& s) {
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    fs::path tmp = path;
    tmp += ".tmp";
    {
        std::ofstream out(tmp);
        if (!out) return false;
        nlohmann::json j = nlohmann::json::object();
        j["theme"] = s.theme;
        j["language"] = s.language;
        j["keyboardLayout"] = kLayoutNames[std::clamp(s.keyboardLayout, 0, 2)];
        j["showInputHints"] = s.showInputHints;
        j["wallpaper"] = s.wallpaper;
        j["wallpaperSlideshow"] = s.wallpaperSlideshow;
        j["wallpaperMode"] = s.wallpaperMode;
        j["wallpaperDim"] = s.wallpaperDim;
        j["showIcons"] = s.showIcons;
        j["tileOpacity"] = s.tileOpacity;
        j["tileLayout"] = s.tileLayout;
        j["animations"] = s.animations;
        out << j.dump(2) << "\n";
        out.flush();
        if (!out) return false;
    }
    fs::rename(tmp, path, ec);
    return !ec;
}
