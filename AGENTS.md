# AGENTS.md: Aisle

Aisle is a keyboard-first, theme-aware app store for Omarchy 4.x. It's a standalone C++/Qt Quick app built to Omarchy's own app conventions, plus a thin `omarchy-shell` companion plugin. Every install, removal and update runs through Omarchy's supported helpers inside Aisle's built-in terminal shelf.

This file has two jobs: it tells you **where to find things**, and it sets the **rules every change must follow**. The design documents in `docs/` are the source of truth; this file never overrides them.

---

## 1. Repository map

```text
AGENTS.md               this file
aisle.pro               qmake project
bin/build               qmake6 + make → build/aisle
bin/test                builds and runs the Qt Test suite offscreen
bin/install             makepkg -fsi (installs the package locally)
src/                    flat: all C++ and QML (no subdirectories)
  i18n/<code>.json      translations, compiled into the binary
tests/                  Qt Test sources, fixtures, fakes
plugin/                 companion plugin: manifest.json, AisleWidget.qml
pkgbuild/               PKGBUILD, aisle.desktop, aisle.svg
docs/project.md         brief: intent, glossary, decisions and their evidence
docs/spec.md            requirements in EARS syntax (IDs, status)
docs/contracts.md       schemas, IDs, API endpoints, mappings, errors, lifecycles, external contracts
docs/tasks.md           GENERATED: task breakdown, build order, tests, traceability
scripts/tasks_data.py   source data for docs/tasks.md (edit this, not tasks.md)
scripts/build_tasks.py  generates docs/tasks.md and checks coverage and ordering
```

---

## 2. Router: where to find what

| You need to know… | Read |
|---|---|
| What Aisle is for and what it deliberately won't do | `docs/project.md` §1 Problem statement, §4 Non-goals |
| What a term means (shelf, step, enriched listing, sudo map…) | `docs/project.md` §5 Glossary; `docs/spec.md` Conventions → Defined terms |
| Why a decision was made, and the evidence | `docs/project.md` Technical decisions, Resolved questions |
| What the system must do, exactly | `docs/spec.md` §1–§7 (search by requirement ID) |
| Which task to do next | `docs/tasks.md` §2 (slice order) and §3.2: the first task whose dependencies are all done and whose requirements are still `PLAN` |
| Which tests to write first for a task | `docs/tasks.md` §4.3 |
| When a task counts as done | `docs/tasks.md` §3.1 (every task) and §3.2 (this task) |
| A file format or schema (F1–F9) | `docs/contracts.md` §1.1 |
| An in-memory entity's fields | `docs/contracts.md` §1.2 |
| An ID format (R1–R11) | `docs/contracts.md` §3 |
| A CLI command, backend method or plugin call | `docs/contracts.md` §4 (API-01 to API-31) |
| Exactly how an endpoint gets its data | `docs/contracts.md` §5 (§5.1 catalogue load, §5.2 per endpoint, download gate) |
| An error code, message or retry rule | `docs/contracts.md` §6 |
| Valid state transitions | `docs/contracts.md` §7 |
| How an external tool or service behaves (AUR dump, AUR git, pacman tools, Omarchy helpers, `qmltermwidget`, AppStreamQt, theme files, Hyprland, plugin manifest, notifications, Flathub) | `docs/contracts.md` §8.1–§8.11 |
| Schema migrations, rollback, retention | `docs/contracts.md` §2, §9, §10 |
| Which requirement a test or task covers | `docs/tasks.md` §5 |
| Known risks and decision points | `docs/tasks.md` §6 |

When documents seem to disagree: `docs/spec.md` decides behaviour, `docs/contracts.md` decides interfaces and data, `docs/project.md` explains intent, and `docs/tasks.md` decides order. **If they genuinely conflict, stop and report the conflict; don't pick one silently.**

---

## 3. Workflow

### 3.1 One task at a time

1. Pick the next task (§2 router). Work on **one task per branch and pull request**, named `T<nn>-<short-slug>`. Infrastructure branches use `infra/<slug>`. Green CI runs and GitHub records the red job as skipped.
2. Read the task's row in `docs/tasks.md` §3.2, its tests in §4.3, and every requirement and contract it cites.
3. Follow the test-first protocol (§3.2 below).
4. Meet the Definition of Done (`docs/tasks.md` §3.1). Then stop and report; don't start the next task unasked.
5. Finish slices in order. A slice's exit demonstration (`docs/tasks.md` §2) must work before the next slice starts.

### 3.2 Test-first protocol (mandatory)

Red and green cover the U, P, I, Q and L tests. S tests run in the release VM and M items are signed off in the pull request.

