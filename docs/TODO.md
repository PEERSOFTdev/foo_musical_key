# TODO

This is the project backlog for `foo_musical_key`.

## Near term

- [x] Add a post-run summary dialog with counts for detected, skipped, and failed tracks.
- [x] Distinguish decode failures from "no usable key detected".
- [x] Manual key detection via MIDI piano keyboard dialog.
- [ ] Expose a confidence threshold or "do not write uncertain results" option.
- [ ] Add tests or fixture-based validation for notation mapping and tag write behavior.
- [ ] Improve README with screenshots once the UI stabilizes.

## Analysis improvements

- [ ] Add progressive / streaming chromagram analysis to avoid holding full tracks in memory.
- [ ] Support analyzing only the first or last N seconds of a track.
- [ ] Add separate **initial key** and **final key** outputs.
- [ ] Detect key changes across segments and export a change map.
- [ ] Investigate custom major/minor tone profiles instead of libkeyfinder defaults only.

## foobar2000 integration

- [ ] Add Masstagger integration.
- [ ] Add titleformat or display-field helpers for easier playlist columns.
- [ ] Consider a result-copy action for clipboard export.
- [ ] Consider replayable batch presets or saved analysis modes.

## Packaging and release

- [ ] Add release notes templates and changelog discipline.
- [ ] Add version stamping to the package name and release notes automatically.
- [ ] Consider signing release artifacts if the distribution workflow needs it.

## Longer-term ideas

- [ ] Compare whole-track key vs majority-vote segment key.
- [ ] Surface more musical metadata if it can be derived reliably.
- [ ] Explore optional UI for DJ-oriented workflows beyond tag writing.
