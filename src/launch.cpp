#include "launch.hpp"

#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdlib>
#include <cstring>
#include <cerrno>

extern char** environ;

namespace {

// Removes every ':'-separated entry of `value` that starts with `prefix`.
std::string stripPrefixEntries(const std::string& value, const std::string& prefix) {
    std::string out;
    size_t start = 0;
    while (start <= value.size()) {
        size_t end = value.find(':', start);
        if (end == std::string::npos) end = value.size();
        std::string part = value.substr(start, end - start);
        if (!part.empty() && part.compare(0, prefix.size(), prefix) != 0) {
            if (!out.empty()) out += ':';
            out += part;
        }
        start = end + 1;
    }
    return out;
}

// Copy of our environment without anything that points into the AppImage we may be running from
// (LD_LIBRARY_PATH, XDG_DATA_DIRS, GTK/Qt plugin paths, ...). Otherwise launched apps can load
// our bundled libraries and crash.
std::vector<std::string> cleanEnvironment() {
    const char* appdirC = getenv("APPDIR");
    const std::string appdir = appdirC ? appdirC : "";
    std::vector<std::string> env;
    for (char** e = environ; e && *e; ++e) {
        std::string kv = *e;
        size_t eq = kv.find('=');
        if (eq == std::string::npos) continue;
        std::string key = kv.substr(0, eq);
        std::string val = kv.substr(eq + 1);
        if (key == "APPDIR" || key == "APPIMAGE" || key == "ARGV0" || key == "OWD") continue;
        if (!appdir.empty() && val.find(appdir) != std::string::npos) {
            val = stripPrefixEntries(val, appdir);
            if (val.empty()) continue;
        }
        env.push_back(key + "=" + val);
    }
    return env;
}

}  // namespace

bool launchApp(const App& app, pid_t& childPid, std::string& error) {
    std::vector<std::string> argv;
    switch (app.type) {
        case AppType::Binary:
            argv = {app.target};
            break;
        case AppType::AppImage:
            if (access(app.target.c_str(), X_OK) != 0) {
                error = "AppImage missing or not executable (chmod +x): " + app.target;
                return false;
            }
            argv = {app.target};
            break;
        case AppType::Flatpak:
            argv = {"flatpak", "run", app.target};
            break;
        case AppType::Snap:
            argv = {"snap", "run", app.target};
            break;
    }
    argv.insert(argv.end(), app.args.begin(), app.args.end());

    std::vector<char*> cargv;
    for (auto& s : argv) cargv.push_back(const_cast<char*>(s.c_str()));
    cargv.push_back(nullptr);

    std::vector<std::string> envStr = cleanEnvironment();
    std::vector<char*> cenv;
    for (auto& s : envStr) cenv.push_back(const_cast<char*>(s.c_str()));
    cenv.push_back(nullptr);

    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);

    // New session (so the app is independent of us), default signal handling, empty signal mask.
    posix_spawnattr_t attr;
    posix_spawnattr_init(&attr);
    sigset_t all, none;
    sigfillset(&all);
    sigemptyset(&none);
    posix_spawnattr_setsigdefault(&attr, &all);
    posix_spawnattr_setsigmask(&attr, &none);
    posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSID | POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETSIGMASK);

    pid_t pid = -1;
    int rc = posix_spawnp(&pid, cargv[0], &fa, &attr, cargv.data(), cenv.data());

    posix_spawn_file_actions_destroy(&fa);
    posix_spawnattr_destroy(&attr);

    if (rc != 0) {
        error = std::string(cargv[0]) + ": " + strerror(rc);
        return false;
    }
    childPid = pid;
    return true;
}

bool childFinished(pid_t childPid) {
    if (childPid <= 0) return true;
    int status = 0;
    const pid_t result = waitpid(childPid, &status, WNOHANG);
    return result == childPid || (result < 0 && errno == ECHILD);
}
