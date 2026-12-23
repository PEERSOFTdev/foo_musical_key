# Build documentation

This project builds with MSBuild and vcpkg. The repository already contains the foobar2000 SDK sources; `libkeyfinder` is resolved through `vcpkg.json`.

## Requirements

- Windows
- Visual Studio 2022 or Visual C++ Build Tools 2022
- MSBuild for VS 2022
- C++ desktop toolchain
- ATL/MFC headers and libraries available to MSVC
- WTL 10.x headers copied into the active MSVC `atlmfc\include` directory
- vcpkg

## One-time setup

### 1. Clone the repository

```powershell
git clone --recursive <repo-url>
cd foo_musical_key
```

### 2. Ensure ATL/MFC is available

If your Visual Studio installation already includes ATL/MFC support, nothing else is needed.

If it does not, install the ATL/MFC component through the Visual Studio installer. On locked-down systems, manual installation is also possible as long as the `atlmfc\include` and `atlmfc\lib` trees end up under the active MSVC toolset directory.

### 3. Install WTL headers

WTL is not bundled with the foobar2000 SDK, but the SDK projects expect it.

```powershell
$nuget = "$env:TEMP\nuget.exe"
Invoke-WebRequest "https://dist.nuget.org/win-x86-commandline/latest/nuget.exe" -OutFile $nuget
& $nuget install WTL -OutputDirectory "$env:TEMP\wtl_pkg" -NonInteractive
```

Copy `lib\native\include\*` from the downloaded `wtl.*` package directory into your current MSVC toolset's `atlmfc\include` directory.

> `WTL 9.10` is not enough here. The foobar2000 SDK projects build with conforming mode enabled, and older WTL headers fail with modern MSVC. Use the NuGet package that installs WTL 10.x headers.

### 4. Bootstrap and integrate vcpkg

```powershell
C:\vcpkg\bootstrap-vcpkg.bat -disableMetrics
C:\vcpkg\vcpkg integrate install
```

If your vcpkg lives somewhere else, set `VCPKG_ROOT` accordingly.

`vcpkg integrate install` takes precedence: the projects import vcpkg through `VCPKG_ROOT` only when no user-wide integration has already loaded it, because a second import raises warning MSB4011. To build with a different vcpkg clone, run `vcpkg integrate install` from that clone (or `vcpkg integrate remove` first).

## Building

### x64 Release

```powershell
"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\amd64\MSBuild.exe" `
  foo_musical_key.sln `
  /p:Configuration=Release `
  /p:Platform=x64 `
  /p:PlatformToolset=v143 `
  /p:VcpkgEnableManifest=true `
  /m /v:m /nologo
```

### x86 Release

```powershell
"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\amd64\MSBuild.exe" `
  foo_musical_key.sln `
  /p:Configuration=Release `
  /p:Platform=x86 `
  /p:PlatformToolset=v143 `
  /p:VcpkgEnableManifest=true `
  /m /v:m /nologo
```

Expected outputs:

- `x64\Release\foo_musical_key.dll`
- `Win32\Release\foo_musical_key.dll`
- `x64\Release\foo_musical_key_tests.exe` and `Win32\Release\foo_musical_key_tests.exe` (unit tests, not shipped)

Library versions are pinned in `vcpkg.json`: `builtin-baseline` fixes every port, and `overrides` name the exact versions of libkeyfinder, FFTW and doctest. To move to newer versions, change the baseline and the overrides together in one commit.

## Running the tests

```powershell
pwsh -NoProfile -File .\scripts\run-tests.ps1                 # build x64 Release, then test
pwsh -NoProfile -File .\scripts\run-tests.ps1 -Platform x86   # the 32-bit build
pwsh -NoProfile -File .\scripts\run-tests.ps1 -Rebuild        # full rebuild, so every file's warnings are seen
```

The script prints its progress one line at a time and ends with a high tone on success or a low tone on failure (`-NoTone` turns the tone off). It fails when:

