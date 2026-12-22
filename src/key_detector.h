#pragma once
#include <keyfinder/keyfinder.h>
#include <keyfinder/audiodata.h>
#include <keyfinder/constants.h>
#include "core/key_comparison.h"

// Decodes the full audio content of the given track and returns the detected key.
// Returns KeyFinder::SILENCE when the track yields no tonal content; decode
// and libkeyfinder errors propagate as exceptions (the batch counts them as
// failed tracks).
// Updates threaded_process_status secondary progress bar during decode.
KeyFinder::key_t detect_key(
    metadb_handle_ptr                track,
    threaded_process_status&         status,
    abort_callback&                  abort);

// Same as detect_key() but without secondary progress updates.
// Used internally when progress display is not available.
KeyFinder::key_t detect_key_noui(
    metadb_handle_ptr                track,
    abort_callback&                  abort);

// Self-test only (HANDOFF.md 6.2): decodes the first subsong of `path` once,
// as detect_key() does, and analyses it both whole-track (v1.2.1's path,
// dropped past `max_whole_samples`, frames x channels, because it holds the
// track in memory) and in chunks. Decode and libkeyfinder errors propagate
// as exceptions.
foo_musical_key::core::ComparisonResult compare_whole_and_chunked(
    const char*                      path,
    unsigned long long               max_whole_samples,
    abort_callback&                  abort);
