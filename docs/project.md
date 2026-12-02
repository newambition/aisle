# Project brief: Aisle, an app store for Omarchy

_Binary, package, `.desktop` file, icon and Wayland app id: `aisle`._
_Status: pre-build. All design questions resolved (28 Nov 2026); see "Resolved questions" at the end for the evidence behind each decision._

---

## 1. Problem statement

Omarchy 4.x (Quattro) users install software through a fuzzy-filtered menu (`Install > Package`, `Install > AUR`) or the `omarchy pkg` CLI. That is fast for keyboard-first users who already know package names, but it offers nothing to someone who thinks in terms of "apps": no screenshots, no descriptions, no sense of which source an app comes from or whether an AUR package can be trusted, and no Flatpak path for apps that aren't in the repositories. The one existing graphical option, Hangar Store, is a shell plugin aimed at power users with a hand-curated catalogue, and has Flatpak and screenshots only as "later" ideas. We will build Aisle, a standalone app store that follows Omarchy's own app conventions (C++ and Qt Quick, one window, keyboard-first, following the theme accent, shipped as an Arch package), sits on top of Omarchy's supported tooling rather than replacing it, runs every command inside an integrated terminal shelf where the user can see it, and is discoverable through a thin companion plugin in the Omarchy plugin marketplace, so that newcomers get a friendly "apps" experience, experienced users lose none of their speed or visibility, and Aisle is a credible candidate for inclusion in Omarchy's bundled apps.

## 2. User jobs-to-be-done

_Tagged **v1** or **later** to match the scope in section 7._

- **v1 — When I want a piece of software but don't know its package name**, I want to browse and search apps with descriptions, screenshots and categories, so I can find and install the right one confidently.
- **v1 — When an app is available from more than one source** (official repos, Omarchy repo, AUR; Flatpak later), I want to see which source each option comes from and pick one, so I know what I'm installing and where updates will come from.
- **v1 — When I'm about to install or update from the AUR**, I want clear trust signals (maintainer, votes, last updated, orphaned/out-of-date/stale flags) and to read the PKGBUILD, or its diff since I last reviewed it, before anything is built, so I can judge risk.
- **v1 — When I install, remove or update anything**, I want to see the exact commands being run, their live output and any password prompt in a collapsible terminal shelf inside the app, so nothing happens behind my back, I never get sent to another window, and I can learn the CLI equivalent.
- **v1 — When I'm an experienced user**, I want every action reachable from the keyboard, so Aisle is as fast as the Omarchy menu.
- **v1 — When updates are available**, I want to be told (in the bar and in Aisle) and update everything safely in one action through Omarchy's own update path, so I never cause a partial upgrade.
- **later — When I set up a new machine**, I want to export my installed apps and restore them, so I'm back to my setup quickly.

## 3. Success metrics

_Opt-in usage signals are acceptable (off by default) but arrive after v1; for v1, metrics come from usability testing and public signals._

**Leading**
- **Time to first install** for a new user, from opening Aisle to a successfully installed app: under 60 seconds in usability tests (and the median in opt-in signals once available).
- **Keyboard coverage**: 100% of user-facing actions are reachable without a mouse, and all are listed in the `?` overlay (checked against an action inventory each release).
- **Transaction success rate**: at least 98% of install/remove/update transactions finish without an error caused by Aisle (as opposed to upstream package failures), with the exit code of every step recorded.
- **Theme and language follow**: Aisle shows the current accent, window rounding and language on launch and on regaining focus every time, and switches within 1 second of a theme or language change while running.
- **Companion plugin conversion**: the share of companion plugin users who go on to install Aisle (from opt-in signals once available; a "came from the plugin" flag on first launch).

**Lagging**
- **Adoption**: AUR votes and GitHub stars, marketplace traction for the companion plugin, and (later) monthly active opt-in installs.
- **Upstream recognition**: the package is accepted into `omacom/omarchy-pkgs`, and ultimately Aisle is added to Omarchy's bundled apps.
- **Safety record**: zero reported cases of Aisle causing a partial upgrade, a broken system, or the loss of a pre-update snapshot.

## 4. Explicit non-goals

