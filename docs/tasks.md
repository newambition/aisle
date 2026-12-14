# Implementation Tasks: Test-First Sequencing

> Inputs: `project.md`, `spec.md`, `contracts.md` (28 Nov 2026).
> 58 tasks in 17 vertical slices; 281 tests; 241 in-scope requirements, each covered by at least one test.
> Generated from structured data and checked for coverage, dependency order and contract references before writing.

---

## 1. Work breakdown by module

| Module | Name | Files and scope | Tasks |
|---|---|---|---|
| M01 | Build and test harness | `aisle.pro`, `bin/build`, `bin/test`, `bin/install`, `tests/`, shared fakes (`FakeProcessRunner`, `FakeHttpServer`, `ManualClock`, `TempHome`) | T01, T02 |
| M02 | Core | `resourceids.{h,cpp}` (R1–R11, package names), `errors.{h,cpp}` (§6), `atomicfile.{h,cpp}`, `filelock.{h,cpp}`, `seams.h` (Paths, Clock, ProcessRunner) | T03, T04, T05 |
| M03 | Step runner | `steprunner.{h,cpp}`: `aisle step` (API-05) | T06 |
| M04 | Shelf | `shelf.{h,cpp}`, `Shelf.qml`: `QMLTermSession` wrapper, status-file watcher | T07, T08, T09 |
| M05 | Transactions | `queue.{h,cpp}`, `planner.{h,cpp}`, `transaction.{h,cpp}`, `engine.{h,cpp}` | T10, T16, T17, T18 |
| M06 | pacman adapters | `pacman.{h,cpp}`: `expac`, `pacman -Q*`, `checkupdates`, `vercmp`, `db.lck` | T11, T27 |
| M07 | Catalogue and search | `appstream.{h,cpp}`, `catalogue.{h,cpp}`, `search.{h,cpp}` | T12, T13, T14 |
| M08 | Theme and language | `theme.{h,cpp}`, `translator.{h,cpp}` | T22, T23, T24 |
| M09 | Interface | `Main.qml` and components, keyboard map, overlay, quit flows, accessibility | T19, T20, T25, T26 |
| M10 | Updates | `updates.{h,cpp}`: UpdateSet, Update all | T28, T29, T41, T42 |
| M11 | Network and downloads | `httpclient.{h,cpp}` (the only direct HTTP path), `fetchstate.{h,cpp}` (F2), `downloadgate.{h,cpp}` | T30, T31, T32 |
| M12 | AUR catalogue | `settings.{h,cpp}` (F9), `aurdump.{h,cpp}` (F6), `trust.{h,cpp}` | T33, T34, T35, T36 |
| M13 | AUR review | `aurgit.{h,cpp}`, `reviewstore.{h,cpp}` (F1), `review.{h,cpp}` | T37, T38, T39, T40 |
| M14 | Flathub enrichment | `normalise.{h,cpp}`, `flathub.{h,cpp}` (F7), `matcher.{h,cpp}` (F8) | T43, T44, T45, T46 |
| M15 | Process interfaces | `cli.{h,cpp}`, `singleinstance.{h,cpp}` (F4), `environment.{h,cpp}` (API-24), `notify.{h,cpp}`, startup cleanup | T15, T21, T47, T48, T49 |
| M16 | Companion plugin | `plugin/manifest.json`, `plugin/AisleWidget.qml` | T50 |
| M17 | Packaging and release | `pkgbuild/PKGBUILD`, `aisle.desktop`, `aisle.svg`, `LICENSE`, release to `omacom/omarchy-pkgs` | T52 |
| M18 | Verification suites | Command audit, network audit, file-system audit, performance, accessibility, compatibility | T53, T54, T55, T56, T57, T58 |
| M19 | Translations | `src/i18n/<code>.json`, translated desktop entry | T51 |

All C++ lives in a flat `src/`, per Omarchy's app conventions. C++ owns logic and processes; QML owns layout and keys only. Every process, clock, path and network call goes through an injectable seam (T02), so unit tests never touch the real system.

---

## 2. Vertical slice build order

Slices run in this order. Each slice ends in something demonstrable and is merged before the next begins. Tasks inside a slice may proceed in parallel where their dependencies allow.

| Order | Slice | Tasks | Depends on slices | Exit demonstration |
|---|---|---|---|---|
| 0 | **S00** Foundations | T01, T02, T03, T04, T05 | — | `bin/test` runs an offscreen Qt Test suite; core utilities exist with their tests. |
| 1 | **S01** Step execution (risk first) | T06, T07, T08, T09, T10 | S00 | A command runs in `qmltermwidget` through `aisle step`, takes keyboard input, and reports its exit code; UNW-007 is proven or the fallback chosen. |
| 2 | **S02** Repo catalogue, read only | T11, T12, T13, T14, T15 | S00 | `aisle search firefox --json` returns ranked repo listings with AppStream data. |
| 3 | **S03** Repo install and remove, end to end | T16, T17, T18, T19, T20, T21 | S00, S01, S02 | In the GUI: search → queue → confirm → install or remove a repo package in the shelf → state refreshed. |
| 4 | **S04** Theme and language | T22, T23, T24, T25 | S00, S03 | The window follows theme and language switches live, including mid-transaction. |
| 5 | **S05** Keyboard, quit and accessibility | T26 | S04 | Every action works from the keyboard and appears in the `?` overlay; quit flows protect running steps. |
| 6 | **S06** Repo updates | T27, T28, T29 | S01, S02, S03 | The Updates tab lists repo updates and runs `omarchy update` in the shelf. |
| 7 | **S07** Download infrastructure | T30, T31, T32 | S00, S02 | Conditional, budgeted, atomic downloads against a fake HTTP server. |
| 8 | **S08** AUR catalogue | T33, T34, T35, T36 | S00, S03, S07 | With the AUR toggle on, AUR packages appear in search with trust signals; the toggle persists. |
| 9 | **S09** AUR review and install | T37, T38, T39, T40 | S00, S03, S07 | An AUR package is reviewed, installed through `omarchy-pkg-aur-add`, and its baseline recorded. |
| 10 | **S10** AUR updates | T41, T42 | S06, S08, S09 | AUR updates are detected locally, unreviewed changes block Update all, and diffs are reviewed. |
| 11 | **S11** Flathub enrichment | T43, T44, T45, T46 | S00, S02, S07, S08 | Matched AUR listings show Flathub icons and screenshots with attribution. |
| 12 | **S12** Process interfaces | T47, T48, T49 | S02, S03, S08, S09, S10 | Single instance, complete CLI, environment checks and startup cleanup. |
| 13 | **S13** Companion plugin | T50 | S12 | The plugin installs or opens Aisle and shows the update badge. |
| 14 | **S14** Translations | T51 | S04 | Every Omarchy language has a translation file and the desktop entry is translated. |
| 15 | **S15** Packaging and release | T52 | S13, S14 | `bin/install` produces a package that passes inspection on x86_64 and aarch64. |
| 16 | **S16** Release verification | T53, T54, T55, T56, T57, T58 | S15 | All audits, performance, accessibility and compatibility suites pass on the reference machine and VMs. |

**Why this order:**
- **Risk first.** S01 proves the two unverified foundations, running steps inside `qmltermwidget` and surviving a GUI crash (UNW-007), before anything builds on them.
- **The first user-visible slice is read-only** (S02, `aisle search` on the command line), so the catalogue can be reviewed without any system changes.
- **Repo before AUR.** S03–S06 deliver a complete store for repository packages; the AUR work (S07–S11) adds a source without changing the transaction path.
- **Verification last but continuous.** S16's audits need the packaged app, but every earlier task already has its own tests.

**Task dependency graph** (each task lists its prerequisites; none points forward in the order above):

| Task | Depends on |
|---|---|
| T01 | — |
| T02 | T01 |
| T03 | T01 |
| T04 | T02 |
| T05 | T01 |
| T06 | T03, T04 |
| T07 | T03 |
| T08 | T06, T07 |
| T09 | T08 |
| T10 | T05 |
| T11 | T02, T03 |
| T12 | T02 |
| T13 | T11, T12 |
| T14 | T13 |
| T15 | T05, T14 |
| T16 | T03, T10 |
| T17 | T16 |
| T18 | T08, T17 |
| T19 | T14, T15 |
| T20 | T18, T19 |
| T21 | T07, T18 |
| T22 | T02 |
| T23 | T22 |
| T24 | T02 |
| T25 | T20, T23, T24 |
| T26 | T25 |
| T27 | T11 |
| T28 | T27, T10 |
| T29 | T28, T18 |
| T30 | T04 |
| T31 | T30, T02 |
| T32 | T31, T13 |
| T33 | T04 |
| T34 | T31 |
| T35 | T34 |
| T36 | T33, T35, T19, T32 |
| T37 | T31, T03 |
| T38 | T04 |
| T39 | T37, T38, T16 |
| T40 | T39, T18 |
| T41 | T34, T37, T28 |
| T42 | T41, T29, T39 |
| T43 | T01 |
| T44 | T31, T12 |
| T45 | T43, T44, T34 |
| T46 | T45, T36 |
| T47 | T19 |
| T48 | T15, T36, T41 |
| T49 | T21, T33, T38 |
| T50 | T47, T48 |
| T51 | T24 |
| T52 | T50, T51 |
| T53 | T52 |
| T54 | T52 |
| T55 | T52 |
| T56 | T52 |
| T57 | T52 |
| T58 | T52 |

---

## 3. Task-level Definition of Done

### 3.1 Applies to every task

A task is done only when all of these hold:

1. **Tests came first.** Every U, P, I, Q and L test listed for the task in §4 was committed in a commit that contains no implementation, and CI on that commit shows each of them failing (§4.1).
2. **Everything is green.** `bin/test` passes offscreen with zero failures and zero skipped tests, and with no new compiler or QML warnings (`QT_FORCE_STDERR_LOGGING=1`).
3. **The task's specific outcome holds** (the "Done when" column below).
4. **Contracts match.** Any behaviour that differs from `contracts.md` is fixed in code, or amended in `contracts.md` and `spec.md` in the same pull request.
5. **Requirements move to `IMPL`.** In `spec.md`, each requirement whose every listed test now passes changes status from `PLAN` to `IMPL`.
6. **Conventions hold.** Visible strings go through `qsTr`/`tr`; new shortcuts appear in the `?` overlay and the README table; comments explain why, in full sentences; commit messages are short and imperative.
7. **The traceability check passes** (`scripts/build_tasks.py` regenerates this file with no errors).
8. **Review.** One reviewer has approved the pull request against the checklist in §4.1.

### 3.2 Task-specific completion

