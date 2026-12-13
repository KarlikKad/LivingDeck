#pragma once
#include <SDL.h>
#include <SDL_ttf.h>

#include <memory>
#include <string>
#include <vector>

#include "launch.hpp"

enum class Btn { Left, Right, Up, Down, A, B, X, Y, Start, Back };

struct Gfx { SDL_Renderer* ren; TTF_Font* font; int w, h; };

// Small drawing helpers shared by the screens.
int textHeight(const Gfx& g);
void fillRect(const Gfx& g, SDL_Rect r, SDL_Color c);
void dimScreen(const Gfx& g);
void setInputHintMode(bool controller);
void setInputHintsEnabled(bool enabled);
bool inputHintsEnabled();
std::string formatInputHint(const std::string& text);
bool controllerHintMode();

class FileBrowser;
class InstalledPicker;

void drawText(const Gfx& g, const std::string& s, int x, int y,
              SDL_Color c = SDL_Color{255, 255, 255, 255}, bool centerX = false, bool shadow = false);
void clearTextCache();

// A hint line such as "A choose    B back" near the bottom edge. The parts (separated by two or more spaces)
// are wrapped onto up to 3 lines of at most maxWidth pixels, ending at bottomY.
void drawHint(const Gfx& g, const std::string& text, int maxWidth, int bottomY, bool shadow = false,
              SDL_Color color = SDL_Color{150, 150, 170, 255}, bool keybinds = true);

// Fade/slide for everything drawn through the helpers below (menus, forms, keyboards): content is drawn at
// `alpha` (0..1) and `offsetY` pixels lower; the dark backdrop uses `backdropAlpha`. Reset with (1, 0, 1).
void setUiTransition(float alpha, int offsetY, float backdropAlpha);

// "-c 'echo hi'" <-> {"-c", "echo hi"}
std::vector<std::string> splitArgs(const std::string& s);
std::string joinArgs(const std::vector<std::string>& v);

// Controller-driven text entry. Physical keyboard typing works too (text()/backspace()).
class OnScreenKeyboard {
public:
    OnScreenKeyboard(std::string title, std::string initial, int layout = 0);
    void press(Btn b);
    void text(const std::string& s) { value += s; }
    void backspace();
    void draw(const Gfx& g) const;

    bool finished = false, accepted = false;
    std::string title, value;

private:
    struct Key { std::string label; char ch; int kind; };  // kind: 0 char 1 shift 2 space 3 back 4 done 5 cancel
    void activate();
    std::vector<std::vector<Key>> rows;
    int row = 0, col = 0;
    bool shift = false;
};

// Add/edit form for one app entry. Check `result` after each input.
class AppForm {
public:
    enum class Result { Pending, Saved, Deleted, Cancelled };
    AppForm(const App& initial, bool isNew, int keyboardLayout = 0);
    ~AppForm();
    void press(Btn b);
    void text(const std::string& s);   // physical keyboard text goes to the keyboard or the list search
    void backspace();
    bool typing() const;               // an on-screen keyboard is open (Enter then means "done")
    int view() const;                  // which part is showing: 0 form, 1 keyboard, 2 file browser, 3 list, 4 list search
    void draw(const Gfx& g) const;

    App app;
    bool isNew;
    int keyboardLayout = 0;
    Result result = Result::Pending;

private:
    void cycleType(int dir);
    void openKeyboard(int field, const std::string& title, const std::string& initial);
    void save();
    std::string argsText, message;
    std::vector<int> rows;  // 0 name 1 type 2 target 3 args 5 delete 8 Save/Cancel buttons
    int targetPart = 0;     // Target line focus: 0 text field, 1 icon button
    int buttonPart = 0;     // button line focus: 0 Save, 1 Cancel
    int row = 0, field = -1;
    std::unique_ptr<OnScreenKeyboard> osk;
    std::unique_ptr<FileBrowser> browser;
    std::unique_ptr<InstalledPicker> picker;
};
