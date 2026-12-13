# TODO

This is the project backlog for `foo_musical_key`.

## Near term

- [x] Add a post-run summary dialog with counts for detected, skipped, and failed tracks.
- [x] Distinguish decode failures from "no usable key detected".
- [x] Manual key detection via MIDI piano keyboard dialog.
- [x] Skip tracks that already have a key tag.
- [x] Auto-write tag to file after detection.
- [x] Standard (sharps) notation preset.
- [x] Custom key codes (user-defined strings for all 24 keys + silence).
- [x] ~~Parallel analysis with configurable thread count~~ — **reverted** (removed). Audio decode must run on fb2k's `threaded_process` thread (I/O is not safe from raw `std::thread`s), and parallel analysis of in-memory tracks is memory-bandwidth bound rather than CPU bound. A standalone harness showed near-linear scaling for small footprints (8×180s mono) but regression at realistic footprints (8×300s stereo: 2 threads ×2.10, 4 ×1.28, 8 ×1.14 vs sequential). Sequential decode+analyse is the fastest reliable option.
- [ ] Expose a confidence threshold or "do not write uncertain results" option.
- [ ] Add tests or fixture-based validation for notation mapping and tag write behavior. Notation tables (checked against the circle of fifths), custom-code storage and resolution, K-S matching and the index mappings are covered (`tests/`, 28 test cases). Next: libkeyfinder end-to-end with generated audio. Tag writing needs a running foobar2000 and is not covered yet.
- [ ] Improve README with screenshots once the UI stabilizes.

## Analysis improvements

- [ ] Add progressive / streaming chromagram analysis to avoid holding full tracks in memory.
- [ ] Support analyzing only the first or last N seconds of a track.
- [ ] Add separate **initial key** and **final key** outputs.
- [ ] Detect key changes across segments and export a change map.
- [ ] Investigate custom major/minor tone profiles instead of libkeyfinder defaults only.

## Alternative detection engines

Future versions may offer alternative key detection engines selectable from Preferences.

Candidates to evaluate:

| Engine | Notes |
|--------|-------|
| [Essentia](https://essentia.upf.edu/) | Broad audio analysis library; includes a key extractor with configurable profiles; AGPLv3 for open-source use (commercial license available) |
| [Queen Mary Vamp plugins](https://vamp-plugins.org/plugin-doc/qm-vamp-plugins.html) | Key detector plugin; excellent accuracy benchmarks; see also Hydrogenaudio [msg1083309](https://hydrogenaudio.org/index.php/topic,129518.msg1083309.html#msg1083309) |
| [Mixxx analyzer](https://github.com/mixxxdj/mixxx/blob/main/src/analyzer/analyzerkey.cpp) | Mixxx's own key detection wrapper over libkeyfinder; same dependency we already have |

## foobar2000 integration

- [ ] Add Masstagger integration.
- [ ] Add titleformat or display-field helpers for easier playlist columns.
- [ ] Consider a result-copy action for clipboard export.
- [ ] Consider replayable batch presets or saved analysis modes.

## Packaging and release

- [ ] Add release notes templates and changelog discipline.
- [ ] Add version stamping to the package name and release notes automatically.
- [ ] Consider signing release artifacts if the distribution workflow needs it.
- [ ] Update `actions/upload-artifact@v4` in `build.yml` and `release.yml` to a Node.js 24 major version. GitHub warns that it targets the deprecated Node.js 20 and forces it onto Node.js 24 (seen in CI run 49159072557).

## Longer-term ideas

- [ ] Compare whole-track key vs majority-vote segment key.
- [ ] Surface more musical metadata if it can be derived reliably.
- [ ] Explore optional UI for DJ-oriented workflows beyond tag writing.