| Task | Title | Module | Slice | Contracts | Done when |
|---|---|---|---|---|---|
| T01 | Scaffold the project to Omarchy app conventions | M01 | S00 | R9 | `bin/build` produces `build/aisle`; `bin/test` builds and runs `tests/aisle_tests` offscreen; `LICENSE` is GPL-2.0-or-later; flat `src/` as in `project.md`. |
| T02 | Build shared test doubles and injectable seams | M01 | S00 | §5, §8.3 | `Paths` (overridable HOME, XDG_RUNTIME_DIR, cache, state), `Clock`, `ProcessRunner`, `HttpClient` interfaces exist; fakes are used by later tasks; `HttpClient` is the only class allowed to create `QNetworkAccessManager`. |
| T03 | Validate package names and resource IDs | M02 | S00 | R1, R2, R3, R4, R5, R6, R7, R8, R10 | `isValidPackageName`, parse/format functions for R1–R8 and R10 with round-trip guarantees. |
| T04 | Write files atomically and lock them | M02 | S00 | §1.1, MIG-001, MIG-004 | `AtomicFile::write` (temp + `fsync` + `rename`, mode 0600) and `FileLock` (exclusive `flock`) used by every state, cache and status writer. |
| T05 | Implement the error model | M02 | S00 | §6 | Every code in §6 exists with its message template, retryability and `retry_after_s` rule; envelope serialiser; CLI exit-code mapping. |
| T06 | Build the step runner (`aisle step`) | M03 | S01 | API-05, F3, §8.4 | `aisle step --status <file> -- argv…` behaves exactly as API-05; runs before any `QGuiApplication` is created. |
| T07 | Parse and validate status files | M04 | S01 | F3 | `parseStatusFile` returns `exit`, `signal` or invalid per the spec's "valid status file". |
| T08 | Run steps in the shelf and collect results | M04 | S01 | API-13, §8.5, F3, R6 | `ShelfSession` starts `QMLTermSession` with `shellProgram=/usr/bin/aisle` (test build path) and the API-05 args, watches the status directory, and reports results. |
| T09 | Handle shelf input, scrollback and privacy | M04 | S01 | API-13, §8.5 | Keyboard input reaches the child; scrollback is capped and memory-only; no step timeout. |
| T10 | Implement step and transaction state machines | M05 | S01 | §7.2, §7.3 | Pure state machines with the §7.2/§7.3 transition tables; illegal transitions are rejected. |
| T11 | Read pacman state | M06 | S02 | §5.1, §8.3, X1, X2, X9 | Adapters for `expac -S`/`-Q` (FS/LS separators as raw argv bytes), `pacman -Qq`, `pacman -Qmq` and the `db.lck` check. |
| T12 | Load Arch AppStream data | M07 | S02 | §5.1, §8.6, X3, X12 | `AppStreamSource` wraps `AppStream::Pool` with the three flags and exposes rich components. |
| T13 | Assemble repo listings | M07 | S02 | §5.1, §1.2, R2 | Rich and basic listings built per §5.1 steps 1–6 and 11. |
| T14 | Search and rank | M07 | S02 | API-02, API-07, §5.2 | `Search::query` implements the §5.2 API-02/API-07 rules for any listing set. |
| T15 | Ship `aisle search` (repo only) | M15 | S02 | API-02, §6 | `aisle search <q> [--json]` prints API-02 output for repo listings. |
| T16 | Build the queue | M05 | S03 | API-09, API-10, API-11, §7.1, R3 | Queue with add/replace/undo/redo/capacity per API-09–API-11. |
| T17 | Plan transactions and run pre-checks | M05 | S03 | API-12, §8.4, R4 | `Planner::plan` produces the API-12 TransactionPlan, using the sudo map, with pre-checks in the documented order. |
| T18 | Run transactions (engine) | M05 | S03 | API-13, §7.2, §8.10 | `Engine::start` executes a plan through `ShelfSession` with every API-13 rule; uses a fake shelf in tests. |
| T19 | Build the window: search, list and detail | M09 | S03 | API-07, API-08 | `Main.qml` with search field, results list and detail view bound to `backend`. |
| T20 | Add queue, confirmation and shelf to the window | M09 | S03 | API-09, API-12, API-13 | Space queues, Enter confirms, the confirmation shows exact argv, and the shelf shows progress. |
| T21 | Report leftover outcomes and clean up at start | M15 | S03 | API-25, API-26, §10 | Startup lists leftover status files, shows outcomes, deletes them on dismissal; removes stale F5 clones and `.part` files. |
| T22 | Read the theme accent and corner radius | M08 | S04 | API-22, §8.7, §8.8 | `Theme::read` returns accent/radius/fallback per API-22. |
| T23 | Follow theme switches live | M08 | S04 | API-22, §7.8 | Parent-directory watcher with generation check, retries and re-arming; focus re-read. |
| T24 | Follow the language live | M08 | S04 | API-23 | `Translator` reads `~/.config/omarchy/language`, loads JSON translations, applies RTL and retranslates live. |
| T25 | Apply theme and language to the interface | M09 | S04 | API-22, API-23 | Material accent and every radius bound to `theme`; theme and language changes during a transaction keep the shelf. |
| T26 | Complete the keyboard map, overlay, quit flows and accessibility | M09 | S05 | API-20, API-21 | `actions.json` action inventory; every action has a shortcut and overlay entry; quit flows per CPX-001–004; focus indicator and accessible names everywhere. |
| T27 | Read pending repo updates and compare versions | M06 | S06 | §8.3, X10 | `checkupdates --nocolor` adapter with 120 s timeout; `vercmp` adapter. |
| T28 | Build the UpdateSet with caching and throttling | M10 | S06 | API-17, §7.5 | Repo part of API-17 with the 15 min cache and 60 s manual throttle. |
| T29 | Plan and run Update all (repo) | M10 | S06 | API-18, §8.4 | Update all produces one step `["omarchy","update"]` and runs it through the engine. |
| T30 | Store fetch state and enforce the download budget | M11 | S07 | F2, MIG-003, §5 | `FetchState` (F2) with pruning, budget, per-host suspension, locking and corruption handling. |
| T31 | Build the download gate | M11 | S07 | §5, F6, F7, §7.6 | `DownloadGate::fetch` implements the six gate steps against `FakeHttpServer`. |
| T32 | Track online state and serve offline | M11 | S07 | API-24 | `online` per the spec definition; offline serving rules. |
| T33 | Persist the AUR toggle | M12 | S08 | F9, MIG-006, API-19 | `Settings` (F9) load/save with defaults and corruption handling. |
| T34 | Parse and validate the AUR dump | M12 | S08 | F6, §8.1, §5.1 | `AurDump::load` inflates and validates F6 and builds AUR Packages and AurMeta. |
| T35 | Compute trust signals and the browse filter | M12 | S08 | API-03, §5.2 | Pure functions for the four trust signals and `browse_hidden`. |
| T36 | Put AUR packages in search, detail and the toggle | M12 | S08 | API-02, API-07, API-08, API-19, API-31, API-01 | AUR packages flow through search, detail and the toggle with the refresh rules at start and on enable. |
| T37 | Talk to AUR git | M13 | S09 | §8.2, F5 | `AurGit` with `lsRemote`, `shallowClone`, `rawDiff`, `plainFile`, 10 s timeouts, validated pkgbase in every URL. |
| T38 | Store review baselines | M13 | S09 | F1, MIG-002, §10 | `ReviewStore` (F1) with locking, pruning and corruption handling. |
| T39 | Run the review flow | M13 | S09 | API-14, API-15, API-16, §7.4 | Review open/accept/skip per API-14–API-16, wired to the queue. |
| T40 | Install AUR packages end to end | M13 | S09 | API-13, F1, §8.4 | Reviewed AUR installs run through `omarchy-pkg-aur-add`; F1 and the pool update afterwards. |
| T41 | Detect AUR updates locally | M10 | S10 | API-17, API-04, §8.3 | AUR part of API-17: dump versions vs installed via `vercmp`, `ls-remote` per candidate, reviewed flag. |
| T42 | Gate Update all on AUR reviews | M10 | S10 | API-18 | Update all refreshes the dump when due, re-checks HEADs, and blocks on unreviewed changes. |
| T43 | Normalise URLs and names | M14 | S11 | §5.1 | `normaliseUrl`, `normaliseName`, `nameSimilar` per the spec definitions. |
| T44 | Fetch and parse the Flathub catalogue | M14 | S11 | F7, §8.11, §8.6, API-01, API-19 | Architecture-specific download through the gate and `AppStream::Metadata` parsing. |
| T45 | Match AUR packages to Flathub apps | M14 | S11 | F8, MIG-005, §5.1, §7.7 | Tier 1/Tier 2 matching with ambiguity rules, F8 reuse/rebuild, background build. |
| T46 | Show enriched listings | M14 | S11 | API-07, API-08, §1.2 | Enriched listings with attribution; assets loaded lazily; unmatched packages stay basic. |
| T47 | Enforce a single instance | M15 | S12 | API-01, API-06, F4 | `aisle open` raises an existing window or starts one; stale sockets are removed. |
| T48 | Complete the CLI | M15 | S12 | API-03, API-04, §6 | `aisle info` and `aisle updates` with JSON output and error envelopes. |
| T49 | Report the environment and refresh installed state | M15 | S12 | API-24, §10 | API-24 property; focus re-reads installed state; startup retention rules. |
| T50 | Build the companion plugin | M16 | S13 | API-27, API-28, API-29, API-30, §8.9 | Manifest validates; widget installs or opens Aisle and shows the update badge. |
| T51 | Ship translations | M19 | S14 | API-23 | A JSON translation file for every language Omarchy offers; translated `Name`/`Comment` in `aisle.desktop`. |
| T52 | Package and release | M17 | S15 | R9, §8.9 | `pkgbuild/PKGBUILD`, desktop file and icon; `bin/install` installs; release tagged; PR to `omacom/omarchy-pkgs`. |
| T53 | Run the command audit | M18 | S16 | §8.3, §8.4 | Release suite runs in a VM with shims for `pacman`, `yay`, `sudo`, `pkexec`, `snapper`, `limine-snapper-sync`, `omarchy-snapshot` and `appstreamcli` that log every invocation with its parent process. |
| T54 | Run the network audit | M18 | S16 | §8.1, §8.2, §8.11 | Release suite with `HttpClient` logging plus a firewall egress log. |
| T55 | Run the file-system audit | M18 | S16 | §1.1, §10 | Release suite with a before/after snapshot of HOME and `XDG_RUNTIME_DIR`. |
| T56 | Run the performance suite | M18 | S16 | §5.1 | Measured on the reference machine and recorded in the release notes. |
| T57 | Run accessibility and usability checks | M18 | S16 | API-20 | Audit report plus a five-person usability session. |
| T58 | Run the compatibility matrix | M18 | S16 | §8.4, §8.7 | Release suite passes on Omarchy 4.x stable, RC, edge and dev VMs, x86_64 and aarch64. |

---

## 4. Test-First directives

### 4.1 Rules (every task)

1. **Red before green.** Each task pull request has at least two commits. Commit 1 adds the task’s U, P, I, Q and L tests from §4.3, plus stubs (declarations returning a default or `Q_UNIMPLEMENTED()` failure) so the tests compile. CI's `red` job checks out commit 1 and requires exactly those tests to **fail**. The green job requires each of them to pass.
2. **No implementation before its test.** Commit 1 may not contain implementation logic. Later commits may not change a listed test's assertions without a reviewer-approved note explaining why.
3. **Names carry IDs.** Qt Test functions are named `tst_<test id>_<description>`, e.g. `tst_TST_06_3_missingProgramExits127()`, so CI results map to this file automatically.
4. **Property tests.** They use a seeded `QRandomGenerator`, run the stated case count (default 10 000), and print the seed and the minimal failing input on failure. CI uses a fixed seed; a nightly job uses a random one and files any failing seed as a regression test.
5. **No real system in unit tests.** U, P and most I tests use `TempHome`, `ManualClock`, `FakeProcessRunner` and `FakeHttpServer`. Only S tests touch a real Omarchy system, and only in a disposable VM.
6. **Bugs follow Prove-It.** A bug fix starts with a failing test reproducing it, added to the owning task's list with the next free number.
7. **Static and manual checks count.** L tests run in `bin/test`. M items are recorded as signed-off checklists in the pull request and block merge like failing tests.
8. **Reviewer checklist.** The automated task tests were red on commit 1; each test asserts the behaviour its requirement states, including boundaries; no test depends on wall-clock time, network or test order; `bin/test` is green.

