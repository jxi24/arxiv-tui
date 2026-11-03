# CLAUDE.md — arxiv-tui

Guidance for AI assistants working in this repository.

---

## Project Overview

**arxiv-tui** is a C++17 terminal user interface (TUI) for browsing and managing arXiv research papers. It fetches articles from arXiv RSS feeds, persists them in a local SQLite database, and presents an interactive keyboard-driven interface built with FTXUI.

---

## Repository Layout

```
arxiv-tui/
├── CMakeLists.txt          # Root CMake config (C++17, options, dependencies)
├── Dependencies.txt        # CPM package declarations
├── CMake/                  # CMake modules (CPM, sanitizers, warnings, etc.)
├── include/Arxiv/          # Public headers (.hh)
│   ├── App.hh              # ArxivApp — TUI shell and event loop
│   ├── AppCore.hh          # AppCore — business logic, filtering, state
│   ├── Article.hh          # Article data structure
│   ├── Components.hh       # FTXUI component wrappers
│   ├── Config.hh           # YAML config loader/saver
│   ├── DatabaseManager.hh  # SQLite3 persistence interface
│   ├── Fetcher.hh          # arXiv RSS fetcher / PDF downloader
│   └── KeyBindings.hh      # Keyboard action mapping
├── src/Arxiv/              # Implementation files (.cc) + src CMakeLists.txt
│   ├── main.cc             # Entry point
│   ├── App.cc
│   ├── AppCore.cc
│   ├── Components.cc
│   ├── Config.cc
│   ├── DatabaseManager.cc
│   ├── Fetcher.cc
│   └── KeyBindings.cc
└── test/
    ├── CMakeLists.txt      # Catch2 + trompeloeil setup
    ├── unit/               # Unit test files
    ├── fixtures/           # Shared test data (test_data.hh)
    └── mocks/              # trompeloeil mock classes
```

---

## Build System

### Requirements
- CMake ≥ 3.17
- C++17-capable compiler (GCC or Clang)
- SQLite3 (system package)
- CURL (optional system package; bundled via CPM if absent)
- Internet access on first build (CPM downloads dependencies)

### External Dependencies (via CPM)

| Library | Version | Purpose |
|---------|---------|---------|
| fmt | 11.0.0 | String formatting |
| spdlog | v1.14.1 | Structured logging |
| cpr | 1.10.4 | HTTP client (arXiv API) |
| FTXUI | v7.0.3 | Terminal UI framework |
| pugixml | 1.15.0 | XML/RSS feed parsing |
| yaml-cpp | 0.7.0 | YAML config parsing |
| SQLite3 | system | Article persistence |

### CMake Targets

| Target | Type | Description |
|--------|------|-------------|
| `libarxiv-tui` | Static library | All application logic (no main) |
| `arxiv-tui` | Executable | Links `libarxiv-tui` + `main.cc` |
| `unit_tests` | Executable | Catch2 test runner |

### Build Commands

```bash
# Standard build (no tests)
cmake -B build
cmake --build build

# Build with tests
cmake -B build -DARXIV_TUI_ENABLE_TESTING=ON
cmake --build build

# Build with coverage
cmake -B build -DARXIV_TUI_ENABLE_TESTING=ON -DARXIV_TUI_COVERAGE=ON
cmake --build build

# Run the application
./build/src/Arxiv/arxiv-tui

# Run tests
cd build && ctest --output-on-failure

# Or run the test binary directly
./build/test/unit_tests
```

`compile_commands.json` is generated automatically for IDE/clangd integration.

---

## Architecture

### Initialization Flow

```
main()
  └── Paths::Resolve()               # XDG / install-prefix path resolution
       └── Config(config_file)       # Load/create YAML config
            └── ArxivApp(config)
                  ├── AppCore(config, DatabaseManager, Fetcher)
                  │     └── FetchArticles()  # Populate DB from arXiv RSS
                  └── SetupUI()             # Build FTXUI component tree
                        └── screen.Loop()   # Event loop
```

### Key Classes

**`ArxivApp`** (`App.hh/cc`)
TUI shell. Owns the FTXUI `ScreenInteractive`, all UI `Component` objects, and the background refresh thread. Delegates all data operations to `AppCore`. Manages dialogs (project, date range, search, help).

**`AppCore`** (`AppCore.hh/cc`)
Business logic. Receives `DatabaseManager` and `Fetcher` via `unique_ptr` (dependency injection). Manages filter state, article index, date range, search query, and project membership. Triggers UI refresh via callbacks.

**`DatabaseManager`** (`DatabaseManager.hh/cc`)
SQLite3 persistence layer. All virtual methods — mock-friendly for testing. File databases use WAL with a 5 s busy timeout (TUI and cron `--fetch` share the file). Every public method holds a recursive mutex (one connection is shared with the background fetch). Statement errors throw (`Stmt::for_each` no longer stops silently); schema additions use `AddColumnIfMissing`; strings are bound and read by length (NUL-safe).

**`Fetcher`** (`Fetcher.hh/cc`)
Parses arXiv RSS/XML feeds via `pugixml`. Downloads PDFs. All virtual methods. Every request goes through an injected `HttpClient` (`HttpClient.hh`; `MakeCprHttpClient()` by default, which sets the User-Agent `Fetcher::UserAgent()` and timeouts, caps bodies at `kMaxResponseBytes`, and follows at most 5 redirects, https only — `HttpClientTest.cc` runs it against a local server); `FetchSince` stops after `kMaxApiPages`; `FetchSince` API pages are spaced 3 s apart by `RequestPacer` (`SetApiPacer` in tests). `Cancel()` (called by `~AppCore`) ends the pause or request in flight and fails every later one. Network behaviour is tested with a scripted client in `FetcherNetTest.cc`. The version comes from the generated `Version.hh` (`Version.hh.in`).

