# Aisle

![Aisle browsing Graphics apps, with Inkscape and Krita queued to install](docs/screenshot.png)

Aisle is an app store for Omarchy. Browse and search apps with descriptions
and screenshots, see which source each package comes from (Arch's repos, the
Omarchy repo, or the AUR), and install, remove and update them through
Omarchy's own commands. Every command runs in view, in a terminal shelf
inside the window, where you answer any password prompt yourself.

It's built the way Omarchy's own apps are: C++ and Qt Quick, one window,
keyboard first, following your theme's accent, window rounding and language.

## Install

```sh
bin/install
```

This builds Aisle and installs it as an Arch package (`makepkg -fsi`), which
pulls in what it needs and puts Aisle in the app launcher (`Super + Space`).

## Using it

- **Browse** shows apps with AppStream data by category; a search looks
  through every package. **Installed** lists what you installed explicitly.
  **Updates** lists pending repo and AUR updates.
- **Counts and filters.** The list says how many it shows (and how many of
  those are installed), each category shows its count, and the Installed tab
  shows how many apps you have. Narrow any list by source (`F`) or status
  (`Shift+F`), or pick from the menus above the list; category counts follow
  the filters, so you can see where the matches are.
- **Space** marks the selected app to install (or remove, when it's
  installed). Marks collect in a queue you can undo and redo. **Enter** shows
  the exact commands the queue will run, then runs them in the shelf.
- **The AUR** is off by default. Turn it on with **A** and the whole AUR
  becomes browsable and searchable, offline, from the AUR's own package
  list. Browsing leaves out its long tail (unused packages, `-debug`
  packages, and `-git` or `-nightly` builds of something that has a
  release); a search still finds everything. AUR apps that are also on
  Flathub borrow Flathub's icon, screenshots and description, labelled as
  such. An AUR package shows its trust signals (maintainer, votes, last
  update, and out-of-date, orphaned, stale or few-votes flags). Clicking
  **Install** scans the package's build files (and any AUR dependencies)
  locally with a deterministic static scanner; if no red flags or risky
  trust signals (orphaned or few votes) are found, it proceeds straight to
  installing after verifying the commit hash with `git ls-remote`. If
  warnings or high-risk patterns appear, Aisle opens the warning view with
  the flagged lines highlighted, optional manual file reading, and an
  opt-in read-only **Explain with AI** action (using `claude` or `pi` in
  strictly tool-less mode — never permission-bypassing coding agents).
  Manual review remains available at any time with **R**.
- **Updates** always go through `omarchy update`, which takes a snapshot
  first. AUR updates with unreviewed changes hold it back until you review
  them or skip the review for that update.

## Keyboard

