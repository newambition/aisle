# Baseline Specification

> EARS-syntax requirements derived from forward planning docs.
> Scope: Aisle v1, the Omarchy 4.x app store, derived from `project.md` (28 Nov 2026). Rows beginning `[Later]` are outside v1.

---

## Conventions

- **Requirement IDs** follow the pattern `<domain>-<number>`, with domains `UBI` (ubiquitous), `EVT` (event-driven), `STA` (state-driven), `UNW` (unwanted behaviour), `CPX` (complex), `EDG` (edge case) and `NFR` (non-functional). IDs are permanent; a withdrawn requirement keeps its ID.
- **Status** column: `IMPL` = implemented and tested, `PLAN` = documented in plan/architecture but not yet built, `WITHDRAWN` = superseded; kept for traceability and not to be implemented.
- Every functional requirement uses [EARS syntax](https://alistairmavin.com/ears/) exactly.
- "The system" refers to the whole application (the `aisle` binary in GUI mode, step-runner mode and CLI mode) unless a specific component is named.
- **Named components:**
  - **the step runner**: `aisle step --status <file> -- <argv…>`.
  - **the CLI**: `aisle search`, `aisle info`, `aisle updates`.
  - **the plugin**: the Aisle companion plugin running inside `omarchy-shell`.
  - **the PKGBUILD**: Aisle's Arch package build file.
  - **sudo map**: Aisle's fixed table of which helpers may prompt for a password: `omarchy-pkg-add-curated`, `omarchy-pkg-aur-add`, `omarchy-pkg-drop` and `omarchy update` all map to true.
- **Defined terms:**
  - **package name**: a string matching `^[A-Za-z0-9@_+][A-Za-z0-9@._+-]{0,254}$` (PKGBUILD(5) character rules; 255-character cap).
  - **foreign package**: an installed package listed by `pacman -Qmq`.
  - **step**: one supported-path argv executed by the step runner inside the shelf.
  - **transaction**: an ordered list of 1..n steps started by one user confirmation.
  - **status file**: `$XDG_RUNTIME_DIR/aisle/<transaction-id>-<step-index>.json`.
  - **valid status file**: a status file holding a JSON object with exactly one key: `exit` (integer 0–255) or `signal` (integer 1–64).
  - **AUR RPC request**: an HTTP request to `https://aur.archlinux.org/rpc/…`. The system sends none.
  - **AUR dump**: `https://aur.archlinux.org/packages-meta-ext-v1.json.gz`, cached at `~/.cache/aisle/aur-meta-ext.json.gz`.
  - **Flathub catalogue**: `https://dl.flathub.org/repo/appstream/<arch>/appstream.xml.gz` with `<arch>` ∈ {`x86_64`, `aarch64`} matching the machine, cached at `~/.cache/aisle/flathub-<arch>.xml.gz`.
  - **full download**: a request for the AUR dump or the Flathub catalogue that returns HTTP 200 with a body.
  - **download budget**: the count of full downloads of the AUR dump by all Aisle processes for the user in the trailing 24 h, stored in `~/.cache/aisle/fetch-state.json`. Ceiling: 12.
  - **AUR data needed**: the AUR source is enabled, or `pacman -Qmq` prints at least one line.
  - **normalised URL**: the AUR `URL` or Flathub homepage lower-cased, with the scheme, a leading `www.`, any query and fragment, a trailing `.git` and trailing `/` removed.
  - **normalised name**: the AUR `Name` lower-cased, with the suffixes `-bin`, `-appimage`, `-git`, `-nightly`, `-beta`, `-stable`, `-electron` and `-wayland` removed repeatedly from the end.
  - **name-similar**: the normalised name, with non-alphanumerics removed, is a substring of the Flathub app's ID last segment or `<name>` (both lower-cased, non-alphanumerics removed), or the reverse.
  - **Tier 1 match**: the AUR package's normalised URL equals the normalised homepage of exactly one Flathub desktop app, and the package is name-similar to that app.
  - **Tier 2 match**: the AUR package's normalised name equals the lower-cased last segment of exactly one Flathub desktop app ID.
  - **enriched listing**: an AUR listing with exactly one Tier 1 match or, without one, exactly one Tier 2 match.
  - **browse view**: the catalogue shown while the trimmed query is empty.
  - **browse-hidden AUR package**: an AUR package with `Popularity < 0.1`, or a name ending `-debug`, or a name `<x>-git` where `<x>` or `<x>-bin` also exists in the AUR dump.
  - **AUR git request**: one request to `https://aur.archlinux.org/<pkgbase>.git` or `https://aur.archlinux.org/cgit/aur.git/…`.
  - **review baseline**: the AUR git commit recorded for a package base in `~/.local/state/aisle/aur-reviews.json`.
  - **unreviewed AUR change**: an AUR package in the update set whose AUR HEAD commit ≠ its review baseline, or that has no review baseline.
  - **theme directory**: `~/.local/state/omarchy/current/theme/`.
  - **online**: a request to `https://aur.archlinux.org/` completed with any HTTP status within the last 60 s.
  - **reference machine**: x86_64, 4 CPU cores, 8 GB RAM, NVMe SSD, Omarchy 4.x stable channel, repositories synced.

---

## 1. Ubiquitous Requirements

> "The system shall [response]."

| ID | Requirement | Status |
|----|------------|--------|
| UBI-001 | The system shall present exactly one top-level window with Wayland app id `aisle`. | PLAN |
| UBI-002 | The system shall execute every install, removal and update step through the step runner inside the shelf. | PLAN |
| UBI-003 | The system shall execute installs of Repo and Omarchy-repo packages only as `omarchy-pkg-add-curated <package names…>`. | PLAN |
| UBI-004 | The system shall execute installs of AUR packages only as `omarchy-pkg-aur-add <package names…>`. | PLAN |
| UBI-005 | The system shall execute removals of any package only as `omarchy-pkg-drop <package names…>`. | PLAN |
| UBI-006 | The system shall execute system updates only as `omarchy update` with no arguments. | PLAN |
| UBI-007 | The system shall not directly execute `pacman` with any of `-S`, `-U`, `-R`, `-y` or `-u`, nor `yay`, `snapper`, `limine-snapper-sync`, `pkexec` or `sudo`. | PLAN |
| UBI-008 | The system shall pass every argv to `execve` as a discrete argument vector and shall not construct shell command strings. | PLAN |
| UBI-009 | The system shall pass only valid package names as package arguments. | PLAN |
| UBI-010 | The system shall write each step's argv to the shelf as one line prefixed `$ ` before the step starts. | PLAN |
| UBI-011 | The system shall label every listing, detail view and queue item with exactly one source from {Repo, Omarchy repo, AUR}. | PLAN |
| UBI-012 | The system shall set its Material accent to the theme accent and every corner radius to `theme.radius`. | PLAN |
| UBI-013 | The system shall not create, modify or delete any file under `~/.config/omarchy/` or `~/.local/state/omarchy/`. | PLAN |
| UBI-014 | The system shall render every user-visible string through `qsTr` or `tr`. | PLAN |
| UBI-015 | The system shall provide a keyboard path to every user action. | PLAN |
| UBI-016 | The system shall list every keyboard shortcut in the `?` overlay. | PLAN |
| UBI-017 | The system shall hold shelf content in memory only. | PLAN |
| UBI-018 | The system shall read AppStream data read-only and shall not execute `appstreamcli compose`. | PLAN |
| UBI-019 | The system shall not create, delete or restore snapshots. | PLAN |
| UBI-020 | The system shall run every step with the UID of the user who launched it. | PLAN |
| UBI-021 | The system shall install no polkit action files. | PLAN |
| UBI-022 | The system shall present a basic listing for every package that has no AppStream component and is not an enriched listing. | PLAN |
| UBI-023 | The system shall keep the AUR source disabled until the user enables it. | PLAN |
| UBI-024 | The system shall restyle no application other than itself. | PLAN |
| UBI-025 | The plugin shall execute no command other than `aisle open`, `aisle updates --json` and the bootstrap command in EVT-036. | PLAN |
| UBI-026 | The PKGBUILD shall declare `depends=(qt6-base qt6-declarative qt6-svg qt6-wayland qmltermwidget appstream-qt archlinux-appstream-data expac pacman-contrib)` with no version constraints. | PLAN |
| UBI-027 | The PKGBUILD shall declare `license=('GPL-2.0-or-later')`. | PLAN |
| UBI-028 | The system shall obtain AUR package metadata only from the AUR dump and AUR file content only through AUR git requests. | PLAN |
| UBI-029 | The system shall order the sources of a listing with more than one providing package as Omarchy repo, Repo, AUR, and shall preselect the first. | PLAN |
| UBI-030 | The system shall send no AUR RPC requests. | PLAN |
| UBI-031 | The system shall exclude browse-hidden AUR packages from the browse view. | PLAN |
| UBI-032 | The system shall include every package, browse-hidden AUR packages included, in search results. | PLAN |
| UBI-033 | The system shall attach Flathub icon, screenshots, categories and summary to an AUR listing only when it is an enriched listing. | PLAN |
| UBI-034 | The system shall label the screenshots of every enriched listing "Screenshots from Flathub". | PLAN |
| UBI-035 | The system shall not request icons or other assets from AUR package homepages and shall not parse PKGBUILDs for icons. | PLAN |
| UBI-036 | The system shall load installed apps' metainfo and desktop files through AppStreamQt with `FlagLoadOsMetainfo` and `FlagLoadOsDesktopFiles`. | PLAN |
| UBI-037 | The system shall send every request for the AUR dump or the Flathub catalogue as a conditional request carrying the cached ETag in `If-None-Match`. | PLAN |
| UBI-038 | The system shall store the AUR source setting in `~/.local/state/aisle/settings.json` and restore it at start. | PLAN |

---

## 2. Event-Driven Requirements

> "When [trigger], the system shall [response]."

### 2.1 Startup, theme and language

| ID | Requirement | Status |
|----|------------|--------|
| EVT-001 | When the system starts in GUI mode, the system shall read `accent` from `colors.toml` in the theme directory and `decoration:rounding` from `hyprctl` before showing its first frame. | PLAN |
| EVT-002 | When the window gains focus, the system shall re-read the theme accent and `decoration:rounding`. | PLAN |
| EVT-003 | When `theme.generation` changes or `theme` is replaced in `~/.local/state/omarchy/current/`, the system shall apply the new accent within 1000 ms. | PLAN |
| EVT-004 | When the system applies a theme change, the system shall re-arm its watcher on `~/.local/state/omarchy/current/`. | PLAN |
| EVT-005 | When `~/.config/omarchy/language` changes, the system shall re-render every visible string, number and date in the new language within 1000 ms. | PLAN |
| EVT-006 | When the system starts in GUI mode or the window gains focus, the system shall re-read installed package state with `pacman -Q`. | PLAN |
| EVT-007 | When `aisle open` runs while an instance is already running for the user, the system shall raise and focus the existing window, and the new process shall exit with code 0. | PLAN |
| EVT-008 | When the system starts in GUI mode and finds status files with no recorded result, the system shall display the outcome of each corresponding step. | PLAN |

### 2.2 Search and browse

| ID | Requirement | Status |
|----|------------|--------|
| EVT-009 | When the user presses `/`, the system shall move keyboard focus to the search field. | PLAN |
| EVT-010 | When the search query changes and 300 ms have elapsed since the last keystroke, the system shall display local catalogue results for that query. | PLAN |
| EVT-011 | When the user opens the detail view of a listing, the system shall display name, summary, description, version, installed version, download size, installed size, dependencies, optional dependencies (Repo and Omarchy-repo packages), licence, homepage and source. | PLAN |
| EVT-012 | When the user opens the detail view of an AUR package, the system shall additionally display maintainer, votes, popularity, first-submitted date, last-modified date and every applicable trust signal. | PLAN |
| EVT-013 | When the user enables the AUR source, the system shall display that AUR packages are user-submitted and not vetted by Arch. | PLAN |

### 2.3 Keyboard and shelf

| ID | Requirement | Status |
|----|------------|--------|
| EVT-014 | When the user presses `?`, the system shall display the shortcut overlay. | PLAN |
| EVT-015 | When the user presses the shelf shortcut, the system shall toggle the shelf between expanded and collapsed. | PLAN |

### 2.4 Queue

| ID | Requirement | Status |
|----|------------|--------|
| EVT-016 | When the user presses Space with list focus on a package that is not installed, the system shall add an install queue item for that package. | PLAN |
| EVT-017 | When the user presses Space with list focus on an installed package, the system shall add a remove queue item for that package. | PLAN |
| EVT-018 | When the user presses Ctrl+Z, the system shall revert the most recent queue edit. | PLAN |
| EVT-019 | When the user presses Ctrl+Shift+Z, the system shall reapply the most recently reverted queue edit. | PLAN |
| EVT-020 | When the user presses Enter with a non-empty queue, the system shall display a confirmation listing each queue item's package name, action, source and the exact argv of every step. | PLAN |
| EVT-021 | When the system displays a confirmation for an install or removal, the system shall state that installs and removals are not snapshotted. | PLAN |
| EVT-022 | When the user accepts a confirmation, the system shall start the transaction and expand the shelf. | PLAN |

### 2.5 Step execution

| ID | Requirement | Status |
|----|------------|--------|
| EVT-023 | When a valid status file appears for the running step, the system shall record its `exit` or `signal` value as the step's result. | PLAN |
| EVT-024 | When a step's recorded result is `exit` = 0, the system shall mark the step succeeded and start the next step of the transaction. | PLAN |
| EVT-025 | When the last step of a transaction succeeds, the system shall mark the transaction succeeded and re-read installed state for every affected package. | PLAN |
| EVT-026 | When a transaction ends while the window is unfocused, the system shall send one desktop notification stating the transaction's outcome. | PLAN |
| EVT-027 | When the step runner starts, the step runner shall unset `OMARCHY_PKG_DEFER`, `OMARCHY_PKG_QUEUE_FILE` and `OMARCHY_UPDATE_UNATTENDED`, execute its argv in its own terminal, wait for it to exit, write a valid status file atomically, and exit with the child's exit code. | PLAN |

### 2.6 AUR review

| ID | Requirement | Status |
|----|------------|--------|
| EVT-028 | When the user adds an install queue item for an AUR package, the system shall fetch the package base's HEAD commit with `git ls-remote https://aur.archlinux.org/<pkgbase>.git HEAD` and its files at that commit, and display them for review. | PLAN |
| EVT-029 | When the user accepts an AUR review, the system shall mark that package base reviewed at the displayed commit for the current session. | PLAN |
| EVT-030 | When an AUR install or update step succeeds, the system shall write the package base, reviewed commit, timestamp and Aisle version to `aur-reviews.json` atomically. | PLAN |
| EVT-041 | When an AUR review opens, the system shall display the optional dependencies listed in the package base's `.SRCINFO`. | PLAN |

### 2.7 Updates

| ID | Requirement | Status |
|----|------------|--------|
| EVT-031 | When the user opens the Updates tab, the system shall run `checkupdates` and compare each foreign package's installed version with its AUR dump `Version` using `vercmp`, unless the cached results are younger than 15 min. | PLAN |
| EVT-032 | When `checkupdates` exits with code 2, the system shall record zero pending repository updates. | PLAN |
| EVT-033 | When the user presses Ctrl+R in the Updates tab, the system shall re-run the update check regardless of cache age. | PLAN |
| EVT-034 | When the user confirms Update all, the system shall start a transaction with the single step `omarchy update`. | PLAN |
| EVT-035 | When the system displays the Update all confirmation, the system shall state that Omarchy takes a snapshot before updating. | PLAN |

### 2.8 Companion plugin

| ID | Requirement | Status |
|----|------------|--------|
| EVT-036 | When the user activates the plugin and `aisle` is not installed, the plugin shall run `omarchy-launch-floating-terminal-with-presentation omarchy-pkg-add-curated aisle`. | PLAN |
| EVT-037 | When the user activates the plugin and `aisle` is installed, the plugin shall run `aisle open`. | PLAN |
| EVT-038 | When the plugin's last update check is older than 6 h, the plugin shall run `aisle updates --json` and display the sum of repository and AUR updates as its badge. | PLAN |

### 2.9 CLI

| ID | Requirement | Status |
|----|------------|--------|
| EVT-039 | When the CLI runs, the CLI shall write its result to stdout, write errors to stderr, exit 0 on success and 1 on failure, and create no window. | PLAN |
| EVT-040 | When the CLI runs with `--json`, the CLI shall write exactly one JSON document to stdout. | PLAN |


### 2.10 Catalogue data

| ID | Requirement | Status |
|----|------------|--------|
| EVT-042 | When the system starts with AUR data needed and the cached AUR dump absent or older than 6 h, the system shall request the AUR dump. | PLAN |
| EVT-043 | When the user activates Update all with AUR data needed and the cached AUR dump older than 15 min, the system shall request the AUR dump before building the plan. | PLAN |
| EVT-044 | When the system builds an Update all plan, the system shall obtain the HEAD commit of each AUR update candidate with `git ls-remote https://aur.archlinux.org/<pkgbase>.git HEAD`. | PLAN |
| EVT-045 | When the system starts with the AUR source enabled and the cached Flathub catalogue absent or older than 7 days, the system shall request the Flathub catalogue. | PLAN |
| EVT-046 | When the user enables the AUR source and the cached Flathub catalogue is absent or older than 7 days, the system shall request the Flathub catalogue. | PLAN |
| EVT-047 | When a conditional request returns HTTP 304, the system shall keep the cached file and record the time of the check. | PLAN |
| EVT-048 | When a new AUR dump or Flathub catalogue is stored, the system shall rebuild the match index on a background thread and serve the previous index until the rebuild completes. | PLAN |
| EVT-049 | When an AUR install step succeeds, the system shall reload installed metainfo and desktop files. | PLAN |
| EVT-050 | When the user enables or disables the AUR source, the system shall write the new setting to `settings.json` atomically. | PLAN |

---

## 3. State-Driven Requirements

> "While [state], the system shall [response]."

| ID | Requirement | Status |
|----|------------|--------|
| STA-001 | While a transaction is running, the system shall reject the start of any other transaction. | PLAN |
| STA-002 | While a step is running, the system shall forward all keyboard input in the shelf to the step's terminal. | PLAN |
| STA-003 | While a step is running, the system shall display the step index, the total step count and the elapsed time. | PLAN |
| STA-004 | While the AUR source is disabled, the system shall exclude AUR packages from the browse view and search results. | PLAN |
| STA-005 | While the AUR source is disabled and foreign packages are installed, the system shall continue to check foreign packages for AUR updates. | PLAN |
| STA-006 | While the download budget is ≥ 12, the system shall send no request for the AUR dump and shall display the cached AUR dump's age. | PLAN |
| STA-007 | While the system is not online, the system shall serve every listing from local data, including any cached AUR dump, and mark screenshots unavailable. | PLAN |
| STA-008 | While the update set contains at least one unreviewed AUR change, the system shall disable Update all. | PLAN |
| STA-009 | While the queue is non-empty, the system shall display the number of queue items. | PLAN |
| STA-010 | While the search field has keyboard focus, the system shall insert Space as text and shall not add a queue item. | PLAN |
| STA-011 | While the active language is Arabic, Hebrew, Persian or Urdu, the system shall lay out its content right to left. | PLAN |
| STA-012 | While the shelf is collapsed and a transaction is running, the system shall display a running indicator that expands the shelf when activated. | PLAN |
| STA-013 | While the update set is empty, the system shall display "Up to date" and disable Update all. | PLAN |
| STA-014 | While the plugin's last update count is 0, the plugin shall display no badge. | PLAN |
| STA-015 | [Later] While `/usr/bin/flatpak` is absent, the system shall hide the Flatpak source. | PLAN |
| STA-016 | While no AUR dump is cached, the system shall display AUR results as unavailable. | PLAN |
| STA-017 | While no Flathub catalogue is cached, the system shall present every AUR listing as a basic listing. | PLAN |

---

## 4. Unwanted Behavior Requirements

> "If [condition], then the system shall [response]."

### 4.1 Step execution

| ID | Requirement | Status |
|----|------------|--------|
| UNW-001 | If a step's recorded result is `exit` ≠ 0 or any `signal`, then the system shall mark the step failed, skip all remaining steps of the transaction, display the result, and retain the shelf content. | PLAN |
| UNW-002 | If a step's terminal session ends and no valid status file exists 5 s later, then the system shall mark the step "ended unexpectedly" and skip all remaining steps. | PLAN |
| UNW-003 | If a status file exists but is not a valid status file, then the system shall mark the step "ended unexpectedly" and display the file path. | PLAN |
| UNW-004 | If the step runner cannot execute its argv, then the step runner shall write `{"exit":127}` to the status file. | PLAN |
| UNW-005 | If `$XDG_RUNTIME_DIR` is unset, empty or not writable, then the system shall disable all transactions and display the reason. | PLAN |
| UNW-006 | If `/var/lib/pacman/db.lck` exists when a transaction is about to start, then the system shall not start it and shall display that another package operation is running. | PLAN |
| UNW-007 | If the GUI process terminates while a step is running, then the step runner shall let the step run to completion and write its status file. | PLAN |

### 4.2 Environment and dependencies

| ID | Requirement | Status |
|----|------------|--------|
| UNW-008 | If any of `omarchy-pkg-add-curated`, `omarchy-pkg-aur-add`, `omarchy-pkg-drop` or `omarchy` is not executable on `PATH`, then the system shall disable every action that depends on it and name the missing command. | PLAN |
| UNW-009 | If `/usr/bin/omarchy` is absent at start, then the system shall display that Aisle requires Omarchy 4 and disable all transactions. | PLAN |
| UNW-010 | If AppStream data cannot be loaded, then the system shall present basic listings for all packages and name `archlinux-appstream-data` as the missing data. | PLAN |

### 4.3 Theme and language

| ID | Requirement | Status |
|----|------------|--------|
| UNW-011 | If `colors.toml` is absent, unreadable, lacks `accent`, or holds a value that is not a 6-digit hex colour, then the system shall use `#FFD60A` as the accent. | PLAN |
| UNW-012 | If `hyprctl` is absent, takes longer than 1 s, or returns a non-integer rounding value, then the system shall set `theme.radius` to 0. | PLAN |
| UNW-013 | If `~/.config/omarchy/language` is absent or names a language without a translation file, then the system shall display English. | PLAN |
| UNW-014 | If a translation file lacks a string, then the system shall display that string from the next language in the fallback chain, ending in English. | PLAN |

### 4.4 Network and AUR API

| ID | Requirement | Status |
|----|------------|--------|
| UNW-015 | If an HTTP request other than a request for the AUR dump or the Flathub catalogue takes longer than 10 s, then the system shall abort it and display the affected data as unavailable with a retry action. | PLAN |
| UNW-016 | If a request to `aur.archlinux.org` or `dl.flathub.org` returns HTTP 429, then the system shall send no further requests to that host for 60 min. | PLAN |
| UNW-017 | [Withdrawn: the system sends no AUR RPC requests (UBI-030).] If an AUR request returns a JSON object with `"type":"error"`, then the system shall display the `error` value. | WITHDRAWN |
| UNW-018 | [Withdrawn: AUR search is local (UBI-032).] If an AUR search returns `"Too many package results."`, then the system shall ask the user to refine the query. | WITHDRAWN |
| UNW-019 | If a screenshot or icon fails to load or takes longer than 10 s, then the system shall display a placeholder in its place. | PLAN |

### 4.5 AUR review and trust

| ID | Requirement | Status |
|----|------------|--------|
| UNW-020 | If an AUR package's files cannot be fetched, then the system shall reject the install queue item for that package and display the reason. | PLAN |
| UNW-021 | If an AUR package has no review baseline, then the system shall display its full files at the AUR HEAD commit for review. | PLAN |
| UNW-022 | If an AUR package's review baseline differs from its AUR HEAD commit, then the system shall display the diff from `https://aur.archlinux.org/cgit/aur.git/rawdiff/?h=<pkgbase>&id=<head>&id2=<baseline>` for review. | PLAN |
| UNW-023 | If `aur-reviews.json` is not valid JSON, then the system shall rename it to `aur-reviews.json.bak`, treat every package base as having no review baseline, and display a notice. | PLAN |
| UNW-024 | If a foreign package's name is absent from the AUR dump, then the system shall label that package "Not in the AUR" and exclude it from AUR update checks. | PLAN |
| UNW-025 | If an AUR package's `Maintainer` is null, then the system shall display an "Orphaned" trust signal. | PLAN |
| UNW-026 | If an AUR package's `OutOfDate` is non-null, then the system shall display an "Out of date" trust signal with the flagged date. | PLAN |
| UNW-027 | If `now − LastModified ≥ 730 days` for an AUR package, then the system shall display a "Stale" trust signal. | PLAN |
| UNW-028 | If an AUR package has `NumVotes < 10`, then the system shall display a "Few votes" trust signal. | PLAN |
| UNW-029 | If `~/.local/state/aisle/` is not writable, then the system shall display that AUR reviews and the AUR source setting cannot be saved beyond the current session. | PLAN |

### 4.6 Updates

| ID | Requirement | Status |
|----|------------|--------|
| UNW-030 | If `checkupdates` exits with code 1 or takes longer than 120 s, then the system shall display the repository update check as failed. | PLAN |
| UNW-031 | If a repository install step fails, then the system shall offer `omarchy update` as the next action. | PLAN |

### 4.7 Input

| ID | Requirement | Status |
|----|------------|--------|
| UNW-032 | If a string offered as a package argument is not a valid package name, then the system shall reject it and display the rejected string. | PLAN |


### 4.8 Catalogue data

| ID | Requirement | Status |
|----|------------|--------|
| UNW-033 | If `~/.cache/aisle/` is not writable, then the system shall send no request for the AUR dump or the Flathub catalogue and shall display AUR results as unavailable. | PLAN |
| UNW-034 | If a request for the AUR dump or the Flathub catalogue takes longer than 120 s, then the system shall abort it and keep the cached copy. | PLAN |
| UNW-035 | If a request for the AUR dump fails and a cached AUR dump exists, then the system shall serve the cached AUR dump and display its age. | PLAN |
| UNW-036 | If a downloaded AUR dump is not gzip-compressed JSON holding an array of objects each with string `Name`, `PackageBase` and `Version`, then the system shall discard it and keep the cached copy. | PLAN |
| UNW-037 | If `AppStream::Metadata::parseFile` fails on a downloaded Flathub catalogue, then the system shall discard it and keep the cached copy. | PLAN |
| UNW-038 | If more than one Flathub desktop app satisfies the Tier 1 or Tier 2 conditions for an AUR package, then the system shall attach no enrichment from that tier. | PLAN |

---

## 5. Complex Requirements

> "While [state], when [trigger], the system shall [response]."

| ID | Requirement | Status |
|----|------------|--------|
| CPX-001 | While a transaction is running, when the user presses Q, the system shall offer "Quit when finished" and "Stay", and shall not terminate the running step. | PLAN |
| CPX-002 | While no transaction is running and the queue is non-empty, when the user presses Q, the system shall ask for confirmation before discarding the queue and quitting. | PLAN |
| CPX-003 | While no transaction is running and the queue is empty, when the user presses Q, the system shall quit. | PLAN |
| CPX-004 | While "Quit when finished" is set, when the running transaction ends, the system shall quit. | PLAN |
| CPX-005 | While the update set contains an unreviewed AUR change, when the user activates Update all, the system shall open the review of the first unreviewed package. | PLAN |
| CPX-006 | While an AUR review is open in the Updates tab, when the user chooses "Skip review for this run", the system shall exempt that package from STA-008 until the next update transaction ends, and shall not change its review baseline. | PLAN |
| CPX-007 | While the AUR source is enabled and an AUR dump is cached, when the search query changes and 300 ms have elapsed since the last keystroke, the system shall include matching AUR packages in the local results. | PLAN |
| CPX-008 | While the shelf is collapsed, when a step whose helper maps to true in the sudo map starts, the system shall expand the shelf and move keyboard focus to it. | PLAN |
| CPX-009 | While the theme directory is absent, when a watcher event fires, the system shall retry the theme read 3 times at 100 ms intervals before applying UNW-011. | PLAN |
| CPX-010 | While a transaction is running, when the theme or language changes, the system shall apply the change without restarting or clearing the shelf. | PLAN |
| CPX-011 | While the system is not online, when the user accepts a confirmation, the system shall state that the network is unavailable and start the transaction only after a second acceptance. | PLAN |
| CPX-012 | While the queue holds 50 items, when the user adds a queue item, the system shall reject it and display the capacity. | PLAN |
| CPX-013 | While the last manual recheck is younger than 60 s, when the user presses Ctrl+R, the system shall not re-run the check and shall display the time remaining. | PLAN |
| CPX-014 | While the download budget is ≥ 12, when the user activates Update all, the system shall build the plan from the cached AUR dump, display its age, and apply EVT-044. | PLAN |

---

## 6. Edge Case Catalog

### 6.1 Boundaries

| ID | Condition | Expected Behavior | Status |
|----|-----------|-------------------|--------|
| EDG-001 | Trimmed query length = 0 | When the trimmed query is empty, the system shall display the default catalogue view and send no search request. | PLAN |
| EDG-002 | Trimmed query length = 1 | When the trimmed query has 1 character, the system shall display only packages whose name starts with that character, capped at 200 results. | PLAN |
| EDG-003 | Trimmed query length ≥ 2 | When the trimmed query has 2 or more characters, the system shall match it against names and descriptions. | PLAN |
| EDG-004 | Query input > 128 characters | If the user types beyond 128 characters, then the system shall ignore the excess characters. | PLAN |
| EDG-005 | Queue holds 49 items | When the queue holds 49 items and the user adds a queue item, the system shall accept it. | PLAN |
| EDG-006 | [Withdrawn: no AUR RPC batching (UBI-030).] AUR info query > 100 names or URI > 4000 bytes | When an AUR info query covers more than 100 package names or its URI would exceed 4000 bytes, the system shall split it into batches of ≤ 100 names and ≤ 4000-byte URIs. | WITHDRAWN |
| EDG-007 | `now − LastModified` = 729 days | When the age is 729 days, the system shall not display "Stale". | PLAN |
| EDG-008 | `NumVotes` = 10 | When `NumVotes` = 10, the system shall not display "Few votes". | PLAN |
| EDG-009 | Shelf holds 10 000 lines | When the shelf holds 10 000 lines and a new line arrives, the system shall discard the oldest line. | PLAN |
| EDG-010 | Transaction with exactly one step | When a transaction has one step, the system shall display "1 of 1". | PLAN |

### 6.2 Nulls and empty values

| ID | Condition | Expected Behavior | Status |
|----|-----------|-------------------|--------|
| EDG-011 | `Maintainer` = null | The system shall apply UNW-025. | PLAN |
| EDG-012 | `OutOfDate` = null | When `OutOfDate` is null, the system shall not display "Out of date". | PLAN |
| EDG-013 | `URL` null or empty | When a package has no homepage, the system shall hide the homepage action. | PLAN |
| EDG-014 | AppStream component with zero screenshots | When a listing has no screenshots, the system shall hide the screenshot area. | PLAN |
| EDG-015 | No icon in AppStream data or desktop entry | When a listing has no icon, the system shall display a letter tile using the first character of the name. | PLAN |
| EDG-016 | No foreign packages installed and the AUR source disabled | When `pacman -Qmq` returns no lines and the AUR source is disabled, the system shall send no request for the AUR dump. | PLAN |
| EDG-017 | `$XDG_RUNTIME_DIR` empty | The system shall apply UNW-005. | PLAN |

### 6.3 Timeouts

| ID | Condition | Expected Behavior | Status |
|----|-----------|-------------------|--------|
| EDG-018 | HTTP request > 10 s | The system shall apply UNW-015. | PLAN |
| EDG-019 | Status file arrives ≤ 5 s after session end | When a valid status file appears within 5 s of session end, the system shall apply EVT-023. | PLAN |
| EDG-020 | `hyprctl` > 1 s | The system shall apply UNW-012. | PLAN |
| EDG-021 | `checkupdates` > 120 s | The system shall apply UNW-030. | PLAN |
| EDG-022 | Step waits for a password indefinitely | While a step awaits input, the system shall impose no timeout on the step. | PLAN |

### 6.4 Rate limits

| ID | Condition | Expected Behavior | Status |
|----|-----------|-------------------|--------|
| EDG-023 | Download budget reaches 12 | The system shall apply STA-006 until the trailing-24 h count falls below 12. | PLAN |
| EDG-024 | HTTP 429 from `aur.archlinux.org` or `dl.flathub.org` | The system shall apply UNW-016. | PLAN |
| EDG-025 | GUI and CLI both request the AUR dump | When any Aisle process requests the AUR dump, it shall read and update `fetch-state.json` under an exclusive file lock. | PLAN |
| EDG-026 | Manual recheck < 60 s after the previous one | The system shall apply CPX-013. | PLAN |

### 6.5 Concurrency

| ID | Condition | Expected Behavior | Status |
|----|-----------|-------------------|--------|
| EDG-027 | `db.lck` present at transaction start | The system shall apply UNW-006. | PLAN |
| EDG-028 | Second `aisle open` | The system shall apply EVT-007. | PLAN |
| EDG-029 | Packages changed outside the system | The system shall apply EVT-006 on the next focus gain. | PLAN |
| EDG-030 | Theme switch during a transaction | The system shall apply CPX-010. | PLAN |
| EDG-031 | Package already installed when its step runs | When a step installs an already-installed package and exits with `exit` = 0, the system shall mark the step succeeded. | PLAN |

### 6.6 Filesystem

| ID | Condition | Expected Behavior | Status |
|----|-----------|-------------------|--------|
| EDG-032 | Theme directory mid-replacement | The system shall apply CPX-009. | PLAN |
| EDG-033 | State directory not writable | The system shall apply UNW-029. | PLAN |
| EDG-034 | `aur-reviews.json` not valid JSON | The system shall apply UNW-023. | PLAN |
| EDG-035 | `fetch-state.json` not valid JSON | If `fetch-state.json` is not valid JSON, then the system shall treat the download budget as 12 for 24 h and rewrite the file. | PLAN |

### 6.7 Input

| ID | Condition | Expected Behavior | Status |
|----|-----------|-------------------|--------|
| EDG-036 | Package name starts with `-` or `.` | The system shall apply UNW-032. | IMPL |
| EDG-037 | Package name contains a space, `/`, `;` or a non-ASCII character | The system shall apply UNW-032. | IMPL |
| EDG-038 | Same package name in the AUR and a repository | When a name exists in more than one source, the system shall display one listing with each source as a separate option, ordered per UBI-029. | PLAN |
| EDG-039 | AUR split package (`Name` ≠ `PackageBase`) | When an AUR package's `Name` ≠ `PackageBase`, the system shall review, diff and record by `PackageBase`. | PLAN |
| EDG-040 | Language code with a region (e.g. `pt-BR`) | When the region-specific translation lacks a string, the system shall fall back to the base language, then English. | PLAN |

### 6.8 Environment and process

| ID | Condition | Expected Behavior | Status |
|----|-----------|-------------------|--------|
| EDG-041 | Non-Omarchy system | The system shall apply UNW-009. | PLAN |
| EDG-042 | Not online | The system shall apply STA-007 and CPX-011. | PLAN |
| EDG-043 | GUI crashes mid-step | The system shall apply UNW-007 and, on next start, EVT-008. | PLAN |
| EDG-044 | Step ends by signal | The system shall apply UNW-001. | PLAN |


### 6.9 Catalogue data and enrichment

| ID | Condition | Expected Behavior | Status |
|----|-----------|-------------------|--------|
| EDG-045 | Homepage shared by several Flathub apps (e.g. `qt.io`) | When a normalised URL equals the homepage of more than one Flathub app, the system shall apply UNW-038 to Tier 1. | PLAN |
| EDG-046 | Stacked suffixes (e.g. `foo-bin-git`) | When an AUR name ends in several listed suffixes, the system shall remove them until none remains (`foo`). | PLAN |
| EDG-047 | `-git` package with a stable sibling | When `<x>-git` and `<x>` both exist in the AUR dump, the system shall hide `<x>-git` from the browse view and include it in search results. | PLAN |
| EDG-048 | `Popularity` = 0.1 | When `Popularity` = 0.1, the system shall include the package in the browse view. | PLAN |
| EDG-049 | Mixed-case Flathub ID (e.g. `md.obsidian.Obsidian`) | When comparing names with Flathub IDs, the system shall compare lower-cased strings. | PLAN |
| EDG-050 | aarch64 machine | When the machine architecture is `aarch64`, the system shall request the `aarch64` Flathub catalogue. | PLAN |
| EDG-051 | Download interrupted | If a download ends before the full body arrives, then the system shall delete the partial file and keep the cached copy. | PLAN |
| EDG-052 | HTTP 304 | When a conditional request returns HTTP 304, the system shall not count it against the download budget. | PLAN |
| EDG-053 | AUR package pushed after the cached dump was fetched | When an AUR update candidate's `git ls-remote` HEAD differs from its review baseline, the system shall treat it as an unreviewed AUR change, whatever the cached dump says. | PLAN |
| EDG-054 | AUR source enabled, no Flathub match | When an AUR package is not an enriched listing, the system shall present it as a basic listing with a letter tile. | PLAN |
| EDG-055 | `settings.json` absent or not valid JSON | If `settings.json` is absent, then the system shall treat the AUR source as disabled; if it is not valid JSON, then the system shall rename it to `settings.json.bak`, treat the AUR source as disabled, and display a notice. | PLAN |

---

## 7. Non-Functional Requirements

### 7.1 Performance

| ID | Requirement | Status |
|----|------------|--------|
| NFR-001 | When the system starts in GUI mode on the reference machine with a warm disk cache, the system shall accept keyboard input within 2 s. | PLAN |
| NFR-002 | When EVT-010 fires on the reference machine, the system shall display local results within 100 ms over the full local catalogue. | PLAN |
| NFR-003 | When the theme or language changes, the system shall complete EVT-003 or EVT-005 within 1000 ms. | PLAN |
| NFR-004 | While the system is idle with no transaction running, the system shall use ≤ 1% of one CPU core averaged over 60 s. | PLAN |
| NFR-005 | While the system has the full catalogue loaded, the system shall use ≤ 400 MB resident memory. | PLAN |
| NFR-032 | On the reference machine, the system shall build the match index from cached files within 10 s on a background thread, without delaying NFR-001. | PLAN |
| NFR-006 | The system shall let new users in usability tests complete a first install within 60 s of opening the window. | PLAN |

### 7.2 Reliability

| ID | Requirement | Status |
|----|------------|--------|
| NFR-007 | The system shall record a result for 100% of started steps. | PLAN |
| NFR-008 | The system shall complete ≥ 98% of transactions in the release test matrix without a system-caused error. | PLAN |
| NFR-009 | The system shall make zero invocations of `pacman` with `-y` or `-u` against the system database across the release test suite; `checkupdates`, which syncs a temporary database through `--dbpath`, is excluded. | PLAN |
| NFR-010 | The system shall make zero snapshot creations or deletions across the release test suite. | PLAN |
| NFR-034 | The system shall make zero AUR RPC requests across the release test suite. | PLAN |
| NFR-011 | The system shall write every state file by writing a sibling temporary file and renaming it over the target. | PLAN |

### 7.3 Accessibility

| ID | Requirement | Status |
|----|------------|--------|
| NFR-012 | The system shall make 100% of entries in the action inventory reachable without a pointing device. | PLAN |
| NFR-013 | The system shall display a visible focus indicator on the focused control at all times. | PLAN |
| NFR-014 | The system shall render body text at a contrast ratio ≥ 4.5:1 against its background for any accent value. | PLAN |
| NFR-015 | The system shall convey every trust signal and step outcome with text in addition to colour. | PLAN |
| NFR-016 | The system shall set an accessible name on every interactive control. | PLAN |

### 7.4 Privacy and security

| ID | Requirement | Status |
|----|------------|--------|
| NFR-017 | The system shall send its direct HTTP requests only to `aur.archlinux.org`, `dl.flathub.org` and the screenshot URLs in Arch's AppStream data. | PLAN |
| NFR-018 | The system shall request screenshots only for the listing whose detail view is open. | PLAN |
| NFR-033 | The system shall request enrichment icons only for listings visible on screen. | PLAN |
| NFR-019 | The system shall send no usage data. | PLAN |
| NFR-020 | [Later] While the user has not enabled opt-in signals, the system shall send no usage data; the setting shall default to disabled. | PLAN |
| NFR-021 | The system shall persist only `aur-reviews.json`, `settings.json`, `aur-reviews.lock` and `settings.lock` in `~/.local/state/aisle/`; `aur-meta-ext.json.gz`, `flathub-<arch>.xml.gz`, `match-index.json`, `fetch-state.json`, `fetch-state.lock` and in-progress `*.part` downloads in `~/.cache/aisle/`; status files, `aisle.sock` and `review-<pkgbase>/` clones in `$XDG_RUNTIME_DIR/aisle/`; and the sibling `<file>.tmp` files specified by contracts §1.1, including those left by an interrupted write. | PLAN |
| NFR-022 | The system shall create `$XDG_RUNTIME_DIR/aisle/` with mode 0700 and status files with mode 0600. | PLAN |
| NFR-023 | The system shall write no keyboard input from the shelf to any file or log. | PLAN |

### 7.5 Compatibility

| ID | Requirement | Status |
|----|------------|--------|
| NFR-024 | The system shall run on Omarchy 4.x on the stable, RC, edge and dev channels. | PLAN |
| NFR-025 | The system shall build and run on x86_64 and aarch64. | PLAN |
| NFR-026 | The system shall build with `qmake6` and `make` against the Qt 6 packages in the user's synced repositories. | IMPL |
| NFR-027 | The system shall use `QGuiApplication` and the Material style with `Material.Dark`. | IMPL |
| NFR-028 | The system's `bin/test` shall run the Qt Test suite with `QT_QPA_PLATFORM=offscreen`. | IMPL |

### 7.6 Cost

| ID | Requirement | Status |
|----|------------|--------|
| NFR-029 | The system shall depend on no paid service and no server operated by the project. | PLAN |
| NFR-030 | The system shall make ≤ 12 full downloads of the AUR dump and ≤ 1 full download of the Flathub catalogue per trailing 24 h per user. | PLAN |
| NFR-031 | The system shall send ≤ 2 AUR git requests per AUR review and ≤ 1 AUR git request per AUR update candidate per update check. | PLAN |

---

## 8. Traceability Matrix

| Slice | Requirement IDs |
|-------|----------------|
| Catalogue and search | UBI-011, UBI-022, UBI-029, UBI-031, UBI-032, UBI-036, EVT-009–EVT-012, EVT-049, STA-007, STA-010, UNW-010, UNW-019, CPX-007, EDG-001–EDG-004, EDG-013–EDG-015, EDG-038, EDG-047, EDG-048, NFR-002, NFR-018 |
| AUR catalogue data and Flathub enrichment | UBI-028, UBI-030, UBI-033–UBI-035, UBI-037, EVT-042, EVT-045–EVT-048, STA-016, STA-017, UNW-033–UNW-038, EDG-045, EDG-046, EDG-049–EDG-052, EDG-054, NFR-032–NFR-034 |
| AUR source, trust and review | UBI-004, UBI-023, UBI-038, EVT-050, EDG-055, EVT-012, EVT-013, EVT-028–EVT-030, EVT-041, STA-004, STA-005, STA-008, UNW-020–UNW-029, CPX-005, CPX-006, EDG-007, EDG-008, EDG-011, EDG-012, EDG-033–EDG-035, EDG-039, NFR-015, NFR-031 |
| Queue and transactions | UBI-003, UBI-005, UBI-009, UBI-020, EVT-006, EVT-016–EVT-022, STA-001, STA-009, UNW-006, UNW-032, CPX-002, CPX-012, EDG-005, EDG-031, EDG-036, EDG-037, NFR-008 |
| Shelf and step runner | UBI-002, UBI-008, UBI-010, UBI-017, EVT-008, EVT-015, EVT-023–EVT-027, STA-002, STA-003, STA-012, UNW-001–UNW-005, UNW-007, CPX-008, EDG-009, EDG-010, EDG-017, EDG-019, EDG-022, EDG-043, EDG-044, NFR-007, NFR-011, NFR-021–NFR-023 |
| Updates | UBI-006, EVT-031–EVT-035, EVT-043, EVT-044, STA-013, UNW-024, UNW-030, UNW-031, CPX-013, CPX-014, EDG-016, EDG-021, EDG-026, EDG-053 |
| Safety (partial upgrades, snapshots) | UBI-006, UBI-007, UBI-019, UBI-021, EVT-021, EVT-035, UNW-006, UNW-007, CPX-001, CPX-004, NFR-009, NFR-010 |
| Theme sync | UBI-012, UBI-013, UBI-024, EVT-001–EVT-004, UNW-011, UNW-012, CPX-009, CPX-010, EDG-020, EDG-030, EDG-032, NFR-003 |
| Language | UBI-014, EVT-005, STA-011, UNW-013, UNW-014, EDG-040 |
| Keyboard and accessibility | UBI-015, UBI-016, EVT-009, EVT-014, EVT-016–EVT-019, STA-010, CPX-001–CPX-003, NFR-012–NFR-016 |
| Companion plugin | UBI-025, EVT-036–EVT-038, STA-014 |
| CLI | EVT-007, EVT-039, EVT-040, EDG-025, EDG-028 |
| Network, rate limits and privacy | STA-006, STA-007, UNW-015, UNW-016, CPX-011, EDG-018, EDG-023–EDG-026, EDG-042, NFR-017–NFR-020, NFR-029, NFR-030 |
| Environment and compatibility | UBI-001, UNW-008, UNW-009, EDG-027, EDG-029, EDG-041, NFR-024–NFR-028 |
| Packaging and licence | UBI-018, UBI-026, UBI-027 |
| Performance | NFR-001–NFR-006 |
| Later | STA-015, NFR-020 |
| Withdrawn | UNW-017, UNW-018, EDG-006 |
