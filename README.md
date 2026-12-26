# Game Ranker

Rank the games in your Steam and GOG libraries on a tier board, and decide what to play next.

![The tier board](docs/screenshots/board.png)

![One tier as a list](docs/screenshots/detail-view.png)

## Features

- **Tier board:** drag covers into S, A, B, C and D. Unranked games wait in a tray below.
- **Detail view:** open a tier as a list with large covers, store details, reviews and screenshots.
- **Rank by reviews:** fill the tiers from Steam and GOG player reviews, then adjust by hand.
- **Groups:** show editions or a series as a single cover.
- **Search and filters:** find games by title, or hide the ones you've played.
- **Save and load:** keep different rankings in files.
- **Private:** everything stays on your computer. Syncing never changes your ranking.

## Installation

Download the latest version from [Releases](../../releases/latest).

- **Windows:** run the installer, or unzip the portable version and start `bin\gameranker.exe`. The installer isn't
  signed, so Windows may ask you to confirm with **More info**, then **Run anyway**.
- **Linux:** download the AppImage, make it executable and run it.

## Usage

1. Open **Settings** and connect Steam, GOG or both.
2. Click **Sync** to bring in your games.
3. Drag covers from the tray into the tiers. Left is best.

Right-click a game to move it, group it, mark it as played or open its store page. Click a tier's label to see it up
close.

**Shortcuts:** Ctrl+F search · Ctrl+S save · Ctrl+O load · Ctrl+, settings · Esc clear or go back

The store logins are unofficial, so a change on a store's website can break them. If a sync fails, reconnect that
store in Settings.

## Building from source

Requires Qt 6.10 or later with Qt WebEngine, CMake, and a C++23 compiler (MSVC 2022 on Windows).

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build
```

On Windows, run these in the x64 Native Tools Command Prompt for VS 2022 and add `-DCMAKE_PREFIX_PATH=<your Qt folder>`
to the first command.

## License

[MIT](LICENSE). Release packages also include Qt and other third-party components under their own licenses.