- **Theming installed apps.** Aisle follows the user's Omarchy accent and window rounding for its own UI only; it does not restyle the apps it installs.
- **Per-package or partial upgrades.** Updates always go through `omarchy update` as a whole; Aisle never runs `pacman -Sy` on its own, installs against a freshly refreshed database, or updates a system library (such as `appstream-qt`) by itself.
- **Reimplementing or bypassing Omarchy's supported paths.** Installs, removals, updates and snapshots all go through Omarchy's own helpers and lifecycle; Flatpak (later) uses the user's existing installation and remotes. Aisle doesn't set up Flatpak, add remotes, drive pacman or yay directly, create snapshots, or change Omarchy's config.
- **Leaving the app to run work.** No external terminals and no work inside `omarchy-shell`: every transaction runs in Aisle's own shelf. The companion plugin is only a marketplace listing, bootstrap installer, update badge and launcher. The one exception is the bootstrap install of Aisle itself (EVT-036): Aisle isn't installed yet, so it has no shelf, and the plugin hands `omarchy-pkg-add-curated aisle` to Omarchy's own floating terminal, the same way Omarchy's Install menu installs apps.
- **Supporting anything other than Omarchy 4.x.** No vanilla Arch, other Arch derivatives or other distros in scope.

## 5. Ubiquitous language / glossary

| Term | Meaning |
|---|---|
| **Aisle** | The standalone desktop app: one tileable Hyprland window built to Omarchy's app conventions. The product. |
| **Companion plugin** | The thin `omarchy-shell` plugin (QML) published to the Omarchy marketplace. Advertises Aisle, offers to install it if missing, shows the update badge, and opens Aisle. Its only package work is installing Aisle itself, through `omarchy-launch-floating-terminal-with-presentation omarchy-pkg-add-curated aisle` (EVT-036). |
| **omarchy-shell** | Omarchy 4's single long-running Quickshell process that hosts the bar, launcher, menus, polkit agent and all plugins. |
| **Omarchy app conventions** | The way Omarchy's own apps (Hype, Monologue, Omacut, Signed) are built: C++ and Qt Quick, `qmake6` + `make`, one binary, keyboard-first, accent-following, translated, installed as an Arch package. |
| **App** | What the user thinks they are installing: a named piece of software with an icon, description and screenshots. One app may be offered by several packages. |
| **Package** | A concrete installable unit from one source (a pacman package, AUR package or, later, a Flatpak ref). |
| **Source** | Where a package comes from: **Repo** (official Arch repos via the Omarchy mirror), **Omarchy repo** (Omarchy's own package repository), **AUR** (behind a toggle, off by default; the choice is remembered between launches), and later **Flatpak** (the user's existing installation and remotes; hidden if Flatpak isn't installed, which it isn't by default). |
| **Supported path** | The Omarchy helper Aisle runs for each action: `omarchy-pkg-add-curated` for repo and Omarchy-repo installs, `omarchy-pkg-aur-add` for AUR installs, `omarchy-pkg-drop` for removing any package (repo or AUR), `omarchy update` for updates, and later `flatpak` against the existing installation. |
| **Curated app** | A package Omarchy lists in its own polkit policy (`org.omarchy.pkg-add-curated.policy`). `omarchy-pkg-add-curated` installs these through `pkexec` with no password in the local session; everything else falls through to `omarchy-pkg-add` and `sudo`. |
| **Channel** | The user's Omarchy release channel: stable, RC, edge or dev. Decides which mirror, and so which package versions, Aisle shows. |
| **Stable mirror** | The Omarchy Arch mirror used by the stable channel, about a month behind upstream Arch. |
| **Catalogue** | The browsable set of listings, built read-only and searched locally from: the pacman databases, Arch's AppStream data (`archlinux-appstream-data`, read through AppStreamQt), installed apps' metainfo and desktop files, the AUR metadata dump, and the Flathub catalogue (for enrichment only). |
| **AUR metadata dump** | `packages-meta-ext-v1.json.gz`, a gzipped JSON snapshot of every AUR package (~15 MB, ~127k packages) that the AUR regenerates about every 5 minutes. Aisle's only source of AUR package metadata; Aisle makes no AUR API calls. |
| **Flathub catalogue** | Flathub's public AppStream catalogue for the machine's architecture (`https://dl.flathub.org/repo/appstream/<arch>/appstream.xml.gz`, ~11 MB). Used only to add icons, screenshots, categories and summaries to matching AUR packages. |
| **Enrichment** | Flathub data attached to an AUR listing through the match rules in Technical decisions. Always labelled "Screenshots from Flathub". |
| **Listing** | One app as shown in the catalogue: metadata plus the packages that provide it. A **rich listing** has Arch AppStream data; an **enriched listing** is an AUR package with a Flathub match; a **basic listing** uses package metadata only (the Omarchy repo, unmatched AUR packages, and repo packages without AppStream data). |
| **Browse view** | The catalogue as shown without a search query. It hides low-signal AUR packages (see Technical decisions); search always covers every package. |
| **Trust signal** | Information that helps the user judge an AUR package: maintainer, votes, popularity, last updated, out-of-date / orphaned / stale flags, and the PKGBUILD or its diff. |
| **AUR review** | Aisle's own step of showing an AUR package's PKGBUILD (first install) or its diff since the last reviewed commit (update) before anything is built. Needed because Omarchy's AUR helpers run yay with `--noconfirm`, which skips yay's diff menu. |
| **Queue** | Packages the user has marked for install or removal, run together as one transaction. Edits to the queue can be undone and redone. |
| **Transaction** | One user-initiated operation (install, remove or update) made up of one or more steps. |
| **Step** | One supported-path command, run in the shelf through Aisle's step runner. |
| **Step runner** | `aisle step --status <file> -- <command…>`: Aisle's own binary in a display-free mode. It runs one command in the shelf's terminal, then writes the exit code to a status file. Exists because `qmltermwidget` doesn't report exit codes. |
| **Shelf** | The collapsible built-in terminal, rendered with `qmltermwidget`, where every step runs, its live output is shown, and the user answers any `sudo` or Omarchy prompt. |
| **Privilege prompt** | A request for the user's password. For supported paths it is `sudo`'s own prompt, appearing in the shelf; curated apps need none in the local session. |
| **Partial upgrade** | Installing against a refreshed package database without a full system upgrade, which is unsupported on Arch. Aisle must never cause one. |
| **Snapshot** | A bootable Btrfs/Snapper system snapshot selectable from the Limine boot menu. Created only by Omarchy, on every `omarchy update`. Aisle never creates, deletes or restores snapshots. |
| **Accent** | The single theme colour Aisle takes from the active Omarchy theme (`accent` in `colors.toml`), used as the Material accent on a dark window. Falls back to `#FFD60A` when Omarchy isn't there. |
| **Corner radius** | The effective Hyprland `decoration:rounding`, read via `hyprctl` and exposed as `theme.radius`. 0 (sharp corners) on Omarchy's default. |
| **Theme sync** | Re-reading the accent and corner radius when the theme changes, so Aisle always matches the desktop. |
| **Language follow** | Showing every string in the language chosen under Setup > Language (`~/.config/omarchy/language`), switching live, with right-to-left layout where needed. |
| **CLI mode** | Display-free commands (`aisle search`, `aisle info`, `aisle updates`, each with `--json`) so agents can query Aisle; the GUI opens with `aisle open`. |
| **Opt-in signal** | An anonymous usage event the user has explicitly enabled; off by default. Post-v1. |
| **Export manifest** | A file listing explicitly installed packages (and their sources), used to restore a setup on another machine. Post-v1. |

