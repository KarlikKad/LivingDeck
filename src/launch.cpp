#include "launch.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <string>
#include <vector>
#else
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <cctype>
#include <filesystem>

#ifndef _WIN32
extern char** environ;
#endif

namespace {

#ifdef _WIN32
std::wstring wide(const std::string& text) {
    if (text.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, nullptr, 0);
    if (n <= 0) return {};
    std::wstring result(static_cast<size_t>(n), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, result.data(), n) <= 0)
        return {};
    result.pop_back();
    return result;
}

std::wstring quote(const std::wstring& value) {
    std::wstring out = L"\"";
    size_t slashes = 0;
    for (wchar_t c : value) {
        if (c == L'\\') { ++slashes; continue; }
        if (c == L'"') out.append(slashes * 2 + 1, L'\\');
        else out.append(slashes, L'\\');
        out += c;
        slashes = 0;
    }
    out.append(slashes * 2, L'\\');
    out += L'"';
    return out;
}

enum class WindowsTarget { Executable, Shortcut, Batch, PowerShell };

WindowsTarget windowsTarget(const std::string& path) {
    const size_t dot = path.find_last_of('.');
    if (dot == std::string::npos) return WindowsTarget::Executable;
    std::string ext = path.substr(dot);
    for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (ext == ".lnk") return WindowsTarget::Shortcut;
    if (ext == ".cmd" || ext == ".bat") return WindowsTarget::Batch;
    if (ext == ".ps1") return WindowsTarget::PowerShell;
    return WindowsTarget::Executable;
}

std::wstring quotedArguments(const std::vector<std::string>& args) {
    std::wstring result;
    for (const auto& arg : args) result += L" " + quote(wide(arg));
    return result;
}
#endif

#ifndef _WIN32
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
#endif

}  // namespace

bool launchApp(const App& app, ChildProcess& childPid, std::string& error) {
#ifdef _WIN32
    const std::wstring target = wide(app.target);
    if (target.empty()) {
        error = "Target path is not valid UTF-8";
        return false;
    }
    if (app.type == AppType::AppImage || app.type == AppType::Flatpak || app.type == AppType::Snap) {
        error = "This app type is only available on Linux";
        return false;
    }
    WindowsTarget kind = windowsTarget(app.target);
    switch (app.type) {
        case AppType::WindowsShortcut: kind = WindowsTarget::Shortcut; break;
        case AppType::WindowsBatch: kind = WindowsTarget::Batch; break;
        case AppType::WindowsPowerShell: kind = WindowsTarget::PowerShell; break;
        default: break;  // Binary entries keep extension-based dispatch for compatibility.
    }
    if (kind == WindowsTarget::Shortcut) {
        const std::wstring parameters = quotedArguments(app.args);
        SHELLEXECUTEINFOW info{};
        info.cbSize = sizeof(info);
        info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
        info.lpVerb = L"open";
        info.lpFile = target.c_str();
        info.lpParameters = parameters.empty() ? nullptr : parameters.c_str();
        info.nShow = SW_SHOWNORMAL;
        if (!ShellExecuteExW(&info)) {
            error = app.target + ": Windows error " + std::to_string(GetLastError());
            return false;
        }
        childPid = reinterpret_cast<ChildProcess>(info.hProcess);
        return true;
    }

    std::wstring command;
    std::wstring workingDirectory;
    if (kind == WindowsTarget::Batch) {
        // cmd.exe's /s /c form requires the complete batch invocation to be
        // enclosed in an extra pair of quotes.
        std::wstring invocation = quote(target) + quotedArguments(app.args);
        command = L"cmd.exe /d /s /c \"" + invocation + L"\"";
    } else if (kind == WindowsTarget::PowerShell) {
        command = L"powershell.exe -NoProfile -ExecutionPolicy Bypass -File " +
                  quote(target) + quotedArguments(app.args);
    } else {
        command = quote(target) + quotedArguments(app.args);
    }
    if (kind == WindowsTarget::Batch || kind == WindowsTarget::PowerShell)
        workingDirectory = std::filesystem::u8path(app.target).parent_path().wstring();
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    const bool trackDescendants =
        kind == WindowsTarget::Batch || kind == WindowsTarget::PowerShell;
    HANDLE processJob = trackDescendants ? CreateJobObjectW(nullptr, nullptr) : nullptr;
    if (trackDescendants && !processJob) {
        error = app.target + ": could not create Windows process job (error " +
                std::to_string(GetLastError()) + ")";
        return false;
    }
    const DWORD creationFlags = CREATE_NEW_PROCESS_GROUP |
                                (trackDescendants ? CREATE_SUSPENDED : 0);
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE,
                        creationFlags, nullptr,
                        workingDirectory.empty() ? nullptr : workingDirectory.c_str(),
                        &startup, &process)) {
        error = app.target + ": Windows error " + std::to_string(GetLastError());
        if (processJob) CloseHandle(processJob);
        return false;
    }
    if (trackDescendants && !AssignProcessToJobObject(processJob, process.hProcess)) {
        const DWORD code = GetLastError();
        TerminateProcess(process.hProcess, code);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        CloseHandle(processJob);
        error = app.target + ": could not track launched processes (Windows error " +
                std::to_string(code) + ")";
        return false;
    }
    if (trackDescendants && ResumeThread(process.hThread) == static_cast<DWORD>(-1)) {
        const DWORD code = GetLastError();
        TerminateProcess(process.hProcess, code);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        CloseHandle(processJob);
        error = app.target + ": could not start script (Windows error " +
                std::to_string(code) + ")";
        return false;
    }
    CloseHandle(process.hThread);
    if (trackDescendants) {
        CloseHandle(process.hProcess);
        childPid = reinterpret_cast<ChildProcess>(processJob);
    } else {
        childPid = reinterpret_cast<ChildProcess>(process.hProcess);
    }
    return true;
#else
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
        case AppType::WindowsShortcut:
        case AppType::WindowsBatch:
        case AppType::WindowsPowerShell:
            error = "This app type is only available on Windows";
            return false;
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
#endif
}

bool childFinished(ChildProcess childPid) {
#ifdef _WIN32
    if (childPid == 0) return true;
    HANDLE process = reinterpret_cast<HANDLE>(childPid);
    if (WaitForSingleObject(process, 0) != WAIT_OBJECT_0) return false;
    CloseHandle(process);
    return true;
#else
    if (childPid <= 0) return true;
    int status = 0;
    const pid_t result = waitpid(childPid, &status, WNOHANG);
    return result == childPid || (result < 0 && errno == ECHILD);
#endif
}
