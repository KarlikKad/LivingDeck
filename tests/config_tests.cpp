#include "config.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include <unistd.h>

namespace fs = std::filesystem;

static void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

static void writeFile(const fs::path& path, const std::string& contents) {
    std::ofstream out(path);
    out << contents;
    require(static_cast<bool>(out), "failed to write test fixture");
}

static std::string readFile(const fs::path& path) {
    std::ifstream in(path);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

static bool hasBackup(const fs::path& original, const std::string& contents) {
    const std::string prefix = original.filename().string() + ".invalid-";
    for (const auto& entry : fs::directory_iterator(original.parent_path())) {
        if (entry.path().filename().string().find(prefix) == 0) {
            const std::string backup = readFile(entry.path());
            if (backup == contents) return true;
        }
    }
    return false;
}

int main() {
    const fs::path root = fs::temp_directory_path() /
        ("livingdeck-config-tests-" + std::to_string(getpid()));
    fs::remove_all(root);
    fs::create_directories(root);
    setenv("XDG_CONFIG_HOME", root.c_str(), 1);

    try {
        const fs::path path = configFilePath();
        std::string error;
        std::vector<App> apps;

        require(loadApps(apps, error), "missing config should load: " + error);
        require(apps.empty(), "missing config should start with an empty app list");
        require(fs::exists(path), "missing config should be created");

        const std::string valid =
            R"({"apps":[{"name":"Editor","type":"binary","target":"/usr/bin/editor","args":["--safe"],"icon":"editor"}]})";
        writeFile(path, valid);
        require(loadApps(apps, error), "valid config should load: " + error);
        require(apps.size() == 1, "valid app should be loaded");
        require(apps[0].name == "Editor" && apps[0].target == "/usr/bin/editor",
                "valid app fields should be retained");
        require(apps[0].args.size() == 1 && apps[0].args[0] == "--safe",
                "valid arguments should be retained");

        const std::vector<App> previous = apps;
        const std::vector<std::string> invalidConfigs = {
            R"({"apps":[)",
            R"([])",
            R"({"apps":{}})",
            R"({"apps":[{"name":"Missing target"}]})",
            R"({"apps":[{"name":"Bad args","target":"app","args":"not-an-array"}]})",
            R"({"apps":[{"name":"Bad arg item","target":"app","args":[7]}]})",
            R"({"apps":[{"name":"Unknown type","target":"app","type":"unknown"}]})",
            R"({"apps":[{"name":"Empty name","target":"app"},{"name":"","target":"other"}]})"
        };
        for (const auto& invalid : invalidConfigs) {
            writeFile(path, invalid);
            error.clear();
            require(!loadApps(apps, error), "invalid config should be rejected");
            require(!error.empty(), "invalid config should provide an error");
            require(apps.size() == previous.size() && apps[0].name == previous[0].name,
                    "invalid config must not partially replace the loaded app list");
            require(readFile(path) == invalid, "invalid config file must not be overwritten");
            require(hasBackup(path, invalid), "invalid config should be copied to a backup: " + error);
        }

        const std::vector<App> roundTrip = {
            App{"Browser", AppType::Flatpak, "org.example.Browser",
                {"--new-window"}, "/tmp/browser-icon.png"},
            App{"Shortcut", AppType::WindowsShortcut, "C:/Games/Game.lnk", {}, ""},
            App{"Batch", AppType::WindowsBatch, "C:/Scripts/start.cmd", {"--test"}, ""},
            App{"PowerShell", AppType::WindowsPowerShell, "C:/Scripts/run.ps1", {"value"}, ""}
        };
        require(saveApps(roundTrip, error), "valid app config should save: " + error);
        apps.clear();
        require(loadApps(apps, error), "saved app config should reload: " + error);
        require(apps.size() == roundTrip.size() && apps[0].name == "Browser" &&
                apps[0].type == AppType::Flatpak &&
                apps[0].target == "org.example.Browser" &&
                apps[0].args == roundTrip[0].args &&
                apps[0].icon == roundTrip[0].icon,
                "saved app fields should survive a JSON round trip");
        for (size_t i = 1; i < roundTrip.size(); ++i)
            require(apps[i].type == roundTrip[i].type && apps[i].target == roundTrip[i].target,
                    "Windows app types should survive a JSON round trip");

        const fs::path blockedHome = root / "not-a-directory";
        writeFile(blockedHome, "file");
        setenv("XDG_CONFIG_HOME", blockedHome.c_str(), 1);
        error.clear();
        require(!saveApps(roundTrip, error), "app save should fail when config parent is a file");
        require(!error.empty(), "app save failure should explain the error");

        fs::remove_all(root);
        std::cout << "Config JSON tests passed\n";
        return 0;
    } catch (const std::exception& e) {
        fs::remove_all(root);
        std::cerr << "Config JSON test failed: " << e.what() << '\n';
        return 1;
    }
}
