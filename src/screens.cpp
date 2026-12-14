#include "screens.hpp"

#include "i18n.hpp"
#include "textfit.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>

namespace {

// A menu panel sized to its content: title, `rowCount` rows, then the footer hint. Everything has room
// around it, and the footer wraps instead of running past the panel edge.
struct Panel {
    SDL_Rect rect;
    int th;                    // text height
    int rowH;                  // height of one row (the gap between rows is left out)
    int rowStep;               // distance from one row to the next
    int rowsTop;               // y of the first row
    int footerTop;             // y of the first footer line
    int lineSkip;
    std::vector<std::string> footerLines;
    SDL_Color muted;
};

Panel beginPanel(const Gfx& g, const Theme& theme, const std::string& title, int rowCount, const std::string& footerText) {
    dimScreen(g);
    const int th = textHeight(g);
    const int pw = std::max(std::min(g.w * 7 / 10, 900), std::min(g.w - 40, 560));
    const int lineSkip = th + th / 4;
    const std::vector<std::string> lines = inputHintsEnabled()
        ? fitSegments(g.font, formatInputHint(localizeText(footerText)), pw - 64, 3)
        : std::vector<std::string>{};
    const int rowsTop = th * 3;                                    // padding, title, gap
    int rowStep = th * 2;
    const int fixedH = rowsTop + th + (int)lines.size() * lineSkip + th;  // everything except the rows
    if (fixedH + rowCount * rowStep > g.h - 16)                    // short screen: tighten the rows a little
        rowStep = std::max(th + th / 3, (g.h - 16 - fixedH) / std::max(1, rowCount));
    const int gap = std::max(4, std::min(th / 4, rowStep / 5));
    const int footerTop = rowsTop + rowCount * rowStep + th;       // a full line of space above the footer
    const int ph = footerTop + (int)lines.size() * lineSkip + th;  // and below it
    SDL_Rect rect{(g.w - pw) / 2, std::max(0, (g.h - ph) / 2), pw, ph};
    fillRect(g, rect, theme.tile);
    drawText(g, title, g.w / 2, rect.y + th, theme.accent, true);
    return Panel{rect, th, rowStep - gap, rowStep, rect.y + rowsTop,
                 rect.y + footerTop, lineSkip, lines, theme.muted};
}

struct LanguageLayout {
    int pw, th, rowH, lineSkip, selectorTop, optionTop, optionStep, ph;
    SDL_Rect options[2];
};

LanguageLayout languageLayout(const Gfx& g) {
    const int th = textHeight(g);
    const int pw = std::min(g.w * 9 / 10, 1100);
    const int rowH = th * 2;
    const int lineSkip = g.font ? TTF_FontLineSkip(g.font) : th;
    const int descriptionLines = std::max(
        (int)fitLines(g.font, "Select a language. You can change it later in Settings.", pw - 64, 0).size(),
        (int)fitLines(g.font, "Vyberte jazyk. Později jej můžete změnit v Nastavení.", pw - 64, 0).size());
    const int selectorTop = th * 5 + std::max(0, descriptionLines - 1) * lineSkip;
    const int optionTop = selectorTop + rowH + th / 3;
    const int optionStep = rowH + th / 6;
    const int hintLines = inputHintsEnabled() ? std::max(
        (int)fitSegments(g.font, formatInputHint("Use Up/Down to choose a language    A to continue"), pw - 64, 3).size(),
        (int)fitSegments(g.font, formatInputHint("Nahoru/dolů: vyberte jazyk    A: pokračovat"), pw - 64, 3).size()) : 0;
    const int optionsBottom = optionTop + optionStep + rowH;
    const int ph = optionsBottom + th / 2 + hintLines * lineSkip + th * 2;
    const int panelX = (g.w - pw) / 2;
    const int panelY = std::max(20, (g.h - ph) / 2);
    SDL_Rect options[2];
    for (int i = 0; i < 2; ++i)
        options[i] = SDL_Rect{panelX + pw / 6, panelY + optionTop + i * optionStep,
                              pw * 2 / 3, rowH - 8};
    return LanguageLayout{pw, th, rowH, lineSkip, selectorTop, optionTop, optionStep, ph,
                          {options[0], options[1]}};
}

void menuRow(const Gfx& g, const Theme& theme, const Panel& p, bool selected, const std::string& label, int index) {
    SDL_Rect row{p.rect.x + 24, p.rowsTop + index * p.rowStep, p.rect.w - 48, p.rowH};
    fillRect(g, row, selected ? theme.accent : SDL_Color{65, 65, 75, 255});
    drawText(g, ellipsizeEnd(g.font, localizeText(label), row.w - 32), g.w / 2, row.y + (row.h - p.th) / 2,
             SDL_Color{255, 255, 255, 255}, true);
}

void footer(const Gfx& g, const Panel& p) {
    for (size_t i = 0; i < p.footerLines.size(); ++i)
        drawText(g, p.footerLines[i], g.w / 2, p.footerTop + (int)i * p.lineSkip, p.muted, true);
}

}  // namespace