**`Config`** (`Config.hh/cc`)
Loads `config.yml` from the XDG config path on startup; creates defaults if missing. Stores topics, download directory, key bindings, and runtime file paths (`db_file_`, `ranker_file_`). The db and ranker paths are not written to YAML — they are set programmatically by `main.cc` from `Paths::Resolve()` before the app is constructed.

**`Paths`** (`Paths.hh/cc`)
Resolves all runtime file locations at startup following the XDG Base Directory Specification. Config is always `XDG_CONFIG_HOME/arxiv-tui/config.yml`. Data (database, ranker, downloads) and state (log, replay, crash reports) default to the compile-time install prefix (`InstallPaths.hh`, generated from `InstallPaths.hh.in` by CMake) when this user can write there, otherwise to the XDG defaults under `$HOME`; `XDG_DATA_HOME` / `XDG_STATE_HOME` override both. `Paths::Resolve(getenv, install_data, install_state, usable)` is the testable core; `Paths::ApplyTo(config)` sets the db/ranker files and the unset download/export/keywords paths (used by both `main.cc` and the GUI, `src/GUI/main.cc`, built with `-DARXIV_TUI_BUILD_GUI=ON` and by CI's `build-gui` job).

**`KeyBindings`** (`KeyBindings.hh/cc`)
Maps string action names to `ftxui::Event` instances from the config.

**`Article`** (`Article.hh`)
Plain data struct: `link`, `title`, `authors`, `abstract`, `date` (Unix timestamp), `bookmarked`. `id()` is everything after `/abs/` (old-style ids keep their archive prefix); use `file_stem()` for file names. Convert stored or imported Unix seconds with `FromUnixSeconds` (nullopt past `system_clock`'s 1678–2262 range), never `from_time_t`.

**Background tasks** (`AppCore::Start*`)
Obsidian export, selected digest (and archive) and PDF download run on one worker thread (`StartTask`). Inputs are captured on the UI thread; the worker only uses the fetcher, the filesystem and the DB, and reports via `GetBackgroundTaskStatus()`, which the main renderer shows as a badge. Worker threads (fetch, auto-refresh, training, tasks) never touch `m_current_articles` or invoke the update callback — they set `m_needs_refetch` / `m_pending_read` for the UI thread's `TryRefetchIfNeeded()`.

**`RankingService`** (`RankingService.hh/cc`)
First piece split out of `AppCore`: owns the `Ranker`, its lock, the training thread, the model file (`LoadOrTrain`, `StartTraining(snapshot, warm_start, on_done)`) and the interest keywords, which it refits onto every model it installs. `Score`/`ScoreAll`/`Rank` are the only way views score papers. `AppCore` keeps the policy (retrain after `retrain_interval` ratings, the Recommended threshold) and must `WaitForTraining()` in its destructor because `on_done` touches it.

**`ProjectService`** (`ProjectService.hh/cc`)
Second piece split out of `AppCore`: projects as data — create (trimmed), remove, parent, membership (`Link` appends new papers to a previously exported project `.bib`), notes, Markdown/text/JSON/BibTeX export and JSON import (size cap, untrusted entries skipped, stored papers keep their metadata). No view state: `AppCore` wraps each call with the filter-list refresh and callbacks.

**`Export`** (`Export.hh/cc`)
File formats for every export (project Markdown/text/JSON, daily digest Markdown/YAML, selected digest, Obsidian notes, BibTeX file, tar archive). Pure functions over articles passed in — no DB, selection or UI state; `AppCore` gathers the data and delegates. Writes are checked after the fact (a full disk reports failure).

**`WriteFileAtomically`** (`AtomicFile.hh/cc`)
Every file the app owns or exports (config, `ranker.bin`, keywords, exports, Obsidian notes, project `.bib`) is written through it: temp file beside the target, fsync, rename. Follows symlinks; writes devices/FIFOs in place. Never write those files with a truncating `std::ofstream`.

**`BibTeX`** (`BibTeX.hh/cc`)
The single fallback BibTeX builder (`BibTeX::Build`) used by the clipboard and file exports when InspireHEP has no record: escapes `% & #`, balances braces, ASCII cite key, UTC year.

**`AuthorMatches`** (`AuthorMatch.hh/cc`)
Followed-author matching: whole last names (particles included), first initial (and first name when both spelled out), middle initials only when both give one; last name alone matches that last name.

**`Process`** (`Process.hh/cc`)
Starts external programs (`xdg-open`, `tar`, the clipboard backend) via `posix_spawnp` with an argument vector and stdio on `/dev/null` (`RunWithInput` feeds stdin through a socket, so no SIGPIPE); every descriptor above stderr is closed in the child.

**Private files**: the replay log, the log (`MakeFileLogger`, `Logging.hh`) and a new database are created 0600 and close-on-exec; `Paths::CreateDirectories` makes new data/state dirs 0700. Never build shell command strings from article data or config.

**Replay** (`Replay.hh/cc`, `--replay`)
Logs and crash reports take one path: `ReplayLog::Parse` turns either into entries (a report also gives `CrashInfo` from its first-line JSON header, control characters stripped; pre-header reports are still read), `ReplayPlayer::Run` is the only replay loop, and `ReplayPlayer::RunSandboxed` (what `--replay` calls) replays on `DatabaseManager::InMemoryCopyOf` with the ranker/keywords copied to a `mkdtemp` scratch dir. File/download actions are skipped unless `Options::file_actions`. The crash handler (`CrashHandler.cc`) is async-signal-safe: it copies the tail of the replay *file*, never touches the recorder's lock.

### Database Schema

```sql
CREATE TABLE articles (
    link            TEXT PRIMARY KEY,
    title           TEXT,
    authors         TEXT,
    abstract        TEXT,
    date            INTEGER,   -- Unix timestamp of the FIRST release; never
                               -- rewritten when arXiv re-announces a new version
    bookmarked      INTEGER DEFAULT 0,
    relevance_score REAL DEFAULT 0.0,
    category        TEXT DEFAULT '',
    is_replacement  INTEGER DEFAULT 0,
    read_at         INTEGER DEFAULT NULL,
    added_at        INTEGER DEFAULT NULL, -- when we first stored the row;
                                          -- drives the New Articles window
    updated_at      INTEGER DEFAULT NULL  -- last seen as a replacement (Updated view)
);

CREATE TABLE projects (
    name     TEXT PRIMARY KEY,
    parent   TEXT DEFAULT '',  -- sub-projects
    bib_path TEXT DEFAULT ''   -- exported .bib kept up to date
);
-- Also: tags(name), followed_authors, metadata(key, value) — fetch markers
-- (last_fetch_*, last_view_*, new_articles_anchor*) — and the FTS5 index.

CREATE TABLE project_articles (
    project_name TEXT REFERENCES projects(name) ON DELETE CASCADE ON UPDATE CASCADE,
    article_link TEXT REFERENCES articles(link) ON DELETE CASCADE ON UPDATE CASCADE,
    PRIMARY KEY (project_name, article_link)
);
-- article_ratings, project_notes and article_tags cascade the same way
-- (kLinkTables in DatabaseManager.cc).

CREATE TABLE deleted_articles (   -- schema v2
    link TEXT PRIMARY KEY, deleted_at INTEGER, added_at INTEGER
);
-- DeleteArticle records the paper here; AddArticles (fetches) skips these
-- links; AddArticle (undo, import) restores added_at and removes the row.
```

`PRAGMA foreign_keys` is on for every connection, and `PRAGMA user_version`
holds `DatabaseManager::kSchemaVersion`. `MigrateSchema` runs the numbered
migrations once each (1: rebuild the link tables with cascading keys,
dropping orphan rows; 2: `deleted_articles`); a database with a higher version is refused. Inserts
into link tables are guarded (`WHERE EXISTS`), so linking/rating/noting a
paper or project that is not stored is a no-op rather than a constraint
error. Add a new migration as the next version, not as another
`AddColumnIfMissing` call.

### UI Layout

```
┌─ Filter ─┬──────── Articles ─────────┬──── Detail ────┐
│ All       │ [Title]   Authors   Date  │ Full title     │
│ Bookmarks │ ...                       │ Authors        │
│ Today     │                           │ Abstract       │
│ Range     │                           │                │
│ Search    │                           │                │
│ [projects]│                           │                │
└───────────┴───────────────────────────┴────────────────┘
```

---

## Default Key Bindings (configurable in YAML)

| Key | Action |
|-----|--------|
| `j` / `k` | Next / previous article |
| `gg` / `G` | Jump to the top / bottom of the focused list (`ArxivApp::HandleJumpKeys`; only these two actions can be key sequences) |
| `h` / `l` | Move focus left / right between panes |
| `b` | Toggle bookmark |
| `d` | Download article PDF |
| `a` | Toggle detail view |
| `p` | Open project assignment dialog |
| `f` | Followed-authors dialog (follow/unfollow; warns on names without a first initial) |
| `x` | Delete project (asks first) |
| `E` / `M` | Rename the selected project or tag / move a project |
| `C` | Clear the selection |
| `r` | Set date range filter |
| `/` | Open search dialog |
| `?` | Toggle help overlay |
| `q` | Quit |

---

## Runtime File Layout

All paths are resolved by `Paths::Resolve()` in `main.cc` before any other
initialization. The compile-time defaults are baked in via the generated header
`include/Arxiv/InstallPaths.hh` (produced from `InstallPaths.hh.in` by
`configure_file` in `CMakeLists.txt`). XDG environment variables take
precedence over the compiled-in values at runtime.

| Location | Content | XDG override |
|----------|---------|--------------|
| `$XDG_CONFIG_HOME/arxiv-tui/config.yml` | User config (YAML) | `XDG_CONFIG_HOME` |
| `$XDG_DATA_HOME/arxiv-tui/articles.db` | SQLite article database | `XDG_DATA_HOME` |
| `$XDG_DATA_HOME/arxiv-tui/ranker.bin` | Trained ranking model | `XDG_DATA_HOME` |
| `$XDG_DATA_HOME/arxiv-tui/downloads/` | Default PDF download dir | `XDG_DATA_HOME` |
| `$XDG_DATA_HOME/arxiv-tui/exports/` | Default `export_dir` (TUI exports, via `AppCore::ExportPath`) | `XDG_DATA_HOME` |
| `$XDG_STATE_HOME/arxiv-tui/arxiv_tui.log` | Rotating spdlog output | `XDG_STATE_HOME` |
| `$XDG_STATE_HOME/arxiv-tui/replay.jsonl` | UI action replay log (rotated to `.1` at start-up when over 5 MiB) | `XDG_STATE_HOME` |
| `$XDG_STATE_HOME/arxiv-tui/crash_*.txt` | Crash reports | `XDG_STATE_HOME` |

XDG defaults (when variables are unset): `~/.config`, `~/.local/share`,
`~/.local/state`. A user-space install with `--prefix ~/.local` aligns the
compiled-in data/state paths exactly with the XDG defaults.

The `download_dir` config key overrides the default download path. If absent
from the YAML, `main.cc` sets it to `<data_dir>/downloads/` (and `export_dir`
to `<data_dir>/exports/`). Nothing is written to the working directory: the
`Config` ranker file and the `Fetcher` download directory default to empty
(no model file / absolute paths only).

## Configuration File

Location: `~/.config/arxiv-tui/config.yml` (created with defaults on first run).

```yaml
article_settings:
  download_dir: /home/user/.local/share/arxiv-tui/downloads
  topics:
    - hep-ph
    - hep-ex
    - hep-lat
    - hep-th
recommend_threshold: 3.5
retrain_interval: 5
auto_refresh_minutes: 0
scroll_margin: 3
key_mappings:
  - action: next
    key: j
  - action: previous
    key: k
  # ...
```

Note: `db_file` and `ranker_file` are **not** written to the YAML — they are
always derived from `Paths::Resolve()` at startup and set on the `Config`
object programmatically.

---

## Testing

### Framework
- **Catch2** v3.5.0 — test runner and assertions
- **trompeloeil** v47 — mock objects

### Test Files

| File | What it tests |
|------|--------------|
| `test/unit/DatabaseManagerTest.cc` | Mock-based article/project CRUD contracts |
| `test/unit/DatabaseManagerRealTest.cc` | Real SQLite behaviour (special chars, search, ratings, hierarchy, notes) |
| `test/unit/FetcherTest.cc` | RSS parsing, PDF download, error handling |
| `test/unit/AppTest.cc` | AppCore filtering, project/bookmark logic, edge cases |
| `test/unit/RankerTest.cc` | Vocabulary fitting, training, prediction, persistence |
| `test/unit/ArticleTest.cc` | `Article::id` for new- and old-style identifiers |
| `test/unit/BackgroundTaskTest.cc` | Non-blocking exports/downloads: `AppCore` background task API and TUI progress |
| `test/unit/ProcessTest.cc` | `Process::RunAndWait` / `SpawnDetached` (no-shell process launching) |
| `test/unit/PathsTest.cc` | `Paths::Resolve` fallback when the install prefix is not writable |
| `test/unit/FetcherNetTest.cc` | Fetcher over a scripted `HttpClient`: API paging and pacing, failures, streamed PDF download, InspireHEP |
| `test/unit/CliTest.cc` | `Cli::Parse` (modes, errors for unknown options / missing values / combined modes), `--help`, `--version` |
| `test/unit/AtomicFileTest.cc` | Atomic writes: a write failing half way (RLIMIT_FSIZE in a forked child) keeps the old config / ranker / keywords |
| `test/unit/ShutdownTest.cc` | Destroying `AppCore` mid-fetch, mid-refresh or mid-download returns at once (`Fetcher::Cancel`) |
| `test/unit/TodayViewTest.cc` | Today / Recommended / digests show the latest mailing (Friday's over a weekend) |
| `test/unit/CrashHandlerTest.cc` | Crash handler in forked children: report, no hang on a busy recorder, terminal restored, SIGTERM untouched |

Tests tagged `[regression]` reproduce bugs found in code review (now fixed); the `[threads]` ones are only meaningful under ThreadSanitizer (the Sanitizers CI workflow). `[background]` covers the background-task API.

### Fuzzing
- `test/fuzz/fuzz_<name>.cc` — libFuzzer targets (CI runs them with `-max_len=262144`) (`-DARXIV_TUI_ENABLE_FUZZING=ON`, Clang only; `-fno-sanitize-recover`, so UB is a crash). Harness helpers in `FuzzSupport.hh` / `CoreHarness.hh` (offline fetcher, sandboxed AppCore, GCC-safe byte reader — read input bytes in separate statements, never inside one call's argument list).
- Every testing build makes `fuzz_<name>_replay`; ctest replays `test/fuzz/corpus/<name>/`. Crashers go in the corpus as `regress_<what>` together with a unit regression test.
- CI: `.github/workflows/fuzz.yml`.

### Mocks
- `test/mocks/DatabaseManagerMock.hh` — mocks all `DatabaseManager` virtual methods; stores `NAMED_ALLOW_CALL` handles in `m_expectations` so they outlive helper function scopes
- `test/mocks/FetcherMock.hh` — mocks `Fetcher` virtual methods (same handle-lifetime pattern)

### Fixtures
- `test/fixtures/test_data.hh` — sample `Article` objects and a mock RSS XML string used across all tests

### trompeloeil expectation lifetimes

`ALLOW_CALL(obj, method())` stores its expectation handle in a compiler-generated local `auto` variable. **The expectation is destroyed as soon as that variable goes out of scope** (e.g. at the end of a constructor body or helper function). To keep an expectation alive for the lifetime of the mock object, use `NAMED_ALLOW_CALL` and push the returned `std::unique_ptr<trompeloeil::expectation>` into a `std::vector` member:

```cpp
m_expectations.push_back(
    NAMED_ALLOW_CALL(*this, MyMethod(ANY(int))).RETURN(0));
```

Inside test bodies, plain `ALLOW_CALL` is fine because the generated local variable lives until the end of the enclosing `SECTION` or `TEST_CASE` block.

---

## Test-Driven Development (TDD)

**All new behaviour must be developed using TDD.** The cycle is:

1. **Write a failing test** that captures the expected behaviour or exposes the bug.
2. **Run the test suite** and confirm the new test fails (red).
3. **Write the minimum production code** needed to make the test pass — no more.
4. **Run the test suite again** and confirm all tests pass (green).
5. **Refactor** if needed; keep tests green throughout.

### Rules

- Tests are written *before* the implementation they exercise.
- A test must fail for the right reason before any implementation is written. Commit the failing tests before the fix if that helps reviewers follow the history.
- Do not write implementation code that is not covered by a failing test.
- Do not write tests that trivially pass without any implementation work (those tests are not driving anything).
- Prefer one assertion per `SECTION`; keep each section focused on a single behaviour.

### Adding a Test
1. Identify the behaviour to specify (new feature or bug).
2. Write a `TEST_CASE` / `SECTION` in the appropriate `test/unit/` file.
3. Rebuild with `-DARXIV_TUI_ENABLE_TESTING=ON` and confirm it **fails**.
4. Implement the behaviour and confirm it **passes**.
5. Check that all other tests still pass before committing.

---

## Code Conventions

### Naming
| Kind | Convention | Example |
|------|-----------|---------|
| Classes | PascalCase | `ArxivApp`, `DatabaseManager` |
| Methods | PascalCase | `FetchArticles`, `ToggleBookmark` |
| Private member variables | `m_` prefix + snake_case | `m_current_articles`, `m_filter_index` |
| Local variables | snake_case | `article_link`, `filter_options` |
| Constants | snake_case or ALL_CAPS | `scroll_speed`, `MAX_VISIBLE` |
| Namespaces | lowercase | `Arxiv` |

### Header Style
- `#ifndef ARXIV_<NAME>` guards in `.hh` files (older style); `#pragma once` is also used — be consistent with the file being edited.
- All public declarations live in `include/Arxiv/`.
- Implementation files mirror the path under `src/Arxiv/`.

### Memory Management
- Use `std::unique_ptr` for owned heap objects (`DatabaseManager`, `Fetcher`).
- RAII throughout; no raw `new`/`delete`.

### Error Handling
- Throw exceptions for unrecoverable errors (e.g., database open failure).
- Log errors with `spdlog` at `error` level.
- Use try-catch in network/download operations.
- Avoid returning error codes; prefer exceptions or `std::optional`.

### Testability
- `DatabaseManager` and `Fetcher` expose all methods as `virtual` so they can be mocked.
- `AppCore` receives both via constructor injection (`unique_ptr`) — never construct them inside `AppCore`.

### Logging
- Use `spdlog` — the logger is initialised in `main.cc` before `ArxivApp` is constructed.
- Log levels: `trace` for detailed flow, `info` for significant events, `error` for failures.

### UI (FTXUI)
- Colours come from `TextColors::*()`, which read the current theme (`Views/Theme.cc`, `SetTheme`, config `theme` / `theme_colors`). Never hard-code colours.
- Every key-binding action has a help-overlay group in `kActionTable` (`KeyBindings.cc`); `KeyBindings::Conflicts()` reports keys bound twice. Show keys with `KeyBindings::DisplayKey`.
- Empty article lists show `ArxivApp::EmptyViewMessage()` — one line per view saying what to do next, using the user's actual keys.
- UI components are built in `ArxivApp::SetupUI()`.
- A background `std::thread` drives periodic UI refresh via `screen.PostEvent(Event::Custom)`.
- Key events are dispatched through the `event_handler` component: the help overlay, then the open dialog (`HandleDialogEvent`, modal — it consumes every key), then global `KeyBindings` (`HandleGlobalEvent`), then the focused pane. A new dialog gets a `case` in `HandleDialogEvent` and handles its own Escape.
- AppCore exposes no writable state: menus bind UI-owned indices (`filter_menu_index`, `article_menu_index`) and every change goes through `ArxivApp::SelectFilter` / `SelectArticle`. The selected project/tag name is `AppCore::CurrentProject()` / `CurrentTag()`; `FilterView::Tag`/`Project` are kinds, not indices (`kFirstTagIndex`).
- Text fields hold UTF-8: Backspace is `Utf8::PopBack` (`Utf8.hh`), never `pop_back()`. JSON is written with `error_handler_t::replace` (invalid bytes from feeds or typing must not throw).
- `TESTING` preprocessor macro is defined when building tests; use it to skip UI-only code paths if needed.

---

## Common Development Tasks

### Add a New arXiv Topic
Edit `~/.config/arxiv-tui/config.yml` and add the topic string under `article_settings.topics` (or use the Settings dialog, Topics section). Topics correspond to arXiv category identifiers (e.g., `cs.LG`, `quant-ph`).

### Add a New Key Binding
1. Define the action string in `KeyBindings.hh/.cc`.
2. Handle the action in `ArxivApp`'s event handler in `App.cc`.
3. Add a default entry in `Config.cc` (or document it for users to add to YAML).

### Add a New Filter
1. Add a filter name to `AppCore::RefreshFilterOptions()`.
2. Handle the view in `AppCore::FetchArticles()` (the `switch (GetFilterView())` that fills `m_current_articles`).
3. Update `ArxivApp` event handling if the filter requires a dialog.

### Add a New Database Table/Column
1. Modify the `CREATE TABLE` statements in `DatabaseManager.cc`.
2. Add corresponding getter/setter virtual methods to `DatabaseManager.hh`.
3. Update `DatabaseManagerMock.hh` to mock the new methods.
4. Write tests in `DatabaseManagerTest.cc`.

---

## What to Avoid

- Do not add non-virtual methods to `DatabaseManager` or `Fetcher` that need mocking — tests depend on virtual dispatch.
- Do not construct `DatabaseManager` or `Fetcher` inside `AppCore`; always inject them.
- Do not mix UI logic into `AppCore` — it should remain testable without FTXUI.
- Do not use `using namespace std;` globally; prefer explicit `std::` qualifiers.
- Do not commit `articles.db`, `arxiv_tui.log`, `replay.jsonl`, `ranker.bin`, or the `build/` directory.

---

## Completed Milestones

A brief record of what has been implemented. Consult `README.md` for user-facing detail; this section is for AI context on current codebase state.

| Version | Features |
|---------|----------|
| v0.3 | Personalised ranking — TF-IDF + MLP, 1–5 star ratings, Recommended filter, warm-start retrain, `ranker.bin` persistence |
| v0.4 | Hierarchical sub-projects, per-article notes scoped to a project, Markdown / plain text / JSON export and import |
| v0.5 | BibTeX export (individual, selection, project) with InspireHEP lookup; JSONL replay recorder, `--replay` mode, signal-based crash handler |
| v0.6 | Auto-refresh background thread, scroll margin config, fuzzy search, author subscriptions (follow/unfollow) |
| v0.7 | Multi-article selection (`Space`), bulk bookmark / project-assign / delete; article deletion with cascade; arXiv link normalisation and deduplication |
| v0.8 | Read/unread tracking (`read_at` timestamp), Unread filter, dimmed read articles, `--fetch` headless mode, `max_article_age_days` pruning |
| v0.9 | System clipboard integration (`xclip`/`xsel`/`wl-clipboard`), FTS5 full-text search, tag system, auto-update project `.bib` on article add, bulk rating (rate entire selection at once) |

### Post-v0.9 fixes (tagged v0.9.1)
- **Read-on-scroll** — articles are now marked read whenever the user navigates (`j`/`k`) while the detail pane is open, not only when the pane is first opened (`src/Arxiv/Views/ArticlePane.cc`).
- **Bulk rating** — pressing `n` with a selection active opens a "Rate Selection" dialog and applies the score to all selected articles in one operation.

### v1.2.0 — Ranked headless YAML digest
- **`--export-yaml` ranked** — `AppCore::ExportDailyDigestYAML` sorts today's articles by `Ranker::PredictBlended` (highest first) and writes `id`, `category` and `score` alongside title/authors/link/abstract; replacements (new versions of older papers, `is_replacement`) are left out, so the digest holds only papers first posted today (cross-lists stay); `main.cc` calls `ReloadKeywords()` before headless exports so keyword boosts apply. Tests: `DigestTest.cc` (`[digest]`).

### v1.2.0 — keywords_file config key
- **`keywords_file`** — YAML key for the interest-keywords file (`Config` load/save); defaults to `<data_dir>/keywords.txt` in `main.cc`. Before this the path was never set, so keyword boosts and the keyword editor had no file. Lets headless installs (a Raspberry Pi running `--fetch` + `--export-yaml`) share a keywords list kept elsewhere. Tests: `ConfigTest.cc` (`keywords_file` read and round-trip).

### v1.2.0 — Obsidian export without PDFs
- **Settings reach `AppCore`** — `AppCore` keeps its own `Config` copy; closing the Settings dialog now calls `AppCore::ApplyConfig(m_config)`, which replaces that copy and the cached retrain interval / recommend threshold, resizes the undo buffer and restarts auto-refresh when its interval changed. Topics and the `Fetcher` download dir (used by `d`) are still read only at startup. Tests: `AppTest.cc` (`AppCore::ApplyConfig`).
- **`obsidian_download_pdfs`** (default `false`) — Obsidian export writes `[PDF on arXiv](https://arxiv.org/pdf/<id>)` into each note and never calls `Fetcher::DownloadPaper`; `true` restores downloading the PDF next to the note with a `![[<id>.pdf]]` embed. Toggled in the Settings dialog (Export section, second field; Enter flips it). Tests: `AppTest.cc` (`ExportSelectedToObsidian` link-only / download sections), `ConfigTest.cc` (default and round-trip).
- **Download-failure fallback** — with `obsidian_download_pdfs: true`, the PDF is downloaded before the note is written; the `![[<id>.pdf]]` embed is used only if `DownloadPaper` succeeded, otherwise the note gets the arXiv link (built with `Fetcher::ConstructPaperUrl`). Lives in `Export::ObsidianNotes`. Test: `AppTest.cc` (`Falls back to the arXiv link when the PDF download fails`).

### v1.1 — Open in browser, separate rate-article / rate-selection bindings
- **Open in browser** — `O` (`OpenInBrowser` action, default key `O`) opens the focused article in the system default browser via `xdg-open`; with a selection active, all selected articles are opened. `AppCore::GetLinksToOpen()` returns the target URLs (selection if non-empty, else focused article). Implemented in `src/Arxiv/Views/MainRenderer.cc` (`HandleGlobalEvent`).
- **Separate rate-article / rate-selection** — `n` (`RateArticle`) now always opens the rating dialog in single-article mode regardless of selection state. `W` (`RateSelection`) is the new dedicated bulk-rating key; it shows the "Rate Selection" dialog when a selection is active, or an error if not. `m_bulk_rating` flag in `ArxivApp` drives which mode `SetupRatingDialog` and `HandleRatingEvent` use. Implemented in `src/Arxiv/Views/MainRenderer.cc` and `src/Arxiv/Views/RatingDialog.cc`.

### Post-v1.1 fixes — stable article dates, missed-day New Articles window
- **Dates are frozen at first release** — `DatabaseManager::AddArticle` now upserts
  (`ON CONFLICT(link) DO UPDATE`) instead of `INSERT OR REPLACE`. arXiv re-lists a paper
  every time a new version is posted and the feed then carries that version's
  announcement date; only the feed-owned columns (title, authors, abstract, category,
  is_replacement) are refreshed. `date`, `bookmarked`, `read_at`, `relevance_score` and
  `added_at` survive untouched, so a v2 no longer resurfaces a months-old paper at the
  top of the list — or silently drops a bookmark.
- **New Articles spans every missed day** — the view now anchors on *insertion* time
  (`added_at`) rather than submission date. `FetchSince` stamps each paper with its v1
  submission date, which for a paper announced during a missed day routinely predates
  the last session, so the old submission-date window dropped exactly those papers and
  showed only the current day. `AppCore` reads `new_articles_anchor_ts` (the instant the
  *previous* session finished fetching, persisted as `last_fetch_end_ts` right after the
  bulk insert) and calls `DatabaseManager::GetArticlesAddedSince`. Articles stored in
  between by a headless `--fetch` are covered too: `--fetch` runs `FetchMode::Headless`,
  which never moves the anchor, and the anchor follows `last_view_date` /
  `last_view_end_ts`, written only by interactive sessions (falling back to the
  `last_fetch_*` markers on databases from before them). The old date window remains as a
  fallback so the view is never blank (fresh DB, first run after the upgrade, or fetch
  still in flight). `MigrateAddAddedAt` backfills pre-existing rows from `date`.
- **The anchor is exclusive** — `GetArticlesAddedSince` compares `added_at > since_ts`,
  not `>=`. `added_at` and `last_fetch_end_ts` are both whole seconds and the end stamp
  is written immediately after the bulk insert, so the tail of every fetch shares the
  anchor's second; with `>=` those papers (dozens to hundreds per day) were replayed as
  new the following day.

### v1.2.0 — missing features (claude/missing-features)
- **Offline notice** — `AppCore::LastFetchError()` (set by the initial fetch and auto-refresh, cleared on success); the footer shows it in place of the topics.
- **Selection** — `C` (`ClearSelection`, recorded as `clear_selection`); un-bookmarking in the Bookmarks view reloads it.
- **Rename / move** — `E` (`Rename`) and `M` (`MoveProject`), `Views/RenameDialog.cc`; `DatabaseManager::RenameProject/RenameTag` (cascades), `AppCore::RenameProject/RenameTag/ParentCandidates` (no cycles); replay `rename_project` / `rename_tag`.
- **Project JSON** — `Export::ProjectExtras` (parent, tags, rating) written and restored by import; missing dates become now; blank names refused; `AppCore::AddProject` returns the trimmed name.
- **GUI** — Async AppCore + `TryRefetchIfNeeded` per frame, `AppCore::StartRefresh` for Refresh, downloads via `StartDownloadArticle`, ratings/tags/projects, read dimming, counts, status bar; `imgui.ini` in the state dir.
- **GUI look** — `src/GUI/Style.hh/.cc`: one `Palette` (never ad-hoc colours in `main.cc`), `LoadFonts()` (system sans, `ARXIV_GUI_FONT`; glyph ranges cover Greek, maths, combining marks), `ApplyStyle()`. `main.cc`'s `ArxivGuiApp` draws header, sidebar, clipped card list, detail pane and status bar. Nerd Font icons: `FontSearch.hh/.cc` (no ImGui; built into `unit_tests`, `FontSearchTest.cc`) finds one under the XDG font dirs (`ARXIV_GUI_ICON_FONT` overrides, empty = off); `LoadFonts` merges only the `Icon::*` code points into each font and sets `Fonts::icons`; labels go through `ArxivGuiApp::label(icon, text)`, so without one the GUI is text-only.

### v1.2.0 — bug fixes (claude/today-and-quit)
- **Today = latest mailing** — Today, Recommended and both daily digests use `DatabaseManager::GetLatestMailing()` (papers in the 24 h up to the newest non-future date, open at the start), not `GetRecent(1)`, which was empty on weekends and holidays. Tests: `TodayViewTest.cc` (`[today]`).
- **Quit cancels the network** — `Fetcher::Cancel()` (virtual; mocked) wakes `RequestPacer::Cancel()` and calls `HttpClient::Cancel()` (cpr: a progress callback aborts the transfer, later requests fail at once); `~AppCore` calls it before joining its threads. Cancelled fetches throw `FetchError`, so no fetch marker moves. Tests: `ShutdownTest.cc`, `FetcherNetTest.cc`, `HttpClientTest.cc` (`[shutdown]`).

### v1.2.0 — TUI polish (claude/next-steps)
- **Settings cancel** — `q` restores the config snapshot taken on open (`m_settings_on_open`) and the theme; Esc in a field discards the edit.
- **Tags dialog** — `#` (`TagArticle`): toggle/add/delete tags on the focused article or selection (`AppCore::TagCoverage`, `ToggleTagOnTargets`).
- **Layout** — pane widths/rows from `reflect`ed boxes (`m_screen_box`, `m_article_box`, `m_filter_box`), not `Terminal::Size()`; status column (`+` selected, `★` bookmarked).
- **Toasts** — `ShowToast` replaces the blocking success dialog; footer hints (`FooterHints()`) follow the focused pane.
- **Filter pane** — counts from `DatabaseManager::CountFilters` (cached in `AppCore`, `GetFilterCount`), `Tags`/`Projects` headings (`GetFilterSection`) drawn in the menu transform, so navigation skips them.
- **Detail pane** — arXiv id, category, star rating, tags, projects.
- **Mouse** — `HandleMouseEvent`: clicks/wheel on the filter pane (forwarded to the menu) and article list (row from `m_article_box`); ignored while a dialog is open.

### v1.0 — Settings dialog, category filter, Obsidian export, keyword boosts
- **Settings dialog** — `S` opens a five-section in-app settings editor (General, Topics, Ranker, Export, Keys); all config values editable without touching YAML; Escape saves to `config.yml` and closes. Implemented in `src/Arxiv/Views/SettingsDialog.cc`.
- **Category filter** — `t` opens a dialog to toggle individual arXiv categories; only articles matching an active category are shown; articles with no category always pass through; `AppCore::ToggleCategory` / `SetActiveCategories` / `IsCategoryActive`. Implemented in `src/Arxiv/Views/CategoryFilterDialog.cc` and `src/Arxiv/AppCore.cc`.
- **Obsidian vault export** — `o` exports selected articles as Obsidian-formatted Markdown into the configured `obsidian_vault` directory (wikilinks, PDF link or embed, YAML frontmatter). Vault path is set via the Settings dialog or `obsidian_vault` in `config.yml`. Implemented in `AppCore::ExportSelectedToObsidian`.
- **Keyword boosts** — `K` opens the interest-keyword editor; keywords are saved to a plain-text file and used by `Ranker::PredictBlended` as a cold-start signal before any star ratings exist. Implemented in `src/Arxiv/Views/KeywordEditorDialog.cc` and `AppCore::SaveKeywords` / `ReloadKeywords`.

### v0.9.7 — Configurable article list columns
- **`article_columns` config key** — YAML list selecting which columns appear in the article list and in what order; available: `title`, `date`, `authors`, `category`, `id`, `score`; default `[title, date]`. A column header row renders above the list. Width is computed as `terminal − 3 (border+scrollbar) − fixed_col_widths − separators`; `title` fills the remainder.

### v0.9.6 — Help overlay search + export digest as archive
- **Help overlay search** — typing while the `?` overlay is open filters the key-bindings list in real time (case-insensitive substring match on action name or key). Backspace trims the query; first Escape clears it, second closes the overlay. Implemented via `KeyBindings::filter_bindings(query)`.
- **Export digest as archive** — new `G` key binding (`ExportDigestArchive`) calls `AppCore::ExportSelectedDigestArchive()` which builds the selected-digest directory and packs it into a `<date>.tar.gz` beside it using `tar -czf`.
- **REUSE CI fix** — replaced `fsfe/reuse-action@v5` (Docker Hub pull, flaky network) with a direct `pip install reuse && reuse lint` step.

### v0.9.5 — Docs versioning sidebar fix + "latest" default
- **Versioning sidebar bug fix** — `sphinx-build -D` only accepts scalar strings, so passing a JSON array via `-D html_context.versions=...` stored a raw string in Jinja2 context; iterating over it yielded invisible `<li>` elements all linking to the current page. Fixed by reading `SPHINX_VERSIONS` / `SPHINX_CURRENT_VERSION` env vars in `conf.py` and parsing with `json.loads()`.
- **"latest" label for main** — main-branch docs now deploy to the `latest/` subdirectory and appear as "latest" in the sidebar. The root redirect always points to `latest/` instead of the most recent semver tag.

### v0.9.4 — Undo-delete ring buffer
- **Undo-delete** — `u` key restores the most recently deleted article(s) from a ring buffer; wired in `ArticlePane` and exposed through `AppCore`.

### v0.9.3 — TSan race fix and logo
- **Auto-refresh race fix** — `StartAutoRefresh` now acquires `m_refresh_mutex` once before the loop; `StopAutoRefresh` acquires it before writing `m_refresh_running`. Eliminates the lost-wakeup race that caused the TSan CI to time out.
- **Project logo** — SVG logo added to `assets/` and wired into the Sphinx docs site as `html_logo`/`html_favicon`.

### v0.9.2 — Documentation site
- **Sphinx docs site** — full documentation published to GitHub Pages via `docs/` (Furo theme). Covers installation, configuration, key bindings, features, ranking system, contributing guide, and changelog.
- **Versioned docs** — GitHub Actions workflow (`docs.yml`) builds on every push to `main` and every `v*` tag; each version deploys to its own subdirectory on `gh-pages` with a root redirect to the latest release. Tags without a `docs/` directory are skipped so the redirect never points to a missing folder.

---

## Release Tagging

Tags use **semantic versioning** (`vMAJOR.MINOR.PATCH`). Before tagging a release, Claude must ask the user:

> "Is this a **major** (breaking change), **minor** (new feature), or **patch** (bug fix / small improvement) release?"

Then create and push the tag based on the answer:

```bash
git tag vX.Y.Z
git push origin vX.Y.Z
```

Guidelines:
- **Patch** (`PATCH++`) — bug fixes, test additions, documentation, CI fixes, performance tweaks; no new user-visible behaviour.
- **Minor** (`MINOR++`, reset `PATCH` to 0) — new user-facing features that are backwards-compatible.
- **Major** (`MAJOR++`, reset `MINOR` and `PATCH` to 0) — breaking changes to config format, database schema, or CLI interface.
