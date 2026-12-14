#include "installed.hpp"

#include "i18n.hpp"
#include "textfit.hpp"

#ifndef _WIN32
#include <unistd.h>
#endif

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#endif

namespace fs = std::filesystem;

namespace {

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) ++a;
    while (b > a && std::isspace((unsigned char)s[b - 1])) --b;
    return s.substr(a, b - a);
}

std::string lower(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

// Splits an Exec line and drops the field codes (%f, %U, ...), which only matter for file managers.
std::vector<std::string> execTokens(const std::string& exec) {
    std::vector<std::string> out;
    for (const std::string& tok : splitArgs(exec)) {
        std::string cleaned;
        bool hadCode = false;
        for (size_t i = 0; i < tok.size(); ++i) {
            if (tok[i] == '%' && i + 1 < tok.size()) {
                if (tok[i + 1] == '%') cleaned += '%';
                else hadCode = true;
                ++i;  // skip the code letter
            } else {
                cleaned += tok[i];
            }
        }
        if (cleaned.empty() && !tok.empty()) continue;           // the token was only a field code
        if (hadCode && cleaned.back() == '=') continue;          // e.g. "--file=%f" with nothing to fill in
        out.push_back(cleaned);
    }
    return out;
}

bool contains(const std::string& haystack, const std::string& needle) {
    return needle.empty() || lower(haystack).find(needle) != std::string::npos;
}

const char* filterLabel(int f) {
    switch (f) {
        case 0: return "Apps";
        case 2: return "Flatpak";
        case 3: return "Snap";
        default: return "All";
    }
}

const char* tagFor(AppType t) {
    switch (t) {
        case AppType::Flatpak: return "Flatpak";
        case AppType::Snap: return "Snap";
        case AppType::AppImage: return "AppImage";
        default: return "App";
    }
}

}  // namespace

bool parseDesktopFile(const std::string& path, DesktopSource source, InstalledApp& out) {
    std::ifstream in(path);
    if (!in) return false;
    std::string line, name, exec, type, icon;
    bool noDisplay = false, hidden = false, terminal = false, inEntry = false, seenEntry = false;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        if (line[0] == '[') {
            if (inEntry) break;  // only the main [Desktop Entry] group matters
            inEntry = (line == "[Desktop Entry]");
            seenEntry = seenEntry || inEntry;
            continue;
        }
        if (!inEntry) continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trim(line.substr(0, eq)), val = trim(line.substr(eq + 1));
        if (key == "Name") name = val;
        else if (key == "Exec") exec = val;
        else if (key == "Type") type = val;
        else if (key == "Icon") icon = val;
        else if (key == "NoDisplay") noDisplay = lower(val) == "true";
        else if (key == "Hidden") hidden = lower(val) == "true";
        else if (key == "Terminal") terminal = lower(val) == "true";
    }
    if (!seenEntry || type != "Application" || name.empty() || exec.empty() || noDisplay || hidden || terminal)
        return false;

    const std::string stem = fs::path(path).stem().string();
    out = InstalledApp{name, AppType::Binary, "", {}, "", icon};
    std::vector<std::string> tokens = execTokens(exec);

    if (source == DesktopSource::Flatpak) {
        out.type = AppType::Flatpak;
        out.target = stem;  // exported files are named after the Flatpak app id
        return !out.target.empty();
    }
    if (source == DesktopSource::Snap) {
        out.type = AppType::Snap;
        for (size_t i = 0; i < tokens.size(); ++i) {
            if (tokens[i].rfind("/snap/bin/", 0) == 0) {
                out.target = tokens[i].substr(10);
                out.args.assign(tokens.begin() + i + 1, tokens.end());
                break;
            }
        }
        if (out.target.empty()) {  // fall back to the file name: <snap>_<app>.desktop
            const size_t us = stem.find('_');
            if (us == std::string::npos) out.target = stem;
            else {
                const std::string snap = stem.substr(0, us), app = stem.substr(us + 1);
                out.target = (app == snap) ? snap : snap + "." + app;
            }
        }
        return !out.target.empty();
    }
    if (tokens.empty() || tokens[0].empty()) return false;
    out.type = AppType::Binary;
    out.target = tokens[0];
    out.args.assign(tokens.begin() + 1, tokens.end());
    return true;
}

