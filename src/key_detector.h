#pragma once
#include <keyfinder/keyfinder.h>
#include <keyfinder/audiodata.h>
#include <keyfinder/constants.h>

// Decodes the full audio content of the given track into audio.
// Returns true if audio was populated; false if the track yields no data (silence).
// Pass status != nullptr to report secondary (per-sample) progress.
bool decode_audio(
    metadb_handle_ptr                track,
    KeyFinder::AudioData&            audio,
    threaded_process_status*         status,
    abort_callback&                  abort);

// Decodes the full audio content of the given track and returns the detected key.
// Returns KeyFinder::SILENCE on any error.
// Updates threaded_process_status secondary progress bar during decode.
KeyFinder::key_t detect_key(
    metadb_handle_ptr                track,
    threaded_process_status&         status,
    abort_callback&                  abort);

// Same as detect_key() but without secondary progress updates.
KeyFinder::key_t detect_key_noui(
    metadb_handle_ptr                track,
    abort_callback&                  abort);
