# System Contracts: APIs and Data Model

> Inputs: `project.md`, `spec.md` (28 Nov 2026).
> Aisle is a desktop app with no server and no database. In this document:
> - **Schema** = the files Aisle owns (persisted, cached and runtime), its in-memory entities, and the external stores it reads.
> - **API** = Aisle's four interfaces: the CLI, the single-instance socket, the backend interface QML calls, and the plugin interface.
> - **Query** = the exact command, library call or file operation that serves an endpoint.
>
> Values in example payloads (versions, votes, maintainers, timestamps, ETags) are illustrative.
>
> External contracts were verified against: Omarchy `quattro` @ `cafb698` (27 Nov 2026), AppStreamQt headers and `as-metadata.c` @ `ad0ed08` (AppStream 1.2.4-dev), `qmltermwidget` master, `pacman-contrib` @ `f417494`, yay master, AUR git (27 Nov 2026), the AUR metadata dump and both Flathub catalogues (28 Nov 2026).

---

## 1. Schema

### 1.1 Aisle-owned files

| ID | Path | Kind | Purpose |
|---|---|---|---|
| F1 | `~/.local/state/aisle/aur-reviews.json` | persisted | AUR review baselines |
| F2 | `~/.cache/aisle/fetch-state.json` | cached | Download ETags, check times, download budget, host suspensions |
| F3 | `$XDG_RUNTIME_DIR/aisle/<transaction-id>-<step-index>.json` | runtime | Step status file |
| F4 | `$XDG_RUNTIME_DIR/aisle/aisle.sock` | runtime | Single-instance socket |
| F5 | `$XDG_RUNTIME_DIR/aisle/review-<pkgbase>/` | runtime | Shallow AUR clone during a review |
| F6 | `~/.cache/aisle/aur-meta-ext.json.gz` | cached | AUR metadata dump, stored as downloaded |
| F7 | `~/.cache/aisle/flathub-<arch>.xml.gz` | cached | Flathub catalogue, stored as downloaded |
| F8 | `~/.cache/aisle/match-index.json` | cached | AUR → Flathub match results |
| F9 | `~/.local/state/aisle/settings.json` | persisted | User settings (the AUR source toggle) |

Directory modes: `~/.local/state/aisle/`, `~/.cache/aisle/` and `$XDG_RUNTIME_DIR/aisle/` are 0700; every file is 0600. Every write of F1, F2, F6, F7, F8 and F9 writes `<file>.tmp` (or `<file>.part` for downloads), calls `fsync`, then `rename(2)`s it over the target.

#### F1 `aur-reviews.json`

| Field | Type | Constraints |
|---|---|---|
| `schema_version` | integer | `= 1` |
| `reviews` | object | keys: package base (valid package name) |
| `reviews.<pkgbase>.commit` | string | `^[0-9a-f]{40}$` |
| `reviews.<pkgbase>.reviewed_at` | string | RFC 3339 UTC, `Z` suffix |
| `reviews.<pkgbase>.package_version` | string | pacman version installed by that step |
| `reviews.<pkgbase>.aisle_version` | string | SemVer of the writing Aisle build |

Lock: exclusive `flock(2)` on `~/.local/state/aisle/aur-reviews.lock`.

```json
{
  "schema_version": 1,
  "reviews": {
    "visual-studio-code-bin": {
      "commit": "a856562dc26bb1ea060e167983cd22ca6bcac9ec",
      "reviewed_at": "2026-11-28T09:14:03Z",
      "package_version": "1.106.2-1",
      "aisle_version": "1.0.0"
    }
  }
}
```

#### F2 `fetch-state.json`

| Field | Type | Constraints |
|---|---|---|
| `schema_version` | integer | `= 1` |
| `aur_dump.etag` | string \| null | ETag of F6 as stored |
| `aur_dump.last_modified` | string \| null | HTTP `Last-Modified` of F6 |
| `aur_dump.fetched_at` | integer \| null | Unix seconds of the last HTTP 200 |
| `aur_dump.checked_at` | integer \| null | Unix seconds of the last 200 or 304 |
| `aur_dump.downloads` | integer[] | Unix seconds of full downloads, ascending; after pruning every value `> now − 86400` and length `≤ 12` |
| `flathub.arch` | string | `x86_64` \| `aarch64` |
| `flathub.etag`, `flathub.last_modified`, `flathub.fetched_at`, `flathub.checked_at` | as above | For F7 |
| `suspended_until` | object | keys `aur.archlinux.org`, `dl.flathub.org`; values Unix seconds or null (UNW-016) |

Lock: exclusive `flock(2)` on `~/.cache/aisle/fetch-state.lock`, shared by the GUI and CLI (EDG-025), held for the whole download.

```json
{
  "schema_version": 1,
  "aur_dump": {"etag": "\"6b0a6fd3-e6f1b9\"", "last_modified": "Sat, 28 Nov 2026 06:08:19 GMT",
               "fetched_at": 1795847300, "checked_at": 1795858100, "downloads": [1795826420, 1795847300]},
  "flathub": {"arch": "x86_64", "etag": "\"6b0a6d99-ad1d6f\"", "last_modified": "Sat, 28 Nov 2026 05:58:49 GMT",
              "fetched_at": 1795847310, "checked_at": 1795847310},
  "suspended_until": {"aur.archlinux.org": null, "dl.flathub.org": null}
}
```

#### F3 status file

| Field | Type | Constraints |
|---|---|---|
| `exit` | integer | `0..255`; present iff `signal` absent |
| `signal` | integer | `1..64`; present iff `exit` absent |

Written only by the step runner: `open(O_CREAT|O_EXCL|O_WRONLY, 0600)` on `<file>.tmp`, `write`, `fsync`, `rename`.

```json
{"exit":0}
```

#### F4 socket, F5 review clone

F4: `QLocalServer` socket owned by the GUI; removed on clean exit; a stale socket (connect fails) is removed before listening. F5: created by API-14; deleted when the review closes and at GUI start.

#### F6 AUR metadata dump

The downloaded body, unchanged: gzip-compressed JSON array. Each object has the fields listed in §8.1. Valid iff it decompresses, parses as a JSON array, and every element is an object with string `Name`, `PackageBase` and `Version` (UNW-036).

#### F7 Flathub catalogue

The downloaded body, unchanged: gzip-compressed AppStream catalogue XML. Valid iff `AppStream::Metadata::parseFile(F7, Metadata::FormatKindXml)` returns `MetadataErrorNoError` with `FormatStyleCatalog` set (UNW-037).

#### F8 `match-index.json`

| Field | Type | Constraints |
|---|---|---|
| `schema_version` | integer | `= 1` |
| `algorithm_version` | integer | `= 1`; bumped when the match rules change |
| `aur_dump_etag`, `flathub_etag` | string | ETags of the F6 and F7 it was built from |
| `flathub_arch` | string | `x86_64` \| `aarch64` |
| `built_at` | integer | Unix seconds |
| `matches` | object | keys: AUR `Name`; only matched packages appear |
| `matches.<Name>.flathub_id` | string | Flathub component ID |
| `matches.<Name>.tier` | integer | `1` \| `2` |

F8 is reused only when both ETags, `flathub_arch` and `algorithm_version` match the current F2/F6/F7; otherwise it is rebuilt (EVT-048).

```json
{
  "schema_version": 1, "algorithm_version": 1,
  "aur_dump_etag": "\"6b0a6fd3-e6f1b9\"", "flathub_etag": "\"6b0a6d99-ad1d6f\"", "flathub_arch": "x86_64",
  "built_at": 1795847320,
  "matches": {
    "obsidian-bin": {"flathub_id": "md.obsidian.Obsidian", "tier": 2},
    "1password": {"flathub_id": "com.onepassword.OnePassword", "tier": 1}
  }
}
```

#### F9 `settings.json`

| Field | Type | Constraints |
|---|---|---|
| `schema_version` | integer | `= 1` |
| `aur_enabled` | boolean | default `false` when the file is absent (UBI-023, EDG-055) |

Lock: exclusive `flock(2)` on `~/.local/state/aisle/settings.lock`.

```json
{"schema_version": 1, "aur_enabled": true}
```

### 1.2 In-memory entities

