# WoodyShot

WoodyShot is a size-focused fork of [Flameshot](https://github.com/flameshot-org/flameshot)
for simple, fast screenshots.

## Features

- Whole-desktop capture overlay with the screen under the mouse selected by
  default.
- The selection can be dragged to another monitor.
- In-app annotation tools for arrows, boxes, circles, pens, markers, pixelation,
  and blur.
- Saving writes directly to `~/Pictures/Screenshots/` as
  `WoodyShot_YYYYMMDD_hhmmss.png`; the save dialog is skipped.
- The tray menu shows the current global keys for **Take Screenshot**
  (`Ctrl+Shift+X`) and **Capture and Pin** (`Ctrl+Shift+P`). Capture and Pin
  opens the selection overlay without a default selection, then pins the
  region as soon as the drag is released; a stray click or mouse release does
  not pin the full screen. Hover a pinned image and click the pencil button to
  edit it. The pinned-image editor uses the same round buttons as the normal
  capture editor (pen, arrow, rectangle, circle, undo, redo, cancel, accept);
  the pinned image's bounds are fixed and cannot be moved or resized while
  editing. On Linux
  Wayland, confirm the GNOME “Add Keyboard Shortcuts” dialog on first run.
- The interface language follows the system locale. English, Simplified
  Chinese, and Traditional Chinese are bundled.
- This lite build has no configuration window. Edit `woodyshot.ini` directly
  to change settings.

## Install on Linux

Copy the AppImage to a directory on your `PATH` and make it executable:

```shell
install -Dm755 dist/WoodyShot-15.0.0-lite-x86_64.AppImage ~/.local/bin/woodyshot
```

If an older Flameshot binary is already installed as `~/.local/bin/woodyshot`,
replace it. An old binary still writes to the old
`~/Pictures/Screenshots/Flameshot_*.png` path and filename.

## Usage

Running `woodyshot` without arguments starts the background instance and shows
the tray icon when a tray area is available. Right-click the tray icon to take
a screenshot, open the save folder, or quit WoodyShot.

Capture with the GUI:

```shell
woodyshot gui
```

Capture with a custom save path:

```shell
woodyshot gui -p ~/myStuff/captures
```

Capture after a delay:

```shell
woodyshot gui -d 2000
```

Fullscreen capture without the GUI:

```shell
woodyshot full -p ~/myStuff/captures -d 5000
```

Capture the screen containing the mouse and print PNG bytes:

```shell
woodyshot screen -r
```

On Windows, `woodyshot.exe` is a GUI executable and does not print to the
console. Use `woodyshot-cli.exe` when console output is needed.

## systemd service

The background tray process can be installed as a user service or as a
system-level template directly from the command line. The command copies the
running binary into `~/.local/bin/woodyshot` (or `/usr/local/bin/woodyshot` for
a system service) and writes the unit file, so it does not depend on the source
or deployment directory.

User service, started with the graphical session:

```shell
woodyshot install systemd
```

System service, running as a desktop user:

```shell
sudo woodyshot install systemd --system "$USER"
```

Use `--no-start` to write the files without enabling or starting the service,
and `--uninstall` to stop and remove it. The system unit reads
`/etc/default/woodyshot`; use it to override `DISPLAY` or set Wayland values
such as `WAYLAND_DISPLAY=wayland-0` and `QT_QPA_PLATFORM=wayland`.

When the command is run from the AppImage, the AppImage itself is copied, so
the installed service does not depend on where the AppImage was downloaded.

## Global shortcuts

On Linux, WoodyShot registers the two screenshot actions with the desktop
portal's GlobalShortcuts interface. The defaults are `Ctrl+Shift+X` for
activate screenshot and `Ctrl+Shift+P` for screenshot and pin to desktop.

Check the configured keys and the portal's current registration:

```shell
woodyshot shortcuts --check
```

Re-submit the shortcuts to the portal after the daemon or portal restarted:

```shell
woodyshot shortcuts --apply
```

Change a key and submit it in one command:

```shell
woodyshot shortcuts --take-screenshot "Ctrl+Shift+X" \
  --take-screenshot-pin "Ctrl+Shift+P" --apply
```

The first registration on GNOME opens a confirmation dialog from the desktop
portal; accept it to let the shortcuts take effect. `--check` prints the
daemon's session state, the configured keys and the keys currently registered
with the portal.

## Configuration

Linux: `~/.config/woodyshot/woodyshot.ini`

Windows: `C:\Users\{YOURNAME}\AppData\Roaming\woodyshot\woodyshot.ini`

Portable Windows builds read `woodyshot.ini` next to the executable.

Useful settings:

```ini
[General]
savePath=/home/user/Pictures/Screenshots
filenamePattern=WoodyShot_%Y%m%d_%H%M%S
saveAsFileExtension=.png
uiLanguage=auto
```

`uiLanguage` accepts `auto`, `en`, `zh_CN`, and `zh_TW`.

## Keyboard shortcuts

| Key | Action |
| --- | --- |
| `Ctrl+Shift+X` | Start capture (global) |
| `Ctrl+Shift+P` | Capture and pin to the desktop (global) |
| `P` | Pencil |
| `D` | Line |
| `A` | Arrow |
| `S` | Selection |
| `R` | Rectangle |
| `C` | Circle |
| `M` | Marker |
| `B` | Pixelate |
| `Ctrl+C` | Copy to clipboard |
| `Ctrl+S` | Save |
| `Ctrl+Z` | Undo |
| `Ctrl+Shift+Z` | Redo |
| `Esc` | Quit capture |

## Build

### Linux

```shell
cmake -S . -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=MinSizeRel \
  -DBUILD_SHARED_LIBS=OFF \
  -DDISABLE_UPDATE_CHECKER=ON \
  -DENABLE_IMGUR=OFF
cmake --build build
./build/src/woodyshot
```

### Windows (cross-compile with MinGW)

```shell
cmake -S . -B build-win -G Ninja \
  -DCMAKE_SYSTEM_NAME=Windows \
  -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++-posix \
  -DCMAKE_PREFIX_PATH=/path/to/qt6-mingw \
  -DCMAKE_BUILD_TYPE=MinSizeRel \
  -DBUILD_SHARED_LIBS=OFF \
  -DDISABLE_UPDATE_CHECKER=ON \
  -DENABLE_IMGUR=OFF \
  -DUSE_PORTABLE_CONFIG=ON
cmake --build build-win
```

## License

WoodyShot is distributed under the GNU General Public License v3.0 or later.
It is based on Flameshot, whose logo and documentation remain under their
original licenses and attribution.
