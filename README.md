# foo_musical_key

`foo_musical_key` is a foobar2000 component that detects the musical key of selected tracks with [libkeyfinder](https://github.com/mixxxdj/libkeyfinder) or by ear via a MIDI piano keyboard interface, writes the result to foobar2000's metadata database, and can write the key tag back into the source audio file.

The component adds a **Musical Key Analyser** context-menu group and ships as a standard `.fb2k-component` package for foobar2000 users.

## Features

- Detect musical keys automatically for one or many selected tracks (libkeyfinder).
- Detect the key of a single track manually by playing notes on your keyboard (MIDI out, Windows default GS synth).
- Run automatic analysis in a background worker with foobar2000 progress UI, one track per processor core at once, with little memory per track.
- Write detected keys to foobar2000's metadata DB without touching the file.
- Write the key tag from the DB into the audio file on disk (separate action or automatic after detection).
- Choose one of five output notations:
  - **Standard (flats)** — `C`, `Am`, `Dbm`
  - **Standard (sharps)** — `C`, `Am`, `C#m`
  - **Camelot** — `8B`, `8A`
  - **Open Key** — `1d`, `1m`
  - **Custom** — user-defined codes for all 24 keys
- Skip tracks that already have a key tag in the database.
- Automatically write the key tag to the audio file after detection.
- Configurable tag name (default: `Initial Key`).
- Build x86 and x64 binaries and package them into one `.fb2k-component`.

## Current functionality

### Context menu

Right-click selected playlist or library items and use:

- **Musical Key Analyser > Detect key** — analyses selected tracks, commits the key to foobar2000's metadata DB, and (when *Auto-write* is enabled in Preferences) also writes the tag to the audio file on disk.
- **Musical Key Analyser > Detect key manually…** — opens a piano keyboard dialog (single track only) where you play notes to identify the key by ear; confirms to the DB on OK.
- **Musical Key Analyser > Write key tag to file** — takes the key already in the DB for each selected track and writes it into the audio file on disk; prompts if no key was detected yet.

### Manual key detection dialog

Press keyboard keys to play notes or chords through Windows MIDI output:

| Row | Notes |
|-----|-------|
| `Z`–`,` | C4–G#4 (lower octave) |
| `A`–`J` | C5–G#5 (upper octave) |
| `Q`–`U` | C#4–A4 (black keys row 1) |
| `2`–`7` | C#5–A5 (black keys row 2) |

`Left`/`Right` arrow — step through all 24 musical keys (A major → A minor → Bb major … covering every root in major and minor), playing each key's tonic chord so you can hear it.
`Up`/`Down` arrow — cycle through notation display locally (Standard flats → Standard sharps → Camelot → Open Key → Custom → back); the Preferences setting is not changed.
`Del` / `Backspace` / **Clear** button — reset all played notes and return to automatic inference. Useful when you want to start over after playing wrong notes, or to release the key locked in by Left/Right and let the algorithm infer again from fresh input.
`Enter` — confirm detected key to the DB.  `Escape` — cancel.

### Preferences

Open **Preferences > Tools > Musical Key Analyser** to configure:

- **Tag name** — default: `Initial Key`
- **Notation** — Standard (flats) / Standard (sharps) / Camelot / Open Key / Custom
- **Skip tracks that already have a key tag** — do not re-analyse tracks whose tag field is already populated
- **Automatically write key tag to file after detection** — after committing to the DB, also write the tag into the audio file immediately. Tracks from a separate `.cue` sheet are not written, here or by *Write key tag to file*, because foobar2000 cannot store the key in the sheet; their key stays in the database
- **Tracks analysed at once** — *All processor threads* (the default, and the fastest) or any number from 1 up to the computer's processor threads; fewer leaves more of the computer free during large batches
- **Custom key codes** — when Custom notation is selected, a 24-field grid lets you define your own string for each of the 24 keys; a *Load preset* button populates the grid from any built-in notation

A **Help** button links to this repository.

## Installing

1. Download the latest `.fb2k-component` package from the repository's **Releases** page.
2. In foobar2000, open **File > Preferences > Components**.
3. Click **Install...** and select the package, or drag the package onto foobar2000.
4. Restart foobar2000 when prompted.

The package layout follows foobar2000's multi-architecture convention:

- root `foo_musical_key.dll` — legacy x86
- `x64\foo_musical_key.dll` — x64 / ARM64EC hosts

## Usage

### Automatic detection

1. Select tracks.
2. Open the context menu → **Musical Key Analyser > Detect key**.
3. Wait for the analysis to finish (progress dialog appears).
4. Optionally: **Write key tag to file** to persist the tag in the audio file, or enable *Auto-write* in Preferences to do this automatically.
5. Display the configured tag in your playlist or properties dialog.

If the write-to-file command is used, the file's tags are modified on disk. Back up important files before large batch operations.

### Manual (by-ear) detection

1. Select a single track.
2. Open the context menu → **Musical Key Analyser > Detect key manually…**.
3. Play notes or chords on your keyboard; the detected key is updated live.
4. Press **OK** (or `Enter`) to commit the key to the DB.
5. Use **Write key tag to file** if you also need the file updated.

## Repository guide

- [Build documentation](docs/BUILD.md)
- [Project internals](docs/INTERNALS.md)
- [Roadmap](docs/TODO.md)

## Packaging and CI

GitHub Actions build x64 and Win32 binaries, package them with `scripts/package.ps1`, and upload the resulting `.fb2k-component` artifact.

- CI build workflow: [`.github/workflows/build.yml`](.github/workflows/build.yml)
- Release workflow: [`.github/workflows/release.yml`](.github/workflows/release.yml)

## Feedback

Discussion, feature requests and bug reports are welcome in the
[foo_musical_key thread on Hydrogenaudio](https://hydrogenaudio.org/index.php?topic=129518.0)
or as [GitHub issues](https://github.com/PEERSOFTdev/foo_musical_key/issues).

## License

This repository is licensed under **GPL-3.0-only**. See [LICENSE](LICENSE).

That license choice is required by the component's dependency on **libkeyfinder**, which is GPL-3.0 licensed.

Third-party licences and privacy (the component collects no data) are described in [LEGAL.md](LEGAL.md).

## Credits

- [PEERSOFT](https://github.com/PEERSOFTdev) — component author
- [foobar2000 SDK](https://www.foobar2000.org/SDK)
- [libkeyfinder](https://github.com/mixxxdj/libkeyfinder)
- [FFTW3](https://www.fftw.org/)
- [WTL](https://github.com/Win32-WTL/WTL) / NuGet package `wtl`
- [is_KeyFinder](https://github.com/ibsh/is_KeyFinder) by ibsh — UX reference for v1.2 features (batch analysis window, custom key codes, skip-existing, auto-write)
- [Camelot-Wheel-Notation](https://github.com/regorxxx/Camelot-Wheel-Notation) by regorxxx — notation reference and key ordering reference