// ---------------------------------------------------------------- SettingsScreen

void SettingsScreen::press(Btn b) {
    switch (b) {
        case Btn::Up:   row = (row + 5) % 6; break;
        case Btn::Down: row = (row + 1) % 6; break;
        case Btn::A:
            if (row == 0) next = std::make_unique<ThemesScreen>(ctx);
            else if (row == 1) next = std::make_unique<WallpaperScreen>(ctx);
            else if (row == 2) next = std::make_unique<TilesScreen>(ctx);
            else if (row == 3) next = std::make_unique<AppsScreen>(ctx);
            else if (row == 4) next = std::make_unique<GeneralSettingsScreen>(ctx);
            else closed = true;
            break;
        case Btn::B:
        case Btn::Back: closed = true; break;
        default: break;
    }
}

void SettingsScreen::draw(const Gfx& g, const Theme& theme) const {
    Panel p = beginPanel(g, theme, "Settings", 6, "D-pad / arrows select    A choose    B close");
    menuRow(g, theme, p, row == 0, "Themes  >", 0);
    menuRow(g, theme, p, row == 1, "Wallpaper  >", 1);
    menuRow(g, theme, p, row == 2, "Tiles  >", 2);
    menuRow(g, theme, p, row == 3, "Apps  >", 3);
    menuRow(g, theme, p, row == 4, "General  >", 4);
    menuRow(g, theme, p, row == 5, "Done", 5);
    footer(g, p);
}

void GeneralSettingsScreen::press(Btn b) {
    auto toggleHints = [&]() {
        *ctx.showInputHints = !*ctx.showInputHints;
        setInputHintsEnabled(*ctx.showInputHints);
        ctx.saveSettings();
    };
    auto toggleLanguage = [&]() {
        *ctx.language = *ctx.language == "cs" ? "en" : "cs";
        setLanguage(*ctx.language);
        ctx.saveSettings();
    };
    switch (b) {
        case Btn::Up: row = (row + 4) % 5; break;
        case Btn::Down: row = (row + 1) % 5; break;
        case Btn::Left:
        case Btn::Right:
            if (row == 0) toggleLanguage();
            else if (row == 1) toggleHints();
            else if (row == 2) {
                *ctx.keyboardLayout = (*ctx.keyboardLayout + (b == Btn::Right ? 1 : 2)) % 3;
                ctx.saveSettings();
            }
            break;
        case Btn::A:
            if (row == 0) toggleLanguage();
            else if (row == 1) toggleHints();
            else if (row == 2) {
                *ctx.keyboardLayout = (*ctx.keyboardLayout + 1) % 3;
                ctx.saveSettings();
            } else if (row == 3) {
                if (ctx.updateAction) ctx.updateAction();
            } else closed = true;
            break;
        case Btn::B:
        case Btn::Back: closed = true; break;
        default: break;
    }
}