| Key | Action |
|---|---|
| `/` | Search |
| `Esc` | Leave search, or clear the search, then the filters |
| `↑` `↓` / `J` `K` | Move through the list |
| `PgUp` `PgDn` `Home` `End` | Move a page, or to either end |
| `1` `2` `3` | Browse, Installed, Updates |
| `Ctrl+Tab` / `Ctrl+Shift+Tab` | Next or previous tab |
| `[` `]` | Previous or next category |
| `A` | Turn the AUR on or off |
| `F` | Filter by source: all, Arch, Omarchy, AUR |
| `Shift+F` | Filter by status: any, installed, not installed, has an update, marked |
| `Space` | Mark the selected app to install or remove |
| `S` | Pick another source for the selected app |
| `Enter` | Review and run the queue (on Updates: update everything) |
| `Ctrl+Z` / `Ctrl+Shift+Z` | Undo or redo a queue change |
| `Ctrl+Backspace` | Clear the queue |
| `R` | Read an AUR package's build files (on Updates: review AUR changes) |
| `Shift+R` | Review the selected AUR update |
| `P` | View screenshots (`←` `→` to move, `Esc` to close) |
| `O` | Open the app's website |
| `Ctrl+↑` `Ctrl+↓` | Scroll the details |
| ``Ctrl+` `` / `T` | Show or hide the shelf |
| `X` | Cancel the running step (`Ctrl+C` in the shelf does the same) |
| `U` | Check for updates |
| `Ctrl+R` / `F5` | Re-read installed packages |
| `?` | Show every shortcut |
| `Q` | Quit (asks first while something runs or the queue isn't empty) |

In the AUR review: `J` `K` or arrows scroll, `Tab` switches files, `Enter`
approves, `S` skips the review for this update, `Esc` closes.

Single-key shortcuts pause while you type in the search box or the shelf, so a
password with a `q` in it never quits Aisle.

## Command line

Aisle's CLI only reads. It needs no display, so scripts and agents can use it:

```sh
aisle search image editor --json        # add --aur to include the AUR
aisle info yay-bin --json               # repo or AUR, with trust signals
aisle updates --json                    # exits 1 if a source couldn't be checked
aisle skill install                     # a short agent skill, from the binary
```

`aisle` or `aisle open` opens the window; `--tab updates` and `--search
<words>` start it somewhere specific. A second `aisle open` hands its
arguments to the window that's already open.

## How it works

| Action | Command Aisle runs in the shelf |
|---|---|
| Install from the repos or the Omarchy repo | `omarchy-pkg-add-curated`, where Omarchy has it, otherwise `omarchy-pkg-add` |
| Install from the AUR | `omarchy-pkg-aur-add`, after local static scan or review |
| Remove anything | `omarchy-pkg-drop` |
| Update everything | `omarchy update` (no `-y`, so Omarchy's own prompts appear) |

- **The shelf** is a `qmltermwidget` terminal. Each step runs through
  `aisle step --status <file> -- <command…>`: Aisle's own binary runs the
  command in that terminal and records its exit code in
  `$XDG_RUNTIME_DIR/aisle/`. `qmltermwidget` doesn't report exit codes, so the
  status file is the source of truth. A step that ends with no status file is
  reported as having ended unexpectedly. The scrollback is never written to
  disk.
- **No partial upgrades.** Aisle never runs `pacman -Sy`. Pending updates come
  from `checkupdates`, which syncs a private copy of the package lists. If the
  system's package lists are newer than what's installed (someone ran
  `pacman -Sy`), Aisle refuses to install anything until you update.
- **Snapshots** are Omarchy's: `omarchy update` takes one first. Aisle never
  creates one, because Omarchy keeps only five and an extra one would push out
  the pre-update snapshots you might need.
- **The catalogue** is read from pacman's local and sync databases (via
  `expac`) and Arch's AppStream data (`archlinux-appstream-data`, through
  AppStreamQt). When two repos ship the same package name (the Omarchy
  repo's `firefox` and Arch's), Aisle offers the one pacman would install and
  says what it replaces. Installed AUR apps take their name, icon and
  description from their own `.desktop` and metainfo files.
- **The AUR** comes from its extended package list
  (`packages-meta-ext-v1.json.gz`, about 15 MB): search, details, trust
  signals, dependencies and update checks all run locally from it. Aisle
  downloads it only while the AUR is on, when its copy is over six hours old,
  as a conditional request, and backs off after failures; it never polls. The
  AUR's API is only a fallback for when the list can't be loaded.
- **Flathub's catalogue** (for your CPU architecture, about 11 MB, refreshed
  daily while the AUR is on) supplies pictures for AUR apps. An AUR package
  matches a Flathub app only when its homepage belongs to that one app and
  the names agree, or when its name without `-bin`, `-git` and the like is
  exactly the app's id. Shared vendor homepages never match on their own. No
  favicons or other images are fetched from upstream sites.
- **Right before an AUR build**, Aisle confirms nothing changed since your
  review: before *Update everything* it fetches the AUR list again (stopping
  if it can't), and for every reviewed package it compares the AUR's current
  commit (`git ls-remote`) with the one you read. A difference stops the run
  and asks for a new review.
- **Theme and language** follow Omarchy live: the accent from
  `~/.local/state/omarchy/current/theme/colors.toml` (watched through the
  generation file, and re-read when the window regains focus), rounding from
  `hyprctl`, and the language from `~/.config/omarchy/language`. Aisle ships
  English, Danish and German, with right-to-left layout for Arabic, Hebrew,
  Persian and Urdu.

Aisle writes only its own files:

- `~/.local/state/aisle/aur-reviews.json`: the AUR commit you last reviewed
  for each package base, recorded after the install or update succeeds.
- `~/.local/state/aisle/history.jsonl`: each transaction's commands and how
  they ended (never their output).
- `~/.local/state/aisle/state.json`: when Aisle was first opened, and whether
  that was from the companion plugin. Nothing is sent anywhere.
- `~/.config/aisle/aisle.conf`: whether the AUR is on.
- `~/.cache/aisle/`: the AUR's package list, Flathub's catalogue (each with
  its ETag), and `http/`, an HTTP cache for icons and screenshots so each is
  fetched once. Safe to delete.

Aisle talks to `aur.archlinux.org` (the package list, build files for
review, `git ls-remote`, and the API as a fallback) and, while the AUR is on,
`dl.flathub.org` (catalogue, icons, screenshots). Arch's own AppStream
screenshots load from the hosts their apps name.

## Companion plugin

`companion/` is a bar widget for the Omarchy shell: click to open Aisle, a
badge for pending updates, and an offer to install Aisle when it's missing.
Aisle syncs its live copy from the bundled one after transactions.
See `companion/README.md`.

## Development

```sh
bin/build      # qmake6 + make into build/aisle
bin/test       # Qt Test, offscreen
```

`AISLE_APPSTREAM_DIR=<dir>` points Aisle at an unpacked AppStream catalogue
(the `xml` directory) instead of the system's.

### Where Aisle departs from the brief

- `omarchy-pkg-add-curated` isn't in Omarchy 4.5, so repo installs fall back
  to `omarchy-pkg-add`, as the curated helper itself would. Aisle switches to
  the curated helper as soon as it exists.
- Arch's AppStream icons are JPEG XL, so the package also depends on
  `kimageformats` and `libjxl`. Aisle says so in the window if they're
  missing.
- The AUR comes from its package list rather than the AUR's API, and
  AUR apps borrow pictures from Flathub, which adds `dl.flathub.org` and
  `~/.cache/aisle/` to what Aisle uses.

## Licence

GPL-2.0-or-later (see `LICENSE`), because Aisle loads `qmltermwidget`
(GPL-2.0-or-later) into its process. The theme and language code follows
Omarchy's own apps and keeps their MIT notice in
`LICENSES/MIT-Omarchy-apps.txt`. The version comparison is a port of pacman's
(GPL-2.0-or-later).