| Entity | Field | Type | Constraints |
|---|---|---|---|
| **Package** | `id` | string | Resource ID R1 |
| | `name` | string | valid package name |
| | `repo` | enum | `omarchy` \| `core` \| `extra` \| `multilib` \| `aur` |
| | `source` | enum | `omarchy-repo` (repo=`omarchy`) \| `repo` (`core`/`extra`/`multilib`) \| `aur` |
| | `pkgbase` | string | valid package name |
| | `version` | string | pacman version |
| | `installed_version` | string \| null | null iff not installed |
| | `description` | string | may be empty |
| | `download_size`, `installed_size` | integer \| null | bytes; null for AUR |
| | `depends`, `licenses` | string[] | may be empty |
| | `optdepends` | string[] \| null | null for AUR until a review loads `.SRCINFO` (EVT-041) |
| | `url` | string \| null | null if empty |
| | `browse_hidden` | boolean | AUR only; spec definition |
| **Listing** | `id` | string | Resource ID R2 |
| | `kind` | enum | `rich` \| `enriched` \| `basic` |
| | `name`, `summary` | string | |
| | `description` | string | rich: AppStream description as plain text; enriched/basic: package description |
| | `icon` | string \| null | themed icon name or URL; null → letter tile (EDG-015) |
| | `screenshots` | `{url, caption}[]` | empty for basic |
| | `screenshot_attribution` | string \| null | `"Screenshots from Flathub"` iff `kind = enriched` (UBI-034) |
| | `categories` | string[] | |
| | `packages` | Package id[] | length ≥ 1; ordered omarchy-repo, repo, aur (UBI-029) |
| **Enrichment** | `flathub_id` | string | Flathub component ID |
| | `tier` | integer | 1 \| 2 |
| | `icon_url` | string \| null | Flathub `remote` icon URL; null if only `cached`/`stock` icons |
| | `screenshots`, `categories`, `summary` | as Listing | from the Flathub component |
| **TrustSignal** | `kind` | enum | `orphaned` \| `out_of_date` \| `stale` \| `few_votes` |
| | `value` | string \| integer \| null | |
| **AurMeta** | `maintainer` | string \| null | |
| | `num_votes` | integer | ≥ 0 |
| | `popularity` | number | ≥ 0 |
| | `out_of_date` | integer \| null | Unix seconds |
| | `first_submitted`, `last_modified` | integer | Unix seconds |
| **QueueItem** | `id` | string | R3; unique within the queue |
| | `package_id` | string | R1 |
| | `action` | enum | `install` \| `remove` |
| **Transaction** | `id` | string | R4 |
| | `kind` | enum | `apply_queue` \| `update_all` |
| | `state` | enum | §7.2 |
| | `steps` | Step[] | length 1..3 |
| | `quit_when_finished` | boolean | |
| **Step** | `index` | integer | 1-based |
| | `argv` | string[] | §5 step-building rules |
| | `status_path` | string | F3 path |
| | `requires_sudo` | boolean | static map, §8.4 |
| | `state` | enum | §7.3 |
| | `result` | `{exit}` \| `{signal}` \| null | from F3 |
| **Review** | `pkgbase` | string | |
| | `head_commit` | string | 40 hex |
| | `baseline_commit` | string \| null | from F1 |
| | `mode` | enum | `full` \| `diff` |
| | `content` | string | full files or raw diff |
| | `optdepends` | string[] | from `.SRCINFO` at `head_commit` |
| | `state` | enum | §7.4 |
| **UpdateSet** | `repo` | `{name, from, to}[]` | |
| | `aur` | `{name, pkgbase, from, to, head_commit, reviewed}[]` | |
| | `checked_at` | integer | Unix seconds |
| | `aur_dump_age_s` | integer | `now − fetch-state.aur_dump.fetched_at` |
| | `state` | enum | §7.5 |
| **CatalogueStatus** | `aur_dump` | `{state, age_s}` | state per §7.6 |
| | `flathub` | `{state, age_s, arch}` | |
| | `match_index` | `{state, built_at}` | state per §7.7 |
| **Theme** | `accent` | string | `^#[0-9A-Fa-f]{6}$`; fallback `#FFD60A` |
| | `radius` | integer | ≥ 0; fallback 0 |
| | `generation` | string \| null | |
| **Language** | `code` | string | e.g. `en`, `pt-BR` |
| | `rtl` | boolean | true for `ar`, `he`, `fa`, `ur` |
| **Session** | `aur_enabled` | boolean | loaded from F9 at start, written on change (UBI-038, EVT-050); default false |
| | `online` | boolean | spec definition |
| | `reviewed_this_session` | map pkgbase → commit | EVT-029 |
| | `skipped_for_run` | set of pkgbase | CPX-006 |

### 1.3 External read-only stores

| ID | Store | Read through |
|---|---|---|
| X1 | pacman local database | `pacman -Qq`, `pacman -Qmq`, `expac -Q` |
| X2 | pacman sync databases (`omarchy`, `core`, `extra`, `multilib`) | `expac -S` |
| X3 | Arch AppStream catalogue (`archlinux-appstream-data`) | `AppStream::Pool` with `FlagLoadOsCatalog` |
| X4 | AUR metadata dump | HTTPS GET → F6 |
| X5 | AUR git | `git ls-remote`, `git clone --depth 1`, cgit `rawdiff` and `plain` |
| X6 | Omarchy theme state | `~/.local/state/omarchy/current/theme/colors.toml`, `…/current/theme.generation` |
| X7 | Omarchy language | `~/.config/omarchy/language` |
| X8 | Hyprland | `hyprctl -j getoption decoration:rounding` |
| X9 | pacman lock | `/var/lib/pacman/db.lck` (existence only) |
| X10 | Pending repo updates | `checkupdates --nocolor` |
| X11 | Flathub catalogue | HTTPS GET → F7; `AppStream::Metadata` |
| X12 | Installed metainfo and desktop files | `AppStream::Pool` with `FlagLoadOsMetainfo` and `FlagLoadOsDesktopFiles` |

---

## 2. Migration sequence

| ID | Applies to | From → To | Trigger | Operation |
|---|---|---|---|---|
| MIG-001 | `~/.local/state/aisle/` | absent → present | first write of F1 | `mkdir -p`, mode 0700 |
| MIG-002 | F1 | absent → v1 | first successful AUR install/update (EVT-030) | write `{"schema_version":1,"reviews":{}}` then insert entry |
| MIG-003 | `~/.cache/aisle/` and F2 | absent → v1 | first request for F6 or F7 | `mkdir -p`, mode 0700; write F2 with null fields, empty `downloads`, both hosts `null` |
| MIG-004 | `$XDG_RUNTIME_DIR/aisle/` | absent → present | GUI start or first step | `mkdir`, mode 0700; verify owner = current UID and mode = 0700, else UNW-005 |
| MIG-005 | F8 | any → current | `algorithm_version`, an ETag or the architecture differs | Delete and rebuild (derived data; no backup) |
| MIG-006 | F9 | absent → v1 | first change of the AUR toggle (EVT-050) | MIG-001, then write `{"schema_version":1,"aur_enabled":<value>}` |

**Rules for future versions (MIG-1xx onwards):**
- `schema_version` is an integer, incremented by 1 per change.
- A migration is a pure function `vN → vN+1`, applied in order at load.
- Before applying any migration, the original is copied to `<file>.v<N>.bak`.
- Migrations are forward-only; §9 covers rollback.
- F6 and F7 are third-party files stored verbatim and carry no Aisle version. F3–F5 are runtime-only. All are validated strictly and discarded on mismatch.

---

## 3. Resources and IDs

| ID | Resource | Format | Regex | Example |
|---|---|---|---|---|
| R1 | Package | `pkg:<repo>/<name>` | `^pkg:(omarchy\|core\|extra\|multilib\|aur)/[A-Za-z0-9@_+][A-Za-z0-9@._+-]{0,254}$` | `pkg:extra/firefox`, `pkg:aur/obsidian-bin` |
| R2 | Listing | rich: Arch AppStream component ID; enriched and basic: the R1 ID of its package | rich: `^[A-Za-z0-9._-]+$` | `org.mozilla.firefox`, `pkg:aur/obsidian-bin` |
| R3 | Queue item | `q:<action>:<R1>` | `^q:(install\|remove):pkg:…$` | `q:install:pkg:extra/firefox` |
| R4 | Transaction | `tx-<UTC yyyymmddTHHMMSSZ>-<4 lowercase hex>` | `^tx-\d{8}T\d{6}Z-[0-9a-f]{4}$` | `tx-20261128T091403Z-3fa2` |
| R5 | Step | `<R4>-<index>` | `^tx-\d{8}T\d{6}Z-[0-9a-f]{4}-[1-9]\d*$` | `tx-20261128T091403Z-3fa2-1` |
| R6 | Status file | `$XDG_RUNTIME_DIR/aisle/<R5>.json` | | `/run/user/1000/aisle/tx-20261128T091403Z-3fa2-1.json` |
| R7 | AUR review | package base | valid package name | `visual-studio-code-bin` |
| R8 | AUR commit | 40 lowercase hex | `^[0-9a-f]{40}$` | `a856562dc26bb1ea060e167983cd22ca6bcac9ec` |
| R9 | App / desktop / Wayland ID | `aisle` | fixed | `aisle` |
| R10 | Plugin ID | `aisle` | `^[A-Za-z0-9][A-Za-z0-9._-]*$`, not `omarchy.*` | `aisle` |
| R11 | Flathub component | Flathub `<id>` | as published | `md.obsidian.Obsidian` |

