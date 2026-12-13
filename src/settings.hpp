#pragma once
#include <filesystem>
#include <string>

// User preferences stored in <config dir>/settings.json, e.g.
//   { "theme": "Ocean", "keyboardLayout": "qwertz", "wallpaper": "/path/pic.jpg", "wallpaperMode": "fill", "wallpaperDim": 40 }
// The older format (two plain numbers: theme index, keyboard layout) is still read.
struct UserSettings {
    std::string theme;          // theme name; empty when not set
    std::string language;       // "en" or "cs"; empty until selected
    int legacyThemeIndex = -1;  // only set when the old two-number file was read
    int keyboardLayout = 0;     // 0 QWERTY, 1 QWERTZ, 2 ABCD
    bool showInputHints = true; // show bottom key/button hints
    std::string wallpaper;      // image path, empty = none
    std::string wallpaperSlideshow;  // folder of images, empty = none
    std::string wallpaperMode = "fill";  // "fill", "fit" or "stretch"
    int wallpaperDim = 40;      // 0..80 (% darkening)
    bool showIcons = true;      // app icons on the tiles
    int tileOpacity = 100;      // 30..100 (%)
    std::string animations = "normal";  // "off", "fast", "normal" or "slow"
    std::string tileLayout = "rows";  // "rows" (two rows, scroll sideways) or "grid" (scroll down)
};

// Missing files load as defaults. Invalid JSON returns false, sets `error`,
// and leaves `settings` unchanged. The legacy two-number format is supported.
bool loadUserSettings(const std::filesystem::path& path, UserSettings& settings,
                      std::string& error);
bool saveUserSettings(const std::filesystem::path& path, const UserSettings& s);
