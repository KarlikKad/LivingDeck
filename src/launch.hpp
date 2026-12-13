#pragma once
#include <string>
#include <vector>
#include <sys/types.h>

enum class AppType { Binary, AppImage, Flatpak, Snap };

struct App {
    std::string name;
    AppType type;
    std::string target;             // binary/AppImage path, Flatpak app id, or Snap name
    std::vector<std::string> args;  // extra arguments passed to the app
    std::string icon{};             // icon name or image path (from the .desktop file); empty = look one up
};

// Starts the app detached from the launcher. On failure returns false and fills `error`.
bool launchApp(const App& app, pid_t& childPid, std::string& error);

// Returns true once the launched process has exited, including after a crash.
bool childFinished(pid_t childPid);