- the build fails;
- a file under `src\` or `tests\` produces a warning (warnings in the foobar2000 SDK are only counted and listed in `<platform>\Release\run-tests-warnings.log`);
- any test fails;
- the number of test cases is not exactly `$ExpectedTestCases` from the top of the script.

An incremental build only reports warnings from the files it recompiles, so use `-Rebuild` before declaring a change warning-free.

## Checking that the component loads in foobar2000

```powershell
pwsh -NoProfile -File .\scripts\fb2k-smoke.ps1                    # all targets
pwsh -NoProfile -File .\scripts\fb2k-smoke.ps1 -Target x86-1.6    # one target
```

Targets: `x64` and `x86` (foobar2000 2.26.3) and `x86-1.6` (foobar2000 1.6.20, 32-bit only, checking that target version 80 keeps 1.6 support).

This never touches a real foobar2000. It uses throwaway portable installs in `..\fb2k-test\musical-key\<target>`, created by unpacking (not running) the pinned, hash- and signature-checked installers in `..\fb2k-test\installers`. For 2.x it restores the profile from `..\fb2k-test\<arch>-profile-baseline` before each run; the 2.26.3 installers and these baselines come from the sibling project foo_codepage_fixer (`scripts/setup-test-fb2k.ps1`, `scripts/fb2k-save-baseline.ps1`), which must have been set up once. foobar2000 1.6 has no baseline, so each run deletes its `profile` folder and it starts as new. The 1.6.20 installer (`foobar2000_v1.6.20.exe`) is not downloaded by any script; place the official, signed file in `..\fb2k-test\installers` by hand.

The script refuses to start while any foobar2000 is running, including a real one, so that neither the test launch nor `/exit` can reach it; close foobar2000 first. foobar2000 starts **minimised** for a few seconds per architecture, and a screen reader may announce it, so announce each run beforehand. The script passes when Windows lists `foo_musical_key.dll` among the process's modules and foobar2000 then exits cleanly on `foobar2000.exe /exit`. It also starts foobar2000 with `FMK_SELFTEST_REPORT` pointing outside the install folder (and seeding requested), so the component's self-test guard must ignore it: foobar2000 must not quit by itself and no report may appear; on failure it kills only the test processes it started (including foobar2000's crash window from the same test install) and quotes any crash report foobar2000 wrote. It ends with a tone like `run-tests.ps1`.

## Checking that settings survive in foobar2000

```powershell
pwsh -NoProfile -File .\scripts\fb2k-settings-test.ps1                    # all targets, current build
pwsh -NoProfile -File .\scripts\fb2k-settings-test.ps1 -Target x64 -SeedDll ..\fb2k-test\musical-key\seed-cfg-var-modern\x64\foo_musical_key.dll
```

Uses the same throwaway installs and precautions as the load check, and the component's self-test (`src/self_test.cpp`), which does nothing unless the `FMK_SELFTEST_*` environment variables are set. A first run with `-SeedDll` (default: the current build) stores fixed non-default settings and quits foobar2000 normally; a second run with `-CheckDll` (default: the current build) on the same profile must report exactly those values. The second form checks that settings stored the v1.2.0 way (`cfg_var_modern`) are imported by the current build; the seed DLL there is a stand-in built before the switch to `cfg_var_legacy` (see `HANDOFF.md` 3.10). Pass several targets to `-Target` with `pwsh -Command`, because `-File` hands `x64,x86` over as one string.

## Checking detection inside foobar2000

```powershell
pwsh -NoProfile -File .\scripts\fb2k-detect-test.ps1                    # all targets
pwsh -NoProfile -File .\scripts\fb2k-detect-test.ps1 -Target x86-1.6    # one target
```

Writes four 12-second WAV files with known keys (C major, A minor, Eb major, F# minor) into `..\fb2k-test\musical-key\detect-audio`, adds the same four as MP3, FLAC and M4A from `tests\fixtures\detect` (encoded once with `ffmpeg`, so no encoder is needed to run it; each format has its own tag writer) and a CUE sheet with the four as tracks of one image (never written; they must keep their keys in the database, `HANDOFF.md` 3.19), then, with the same throwaway installs and precautions as above, has the component's self-test run the context menu command "Detect key" on them by its GUID. With the default settings each file must get the key in Standard (flats) notation in foobar2000's database (C, Am, Eb, Gbm), and the files must stay unchanged. A second run on fresh copies (`..\fb2k-test\musical-key\detect-audio-write`) turns on "Automatically write key tag to file after detection" through `FMK_SELFTEST_DETECT_AUTO_WRITE`, and the same keys must then be in the files themselves, read back from disk. Each target therefore starts foobar2000 twice.

## Comparing whole-track and chunked detection

```powershell
pwsh -NoProfile -File .\scripts\fb2k-compare-test.ps1                                # 8 generated cadences, must all agree
pwsh -NoProfile -File .\scripts\fb2k-compare-test.ps1 -MusicDir D:\Music -Limit 300  # real files, read only
```

Has the component's self-test (`FMK_SELFTEST_COMPARE_DIR`) decode every file below the folder that foobar2000 can play, first subsong only, and analyse it both whole-track (the detector up to v1.2.1) and in 10-second chunks (the detector now); see `HANDOFF.md` 6.2. No tags are written. It prints how many keys agree, the chroma distances, each key's margin over the runner-up (a small margin is a near-tie), and every file whose keys differ; all results go to `..\fb2k-test\musical-key\compare-results.tsv`. The whole-track side holds the track in memory as v1.2.1 did, so it is capped by sample count: `-MaxWholeMinutes` in minutes of 44.1 kHz stereo (default 10 on x64, 5 on x86), which a hi-res or multichannel track reaches sooner; longer tracks get only the chunked side, as do tracks whose channel count changes partway, which the whole-track path would misread. It runs on x64 unless `-Target x86` is given. Files whose data is only in the cloud (OneDrive Files On-Demand) are left out and counted, so nothing is downloaded; symbolic links and junctions are not followed. Folders that cannot be read (no access, or a path too long for Windows) are listed with their Windows error, and the run ends "COMPLETED WITH WARNINGS". A run that analyses no file fails. Same precautions as above; foobar2000 and its progress window stay open, minimised, for the whole run.

## Measuring detection's peak memory

```powershell
pwsh -NoProfile -File .\scripts\fb2k-memory-test.ps1                                   # x64, x86 and 1.6.20, 10-minute track
pwsh -NoProfile -File .\scripts\fb2k-memory-test.ps1 -Target x64 -BaselineDir C:\temp\v1.2.1  # also measure an older build
```

Writes one 10-minute 44.1 kHz stereo C major cadence (`-Minutes` changes the length, up to 30, which stays inside the self-test's 120-second detection limit), runs "Detect key" on it in each throwaway foobar2000 through the self-test, and reads the peak working set and peak private memory of the whole foobar2000 process after it exits. It fails if the key is not C or the peak private memory exceeds `-MaxPrivateMB` (default 100 MB; the streaming detector needs about 20 MB, foobar2000 included). `-BaselineDir` is a folder laid out like an unzipped `.fb2k-component` (`foo_musical_key.dll` for x86, `x64\foo_musical_key.dll` for x64); that build is measured too and its ratio printed, without a threshold; if it cannot be measured, that is a warning, not a failure. Same precautions as above.

## Timing parallel detection

```powershell
pwsh -NoProfile -File .\scripts\fb2k-parallel-test.ps1                            # music_sample, 1,2,4,8,1 workers
pwsh -NoProfile -File .\scripts\fb2k-parallel-test.ps1 -Target x86 -Workers 1,24  # another target and counts
```

Has the component's self-test (`FMK_SELFTEST_TIME_DIR`) run the detection code of "Detect key" on every playable file below `-MusicDir` (default: the user's `music_sample` folder, which Git ignores), first subsong only, once per count in `-Workers`, and time the analysis alone. No tags are written. Each run prints the tracks, the time, the speed-up against the first run, the peak private memory and how many keys differ from the first run, which must be none; per-track keys and times go to `..\fb2k-test\musical-key\parallel-run<n>-<count>workers.tsv`. Start and end the list with 1, so the difference shows what the file cache alone gains. Every run loads all cores for its duration (the workers run at below-normal priority). Same precautions as above.

## Checking the manual dialog's focus

```powershell
pwsh -STA -NoProfile -File .\scripts\fb2k-focus-test.ps1                    # x64, current build
pwsh -STA -NoProfile -File .\scripts\fb2k-focus-test.ps1 -Target x86-1.6    # another target
```

**Only while nobody is using the computer:** this script types Alt+Tab and moves the foreground window. It opens the manual dialog in a throwaway foobar2000 (self-test hook `FMK_SELFTEST_OPEN_MANUAL_FILE`), then repeatedly switches to a helper window and back, by Alt+Tab and by activating foobar2000's main window directly, and asks Windows where the foreground and the keyboard focus land. It passes only if every switch reaches the dialog. Not part of `release.sh`, because of its effect on the desktop. Background in `HANDOFF.md` 3.12.

## Packaging for foobar2000

After both architectures are built:

```powershell
pwsh .\scripts\package.ps1 -RequireBothArchitectures
```

This creates a `.fb2k-component` package in `dist\`. It holds the x86 DLL at its root, the x64 DLL in `x64\`, and the licence as `LICENSE.txt` together with `LEGAL.md`, because the GPL requires the licence text to travel with the binaries.

If `-Version` is omitted, the script reads the version from `src\foo_musical_key.cpp`.

## Releasing

Write the release notes under `## [Unreleased]` in `CHANGELOG.md` as changes are made, in user terms. Then, from WSL (or MSYS2), where `git` signs commits and tags with GPG:

