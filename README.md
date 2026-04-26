# foo_musical_key

`foo_musical_key` is a foobar2000 component that detects the musical key of selected tracks with [libkeyfinder](https://github.com/mixxxdj/libkeyfinder), writes the result to foobar2000's metadata database, and can optionally write the tag back into the source file.

The component adds a **Musical Key Analyser** context-menu group and ships as a standard `.fb2k-component` package for foobar2000 users.

## Features

- Detect musical keys for one or many selected tracks.
- Run analysis in a background worker with foobar2000 progress UI.
- Write detected keys to foobar2000's metadata DB without touching the file.
- Optionally write the key tag into the file itself.
- Choose one of three output notations:
  - Standard (`C`, `Am`, `Dbm`)
  - Camelot (`8B`, `8A`)
  - Open Key (`1d`, `1m`)
- Build x86 and x64 binaries and package them into one `.fb2k-component`.

## Current functionality

### Context menu

Right-click selected playlist or library items and use:

- **Musical Key Analyser > Detect key**
- **Musical Key Analyser > Detect key and write tag to file**

### Preferences

Open **Preferences > Tools > Musical Key Analyser** to configure:

- **Tag name** - default: `INITIALKEY`
- **Notation** - Standard / Camelot / Open Key

## Installing

1. Download the latest `.fb2k-component` package from the repository's **Releases** page.
2. In foobar2000, open **File > Preferences > Components**.
3. Click **Install...** and select the package, or drag the package onto foobar2000.
4. Restart foobar2000 when prompted.

The package layout follows foobar2000's multi-architecture convention:

- root `foo_musical_key.dll` - legacy x86
- `x64\foo_musical_key.dll` - x64 / ARM64EC hosts

## Usage

1. Select tracks.
2. Open the context menu.
3. Choose whether you want DB-only updates or DB + in-file tag writes.
4. Wait for the analysis to finish.
5. Display the configured tag in your playlist or properties dialog.

If you choose the in-file write command, the file's tags are modified. Back up important files before large batch operations.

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

- [foobar2000 SDK](https://www.foobar2000.org/SDK)
- [libkeyfinder](https://github.com/mixxxdj/libkeyfinder)
- [FFTW3](https://www.fftw.org/)
- [WTL](https://github.com/Win32-WTL/WTL) / NuGet package `wtl`
