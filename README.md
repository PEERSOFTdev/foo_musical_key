# foo_musical_key

`foo_musical_key` is a foobar2000 component that detects the musical key of selected tracks with [libkeyfinder](https://github.com/mixxxdj/libkeyfinder) or by ear via a MIDI piano keyboard interface, writes the result to foobar2000's metadata database, and can write the key tag back into the source audio file.

The component adds a **Musical Key Analyser** context-menu group and ships as a standard `.fb2k-component` package for foobar2000 users.

## Features

- Detect musical keys automatically for one or many selected tracks (libkeyfinder).
- Detect the key of a single track manually by playing notes on your keyboard (MIDI out, Windows default GS synth).
- Run automatic analysis in a background worker with foobar2000 progress UI.
- Write detected keys to foobar2000's metadata DB without touching the file.
- Write the key tag from the DB into the audio file on disk (separate action).
- Choose one of three output notations:
  - Standard (`C`, `Am`, `Dbm`)
  - Camelot (`8B`, `8A`)
  - Open Key (`1d`, `1m`)
- Configurable tag name (default: `Initial Key`).
- Build x86 and x64 binaries and package them into one `.fb2k-component`.

## Current functionality

### Context menu

Right-click selected playlist or library items and use:

- **Musical Key Analyser > Detect key** — analyses selected tracks and commits the key to foobar2000's metadata DB (no file I/O).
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
`Del` / `Backspace` / **Clear** button — reset all played notes and return to automatic inference. Useful when you want to start over after playing wrong notes, or to release the key locked in by Left/Right and let the algorithm infer again from fresh input.
`Enter` — confirm detected key to the DB.  `Escape` — cancel.

### Preferences

Open **Preferences > Tools > Musical Key Analyser** to configure:

- **Tag name** — default: `Initial Key`
- **Notation** — Standard / Camelot / Open Key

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
4. Optionally: **Write key tag to file** to persist the tag in the audio file.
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
- [Planned future work](docs/TODO.md)

## Packaging and CI

GitHub Actions build x64 and Win32 binaries, package them with `scripts/package.ps1`, and upload the resulting `.fb2k-component` artifact.

- CI build workflow: [`.github/workflows/build.yml`](.github/workflows/build.yml)
- Release workflow: [`.github/workflows/release.yml`](.github/workflows/release.yml)

## License

This repository is licensed under **GPL-3.0-only**. See [LICENSE](LICENSE).

That license choice is required by the component's dependency on **libkeyfinder**, which is GPL-3.0 licensed.

## Credits

- [PEERSOFT](https://github.com/PEERSOFTdev) — component author
- [foobar2000 SDK](https://www.foobar2000.org/SDK)
- [libkeyfinder](https://github.com/mixxxdj/libkeyfinder)
- [FFTW3](https://www.fftw.org/)
- [WTL](https://github.com/Win32-WTL/WTL) / NuGet package `wtl`