1. **Commit 1: tests only.** Add every U, P, I, Q and L test listed for the task, plus stubs (declarations that return a default or fail with `Q_UNIMPLEMENTED()`) so they compile. No implementation logic.
2. **Prove red.** Run `bin/test` on commit 1. Every listed U, P, I, Q and L test must **fail**. A listed test that passes against stubs is a broken test: fix the test, not the stub.
3. **Commit 2 onwards: implementation** until `bin/test` is fully green, with no skips and no new warnings. Green CI checks that every expected test for the task appears as PASS.
4. **Never weaken a listed test to make it pass.** If a test is wrong, explain why in the pull request and get approval before changing its assertions.
5. **Name tests by ID:** `tst_TST_<task>_<n>_<camelCaseDescription>()`, e.g. `tst_TST_06_3_missingProgramExits127()`.
6. **Property tests** use a seeded `QRandomGenerator`, the stated case count (default 10 000), and always print the seed used. Set `AISLE_PROPERTY_SEED` to an unsigned 32-bit decimal seed to override the fixed default. Nightly CI chooses a random seed. On failure, property tests also print the minimal failing input.
7. **Bug fixes** start with a failing regression test added to the owning task's list (next free number in `scripts/tasks_data.py`).

### 3.3 After a task

- In `docs/spec.md`, change each requirement whose tests all pass from `PLAN` to `IMPL`.
- If behaviour had to differ from `docs/contracts.md` or `docs/spec.md`, amend them in the same pull request and add a row to the contracts Amendment log.
- If tasks or tests changed, edit `scripts/tasks_data.py` and regenerate:
  `python3 -I scripts/build_tasks.py scripts docs/spec.md docs/contracts.md docs/tasks.md`
  It must print `ok`. Never hand-edit `docs/tasks.md`.

### 3.4 Commands

| Command | Does |
|---|---|
| `bin/build` | Build `build/aisle` |
| `bin/test` | Build and run every U, P, I, Q and L test offscreen (`QT_QPA_PLATFORM=offscreen`) |
| `build/aisle open` | Run the GUI |
| `build/aisle search <q> --json` | Exercise the CLI |
| `bin/install` | Build and install the package locally (real system: see §5) |

CI runs `bin/test` in a pinned Arch Linux container with only loopback networking.

Set `QT_FORCE_STDERR_LOGGING=1` when running tests, or QML warnings go to the journal instead of the terminal.

---

## 4. Coding conventions

### 4.1 Stack and structure (Omarchy app conventions)