### 4.2 Test kinds

| Kind | Meaning | Runs in |
|---|---|---|
| U | Unit: one class or function with fakes | `bin/test` |
| P | Property: generated inputs, stated invariant, seeded | `bin/test` |
| I | Integration: real processes and files inside `TempHome`, fake network | `bin/test` |
| Q | QML harness: loads `qrc:/Main.qml` (or a component) offscreen, drives keys, inspects state and `grabWindow()` | `bin/test` |
| L | Lint/static: source or package inspection script | `bin/test` |
| S | System: disposable Omarchy 4.x VM with command shims and egress logging | release pipeline |
| M | Manual or analysis: signed-off checklist or study | pull request |

### 4.3 Tests to write before each task's implementation

#### S00 Foundations

**T01 Scaffold the project to Omarchy app conventions**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-01.1 | I | `bin/test` exits non-zero when a sentinel failing test is present and 0 when it is removed | — (enabler) |
| TST-01.2 | I | `bin/test` exports `QT_QPA_PLATFORM=offscreen` to the test binary (test reads the variable) | NFR-028 |
| TST-01.3 | I | `bin/build` runs only `qmake6` and `make` (build log inspected) and produces `build/aisle` | NFR-026 |
| TST-01.4 | U | `main` creates a `QGuiApplication` (not `QApplication`), calls `setDesktopFileName("aisle")` and sets the Material style with `Material.Dark` | NFR-027 |

**T02 Build shared test doubles and injectable seams**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-02.1 | U | `FakeProcessRunner` returns scripted stdout/stderr/exit and records argv exactly | — (enabler) |
| TST-02.2 | U | `FakeHttpServer` serves scripted status codes, headers, bodies, delays and truncated bodies on localhost | — (enabler) |
| TST-02.3 | U | `ManualClock` advances only when told; `TempHome` creates isolated HOME/XDG roots and cleans them up | — (enabler) |
| TST-02.4 | L | Static check: `QNetworkAccessManager` appears only in `httpclient.cpp` | NFR-017 |

**T03 Validate package names and resource IDs**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-03.1 | P | 10 000 generated valid names (first char from `[A-Za-z0-9@_+]`, rest from `[A-Za-z0-9@._+-]`, length 1–255) are accepted | UBI-009 |
| TST-03.2 | P | 10 000 mutations are rejected: leading `-` or `.`, length 256, inserted space, `/`, `;`, NUL, non-ASCII | UBI-009, UNW-032, EDG-036, EDG-037 |
| TST-03.3 | P | R1, R3, R4 and R5 format → parse round-trip is the identity for generated values | — (enabler) |
| TST-03.4 | U | R4 generation matches `^tx-\d{8}T\d{6}Z-[0-9a-f]{4}$` and uses UTC from `Clock` | — (enabler) |
| TST-03.5 | U | R10 rejects IDs starting with `omarchy.` | — (enabler) |

**T04 Write files atomically and lock them**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-04.1 | I | After a write, the target has mode 0600, the content is complete, and no `.tmp` file remains | NFR-011 |
| TST-04.2 | I | A child process killed with SIGKILL mid-write leaves the previous target content intact | NFR-011 |
| TST-04.3 | I | Two processes contending for the same `FileLock` never hold it at once (1 000 iterations) | EDG-025 |
| TST-04.4 | I | Directory creation helper creates 0700 directories and rejects an existing directory with another owner or mode | NFR-022 |

**T05 Implement the error model**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-05.1 | U | Table test: each §6 code has the documented retryable value and message placeholders | — (enabler) |
| TST-05.2 | U | Envelope serialises to `{"error":{code,message,retryable,retry_after_s,details}}` and parses back | EVT-040 |
| TST-05.3 | U | Every `E_*` maps to CLI exit 1; every `W_*` leaves the exit code unchanged | EVT-039 |
| TST-05.4 | U | An error marked after user action serialises with `retryable: false` and a null delay | EVT-040 |
| TST-05.5 | U | The §6 rule-based delays track `ManualClock` as integer seconds remaining | EVT-040 |
| TST-05.6 | U | Both `W_*` warnings are rejected by the error-envelope serialiser and parser | EVT-040 |

#### S01 Step execution (risk first)

**T06 Build the step runner (`aisle step`)**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-06.1 | I | Child exit codes 0, 1 and 42 are written as `{"exit":n}` and returned as the runner's exit code | — (enabler) |
| TST-06.2 | I | Child killed by SIGTERM → `{"signal":15}`, runner exits 143 | — (enabler) |
| TST-06.3 | I | Nonexistent program → `{"exit":127}` | UNW-004 |
| TST-06.4 | I | With `OMARCHY_PKG_DEFER`, `OMARCHY_PKG_QUEUE_FILE` and `OMARCHY_UPDATE_UNATTENDED` set, the child's environment contains none of them | EVT-027 |
| TST-06.5 | P | 1 000 generated argv vectors (spaces, quotes, `$`, `;`, newlines, globs) reach the child byte-for-byte | UBI-008 |
| TST-06.6 | I | Status file has mode 0600 inside a 0700 directory and is written via rename (no partial file observed by a concurrent reader) | NFR-022, NFR-011 |
| TST-06.7 | I | Child runs with the invoking user's UID | UBI-020 |
| TST-06.8 | I | Runner in a PTY: closing the PTY master (SIGHUP) while the child sleeps 2 s → child completes and the status file is written | UNW-007, EDG-043 |
| TST-06.9 | U | Step mode never constructs `QGuiApplication` (instance check after a run) | — (enabler) |

**T07 Parse and validate status files**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-07.1 | P | All `{"exit":0..255}` and `{"signal":1..64}` are valid | EVT-023 |
| TST-07.2 | P | 10 000 generated invalid documents are rejected: both keys, extra key, out of range, non-integer, non-object, truncated JSON, empty file | UNW-003 |

**T08 Run steps in the shelf and collect results**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-08.1 | Q | Running `/bin/true` yields result `exit 0`; `/bin/false` yields `exit 1` | EVT-023, UBI-002 |
| TST-08.2 | Q | The shelf shows `$ <argv>` as its first line before child output | UBI-010 |
| TST-08.3 | Q | Killing the step runner with SIGKILL (no status file) → `ended_unexpectedly` 5 s after `finished()` (ManualClock) | UNW-002 |
| TST-08.4 | Q | A status file appearing 4.9 s after `finished()` is recorded as the result | EDG-019 |
| TST-08.5 | Q | An invalid status file → `ended_unexpectedly` and its path shown | UNW-003 |

**T09 Handle shelf input, scrollback and privacy**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-09.1 | Q | A child that reads a line from its TTY and echoes its length receives keys typed into the shelf | STA-002 |
| TST-09.2 | Q | Writing 10 001 lines leaves exactly the last 10 000 in the shelf | EDG-009 |
| TST-09.3 | Q | After typing a secret into a no-echo prompt, no file under `TempHome` or `/tmp` contains it (recursive grep) | UBI-017, NFR-023 |
| TST-09.4 | Q | A step waiting on input is still `running` after the ManualClock advances 24 h | EDG-022 |

**T10 Implement step and transaction state machines**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-10.1 | P | 10 000 random event sequences only ever take transitions listed in §7.2/§7.3 | — (enabler) |
| TST-10.2 | P | Every started step ends in exactly one terminal state with a recorded result or `ended_unexpectedly` | NFR-007 |
| TST-10.3 | U | Step 2 of 3 fails → step 3 `skipped`, transaction `failed` | UNW-001, EDG-044 |
| TST-10.4 | U | All steps `exit 0` → each next step starts, transaction `succeeded` | EVT-024, EVT-025 |
| TST-10.5 | U | A step for an already-installed package exiting 0 is `succeeded` | EDG-031 |
| TST-10.6 | U | A one-step transaction reports progress "1 of 1" | EDG-010, STA-003 |
| TST-10.7 | U | Starting a second transaction while one is `running` is rejected with `E_TX_RUNNING` | STA-001 |

#### S02 Repo catalogue, read only

**T11 Read pacman state**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-11.1 | U | Golden `expac -S` fixtures (captured on Omarchy) parse into Packages: empty fields, multi-value lists, epochs, all four repos | — (enabler) |
| TST-11.2 | U | `%r` maps `omarchy` → Omarchy repo and `core`/`extra`/`multilib` → Repo | UBI-011 |
| TST-11.3 | U | Recorded argv contains the raw U+001F/U+001E bytes and no shell (`sh -c` never used) | UBI-008 |
| TST-11.4 | U | `db.lck` present/absent is reported correctly | UNW-006 |

**T12 Load Arch AppStream data**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-12.1 | U | Pool is configured with `FlagLoadOsCatalog | FlagLoadOsMetainfo | FlagLoadOsDesktopFiles` and the active locale | UBI-036 |
| TST-12.2 | S | On a VM with `archlinux-appstream-data`, `org.mozilla.firefox` loads with name, summary, screenshots and package `firefox`; no duplicate components from the metainfo and desktop-file flags | — (enabler) |
| TST-12.3 | U | `load()` returning false → every package becomes a basic listing and `E_APPSTREAM_MISSING` names `archlinux-appstream-data` | UNW-010 |
| TST-12.4 | L | Static check: `appstreamcli` is never invoked and no AppStream write API is called | UBI-018 |

**T13 Assemble repo listings**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-13.1 | P | For generated package sets, every sync package appears in exactly one listing | UBI-022 |
| TST-13.2 | P | Listings with several sources order them omarchy, core, extra, multilib, aur and preselect the first | UBI-029, EDG-038 |
| TST-13.3 | U | Each package option carries exactly one source label | UBI-011 |
| TST-13.4 | U | Listing without icon → letter tile from the first character of the name | EDG-015 |
| TST-13.5 | U | Listing without screenshots → screenshot area flag false; package without URL → homepage action flag false | EDG-014, EDG-013 |

**T14 Search and rank**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-14.1 | U | Empty or whitespace query → browse view, no search performed | EDG-001 |
| TST-14.2 | U | One character → only names starting with it, at most 200 | EDG-002 |
| TST-14.3 | U | Two or more characters → case-insensitive name/description match | EDG-003 |
| TST-14.4 | U | Input beyond 128 characters is truncated | EDG-004 |
| TST-14.5 | P | Ranking: an exact name match is always first; name-prefix matches precede other matches | — (enabler) |
| TST-14.6 | U | A 300 ms debounce timer drives result updates (ManualClock: 299 ms → no update, 300 ms → update) | EVT-010 |
| TST-14.7 | I | Benchmark: 140 000 synthetic listings, query answered in ≤ 100 ms on the reference machine (CI records, reference machine gates) | NFR-002 |

