# Project internals

This document describes how `foo_musical_key` works today, which foobar2000 APIs it relies on, and which functionality is intentionally left for future work.

## Goal

Provide a native foobar2000 component that:

1. detects musical keys for selected tracks automatically (libkeyfinder) or manually (by-ear, MIDI),
2. stores results in foobar2000's metadata database,
3. can write the detected key into the file's tag on demand.

## High-level architecture

```text
Context menu
  ├── key_detection_thread       (automatic, DB only)
  │     -> detect_key()
  │         -> foobar2000 input decoder
  │         -> PCM samples -> KeyFinder::AudioData
  │         -> libkeyfinder analysis
  │     -> metadb_hint_list_v3 commit
  │
  ├── ManualKeyDialog            (by-ear, DB only)
  │     -> midi_output (Windows MIDI out)
  │     -> key_profile (K-S histogram matching)
  │     -> metadb hint commit on OK
  │
  └── key_context_write_to_file  (file tag write)
        -> reads key from metadb
        -> file_info_filter_key
        -> metadb_io_v2::update_info_async
```

## Runtime flow

### 1. User entrypoint

`src/contextmenu.cpp` registers the **Musical Key Analyser** popup with three commands:

- **Detect key** — automatic libkeyfinder analysis; results go to DB only.
- **Detect key manually…** — opens the MIDI piano dialog for single-track by-ear detection.
- **Write key tag to file** — reads the DB key and writes it into the audio file on disk.

### 2. Automatic background processing

`src/key_detection_thread.cpp` runs work inside foobar2000's `threaded_process` UI.

Per track it:

1. updates progress text,
2. calls `detect_key(...)`,
3. converts the resulting `KeyFinder::key_t` into the configured notation string,
4. pushes a forced hint into `metadb_hint_list_v3`.

`on_done()` commits the hint list (no file I/O). A failure summary popup is shown when any tracks were skipped or could not be decoded.

### 3. Audio decode and analysis

`src/key_detector.cpp` uses `input_helper` to decode the full track to PCM.

Implementation notes:

- audio is decoded through foobar2000, so any format foobar2000 can decode is eligible
- the current implementation analyzes the full track in memory
- samples are copied into `KeyFinder::AudioData`
- libkeyfinder then computes the final key with `KeyFinder::KeyFinder::keyOfAudio(...)`
- `KeyFinder::SILENCE` is returned when no tonal content is found or an exception occurs

### 4. Manual (by-ear) detection dialog

`src/manual_key_dialog.cpp` implements a Win32 dialog that maps keyboard keys to piano notes.

- MIDI notes are played through Windows' default MIDI output device (Microsoft GS Wavetable Synth or any system-default).
- `src/midi_output.cpp` wraps the Win32 `midiOutOpen` / `midiOutShortMsg` API.
- `src/key_profile.h` implements the Krumhansl-Schmuckler key-finding algorithm over a 12-bin pitch-class histogram accumulated from the notes the user plays.
- The detected key is displayed in a static control (`LTEXT`) and announced via `NotifyWinEvent(EVENT_SYSTEM_ALERT, ...)` so screen readers (NVDA, JAWS) speak it aloud.
- The **Clear (Del)** button (also `VK_DELETE` / `VK_BACK`) resets the histogram, stops all playing notes, and returns to automatic inference mode. This is useful when the user plays incorrect notes and wants to start fresh, or when they have used Left/Right to lock in a key and want to return to algorithm-driven inference.
- Pressing **OK** / `Enter` commits the detected key to the DB using a `metadb_hint_list_v3` hint.

### 5. Write-to-file path

`key_context_write_to_file` in `contextmenu.cpp`:

1. Reads the tag value from the in-memory metadb for each selected track.
2. Sorts handles by pointer (required by `metadb_io_v2`).
3. Calls `metadb_io_v2::update_info_async(...)` with `file_info_filter_key`.

`src/file_info_filter_key.cpp` applies the chosen tag value to the `file_info` object for each matching track, which lets foobar2000 perform the actual tag write.

## Configuration model

`src/preferences.cpp` stores persistent settings with `cfg_var_modern`:

- `cfg_tag_name` — default `Initial Key` (defined as `foo_musical_key::kDefaultTagName` in `preferences.h`)
- `cfg_notation` — Standard / Camelot / Open Key

The preferences page is implemented with raw Win32 dialog code. A **Help** button links to the GitHub repository via `get_help_url()`.

## Notation handling

`src/key_notations.h` maps libkeyfinder's 24 musical key enum values to:

- standard names
- Camelot wheel notation
- Open Key notation

`KeyFinder::SILENCE` and out-of-range values are converted to an empty string.

## Source inventory

| File | Role |
| --- | --- |
| `src/foo_musical_key.cpp` | component identity, version info |
| `src/contextmenu.*` | context-menu registration and all three command implementations |
| `src/key_detection_thread.*` | worker orchestration, progress UI, DB commit path |
| `src/key_detector.*` | decode + libkeyfinder bridge |
| `src/file_info_filter_key.*` | metadata/file tag mutation logic |
| `src/manual_key_dialog.*` | MIDI piano by-ear detection dialog |
| `src/midi_output.*` | Win32 MIDI output wrapper |
| `src/key_profile.h` | K-S pitch-class histogram matching (manual dialog) |
| `src/preferences.*` | preferences page and config persistence |
| `src/key_notations.h` | notation tables and conversion helper |
| `src/guids.h` | stable GUID definitions |
| `src/stdafx.*` | precompiled header setup |
| `src/foo_musical_key.rc` / `src/resource.h` | Windows resource metadata |
| `foo_musical_key.vcxproj` | main project and vcpkg integration |
| `.github/workflows/*.yml` | CI build and release packaging |
| `scripts/package.ps1` | multi-architecture `.fb2k-component` packaging |

## External dependencies

### foobar2000 SDK

Used for:

- context menu registration
- progress UI
- audio decode
- metadata DB update
- async file tag write-back
- preferences page plumbing

### libkeyfinder

Responsible for musical key detection. It pulls in FFTW3 via vcpkg.

### ATL / WTL

Required by parts of the foobar2000 SDK projects. Modern WTL headers are needed because older WTL releases do not compile cleanly with the SDK project's conforming compiler settings.

## Current limitations

- full-track analysis loads all decoded samples into memory
- no confidence score is exposed
- no final-key / key-change analysis

## Available functionality vs intended functionality

### Available now

- selected-track batch analysis (automatic)
- by-ear single-track detection via MIDI piano keyboard dialog
- DB-only metadata update
- separate write-key-to-file command
- configurable tag name
- three notation systems
- failure summary popup with distinct silence vs. error counts
- x86 + x64 packaging

### Intended future direction

- progressive / streaming analysis for very long files
- initial-key and final-key detection
- key-change maps for tracks with modulation
- confidence thresholds
- Masstagger integration
- display helpers for playlist/titleformat use

## Why the package layout matters

foobar2000 components can ship multiple architecture-specific payloads in one archive. This project packages:

- x86 DLL at archive root
- x64 DLL in `x64\`

That gives one installable artifact for legacy x86 foobar2000 and modern x64 hosts.