void GeneralSettingsScreen::draw(const Gfx& g, const Theme& theme) const {
    Panel p = beginPanel(g, theme, "General", 5, "A / Left / Right change    B back");
    const char* layoutName = *ctx.keyboardLayout == 0 ? "QWERTY" : (*ctx.keyboardLayout == 1 ? "QWERTZ" : "ABCD");
    std::string updateLabel = ctx.updateStatus && !ctx.updateStatus->empty()
        ? *ctx.updateStatus : "Check for updates";
    const std::string availablePrefix = "Update available: ";
    if (updateLabel.compare(0, availablePrefix.size(), availablePrefix) == 0)
        updateLabel = "Download update: " + updateLabel.substr(availablePrefix.size());
    menuRow(g, theme, p, row == 0,
            std::string("Language: <  ") + (*ctx.language == "cs" ? "Čeština" : "English") + "  >", 0);
    menuRow(g, theme, p, row == 1,
            std::string("Show button tips: ") + (*ctx.showInputHints ? "On" : "Off"), 1);
    menuRow(g, theme, p, row == 2, std::string("Keyboard layout: ") + layoutName, 2);
    menuRow(g, theme, p, row == 3, updateLabel, 3);
    menuRow(g, theme, p, row == 4, "Back", 4);
    footer(g, p);
}

LanguageScreen::LanguageScreen(AppContext& c) : ctx(c), selected(isCzech() ? 1 : 0) {}

void LanguageScreen::mouseMove(int x, int y, const Gfx& g) {
    const LanguageLayout layout = languageLayout(g);
    for (int i = 0; i < 2; ++i) {
        const SDL_Rect& option = layout.options[i];
        if (x >= option.x && x < option.x + option.w &&
            y >= option.y && y < option.y + option.h) {
            selected = i;
            setLanguage(i == 1 ? "cs" : "en");
            return;
        }
    }
}

void LanguageScreen::press(Btn b) {
    switch (b) {
        case Btn::Left:
        case Btn::Right:
        case Btn::Up:
        case Btn::Down:
            selected = 1 - selected;
            setLanguage(selected == 1 ? "cs" : "en");
            break;
        case Btn::A:
        case Btn::Start:
            *ctx.language = selected == 1 ? "cs" : "en";
            setLanguage(*ctx.language);
            ctx.saveSettings();
            closed = true;
            break;
        default:
            // Make the first-run language choice explicit; it cannot be dismissed accidentally.
            break;
    }
}

void LanguageScreen::draw(const Gfx& g, const Theme& theme) const {
    dimScreen(g);
    const LanguageLayout layout = languageLayout(g);
    const int th = layout.th;
    const int pw = layout.pw;
    SDL_Rect panel{(g.w - pw) / 2, std::max(20, (g.h - layout.ph) / 2), pw, layout.ph};
    fillRect(g, panel, theme.tile);
    drawText(g, "Choose your language", g.w / 2, panel.y + th * 2,
             theme.accent, true);
    const auto descriptionLines = fitLines(g.font, localizeText(
        "Select a language. You can change it later in Settings."), pw - 64, 0);
    for (size_t i = 0; i < descriptionLines.size(); ++i)
        drawText(g, descriptionLines[i], g.w / 2, panel.y + th * 4 + (int)i * layout.lineSkip,
                 theme.foreground, true);

    const char* labels[] = {"English", "Czech"};
    SDL_Rect selector{panel.x + pw / 6, panel.y + layout.selectorTop, pw * 2 / 3,
                      layout.rowH - 8};
    fillRect(g, selector, SDL_Color{40, 40, 52, 255});
    drawText(g, localizeText(labels[selected]), selector.x + 24, selector.y + (selector.h - th) / 2,
             SDL_Color{255, 255, 255, 255});
    drawText(g, "▾", selector.x + selector.w - th * 2, selector.y + (selector.h - th) / 2,
             SDL_Color{255, 255, 255, 255});
    for (int i = 0; i < 2; ++i) {
        SDL_Rect option = layout.options[i];
        fillRect(g, option, i == selected ? theme.accent : SDL_Color{65, 65, 75, 255});
        drawText(g, localizeText(labels[i]), g.w / 2, option.y + (option.h - th) / 2,
                 SDL_Color{255, 255, 255, 255}, true);
    }
    drawHint(g, "Use Up/Down to choose a language    A to continue", pw - 48,
             panel.y + layout.ph - th);
}

