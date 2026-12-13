# Handoff — foo_musical_key

What is known, what proves it, what is open and what comes next.
Open work is tracked as beads (`bd ready`, `bd list`); each bead points to a
section here for its evidence. Open questions in section 6 keep their numbers
forever: answer one by marking it closed with the answer, never renumber.

Last updated: 2026-12-13.

## 1. Current state

- Component version 1.2.0 (`src/foo_musical_key.cpp`), released as `v1.2.0`.
- Builds for x64 and x86 with Visual Studio 2022 Build Tools (v143), no
  warnings in our own sources.
- 34 doctest unit test cases (381 assertions) over `src/core/`, including
  whole-track libkeyfinder detection of generated audio, run by
  `scripts/run-tests.ps1` locally and in both GitHub workflows.
- Built against foobar2000 SDK 2026-12-03 in C++20, target 80 (3.7).
- CI is green: run 49159072557 (commit `5c8fdf7`) built, tested and packaged
  both architectures.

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
decoding must run on the `threaded_process` thread; that claim is unverified,
see 6.1.

### 3.5 Memory use comes from whole-track buffering

`src/key_detector.cpp` appends every decoded sample, as `double`, to one
`KeyFinder::AudioData` before calling `keyOfAudio()`. A 5-minute 44.1 kHz
stereo track is about 26.5 M samples × 8 bytes ≈ 212 MB before libkeyfinder
starts. Users reported 2–3 GB during scans (Hydrogenaudio thread, reply #17).
This is also why 3.4 was bandwidth bound: a streaming chromagram would shrink
the per-thread working set, the case where the harness scaled.

### 3.6 Manual dialog: one note is a major/minor tie

With a single note, K-S correlation gives 0.6553 for the major profile and
0.6551 for the minor one (computed in Python from the profile tables in
`src/core/key_profile.h`). The dialog's first suggestion is therefore
effectively arbitrary between the major key and its parallel minor. No test
asserts this, because the margin is within `/fp:fast` rounding.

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

### 3.9 The component loads in foobar2000 2.26.3 (x64 and x86)

`scripts/fb2k-smoke.ps1` (2026-12-13, build of `648598d`: SDK 2026-12-03,
target 80) started throwaway portable foobar2000 2.26.3 installs minimised,
saw `foo_musical_key.dll` among each process's modules, and both exited
cleanly on `foobar2000.exe /exit` ("PASSED ... (x64, x86)"); no foobar2000
was left running.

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
  on test files. That is the model for 6.6.

## 4. Not verified

- The foobar2000-facing glue after the `src/core` refactor (`1a6724b`):
  preferences page with Custom notation, batch detection, manual dialog. Only
  the core logic and loading (3.9) are tested; a detection run inside
  foobar2000 is not.
- Loading in foobar2000 1.6 (target 80 should allow it; no 1.6 test install
  exists).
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
  opposed to the `threaded_process` thread? The v1.2.0 note says no; the SDK
  is generally believed to allow it for non-main-thread services. Needs a
  source or a test before parallel analysis is retried.
- **6.2** Does a streaming (chunked) chromagram give the same key as
  `keyOfAudio()` on the whole track? The baseline now exists (3.1: whole-track
  keys of the generated cadences in `tests/test_pcm_collector.cpp`); the
  streaming path must reproduce them. libkeyfinder offers
  `progressiveChromagram()` / `finalChromagram()` / `keyOfChromagram()` for it.
  Generated cadences are clean signals, so a check on real tracks is still
  needed before trusting equivalence.
- **6.3** How does a third-party component get listed on foobar2000.org?
  Not documented on the site; ask the maintainer or on Hydrogenaudio.
- **6.4** *Closed:* keep the SDK in `foobar2000-sdk/` (not fetched at build
  time). Decided 2026-12-13; see 5.
- **6.5** *Closed:* keep foobar2000 1.5/1.6 support (target 80) as long as the
  SDK allows it. Decided 2026-12-13; see 3.7 and 5.
- **6.6** Can the foobar2000-facing code be tested automatically (for example
  a portable foobar2000 driven from the command line), or does it stay a
  manual check? *Partly answered:* loading is tested automatically (3.9).
  For detection, the plan is an `FMK_SELFTEST_*` self-test modelled on
  foo_codepage_fixer's (3.9): run the "Detect" command by GUID on generated
  audio and report the resulting tags. The dialogs stay a manual check.
- **6.7** Should the manual dialog wait for a second note before suggesting a
  key (see 3.6)?

## 7. Next steps

1. In-process self-test that runs detection inside the throwaway foobar2000
   (6.6), then a short manual check of the dialogs (4).
2. Streaming chromagram to cut memory (3.5, 6.2), then retry parallel analysis (3.4, 6.1).
3. Listing on foobar2000.org (6.3), `LEGAL.md`, a `release` script.