std::vector<InstalledApp> scanPathExecutables() {
    std::vector<InstalledApp> result;
    const char* pathEnv = getenv("PATH");
    if (!pathEnv) return result;
    const std::string path = pathEnv;
    std::set<std::string> seenDirs, seenNames;
#ifdef _WIN32
    const char separator = ';';
#else
    const char separator = ':';
#endif
    size_t start = 0;
    while (start <= path.size()) {
        size_t end = path.find(separator, start);
        if (end == std::string::npos) end = path.size();
        const std::string dir = path.substr(start, end - start);
        start = end + 1;
        if (dir.empty() || !seenDirs.insert(dir).second) continue;
#ifndef _WIN32
        if (dir[0] != '/') continue;
#endif
        std::error_code ec;
        fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), endIt;
        for (; !ec && it != endIt; it.increment(ec)) {
            const std::string name = it->path().filename().string();
            if (name.empty() || name[0] == '.') continue;
            std::error_code e2;
            if (!it->is_regular_file(e2)) continue;                  // symlinks to files count
#ifdef _WIN32
            if (lower(it->path().extension().string()) != ".exe" &&
                lower(it->path().extension().string()) != ".com") continue;
#else
            if (access(it->path().c_str(), X_OK) != 0) continue;
#endif
            if (!seenNames.insert(name).second) continue;            // earlier $PATH entry wins
            result.push_back(InstalledApp{name, AppType::Binary, name, {}, dir});
        }
    }
    std::sort(result.begin(), result.end(),
              [](const InstalledApp& a, const InstalledApp& b) { return lower(a.name) < lower(b.name); });
    return result;
}

std::vector<InstalledApp> scanInstalledApps() {
#ifdef _WIN32
    std::vector<InstalledApp> result = scanPathExecutables();
    auto utf8 = [](const std::wstring& value) {
        if (value.empty()) return std::string{};
        int size = WideCharToMultiByte(CP_UTF8, 0, value.c_str(), -1, nullptr, 0, nullptr, nullptr);
        std::string out(static_cast<size_t>(size), '\0');
        WideCharToMultiByte(CP_UTF8, 0, value.c_str(), -1, out.data(), size, nullptr, nullptr);
        out.pop_back();
        return out;
    };
    const HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool uninitializeCom = SUCCEEDED(comResult);
    if (SUCCEEDED(comResult) || comResult == RPC_E_CHANGED_MODE) {
        for (REFKNOWNFOLDERID folder : {FOLDERID_Programs, FOLDERID_CommonPrograms}) {
            PWSTR folderPath = nullptr;
            if (FAILED(SHGetKnownFolderPath(folder, KF_FLAG_DEFAULT, nullptr, &folderPath))) continue;
            std::error_code ec;
            fs::recursive_directory_iterator it(fs::path(folderPath),
                fs::directory_options::skip_permission_denied, ec), end;
            CoTaskMemFree(folderPath);
            for (; !ec && it != end; it.increment(ec)) {
                if (lower(it->path().extension().string()) != ".lnk") continue;
                IShellLinkW* link = nullptr;
                if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                            IID_IShellLinkW, reinterpret_cast<void**>(&link)))) continue;
                IPersistFile* file = nullptr;
                if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&file)))) {
                    if (SUCCEEDED(file->Load(it->path().c_str(), STGM_READ))) {
                        wchar_t target[MAX_PATH]{}, description[256]{}, arguments[1024]{};
                        wchar_t iconLocation[MAX_PATH]{};
                        int iconIndex = 0;
                        WIN32_FIND_DATAW data{};
                        if (SUCCEEDED(link->GetPath(target, MAX_PATH, &data, SLGP_RAWPATH)) && target[0]) {
                            link->GetDescription(description, 256);
                            link->GetArguments(arguments, 1024);
                            link->GetIconLocation(iconLocation, MAX_PATH, &iconIndex);
                            std::vector<std::string> args;
                            if (arguments[0]) args.push_back(utf8(arguments));
                            const std::string name = description[0] ? utf8(description) : it->path().stem().string();
                            const std::string icon = iconLocation[0]
                                ? "windows-resource-icon:" + std::to_string(iconIndex) + ":" +
                                      utf8(iconLocation)
                                : std::string{};
                            result.push_back(InstalledApp{name, AppType::Binary, utf8(target),
                                                          std::move(args), "Start Menu", icon});
                        }
                    }
                    file->Release();
                }
                link->Release();
            }
        }
    }
    if (uninitializeCom) CoUninitialize();
    std::sort(result.begin(), result.end(),
              [](const InstalledApp& a, const InstalledApp& b) { return lower(a.name) < lower(b.name); });
    return result;
