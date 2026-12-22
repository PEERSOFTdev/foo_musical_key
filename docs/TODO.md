# Roadmap

Where `foo_musical_key` is heading. This page is the public overview; the
individual work items, their priorities and their order are tracked as beads
in `.beads/issues.jsonl` (`bd list`, `bd ready`), and the evidence behind them
is in [`HANDOFF.md`](../HANDOFF.md).

Feedback and requests: the
[foo_musical_key thread on Hydrogenaudio](https://hydrogenaudio.org/index.php?topic=129518.0).

## Done

- Batch detection with a summary of detected, skipped and failed tracks;
  decode failures told apart from "no usable key".
- Manual (by-ear) detection with a MIDI piano keyboard dialog.
- Skip tracks that already have a key tag; optional automatic tag writing.
- Notations: Standard (flats and sharps), Camelot, Open Key and fully custom
  codes.
- Automated tests for the notation tables, custom codes, key matching and
  whole-track detection of generated audio, run in CI for both architectures.
- Built with the current foobar2000 SDK (2026-12-03), still supporting
  foobar2000 1.5 and 1.6.
- Fixed a crash in foobar2000 1.6 (v1.2.0 crashed it at start-up); settings
  saved by v1.2.0 in foobar2000 2.x are kept. Loading, settings and key
  detection are checked automatically in test
  installs of foobar2000 2.26.3 and 1.6.20. Released in v1.2.1.
- Parallel analysis was tried in v1.2.0 and removed again: with whole tracks
  in memory it was limited by memory speed and did not pay off
  (`HANDOFF.md` 3.4).
- Much lower memory use (unreleased): tracks are analysed in 10-second
  chunks as they are decoded, about 65 MB instead of over 2 GB for a
  10-minute track (`HANDOFF.md` 3.5).
- Parallel analysis is back (unreleased): one track per processor core,
  about 7 times as fast on 24 cores, with the same keys (`HANDOFF.md` 3.16).

## Next

- **Listing on foobar2000.org**, so the component can update from inside
  foobar2000.
- A confidence threshold, so uncertain results need not be written.

## Analysis ideas

- Analyse only the first or last N seconds of a track.
- Separate **initial key** and **final key**; detect key changes across a
  track and export a change map; compare the whole-track key with a majority
  vote of segment keys.
- Custom major/minor tone profiles instead of libkeyfinder's defaults only.
- Surface more musical metadata where it can be derived reliably.

## Alternative detection engines

Future versions may offer other key detection engines, selectable in
Preferences. Candidates to evaluate:

| Engine | Notes |
|--------|-------|
| [Essentia](https://essentia.upf.edu/) | Broad audio analysis library; key extractor with configurable profiles; AGPLv3 for open-source use (commercial licence available) |
| [Queen Mary Vamp plugins](https://vamp-plugins.org/plugin-doc/qm-vamp-plugins.html) | Key detector plugin with strong accuracy benchmarks; see also Hydrogenaudio [msg1083309](https://hydrogenaudio.org/index.php/topic,129518.msg1083309.html#msg1083309) |
| [Mixxx analyzer](https://github.com/mixxxdj/mixxx/blob/main/src/analyzer/analyzerkey.cpp) | Mixxx's own key detection wrapper over libkeyfinder, the library we already use |

## foobar2000 integration ideas

- Masstagger integration.
- Titleformat or display-field helpers for playlist columns.
- Copy results to the clipboard.
- Saved batch presets or analysis modes.
- An optional DJ-oriented interface beyond tag writing.

## Packaging and release

- Signed release artifacts, if distribution needs them.

(Done: one-command releases with `CHANGELOG.md` as the release notes and the
version stamped into the component, package and tag; see `docs/BUILD.md`.)
