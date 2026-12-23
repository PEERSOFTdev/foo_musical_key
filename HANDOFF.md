# Handoff — foo_musical_key

What is known, what proves it, what is open and what comes next.
Open work is tracked as beads (`bd ready`, `bd list`); each bead points to a
section here for its evidence. Open questions in section 6 keep their numbers
forever: answer one by marking it closed with the answer, never renumber.

Last updated: 2026-12-23.

## 1. Current state

- Component version 1.2.1 (`src/foo_musical_key.cpp`), released as `v1.2.1`
  on 2026-12-14 with `scripts/release.sh` (3.13).
- Builds for x64 and x86 with Visual Studio 2022 Build Tools (v143), no
  warnings in our own sources.
- 54 doctest unit test cases (750 assertions) over `src/core/`, including
  whole-track libkeyfinder detection of generated audio and its comparison
  with chunked analysis (3.14), run by
  `scripts/run-tests.ps1` locally and in both GitHub workflows.
- Built against foobar2000 SDK 2026-12-03 in C++20, target 80 (3.7).
- Loads and keeps its settings in foobar2000 2.26.3 (x64, x86) and 1.6.20
  (x86), checked in throwaway installs (3.9, 3.10). v1.2.0 crashed 1.6;
  fixed, with v1.2.0 settings imported on 2.x (3.10). "Detect key" works
  inside foobar2000 on all three (3.11). Both fixes are in v1.2.1.
- CI is green: run 51315564584 (commit `aa046dc`) built, tested (53 of 53)
  and packaged both architectures, with no annotations. That commit moved
  `upload-artifact` to v7 and `action-gh-release` to v3, because v4 and v2
  ran on deprecated Node.js 20 (the previous run warned about it). The
  release workflow's v3 step runs only on a tag, so the next release is its
  first real check.

## 2. How to build and verify

See `AGENTS.md` (commands) and `docs/BUILD.md` (setup, test script options).
From WSL: `pwsh.exe -NoProfile -ExecutionPolicy Bypass -File scripts/run-tests.ps1`
(add `-Platform x86`, `-Rebuild`, `-NoTone`).

## 3. Established facts and their evidence

### 3.1 Test harness

- `src/core/` is header-only and SDK-free; tests compile it directly at /W4
  with warnings as errors and the component's floating-point model (`/fp:fast`).
- Notation tests derive Camelot and Open Key from the circle of fifths instead
  of copying the tables. Proof that they catch real errors: changing Eb major
  from "5B" to "6B" in `src/core/key_notations.h` failed two test cases
  ("6B == 5B" at key index 12; 23 distinct codes instead of 24).
- The decoder's PCM path into libkeyfinder is `core::PcmCollector`
  (`src/core/pcm_collector.h`); `key_detector.cpp` only decodes and feeds it.
  Tests run real libkeyfinder on generated cadences (`tests/synth.h`: I–IV–V–I,
  or i–iv–V–i in harmonic minor, triads plus bass with 6 harmonics, 2 × 4 chords
  of 1.5 s at 44.1 kHz). All 8 keys tested come out right: C, G, Eb, B major and
  A, F#, C, F minor; block size (whole, 4096, 777 frames) and mono/stereo do not
  change the result. Proof that these tests depend on the samples: scaling them
  by 0 failed exactly the three sample-dependent test cases.
- `run-tests` fails on a warning in our sources. Proof: a planted C4244 in
  `src/midi_output.cpp` produced "1 in our sources" and exit code 1. Its
  warning classifier was checked against 18 edge cases (8.3 names, subst
  drives, slashes, `src\core`, vcpkg `buildtrees\...\src`, position-less MSB
  warnings). An incremental build only reports files it recompiles; use
  `-Rebuild` before calling a change warning-free.

### 3.2 Line endings

The repository stores LF; `.gitattributes` checks out CRLF, and LF for
`.githooks/*` and `*.sh`. Before it existed, all 703 tracked text files showed
as modified with no content change (`git diff --ignore-cr-at-eol` was empty),
and the hooks had a CRLF shebang.

### 3.3 vcpkg pinning and the CI double import

- `vcpkg.json` pins `builtin-baseline` d46283cf (local `C:\vcpkg` HEAD,
  2026-04-26) plus overrides libkeyfinder 2.2.8, fftw3 3.3.10#10,
  doctest 2.5.2; installed versions matched exactly.
- The CI runner has both `VCPKG_ROOT` and `vcpkg integrate install`; importing
  vcpkg.props/targets twice raised MSB4011 (CI run 49157355080 failed on it).
  The projects now import via `VCPKG_ROOT` only if `VcpkgPropsImported` is not
  yet set. Verified locally in three setups: both (CI-like), `VCPKG_ROOT` only
  (`VCPkgLocalAppDataDisabled=true`), integration only. User-wide integration
  therefore takes precedence over `VCPKG_ROOT` (documented in `docs/BUILD.md`).
- CI fetches vcpkg history before bootstrapping, so the baseline resolves
  (run 49159072557 passed).

### 3.4 Parallel analysis was tried and reverted

Recorded in `docs/TODO.md` (v1.2.0 work): analysis of in-memory tracks is
memory-bandwidth bound. A standalone harness scaled near-linearly for small
footprints (8×180 s mono) but not for realistic ones (8×300 s stereo:
2 threads ×2.10, 4 ×1.28, 8 ×1.14 against sequential). The same note claims
decoding must run on the `threaded_process` thread; the SDK shows otherwise
(6.1). Since the detector streams (3.5), each worker holds only one chunk,
so the bandwidth limit measured then no longer applies as it did; what the
libraries allow is in 3.16.

### 3.5 Memory use came from whole-track buffering; the detector now streams