- **C++ and Qt Quick, qmake only.** `qmake6` + `make` into one binary. No CMake, no build directories or generated files committed.
- **Flat `src/`.** No subdirectories except `src/i18n/`.
- **C++ owns logic; QML owns layout and keys.** State, files, processes and anything that can fail live in C++ `QObject`s: `Q_PROPERTY … NOTIFY` for state, `Q_INVOKABLE` for actions, exposed with `engine.rootContext()->setContextProperty("backend", &backend)`. QML contains no business logic.
- **`QGuiApplication`, never `QApplication`.** Call `app.setDesktopFileName("aisle")`.
- **Material style, `Material.Dark`, theme accent as `Material.accent`.** Every radius uses `theme.radius`; small elements `Math.min(4, theme.radius)`; set `Material.roundedScale: theme.radius`. Only true circles keep a fixed radius.
- **Every key binding is a `Shortcut` with `context: Qt.ApplicationShortcut`,** registered in the action inventory so it appears in the `?` overlay.
- **Open/save dialogs go through the xdg-desktop-portal FileChooser**, never `QFileDialog` (Omacut's `portalfilepicker` pattern, attribution kept).

### 4.2 Seams and dependencies

- **Everything external goes through an injectable seam:** `Paths` (HOME, XDG dirs), `Clock`, `ProcessRunner`, `HttpClient`. Unit tests use `TempHome`, `ManualClock`, `FakeProcessRunner` and `FakeHttpServer`.
- **`HttpClient` owns Aisle's direct HTTP requests.** `QNetworkAccessManager` appears only in `httpclient.cpp`. Direct HTTP is limited to `aur.archlinux.org`, `dl.flathub.org` and screenshot URLs in Arch's AppStream data. Run the documented `git` and `checkupdates` commands through `ProcessRunner`; their own network requests follow the contracts.
- **Processes run with argv vectors only.** Never build a shell command string, never `sh -c`, never `system()`. Separator bytes (U+001F, U+001E) go into argv raw.
- **Validate before use.** Every package name passes `isValidPackageName` before it reaches any argv or URL.

### 4.3 Data and files

- **Atomic writes only:** `AtomicFile` (temp file, `fsync`, `rename`), mode 0600, directories 0700. Shared files are written under `FileLock`.
- **Aisle writes only the files `docs/spec.md` NFR-021 lists.** Never write under `~/.config/omarchy/` or `~/.local/state/omarchy/` (read only).
- **Shelf content stays in memory.** Never log or persist anything typed into the shelf.
- **Versioned JSON** (`schema_version`) for every persisted file; migrations follow `docs/contracts.md` §2.

### 4.4 Behaviour rules that are easy to break

- Installs, removals and updates go **only** through `omarchy-pkg-add-curated`, `omarchy-pkg-aur-add`, `omarchy-pkg-drop` and `omarchy update`, run by `aisle step` inside the shelf.
- Aisle never runs `pacman -S/-U/-R/-y/-u`, `yay`, `sudo`, `pkexec`, `snapper`, `limine-snapper-sync` or `appstreamcli compose` itself, and never creates snapshots.
- Aisle sends **no AUR RPC requests**. AUR metadata comes only from the metadata dump; AUR files only from AUR git.
- The step runner unsets `OMARCHY_PKG_DEFER`, `OMARCHY_PKG_QUEUE_FILE` and `OMARCHY_UPDATE_UNATTENDED` before running anything.
- Partial upgrades are impossible by construction: never refresh sync databases outside `omarchy update`.

### 4.5 Errors, strings and accessibility

- **Errors use the §6 codes** in `docs/contracts.md`, with the documented messages and retry rules. A missing tool, file or permission is shown in the window; never work around it silently.
- **Every visible string** goes through `qsTr` / `tr`, with `%1` placeholders filled by `.arg()` and plurals as `qsTr("%n items", "", count)`. Numbers and dates go through `Qt.locale()`. Brand names, units and key names stay untranslated.
- **Every interactive control** has an `Accessible.name` and a visible focus indicator. Status is never conveyed by colour alone.

### 4.6 Qt Quick traps

- Don't name a component file after a Qt Quick type (`ItemView.qml` fails); prefix it (`PlacedItem.qml`).
- A `MouseArea` inside a `ListView` or `Flickable` needs `preventStealing: true`.
- `ListView` pins delegates to `x: 0`; centre content inside a full-width `Item`.
- Every file that sets a `Material.*` attached property imports `QtQuick.Controls.Material`.
- A Material `TextField` floats its `placeholderText` as the label; don't add a separate label.
- `font.pixelSize` is an int; standard keys go in `sequences: [StandardKey.Undo]`.

### 4.7 Style

- **Comments explain why**, in full sentences.
- **Commit messages are short and imperative** ("Run steps in the shelf"), one logical change each.
- **Pull request description:** task ID, the tests added, red-then-green evidence (test output for commit 1 and the final commit), and any spec or contract amendments.

---

## 5. Safety rules for agents

- **Never run package operations on the real machine.** Don't run `bin/install`, `omarchy update`, `omarchy-pkg-*`, `pacman` (other than read-only `-Q`), `yay` or `sudo` outside a disposable VM. U, P, I, Q and L tests use fakes; S tests run only in the VM release pipeline.
- **Never touch the user's Omarchy configuration or state** (`~/.config/omarchy/`, `~/.local/state/omarchy/`), even in tests: tests use `TempHome`.
- **Don't hit real network services from `bin/test`.** Use `FakeHttpServer` and recorded fixtures. Large fixtures (the full AUR dump) are optional and gated behind an environment variable.
- **Verify external facts at the source.** Before relying on how an external tool, API or file format behaves, check its current source code or official documentation, not memory. `docs/contracts.md` records what was verified and against which version (Omarchy `quattro` @ `cafb698`, AppStream @ `ad0ed08`, `pacman-contrib` @ `f417494`). If the source has changed, update the contract before the code.
- **Don't widen scope.** Rows marked `[Later]` or `WITHDRAWN` in `docs/spec.md` are not to be implemented.

---

## 6. Open decisions to watch

Read `docs/tasks.md` §6 before starting a slice. The ones that can change the design:

- **RK-01 (S01):** if TST-06.8 shows a step can't survive the GUI exiting, switch the step runner to an inner PTY relay, then amend the contracts, before S03.
- **RK-02 (S01):** if `qmltermwidget` doesn't behave as `docs/contracts.md` §8.5 says, amend §8.5 before S03.
- **RK-05 (before S11):** Flathub's terms for automated downloads and image hotlinking must be confirmed.
