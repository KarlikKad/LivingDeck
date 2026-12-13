#include "ui.hpp"

#include "filebrowser.hpp"
#include "installed.hpp"
#include "i18n.hpp"
#include "textfit.hpp"

#include <algorithm>
#include <cctype>
#include <deque>
#include <filesystem>
#include <functional>
#include <unordered_map>

namespace {

int textH(const Gfx& g) { return g.font ? TTF_FontHeight(g.font) : 20; }

float gUiAlpha = 1.f, gBackdropAlpha = 1.f;  // menu open/close transition, set by setUiTransition()
int gUiOffsetY = 0;
bool gShowInputHints = true;
bool gControllerHintMode = false;

struct TextCacheKey {
    SDL_Renderer* renderer;
    TTF_Font* font;
    std::string text;
    Uint32 color;

    bool operator==(const TextCacheKey& other) const {
        return renderer == other.renderer && font == other.font &&
               text == other.text && color == other.color;
    }
};

struct TextCacheKeyHash {
    size_t operator()(const TextCacheKey& key) const {
        size_t hash = std::hash<SDL_Renderer*>{}(key.renderer);
        hash ^= std::hash<TTF_Font*>{}(key.font) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<std::string>{}(key.text) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<Uint32>{}(key.color) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        return hash;
    }
};

struct CachedText {
    SDL_Texture* texture;
    int width;
    int height;
};

constexpr size_t kMaxCachedTextTextures = 512;
std::unordered_map<TextCacheKey, CachedText, TextCacheKeyHash> gTextCache;
std::deque<TextCacheKey> gTextCacheOrder;

Uint32 packedColor(SDL_Color color) {
    return Uint32(color.r) | (Uint32(color.g) << 8) |
           (Uint32(color.b) << 16) | (Uint32(color.a) << 24);
}

bool getTextTexture(const Gfx& g, const std::string& text, SDL_Color color,
                    SDL_Texture*& texture, int& width, int& height) {
    const TextCacheKey key{g.ren, g.font, text, packedColor(color)};
    const auto found = gTextCache.find(key);
    if (found != gTextCache.end()) {
        texture = found->second.texture;
        width = found->second.width;
        height = found->second.height;
        return true;
    }

    SDL_Surface* surface = TTF_RenderUTF8_Blended(g.font, text.c_str(), color);
    if (!surface) return false;
    texture = SDL_CreateTextureFromSurface(g.ren, surface);
    width = surface->w;
    height = surface->h;
    SDL_FreeSurface(surface);
    if (!texture) return false;

    while (gTextCache.size() >= kMaxCachedTextTextures) {
        const auto oldest = gTextCache.find(gTextCacheOrder.front());
        if (oldest != gTextCache.end()) {
            SDL_DestroyTexture(oldest->second.texture);
            gTextCache.erase(oldest);
        }
        gTextCacheOrder.pop_front();
    }
    gTextCache.emplace(key, CachedText{texture, width, height});
    gTextCacheOrder.push_back(key);
    return true;
}

void fill(const Gfx& g, SDL_Rect r, SDL_Color c) {
    r.y += gUiOffsetY;
    const bool fade = gUiAlpha < 0.999f;
    if (fade) SDL_SetRenderDrawBlendMode(g.ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(g.ren, c.r, c.g, c.b, (Uint8)(c.a * gUiAlpha));
    SDL_RenderFillRect(g.ren, &r);
    if (fade) SDL_SetRenderDrawBlendMode(g.ren, SDL_BLENDMODE_NONE);
}

void dim(const Gfx& g) {  // the backdrop covers the whole screen, so it does not slide
    SDL_SetRenderDrawBlendMode(g.ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(g.ren, 0, 0, 0, (Uint8)(210 * gBackdropAlpha));
    SDL_Rect all{0, 0, g.w, g.h};
    SDL_RenderFillRect(g.ren, &all);
    SDL_SetRenderDrawBlendMode(g.ren, SDL_BLENDMODE_NONE);
}

const char* typeLabel(AppType t) {
    if (isCzech()) {
        switch (t) {
            case AppType::Binary: return "Program";
            case AppType::AppImage: return "AppImage";
            case AppType::Flatpak: return "Flatpak";
            case AppType::Snap: return "Snap";
            case AppType::WindowsShortcut: return "Zástupce";
            case AppType::WindowsBatch: return "Příkazový skript";
            case AppType::WindowsPowerShell: return "PowerShell skript";
        }
    }
    switch (t) {
        case AppType::Binary:   return "Binary";
        case AppType::AppImage: return "AppImage";
        case AppType::Flatpak:  return "Flatpak";
        case AppType::Snap:     return "Snap";
        case AppType::WindowsShortcut: return "Shortcut";
        case AppType::WindowsBatch: return "Command script";
        case AppType::WindowsPowerShell: return "PowerShell script";
    }
    return "";
}

#ifdef _WIN32
const AppType kTypes[] = {AppType::Binary, AppType::WindowsShortcut, AppType::WindowsBatch,
                          AppType::WindowsPowerShell};
#else
const AppType kTypes[] = {AppType::Binary, AppType::AppImage, AppType::Flatpak, AppType::Snap};
#endif

}  // namespace

int textHeight(const Gfx& g) { return textH(g); }
void fillRect(const Gfx& g, SDL_Rect r, SDL_Color c) { fill(g, r, c); }
void dimScreen(const Gfx& g) { dim(g); }

void setInputHintMode(bool controller) { gControllerHintMode = controller; }
void setInputHintsEnabled(bool enabled) { gShowInputHints = enabled; }
bool inputHintsEnabled() { return gShowInputHints; }
bool controllerHintMode() { return gControllerHintMode; }

std::string formatInputHint(const std::string& text) {
    if (gControllerHintMode) return text;
    std::string result = text;
    auto replaceAll = [&](const std::string& from, const std::string& to) {
        size_t pos = 0;
        while ((pos = result.find(from, pos)) != std::string::npos) {
            result.replace(pos, from.size(), to);
            pos += to.size();
        }
    };
    auto replaceToken = [&](const std::string& token, const std::string& replacement) {
        size_t pos = 0;
        while ((pos = result.find(token, pos)) != std::string::npos) {
            const auto isWord = [](unsigned char c) { return std::isalnum(c) || c == '_'; };
            const bool leftBoundary = pos == 0 || !isWord(static_cast<unsigned char>(result[pos - 1]));
            const size_t after = pos + token.size();
            const bool rightBoundary = after == result.size() ||
                                       !isWord(static_cast<unsigned char>(result[after]));
            if (leftBoundary && rightBoundary) {
                result.replace(pos, token.size(), replacement);
                pos += replacement.size();
            } else {
                pos += token.size();
            }
        }
    };

    replaceAll("D-pad / arrows", "Arrow keys");
    replaceAll("D-pad / šipky", "Šipky");
    replaceAll("D-pad", "Arrow keys");
    replaceToken("Start", "Enter");
    replaceToken("Back", "Esc");
    replaceToken("A", "Enter");
    replaceToken("B", "Esc");
    replaceToken("X", "F1");
    replaceToken("Y", "F2");
    return result;
}

void drawHint(const Gfx& g, const std::string& text, int maxWidth, int bottomY, bool shadow,
              SDL_Color color, bool keybinds) {
    if (!g.font) return;
    if (keybinds && !gShowInputHints) return;
    const std::vector<std::string> lines =
        fitSegments(g.font, formatInputHint(localizeText(text)), maxWidth, 3);
    const int skip = TTF_FontLineSkip(g.font);
    int y = bottomY - (int)lines.size() * skip;
    for (const auto& l : lines) {
        drawText(g, l, g.w / 2, y, color, true, shadow);
        y += skip;
    }
}

void setUiTransition(float alpha, int offsetY, float backdropAlpha) {
    gUiAlpha = alpha;
    gUiOffsetY = offsetY;
    gBackdropAlpha = backdropAlpha;
}

void drawText(const Gfx& g, const std::string& s, int x, int y, SDL_Color c, bool centerX, bool shadow) {
    if (!g.font || s.empty()) return;
    const std::string localized = localizeText(s);
    auto render = [&](SDL_Color col, int dx, int dy) {
        SDL_Texture* texture = nullptr;
        int width = 0, height = 0;
        if (!getTextTexture(g, localized, col, texture, width, height)) return;
        SDL_Rect d{(centerX ? x - width / 2 : x) + dx, y + gUiOffsetY + dy, width, height};
        SDL_SetTextureAlphaMod(texture, (Uint8)(255 * gUiAlpha));
        SDL_RenderCopy(g.ren, texture, nullptr, &d);
    };
    if (shadow) {  // dark halo so the text stays readable on a wallpaper
        const int offsets[3][2] = {{-1, 1}, {1, 1}, {0, 2}};
        for (const auto& o : offsets) render(SDL_Color{0, 0, 0, 255}, o[0], o[1]);
    }
    render(c, 0, 0);
}

void clearTextCache() {
    for (const auto& entry : gTextCache) SDL_DestroyTexture(entry.second.texture);
    gTextCache.clear();
    gTextCacheOrder.clear();
}

std::vector<std::string> splitArgs(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    bool quotedEmpty = false;
    char q = 0;
    for (char c : s) {
        if (q) {
            if (c == q) q = 0; else cur += c;
        } else if (c == '\'' || c == '"') {
            q = c;
            quotedEmpty = true;
        } else if (c == ' ') {
            if (quotedEmpty || !cur.empty()) { out.push_back(cur); cur.clear(); quotedEmpty = false; }
        } else {
            cur += c;
        }
    }
    if (quotedEmpty || !cur.empty()) out.push_back(cur);
    return out;
}

std::string joinArgs(const std::vector<std::string>& v) {
    std::string out;
    for (const auto& a : v) {
        if (!out.empty()) out += ' ';
        bool quote = a.empty() || a.find_first_of(" '\"") != std::string::npos;
        if (!quote) { out += a; continue; }
        char q = a.find('"') == std::string::npos ? '"' : '\'';
        out += q + a + q;
    }
    return out;
}

// ---------------------------------------------------------------- OnScreenKeyboard

OnScreenKeyboard::OnScreenKeyboard(std::string t, std::string initial, int layoutChoice)
    : title(std::move(t)), value(std::move(initial)) {
    const char* qwerty[] = {"1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm._/", "!@#$%^&*()"};
    const char* qwertz[] = {"1234567890", "qwertzuiop", "asdfghjkl-", "yxcvbnm._/", "!@#$%^&*()"};
    const char* abcd[] = {"1234567890", "abcdefghij", "klmnopqrst", "uvwxyz._/", "!@#$%^&*()"};
    const char** layout = layoutChoice == 1 ? qwertz : (layoutChoice == 2 ? abcd : qwerty);
    for (int i = 0; i < 5; ++i) {
        const char* line = layout[i];
        std::vector<Key> r;
        for (const char* p = line; *p; ++p) r.push_back(Key{std::string(1, *p), *p, 0});
        rows.push_back(r);
    }
    rows.push_back({Key{"Shift", 0, 1}, Key{"Space", 0, 2}, Key{"Back", 0, 3}, Key{"Done", 0, 4}, Key{"Cancel", 0, 5}});
}

void OnScreenKeyboard::backspace() {
    while (!value.empty() && (value.back() & 0xC0) == 0x80) value.pop_back();  // UTF-8 continuation bytes
    if (!value.empty()) value.pop_back();
}

void OnScreenKeyboard::activate() {
    const Key& k = rows[row][col];
    switch (k.kind) {
        case 0: value += shift ? (char)std::toupper((unsigned char)k.ch) : k.ch; break;
        case 1: shift = !shift; break;
        case 2: value += ' '; break;
        case 3: backspace(); break;
        case 4: accepted = finished = true; break;
        case 5: finished = true; break;
    }
}

void OnScreenKeyboard::press(Btn b) {
    const int curSize = (int)rows[row].size();
    switch (b) {
        case Btn::Left:  col = (col + curSize - 1) % curSize; break;
        case Btn::Right: col = (col + 1) % curSize; break;
        case Btn::Up:
        case Btn::Down: {
            int nr = (row + (b == Btn::Up ? (int)rows.size() - 1 : 1)) % (int)rows.size();
            int ns = (int)rows[nr].size();
            col = std::min(ns - 1, col * ns / curSize);
            row = nr;
            break;
        }
        case Btn::A: activate(); break;
        case Btn::B: backspace(); break;
        case Btn::X: value += ' '; break;
        case Btn::Y: shift = !shift; break;
        case Btn::Start: accepted = finished = true; break;
        case Btn::Back: finished = true; break;
    }
}

void OnScreenKeyboard::draw(const Gfx& g) const {
    dim(g);
    const int th = textH(g), kh = th * 2 + 8;
    const int pw = std::min(g.w * 9 / 10, 1300), x0 = (g.w - pw) / 2;
    const int y0 = g.h - (int)rows.size() * kh - th * 3;

    SDL_Rect fld{x0, y0 - kh - th, pw, kh};
    drawText(g, ellipsizeEnd(g.font, title, pw), x0, fld.y - th - 8, SDL_Color{170, 170, 190, 255});
    fill(g, fld, SDL_Color{30, 30, 40, 255});
    drawText(g, ellipsizeStart(g.font, value + "|", pw - 32), x0 + 16, fld.y + (kh - th) / 2);  // the end stays visible

    for (int r = 0; r < (int)rows.size(); ++r) {
        const int cw = pw / (int)rows[r].size();
        for (int c = 0; c < (int)rows[r].size(); ++c) {
            const Key& k = rows[r][c];
            SDL_Rect kr{x0 + c * cw, y0 + r * kh, cw - 6, kh - 6};
            bool focus = (r == row && c == col);
            fill(g, kr, focus ? SDL_Color{70, 90, 160, 255} : SDL_Color{45, 45, 58, 255});
            std::string label = k.label;
            if (k.kind == 0 && shift) label = std::string(1, (char)std::toupper((unsigned char)k.ch));
            if (k.kind == 1 && shift) label = "SHIFT";
            drawText(g, label, kr.x + kr.w / 2, kr.y + (kr.h - th) / 2, SDL_Color{255, 255, 255, 255}, true);
        }
    }
    drawHint(g, controllerHintMode()
                    ? "A type    B backspace    X space    Y shift    Start done    Back cancel"
                    : "Type    Backspace    Space (F1: space)    F2 shift    Enter done    Esc cancel",
             g.w * 9 / 10, g.h - th);
}

// ---------------------------------------------------------------- AppForm

namespace {

// A small folder drawn from rectangles, so no image files are needed.
void drawFolderIcon(const Gfx& g, SDL_Rect box) {
    const int iw = box.w * 11 / 20;
    const int bodyH = iw * 3 / 5, tabW = iw * 2 / 5, tabH = iw / 6;
    const int x0 = box.x + (box.w - iw) / 2;
    const int y0 = box.y + (box.h - (bodyH + tabH)) / 2;
    fill(g, SDL_Rect{x0, y0, tabW, tabH + 1}, SDL_Color{200, 160, 60, 255});
    fill(g, SDL_Rect{x0, y0 + tabH, iw, bodyH}, SDL_Color{225, 180, 70, 255});
    fill(g, SDL_Rect{x0, y0 + tabH + bodyH / 5, iw, bodyH - bodyH / 5}, SDL_Color{250, 210, 100, 255});
}

}  // namespace

AppForm::AppForm(const App& initial, bool isNew_, int keyboardLayout_)
    : app(initial), isNew(isNew_), keyboardLayout(keyboardLayout_) {
    argsText = joinArgs(app.args);
    rows = {0, 1, 2, 3};
    if (!isNew) rows.push_back(5);
    rows.push_back(8);
}

AppForm::~AppForm() = default;

void AppForm::text(const std::string& s) {
    if (picker) picker->text(s);
    else if (osk) osk->text(s);
}

void AppForm::backspace() {
    if (picker) picker->backspace();
    else if (osk) osk->backspace();
}

int AppForm::view() const { return browser ? 2 : picker ? (picker->searching() ? 4 : 3) : osk ? 1 : 0; }

bool AppForm::typing() const { return osk != nullptr || (picker && picker->searching()); }

void AppForm::cycleType(int dir) {
    int idx = 0;
    constexpr int typeCount = sizeof(kTypes) / sizeof(kTypes[0]);
    for (int i = 0; i < typeCount; ++i) if (kTypes[i] == app.type) idx = i;
    app.type = kTypes[(idx + dir + typeCount) % typeCount];
}

void AppForm::openKeyboard(int f, const std::string& title, const std::string& initial) {
    field = f;
    osk = std::make_unique<OnScreenKeyboard>(title, initial, keyboardLayout);
}

void AppForm::save() {
    if (app.name.empty() || app.target.empty()) {
        message = "Name and target are required";
        return;
    }
    app.args = splitArgs(argsText);
    result = Result::Saved;
}

void AppForm::press(Btn b) {
    if (browser) {
        browser->press(b);
        if (browser->finished) {
            if (browser->accepted) {
                app.target = browser->path;
                if (app.name.empty()) app.name = std::filesystem::path(browser->path).stem().string();
            }
            browser.reset();
        }
        return;
    }
    if (picker) {
        picker->press(b);
        if (picker->finished) {
            if (picker->browseRequested) {  // "Y: browse files" in the commands list
                picker.reset();
                browser = std::make_unique<FileBrowser>(FileBrowser::Kind::Executable, app.target);
                return;
            }
            if (picker->accepted && !picker->chosen.empty()) {
                const InstalledApp& pick = picker->chosen[0];
                app.target = pick.target;
                if (app.name.empty()) app.name = pick.name;
                if (argsText.empty()) argsText = joinArgs(pick.args);
                if (!pick.icon.empty()) app.icon = pick.icon;
            }
            picker.reset();
        }
        return;
    }
    if (osk) {
        osk->press(b);
        if (osk->finished) {
            if (osk->accepted) {
                if (field == 0) app.name = osk->value;
                else if (field == 2) app.target = osk->value;
                else if (field == 3) argsText = osk->value;
            }
            osk.reset();
        }
        return;
    }
    message.clear();
    const int id = rows[row];
    switch (b) {
        case Btn::Up:
        case Btn::Down:
            row = (row + (b == Btn::Up ? (int)rows.size() - 1 : 1)) % (int)rows.size();
            targetPart = buttonPart = 0;
            break;
        case Btn::Left:
        case Btn::Right: {
            const int dir = (b == Btn::Right) ? 1 : -1;
            if (id == 1) cycleType(dir);
            else if (id == 2) targetPart = dir > 0 ? 1 : 0;                  // text field <-> icon button
            else if (id == 8) buttonPart = dir > 0 ? 1 : 0;                   // Save <-> Cancel
            break;
        }
        case Btn::A:
            if (id == 0) openKeyboard(0, "Name", app.name);
            else if (id == 1) cycleType(1);
            else if (id == 2 && targetPart == 1 && app.type == AppType::AppImage)
                browser = std::make_unique<FileBrowser>(FileBrowser::Kind::AppImage, app.target);
#ifdef _WIN32
            else if (id == 2 && targetPart == 1 && app.type == AppType::WindowsShortcut)
                browser = std::make_unique<FileBrowser>(FileBrowser::Kind::WindowsShortcut, app.target);
            else if (id == 2 && targetPart == 1 && app.type == AppType::WindowsBatch)
                browser = std::make_unique<FileBrowser>(FileBrowser::Kind::WindowsBatch, app.target);
            else if (id == 2 && targetPart == 1 && app.type == AppType::WindowsPowerShell)
                browser = std::make_unique<FileBrowser>(FileBrowser::Kind::WindowsPowerShell, app.target);
#endif
            else if (id == 2 && targetPart == 1 && app.type == AppType::Binary)  // commands found in $PATH
                picker = std::make_unique<InstalledPicker>(false, scanPathExecutables(), 0, keyboardLayout, true);
            else if (id == 2 && targetPart == 1)                                 // installed Flatpaks / Snaps
                picker = std::make_unique<InstalledPicker>(false, scanInstalledApps(),
                                                           app.type == AppType::Snap ? 3 : 2, keyboardLayout);
            else if (id == 2) openKeyboard(2, "Target (file path, Flatpak app id or Snap name)", app.target);
            else if (id == 3) openKeyboard(3, "Arguments (use quotes around values with spaces)", argsText);
            else if (id == 5) result = Result::Deleted;
            else if (buttonPart == 0) save();
            else result = Result::Cancelled;
            break;
        case Btn::B:
        case Btn::Back: result = Result::Cancelled; break;
        default: break;
    }
}

void AppForm::draw(const Gfx& g) const {
    if (browser) { browser->draw(g); return; }
    if (picker) { picker->draw(g); return; }
    if (osk) { osk->draw(g); return; }
    dim(g);
    const SDL_Color base{40, 40, 52, 255}, hi{70, 90, 160, 255}, white{255, 255, 255, 255};
    const int th = textH(g), rowH = th * 2;
    const int pw = std::min(g.w * 8 / 10, 1100), x = (g.w - pw) / 2;
    const int y = g.h / 2 - (int)rows.size() * rowH / 2;
    drawText(g, isNew ? "Add app" : "Edit app", g.w / 2, y - rowH - th, white, true);

    for (int i = 0; i < (int)rows.size(); ++i) {
        const int id = rows[i];
        const bool focusRow = (i == row);
        SDL_Rect r{x, y + i * rowH, pw, rowH - 6};

        if (id == 8) {  // Save and Cancel: two small buttons on one line
            const int bw = th * 6, gap = th, total = bw * 2 + gap;
            const char* names[2] = {"Save", "Cancel"};
            for (int k = 0; k < 2; ++k) {
                SDL_Rect br{g.w / 2 - total / 2 + k * (bw + gap), r.y, bw, r.h};
                fill(g, br, focusRow && buttonPart == k ? hi : base);
                drawText(g, names[k], br.x + br.w / 2, br.y + (br.h - th) / 2, white, true);
            }
            continue;
        }

        const bool folder = (id == 2);  // the Target line has an icon button for every entry type
        SDL_Rect field{r.x, r.y, folder ? pw - r.h - 8 : pw, r.h};  // leave room for the folder icon
        fill(g, field, focusRow && !(folder && targetPart == 1) ? hi : base);
        std::string label, value;
        switch (id) {
            case 0: label = "Name"; value = app.name; break;
            case 1: label = "Type"; value = std::string("<  ") + typeLabel(app.type) + "  >"; break;
            case 2: label = "Target"; value = app.target; break;
            case 3: label = "Arguments"; value = argsText; break;
            default: label = "Delete"; break;
        }
        drawText(g, label, field.x + 20, field.y + (field.h - th) / 2);
        if (!value.empty()) {
            const int room = field.w - pw / 4 - 20;  // long values are shortened to stay inside the field
            const std::string shown = (id == 2) ? ellipsizeStart(g.font, value, room) : ellipsizeEnd(g.font, value, room);
            drawText(g, shown, field.x + pw / 4, field.y + (field.h - th) / 2, SDL_Color{200, 210, 255, 255});
        }
        if (folder) {
            SDL_Rect icon{r.x + pw - r.h, r.y, r.h, r.h};
            fill(g, icon, focusRow && targetPart == 1 ? hi : base);
            drawFolderIcon(g, icon);  // same icon for every type; what it opens depends on the type
        }
    }
    if (!message.empty())
        drawText(g, message, g.w / 2, y + (int)rows.size() * rowH + th / 2, SDL_Color{255, 120, 120, 255}, true);
#ifdef _WIN32
    if (app.type == AppType::WindowsPowerShell)
        drawHint(g, "Tip: use Start-Process -Wait so LivingDeck waits for the app to close",
                 g.w * 9 / 10, g.h - th * 2, false, SDL_Color{150, 150, 170, 255}, false);
    else if (app.type == AppType::WindowsBatch)
        drawHint(g, "Tip: use start /wait or run the program directly so LivingDeck waits for it",
                 g.w * 9 / 10, g.h - th * 2, false, SDL_Color{150, 150, 170, 255}, false);
#endif
    drawHint(g, "A select    Left/Right change option    B cancel", g.w * 9 / 10, g.h - th);
}
