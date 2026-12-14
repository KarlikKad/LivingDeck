// Fullscreen launcher: tile grid, gamepad/keyboard navigation, in-app add/edit/delete.
// Grid:  D-pad / left stick / arrows = move, A / Enter = launch,
//        Y / F2 = edit selected, F5 = reload config, Back (Select) / Esc = quit.
#include <SDL.h>
#include <SDL_image.h>
#include <SDL_ttf.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cmath>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <fstream>
#include <filesystem>
#include <future>
#include <memory>
#include <set>
#include <string>
#include <vector>

#ifndef _WIN32
#include <unistd.h>
#else
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <shobjidl.h>
#endif

#include "config.hpp"
#include "i18n.hpp"
#include "icons.hpp"
#include "launch.hpp"
#include "nav.hpp"
#include "screens.hpp"
#include "settings.hpp"
#include "theme_loader.hpp"
#include "textfit.hpp"
#include "updater.hpp"
#include "wallpaper.hpp"
#include "ui.hpp"

struct Layout { int cols, tileW, tileH, gap, x0, topPad; bool twoRows = false; };

static std::vector<SDL_GameController*> pads;
static std::vector<SDL_Joystick*> rawPads;

static bool isOpen(SDL_JoystickID id) {
    for (auto* controller : pads) {
        if (SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller)) == id) return true;
    }
    for (auto* joystick : rawPads) {
        if (SDL_JoystickInstanceID(joystick) == id) return true;
    }
    return false;
}

static void openControllerDevice(int index, bool verbose = false) {
    if (index < 0 || index >= SDL_NumJoysticks()) return;
    const SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(index);
    if (id < 0 || isOpen(id)) return;

    if (SDL_IsGameController(index)) {
        SDL_GameController* controller = SDL_GameControllerOpen(index);
        if (controller) {
            pads.push_back(controller);
        } else if (verbose) {
            fprintf(stderr, "[controller] Could not open mapped controller %d: %s\n",
                    index, SDL_GetError());
        }
        return;
    }

    // Older SDL builds may not have a mapping for PlayStation or generic pads.
    SDL_Joystick* joystick = SDL_JoystickOpen(index);
    if (joystick) {
        rawPads.push_back(joystick);
    } else if (verbose) {
        fprintf(stderr, "[controller] Could not open raw joystick %d: %s\n",
                index, SDL_GetError());
    }
}

static void openAllPads(bool verbose = false) {
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        openControllerDevice(i, verbose);
    }
}

static SDL_Color foregroundFor(SDL_Color tile) {
    const int luminance = (299 * tile.r + 587 * tile.g + 114 * tile.b) / 1000;
    return luminance >= 150 ? SDL_Color{28, 32, 43, 255}
                            : SDL_Color{245, 245, 248, 255};
}

static SDL_Color mutedFor(SDL_Color foreground) {
    return foreground.r < 128 ? SDL_Color{82, 88, 102, 255}
                              : SDL_Color{190, 194, 207, 255};
}

static SDL_Rect settingsButtonRect(int w) {
    return SDL_Rect{w - 76, 20, 56, 56};
}

static void drawGearButton(SDL_Renderer* ren, const Theme& theme, int w, bool active) {
    const SDL_Rect r = settingsButtonRect(w);
    const int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
    const int points = 32;
    const double pi = 3.14159265358979323846;
    const int outer = 22, inner = 17;
    SDL_Color fg = active ? theme.accent : theme.foreground;
    SDL_SetRenderDrawColor(ren, fg.r, fg.g, fg.b, 255);

    // A crisp, symmetric cog silhouette: eight square-ish teeth and a central bore.
    SDL_Point outline[points + 1];
    for (int i = 0; i < points; ++i) {
        const double a = (2.0 * pi * i / points) - pi / 2.0;
        const int radius = (i % 4 == 0 || i % 4 == 1) ? outer : inner;
        outline[i] = SDL_Point{cx + (int)std::lround(std::cos(a) * radius),
                               cy + (int)std::lround(std::sin(a) * radius)};
    }
    outline[points] = outline[0];
    SDL_RenderDrawLines(ren, outline, points + 1);

    // Smooth circular center hole.
    const int hole = 7;
    SDL_Point ring[33];
    for (int i = 0; i < 32; ++i) {
        const double a = 2.0 * pi * i / 32.0;
        ring[i] = SDL_Point{cx + (int)std::lround(std::cos(a) * hole),
                            cy + (int)std::lround(std::sin(a) * hole)};
    }
    ring[32] = ring[0];
    SDL_RenderDrawLines(ren, ring, 33);
}

static SDL_Color colorFor(const std::string& s) {
    size_t h = std::hash<std::string>{}(s);
    return SDL_Color{ Uint8(40 + (h & 0x5F)), Uint8(40 + ((h >> 8) & 0x5F)),
                      Uint8(40 + ((h >> 16) & 0x5F)), 255 };
}

static Layout makeLayout(int w, int h, bool twoRows) {
    Layout L;
    if (twoRows) {  // two square rows fill the space between the gear button and the hint line
        L.twoRows = true;
        L.gap = std::max(8, h / 40);
        L.topPad = h / 8;
        L.tileH = std::max(64, (h - L.topPad - h / 8 - L.gap) / 2);
        L.tileW = L.tileH;
        L.x0 = w / 12;
        L.cols = 1;
        return L;
    }
    L.tileH = h / 4;
    L.tileW = L.tileH;  // square tiles
    L.gap = std::max(8, h / 40);
    int margin = w / 20;
    L.cols = std::max(1, (w - 2 * margin + L.gap) / (L.tileW + L.gap));
    int gridW = L.cols * L.tileW + (L.cols - 1) * L.gap;
    L.x0 = (w - gridW) / 2;
    L.topPad = h / 8;
    return L;
}

static std::string findFont(int argc, char** argv) {
    if (argc > 1) return argv[1];
#ifdef _WIN32
    if (const char* windir = getenv("WINDIR")) {
        std::string font = std::string(windir) + "\\Fonts\\arial.ttf";
        if (std::filesystem::is_regular_file(font)) return font;
    }
    return "C:\\Windows\\Fonts\\arial.ttf";
#else
    if (const char* appdir = getenv("APPDIR")) {  // running as an AppImage: use the font shipped inside it
        const std::string bundled = std::string(appdir) + "/usr/share/livingdeck/fonts/DejaVuSans.ttf";
        if (access(bundled.c_str(), R_OK) == 0) return bundled;
    }
    if (FILE* p = popen("fc-match -f '%{file}' sans 2>/dev/null", "r")) {
        char buf[512] = {0};
        size_t n = fread(buf, 1, sizeof(buf) - 1, p);
        pclose(p);
        if (n > 0) return std::string(buf, n);
    }
    return "/usr/share/fonts/TTF/DejaVuSans.ttf";
#endif
}

// Loads an icon image as a texture (large images are scaled down to save video memory).
static SDL_Texture* loadIconTexture(SDL_Renderer* ren, const std::string& path, int& w, int& h) {
    SDL_Surface* surf = IMG_Load(path.c_str());
    if (!surf) return nullptr;
    const int maxSide = 256;
    if (surf->w > maxSide || surf->h > maxSide) {
        const double scale = double(maxSide) / std::max(surf->w, surf->h);
        SDL_Surface* smallSurface = SDL_CreateRGBSurfaceWithFormat(0, std::max(1, int(surf->w * scale)),
                                                                   std::max(1, int(surf->h * scale)), 32,
                                                                   SDL_PIXELFORMAT_ARGB8888);
        if (smallSurface) {
            SDL_BlitScaled(surf, nullptr, smallSurface, nullptr);
            SDL_FreeSurface(surf);
            surf = smallSurface;
        }
    }
    SDL_Texture* tex = SDL_CreateTextureFromSurface(ren, surf);
    w = surf->w;
    h = surf->h;
    SDL_FreeSurface(surf);
    return tex;
}