```bash
scripts/release.sh 1.2.1 --dry-run   # every check, nothing changed
scripts/release.sh 1.2.1             # the release
```

The script reports each step on its own line and ends with a tone. It:

1. checks that the version is newer than the current one, that `master` is clean and in sync with `origin`, that the tag is unused and that `CHANGELOG.md` has notes under "Unreleased" (and shows them);
2. sets the version in `src/foo_musical_key.cpp` and `vcpkg.json` and turns "Unreleased" into `## [<version>] - <date>`;
3. runs the unit tests with a full rebuild on x64 and x86, packages the component and runs the three checks in throwaway foobar2000 installs (foobar2000 starts minimised; `--skip-foobar` skips them);
4. exports the beads, makes the signed commit `chore(release): v<version>` and the signed tag `v<version>`, and pushes both atomically;
5. waits for the release workflow and checks that the GitHub release has `foo_musical_key-<version>.fb2k-component` (`--no-watch` skips this).

If a step before the commit fails, the version bump is undone. It needs PowerShell 7 on Windows (`pwsh.exe` from WSL, `pwsh` from MSYS2), `git` with GPG signing, and `gh` logged in.

## GitHub Actions

### `build.yml`

- checks out submodules
- installs WTL headers
- prepares vcpkg, first fetching its history so the `builtin-baseline` commit pinned in `vcpkg.json` can be resolved
- builds Release x64 and Win32 and runs the unit tests, through `scripts/run-tests.ps1` (fails on a warning in `src\` or `tests\`, a failed test or a wrong test count)
- packages the component
- uploads DLLs and the `.fb2k-component` package as artifacts

### `release.yml`

- runs on `v*` tags (made by `scripts/release.sh`)
- fails unless the tag matches `DECLARE_COMPONENT_VERSION` in `src/foo_musical_key.cpp`
- performs the same build, test and packaging steps, so a release is never published when the tests fail
- publishes the `.fb2k-component` file as a GitHub Release asset, with the version's section of `CHANGELOG.md` as release notes (`scripts/release-notes.ps1`)

## Troubleshooting

### `CDCHandle` / WTL template errors

You are probably using old WTL headers. Replace them with WTL 10.x.

### `atlapp.h` / `atlctrls.h` not found

ATL or WTL is missing from the active MSVC include path. Verify the active toolset directory under:

```text
<VS>\VC\Tools\MSVC\<version>\atlmfc\include
```

### `libkeyfinder` headers or libs not found

Make sure:

- vcpkg is bootstrapped
- `vcpkg integrate install` has run
- the build includes `/p:VcpkgEnableManifest=true`

### GPG-signed commits hang locally

If your global git config enables `commit.gpgsign=true`, non-interactive commit commands may block waiting for the passphrase. Use your normal interactive signing flow or temporarily commit with `--no-gpg-sign`.
