#include "stdafx.h"
#include "key_detector.h"
#include <helpers/input_helpers.h>
#include "core/chunked_analyser.h"

// Shared helper: decode PCM from a track, analyse it in chunks as it arrives
// (core::ChunkedKeyAnalyser, so memory does not grow with the track) and
// return the detected key. Returns KeyFinder::SILENCE if the track yields no
// data; decode and libkeyfinder errors propagate as exceptions to the caller.
// Pass status != nullptr to report secondary (per-sample) progress.
static KeyFinder::key_t decode_and_analyse(
    metadb_handle_ptr        track,
    threaded_process_status* status,
    abort_callback&          abort)
{
    file_info_impl info;
    track->get_info(info);
    const double track_length = info.get_length();

    input_helper decoder;
    decoder.open(nullptr, track, input_flag_simpledecode, abort);

    foo_musical_key::core::ChunkedKeyAnalyser analyser;
    audio_chunk_impl_temporary chunk;

    unsigned int total_samples   = 0;
    unsigned int samples_decoded = 0;

    while (decoder.run(chunk, abort)) {
        const t_uint32 frames   = static_cast<t_uint32>(chunk.get_sample_count());
        const t_uint32 channels = static_cast<t_uint32>(chunk.get_channels());
        const t_uint32 rate     = static_cast<t_uint32>(chunk.get_srate());

        if (analyser.empty())
            total_samples = static_cast<unsigned int>(track_length * rate * channels);

        analyser.add_interleaved(chunk.get_data(), frames, channels, rate);

        samples_decoded += frames * channels;
        if (status && total_samples > 0)
            status->set_progress_secondary(samples_decoded, total_samples);
    }

    return analyser.finish();
}

KeyFinder::key_t detect_key(
    metadb_handle_ptr        track,
    threaded_process_status& status,
    abort_callback&          abort)
{
    return decode_and_analyse(track, &status, abort);
}

KeyFinder::key_t detect_key_noui(
    metadb_handle_ptr track,
    abort_callback&   abort)
{
    return decode_and_analyse(track, nullptr, abort);
}
