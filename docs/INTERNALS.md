# Project internals

This document describes how `foo_musical_key` works today, which foobar2000 APIs it relies on, and which functionality is intentionally left for future work.

## Goal

Provide a native foobar2000 component that:

1. detects musical keys for selected tracks automatically (libkeyfinder) or manually (by-ear, MIDI),
2. stores results in foobar2000's metadata database,
3. can write the detected key into the file's tag on demand or automatically.

## High-level architecture

```text
Context menu
  ├── key_detection_thread       (automatic, DB + optional file write)
  │     -> detect_key() / detect_key_noui()
  │         -> foobar2000 input decoder
  │         -> PCM samples -> KeyFinder::AudioData
  │         -> libkeyfinder analysis (sequential)
  │     -> metadb_hint_list_v3 commit
  │     -> file_info_filter_key  (auto-write, if enabled)
  │
  ├── ManualKeyDialog            (by-ear, DB only)
  │     -> midi_output (Windows MIDI out)
  │     -> key_profile (K-S histogram matching)
  │     -> metadb hint commit on OK
  │
  └── key_context_write_to_file  (file tag write on demand)
        -> reads key from metadb
        -> file_info_filter_key
        -> metadb_io_v2::update_info_async
```

## Runtime flow

### 1. User entrypoint

`src/contextmenu.cpp` registers the **Musical Key Analyser** popup with three commands:

- **Detect key** — automatic libkeyfinder analysis; results go to DB; optionally also writes to file (auto-write preference).
- **Detect key manually…** — opens the MIDI piano dialog for single-track by-ear detection.
- **Write key tag to file** — reads the DB key and writes it into the audio file on disk.

### 2. Automatic background processing

`src/key_detection_thread.cpp` runs work inside foobar2000's `threaded_process` UI.

#### Skip-existing pre-pass

If *Skip tracks that already have a key tag* is enabled, a cancellable loop reads the metadb for each selected track before analysis begins. Tracks with a non-empty configured tag field are skipped and counted.

#### Sequential analysis

Per track it:
1. updates progress text,
2. calls `detect_key(...)` (with secondary progress bar),
3. converts the resulting `KeyFinder::key_t` into the configured notation string,
4. pushes a forced hint into `metadb_hint_list_v3`.

Analysis is strictly sequential. Parallel analysis of whole in-memory tracks
was measured to be memory-bandwidth bound rather than CPU bound
(`HANDOFF.md` 3.4), so a single decode-and-analyse pass per track was the
fastest reliable option. The earlier statement that decoding must stay on the
`threaded_process` thread is unverified and kept open as `HANDOFF.md` 6.1.

`on_done()` commits the hint list (DB write), then optionally calls `metadb_io_v2::update_info_async` to write tags to disk. The full job configuration (tag name, notation, custom codes, skip-existing and auto-write flags) is snapshotted in `start()` on the main thread, because the settings are `cfg_var_legacy` objects that must not be read from the worker thread, and so that one batch uses one configuration.

### 3. Audio decode and analysis

`src/key_detector.cpp` exposes two entry points over a shared `decode_and_analyse()` helper:

- `detect_key()` — updates secondary progress bar.
- `detect_key_noui()` — no status updates; used where progress display is unavailable.

Implementation notes:
- audio is decoded through foobar2000, so any format foobar2000 can decode is eligible
- decoded blocks go to `core::ChunkedKeyAnalyser` (`src/core/chunked_analyser.h`), which the unit tests drive with generated audio
- the analyser hands libkeyfinder 10-second chunks as they fill (`progressiveChromagram()`), so memory does not grow with the track; libkeyfinder restarts its low-pass filter at each chunk, so the result is close to, not identical with, whole-track analysis (`HANDOFF.md` 3.5, 3.14)
- `core::PcmCollector` (`src/core/pcm_collector.h`) is the whole-track path, kept for comparisons
- samples are scaled to int16 range before passing to libkeyfinder
- decode and libkeyfinder errors propagate as exceptions; the batch worker counts them as failed tracks
- `KeyFinder::SILENCE` is returned when no tonal content is found

### 4. Manual (by-ear) detection dialog

`src/manual_key_dialog.cpp` implements a Win32 dialog that maps keyboard keys to piano notes.

- MIDI notes are played through Windows' default MIDI output device.
- `src/midi_output.cpp` wraps the Win32 `midiOutOpen` / `midiOutShortMsg` API.
- `src/core/key_profile.h` implements the Krumhansl-Schmuckler key-finding algorithm over a 12-bin pitch-class histogram accumulated from the notes the user plays.
- The detected key is displayed in a static control (`LTEXT`) and announced via `NotifyWinEvent(EVENT_SYSTEM_ALERT, ...)` for screen readers (NVDA, JAWS).
- The **Clear (Del)** button resets the histogram, stops all playing notes, and returns to automatic inference.
- `Up`/`Down` arrows cycle the notation display without committing to DB.
- Pressing **OK** / `Enter` commits the detected key to the DB using `metadb_hint_list_v3`.

### 5. Write-to-file path

`key_context_write_to_file` in `contextmenu.cpp`:

1. Reads the tag value from the in-memory metadb for each selected track.
2. Sorts handles by pointer (required by `metadb_io_v2`).
3. Calls `metadb_io_v2::update_info_async(...)` with `file_info_filter_key`.

`src/file_info_filter_key.cpp` applies the chosen tag value to the `file_info` object for each matching track. It accepts an optional explicit tag name to avoid re-reading `cfg_tag_name` after a job was started.

### 6. Notation system

Five notations are supported (see `src/core/key_notations.h`):