// ---------------------------------------------------------------- TilesScreen

void TilesScreen::press(Btn b) {
    TileSettings& t = *ctx.tiles;
    switch (b) {
        case Btn::Up:   row = (row + 4) % 5; break;
        case Btn::Down: row = (row + 1) % 5; break;
        case Btn::Left:
        case Btn::Right: {
            const int dir = (b == Btn::Right) ? 1 : -1;
            if (row == 0) { t.showIcons = !t.showIcons; ctx.tilesChanged(true); }
            else if (row == 1) { t.opacity = std::clamp(t.opacity + dir * 10, 30, 100); ctx.tilesChanged(false); }
            else if (row == 2) { t.layout = 1 - t.layout; ctx.tilesChanged(true); }  // tile size changes: rebuild labels
            else if (row == 3) { t.animation = (t.animation + dir + 4) % 4; ctx.tilesChanged(false); }
            break;
        }
        case Btn::A:
            if (row == 0) { t.showIcons = !t.showIcons; ctx.tilesChanged(true); }
            else if (row == 1) { t.opacity = (t.opacity <= 30) ? 100 : t.opacity - 10; ctx.tilesChanged(false); }
            else if (row == 2) { t.layout = 1 - t.layout; ctx.tilesChanged(true); }
            else if (row == 3) { t.animation = (t.animation + 1) % 4; ctx.tilesChanged(false); }
            else closed = true;
            break;
        case Btn::B:
        case Btn::Back: closed = true; break;
        default: break;
    }
}

void TilesScreen::draw(const Gfx& g, const Theme& theme) const {
    const TileSettings& t = *ctx.tiles;
    Panel p = beginPanel(g, theme, "Tiles", 5, "A / Left / Right change    B back");
    const char* animNames[] = {"Off", "Fast", "Normal", "Slow"};
    menuRow(g, theme, p, row == 0, std::string("Show app icons: ") + (t.showIcons ? "On" : "Off"), 0);
    menuRow(g, theme, p, row == 1, "Tile opacity: " + std::to_string(t.opacity) + "%", 1);
    menuRow(g, theme, p, row == 2, std::string("Layout: ") + (t.layout == 0 ? "2 rows, scroll sideways" : "Grid, scroll down"), 2);
    menuRow(g, theme, p, row == 3, std::string("Animations: ") + animNames[t.animation % 4], 3);
    menuRow(g, theme, p, row == 4, "Back", 4);
    footer(g, p);
}

// ---------------------------------------------------------------- WallpaperScreen