A queue holds at most one item per R1 (adding the opposite action replaces the existing item).

---

## 4. API Endpoints

### 4.1 CLI (process interface)

All CLI endpoints: no window; stdout = result; stderr = errors; exit 0 success, 1 failure (EVT-039); with `--json`, exactly one JSON document on stdout, errors as the §6 envelope (EVT-040). CLI endpoints that need AUR data use the cached F6 and refresh it per EVT-042.

**API-01 `aisle open`**
- Request: `["aisle","open"]`
- Response: GUI starts, or the running instance is raised (API-06) and this process exits 0 (EVT-007). No stdout.

**API-02 `aisle search <query> [--aur] [--json]`**
- Request: `["aisle","search","obsid","--aur","--json"]`. `query` trimmed, 1..128 chars; `--aur` includes AUR packages (the CLI form of the session toggle).
- Response:
```json
{
  "query": "obsid",
  "results": [
    {"listing_id": "pkg:extra/obsidian", "kind": "basic", "name": "obsidian", "summary": "A powerful knowledge base that works on top of a local folder of plain text Markdown files",
     "packages": [{"id": "pkg:extra/obsidian", "source": "repo", "version": "1.10.6-1", "installed_version": null}]},
    {"listing_id": "pkg:aur/obsidian-bin", "kind": "enriched", "name": "Obsidian", "summary": "Markdown-based knowledge base",
     "screenshot_attribution": "Screenshots from Flathub",
     "packages": [{"id": "pkg:aur/obsidian-bin", "source": "aur", "version": "1.10.6-1", "installed_version": null}]}
  ],
  "aur": {"included": true, "status": "ok", "dump_age_s": 3120}
}
```

**API-03 `aisle info <package-id> [--json]`**
- Request: `["aisle","info","pkg:aur/visual-studio-code-bin","--json"]`
- Response:
```json
{
  "package": {
    "id": "pkg:aur/visual-studio-code-bin", "name": "visual-studio-code-bin", "pkgbase": "visual-studio-code-bin",
    "source": "aur", "version": "1.106.2-1", "installed_version": "1.106.1-1",
    "description": "Visual Studio Code (vscode)", "url": "https://code.visualstudio.com/",
    "download_size": null, "installed_size": null,
    "depends": ["libxkbfile", "gnupg", "gtk3"], "optdepends": null, "licenses": ["custom: commercial"],
    "aur": {"maintainer": "dcelasun", "num_votes": 1412, "popularity": 18.4, "out_of_date": null,
            "first_submitted": 1452017123, "last_modified": 1795850000},
    "trust_signals": [],
    "enrichment": {"flathub_id": "com.visualstudio.code", "tier": 1},
    "aur_dump_age_s": 3120
  }
}
```

