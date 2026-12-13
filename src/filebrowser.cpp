#include "filebrowser.hpp"

#include "textfit.hpp"

#ifndef _WIN32
#include <unistd.h>
#endif

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>

namespace fs = std::filesystem;

namespace {

std::string lower(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

bool endsWithNoCase(const std::string& s, const std::string& suffix) {
    return s.size() >= suffix.size() && lower(s.substr(s.size() - suffix.size())) == suffix;
}

bool isImageName(const std::string& name) {
    for (const char* ext : {".png", ".jpg", ".jpeg", ".bmp", ".gif", ".webp"})
        if (endsWithNoCase(name, ext)) return true;
    return false;
}

std::string homeDir() {
#ifdef _WIN32
    const char* h = getenv("USERPROFILE");
    return (h && *h) ? h : "C:\\";
#else
    const char* h = getenv("HOME");
    return (h && *h) ? h : "/";
#endif
}

std::string lastDir;  // remembered between openings

}  // namespace

FileBrowser::FileBrowser(Kind k, const std::string& startPath) : kind(k) {
    std::error_code ec;
    fs::path start;
    if (startPath.find('/') != std::string::npos || startPath.find('\\') != std::string::npos) {
        fs::path p = startPath;
        start = fs::is_directory(p, ec) ? p : p.parent_path();
    }
    if (start.empty() || !fs::is_directory(start, ec)) start = lastDir.empty() ? homeDir() : lastDir;
    load(start.string());
}

void FileBrowser::load(const std::string& dirPath) {
    std::error_code ec;
    fs::path p = fs::weakly_canonical(fs::path(dirPath), ec);
    if (ec || !fs::is_directory(p, ec)) return;  // stay where we are
    dir = p.string();
    lastDir = dir;
    items.clear();
    if (p != p.root_path()) items.push_back(Item{"..", true});

    std::vector<Item> dirs, files;
    fs::directory_iterator it(p, fs::directory_options::skip_permission_denied, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (!showHidden && !name.empty() && name[0] == '.') continue;
        std::error_code e2;
        if (it->is_directory(e2)) {
            dirs.push_back(Item{name, true});
            continue;
        }
        if (!it->is_regular_file(e2)) continue;
        bool ok = showAll;
        if (!ok && kind != Kind::Folder) {
            if (kind == Kind::AppImage) ok = endsWithNoCase(name, ".appimage");
            else if (kind == Kind::Image) ok = isImageName(name);
#ifdef _WIN32
            else if (kind == Kind::WindowsShortcut) ok = endsWithNoCase(name, ".lnk");
            else if (kind == Kind::WindowsBatch)
                ok = endsWithNoCase(name, ".cmd") || endsWithNoCase(name, ".bat");
            else if (kind == Kind::WindowsPowerShell) ok = endsWithNoCase(name, ".ps1");
#endif
            else {
#ifdef _WIN32
                ok = endsWithNoCase(name, ".exe") || endsWithNoCase(name, ".com") ||
                     endsWithNoCase(name, ".lnk") || endsWithNoCase(name, ".cmd") ||
                     endsWithNoCase(name, ".bat") || endsWithNoCase(name, ".ps1");
#else
                ok = access(it->path().c_str(), X_OK) == 0;
#endif
            }
        }
        if (ok) files.push_back(Item{name, false});
    }
    auto byName = [](const Item& a, const Item& b) { return lower(a.name) < lower(b.name); };
    std::sort(dirs.begin(), dirs.end(), byName);
    std::sort(files.begin(), files.end(), byName);
    items.insert(items.end(), dirs.begin(), dirs.end());
    items.insert(items.end(), files.begin(), files.end());
    sel = 0;
}

void FileBrowser::goUp() {
    fs::path p(dir);
    if (p == p.root_path()) return;
    const std::string from = p.filename().string();
    load(p.parent_path().string());
    for (int i = 0; i < (int)items.size(); ++i) {
        if (items[i].name == from) { sel = i; break; }  // keep the folder we came from selected
    }
}

void FileBrowser::press(Btn b) {
    const int n = (int)items.size();
    switch (b) {
        case Btn::Up:    if (n) sel = std::max(0, sel - 1); break;
        case Btn::Down:  if (n) sel = std::min(n - 1, sel + 1); break;
        case Btn::Left:  if (n) sel = std::max(0, sel - 8); break;
        case Btn::Right: if (n) sel = std::min(n - 1, sel + 8); break;
        case Btn::A:
            if (n == 0) break;
            if (items[sel].name == "..") goUp();
            else if (items[sel].isDir && kind == Kind::Folder) {
                path = (fs::path(dir) / items[sel].name).string();
                accepted = finished = true;
            } else if (items[sel].isDir) load((fs::path(dir) / items[sel].name).string());
            else if (kind == Kind::Folder) {
                path = (fs::path(dir) / items[sel].name).string();
                accepted = finished = true;
            } else {
                path = (fs::path(dir) / items[sel].name).string();
                accepted = finished = true;
            }
            break;
        case Btn::B: goUp(); break;
        case Btn::X: showHidden = !showHidden; load(dir); break;
        case Btn::Y: showAll = !showAll; load(dir); break;
        case Btn::Back: finished = true; break;
        default: break;
    }
}

void FileBrowser::draw(const Gfx& g) const {
    dimScreen(g);
    const SDL_Color white{255, 255, 255, 255}, grey{150, 150, 170, 255};
    const int th = textHeight(g), rowH = th * 3 / 2 + 6;
    const int pw = std::min(g.w * 8 / 10, 1100), x = (g.w - pw) / 2;
    const int top = th * 4;
    const int visible = std::max(3, (g.h - top - th * 4) / rowH);
    const int count = (int)items.size();
    const int first = std::max(0, std::min(sel - visible / 2, count - visible));

    drawText(g, kind == Kind::AppImage ? "Choose an AppImage" :
                   kind == Kind::Image ? "Choose an image" :
                   kind == Kind::Folder ? "Choose a folder" :
                   kind == Kind::WindowsShortcut ? "Choose a shortcut" :
                   kind == Kind::WindowsBatch ? "Choose a command script" :
                   kind == Kind::WindowsPowerShell ? "Choose a PowerShell script" : "Choose a program",
             g.w / 2, th, white, true);

    std::string shown = dir;  // shorten long paths from the left, on a character boundary
    const size_t maxChars = (size_t)std::max(8, pw / std::max(1, th / 2));
    if (shown.size() > maxChars) {
        size_t cut = shown.size() - (maxChars - 3);
        while (cut < shown.size() && (shown[cut] & 0xC0) == 0x80) ++cut;
        shown = "..." + shown.substr(cut);
    }
    drawText(g, shown, g.w / 2, th * 2 + 4, grey, true);

    if (count == 0) drawText(g, "Nothing to show here (X: hidden files, Y: all files)", g.w / 2, top + th, grey, true);
    for (int i = 0; i < visible && first + i < count; ++i) {
        const Item& item = items[first + i];
        SDL_Rect r{x, top + i * rowH, pw, rowH - 4};
        fillRect(g, r, first + i == sel ? SDL_Color{70, 90, 160, 255} : SDL_Color{40, 40, 52, 255});
        drawText(g, ellipsizeEnd(g.font, item.isDir ? item.name + "/" : item.name, pw - 32), r.x + 16, r.y + (r.h - th) / 2,
                 item.isDir ? SDL_Color{150, 200, 255, 255} : white);
    }
    drawHint(g, std::string("A open/choose    B up    Left/Right page    X hidden: ") + (showHidden ? "on" : "off") +
                    "    Y all files: " + (showAll ? "on" : "off") + "    Back cancel", g.w * 9 / 10, g.h - th);
}
