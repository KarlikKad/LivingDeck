#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "filebrowser.hpp"
#include "installed.hpp"
#include "ui.hpp"
#include "wallpaper.hpp"

// Look of the app tiles.
struct TileSettings {
    bool showIcons = true;  // draw each app's icon on its tile
    int opacity = 100;      // 30..100 (%); lower lets the wallpaper show through
    int layout = 0;         // 0 two rows scrolling sideways, 1 grid scrolling down
    int animation = 2;      // 0 off, 1 fast, 2 normal, 3 slow
};

struct Theme {
    std::string name;
    SDL_Color background;
    SDL_Color tile;
    SDL_Color accent;
    SDL_Color foreground{245, 245, 248, 255};
    SDL_Color muted{190, 194, 207, 255};
};

// What the settings screens need from the main program.
struct AppContext {
    std::vector<App>* apps = nullptr;
    std::vector<Theme>* themes = nullptr;
    int* themeIndex = nullptr;
    int* keyboardLayout = nullptr;
    bool* showInputHints = nullptr;
    std::string* language = nullptr;
    std::function<void()> saveSettings;                 // theme or keyboard layout changed
    std::function<void(const std::string&)> setStatus;  // short message at the top of the screen
    std::string* updateStatus = nullptr;
    std::function<void()> updateAction;
    std::function<void(int)> deleteApp;                 // remove app #i, save, refresh the grid
    std::function<void(const std::vector<App>&)> addApps;  // append apps, save, select the first new one
    WallpaperSettings* wallpaper = nullptr;
    std::function<void()> wallpaperChanged;             // main reloads the image if needed and saves
    TileSettings* tiles = nullptr;
    std::function<void(bool)> tilesChanged;             // arg: true when the icons must be reloaded
    bool closeAll = false;                              // main closes every settings screen
    // A screen cannot close itself and open the form in one step, so it leaves a request here and
    // main acts on it: -2 none, -1 open the "add app" form, >= 0 open the edit form for that app.
    int pendingForm = -2;
};

// A full-screen menu. Set `closed` to pop it, or set `next` to open a child screen on top of it.
class Screen {
public:
    virtual ~Screen() = default;
    virtual void press(Btn b) = 0;
    virtual void draw(const Gfx& g, const Theme& theme) const = 0;
    virtual void mouseMove(int, int, const Gfx&) {}
    virtual void text(const std::string&) {}   // physical keyboard typing
    virtual void backspace() {}
    virtual bool typing() const { return false; }  // an on-screen keyboard is open
    bool closed = false;
    std::unique_ptr<Screen> next;
};

class SettingsScreen : public Screen {
public:
    explicit SettingsScreen(AppContext& c) : ctx(c) {}
    void press(Btn b) override;
    void draw(const Gfx& g, const Theme& theme) const override;
private:
    AppContext& ctx;
    int row = 0;
};

// Language, input hints, keyboard layout and update controls.
class GeneralSettingsScreen : public Screen {
public:
    explicit GeneralSettingsScreen(AppContext& c) : ctx(c) {}
    void press(Btn b) override;
    void draw(const Gfx& g, const Theme& theme) const override;
private:
    AppContext& ctx;
    int row = 0;
};

// Shown once when no language preference exists; the choice is saved immediately.
class LanguageScreen : public Screen {
public:
    explicit LanguageScreen(AppContext& c);
    void press(Btn b) override;
    void draw(const Gfx& g, const Theme& theme) const override;
    void mouseMove(int x, int y, const Gfx& g) override;
private:
    AppContext& ctx;
    int selected = 0;
};

// Wallpaper image/slideshow, how it fits the screen, and how much it is darkened.
class WallpaperScreen : public Screen {
public:
    explicit WallpaperScreen(AppContext& c) : ctx(c) {}
    void press(Btn b) override;
    void draw(const Gfx& g, const Theme& theme) const override;
private:
    AppContext& ctx;
    int row = 0;
    std::unique_ptr<FileBrowser> browser;
};

// App icons on/off and tile opacity.
class TilesScreen : public Screen {
public:
    explicit TilesScreen(AppContext& c) : ctx(c) {}
    void press(Btn b) override;
    void draw(const Gfx& g, const Theme& theme) const override;
private:
    AppContext& ctx;
    int row = 0;
};

class ThemesScreen : public Screen {
public:
    explicit ThemesScreen(AppContext& c) : ctx(c), row(*c.themeIndex) {}
    void press(Btn b) override;
    void draw(const Gfx& g, const Theme& theme) const override;
private:
    AppContext& ctx;
    int row;
};

class AppsScreen : public Screen {
public:
    explicit AppsScreen(AppContext& c) : ctx(c) {}
    void press(Btn b) override;
    void draw(const Gfx& g, const Theme& theme) const override;
private:
    AppContext& ctx;
    int row = 0;
};

// Scans for installed apps and adds the ticked ones.
class InstalledAppsScreen : public Screen {
public:
    explicit InstalledAppsScreen(AppContext& c);
    void press(Btn b) override;
    void draw(const Gfx& g, const Theme& theme) const override;
    void text(const std::string& s) override { picker->text(s); }
    void backspace() override { picker->backspace(); }
    bool typing() const override { return picker->searching(); }
private:
    AppContext& ctx;
    std::unique_ptr<InstalledPicker> picker;
};

// Pick one app from a list, then edit or delete it.
class AppListScreen : public Screen {
public:
    enum class Mode { Edit, Delete };
    AppListScreen(AppContext& c, Mode m) : ctx(c), mode(m) {}
    void press(Btn b) override;
    void draw(const Gfx& g, const Theme& theme) const override;
private:
    AppContext& ctx;
    Mode mode;
    int row = 0;
};
