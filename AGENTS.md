# foo_musical_key — agent instructions

## What this is

A foobar2000 component (`.fb2k-component`) that detects musical keys of selected tracks using libkeyfinder or by ear via a MIDI piano keyboard dialog.

## Build

```powershell
# x64 Release
msbuild foo_musical_key.sln /p:Configuration=Release /p:Platform=x64 /p:PlatformToolset=v143 /p:VcpkgEnableManifest=true /m /v:m /nologo

# x86 Release
msbuild foo_musical_key.sln /p:Configuration=Release /p:Platform=x86 /p:PlatformToolset=v143 /p:VcpkgEnableManifest=true /m /v:m /nologo

# Package (after both archs built)
pwsh .\scripts\package.ps1 -RequireBothArchitectures

# Build the solution and run the unit tests (x64 by default; -Platform x86, -Rebuild, -SkipBuild, -NoTone)
pwsh -NoProfile -File .\scripts\run-tests.ps1
```

From WSL, run the same script through Windows PowerShell 7: `pwsh.exe -NoProfile -ExecutionPolicy Bypass -File scripts/run-tests.ps1`.

Output DLLs: `x64\Release\foo_musical_key.dll`, `Win32\Release\foo_musical_key.dll`
Package output: `dist\foo_musical_key-<version>.fb2k-component`

## Prerequisites

- Visual Studio 2022 (v143 toolset), C++ desktop workload, ATL/MFC
- WTL 10.x headers — installed via NuGet, copied into MSVC `atlmfc\include` (see `docs/BUILD.md`)
- vcpkg with `vcpkg integrate install` — resolves `libkeyfinder` and `doctest` via `vcpkg.json`, pinned by `builtin-baseline` plus explicit `overrides`

## Key facts