Up to v1.2.1, `src/key_detector.cpp` appended every decoded sample, as
`double`, to one `KeyFinder::AudioData` before calling `keyOfAudio()`, which
copies it again (3.14): about 424 MB for a 5-minute 44.1 kHz stereo track.
Users reported 2–3 GB during scans (Hydrogenaudio thread, reply #17). This is
also why 3.4 was bandwidth bound.

Since 2026-12-22 (unreleased) the detector uses `core::ChunkedKeyAnalyser`
(`src/core/chunked_analyser.h`), which hands libkeyfinder chunks as they
fill: 441,000 frames each (`core::kChunkFrames`), 10 s at 44.1 kHz, shorter
in time for hi-res (first 10 s at any rate; changed so memory does not grow
with the sample rate, 3.16). It mixes each decoded block down to mono on arrival, with the
same arithmetic as libkeyfinder's own first step, and moves each chunk into
libkeyfinder instead of copying it: about 3.5 MB of samples at a time at
44.1 kHz, whatever the track length or channel count. Mixing per block also
reads a block whose channel count differs from the first within its bounds
(the first version, never committed, indexed by the first block's count).
Unit tests show its chunks do not depend on the decoder's block size, that
a track under 10 s gives exactly the whole-track result, that a change of
channel count mid-track is handled, and that a block with no channels or no
frame rate fails the track instead of reporting silence.
`scripts/fb2k-detect-test.ps1` passed with the final streaming build on
2026-12-22 in foobar2000 2.26.3 (x64, x86) and 1.6.20 (x86): all four
12 s files (one full chunk plus a partial one) got C, Am, Eb, Gbm.

Memory inside foobar2000, measured 2026-12-22 in the throwaway 2.26.3
installs: "Detect key" on one generated 10-minute 44.1 kHz stereo WAV (the
C major cadence repeated), peaks from `GetProcessMemoryInfo` on the exited
process, so they include foobar2000 itself:

- x64: v1.2.1 peak working set 2,249 MB, peak private memory 2,315 MB;
  streaming 65 MB and 24 MB.
- x86: v1.2.1 1,558 MB and 1,567 MB; streaming 50 MB and 19 MB.
- Both detected C major; the whole run took 4.1 s against 1.6 s (x64).

v1.2.1 needed far more than the two copies estimated above (3.14): the
10-minute track is 423 MB as `double`, and the peak was about 5.5 times
that, which matches the 2–3 GB users reported.

The measurement is now `scripts/fb2k-memory-test.ps1` (it was a one-off
script first). It fails if the peak private memory exceeds 100 MB, so a
return to whole-track buffering cannot pass. Its first run, 2026-12-22, with
the v1.2.1 DLLs as `-BaselineDir`, repeated the figures above: x64 65 MB
working set and 25 MB private against 2,249 and 2,315 MB; x86 50 and 19
against 1,558 and 1,568 MB; and newly 1.6.20 (x86) 39 and 19 against 1,548
and 1,567 MB. Every run detected C. A 30-minute track (the script's
limit, to stay inside the self-test's 120 s detection watchdog) on x86
peaked at 51 MB and 21 MB in 4.5 s: memory does not grow with length. A
baseline that cannot be measured (missing, or an old build running out of
memory on a long track) is reported as a warning and does not fail the run;
the code review found that it first did.

Keys on real tracks match the old whole-track path: 134 of 134 tracks of the
user's sample (3.15, 6.2).

### 3.6 Manual dialog: one note is a major/minor tie

With a single note, K-S correlation gives 0.6553 for the major profile and
0.6551 for the minor one (computed in Python from the profile tables in
`src/core/key_profile.h`). The dialog's first suggestion is therefore
effectively arbitrary between the major key and its parallel minor. No test
asserts this, because the margin is within `/fp:fast` rounding. The dialog
still suggests from the first note on purpose (6.7).

### 3.7 foobar2000 SDK 2026-12-03

- Bundled since this update: SDK 2026-12-03 (`FOOBAR2000_SDK_VERSION
  20261203`), from https://www.foobar2000.org/downloads/SDK-2026-12-03.7z,
  SHA-256 76c028ca824ef3ffd8f1339ea98c9cceebfce7f47aa5416ae0cdee7277e26150.
  It replaced SDK 2025-03-07 (SHA-256 ccda3c58...799a3e), which the repository
  had held unmodified (`diff -r --strip-trailing-cr` against that archive found
  only untracked build output).
- The only local change: `FOOBAR2000_TARGET_VERSION 80` in
  `foobar2000/SDK/foobar2000-versions.h`, because the new default 81 would
  require foobar2000 2.0 (decision 6.5). Re-apply it after every SDK update.
  `FOOBAR2000_SUPPORT_CFG_VAR_DOWNGRADE` stays 0 on purpose (3.10).
- The SDK requires C++20 since 2026-09-16; both our projects now build with
  `stdcpp20`. Removed SDK APIs (filesystem_transacted, library_index,
  packet_decoder_streamparse, pfc-fb2k-hooks, autoref) are not used by `src/`.
  The pfc "Release FB2K" configuration that components need still exists and
  is what our solution uses.
- Result: both architectures build with 0 warnings in our sources and pass all
  34 tests, at target 81 and at target 80. SDK warnings dropped from 11–12 to
  none (the one remaining x64 warning under `-Rebuild` is MSBuild's clean step
  finding a file locked by a parallel build, not code).
- The changelog (foobar2000.org/changelog-sdk, read 2026-12-13) lists nothing
  about threading or parallel decoding, so the update does not by itself help
  3.4.
- Not verified: loading the component in foobar2000 (1.6 and 2.x); see 4.

### 3.8 Ecosystem (read 2026-12-13)

- Feedback channel: https://hydrogenaudio.org/index.php?topic=129518.0
  (18 replies). Requests: memory (reply #17, promised in #18), listing on
  foobar2000.org (reply #16, unanswered), threads, Essentia comparison.
- foo_rubato 0.2.4 (MIT, listed on foobar2000.org 2026-12-09): BPM analyser
  that also writes `INITIALKEY`, `KEYCANDIDATES`, `KEYCONFIDENCE`.
- foo_bpmkey v2.0 (MIT, not listed): BPM + key via libkeyfinder, 2 commits.
  libkeyfinder is GPL-3.0, so foo_musical_key must stay GPL-3.0.
- foobar2000.org documents no listing procedure for third-party components.

### 3.9 The component loads in foobar2000 2.26.3 (x64, x86) and 1.6.20 (x86)

`scripts/fb2k-smoke.ps1` starts throwaway portable foobar2000 installs
minimised, waits for `foo_musical_key.dll` among each process's modules and
quits them with `foobar2000.exe /exit`. First pass on 2.26.3 x64 and x86 with
the build of `648598d`. Since the fix in 3.10 it passes on all three targets
(2.26.3 x64, 2.26.3 x86, 1.6.20 x86); no foobar2000 is left running. A crash
report written during a run fails it and is quoted.

- foobar2000 1.6.20 (official, signed, built 2026-10-02) was supplied by the
  user; it is 32-bit only. Like 2.x, its portable mode keeps settings in a
  `profile` subfolder; there is no saved baseline for it, so each run deletes
  that folder and 1.6 starts as new.

- The installs live in `..\fb2k-test\musical-key\<arch>`, unpacked (never
  run) from the pinned, hash- and signature-checked installers in
  `..\fb2k-test\installers` that foo_codepage_fixer's
  `scripts/setup-test-fb2k.ps1` downloads; they are separate from that
  project's installs in `..\fb2k-test\<arch>`. Each run restores the profile
  from `..\fb2k-test\<arch>-profile-baseline` (first-run setup done), so no
  first-run dialog appears. The UPnP output component is removed because it
  makes Windows Firewall prompt.
- foo_codepage_fixer goes further with an in-process self-test
  (`src/self_test.cpp`, `CPFIX_SELFTEST_*` variables): the component writes a
  report and closes foobar2000, and can run its context-menu command by GUID
  on test files. Our own `src/self_test.cpp` follows that model (3.10).

### 3.10 v1.2.0 crashed foobar2000 1.6; settings now use cfg_var_legacy

- Found by `fb2k-smoke.ps1` on 1.6.20: the component loaded, then foobar2000
  bug-checked in `notation_migration_t::on_init` →
  `cfg_var_modern::cfg_int::get` → `fb2k::configStore::get` (crash report
  `failure_00000001.txt`). `src/preferences.cpp` used `cfg_var_modern::`
  explicitly, which needs foobar2000 2.0's configStore. The released v1.2.0
  had the same code at target 80, so it most likely never worked in 1.6.
- Fix: plain `cfg_int`/`cfg_string`, which the SDK maps to `cfg_var_legacy`
  at target 80. `notation_migration_t::on_init` first calls
  `import_v120_settings()` (`src/preferences.cpp`): once (marker
  `cfg_v120_imported`, new GUID), it copies the values v1.2.0 stored in
  foobar2000 2.x's configStore into the legacy settings, looked up by
  `fb2k::formatCfgVarName` of the same GUIDs ("cfg_var.<GUID>", the name
  `cfg_var_modern` used), before the notation migration reads them.
- Why not the SDK's `FOOBAR2000_SUPPORT_CFG_VAR_DOWNGRADE` /
  `cfg_var_reader::downgrade_main()`, which was tried first and worked: it
  deletes each configStore entry right after copying, while the legacy copy
  reaches disk only at foobar2000's next settings save, so a crash or kill in
  between would lose the user's settings (found by code review). The own
  import deletes nothing; if foobar2000 dies before saving, the next start
  imports again. The SDK switch stays 0, which also avoids an SDK C4100
  warning it caused.
- Legacy strings are not thread-safe, so `key_detection_thread` now takes its
  whole settings snapshot in `start()` on the main thread instead of in
  `run()` on the worker thread.
- Evidence, all on throwaway installs with the final build (full rebuild):
  - `fb2k-smoke.ps1`: PASSED on 2.26.3 x64, 2.26.3 x86, 1.6.20 x86.
  - `fb2k-settings-test.ps1`: seeded non-default settings (UTF-8 tag name,
    Custom notation, both switches on, 25 custom codes with an empty slot
    and a non-ASCII one) survive a restart on all three targets.
  - Migration: seeded by a build that still used `cfg_var_modern` (kept in
    `..\fb2k-test\musical-key\seed-cfg-var-modern`, built from `163b527`
    plus the self-test; stores settings exactly like v1.2.0), then read by
    the new build: all values arrive, on 2.26.3 x64 and x86.
  - Mutation: without the import call the migration test fails and the new
    build reads only defaults ("Initial Key", notation 0, no custom codes),
    i.e. v1.2.0 users would have lost their settings.
  - Source kept: after seed and check runs, `config.sqlite` of the x64 test
    profile still holds every v1.2.0 value under its "cfg_var.<GUID>" name
    (read with sqlite3). With a mutation that deletes each string after
    copying, the same query found no strings, so the query does tell the two
    apart.
- Observed on foobar2000 2.26.3: legacy settings are not stored in
  configStore (the `cfg_v120_imported` marker never appears there), and when
  a `cfg_var_modern` component reads a value missing from configStore,
  foobar2000 appears to fill it from the legacy storage of the same GUID: a
  check that started the old build again after a deleting import still saw
  all values. So "start v1.2.0 again" cannot prove that the source was kept;
  the database query above does.
- The self-test (`src/self_test.cpp`) is inert unless `FMK_SELFTEST_REPORT`
  is set: it then reports foobar2000's version, the architecture and all
  settings, optionally after seeding them (`FMK_SELFTEST_SET_SETTINGS=1`),
  and quits foobar2000 normally. It ships in the release DLL, so it acts only
  when the report path lies in the folder of the running foobar2000.exe (as
  in the throwaway installs); a stray variable in a user's environment cannot
  make their foobar2000 quit or overwrite their settings. `fb2k-smoke.ps1`
  checks this guard on every target (report path outside the install, with
  seeding requested: foobar2000 must keep running and write nothing). Proof
  that the check works: with the guard disabled, the x64 smoke run failed
  with "foobar2000 exited by itself".

### 3.11 "Detect key" works inside foobar2000 2.26.3 and 1.6.20

- `scripts/fb2k-detect-test.ps1` writes four 12-second WAV files (and, since
  2026-12-23, adds the same four as MP3, FLAC and M4A from `tests/fixtures/detect`, and
  a CUE sheet over one image) with the
  unit tests' cadence signal (C major, A minor, Eb major, F# minor; C# in
  the script, kept in step with `tests/synth.h` by hand) and starts each
  throwaway foobar2000 with `FMK_SELFTEST_DETECT_DIR`. The self-test loads
  the files into foobar2000's database, runs the context menu command
  "Detect key" by its GUID (`menu_helpers::run_command_context`), polls on
  the main thread until every file has the tag (watchdog 120 s) and reports
  the tag values.
- Result (default settings: tag "Initial Key", Standard (flats), no file
  writing): all four files tagged C, Am, Eb, Gbm on 2.26.3 x64, 2.26.3 x86
  and 1.6.20 x86; no foobar2000 left running.
- Mutation: with the detection thread forced to Camelot, the test failed
  and listed 8B, 8A, 5B, 11A (which are also the correct Camelot codes).
- The wait ends as soon as the batch has finished
  (`key_detection_thread::finished_batches()`, counted when `on_done`
  returns), so a file without a key does not cost the 120 s watchdog: a
  one-off check with a silent WAV next to C major ended after about 1 s with
  `detect_complete=0`, "C" for the cadence and no tag for the silence (the
  component's summary window then closes with foobar2000). If the command
  cannot be run at all, the report says so at once: with a wrong GUID the
  test failed after 2 s with "context menu command "Detect key" could not be
  run". The script's own timeout (360 s) stays well above the two watchdogs, one
  for detection and one for automatic writing.
- Learned: the detection thread writes its result only for tracks whose
  info foobar2000 has loaded (`get_info` succeeds). Tracks in a playlist
  always have it; the self-test loads it first with
  `metadb_io_v2::load_info_async`.
- Automatic writing (2026-12-23): the script now runs each target a second
  time on fresh files with `FMK_SELFTEST_DETECT_AUTO_WRITE=1`. After the
  batch ends, the self-test reads each file with a new `input_info_reader`,
  not from the database, which has the key whether or not the write worked.
  All four WAV files carried C, Am, Eb, Gbm on 2.26.3 x64, 2.26.3 x86 and
  1.6.20 x86, after parallel analysis of the four. The database-only runs
  left size and modification time unchanged. Independent check of the files
  left by the 1.6 run: each ends in an ID3 `TKEY` frame with its key.
  Extended the same day to MP3, because each format has its own tag writer:
  after the fix of 3.18, three full runs in a row passed with all 8 files
  (4 WAV, 4 MP3) on all three targets, both database-only and written to
  the files.
  Then extended to FLAC and M4A, and to a CUE sheet over one WAV image: the
  four formats (16 files) passed on all three targets, and all 20 tracks got
  the right key in the database. Tag names in the files: `TKEY` in WAV and
  MP3, `Initial Key` in FLAC and M4A (read with `ffprobe`; whether DJ
  software reads that name is not checked). CUE tracks are never written
  (3.19). Not covered: other formats, embedded cue sheets and chapters.
  The component's call
  (`update_info_async`) is the same, but each format's own tag writer does
  the writing, and those were not exercised. The files are read under a
  `file_lock_manager` read lock on a worker thread, so the check cannot
  collide with the write it is checking. Limit of the database-only run's
  "files unchanged" check: foobar2000 quits as soon as the keys are in, so
  it assumes that a write started by mistake would be finished on exit.
- A crash seen on the way was a build artefact, probably: after the linker
  map relink of 3.17, an incremental build left a test program that died
  with an access violation (in "run_pool rethrows a task's exception...",
  every run). A full `-Rebuild` passed 53 of 53 on x64 and x86, and so did
  the next incremental run. CI had passed the same test sources.

### 3.12 Manual check by the user; NVDA focus problem in the manual dialog

- 2026-12-14 the user checked in the x64 test install (current build):
  preferences with Custom notation (save, reopen), "Detect key" with a
  custom code, and the manual piano dialog (notation cycling, OK writes the
  configured notation). All passed.
- Reported at the same time, also present in v1.2.0: sometimes, after
  Alt+Tab to foobar2000 while the manual dialog is open, NVDA says
  "unavailable" and the focus is lost; Ctrl+Alt+Del or Ctrl+Shift+Esc and
  back restores it. `ShowManualKeyDialog` creates the dialog modeless,
  owned by the main window, disables the main window and runs its own
  message loop.
- Cause, measured with `scripts/fb2k-focus-test.ps1` (self-test hook
  `FMK_SELFTEST_OPEN_MANUAL_FILE`; the script types Alt+Tab and moves the
  foreground, so it runs only while the user is away): Windows lets the
  disabled main window be activated directly (taskbar click,
  `SwitchToThisWindow`), nothing passes that on to the dialog, and the main
  window then counts as the app's last active window, so every later
  Alt+Tab lands on it too. Foreground and focus are then the DISABLED main
  window, which NVDA calls "unavailable". With the v1.2.0-equivalent build
  every direct activation lost the focus (5 of 5).
- An own Alt+Tab entry (`WS_EX_APPWINDOW`) plus `modal_dialog_scope` alone
  did not help (same 9 of 10 failures in the first measurement). The fix
  that works: while the dialog is open, the main window is subclassed
  (`SetWindowSubclass`) and posts any activation back to the dialog, which
  calls `SetForegroundWindow` on itself. Kept as well: the own Alt+Tab and
  taskbar entry, `modal_dialog_scope`, `SetForegroundWindow` on opening, and
  on closing the main window is enabled before the dialog is destroyed (so
  Windows does not hand the focus to another program).
- Result with the fix: 10 of 10 switches (5 Alt+Tab, 5 direct activations)
  reached the dialog with the focus inside it, on 2.26.3 x64, 2.26.3 x86
  and 1.6.20 x86; smoke, settings and detection checks still pass. The
  pre-fix build is kept in `..\fb2k-test\musical-key\focus-before`. Bead
  fmk-vj0. Confirmed by the user with NVDA on 2026-12-14 (x64 test install,
  final build): Alt+Tab to foobar2000 and to the dialog both land in the
  dialog, and closing it returns to foobar2000.
- Review follow-ups, also in the fix: if foobar2000 receives WM_QUIT while
  the dialog is open, the dialog is now closed properly (before, it outlived
  its state, which v1.2.0 already got wrong); a minimised dialog is restored
  before it takes the focus back. Minimising is not offered to the user at
  all: the dialog resource has no WS_MINIMIZEBOX (only `DS_MODALFRAME |
  WS_POPUP | WS_CAPTION | WS_SYSMENU`), so its own taskbar button and Win+M
  do not minimise it, as before; not measured, because Win+M would minimise
  the user's windows too.
- Final build: the focus test passes 10 of 10 on 2.26.3 x64, x86 and 1.6.20.

### 3.13 Releases

- `scripts/release.sh <version>` (bash, WSL or MSYS2; relative paths only)
  does the whole release; see `docs/BUILD.md`. It runs from WSL because
  commits and tags are signed there: Git for Windows has signing enabled with
  the same key, but on 2026-12-14 its `gpg.exe --list-secret-keys` hung for
  over two minutes (killed, with the `gpg-agent`/`keyboxd` it had started),
  and the user does not want GPG set up for PowerShell.
- Release notes live in `CHANGELOG.md` (history taken from the published
  GitHub releases); `scripts/release-notes.ps1` extracts a version's section
  and reproduces the published v1.2.0 notes exactly. The release workflow
  now uses it instead of generated notes and fails if the tag differs from
  `DECLARE_COMPONENT_VERSION`.
- Until the push succeeds everything is local, and any failure undoes it all
  (tag, release commit, version bump). Evidence: in a scratch clone whose
  origin rejected every push, `release.sh 9.9.9 --skip-foobar --no-watch`
  bumped the version, rebuilt and tested both architectures (34/34 each),
  packaged `foo_musical_key-9.9.9.fb2k-component`, made a signed commit and
  tag, then on the rejected push removed the tag and the commit and
  restored the files: back at the starting commit, clean, no "9.9.9" left.
  If a push fails, origin is asked first; if the tag got there anyway, or
  origin cannot be reached, nothing is undone. The first real release,
  v1.2.1 (2026-12-14), ran through completely: tests, packaging, all
  foobar2000 checks, signed commit e83fd75 and tag, push, release workflow
  49413683327 succeeded, GitHub release with the .fb2k-component checked.

### 3.14 libkeyfinder's chunked API, read from source (2.2.8)

Read in the vcpkg build tree (`buildtrees/libkeyfinder/src/2.2.8-*/src`),
2026-12-22, then measured on generated audio (last item).

- `keyOfAudio()` is itself `progressiveChromagram()` on the whole track,
  then `finalChromagram()`, then classification of the averaged chroma
  vector. Streaming means calling `progressiveChromagram()` once per chunk
  with one `Workspace`, so the final steps are the same code.
- `progressiveChromagram()` takes `AudioData` **by value**, so the whole-track
  path holds the track twice (our buffer plus the copy): about 424 MB peak
  for 5 minutes of 44.1 kHz stereo, not the 212 MB in 3.5. Samples are
  `double` in a `std::deque`.
- What carries over between chunks and stays exact: the remainder that keeps
  each chunk a multiple of the downsampling factor, the preprocessed
  (downsampled) buffer, so FFT frames and hops line up with the whole-track
  run, and the chromagram, whose hops are appended.
- What does **not** carry over: the low-pass filter clears its delay line on
  every call, so each chunk is filtered as if silence surrounded it. Around
  each chunk boundary about one filter length (161 taps, before downsampling)
  is wrong on each side. The FFT frames that cover a boundary see a slightly
  different signal. Hence streaming is close to, but not bit-identical with,
  whole-track analysis; larger chunks mean fewer boundaries.
- Memory stays flat: the per-chunk work is the chunk itself, the
  downsampled buffer (under one FFT frame of 16384 samples) and the chromagram
  (72 doubles per hop, roughly one hop a second).
- Measured in `tests/test_streaming.cpp` (x64 and x86 alike, 2026-12-22):
  the eight 30-second generated cadences, mono and stereo, give the same key
  chunked as whole, at chunks of 777 and 4096 frames, 1 s and 10 s. The
  averaged chroma vector moves away from the whole-track one by a relative
  distance of at most 0.056 (777 frames), 0.022 (4096), 0.0049 (1 s) and
  0.00074 (10 s); the channel count makes no difference. The test fails if
  1 s or larger chunks exceed 0.01. It now runs stereo only, at 4096
  frames, 1 s and 10 s, because the full sweep took 22 s of every test run
  (now about 10 s); 4096 is not a multiple of the downsampling factor, so
  the remainder path is still covered. The detector's 10 s chunk is about
  3.5 MB (3.5), against about 424 MB for a 5-minute stereo track before.

### 3.15 Comparison mode: whole-track against chunked on any files

`scripts/fb2k-compare-test.ps1` (self-test `FMK_SELFTEST_COMPARE_DIR`) has a
throwaway foobar2000 decode each playable file below a folder once, on a
`threaded_process` worker like "Detect key", through the detector's own
decode loop (`decode_into` in `src/key_detector.cpp`), and feed it to both
the whole-track analysis of v1.2.1 and the chunked one
(`core::KeyComparison`). It only reads files. Per file it reports both keys,
each key's margin (best minus second-best cosine similarity, computed as
libkeyfinder's `KeyClassifier::classify()` does, `core::score_key`) and the
chroma distance. Limits: first subsong only, as the input numbers it (cue
sheets count from 1); the whole-track side, which peaks at about 5.5 times
its samples as `double` (3.5), is capped by sample count, 10 minutes of
44.1 kHz stereo on x64 and 5 on x86, so hi-res and multichannel tracks reach
the cap sooner and then get only the chunked side.

The first version, never committed, had three faults that the code review
found: it skipped every reparse point, and OneDrive marks every file and
folder as one (even those kept on the device), so a OneDrive music folder
would have given 0 files and "completed"; it opened subsong 0, which cue
sheets do not have; and it capped by minutes, not memory. Now only symbolic
links and junctions are skipped, cloud-only files are left out and counted
(reading them would download them), and a run with no file analysed fails.
A second review round found two more: folders that `FindFirstFileW` could
not open (no access, a path over 260 characters) were left out without a
word, and a track whose channel count changes partway would have been
misread by the whole-track side (`PcmCollector` keeps the first block's
count, as v1.2.1 did), showing up as a false difference. Now unreadable
folders are listed with their Windows error ("COMPLETED WITH WARNINGS"),
and such a track gets only the chunked side, reported as "channel count
changed" (unit test; no such file was at hand for foobar2000).

Evidence, 2026-12-22 (x64, foobar2000 2.26.3):

- Generated cadences, eight 30 s files: 8 of 8 same key, chroma distance
  median 0.00043, largest 0.00074 (as in the unit tests, 3.14), whole-track
  margin median 0.039, smallest 0.010.
- A folder with a WAV in a subfolder with a non-ASCII name, a fake
  `cover.jpg` and a `readme.txt`: 1 analysed, 2 counted as not audio, the
  relative path reported correctly.
- After the review fixes: the generated cadences again 8 of 8 with the same
  figures; a folder with a two-track cue sheet over one of them and a
  junction to the cadence folder analysed the cue's first track (15 s) and
  the WAV, both Am both ways, and skipped the junction as a link.
- After the second round: a folder with a subfolder denied to the user
  analysed the readable file and listed the subfolder with Windows error 5.
- The user's OneDrive music folder (every file and folder a reparse point,
  all kept on the device), `-Limit 3`: the walk went through it, 3 MP3s in
  a subfolder with a non-ASCII name analysed, all the same key both ways, 1
  file counted as not audio, no file counted as cloud-only and no link
  skipped.
- `fb2k-detect-test.ps1` still passes on 2.26.3 (x64, x86) and 1.6.20 with
  the shared decode loop.
- The user's music sample (`music_sample/`, ignored by Git: 135 MP3 and 1
  FLAC of many genres, chosen by the user): 136 analysed, 0 errors; 134
  compared both ways (9.1 hours of audio), all 134 the same key; 2 (12 and
  77 minutes) were over the cap and got only the chunked side. Chroma
  distance median 0.00004, largest 0.00015, smaller than on the cadences
  because real tracks are longer and denser. Whole-track margin median
  0.0075, smallest 0.000013; 10 tracks had a margin under 0.001, and no
  margin moved by more than 0.0000048 between the two analyses, so even the
  closest near-tie kept its key. The run took about 4 minutes.

### 3.16 Parallel analysis: what the libraries allow (read 2026-12-22)

- foobar2000: decoding from our own threads is allowed (6.1). Per decoder
  instance one thread at a time; tracks whose input reports
  `flag_parallel_reads_slow` should stay sequential.
- libkeyfinder 2.2.8 keeps all per-track state in `Workspace` (the low-pass
  filter's buffer, the FFT adapter, the chromagram); the shared objects from
  its factories (low-pass filter, chroma transform, temporal window) are
  const after construction and built under a mutex. One analyser per thread
  is therefore safe, apart from FFTW below and, found later, the two tone
  profile vectors in `constants.cpp`, which this reading missed (3.18).
- FFTW race: libkeyfinder creates its FFTW plans under its own
  `fftwPlanMutex` (`fftadapter.cpp`) but calls `fftw_destroy_plan` without
  it (lines 51 and 123), and FFTW guarantees only `fftw_execute` to be
  thread-safe. One worker finishing a track while another starts one could
  corrupt FFTW's planner: rare, and no test would reliably catch it. Fix
  without patching libkeyfinder: FFTW 3.3.10's
  `fftw_make_planner_thread_safe()` (`threads/api.c`) installs hooks that
  serialise both planning and `fftw_destroy_plan` (`api/apiplan.c`); it
  needs the vcpkg feature `fftw3[threads]`, which the port builds into the
  same library (`WITH_COMBINED_THREADS`). Plans use `FFTW_ESTIMATE` and are
  made once per track, so the lock costs nothing measurable.
- Memory: about 3.5 MB of samples per chunk per worker (3.5), so 8 workers
  stay far below what one whole track needed before.

Implemented 2026-12-22 (unreleased): `detect_keys()` in
`src/key_detector.cpp` over `core::run_pool` (`src/core/work_pool.h`), with
`core::make_keyfinder_thread_safe()` (then `make_fftw_thread_safe()`, renamed in 3.18; `src/core/keyfinder_threads.h`, vcpkg
`fftw3[threads]`) called by an `initquit` at start-up, before any analyser
exists. Workers run at below-normal priority and write only their own
result slot; any exception from a track, of whatever type, fails that track
only. The `threaded_process` thread alone updates the dialog, checks for an
abort and, afterwards, handles the results in order (hints, counts). The
worker count comes from the preference "Tracks analysed at once"
(`cfg_analysis_threads`, a list: "All processor threads (N)" or 1 to N,
where N is `pfc::getOptimalWorkerThreadCount()`, the logical processors, 24
on the test machine; `core::resolve_worker_count` caps a stored count at N),
or 1 if any track's input reports `flag_parallel_reads_slow`; a single track
or a single worker keeps the old sequential path with its secondary
progress. The first commit capped the count at 32 (x64) and 16 (x86); the
user chose the logical processors as the ceiling instead, so anyone can try
as many workers as their machine has threads.

The default, decided by the user on 2026-12-22: the maximum, unless an
"automatic" choice could be justified. None could: speed grew up to the
last logical processor (12 workers, the physical cores, 6.4 times as fast;
24 workers 7.2), so any lower automatic value would only guess, and users
who value a small gain would have to pick the maximum by hand. A draft
item "Automatic (N on this computer)" was therefore renamed "All processor
threads (N)". It is still stored as 0, not as N, so it follows the machine
when a profile moves to another computer. A draft kept the 32-bit default
at 16 and marked higher counts "(may run out of memory in 32-bit
foobar2000)", because with 10-second chunks a worker needed up to 54 MB at
384 kHz (measurements below). Since chunks are a fixed number of frames
(below), a worker takes about 7 MB at any sample rate, so even 64 workers
fit 32-bit foobar2000's address space, and that exception was removed: the
maximum is not dangerous in either build, as the user's rule requires.

The setting has a new GUID. A first draft reused the GUID of the
"Analysis threads" option of the v1.2.0 development builds and imported it,
but the code review found that the option was removed before v1.2.0 was
tagged (commit d181b7a; `git show v1.2.0:src/guids.h` lacks it), so no
release ever stored it.

The settings test (`fb2k-settings-test.ps1`) seeds and reads back 3 for it
on 2.26.3 x64, x86 and 1.6.20; seeded by v1.2.1 and read by this build, the
other settings survive and it is 0 (all processor threads). The page itself
(label, list, Apply, Reset, and the ellipsis in the menu and progress title)
was checked by the user with NVDA on 2026-12-22 in the throwaway x64 2.26.3
install, with the committed build: no accessibility problems.

When a selected track's input reports `flag_parallel_reads_slow`, the batch
runs one track at a time whatever the setting; if the setting would have
given more than one, the progress dialog's title and the summary popup say
so (code review: a silent override of the user's choice would look like a
fault). Not tested: no drive at hand reports the flag.

A track that runs out of memory (`std::bad_alloc`, conceivable with many
workers in 32-bit foobar2000 and hi-res audio) is counted apart from decode
errors, and the summary suggests fewer tracks at once. Not provoked in a
test. That only covers C++ allocations: FFTW, whose buffers libkeyfinder
takes with `fftw_malloc` (about 400 KB per worker and track, for the
16384-point FFT), calls `abort()` when an allocation fails (`kernel/alloc.c`
`CK(p)`, `kernel/assert.c`), which ends foobar2000 without a message. With
10-second chunks, many workers in 32-bit foobar2000 with hi-res audio could
therefore crash the player rather than fail tracks; the fix below removed
that risk in practice.

Measured 2026-12-22 in 2.26.3 x86 with `fb2k-parallel-test.ps1`, 24
generated cadences of 30 s, 16-bit stereo, per sample rate (the extra memory
per worker is the slope from 1 to 24 workers; keys identical in every run):

- 44.1 kHz: 20 MB with 1 worker, 228 MB with 24, about 9 MB per worker;
  8 workers 4.5 times as fast as 1, 24 workers 4.6.
- 96 kHz: 26 to 359 MB, about 14.5 MB per worker; 8 workers 4.7 times as
  fast, 16 3.8, 24 3.9.
- 192 kHz: 40 to 668 MB, about 27 MB per worker; 8 workers 3.3 times as
  fast, 16 2.6, 24 2.4.
- 384 kHz: 67 to 1,319 MB, about 54 MB per worker; 8 workers 2.6 times as
  fast, 16 2.0, 24 1.6.

So memory per worker grows with the sample rate, because a chunk is 10
seconds of audio at the file's own rate (3.84 million frames at 384 kHz,
about 31 MB as `double`), and past 8 workers hi-res detection gets slower
again: memory bandwidth limits it, as with whole tracks in v1.2.0 (3.4).
32-bit foobar2000 2.26.3 and 1.6.20 are large-address-aware (PE
characteristics 0x0122), so they have 4 GB on 64-bit Windows and 2 GB on
32-bit Windows; at 384 kHz about 30 workers would take 1.6 GB.

Fix, decided by the user the same day: a chunk is now a fixed number of
frames, 441,000 (`core::kChunkFrames`, exactly the old 10 s at 44.1 kHz, so
44.1 kHz results are bit-identical; 9.2 s at 48 kHz, 2.3 s at 192 kHz,
1.15 s at 384 kHz). Measured again in 2.26.3 x86, same files:

- 192 kHz: 19 MB with 1 worker, 72 with 8, 135 with 16, 182 with 24, about
  7 MB per worker; 8 workers 4.2 times as fast, 24 workers 4.8 (before:
  27 MB per worker, 2.4 times with 24).
- 384 kHz: 19, 72, 131, 181 MB, about 7 MB per worker; 8 workers 4.7 times
  as fast, 24 workers 4.7 (before: 54 MB per worker, 1.6 times with 24).
  With 24 tracks and 24 workers one round covers the set, so the gain past
  8 cannot show here.
- Keys: the comparison (`fb2k-compare-test.ps1`, whole track against
  chunked) on the same 24 files gives 24 of 24 the same key at 192 kHz
  (chroma distance median 0.0016, largest 0.0033) and at 384 kHz (median
  0.0021, largest 0.0037), within the unit tests' bound of 1 % that 1 s
  chunks at 44.1 kHz met (0.0049, 3.14). A new unit test checks a 192 kHz
  track: chunks of 441,000 frames bit for bit, the whole-track key, distance
  0.0013. On the user's sample (all 44.1 kHz) the comparison gives exactly
  the figures of 3.15 again: 134 of 134 the same key.
- `fb2k-memory-test.ps1`, `fb2k-detect-test.ps1`, `fb2k-settings-test.ps1`
  and the generated comparison pass on 2.26.3 x64, x86 and 1.6.20.

Since a worker now takes about 7 MB whatever the rate, the crash risk of
FFTW's `abort()` described above needs about 500 workers in 32-bit
foobar2000; the 32-bit cap was removed (see the default above).

The 64-bit default has no ceiling below the logical processors on purpose
(the user's decision above); it was measured only up to 24 workers.

Text encoding, found by the same review: the project compiles without
`/utf-8`, so a `"\u2026"` in a narrow string literal became the ANSI byte
0x85, which is not UTF-8. The released v1.2.1 DLLs (x64 and x86) contain
"Detect key manually" followed by that byte, for the context menu, and the
progress titles had the same fault. All five literals now spell the
ellipsis as `"\xE2\x80\xA6"`; the new DLLs contain the UTF-8 form and no
0x85 after "manually". Write any non-ASCII text in narrow literals as
explicit UTF-8 bytes (as `kSeedTagName` in `src/self_test.cpp` does), or
add `/utf-8` to the project.

A build note: after these changes an incremental x64 build stopped with
C1001 (internal compiler error) in `tests/test_work_pool.cpp` and LNK1000
(`IMAGE::BuildImage`) twice; `run-tests.ps1 -Rebuild` built cleanly, so it
was stale incremental link-time-code-generation state, not the code.

The code review of the first version found four faults, fixed before any
commit: the FFTW switch ran only when a parallel batch started, so a
one-track batch already inside the planner could race with it; the worker
count had no ceiling (a 64-thread CPU in 32-bit foobar2000); workers called
`CoInitializeEx` although foobar2000's own `threaded_process` thread does
not initialise COM (measured: `CoGetApartmentType` there gives the implicit
multithreaded apartment, so bare worker threads now match it); and an
exception not derived from `std::exception` would have ended the whole
batch instead of failing one track.

Evidence, 2026-12-22, `scripts/fb2k-parallel-test.ps1`
(`FMK_SELFTEST_TIME_DIR`, the same `detect_keys()`, analysis time only):

- Unit tests: the pool runs each index once for 0 to 100 workers, stops,
  joins and rethrows when the progress callback (an abort) or a task throws;
  16 cadences on 8 threads, with analysers made and destroyed while others
  run, give the sequential keys.
- x64, the user's sample without its two megamixes (134 tracks), one series
  in one run: 1 worker 85.1 s, 2 workers 50.6 s (1.7 times as fast), 4 27.6 s
  (3.1), 8 16.0 s (5.3), 12 13.4 s (6.4), 16 13.1 s (6.5), 24 11.8 s (7.2),
  1 again 84.6 s, so the file cache gains nothing. Peak private memory
  26 MB with 1 worker, 126 MB with 8, 306 MB with 24. Every run gave the
  same 134 keys.
- x64, the whole sample (136 tracks): 1 worker 95.8 to 97.0 s; from 8 workers
  on it stays at 18 to 20 s, because one 77-minute megamix alone takes
  12 s (per-track times in the report) and a track cannot be split. The
  single run of the reduced folder that took 95 s, against 83 to 85 s in
  three others, shows that timings vary by up to 15 % between runs here.
- x86 and 1.6.20 (x86), whole sample: 106.2 and 109.2 s with 1 worker,
  20.2 and 20.4 s with 24 (5.3 times as fast), 214 MB peak; same keys.
- The 8 WMA files from the user's OneDrive folder: same keys with 1 and 8
  workers, no failures.
- `fb2k-detect-test.ps1` (the real command, 4 tracks in parallel) and
  `fb2k-memory-test.ps1` pass on 2.26.3 x64, x86 and 1.6.20.
- After the review fixes, x64, whole sample: 1 worker 217.8 s, 24 workers
  29.6 s (7.4 times as fast), same keys, 326 MB. Every MP3 took about 2.2
  times as long as earlier the same day (the megamix 22 to 27 s against
  12 to 13.5 s), also a fresh copy of it, and also with the start-up FFTW
  hook taken out again (A/B build: 25 s), while the generated 10-minute WAV
  of `fb2k-memory-test.ps1` took exactly as long as before (1.7 s). So the
  machine itself had slowed (the user's mini PC with a mobile CPU, Ryzen AI
  9 HX 370, 12 cores and 24 threads, Balanced power plan; heat or power
  management, not the code). Compare timings only within
  one series of one run.

Abort, checked by the user with NVDA on 2026-12-22 in the throwaway x64
2.26.3 install (the committed build, 24 workers, the 136 sample tracks):
"Detect key" aborted a few seconds in closed at once, with no message, and
no key was stored for the first tracks. The dialog closes only after
`run()` returns, which `run_pool` allows only once every worker has been
joined, so the quick close also shows that the workers stopped promptly;
foobar2000 then closed cleanly (no `profile\running` left).

Not verified in foobar2000: a drive whose input reports
`flag_parallel_reads_slow`.

### 3.17 WTL in the DLL: one variable (linker map, 2026-12-23)

WTL is licensed MS-PL, which the FSF counts as incompatible with the GPL,
so we checked what of it reaches the DLL. The x64 Release component was
relinked with `_LINK_=/MAP` (a throwaway script, not kept) and the map's
contributing objects listed:

- `libPPUI`: no object linked at all.
- `foobar2000_sdk_helpers`: only `input_helpers.obj`, `readers.obj` and
  `StdAfx.obj`. Its `StdAfx.h` includes `foobar2000+atl.h`, which includes
  the WTL headers.
- WTL symbols: one, `?atlTraceUI@WTL@@` (from `StdAfx.obj`), a
  `__declspec(selectany) ATL::CTraceCategory` declared in `atlapp.h`; it
  stays because it has a constructor. Nothing else from WTL.
- Our own code uses no ATL or WTL: its dialogs are `CreateDialogParamW`
  with plain dialog procedures.

The x86 build was not mapped; it uses the same project files. User
decision: document this in `LEGAL.md` for now; removing the dependency
(compile the two helper files ourselves, drop the helpers and `libPPUI`
references) is bead fmk-e4y.

### 3.18 Crash in parallel analysis: tone profiles race (2026-12-23)

`fb2k-detect-test.ps1`, extended to 8 files (4 WAV, 4 MP3), crashed
foobar2000 2.26.3 x64 in its first run: access violation in `memmove`. The
addresses on the stack in the crash report point to a worker thread in
`decode_and_analyse`, `KeyFinder::keyOfChromagram` and `toneProfileMinor`
(a stack scan, no call path). libkeyfinder 2.2.8 `constants.cpp`:
`toneProfileMajor()` and `toneProfileMinor()` fill a `static std::vector`
on first use with `push_back` and no lock, so workers that finish their
first track at the same time corrupt it. Only parallel analysis (unreleased)
is affected; v1.2.1 analyses one track at a time. Earlier parallel runs
passed by timing, and the unit test of eight analysers runs them one after
another first, which initialises the profiles.

Reproduced outside foobar2000 with a throwaway program (not kept), 24
threads asking for both profiles at once in a fresh process: 10 of 10 runs
failed or crashed (an earlier run hung); with one call to each before the
threads start, 200 of 200 passed. Fixed by making both calls in
`core::make_keyfinder_thread_safe()`, at component start-up (bead fmk-8qs).
Then `fb2k-detect-test.ps1` with 8 files passed three times in a row on
2.26.3 x64, x86 and 1.6.20 x86. No automated test guards the two calls: it
would need a process that has analysed nothing yet.

### 3.19 Automatic writing and external CUE sheets (2026-12-23, fixed)

Writing a tag to a track of an external `.cue` sheet leaves the sheet and the
image unchanged **and drops the key from foobar2000's database**. Seen with
`fb2k-detect-test.ps1` on 2.26.3 x64: the sheet was added with
`playlist_incoming_item_filter::process_locations`, as dropped files are; its
tracks have the `.cue` as their path. The keys were in the database after
detection and gone after the automatic write. (A first version built the
track locations by hand and saw them gone already when the batch ended; that
is why the self-test now adds the sheet through foobar2000.) Probably
foobar2000 cannot write such tags and reloads the track from the sheet; that
is inferred. v1.2.x has the same writing code; not tested with that build.

Fix (bead fmk-x0r): `core::is_external_cue_path` keeps these tracks out of
both writers, automatic writing and "Write key tag to file", and a message
says so. Embedded sheets keep the audio file's path and are still written.
With the fix all 20 tracks kept their keys on 2.26.3 (x64, x86) and 1.6.20;
with the check removed from the automatic writer the test failed on the four
CUE tracks. The menu command and both messages, which the test does not reach, passed
the user's manual check (7). Not verified: embedded sheets.

## 4. Not verified

- The summary line "detected but not stored" (bead fmk-ejg): never triggered
  in foobar2000.
- Tracks on a drive whose input reports `flag_parallel_reads_slow` (3.16).

- Automatic tag writing to formats other than WAV, MP3, FLAC and M4A (those
  are checked, 3.11), and to embedded cue sheets; external ones are left out
  on purpose (3.19).
- Migration from v1.2.0 with the released v1.2.0 DLL itself (it has no
  self-test to seed settings); the stand-in build in 3.10 stores them the
  same way.
- The end tone of `run-tests.ps1` (all automated runs used `-NoTone`).

## 5. Decisions

- doctest as the test framework (light, one-line summary suits a screen reader).
- Beads hold open work; `docs/TODO.md` is reduced to a public roadmap.
- The SDK was updated after the libkeyfinder tests and before the streaming
  chromagram work (3.7).
- The SDK stays in the repository (answers 6.4) and foobar2000 1.6 support
  stays as long as the SDK allows it (answers 6.5); user decision, 2026-12-13.
- bd runs without its own git hooks (`--skip-hooks`) because
  `core.hooksPath=.githooks` carries the signing checks, and without a Dolt
  remote: issues travel through `bd export -o .beads/issues.jsonl`, the only
  beads file Git tracks. Restoring from that file alone into a fresh clone was
  verified (26 issues and their dependencies came back).

## 6. Open questions

- **6.1** Is decoding (`input_helper`) safe from our own worker threads, as
  opposed to the `threaded_process` thread? *Answered by the SDK, 2026-12-22:
  yes.* Its own sample `foo_sample/ui_and_threads.cpp` opens and runs an
  `input_decoder` inside `fb2k::splitTask`, a plain worker thread, and
  `input_entry::flag_parallel_reads_slow` ("multi-CPU optimizations should
  not be used", `input.h`) exists only because decoding several files at once
  is expected; `input_entry::g_are_parallel_reads_slow(path)` asks for it.
  The v1.2.0 claim that decoders "serialised inside fb2k's subsystem"
  (commit a7bada2) was never measured. Still open: how far parallel decoding
  scales in practice, which the next measurement answers (3.16).
- **6.2** *Answered 2026-12-22:* does a streaming (chunked) chromagram give
  the same key as `keyOfAudio()` on the whole track? Yes, in practice. It
  cannot be bit-identical, because libkeyfinder's low-pass filter restarts at
  every chunk boundary (3.14), but with 10 s chunks (now 441,000 frames,
  the same at 44.1 kHz and shorter for hi-res, also tested, 3.16) the key never changed:
  not on the generated cadences (3.14, 3.15) and not on 134 real tracks of
  the user's sample, including near-ties with a margin of 0.000013, where the
  margins moved by at most 0.0000048 (3.15). A larger sample could still turn
  up a track whose margin is smaller than that; it would be a coin toss
  either way, not a fault of streaming.
- **6.3** How does a third-party component get listed on foobar2000.org?
  Not documented on the site; ask the maintainer or on Hydrogenaudio.
- **6.4** *Closed:* keep the SDK in `foobar2000-sdk/` (not fetched at build
  time). Decided 2026-12-13; see 5.
- **6.5** *Closed:* keep foobar2000 1.5/1.6 support (target 80) as long as the
  SDK allows it. Decided 2026-12-13; see 3.7 and 5.
- **6.6** Can the foobar2000-facing code be tested automatically (for example
  a portable foobar2000 driven from the command line), or does it stay a
  manual check? *Answered:* loading (3.9), settings storage and migration
  (3.10) and batch detection through the context menu (3.11) are tested
  automatically in throwaway installs through the `FMK_SELFTEST_*`
  self-test. The dialogs stay a manual check.
- **6.7** *Closed 2026-12-23:* should the manual dialog wait for a second
  note before suggesting a key (see 3.6)? No: it keeps suggesting from the
  first note, so the user hears at once which tone was played. The
  major/minor tie on one note is accepted; the second note settles it.
  User decision.

## 7. Next steps

1. (Done: focus fix confirmed with NVDA, 3.12.)
2. (Done: v1.2.1 released 2026-12-14, with the 1.6 crash fix (3.10) and
   the focus fix (3.12).)
3. Streaming chromagram to cut memory: the detector streams, and peak memory
   in foobar2000 fell from 2.2 GB to 65 MB on a 10-minute track (3.5).
   Keys match the whole-track path on the user's sample (6.2), and
   `fb2k-memory-test.ps1` guards the memory figure. Not released yet: the
   user collects more improvements for the next version first.
   Parallel analysis (bead fmk-6sc) is implemented and measured (3.16):
   7 times as fast on 24 cores, same keys; aborting works (user check).
   The preference "Tracks analysed at once" is back ("All processor
   threads", the default, or 1 up to the logical processors; the user's
   decisions of 2026-12-22), checked by the user with NVDA; bead fmk-6sc
   is closed. Not released yet, like the streaming work above.
   Release checks, 2026-12-23, x64 and x86 builds with all fixes: load,
   settings, detection and memory checks passed on 2.26.3 (x64, x86) and
   1.6.20; on the 136-track sample, three runs with 24 workers and runs with
   2, 4 and 8 gave the same keys as one worker, with no crash. Times: first
   run one worker 97.4 s, 2: 58.3 s, 4: 31.5 s, 8: 18.4 s; second run one
   worker 177.6 s, 24: 19.6-19.9 s. The one-worker times differ that much
   between the two runs, so the machine's speed varied and the second run's
   ratio is not a measure of scaling.
   Manual check by the user with the 1.3.0 test package (2026-12-23): all
   steps passed (install through foobar2000's installer with settings kept,
   the CUE tracks with and without automatic writing and "Write key tag to
   file" with its message, an MP3, a real album). One real track was reported
   as not decodable; foobar2000 itself could not process it either. Next:
   `scripts/release.sh 1.3.0`.
4. Listing on foobar2000.org (6.3). (`LEGAL.md` done 2026-12-23: licences
   read from vcpkg's `share/*/copyright` and `vcpkg.spdx.json` (FFTW:
   GPL-2.0-or-later), the SDK's licence files and the WTL 10.01 header
   `atlapp.h` (MS-PL, see 3.17); no network code in `src/`, checked by
   grep. Up to v1.2.1 the `.fb2k-component` held only the two DLLs, without
   the licence text the GPL asks for; `package.ps1` now adds `LICENSE.txt`
   and `LEGAL.md` (archive listed, 2026-12-23). Installing that package through
   foobar2000's own installer was checked by the user (above).)