| Value | Name | Example |
|-------|------|---------|
| 0 | Standard (flats) | `Db`, `Dbm` |
| 1 | Standard (sharps) | `C#`, `C#m` |
| 2 | Camelot | `3B`, `12A` |
| 3 | Open Key | `8d`, `5m` |
| 4 | Custom | user-defined |

**Migration note:** v1.2.0 shifted the notation index (old 1=Camelot→2, old 2=OpenKey→3) to make room for Standard (sharps). A one-time migration via `initquit::on_init()` updates the stored value at component startup before any detection path reads it.

Custom notation stores 25 tab-delimited codes in `cfg_custom_codes` (key_t 0..23 + silence). Empty entries fall back to Standard (flats). Parsing, saving and key-to-text resolution live in `src/core/custom_codes.h`, shared by the batch worker and the manual dialog; the migration and grid-slot mappings are in `src/core/key_mapping.h`. The Preferences dialog shows a 4-per-row editable grid with a *Load preset* button.

## Configuration model

`src/preferences.cpp` stores persistent settings with plain `cfg_int`/`cfg_string`, which the SDK maps to `cfg_var_legacy` at target 80, so foobar2000 1.5/1.6 can store them (v1.2.0 used `cfg_var_modern`, which crashed 1.6). On start-up, `import_v120_settings()` copies, once and without deleting the source, any values v1.2.0 left in foobar2000 2.x's configStore (`HANDOFF.md` 3.10):

| cfg_var | Type | Default | Purpose |
|---------|------|---------|---------|
| `cfg_tag_name` | string | `Initial Key` | Tag field name |
| `cfg_notation` | int | 0 | Notation index |
| `cfg_skip_existing` | int | 0 | Skip if tag present |
| `cfg_auto_write` | int | 0 | Auto-write to file |
| `cfg_custom_codes` | string | `""` | Tab-delimited custom codes |
| `cfg_notation_migrated` | int | 0 | Migration sentinel |

## Source inventory

| File | Role |
| --- | --- |
| `src/foo_musical_key.cpp` | component identity, version info |
| `src/contextmenu.*` | context-menu registration and all three command implementations |
| `src/key_detection_thread.*` | worker orchestration, progress UI, DB+file commit path |
| `src/key_detector.*` | decode + libkeyfinder bridge |
| `src/file_info_filter_key.*` | metadata/file tag mutation logic |
| `src/manual_key_dialog.*` | MIDI piano by-ear detection dialog |
| `src/midi_output.*` | Win32 MIDI output wrapper |
| `src/core/key_profile.h` | K-S pitch-class histogram matching (manual dialog) |
| `src/preferences.*` | preferences page and config persistence |
| `src/core/key_notations.h` | notation tables and conversion helpers |
| `src/core/custom_codes.h` | custom-code storage format and key → text resolution |
| `src/core/key_mapping.h` | grid-slot, notation-migration and key → tonic mappings |
| `src/core/chunked_analyser.h` | decoded PCM → 10 s chunks → libkeyfinder → key (used by the detector) |
| `src/core/pcm_collector.h` | decoded PCM → `KeyFinder::AudioData` → whole-track key (comparisons) |
| `tests/*` | doctest unit tests for `src/core/`, run by `scripts/run-tests.ps1` |
| `src/guids.h` | stable GUID definitions |
| `src/self_test.cpp` | test hooks for the throwaway-foobar2000 scripts (`FMK_SELFTEST_*`), inert for users |
| `scripts/fb2k-*.ps1` | throwaway-foobar2000 checks: load (`fb2k-smoke`), settings (`fb2k-settings-test`), detection (`fb2k-detect-test`), whole-track against chunked detection (`fb2k-compare-test`), peak memory of detection (`fb2k-memory-test`), manual-dialog focus (`fb2k-focus-test`), shared code (`fb2k-common`) |
| `src/stdafx.*` | precompiled header setup |
| `src/foo_musical_key.rc` / `src/resource.h` | Windows resource metadata |
| `foo_musical_key.vcxproj` | main project and vcpkg integration |
| `.github/workflows/*.yml` | CI build and release packaging |
| `scripts/package.ps1` | multi-architecture `.fb2k-component` packaging |

## External dependencies

### foobar2000 SDK

Used for context menu, progress UI, audio decode, metadata DB, async file tag write, preferences page.

### libkeyfinder

Responsible for musical key detection. Pulls in FFTW3 via vcpkg.

Referenced UX and design:
- **is_KeyFinder** (ibsh) — GUI reference for batch window, custom key codes, skip-existing, auto-write concepts
- **Camelot-Wheel-Notation** (regorxxx) — notation reference and key ordering reference

### ATL / WTL

Required by parts of the foobar2000 SDK projects.

## Current limitations

- skip-existing check uses foobar2000 metadb state; externally modified tags may not be visible until the library is rescanned
- no confidence score exposed
- custom silence code is stored but has no observable effect (both detection paths handle SILENCE before calling the notation converter)

## Available functionality vs intended functionality

### Available now

- selected-track batch analysis (sequential)
- by-ear single-track detection via MIDI piano keyboard dialog
- DB-only metadata update
- separate write-key-to-file command
- auto-write to file after detection
- skip tracks with existing key tag
- configurable tag name and notation (5 notations, including custom)
- failure/skip summary popup
- x86 + x64 packaging

### Intended future direction

- progressive / streaming analysis for very long files
- initial-key and final-key detection
- key-change maps for tracks with modulation
- confidence thresholds
- Masstagger integration
- alternative engine support (Essentia, Queen Mary VAMP)
