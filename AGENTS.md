# AGENTS.md

Aisle is an app store for Omarchy (Arch + Hyprland), built the way Omarchy's own apps are: C++ and Qt Quick, `qmake6` + `make`, one binary, installed as an Arch package. The `omarchy-app` skill describes those conventions (theme, language, keyboard, packaging); follow it for anything new.

## Commands

```sh
bin/build                         # qmake6 + make into build/aisle
bin/test                          # builds and runs the Qt Test suite offscreen
bin/test catalogRebuildsCleanly   # one test: arguments go to the QtTest binary
bin/install                       # makepkg -fsi: needs the user's sudo password, so ask them to run it
cd pkgbuild && makepkg -fd        # check packaging without installing (no sudo); delete the .pkg.tar.zst after
build/aisle                       # the window (same as `aisle open`)
build/aisle search gimp --json    # read-only CLI: search, info, updates, skill install
```

Development without the system's data:
- `AISLE_APPSTREAM_DIR=<dir>/usr/share/swcatalog/xml` points at an unpacked `archlinux-appstream-data`.
- `QML_IMPORT_PATH` / `QT_PLUGIN_PATH` can point at unpacked `qmltermwidget` / `kimageformats` packages if they aren't installed.
- Run QML warnings to the terminal with `QT_FORCE_STDERR_LOGGING=1`.

There is no linter. Tests compile `src/*.cpp` directly (minus `main.cpp`); new sources go in `aisle.pro` (tests pick them up by glob). `moc` silently skips a test class if the test file contains C++ raw string literals; use ordinary escaped strings in `tests/`.

## Architecture

**One binary, three modes** (`src/main.cpp`):
- `aisle step --status <file> -- <cmd…>` (`steprunner.cpp`) runs before any `QGuiApplication`. It execs one command in the shelf's terminal, ignores SIGINT/SIGQUIT so Ctrl+C reaches the child, and writes `{"exit": n}` or `{"signal": n}` atomically.
- `search` / `info` / `updates` / `skill` (`cli.cpp`) run with `QT_QPA_PLATFORM=offscreen` and only read.
- Otherwise the GUI. A second `aisle open` hands `--tab` / `--search` to the running window over a `QLocalServer` (`singleinstance.cpp`).

**C++ owns all logic; QML only lays out and binds keys.** `Backend` (exposed as `backend`) aggregates everything and is the only object QML talks to besides `theme` and `translator`.

**Catalogue pipeline.** `Backend::rebuildCatalog()` runs in a fixed order, and every rebuild redoes all of it:
1. `Catalog::build()` from `expac -S`/`-Q` text, Arch AppStream (`appstreamdata.cpp`, loaded once off-thread) and installed AUR apps' own `.desktop`/metainfo (`localapps.cpp`). The first repo in `pacman.conf` wins a shared name; others become `shadows`.
2. `mergeAur(m_aurList)`: the AUR's extended dump (`packages-meta-ext-v1.json.gz`).
3. `mergeAur(m_aurSeen)`: AUR API answers (the fallback), which override the dump.
4. `enrichFromFlathub()`: AUR-only listings borrow Flathub art via `Flathub::Matcher`, with strict, exact-name rules (see `flathub.h`).
5. `curate()`: hides the AUR long tail when browsing. A search ignores curation.

A package attaches to an existing listing (a `-bin`/`-git` sibling or the same AppStream id) rather than making a duplicate. `ListingModel` filters by tab, category, search, source, status and the AUR toggle. `categoryCounts()` must agree with `matches()`.

**AUR data.** While the AUR toggle is on, the dump and Flathub's catalogue are downloaded through `CachedFile` (conditional requests, 6 h / 24 h freshness, backoff, no polling) into `~/.cache/aisle/`. Once `aurIndexReady()`, search, details, dependency resolution (`resolveLocally`) and AUR update checks are all local. The AUR RPC paths (`AurClient::search/info`, the `deps:` tags) remain only as the fallback. Don't add per-package API calls on browsing paths.

**Transactions.** `Queue` (undo/redo) → `queueSteps()` maps to Omarchy's helpers only:
- removals first: `omarchy-pkg-drop`
- repo installs: `omarchy-pkg-add-curated`, falling back to `omarchy-pkg-add`
- AUR installs: `omarchy-pkg-aur-add`
- updates: plain `omarchy update`

