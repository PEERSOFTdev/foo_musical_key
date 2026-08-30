#pragma once
#include <keyfinder/keyfinder.h>
#include <keyfinder/audiodata.h>
#include <keyfinder/constants.h>

// Decodes the full audio content of the given track and returns the detected key.
// Returns KeyFinder::SILENCE on any error.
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
