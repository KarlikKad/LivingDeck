# LivingDeck

A fullscreen, controller-friendly Linux app launcher built with C++17 and SDL2.

[Visit the LivingDeck website](https://karlikkad.github.io/LivingDeck/).
Česká verze: [web LivingDecku](https://karlikkad.github.io/LivingDeck/cs/).

On first launch, choose English or Czech in the language picker; LivingDeck
remembers your choice. Change it later under **Settings → Language**. The first
choice is preselected from your system locale. You can also set
`LIVINGDECK_LANG=en` or `LIVINGDECK_LANG=cs` to choose a language manually.

## Features

- Keyboard and gamepad navigation
- Binary, AppImage, Flatpak, and Snap applications on Linux
- Windows programs, `.lnk` shortcuts, `.cmd`/`.bat` files, and `.ps1` scripts
- Add, edit, and remove apps from inside the launcher
- Themes, wallpapers, animated GIF/WEBP wallpapers, and slideshow folders
- App icons and configurable tile layouts
- Portable AppImage packaging
- Built-in stable-release update checks from Settings
- AppStream metadata for software catalogs

## Controller support

LivingDeck uses SDL2 GameController mappings when available. The standard SDL
button labels map as follows: D-pad navigates; **A** activates/launches; **B**
backs out or cancels; **X** opens Settings; **Y** edits the selected app; and
**Back/Select** quits from the main screen. Either shoulder button toggles focus
on the Settings gear from the main screen. Button actions depend on the current
screen. **Start** accepts a text-entry form or the first-launch language picker.

The left stick navigates when its horizontal or vertical axis passes a threshold
of 16,000 (SDL axis range is approximately -32,768 to 32,767). Navigation is
triggered when crossing the threshold; holding the stick does not repeat.
Connected controllers share navigation input. Devices without an SDL
GameController mapping use a limited raw-joystick fallback: buttons 0–3 are
A/B/X/Y, 4–5 toggle the Settings gear, 6 is Back, and 7 is Start; hat 0 and
axes 0/1 provide directional input. These raw button numbers vary by device, so
some unmapped controllers may need an SDL mapping database. Place
`gamecontrollerdb.txt` in `~/.config/livingdeck/` to add mappings. There is
currently no in-app button remapping.

## Dependencies

- CMake
- Ninja
- SDL2
- SDL2_ttf
- SDL2_image
- nlohmann-json

On Ubuntu/Debian:

```bash
sudo apt install build-essential cmake ninja-build \
  libsdl2-dev libsdl2-ttf-dev libsdl2-image-dev nlohmann-json3-dev
```

On Arch Linux or CachyOS:

```bash
sudo pacman -S --needed base-devel cmake ninja sdl2 sdl2_image \
  sdl2_ttf nlohmann-json
```

On Fedora or another RPM-based distribution:

```bash
sudo dnf install gcc-c++ cmake ninja-build SDL2-devel \
  SDL2_image-devel SDL2_ttf-devel json-devel
```

## Build

Run these commands from the project directory on any supported distribution:

```bash
cmake -S . -B build -G Ninja
cmake --build build
./build/livingdeck
```

To build an Arch package on Arch Linux or CachyOS:

```bash
cd packaging
makepkg -si
```

To build an RPM package on Fedora:

```bash
sudo dnf install rpm-build
mkdir -p ~/rpmbuild/{BUILD,BUILDROOT,RPMS,SOURCES,SPECS,SRPMS}
tar --transform 's,^,livingdeck-0.2.0/,' \
  --exclude=.git --exclude=build --exclude=dist \
  -czf ~/rpmbuild/SOURCES/livingdeck-0.2.0.tar.gz .
cp packaging/livingdeck.spec ~/rpmbuild/SPECS/
rpmbuild -ba ~/rpmbuild/SPECS/livingdeck.spec
```

## Packages

### Download LivingDeck

**[Open the latest LivingDeck release](https://github.com/KarlikKad/LivingDeck/releases/latest).**

You do not need to clone the source code or use the command line to download a
package. Choose one file from the release:

- Arch Linux: `.pkg.tar.zst`
- Debian/Ubuntu: `.deb`
- Fedora/RHEL-based distributions: `.rpm`
- Most other distributions: portable `.AppImage`
- Windows 10/11 x64: `LivingDeck-Setup-x64.exe` (installer) or `LivingDeck-Windows-x64.zip` (portable)

For an AppImage, download the `.AppImage` file, allow it to run in your file
manager's Properties/Permissions dialog, then double-click it. Alternatively:

```bash
chmod +x LivingDeck-*-x86_64.AppImage
./LivingDeck-*-x86_64.AppImage
```

The AppImage release includes update information and a matching `.zsync` file.
With [AppImageUpdate](https://github.com/AppImageCommunity/AppImageUpdate)
installed, you can use it to download only the changed parts of a newer release.

On Windows, run `LivingDeck-Setup-x64.exe` to install LivingDeck for your user;
it adds a Start Menu shortcut and offers an optional desktop shortcut. The
portable ZIP can instead be extracted and run without installation.
When using Windows Shell Launcher, map LivingDeck's update handoff exit code
`19524` (`0x4C44`) to **Do nothing**. This lets the detached updater install
the update before Shell Launcher starts LivingDeck again.

Scripts should wait for the application they start so LivingDeck can keep its
window hidden until that application exits. In PowerShell, use
`Start-Process -FilePath "C:\Path\To\App.exe" -Wait` or invoke the program
directly with `&`. In batch files, invoke the program directly or use
`start /wait`. Detached child processes cannot be reliably distinguished from
the app itself.

For a Debian/Ubuntu package, open the downloaded `.deb` with your software
installer, or install it from a terminal with `sudo apt install ./livingdeck_*.deb`.
For Fedora, open the `.rpm` with the software installer, or use
`sudo dnf install ./livingdeck-*.rpm`. On Arch Linux, install the `.pkg.tar.zst`
with `sudo pacman -U ./livingdeck-*.pkg.tar.zst`.

The release workflow builds packages for Linux and Windows and publishes them on
the latest release whenever a version tag is pushed. Choose **Settings → Check
for updates** to check for a newer stable release. If one is available, choose
the displayed version to open the release page and install the package for your
platform. Update checks on Linux require `curl`; Windows uses the system
`curl.exe`. For source code and project details, see the
[LivingDeck repository](https://github.com/KarlikKad/LivingDeck).

## Configuration

The launcher stores app and user settings in:

```text
~/.config/livingdeck/
```

On Windows, configuration is stored in `%APPDATA%\LivingDeck\`.

Apps can be added from the launcher UI. No manual configuration is required.
The app list is stored as JSON in `apps.json`. If the file contains invalid JSON
or invalid app fields, LivingDeck reports the problem and leaves the file and
current app list untouched so the data can be repaired without losing entries.
The same protection applies to `settings.json`; invalid settings are reported
and are not saved over until the file is repaired. Before reporting an invalid
file, LivingDeck creates a timestamped sibling backup such as
`apps.json.invalid-20261206-151500-123`. To restore a backup, close LivingDeck
and copy that backup over the original JSON file. You can also edit the original
file directly; keep the backup until the repaired file loads successfully.

Example:

```json
{
  "apps": [
    {
      "name": "Text Editor",
      "type": "binary",
      "target": "/usr/bin/gedit",
      "args": [],
      "icon": ""
    }
  ]
}
```

## License

LivingDeck is released under the MIT License. See the [LICENSE](LICENSE) file
for the complete license text.

## Project checklist

See [TODO.md](TODO.md) for planned testing, reliability, usability, and
distribution work.