**T15 Ship `aisle search` (repo only)**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-15.1 | I | `--json` stdout is exactly one JSON document matching the API-02 schema | EVT-040 |
| TST-15.2 | I | Success exits 0; a forced adapter failure prints the envelope, writes stderr, exits 1 | EVT-039 |
| TST-15.3 | I | No window or Wayland connection is created (`WAYLAND_DISPLAY` unset still works) | EVT-039 |

#### S03 Repo install and remove, end to end

**T16 Build the queue**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-16.1 | P | Random add/undo/redo sequences: never more than one item per R1; undo then redo restores the same queue | EVT-018, EVT-019 |
| TST-16.2 | U | Adding a not-installed package queues `install`; an installed one queues `remove` | EVT-016, EVT-017 |
| TST-16.3 | U | 49 items + add → accepted; 50 items + add → `E_QUEUE_FULL` | EDG-005, CPX-012 |
| TST-16.4 | U | Queue count is exposed and updates on every edit | STA-009 |

**T17 Plan transactions and run pre-checks**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-17.1 | U | Removes → `["omarchy-pkg-drop", …]`; repo installs → `["omarchy-pkg-add-curated", …]`; AUR installs → `["omarchy-pkg-aur-add", …]`; order drop → curated → aur | UBI-003, UBI-004, UBI-005, EVT-020 |
| TST-17.2 | P | For 10 000 random queues, every `argv[0]` is one of the four helpers and never `pacman`, `yay`, `sudo`, `pkexec` or `snapper` | UBI-007 |
| TST-17.3 | U | Every step's `requires_sudo` comes from the sudo map (all true) | CPX-008 |
| TST-17.4 | U | Missing `/usr/bin/omarchy` → `E_NOT_OMARCHY`, before any other check | UNW-009, EDG-041 |
| TST-17.5 | U | A helper missing from `PATH` → `E_HELPER_MISSING` naming it | UNW-008 |
| TST-17.6 | U | `XDG_RUNTIME_DIR` unset, empty, unwritable or wrong mode → `E_RUNTIME_DIR` | UNW-005, EDG-017 |
| TST-17.7 | U | Invalid name in the queue → `E_INVALID_NAME` naming it | UBI-009, UNW-032 |
| TST-17.8 | U | Install/remove plans carry the notice "Installs and removals are not snapshotted." | EVT-021 |

**T18 Run transactions (engine)**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-18.1 | U | `db.lck` present at start → not started, `E_PACMAN_LOCKED` | UNW-006, EDG-027 |
| TST-18.2 | U | Start expands the shelf | EVT-022 |
| TST-18.3 | U | Shelf collapsed + sudo-map step starts → shelf expands and takes focus | CPX-008 |
| TST-18.4 | U | Success → installed state re-read and status files unlinked | EVT-025 |
| TST-18.5 | U | Transaction ends while unfocused → exactly one `Notify` call with the §8.10 arguments (fake D-Bus) | EVT-026 |
| TST-18.6 | U | Offline and not acknowledged → `E_OFFLINE_CONFIRM`; acknowledged → runs | CPX-011, EDG-042 |
| TST-18.7 | U | A failed repo install step offers the Update all plan | UNW-031 |
| TST-18.8 | U | While running with the shelf collapsed, the running indicator is shown and expands the shelf when activated | STA-012 |

**T19 Build the window: search, list and detail**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-19.1 | Q | Exactly one top-level window exists, with app id `aisle` | UBI-001 |
| TST-19.2 | Q | `/` moves focus to the search field | EVT-009 |
| TST-19.3 | Q | Typing updates results only after 300 ms without keystrokes | EVT-010 |
| TST-19.4 | Q | Detail view shows name, summary, description, version, installed version, sizes, dependencies, optional dependencies, licence, homepage and source | EVT-011 |
| TST-19.5 | Q | Space in the focused search field inserts a space and queues nothing | STA-010 |
| TST-19.6 | Q | Missing homepage hides the action; missing screenshots hide the area | EDG-013, EDG-014 |

**T20 Add queue, confirmation and shelf to the window**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-20.1 | Q | Space with list focus queues install/remove by installed state | EVT-016, EVT-017 |
| TST-20.2 | Q | Enter with a non-empty queue shows each item's name, action, source and the exact argv | EVT-020 |
| TST-20.3 | Q | Shelf shortcut toggles expanded/collapsed | EVT-015 |
| TST-20.4 | Q | During a step the shelf header shows "<n> of <m>" and elapsed time | STA-003 |
| TST-20.5 | S | End to end in the VM: search `cowsay`, install, see `$ omarchy-pkg-add-curated cowsay`, answer `sudo` in the shelf, see success; then remove it | UBI-002, UBI-003, UBI-005 |

**T21 Report leftover outcomes and clean up at start**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-21.1 | I | Two leftover status files → two outcomes with mtime as `finished_at`; dismiss deletes both | EVT-008 |
| TST-21.2 | I | GUI killed mid-step (UNW-007 path) → next start reports that step's outcome | EDG-043 |
| TST-21.3 | I | Stale `review-*` directories and `*.part` files are removed at start | — (enabler) |

#### S04 Theme and language

**T22 Read the theme accent and corner radius**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-22.1 | P | 10 000 random `accent` values: accepted iff they match `^#[0-9A-Fa-f]{6}$`, otherwise `#FFD60A` | UNW-011 |
| TST-22.2 | U | Missing or unreadable `colors.toml`, or no `accent` key → `#FFD60A` | UNW-011 |
| TST-22.3 | U | `hyprctl` absent, slower than 1 s, or non-integer `int` → radius 0 | UNW-012, EDG-020 |
| TST-22.4 | U | Values are read before the first frame is shown (startup order test) | EVT-001 |

**T23 Follow theme switches live**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-23.1 | I | Simulating `omarchy-theme-set` (`rm -rf theme`, `mv` new, write `theme.generation`) 100 times: every switch applied within 1 000 ms | EVT-003, NFR-003 |
| TST-23.2 | I | After each switch the watcher is re-armed (switch 100 still detected) | EVT-004 |
| TST-23.3 | I | `theme/` missing when the event fires → 3 retries at 100 ms, then fallback | CPX-009, EDG-032 |
| TST-23.4 | U | Window focus triggers a re-read | EVT-002 |
| TST-23.5 | I | A snapshot of `~/.config/omarchy/` and `~/.local/state/omarchy/` (paths, mtimes, hashes) is unchanged after the run | UBI-013 |

**T24 Follow the language live**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-24.1 | U | `pt-BR` missing a string falls back to `pt`, then English | UNW-014, EDG-040 |
| TST-24.2 | U | Missing file or unknown code → English | UNW-013 |
| TST-24.3 | U | `ar`, `he`, `fa` and `ur` set right-to-left layout; others left-to-right | STA-011 |
| TST-24.4 | I | Rewriting the language file re-renders strings, numbers and dates within 1 000 ms | EVT-005, NFR-003 |
| TST-24.5 | L | Lint: no visible string literal in QML or C++ outside `qsTr`/`tr` | UBI-014 |

**T25 Apply theme and language to the interface**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-25.1 | Q | Material accent equals `theme.accent`; every panel, dialog and button radius equals `theme.radius` | UBI-012 |
| TST-25.2 | P | For 10 000 random accents, body text contrast against its background is ≥ 4.5:1 | NFR-014 |
| TST-25.3 | Q | Switching theme and language during a running step keeps the shelf content and the step running | CPX-010, EDG-030 |
| TST-25.4 | M | Inspection: Aisle writes no theme or style files for other applications | UBI-024 |

#### S05 Keyboard, quit and accessibility

**T26 Complete the keyboard map, overlay, quit flows and accessibility**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-26.1 | Q | For every entry in the action inventory, its shortcut triggers it with no pointer events | UBI-015, NFR-012 |
| TST-26.2 | Q | `?` shows the overlay, which lists every inventory entry | EVT-014, UBI-016 |
| TST-26.3 | Q | Q during a running transaction offers "Quit when finished"/"Stay" and never signals the step | CPX-001 |
| TST-26.4 | Q | Q with a non-empty queue asks before discarding; with an empty queue quits | CPX-002, CPX-003 |
| TST-26.5 | Q | "Quit when finished" quits when the transaction ends | CPX-004 |
| TST-26.6 | Q | Tabbing through every control shows a visible focus indicator | NFR-013 |
| TST-26.7 | Q | Every interactive control has a non-empty `Accessible.name` | NFR-016 |
| TST-26.8 | Q | Trust signals and step outcomes render text labels, not colour alone | NFR-015 |

#### S06 Repo updates

**T27 Read pending repo updates and compare versions**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-27.1 | U | Golden lines including epochs parse into `{name, from, to}` | — (enabler) |
| TST-27.2 | U | Exit 2 → zero updates | EVT-032 |
| TST-27.3 | U | Exit 1 or 120 s timeout → `E_CHECKUPDATES_FAILED` | UNW-030, EDG-021 |
| TST-27.4 | U | `vercmp` output `-1`/`0`/`1` maps to ordering | — (enabler) |

**T28 Build the UpdateSet with caching and throttling**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-28.1 | U | Opening the tab within 15 min of a check returns the cache; after 15 min re-checks | EVT-031 |
| TST-28.2 | U | Ctrl+R forces a check regardless of cache age | EVT-033 |
| TST-28.3 | U | Ctrl+R within 60 s of the last manual check → `E_RECHECK_TOO_SOON` with the remaining time | CPX-013, EDG-026 |
| TST-28.4 | Q | An empty UpdateSet shows "Up to date" and disables Update all | STA-013 |

**T29 Plan and run Update all (repo)**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-29.1 | U | The plan has exactly one step with argv `["omarchy","update"]` | UBI-006, EVT-034 |
| TST-29.2 | U | The confirmation states that Omarchy takes a snapshot first | EVT-035 |
| TST-29.3 | L | Static check: no code path builds a `snapper`, `limine-snapper-sync` or `omarchy-snapshot` argv | UBI-019 |

#### S07 Download infrastructure

**T30 Store fetch state and enforce the download budget**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-30.1 | P | For random download timestamp sets, after pruning every entry is newer than 24 h | — (enabler) |
| TST-30.2 | U | 11 downloads in 24 h → allowed; 12 → `E_DOWNLOAD_BUDGET` until the oldest is 24 h old | STA-006, EDG-023, NFR-030 |
| TST-30.3 | U | Corrupt `fetch-state.json` → budget treated as 12 for 24 h and the file rewritten | EDG-035 |
| TST-30.4 | U | A 304 is not counted against the budget | EDG-052 |
| TST-30.5 | U | 429 suspends only that host for 60 min | UNW-016, EDG-024 |
| TST-30.6 | I | GUI and CLI processes updating F2 concurrently never lose an entry (1 000 iterations) | EDG-025 |