#ifdef _WIN32
// Windows apps store their icons in executable resources rather than in icon folders.
static SDL_Texture* loadWindowsIconTexture(SDL_Renderer* ren, const std::string& path, int& w, int& h,
                                           int iconIndex = 0) {
    const int pathLen = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    if (pathLen <= 1) return nullptr;
    std::wstring widePath(static_cast<size_t>(pathLen), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, widePath.data(), pathLen);
    widePath.pop_back();
    const DWORD expandedLen = ExpandEnvironmentStringsW(widePath.c_str(), nullptr, 0);
    if (expandedLen > 1) {
        std::wstring expandedPath(expandedLen, L'\0');
        if (ExpandEnvironmentStringsW(widePath.c_str(), expandedPath.data(), expandedLen))
            widePath.assign(expandedPath.c_str());
    }
    wchar_t resolvedPath[MAX_PATH]{};
    const DWORD resolvedLen = SearchPathW(nullptr, widePath.c_str(), nullptr, MAX_PATH,
                                          resolvedPath, nullptr);
    if (resolvedLen > 0 && resolvedLen < MAX_PATH)
        widePath.assign(resolvedPath, resolvedLen);

    constexpr int side = 256;
    HICON icon = nullptr;
    if (!PrivateExtractIconsW(widePath.c_str(), iconIndex, side, side, &icon, nullptr, 1, LR_DEFAULTCOLOR) ||
        !icon) return nullptr;

    BITMAPINFO bitmapInfo{};
    bitmapInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bitmapInfo.bmiHeader.biWidth = side;
    bitmapInfo.bmiHeader.biHeight = -side;
    bitmapInfo.bmiHeader.biPlanes = 1;
    bitmapInfo.bmiHeader.biBitCount = 32;
    bitmapInfo.bmiHeader.biCompression = BI_RGB;
    void* pixels = nullptr;
    HBITMAP bitmap = CreateDIBSection(nullptr, &bitmapInfo, DIB_RGB_COLORS, &pixels, nullptr, 0);
    HDC dc = bitmap ? CreateCompatibleDC(nullptr) : nullptr;
    HGDIOBJ oldBitmap = dc ? SelectObject(dc, bitmap) : nullptr;
    if (pixels) ZeroMemory(pixels, side * side * 4);
    if (!dc || !pixels || !DrawIconEx(dc, 0, 0, icon, side, side, 0, nullptr, DI_NORMAL)) {
        if (oldBitmap) SelectObject(dc, oldBitmap);
        if (dc) DeleteDC(dc);
        if (bitmap) DeleteObject(bitmap);
        DestroyIcon(icon);
        return nullptr;
    }

    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormatFrom(
        pixels, side, side, 32, side * 4, SDL_PIXELFORMAT_BGRA32);
    SDL_Texture* texture = nullptr;
    if (surface) {
        texture = SDL_CreateTextureFromSurface(ren, surface);
        SDL_FreeSurface(surface);
    }
    SelectObject(dc, oldBitmap);
    DeleteDC(dc);
    DeleteObject(bitmap);
    DestroyIcon(icon);
    if (texture) { w = side; h = side; }
    return texture;
}

static SDL_Texture* loadWindowsShortcutIconTexture(SDL_Renderer* ren, const std::string& path,
                                                   int& w, int& h) {
    const int pathLen = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    if (pathLen <= 1) return nullptr;
    std::wstring widePath(static_cast<size_t>(pathLen), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, widePath.data(), pathLen);
    widePath.pop_back();

    const HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool uninitializeCom = SUCCEEDED(comResult);
    SDL_Texture* texture = nullptr;
    if (SUCCEEDED(comResult) || comResult == RPC_E_CHANGED_MODE) {
        IShellLinkW* link = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                       IID_IShellLinkW, reinterpret_cast<void**>(&link)))) {
            IPersistFile* file = nullptr;
            if (SUCCEEDED(link->QueryInterface(IID_IPersistFile,
                                                reinterpret_cast<void**>(&file)))) {
                if (SUCCEEDED(file->Load(widePath.c_str(), STGM_READ))) {
                    wchar_t iconPath[MAX_PATH]{};
                    int iconIndex = 0;
                    if (SUCCEEDED(link->GetIconLocation(iconPath, MAX_PATH, &iconIndex)) &&
                        iconPath[0]) {
                        const int utf8Len = WideCharToMultiByte(CP_UTF8, 0, iconPath, -1,
                                                                nullptr, 0, nullptr, nullptr);
                        if (utf8Len > 1) {
                            std::string utf8Path(static_cast<size_t>(utf8Len), '\0');
                            WideCharToMultiByte(CP_UTF8, 0, iconPath, -1, utf8Path.data(),
                                                utf8Len, nullptr, nullptr);
                            utf8Path.pop_back();
                            texture = loadWindowsIconTexture(ren, utf8Path, w, h, iconIndex);
                        }
                    }
                    if (!texture) {
                        wchar_t target[MAX_PATH]{};
                        WIN32_FIND_DATAW data{};
                        if (SUCCEEDED(link->GetPath(target, MAX_PATH, &data, SLGP_RAWPATH)) &&
                            target[0]) {
                            const int utf8Len = WideCharToMultiByte(CP_UTF8, 0, target, -1,
                                                                    nullptr, 0, nullptr, nullptr);
                            if (utf8Len > 1) {
                                std::string utf8Target(static_cast<size_t>(utf8Len), '\0');
                                WideCharToMultiByte(CP_UTF8, 0, target, -1, utf8Target.data(),
                                                    utf8Len, nullptr, nullptr);
                                utf8Target.pop_back();
                                texture = loadWindowsIconTexture(ren, utf8Target, w, h);
                            }
                        }
                    }
                }
                file->Release();
            }
            link->Release();
        }
    }
    if (uninitializeCom) CoUninitialize();
    return texture;
}

// Shell Launcher can restart its configured shell as soon as it exits. Use a
// distinct exit code for update handoffs so Shell Launcher can be configured
// to leave the shell stopped while the detached installer replaces the files.
static constexpr DWORD kUpdateHandoffExitCode = 0x4C44;

static std::filesystem::path windowsUpdateMarkerPath() {
    wchar_t localAppData[MAX_PATH]{};
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) return {};
    return std::filesystem::path(localAppData) / L"LivingDeck" / L"update.pending";
}

static bool windowsUpdateHelperIsRunning(const std::filesystem::path& marker) {
    std::ifstream in(marker);
    DWORD pid = 0;
    in >> pid;
    if (!in || pid == 0) return false;
    HANDLE helper = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (!helper) return false;
    const bool running = WaitForSingleObject(helper, 0) == WAIT_TIMEOUT;
    CloseHandle(helper);
    return running;
}

static std::wstring quoteWindowsArgument(const std::wstring& value) {
    std::wstring quoted = L"\"";
    size_t slashes = 0;
    for (wchar_t ch : value) {
        if (ch == L'\\') {
            ++slashes;
        } else if (ch == L'"') {
            quoted.append(slashes * 2 + 1, L'\\');
            quoted.push_back(ch);
            slashes = 0;
        } else {
            quoted.append(slashes, L'\\');
            slashes = 0;
            quoted.push_back(ch);
        }
    }
    quoted.append(slashes * 2, L'\\');
    quoted.push_back(L'"');
    return quoted;
}

static int runWindowsUpdateHelper() {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return 1;
    if (argc != 5) {
        LocalFree(argv);
        return 1;
    }

    const std::filesystem::path installer(argv[2]);
    const std::filesystem::path executable(argv[3]);
    wchar_t* handleEnd = nullptr;
    const unsigned long long parentHandleValue = wcstoull(argv[4], &handleEnd, 10);
    const bool validHandle = parentHandleValue != 0 && handleEnd && *handleEnd == L'\0';
    LocalFree(argv);
    if (!validHandle) return 1;

    HANDLE parent = reinterpret_cast<HANDLE>(
        static_cast<std::uintptr_t>(parentHandleValue));
    WaitForSingleObject(parent, INFINITE);
    CloseHandle(parent);

    std::wstring command = quoteWindowsArgument(installer.wstring()) +
        L" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    DWORD exitCode = 1;
    if (CreateProcessW(installer.c_str(), command.data(), nullptr, nullptr, FALSE,
                       CREATE_NO_WINDOW, nullptr, installer.parent_path().c_str(),
                       &startup, &process)) {
        CloseHandle(process.hThread);
        WaitForSingleObject(process.hProcess, INFINITE);
        GetExitCodeProcess(process.hProcess, &exitCode);
        CloseHandle(process.hProcess);
    }

    const std::filesystem::path marker = windowsUpdateMarkerPath();
    std::error_code ec;
    if (!marker.empty()) std::filesystem::remove(marker, ec);
    STARTUPINFOW appStartup{};
    appStartup.cb = sizeof(appStartup);
    PROCESS_INFORMATION appProcess{};
    std::wstring appCommand = quoteWindowsArgument(executable.wstring());
    if (CreateProcessW(executable.c_str(), appCommand.data(), nullptr, nullptr, FALSE,
                       0, nullptr, executable.parent_path().c_str(),
                       &appStartup, &appProcess)) {
        CloseHandle(appProcess.hThread);
        CloseHandle(appProcess.hProcess);
    } else if (exitCode == 0) {
        return 1;
    }
    return static_cast<int>(exitCode);
}
#endif

