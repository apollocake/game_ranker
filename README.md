# Game Ranker

![The tier board, with unranked games in the tray at the bottom](docs/screenshots/board.png)

![One tier as a list, with covers, store details and screenshots](docs/screenshots/detail-view.png)

A desktop app for ranking the games in your Steam and GOG libraries on a tier board: drag covers into S, A, B, C and D.
The board is stored as ordered lists in a small local database.

**Stack:** C++23 · Qt 6 Widgets · Qt WebEngine (for store logins) · SQLite (embedded). There's no server.

## Build and run

You need Qt 6.10+ with WebEngine, CMake and a C++23 compiler.

### Linux

On Arch:

```sh
sudo pacman -S --needed qt6-base qt6-webengine cmake
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/gameranker
```

Run the tests with `ctest --test-dir build --output-on-failure`.

To install it into your app launcher (binary in `~/.local/bin`, menu entry and icon in `~/.local/share`):

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$HOME/.local
cmake --build build -j && cmake --install build
```

Run the same two lines again after pulling changes to update the installed copy.

### Windows

You need:

- Visual Studio 2022 or its Build Tools, with the **Desktop development with C++** workload (includes CMake and Ninja).
  MinGW won't work, because Qt WebEngine only supports MSVC on Windows.
- Qt 6.10+ for **MSVC 2022 64-bit**, with the Qt WebEngine, Qt WebChannel and Qt Positioning modules.

In the **x64 Native Tools Command Prompt for VS 2022**, with the path of your Qt version:

```bat
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:/Qt/6.10.3/msvc2022_64
cmake --build build
build\gameranker.exe
```

The build copies the Qt libraries next to `gameranker.exe`, so it also starts with a double-click. Close the app before
rebuilding, since Windows locks the files of a running program.

To make a self-contained folder with the app and Qt, configure with `-DGAMERANKER_LIVE_STYLESHEET=OFF` and run
`cmake --install build --prefix <folder>`, with the full path of the folder. The app is in its `bin` folder.

## Releases

`.github/workflows/release.yml` builds a Windows installer, a portable Windows zip and a Linux AppImage. Every push to a
`release-*` branch builds them as downloads on the workflow run. To make a release, set the version in `CMakeLists.txt`,
commit, and push a matching tag (`git tag v0.1.0 && git push origin v0.1.0`). That creates a draft release to check
and publish on GitHub.

## Connecting stores

Click **Settings…** at the top right (Ctrl+,) to connect, sync or disconnect each store. **Sync** stays on
the main window.

Both logins happen on the store's own login page, in a built-in browser window. The app watches that window and
picks up the result automatically, so there's nothing to copy or paste.

- **Steam:** click **Connect Steam…** and sign in on Steam's store login page (password plus Steam Guard email
  code, or a QR code). No Web API key or mobile authenticator is needed: the app keeps that sign-in in its own
  browser profile, like a normal browser, and reads your library from your own Games page on
  steamcommunity.com. This is unofficial, like the GOG login, so a change to Steam's website can break it; the app
  tells you whether that happened or your sign-in expired. If it expired, disconnect Steam and connect it again.
- **GOG:** click **Connect GOG…** and log in. GOG has no official public API, so this uses the same GOG Galaxy
  login that Lutris, Heroic and Minigalaxy use. The app keeps the refresh token and renews access automatically.

**Sync** never touches what you've arranged yourself: a game's list and place. If a game disappears from a store, it's hidden rather than deleted, and gets its spot back if it returns.

## Using it

One page: the tiers **S, A, B, C, D** on top, and a tray with every game you haven't ranked yet at the bottom.

- **Rank a game:** drag its cover from the tray into a tier. A bar shows where it will land. Left is best.
- **Reorder:** drag a cover within its tier, or to another tier.
- **Several at once:** click a cover to select it and Ctrl+click to add more, in any tiers and the tray.
  Or drag a box over them from any empty space, or with Shift from anywhere; add Ctrl to keep what's selected. Then drag one
  of them or right-click for **Move N items to…**. They land together, in the order they had on the board. **Esc** or
  a click on an empty spot clears the selection.
- **Groups:** select two or more ranked covers, right-click and choose **Group…** to show them as one, marked with a
  **G**. Pick whose cover stands for the group and change its name if you like. It goes where you right-clicked.
  Right-click a group and choose **Edit group…** to change it, leave games out, or break it up. A group counts as
  played if any of its games is, and a search finds it by any of them.
- **Unrank:** drag it back to the tray. You can arrange the tray too. It only holds single games, so a group is
  broken up (it asks first).
- **Names** show when you hover over a cover. **Right-click** a cover to move it without
  dragging, mark it as played, or open its store page.
- **Search** (Ctrl+F) shows only games whose title contains every word you type, in the tiers and the tray. **Esc**
  clears it.
- **Unplayed only** hides played games from the tiers and the tray. Steam games count as played once they have
  playtime. GOG doesn't report any, so right-click a game and tick **Played** yourself. That also overrides Steam.
- **Click a tier's label** (like S) to see that tier as a list that fills the window, with one row per game: rank,
  cover, title, store, year, developer, genres, reviews and screenshots. It's the same ranking as on the board, so a change
  in one shows in the other. The arrows around the rank move a game one rank, and dragging, Ctrl+click and the
  right-click menu work like on the board. A group's row shows its main game and names the others. **Back** or Esc
  returns to the board. Game details come from the public store pages and are refreshed after 30 days; pictures only
  load once they're on screen.
- **Rank by reviews** fills the tiers from player reviews on Steam and GOG. Scores are relative to your own library:
  the worst game is at one end of a line and the best at the other. Drag the four anchors to set the borders between
  the tiers; the counts and the two games at the border update as you go. Nothing changes until you click **Rank**,
  which replaces your ranking and groups. Scores from only a few reviews count for less, and games without reviews go
  to the tray. The app remembers your anchors.
  Tick **Use Steam's review labels** in that window to start from Steam's own limits instead (S is Overwhelmingly
  Positive, D is negative). You can still move the anchors, but they start at Steam's limits every time.
- **Reset** moves every game back to the tray. Like ranking by reviews, it breaks up all groups and asks first.
- **Save…** (Ctrl+S) writes the tiers, groups, tray order and your Played ticks to a file, and **Load…** (Ctrl+O)
  brings them back, asking before it replaces your ranking. Your current library is kept: games bought since the save
  go to the tray, and ones you no longer own stay hidden. Store logins and settings are never part of a save. Saves go
  to `~/.local/share/GameRanker/saves` unless you pick another folder.
- **More room:** drag the line between the tiers and the tray.

## Tweaking the look

- **Layout (space between widgets):** open `src/ui/MainWindow.ui` in Qt Designer (`designer6 src/ui/MainWindow.ui`).
  Select a layout in the Object Inspector to change its margins and spacing, or a widget to change its size and text.
  Rebuild to see the change. Keep the object names, since the code and the stylesheet use them.
- **Padding, fonts and colors:** edit `styles/app.qss` (Qt Style Sheets, CSS-like). While a dev build is running,
  every save is applied immediately and the status bar shows "Stylesheet reloaded". The file has commented examples.
  Set `GAMERANKER_STYLESHEET=/path/to/file.qss` to try a different stylesheet. Installed builds use the copy built
  into the app; configure with `-DGAMERANKER_LIVE_STYLESHEET=OFF` to build one that ignores the source tree.

## Data

On Windows, the paths below start with `%APPDATA%\GameRanker` instead of `~/.local/share/GameRanker`.

The database lives at `~/.local/share/GameRanker/tierboard.sqlite`. The board is a list of lists, all ordered:

- `games`: `id` (`<store>:<storeId>`), `store`, `title`, `image_url`, `store_url`, `in_library`, `store_played` (the store's
  word) and `played` (yours, if you've changed it)
- `groups` and `members`: the title of each group and its other games. The group's spot is its main game's entry.
- `entries`: which `list` each `game` is in (`S`, `A`, `B`, `C`, `D` or `tray`) and its `position`
- `accounts`: store logins

On first start it copies your games and logins from the older `gameranker.sqlite`, which is only read, never changed.
All games start in the tray. Scores, notes, playtime and the other old fields aren't copied, but the old Play Next
order decides how the tray is arranged.

Inspect it with `sqlite3 ~/.local/share/GameRanker/tierboard.sqlite "select * from entries order by list, position"`.
Store accounts (Steam ID, GOG tokens) are stored in the same file, so keep it private. The Steam sign-in itself
lives in the app's browser profile under `~/.local/share/GameRanker/QtWebEngine/steam`.

## Code layout

- `src/core/`: database, the board and its lists (`Board`, `BoardStore`), store clients (`SteamClient`,
  `GogClient`) and `SyncService`. Contains no widgets, so it's unit-tested in `tests/tst_core.cpp`.
- `src/ui/`: the main window (`MainWindow.ui` + wiring), the settings window (`SettingsDialog.ui`), the live stylesheet loader (`StyleSheet`), `CoverFlow`
  (a tier row or the tray), `LoginWindow` (the built-in browser that catches the login result) and `SteamSession` (the saved Steam sign-in, which reads the library page).
- To add a store, implement `StoreClient`.