**T31 Build the download gate**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-31.1 | I | Every request for F6/F7 carries `If-None-Match` with the cached ETag | UBI-037 |
| TST-31.2 | I | 304 → cached file untouched, `checked_at` updated | EVT-047 |
| TST-31.3 | I | Truncated body → `.part` deleted, cached copy kept | EDG-051 |
| TST-31.4 | I | Bulk download slower than 120 s → aborted, cached copy kept | UNW-034 |
| TST-31.5 | I | Any other request slower than 10 s → aborted with `E_HTTP_TIMEOUT` | UNW-015, EDG-018 |
| TST-31.6 | I | Failure with a cached F6 → cached copy served with its age | UNW-035 |
| TST-31.7 | I | Unwritable `~/.cache/aisle/` → no request sent, `E_CACHE_UNWRITABLE` | UNW-033 |
| TST-31.8 | U | `HttpClient` refuses hosts other than `aur.archlinux.org`, `dl.flathub.org` and AppStream screenshot hosts | NFR-017 |

**T32 Track online state and serve offline**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-32.1 | U | `online` is true only if a request to `aur.archlinux.org` completed within 60 s or the probe succeeds | — (enabler) |
| TST-32.2 | U | Offline: listings come from local data (including a cached F6) and screenshots are marked unavailable | STA-007, EDG-042 |

#### S08 AUR catalogue

**T33 Persist the AUR toggle**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-33.1 | U | Absent `settings.json` → AUR disabled | UBI-023, EDG-055 |
| TST-33.2 | U | Corrupt file → renamed to `settings.json.bak`, AUR disabled, notice raised | EDG-055 |
| TST-33.3 | U | Toggling writes F9 atomically; restart restores the value | EVT-050, UBI-038 |
| TST-33.4 | U | Unwritable state directory → value kept for the session and `E_STATE_UNWRITABLE` shown | UNW-029, EDG-033 |

**T34 Parse and validate the AUR dump**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-34.1 | U | Fixture (2 000-record sample of the 28 Nov dump) parses into Packages with `pkg:aur/<Name>` IDs and `optdepends = null` | UBI-028 |
| TST-34.2 | U | Invalid gzip, non-array JSON, element without string `Name`/`PackageBase`/`Version` → rejected and the cached copy kept | UNW-036 |
| TST-34.3 | P | 10 000 random byte strings never crash the parser | — (enabler) |
| TST-34.4 | U | A foreign package missing from the dump is labelled "Not in the AUR" | UNW-024 |
| TST-34.5 | I | Full 127k-record dump (optional large fixture) loads with resident memory ≤ 400 MB including the repo catalogue | NFR-005 |

**T35 Compute trust signals and the browse filter**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-35.1 | U | `Maintainer` null → "Orphaned" | UNW-025, EDG-011 |
| TST-35.2 | U | `OutOfDate` non-null → "Out of date" with date; null → none | UNW-026, EDG-012 |
| TST-35.3 | U | Age 729 days → not stale; 730 days → "Stale" | UNW-027, EDG-007 |
| TST-35.4 | U | 9 votes → "Few votes"; 10 votes → none | UNW-028, EDG-008 |
| TST-35.5 | U | `Popularity` 0.1 → shown in browse; 0.09 → hidden; `-debug` hidden; `<x>-git` hidden when `<x>` or `<x>-bin` exists | EDG-048, EDG-047, UBI-031 |
| TST-35.6 | P | For generated catalogues, browse view ⊆ search results and every hidden package is still findable by search | UBI-032 |

**T36 Put AUR packages in search, detail and the toggle**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-36.1 | U | Toggle off → no AUR packages in browse or search | STA-004 |
| TST-36.2 | U | Toggle on with F6 cached → matching AUR packages appear 300 ms after the last keystroke | CPX-007 |
| TST-36.3 | U | Toggle on with no F6 → AUR results shown as unavailable | STA-016 |
| TST-36.4 | Q | Enabling shows the "user-submitted and not vetted by Arch" notice | EVT-013 |
| TST-36.5 | Q | AUR detail shows maintainer, votes, popularity, first-submitted, last-modified and trust signals | EVT-012 |
| TST-36.6 | U | Start with AUR data needed and F6 older than 6 h → one gate request; F6 younger → none | EVT-042 |
| TST-36.7 | U | No foreign packages and toggle off → no request for F6 | EDG-016 |
| TST-36.8 | U | Toggle off but foreign packages present → AUR update checks still run | STA-005 |
| TST-36.9 | U | The fake HTTP server records zero requests to `/rpc` during search and detail | UBI-030 |

#### S09 AUR review and install

**T37 Talk to AUR git**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-37.1 | U | `ls-remote` output parses to a 40-hex commit; malformed output → `E_REVIEW_FETCH` | UNW-020 |
| TST-37.2 | I | A review in full mode makes 2 AUR git requests; in diff mode from the Updates tab, 2 (fake git shim + fake server count them) | NFR-031 |
| TST-37.3 | U | Every URL uses `PackageBase`, not `Name` | EDG-039 |
| TST-37.4 | L | Static check: no request for icons or other assets to AUR homepages; PKGBUILDs are never parsed for icons | UBI-035 |

**T38 Store review baselines**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-38.1 | U | Corrupt file → `aur-reviews.json.bak`, all baselines absent, notice raised | UNW-023, EDG-034 |
| TST-38.2 | U | Unwritable state directory → baselines kept in memory for the session | UNW-029, EDG-033 |
| TST-38.3 | U | At start, entries whose pkgbase isn't in `pacman -Qm` are pruned; after a successful drop, that entry is deleted | — (enabler) |

**T39 Run the review flow**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-39.1 | U | Queueing an AUR install without a session review → `E_REVIEW_REQUIRED` and the review opens with HEAD and files | EVT-028 |
| TST-39.2 | U | No baseline → full mode showing every file, PKGBUILD first | UNW-021 |
| TST-39.3 | U | Baseline ≠ HEAD → diff mode using the `rawdiff` URL with `id=<head>&id2=<baseline>` | UNW-022 |
| TST-39.4 | U | Review shows `optdepends` from `.SRCINFO` | EVT-041 |
| TST-39.5 | U | Accepting marks the pkgbase reviewed at that commit for the session; a different commit → `E_REVIEW_STALE` | EVT-029 |
| TST-39.6 | U | Fetch failure rejects the queue item with the reason | UNW-020 |
| TST-39.7 | U | "Skip review for this run" exempts the package until the next update transaction ends and leaves F1 unchanged | CPX-006 |

**T40 Install AUR packages end to end**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-40.1 | U | After a successful AUR step, F1 holds pkgbase, commit, timestamp, package version and Aisle version | EVT-030 |
| TST-40.2 | U | After a successful AUR install the pool is reloaded (installed metainfo picked up) | EVT-049 |
| TST-40.3 | S | VM with a yay shim: review, install, `$ omarchy-pkg-aur-add <name>` shown, baseline written | UBI-004 |

#### S10 AUR updates

**T41 Detect AUR updates locally**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-41.1 | U | A foreign package with `vercmp` = -1 against the dump becomes a candidate with its `head_commit` | EVT-031 |
| TST-41.2 | U | `reviewed` is true only when baseline, session review or skip-for-run matches HEAD | — (enabler) |
| TST-41.3 | U | Dump stale but `ls-remote` HEAD ≠ baseline → unreviewed | EDG-053 |
| TST-41.4 | I | One AUR git request per candidate per check (fake git shim counts) | NFR-031 |

**T42 Gate Update all on AUR reviews**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-42.1 | U | F6 older than 15 min → gate request before planning | EVT-043 |
| TST-42.2 | U | Budget exhausted → plan built from the cached F6 with its age shown | CPX-014 |
| TST-42.3 | U | Planning runs `ls-remote` for every AUR candidate | EVT-044 |
| TST-42.4 | U | Any unreviewed change disables Update all; activating it opens the first unreviewed review | STA-008, CPX-005 |

#### S11 Flathub enrichment

**T43 Normalise URLs and names**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-43.1 | P | Normalisation is idempotent for 10 000 generated URLs and names | — (enabler) |
| TST-43.2 | U | Table: scheme, `www.`, query, fragment, trailing `.git` and `/` removed; lower-cased | — (enabler) |
| TST-43.3 | U | `foo-bin-git` → `foo` (repeated suffix removal) | EDG-046 |
| TST-43.4 | U | `md.obsidian.Obsidian` last segment compared lower-cased | EDG-049 |

**T44 Fetch and parse the Flathub catalogue**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-44.1 | U | `aarch64` machine requests `…/aarch64/appstream.xml.gz`; `x86_64` requests `…/x86_64/…` | EDG-050 |
| TST-44.2 | U | Start with the toggle on and F7 older than 7 days → request; younger → none | EVT-045 |
| TST-44.3 | U | Enabling the toggle with F7 absent or older than 7 days → request | EVT-046 |
| TST-44.4 | I | A corrupt catalogue fails `parseFile` → discarded, cached copy kept | UNW-037 |
| TST-44.5 | U | At most one full Flathub download per 24 h | NFR-030 |

**T45 Match AUR packages to Flathub apps**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-45.1 | U | A homepage shared by several Flathub apps gives no Tier 1 match | EDG-045, UNW-038 |
| TST-45.2 | U | A unique homepage without name similarity gives no Tier 1 match; with it, Tier 1 | — (enabler) |
| TST-45.3 | U | A normalised name matching two Flathub last segments gives no Tier 2 match | UNW-038 |
| TST-45.4 | U | F8 is reused only when both ETags, the architecture and `algorithm_version` match | — (enabler) |
| TST-45.5 | I | During a rebuild the previous index keeps serving; the new one replaces it when done | EVT-048 |
| TST-45.6 | I | Golden test on fixture subsets of the 28 Nov dump and catalogue: known pairs (`obsidian-bin`, `calibre-bin`) match; known vendor-homepage false positives (`qt.io`) don't | — (enabler) |
| TST-45.7 | I | Full-size build finishes within 10 s on a background thread on the reference machine | NFR-032 |

**T46 Show enriched listings**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-46.1 | U | Only enriched listings receive Flathub icon, screenshots, categories and summary | UBI-033 |
| TST-46.2 | Q | Enriched screenshots show "Screenshots from Flathub" | UBI-034 |
| TST-46.3 | U | Unmatched AUR package → basic listing with a letter tile | EDG-054, UBI-022 |
| TST-46.4 | U | No F7 cached → every AUR listing basic | STA-017 |
| TST-46.5 | Q | Screenshots are requested only when a detail view opens; icons only for visible cards | NFR-018, NFR-033 |
| TST-46.6 | Q | A failed or slow (> 10 s) image shows a placeholder | UNW-019 |

#### S12 Process interfaces

**T47 Enforce a single instance**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-47.1 | I | Second `aisle open` → first window raised, second process exits 0 | EVT-007, EDG-028 |
| TST-47.2 | I | A stale socket file from a killed instance doesn't block start | — (enabler) |

**T48 Complete the CLI**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-48.1 | I | `aisle info pkg:aur/<name> --json` matches the API-03 schema, including `aur`, `trust_signals`, `enrichment` and `aur_dump_age_s` | EVT-040 |
| TST-48.2 | I | `aisle updates --json` matches API-04 with `total` and `unreviewed_aur` | EVT-040 |
| TST-48.3 | I | Invalid package ID → `E_INVALID_NAME` envelope, stderr message, exit 1 | EVT-039, UNW-032 |

