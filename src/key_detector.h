#pragma once
#include <keyfinder/keyfinder.h>
#include <keyfinder/audiodata.h>
#include <keyfinder/constants.h>

// Decodes the full audio content of the given track into a KeyFinder::AudioData object
// and returns the detected key.  Returns KeyFinder::SILENCE on any error.
KeyFinder::key_t detect_key(
    metadb_handle_ptr                track,
    threaded_process_status&         status,
    abort_callback&                  abort);
