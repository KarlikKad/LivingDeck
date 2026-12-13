#include "config.hpp"
#include "json_recovery.hpp"

#include <nlohmann/json.hpp>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <system_error>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

const char* typeName(AppType t) {
    switch (t) {
        case AppType::Binary:   return "binary";
        case AppType::AppImage: return "appimage";
        case AppType::Flatpak:  return "flatpak";
        case AppType::Snap:     return "snap";
        case AppType::WindowsShortcut: return "windows-shortcut";
        case AppType::WindowsBatch: return "windows-batch";
        case AppType::WindowsPowerShell: return "windows-powershell";
    }
    return "binary";
}

bool parseType(const std::string& s, AppType& t) {
    if (s == "binary")        t = AppType::Binary;
    else if (s == "appimage") t = AppType::AppImage;
    else if (s == "flatpak")  t = AppType::Flatpak;
    else if (s == "snap")     t = AppType::Snap;
    else if (s == "windows-shortcut") t = AppType::WindowsShortcut;
    else if (s == "windows-batch") t = AppType::WindowsBatch;
    else if (s == "windows-powershell") t = AppType::WindowsPowerShell;
    else return false;
    return true;
}

json toJson(const std::vector<App>& apps) {
    json arr = json::array();
    for (const auto& a : apps) {
        json o = {{"name", a.name}, {"type", typeName(a.type)}, {"target", a.target}, {"args", a.args}};
        if (!a.icon.empty()) o["icon"] = a.icon;
        arr.push_back(o);
    }
    return json{{"apps", arr}};
}

}  // namespace

std::string configFilePath() {
#ifdef _WIN32
    const char* appdata = getenv("APPDATA");
    fs::path base = (appdata && *appdata) ? fs::path(appdata) : fs::path(".");
    return (base / "LivingDeck" / "apps.json").string();
#else
    const char* xdg = getenv("XDG_CONFIG_HOME");
    const char* home = getenv("HOME");
    fs::path base = (xdg && *xdg) ? fs::path(xdg) : fs::path(home ? home : ".") / ".config";
    return (base / "livingdeck" / "apps.json").string();
#endif
}

bool saveApps(const std::vector<App>& apps, std::string& error) {
    try {
        fs::path p = configFilePath();
        fs::create_directories(p.parent_path());
        fs::path tmp = p;
        tmp += ".tmp";
        {
            std::ofstream f(tmp);
            f << toJson(apps).dump(2) << "\n";
            f.flush();
            if (!f) {
                error = "cannot write " + tmp.string();
                return false;
            }
        }
        fs::rename(tmp, p);
        return true;
    } catch (const std::exception& e) {
        error = std::string("cannot save config: ") + e.what();
        return false;
    }
}

bool loadApps(std::vector<App>& apps, std::string& error) {
    fs::path p = configFilePath();
    std::error_code ec;
    const bool exists = fs::exists(p, ec);
    if (ec) {
        error = "config error in " + p.string() + ": cannot check file: " + ec.message();
        return false;
    }
    if (!exists) {
        // Start with an empty launcher. Apps are added through the UI.
        std::vector<App> empty;
        if (!saveApps(empty, error)) return false;
        apps.clear();
        return true;
    }
    auto reject = [&](const std::string& reason) {
        std::string backupError;
        const fs::path backup = json_recovery::backupInvalidFile(p, backupError);
        error = "config error in " + p.string() + ": " + reason;
        if (!backup.empty()) error += "; backup saved as " + backup.string();
        else error += "; " + backupError + " (original file was left untouched)";
        return false;
    };
    try {
        std::ifstream f(p);
        if (!f) {
            error = "config error in " + p.string() + ": cannot open file";
            return false;
        }
        json j = json::parse(f);
        if (!j.is_object() || !j.contains("apps") || !j["apps"].is_array()) {
            return reject("expected an object containing an 'apps' array");
        }

        std::vector<App> loaded;
        size_t index = 0;
        for (const auto& item : j["apps"]) {
            const std::string prefix = "apps[" + std::to_string(index) + "] ";
            if (!item.is_object() ||
                !item.contains("name") || !item["name"].is_string() ||
                !item.contains("target") || !item["target"].is_string()) {
                return reject(prefix + "must be an object with string 'name' and 'target' fields");
            }
            App a;
            a.name = item.at("name").get<std::string>();
            a.target = item.at("target").get<std::string>();
            if (a.name.empty() || a.target.empty()) {
                return reject(prefix + "'name' and 'target' must not be empty");
            }

            std::string t = item.value("type", "binary");
            if (!parseType(t, a.type)) {
                return reject(prefix + "has unknown app type '" + t + "'");
            }
            if (item.contains("args")) {
                if (!item["args"].is_array()) {
                    return reject(prefix + "'args' must be an array of strings");
                }
                for (const auto& arg : item["args"]) {
                    if (!arg.is_string()) {
                        return reject(prefix + "'args' must contain only strings");
                    }
                    a.args.push_back(arg.get<std::string>());
                }
            }
            if (item.contains("icon")) {
                if (!item["icon"].is_string()) {
                    return reject(prefix + "'icon' must be a string");
                }
                a.icon = item["icon"].get<std::string>();
            }
            loaded.push_back(std::move(a));
            ++index;
        }
        apps.swap(loaded);
        return true;
    } catch (const std::exception& e) {
        return reject(e.what());
    }
}