**T49 Report the environment and refresh installed state**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-49.1 | U | Start and every focus gain re-read `pacman -Q` state | EVT-006, EDG-029 |
| TST-49.2 | U | API-24 reports Omarchy, helpers, runtime dir, AppStream, state and cache writability | — (enabler) |
| TST-49.3 | I | F6/F7/F8 are deleted at start when AUR data hasn't been needed for 30 days | — (enabler) |

#### S13 Companion plugin

**T50 Build the companion plugin**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-50.1 | I | `omarchy-plugin-validate` accepts `manifest.json` | — (enabler) |
| TST-50.2 | Q | With `/usr/bin/aisle` absent, activation spawns exactly the API-28 argv | EVT-036 |
| TST-50.3 | Q | With it present, activation spawns `["aisle","open"]` | EVT-037 |
| TST-50.4 | Q | After 6 h the widget runs `aisle updates --json` and shows `total`; with `total` 0, no badge | EVT-038, STA-014 |
| TST-50.5 | L | Static check: the plugin spawns no argv other than the three allowed | UBI-025 |

#### S14 Translations

**T51 Ship translations**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-51.1 | L | Every key in the English source exists in each translation file or is reported as falling back | — (enabler) |
| TST-51.2 | L | Each translation keeps every `%1`/`%n` placeholder of its source string | — (enabler) |
| TST-51.3 | Q | Switching to `da` once: no visible English string remains and no text is clipped (screenshot diff) | — (enabler) |

#### S15 Packaging and release

**T52 Package and release**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-52.1 | L | `depends` equals the UBI-026 list exactly, with no version constraints | UBI-026 |
| TST-52.2 | L | `license=('GPL-2.0-or-later')` | UBI-027 |
| TST-52.3 | L | The package contains no files under `/usr/share/polkit-1/` | UBI-021 |
| TST-52.4 | S | `makepkg` builds and the app launches on x86_64 and aarch64 VMs | NFR-025, UBI-001 |
| TST-52.5 | M | Analysis: no runtime dependency on a paid service or project-run server | NFR-029 |

#### S16 Release verification