**API-04 `aisle updates [--json]`**
- Request: `["aisle","updates","--json"]` (also the plugin's call, EVT-038)
- Response:
```json
{
  "checked_at": 1795856100,
  "repo": [{"name": "mesa", "from": "1:25.2.6-1", "to": "1:25.2.7-1"}],
  "aur": [{"name": "visual-studio-code-bin", "pkgbase": "visual-studio-code-bin", "from": "1.106.1-1", "to": "1.106.2-1",
           "head_commit": "a856562dc26bb1ea060e167983cd22ca6bcac9ec", "reviewed": false}],
  "total": 2,
  "unreviewed_aur": 1,
  "aur_dump_age_s": 3120
}
```

**API-05 `aisle step --status <file> -- <argv…>`** (internal; started only by the shelf)
- Request: `["aisle","step","--status","/run/user/1000/aisle/tx-20261128T091403Z-3fa2-1.json","--","omarchy-pkg-add-curated","firefox"]`
- Response: child output on the terminal; F3 written; exit code = child exit code, or `128 + signal`.

### 4.2 Single-instance socket

**API-06 `raise`** on F4
- Request (one line, UTF-8): `{"cmd":"raise"}`
- Response: `{"ok":true}`

### 4.3 Backend interface (QML → C++ `backend` object)

Methods are `Q_INVOKABLE`; results arrive as the return value (synchronous) or a `NOTIFY` signal (asynchronous). Errors use the §6 envelope.

| ID | Method / property | Request | Response |
|---|---|---|---|
| API-07 | `search(string query)` → async `searchResults` | `"obsid"` | `results` as API-02, plus `aur.status ∈ {ok, disabled, unavailable, stale}`; empty query → browse view (browse-hidden AUR packages excluded) |
| API-08 | `detail(string listingId)` → async `detailReady` | `"pkg:aur/obsidian-bin"` | Listing (§1.2) with full Package objects; AUR packages include `aur`, `trust_signals` and `enrichment` (as API-03) |
| API-09 | `queueAdd(string packageId)` → sync | `"pkg:extra/firefox"` | `{"item": {"id":"q:install:pkg:extra/firefox","action":"install"}, "count": 3}` or error |
| API-10 | `queueUndo()` → sync | — | `{"count": 2, "undone": "q:install:pkg:extra/firefox"}` |
| API-11 | `queueRedo()` → sync | — | `{"count": 3, "redone": "q:install:pkg:extra/firefox"}` |
| API-12 | `planQueue()` → sync | — | TransactionPlan (below) |
| API-13 | `startTransaction(string transactionId, bool offlineAcknowledged)` → async `transactionChanged`, `stepChanged` | `"tx-20261128T091403Z-3fa2", false` | `{"transaction_id": "...", "state": "running"}` or error |
| API-14 | `reviewOpen(string pkgbase)` → async `reviewReady` | `"visual-studio-code-bin"` | Review (below) |
| API-15 | `reviewAccept(string pkgbase, string commit)` → sync | `"visual-studio-code-bin", "a856…c9ec"` | `{"pkgbase": "...", "accepted_commit": "...", "state": "accepted"}` |
| API-16 | `reviewSkipForRun(string pkgbase)` → sync (Updates tab only) | `"visual-studio-code-bin"` | `{"pkgbase": "...", "state": "skipped_for_run"}` |
| API-17 | `updatesCheck(bool force)` → async `updatesChanged` | `true` | UpdateSet (API-04 shape) or error |
| API-18 | `planUpdateAll()` → async `planReady` (it may refresh F6 first) | — | TransactionPlan with one step `omarchy update` |
| API-19 | `setAurEnabled(bool enabled)` → sync | `true` | `{"aur_enabled": true, "notice": "AUR packages are user-submitted and not vetted by Arch."}` |
| API-20 | `requestQuit()` → sync | — | `{"action": "quit"}` \| `{"action": "confirm_discard_queue", "count": 3}` \| `{"action": "offer_quit_when_finished"}` |
| API-21 | `setQuitWhenFinished(bool)` → sync | `true` | `{"quit_when_finished": true}` |
| API-22 | property `theme` (NOTIFY `themeChanged`) | — | `{"accent": "#3d7bff", "radius": 0, "fallback": false}` |
| API-23 | property `language` (NOTIFY `languageChanged`) | — | `{"code": "pt-BR", "rtl": false}` |
| API-24 | property `environment` (NOTIFY `environmentChanged`) | — | `{"omarchy": true, "helpers_missing": [], "runtime_dir_ok": true, "appstream_loaded": true, "state_dir_writable": true, "cache_dir_writable": true, "online": true}` |
| API-25 | property `leftoverOutcomes` (set once at start, EVT-008) | — | `[{"step_id": "tx-20261127T221010Z-9b1c-1", "result": {"exit": 0}, "finished_at": 1795812630}]` |
| API-26 | `dismissLeftoverOutcomes()` → sync | — | `{"deleted": 1}` |
| API-31 | property `catalogue` (NOTIFY `catalogueChanged`) | — | `{"aur_dump": {"state": "fresh", "age_s": 3120}, "flathub": {"state": "fresh", "age_s": 3130, "arch": "x86_64"}, "match_index": {"state": "ready", "built_at": 1795847320}}` |

TransactionPlan (API-12 response):
```json
{
  "transaction_id": "tx-20261128T091403Z-3fa2",
  "kind": "apply_queue",
  "items": [
    {"id": "q:remove:pkg:extra/gimp", "package": "gimp", "action": "remove", "source": "repo"},
    {"id": "q:install:pkg:extra/firefox", "package": "firefox", "action": "install", "source": "repo"},
    {"id": "q:install:pkg:aur/visual-studio-code-bin", "package": "visual-studio-code-bin", "action": "install", "source": "aur"}
  ],
  "steps": [
    {"index": 1, "argv": ["omarchy-pkg-drop", "gimp"], "requires_sudo": true},
    {"index": 2, "argv": ["omarchy-pkg-add-curated", "firefox"], "requires_sudo": true},
    {"index": 3, "argv": ["omarchy-pkg-aur-add", "visual-studio-code-bin"], "requires_sudo": true}
  ],
  "notices": ["Installs and removals are not snapshotted."],
  "online": true
}
```

Review (API-14 response, diff mode):
```json
{
  "pkgbase": "visual-studio-code-bin",
  "mode": "diff",
  "head_commit": "a856562dc26bb1ea060e167983cd22ca6bcac9ec",
  "baseline_commit": "cb43f84828ab4f9700f7c6f9c6d7a923d4cfaff0",
  "content": "diff --git a/PKGBUILD b/PKGBUILD\n@@ -1,4 +1,4 @@\n-pkgver=1.106.1\n+pkgver=1.106.2\n",
  "optdepends": ["glib2: needed for move to trash functionality"],
  "trust_signals": [{"kind": "few_votes", "value": 7}]
}
```

### 4.4 Plugin interface

| ID | Endpoint | Request | Response |
|---|---|---|---|
| API-27 | Plugin manifest `manifest.json` | Read by `omarchy-shell` | `{"schemaVersion":1,"id":"aisle","name":"Aisle","version":"1.0.0","kinds":["bar-widget"],"entryPoints":{"barWidget":"AisleWidget.qml"},"barWidget":{"defaultSection":"right"}}` |
| API-28 | Plugin activation, Aisle missing (EVT-036) | `["omarchy-launch-floating-terminal-with-presentation","omarchy-pkg-add-curated","aisle"]` | Floating terminal with Omarchy's install; the plugin re-checks `/usr/bin/aisle` when it closes |
| API-29 | Plugin activation, Aisle present (EVT-037) | `["aisle","open"]` | API-01 |
| API-30 | Plugin badge refresh (EVT-038) | `["aisle","updates","--json"]` every 6 h | API-04; badge = `total`; hidden when `total == 0` (STA-014) |

---

## 5. API to DB Mapping

**Conventions.** `FS` = U+001F and `LS` = U+001E, passed as raw bytes in argv, never through a shell. Normalised URL, normalised name, name-similar, Tier 1/2 match and browse-hidden are as defined in `spec.md`.

**Network seams.** Send Aisle's direct HTTP requests through `HttpClient`. Run the listed `git` and `checkupdates` commands through `ProcessRunner`. Their own egress is limited to the documented AUR Git URLs and the configured repository mirrors, respectively.

**Download gate** (every request for F6 or F7):
1. `flock(fetch-state.lock, LOCK_EX)`; read F2 (MIG-003 if absent; EDG-035 if invalid).
2. Re-check the age rule that triggered the request (another process may have just refreshed); if no longer due, unlock and use the cache.
3. Drop `aur_dump.downloads` values `≤ now − 86400`. If `suspended_until[host] > now` → `E_HOST_SUSPENDED`. For F6, if `len(downloads) ≥ 12` → `E_DOWNLOAD_BUDGET` (STA-006).
4. `GET` with `If-None-Match: <etag>` (UBI-037), 120 s timeout (UNW-034), body streamed to `<file>.part`.
5. **304:** set `checked_at = now`; delete `.part` (EVT-047, EDG-052). **200:** validate (UNW-036 / UNW-037); valid → `rename` over F6/F7, set `etag`, `last_modified`, `fetched_at = checked_at = now`, append `now` to `downloads` (F6 only); invalid → delete `.part`, keep the cache. **429:** `suspended_until[host] = now + 3600` (UNW-016). **Timeout or truncated body:** delete `.part` (EDG-051).
6. Write F2 (temp file + rename); unlock. On a 200, start EVT-048.

### 5.1 Catalogue load (shared by API-02, API-03, API-07, API-08, API-31)

| Order | Operation | Result |
|---|---|---|
| 1 | `expac -S -l <LS> <format>`, `<format>` = `%r`,`%n`,`%e`,`%v`,`%d`,`%k`,`%m`,`%u`,`%L`,`%D`,`%o` joined by `<FS>` | One record per sync package → Package (`repo` from `%r`) |
| 2 | `expac -Q <format>`, `<format>` = `%n<FS>%v` | name → `installed_version` |
| 3 | `pacman -Qmq` | Foreign package names |
| 4 | `AppStream::Pool pool; pool.setFlags(Pool::FlagLoadOsCatalog \| Pool::FlagLoadOsMetainfo \| Pool::FlagLoadOsDesktopFiles); pool.setLocale(<code>); pool.load()` | `false` → UNW-010; X3 + X12 in one pool (UBI-036) |
| 5 | `pool.componentsByKind(Component::KindDesktopApp)`; per component `id()`, `name()`, `summary()`, `description()`, `icons()`, `screenshotsAll()` → `images()` → `url()`, `categories()`, `url(Component::UrlKindHomepage)`, `packageNames()` | Rich Listings joined to Packages by `packageNames` |
| 6 | Every sync Package without a rich Listing | Basic Listing `pkg:<repo>/<name>` (UBI-022) |
| 7 | **AUR (only if AUR data needed and F6 cached):** inflate F6 (zlib, gzip mode), `QJsonDocument::fromJson` → array; per object build Package (`id = pkg:aur/<Name>`, `pkgbase = PackageBase`, `version = Version`, `description`, `url = URL`, `depends = Depends`, `licenses = License`, `optdepends = null`) and AurMeta (`Maintainer`, `NumVotes`, `Popularity`, `OutOfDate`, `FirstSubmitted`, `LastModified`); set `browse_hidden` | AUR Packages; no F6 → STA-016 |
| 8 | **Flathub (only if the AUR source is enabled and F7 cached):** `AppStream::Metadata md; md.setFormatStyle(Metadata::FormatStyleCatalog); md.setLocale(<code>); md.parseFile(F7, Metadata::FormatKindXml)`; keep `md.components()` of `Component::KindDesktopApp`; build `homepage_map: normalised URL → {id}` and `last_map: lower(last ID segment) → {id}` | Flathub index; no F7 → STA-017 |
| 9 | **Match:** F8 reusable (MIG-005) → load it; else, for each AUR package: `ids = homepage_map[normalised URL]`, `\|ids\| = 1` and name-similar → tier 1; else `ids = last_map[normalised name]`, `\|ids\| = 1` → tier 2; else none (UNW-038, EDG-045); write F8 | Enrichment per AUR package |
| 10 | AUR Packages with Enrichment → enriched Listing: icon = first `Icon::kind() == Remote` URL (else null), screenshots hosted on `dl.flathub.org`, categories, summary, `screenshot_attribution = "Screenshots from Flathub"`; other AUR Packages → basic Listing with a letter tile (EDG-054) | |
| 11 | Same name in several sources | Options ordered `omarchy`, `core`, `extra`, `multilib`, `aur` (UBI-029) |

Steps 7–10 run on a background thread; the previous index stays in service until they finish (EVT-048, NFR-032).

### 5.2 Endpoint mapping

| Endpoint | Exact query shape / transaction logic | Spec |
|---|---|---|
| API-01 | `QLocalSocket::connectToServer(F4)`; success → send API-06, read reply, `exit(0)`. Failure → `QFile::remove(F4)`; `QLocalServer::listen(F4)`; read F9 into `Session.aur_enabled` (absent → false; invalid → EDG-055) (UBI-038); read theme (API-22) and language (API-23) before the first frame; start §5.1; if AUR data needed and F6 is absent or `now − aur_dump.fetched_at > 21600` → download gate for F6 (EVT-042); if the AUR source is enabled and F7 is absent or `now − flathub.fetched_at > 604800` → download gate for F7 (EVT-045). | EVT-001, EVT-007, EVT-042, EVT-045 |
| API-02, API-07 | `q = trim(query)`. `\|q\| = 0` → browse view: all Listings except browse-hidden AUR packages (UBI-031, EDG-001). `\|q\| = 1` → Listings whose name starts with `q`, cap 200 (EDG-002). `\|q\| ≥ 2` → `pool.search(q)` mapped to rich Listings ∪ Listings whose name or description contains `q` case-insensitively (EDG-003), with AUR Packages included only if `aur_enabled` / `--aur` (STA-004, CPX-007) and browse-hidden packages included (UBI-032). Rank: exact name, AppStream order, name prefix, the rest; cap 200. `aur.status` = `disabled` (toggle off), `unavailable` (no F6), `stale` (F6 older than 6 h), else `ok`. No network. | EVT-010, CPX-007, UBI-030–032 |
| API-03, API-08 | Lookup in §5.1 data; unknown → `E_PACKAGE_NOT_FOUND`. AUR TrustSignals from AurMeta: `maintainer = null` → orphaned; `out_of_date ≠ null` → out_of_date; `now − last_modified ≥ 63 072 000` → stale; `num_votes < 10` → few_votes. Screenshots requested only now (NFR-018), 10 s timeout each (UNW-019); enrichment icons requested only while the card is visible (NFR-033). No network for metadata. | EVT-011, EVT-012, UNW-025–028 |
| API-09 | Validate `packageId` against R1 (UNW-032); not in §5.1 → `E_PACKAGE_NOT_FOUND`. Action = `install` if `installed_version = null`, else `remove` (EVT-016/017). Queue at 50 → `E_QUEUE_FULL` (CPX-012). Existing item for the same R1 → replace. AUR install with no `reviewed_this_session[pkgbase]` → `E_REVIEW_REQUIRED` and open API-14 (EVT-028). Push the edit onto the undo stack; clear the redo stack. | EVT-016, EVT-017, CPX-012 |
| API-10 / API-11 | Pop the undo/redo stack; apply the inverse/forward edit. | EVT-018, EVT-019 |
| API-12 | **Pre-checks, in order:** `access("/usr/bin/omarchy", X_OK)` (UNW-009); each helper on `PATH` (UNW-008); `$XDG_RUNTIME_DIR` set, non-empty, MIG-004 passes (UNW-005); no running transaction (STA-001); every AUR install item has a `reviewed_this_session` entry; every name matches R1. **Steps:** removes → `["omarchy-pkg-drop", names…]`; repo and Omarchy-repo installs → `["omarchy-pkg-add-curated", names…]`; AUR installs → `["omarchy-pkg-aur-add", names…]`; empty groups omitted; order drop → add-curated → aur-add. Assign R4. | EVT-020, EVT-021, UBI-003–005 |
| API-13 | Re-check `stat("/var/lib/pacman/db.lck")` absent (UNW-006). Offline and not acknowledged → `E_OFFLINE_CONFIRM` (CPX-011). Per step: create the R6 path; `QMLTermSession.shellProgram = "/usr/bin/aisle"`, `shellProgramArgs = ["step","--status",R6,"--",argv…]`; `startShellProgram()`; write `$ ` + argv to the shelf (UBI-010); expand the shelf (EVT-022); if `requires_sudo` and the shelf is collapsed, expand and focus it (CPX-008). `QFileSystemWatcher` on `$XDG_RUNTIME_DIR/aisle/`: R6 appears → parse F3 (invalid → UNW-003) → `exit = 0` → next step (EVT-024), else UNW-001. `finished()` with no F3 after 5 s → UNW-002. Last step succeeds → re-run §5.1 steps 2–5; write F1 for each AUR step (EVT-030); delete the F1 entry of each foreign package removed by `omarchy-pkg-drop` (§10); `unlink(R6)` once recorded; after an AUR install, reload the pool (EVT-049). Unfocused window → notification (§8.10). | EVT-022–026, EVT-049, UNW-001–003, UNW-006 |
| API-05 | Parse `--status <file> -- argv…`. `unsetenv("OMARCHY_PKG_DEFER")`, `unsetenv("OMARCHY_PKG_QUEUE_FILE")`, `unsetenv("OMARCHY_UPDATE_UNATTENDED")`. `signal(SIGHUP, SIG_IGN)` (UNW-007). `fork()`; child: `execvp(argv[0], argv)`, on failure `_exit(127)` (UNW-004). Parent: `waitpid`; `WIFEXITED` → `{"exit":WEXITSTATUS}`; `WIFSIGNALED` → `{"signal":WTERMSIG}`; write F3 atomically; exit with the same code (or `128+signal`). | EVT-027, UNW-004, UNW-007 |
| API-14 | Validate pkgbase (R7). **Head:** from the UpdateSet if opened from the Updates tab; otherwise `git ls-remote https://aur.archlinux.org/<pkgbase>.git HEAD` (git request 1). **Baseline:** F1 `reviews[pkgbase].commit`. **Full mode** (no baseline): `git clone --depth 1 https://aur.archlinux.org/<pkgbase>.git F5` (git request 2); `git -C F5 rev-parse HEAD` ≠ head → use the clone's commit; content = every file in `git -C F5 ls-files`, PKGBUILD first; `optdepends` from `F5/.SRCINFO` lines `optdepends = …`. **Diff mode** (baseline ≠ head; head already known from the UpdateSet): `GET https://aur.archlinux.org/cgit/aur.git/rawdiff/?h=<pkgbase>&id=<head>&id2=<baseline>` (git request 1) and `GET https://aur.archlinux.org/cgit/aur.git/plain/.SRCINFO?h=<pkgbase>&id=<head>` (git request 2) for `optdepends`. Baseline = head → `not_needed`. Failure or 10 s timeout → `E_REVIEW_FETCH` (UNW-020). | EVT-028, EVT-041, UNW-020–022, NFR-031 |
| API-15 | `commit` must equal the open Review's `head_commit`, else `E_REVIEW_STALE`. Set `reviewed_this_session[pkgbase] = commit`; mark `UpdateSet.aur[pkgbase].reviewed = true`; `rm -rf F5`. No F1 write (F1 is written only after the step succeeds, EVT-030). | EVT-029 |
| API-16 | Updates-tab review only: add pkgbase to `skipped_for_run`; F1 unchanged; cleared when the next `update_all` transaction ends. | CPX-006 |
| API-17 / API-04 | `force = false` and `now − checked_at < 900` → cached UpdateSet (EVT-031). `force = true` and `now − last_manual < 60` → `E_RECHECK_TOO_SOON` (CPX-013). **Repo:** `checkupdates --nocolor`, 120 s timeout; exit 0 → parse lines with `^(\S+) (\S+) -> (\S+)$`; exit 2 → `repo = []` (EVT-032); exit 1 or timeout → `E_CHECKUPDATES_FAILED` (UNW-030). **AUR:** `pacman -Qmq`; empty → `aur = []`; else (CLI only: refresh F6 per EVT-042 first) for each foreign name: absent from F6 → "Not in the AUR" (UNW-024); `vercmp <installed> <F6 Version>` prints `-1` → candidate; for each candidate `git ls-remote https://aur.archlinux.org/<PackageBase>.git HEAD` → `head_commit`; `reviewed = (F1 baseline = head_commit) ∨ (reviewed_this_session[pkgbase] = head_commit) ∨ (pkgbase ∈ skipped_for_run)`. No F6 → AUR part `unavailable` (STA-016). Writes nothing except, via the gate, F2/F6. | EVT-031–033, STA-005, UNW-024, UNW-030 |
| API-18 | Pre-checks as API-12. AUR data needed and `now − aur_dump.fetched_at > 900` → download gate for F6 (EVT-043); `E_DOWNLOAD_BUDGET` → continue with the cached F6 and show its age (CPX-014). Re-run the AUR part of API-17, including `git ls-remote` per candidate (EVT-044, EDG-053). An item with `reviewed = false` → `E_REVIEW_REQUIRED` with the first such pkgbase (STA-008, CPX-005). Empty UpdateSet → `E_NOTHING_TO_UPDATE` (STA-013). Plan = one step `["omarchy","update"]`, `requires_sudo = true`; notice "Omarchy will take a snapshot before updating." (EVT-035). Runs through API-13. A failed repo install step offers this plan (UNW-031). | EVT-034, EVT-035, EVT-043, EVT-044, CPX-014 |
| API-19 | `Session.aur_enabled = enabled`; `flock(settings.lock, LOCK_EX)`, write F9 (temp file + rename; MIG-006 if absent), unlock (EVT-050); state directory not writable → keep the value for this session only (UNW-029). `true` → return the notice (EVT-013); if F6 is absent or older than 6 h → download gate for F6; if F7 is absent or older than 7 days → download gate for F7 (EVT-046); then §5.1 steps 7–10. | UBI-023, UBI-038, EVT-013, EVT-046, EVT-050 |
| API-20 / API-21 | Transaction running → `offer_quit_when_finished`; never signals the step (CPX-001). Else queue non-empty → `confirm_discard_queue` (CPX-002). Else → `quit` (CPX-003). `setQuitWhenFinished(true)` → `QCoreApplication::quit()` when the transaction ends (CPX-004). | CPX-001–004 |
| API-22 | Read `~/.local/state/omarchy/current/theme/colors.toml`, TOML key `accent`; must match `^#[0-9A-Fa-f]{6}$`, else `#FFD60A` (UNW-011). `hyprctl -j getoption decoration:rounding`, 1 s timeout → `.int`, integer ≥ 0, else 0 (UNW-012). Read `…/current/theme.generation`. `QFileSystemWatcher` on the directory `~/.local/state/omarchy/current/`: `theme.generation` content ≠ cached → re-read (EVT-003); `theme/` missing → retry 3 × 100 ms (CPX-009); re-add the watch after every event (EVT-004). Re-read on window focus (EVT-002). | EVT-001–004, UNW-011, UNW-012, CPX-009 |
| API-23 | First line of `~/.config/omarchy/language`, trimmed; absent or no `:/i18n/<code>.json` → `en` (UNW-013). Chain `<code>` → `<base>` → `en` (EDG-040). `QFileSystemWatcher` on the file and on `~/.config/omarchy/`; on change → reload and `engine.retranslate()` (EVT-005). The pool and Flathub `Metadata` locales follow on the next §5.1 run. | EVT-005, UNW-013, UNW-014 |
| API-24 | `access("/usr/bin/omarchy", X_OK)`; each helper on `PATH`; MIG-004 check; `pool.load()` result; `access(~/.local/state/aisle, W_OK)` and `access(~/.cache/aisle, W_OK)` (created if absent); `online` per the spec definition. `cache_dir_writable = false` → no downloads (UNW-033). Re-evaluated at start and on focus. | UNW-005, UNW-008–010, UNW-029, UNW-033 |
| API-25 / API-26 | At GUI start: list `$XDG_RUNTIME_DIR/aisle/tx-*.json`; for each valid F3, `finished_at` = file `mtime`; invalid → UNW-003. API-26: `unlink` each listed file. | EVT-008 |
| API-31 | From F2 (`fetched_at`, ETags), file presence of F6/F7, §5.1 thread state and F8 `built_at`. States per §7.6 and §7.7. Emits `catalogueChanged` when any of them changes. | STA-016, STA-017, EVT-048 |
| API-06 | `QLocalServer::newConnection` → read one line → `{"cmd":"raise"}` → `window.raise(); window.requestActivate()` → reply `{"ok":true}`. | EVT-007 |
| API-27–API-30 | API-27: static file validated by `omarchy-plugin-validate`. API-28: `QFile::exists("/usr/bin/aisle")` false → spawn argv. API-29: spawn argv. API-30: 6 h timer → spawn argv, parse stdout JSON, badge = `total`. | EVT-036–038, UBI-025 |

---

## 6. Error model

Envelope (CLI `--json` stdout on failure, backend method errors, notifications):

```json
{"error": {"code": "E_DOWNLOAD_BUDGET", "message": "AUR data was downloaded 12 times in the last 24 h. Using data from 3 h ago.", "retryable": true, "retry_after_s": 5400, "details": {"downloads_24h": 12}}}
```

`retryable` means the same request can succeed when repeated unchanged and without user intervention. “yes” serialises as `true`. Both “no” and “after user action” serialise as `false`. A numeric `retry_after_s` is that integer. A rule-based delay is the integer seconds remaining from now, computed at runtime using `Clock`. “—” serialises as `null`, including for retryable errors with no fixed delay such as `E_TX_RUNNING`. Error envelopes exclude both `W_*` codes. Report `W_THEME_FALLBACK` on stderr only and convey `W_DUMP_STALE` through the existing successful-response fields.

| Code | Message template | Retryable | `retry_after_s` | Spec |
|---|---|---|---|---|
| `E_INVALID_NAME` | "“%1” is not a valid package name." | no | — | UNW-032 |
| `E_PACKAGE_NOT_FOUND` | "No package %1 in your repositories or the AUR." | no | — | EVT-011 |
| `E_QUEUE_FULL` | "The queue holds 50 items, the maximum." | after user action | — | CPX-012 |
| `E_TX_RUNNING` | "A transaction is already running." | yes | — | STA-001 |
| `E_PACMAN_LOCKED` | "Another package operation is running." | yes | 5 | UNW-006 |
| `E_RUNTIME_DIR` | "Can't use the runtime directory: %1." | no | — | UNW-005 |
| `E_HELPER_MISSING` | "%1 is missing, so this action is unavailable." | no | — | UNW-008 |
| `E_NOT_OMARCHY` | "Aisle requires Omarchy 4." | no | — | UNW-009 |
| `E_APPSTREAM_MISSING` | "App details are unavailable: archlinux-appstream-data couldn't be loaded." | no | — | UNW-010 |
| `E_STATE_UNWRITABLE` | "AUR reviews and settings can't be saved in %1; they'll last until Aisle closes." | no | — | UNW-029 |
| `E_CACHE_UNWRITABLE` | "Can't write to %1, so AUR packages are unavailable." | no | — | UNW-033 |
| `E_STATE_CORRUPT` | "%1 was unreadable and has been moved to %2." | no | — | UNW-023, EDG-035, EDG-055 |
| `E_STATE_NEWER` | "%1 was written by a newer Aisle; it will be left unchanged." | no | — | §9 |
| `E_OFFLINE` | "You're offline. %1 is unavailable." | yes | 30 | STA-007 |
| `E_OFFLINE_CONFIRM` | "You're offline. Start anyway?" | after user action | — | CPX-011 |
| `E_HTTP_TIMEOUT` | "%1 didn't respond within 10 s." | yes | 0 | UNW-015 |
| `E_DOWNLOAD_TIMEOUT` | "Downloading %1 took longer than 120 s. Using the copy from %2." | yes | 0 | UNW-034 |
| `E_DOWNLOAD_BUDGET` | "AUR data was downloaded 12 times in the last 24 h. Using data from %1 ago." | yes | until oldest download + 86400 | STA-006 |
| `E_HOST_SUSPENDED` | "%1 asked Aisle to slow down. Requests resume in %2 min." | yes | until `suspended_until[host]` | UNW-016 |
| `E_DUMP_INVALID` | "The downloaded AUR data was invalid. Using the copy from %1." | yes | 0 | UNW-036 |
| `E_CATALOGUE_INVALID` | "The downloaded Flathub catalogue was invalid. Using the copy from %1." | yes | 0 | UNW-037 |
| `E_AUR_UNAVAILABLE` | "AUR packages are unavailable until AUR data has been downloaded." | yes | 0 | STA-016 |
| `E_AUR_NOT_FOUND` | "%1 isn't in the AUR." | no | — | UNW-024 |
| `E_REVIEW_REQUIRED` | "Review %1's build files first." | after user action | — | EVT-028, STA-008 |
| `E_REVIEW_FETCH` | "Couldn't fetch %1's build files: %2." | yes | 0 | UNW-020 |
| `E_REVIEW_STALE` | "%1 changed while you were reviewing it. Review the new version." | after user action | — | API-15 |
| `E_STEP_FAILED` | "Step %1 of %2 failed with exit code %3." | yes | — | UNW-001 |
| `E_STEP_SIGNALLED` | "Step %1 of %2 was stopped by signal %3." | yes | — | UNW-001 |
| `E_EXEC_FAILED` | "Couldn't run %1 (exit 127)." | no | — | UNW-004 |
| `E_STEP_UNEXPECTED` | "Step %1 of %2 ended unexpectedly." | yes | — | UNW-002, UNW-003 |
| `E_CHECKUPDATES_FAILED` | "Couldn't check for repository updates." | yes | 60 | UNW-030 |
| `E_RECHECK_TOO_SOON` | "Checked %1 s ago. Try again in %2 s." | yes | `60 − elapsed` | CPX-013 |
| `E_NOTHING_TO_UPDATE` | "Up to date." | no | — | STA-013 |
| `W_DUMP_STALE` | (warning) "AUR data is %1 old." | — | — | STA-006, UNW-035 |
| `W_THEME_FALLBACK` | (warning, stderr only) "Theme accent unavailable; using #FFD60A." | — | — | UNW-011 |

CLI exit code is 1 for every `E_*` code; `W_*` codes never change the exit code.

---

## 7. Entity lifecycle states and valid transitions

### 7.1 QueueItem

| From | Event | To |
|---|---|---|
| — | API-09 succeeds | `queued` |
| `queued` | API-10 (undo of its add) | `removed` |
| `removed` | API-11 | `queued` |
| `queued` | API-09 with the opposite action for the same R1 | `replaced` (new item `queued`) |
| `queued` | API-13 starts | `committed` |
| `queued` | quit confirmed (CPX-002) | `discarded` |

### 7.2 Transaction

| From | Event | To |
|---|---|---|
| — | API-12 / API-18 | `planned` |
| `planned` | user cancels the confirmation | `cancelled` |
| `planned` | API-13, offline, not acknowledged | `awaiting_offline_confirm` |
| `awaiting_offline_confirm` | API-13 with `offlineAcknowledged = true` | `running` |
| `awaiting_offline_confirm` | user cancels | `cancelled` |
| `planned` | API-13, pre-checks pass | `running` |
| `planned` | API-13, a pre-check fails | `rejected` |
| `running` | last step `succeeded` | `succeeded` |
| `running` | a step `failed` or `signalled` | `failed` |
| `running` | a step `ended_unexpectedly` | `ended_unexpectedly` |

`succeeded`, `failed`, `ended_unexpectedly`, `cancelled` and `rejected` are terminal. Only one transaction may be `running` (STA-001).

### 7.3 Step

| From | Event | To |
|---|---|---|
| — | plan built | `pending` |
| `pending` | previous step `succeeded` (or it is step 1) | `running` |
| `pending` | an earlier step did not succeed | `skipped` |
| `running` | F3 `exit = 0` | `succeeded` |
| `running` | F3 `exit ≠ 0` | `failed` |
| `running` | F3 `signal` | `signalled` |
| `running` | session ended + no F3 after 5 s, or invalid F3 | `ended_unexpectedly` |

### 7.4 Review

| From | Event | To |
|---|---|---|
| — | API-14 called | `fetching` |
| `fetching` | fetched; baseline = head | `not_needed` |
| `fetching` | fetched | `open` |
| `fetching` | failure or timeout | `fetch_failed` |
| `open` | API-15 with a matching commit | `accepted` |
| `open` | API-16 (Updates tab only) | `skipped_for_run` |
| `open` | user closes | `closed` |
| `accepted` | the step that installs/updates it succeeds | `recorded` (F1 written) |
| `skipped_for_run` | the `update_all` transaction ends | — (cleared) |

### 7.5 UpdateSet

| From | Event | To |
|---|---|---|
| — / `stale` | API-17 or API-04 | `checking` |
| `checking` | both checks complete | `fresh` |
| `checking` | the repo or AUR check fails | `partial` (the failed part is marked unavailable) |
| `fresh` / `partial` | 900 s elapse | `stale` |
| any | an `update_all` transaction ends | `stale` |

### 7.6 Cached download (F6 AUR dump, F7 Flathub catalogue)

| From | Event | To |
|---|---|---|
| `absent` | download gate → 200, valid | `fresh` |
| `absent` | gate refused, failure or invalid body | `absent` |
| `fresh` | age > 6 h (F6) or > 7 days (F7) | `stale` |
| `stale` / `fresh` | download gate starts | `refreshing` (cached copy still served) |
| `refreshing` | 200, valid | `fresh` (new file) |
| `refreshing` | 304 | `fresh` (same file, new `checked_at`) |
| `refreshing` | failure, timeout, invalid body, 429 or budget refused | previous state, cached copy kept (UNW-035) |
| any | user deletes `~/.cache/aisle/` | `absent` |

### 7.7 Match index (F8)

| From | Event | To |
|---|---|---|
| `none` | F6 and F7 both present | `building` |
| `building` | §5.1 steps 7–10 finish | `ready` (F8 written) |
| `ready` | new F6 or F7 stored, or MIG-005 condition | `building` (previous index still served) |
| `building` | F7 removed or the AUR source disabled | `none` |

### 7.8 Theme

| From | Event | To |
|---|---|---|
| — | API-22 read OK | `applied` |
| — | read fails | `fallback` |
| `applied` / `fallback` | watcher event or focus | `reloading` |
| `reloading` | read OK | `applied` |
| `reloading` | `theme/` missing after 3 retries, or invalid value | `fallback` |

---

## 8. External service contracts

### 8.1 AUR metadata dump

| Item | Contract (verified 28 Nov 2026) |
|---|---|
| URL | `GET https://aur.archlinux.org/packages-meta-ext-v1.json.gz` |
| Size | 15,135,161 bytes compressed; 127,415 packages |
| Headers | `content-type: application/gzip`, `etag`, `last-modified`, `cache-control: max-age=300` (regenerated about every 5 min) |
| Conditional requests | `If-None-Match: <etag>` → `304 Not Modified` when unchanged |
| Record fields | `ID`, `Name`, `PackageBase`, `PackageBaseID`, `Version`, `Description`, `URL`, `URLPath`, `Maintainer` (null when orphaned), `Submitter`, `NumVotes`, `Popularity`, `OutOfDate` (null when not flagged), `FirstSubmitted`, `LastModified`, `Depends`, `Keywords`, `License` |
| Not present | `OptDepends`, `MakeDepends`, `CheckDepends`, `Conflicts`, `Provides`, `Replaces` |
| Rate limiting | Not documented. Aisle caps itself at 12 full downloads per 24 h and backs off for 60 min on HTTP 429 |
| AUR RPC | Not used (UBI-030) |

### 8.2 AUR git

| Operation | Contract |
|---|---|
| Head commit | `git ls-remote https://aur.archlinux.org/<pkgbase>.git HEAD` → `<40 hex>\tHEAD` |
| Files at head | `git clone --depth 1 https://aur.archlinux.org/<pkgbase>.git <dir>` |
| Diff | `GET https://aur.archlinux.org/cgit/aur.git/rawdiff/?h=<pkgbase>&id=<new>&id2=<old>` → unified diff; `+` lines are in `<new>` |
| One file | `GET https://aur.archlinux.org/cgit/aur.git/plain/<file>?h=<pkgbase>&id=<commit>` |

### 8.3 pacman tools

| Tool | Contract |
|---|---|
| `expac -S` / `-Q` | `%r` repo, `%n` name, `%e` package base, `%v` version, `%d` description, `%k` download size (`-S` only), `%m` install size, `%u` URL, `%L` licences, `%D` depends, `%o` optional deps; `-l` sets the list delimiter (default two spaces) |
| `pacman -Qq` / `-Qmq` | One name per line; `-Qmq` lists foreign packages |
| `checkupdates --nocolor` | Lines `<name> <old> -> <new>` (`pacman -Qu` format, `[ignored]` lines dropped); exit 0 updates, 1 failure, 2 none; syncs a temporary database at `${TMPDIR:-/tmp}/checkup-db-${UID}/`, never the system database |
| `vercmp <a> <b>` | Prints `-1`, `0` or `1` |
| `/var/lib/pacman/db.lck` | Present while a pacman transaction holds the lock |

### 8.4 Omarchy helpers

| Helper | argv | Behaviour relied on | `requires_sudo` (static) |
|---|---|---|---|
| `omarchy-pkg-add-curated` | `<names…>` | With a terminal (`[[ -t 0 ]]`), non-curated names go to `omarchy-pkg-add` (`sudo pacman -S --noconfirm --needed --`); curated names use `pkexec` with no password in the local session | true |
| `omarchy-pkg-aur-add` | `<names…>` | `yay -S --noconfirm --needed`; yay calls `sudo` | true (no header) |
| `omarchy-pkg-drop` | `<names…>` | Matches `pacman -Qq`; `sudo pacman -Rns --noconfirm` | true (header) |
| `omarchy update` | — | Start confirmation, snapshot, system upgrade, `yay -Sua --noconfirm` | true (header) |
| `omarchy-launch-floating-terminal-with-presentation` | `<command…>` | Opens a floating terminal running the command (plugin bootstrap only) | n/a |

The step runner clears `OMARCHY_PKG_DEFER` and `OMARCHY_PKG_QUEUE_FILE` (together they make `omarchy-pkg-add` queue names and exit 0 without installing) and `OMARCHY_UPDATE_UNATTENDED` (suppresses `omarchy update`'s prompts).

### 8.5 `qmltermwidget` (QML module `QMLTermWidget`)

| Item | Contract |
|---|---|
| Session type | `QMLTermSession` |
| Properties | `shellProgram` (absolute path), `shellProgramArgs` (string list, excluding the program name), `initialWorkingDirectory` |
| Methods | `startShellProgram()`, `sendText(string)` |
| Signals | `finished()`: no exit code; not emitted on abnormal exit |
| Not available from QML | `setEnvironment` |

### 8.6 AppStreamQt (`appstream-qt`)

| Class | Contract |
|---|---|
| `AppStream::Pool` | `setFlags(Pool::FlagLoadOsCatalog \| Pool::FlagLoadOsMetainfo \| Pool::FlagLoadOsDesktopFiles)`, `setLocale(QString)`, `bool load()`, `lastError()`, `componentsByKind(Component::KindDesktopApp)`, `search(QString)` |
| `AppStream::Metadata` | `setFormatStyle(Metadata::FormatStyleCatalog)`, `setLocale(QString)`, `parseFile(QString, Metadata::FormatKindXml)` → `MetadataErrorNoError` on success (gzip-compressed `.xml.gz` files are decompressed by the library), `components()` |
| `AppStream::Component` | `id()`, `kind()`, `name()`, `summary()`, `description()`, `packageNames()`, `icons()`, `screenshotsAll()`, `categories()`, `url(Component::UrlKindHomepage)`, `projectLicense()` |
| `AppStream::Screenshot` / `Image` | `Screenshot::images()` → `Image::url()` |

Read-only; `appstreamcli compose` is never run.

### 8.7 Omarchy theme and language

| File | Contract |
|---|---|
| `~/.local/state/omarchy/current/theme/colors.toml` | TOML; `accent = "#rrggbb"` |
| `~/.local/state/omarchy/current/theme.generation` | Text token written by `omarchy-theme-set` after it deletes the old theme directory and moves the new one into place |
| `~/.config/omarchy/language` | One line: language code, written by `omarchy-language` |

### 8.8 Hyprland

`hyprctl -j getoption decoration:rounding` → JSON object with integer field `int`.

### 8.9 Omarchy plugin manifest

`schemaVersion` = 1; required `id`, `name`, `version`, `kinds` (non-empty array), `entryPoints` (object of relative paths that exist, with no `..`); kind `bar-widget` requires `entryPoints.barWidget`; optional `barWidget.defaultSection` ∈ {`left`, `centerBegin`, `center`, `centerEnd`, `tray`, `right`}; `id` matches `^[A-Za-z0-9][A-Za-z0-9._-]*$` and must not start with `omarchy.`.

### 8.10 Desktop notifications

D-Bus session bus, service `org.freedesktop.Notifications`, path `/org/freedesktop/Notifications`, method `Notify(s app_name, u replaces_id, s app_icon, s summary, s body, as actions, a{sv} hints, i expire_timeout) → u`. Aisle sends `("Aisle", 0, "aisle", <outcome>, <detail>, [], {}, -1)`. Omarchy's shell provides the server.

### 8.11 Flathub catalogue

| Item | Contract (verified 28 Nov 2026) |
|---|---|
| URL | `GET https://dl.flathub.org/repo/appstream/<arch>/appstream.xml.gz`, `<arch>` ∈ {`x86_64`, `aarch64`} |
| Size | x86_64: 11,345,263 bytes; aarch64: 10,689,402 bytes |
| Headers | `etag`, `last-modified`, `cache-control: max-age=604800, public` (7 days) |
| Content | AppStream catalogue XML; x86_64 holds 3,389 desktop components, all with screenshots |
| Fields used | `<id>`, `<name>`, `<summary>`, `<url type="homepage">`, `<icon type="remote">` URL, `<screenshots>` → `<image>` URLs, `<categories>` |
| Asset host | Keep screenshots hosted on `dl.flathub.org` and fetch them only when the detail view opens. Omit upstream-hosted Flathub screenshots. |
| Icons | `remote` icons are fetched by URL; `cached` and `stock` icons are not used (no icon tarball), leaving a letter tile |

---

## 9. Migration rollback strategy

| Case | Strategy |
|---|---|
| Migration `vN → vN+1` fails at load | Keep the original untouched (the `.v<N>.bak` copy exists); run in memory with defaults; show `E_STATE_CORRUPT`; no writes to that file this session |
| User downgrades Aisle (`schema_version` > supported) | Read nothing from the file and never write to it; show `E_STATE_NEWER`. F1 behaves as "no baselines" (full reviews, UNW-021); F2 behaves as "budget exhausted" (no downloads; cached F6/F7 still used); F9 behaves as "AUR source disabled" |
| F8 from another algorithm version | Rebuilt (MIG-005); it's derived data, so nothing is lost |
| Restore after a bad migration | `mv <file>.v<N>.bak <file>` with the older Aisle installed |
| Package downgrade (`pacman -U aisle-<older>.pkg.tar.zst`) | No package scriptlets touch user state; the rows above apply |
| Corrupt file (invalid JSON) | F1: UNW-023; F2: EDG-035; F9: EDG-055; F8: delete and rebuild; F6/F7: delete and re-download through the gate |
| Runtime files (F3–F5) | No migration and no rollback: invalid content is reported (UNW-003) and deleted after display |

---

## 10. Data retention and deletion policy

| Data | Location | Retained until | Deleted by |
|---|---|---|---|
| AUR review entries (F1) | `~/.local/state/aisle/aur-reviews.json` | the package base is no longer installed | Entry deleted after a successful `omarchy-pkg-drop` of that package; at GUI start, entries whose pkgbase is not in `pacman -Qm` are pruned |
| Settings (F9) | `~/.local/state/aisle/settings.json` | user choice | Rewritten on every toggle change; never deleted by Aisle |
| Fetch state (F2) | `~/.cache/aisle/fetch-state.json` | always (small); `downloads` entries 24 h each | Entries pruned on every gate read |
| AUR dump (F6), Flathub catalogue (F7), match index (F8) | `~/.cache/aisle/` | replaced on refresh; while AUR data is needed | Replaced by `rename` on refresh. At GUI start, if AUR data hasn't been needed for 30 days (no AUR source, no foreign packages), F6, F7 and F8 are deleted |
| Status files (F3) | `$XDG_RUNTIME_DIR/aisle/` | the result is recorded (live) or displayed (leftover) | `unlink` after recording; API-26 for leftovers; tmpfs cleared at logout |
| Review clones (F5) | `$XDG_RUNTIME_DIR/aisle/review-<pkgbase>/` | the review closes | `rm -rf` on close and at GUI start |
| Socket (F4) | `$XDG_RUNTIME_DIR/aisle/aisle.sock` | the GUI exits | Removed on exit; a stale socket is removed at start |
| Partial downloads (`*.part`) | `~/.cache/aisle/` | the download ends | Deleted on any non-200 outcome or invalid body, and at GUI start |
| Shelf content | memory | the GUI exits | process exit (UBI-017, NFR-023) |
| Catalogue, UpdateSet, Session | memory | the GUI exits (UpdateSet also expires after 900 s) | process exit |
| Migration backups (`.v<N>.bak`, `.bak`) | `~/.local/state/aisle/`, `~/.cache/aisle/` | 30 days | Deleted on the first successful write ≥ 30 days after creation |
| Everything | `~/.local/state/aisle/`, `~/.cache/aisle/` | user choice | `rm -rf` either directory; deleting `~/.cache/aisle/` is always safe (it re-downloads). Aisle holds no data elsewhere and sends none off the machine (NFR-017, NFR-019) |

`pacman -R aisle` removes the program only; pacman never touches either directory.

---

## Amendment log

Findings and changes to these contracts and their corresponding requirements.

| Spec ID | Finding | Change applied |
|---|---|---|
| CPX-008 | `omarchy-pkg-add-curated` and `omarchy-pkg-aur-add` declare no `omarchy:requires-sudo` header | CPX-008 now uses the **sudo map** (spec Conventions; §8.4) |
| UBI-013 | `omarchy hook install` writes to `~/.config/omarchy/hooks/`, which UBI-013 forbids | The hook option is removed from `project.md`; the directory watcher (EVT-003) is the only live theme mechanism |
| EVT-027 | `OMARCHY_PKG_DEFER` + `OMARCHY_PKG_QUEUE_FILE` make `omarchy-pkg-add` exit 0 without installing; `OMARCHY_UPDATE_UNATTENDED` suppresses prompts | EVT-027 requires the step runner to unset all three |
| NFR-021 | The socket (F4), review clones (F5), partial downloads and settings (F9) were unlisted | NFR-021 lists every file Aisle creates |
| UBI-023 | The AUR toggle couldn't persist between launches | Decided: persist it in F9 (UBI-038, EVT-050, EDG-055; UNW-029 extended) |
| NFR-009 | `checkupdates` runs `pacman -Sy` against its own temporary database | NFR-009 counts only invocations against the system database |
| NFR-031 | Update checks make one `git ls-remote` per AUR update candidate | NFR-031 covers reviews (≤ 2) and update checks (≤ 1 per candidate) |
| NFR-017 | Direct HTTP and delegated network access needed distinct scope. Some Flathub screenshots are hosted upstream. | Limit direct HTTP to the spec allowlist, preserve the documented Git and repository-mirror requests, and omit upstream-hosted Flathub screenshots (§5, §8.11). |
| NFR-021 | The file allowlist omitted the lock files and sibling temporary files specified in §1.1. SIGKILL can leave a temporary file in place. | List the three lock files and the specified sibling temporary files in NFR-021. Keep the lock files in place so all contenders use the same inode. |
| EVT-039, EVT-040 | §6 needed a mapping from the retry rules to JSON and a definition of how warnings are reported. | Define the boolean, integer and null encodings, use `Clock` for rule-based delays, and keep warnings out of error envelopes. |
