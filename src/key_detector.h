#pragma once
#include <keyfinder/keyfinder.h>
#include <keyfinder/audiodata.h>
#include <keyfinder/constants.h>
#include "core/key_comparison.h"
#include <vector>

// The outcome of one track in detect_keys().
struct TrackKey {
    KeyFinder::key_t key    = KeyFinder::SILENCE;  // SILENCE: no tonal content
    bool             failed = false;               // decode or libkeyfinder error
    bool             out_of_memory = false;        // failed because memory ran out
    double           seconds = 0.0;                // time to decode and analyse it
};

// How many tracks detect_keys() should analyse at once: the setting
// "Tracks analysed at once" (`setting`, 0 = all processor threads, one per logical
// processor, at most 16 in the 32-bit build) capped at the logical
// processors (core::resolve_worker_count),
// or 1 if any track's input says that parallel reads are slow for it
// (input_entry::flag_parallel_reads_slow, an optical drive for example);
// then *slow_reads, if given, becomes true, so the caller can tell the user
// why their setting was not used.
unsigned default_workers(const std::vector<metadb_handle_ptr>& tracks, long long setting,
                         bool* slow_reads = nullptr);

// Detects the key of every track, `workers` at a time (HANDOFF.md 3.16).
// With 1 worker or 1 track it runs on the calling thread, with per-track
// secondary progress, as before; otherwise worker threads at below-normal
// priority decode and analyse while the calling thread updates `status`
// (overall progress, the track last started). Per-track errors are recorded
// in the result, not thrown; an abort is rethrown after every worker has
// stopped. Call from a threaded_process worker.
std::vector<TrackKey> detect_keys(
    const std::vector<metadb_handle_ptr>& tracks,
    unsigned                              workers,
    threaded_process_status&              status,
    abort_callback&                       abort);

// Self-test only (HANDOFF.md 6.2): decodes the first subsong of `path` once,
// as detect_key() does, and analyses it both whole-track (v1.2.1's path,
// dropped past `max_whole_samples`, frames x channels, because it holds the
// track in memory) and in chunks. Decode and libkeyfinder errors propagate
// as exceptions.
foo_musical_key::core::ComparisonResult compare_whole_and_chunked(
    const char*                      path,
    unsigned long long               max_whole_samples,
    abort_callback&                  abort);