#else
    const char* homeEnv = getenv("HOME");
    const std::string home = homeEnv ? homeEnv : "";
    const std::vector<std::pair<std::string, DesktopSource>> dirs = {
        {"/usr/share/applications", DesktopSource::Native},
        {"/usr/local/share/applications", DesktopSource::Native},
        {home + "/.local/share/applications", DesktopSource::Native},
        {"/var/lib/flatpak/exports/share/applications", DesktopSource::Flatpak},
        {home + "/.local/share/flatpak/exports/share/applications", DesktopSource::Flatpak},
        {"/var/lib/snapd/desktop/applications", DesktopSource::Snap},
    };
    std::set<std::pair<int, std::string>> seen;
    std::vector<InstalledApp> result;
    for (const auto& d : dirs) {
        std::error_code ec;
        if (!fs::is_directory(d.first, ec)) continue;
        fs::directory_iterator it(d.first, fs::directory_options::skip_permission_denied, ec), end;
        for (; !ec && it != end; it.increment(ec)) {
            if (it->path().extension() != ".desktop") continue;
            InstalledApp app;
            if (!parseDesktopFile(it->path().string(), d.second, app)) continue;
            if (!seen.insert({(int)app.type, app.target}).second) continue;  // user + system copies
            result.push_back(std::move(app));
        }
    }
    std::sort(result.begin(), result.end(),
              [](const InstalledApp& a, const InstalledApp& b) { return lower(a.name) < lower(b.name); });
    return result;
#endif
}

// ---------------------------------------------------------------- InstalledPicker

InstalledPicker::InstalledPicker(bool multi_, std::vector<InstalledApp> items, int onlyType, int keyboardLayout_,
                                 bool allowBrowse_)
    : multi(multi_), lockFilter(onlyType >= 0), filter(onlyType), keyboardLayout(keyboardLayout_),
      allowBrowse(allowBrowse_), all(std::move(items)) {
    checked.assign(all.size(), 0);
    refilter();
}

void InstalledPicker::refilter() {
    shown.clear();
    for (int i = 0; i < (int)all.size(); ++i) {
        if (filter >= 0 && (int)all[i].type != filter) continue;
        if (!contains(all[i].name, query) && !contains(all[i].target, query)) continue;
        shown.push_back(i);
    }
    sel = shown.empty() ? 0 : std::min(sel, (int)shown.size() - 1);
}

void InstalledPicker::text(const std::string& s) {
    if (search) { search->text(s); return; }
    query += lower(s);
    sel = 0;
    refilter();
}

void InstalledPicker::backspace() {
    if (search) { search->backspace(); return; }
    if (query.empty()) return;
    while (!query.empty() && (query.back() & 0xC0) == 0x80) query.pop_back();
    if (!query.empty()) query.pop_back();
    sel = 0;
    refilter();
}

void InstalledPicker::press(Btn b) {
    if (search) {
        search->press(b);
        if (search->finished) {
            if (search->accepted) { query = lower(search->value); sel = 0; refilter(); }
            search.reset();
        }
        return;
    }
    const int n = (int)shown.size();
    switch (b) {
        case Btn::Up:    if (n) sel = std::max(0, sel - 1); break;
        case Btn::Down:  if (n) sel = std::min(n - 1, sel + 1); break;
        case Btn::Left:  if (n) sel = std::max(0, sel - 8); break;
        case Btn::Right: if (n) sel = std::min(n - 1, sel + 8); break;
        case Btn::A:
            if (!n) break;
            if (multi) {
                checked[shown[sel]] = !checked[shown[sel]];
            } else {
                chosen.push_back(all[shown[sel]]);
                accepted = finished = true;
            }
            break;
        case Btn::Start:
            if (!multi) break;
            for (size_t i = 0; i < all.size(); ++i) if (checked[i]) chosen.push_back(all[i]);
            if (chosen.empty() && n) chosen.push_back(all[shown[sel]]);  // nothing ticked: take the highlighted one
            accepted = !chosen.empty();
            finished = true;
            break;
        case Btn::X:
            search = std::make_unique<OnScreenKeyboard>("Search", query, keyboardLayout);
            break;
        case Btn::Y:
            if (multi && !lockFilter) {
                const int order[] = {-1, 0, 2, 3};
                int idx = 0;
                for (int i = 0; i < 4; ++i) if (order[i] == filter) idx = i;
                filter = order[(idx + 1) % 4];
                sel = 0;
                refilter();
            } else if (allowBrowse) {
                browseRequested = true;
                finished = true;
            }
            break;
        case Btn::B:
        case Btn::Back: finished = true; break;
        default: break;
    }
}

