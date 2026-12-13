#include "settings.hpp"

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
        if (entry.path().filename().string().find(prefix) == 0 &&
            readFile(entry.path()) == contents) return true;
    }
    return false;
}

int main() {
    const fs::path root = fs::temp_directory_path() /
        ("livingdeck-settings-tests-" + std::to_string(getpid()));
    fs::remove_all(root);
    fs::create_directories(root);
    const fs::path path = root / "settings.json";

    try {
        UserSettings settings;
        std::string error;
        require(loadUserSettings(path, settings, error), "missing settings should use defaults");
        require(settings.keyboardLayout == 0 && settings.tileLayout == "rows",
                "missing settings should return default values");
        require(settings.language.empty(), "missing language should request a first-run choice");
        require(!fs::exists(path), "loading missing settings must not create a file");

        writeFile(path, R"({"theme":"Ocean","keyboardLayout":"qwertz"})");
        require(loadUserSettings(path, settings, error), "older settings without language should load");
        require(settings.language.empty() && settings.keyboardLayout == 1,
                "older settings should retain values and request a language choice");

        const std::string valid =
            R"({"theme":"Ocean","language":"cs","keyboardLayout":"qwertz","wallpaperDim":55,"showIcons":false,"showInputHints":false,"tileOpacity":75,"tileLayout":"grid","animations":"fast"})";
        writeFile(path, valid);
        require(loadUserSettings(path, settings, error), "valid settings should load: " + error);
        require(settings.theme == "Ocean" && settings.keyboardLayout == 1,
                "string settings fields should load");
        require(settings.language == "cs", "language preference should load");
        require(settings.wallpaperDim == 55 && !settings.showIcons && !settings.showInputHints &&
                settings.tileOpacity == 75 && settings.tileLayout == "grid" &&
                settings.animations == "fast", "typed settings values should load");

        const UserSettings previous = settings;
        const std::vector<std::string> invalidSettings = {
            "{",
            "[]",
            R"({"theme":3})",
            R"({"language":"de"})",
            R"({"keyboardLayout":"dvorak"})",
            R"({"wallpaperDim":"dark"})",
            R"({"showIcons":"no"})",
            R"({"showInputHints":"no"})",
            R"({"tileOpacity":false})",
            R"({"tileLayout":"diagonal"})",
            R"({"animations":"instant"})",
            ""
        };
        for (const auto& invalid : invalidSettings) {
            writeFile(path, invalid);
            error.clear();
            require(!loadUserSettings(path, settings, error), "invalid settings should be rejected");
            require(!error.empty(), "invalid settings should report an error");
            require(settings.theme == previous.theme &&
                    settings.keyboardLayout == previous.keyboardLayout &&
                    settings.showInputHints == previous.showInputHints &&
                    settings.tileOpacity == previous.tileOpacity,
                    "invalid settings must not partially replace current settings");
            require(readFile(path) == invalid, "invalid settings file must not be overwritten");
            require(hasBackup(path, invalid), "invalid settings should be copied to a backup: " + error);
        }

        writeFile(path, "2\n1\n");
        require(loadUserSettings(path, settings, error), "legacy settings should still load");
        require(settings.legacyThemeIndex == 2 && settings.keyboardLayout == 1,
                "legacy theme and keyboard values should be preserved");

        settings.theme = "Violet";
        settings.language = "en";
        settings.wallpaper = "/tmp/wallpaper.png";
        settings.showIcons = false;
        settings.showInputHints = false;
        settings.tileOpacity = 66;
        settings.animations = "slow";
        require(saveUserSettings(path, settings), "valid settings should save");
        UserSettings reloaded;
        require(loadUserSettings(path, reloaded, error), "saved settings should reload: " + error);
        require(reloaded.theme == settings.theme &&
                reloaded.language == settings.language &&
                reloaded.wallpaper == settings.wallpaper &&
                reloaded.showIcons == settings.showIcons &&
                reloaded.showInputHints == settings.showInputHints &&
                reloaded.tileOpacity == settings.tileOpacity &&
                reloaded.animations == settings.animations,
                "saved settings should survive a JSON round trip");

        const fs::path blockedParent = root / "not-a-directory";
        writeFile(blockedParent, "file");
        require(!saveUserSettings(blockedParent / "settings.json", settings),
                "settings save should fail when parent path is a file");

        fs::remove_all(root);
        std::cout << "Settings JSON tests passed\n";
        return 0;
    } catch (const std::exception& e) {
        fs::remove_all(root);
        std::cerr << "Settings JSON test failed: " << e.what() << '\n';
        return 1;
    }
}