void WallpaperScreen::press(Btn b) {
    if (browser) {
        browser->press(b);
        if (browser->finished) {
            if (browser->accepted) {
                if (browser->selectingFolder())
                    ctx.wallpaper->slideshow = browser->path;
                else
                    ctx.wallpaper->path = browser->path;
                ctx.wallpaperChanged();
            }
            browser.reset();
        }
        return;
    }
    WallpaperSettings& w = *ctx.wallpaper;
    switch (b) {
        case Btn::Up:   row = (row + 5) % 6; break;
        case Btn::Down: row = (row + 1) % 6; break;
        case Btn::Left:
        case Btn::Right: {
            const int dir = (b == Btn::Right) ? 1 : -1;
            if (row == 2) { w.mode = (w.mode + dir + 3) % 3; ctx.wallpaperChanged(); }
            else if (row == 3) { w.dim = std::clamp(w.dim + dir * 10, 0, 80); ctx.wallpaperChanged(); }
            break;
        }
        case Btn::A:
            if (row == 0) {
                std::string start = w.path;
                if (start.empty()) {  // first time: start in ~/Pictures when it exists
                    const char* home = getenv("HOME");
                    std::error_code ec;
                    std::filesystem::path pics = std::filesystem::path(home ? home : "") / "Pictures";
                    if (home && std::filesystem::is_directory(pics, ec)) start = pics.string();
                }
                browser = std::make_unique<FileBrowser>(FileBrowser::Kind::Image, start);
            } else if (row == 1) {
                std::string start = w.slideshow;
                if (start.empty()) start = w.path;
                browser = std::make_unique<FileBrowser>(FileBrowser::Kind::Folder, start);
            } else if (row == 2) {
                w.mode = (w.mode + 1) % 3;
                ctx.wallpaperChanged();
            } else if (row == 3) {
                w.dim = (w.dim >= 80) ? 0 : w.dim + 10;
                ctx.wallpaperChanged();
            } else if (row == 4) {
                if (!w.path.empty() || !w.slideshow.empty()) {
                    w.path.clear();
                    w.slideshow.clear();
                    ctx.wallpaperChanged();
                }
            } else {
                closed = true;
            }
            break;
        case Btn::B:
        case Btn::Back: closed = true; break;
        default: break;
    }
}

void WallpaperScreen::draw(const Gfx& g, const Theme& theme) const {
    if (browser) { browser->draw(g); return; }
    const WallpaperSettings& w = *ctx.wallpaper;
    Panel p = beginPanel(g, theme, "Wallpaper", 6, "A choose / change    Left/Right adjust    B back");
    const char* modes[] = {"Fill", "Fit", "Stretch"};
    const std::string name = w.path.empty() ? "none" : std::filesystem::path(w.path).filename().string();
    menuRow(g, theme, p, row == 0, "Image: " + name, 0);  // long names are shortened to fit the row
    const std::string folder = w.slideshow.empty() ? "none" : std::filesystem::path(w.slideshow).filename().string();
    menuRow(g, theme, p, row == 1, "Slideshow folder: " + folder, 1);
    menuRow(g, theme, p, row == 2, std::string("Fit: ") + modes[w.mode % 3], 2);
    menuRow(g, theme, p, row == 3, "Dimming: " + std::to_string(w.dim) + "%", 3);
    menuRow(g, theme, p, row == 4, "Remove wallpaper", 4);
    menuRow(g, theme, p, row == 5, "Back", 5);
    footer(g, p);
}

// ---------------------------------------------------------------- ThemesScreen

void ThemesScreen::press(Btn b) {
    const int items = (int)ctx.themes->size() + 2;  // themes, "+ Add theme", "Back"
    switch (b) {
        case Btn::Up:   row = (row + items - 1) % items; break;
        case Btn::Down: row = (row + 1) % items; break;
        case Btn::A:
            if (row < (int)ctx.themes->size()) { *ctx.themeIndex = row; ctx.saveSettings(); }
            else if (row == (int)ctx.themes->size()) ctx.setStatus("Add theme is coming soon");
            else closed = true;
            break;
        case Btn::B:
        case Btn::Back: closed = true; break;
        default: break;
    }
}

void ThemesScreen::draw(const Gfx& g, const Theme& theme) const {
    const int count = (int)ctx.themes->size();
    const int items = count + 2;
    const int visible = std::min(items, 4);
    Panel p = beginPanel(g, theme, "Themes", visible, "Custom themes: JSON files in config/themes");
    const int start = std::max(0, std::min(row - visible / 2, items - visible));
    for (int i = 0; i < visible; ++i) {
        const int idx = start + i;
        std::string label;
        if (idx < count) label = (*ctx.themes)[idx].name + (idx == *ctx.themeIndex ? "  [Active]" : "");
        else if (idx == count) label = "+ Add theme";
        else label = "Back";
        menuRow(g, theme, p, idx == row, label, i);
    }
    footer(g, p);
}

// ---------------------------------------------------------------- AppsScreen