- **Two projects** — the component (`foo_musical_key.vcxproj`, source in `src/`) and the unit tests (`tests/foo_musical_key_tests.vcxproj`), both in one `.sln`
- **Tests** — doctest console program `foo_musical_key_tests.exe`, built next to the component DLL. `scripts/run-tests.ps1` fails on any build error, any warning in `src\` or `tests\`, any failed test, or a test-case count other than `$ExpectedTestCases` — update that constant whenever tests are added or removed. The test project compiles at `/W4` with warnings as errors.
- **No linter, formatter, or typecheck** — C++ MSVC project, none configured
- **Version source of truth** — `DECLARE_COMPONENT_VERSION` in `src/foo_musical_key.cpp:5`; `scripts/release.sh` sets it
- **Default tag name** — `Initial Key` (constant `kDefaultTagName` in `src/preferences.h`)
- **Native code** — C++20 (required by the foobar2000 SDK since 2026-09-16), Windows-only, Win32 dialogs, `midiOut*` API

## Git conventions

- **GPG-signed commits required** — `.githooks/post-commit` auto-resets unsigned commits; `.githooks/pre-push` rejects unsigned commits
- Hooks are activated via `core.hooksPath=.githooks` (already set)
- `.gitattributes` owns line endings: LF in the repository, CRLF in the working tree, LF for `.githooks/*` and `*.sh` so the hooks run
- Releases: `scripts/release.sh <version>` from WSL (signing works there, not in Windows PowerShell); it bumps the version, turns "Unreleased" in `CHANGELOG.md` into the release section, tests, makes a signed commit and tag and pushes them; the `v*` tag triggers the release workflow (see `docs/BUILD.md`). Keep `CHANGELOG.md` "Unreleased" up to date in user terms.
- Pre-commit code review required: Do a rubberduck review of currently uncommitted changes; pass the rubberduck output to code review; if the code review results in further required changes, perform them and repeat this step until no changes to do.

## Testing in foobar2000

- Never install into, start or reconfigure the user's real foobar2000; they rely on a screen reader.
- `scripts/fb2k-smoke.ps1` checks that the component loads in throwaway portable foobar2000 installs (2.26.3 x64 and x86, 1.6.20 x86) under `..\fb2k-test\musical-key\` (see `docs/BUILD.md`). It starts foobar2000 minimised: **tell the user before every run**, because the screen reader may announce the windows. Claude Code's auto mode may block the launch; then the user approves it or runs it. The script refuses to run while any foobar2000 is open (the user's real player included), so ask the user to close theirs first.
- `scripts/fb2k-settings-test.ps1` checks through the component's self-test (`src/self_test.cpp`, `FMK_SELFTEST_*` environment variables, inert for users) that settings survive a restart; with `-SeedDll` it checks migration from another build, e.g. the `cfg_var_modern` stand-in for v1.2.0 in `..\fb2k-test\musical-key\seed-cfg-var-modern` (`HANDOFF.md` 3.10). Same precautions as the smoke test. Shared code: `scripts/fb2k-common.ps1`.
- `scripts/fb2k-focus-test.ps1` (run with `pwsh -STA`) measures where the focus lands when switching back to foobar2000 while the manual dialog is open (`HANDOFF.md` 3.12). It TYPES Alt+Tab and moves the foreground window on the user's desktop: run it only while the user is away and has said so.
- `scripts/fb2k-detect-test.ps1` runs "Detect key" inside the throwaway foobar2000s on generated WAV files, their MP3, FLAC and M4A copies in `tests/fixtures/detect` and a CUE sheet (`FMK_SELFTEST_DETECT_DIR`) and checks the tags, first in the database only, then with automatic writing on and the tags read back from the files (`HANDOFF.md` 3.11). Same precautions.
- `scripts/fb2k-compare-test.ps1` analyses audio files both whole-track and in chunks inside a throwaway foobar2000 (`FMK_SELFTEST_COMPARE_DIR`, read only, no tags) and lists the files whose keys differ (`HANDOFF.md` 6.2). Without `-MusicDir` it uses generated cadences that must all agree; for real music, use the user's sample in `music_sample/` (ignored by Git, copyrighted: never commit, copy or publish it), and for any other folder ask for the path rather than guessing it. Same precautions; foobar2000 stays open, minimised, for the whole run.
- `scripts/fb2k-memory-test.ps1` runs "Detect key" on one generated 10-minute stereo track in each throwaway foobar2000 and fails if foobar2000's peak private memory exceeds `-MaxPrivateMB` (default 100; the streaming detector needs about 20, `HANDOFF.md` 3.5). `-BaselineDir` also measures an older build (an unzipped `.fb2k-component`) for comparison. Same precautions.
- `scripts/fb2k-parallel-test.ps1` times the detection code of "Detect key" on `music_sample/` (or `-MusicDir`) with each count in `-Workers` (default `1,2,4,8,1`) through `FMK_SELFTEST_TIME_DIR`, without tagging, and fails if any run's keys differ from the first (`HANDOFF.md` 3.16). It loads every core for minutes: tell the user first. Same precautions.
- Parallel analysis (`detect_keys` in `src/key_detector.cpp`): worker threads must not touch `threaded_process_status`, the hint list or the settings; only the `threaded_process` thread does. Keep `core::make_keyfinder_thread_safe()` in its start-up `initquit`, before any libkeyfinder use (`HANDOFF.md` 3.16).
- Settings must stay plain `cfg_int`/`cfg_string` (`cfg_var_legacy` at target 80); `cfg_var_modern` crashes foobar2000 1.6. Read settings on the main thread only; the batch worker uses the snapshot taken in `key_detection_thread::start()`.
- Do not use the installs in `..\fb2k-test\x64` and `..\fb2k-test\x86`: they belong to the foo_codepage_fixer project's tests.
- The project compiles without `/utf-8`: write non-ASCII text in narrow string literals as explicit UTF-8 bytes (`"\xE2\x80\xA6"` for an ellipsis), never as `\u` escapes or raw characters, which become the system's ANSI code page (`HANDOFF.md` 3.16).

## Beads and handoff

- Open work is tracked with beads (`bd`, issue prefix `fmk`); evidence and open questions are in `HANDOFF.md`, the public roadmap in `docs/TODO.md`.
- Issues reach Git **only** through the JSONL export: run `bd export -o .beads/issues.jsonl` before every commit and commit that file. The Dolt database (`.beads/embeddeddolt/`) is ignored and never pushed — do not configure a Dolt remote or `sync.remote` (`bd init` sets one to `origin` by default; it was removed).
- Do not use `bd remember`; the export leaves it out.
- Git tracks only `.beads/issues.jsonl`; the root `.gitignore` ignores the rest of `.beads/` (database, `config.yaml`, `metadata.json`, bd's README). Those stay local.
- bd makes Git commits on its own (`bd init`, `bd config set`/`unset`). Check `git log` after such commands and fold or drop those commits before pushing; avoid changing bd config casually.
- bd was initialised with `--skip-hooks --skip-agents`: the Git hooks stay in `.githooks` (signing checks), and this file is maintained by hand.
- Fresh clone: `bd init --prefix fmk --non-interactive --role maintainer --skip-hooks --skip-agents`, then `bd import .beads/issues.jsonl` (verified: restores all issues with dependencies). Afterwards drop the commit `bd init` made, revert the block it appends to the root `.gitignore`, and remove the Dolt remote it configures (`bd dolt remote remove origin`, `bd config unset sync.remote`).

## CI

- `.github/workflows/build.yml` — builds and tests both archs via `scripts/run-tests.ps1`, packages, uploads artifacts
- `.github/workflows/release.yml` — same + checks the tag against `DECLARE_COMPONENT_VERSION` and publishes the GitHub Release on `v*` tags with notes from `CHANGELOG.md`

## Architecture

| Entrypoint | File | Role |
|---|---|---|
| Component identity | `src/foo_musical_key.cpp` | version, help URL |
| Context menu | `src/contextmenu.cpp` | 3 commands: Detect / Detect manually / Write to file |
| Worker | `src/key_detection_thread.cpp` | batch analysis + DB commit |
| Libkeyfinder bridge | `src/key_detector.cpp` | decode PCM → KeyFinder |
| Manual dialog | `src/manual_key_dialog.cpp` | by-ear MIDI piano dialog |
| MIDI output | `src/midi_output.cpp` | Win32 `midiOut*` wrapper |
| K-S algorithm | `src/core/key_profile.h` | pitch-class histogram matching |
| Tag write | `src/file_info_filter_key.cpp` | async file tag mutation |
| Preferences | `src/preferences.cpp` | tag name, notation, tracks analysed at once, grid custom codes |
| Notations | `src/core/key_notations.h` | Standard flats/sharps, Camelot, Open Key, Custom tables |
| Custom codes | `src/core/custom_codes.h` | stored tab-separated form, key → tag text for every notation |
| Index mappings | `src/core/key_mapping.h` | preferences grid slots, notation migration, key → tonic |
| PCM collection | `src/core/pcm_collector.h` | decoded blocks → `KeyFinder::AudioData` → whole-track key |

`src/core/` is header-only C++20 with no foobar2000 SDK dependency (libkeyfinder only), so the unit tests in `tests/` compile it directly. Keep it that way: logic that can be tested without foobar2000 belongs there, and the SDK-facing files call it.

SDK projects live under `foobar2000-sdk/` (SDK 2026-12-03, kept in the repository) — referenced as `.vcxproj` dependencies. The only local change is `FOOBAR2000_TARGET_VERSION 80` in `foobar2000-sdk/foobar2000/SDK/foobar2000-versions.h`, for foobar2000 1.5/1.6 support; re-apply it after any SDK update (see `HANDOFF.md` 3.7). Do not enable `FOOBAR2000_SUPPORT_CFG_VAR_DOWNGRADE`: its import deletes the source before the copy is saved; `src/preferences.cpp` has its own non-deleting import (`HANDOFF.md` 3.10).