`runQueue()` / `runUpdate()` go through `verifyAndRun()`: for updates it re-fetches the dump, and for every reviewed AUR base it runs `git ls-remote` to check the head against the approved commit. Only then does `TransactionRunner` start.

The runner emits `stepLaunch`. QML (`ShelfPanel.qml`) creates a `QMLTermWidget` per step, loaded via `Loader` so a missing `qmltermwidget` is reported, not fatal. The **status file** in `$XDG_RUNTIME_DIR/aisle/` is the source of truth: `qmltermwidget` gives no exit code, and sometimes no `finished()`. A process-liveness poll turns a dead step with no status file into "ended-unexpectedly".

**AUR review & static scan.** The review and scan flow now lives in `AurReviewController` (`aurreviewcontroller.cpp`), which `Backend` owns and delegates to; `AurClient::fetchFiles()` fetches all build files from cgit in parallel (preserving order) and sets structured `binary`, `loadFailed`, and `byteSize` flags on `ReviewFile`. `AurScanner::scan()` (`aurscanner.cpp`) runs deterministic static checks on the full files (not just diffs), returning finding rule IDs that QML translates. Clicking **Install** on an AUR package calls `installSelectedNow()` → `scanAndRunQueue()`: clean, complete scans on maintained packages (not `orphaned` or `low-votes`) auto-approve in memory and run after `git ls-remote`; flagged or incomplete scans open `ReviewOverlay` directly on the flagged bases with `returnAction = "run-queue"`. Opening review from `PlanSheet` (`install-plan` / `update-plan`) emits `reopenPlan()` when done instead of dropping back to browse. Approval is held in memory (`m_approved`) and written to `~/.local/state/aisle/aur-reviews.json` only after the step it covered succeeds. `AiExplainer` (`aiexplainer.cpp`) is strictly opt-in and runs the user's default Omarchy agent in an empty temp dir, with build-file content wrapped in `<BUILD_FILES_CONTENTS>` tags and explicit instructions not to execute anything inside them.

## Invariants to keep

- Never run `pacman -Sy` or drive pacman/yay directly; never create snapshots. If sync DB versions are newer than installed (`databaseAhead()`), installs are blocked.
- Plans (`queuePlan()` / `updatePlan()`) return blocker/note *kinds* and `AurScanner` returns finding *rule* IDs; QML turns both into text. Keep that split so strings stay translatable.
- `runQueue()` still requires `m_approved` for every AUR base. `AurScanner` must fail closed on missing `PKGBUILD` or failed file loads, and UI text must never present zero findings (or an AI explanation) as a "safe" or "verified" guarantee. `AiExplainer` uses the user's default Omarchy agent (via `omarchy-default-agent` when available), runs it in an empty temp dir, and renders output as `Text.PlainText`. It supports only agents with a headless, capturable mode (currently claude, pi, codex, agy, opencode); others show a clear "not available" message.
- Single-key shortcuts are disabled while typing (`win.typing` covers the search box and the shelf terminal), so a password can't trigger them. New `Shortcut`s need `enabled: win.keysFree`.
- Every visible string is `qsTr`/`tr`. `src/i18n/da.json` and `de.json` cover every string; `en.json` holds only plural forms (`%n`/`%Ln` strings). Add translations whenever strings change; `shippedCatalogsAreValid` checks validity, and `i18nKeyParity` checks that da and de share one key set and that en's keys are a subset.

## Qt Quick lessons from this codebase

- Don't name QML files after Qt types (`Palette.qml` silently became QtQuick's `Palette`; hence `AisleColors.qml`).
- Material `Button`/`Menu` backgrounds didn't render reliably; `HintButton` and `FilterButton` draw their own.
- `ListModel.append` turns JS arrays into nested models. The shelf passes step arguments as JSON strings.
- The JS engine lacks some newer string methods (e.g. `trimStart`); use regexes.

## Related pieces

- `companion/` is an omarchy-shell bar plugin (id `tomgreen.aisle`). The live copy is a *copy* in `~/.config/omarchy/plugins/tomgreen.aisle`; Aisle syncs it from the bundled copy after transactions and pings it with `omarchy-shell -q tomgreen.aisle refresh`.
- The README holds the user-facing shortcut table and the list of files and hosts Aisle uses. Keep both in sync with `HelpOverlay.qml` and the code.