void AppsScreen::press(Btn b) {
    switch (b) {
        case Btn::Up:   row = (row + 4) % 5; break;
        case Btn::Down: row = (row + 1) % 5; break;
        case Btn::A:
            if (row == 0) ctx.pendingForm = -1;
            else if (row == 1) next = std::make_unique<InstalledAppsScreen>(ctx);
            else if (row == 2) next = std::make_unique<AppListScreen>(ctx, AppListScreen::Mode::Edit);
            else if (row == 3) next = std::make_unique<AppListScreen>(ctx, AppListScreen::Mode::Delete);
            else closed = true;
            break;
        case Btn::B:
        case Btn::Back: closed = true; break;
        default: break;
    }
}

void AppsScreen::draw(const Gfx& g, const Theme& theme) const {
    Panel p = beginPanel(g, theme, "Apps", 5, "D-pad / arrows select    A choose    B back");
    menuRow(g, theme, p, row == 0, "+ Add app", 0);
    menuRow(g, theme, p, row == 1, "Add from installed apps", 1);
    menuRow(g, theme, p, row == 2, "Edit app", 2);
    menuRow(g, theme, p, row == 3, "Delete app", 3);
    menuRow(g, theme, p, row == 4, "Back", 4);
    footer(g, p);
}

// ---------------------------------------------------------------- InstalledAppsScreen

InstalledAppsScreen::InstalledAppsScreen(AppContext& c) : ctx(c) {
    std::vector<InstalledApp> found = scanInstalledApps();
    std::vector<InstalledApp> fresh;  // leave out apps that are already in the launcher
    for (const auto& a : found) {
        bool have = false;
        for (const auto& e : *ctx.apps) if (e.type == a.type && e.target == a.target) have = true;
        if (!have) fresh.push_back(a);
    }
    picker = std::make_unique<InstalledPicker>(true, std::move(fresh), -1, *ctx.keyboardLayout);
}

void InstalledAppsScreen::press(Btn b) {
    picker->press(b);
    if (!picker->finished) return;
    if (picker->accepted) {
        std::vector<App> added;
        for (const auto& a : picker->chosen) added.push_back(App{a.name, a.type, a.target, a.args, a.icon});
        ctx.addApps(added);
        ctx.closeAll = true;  // back to the grid, where the new tiles are
    } else {
        closed = true;
    }
}

void InstalledAppsScreen::draw(const Gfx& g, const Theme&) const { picker->draw(g); }

// ---------------------------------------------------------------- AppListScreen

void AppListScreen::press(Btn b) {
    const int n = (int)ctx.apps->size();
    if (n == 0) {
        if (b == Btn::A || b == Btn::B || b == Btn::Back) closed = true;
        return;
    }
    row = std::min(row, n - 1);
    switch (b) {
        case Btn::Up:   row = (row + n - 1) % n; break;
        case Btn::Down: row = (row + 1) % n; break;
        case Btn::A:
            if (mode == Mode::Edit) {
                ctx.pendingForm = row;
            } else {
                ctx.deleteApp(row);
                row = std::min(row, std::max(0, (int)ctx.apps->size() - 1));
            }
            break;
        case Btn::B:
        case Btn::Back: closed = true; break;
        default: break;
    }
}

void AppListScreen::draw(const Gfx& g, const Theme& theme) const {
    const int n = (int)ctx.apps->size();
    Panel p = beginPanel(g, theme, mode == Mode::Edit ? "Edit app" : "Delete app", n == 0 ? 1 : std::min(n, 3),
                         mode == Mode::Edit ? "A edit selected app    B back" : "A delete selected app    B back");
    if (n == 0) {
        drawText(g, "No apps yet", g.w / 2, p.rowsTop + (p.rowH - p.th) / 2, theme.foreground, true);
    } else {
        const int sel = std::min(row, n - 1);
        const int visible = std::min(n, 3);
        const int start = std::max(0, std::min(sel - visible / 2, n - visible));
        for (int i = 0; i < visible; ++i) menuRow(g, theme, p, start + i == sel, (*ctx.apps)[start + i].name, i);
    }
    footer(g, p);
}