**T53 Run the command audit**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-53.1 | S | Zero invocations by Aisle of `pacman` with `-y`/`-u` against the system database (`checkupdates`' `--dbpath` runs excluded) | NFR-009 |
| TST-53.2 | S | Zero snapshot creations or deletions | NFR-010, UBI-019 |
| TST-53.3 | S | Aisle never directly runs `pacman -S/-U/-R`, `yay`, `snapper`, `limine-snapper-sync`, `pkexec` or `sudo` | UBI-007 |
| TST-53.4 | S | `appstreamcli compose` is never run | UBI-018 |
| TST-53.5 | S | Every helper runs with the user's UID | UBI-020 |
| TST-53.6 | S | ≥ 98% of the release test matrix transactions finish without an Aisle-caused error | NFR-008 |

**T54 Run the network audit**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-54.1 | S | Direct HTTP reaches only `aur.archlinux.org`, `dl.flathub.org` and Arch AppStream screenshot URLs; audit documented Git and repository-mirror traffic separately | NFR-017 |
| TST-54.2 | S | Zero requests to `aur.archlinux.org/rpc` | NFR-034, UBI-030 |
| TST-54.3 | S | No usage data is sent | NFR-019 |
| TST-54.4 | S | ≤ 12 full AUR dump downloads and ≤ 1 full Flathub download per 24 h of simulated use | NFR-030 |
| TST-54.5 | S | AUR metadata comes only from the dump and AUR file content only from AUR git | UBI-028 |

**T55 Run the file-system audit**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-55.1 | S | The only files Aisle created are those NFR-021 lists | NFR-021 |
| TST-55.2 | S | Runtime directory 0700, status files 0600 | NFR-022 |
| TST-55.3 | S | No typed shelf input appears in any file or the journal | NFR-023, UBI-017 |
| TST-55.4 | S | `~/.config/omarchy/` and `~/.local/state/omarchy/` unchanged | UBI-013 |
| TST-55.5 | S | Every state-file write went through a sibling temp file and rename (inotify log) | NFR-011 |

**T56 Run the performance suite**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-56.1 | S | Keyboard input accepted within 2 s of start with a warm cache | NFR-001 |
| TST-56.2 | S | Local search results within 100 ms over the full catalogue | NFR-002 |
| TST-56.3 | S | Idle CPU ≤ 1% of one core over 60 s | NFR-004 |
| TST-56.4 | S | Resident memory ≤ 400 MB with the full catalogue | NFR-005 |
| TST-56.5 | S | Match index build ≤ 10 s in the background | NFR-032 |
| TST-56.6 | S | Theme and language switches complete within 1 000 ms | NFR-003 |

**T57 Run accessibility and usability checks**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-57.1 | M | Usability session: new users complete a first install within 60 s of opening the window (median of five) | NFR-006 |
| TST-57.2 | S | Keyboard-only walkthrough of the full action inventory | NFR-012, NFR-013 |
| TST-57.3 | S | Screen reader pass: every control announces its name; trust signals and outcomes are read as text | NFR-016, NFR-015 |
| TST-57.4 | S | Contrast check on the 20 Omarchy stock themes | NFR-014 |

**T58 Run the compatibility matrix**

| Test | Kind | Must assert | Requirements |
|---|---|---|---|
| TST-58.1 | S | Full release suite on all four channels | NFR-024 |
| TST-58.2 | S | Full release suite on aarch64 | NFR-025 |
| TST-58.3 | S | Contract tests: each §8.4 helper's argv, exit codes and environment behaviour match on every channel | — (enabler) |

---

## 5. Traceability mapping (REQ → CONTRACT → TASK → TEST)

Contract references are those cited by the tasks that implement the requirement. A requirement moves to `IMPL` when all of its tests pass.

| Requirement | Contract | Task | Test |
|---|---|---|---|
| UBI-001 | API-07, API-08, R9, §8.9 | T19, T52 | TST-19.1, TST-52.4 |
| UBI-002 | API-09, API-12, API-13, F3, R6, §8.5 | T08, T20 | TST-08.1, TST-20.5 |
| UBI-003 | API-09, API-12, API-13, R4, §8.4 | T17, T20 | TST-17.1, TST-20.5 |
| UBI-004 | API-12, API-13, F1, R4, §8.4 | T17, T40 | TST-17.1, TST-40.3 |
| UBI-005 | API-09, API-12, API-13, R4, §8.4 | T17, T20 | TST-17.1, TST-20.5 |
| UBI-006 | API-18, §8.4 | T29 | TST-29.1 |
| UBI-007 | API-12, R4, §8.3, §8.4 | T17, T53 | TST-17.2, TST-53.3 |
| UBI-008 | API-05, F3, X1, X2, X9, §5.1, §8.3, §8.4 | T06, T11 | TST-06.5, TST-11.3 |
| UBI-009 | API-12, R1, R10, R2, R3, R4, R5, R6, R7, R8, §8.4 | T03, T17 | TST-03.1, TST-03.2, TST-17.7 |
| UBI-010 | API-13, F3, R6, §8.5 | T08 | TST-08.2 |
| UBI-011 | R2, X1, X2, X9, §1.2, §5.1, §8.3 | T11, T13 | TST-11.2, TST-13.3 |
| UBI-012 | API-22, API-23 | T25 | TST-25.1 |
| UBI-013 | API-22, §1.1, §10, §7.8 | T23, T55 | TST-23.5, TST-55.4 |
| UBI-014 | API-23 | T24 | TST-24.5 |
| UBI-015 | API-20, API-21 | T26 | TST-26.1 |
| UBI-016 | API-20, API-21 | T26 | TST-26.2 |
| UBI-017 | API-13, §1.1, §10, §8.5 | T09, T55 | TST-09.3, TST-55.3 |
| UBI-018 | X12, X3, §5.1, §8.3, §8.4, §8.6 | T12, T53 | TST-12.4, TST-53.4 |
| UBI-019 | API-18, §8.3, §8.4 | T29, T53 | TST-29.3, TST-53.2 |
| UBI-020 | API-05, F3, §8.3, §8.4 | T06, T53 | TST-06.7, TST-53.5 |
| UBI-021 | R9, §8.9 | T52 | TST-52.3 |
| UBI-022 | API-07, API-08, R2, §1.2, §5.1 | T13, T46 | TST-13.1, TST-46.3 |
| UBI-023 | API-19, F9, MIG-006 | T33 | TST-33.1 |
| UBI-024 | API-22, API-23 | T25 | TST-25.4 |
| UBI-025 | API-27, API-28, API-29, API-30, §8.9 | T50 | TST-50.5 |
| UBI-026 | R9, §8.9 | T52 | TST-52.1 |
| UBI-027 | R9, §8.9 | T52 | TST-52.2 |
| UBI-028 | F6, §5.1, §8.1, §8.11, §8.2 | T34, T54 | TST-34.1, TST-54.5 |
| UBI-029 | R2, §1.2, §5.1 | T13 | TST-13.2 |
| UBI-030 | API-01, API-02, API-07, API-08, API-19, API-31, §8.1, §8.11, §8.2 | T36, T54 | TST-36.9, TST-54.2 |
| UBI-031 | API-03, §5.2 | T35 | TST-35.5 |
| UBI-032 | API-03, §5.2 | T35 | TST-35.6 |
| UBI-033 | API-07, API-08, §1.2 | T46 | TST-46.1 |
| UBI-034 | API-07, API-08, §1.2 | T46 | TST-46.2 |
| UBI-035 | F5, §8.2 | T37 | TST-37.4 |
| UBI-036 | X12, X3, §5.1, §8.6 | T12 | TST-12.1 |
| UBI-037 | F6, F7, §5, §7.6 | T31 | TST-31.1 |
| UBI-038 | API-19, F9, MIG-006 | T33 | TST-33.3 |
| EVT-001 | API-22, §8.7, §8.8 | T22 | TST-22.4 |
| EVT-002 | API-22, §7.8 | T23 | TST-23.4 |
| EVT-003 | API-22, §7.8 | T23 | TST-23.1 |
| EVT-004 | API-22, §7.8 | T23 | TST-23.2 |
| EVT-005 | API-23 | T24 | TST-24.4 |
| EVT-006 | API-24, §10 | T49 | TST-49.1 |
| EVT-007 | API-01, API-06, F4 | T47 | TST-47.1 |
| EVT-008 | API-25, API-26, §10 | T21 | TST-21.1 |
| EVT-009 | API-07, API-08 | T19 | TST-19.2 |
| EVT-010 | API-02, API-07, API-08, §5.2 | T14, T19 | TST-14.6, TST-19.3 |
| EVT-011 | API-07, API-08 | T19 | TST-19.4 |
| EVT-012 | API-01, API-02, API-07, API-08, API-19, API-31 | T36 | TST-36.5 |
| EVT-013 | API-01, API-02, API-07, API-08, API-19, API-31 | T36 | TST-36.4 |
| EVT-014 | API-20, API-21 | T26 | TST-26.2 |
| EVT-015 | API-09, API-12, API-13 | T20 | TST-20.3 |
| EVT-016 | API-09, API-10, API-11, API-12, API-13, R3, §7.1 | T16, T20 | TST-16.2, TST-20.1 |
| EVT-017 | API-09, API-10, API-11, API-12, API-13, R3, §7.1 | T16, T20 | TST-16.2, TST-20.1 |
| EVT-018 | API-09, API-10, API-11, R3, §7.1 | T16 | TST-16.1 |
| EVT-019 | API-09, API-10, API-11, R3, §7.1 | T16 | TST-16.1 |
| EVT-020 | API-09, API-12, API-13, R4, §8.4 | T17, T20 | TST-17.1, TST-20.2 |
| EVT-021 | API-12, R4, §8.4 | T17 | TST-17.8 |
| EVT-022 | API-13, §7.2, §8.10 | T18 | TST-18.2 |
| EVT-023 | API-13, F3, R6, §8.5 | T07, T08 | TST-07.1, TST-08.1 |
| EVT-024 | §7.2, §7.3 | T10 | TST-10.4 |
| EVT-025 | API-13, §7.2, §7.3, §8.10 | T10, T18 | TST-10.4, TST-18.4 |
| EVT-026 | API-13, §7.2, §8.10 | T18 | TST-18.5 |
| EVT-027 | API-05, F3, §8.4 | T06 | TST-06.4 |
| EVT-028 | API-14, API-15, API-16, §7.4 | T39 | TST-39.1 |
| EVT-029 | API-14, API-15, API-16, §7.4 | T39 | TST-39.5 |
| EVT-030 | API-13, F1, §8.4 | T40 | TST-40.1 |
| EVT-031 | API-04, API-17, §7.5, §8.3 | T28, T41 | TST-28.1, TST-41.1 |
| EVT-032 | X10, §8.3 | T27 | TST-27.2 |
| EVT-033 | API-17, §7.5 | T28 | TST-28.2 |
| EVT-034 | API-18, §8.4 | T29 | TST-29.1 |
| EVT-035 | API-18, §8.4 | T29 | TST-29.2 |
| EVT-036 | API-27, API-28, API-29, API-30, §8.9 | T50 | TST-50.2 |
| EVT-037 | API-27, API-28, API-29, API-30, §8.9 | T50 | TST-50.3 |
| EVT-038 | API-27, API-28, API-29, API-30, §8.9 | T50 | TST-50.4 |
| EVT-039 | API-02, API-03, API-04, §6 | T05, T15, T48 | TST-05.3, TST-15.2, TST-15.3, TST-48.3 |
| EVT-040 | API-02, API-03, API-04, §6 | T05, T15, T48 | TST-05.2, TST-05.4, TST-05.5, TST-05.6, TST-15.1, TST-48.1, TST-48.2 |
| EVT-041 | API-14, API-15, API-16, §7.4 | T39 | TST-39.4 |
| EVT-042 | API-01, API-02, API-07, API-08, API-19, API-31 | T36 | TST-36.6 |
| EVT-043 | API-18 | T42 | TST-42.1 |
| EVT-044 | API-18 | T42 | TST-42.3 |
| EVT-045 | API-01, API-19, F7, §8.11, §8.6 | T44 | TST-44.2 |
| EVT-046 | API-01, API-19, F7, §8.11, §8.6 | T44 | TST-44.3 |
| EVT-047 | F6, F7, §5, §7.6 | T31 | TST-31.2 |
| EVT-048 | F8, MIG-005, §5.1, §7.7 | T45 | TST-45.5 |
| EVT-049 | API-13, F1, §8.4 | T40 | TST-40.2 |
| EVT-050 | API-19, F9, MIG-006 | T33 | TST-33.3 |
| STA-001 | §7.2, §7.3 | T10 | TST-10.7 |
| STA-002 | API-13, §8.5 | T09 | TST-09.1 |
| STA-003 | API-09, API-12, API-13, §7.2, §7.3 | T10, T20 | TST-10.6, TST-20.4 |
| STA-004 | API-01, API-02, API-07, API-08, API-19, API-31 | T36 | TST-36.1 |
| STA-005 | API-01, API-02, API-07, API-08, API-19, API-31 | T36 | TST-36.8 |
| STA-006 | F2, MIG-003, §5 | T30 | TST-30.2 |
| STA-007 | API-24 | T32 | TST-32.2 |
| STA-008 | API-18 | T42 | TST-42.4 |
| STA-009 | API-09, API-10, API-11, R3, §7.1 | T16 | TST-16.4 |
| STA-010 | API-07, API-08 | T19 | TST-19.5 |
| STA-011 | API-23 | T24 | TST-24.3 |
| STA-012 | API-13, §7.2, §8.10 | T18 | TST-18.8 |
| STA-013 | API-17, §7.5 | T28 | TST-28.4 |
| STA-014 | API-27, API-28, API-29, API-30, §8.9 | T50 | TST-50.4 |
| STA-015 | — | — | Deferred: Later (Flatpak) |
| STA-016 | API-01, API-02, API-07, API-08, API-19, API-31 | T36 | TST-36.3 |
| STA-017 | API-07, API-08, §1.2 | T46 | TST-46.4 |
| UNW-001 | §7.2, §7.3 | T10 | TST-10.3 |
| UNW-002 | API-13, F3, R6, §8.5 | T08 | TST-08.3 |
| UNW-003 | API-13, F3, R6, §8.5 | T07, T08 | TST-07.2, TST-08.5 |
| UNW-004 | API-05, F3, §8.4 | T06 | TST-06.3 |
| UNW-005 | API-12, R4, §8.4 | T17 | TST-17.6 |
| UNW-006 | API-13, X1, X2, X9, §5.1, §7.2, §8.10, §8.3 | T11, T18 | TST-11.4, TST-18.1 |
| UNW-007 | API-05, F3, §8.4 | T06 | TST-06.8 |
| UNW-008 | API-12, R4, §8.4 | T17 | TST-17.5 |
| UNW-009 | API-12, R4, §8.4 | T17 | TST-17.4 |
| UNW-010 | X12, X3, §5.1, §8.6 | T12 | TST-12.3 |
| UNW-011 | API-22, §8.7, §8.8 | T22 | TST-22.1, TST-22.2 |
| UNW-012 | API-22, §8.7, §8.8 | T22 | TST-22.3 |
| UNW-013 | API-23 | T24 | TST-24.2 |
| UNW-014 | API-23 | T24 | TST-24.1 |
| UNW-015 | F6, F7, §5, §7.6 | T31 | TST-31.5 |
| UNW-016 | F2, MIG-003, §5 | T30 | TST-30.5 |
| UNW-017 | — | — | Withdrawn: No AUR RPC; guarded by TST-54.2 |
| UNW-018 | — | — | Withdrawn: No AUR RPC; guarded by TST-54.2 |
| UNW-019 | API-07, API-08, §1.2 | T46 | TST-46.6 |
| UNW-020 | API-14, API-15, API-16, F5, §7.4, §8.2 | T37, T39 | TST-37.1, TST-39.6 |
| UNW-021 | API-14, API-15, API-16, §7.4 | T39 | TST-39.2 |
| UNW-022 | API-14, API-15, API-16, §7.4 | T39 | TST-39.3 |
| UNW-023 | F1, MIG-002, §10 | T38 | TST-38.1 |
| UNW-024 | F6, §5.1, §8.1 | T34 | TST-34.4 |
| UNW-025 | API-03, §5.2 | T35 | TST-35.1 |
| UNW-026 | API-03, §5.2 | T35 | TST-35.2 |
| UNW-027 | API-03, §5.2 | T35 | TST-35.3 |
| UNW-028 | API-03, §5.2 | T35 | TST-35.4 |
| UNW-029 | API-19, F1, F9, MIG-002, MIG-006, §10 | T33, T38 | TST-33.4, TST-38.2 |
| UNW-030 | X10, §8.3 | T27 | TST-27.3 |
| UNW-031 | API-13, §7.2, §8.10 | T18 | TST-18.7 |
| UNW-032 | API-03, API-04, API-12, R1, R10, R2, R3, R4, R5, R6, R7, R8, §6, §8.4 | T03, T17, T48 | TST-03.2, TST-17.7, TST-48.3 |
| UNW-033 | F6, F7, §5, §7.6 | T31 | TST-31.7 |
| UNW-034 | F6, F7, §5, §7.6 | T31 | TST-31.4 |
| UNW-035 | F6, F7, §5, §7.6 | T31 | TST-31.6 |
| UNW-036 | F6, §5.1, §8.1 | T34 | TST-34.2 |
| UNW-037 | API-01, API-19, F7, §8.11, §8.6 | T44 | TST-44.4 |
| UNW-038 | F8, MIG-005, §5.1, §7.7 | T45 | TST-45.1, TST-45.3 |
| CPX-001 | API-20, API-21 | T26 | TST-26.3 |
| CPX-002 | API-20, API-21 | T26 | TST-26.4 |
| CPX-003 | API-20, API-21 | T26 | TST-26.4 |
| CPX-004 | API-20, API-21 | T26 | TST-26.5 |
| CPX-005 | API-18 | T42 | TST-42.4 |
| CPX-006 | API-14, API-15, API-16, §7.4 | T39 | TST-39.7 |
| CPX-007 | API-01, API-02, API-07, API-08, API-19, API-31 | T36 | TST-36.2 |
| CPX-008 | API-12, API-13, R4, §7.2, §8.10, §8.4 | T17, T18 | TST-17.3, TST-18.3 |
| CPX-009 | API-22, §7.8 | T23 | TST-23.3 |
| CPX-010 | API-22, API-23 | T25 | TST-25.3 |
| CPX-011 | API-13, §7.2, §8.10 | T18 | TST-18.6 |
| CPX-012 | API-09, API-10, API-11, R3, §7.1 | T16 | TST-16.3 |
| CPX-013 | API-17, §7.5 | T28 | TST-28.3 |
| CPX-014 | API-18 | T42 | TST-42.2 |
| EDG-001 | API-02, API-07, §5.2 | T14 | TST-14.1 |
| EDG-002 | API-02, API-07, §5.2 | T14 | TST-14.2 |
| EDG-003 | API-02, API-07, §5.2 | T14 | TST-14.3 |
| EDG-004 | API-02, API-07, §5.2 | T14 | TST-14.4 |
| EDG-005 | API-09, API-10, API-11, R3, §7.1 | T16 | TST-16.3 |
| EDG-006 | — | — | Withdrawn: No AUR RPC batching; guarded by TST-54.2 |
| EDG-007 | API-03, §5.2 | T35 | TST-35.3 |
| EDG-008 | API-03, §5.2 | T35 | TST-35.4 |
| EDG-009 | API-13, §8.5 | T09 | TST-09.2 |
| EDG-010 | §7.2, §7.3 | T10 | TST-10.6 |
| EDG-011 | API-03, §5.2 | T35 | TST-35.1 |
| EDG-012 | API-03, §5.2 | T35 | TST-35.2 |
| EDG-013 | API-07, API-08, R2, §1.2, §5.1 | T13, T19 | TST-13.5, TST-19.6 |
| EDG-014 | API-07, API-08, R2, §1.2, §5.1 | T13, T19 | TST-13.5, TST-19.6 |
| EDG-015 | R2, §1.2, §5.1 | T13 | TST-13.4 |
| EDG-016 | API-01, API-02, API-07, API-08, API-19, API-31 | T36 | TST-36.7 |
| EDG-017 | API-12, R4, §8.4 | T17 | TST-17.6 |
| EDG-018 | F6, F7, §5, §7.6 | T31 | TST-31.5 |
| EDG-019 | API-13, F3, R6, §8.5 | T08 | TST-08.4 |
| EDG-020 | API-22, §8.7, §8.8 | T22 | TST-22.3 |
| EDG-021 | X10, §8.3 | T27 | TST-27.3 |
| EDG-022 | API-13, §8.5 | T09 | TST-09.4 |
| EDG-023 | F2, MIG-003, §5 | T30 | TST-30.2 |
| EDG-024 | F2, MIG-003, §5 | T30 | TST-30.5 |
| EDG-025 | F2, MIG-001, MIG-003, MIG-004, §1.1, §5 | T04, T30 | TST-04.3, TST-30.6 |
| EDG-026 | API-17, §7.5 | T28 | TST-28.3 |
| EDG-027 | API-13, §7.2, §8.10 | T18 | TST-18.1 |
| EDG-028 | API-01, API-06, F4 | T47 | TST-47.1 |
| EDG-029 | API-24, §10 | T49 | TST-49.1 |
| EDG-030 | API-22, API-23 | T25 | TST-25.3 |
| EDG-031 | §7.2, §7.3 | T10 | TST-10.5 |
| EDG-032 | API-22, §7.8 | T23 | TST-23.3 |
| EDG-033 | API-19, F1, F9, MIG-002, MIG-006, §10 | T33, T38 | TST-33.4, TST-38.2 |
| EDG-034 | F1, MIG-002, §10 | T38 | TST-38.1 |
| EDG-035 | F2, MIG-003, §5 | T30 | TST-30.3 |
| EDG-036 | R1, R10, R2, R3, R4, R5, R6, R7, R8 | T03 | TST-03.2 |
| EDG-037 | R1, R10, R2, R3, R4, R5, R6, R7, R8 | T03 | TST-03.2 |
| EDG-038 | R2, §1.2, §5.1 | T13 | TST-13.2 |
| EDG-039 | F5, §8.2 | T37 | TST-37.3 |
| EDG-040 | API-23 | T24 | TST-24.1 |
| EDG-041 | API-12, R4, §8.4 | T17 | TST-17.4 |
| EDG-042 | API-13, API-24, §7.2, §8.10 | T18, T32 | TST-18.6, TST-32.2 |
| EDG-043 | API-05, API-25, API-26, F3, §10, §8.4 | T06, T21 | TST-06.8, TST-21.2 |
| EDG-044 | §7.2, §7.3 | T10 | TST-10.3 |
| EDG-045 | F8, MIG-005, §5.1, §7.7 | T45 | TST-45.1 |
| EDG-046 | §5.1 | T43 | TST-43.3 |
| EDG-047 | API-03, §5.2 | T35 | TST-35.5 |
| EDG-048 | API-03, §5.2 | T35 | TST-35.5 |
| EDG-049 | §5.1 | T43 | TST-43.4 |
| EDG-050 | API-01, API-19, F7, §8.11, §8.6 | T44 | TST-44.1 |
| EDG-051 | F6, F7, §5, §7.6 | T31 | TST-31.3 |
| EDG-052 | F2, MIG-003, §5 | T30 | TST-30.4 |
| EDG-053 | API-04, API-17, §8.3 | T41 | TST-41.3 |
| EDG-054 | API-07, API-08, §1.2 | T46 | TST-46.3 |
| EDG-055 | API-19, F9, MIG-006 | T33 | TST-33.1, TST-33.2 |
| NFR-001 | §5.1 | T56 | TST-56.1 |
| NFR-002 | API-02, API-07, §5.1, §5.2 | T14, T56 | TST-14.7, TST-56.2 |
| NFR-003 | API-22, API-23, §5.1, §7.8 | T23, T24, T56 | TST-23.1, TST-24.4, TST-56.6 |
| NFR-004 | §5.1 | T56 | TST-56.3 |
| NFR-005 | F6, §5.1, §8.1 | T34, T56 | TST-34.5, TST-56.4 |
| NFR-006 | API-20 | T57 | TST-57.1 |
| NFR-007 | §7.2, §7.3 | T10 | TST-10.2 |
| NFR-008 | §8.3, §8.4 | T53 | TST-53.6 |
| NFR-009 | §8.3, §8.4 | T53 | TST-53.1 |
| NFR-010 | §8.3, §8.4 | T53 | TST-53.2 |
| NFR-011 | API-05, F3, MIG-001, MIG-004, §1.1, §10, §8.4 | T04, T06, T55 | TST-04.1, TST-04.2, TST-06.6, TST-55.5 |
| NFR-012 | API-20, API-21 | T26, T57 | TST-26.1, TST-57.2 |
| NFR-013 | API-20, API-21 | T26, T57 | TST-26.6, TST-57.2 |
| NFR-014 | API-20, API-22, API-23 | T25, T57 | TST-25.2, TST-57.4 |
| NFR-015 | API-20, API-21 | T26, T57 | TST-26.8, TST-57.3 |
| NFR-016 | API-20, API-21 | T26, T57 | TST-26.7, TST-57.3 |
| NFR-017 | F6, F7, §5, §7.6, §8.1, §8.11, §8.2, §8.3 | T02, T31, T54 | TST-02.4, TST-31.8, TST-54.1 |
| NFR-018 | API-07, API-08, §1.2 | T46 | TST-46.5 |
| NFR-019 | §8.1, §8.11, §8.2 | T54 | TST-54.3 |
| NFR-020 | — | — | Deferred: Later (opt-in signals) |
| NFR-021 | §1.1, §10 | T55 | TST-55.1 |
| NFR-022 | API-05, F3, MIG-001, MIG-004, §1.1, §10, §8.4 | T04, T06, T55 | TST-04.4, TST-06.6, TST-55.2 |
| NFR-023 | API-13, §1.1, §10, §8.5 | T09, T55 | TST-09.3, TST-55.3 |
| NFR-024 | §8.4, §8.7 | T58 | TST-58.1 |
| NFR-025 | R9, §8.4, §8.7, §8.9 | T52, T58 | TST-52.4, TST-58.2 |
| NFR-026 | R9 | T01 | TST-01.3 |
| NFR-027 | R9 | T01 | TST-01.4 |
| NFR-028 | R9 | T01 | TST-01.2 |
| NFR-029 | R9, §8.9 | T52 | TST-52.5 |
| NFR-030 | API-01, API-19, F2, F7, MIG-003, §5, §8.1, §8.11, §8.2, §8.6 | T30, T44, T54 | TST-30.2, TST-44.5, TST-54.4 |
| NFR-031 | API-04, API-17, F5, §8.2, §8.3 | T37, T41 | TST-37.2, TST-41.4 |
| NFR-032 | F8, MIG-005, §5.1, §7.7 | T45, T56 | TST-45.7, TST-56.5 |
| NFR-033 | API-07, API-08, §1.2 | T46 | TST-46.5 |
| NFR-034 | §8.1, §8.11, §8.2 | T54 | TST-54.2 |

**Coverage summary:**

| Measure | Count |
|---|---|
| Requirements in `spec.md` | 246 |
| In scope for v1 | 241 |
| In scope and covered by ≥ 1 test | 241 |
| Withdrawn | 3 |
| Deferred (Later) | 2 |
| Tests | 281 (Unit 129, Property 19, Integration 48, QML harness 39, Lint/static 11, System (VM) 32, Manual/analysis 3) |

---

## 6. Blocking risks and unresolved assumptions

| ID | Risk or assumption | Why it matters | Mitigation and decision point | Owning task |
|---|---|---|---|---|
| RK-01 | UNW-007 may be infeasible as specified | When the shelf's PTY closes, writes from the child get `EIO` and some tools abort, even with SIGHUP ignored. | TST-06.8 runs in S01, the first slice after foundations. If it fails, the step runner gives the child its own inner PTY and relays output, draining the inner side after the outer one closes. Decide before S03. | T06 |
| RK-02 | `qmltermwidget` behaviour is verified from source only | `shellProgram`, `shellProgramArgs` and the missing exit code were read from `lib/ksession.h` and `lib/Session.cpp`; nothing has been run. | S01 (T08, T09) is a spike with acceptance tests; if the API differs, revise contracts §8.5 before S03. | T08 |
| RK-03 | Omarchy helper behaviour can drift | Contracts were verified against `quattro` @ `cafb698` (version string `4.0.0.alpha`). Helper argv, environment variables and prompts may change. | TST-58.3 contract tests run per channel on every release; pin the verified commit in the test fixtures. | T58 |
| RK-04 | The AUR dump's rate limit is undocumented | AUR maintainers have said the dump could be rate-limited separately from the API; no current figure is published. | Budget of 12 full downloads per 24 h, conditional requests, 60 min back-off on 429 (T30, T31). Revisit if 429s appear in telemetry-free bug reports. | T30 |
| RK-05 | Flathub's terms for automated catalogue downloads and image hotlinking are unverified | Aisle downloads the catalogue weekly and loads icons and screenshots from `dl.flathub.org`. | Check Flathub's terms before S11 starts; if they object, ship S11 behind a disabled flag. | T44 |
| RK-06 | AppStreamQt flag behaviour is unmeasured | Whether `FlagLoadOsMetainfo` and `FlagLoadOsDesktopFiles` produce duplicate components alongside the OS catalogue is unknown. | TST-12.2 runs in a real environment; if duplicates appear, de-duplicate by component ID in T13. | T12 |
| RK-07 | Memory target may be tight | NFR-005 (≤ 400 MB) was set before the 127k-record AUR dump joined the catalogue. | TST-34.5 measures it in S08; if it fails, store AUR records in a compact struct-of-arrays or load the dump lazily. | T34 |
| RK-08 | Pass/fail thresholds are Aisle-defined | Debounce, timeouts, queue capacity, votes threshold and performance targets have no external basis. | Adjust via spec amendments; the tests read the values from one constants header. | T14 |
| RK-09 | Curated `pkexec` path inside a terminal is unverified | `omarchy-pkg-add-curated` falls through to `omarchy-pkg-add` when a terminal is attached; whether `pkexec` is ever reached from the shelf hasn't been run. | TST-20.5 installs both a curated and a non-curated package in the VM. | T20 |
| RK-10 | Reference hardware and aarch64 machines are needed | NFR-001–005, NFR-032 and NFR-025 require specific hardware. | Book a reference x86_64 machine and an aarch64 VM before S16. | T56 |
| RK-11 | Usability testing needs participants | NFR-006 needs five new users. | Recruit before S16; run the session with the release candidate. | T57 |
| RK-12 | Licensing compatibility is an assumption | GPL-2.0-or-later was chosen to match `qmltermwidget`; Omarchy's own apps are MIT. | Confirm with the Omarchy maintainers before the `omarchy-pkgs` pull request. This brief isn't legal advice. | T52 |
| RK-13 | CI can't reach real mirrors or Hyprland | `checkupdates` needs network and mirrors; `hyprctl` needs a running Hyprland. | Unit tests use golden fixtures; real behaviour is covered by S-type tests in the VM. | T27 |