int main(int argc, char** argv) {
#ifdef _WIN32
    if (argc > 1 && std::string(argv[1]) == "--apply-update")
        return runWindowsUpdateHelper();
    const std::filesystem::path pendingUpdate = windowsUpdateMarkerPath();
    std::error_code pendingError;
    if (!pendingUpdate.empty() && std::filesystem::exists(pendingUpdate, pendingError)) {
        if (windowsUpdateHelperIsRunning(pendingUpdate))
            return static_cast<int>(kUpdateHandoffExitCode);
        std::filesystem::remove(pendingUpdate, pendingError);
    }
    bool updateHandoffStarted = false;
#endif
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_GameControllerEventState(SDL_ENABLE);
    SDL_JoystickEventState(SDL_ENABLE);
    SDL_ShowCursor(SDL_DISABLE);
    IMG_Init(IMG_INIT_PNG | IMG_INIT_JPG | IMG_INIT_WEBP);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");  // smooth wallpaper scaling

    SDL_Window* win = SDL_CreateWindow("LivingDeck", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                       1280, 720, SDL_WINDOW_FULLSCREEN_DESKTOP);
    SDL_Renderer* ren = win ? SDL_CreateRenderer(win, -1,
                                SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : nullptr;
    if (!win || !ren) {
        fprintf(stderr, "Window/renderer failed: %s\n", SDL_GetError());
        return 1;
    }

    int w = 0, h = 0;
    SDL_GetRendererOutputSize(ren, &w, &h);

    TTF_Font* font = nullptr;
    if (TTF_Init() == 0) font = TTF_OpenFont(findFont(argc, argv).c_str(), std::max(16, h / 30));
    if (!font) fprintf(stderr, "No font loaded (pass a .ttf path as the first argument): %s\n", TTF_GetError());
    SDL_StartTextInput();  // lets a physical keyboard type into the on-screen keyboard

    std::vector<App> entries;
    bool configBroken = false;
    auto reload = [&]() {
        std::string err;
        configBroken = !loadApps(entries, err);
        if (configBroken) fprintf(stderr, "%s\n", err.c_str());
    };
    fprintf(stderr, "Config file: %s\n", configFilePath().c_str());
    reload();

    TileSettings tileStyle;  // loaded from settings.json below
    std::vector<TileLabel> labels;  // one label per app
    std::vector<SDL_Texture*> iconTex;  // app icons, parallel to entries (null = none found / icons off)
    std::vector<int> iconW, iconH;
    auto rebuildLabels = [&]() {
        for (auto& l : labels) freeTileLabel(l);
        labels.clear();
        const int labelW = makeLayout(w, h, tileStyle.layout == 0).tileW - 28;  // names wrap to the tile width
        for (auto& a : entries) labels.push_back(makeTileLabel(ren, font, a.name, labelW));
        for (auto* t : iconTex) if (t) SDL_DestroyTexture(t);
        iconTex.assign(entries.size(), nullptr);
        iconW.assign(entries.size(), 0);
        iconH.assign(entries.size(), 0);
        if (!tileStyle.showIcons) return;
        for (size_t i = 0; i < entries.size(); ++i) {
#ifdef _WIN32
            std::error_code iconEc;
            constexpr char windowsResourceIconPrefix[] = "windows-resource-icon:";
            if (entries[i].icon.rfind(windowsResourceIconPrefix, 0) == 0) {
                const size_t indexStart = sizeof(windowsResourceIconPrefix) - 1;
                const size_t separator = entries[i].icon.find(':', indexStart);
                if (separator != std::string::npos) {
                    try {
                        size_t parsed = 0;
                        const int iconIndex = std::stoi(
                            entries[i].icon.substr(indexStart, separator - indexStart), &parsed);
                        if (parsed == separator - indexStart) {
                            iconTex[i] = loadWindowsIconTexture(
                                ren, entries[i].icon.substr(separator + 1), iconW[i], iconH[i],
                                iconIndex);
                        }
                    } catch (const std::exception&) {
                        // Ignore malformed stored shortcut icon metadata and use the target icon.
                    }
                }
            } else if (!entries[i].icon.empty() &&
                std::filesystem::is_regular_file(entries[i].icon, iconEc)) {
                iconTex[i] = loadIconTexture(ren, entries[i].icon, iconW[i], iconH[i]);
            }
            if (!iconTex[i] && entries[i].type == AppType::WindowsShortcut) {
                iconTex[i] = loadWindowsShortcutIconTexture(
                    ren, entries[i].target, iconW[i], iconH[i]);
            }
            if (!iconTex[i]) {
                std::filesystem::path executable(entries[i].target);
                iconTex[i] = loadWindowsIconTexture(ren, executable.string(), iconW[i], iconH[i]);
            }
#else
            const std::string file = findIconFile(entries[i]);
            if (!file.empty()) iconTex[i] = loadIconTexture(ren, file, iconW[i], iconH[i]);
#endif
        }
    };

    const std::filesystem::path configDir = std::filesystem::path(configFilePath()).parent_path();
    const std::filesystem::path settingsPath = configDir / "settings.json";
    const std::filesystem::path themesPath = configDir / "themes";
    {   // The SDL inside the AppImage can be older than your controller: an optional
        // gamecontrollerdb.txt in the config folder adds mappings for newer pads.
        std::error_code mapEc;
        const auto dbPath = configDir / "gamecontrollerdb.txt";
        if (std::filesystem::exists(dbPath, mapEc)) {
            SDL_GameControllerAddMappingsFromFile(dbPath.string().c_str());
        }
    }
    // Detect controllers that were already connected before LivingDeck started.
    // SDL_CONTROLLERDEVICEADDED only covers controllers plugged in afterwards.
    openAllPads(true);
    std::error_code themeEc;
    std::filesystem::create_directories(themesPath, themeEc);
    auto seedTheme = [&](const char* filename, const char* jsonText) {
        auto path = themesPath / filename;
        if (!std::filesystem::exists(path)) { std::ofstream f(path); if (f) f << jsonText << "\n"; }
    };
    seedTheme("midnight.json", R"({"name":"Midnight","background":[16,16,22],"tile":[48,52,68],"accent":[105,145,255]})");
    seedTheme("ocean.json", R"({"name":"Ocean","background":[8,22,36],"tile":[22,67,91],"accent":[60,205,220]})");
    seedTheme("violet.json", R"({"name":"Violet","background":[24,15,32],"tile":[68,38,82],"accent":[205,125,255]})");
    seedTheme("livingdeck-light.json", R"({"name":"LivingDeck Light","background":[239,242,248],"tile":[250,251,253],"accent":[43,91,164]})");
    std::vector<Theme> themes = loadThemes(themesPath, [](const std::filesystem::path& file,
                                                          const std::string& reason) {
        std::fprintf(stderr, "Skipping theme '%s': %s\n", file.string().c_str(), reason.c_str());
    });
    if (themes.empty()) {
        const SDL_Color tile{250, 251, 253, 255};
        const SDL_Color foreground = foregroundFor(tile);
        themes.push_back(Theme{"LivingDeck Light", {239, 242, 248, 255}, tile,
                               {43, 91, 164, 255}, foreground, mutedFor(foreground)});
    }
    int themeIndex = 0;
    for (int i = 0; i < (int)themes.size(); ++i)
        if (themes[i].name == "LivingDeck Light") themeIndex = i;
    int keyboardLayout = 0;  // 0 QWERTY, 1 QWERTZ, 2 ABCD
    bool showInputHints = true;
    std::string language;
    bool askLanguage = false;
    WallpaperSettings wallpaper;
    bool settingsBroken = false;
    std::function<void(const std::string&)> setStatusLater;
    std::future<UpdateCheckResult> updateCheck;
    std::future<UpdateDownloadResult> updateDownload;
    std::string updateStatus;
    std::string updateDownloadUrl;
    std::string downloadedUpdate;
    bool updateReadyToInstall = false;
    auto saveSettings = [&]() {
        if (settingsBroken) {
            if (setStatusLater)
                setStatusLater("Settings JSON is invalid; repair settings.json before saving");
            return;
        }
        UserSettings out;
        out.theme = themes[themeIndex].name;
        out.language = language;
        out.keyboardLayout = keyboardLayout;
        out.showInputHints = showInputHints;
        out.wallpaper = wallpaper.path;
        out.wallpaperSlideshow = wallpaper.slideshow;
        out.wallpaperMode = wallpaperModeName(wallpaper.mode);
        out.wallpaperDim = wallpaper.dim;
        out.showIcons = tileStyle.showIcons;
        out.tileOpacity = tileStyle.opacity;
        out.tileLayout = tileStyle.layout == 1 ? "grid" : "rows";
        static const char* kAnimNames[] = {"off", "fast", "normal", "slow"};
        out.animations = kAnimNames[std::clamp(tileStyle.animation, 0, 3)];
        if (!saveUserSettings(settingsPath, out)) {
            if (setStatusLater) setStatusLater("Could not save settings.json (see terminal)");
            fprintf(stderr, "Could not save settings file: %s\n", settingsPath.string().c_str());
        }
    };
    {
        UserSettings saved;
        std::string settingsError;
        if (!loadUserSettings(settingsPath, saved, settingsError)) {
            settingsBroken = true;
            fprintf(stderr, "%s\n", settingsError.c_str());
        }
        language = saved.language;
        askLanguage = !settingsBroken && language.empty();
        if (language == "en" || language == "cs") setLanguage(language);
        keyboardLayout = saved.keyboardLayout;
        showInputHints = saved.showInputHints;
        setInputHintsEnabled(showInputHints);
        wallpaper.path = saved.wallpaper;
        wallpaper.slideshow = saved.wallpaperSlideshow;
        wallpaper.mode = wallpaperModeFromName(saved.wallpaperMode);
        wallpaper.dim = saved.wallpaperDim;
        tileStyle.showIcons = saved.showIcons;
        tileStyle.opacity = saved.tileOpacity;
        tileStyle.layout = saved.tileLayout == "grid" ? 1 : 0;
        tileStyle.animation = saved.animations == "off" ? 0 : saved.animations == "fast" ? 1 : saved.animations == "slow" ? 3 : 2;
        for (int i = 0; i < (int)themes.size(); ++i)
            if (themes[i].name == saved.theme) themeIndex = i;
        const bool legacy = !settingsBroken && saved.legacyThemeIndex >= 0;
        if (legacy) {
            int oldIndex = 0;
            for (int i = 0; i < (int)themes.size(); ++i) {
                if (themes[i].name == "LivingDeck Light") continue;
                if (oldIndex++ == saved.legacyThemeIndex) {
                    themeIndex = i;
                    break;
                }
            }
        }
        if (legacy) saveSettings();  // rewrite the old two-number file in the new format
    }

    bool running = true;
    bool gearFocused = false;
    int sel = 0, stickX = 0, stickY = 0;
    float scrollY = 0.f, scrollX = 0.f;
    int errIdx = -1;  // tile that failed to launch (flashes red briefly)
    Uint32 errUntil = 0, statusUntil = 0;
    Uint32 lastTicks = SDL_GetTicks();
    const Uint32 startTicks = lastTicks;     // for the tiles' entrance animation
    std::vector<float> focus;                // 0..1 per tile: eases toward 1 on the selected tile
    int launchIdx = -1;                      // tile that was just launched (pops briefly)
    Uint32 launchStart = 0;
    ChildProcess launchedPid = 0;            // app currently running outside the launcher
    const void* lastModalKey = nullptr;      // menu/form transitions restart when this changes
    int lastModalView = 0;
    bool wasModalOpen = false;
    Uint32 modalStart = 0, modalRootStart = 0;
    std::string status;
    std::unique_ptr<AppForm> form;
    std::vector<std::unique_ptr<Screen>> screens;  // settings menus; the last one is on top
    int formIdx = -1;  // entry being edited, -1 when adding

    auto setStatus = [&](const std::string& s) { status = s; statusUntil = SDL_GetTicks() + 3500; };
    setStatusLater = setStatus;
    auto persist = [&]() {
        if (configBroken) {
            setStatus("Config file has errors - change not saved (see terminal)");
            return;
        }
        std::string err;
        if (saveApps(entries, err)) setStatus("Saved");
        else setStatus(err);
    };

    AppContext ctx;
    ctx.apps = &entries;
    ctx.themes = &themes;
    ctx.themeIndex = &themeIndex;
    ctx.keyboardLayout = &keyboardLayout;
    ctx.showInputHints = &showInputHints;
    ctx.language = &language;
    ctx.saveSettings = saveSettings;
    ctx.setStatus = setStatus;
    ctx.updateStatus = &updateStatus;
    ctx.updateAction = [&]() {
        if (updateCheck.valid() &&
            updateCheck.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            setStatus(localizeText("An update check is already running"));
            return;
        }
        if (updateDownload.valid() &&
            updateDownload.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            setStatus(localizeText("An update download is already running"));
            return;
        }
        if (updateStatus == "Install updates through your package manager") {
            setStatus(localizeText(updateStatus));
            return;
        }
        if (updateReadyToInstall) {
#ifdef _WIN32
            const int pathLen = MultiByteToWideChar(CP_UTF8, 0, downloadedUpdate.c_str(), -1, nullptr, 0);
            if (pathLen <= 1) {
                setStatus(localizeText("Could not start the update installer"));
                return;
            }
            std::wstring installer(static_cast<size_t>(pathLen), L'\0');
            MultiByteToWideChar(CP_UTF8, 0, downloadedUpdate.c_str(), -1, installer.data(), pathLen);
            installer.pop_back();

            const auto marker = windowsUpdateMarkerPath();
            std::error_code markerError;
            std::filesystem::create_directories(marker.parent_path(), markerError);
            if (markerError) {
                setStatus(localizeText("Could not start the update installer"));
                return;
            }
            {
                std::ofstream out(marker, std::ios::trunc);
                out << "pending\n";
                if (!out) {
                    setStatus(localizeText("Could not start the update installer"));
                    return;
                }
            }

            wchar_t executable[MAX_PATH]{};
            const DWORD executableLength = GetModuleFileNameW(nullptr, executable, MAX_PATH);
            if (executableLength == 0 || executableLength >= MAX_PATH) {
                std::filesystem::remove(marker, markerError);
                setStatus(localizeText("Could not start the update installer"));
                return;
            }
            const std::wstring appPath(executable, executableLength);
            const std::wstring installerPath(installer);
            HANDLE parentWaitHandle = nullptr;
            if (!DuplicateHandle(GetCurrentProcess(), GetCurrentProcess(), GetCurrentProcess(),
                                 &parentWaitHandle, SYNCHRONIZE, TRUE, 0)) {
                std::filesystem::remove(marker, markerError);
                setStatus(localizeText("Could not start the update installer"));
                return;
            }
            const std::wstring parentHandle =
                std::to_wstring(reinterpret_cast<std::uintptr_t>(parentWaitHandle));
            std::wstring command = quoteWindowsArgument(appPath) + L" --apply-update " +
                quoteWindowsArgument(installerPath) + L" " + quoteWindowsArgument(appPath) +
                L" " + parentHandle;
            STARTUPINFOW startup{};
            startup.cb = sizeof(startup);
            PROCESS_INFORMATION helper{};
            if (!CreateProcessW(appPath.c_str(), command.data(), nullptr, nullptr, TRUE,
                                CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, nullptr,
                                &startup, &helper)) {
                CloseHandle(parentWaitHandle);
                std::filesystem::remove(marker, markerError);
                setStatus(localizeText("Could not start the update installer"));
                return;
            }
            CloseHandle(parentWaitHandle);
            {
                std::ofstream out(marker, std::ios::trunc);
                out << helper.dwProcessId << '\n';
                if (!out) {
                    TerminateProcess(helper.hProcess, 1);
                    CloseHandle(helper.hProcess);
                    std::filesystem::remove(marker, markerError);
                    setStatus(localizeText("Could not start the update installer"));
                    return;
                }
            }
            if (ResumeThread(helper.hThread) == static_cast<DWORD>(-1)) {
                TerminateProcess(helper.hProcess, 1);
                CloseHandle(helper.hProcess);
                std::filesystem::remove(marker, markerError);
                setStatus(localizeText("Could not start the update installer"));
                return;
            }
            CloseHandle(helper.hThread);
            CloseHandle(helper.hProcess);
            updateStatus = "Installing update";
            updateHandoffStarted = true;
            running = false;
#else
            const char* appImage = std::getenv("APPIMAGE");
            if (!appImage || !*appImage) {
                setStatus(localizeText("Install updates through your package manager"));
                return;
            }
            std::error_code scriptError;
            const auto script = std::filesystem::temp_directory_path(scriptError) / "livingdeck-update.sh";
            if (scriptError) {
                setStatus(localizeText("Could not prepare the update"));
                return;
            }
            {
                std::ofstream out(script);
                out << "#!/bin/sh\n"
                       "pid=\"$1\"; source=\"$2\"; target=\"$3\"\n"
                       "while kill -0 \"$pid\" 2>/dev/null; do sleep 0.2; done\n"
                       "tmp=\"${target}.new\"\n"
                       "cp \"$source\" \"$tmp\" && chmod +x \"$tmp\" && mv -f \"$tmp\" \"$target\" || exit 1\n"
                       "\"$target\" >/dev/null 2>&1 &\n";
                if (!out) {
                    setStatus(localizeText("Could not prepare the update"));
                    return;
                }
            }
            std::filesystem::permissions(script, std::filesystem::perms::owner_all,
                                         std::filesystem::perm_options::replace, scriptError);
            if (scriptError) {
                setStatus(localizeText("Could not prepare the update"));
                return;
            }
            const std::string scriptPath = script.string();
            const std::string parentPid = std::to_string(getpid());
            const std::string imagePath = appImage;
            const pid_t child = fork();
            if (child == 0) {
                execl("/bin/sh", "sh", scriptPath.c_str(), parentPid.c_str(),
                      downloadedUpdate.c_str(), imagePath.c_str(), static_cast<char*>(nullptr));
                _exit(127);
            }
            if (child < 0) {
                setStatus(localizeText("Could not start the update"));
                return;
            }
            updateStatus = "Installing update";
            running = false;
#endif
            return;
        }
        if (!updateDownloadUrl.empty()) {
            updateStatus = "Downloading update...";
            setStatus(localizeText(updateStatus));
            const std::string url = updateDownloadUrl;
            updateDownload = std::async(std::launch::async, [url] { return downloadUpdate(url); });
            return;
        }
        updateStatus = "Checking for updates...";
        setStatus(localizeText(updateStatus));
        const char* appImageEnv = std::getenv("APPIMAGE");
        const bool appImageInstall = appImageEnv && *appImageEnv;
        updateCheck = std::async(std::launch::async, [appImageInstall] {
            return checkForUpdate(LIVINGDECK_VERSION, appImageInstall);
        });
    };
    ctx.deleteApp = [&](int idx) {
        if (idx < 0 || idx >= (int)entries.size()) return;
        const std::string removed = entries[idx].name;
        entries.erase(entries.begin() + idx);
        persist();
        rebuildLabels();
        sel = entries.empty() ? 0 : std::min(sel, (int)entries.size() - 1);
        setStatus("Deleted: " + removed);
    };

    ctx.addApps = [&](const std::vector<App>& added) {
        if (added.empty()) return;
        const int first = (int)entries.size();
        for (const auto& a : added) entries.push_back(a);
        persist();
        rebuildLabels();
        sel = first;
        setStatus("Added " + std::to_string(added.size()) + (added.size() == 1 ? " app" : " apps"));
    };

    // Wallpaper images, animated GIF frames, and slideshow state.
    SDL_Texture* wallpaperTex = nullptr;
    int wallpaperW = 0, wallpaperH = 0;
#if SDL_IMAGE_VERSION_ATLEAST(2, 6, 0)
    IMG_Animation* wallpaperAnimation = nullptr;
#endif
    std::vector<SDL_Texture*> wallpaperFrames;
    std::vector<int> wallpaperDelays;
    int wallpaperFrame = 0;
    Uint32 wallpaperFrameStarted = 0;
    std::vector<std::string> slideshowImages;
    size_t slideshowIndex = 0;
    SDL_Texture* slideshowNext = nullptr;
    int slideshowNextW = 0, slideshowNextH = 0;
    Uint32 slideshowShownAt = SDL_GetTicks();
    Uint32 slideshowTransitionAt = 0;
    std::string wallpaperLoaded;

    auto clearWallpaperAnimation = [&]() {
        for (auto* t : wallpaperFrames) SDL_DestroyTexture(t);
        wallpaperFrames.clear();
        wallpaperDelays.clear();
#if SDL_IMAGE_VERSION_ATLEAST(2, 6, 0)
        if (wallpaperAnimation) {
            IMG_FreeAnimation(wallpaperAnimation);
            wallpaperAnimation = nullptr;
        }
#endif
        wallpaperFrame = 0;
    };
    auto clearSlideshowNext = [&]() {
        if (slideshowNext) SDL_DestroyTexture(slideshowNext);
        slideshowNext = nullptr;
        slideshowNextW = slideshowNextH = 0;
    };
    auto textureFromFile = [&](const std::string& path, int& outW, int& outH) -> SDL_Texture* {
        SDL_Surface* surf = IMG_Load(path.c_str());
        if (!surf) return nullptr;
        outW = surf->w;
        outH = surf->h;
        SDL_Texture* tex = SDL_CreateTextureFromSurface(ren, surf);
        SDL_FreeSurface(surf);
        return tex;
    };
    auto loadWallpaper = [&]() {
        const std::string key = wallpaper.path + "\n" + wallpaper.slideshow;
        if (key == wallpaperLoaded) return;
        if (wallpaperTex) { SDL_DestroyTexture(wallpaperTex); wallpaperTex = nullptr; }
        clearWallpaperAnimation();
        clearSlideshowNext();
        slideshowImages.clear();
        slideshowIndex = 0;
        wallpaperLoaded = key;
        if (!wallpaper.slideshow.empty()) {
            std::error_code ec;
            for (const auto& item : std::filesystem::directory_iterator(wallpaper.slideshow, ec)) {
                if (!ec && item.is_regular_file() && item.path().extension() != ".svg") {
                    const std::string ext = item.path().extension().string();
                    if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" ||
                        ext == ".bmp" || ext == ".gif" || ext == ".webp")
                        slideshowImages.push_back(item.path().string());
                }
            }
            std::sort(slideshowImages.begin(), slideshowImages.end());
            if (!slideshowImages.empty()) {
                wallpaperTex = textureFromFile(slideshowImages.front(), wallpaperW, wallpaperH);
                slideshowShownAt = SDL_GetTicks();
            }
            if (!wallpaperTex) setStatus("Could not load slideshow images");
            return;
        }
        if (wallpaper.path.empty()) return;
        std::string ext = std::filesystem::path(wallpaper.path).extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        if (ext == ".gif" || ext == ".webp") {
#if SDL_IMAGE_VERSION_ATLEAST(2, 6, 0)
            wallpaperAnimation = IMG_LoadAnimation(wallpaper.path.c_str());
            if (wallpaperAnimation && wallpaperAnimation->count > 0) {
                wallpaperW = wallpaperAnimation->w;
                wallpaperH = wallpaperAnimation->h;
                for (int i = 0; i < wallpaperAnimation->count; ++i) {
                    SDL_Texture* frame = SDL_CreateTextureFromSurface(ren, wallpaperAnimation->frames[i]);
                    if (frame) {
                        wallpaperFrames.push_back(frame);
                        wallpaperDelays.push_back(std::max(20, wallpaperAnimation->delays[i]));
                    }
                }
                wallpaperFrameStarted = SDL_GetTicks();
            }
            if (!wallpaperAnimation || wallpaperFrames.empty()) {
                clearWallpaperAnimation();
                setStatus("Could not load animated wallpaper");
            }
#else
            // SDL_image 2.0.5 (Ubuntu 22.04) can load the first frame but has no
            // animation API. Newer SDL_image versions animate GIF/WEBP below.
            wallpaperTex = textureFromFile(wallpaper.path, wallpaperW, wallpaperH);
            if (!wallpaperTex) setStatus("Could not load wallpaper");
#endif
            return;
        }
        wallpaperTex = textureFromFile(wallpaper.path, wallpaperW, wallpaperH);
        if (!wallpaperTex) setStatus("Could not load the wallpaper");
    };
    ctx.wallpaper = &wallpaper;
    ctx.wallpaperChanged = [&]() { loadWallpaper(); saveSettings(); };
    loadWallpaper();
    ctx.tiles = &tileStyle;
    ctx.tilesChanged = [&](bool reloadIcons) {
        if (reloadIcons) rebuildLabels();
        saveSettings();
    };
    rebuildLabels();  // after the settings (icons on/off) are known
    if (askLanguage) screens.push_back(std::make_unique<LanguageScreen>(ctx));

    while (running) {
        // Rescan as a fallback in case the platform/SDL build misses a hot-plug event.
        openAllPads();
        if (launchedPid > 0 && childFinished(launchedPid)) {
            launchedPid = -1;
            SDL_ShowWindow(win);
            SDL_RestoreWindow(win);
            SDL_SetWindowFullscreen(win, SDL_WINDOW_FULLSCREEN_DESKTOP);
            SDL_RaiseWindow(win);
        }
        const Uint32 now = SDL_GetTicks();
        if (updateCheck.valid() &&
            updateCheck.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            const UpdateCheckResult result = updateCheck.get();
            if (!result.success) {
                updateStatus = "Update check failed";
                setStatus(localizeText("Could not check for updates"));
            } else if (result.updateAvailable) {
                if (!result.installSupported) {
                    updateStatus = "Install updates through your package manager";
                    setStatus(localizeText(updateStatus));
                } else {
                    updateDownloadUrl = result.downloadUrl;
                    updateStatus = "Update available: " + result.latestVersion;
                    setStatus(localizeText("Update available: ") + result.latestVersion);
                }
            } else {
                updateStatus = "Up to date";
                setStatus(localizeText(updateStatus));
            }
        }
        if (updateDownload.valid() &&
            updateDownload.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            const UpdateDownloadResult result = updateDownload.get();
            if (result.success) {
                downloadedUpdate = result.filePath;
                updateReadyToInstall = true;
                updateDownloadUrl.clear();
                updateStatus = "Update downloaded - install";
                setStatus(localizeText(updateStatus));
            } else {
                updateStatus = "Update download failed";
                setStatus(localizeText(updateStatus));
            }
        }
#if SDL_IMAGE_VERSION_ATLEAST(2, 6, 0)
        if (!wallpaperFrames.empty()) {
            while (now - wallpaperFrameStarted >= (Uint32)wallpaperDelays[wallpaperFrame]) {
                wallpaperFrameStarted += wallpaperDelays[wallpaperFrame];
                wallpaperFrame = (wallpaperFrame + 1) % (int)wallpaperFrames.size();
            }
        }
#endif
        if (slideshowImages.size() > 1 && !slideshowNext &&
            now - slideshowShownAt >= 7000) {
            const size_t nextIndex = (slideshowIndex + 1) % slideshowImages.size();
            slideshowNext = textureFromFile(slideshowImages[nextIndex], slideshowNextW, slideshowNextH);
            if (slideshowNext) slideshowTransitionAt = now;
        }
        if (slideshowNext && now - slideshowTransitionAt >= 1000) {
            if (wallpaperTex) SDL_DestroyTexture(wallpaperTex);
            wallpaperTex = slideshowNext;
            wallpaperW = slideshowNextW;
            wallpaperH = slideshowNextH;
            slideshowNext = nullptr;
            slideshowNextW = slideshowNextH = 0;
            slideshowIndex = (slideshowIndex + 1) % slideshowImages.size();
            slideshowShownAt = now;
        }
        const float dt = std::min(0.05f, (now - lastTicks) / 1000.f);
        lastTicks = now;
        static const float kSpeeds[] = {0.f, 1.8f, 1.f, 0.55f};  // off, fast, normal, slow
        const float animSpeed = kSpeeds[std::clamp(tileStyle.animation, 0, 3)];
        // Moves `cur` toward `target`; the speed does not depend on the frame rate. Off = jump.
        auto approach = [&](float cur, float target, float rate) {
            if (animSpeed <= 0.f) return target;
            return cur + (target - cur) * (1.f - std::exp(-rate * animSpeed * dt));
        };
        SDL_GetRendererOutputSize(ren, &w, &h);
        Layout L = makeLayout(w, h, tileStyle.layout == 0);
        int n = (int)entries.size();  // app tiles only

        auto launch = [&]() {
            if (launchedPid > 0) return;
            std::string err;
            ChildProcess childPid = 0;
            if (!launchApp(entries[sel], childPid, err)) {
                fprintf(stderr, "Launch failed (%s): %s\n", entries[sel].name.c_str(), err.c_str());
                errIdx = sel;
                errUntil = SDL_GetTicks() + 700;
            } else {
                launchedPid = childPid;
                launchIdx = sel;
                launchStart = SDL_GetTicks();
                // Hiding is more reliable than minimizing a fullscreen SDL window on Linux.
                SDL_HideWindow(win);
            }
        };
        auto step = [&](Dir d) {  // move the selection in whichever layout is active
            if (n <= 0) return;
            if (L.twoRows) moveSelRows(sel, n, d);
            else moveSel(sel, n, L.cols, d);
        };
        // Called after a settings screen handled input: open the add/edit form if one was requested,
        // otherwise push the child screen it asked for / pop the screen that closed itself.
        auto afterScreenInput = [&]() {
            if (ctx.closeAll) {
                ctx.closeAll = false;
                screens.clear();
                return;
            }
            if (ctx.pendingForm != -2) {
                const int idx = ctx.pendingForm;
                ctx.pendingForm = -2;
                screens.clear();
                if (idx < 0) {
                    form = std::make_unique<AppForm>(App{"", AppType::Binary, "", {}}, true, keyboardLayout);
                    formIdx = -1;
                } else if (idx < (int)entries.size()) {
                    sel = idx;
                    form = std::make_unique<AppForm>(entries[idx], false, keyboardLayout);
                    formIdx = idx;
                }
                return;
            }
            for (;;) {
                if (screens.empty()) return;
                Screen* top = screens.back().get();
                if (top->next) {
                    std::unique_ptr<Screen> child = std::move(top->next);
                    screens.push_back(std::move(child));
                    continue;
                }
                if (top->closed) { screens.pop_back(); continue; }
                return;
            }
        };
        auto press = [&](Btn b) {
            if (launchedPid > 0) return;
            if (form) { form->press(b); return; }
            if (!screens.empty()) { screens.back()->press(b); afterScreenInput(); return; }

            // The gear is part of keyboard/controller focus navigation.
            // Up from the top app row focuses it; Down returns to the grid.
            if (gearFocused) {
                if (b == Btn::Down || b == Btn::Left || b == Btn::Right) { gearFocused = false; return; }
                if (b == Btn::A || b == Btn::X) {
                    gearFocused = false;
                    screens.push_back(std::make_unique<SettingsScreen>(ctx));
                    return;
                }
                if (b == Btn::B || b == Btn::Back) { gearFocused = false; return; }
            } else if (b == Btn::Up && n > 0 && (L.twoRows ? sel % 2 == 0 : sel < L.cols)) {
                gearFocused = true;
                return;
            }
            switch (b) {
                case Btn::Left:  step(Dir::Left); break;
                case Btn::Right: step(Dir::Right); break;
                case Btn::Up:    step(Dir::Up); break;
                case Btn::Down:  step(Dir::Down); break;
                case Btn::A:     if (n > 0 && sel < n) launch(); break;
                case Btn::Y:
                    if (sel < n) {
                        form = std::make_unique<AppForm>(entries[sel], false, keyboardLayout);
                        formIdx = sel;
                    }
                    break;
                case Btn::X: screens.push_back(std::make_unique<SettingsScreen>(ctx)); break;
                case Btn::Back: running = false; break;
                default: break;
            }
        };

        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
                case SDL_QUIT: running = false; break;
                case SDL_TEXTINPUT:
                    if (form) form->text(e.text.text);
                    else if (!screens.empty()) screens.back()->text(e.text.text);
                    break;
                case SDL_MOUSEBUTTONDOWN:
                    if (e.button.button == SDL_BUTTON_LEFT) {
                        SDL_Rect gear = settingsButtonRect(w);
                        if (e.button.x >= gear.x && e.button.x < gear.x + gear.w &&
                            e.button.y >= gear.y && e.button.y < gear.y + gear.h && !form) {
                            if (!screens.empty()) screens.clear();
                            else screens.push_back(std::make_unique<SettingsScreen>(ctx));
                            gearFocused = false;
                        }
                    }
                    break;
                case SDL_KEYDOWN:
                    setInputHintMode(false);
                    switch (e.key.keysym.sym) {
                        case SDLK_LEFT:  press(Btn::Left); break;
                        case SDLK_RIGHT: press(Btn::Right); break;
                        case SDLK_UP:    press(Btn::Up); break;
                        case SDLK_DOWN:  press(Btn::Down); break;
                        case SDLK_RETURN:
                        case SDLK_KP_ENTER:
                            press((form && form->typing()) || (!screens.empty() && screens.back()->typing())
                                      ? Btn::Start : Btn::A);
                            break;
                        case SDLK_F3: press(Btn::Start); break;
                        case SDLK_ESCAPE: press(Btn::Back); break;
                        case SDLK_F2: press(Btn::Y); break;
                        case SDLK_F1: press(Btn::X); break;
                        case SDLK_TAB:
                            if (!form && screens.empty()) gearFocused = !gearFocused;
                            break;
                        case SDLK_BACKSPACE:
                            if (form) form->backspace();
                            else if (!screens.empty()) screens.back()->backspace();
                            break;
                        case SDLK_F5:
                            if (!form && screens.empty()) {
                                reload();
                                rebuildLabels();
                                n = (int)entries.size();
                                sel = std::max(0, std::min(sel, n - 1));
                            }
                            break;
                        default: break;
                    }
                    break;
                case SDL_CONTROLLERDEVICEADDED:
                case SDL_JOYDEVICEADDED:
                    openAllPads(true);
                    break;
                case SDL_CONTROLLERDEVICEREMOVED:
                    for (auto it = pads.begin(); it != pads.end(); ++it) {
                        if (e.cdevice.which == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(*it))) {
                            SDL_GameControllerClose(*it);
                            pads.erase(it);
                            openAllPads(true);
                            break;
                        }
                    }
                    break;
                case SDL_JOYDEVICEREMOVED:
                    for (auto it = rawPads.begin(); it != rawPads.end(); ++it) {
                        if (e.jdevice.which == SDL_JoystickInstanceID(*it)) {
                            SDL_JoystickClose(*it);
                            rawPads.erase(it);
                            stickX = stickY = 0;
                            openAllPads(true);
                            break;
                        }
                    }
                    break;
                case SDL_CONTROLLERBUTTONDOWN:
                    setInputHintMode(true);
                    switch (e.cbutton.button) {
                        case SDL_CONTROLLER_BUTTON_DPAD_LEFT:  press(Btn::Left); break;
                        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: press(Btn::Right); break;
                        case SDL_CONTROLLER_BUTTON_DPAD_UP:    press(Btn::Up); break;
                        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:  press(Btn::Down); break;
                        case SDL_CONTROLLER_BUTTON_A: press(Btn::A); break;
                        case SDL_CONTROLLER_BUTTON_B: press(Btn::B); break;
                        case SDL_CONTROLLER_BUTTON_X: press(Btn::X); break;
                        case SDL_CONTROLLER_BUTTON_Y: press(Btn::Y); break;
                        case SDL_CONTROLLER_BUTTON_START: press(Btn::Start); break;
                        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
                        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
                            if (!form && screens.empty()) gearFocused = !gearFocused;
                            break;
                        case SDL_CONTROLLER_BUTTON_BACK: press(Btn::Back); break;
                        default: break;
                    }
                    break;
                case SDL_CONTROLLERAXISMOTION: {
                    int axis = e.caxis.axis;
                    if (axis != SDL_CONTROLLER_AXIS_LEFTX && axis != SDL_CONTROLLER_AXIS_LEFTY) break;
                    int v = e.caxis.value > 16000 ? 1 : (e.caxis.value < -16000 ? -1 : 0);
                    int& state = (axis == SDL_CONTROLLER_AXIS_LEFTX) ? stickX : stickY;
                        if (v != state) {
                            state = v;
                        if (v != 0) {
                            setInputHintMode(true);
                            if (axis == SDL_CONTROLLER_AXIS_LEFTX) press(v < 0 ? Btn::Left : Btn::Right);
                            else press(v < 0 ? Btn::Up : Btn::Down);
                        }
                    }
                    break;
                }
                case SDL_JOYBUTTONDOWN:
                    if (!rawPads.empty() && isOpen(e.jbutton.which)) {
                        setInputHintMode(true);
                        switch (e.jbutton.button) {
                            case 0: press(Btn::A); break;
                            case 1: press(Btn::B); break;
                            case 2: press(Btn::X); break;
                            case 3: press(Btn::Y); break;
                            case 4:
                            case 5:
                                if (!form && screens.empty()) gearFocused = !gearFocused;
                                break;
                            case 6: press(Btn::Back); break;
                            case 7: press(Btn::Start); break;
                            default: break;
                        }
                    }
                    break;
                case SDL_JOYHATMOTION:
                    if (!rawPads.empty() && isOpen(e.jhat.which) &&
                        e.jhat.hat == 0) {
                        if (e.jhat.value != SDL_HAT_CENTERED) setInputHintMode(true);
                        if (e.jhat.value & SDL_HAT_LEFT) press(Btn::Left);
                        else if (e.jhat.value & SDL_HAT_RIGHT) press(Btn::Right);
                        else if (e.jhat.value & SDL_HAT_UP) press(Btn::Up);
                        else if (e.jhat.value & SDL_HAT_DOWN) press(Btn::Down);
                    }
                    break;
                case SDL_JOYAXISMOTION:
                    if (!rawPads.empty() && isOpen(e.jaxis.which) &&
                        (e.jaxis.axis == 0 || e.jaxis.axis == 1)) {
                        const int v = e.jaxis.value > 16000 ? 1 :
                                      (e.jaxis.value < -16000 ? -1 : 0);
                        int& state = e.jaxis.axis == 0 ? stickX : stickY;
                        if (v != state) {
                            state = v;
                            if (v != 0) {
                                setInputHintMode(true);
                                if (e.jaxis.axis == 0) press(v < 0 ? Btn::Left : Btn::Right);
                                else press(v < 0 ? Btn::Up : Btn::Down);
                            }
                        }
                    }
                    break;
                default: break;
            }
        }

        // Mouse events use window coordinates, while dialog hit boxes use renderer pixels.
        // Poll every frame and convert between them so hover preview works with display scaling
        // and even when the pointer was already over a choice before the dialog appeared.
        int mouseX = 0, mouseY = 0, windowW = 0, windowH = 0;
        SDL_GetMouseState(&mouseX, &mouseY);
        SDL_GetWindowSize(win, &windowW, &windowH);
        if (!screens.empty() && !form && windowW > 0 && windowH > 0) {
            mouseX = mouseX * w / windowW;
            mouseY = mouseY * h / windowH;
            screens.back()->mouseMove(mouseX, mouseY, Gfx{ren, font, w, h});
        }
        const int cursorMode = screens.empty() ? SDL_DISABLE : SDL_ENABLE;
        if (SDL_ShowCursor(SDL_QUERY) != cursorMode) SDL_ShowCursor(cursorMode);

        // Apply the result of a finished add/edit form.
        if (form && form->result != AppForm::Result::Pending) {
            using R = AppForm::Result;
            if (form->result == R::Saved) {
                if (formIdx < 0) {
                    entries.push_back(form->app);
                    sel = (int)entries.size() - 1;
                } else {
                    entries[formIdx] = form->app;
                }
                persist();
            } else if (form->result == R::Deleted && formIdx >= 0) {
                entries.erase(entries.begin() + formIdx);
                sel = std::max(0, std::min(sel, (int)entries.size() - 1));
                persist();
            }
            form.reset();
            rebuildLabels();
        }
        n = (int)entries.size();
        if (n == 0) sel = 0;
        else sel = std::clamp(sel, 0, n - 1);
        const int tiles = n;

        // Smooth scrolling so the selected row stays roughly centered.
        const int rows = (tiles + L.cols - 1) / L.cols;
        const float rowH = float(L.tileH + L.gap);
        if (L.twoRows) {  // sideways scrolling: keep the selected column near the middle
            const float colW = float(L.tileW + L.gap);
            const float maxX = std::max(0.f, L.x0 * 2 + ((tiles + 1) / 2) * colW - L.gap - w);
            const float targetX = L.x0 + (sel / 2) * colW - (w - L.tileW) / 2.0f;
            scrollX = approach(scrollX, std::clamp(targetX, 0.f, maxX), 12.f);
            scrollY = 0.f;
        } else {
            float maxScroll = std::max(0.f, L.topPad + rows * rowH - L.gap + L.topPad / 2 - h);
            float target = L.topPad + (sel / L.cols) * rowH - (h - L.tileH) / 2.0f;
            target = std::clamp(target, 0.f, maxScroll);
            scrollY = approach(scrollY, target, 12.f);
            scrollX = 0.f;
        }

        const Theme& theme = themes[themeIndex];
        SDL_SetRenderDrawColor(ren, theme.background.r, theme.background.g, theme.background.b, 255);
        SDL_RenderClear(ren);
