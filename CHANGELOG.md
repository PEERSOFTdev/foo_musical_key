# Changelog

Release notes for foo_musical_key. Each GitHub release shows the section of
its version from this file; `scripts/release.sh` turns "Unreleased" into the
new version's section, so write notes here as changes are made, in user terms.

## [Unreleased]

Improvements:
* Key detection needs much less memory: tracks are analysed in 10-second pieces as they are decoded, instead of holding the whole decoded track in memory. For a 10-minute track, foobar2000 now peaks at about 65 MB instead of over 2 GB, and detection is faster.
* "Detect key" analyses several tracks at once, one per processor core, so large selections finish much sooner: on a 24-thread processor, about 5 times as fast with 8 tracks at once and 7 times with 24, with exactly the same keys. The analysis runs at below-normal priority, so playback and other programs stay responsive. Tracks on drives that are slow to read in parallel, such as CDs, are still analysed one at a time.

## [1.2.1] - 2026-12-14

Fixes:
* foobar2000 1.5 and 1.6 no longer crash at start-up with this component installed (v1.2.0 crashed them, because its settings needed foobar2000 2.0).
* Settings made with v1.2.0 in foobar2000 2.x are taken over automatically.
* Manual key detection dialog: switching back to foobar2000 (Alt+Tab, taskbar) now always lands in the dialog. Before, the focus could stay on foobar2000's disabled main window, which screen readers such as NVDA announce as "unavailable". The dialog now also has its own Alt+Tab and taskbar entry.

Enhancements:
* Built with the current foobar2000 SDK (2026-12-03).
* Automated tests: notation tables, custom codes, key matching and key detection, also inside foobar2000 2.26.3 and 1.6.20.

## [1.2.0] - 2026-08-30

New features:
* Added: add Standard (sharps) notation and Custom key codes
* Added: An option to skip analyzing files with existing tags
* Added: An option to automatically write tags to files (they are being written into the metadb by default)

Enhancements:
* Up/Down arrow cycles notation display in manual key dialog (view-only; does not change Preferences)
* Auto-repeat enabled for all four arrow keys in manual dialog

## [1.1.4] - 2026-05-03

- Add the Manual Key Detection dialog with MIDI piano:
  - QWERTY piano for real-time inference (infers a musical key from notes being played into a histogram)
  - Left/Right arrows cycle all 24 keys and play each tonic triad (musical chord), selecting the musical key manually
  - Del/Backspace clears histogram; Enter confirms and writes to DB; Escape cancels
  - Opened with the 'Detect key manually...' context menu item
- Removed the old, combined menu item 'Detect key and write tag to file' and replaced with 'Write key tag to file', promoting the last written DB key to selected audio files
- Musical Key Analyser page of the Preferences dialog now facilitates a Help feature that opens the README of the GitHub repository in the default web browser

## [1.0] - 2026-05-01

First release: detects the musical key of selected tracks with libkeyfinder and writes it to the foobar2000 database.
