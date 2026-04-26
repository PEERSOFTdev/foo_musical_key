# Project internals

This document describes how `foo_musical_key` works today, which foobar2000 APIs it relies on, and which functionality is intentionally left for future work.

## Goal

Provide a native foobar2000 component that:

1. detects musical keys for selected tracks,
2. stores results in foobar2000's metadata database,
3. optionally writes the detected key into the file's tag.

## High-level architecture

```text
Context menu
  -> key_detection_thread
      -> detect_key()
          -> foobar2000 input decoder
          -> PCM samples
          -> KeyFinder::AudioData
          -> libkeyfinder analysis
      -> result strings
      -> metadb update
          -> DB-only hint list
          -> or async file_info filter write-back
```

## Runtime flow

### 1. User entrypoint

`src/contextmenu.cpp` registers the **Musical Key Analyser** popup and the two commands:

- **Detect key**
- **Detect key and write tag to file**

Both commands create a `key_detection_thread` instance with the selected `metadb_handle_list`.

### 2. Background processing

`src/key_detection_thread.cpp` runs the work inside foobar2000's `threaded_process` UI.

Per track it:

1. updates progress text,
2. calls `detect_key(...)`,
3. converts the resulting `KeyFinder::key_t` into the configured notation string,
4. stores the string for later commit.

### 3. Audio decode and analysis

`src/key_detector.cpp` uses `input_helper` to decode the full track to PCM.

Implementation notes:

- audio is decoded through foobar2000, so any format foobar2000 can decode is eligible
- the current implementation analyzes the full track in memory
- samples are copied into `KeyFinder::AudioData`
- libkeyfinder then computes the final key with `KeyFinder::KeyFinder::keyOfAudio(...)`
- failures currently map to `KeyFinder::SILENCE`

This keeps the component small and lets foobar2000 handle codec support.

### 4. Metadata commit paths

There are two write modes.

#### DB-only mode

For **Detect key**, the thread builds a `metadb_hint_list_v3` and pushes forced hints. This updates foobar2000's metadata database without rewriting the source file.

#### Write-to-file mode

For **Detect key and write tag to file**, `key_detection_thread::on_done()` sorts the track list, then calls `metadb_io_v2::update_info_async(...)` with `file_info_filter_key`.

`src/file_info_filter_key.cpp` applies the chosen tag value to the `file_info` object for each matching track, which lets foobar2000 perform the actual tag write.

## Configuration model

`src/preferences.cpp` stores persistent settings with `cfg_var_modern`:

- `cfg_tag_name` - default `INITIALKEY`
- `cfg_notation` - Standard / Camelot / Open Key

The preferences page is deliberately implemented with raw Win32 dialog code instead of ATL-heavy wrappers.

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
| `src/contextmenu.*` | context-menu registration and command dispatch |
| `src/key_detection_thread.*` | worker orchestration, progress UI, commit path |
| `src/key_detector.*` | decode + libkeyfinder bridge |
| `src/file_info_filter_key.*` | metadata/file tag mutation logic |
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
- no per-track summary dialog yet
- no final-key / key-change analysis
- decode errors collapse to `SILENCE` rather than a richer result report

## Available functionality vs intended functionality

### Available now

- selected-track batch analysis
- DB-only metadata update
- optional in-file tag write
- configurable tag name
- three notation systems
- x86 + x64 packaging

### Intended future direction

- progressive / streaming analysis for very long files
- initial-key and final-key detection
- key-change maps for tracks with modulation
- confidence thresholds and better failure reporting
- Masstagger integration
- display helpers for playlist/titleformat use

## Why the package layout matters

foobar2000 components can ship multiple architecture-specific payloads in one archive. This project packages:

- x86 DLL at archive root
- x64 DLL in `x64\`

That gives one installable artifact for legacy x86 foobar2000 and modern x64 hosts.