#if SDL_IMAGE_VERSION_ATLEAST(2, 6, 0)
        if (!wallpaperFrames.empty()) {
            const SDL_Rect dst = wallpaperRect(wallpaperW, wallpaperH, w, h, wallpaper.mode);
            SDL_RenderCopy(ren, wallpaperFrames[wallpaperFrame], nullptr, &dst);
        } else if (wallpaperTex) {
#else
        if (wallpaperTex) {
#endif
            const SDL_Rect dst = wallpaperRect(wallpaperW, wallpaperH, w, h, wallpaper.mode);
            SDL_RenderCopy(ren, wallpaperTex, nullptr, &dst);
            if (slideshowNext) {
                const float p = std::clamp(float(now - slideshowTransitionAt) / 1000.f, 0.f, 1.f);
                SDL_SetTextureAlphaMod(slideshowNext, (Uint8)(255 * p));
                const SDL_Rect nextDst = wallpaperRect(slideshowNextW, slideshowNextH, w, h, wallpaper.mode);
                SDL_RenderCopy(ren, slideshowNext, nullptr, &nextDst);
                SDL_SetTextureAlphaMod(slideshowNext, 255);
            }
            if (wallpaper.dim > 0) {  // darken so the tiles and text stay readable
                SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
                SDL_SetRenderDrawColor(ren, 0, 0, 0, (Uint8)(wallpaper.dim * 255 / 100));
                SDL_RenderFillRect(ren, nullptr);
                SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
            }
        }

        // Selection highlight eases in and out; the most highlighted tile is drawn last (on top).
        if ((int)focus.size() != tiles) focus.assign(tiles, 0.f);
        for (int i = 0; i < tiles; ++i) focus[i] = approach(focus[i], i == sel ? 1.f : 0.f, 14.f);
        std::vector<int> order(tiles);
        for (int i = 0; i < tiles; ++i) order[i] = i;
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return focus[a] < focus[b]; });

        for (const int i : order) {
            const float f = focus[i];
            // Entrance: tiles fade in and rise one after another when the launcher starts.
            float appear = 1.f;
            if (animSpeed > 0.f) {
                const float p = std::clamp((float(now - startTicks) * animSpeed - i * 45.f) / 340.f, 0.f, 1.f);
                appear = 1.f - (1.f - p) * (1.f - p) * (1.f - p);
            }
            if (appear <= 0.f) continue;
            const Uint8 alpha = (Uint8)(255 * appear);
            const int col = L.twoRows ? i / 2 : i % L.cols, row = L.twoRows ? i % 2 : i / L.cols;
            SDL_Rect r{L.x0 + col * (L.tileW + L.gap) - (int)scrollX,
                       (int)(L.topPad + row * rowH - scrollY + (1.f - appear) * L.tileH * 0.15f), L.tileW, L.tileH};
            if (r.y + r.h < 0 || r.y > h || r.x + r.w < 0 || r.x > w) continue;
            float launchT = 1.f;  // 0..1 over the pop that follows launching an app
            if (i == launchIdx) launchT = std::clamp(float(now - launchStart) / 380.f, 0.f, 1.f);
            const bool popping = (i == launchIdx && launchT < 1.f);
            const float grow = 0.04f * f + (popping ? 0.12f * (1.f - launchT) : 0.f);
            const int dx = (int)(L.tileW * grow), dy = (int)(L.tileH * grow);
            r.x -= dx; r.y -= dy; r.w += 2 * dx; r.h += 2 * dy;

            SDL_Color c = theme.tile;
            if (i < n) {
                SDL_Color hashed = colorFor(entries[i].name);
                c = SDL_Color{Uint8((int(theme.tile.r) + hashed.r) / 2),
                              Uint8((int(theme.tile.g) + hashed.g) / 2),
                              Uint8((int(theme.tile.b) + hashed.b) / 2), 255};
            }
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);  // opacity < 100% shows the wallpaper through
            SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, (Uint8)(tileStyle.opacity * 255 / 100 * appear));
            SDL_RenderFillRect(ren, &r);
            if (popping) {  // brief flash on the launched tile
                SDL_SetRenderDrawColor(ren, 255, 255, 255, (Uint8)(110 * (1.f - launchT)));
                SDL_RenderFillRect(ren, &r);
            }
            const bool bad = (i == sel && i == errIdx && SDL_GetTicks() < errUntil);
            if (f > 0.02f || bad) {
                const Uint8 ba = bad ? 255 : (Uint8)(255 * f * appear);
                SDL_SetRenderDrawColor(ren, bad ? 255 : theme.accent.r, bad ? 60 : theme.accent.g, bad ? 60 : theme.accent.b, ba);
                for (int t = 0; t < 4; ++t) {
                    SDL_Rect b{r.x + t, r.y + t, r.w - 2 * t, r.h - 2 * t};
                    SDL_RenderDrawRect(ren, &b);
                }
            }
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);

            const TileLabel* lb = i < (int)labels.size() ? &labels[i] : nullptr;
            const bool hasLabel = lb && !lb->lines.empty();
            const bool hasIcon = i < (int)iconTex.size() && iconTex[i];
            const int labelH = hasLabel ? lb->height + 16 : 8;  // room for the name under the icon
            if (hasIcon) {
                const int area = std::max(8, std::min(r.w - 24, r.h - labelH - 16));  // square space for the icon
                const double s = std::min(double(area) / iconW[i], double(area) / iconH[i]);
                const int iw = int(iconW[i] * s), ih = int(iconH[i] * s);
                SDL_Rect d{r.x + (r.w - iw) / 2, r.y + 10 + (area - ih) / 2, iw, ih};
                SDL_SetTextureAlphaMod(iconTex[i], alpha);
                SDL_RenderCopy(ren, iconTex[i], nullptr, &d);
            }
            if (hasLabel) {  // 1-2 lines, never scaled; a dark outline keeps them readable on any background
                const int ly = hasIcon ? r.y + r.h - lb->height - 12 : r.y + (r.h - lb->height) / 2;
                for (size_t k = 0; k < lb->lines.size(); ++k) {
                    const LabelLine& ln = lb->lines[k];
                    const int lx = r.x + (r.w - ln.w) / 2, ty = ly + (int)k * lb->lineSkip;
                    if (ln.outline) {
                        SDL_Rect o{lx - lb->pad, ty - lb->pad, ln.ow, ln.oh};
                        SDL_SetTextureAlphaMod(ln.outline, alpha);
                        SDL_RenderCopy(ren, ln.outline, nullptr, &o);
                    }
                    if (ln.fill) {
                        SDL_Rect d{lx, ty, ln.w, ln.h};
                        SDL_SetTextureAlphaMod(ln.fill, alpha);
                        SDL_RenderCopy(ren, ln.fill, nullptr, &d);
                    }
                }
            }
        }

        Gfx g{ren, font, w, h};
        drawGearButton(ren, theme, w, !screens.empty() || gearFocused);
        if (!form && screens.empty())
            drawHint(g, "A launch    Y edit    Up / Tab focus gear    A / X open settings    Back quit", w * 9 / 10,
                     h - h / 30, true, theme.muted);

        // Menus and forms fade in and slide up when they open (and again when another one replaces them).
        {
            const bool modalOpen = form || !screens.empty();
            const void* key = form ? (const void*)form.get() : (screens.empty() ? nullptr : (const void*)screens.back().get());
            const int view = form ? form->view() : 0;
            if (modalOpen && !wasModalOpen) modalRootStart = now;
            if (key != lastModalKey || view != lastModalView) {
                modalStart = now;
                lastModalKey = key;
                lastModalView = view;
            }
            wasModalOpen = modalOpen;
            auto progress = [&](Uint32 start, float ms) {
                if (animSpeed <= 0.f) return 1.f;
                const float p = std::clamp(float(now - start) * animSpeed / ms, 0.f, 1.f);
                return 1.f - (1.f - p) * (1.f - p) * (1.f - p);
            };
            const float content = progress(modalStart, 230.f), backdrop = progress(modalRootStart, 200.f);
            const int th = font ? TTF_FontHeight(font) : 20;
            setUiTransition(content, (int)((1.f - content) * th * 1.2f), backdrop);
        }
        if (form) form->draw(g);
        else if (!screens.empty()) screens.back()->draw(g, theme);
        setUiTransition(1.f, 0, 1.f);
        if (SDL_GetTicks() < statusUntil)
            drawText(g, status, w / 2, h / 30, theme.foreground, true, true);
        SDL_RenderPresent(ren);
    }

    for (auto& l : labels) freeTileLabel(l);
    clearTextCache();
    if (font) TTF_CloseFont(font);
    for (auto* controller : pads) SDL_GameControllerClose(controller);
    for (auto* joystick : rawPads) SDL_JoystickClose(joystick);
    if (wallpaperTex) SDL_DestroyTexture(wallpaperTex);
    clearSlideshowNext();
    clearWallpaperAnimation();
    for (auto* t : iconTex) if (t) SDL_DestroyTexture(t);
    IMG_Quit();
    TTF_Quit();
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
#ifdef _WIN32
    if (updateHandoffStarted) return static_cast<int>(kUpdateHandoffExitCode);
#endif
    return 0;
}
