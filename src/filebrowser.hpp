#pragma once
#include <string>
#include <vector>

#include "ui.hpp"

// Controller-friendly file picker. A = open folder / choose file, B = parent folder,
// Left/Right = page up/down, X = show hidden files, Y = show all files, Back = cancel.
class FileBrowser {
public:
    enum class Kind { Executable, WindowsShortcut, WindowsBatch, WindowsPowerShell, AppImage, Image, Folder };
    FileBrowser(Kind kind, const std::string& startPath);
    void press(Btn b);
    void draw(const Gfx& g) const;
    bool selectingFolder() const { return kind == Kind::Folder; }

    bool finished = false, accepted = false;
    std::string path;  // the chosen file when accepted

private:
    struct Item { std::string name; bool isDir; };
    void load(const std::string& dirPath);
    void goUp();
    Kind kind;
    std::string dir;
    std::vector<Item> items;
    int sel = 0;
    bool showHidden = false, showAll = false;
};