void InstalledPicker::draw(const Gfx& g) const {
    if (search) { search->draw(g); return; }
    dimScreen(g);
    const SDL_Color white{255, 255, 255, 255}, grey{150, 150, 170, 255};
    const SDL_Color hi{70, 90, 160, 255}, base{40, 40, 52, 255};
    const int th = textHeight(g), rowH = th * 3 / 2 + 6;
    const int pw = std::min(g.w * 8 / 10, 1100), x = (g.w - pw) / 2;
    const int barY = th * 3 + 4;
    const int top = barY + rowH + 8;
    const int visible = std::max(3, (g.h - top - th * 4) / rowH);
    const int count = (int)shown.size();
    const int first = std::max(0, std::min(sel - visible / 2, count - visible));
    int ticked = 0;
    for (char c : checked) ticked += c ? 1 : 0;

    drawText(g, multi ? "Add from installed apps" : "Choose from the list", g.w / 2, th, white, true);
    std::string sub = multi ? std::to_string(ticked) + " selected    showing: " + filterLabel(filter) : std::string();
    sub += std::string(sub.empty() ? "" : "    ") + std::to_string(count) + " found";
    drawText(g, localizeText(sub), g.w / 2, th * 2 + 4, grey, true);

    SDL_Rect bar{x, barY, pw, rowH - 4};  // search bar: always visible, X or typing fills it
    fillRect(g, bar, SDL_Color{24, 24, 34, 255});
    drawText(g, "Search", bar.x + 16, bar.y + (bar.h - th) / 2, grey);
    drawText(g, query.empty() ? std::string("type to search, or press X") : query + "|", bar.x + th * 5,
             bar.y + (bar.h - th) / 2, query.empty() ? SDL_Color{105, 105, 125, 255} : white);
    if (count == 0) drawText(g, "Nothing found (X to change the search)", g.w / 2, top + th, grey, true);

    const int boxSize = rowH / 2;
    const int tagX = pw - th * 9;  // right-hand column: type tag or folder
    for (int i = 0; i < visible && first + i < count; ++i) {
        const int idx = shown[first + i];
        const InstalledApp& a = all[idx];
        SDL_Rect r{x, top + i * rowH, pw, rowH - 4};
        fillRect(g, r, first + i == sel ? hi : base);
        int tx = r.x + 16;
        if (multi) {
            SDL_Rect box{r.x + 16, r.y + (r.h - boxSize) / 2, boxSize, boxSize};
            fillRect(g, box, white);
            fillRect(g, SDL_Rect{box.x + 3, box.y + 3, box.w - 6, box.h - 6},
                     checked[idx] ? SDL_Color{90, 200, 120, 255} : SDL_Color{30, 30, 40, 255});
            tx = box.x + box.w + 16;
        }
        const int avail = tagX - (tx - r.x) - 16;
        drawText(g, ellipsizeEnd(g.font, a.name, avail), tx, r.y + (r.h - th) / 2, white);
        const std::string tag = a.detail.empty() ? std::string(tagFor(a.type)) : ellipsizeStart(g.font, a.detail, th * 8);
        drawText(g, tag, r.x + tagX, r.y + (r.h - th) / 2, grey);
    }
    std::string hint = multi ? "A tick    Start (F3) add ticked    X search    Y filter    Left/Right page    Back cancel"
                             : "A choose    X search    Left/Right page";
    if (!multi && allowBrowse) hint += "    Y browse files";
    if (!multi) hint += "    Back cancel";
    drawHint(g, hint, g.w * 9 / 10, g.h - th);
}
