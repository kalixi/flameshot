# Woodyshot

Woodyshot is a size-focused fork of [Flameshot](https://github.com/flameshot-org/flameshot)
for simple, fast screenshots.

## Features

- Whole-desktop capture overlay with the primary screen selected by default.
- The selection can be dragged to another monitor.
- In-app annotation tools for arrows, boxes, circles, pens, markers, pixelation,
  and blur.
- Saving writes directly to `~/Pictures/Woodyshot/` as
  `Woodyshot_YYYYMMDD_hhmmss.png`; the save dialog is skipped.
- The tray menu shows the configured save, copy, cancel, and undo shortcuts.
- The interface language follows the system locale. English, Simplified
  Chinese, and Traditional Chinese are bundled.
- This lite build has no configuration window. Edit `woodyshot.ini` directly
  to change settings.

## Usage

Running `woodyshot` without arguments starts the background instance and shows
the tray icon when a tray area is available. Right-click the tray icon to take
a screenshot, open the save folder, or quit Woodyshot.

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

## Configuration

Linux: `~/.config/woodyshot/woodyshot.ini`

Windows: `C:\Users\{YOURNAME}\AppData\Roaming\woodyshot\woodyshot.ini`

Portable Windows builds read `woodyshot.ini` next to the executable.

Useful settings:

```ini
[General]
savePath=/home/user/Pictures/Woodyshot
filenamePattern=Woodyshot_%Y%m%d_%H%M%S
saveAsFileExtension=.png
uiLanguage=auto
```

`uiLanguage` accepts `auto`, `en`, `zh_CN`, and `zh_TW`.

## Keyboard shortcuts

| Key | Action |
| --- | --- |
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

Woodyshot is distributed under the GNU General Public License v3.0 or later.
It is based on Flameshot, whose logo and documentation remain under their
original licenses and attribution.
