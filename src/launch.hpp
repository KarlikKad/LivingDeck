#pragma once
#include <cstdint>
#include <string>
#include <vector>

enum class AppType { Binary, AppImage, Flatpak, Snap, WindowsShortcut, WindowsBatch, WindowsPowerShell };

struct App {
    std::string name;
    AppType type;
    std::string target;             // binary/AppImage path, Flatpak app id, or Snap name
    std::vector<std::string> args;  // extra arguments passed to the app
    std::string icon{};             // icon name or image path (from the .desktop file); empty = look one up
};

// Starts the app detached from the launcher. On failure returns false and fills `error`.
using ChildProcess = std::intptr_t;
bool launchApp(const App& app, ChildProcess& childPid, std::string& error);

// Returns true once the launched process has exited, including after a crash.
bool childFinished(ChildProcess childPid);