## 6. Canonical entity list

| Entity | Key attributes | Relationships |
|---|---|---|
| **App** | id, name, summary, description, icon, screenshots, categories, homepage, licence, listing kind (rich / enriched / basic), enrichment source (Flathub app id and match tier, if enriched) | provided by 1..n **Package** |
| **Package** | name, source, version, installed version, download/installed size, dependencies, optional dependencies, architecture, curated flag | belongs to one **Source**; provides one **App**; may have **TrustSignal**s and an **AurReview** (AUR) |
| **Source** | kind (repo / omarchy-repo / aur / flatpak-later), enabled flag (AUR off by default), available flag, supported-path commands | scoped by the active **Channel** (pacman sources) |
| **Channel** | name (stable / rc / edge / dev), mirror | decides which **Package** versions are available |
| **TrustSignal** | kind (out-of-date / orphaned / stale / low-votes), value, explanation | attached to an AUR **Package** |
| **AurReview** | package base, reviewed AUR git commit, reviewed at, Aisle version | one per AUR **Package**; the baseline for the next update diff; stored in `~/.local/state/aisle/aur-reviews.json` |
| **QueueItem** | package ref, action (install / remove) | grouped into one **Transaction** |
| **Transaction** | id, kind (install / remove / update), status, started/finished, expects-password flag | made of 1..n **Step**; runs in the **Shelf** |
| **Step** | argv, supported path used, requires-sudo flag (from the helper's `omarchy:requires-sudo` header), status-file path, exit code, outcome (succeeded / failed / ended unexpectedly / cancelled) | belongs to one **Transaction**; always runs as the user through the step runner |
| **UpdateSet** | repo updates, AUR updates (each with its **AurReview** state), last checked | applied as one update **Transaction** via `omarchy update` |
| **Theme** | accent, corner radius, theme directory, last read | drives Material accent and every radius in the UI |
| **Language** | code (e.g. `pt-BR`), fallback chain, layout direction, locale | drives `qsTr` lookups, number/date formatting and mirroring |
| **Bundle** _(later)_ | id, name, description, app ids | contains 1..n **App** |
| **ExportManifest** _(later)_ | created, Omarchy version, package list with sources | produced from the installed **Package** set; consumed by restore |
| **OptInSignal** _(later)_ | event name, timestamp, app version, anonymous install id | only exists when the user has opted in |

## 7. Scope

**v1**
- Catalogue and search over the official repos and the Omarchy repo: rich listings from AppStream data where it exists, basic listings otherwise.
- AUR search and install behind a toggle (off by default), searched locally from the AUR metadata dump, with trust signals, Flathub enrichment and the AUR review step.
- Installed apps show their own icons and metadata from their installed metainfo and desktop files.
- Install and remove through supported paths, with a queue.
- The shelf and step runner: every step runs there, prompts included, with exit codes recorded.
- Updates tab: pending repo and AUR updates, AUR changes reviewed, then applied with one `omarchy update`.
- Accent and corner-radius theme sync; language follow.
- Full keyboard control and the `?` overlay.
- CLI mode for read-only queries.
- The companion plugin: marketplace listing, bootstrap install of Aisle, update badge, launcher.

**Later**
- Flatpak (using the existing installation).
- Bundles.
- Export and import of installed apps.
- Opt-in signals.
- CLI commands that change the system, if they can keep the shelf's visibility guarantee.

---

## Technical decisions

**Stack.** Omarchy's own app conventions, so Aisle can be packaged and potentially bundled like Hype, Monologue, Omacut and Signed:
- C++ and Qt Quick, built with `qmake6` + `make` into a single binary at `build/aisle`; no CMake.
- Layout as in the conventions: `aisle.pro`, `bin/build`, `bin/test`, `bin/install` (`makepkg -fsi`), a flat `src/` (`main.cpp`, `backend.{h,cpp}`, `theme.{h,cpp}`, `Main.qml`, `resources.qrc`, `i18n/`), `tests/`, and `pkgbuild/` with the PKGBUILD, `aisle.desktop` and `aisle.svg`.
- `QGuiApplication` with `setDesktopFileName("aisle")`; Material style, `Material.Dark`.
- C++ owns all logic as a `QObject` (`Q_PROPERTY … NOTIFY` for state, `Q_INVOKABLE` for actions); QML owns layout and keys only.
- Read-only queries (`pacman -Q`, `expac`, `checkupdates`) through `QProcess`; transactions through the shelf and step runner, because `sudo` needs a terminal to ask for a password.
- AUR metadata from the AUR metadata dump, downloaded with `QNetworkAccessManager`; PKGBUILDs from AUR git. No AUR API calls.
- Catalogue metadata through AppStreamQt, read-only: `Pool` for Arch AppStream data and installed apps' metainfo and desktop files; `Metadata` to parse the Flathub catalogue.
- Shelf rendering through `qmltermwidget` (Qt 6, Arch extra).
- Release: tag `v<version>`, make a GitHub release, then add `pkgbuilds/aisle/` to `omacom/omarchy-pkgs`, with `.omarchy/package.json` set to `"source": "local"`, `"auto_merge": true` and an `upstream.watch` on the GitHub repo (the same shape Hype's entry uses).

**Dependencies.** `depends=(qt6-base qt6-declarative qt6-svg qt6-wayland qmltermwidget appstream-qt archlinux-appstream-data expac pacman-contrib)`, with no minimum versions. The Qt modules, `expac` and `pacman-contrib` are already in Omarchy's base package list; `qmltermwidget`, `appstream-qt` and `archlinux-appstream-data` are not, so the PKGBUILD pulls them in. Discover and COSMIC Store both require `archlinux-appstream-data` the same way. Version requirements newer than the stable mirror would make Aisle uninstallable on stable; new versions arrive through `omarchy update`. Aisle never runs `appstreamcli compose`.

**Licence.** GPL-2.0-or-later. Aisle loads `qmltermwidget`, which is GPL-2.0-or-later, into its own process, so matching that licence removes any question about the combined work. Omarchy's own apps are MIT; MIT code (such as Omacut's portal file picker) can still be reused inside Aisle with its attribution kept.

**Shelf and step runner.** `qmltermwidget`'s QML session (`QMLTermSession`) takes an absolute `shellProgram`, a `shellProgramArgs` list (without the program name) and `startShellProgram()`. It signals `finished()` with no exit code, and doesn't emit `finished()` at all when the process exits abnormally. So:
- Each step sets `shellProgram: "/usr/bin/aisle"` and `shellProgramArgs: ["step", "--status", <file>, "--", <command…>]`.
- `aisle step` handles its arguments before creating `QGuiApplication`, unsets `OMARCHY_PKG_DEFER`, `OMARCHY_PKG_QUEUE_FILE` and `OMARCHY_UPDATE_UNATTENDED` (the first two together make `omarchy-pkg-add` queue names and exit 0 without installing; the third suppresses `omarchy update`'s prompts), runs the command with `fork`/`exec` in the same terminal, waits for it, and writes `{"exit": <code>}` or `{"signal": <n>}` to the status file atomically (write beside it, then rename).
- Status files live in `$XDG_RUNTIME_DIR/aisle/<transaction>-<step>.json`. The backend watches that directory; the status file is the source of truth, and `finished()` only prompts a read. If the session ends with no status file, the step is reported as "ended unexpectedly".
- The shelf's scrollback lives in memory only and is never written to disk, so nothing the user types (passwords included) is recorded.

**Theme sync.** Accent and corner radius only, per Omarchy's app conventions.
1. **Baseline:** read `accent` from `~/.local/state/omarchy/current/theme/colors.toml` on launch and whenever the window regains focus; read the effective rounding from `hyprctl`.
2. **Live:** watch the parent directory `~/.local/state/omarchy/current/` for `theme.generation` changing or `theme` being replaced, then re-read. Never hold a watcher on `current/theme/` itself, because it is `rm -rf`'d and `mv`'d on every switch; re-arm the watcher after every change.
3. **No Omarchy hook:** `omarchy hook install theme-set` writes into `~/.config/omarchy/hooks/`, which Aisle must never touch, so the directory watcher is the only live mechanism.
Never change Omarchy's config.

**Keyboard.** `/` focuses search; Space is the main action (install or remove) when the list has focus; Enter runs the queue; Ctrl+Z / Ctrl+Shift+Z undo and redo queue edits; a shortcut toggles the shelf; `?` shows every shortcut; `Q` quits, asking first while a transaction is running or the queue is non-empty. The README lists every shortcut in a table.

**Language.** Every visible string goes through `qsTr` / `tr` with `%1` placeholders and `%n` plurals; translations ship as `src/i18n/<code>.json` compiled into the binary; numbers and dates through `Qt.locale()`; right-to-left mirroring for Arabic, Hebrew, Persian and Urdu; `aisle.desktop`'s `Name` and `Comment` translated. Brand names, units and key names stay as they are.

**Sources and supported paths.**
- **Repo and Omarchy-repo installs:** `omarchy-pkg-add-curated <packages…>`, the helper Omarchy's Install menu uses for its named app entries (via `omarchy-install-app`). Curated apps install through `pkexec` with no password in the local session; everything else goes to `omarchy-pkg-add`, which runs `sudo pacman -S --noconfirm --needed`, prompting in the shelf.
- **AUR installs:** `omarchy-pkg-aur-add <packages…>`, which runs `yay -S --noconfirm --needed`; yay calls `sudo` itself, prompting in the shelf. Only after the AUR review.
- **Removals (repo and AUR):** `omarchy-pkg-drop <packages…>`, which runs `sudo pacman -Rns --noconfirm` on any installed package, AUR-built ones included.
- **Updates:** plain `omarchy update` (no `-y`), so Omarchy's own start confirmation and any later prompts appear in the shelf exactly as they would from the menu. Omarchy's update snapshots first, then upgrades, then runs `yay -Sua --noconfirm` for AUR packages.
- **Later, Flatpak:** the `flatpak` CLI against whatever installation and remotes the user already has; the source is hidden when Flatpak isn't installed.

**AUR review.** Because Omarchy's AUR helpers pass `--noconfirm` and yay's diff menu then answers "None", Aisle shows the build files itself:
- **First install:** the full PKGBUILD (and any other files in the AUR git repo) from the current AUR commit, with trust signals, before `omarchy-pkg-aur-add` can run.
- **Updates:** the diff between the last reviewed commit (from `aur-reviews.json`) and the current one. An AUR package with unreviewed changes blocks "Update all" until it's reviewed or the user explicitly skips the review for that run, because `omarchy update` will rebuild every AUR package without asking.
- **Packages Aisle didn't install:** no baseline exists, so the first update shows the full current PKGBUILD.
- Reviews are recorded per package base, with the commit hash, after a successful install or update.

**AUR catalogue.** The AUR metadata dump replaces AUR API calls for search, details, trust signals and update checks.
- **When it's downloaded:** only while the AUR source is enabled or foreign packages are installed. At launch if the cached copy is older than 6 h; before planning Update all if it's older than 15 min. Always as a conditional request (`If-None-Match`). No background polling. At most 12 full downloads per 24 h.
- **Safety before Update all:** after the refresh, `git ls-remote` for each AUR update candidate, so the review check uses the live commit even if the dump lags.
- **Optional dependencies:** the dump has no `OptDepends`; they come from the `.SRCINFO` in the review clone and are shown during review.
- **Browse view filter:** hide AUR packages with `Popularity < 0.1`, names ending `-debug`, and `-git` packages that have a stable or `-bin` sibling. Search ignores the filter.
- **No server:** everything runs on the user's machine; nothing is pre-built or hosted by the project.

**Flathub enrichment.** Download the Flathub catalogue for the machine's architecture (`x86_64` or `aarch64`) when the AUR source is enabled and the cached copy is absent or older than 7 days (Flathub's `max-age`). Match each AUR package to at most one Flathub desktop app:
- **Tier 1, homepage:** the AUR `URL`, normalised (scheme, `www.`, query, fragment, trailing `/` and `.git` removed, lower-cased), equals the homepage of exactly one Flathub app, **and** the AUR name, with suffixes removed, roughly matches that app's ID or name. The uniqueness and name checks exclude shared vendor homepages such as `qt.io`, which otherwise cause about 28% of homepage matches to point at the wrong app.
- **Tier 2, name:** the AUR name with `-bin`, `-appimage`, `-git`, `-nightly`, `-beta`, `-stable`, `-electron` or `-wayland` removed equals the last segment of exactly one Flathub app ID.
- **Ambiguous matches get no enrichment.**
- **Attached data:** icon, screenshots, categories and summary, labelled "Screenshots from Flathub", because a `-git`, nightly or patched build may differ from the Flathub version.
- **Unmatched AUR packages:** letter tile. No icons are fetched from AUR homepages, and PKGBUILDs aren't parsed for icons.
- **After install:** AppStreamQt's `FlagLoadOsMetainfo` and `FlagLoadOsDesktopFiles` load the installed app's own metainfo and desktop file, so the Installed view shows its real icon.

**Network.** Aisle sends direct HTTP requests only to `aur.archlinux.org`, `dl.flathub.org` and screenshot URLs in Arch's AppStream data. It omits Flathub screenshots hosted elsewhere. AUR Git commands connect to the documented AUR Git URLs, and `checkupdates` uses the configured repository mirrors.

**Snapshots.** Aisle never creates snapshots. Omarchy keeps 5 numbered snapshots (`NUMBER_LIMIT="5"`, `NUMBER_MIN_AGE="0"`), and `omarchy-snapshot create` runs `snapper cleanup number` straight after creating one, so five Aisle snapshots would delete every pre-update snapshot the user might need to roll back to. Updates already snapshot through `omarchy update`. The update confirmation tells the user Omarchy will take a snapshot first; installs and removals say they aren't snapshotted, and that removing the app undoes an install.

**Privileges.** Everything stays in the app. No custom polkit actions. Supported-path commands run as the user inside the shelf's terminal and ask for passwords there; Omarchy's curated apps need none. Whether a step may ask for a password comes from a fixed table in Aisle (every install, removal and update helper: yes), because `omarchy-pkg-add-curated` and `omarchy-pkg-aur-add` don't declare `omarchy:requires-sudo`.

**Settings.** The AUR toggle is the only setting. It's stored in `~/.local/state/aisle/settings.json`, so it's remembered between launches; it starts off.

**Reporting problems.** A missing tool, unavailable source, failed step or blocked AUR review is shown in the window with what went wrong, never worked around quietly.

**Telemetry.** Opt-in signals only, off by default, post-v1.

---

## Resolved questions

| Question | Decision | Evidence |
|---|---|---|
| Snapshot policy for non-update installs | Never snapshot; rely on `omarchy update`'s snapshot. | Omarchy's snapper template (`default/snapper/root`) sets `NUMBER_LIMIT="5"`, `NUMBER_MIN_AGE="0"`; `bin/omarchy-snapshot` runs `snapper create -c number` then `snapper cleanup number`; Omarchy's Limine config (`etc/limine-entry-tool.d/omarchy-defaults.conf`) sets `MAX_SNAPSHOT_ENTRIES=6`. |
| Running commands in `qmltermwidget` | Step runner (`aisle step`) plus status files. | `lib/ksession.h`: `shellProgram`, `shellProgramArgs`, `startShellProgram()`, `finished()` with no arguments; `lib/Session.cpp`: `done()` doesn't emit `finished()` on an abnormal exit; `setEnvironment` isn't callable from QML. |
| AppStream data on Omarchy | Depend on `archlinux-appstream-data` and `appstream-qt`; basic listings where no data exists. | Neither is in `install/omarchy-base.packages`; Arch lists `archlinux-appstream-data` (20261017-1) as required by Discover and COSMIC Store. Arch's data covers the Arch repos only. |
| AUR removal path | `omarchy-pkg-drop`. | It matches against `pacman -Qq` (every installed package, AUR-built ones included) and runs `sudo pacman -Rns --noconfirm`. |
| Repo install path | `omarchy-pkg-add-curated`. | The Install menu's named app entries call it through `omarchy-install-app`; it installs curated apps without a password and falls through to `omarchy-pkg-add` (`--` before package names, `--needed`, and a check that each package installed) when a terminal is attached. The menu's generic Install > Package picker runs `sudo pacman -S --noconfirm` directly, which skips those checks. |
| AUR PKGBUILD review | Aisle shows PKGBUILDs and diffs itself. | `omarchy-pkg-aur-add` runs `yay -S --noconfirm --needed`; Omarchy ships no yay config; yay's diff menu with `--noconfirm` and no preset answer selects none. |
| Update command | `omarchy update` without `-y`. | `-y` skips the start confirmation and suppresses Omarchy's prompts; running it plainly in the shelf keeps the menu's behaviour. |
| Flatpak system-wide prompts _(later)_ | Use the existing installation as configured; accept a polkit prompt through Omarchy's shell agent if one appears. | Upstream Flatpak's polkit rules let active local users in the privileged group (upstream default `wheel`) install and uninstall without a password, and updates are allowed for active sessions; Omarchy's owner provisioning adds the user to `wheel`. Flatpak isn't in Omarchy's base packages. I couldn't open Arch's Flatpak PKGBUILD to confirm it keeps the `wheel` default; the decision holds either way. |
| AUR metadata source | The AUR metadata dump, searched locally; Flathub enrichment with strict matching; no AUR API calls. | The dump (`packages-meta-ext-v1.json.gz`, 15.1 MB, 127,415 packages on 28 Nov 2026) has an ETag, answers conditional requests with `304`, and carries every field the trust signals and update checks need except `OptDepends`. Measured against Flathub's catalogue (3,389 desktop apps, all with screenshots): homepage matching gave 3,852 matches, 28% of them to apps with a different name, mostly through shared vendor homepages; name matching gave 1,152, 21 of them ambiguous. AppStreamQt's `Metadata::parseFile` reads `.xml.gz` catalogues directly. |
| Name | `aisle`. | No package named `aisle` in the Arch repos, the AUR (only `aisleriot-git` contains it) or `omacom/omarchy-pkgs`. |
| Licence | GPL-2.0-or-later. | `qmltermwidget` is GPL-2.0-or-later and loads into Aisle's process. |
